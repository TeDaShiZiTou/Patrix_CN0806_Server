#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <signal.h>
#include <string.h>
#include <share.h>
#include <shellapi.h>
#include <bcrypt.h>
#include <math.h>
#include <dbghelp.h>
#include <stdint.h>
#include <map>
#include <algorithm>
#include "offline_frontend.h"
#include "native_launcher.h"
#include "display_settings.h"
#include "fullscreen_match_window.h"
#include "frame_pacing.h"
#include "ime_compat.h"
#include "local_pvp.h"
#include "../lan/launcher.h"
#include "lan_menu.h"
#include "qa_isolation.h"
#include "dx9_compat.h"
#include "pvp_capture_qa.h"
#include "renderer_failure_guard.h"
#include "native_match_rules.h"
#include "solo_tick_order.h"
#include "solo_spread.h"
#include "pve_rewards.h"
#include "native_battle_stats.h"
#include "native_mode5_elapsed_probe.h"
#include "native_mode5_elapsed.h"
#include "cooperative_pve.h"
#include "cooperative_checkpoint.h"
#include "cooperative_continuation.h"
#include "battle_receipt.h"
#include "pve_hit_fix.h"
#include "pve_bot_fire.h"
#include "pvp_bots.h"
#include "loading_screen_fix.h"
#include "sound_loading_fix.h"
#include "sound_loading_qa.h"
#include "bot_visible_motion.h"
#include "hud_layout_fix.h"
#include "melee_hit_fix.h"
#include "native_death_fix.h"
#ifdef REBORN_MOVEMENT_QA
#include "movement_qa.h"
#endif

static reborn::Profile localProfile;
static reborn::PveHitSelfFilterFix pveHitSelfFilterFix;
static reborn::PveBotFireFix pveBotFireFix;
static reborn::ScopeMaskFix scopeMaskFix;
static reborn::HudLayoutFix hudLayoutFix;
static reborn::MeleeHitFix meleeHitFix;
static reborn::NativePvpDeathFix nativePvpDeathFix;
static reborn::bots::MatchRosterPlan botRosterPlan;
static reborn::bots::Controller botController;
static reborn::bots::PendingVisibleSpawnSnap pendingHumanSpawnSnaps[reborn::bots::kMaxMatchPlayers]={};
static DWORD receivedInitialSpawnMask=0;
static reborn::LoadingScreenFix loadingScreenFix;
static reborn::SoundLoadingFix soundLoadingFix;
static bool hasBotMatch=false;
static bool soloCleanPvP=false;
static DWORD localSeat0RoleId=1;
static int (__cdecl* weaponItemId)(int);
static int (__cdecl* weaponSlot)(int);
static bool retailLoadout=false;
static bool sharedBattle=false;
static bool battleRestoring=false;
static std::map<DWORD,std::vector<BYTE>> cooperativeSpawns;
static reborn::pvp::Transport pvpTransport;
static bool pvpTransportFailed=false;
static DWORD battleAuthoritySeat=0;
static FILE* logfile;
static void logLoadPhase(const char* phase,int seat=-1) {
    static LARGE_INTEGER frequency={},began={},previous={};
    LARGE_INTEGER now={};QueryPerformanceCounter(&now);
    if(!frequency.QuadPart){QueryPerformanceFrequency(&frequency);began=previous=now;}
    fprintf(logfile,"Match loading phase=%s seat=%d elapsedMs=%.3f totalMs=%.3f\n",phase,seat,
        (now.QuadPart-previous.QuadPart)*1000.0/frequency.QuadPart,
        (now.QuadPart-began.QuadPart)*1000.0/frequency.QuadPart);
    previous=now;fflush(logfile);
}
static int __cdecl equippedWeaponItemId(int index) {
    if(sharedBattle && index>=200 && index<200+reborn::maxPvpPlayers*4)return (int)localProfile.pvpItems[(index-200)/4][(index-200)%4];
    if(index>=200 && index<204)return (int)localProfile.equippedItems[index-200];
    return weaponItemId(index);
}
static int __cdecl equippedWeaponSlot(int index) {
    if(sharedBattle && index>=200 && index<200+reborn::maxPvpPlayers*4)return (index-200)%4;
    if(index>=200 && index<204)return index-200;
    return weaponSlot(index);
}
static int __cdecl ownedWeaponItemId(int index) {
    if(hasBotMatch && reborn::bots::isBotCatalogWeaponIndex(index))return weaponItemId(index);
    if(retailLoadout) {
        if(index>=200 && index<(sharedBattle?200+reborn::maxPvpPlayers*4:204))return equippedWeaponItemId(index);
        if(index<0 || index>=200)return 0;
        DWORD item=(DWORD)weaponItemId(index);
        for(int seat=0;seat<(sharedBattle?reborn::maxPvpPlayers:1);++seat) {
            if(localProfile.inventoryMask&(1u<<seat)) {
                for(DWORD owned:localProfile.inventoryItems[seat])if(owned==item)return (int)item;
            } else if(!sharedBattle && localProfile.owned[index])return (int)item;
        }
        return 0;
    }
    // Keep the retail inventory construction and ownership outside its debug catalog.
    return index >= 0 && index < 200 && localProfile.owned[index]
        ? weaponItemId(index) : 0;
}
static bool ownsMatchWeapon(int seat,int index) {
    if(index<0 || index>=200)return false;
    DWORD item=(DWORD)weaponItemId(index);
    if(!item)return false;
    const DWORD* equipped=sharedBattle?localProfile.pvpItems[seat]:localProfile.equippedItems;
    for(int slot=0;slot<4;++slot)if(equipped[slot]==item)return false;
    if(localProfile.inventoryMask&(1u<<seat)) {
        for(DWORD owned:localProfile.inventoryItems[seat])if(owned==item)return true;
        return false;
    }
    return !sharedBattle && localProfile.owned[index];
}
static void normalizeMatchInventory(BYTE* base,BYTE* player,int seat) {
    BYTE* role=player?*(BYTE**)(player+56):nullptr;if(!role)return;
    BYTE** owned=*(BYTE***)(role+196);DWORD count=*(DWORD*)(role+204);
    BYTE** equipped=*(BYTE***)(role+156);DWORD equippedCount=*(DWORD*)(role+164);
    for(DWORD slot=0;slot<equippedCount;++slot)equipped[slot]=nullptr;
    DWORD retained=0;auto nativeDelete=(void (__cdecl*)(void*))(base+0xf1180);
    int firstAlias=200+(sharedBattle?seat*4:0);
    for(DWORD row=0;row<count;++row){
        BYTE* entry=owned[row];int instanceId=entry?*(int*)entry:-1;
        bool keep=!entry || (instanceId>=firstAlias && instanceId<firstAlias+4) || ownsMatchWeapon(seat,instanceId) || instanceId==1000 || instanceId==1001;
        if(keep){if(entry)entry[32]=0;owned[retained++]=entry;}
        else {for(int field=28;field>=12;field-=4)nativeDelete(*(void**)(entry+field));nativeDelete(entry);}
    }
    for(DWORD row=retained;row<count;++row)owned[row]=nullptr;
    count=retained;*(DWORD*)(role+204)=count;
    const DWORD* items=sharedBattle?localProfile.pvpItems[seat]:localProfile.equippedItems;
    for(DWORD row=0;row<count;++row)if(owned[row])for(int slot=0;slot<4;++slot)if(*(int*)owned[row]==firstAlias+slot)
        for(int index=0;index<200;++index)if((DWORD)weaponItemId(index)==items[slot]){*(int*)(owned[row]+4)=index;break;}
    for(int slot=0;slot<4;++slot)if(items[slot])((char (__thiscall*)(void*,int,int))(base+0x218a0))(role,firstAlias+slot,slot);
    if(sharedBattle && localProfile.mode==6)for(int slot=4;slot<6;++slot)
        ((char (__thiscall*)(void*,int,int))(base+0x218a0))(role,1000+slot-4,slot);
    ((void (__thiscall*)(void*))(base+0x21930))(player);
    fprintf(logfile,"Native inventory seat=%d owned=%lu items=",seat,count);
    for(DWORD row=0;row<count;++row)if(owned[row])fprintf(logfile,"%d:%d,",*(int*)owned[row],*(int*)(owned[row]+4));
    fprintf(logfile,"\n");
}

static bool verifyModule(const wchar_t* path=L"patrix_md.dll", const char* expected="a34aab2445cf2be4db0368f377f2a6fb3b8d484578bb65691114d021bc55c05d") {
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    BCRYPT_ALG_HANDLE algorithm = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    bool ok = BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) >= 0;
    if (ok) ok = BCryptCreateHash(algorithm, &hash, nullptr, 0, nullptr, 0, 0) >= 0;
    BYTE block[32768], digest[32]; DWORD size;
    while (ok) {
        ok = ReadFile(file, block, sizeof(block), &size, nullptr) != FALSE;
        if (!ok || !size) break;
        ok = BCryptHashData(hash, block, size, 0) >= 0;
    }
    if (ok) ok = BCryptFinishHash(hash, digest, sizeof(digest), 0) >= 0;
    if (hash) BCryptDestroyHash(hash);
    if (algorithm) BCryptCloseAlgorithmProvider(algorithm, 0);
    CloseHandle(file);
    if (!ok) return false;
    char value[65];
    for (int i = 0; i < 32; ++i) sprintf_s(value + i * 2, 3, "%02x", digest[i]);
    return strcmp(value, expected) == 0;
}

static decltype(&MiniDumpWriteDump) writeCrashDump;
static BYTE* battleCore;
static BYTE* battleSystem;
#ifdef REBORN_GUNPLAY_QA
static void gunplayCommand(void* command,bool authority,bool after);
LONGLONG qaPendingInputQpc=0;
LONGLONG qaLastMousePollQpc=0;
int qaPendingInputPhase=-1;
#endif
static std::wstring matchProfilePath;
static bool nativeMatchEnded=false,matchResultSaved=false;
static ULONGLONG cooperativeNpcSequence=0;
static std::vector<std::pair<DWORD,LONG>> cooperativeNpcHealth;
static BYTE* cooperativeVisibleNpc(DWORD id) {
    BYTE* manager=battleSystem?*(BYTE**)(battleSystem+3712):nullptr;
    BYTE* pve=manager?*(BYTE**)(manager+24):nullptr;
    BYTE** npcs=pve?*(BYTE***)(pve+72):nullptr;
    DWORD count=pve?*(DWORD*)(pve+80):0;
    if(!npcs || count>4096)return nullptr;
    for(DWORD i=0;i<count;++i)if(npcs[i] && *(DWORD*)(npcs[i]+88)==id)return *(BYTE**)(npcs[i]+20);
    return nullptr;
}
static void applyCooperativeNpcHealth(DWORD id,LONG health) {
    if(BYTE* npc=cooperativeVisibleNpc(id))
        ((void (__thiscall*)(void*,const LONG*))(battleCore+0x12130))(npc+136,&health);
}
static void publishCooperativeNpcHealth() {
    if((!sharedBattle && !hasBotMatch) || localProfile.mode!=6 || (sharedBattle && !pvpTransport.isAuthority()) || nativeMatchEnded || battleRestoring)return;
    BYTE* logic=battleSystem?*(BYTE**)(battleSystem+3148):nullptr,*manager=logic?*(BYTE**)(logic+4):nullptr;
    BYTE* pve=manager?*(BYTE**)(manager+24):nullptr;
    BYTE** npcs=pve?*(BYTE***)(pve+72):nullptr;
    DWORD count=pve?*(DWORD*)(pve+80):0;
    if(!npcs || count>4096)return;
    std::vector<std::pair<DWORD,LONG>> current;
    for(DWORD i=0;i<count;++i) {
        if(!npcs[i])continue;
        BYTE* npc=*(BYTE**)(npcs[i]+20);if(!npc)continue;
        LONG* hpCell=*(LONG**)(npc+136);if(!hpCell)continue;
        DWORD id=*(DWORD*)(npcs[i]+88);LONG health=max(0,~*hpCell);
        if(id>65535 || health>10000000){pvpTransportFailed=true;return;}
        auto value=std::make_pair(id,health);current.push_back(value);
        if(std::find(cooperativeNpcHealth.begin(),cooperativeNpcHealth.end(),value)!=cooperativeNpcHealth.end())continue;
        reborn::CooperativeNpcHealth state;state.id=id;state.health=health;state.sequence=++cooperativeNpcSequence;
        if(sharedBattle && !pvpTransport.send(&state,sizeof(state))){pvpTransportFailed=true;return;}
        applyCooperativeNpcHealth(id,health);
        fprintf(logfile,"Cooperative NPC health id=%lu hp=%ld sequence=%llu\n",id,health,state.sequence);
    }
    cooperativeNpcHealth.swap(current);
}
static void applyCooperativePveStatistics(const reborn::CooperativePveStatistics& state) {
    BYTE* manager=*(BYTE**)(battleSystem+3712);
    LONG totals[3];if(!reborn::cooperativePveTotals(state,totals))return;
    for(int seat=0;manager && seat<reborn::bots::kMaxMatchPlayers;++seat)if(state.mask&(1u<<seat)){
        BYTE* player=*(BYTE**)(manager+28+seat*4),*role=player?*(BYTE**)(player+56):nullptr;
        if(role && *(DWORD*)role==state.players[seat].id){
            const DWORD offsets[]={140,144,76};
            for(int i=0;i<3;++i)((void (__thiscall*)(void*,const LONG*))(battleCore+0x12130))(role+offsets[i],&state.players[seat].counters[i]);
            ((void (__thiscall*)(void*,const double*))(battleCore+0x212c0))(role+152,&state.players[seat].damage);
        }
    }
    // Retail caches the aggregate at the terminal transition, before a remote
    // host batch arrives. Refresh those three counters from the same batch.
    BYTE* ui=*(BYTE**)(battleSystem+3728),*panel=ui?*(BYTE**)(ui+144):nullptr;
    if(panel)memcpy(panel+0x36c,totals,sizeof(totals));
}
static bool publishCooperativePveStatistics(BYTE* authority) {
    const auto roster=reborn::pveMatchRoster(localProfile);
    reborn::CooperativePveStatistics state;state.mask=roster.fullMask;
    for(int seat=0;seat<reborn::bots::kMaxMatchPlayers;++seat)if(state.mask&(1u<<seat)){
        BYTE* player=*(BYTE**)(authority+28+seat*4),*role=player?*(BYTE**)(player+56):nullptr;
        if(!role || *(DWORD*)role!=reborn::pveRosterRoleId(localProfile,roster,seat))return false;
        state.players[seat].id=*(DWORD*)role;
        const DWORD offsets[]={140,144,76};
        for(int i=0;i<3;++i)state.players[seat].counters[i]=~**(LONG**)(role+offsets[i]);
        state.players[seat].damage=((double (__thiscall*)(void*))(battleCore+0x21330))(role+152);
    }
    LONG totals[3];if(!reborn::cooperativePveTotals(state,totals))return false;
    if(!pvpTransport.send(&state,sizeof(state)))return false;
    applyCooperativePveStatistics(state);return true;
}
static bool saveNativeResult(DWORD experience,DWORD gold,bool won,const reborn::BattleStats& stats={}) {
    if(matchResultSaved || localProfile.session.empty() || matchProfilePath.empty())return matchResultSaved;
#ifdef REBORN_LOCAL_PVP_QA
    wchar_t heldSeat[4]={};
    if(sharedBattle && localProfile.pvpSeat==1 && GetEnvironmentVariableW(L"REBORN_QA_HOLD_GUEST_RESULT",heldSeat,_countof(heldSeat))==1 && heldSeat[0]==L'1'){
        static bool logged=false;
        if(!logged){logged=true;fprintf(logfile,"COOPQA guest result held before disk write experience=%lu gold=%lu won=%d\n",experience,gold,won);fflush(logfile);}
        return false;
    }
#endif
    matchResultSaved=reborn::writeMatchResult(matchProfilePath,localProfile.session,experience,gold,won,stats);
    fprintf(logfile,"Native settlement saved=%d experience=%lu gold=%lu won=%d\n",matchResultSaved,experience,gold,won);fflush(logfile);
    return matchResultSaved;
}
static int __fastcall localResultMessage(void*,void*,BYTE* command,int) {
    WORD code=*(WORD*)(command+4);
    if(code!=1070 || !nativeMatchEnded || matchResultSaved)return 1;
    BYTE* first=*(BYTE**)(command+16);BYTE* end=*(BYTE**)(command+20);
    if(!first || (uintptr_t)end<(uintptr_t)first)return 1;
    size_t bytes=(uintptr_t)end-(uintptr_t)first;
    if(!bytes || bytes%reborn::nativeBattleResultRecordSize || bytes>16*reborn::nativeBattleResultRecordSize)return 1;
    if(sharedBattle) {
        if(!pvpTransport.isAuthority())return 1;
#ifdef REBORN_LOCAL_PVP_QA
        if(localProfile.mode==5) {
            reborn::logNativeMode5ElapsedProbe(logfile,"1070",battleCore,battleSystem,localProfile.pvpSeat,
                (DWORD)localProfile.mode,pvpTransport.isAuthority(),nativeMatchEnded,matchResultSaved);
            char capture[8]={};
            if(GetEnvironmentVariableA("REBORN_QA_CAPTURE_NATIVE_STATS",capture,sizeof(capture)) && capture[0]=='1' && logfile) {
                const size_t recordCount=bytes/reborn::nativeBattleResultRecordSize;
                fprintf(logfile,"QA native1070 stats records=%lu record_bytes=%lu total_bytes=%lu seconds_offset=%d\n",
                    (unsigned long)recordCount,(unsigned long)reborn::nativeBattleResultRecordSize,(unsigned long)bytes,reborn::nativeBattleSecondsOffset);
                for(size_t index=0;index<recordCount;++index) {
                    const BYTE* record=first+index*reborn::nativeBattleResultRecordSize;
                    auto probe=reborn::nativeBattleRecordProbe(record,index);
                    int seat=-1;
                    for(int candidate=0;candidate<reborn::maxPvpPlayers;++candidate)
                        if((localProfile.pvpMask&(1u<<candidate)) && localProfile.pvpIds[candidate]==probe.roleId){seat=candidate;break;}
                    fprintf(logfile,"QA native1070 stat-record index=%lu offset=%lu length=%lu role_id=%lu seat=%d seconds_raw=%lu seconds_hex=%02X%02X%02X%02X\n",
                        (unsigned long)probe.index,(unsigned long)probe.offset,
                        (unsigned long)reborn::nativeBattleResultRecordSize,probe.roleId,seat,probe.seconds,
                        record[reborn::nativeBattleSecondsOffset],record[reborn::nativeBattleSecondsOffset+1],
                        record[reborn::nativeBattleSecondsOffset+2],record[reborn::nativeBattleSecondsOffset+3]);
                }
                fflush(logfile);
            }
        }
#endif
        reborn::pvp::Result results[reborn::maxPvpPlayers]={};
        BYTE* logic=*(BYTE**)(battleSystem+3148);
        BYTE* authority=logic?*(BYTE**)(logic+4):nullptr;
        if(!authority)return 1;
        if(localProfile.mode==6) {
            if(!reborn::cooperativePveResults(localProfile,first,bytes,*(DWORD*)(authority+512),results)) {
                fprintf(logfile,"Cooperative PVE rejected incomplete or mismatched native results\n");fflush(logfile);return 1;
            }
            if(!publishCooperativePveStatistics(authority) || !pvpTransport.publishResults(results))return 1;
            for(BYTE* manager:{authority,*(BYTE**)(battleSystem+3712)})if(manager)for(int seat=0;seat<reborn::maxPvpPlayers;++seat)if(results[seat].complete){
                BYTE* player=*(BYTE**)(manager+28+seat*4);BYTE* role=player?*(BYTE**)(player+56):nullptr;
                if(role){*(DWORD*)(role+128)=results[seat].experience;*(DWORD*)(role+132)=results[seat].gold;}
                if(manager==authority)fprintf(logfile,"Cooperative PVE result seat=%d id=%lu experience=%lu gold=%lu won=%lu\n",seat,results[seat].id,results[seat].experience,results[seat].gold,results[seat].won);
            }
            const auto& own=results[localProfile.pvpSeat];saveNativeResult(own.experience,own.gold,own.won!=0,own.stats);
            fflush(logfile);return 1;
        }
        // Capture retail elapsed only on its synchronous authoritative result
        // stack. The UI timer can keep running after this callback returns.
        const auto nativeElapsed=localProfile.mode==5?
            reborn::nativeMode5ElapsedSnapshot(battleCore,battleSystem):reborn::NativeMode5ElapsedSnapshot{};
        const bool coinMode=localProfile.mode==4;
        int coinScores[reborn::bots::kMaxMatchPlayers]={};
        bool coinValid[reborn::bots::kMaxMatchPlayers]={};
        int coinBest=0;
        const DWORD scoreMask=hasBotMatch?botRosterPlan.fullMask:localProfile.pvpMask;
        if(coinMode) {
            bool anyCoin=false;
            for(int s=0;s<reborn::bots::kMaxMatchPlayers;++s) {
                if(!(scoreMask&(1u<<s)))continue;
                BYTE* pl=*(BYTE**)(authority+28+s*4);
                BYTE* role=pl?*(BYTE**)(pl+56):nullptr;
                // Verified at patrix_md.dll 0x10018724 / 0x100DCC4A / 0x100E6079: role+0x88 bitwise-NOT coin count.
                int* encoded=role?*(int**)(role+136):nullptr;
                if(!encoded)continue;
                coinScores[s]=~(*encoded);
                coinValid[s]=true;
                if(!anyCoin || coinScores[s]>coinBest){coinBest=coinScores[s];anyCoin=true;}
            }
        }
        for(BYTE* record=first;record<end;record+=reborn::nativeBattleResultRecordSize)for(int seat=0;seat<reborn::maxPvpPlayers;++seat) {
            if(!(localProfile.pvpMask&(1u<<seat)) || *(DWORD*)(record+4)!=localProfile.pvpIds[seat])continue;
            BYTE* player=*(BYTE**)(authority+28+seat*4);if(!player)continue;
            DWORD xp=*(DWORD*)(record+8),gold=*(DWORD*)(record+28);
            if(xp>10000000 || gold>10000000)continue;
            int score=0,other=0;
            DWORD won=0,outcome=0;
            if(coinMode) {
                if(!coinValid[seat])continue;
                auto coin=reborn::pvp::coinModeOutcomeN(coinScores,coinValid,reborn::bots::kMaxMatchPlayers,seat);
                won=coin.won;outcome=coin.outcome;
                score=coinScores[seat];other=coinBest;
            } else {
                int team=*(int*)(player+68);if(team<0 || team>1)continue;
                score=~**(int**)(authority+440+team*4);other=~**(int**)(authority+440+(1-team)*4);
                won=score>other?1u:0u;outcome=score==other?2u:score>other?1u:0u;
            }
            results[seat]={localProfile.pvpIds[seat],xp,gold,won,1};
            results[seat].stats=reborn::nativeBattleStats(record,(DWORD)localProfile.mode,outcome);
            if(results[seat].stats.valid){
                auto duration=reborn::nativeMode5SecondsDecision((DWORD)localProfile.mode,
                    results[seat].stats.seconds,nativeElapsed.available,nativeElapsed.seconds);
                if(duration.usedElapsed){
                    results[seat].stats.seconds=duration.seconds;
                    fprintf(logfile,"PvP native duration seat=%d raw=%lu elapsed=%.9g seconds=%lu source=retail-ui-elapsed\n",
                        seat,reborn::nativeBattleSecondsRaw(record),nativeElapsed.seconds,duration.seconds);
                }
            }
            fprintf(logfile,"PvP native result seat=%d id=%lu mode=%d experience=%lu gold=%lu score=%d:%d won=%lu\n",seat,results[seat].id,localProfile.mode,xp,gold,score,other,won);
        }
        if(pvpTransport.publishResults(results)){const auto& own=results[localProfile.pvpSeat];saveNativeResult(own.experience,own.gold,own.won!=0,own.stats);}
        fflush(logfile);return 1;
    }
    if(hasBotMatch && localProfile.mode==6) {
        BYTE* logic=*(BYTE**)(battleSystem+3148);
        BYTE* authority=logic?*(BYTE**)(logic+4):nullptr;
        reborn::pvp::Result results[reborn::maxPvpPlayers]={};
        if(!authority || !reborn::pveRosterResults(localProfile,first,bytes,*(DWORD*)(authority+512),results)){
            fprintf(logfile,"PVE teammates rejected incomplete or mismatched native results\n");fflush(logfile);return 1;
        }
        const auto& own=results[0];
        for(BYTE* manager:{authority,*(BYTE**)(battleSystem+3712)}){
            BYTE* player=manager?*(BYTE**)(manager+28):nullptr;BYTE* role=player?*(BYTE**)(player+56):nullptr;
            if(role){*(DWORD*)(role+128)=own.experience;*(DWORD*)(role+132)=own.gold;}
        }
        fprintf(logfile,"PVE teammates native result id=%lu bots=%d experience=%lu gold=%lu won=%lu\n",own.id,botRosterPlan.botCount,own.experience,own.gold,own.won);
        saveNativeResult(own.experience,own.gold,own.won!=0,own.stats);fflush(logfile);return 1;
    }
    if(hasBotMatch || soloCleanPvP) {
        BYTE* logic=*(BYTE**)(battleSystem+3148);
        BYTE* authority=logic?*(BYTE**)(logic+4):nullptr;
        if(!authority)return 1;
        const auto nativeElapsed=localProfile.mode==5?
            reborn::nativeMode5ElapsedSnapshot(battleCore,battleSystem):reborn::NativeMode5ElapsedSnapshot{};
        const bool coinMode=localProfile.mode==4;
        int coinScores[reborn::bots::kMaxMatchPlayers]={};
        bool coinValid[reborn::bots::kMaxMatchPlayers]={};
        int coinBest=0;
        const DWORD scoreMask=hasBotMatch?botRosterPlan.fullMask:1u;
        if(coinMode) {
            bool anyCoin=false;
            for(int s=0;s<reborn::bots::kMaxMatchPlayers;++s) {
                if(!(scoreMask&(1u<<s)))continue;
                BYTE* pl=*(BYTE**)(authority+28+s*4);
                BYTE* role=pl?*(BYTE**)(pl+56):nullptr;
                int* encoded=role?*(int**)(role+136):nullptr;
                if(!encoded)continue;
                coinScores[s]=~(*encoded);
                coinValid[s]=true;
                if(!anyCoin || coinScores[s]>coinBest){coinBest=coinScores[s];anyCoin=true;}
            }
        }
        for(BYTE* record=first;record<end;record+=reborn::nativeBattleResultRecordSize) {
            if(*(DWORD*)(record+4)!=localSeat0RoleId)continue;
            BYTE* player=*(BYTE**)(authority+28);if(!player)continue;
            DWORD xp=*(DWORD*)(record+8),gold=*(DWORD*)(record+28);
            if(xp>10000000 || gold>10000000)continue;
            int score=0,other=0;
            DWORD won=0,outcome=0;
            if(coinMode) {
                if(!coinValid[0])continue;
                auto coin=reborn::pvp::coinModeOutcomeN(coinScores,coinValid,reborn::bots::kMaxMatchPlayers,0);
                won=coin.won;outcome=coin.outcome;
                score=coinScores[0];other=coinBest;
            } else {
                int team=*(int*)(player+68);if(team<0 || team>1)continue;
                score=~**(int**)(authority+440+team*4);other=~**(int**)(authority+440+(1-team)*4);
                won=score>other?1u:0u;outcome=score==other?2u:score>other?1u:0u;
            }
            auto stats=reborn::nativeBattleStats(record,(DWORD)localProfile.mode,outcome);
            if(stats.valid) {
                auto duration=reborn::nativeMode5SecondsDecision((DWORD)localProfile.mode,
                    stats.seconds,nativeElapsed.available,nativeElapsed.seconds);
                if(duration.usedElapsed)stats.seconds=duration.seconds;
            }
            fprintf(logfile,"Solo+Bots native result id=%lu mode=%d experience=%lu gold=%lu score=%d:%d won=%lu\n",localSeat0RoleId,localProfile.mode,xp,gold,score,other,won);
            saveNativeResult(xp,gold,won!=0,stats);
            fflush(logfile);return 1;
        }
        return 1;
    }
    if(bytes!=reborn::nativeBattleResultRecordSize)return 1;
    DWORD experience=*(DWORD*)(first+8),gold=*(DWORD*)(first+28);
    if(experience>10000000 || gold>10000000)return 1;
    if(localProfile.mode==6 && !localProfile.session.empty()) {
        auto varied=reborn::pveRewards(localProfile.session,experience,gold);
        fprintf(logfile,"PvE rewards base=%lu,%lu final=%lu,%lu\n",experience,gold,varied.experience,varied.gold);
        experience=varied.experience;gold=varied.gold;
        for(int offset:{3712,3148}) {
            BYTE* manager=*(BYTE**)(battleSystem+offset);if(offset==3148 && manager)manager=*(BYTE**)(manager+4);
            BYTE* player=manager?*(BYTE**)(manager+28):nullptr;BYTE* role=player?*(BYTE**)(player+56):nullptr;
            if(role){*(DWORD*)(role+128)=experience;*(DWORD*)(role+132)=gold;}
        }
    }
    BYTE* gm=*(BYTE**)(battleSystem+3712);
    bool won=gm && *(DWORD*)(gm+512)==0;
    fprintf(logfile,"Native settlement experience=%lu gold=%lu won=%d record=%p\n",experience,gold,won,first);fflush(logfile);
    saveNativeResult(experience,gold,won,reborn::nativeBattleStats(first,(DWORD)localProfile.mode,won?1:0));
    return 1;
}
static void receivePvPResult() {
    // The retail guest does not submit the host's multi-player 1070 record.
    // Persist only its own ID-matched native reward, even if the host has left
    // the result screen; the guest still owns its shared-memory mapping.
    reborn::pvp::Result result={};
    if(!nativeMatchEnded || matchResultSaved || !pvpTransport.result(result) || result.id!=localProfile.pvpIds[localProfile.pvpSeat])return;
    saveNativeResult(result.experience,result.gold,result.won!=0,result.stats);
    BYTE* manager=*(BYTE**)(battleSystem+3712);
    BYTE* player=manager?*(BYTE**)(manager+28+localProfile.pvpSeat*4):nullptr;
    BYTE* role=player?*(BYTE**)(player+56):nullptr;
    if(role){*(DWORD*)(role+128)=result.experience;*(DWORD*)(role+132)=result.gold;}
}
static int __fastcall localExperienceMessage(BYTE* logic,void*,void* command) {
    if(*(DWORD*)(logic+72)!=*(DWORD*)(logic+76))return 1;
    if(sharedBattle && pvpTransport.isAuthority()){extern void sendPvPCommand(void*);sendPvPCommand(command);}
    // Award once to the visible host. The retail remote-seat queue is consumed
    // again by the retained offline loop, duplicating this XP action.
    return ((int (__thiscall*)(void*,void*,int,int))(battleCore+0xd4b90))(*(void**)(logic+16),command,0,0);
}
static char __fastcall advanceExperience(BYTE* role,void*,DWORD amount) {
    int level=~**(int**)(role+76);
    if(level<1 || level>14 || !amount)return 0;
    unsigned long long remaining=(unsigned int)~**(int**)(role+80)+(unsigned long long)amount;
    bool changed=false;
    while(level<14 && remaining>*(DWORD*)(role+84)) {
        DWORD threshold=*(DWORD*)(role+84);
        if(!threshold)break;
        remaining-=threshold;
        ((void (__thiscall*)(void*))(battleCore+0x23160))(role);
        level=~**(int**)(role+76);changed=true;
    }
    DWORD xp=level>=14?0:(DWORD)(remaining>0x7fffffff?0x7fffffff:remaining);
    ((void (__thiscall*)(void*,DWORD*))(battleCore+0x12130))(role+80,&xp);
    return changed?1:0;
}
#ifdef REBORN_PROGRESSION_QA
static void (__thiscall* qaOriginalXP)(void*,DWORD);
static void __fastcall qaPlayerXP(BYTE* player,void*,DWORD value) {
    BYTE* role=*(BYTE**)(player+56);
    fprintf(logfile,"QA addXP player=%p role=%p amount=%lu before=%d:%d\n",player,role,value,~**(int**)(role+76),~**(int**)(role+80));fflush(logfile);
    qaOriginalXP(player,value);
    fprintf(logfile,"QA addXP after=%d:%d\n",~**(int**)(role+76),~**(int**)(role+80));fflush(logfile);
}
#endif
static void dispatchBattleCommand(void* command,bool authority) {
    if(!battleCore || !battleSystem || !command)return;
    BYTE* network=*(BYTE**)(battleSystem+728);
    if(!network)return;
    if(!authority && *(WORD*)((BYTE*)command+4)==2006)nativeMatchEnded=true;
    alignas(4) BYTE data[32]={};
    auto construct=*(void (__thiscall**)(void*))(battleCore+0x1323c0);
    auto destruct=*(void (__thiscall**)(void*))(battleCore+0x1323c8);
    auto handle=*(void (__thiscall**)(void*,void*,void*,void*))(battleCore+0x132364);
    construct(data);
    auto table=*(void***)command;
    ((void (__thiscall*)(void*,void*))table[2])(command,data);
#ifdef REBORN_GUNPLAY_QA
    gunplayCommand(command,authority,false);
#endif
    // A6D60 registers reliable handlers at +1036; +1052 is the UDP
    // registry, not an authority endpoint. In particular, 2107 NPC hit
    // reports have no UDP registration and were silently discarded there.
    handle(network+1036,data,nullptr,nullptr);
#ifdef REBORN_GUNPLAY_QA
    gunplayCommand(command,authority,true);
#endif
    destruct(data);
    WORD code=*(WORD*)((BYTE*)command+4);
    static DWORD commandLogCount=0;
    if((code==2006 || code==1070 || code==2114 || code==2104 || code==2107) && (++commandLogCount<=16 || commandLogCount%128==0)) {
        fprintf(logfile,"Local battle command %u -> %s\n",code,authority?"authority":"client");
        fflush(logfile);
    }
}
static int __fastcall localAuthorityBroadcast(void*,void*,void* command,void*) {
    if(sharedBattle && pvpTransport.isAuthority()) {
        // Implemented below using the same retail serializer as the local path.
        extern void sendPvPCommand(void*);
        sendPvPCommand(command);
    }
    // Retail B4C00 creates each item on the host's visible manager immediately.
    // Its later 2113 batch is addressed only to remote seats (B44E0), so looping
    // it back creates another coin/chest at every native spawn point.
    if(*(WORD*)((BYTE*)command+4)!=2113)dispatchBattleCommand(command,false);
    return 1;
}
static int __fastcall localAuthoritySend(void*,void*,void* command) {
    if(sharedBattle && pvpTransport.isAuthority()) {extern void sendPvPCommand(void*);sendPvPCommand(command);}
    // B6960/B68A0 already apply local actions. B56A0 wraps their queued copies
    // in the retail server-relay envelope (2201); replaying it on this same
    // client toggles bomb detonation back into transformation and doubles
    // pickups / interaction effects. Other peers still receive that envelope.
    if(*(WORD*)((BYTE*)command+4)!=2201)dispatchBattleCommand(command,false);
    return 1;
}
static int __fastcall localAuthoritySendPeers(void*,void*,void* command) {
    if(sharedBattle && pvpTransport.isAuthority()) {extern void sendPvPCommand(void*);sendPvPCommand(command);}
    // Retail B6AD0 excludes the host's local seat. B68A0/B6960 already
    // apply those actions to its visible player through D4B90. There are no
    // remote peers in this one-player topology; looping the queue back here
    // applies damage, armor loss and other local actions a second time.
    return 1;
}
static int __fastcall localPlayerSend(void*,void*,void* command) {
    if(battleRestoring)return 1;
    WORD code=*(WORD*)((BYTE*)command+4);
    // The retail host already applies its own input directly to CLogicManager.
    // Sending those same input packets back would apply shots/actions twice.
    if(battleSystem && battleSystem[3132] && (code==2100 || code==2104 || code==2107))return 1;
    if(sharedBattle && !pvpTransport.isAuthority()) {extern void sendPvPCommand(void*);sendPvPCommand(command);return 1;}
    dispatchBattleCommand(command,true);return 1;
}
// FinishTeleport has already checked the portal, range and channel timer here.
// The training manager has no server to deliver the resulting 2105 action.
static void __fastcall finishLocalTrainingTeleport(BYTE* manager,void*,int seat,const float* destination,int area) {
    if(!battleSystem || manager!=*(BYTE**)(battleSystem+0xe80) || manager[0x257] ||
       *(void**)(manager+0xb68) || seat!=*(int*)(battleSystem+0xc1c)) {
        ((void (__thiscall*)(void*,int,const float*,int))(battleCore+0x13e00))(manager,seat,destination,area);
        return;
    }
    // Same action, coordinates and scene-area byte as retail Logic::Teleport.
    alignas(4) BYTE command[160]={};
    *(void**)command=battleCore+0x146554;
    *(WORD*)(command+4)=2105;
    *(DWORD*)(command+8)=0xffffffff;
    command[16]=(BYTE)seat;
    command[24]=16;
    memcpy(command+28,destination,3*sizeof(float));
    command[0x85]=(BYTE)area;
    ((int (__thiscall*)(void*,void*,int,int))(battleCore+0xd4b90))(battleSystem,command,0,0);
}
static int __fastcall localTrainingSend(void*,void*,void* command) {
    if(!command)return 1;
    WORD code=*(WORD*)((BYTE*)command+4);
    if(code==2006 && !nativeMatchEnded) {
        BYTE* gm=battleSystem?*(BYTE**)(battleSystem+0xe80):nullptr;
        DWORD score=gm?*(DWORD*)(gm+0xb6c):0;
        DWORD grade=gm?*(DWORD*)(gm+0xb70):0;
        int rawElapsed=gm?*(int*)(gm+0xb74):0;
        DWORD elapsed=rawElapsed>0?(DWORD)rawElapsed:0u;
        if(!matchProfilePath.empty() && !localProfile.session.empty()) {
            std::wstring resultPath=matchProfilePath+L".result.ini";
            std::wstring content=L"[Training]\r\nSession="+localProfile.session+
                L"\r\nComplete=1\r\nTrainingID="+std::to_wstring(localProfile.scene)+
                L"\r\nScore="+std::to_wstring(score)+
                L"\r\nGrade="+std::to_wstring(grade)+
                L"\r\nElapsed="+std::to_wstring(elapsed)+L"\r\n";
            matchResultSaved=reborn::atomicText(resultPath,content);
            if(!matchResultSaved)fprintf(logfile,"Training result write failed\n");
        }
        fprintf(logfile,"Training complete scene=%d score=%lu grade=%lu elapsed=%lu\n",
            localProfile.scene,score,grade,elapsed);
        fflush(logfile);
        dispatchBattleCommand(command,false);
    }
    return 1;
}
void sendPvPCommand(void* command) {
    if(battleRestoring)return;
    alignas(4) BYTE data[32]={};
    auto construct=*(void (__thiscall**)(void*))(battleCore+0x1323c0);
    auto destruct=*(void (__thiscall**)(void*))(battleCore+0x1323c8);
    static char* (__thiscall* buffer)(void*)=nullptr;
    static DWORD (__thiscall* length)(void*)=nullptr;
    if(!buffer || !length) {
        if(HMODULE net=GetModuleHandleW(L"Network_md.dll")) {
            buffer=(char* (__thiscall*)(void*))GetProcAddress(net,"?GetBuffer@CCommandData@Network@gamenet@@QBEPADXZ");
            length=(DWORD (__thiscall*)(void*))GetProcAddress(net,"?GetDataLen@CCommandData@Network@gamenet@@QBEIXZ");
        }
    }
    construct(data);((void (__thiscall*)(void*,void*))(*(void***)command)[2])(command,data);
    WORD code=*(WORD*)((BYTE*)command+4);
    if(sharedBattle && localProfile.mode==6 && pvpTransport.isAuthority() && code==2114 && !*((BYTE*)command+16) && buffer && length){
        DWORD id=*(WORD*)((BYTE*)command+18),size=length(data);
        if(size && size<=4096)cooperativeSpawns[id]=std::vector<BYTE>((BYTE*)buffer(data),(BYTE*)buffer(data)+size);
    }
    if(code!=2101 && code!=2105 && (code!=2104 || !hasBotMatch)){fprintf(logfile,"PvP tx code=%u bytes=%lu seat=%u\n",code,length?length(data):0,*((BYTE*)command+16));fflush(logfile);}
    if(!buffer || !length || !pvpTransport.sendQueued(buffer(data),length(data)))pvpTransportFailed=true;
    destruct(data);
}
static void publishHumanSpawnSnap(const reborn::bots::HumanSpawnSnapPacket& pkt) {
    if(sharedBattle && pvpTransport.isAuthority()) {
        if(!pvpTransport.sendQueued(&pkt,sizeof(pkt)))pvpTransportFailed=true;
    }
    if(battleSystem && pkt.seat<(DWORD)reborn::bots::kMaxMatchPlayers) {
        BYTE* visible=*(BYTE**)(battleSystem+0xe80);
        BYTE* player=visible?*(BYTE**)(visible+28+pkt.seat*4):nullptr;
        BYTE* unit=player?*(BYTE**)(player+172):nullptr;
        if(unit && *(int*)(unit+128)!=0) {
            auto& slot=pendingHumanSpawnSnaps[pkt.seat];
            slot.active=true;slot.initial=(pkt.flags&1u)!=0;
            memcpy(slot.pos,pkt.pos,sizeof(pkt.pos));
            slot.pitchDeg=pkt.pitchDeg;slot.yawDeg=pkt.yawDeg;
            slot.receivedTick=GetTickCount();
        }
    }
}
static void receivePvPCommands() {
    static void (__thiscall* append)(void*,const char*,DWORD)=nullptr;
    if(!append) {
        if(HMODULE net=GetModuleHandleW(L"Network_md.dll")) {
            append=(void (__thiscall*)(void*,const char*,DWORD))GetProcAddress(net,"?Append@CCommandData@Network@gamenet@@QAEXPBDI@Z");
        }
    }
    auto construct=*(void (__thiscall**)(void*))(battleCore+0x1323c0);
    auto destruct=*(void (__thiscall**)(void*))(battleCore+0x1323c8);
    auto handle=*(void (__thiscall**)(void*,void*,void*,void*))(battleCore+0x132364);
    BYTE* network=battleSystem?*(BYTE**)(battleSystem+728):nullptr;std::vector<BYTE> packet;
    for(int i=0;i<512 && pvpTransport.receive(packet);++i) {
        DWORD magic=0;if(packet.size()>=4)memcpy(&magic,packet.data(),4);
        if(magic==0x53505650) {
            reborn::CooperativePveStatistics state;
            if(pvpTransport.isAuthority() || !reborn::readCooperativePveStatistics(packet.data(),packet.size(),localProfile,state)){
                pvpTransportFailed=true;fprintf(logfile,"Cooperative PVE statistics rejected invalid roster or counters\n");fflush(logfile);return;
            }
            applyCooperativePveStatistics(state);
            fprintf(logfile,"Cooperative PVE authoritative statistics received mask=%lu\n",state.mask);fflush(logfile);continue;
        }
        if(magic==0x484e5650) {
            reborn::CooperativeNpcHealth state;
            if(pvpTransport.isAuthority() || !reborn::readCooperativeNpcHealth(packet.data(),packet.size(),localProfile.mode,localProfile.pvpSeat,cooperativeNpcSequence,state)) {
                pvpTransportFailed=true;fprintf(logfile,"Cooperative NPC health rejected invalid or non-host state\n");fflush(logfile);return;
            }
            cooperativeNpcSequence=state.sequence;applyCooperativeNpcHealth(state.id,state.health);
            fprintf(logfile,"Cooperative NPC health received id=%lu hp=%ld sequence=%llu\n",state.id,state.health,state.sequence);
            continue;
        }
        if(magic==reborn::bots::HumanSpawnSnapPacket::kMagic) {
            reborn::bots::HumanSpawnSnapPacket snap={};
            const DWORD humanMask=sharedBattle?localProfile.pvpMask:1u;
            const DWORD botMask=hasBotMatch?botRosterPlan.botMask:0u;
            if(pvpTransport.isAuthority() || !reborn::bots::decodeHumanSpawnSnap(packet.data(),packet.size(),humanMask,snap,botMask)) {
                fprintf(logfile,"Authoritative human spawn snap ignored invalid packet bytes=%u\n",(unsigned)packet.size());fflush(logfile);continue;
            }
            BYTE* visible=battleSystem?*(BYTE**)(battleSystem+0xe80):nullptr;
            const bool applied=reborn::bots::applyAuthoritativeHumanSpawnSnap(
                battleCore,visible,snap,pendingHumanSpawnSnaps,GetTickCount());
            if(snap.flags&1u)receivedInitialSpawnMask|=(1u<<snap.seat);
            if(humanMask&(1u<<snap.seat)) {
                fprintf(logfile,"Authoritative human spawn snap seat=%lu initial=%lu applied=%d pos=%.3f,%.3f,%.3f\n",
                    (unsigned long)snap.seat,(unsigned long)(snap.flags&1u),applied?1:0,snap.pos[0],snap.pos[1],snap.pos[2]);
                fflush(logfile);
            }
            continue;
        }
        if(!append || !network){pvpTransportFailed=true;return;}
        alignas(4) BYTE data[32]={};construct(data);append(data,(const char*)packet.data(),(DWORD)packet.size());
        // 1036 and 1052 are retail TCP/UDP handler registries, not client/host.
        // Hit reports (2107) are registered only on the reliable TCP registry.
        handle(network+1036,data,nullptr,nullptr);
        if(battleSystem[5032])nativeMatchEnded=true;
        if(pvpTransport.isAuthority()){fprintf(logfile,"PvP rx bytes=%u head=%02x%02x%02x%02x parseError=%u\n",(unsigned)packet.size(),packet[0],packet.size()>1?packet[1]:0,packet.size()>2?packet[2]:0,packet.size()>3?packet[3]:0,data[28]);fflush(logfile);}
        destruct(data);
    }
}
static std::string pvpAnsi(const std::wstring& name) {
    int n=WideCharToMultiByte(CP_ACP,0,name.c_str(),-1,nullptr,0,nullptr,nullptr);std::string s(n,'\0');
    WideCharToMultiByte(CP_ACP,0,name.c_str(),-1,s.data(),n,nullptr,nullptr);return s;
}
static char __fastcall createPvPPlayers(BYTE* system,void*) {
    ((void (__thiscall*)(void*))(battleCore+0xe2180))(system);
    const int localSeat=sharedBattle?localProfile.pvpSeat:0;
    const DWORD humanMask=sharedBattle?localProfile.pvpMask:1u;
    const DWORD fullMask=hasBotMatch?botRosterPlan.fullMask:humanMask;
    *(int*)(system+3860)=localSeat;*(int*)(system+3864)=localSeat;
    auto assign=*(void (__thiscall**)(void*,const char*))(battleCore+0x1321b8);
    for(int i=0;i<reborn::bots::kMaxMatchPlayers;++i) {
        if(!(fullMask&(1u<<i)))continue;
        BYTE* record=system+796+i*144;
        record[4]=(BYTE)i;
        record[5]=(BYTE)(localProfile.mode==6?0:(localProfile.mode==4?i:i%2));
        if(humanMask&(1u<<i)) {
            if(sharedBattle) {
                *(DWORD*)record=localProfile.pvpIds[i];
                *(DWORD*)(record+8)=localProfile.pvpAvatars[i];
                std::string name=pvpAnsi(localProfile.pvpNames[i]);
                assign(record+16,name.c_str());
                for(int j=0;j<4;++j){*(int*)(record+44+j*4)=200+i*4+j;*(int*)(record+60+j*4)=200+i*4+j;}
            } else {
                *(DWORD*)record=localSeat0RoleId;
                *(DWORD*)(record+8)=localProfile.avatar;
                std::string name=pvpAnsi(localProfile.name);
                assign(record+16,name.c_str());
                for(int j=0;j<4;++j){int w=retailLoadout?(200+j):localProfile.weapons[j];*(int*)(record+44+j*4)=w;*(int*)(record+60+j*4)=w;}
            }
        } else {
            *(DWORD*)record=botRosterPlan.roleId[i];
            *(DWORD*)(record+8)=botRosterPlan.avatar[i];
            std::string name=reborn::bots::toCp936(botRosterPlan.name[i]);
            assign(record+16,name.c_str());
            for(int j=0;j<4;++j){int w=botRosterPlan.weapons[i][j];*(int*)(record+44+j*4)=w;*(int*)(record+60+j*4)=w;}
        }
        ((char (__thiscall*)(void*,void*,int,int))(battleCore+0xecf30))(system,record,0,1);
        logLoadPhase("visible-seat",i);
        loadingScreenFix.refresh(false);
    }
    *(int*)(system+792)=(int)fullMask;
    return 1;
}
static void equipBotWeapons(BYTE* base,BYTE* player,int seat) {
    if(!player || seat<0 || seat>=reborn::bots::kMaxMatchPlayers)return;
    BYTE* role=*(BYTE**)(player+56);if(!role)return;
    for(int slot=0;slot<4;++slot) {
        int w=botRosterPlan.weapons[seat][slot];
        if(w>=0 && w<200)((char (__thiscall*)(void*,int,int))(base+0x218a0))(role,w,slot);
    }
    ((void (__thiscall*)(void*))(base+0x21930))(player);
}
static void configureSoloEasy(BYTE* base,BYTE* manager) {
    if(!manager || localProfile.mode!=6 || localProfile.difficulty!=0 || sharedBattle || hasBotMatch)return;
    BYTE* player=*(BYTE**)(manager+28);
    BYTE* role=player?*(BYTE**)(player+56):nullptr;
    BYTE* unit=player?*(BYTE**)(player+172):nullptr;
    if(role && unit) {
        // Single-player easy: use the native PvE multipliers, including respawns.
        // The retained local character defaults to half of its base HP/AP.
        int level=~**(int**)(role+76);
        if(level<1 || level>=15)level=1;
        *(float*)(role+92)=((DWORD*)(base+0x135464))[level]/100.0f;
        *(float*)(role+96)=((DWORD*)(base+0x1354a0))[level]/100.0f;
        *(float*)(role+100)=((DWORD*)(base+0x1354dc))[level]/100.0f;
        int hp=(int)((~**(int**)(role+36))* *(float*)(role+96));
        int ap=(int)((~**(int**)(role+40))* *(float*)(role+100));
        ((void (__thiscall*)(void*,int))(base+0x21ec0))(unit,hp);
        ((void (__thiscall*)(void*,int))(base+0x21f20))(unit,ap);
    }
    BYTE* pve=*(BYTE**)(manager+24);
    BYTE** towers=pve?*(BYTE***)(pve+92):nullptr;
    int count=pve?*(int*)(pve+100):0;
    for(int i=0;towers && i<count;++i) {
        BYTE* tower=*(BYTE**)(towers[i]+20);
        if(!tower)continue;
        int& hp=*(int*)(tower+520);int& maximum=*(int*)(tower+524);
        if(maximum>0 && maximum<=1000000) {hp*=2;maximum*=2;}
    }
    fprintf(logfile,"Solo easy peer=%s HP/AP scale=1 damage=1.5 towers=%d durability=2\n",manager[601]?"authority":"client",count);
}
static const wchar_t* gameTitle = L"Patrix Reborn";
#include "pve_qa_assistance.h"
#include "cooperative_pve_qa.h"
static HWND titleWindow;
static bool matchFullscreen=false;
static reborn::FullscreenMatchWindow fullscreenMatchWindow;
static bool nativeFullscreenRequested() {
    FILE* file=nullptr;
    if(_wfopen_s(&file,(reborn::rootPath()+L"\\config").c_str(),L"rb"))return false;
    char line[256];int value=0;
    while(fgets(line,sizeof(line),file))if(sscanf_s(line," FullScreen = %d",&value)==1)break;
    fclose(file);return value==1;
}
static HHOOK creationHook;
static WNDPROC originalMatchWindowProc;
static constexpr UINT customResolutionCommand=0x1ff0;
static LRESULT CALLBACK matchWindowProc(HWND window,UINT message,WPARAM wp,LPARAM lp) {
#ifdef REBORN_LOCAL_PVP_QA
    if(message==WM_APP+0x3d1 && cooperativeQaEnabled()){
        if(cooperativeQaAction)return 0;
        cooperativeQaValue=(LONG)lp;InterlockedExchange(&cooperativeQaAction,(LONG)wp);return 1;
    }
#endif
    if(message==WM_SYSCOMMAND && (wp&0xfff0)==customResolutionCommand) {
        auto display=reborn::loadDisplay();
        if(reborn::chooseDisplay(GetModuleHandleW(nullptr),window,display) && !reborn::saveDisplay(display))
            MessageBoxW(window,L"分辨率保存失败。",gameTitle,MB_OK|MB_ICONERROR);
        return 0;
    }
    if(matchFullscreen && message==WM_NCDESTROY)fullscreenMatchWindow.detach();
    const LRESULT result=CallWindowProcW(originalMatchWindowProc,window,message,wp,lp);
    if(matchFullscreen && message!=WM_NCDESTROY)fullscreenMatchWindow.handleMessage(message,wp);
    return result;
}
static LRESULT CALLBACK titleOnCreate(int code,WPARAM window,LPARAM data) {
    if(code==HCBT_CREATEWND) {
        auto create=((CBT_CREATEWNDW*)data)->lpcs;
        if(!(create->style&WS_CHILD) && (ULONG_PTR)create->lpszClass>0xffff &&
            (!wcscmp(create->lpszClass,L"MyWindow") || !wcscmp(create->lpszClass,L"MyTitleWindow")))create->lpszName=gameTitle;
    }
    return CallNextHookEx(creationHook,code,window,data);
}
static HANDLE earlyTitleStopEvent = nullptr;
static HANDLE earlyTitleThread = nullptr;
static volatile LONG earlyTitleStopping = 0;
static void stopEarlyTitleMaintenance() {
    InterlockedExchange(&earlyTitleStopping, 1);
    if (earlyTitleStopEvent) SetEvent(earlyTitleStopEvent);
    bool joined = true;
    if (earlyTitleThread) {
        joined = WaitForSingleObject(earlyTitleThread, 1000) == WAIT_OBJECT_0;
        CloseHandle(earlyTitleThread);
        earlyTitleThread = nullptr;
    }
    if (joined && earlyTitleStopEvent) {
        CloseHandle(earlyTitleStopEvent);
        earlyTitleStopEvent = nullptr;
    }
    if (creationHook) {
        UnhookWindowsHookEx(creationHook);
        creationHook = nullptr;
    }
}
struct EarlyTitleMaintenanceGuard {
    ~EarlyTitleMaintenanceGuard() { stopEarlyTitleMaintenance(); }
};
static BOOL CALLBACK titleEarly(HWND window,LPARAM) {
    if (InterlockedCompareExchange(&earlyTitleStopping, 0, 0) != 0) return FALSE;
    DWORD owner=0; GetWindowThreadProcessId(window,&owner);
    if(owner==GetCurrentProcessId() && !GetWindow(window,GW_OWNER)) {
        wchar_t type[64]={};GetClassNameW(window,type,64);
        if(wcscmp(type,L"MyWindow") && wcscmp(type,L"MyTitleWindow"))return TRUE;
        // Avoid synchronous cross-thread GetWindowTextW/RedrawWindow during gameInit
        // and stopEarlyTitleMaintenance() join.
        wchar_t value[64]={}; DWORD_PTR textLen=0;
        if(!SendMessageTimeoutW(window,WM_GETTEXT,_countof(value),(LPARAM)value,
                                SMTO_ABORTIFHUNG|SMTO_BLOCK,100,&textLen)) {
            return InterlockedCompareExchange(&earlyTitleStopping, 0, 0) == 0 ? TRUE : FALSE;
        }
        value[_countof(value)-1]=0;
        if(wcscmp(value,gameTitle) && InterlockedCompareExchange(&earlyTitleStopping, 0, 0) == 0) {
            DWORD_PTR ignored=0;
            SendMessageTimeoutW(window,WM_SETTEXT,0,(LPARAM)gameTitle,
                                SMTO_ABORTIFHUNG|SMTO_BLOCK,150,&ignored);
        }
    }
    return TRUE;
}
static DWORD WINAPI maintainEarlyTitle(void*) {
    while (InterlockedCompareExchange(&earlyTitleStopping, 0, 0) == 0) {
        EnumWindows(titleEarly,0);
        if (earlyTitleStopEvent) {
            if (WaitForSingleObject(earlyTitleStopEvent, 100) == WAIT_OBJECT_0) break;
        } else {
            Sleep(100);
        }
    }
    return 0;
}
static void setGameTitle(BYTE* system) {
    if (!system) return;
    const int offsets[] = {204, 208};
    for (int offset : offsets) {
        HWND window = *(HWND*)(system + offset);
        DWORD owner = 0;
        GetWindowThreadProcessId(window, &owner);
        if (!IsWindow(window) || owner != GetCurrentProcessId()) continue;
        wchar_t type[64]={};GetClassNameW(window,type,64);
        if(wcscmp(type,L"MyWindow"))continue;
        if(!originalMatchWindowProc) {
            RECT client={};GetClientRect(window,&client);
            HWND oldTitle=GetWindow(window,GW_OWNER);
            // The retail game owns its render popup with a separate 20px title
            // strip. Windows previews that strip instead of the game surface.
            SetWindowLongPtrW(window,GWLP_HWNDPARENT,0);
            DWORD style=(GetWindowLongW(window,GWL_STYLE)&~(WS_POPUP|WS_CHILD|WS_MAXIMIZEBOX|WS_THICKFRAME))|
                WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX;
            DWORD extended=(GetWindowLongW(window,GWL_EXSTYLE)&~WS_EX_TOOLWINDOW)|WS_EX_APPWINDOW;
#if defined(REBORN_LOCAL_PVP_QA) || defined(REBORN_PAGE_QA) || defined(REBORN_GUNPLAY_QA) || defined(REBORN_SPREAD_HOST_QA)
            extended=qaExtendedStyle(extended);
#endif
            if(matchFullscreen) {
                style=(style&~WS_OVERLAPPEDWINDOW)|WS_POPUP;
                extended&=~(WS_EX_DLGMODALFRAME|WS_EX_WINDOWEDGE|WS_EX_CLIENTEDGE|WS_EX_STATICEDGE);
            }
            SetWindowLongW(window,GWL_STYLE,style);SetWindowLongW(window,GWL_EXSTYLE,extended);
            RECT frame={0,0,client.right,client.bottom};AdjustWindowRectEx(&frame,style,FALSE,extended);
            HMONITOR monitor=MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST);
            MONITORINFO info={sizeof(info)};
            const bool hasMonitor=GetMonitorInfoW(monitor,&info)!=FALSE;
            int width=frame.right-frame.left,height=frame.bottom-frame.top;
            int x=info.rcWork.left+((info.rcWork.right-info.rcWork.left)-width)/2;
            int y=info.rcWork.top+((info.rcWork.bottom-info.rcWork.top)-height)/2;
            if(!hasMonitor) {
                RECT current={};GetWindowRect(window,&current);
                x=current.left;y=current.top;
            }
            if(matchFullscreen && hasMonitor) {
                x=info.rcMonitor.left;y=info.rcMonitor.top;
                width=info.rcMonitor.right-x;height=info.rcMonitor.bottom-y;
            }
            SetWindowPos(window,nullptr,x,y,width,height,SWP_NOZORDER|SWP_NOACTIVATE|SWP_FRAMECHANGED);
            if(oldTitle) {
                SetWindowLongW(oldTitle,GWL_EXSTYLE,GetWindowLongW(oldTitle,GWL_EXSTYLE)|WS_EX_TOOLWINDOW);
                if(matchFullscreen && GetForegroundWindow()==oldTitle)SetForegroundWindow(window);
                ShowWindow(oldTitle,SW_HIDE);
            }
            auto icon=LoadIconW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(5));
            SendMessageW(window,WM_SETICON,ICON_BIG,(LPARAM)icon);SendMessageW(window,WM_SETICON,ICON_SMALL,(LPARAM)icon);
            AppendMenuW(GetSystemMenu(window,FALSE),MF_SEPARATOR,0,nullptr);
            AppendMenuW(GetSystemMenu(window,FALSE),MF_STRING,customResolutionCommand,L"自定义分辨率...");
            originalMatchWindowProc=(WNDPROC)SetWindowLongPtrW(window,GWLP_WNDPROC,(LONG_PTR)matchWindowProc);
            if(matchFullscreen && originalMatchWindowProc)fullscreenMatchWindow.attach(window);
        }
        SetWindowTextW(window,gameTitle);titleWindow=window;
    }
}
static int (WSAAPI* originalBind)(SOCKET, const sockaddr*, int);
static int WSAAPI loopbackBind(SOCKET socket, const sockaddr* address, int length) {
    if (address && address->sa_family == AF_INET && length >= (int)sizeof(sockaddr_in)) {
        sockaddr_in local = *(const sockaddr_in*)address;
        local.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        local.sin_port = 0;
        return originalBind(socket, (const sockaddr*)&local, sizeof(local));
    }
    WSASetLastError(WSAEAFNOSUPPORT);
    return SOCKET_ERROR;
}
static void restrictBindings(HMODULE module) {
    if (!module) return;
    auto base = (BYTE*)module;
    auto dos = (IMAGE_DOS_HEADER*)base;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0) return;
    auto nt = (IMAGE_NT_HEADERS*)(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return;
    auto directory = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!directory.VirtualAddress) return;
    auto entry = (IMAGE_IMPORT_DESCRIPTOR*)(base + directory.VirtualAddress);
    for (; entry->Name; ++entry) {
        const char* library = (const char*)(base + entry->Name);
        if ((_stricmp(library, "WSOCK32.dll") && _stricmp(library, "WS2_32.dll")) || !entry->OriginalFirstThunk) continue;
        auto names = (IMAGE_THUNK_DATA*)(base + entry->OriginalFirstThunk);
        auto iat = (IMAGE_THUNK_DATA*)(base + entry->FirstThunk);
        for (; names->u1.AddressOfData; ++names, ++iat) {
            bool isBind = IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal)
                ? IMAGE_ORDINAL(names->u1.Ordinal) == 2
                : !strcmp((char*)((IMAGE_IMPORT_BY_NAME*)(base + names->u1.AddressOfData))->Name, "bind");
            if (isBind) {
                DWORD previous = 0;
                if (!originalBind) originalBind = (decltype(originalBind))iat->u1.Function;
                if (VirtualProtect(&iat->u1.Function, sizeof(DWORD), PAGE_READWRITE, &previous)) {
                    iat->u1.Function = (DWORD)loopbackBind;
                    VirtualProtect(&iat->u1.Function, sizeof(DWORD), previous, &previous);
                }
            }
        }
    }
}
static void writeCode(BYTE* target, const BYTE* bytes, size_t length) {
    DWORD previous = 0;
    if (!target || !bytes || !length) return;
    if (!VirtualProtect(target, length, PAGE_EXECUTE_READWRITE, &previous)) return;
    memcpy(target, bytes, length);
    VirtualProtect(target, length, previous, &previous);
    FlushInstructionCache(GetCurrentProcess(), target, length);
}
static bool filesIdentical(const std::wstring& a,const std::wstring& b) {
    HANDLE ha=CreateFileW(a.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(ha==INVALID_HANDLE_VALUE)return false;
    HANDLE hb=CreateFileW(b.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(hb==INVALID_HANDLE_VALUE){CloseHandle(ha);return false;}
    LARGE_INTEGER sa={},sb={};
    bool same=GetFileSizeEx(ha,&sa) && GetFileSizeEx(hb,&sb) && sa.QuadPart==sb.QuadPart && sa.QuadPart<=4*1024*1024;
    if(same && sa.QuadPart>0) {
        std::vector<BYTE> ba((size_t)sa.QuadPart),bb((size_t)sb.QuadPart);
        DWORD ra=0,rb=0;
        same=ReadFile(ha,ba.data(),(DWORD)ba.size(),&ra,nullptr) && ra==ba.size() &&
             ReadFile(hb,bb.data(),(DWORD)bb.size(),&rb,nullptr) && rb==bb.size() &&
             !memcmp(ba.data(),bb.data(),ba.size());
    }
    CloseHandle(ha);CloseHandle(hb);return same;
}
static bool copyFileIfChanged(const std::wstring& source,const std::wstring& target) {
    if(filesIdentical(source,target))return true;
    for(int attempt=0;attempt<5;++attempt) {
        if(CopyFileW(source.c_str(),target.c_str(),FALSE))return true;
        DWORD err=GetLastError();
        if(err!=ERROR_SHARING_VIOLATION && err!=ERROR_LOCK_VIOLATION)return false;
        Sleep(20);
    }
    return filesIdentical(source,target);
}
static bool stageNativeUiProfile(const wchar_t* profile,FILE* logFile) {
    const std::wstring root=reborn::rootPath();
    const std::wstring sourceDir=root+L"\\offline_dev\\resources\\data\\"+profile;
    const std::wstring sourceRoot=root+L"\\offline_dev\\resources\\data";
    const std::wstring dataDir=root+L"\\data";
    const std::wstring targetDir=dataDir+L"\\ui";
    if(!CreateDirectoryW(dataDir.c_str(),nullptr) && GetLastError()!=ERROR_ALREADY_EXISTS)return false;
    if(!CreateDirectoryW(targetDir.c_str(),nullptr) && GetLastError()!=ERROR_ALREADY_EXISTS)return false;
    const wchar_t* patterns[]={L"*.xml",L"*.png",L"*.tga"};
    unsigned copied=0;bool hasLayout=false;
    for(unsigned kind=0;kind<_countof(patterns);++kind) {
        WIN32_FIND_DATAW entry={};HANDLE search=FindFirstFileW((sourceDir+L"\\"+patterns[kind]).c_str(),&entry);
        if(search==INVALID_HANDLE_VALUE) { if(kind==0)return false;continue; }
        do {
            if(entry.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)continue;
            const std::wstring source=sourceDir+L"\\"+entry.cFileName;
            const std::wstring target=targetDir+L"\\"+entry.cFileName;
            if(!copyFileIfChanged(source,target)) { FindClose(search);return false; }
            if(kind==0)hasLayout=true;
            ++copied;
        } while(FindNextFileW(search,&entry));
        FindClose(search);
    }
    if(!hasLayout)return false;
    const std::wstring fontName=wcscmp(profile,L"ui")?std::wstring(profile)+L".ini":L"ui.ini";
    const std::wstring fontSource=sourceRoot+L"\\"+fontName;
    if(!copyFileIfChanged(fontSource,dataDir+L"\\ui.ini"))return false;
    if(logFile){fprintf(logFile,"Native HUD resources staged profile=%ls files=%u path=data/ui\n",profile,copied);fflush(logFile);}
    return true;
}
static void applyNativeUiScale(int screenHeight,FILE* logFile) {
    // Keep the retail XML lookup path stable. Its layout loader does not support
    // redirecting the directory, so stage the selected profile at data/ui/.
#ifdef REBORN_GUNPLAY_QA
    char baselineControl[8]={};
    if(GetEnvironmentVariableA("REBORN_HUD_BASELINE",baselineControl,sizeof(baselineControl))) {
        fprintf(logFile,"Native HUD scale=1.00 (QA baseline control)\n");fflush(logFile);return;
    }
#endif
    // The base UI profile is the current enlarged 1080p layout. Keep that same
    // original UI size at the only supported higher mode, 2560x1440.
    (void)screenHeight;
    const wchar_t* profile=L"ui";
    if(!stageNativeUiProfile(profile,logFile)) {
        fprintf(logFile,"Native HUD scale staging failed profile=%ls; retaining current resources\n",profile);fflush(logFile);return;
    }
    fprintf(logFile,"Native HUD scale=1.00 profile=%ls\n",profile);fflush(logFile);
}
static void redirectBattleCall(BYTE* target,void* replacement) {
    BYTE jump[5]={0xe9};
    *(DWORD*)(jump+1)=(DWORD)((BYTE*)replacement-(target+5));
    writeCode(target,jump,sizeof(jump));
}
#include "native_enhance_match.h"
#include "native_weapon_templates.h"
#include "gunplay_qa.h"
#include "enhance_lifecycle_qa.h"
#include "status_qa.h"
static BYTE __fastcall visibleNativeDepot(BYTE* ui,void*) {
    // CUIManager::isDepotOpen is used by the retail motion-hint renderer and
    // PvE HUD slide animation. The retained local entry hides the depot's parent
    // panel without clearing its child animation flag (+324). A hidden depot
    // must not suppress the original T prompt or slide the tower HUD offscreen.
    BYTE* panel=*(BYTE**)(ui+176);
    BYTE* depot=*(BYTE**)(ui+112);
    if(!panel || !depot || !depot[324])return 0;
    auto table=*(void***)panel;
    return ((BYTE (__thiscall*)(void*))table[40/4])(panel);
}
struct NativePosition { float x,y,z; };
static bool captureCooperativeCheckpoint(BYTE* authority,reborn::CooperativeCheckpoint& result){
    if(!authority || nativeMatchEnded || localProfile.mode!=6 || !sharedBattle)return false;
    BYTE* pve=*(BYTE**)(authority+24);if(!pve)return false;
    reborn::CooperativeCheckpoint value;
    reborn::lan::BattleOpen match={};
    if(!reborn::lan::battleOpen(localProfile.pvpSession,localProfile.pvpSeat,localProfile.pvpMask,match))return false;
    memcpy(value.session,match.session,sizeof(value.session));value.difficulty=localProfile.difficulty;
    value.scene=localProfile.scene;value.mask=localProfile.pvpMask;value.botMask=botRosterPlan.botMask;value.npcHealthSequence=cooperativeNpcSequence;
    value.commandClock=*(float*)(authority+396);value.waveClock=*(float*)(authority+404);
    for(int i=0;i<reborn::bots::kMaxMatchPlayers;++i)if((value.mask|value.botMask)&(1u<<i)){
        BYTE* player=*(BYTE**)(authority+28+i*4);if(!player)return false;
        BYTE* role=*(BYTE**)(player+56),*unit=*(BYTE**)(player+172);if(!role || !unit)return false;
        BYTE* node=*(BYTE**)(unit+4);if(!node)return false;
        auto& row=value.players[i];row.id=*(DWORD*)role;
        float scratch[3]={};const float* pos=((float* (__thiscall*)(void*,void*))(*(void***)node)[108/4])(node,scratch);
        if(!pos)return false;memcpy(row.position,pos,sizeof(row.position));
        row.hp=(std::max)(0L,~**(LONG**)(unit+132));row.armor=(std::max)(0L,~**(LONG**)(unit+136));
        row.level=~**(LONG**)(role+76);row.xp=~**(LONG**)(role+80);
        row.kills=~**(LONG**)(role+140);row.deaths=~**(LONG**)(role+144);
        row.damage=((double (__thiscall*)(void*))(battleCore+0x21330))(role+152);
    }
    BYTE** npcs=*(BYTE***)(pve+72),**towers=*(BYTE***)(pve+92);
    value.npcCount=*(DWORD*)(pve+80);value.objectiveCount=*(DWORD*)(pve+100);
    if(value.npcCount>value.maxNpc || value.objectiveCount>value.maxObjectives ||
       (value.npcCount && !npcs) || (value.objectiveCount && !towers))return false;
    for(DWORD i=0;i<value.npcCount;++i){
        BYTE* wrapper=npcs[i],*unit=wrapper?*(BYTE**)(wrapper+20):nullptr,*node=unit?*(BYTE**)(unit+4):nullptr;
        if(!node)return false;
        auto& row=value.npcs[i];row.id=*(DWORD*)(wrapper+88);row.actionState=*(DWORD*)(wrapper+76);row.hp=(std::max)(0L,~**(LONG**)(unit+136));
        float scratch[3]={};const float* pos=((float* (__thiscall*)(void*,void*))(*(void***)node)[108/4])(node,scratch);
        if(!pos)return false;memcpy(row.position,pos,sizeof(row.position));
    }
    for(DWORD i=0;i<value.objectiveCount;++i){
        BYTE* wrapper=towers[i],*tower=wrapper?*(BYTE**)(wrapper+20):nullptr;if(!tower)return false;
        value.objectives[i]={*(LONG*)(tower+520),*(LONG*)(tower+524)};
    }
    return reborn::readCooperativeCheckpoint(&value,sizeof(value),localProfile,result);
}
static bool replayCooperativeSpawn(BYTE* manager,const std::vector<BYTE>& packet){
    HMODULE net=GetModuleHandleW(L"Network_md.dll");
    auto append=(void (__thiscall*)(void*,const char*,DWORD))GetProcAddress(net,"?Append@CCommandData@Network@gamenet@@QAEXPBDI@Z");
    BYTE* network=*(BYTE**)(battleSystem+728);if(!append || !network || packet.empty())return false;
    alignas(4) BYTE data[32]={};
    auto construct=*(void (__thiscall**)(void*))(battleCore+0x1323c0);
    auto destruct=*(void (__thiscall**)(void*))(battleCore+0x1323c8);
    auto handle=*(void (__thiscall**)(void*,void*,void*,void*))(battleCore+0x132364);
    BYTE* previous=*(BYTE**)(battleSystem+3712);*(BYTE**)(battleSystem+3712)=manager;
    construct(data);append(data,(const char*)packet.data(),(DWORD)packet.size());handle(network+1036,data,nullptr,nullptr);
    *(BYTE**)(battleSystem+3712)=previous;
    bool valid=!data[28];destruct(data);return valid;
}
static bool encodeCooperativeCheckpoint(BYTE* authority,std::vector<BYTE>& bytes){
    reborn::CooperativeCheckpoint value;if(!captureCooperativeCheckpoint(authority,value))return false;
    for(auto it=cooperativeSpawns.begin();it!=cooperativeSpawns.end();){
        bool active=false;for(DWORD i=0;i<value.npcCount;++i)if(value.npcs[i].id==it->first){active=true;break;}
        if(active)++it;else it=cooperativeSpawns.erase(it);
    }
    bytes.resize(sizeof(value));memcpy(bytes.data(),&value,sizeof(value));
    reborn::CooperativeContinuation continuation;
    BYTE* pve=*(BYTE**)(authority+24),*config=pve?*(BYTE**)(pve+56):nullptr;
    if(!config)return false;
    continuation.waveCount=*(DWORD*)(config+188);
    continuation.spawned=*(DWORD*)(battleCore+0x1994f8);continuation.spawnDelay=*(float*)(battleCore+0x1994fc);
    continuation.spawnReady=battleCore[0x17dc47];
    for(int i=0;i<8;++i)continuation.encoded[i]=~**(DWORD**)(pve+16+i*4);
    const DWORD counterOffsets[]={48,52,60,64,68};
    for(int i=0;i<5;++i)continuation.counters[i]=*(DWORD*)(pve+counterOffsets[i]);
    BYTE** npcs=*(BYTE***)(pve+72);
    for(DWORD i=0;i<value.npcCount;++i)continuation.npcs[i].pathIndex=*(DWORD*)(npcs[i]+172);
    for(int seat=0;seat<reborn::bots::kMaxMatchPlayers;++seat)if((value.mask|value.botMask)&(1u<<seat)){
        BYTE* player=*(BYTE**)(authority+28+seat*4),*unit=*(BYTE**)(player+172);
        auto& row=continuation.players[seat];row.slot=*(DWORD*)(unit+300);row.life=*(DWORD*)(unit+128);memcpy(row.rotation,player+292,sizeof(row.rotation));
        for(int slot=0;slot<6;++slot)if(BYTE* weapon=*(BYTE**)(unit+144+slot*4)){
            row.weaponMask|=1u<<slot;row.ammo[slot]=~**(LONG**)(weapon+924);row.reserve[slot]=~**(LONG**)(weapon+936);
        }
    }
    if(!reborn::validCooperativeContinuation(continuation,value))return false;
    size_t at=bytes.size();
    BYTE* waves=*(BYTE**)(config+180);if(continuation.waveCount && !waves)return false;
    bytes.resize(at+sizeof(continuation));memcpy(bytes.data()+at,&continuation,sizeof(continuation));
    for(DWORD i=0;i<continuation.waveCount;++i){
        BYTE* native=waves+i*reborn::CooperativeContinuation::nativeWaveBytes;
        reborn::CooperativeContinuation::Wave row;
        memcpy(&row,native,16);row.parameterBytes=*(DWORD*)(native+24);
        row.amount=*(DWORD*)(native+32);memcpy(row.flags,native+36,sizeof(row.flags));
        BYTE* parameters=*(BYTE**)(native+16);
        if(!reborn::validCooperativeWave(row) || (row.parameterBytes && !parameters) ||
           row.parameterBytes>*(DWORD*)(native+20))return false;
        at=bytes.size();if(at+sizeof(row)+row.parameterBytes>reborn::lan::battleCheckpointMax)return false;
        bytes.resize(at+sizeof(row)+row.parameterBytes);memcpy(bytes.data()+at,&row,sizeof(row));
        if(row.parameterBytes)memcpy(bytes.data()+at+sizeof(row),parameters,row.parameterBytes);
    }
    for(DWORD i=0;i<value.npcCount;++i){
        auto found=cooperativeSpawns.find(value.npcs[i].id);if(found==cooperativeSpawns.end())return false;
        DWORD size=(DWORD)found->second.size();size_t packetAt=bytes.size();
        if(packetAt+sizeof(size)+size>reborn::lan::battleCheckpointMax)return false;
        bytes.resize(packetAt+sizeof(size)+size);memcpy(bytes.data()+packetAt,&size,sizeof(size));memcpy(bytes.data()+packetAt+sizeof(size),found->second.data(),size);
    }
    return true;
}
static bool restoreCooperativeCheckpoint(BYTE* visible,const std::vector<BYTE>& bytes,bool replaceNpcs=false){
    auto fail=[&](const char* phase){fprintf(logfile,"Cooperative restore rejected manager=%p phase=%s\n",visible,phase);fflush(logfile);return false;};
    reborn::CooperativeCheckpoint value;
    if(bytes.size()<sizeof(value) || !reborn::readCooperativeCheckpoint(bytes.data(),sizeof(value),localProfile,value))return fail("header");
    BYTE* pve=visible?*(BYTE**)(visible+24):nullptr;
    if(!pve || (!replaceNpcs && *(DWORD*)(pve+80)) || *(DWORD*)(pve+100)!=value.objectiveCount)return fail("native-layout");
    size_t at=sizeof(value);reborn::CooperativeContinuation continuation;
    if(bytes.size()-at<sizeof(continuation))return false;
    memcpy(&continuation,bytes.data()+at,sizeof(continuation));at+=sizeof(continuation);
    if(!reborn::validCooperativeContinuation(continuation,value))return false;
    std::vector<reborn::CooperativeContinuation::Wave> waves;
    std::vector<const BYTE*> waveParameters;
    for(DWORD i=0;i<continuation.waveCount;++i){reborn::CooperativeContinuation::Wave row;
        if(bytes.size()-at<sizeof(row))return false;
        memcpy(&row,bytes.data()+at,sizeof(row));at+=sizeof(row);
        if(!reborn::validCooperativeWave(row) || row.parameterBytes>bytes.size()-at)return false;
        waves.push_back(row);waveParameters.push_back(bytes.data()+at);at+=row.parameterBytes;
    }
    BYTE* config=*(BYTE**)(pve+56);
    fprintf(logfile,"Cooperative restore manager=%p npcs=%lu objectives=%lu waves=%lu capacity=%lu nativeWaves=%lu\n",visible,value.npcCount,value.objectiveCount,
        continuation.waveCount,config?*(DWORD*)(config+184):0,config?*(DWORD*)(config+188):0);fflush(logfile);
    if(!config || *(DWORD*)(config+184)>continuation.maxWaves ||
       *(DWORD*)(config+188)>*(DWORD*)(config+184))return fail("wave-capacity");
    std::vector<std::vector<BYTE>> spawns;
    for(DWORD i=0;i<value.npcCount;++i){
        DWORD size=0;if(bytes.size()-at<sizeof(size))return false;memcpy(&size,bytes.data()+at,sizeof(size));at+=sizeof(size);
        if(!size || size>4096 || size>bytes.size()-at)return false;
        spawns.emplace_back(bytes.begin()+at,bytes.begin()+at+size);at+=size;
    }
    if(at!=bytes.size())return false;
    if(replaceNpcs){BYTE** current=*(BYTE***)(pve+72);DWORD count=*(DWORD*)(pve+80),kept=0;
        if(count>value.maxNpc || (count && !current))return false;
        for(DWORD i=0;i<count;++i)if(BYTE* wrapper=current[i]){
            bool present=false;for(DWORD j=0;j<value.npcCount;++j)if(*(DWORD*)(wrapper+88)==value.npcs[j].id){present=true;break;}
            if(present){current[kept++]=wrapper;continue;}
            // The PVE wrapper owns this distinct monster-unit layout. It is
            // not a generic CUnitManager entry. Keep existing scene ownership
            // for IDs shared with the checkpoint.
            ((void (__thiscall*)(void*,int))(*(void***)wrapper)[0])(wrapper,1);
        }
        for(DWORD i=kept;i<count;++i)current[i]=nullptr;
        *(DWORD*)(pve+80)=kept;
    }
    for(DWORD i=0;i<value.npcCount;++i)if(!((BYTE* (__thiscall*)(void*,DWORD))(battleCore+0x379f0))(pve,value.npcs[i].id) &&
        !replayCooperativeSpawn(visible,spawns[i]))return fail("spawn-command");
    std::vector<BYTE*> ordered;
    auto setInt=[&](BYTE* target,const LONG& number){((void (__thiscall*)(void*,const LONG*))(battleCore+0x12130))(target,&number);};
    for(DWORD i=0;i<value.npcCount;++i){
        const auto& row=value.npcs[i];BYTE* wrapper=((BYTE* (__thiscall*)(void*,DWORD))(battleCore+0x379f0))(pve,row.id);
        BYTE* unit=wrapper?*(BYTE**)(wrapper+20):nullptr;if(!unit){
            fprintf(logfile,"Cooperative restore NPC id=%lu missing after replay\n",row.id);return fail("npc-identity");
        }
        ordered.push_back(wrapper);
        // Retail +76 is the current AI action, not the template definition.
        // The original spawn packet restores the template and resets actions.
        BYTE* node=*(BYTE**)(unit+4);if(!node)return false;
        ((void (__thiscall*)(void*,const float*))(*(void***)node)[112/4])(node,row.position);
        setInt(unit+136,row.hp);
        *(DWORD*)(wrapper+172)=continuation.npcs[i].pathIndex;
        cooperativeSpawns[row.id]=spawns[i];
    }
    if(*(DWORD*)(pve+80)!=ordered.size())return fail("npc-count");
    if(!ordered.empty())memcpy(*(BYTE***)(pve+72),ordered.data(),ordered.size()*sizeof(BYTE*));
    for(int i=0;i<reborn::bots::kMaxMatchPlayers;++i)if((value.mask|value.botMask)&(1u<<i)){
        const auto& row=value.players[i];BYTE* player=*(BYTE**)(visible+28+i*4);
        BYTE* role=player?*(BYTE**)(player+56):nullptr,*unit=player?*(BYTE**)(player+172):nullptr;
        if(!role || !unit || *(DWORD*)role!=row.id)return false;
        if(~**(LONG**)(role+76)!=row.level){
            LONG previous=row.level-1;setInt(role+76,previous);
            ((void (__thiscall*)(void*))(battleCore+0x23160))(role);
        }
        if(~**(LONG**)(role+76)!=row.level)return fail("player-level");
        ((int (__thiscall*)(void*,const float*,int))(battleCore+0x264e0))(player,row.position,0);
        setInt(unit+132,row.hp);setInt(unit+136,row.armor);setInt(role+80,row.xp);
        setInt(role+140,row.kills);setInt(role+144,row.deaths);
        ((void (__thiscall*)(void*,const double*))(battleCore+0x212c0))(role+152,&row.damage);
        const auto& extra=continuation.players[i];memcpy(player+292,extra.rotation,sizeof(extra.rotation));*(DWORD*)(unit+128)=extra.life;
        for(int slot=0;slot<6;++slot)if(extra.weaponMask&(1u<<slot)){
            BYTE* weapon=*(BYTE**)(unit+144+slot*4);if(!weapon)return fail("player-weapon");
            setInt(weapon+924,extra.ammo[slot]);setInt(weapon+936,extra.reserve[slot]);
        }
        ((int (__thiscall*)(void*,int))(battleCore+0x2ecf0))(unit,extra.slot);
    }
    BYTE** towers=*(BYTE***)(pve+92);
    for(DWORD i=0;i<value.objectiveCount;++i){BYTE* tower=towers[i]?*(BYTE**)(towers[i]+20):nullptr;if(!tower)return false;
        *(LONG*)(tower+520)=value.objectives[i].hp;*(LONG*)(tower+524)=value.objectives[i].maximum;
    }
    *(float*)(visible+396)=value.commandClock;*(float*)(visible+404)=value.waveClock;
    for(int i=0;i<8;++i)((void (__thiscall*)(void*,const DWORD*))(battleCore+0x12130))(pve+16+i*4,&continuation.encoded[i]);
    const DWORD counterOffsets[]={48,52,60,64,68};
    for(int i=0;i<5;++i)*(DWORD*)(pve+counterOffsets[i])=continuation.counters[i];
    // Native rows own byte arrays at +16. Rebuild with the retail allocator;
    // copying row storage would transfer another process's heap pointers.
    ((void (__thiscall*)(void*))(battleCore+0x838c0))(config+180);
    if(continuation.waveCount)((void (__thiscall*)(void*,DWORD))(battleCore+0x83960))(config+180,continuation.waveCount);
    BYTE* nativeWaves=*(BYTE**)(config+180);
    for(DWORD i=0;i<continuation.waveCount;++i){const auto& row=waves[i];
        BYTE* native=nativeWaves+i*reborn::CooperativeContinuation::nativeWaveBytes;
        memcpy(native,&row,16);*(DWORD*)(native+32)=row.amount;memcpy(native+36,row.flags,sizeof(row.flags));
        struct { const BYTE* data;DWORD capacity,length; } view={waveParameters[i],row.parameterBytes,row.parameterBytes};
        ((void* (__thiscall*)(void*,const void*))(battleCore+0x13f90))(native+16,&view);
    }
    *(DWORD*)(config+188)=continuation.waveCount;
    *(DWORD*)(battleCore+0x1994f8)=continuation.spawned;*(float*)(battleCore+0x1994fc)=continuation.spawnDelay;
    battleCore[0x17dc47]=(BYTE)continuation.spawnReady;
    cooperativeNpcSequence=value.npcHealthSequence;
    fprintf(logfile,"Cooperative checkpoint restored seat=%d npcs=%lu objectives=%lu clock=%.3f\n",localProfile.pvpSeat,value.npcCount,value.objectiveCount,value.commandClock);fflush(logfile);
    return true;
}
static void publishCooperativeCheckpoint(BYTE* authority){
    if(localProfile.mode!=6 || !pvpTransport.isAuthority() || nativeMatchEnded || battleRestoring)return;
    static DWORD next=0;if(GetTickCount()-next<100)return;next=GetTickCount();
    reborn::lan::BattleCheckpointHeader header={};
    if(pvpTransport.checkpointDemand(header) && header.seats){std::vector<BYTE> bytes;
        if(!encodeCooperativeCheckpoint(authority,bytes) || !pvpTransport.submitCheckpoint(header,bytes))pvpTransportFailed=true;
    }else{
        static DWORD lastSave=0;static bool announced=false;
        if(GetTickCount()-lastSave>=250){lastSave=GetTickCount();std::vector<BYTE> bytes;
            if(encodeCooperativeCheckpoint(authority,bytes) && pvpTransport.saveAuthorityCheckpoint(bytes) && !announced){
                announced=true;fprintf(logfile,"Cooperative authority checkpoint active seat=%d bytes=%u\n",localProfile.pvpSeat,(unsigned)bytes.size());fflush(logfile);
            }
        }
    }
}
static bool updateCooperativeRecovery(BYTE* visible,BYTE* authority,BYTE* logic){
    static DWORD lastPoll=0;static bool paused=false;
    if(GetTickCount()-lastPoll<(paused?25u:100u))return paused;
    lastPoll=GetTickCount();reborn::lan::BattleRole role={};
    if(!pvpTransport.role(role)){pvpTransportFailed=true;return false;}
    if(role.authority!=battleAuthoritySeat){
        if(hasBotMatch || sharedBattle)botController.reset();
        memset(pendingHumanSpawnSnaps,0,sizeof(pendingHumanSpawnSnaps));
        battleAuthoritySeat=role.authority;
        *(DWORD*)(battleSystem+3124)=role.authority;battleSystem[3132]=pvpTransport.isAuthority();
        *(DWORD*)(logic+72)=role.authority;
        for(BYTE* manager:{visible,authority})*(DWORD*)(manager+604)=role.authority;
        authority[601]=pvpTransport.isAuthority();
        fprintf(logfile,"Cooperative native authority changed seat=%d authority=%lu retired=%lu\n",localProfile.pvpSeat,role.authority,role.retired);fflush(logfile);
    }
    paused=role.barrier!=0;battleRestoring=paused;
    if(role.restore){
        reborn::lan::BattleCheckpointHeader header={};std::vector<BYTE> state;
        if(!pvpTransport.readCheckpoint(header,state) || state.empty() || !restoreCooperativeCheckpoint(visible,state,true) ||
           !restoreCooperativeCheckpoint(authority,state,true) || !pvpTransport.acknowledgeCheckpoint(header.generation)){
            fprintf(logfile,"Cooperative authority restoration failed\n");fflush(logfile);pvpTransportFailed=true;return false;
        }
        cooperativeNpcHealth.clear();
        memset(pendingHumanSpawnSnaps,0,sizeof(pendingHumanSpawnSnaps));
        if(hasBotMatch || sharedBattle)botController.reset();
        fprintf(logfile,"Cooperative handoff restored seat=%d generation=%llu\n",localProfile.pvpSeat,header.generation);fflush(logfile);
    }
    if(!paused && !pvpTransport.isAuthority()){
        reborn::lan::BattleCheckpointHeader header={};std::vector<BYTE> state;
        if(!pvpTransport.readAuthorityCheckpoint(header,state)){pvpTransportFailed=true;return false;}
        if(!state.empty() && pvpTransport.claimAuthority(header.generation)){
            paused=battleRestoring=true;
            fprintf(logfile,"Cooperative authority claimed seat=%d generation=%llu\n",localProfile.pvpSeat,header.generation);fflush(logfile);
        }
    }
    return paused;
}
static NativePosition worldPosition(BYTE* node) {
    NativePosition result={};
    if(!node)return result;
    auto table=*(void***)node;
    ((NativePosition* (__thiscall*)(void*,NativePosition*))table[116/4])(node,&result);
    return result;
}
struct PalaceLabel { BYTE* node;NativePosition anchor;bool city; };
static PalaceLabel palaceLabels[24]={};
static int palaceLabelCount=0;
static void createPalaceLabels(BYTE* system,BYTE* gm,BYTE* ui) {
    if(!system || !gm || !ui || localProfile.mode!=6 || localProfile.scene!=1 || *(int*)(gm+280)!=33)return;
    BYTE* scene=*(BYTE**)(system+20);
    BYTE* font=*(BYTE**)(ui+208);
    if(!scene || !font)return;
    const wchar_t* names[]={L"白羊宫",L"金牛宫",L"双子宫",L"巨蟹宫",L"狮子宫",L"处女宫",L"天秤宫",L"天蝎宫",L"射手宫",L"摩羯宫",L"水瓶宫",L"双鱼宫"};
    const int cityIndices[]={0,1,2,3,4,5,6,7,8,15,16,17};
    BYTE** portals=*(BYTE***)(gm+272);if(!portals)return;
    auto table=*(void***)scene;
    // ISceneManager::addTextSceneNode uses the same packed GBK font codes as
    // the retail UI. Scene ownership releases these nodes on match shutdown.
    auto addText=(BYTE* (__thiscall*)(void*,void*,const void*,DWORD,void*,const NativePosition*,int))table[124/4];
    for(int i=0;i<12 && palaceLabelCount<24;++i)for(int side=0;side<2 && palaceLabelCount<24;++side) {
        BYTE* portal=portals[side?21+i:cityIndices[i]];
        if(!portal)continue;
        NativePosition anchor=worldPosition(portal),position=anchor;
        position.y+=side?4.0f:6.2f;
        char encoded[32]={};
        if(!WideCharToMultiByte(936,0,names[i],-1,encoded,sizeof(encoded),nullptr,nullptr))continue;
        DWORD text[4]={};
        ((void (__thiscall*)(void*,const char*))(battleCore+0x12750))(text,encoded);
        BYTE* node=addText(scene,font,(void*)text[0],0xffffe8a0,nullptr,&position,-1);
        ((void (__thiscall*)(void*))(battleCore+0x124e0))(text);
        if(node)palaceLabels[palaceLabelCount++]={node,anchor,side==0};
    }
    fprintf(logfile,"Palace labels created=%d\n",palaceLabelCount);fflush(logfile);
}
static void updatePalaceLabels(BYTE* gm) {
    if(!palaceLabelCount || !gm)return;
    BYTE* player=*(BYTE**)(gm+28+(sharedBattle?localProfile.pvpSeat*4:0));if(!player)return;
    BYTE* wrapper=*(BYTE**)(player+172);if(!wrapper)return;
    BYTE* node=*(BYTE**)(wrapper+4);if(!node)return;
    NativePosition position=worldPosition(node);
    for(int i=0;i<palaceLabelCount;++i) {
        const auto& label=palaceLabels[i];
        float dx=position.x-label.anchor.x,dz=position.z-label.anchor.z;
        float radius=label.city?48.0f:85.0f;
        bool visible=dx*dx+dz*dz<radius*radius && fabsf(position.y-label.anchor.y)<24.0f;
        auto table=*(void***)label.node;
        ((void (__thiscall*)(void*,bool))table[44/4])(label.node,visible);
    }
}
static void showNativeMessage(BYTE* ui,const wchar_t* text) {
    // Retail strings store packed GBK character codes, not UTF-16. 12750
    // accepts CP936 bytes and packs each double-byte character for its font.
    char encoded[512]={};BOOL substituted=FALSE;
    if(!WideCharToMultiByte(936,WC_NO_BEST_FIT_CHARS,text,-1,encoded,sizeof(encoded),nullptr,&substituted) || substituted)return;
    DWORD value[4]={};
    ((void (__thiscall*)(void*,const char*))(battleCore+0x12750))(value,encoded);
    ((void (__thiscall*)(void*,void*))(battleCore+0xc0d60))(ui,value);
    ((void (__thiscall*)(void*))(battleCore+0x124e0))(value);
}
static void updatePalaceAlerts(BYTE* gm,BYTE* ui) {
    static DWORD checked=0,lastMessage=0;
    static int previousHP[14]={};static bool active[14]={};
    DWORD now=GetTickCount();if(now-checked<1000)return;checked=now;
    if(!gm || !ui || *(int*)(gm+364)!=1 || *(int*)(gm+392)!=0)return;
    BYTE* pve=*(BYTE**)(gm+24);if(!pve || *(int*)(pve+100)!=14)return;
    BYTE** towers=*(BYTE***)(pve+92);BYTE** monsters=*(BYTE***)(pve+72);
    if(!towers || !monsters)return;
    int monsterCount=*(int*)(pve+80);
    if(monsterCount<0 || monsterCount>512)return;
    const wchar_t* names[]={L"雅典娜神像",L"白羊宫",L"金牛宫",L"双子宫",L"双子宫",L"巨蟹宫",L"狮子宫",L"处女宫",L"天秤宫",L"天蝎宫",L"射手宫",L"摩羯宫",L"水瓶宫",L"双鱼宫"};
    bool present[14]={};
    for(int i=0;i<monsterCount;++i) {
        if(!monsters[i])continue;
        BYTE* unit=*(BYTE**)(monsters[i]+20);if(!unit)continue;
        int* hpCell=*(int**)(unit+136);if(!hpCell || (~*hpCell)<=0)continue;
        BYTE* unitNode=*(BYTE**)(unit+4);if(!unitNode)continue;
        auto pos=worldPosition(unitNode);float closest=1.0e12f;int palace=-1;
        for(int j=0;j<14;++j) {
            if(!towers[j])continue;
            BYTE* towerNode=*(BYTE**)(towers[j]+20);if(!towerNode)continue;
            auto tower=worldPosition(towerNode);
            float dx=tower.x-pos.x,dz=tower.z-pos.z,d=dx*dx+dz*dz;
            if(d<closest) { closest=d;palace=j; }
        }
        if(palace>=0)present[palace]=true;
    }
    for(int i=0;i<14;++i) {
        if(!towers[i])continue;
        BYTE* tower=*(BYTE**)(towers[i]+20);if(!tower)continue;
        int hp=*(int*)(tower+520);
        bool hit=previousHP[i]>0 && hp>0 && hp<previousHP[i];previousHP[i]=hp;
        if((present[i] && !active[i]) || (hit && now-lastMessage>15000)) {
            wchar_t message[128];swprintf_s(message,L"%s正在遭到怪物进攻，请前往防守。",names[i]);
            showNativeMessage(ui,message);lastMessage=now;
            fprintf(logfile,"PvE palace alert index=%d hp=%d\n",i,hp);fflush(logfile);
        }
        if(present[i])active[i]=true;
        else if(!hit)active[i]=false;
    }
}
static void logline(const char* text) {
    if(!logfile)return;
    fprintf(logfile, "%lu %s\n", GetTickCount(), text);
    fflush(logfile);
}
static void __cdecl onCrtAbortSignal(int sig) {
    if (logfile) {
        fprintf(logfile, "CRT_ABORT signal=%d pid=%lu\n", sig, GetCurrentProcessId());
        fflush(logfile);
    }
    _exit(3);
}
static void __cdecl onCrtPurecall() {
    if (logfile) {
        fprintf(logfile, "CRT_PURECALL pid=%lu\n", GetCurrentProcessId());
        fflush(logfile);
    }
    _exit(3);
}
static void __cdecl onCrtInvalidParameter(const wchar_t* expr, const wchar_t* func, const wchar_t* file, unsigned int line, uintptr_t) {
    if (logfile) {
        fprintf(logfile, "CRT_INVALID_PARAMETER pid=%lu line=%u expr=%ls func=%ls file=%ls\n",
            GetCurrentProcessId(), line, expr ? expr : L"<null>", func ? func : L"<null>", file ? file : L"<null>");
        fflush(logfile);
    }
    _exit(3);
}
static void installNonBlockingCrtGuards(bool includeMsvcr80) {
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    signal(SIGABRT, onCrtAbortSignal);
    _set_purecall_handler(onCrtPurecall);
    _set_invalid_parameter_handler(onCrtInvalidParameter);
    if (includeMsvcr80) {
        if (HMODULE msvcr80 = GetModuleHandleA("MSVCR80.dll")) {
            using SetAbortFn = unsigned int (__cdecl*)(unsigned int, unsigned int);
            using PurecallFn = void (__cdecl*)(void (__cdecl*)());
            using InvalidParamFn = void (__cdecl*)(void (__cdecl*)(const wchar_t*, const wchar_t*, const wchar_t*, unsigned int, uintptr_t));
            if (auto fn = (SetAbortFn)GetProcAddress(msvcr80, "_set_abort_behavior")) fn(0, 3u);
            if (auto fn = (PurecallFn)GetProcAddress(msvcr80, "_set_purecall_handler")) fn(onCrtPurecall);
            if (auto fn = (InvalidParamFn)GetProcAddress(msvcr80, "_set_invalid_parameter_handler")) fn(onCrtInvalidParameter);
        }
    }
}

static LONG WINAPI crashed(EXCEPTION_POINTERS* info) {
    HMODULE mod = nullptr;
    char name[MAX_PATH] = "<unknown>";
    auto address = info->ExceptionRecord->ExceptionAddress;
    DWORD rva = 0;
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            (const char*)address, &mod) && mod) {
        if (!GetModuleFileNameA(mod, name, MAX_PATH)) strcpy_s(name, "<unknown>");
        rva = (DWORD)((BYTE*)address - (BYTE*)mod);
    }
    if (logfile) {
        fprintf(logfile, "EXCEPTION %08lx at %p module=%s rva=%08lx\n", info->ExceptionRecord->ExceptionCode,
            address, name, rva);
        fprintf(logfile, "EAX=%08lx EBX=%08lx ECX=%08lx EDX=%08lx ESI=%08lx EDI=%08lx ESP=%08lx EBP=%08lx\n",
            info->ContextRecord->Eax, info->ContextRecord->Ebx, info->ContextRecord->Ecx,
            info->ContextRecord->Edx, info->ContextRecord->Esi, info->ContextRecord->Edi,
            info->ContextRecord->Esp, info->ContextRecord->Ebp);
        fflush(logfile);
    }
    if(writeCrashDump) {
        wchar_t path[160];swprintf_s(path,L"offline_dev/analysis/crash-match-%lu-%llu.dmp",GetCurrentProcessId(),GetTickCount64());
        HANDLE dump=CreateFileW(path,GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(dump!=INVALID_HANDLE_VALUE) {
            MINIDUMP_EXCEPTION_INFORMATION exception={GetCurrentThreadId(),info,FALSE};
            BOOL saved=writeCrashDump(GetCurrentProcess(),GetCurrentProcessId(),dump,MiniDumpNormal,&exception,nullptr,nullptr);
            CloseHandle(dump);if(logfile){fprintf(logfile,"Crash dump saved=%d pid=%lu\n",saved,GetCurrentProcessId());fflush(logfile);}
        }
    }
    return EXCEPTION_EXECUTE_HANDLER;
}

#include "native_player_pose.h"
#include "pvp_lifecycle_qa.h"

int WINAPI WinMain(HINSTANCE instance, HINSTANCE, LPSTR, int show) {
#if defined(REBORN_WINDOW_ISOLATION_QA) || defined(REBORN_PAGE_QA) || defined(REBORN_LOCAL_PVP_QA) || defined(REBORN_GUNPLAY_QA) || defined(REBORN_SPREAD_HOST_QA)
    installQaIsolation();
#endif
    SetProcessDPIAware();
    SetCurrentDirectoryW(reborn::rootPath().c_str());
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    int cleanupExit=0;
    if(client_temp::runCleanup(argc,argv,cleanupExit)){if(argv)LocalFree(argv);return cleanupExit;}
    bool match = argv && argc >= 2 && !wcscmp(argv[1], L"--match");
    battleRestoring=false;
    struct ParentHandle {HANDLE value=nullptr;~ParentHandle(){if(value)CloseHandle(value);}} lobbyParent;
    if(match)for(int i=3;i<argc;++i){
        if(!wcscmp(argv[i],L"--reenter"))battleRestoring=true;
        else if(!wcscmp(argv[i],L"--lobby-parent") && i+1<argc){
            wchar_t* end=nullptr;unsigned long pid=wcstoul(argv[++i],&end,10);
            if(!pid || !end || *end || lobbyParent.value){LocalFree(argv);return 11;}
            lobbyParent.value=OpenProcess(SYNCHRONIZE,FALSE,pid);
            if(!lobbyParent.value){LocalFree(argv);return 11;}
        }else{LocalFree(argv);return 8;}
    }
    std::wstring profileFile = match && argc >= 3 ? argv[2] : L"";
    reborn::lan::HostProcess lanHost;
    bool lanArgsOk=true;
#ifdef REBORN_DIRECT_ENTRY
    bool menuMode=argv && argc>=2 && !wcscmp(argv[1],L"--lan-menu");
#else
    bool menuMode=argv && (argc==1 || (argc>=2 && !wcscmp(argv[1],L"--lan-menu")));
#endif
    reborn::lan::MenuSelection menuSelection;
    if(menuMode){
        if(argc!=1 && argc!=2){if(argv)LocalFree(argv);MessageBoxW(nullptr,L"图形联机入口不接受额外参数。",gameTitle,MB_OK|MB_ICONERROR);return 8;}
        reborn::lan::Menu menu;
        if(!menu.show(instance,menuSelection)){if(argv)LocalFree(argv);return 0;}
    }
    const wchar_t* lanError=L"局域网启动失败。房主：--lan-host [端口]；加入：--lan-join IPv4:端口。请检查地址、端口占用及 PatrixLanServer.exe。";
    if((menuMode && menuSelection.host) || (argv && argc>=2 && !wcscmp(argv[1],L"--lan-host"))){
        wchar_t* end=nullptr;unsigned long port=argc>=3?wcstoul(argv[2],&end,10):31415;
        if(menuMode)port=menuSelection.port;
        lanArgsOk=argc<=3 && (!end || !*end) && port>0 && port<=65535 && lanHost.start(reborn::rootPath(),(unsigned)port);
    }else if((menuMode && !menuSelection.offline) || (argv && argc>=2 && !wcscmp(argv[1],L"--lan-join"))){
        lanArgsOk=menuMode || argc==3;
        if(lanArgsOk){SetEnvironmentVariableW(L"REBORN_LAN_ENDPOINT",menuMode?menuSelection.endpoint.c_str():argv[2]);sockaddr_in address={};lanArgsOk=reborn::lan::endpoint(address);
            if(lanArgsOk){reborn::lan::Connection probe;lanArgsOk=probe.connectTo(sizeof(reborn::pvp::Lobby),sizeof(reborn::pvp::Result),reborn::pvp::version);
                lanError=L"无法连接局域网房主或版本不兼容。请确认房主游戏已打开、双方版本一致，并检查 IPv4、端口和 Windows 防火墙。";}}
    }
    if (argv) LocalFree(argv);
    if(!lanArgsOk){MessageBoxW(nullptr,lanError,gameTitle,MB_OK|MB_ICONERROR);return 8;}
    (void)instance;
    (void)show;
    if(!match) {
        if(!verifyModule(L"Game.exe","816d3213dd374c0763e169616977091f9a36da5780a54e10bdcfa620a4d1d855")) {
            MessageBoxW(nullptr,L"Game.exe 缺失或版本不匹配。",gameTitle,MB_OK|MB_ICONERROR); return 2;
        }
        DWORD clientExit=0;
        if(launchOriginalClient(&clientExit)) return (int)clientExit;
        MessageBoxW(nullptr,L"原生客户端启动失败，请检查 RebornNative.dll 和 offline_dev 目录是否完整。",gameTitle,MB_OK|MB_ICONERROR); return 3;
    }
    if (!profileFile.empty() && !reborn::loadProfile(profileFile, localProfile)) {
        MessageBoxW(nullptr, L"无法读取本地角色存档，请从大厅重新进入对局。", gameTitle, MB_OK | MB_ICONERROR);
        return 1;
    }
    matchProfilePath=profileFile;
    sharedBattle=!localProfile.pvpSession.empty();
    localSeat0RoleId=localProfile.settlementOwner?localProfile.settlementOwner:1u;
    botRosterPlan=reborn::bots::buildRosterPlan(localProfile.mode,sharedBattle?localProfile.pvpMask:1u,localProfile.botTargetPlayers);
    hasBotMatch=botRosterPlan.botCount>0;
    soloCleanPvP=!sharedBattle && !hasBotMatch && localProfile.mode!=6 && reborn::bots::isBotSupportedMode(localProfile.mode);
#ifdef REBORN_GUNPLAY_QA
    {char qaRetailText[8]={};if(localProfile.mode==0 && GetEnvironmentVariableA("REBORN_GUNPLAY_RETAIL_SOLO",qaRetailText,sizeof(qaRetailText)))soloCleanPvP=false;}
#endif
    BYTE receipt[32]={},reentry[32]={};
    bool hasReceipt=sharedBattle && !localProfile.receiptToken.empty();
    bool hasReentry=sharedBattle && localProfile.mode==6 && !localProfile.reentryToken.empty();
    if(sharedBattle && (!reborn::pvp::sharedMode(localProfile.mode) || (hasReceipt && !reborn::battleReceiptBytes(localProfile,receipt)) ||
       (hasReentry && !reborn::battleReentryBytes(localProfile,reentry)) ||
       !pvpTransport.open(localProfile.pvpSession,localProfile.pvpSeat,localProfile.pvpMask,hasReceipt?&receipt:nullptr,hasReentry?&reentry:nullptr,battleRestoring)))return 5;
    struct PvpTransportGuard {
        bool active = false;
        void release() { active = false; }
        ~PvpTransportGuard() { if (active) pvpTransport.close(); }
    } pvpTransportGuard{sharedBattle};
    if (!verifyModule()) {
        MessageBoxW(nullptr, L"patrix_md.dll 缺失或版本不匹配。此启动器需要原版 08061301 游戏文件。", gameTitle, MB_OK | MB_ICONERROR);
        return 2;
    }
    CreateDirectoryA("offline_dev", nullptr);
    CreateDirectoryA("offline_dev\\analysis", nullptr);
    char matchLog[128]="offline_dev/analysis/offline-host.log";
    if(sharedBattle)sprintf_s(matchLog,"offline_dev/analysis/pvp-host-%lu.log",GetCurrentProcessId());
    for (int attempt = 0; attempt < 5 && !logfile; ++attempt) {
        logfile = _fsopen(matchLog, "w", _SH_DENYNO);
        if (!logfile && attempt < 4) Sleep(20);
    }
    if (!logfile) {
        MessageBoxW(nullptr, L"无法创建对局日志文件 offline_dev/analysis/offline-host.log，请检查游戏目录写入权限。", gameTitle, MB_OK | MB_ICONERROR);
        return 1;
    }
    auto closeMatchLog = []() {
        if (logfile) {
            FILE* f = logfile;
            logfile = nullptr;
            fclose(f);
        }
    };
    struct MatchLogGuard {
        decltype(closeMatchLog)& close;
        ~MatchLogGuard() { close(); }
    } matchLogGuard{closeMatchLog};
    HMODULE dbghelp=LoadLibraryW(L"dbghelp.dll");
    if(dbghelp)writeCrashDump=(decltype(writeCrashDump))GetProcAddress(dbghelp,"MiniDumpWriteDump");
    SetUnhandledExceptionFilter(crashed);
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    installNonBlockingCrtGuards(false);
    earlyTitleStopEvent=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    earlyTitleStopping=0;
    earlyTitleThread=CreateThread(nullptr,0,maintainEarlyTitle,nullptr,0,nullptr);
    logline("Loading original game module");
    creationHook=SetWindowsHookExW(WH_CBT,titleOnCreate,nullptr,GetCurrentThreadId());
    EarlyTitleMaintenanceGuard earlyTitleGuard;
    HMODULE module = LoadLibraryA("patrix_md.dll");
    if (!module) {
        fprintf(logfile, "LoadLibrary failed: %lu\n", GetLastError());
        MessageBoxW(nullptr, L"无法加载原版游戏核心或依赖文件，请检查游戏目录是否完整。", gameTitle, MB_OK | MB_ICONERROR);
        closeMatchLog();
        return 2;
    }
    installNonBlockingCrtGuards(true);
    fprintf(logfile,"IME TSF compatibility constructors=%d matchLayoutSites=%d\n",
        reborn::restoreModernIme(),reborn::stabilizeMatchImeLayout((BYTE*)module));fflush(logfile);
    installDx9Compatibility(logfile,true);
    Dx9CompatibilityGuard dx9CompatGuard;
    // Ensure all global engine patch objects restore deterministically before WinMain
    // exits (including early error returns), never during CRT atexit after DLL unload.
    struct MatchPatchCleanupGuard {
        ~MatchPatchCleanupGuard() {
            reborn::LoadingArtwork::stop();
            pveBotFireFix.restore();
            hudLayoutFix.restore();
            meleeHitFix.restore();
            scopeMaskFix.restore();
            loadingScreenFix.restore();
            reborn::solo::spread.restore();
            reborn::solo::tickOrder.restore();
            pveHitSelfFilterFix.restore();
            soundLoadingFix.restore();
        }
    } matchPatchCleanupGuard;
    if(!reborn::guardRendererFailure(module,logfile)){closeMatchLog();return 2;}
    installQaIsolation();
    battleCore=(BYTE*)module;
#ifdef REBORN_GUNPLAY_QA
    if(!gunCoverageInstallIdentity()){logline("QA NPC identity hook verification failed");closeMatchLog();return 8;}
#endif
    if(!pveHitSelfFilterFix.install(battleCore,logfile)){logline("PVE hit self-filter verification failed");closeMatchLog();return 8;}
    if(!scopeMaskFix.install(battleCore,logfile)){logline("Scope mask engine verification failed");closeMatchLog();return 8;}
    if(!hudLayoutFix.install(battleCore,logfile)){logline("HUD layout fix engine verification failed");closeMatchLog();return 8;}
    if(!meleeHitFix.install(battleCore,logfile)){logline("Melee hit fix engine verification failed");closeMatchLog();return 8;}
    if(!nativePvpDeathFix.install(battleCore)){logline("Native PVP death engine verification failed");closeMatchLog();return 8;}
    if(!installMatchEnhancements(battleCore)){logline("Enhancement entry version mismatch");return 8;}
    if(sharedBattle || hasBotMatch || soloCleanPvP){redirectBattleCall(battleCore+0xed250,(void*)createPvPPlayers);}
    auto init = (bool (__cdecl*)(HWND, int))GetProcAddress(module, "gameInit");
    auto enter = (void (__cdecl*)(const char*, int, int, int, int, int))GetProcAddress(module, "gameEnterGame");
    auto run = (bool (__cdecl*)())GetProcAddress(module, "gameRun");
    auto nativeDestroy = (void (__cdecl*)())GetProcAddress(module, "gameDestroy");
    if (!init || !enter || !run || !nativeDestroy) return 3;
    auto destroy = [nativeDestroy]() {
        reborn::LoadingArtwork::stop();
        pveBotFireFix.restore(logfile);
        hudLayoutFix.restore();
        meleeHitFix.restore();
        scopeMaskFix.restore();
        fullscreenMatchWindow.detach();
        if (titleWindow && originalMatchWindowProc && IsWindow(titleWindow) &&
            (WNDPROC)GetWindowLongPtrW(titleWindow, GWLP_WNDPROC) == matchWindowProc) {
            SetWindowLongPtrW(titleWindow, GWLP_WNDPROC, (LONG_PTR)originalMatchWindowProc);
            originalMatchWindowProc = nullptr;
        }
        nativeDestroy();
    };
    restrictBindings(module);
    restrictBindings(GetModuleHandleA("Network_md.dll"));
    // IDA 9.4: sub_100EF920 copies this flag into CGameManager+0x257.
    // False selects the existing local map/player/logic branch.
    *((BYTE*)module + 0x185c9c) = 0;
    logline("gameInit(NULL,0)");
    logLoadPhase("before-init");
    auto display=reborn::loadDisplay();
    matchFullscreen=nativeFullscreenRequested();
    if(matchFullscreen){
        MONITORINFO info={sizeof(info)};
        if(GetMonitorInfoW(MonitorFromPoint(POINT{0,0},MONITOR_DEFAULTTOPRIMARY),&info)){
            display.width=info.rcMonitor.right-info.rcMonitor.left;
            display.height=info.rcMonitor.bottom-info.rcMonitor.top;
        }
    }
    bool legacyPacing=false;
    int pacingMaxFps=display.maxFps;
    bool pacingVsync=display.vsync!=0;
#ifdef REBORN_GUNPLAY_QA
    char qaSize[32]={};int qaWidth=0,qaHeight=0;
    if(GetEnvironmentVariableA("REBORN_GUNPLAY_SIZE",qaSize,sizeof(qaSize)) && sscanf_s(qaSize,"%dx%d",&qaWidth,&qaHeight)==2 && reborn::validDisplay(qaWidth,qaHeight)) {display.width=qaWidth;display.height=qaHeight;}
    char qaLegacy[8]={};if(GetEnvironmentVariableA("REBORN_QA_LEGACY_PACING",qaLegacy,sizeof(qaLegacy)) && qaLegacy[0]=='1')legacyPacing=true;
    char qaMaxFps[16]={};if(GetEnvironmentVariableA("REBORN_QA_MAX_FPS",qaMaxFps,sizeof(qaMaxFps)))pacingMaxFps=atoi(qaMaxFps);
    char qaVsync[8]={};if(GetEnvironmentVariableA("REBORN_QA_VSYNC",qaVsync,sizeof(qaVsync)))pacingVsync=qaVsync[0]=='1';
#endif
    const int monitorRefreshHz=reborn::pacing::detectMonitorRefreshHz();
    const int targetFps=legacyPacing?0:reborn::pacing::resolveTargetFps(pacingMaxFps,monitorRefreshHz);
    applyNativeUiScale(display.height,logfile);
    bool loadingFixEnabled=true;
#ifdef REBORN_MOVEMENT_QA
    {char control[2]={};if(GetEnvironmentVariableA("REBORN_QA_LOADING_CONTROL",control,sizeof(control)))loadingFixEnabled=false;}
#endif
    if(loadingFixEnabled && !loadingScreenFix.install((BYTE*)module,(DWORD)display.width,(DWORD)display.height,logfile)){
        logline("Loading screen repair engine verification failed");closeMatchLog();return 8;
    }
    reborn::LoadingArtworkSession loadingArtworkSession(logfile,loadingFixEnabled);
    DWORD oldWidth=*(DWORD*)((BYTE*)module+0xc36c1),oldHeight=*(DWORD*)((BYTE*)module+0xc36c8);
    // gameInit embeds 1024x768 in its device creation call; game.ini is unused.
    writeCode((BYTE*)module+0xc36c1,(BYTE*)&display.width,4);
    writeCode((BYTE*)module+0xc36c8,(BYTE*)&display.height,4);
    bool initOk=false;
    {
        reborn::pacing::GameInitVsyncPatch vsyncPatch((BYTE*)module,legacyPacing || pacingVsync,logfile);
        initOk=init(nullptr, 0);
    }
    if (!initOk) {
        writeCode((BYTE*)module+0xc36c1,(BYTE*)&oldWidth,4);
        writeCode((BYTE*)module+0xc36c8,(BYTE*)&oldHeight,4);
        stopEarlyTitleMaintenance();
        logline("Initialization failed");
        // Failed native initialization deletes its application object while
        // leaving window callbacks pointing at it. Detach those callbacks
        // before an error dialog pumps any pending messages.
        EnumThreadWindows(GetCurrentThreadId(),[](HWND window,LPARAM)->BOOL {
            wchar_t type[64]={};GetClassNameW(window,type,_countof(type));
            if(!wcscmp(type,L"MyWindow") || !wcscmp(type,L"MyTitleWindow")) {
                SetWindowLongPtrW(window,GWLP_WNDPROC,(LONG_PTR)DefWindowProcW);
                SetWindowLongPtrW(window,GWLP_USERDATA,0);DestroyWindow(window);
            }
            return TRUE;
        },0);
        MessageBoxW(nullptr, L"游戏初始化失败，请查看 offline_dev/analysis/offline-host.log。", gameTitle, MB_OK | MB_ICONERROR);
        closeMatchLog();
        return 4;
    }
    writeCode((BYTE*)module+0xc36c1,(BYTE*)&oldWidth,4);
    logLoadPhase("device-ready");
    writeCode((BYTE*)module+0xc36c8,(BYTE*)&oldHeight,4);
    fprintf(logfile,"Display client=%dx%d %s\n",display.width,display.height,matchFullscreen?"fullscreen":"framed window");
    setGameTitle(*(BYTE**)((BYTE*)module + 0x19c92c));
    stopEarlyTitleMaintenance();
    *(int*)((BYTE*)module + 0x19ccc0) = localProfile.mode;
    *(int*)((BYTE*)module + 0x19ccc4) = localProfile.scene;
    *(int*)((BYTE*)module + 0x19ccc8) = localProfile.difficulty;
    *(DWORD*)((BYTE*)module + 0x19cccc) = localProfile.avatar;
    for (int i = 0; i < 4; ++i) *(int*)((BYTE*)module + 0x19cca8 + 4 * i) = localProfile.weapons[i];
    if(localProfile.mode==6) {
        // Retail local inventory creates instance 1000 (teleporter, type 81)
        // and 1001 (repair tool, type 82), but its last two equipped slots are 0.
        *(int*)((BYTE*)module+0x19ccb8)=1000;
        *(int*)((BYTE*)module+0x19ccbc)=1001;
    }
    fprintf(logfile, "Loadout %d %d %d %d\n", localProfile.weapons[0], localProfile.weapons[1], localProfile.weapons[2], localProfile.weapons[3]);
    *((BYTE*)module + 0x19cca0) = 1;
    int configuredMode = *(int*)((BYTE*)module + 0x19ccc0);
    // The retail constructor hard-codes PvE (6), while the retained local entry
    // loads a configured map without assigning its game type. Set it for both managers.
    DWORD originalMode = *(DWORD*)((BYTE*)module + 0x14e64);
    writeCode((BYTE*)module + 0x14e64, (BYTE*)&configuredMode, sizeof(configuredMode));
    // Filter only the built-in inventory enumeration; all other item conversions
    // retain their original meaning. Instance IDs remain the original table indices.
    weaponItemId = (decltype(weaponItemId))((BYTE*)module + 0x90a70);
    // Mode 3 builds its own inventory from trainingstageN.bin in the native
    // player constructor. Account aliases do not exist in that inventory.
    if(localProfile.mode!=3)for(DWORD item:localProfile.equippedItems)if(item)retailLoadout=true;
    if(sharedBattle)retailLoadout=true;
#ifdef REBORN_GUNPLAY_QA
    char originalIndex[8]={};if(GetEnvironmentVariableA("REBORN_GUNPLAY_ORIGINAL_INDEX",originalIndex,sizeof(originalIndex)))retailLoadout=false;
#endif
    if(retailLoadout) {
        // Unit creation uses a separate node-template table, bypassing the
        // item-ID converter. Reserved inventory indices must alias that table
        // too, otherwise 200..207 instantiate NPC missiles and stings.
        for(int index=200;index<(sharedBattle?200+reborn::maxPvpPlayers*4:204);++index) {
            DWORD item=sharedBattle?localProfile.pvpItems[(index-200)/4][(index-200)%4]:localProfile.equippedItems[index-200];
            if(!item)continue;
            const DWORD templateItem=nativeWeaponTemplateItem(item);
            int source=-1;for(int candidate=0;candidate<200;++candidate)if((DWORD)weaponItemId(candidate)==templateItem){source=candidate;break;}
            if(source<0){fprintf(logfile,"Unsupported equipped weapon item=%lu index=%d\n",item,index);fflush(logfile);destroy();closeMatchLog();return 7;}
            DWORD node=*(DWORD*)((BYTE*)module+0x138ea8+source*4);
            writeCode((BYTE*)module+0x138ea8+index*4,(BYTE*)&node,4);
            fprintf(logfile,"Weapon template index=%d source=%d item=%lu node=%s\n",index,source,item,(const char*)node);
            if(templateItem!=item)fprintf(logfile,"Weapon template alias item=%lu sourceItem=%lu nativeIndex=%d\n",item,templateItem,source);
        }
        // Reserve four unused local inventory indices. The native converter's
        // other indices, including PvE tools 81/82, keep their original meaning.
        const DWORD offsets[]={0x90a70,0x911f0};
        void* replacements[]={(void*)equippedWeaponItemId,(void*)equippedWeaponSlot};
        void* originals[2]={};
        for(int i=0;i<2;++i) {
            BYTE* target=(BYTE*)module+offsets[i];
            BYTE* stub=(BYTE*)VirtualAlloc(nullptr,14,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE);
            if(!stub){for(int j=0;j<i;++j)if(originals[j])VirtualFree(originals[j],0,MEM_RELEASE);destroy();closeMatchLog();return 2;}
            memcpy(stub,target,9);stub[9]=0xe9;*(DWORD*)(stub+10)=(DWORD)((target+9)-(stub+14));
            FlushInstructionCache(GetCurrentProcess(),stub,14);
            originals[i]=stub;
        }
        weaponItemId=(decltype(weaponItemId))originals[0];weaponSlot=(decltype(weaponSlot))originals[1];
        for(int i=0;i<2;++i) redirectBattleCall((BYTE*)module+offsets[i],replacements[i]);
        for(int i=0;i<4;++i) {
            localProfile.weapons[i]=200+(sharedBattle?localProfile.pvpSeat*4:0)+i;
            *(int*)((BYTE*)module+0x19cca8+i*4)=localProfile.weapons[i];
        }
        fprintf(logfile,"Retail equipment %lu %lu %lu %lu\n",localProfile.equippedItems[0],localProfile.equippedItems[1],localProfile.equippedItems[2],localProfile.equippedItems[3]);
    }
    BYTE originalCatalogCall[5], catalogCall[5] = {0xe8};
    BYTE* catalogTarget = (BYTE*)module + 0x2d4e8;
    memcpy(originalCatalogCall, catalogTarget, 5);
    *(DWORD*)(catalogCall + 1) = (DWORD)((BYTE*)ownedWeaponItemId - (catalogTarget + 5));
    writeCode(catalogTarget, catalogCall, 5);
    // The legacy local path starts a round before constructing its logic manager.
    // Defer just that call until enterGame has finished constructing both managers.
    BYTE earlyStart[9];
    memcpy(earlyStart, (BYTE*)module + 0xefdca, sizeof(earlyStart));
    const BYTE deferred[9] = {0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90,0x90};
    writeCode((BYTE*)module + 0xefdca, deferred, sizeof(deferred));
    // The retained entry also adds a second human named target1 for testing.
    // PvE, training and clean authority PvP skip that dummy target.
    BYTE testTarget[5];memcpy(testTarget,(BYTE*)module+0xed33c,5);
    if(localProfile.mode==6 || localProfile.mode==3 || sharedBattle || hasBotMatch || soloCleanPvP) {
        const BYTE skipTarget[5]={0x83,0xc4,0x0c,0x90,0x90};
        writeCode((BYTE*)module+0xed33c,skipTarget,5);
    }
    logline("gameEnterGame: local branch");
    if(!verifyModule(L"ell_md.dll","a239f8dd7d6669d7639a38e99485809c154b0d88ebe33de67c5494b865808591") ||
       !soundLoadingFix.install((BYTE*)GetModuleHandleW(L"ell_md.dll"),logfile)){
        logline("Sound loading optimization engine verification failed");destroy();closeMatchLog();return 8;
    }
    if(localProfile.mode==6 && localProfile.difficulty==0 && !sharedBattle && !hasBotMatch) {
        // Keep the easy-mode assistance through the retail level-up calculation
        // (23160), instead of having the first upgrade reset HP/AP to half.
        const DWORD tables[]={0x135464,0x1354a0,0x1354dc};
        for(int table=0;table<3;++table)for(int level=1;level<15;++level) {
            BYTE* entry=(BYTE*)module+tables[table]+level*4;
            DWORD value=*(DWORD*)entry;
            value=table==0?(value*3)/2:value*2;
            writeCode(entry,(BYTE*)&value,sizeof(value));
        }
    }
    enter("127.0.0.1", 0, 0, 0, 0, 0);
    logLoadPhase("visible-ready");
    writeCode((BYTE*)module+0xed33c,testTarget,5);
    writeCode((BYTE*)module + 0xefdca, earlyStart, sizeof(earlyStart));
    // Keep ownership filtering until the authoritative players are constructed.
    writeCode((BYTE*)module + 0x14e64, (BYTE*)&originalMode, sizeof(originalMode));
    auto system = *(void**)((BYTE*)module + 0x19c92c);
    battleSystem=(BYTE*)system;
    setGameTitle((BYTE*)system);
    // The retained local entry never marks the lobby handshake complete, so the
    // base frame loop otherwise connects to TCP and exits after 30 seconds.
    *((BYTE*)system + 6) = 1;
    *((BYTE*)system + 733) = 0;
    auto gm = *(BYTE**)((BYTE*)system + 0xe80);
    // The offline entry constructs its simulation after loading the visible map.
    // Give that second manager the same mode/scene pair before starting a round.
    auto logic=*(BYTE**)((BYTE*)system+3148);
    auto logicGM=logic?*(BYTE**)(logic+4):nullptr;
#ifdef REBORN_GUNPLAY_QA
    char qaRetailText[8]={};bool qaRetailSolo=localProfile.mode==0 && GetEnvironmentVariableA("REBORN_GUNPLAY_RETAIL_SOLO",qaRetailText,sizeof(qaRetailText));
#endif
    const bool useAuthorityPvP=sharedBattle || hasBotMatch || soloCleanPvP;
    if(logicGM && localProfile.mode!=6 && !useAuthorityPvP) {
        *(int*)(logicGM+360)=localProfile.mode;
        ((bool (__thiscall*)(void*,int,int,int))((BYTE*)module+0x19bc0))(logicGM,localProfile.scene,localProfile.mode,localProfile.difficulty);
        logline("Loaded the authoritative simulation map");
    }
    int nameLength=WideCharToMultiByte(CP_ACP,0,localProfile.name.c_str(),-1,nullptr,0,nullptr,nullptr);
    std::string playerName(nameLength,'\0');
    WideCharToMultiByte(CP_ACP,0,localProfile.name.c_str(),-1,playerName.data(),nameLength,nullptr,nullptr);
    if(logicGM && localProfile.mode==6 && !sharedBattle && !hasBotMatch) {
        // Retail host setup (100ED4CB..100ED530): initialize the simulation with
        // the real player records and a one-player local topology, not only a map.
        BYTE* base=(BYTE*)module;
        BYTE* record=(BYTE*)system+796;
        *(DWORD*)record=0;record[4]=0;record[5]=0;
        *(DWORD*)(record+8)=localProfile.avatar;
        auto nativeAssign=*(void (__thiscall**)(void*,const char*))(base+0x1321b8);
        nativeAssign(record+16,playerName.c_str());
        for(int i=0;i<4;++i) {
            *(int*)(record+44+i*4)=localProfile.weapons[i];
            *(int*)(record+60+i*4)=localProfile.weapons[i];
        }
        *(int*)((BYTE*)system+784)=0;
        *(int*)((BYTE*)system+788)=1;
        *(int*)((BYTE*)system+792)=1;
        *(int*)((BYTE*)system+3100)=0;
        *(int*)((BYTE*)system+3124)=0;
        *((BYTE*)system+3132)=1;
        DWORD topology[513];
        ((void (__thiscall*)(void*))(base+0x129d0))(topology);
        topology[0]=0;
        // The debug entry leaves these uninitialized. Native client projectiles
        // report PvE hits only when their shooter matches the local seat.
        *(int*)(gm+604)=0;
        *(int*)(gm+608)=0;
        memcpy(gm+612,topology,sizeof(topology));
        using InitializeLogic=char (__thiscall*)(void*,int,int,int,void*,int,int,int,int,int,int,void*);
        ((InitializeLogic)(base+0xb3130))(logic,0,1,1,record,localProfile.scene,localProfile.mode,localProfile.difficulty,0,0,0,topology);
        fprintf(logfile,"PvE simulation active=%u state=%d host=%d local=%d player=%p\n",
            logic[48],*(int*)(logic+24),*(int*)(logic+72),*(int*)(logic+76),*(void**)(logicGM+28));
        fflush(logfile);
    }
#ifdef REBORN_GUNPLAY_QA
    if(logicGM && qaRetailSolo) {
        BYTE* record=(BYTE*)system+796;
        auto nativeAssign=*(void (__thiscall**)(void*,const char*))(battleCore+0x1321b8);
        for(int seat=0;seat<2;++seat){BYTE* row=record+seat*144;*(DWORD*)row=seat;row[4]=(BYTE)seat;row[5]=(BYTE)seat;*(DWORD*)(row+8)=localProfile.avatar;nativeAssign(row+16,seat?"target1":playerName.c_str());for(int slot=0;slot<4;++slot){*(int*)(row+44+slot*4)=localProfile.weapons[slot];*(int*)(row+60+slot*4)=localProfile.weapons[slot];}}
        *(int*)((BYTE*)system+784)=0;*(int*)((BYTE*)system+788)=3;*(int*)((BYTE*)system+792)=3;
        *(int*)((BYTE*)system+3100)=0;*(int*)((BYTE*)system+3124)=0;*((BYTE*)system+3132)=1;
        DWORD topology[513];((void (__thiscall*)(void*))(battleCore+0x129d0))(topology);topology[0]=0;topology[1]=2;topology[33]=1;
        *(int*)(gm+604)=0;*(int*)(gm+608)=0;memcpy(gm+612,topology,sizeof(topology));
        using InitLogic=char (__thiscall*)(void*,int,int,int,void*,int,int,int,int,int,int,void*);
        ((InitLogic)(battleCore+0xb3130))(logic,0,3,3,record,localProfile.scene,localProfile.mode,localProfile.difficulty,0,0,0,topology);
        redirectBattleCall(battleCore+0xb5130,(void*)localAuthorityBroadcast);redirectBattleCall(battleCore+0xb5100,(void*)localAuthoritySend);redirectBattleCall(battleCore+0xb6ad0,(void*)localAuthoritySendPeers);redirectBattleCall(battleCore+0xa2b60,(void*)localPlayerSend);
        fprintf(logfile,"GUNPLAY fixture retail solo initialized; two original player records, no remote client\n");
    }
#endif
    auto assignName=(void (__thiscall*)(void*,const char*))((BYTE*)module+0x146f0);
    for(BYTE* manager:{gm,logicGM}) {
        if(!manager)continue;
        if(useAuthorityPvP)continue;
        BYTE* role=*(BYTE**)(manager+28);
        if(role && *(BYTE**)(role+56))assignName(*(BYTE**)(role+56)+12,playerName.c_str());
    }
    fprintf(logfile,"Character avatar=%lu nameBytes=%d\n",localProfile.avatar,nameLength-1);
    *((BYTE*)module + 0x185c9c) = 0;
    gm[599] = 0;
    // Restore the core's built-in offline inventory; these are weapon-table indices.
    *((BYTE*)module + 0x19cca0) = 1;
    int scene = *(int*)((BYTE*)module + 0x19ccc4);
    int mode = *(int*)((BYTE*)module + 0x19ccc0);
    int difficulty = *(int*)((BYTE*)module + 0x19ccc8);
    fprintf(logfile, "Local configuration scene=%d mode=%d difficulty=%d\n", scene, mode, difficulty);
    fprintf(logfile, "Map name=%s\n", *(char**)(gm + 376));
    fflush(logfile);
    logline("Starting local round after player construction");
    if(useAuthorityPvP && logicGM) {
        battleCore=(BYTE*)module;battleSystem=(BYTE*)system;
        const int localSeat=sharedBattle?localProfile.pvpSeat:0;
        const DWORD humanMask=sharedBattle?localProfile.pvpMask:1u;
        const DWORD fullMask=hasBotMatch?botRosterPlan.fullMask:humanMask;
        *(int*)((BYTE*)system+784)=0;*(int*)((BYTE*)system+788)=(int)fullMask;*(int*)((BYTE*)system+792)=(int)fullMask;
        *(int*)((BYTE*)system+3100)=localSeat;*(int*)((BYTE*)system+3124)=0;
        *((BYTE*)system+3132)=localSeat==0;
        DWORD topology[513];((void (__thiscall*)(void*))(battleCore+0x129d0))(topology);
        topology[0]=localSeat;
        // All active seats have a direct local link. An empty retail topology means
        // unknown RTT (65535 ms), delaying host movement/actions for a minute.
        for(int i=0;i<reborn::bots::kMaxMatchPlayers;++i)if(fullMask&(1u<<i))topology[1+i*32]=fullMask&~(1u<<i);
        *(int*)(gm+604)=0;*(int*)(gm+608)=localSeat;memcpy(gm+612,topology,sizeof(topology));
        *(BYTE*)(gm+0x170)=(BYTE)localProfile.itemMode;
        loadingScreenFix.refresh(true);
        using InitLogic=char (__thiscall*)(void*,int,int,int,void*,int,int,int,int,int,int,void*);
        ((InitLogic)(battleCore+0xb3130))(logic,0,(int)fullMask,(int)fullMask,(BYTE*)system+796,localProfile.scene,localProfile.mode,localProfile.difficulty,localProfile.itemMode,0,localSeat,topology);
        logLoadPhase("authority-ready");
        loadingScreenFix.refresh(false);
        // The retained debug initializer equips every seat from one global
        // array. Apply each member's own native inventory to both managers.
        for(BYTE* manager:{gm,logicGM})for(int seat=0;seat<reborn::bots::kMaxMatchPlayers;++seat) {
            if(!(fullMask&(1u<<seat)))continue;
            BYTE* player=*(BYTE**)(manager+28+seat*4);if(!player)continue;
            if(humanMask&(1u<<seat)) {
                if(retailLoadout)normalizeMatchInventory(battleCore,player,seat);
            } else {
                equipBotWeapons(battleCore,player,seat);
            }
            loadingScreenFix.refresh(false);
        }
        logLoadPhase("inventories-ready");
        if(!installPlayerPoseRepair(gm,logicGM,reborn::bots::kMaxMatchPlayers)){logline("Player pose repair engine verification failed");if(sharedBattle)pvpTransport.close();destroy();closeMatchLog();return 7;}
        logLoadPhase("poses-ready");
        redirectBattleCall(battleCore+0xb5130,(void*)localAuthorityBroadcast);
        redirectBattleCall(battleCore+0xb5100,(void*)localAuthoritySend);
        redirectBattleCall(battleCore+0xb6ad0,(void*)localAuthoritySendPeers);
        redirectBattleCall(battleCore+0xa2b60,(void*)localPlayerSend);
        if(sharedBattle) {
            // Loading is a barrier: no shots or simulation ticks before both maps exist.
            pvpTransport.ready();DWORD waitStart=GetTickCount();
            while(!pvpTransport.peerReady() && GetTickCount()-waitStart<60000) {
                loadingScreenFix.refresh(false);Sleep(10);
            }
            if(!pvpTransport.peerReady()){logline("PvP peer load timed out");pvpTransport.close();destroy();closeMatchLog();return 6;}
        }
        fprintf(logfile,"PvP initialized seat=%d host=0 mask=0x%lX humans=0x%lX bots=%d itemMode=%d scene=%d\n",
            localSeat,(unsigned long)fullMask,(unsigned long)humanMask,botRosterPlan.botCount,localProfile.itemMode,localProfile.scene);fflush(logfile);
    }
    if(!useAuthorityPvP && retailLoadout)for(BYTE* manager:{gm,logicGM})if(manager)normalizeMatchInventory(battleCore,*(BYTE**)(manager+28),0);
    if(!useAuthorityPvP && localProfile.mode==6 && logicGM) {
        if(!installPlayerPoseRepair(gm,logicGM,reborn::bots::kMaxMatchPlayers))logline("Solo PVE pose repair skipped");
    }
    writeCode(catalogTarget, originalCatalogCall, 5);
    // Native NewRoom OverCondition indices correspond to 10/15/20 minutes.
    // Apply after both managers have completed initialization; PvE/training
    // keep their mode-specific completion rules.
    if(reborn::applyRoomDuration(localProfile,gm,logicGM)) {
        fprintf(logfile,"Room OverCondition=%d duration=%.0f seconds\n",localProfile.overCondition,*(float*)(gm+400));
        fflush(logfile);
    }
    if(localProfile.mode==6 && logicGM) {
        battleCore=(BYTE*)module;battleSystem=(BYTE*)system;
        // Keep the retail command serialization and handlers, delivering both
        // directions in-process instead of sending to an absent online server.
        redirectBattleCall(battleCore+0xb5130,(void*)localAuthorityBroadcast);
        redirectBattleCall(battleCore+0xb5100,(void*)localAuthoritySend);
        redirectBattleCall(battleCore+0xb6ad0,(void*)localAuthoritySendPeers);
        BYTE xpCall[5]={0xe8};
        *(DWORD*)(xpCall+1)=(DWORD)((BYTE*)localExperienceMessage-(battleCore+0xb1d32+5));
        writeCode(battleCore+0xb1d32,xpCall,sizeof(xpCall));
        redirectBattleCall(battleCore+0x296a0,(void*)advanceExperience);
        redirectBattleCall(battleCore+0xa2b60,(void*)localPlayerSend);
        if(sharedBattle && localProfile.pvpSeat>0) {
            // The offline loop never flushes the guest queue at CC3D0.
            // All native actions using this queue, including movement, must
            // reach the reliable relay, not only CC730's NPC hit call.
            bool relayNativeInput=true;
#ifdef REBORN_LOCAL_PVP_QA
            char disabled[2];relayNativeInput=!GetEnvironmentVariableA("REBORN_QA_DISABLE_COOPERATIVE_INPUT",disabled,2);
#endif
            const BYTE expected[]={0x83,0xb9,0x40,0x0c,0x00,0x00,0x00};
            const BYTE movement[]={0x57,0x8b,0xf9,0x83,0xbf,0x40,0x0c,0x00,0x00,0x00};
            if(memcmp(battleCore+0xcc3d0,expected,sizeof(expected)) || memcmp(battleCore+0xcc350,movement,sizeof(movement))) {
                logline("Cooperative native input queue engine verification failed");pvpTransport.close();destroy();closeMatchLog();return 9;
            }
            if(relayNativeInput){
                redirectBattleCall(battleCore+0xcc3d0,(void*)localPlayerSend);
                // E6E37 sends ordinary native walking to the separate
                // CC350 coalescing queue, also unflushed by the offline loop.
                redirectBattleCall(battleCore+0xcc350,(void*)localPlayerSend);
                logline("Cooperative native input queue connected to reliable relay");
            }else{
                BYTE* submit=battleCore+0xcc82d;
                if(submit[0]!=0xe8 || submit+5+*(int*)(submit+1)!=battleCore+0xcc3d0){pvpTransport.close();destroy();closeMatchLog();return 9;}
                BYTE call[5]={0xe8};*(DWORD*)(call+1)=(DWORD)((BYTE*)localPlayerSend-(submit+5));writeCode(submit,call,sizeof(call));
            }
            logline("Cooperative native NPC hit submission connected to reliable relay");
        }
        // Preserve the native T action, range, half-second preparation and map
        // destinations; only correct the stale visibility query for native UI.
        redirectBattleCall(battleCore+0xc0fe0,(void*)visibleNativeDepot);
    }
    if(localProfile.mode==3 && !sharedBattle) {
        BYTE* teleportCall=battleCore+0x18547;
        const BYTE retailTeleport[]={0xe8,0xb4,0xb8,0xff,0xff};
        if(!memcmp(teleportCall,retailTeleport,sizeof(retailTeleport))) {
            BYTE call[5]={0xe8};
            *(int32_t*)(call+1)=(int32_t)((BYTE*)finishLocalTrainingTeleport-(teleportCall+sizeof(call)));
            writeCode(teleportCall,call,sizeof(call));
        }
        // CTrainingNode sends 2006 here after calculating the course grade.
        // Other senders (actions, equipment and effects) retain retail dispatch.
        BYTE* finishCall=battleCore+0x8f3c6;
        const BYTE retailCall[]={0xe8,0x95,0x37,0x01,0x00};
        if(!memcmp(finishCall,retailCall,sizeof(retailCall))) {
            *(int*)((BYTE*)system+3100)=0;
            *(int*)((BYTE*)system+3124)=0;
            BYTE call[5]={0xe8};
            *(int32_t*)(call+1)=(int32_t)((BYTE*)localTrainingSend-(finishCall+sizeof(call)));
            writeCode(finishCall,call,sizeof(call));
            logline("Training completion call installed at RVA 8f3c6");
        }
    }
    if((localProfile.mode==6 || useAuthorityPvP) && logicGM) {
        // Capture the native single/multi-player calculation, preserving its UI.
        for(DWORD offset:{0xdec00u,0xdec15u,0xdec2au}) {
            BYTE call[5]={0xe8};*(DWORD*)(call+1)=(DWORD)((BYTE*)localResultMessage-(battleCore+offset+5));
            writeCode(battleCore+offset,call,sizeof(call));
        }
    }
    if(useAuthorityPvP) {
        // Retail's shared result panel reads gold under the XP label and vice
        // versa. Correct only the two draw operands, retaining role/reward data.
        BYTE goldLoad[]={0x8b,0x82,0x84,0,0,0},xpLoad[]={0x8b,0x82,0x80,0,0,0};
        DWORD xpDraw=0x563af,goldDraw=0x565c1;
        if(localProfile.mode==6){xpDraw=0x50081;goldDraw=0x50090;goldLoad[1]=0x91;xpLoad[1]=0x88;}
        if(!memcmp(battleCore+xpDraw,goldLoad,sizeof(goldLoad)) && !memcmp(battleCore+goldDraw,xpLoad,sizeof(xpLoad))) {
            BYTE xp=0x80,gold=0x84;writeCode(battleCore+xpDraw+2,&xp,1);writeCode(battleCore+goldDraw+2,&gold,1);
        }
    }
    auto start = (int (__thiscall*)(void*, bool))((BYTE*)module + 0xec070);
    start(system, false);
    configureSoloEasy((BYTE*)module,gm);
    configureSoloEasy((BYTE*)module,logicGM);
    // Retail GameManager::Update (19CD0) owns the five-second ready period.
    // Keep its timer at zero so native input, HUD and simulation agree on start.
    *(float*)(gm + 528) = 0.0f;
    if((localProfile.mode==6 || useAuthorityPvP) && logicGM) {
        // All local peers/bots are already ready. Avoid the network-only initial
        // transition calling beginRound again and leaving the authority in state 4.
        *(int*)(logic+24)=2;
        *(float*)(logicGM+528)=0.0f;
        *(int*)(logicGM+392)=1;
    }
#ifdef REBORN_GUNPLAY_QA
    if(qaRetailSolo && logicGM){*(int*)(logic+24)=2;*(float*)(logicGM+528)=10.0f;}
#endif
    // Complete the local tail of enterGame (100EFE89..100EFEBB).
    *(int*)((BYTE*)system + 788) = useAuthorityPvP?(int)(hasBotMatch?botRosterPlan.fullMask:(sharedBattle?localProfile.pvpMask:1u)):(localProfile.mode==6?1:3);
    auto filesystem = *(void**)((BYTE*)system + 16);
    auto filesystemVtable = *(void***)filesystem;
    ((void (__thiscall*)(void*))filesystemVtable[92 / 4])(filesystem);
    *((BYTE*)system + 138) = 0;
    auto ui = *(void**)((BYTE*)system + 3728);
    ((void (__thiscall*)(void*, int))((BYTE*)module + 0xc2710))(ui, 0);
    // Reset the debug entry's depot animation and hide its parent through the
    // native panel switch above. Reopening only shows that parent, so keep the
    // depot child visible/enabled for the normal in-game toggle.
    void* depot=*(void**)((BYTE*)ui+112);auto depotTable=*(void***)depot;
    ((void (__thiscall*)(void*))((BYTE*)module+0x49f70))(depot);
    ((void (__thiscall*)(void*,int))depotTable[44/4])(depot,1);
    ((void (__thiscall*)(void*,int))depotTable[52/4])(depot,1);
    ((void (__thiscall*)(void*))((BYTE*)module+0xc0c00))(ui);
    createPalaceLabels((BYTE*)system,gm,(BYTE*)ui);
    // Use retail's player camera and its native half-second hold / one-second
    // full-screen opening fade (E4620 -> C0CF0), during the ready period.
    ((void (__thiscall*)(void*))((BYTE*)module + 0xe3260))(system);
    ((void (__thiscall*)(void*,float,float))((BYTE*)module + 0xc0cf0))(ui,0.5f,1.0f);
    // Beginning the round replaces the visible primary weapon instance.
    const DWORD enhanceHumanMask=sharedBattle?localProfile.pvpMask:1u;
    for(BYTE* manager:{gm,logicGM})if(manager)for(int seat=0;seat<(sharedBattle?reborn::maxPvpPlayers:1);++seat)
        if((enhanceHumanMask&(1u<<seat)))if(BYTE* player=*(BYTE**)(manager+28+seat*4))enhanceApplyWeapons(player);
    if((localProfile.mode==6 || useAuthorityPvP) && logicGM) {
        // The debug local client suppresses authoritative fire/action commands.
        // Both managers now exist, so enable the retail host input path.
        gm[599]=1;
        // Preserve the native PvE preparation and first-wave schedule as well.
    }
    if((hasBotMatch || sharedBattle) && logicGM && (!sharedBattle || pvpTransport.isAuthority())) {
        botController.setHumanSpawnCallback(publishHumanSpawnSnap);
        botController.init(battleCore,logic,logicGM,gm,botRosterPlan,localProfile.mode,localProfile.itemMode,logfile);
        if(sharedBattle && !pvpTransport.flush())pvpTransportFailed=true;
    }
#ifdef REBORN_GUNPLAY_QA
    if(qaRetailSolo && logicGM)gm[599]=1;
#endif
#ifndef REBORN_GUNPLAY_QA
    if(!sharedBattle && (localProfile.mode==6 || hasBotMatch || soloCleanPvP) && logicGM){
        if(!reborn::solo::tickOrder.install(battleCore,logic)){logline("Solo tick order engine verification failed");destroy();closeMatchLog();return 9;}
        logline("Solo input and authority tick order aligned; native delta retained");
        if(!reborn::solo::spread.install(battleCore)){logline("Solo spread engine verification failed");reborn::solo::tickOrder.restore();destroy();closeMatchLog();return 9;}
        logline("Solo shotgun pellets matched to local prediction; native count, ammo and damage retained");
    }
#endif
#if defined(REBORN_LOCAL_PVP_QA) || defined(REBORN_GUNPLAY_QA)
    if(!installPveQaAssistance()){logline("Invalid QA PVE assistance setting");destroy();closeMatchLog();return 9;}
    tickPveQaAssistance(gm,logicGM);
#endif
#ifdef REBORN_LOCAL_PVP_QA
    if(!cooperativeQaInstall(gm,logicGM)){cooperativeQaRestore();destroy();closeMatchLog();return 9;}
#endif
    const bool restoredFromCheckpoint=battleRestoring;
    if(battleRestoring){
        reborn::lan::BattleCheckpointHeader header={};std::vector<BYTE> bytes;DWORD begin=GetTickCount();
        while(GetTickCount()-begin<15000){
            if(!pvpTransport.readCheckpoint(header,bytes))break;
            if(!bytes.empty())break;
            Sleep(50);
        }
        if(bytes.empty() || !restoreCooperativeCheckpoint(gm,bytes) || !restoreCooperativeCheckpoint(logicGM,bytes) ||
           !pvpTransport.acknowledgeCheckpoint(header.generation)){
            logline("Cooperative checkpoint restoration failed");pvpTransport.close();destroy();closeMatchLog();return 10;
        }
        *(float*)(logicGM+396)=*(float*)(gm+396);*(float*)(logicGM+404)=*(float*)(gm+404);
        battleRestoring=false;
    }
    reborn::pacing::TimerPeriodGuard timerPeriod(legacyPacing?0u:1u);
    reborn::pacing::HybridPacer framePacer;
    reborn::pacing::HighResDeltaPatch highResDelta;
    reborn::pacing::NonBlockingRunPatch nonBlockingRun;
    reborn::pacing::EllipsoidHighRefreshPatch ellipsoidHighRefresh;
    bool coarseLimiterDisabled=false;
    bool highResDeltaActive=false;
    bool nonBlockingRunActive=false;
    bool ellipsoidFixEnabled=true;
#ifdef REBORN_MOVEMENT_QA
    {char control[2]={};if(GetEnvironmentVariableA("REBORN_QA_ELLIPSOID_CONTROL",control,sizeof(control)))ellipsoidFixEnabled=false;}
#endif
    const bool ellipsoidFixActive=ellipsoidFixEnabled && ellipsoidHighRefresh.install(GetModuleHandleA("ell_md.dll"),logfile);
    if(ellipsoidFixEnabled && !ellipsoidFixActive){logline("Movement substep engine verification failed");destroy();closeMatchLog();return 8;}
    if(!legacyPacing) {
        coarseLimiterDisabled=reborn::pacing::HighResDeltaPatch::disableCoarseLimiter((BYTE*)module,(BYTE*)system,logfile);
        highResDeltaActive=highResDelta.install((BYTE*)module,targetFps,logfile);
        nonBlockingRunActive=nonBlockingRun.install((BYTE*)module,(BYTE*)system,logfile);
        framePacer.configure(targetFps);
    }
    fprintf(logfile,"Frame pacing mode=%s targetFps=%d monitorHz=%d vsync=%d coarseDisabled=%d highResDt=%d nonBlockingRun=%d ellipsoidFix=%d timer1ms=%d\n",
        legacyPacing?"legacy":"high-refresh",targetFps,monitorRefreshHz,(legacyPacing || pacingVsync)?1:0,
        coarseLimiterDisabled?1:0,highResDeltaActive?1:0,nonBlockingRunActive?1:0,ellipsoidFixActive?1:0,timerPeriod.active()?1:0);
    if(sharedBattle && !pvpTransport.isAuthority() && !restoredFromCheckpoint) {
        const DWORD expectedInitMask=hasBotMatch?botRosterPlan.fullMask:localProfile.pvpMask;
        const DWORD syncBegin=GetTickCount();
        while((receivedInitialSpawnMask&expectedInitMask)!=expectedInitMask &&
              !pvpTransportFailed && pvpTransport.healthy() && GetTickCount()-syncBegin<1500) {
            receivePvPCommands();
            loadingScreenFix.refresh(false);
            Sleep(5);
        }
        fprintf(logfile,"Initial LAN spawn barrier mask=0x%lX expected=0x%lX elapsedMs=%lu\n",
            (unsigned long)receivedInitialSpawnMask,(unsigned long)expectedInitMask,(unsigned long)(GetTickCount()-syncBegin));
        fflush(logfile);
    }
    loadingScreenFix.logSummary(logfile);
    soundLoadingFix.finishLoading();
    reborn::LoadingArtwork::stop(logfile);
    soundLoadingFix.logSummary(logfile);
    logLoadPhase("battle-ready");
    fprintf(logfile, "Local state=%d logic=%p\n", *(int*)((BYTE*)system + 780), *(void**)((BYTE*)system + 3148));
    logline("Entering frame loop");
#ifdef REBORN_MOVEMENT_QA
    {char verify[2]={};if(GetEnvironmentVariableA("REBORN_QA_AUDIO_VERIFY",verify,sizeof(verify)) && !soundLoadingFix.verifyNativeQa(logfile)){
        logline("Native audio QA failed");destroy();soundLoadingFix.logSummary(logfile);soundLoadingFix.restore();closeMatchLog();return 9;
    }}
#endif
    unsigned long frames = 0;
    reborn::BotVisibleMotionFix botVisibleMotion;
    if(!botVisibleMotion.install((BYTE*)module,gm,hasBotMatch?botRosterPlan.botMask:0u,logfile,
                                 sharedBattle && !pvpTransport.isAuthority())){
        logline("Bot visible movement engine verification failed");destroy();closeMatchLog();return 8;
    }
    if(localProfile.mode==6 && hasBotMatch && !pveBotFireFix.install(battleCore,battleSystem,gm,botRosterPlan.botMask,logfile)){
        logline("PVE bot fire engine verification failed");botVisibleMotion.restore();destroy();closeMatchLog();return 8;
    }
#ifdef REBORN_MOVEMENT_QA
    qaMovementInBattle=true;
    reborn::MovementQa movementQa;
    if(!movementQa.install((BYTE*)system)){
        logline("Movement QA input install failed");
        botVisibleMotion.restore();
        ellipsoidHighRefresh.restore();
        nonBlockingRun.restore();
        highResDelta.restore();
        loadingScreenFix.restore();
        destroy();closeMatchLog();return 9;
    }
    LARGE_INTEGER movementFreq={};QueryPerformanceFrequency(&movementFreq);
    fprintf(logfile,"MOVEMENT_QA frequency=%lld inputOnly=1 fullRateOffscreen=1\n",movementFreq.QuadPart);fflush(logfile);
#endif
#ifdef REBORN_GUNPLAY_QA
    LARGE_INTEGER frameFrequency={},previousFrameCounter={};
    ULONGLONG frameIntervals[256]={};unsigned frameIntervalCount=0;
    ULONGLONG runUsSamples[64]={},preDtUsSamples[64]={},dtToInUsSamples[64]={},inToEndUsSamples[64]={},postRunUsSamples[64]={},paceUsSamples[64]={};unsigned breakdownCount=0;
    ULONGLONG inputLatenciesUs[32]={};unsigned inputLatencyCount=0;
    QueryPerformanceFrequency(&frameFrequency);
#endif
    DWORD titleCheck = GetTickCount();
#ifdef REBORN_LOCAL_PVP_QA
    DWORD qaPveStart=GetTickCount();bool qaPveReported=false;
#endif
#ifdef REBORN_PROGRESSION_QA
    DWORD qaStart=GetTickCount(),qaSettlementAt=0;bool qaXP=false,qaCap=false;
    BYTE* xpTarget=(BYTE*)module+0x2b980;
    BYTE* xpStub=(BYTE*)VirtualAlloc(nullptr,18,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE);
    memcpy(xpStub,xpTarget,13);xpStub[13]=0xe9;*(DWORD*)(xpStub+14)=(DWORD)((xpTarget+13)-(xpStub+18));
    qaOriginalXP=(decltype(qaOriginalXP))xpStub;redirectBattleCall(xpTarget,(void*)qaPlayerXP);
#endif
    bool lobbyGone=false;
    ULONGLONG lastLanPollMs=0,lastLanHealthMs=0;
    bool lanHealthyCached=true;
    for(;;) {
        if(!legacyPacing)framePacer.beginFrame();
        if(matchFullscreen)fullscreenMatchWindow.synchronize();
#ifdef REBORN_GUNPLAY_QA
        LARGE_INTEGER frameCounter={};QueryPerformanceCounter(&frameCounter);
        if(previousFrameCounter.QuadPart && frameFrequency.QuadPart>0 && frameIntervalCount<_countof(frameIntervals)) {
            frameIntervals[frameIntervalCount++]=(ULONGLONG)(frameCounter.QuadPart-previousFrameCounter.QuadPart);
            if(frameIntervalCount==_countof(frameIntervals)) {
                ULONGLONG ordered[_countof(frameIntervals)];memcpy(ordered,frameIntervals,sizeof(ordered));
                std::sort(ordered,ordered+_countof(ordered));
                const unsigned long long minUs=(unsigned long long)(ordered[0]*1000000ULL/frameFrequency.QuadPart);
                const unsigned long long p50Us=(unsigned long long)(ordered[127]*1000000ULL/frameFrequency.QuadPart);
                const unsigned long long p95Us=(unsigned long long)(ordered[242]*1000000ULL/frameFrequency.QuadPart);
                const unsigned long long p99Us=(unsigned long long)(ordered[253]*1000000ULL/frameFrequency.QuadPart);
                const unsigned long long maxUs=(unsigned long long)(ordered[255]*1000000ULL/frameFrequency.QuadPart);
                const double effFps=p50Us?(1000000.0/(double)p50Us):0.0;
                fprintf(logfile,"QA_FRAME_INTERVALS count=%u qpcHz=%lld min_us=%llu p50_us=%llu p95_us=%llu p99_us=%llu max_us=%llu fps=%.2f dt_samples=%llu dt_last_us=%llu\n",
                    frameIntervalCount,frameFrequency.QuadPart,minUs,p50Us,p95Us,p99Us,maxUs,effFps,
                    highResDelta.samples(),highResDelta.lastUs());fflush(logfile);
            }
        }
        previousFrameCounter=frameCounter;
#endif
        if(lobbyParent.value && WaitForSingleObject(lobbyParent.value,0)==WAIT_OBJECT_0){
            lobbyGone=true;logline("Cooperative lobby parent exited; detach battle for process recovery");break;
        }
        if(sharedBattle && hasReentry && !nativeMatchEnded && updateCooperativeRecovery(gm,logicGM,logic)){
            MSG message;while(PeekMessageW(&message,nullptr,0,0,PM_REMOVE)){TranslateMessage(&message);DispatchMessageW(&message);}
#ifdef REBORN_LOCAL_PVP_QA
            cooperativeQaTick(gm,logicGM);
#endif
            Sleep(5);continue;
        }
#if defined(REBORN_LOCAL_PVP_QA) || defined(REBORN_GUNPLAY_QA)
        tickPveQaAssistance(gm,logicGM);
#endif
#ifdef REBORN_GUNPLAY_QA
        LARGE_INTEGER preRunQpc={};QueryPerformanceCounter(&preRunQpc);
#endif
        if(pvpTransportFailed || !run())break;
        nativePvpDeathFix.update(gm);
#ifdef REBORN_GUNPLAY_QA
        LARGE_INTEGER postRunQpc={};QueryPerformanceCounter(&postRunQpc);
        if(qaPendingInputQpc && frameFrequency.QuadPart>0) {
            const ULONGLONG latUs=(ULONGLONG)((postRunQpc.QuadPart-qaPendingInputQpc)*1000000ULL/frameFrequency.QuadPart);
            if(inputLatencyCount<_countof(inputLatenciesUs))inputLatenciesUs[inputLatencyCount++]=latUs;
            BYTE* player=gm?*(BYTE**)(gm+28):nullptr;
            fprintf(logfile,"QA_INPUT_LATENCY phase=%d input_to_present_us=%llu yaw=%.3f pitch=%.3f\n",
                qaPendingInputPhase,(unsigned long long)latUs,
                player?*(float*)(player+296):0.0f,player?*(float*)(player+292):0.0f);
            fflush(logfile);
            qaPendingInputQpc=0;qaPendingInputPhase=-1;
        }
        if(gunplayQaInventory(gm,logicGM))break;
#endif
#ifdef REBORN_PAGE_QA
        qaEnhanceLifecycle(gm,logicGM);
        qaNativeStatus(gm,logicGM);
#endif
#ifdef REBORN_LOCAL_PVP_QA
        if(localProfile.mode==6 && !qaPveReported && GetTickCount()-qaPveStart>12000) {
            qaPveReported=true;
            BYTE* visiblePve=*(BYTE**)(gm+24);BYTE* authorityPve=logicGM?*(BYTE**)(logicGM+24):nullptr;
            BYTE* player=*(BYTE**)(gm+28);BYTE* unit=player?*(BYTE**)(player+172):nullptr;
            BYTE* weapon=unit?*(BYTE**)(unit+144):nullptr;
            fprintf(logfile,"QA PvE scene=%d visibleMonsters=%lu authorityMonsters=%lu weapon=%lu\n",localProfile.scene,visiblePve?*(DWORD*)(visiblePve+80):0,authorityPve?*(DWORD*)(authorityPve+80):0,weapon?*(DWORD*)(weapon+888):0xffffffff);fflush(logfile);
        }
#endif
#ifdef REBORN_MOVEMENT_QA
        // Read the frame just presented, before the next 30 Hz bot packet.
        if(movementQa.sample(gm,logicGM,hasBotMatch?botRosterPlan.fullMask:1u,frames,highResDelta.lastUs()))break;
#endif
        if(sharedBattle || hasBotMatch) {
            reborn::bots::flushPendingVisibleSpawnSnaps(battleCore,gm,pendingHumanSpawnSnaps,GetTickCount(),logfile);
        }
        if((hasBotMatch || sharedBattle) && (!sharedBattle || pvpTransport.isAuthority())) {
            botController.setHumanSpawnCallback(publishHumanSpawnSnap);
            if(!botController.active())botController.init(battleCore,logic,logicGM,gm,botRosterPlan,localProfile.mode,localProfile.itemMode,logfile);
            botController.tick(nativeMatchEnded);
        }
        if(sharedBattle) {
            if(!pvpTransport.flush())pvpTransportFailed=true;
            const ULONGLONG netNow=GetTickCount64();
            if(pvpTransport.hasPending() || netNow-lastLanPollMs>=12) {
                receivePvPCommands();
                botVisibleMotion.setRemoteSnapshots(!pvpTransport.isAuthority(),logfile);
                lastLanPollMs=netNow;
            }
            if(hasReentry)publishCooperativeCheckpoint(logicGM);
            if(nativeMatchEnded || netNow-lastLanHealthMs>=200) {
                receivePvPResult();
                lanHealthyCached=pvpTransport.healthy();
                lastLanHealthMs=netNow;
            }
            // Leaving a completed result screen must not close the other
            // player's result screen before it can save/acknowledge rewards.
            if(!nativeMatchEnded && (pvpTransportFailed || !lanHealthyCached)){logline("PvP peer disconnected or queue failed");break;}
#ifdef REBORN_LOCAL_PVP_QA
            if(localProfile.mode==6){
                cooperativeQaTick(gm,logicGM);
                static DWORD lastCheckpointProbe=0;static bool observedEmpty=false,observedNpc=false;
                if((!observedNpc || !observedEmpty) && cooperativeQaEnabled() && localProfile.pvpSeat==0 && GetTickCount()-lastCheckpointProbe>=250){
                    lastCheckpointProbe=GetTickCount();reborn::CooperativeCheckpoint observed;
                    if(captureCooperativeCheckpoint(logicGM,observed)){
                        bool& seen=observed.npcCount?observedNpc:observedEmpty;
                        if(!seen){seen=true;fprintf(logfile,"COOPQA checkpoint scene=%lu mask=%lu npcs=%lu objectives=%lu command=%.3f wave=%.3f\n",
                            observed.scene,observed.mask,observed.npcCount,observed.objectiveCount,observed.commandClock,observed.waveClock);fflush(logfile);}
                    }
                }
            }
            else if(qaPvPLifecycle(gm,logicGM))break;
#endif
        }
        if(localProfile.mode==6 && (sharedBattle || hasBotMatch))publishCooperativeNpcHealth();
#ifdef REBORN_PROGRESSION_QA
        if(!qaXP && GetTickCount()-qaStart>6000) {
            qaXP=true;BYTE* p=*(BYTE**)(logicGM+28);BYTE* role=*(BYTE**)(p+56);
            unsigned int xp=*(DWORD*)(role+84)+2,threshold=*(DWORD*)(role+88);
            fprintf(logfile,"QA full damage XP begin threshold=%u xp=%u\n",threshold,xp);fflush(logfile);
            ((void (__thiscall*)(void*,unsigned int))((BYTE*)module+0x2ce50))(p,threshold*xp);
            fprintf(logfile,"QA full damage XP returned\n");fflush(logfile);
        }
        if(qaXP && !qaCap && GetTickCount()-qaStart>9000) {
            bool passed=true;
            int expectedXP=-1;
            for(BYTE* manager:{gm,logicGM}) {
                BYTE* p=*(BYTE**)(manager+28);BYTE* role=*(BYTE**)(p+56);
                int level=~**(int**)(role+76),xp=~**(int**)(role+80);
                fprintf(logfile,"QA XP peer=%p level=%d xp=%d\n",manager,level,xp);passed=passed && level==2 && (expectedXP<0 || expectedXP==xp);expectedXP=xp;
            }
            fprintf(logfile,"QA synchronization passed=%d\n",passed);fflush(logfile);
            if(!passed)break;
            BYTE* p=*(BYTE**)(logicGM+28);BYTE* role=*(BYTE**)(p+56);
            ((void (__thiscall*)(void*,unsigned int))((BYTE*)module+0x2ce50))(p,*(DWORD*)(role+88)*1000000);
            qaCap=true;
        }
        if(qaCap && !qaSettlementAt && GetTickCount()-qaStart>12000) {
            bool passed=true;
            for(BYTE* manager:{gm,logicGM}) {
                BYTE* role=*(BYTE**)(*(BYTE**)(manager+28)+56);
                int level=~**(int**)(role+76),xp=~**(int**)(role+80);
                fprintf(logfile,"QA cap peer=%p level=%d xp=%d\n",manager,level,xp);passed=passed && level==14 && xp==0;
            }
            fprintf(logfile,"QA progression passed=%d\n",passed);fflush(logfile);
            if(!passed)break;
            // An explicit QA outcome at the retail 300-second mark exercises
            // result calculation/UI; this is not a natural stage completion.
            BYTE* timer=*(BYTE**)((BYTE*)ui+52);if(timer)*(float*)(timer+208)=301.0f;
            alignas(4) BYTE command[24]={};*(BYTE**)command=(BYTE*)module+0x134c70;
            *(WORD*)(command+4)=2006;*(DWORD*)(command+8)=0xffffffff;
            char victory[2]={};bool qaVictory=GetEnvironmentVariableA("REBORN_QA_VICTORY",victory,sizeof(victory)) && victory[0]=='1';
            command[16]=qaVictory?0:1;command[17]=1;
            fprintf(logfile,"QA outcome fixture won=%d scene=%d\n",qaVictory,localProfile.scene);fflush(logfile);
            dispatchBattleCommand(command,false);qaSettlementAt=GetTickCount();
        }
        if(qaSettlementAt && GetTickCount()-qaSettlementAt>5000) {
            for(BYTE* manager:{gm,logicGM}) {
                BYTE* role=*(BYTE**)(*(BYTE**)(manager+28)+56);
                fprintf(logfile,"QA reward display experience=%lu gold=%lu\n",*(DWORD*)(role+128),*(DWORD*)(role+132));
            }
            fprintf(logfile,"QA settlement ended=%d saved=%d state=%d\n",nativeMatchEnded,matchResultSaved,*(int*)((BYTE*)system+780));fflush(logfile);break;
        }
#endif
        updatePalaceLabels(gm);
        if(localProfile.mode==6 && localProfile.scene==1)updatePalaceAlerts(sharedBattle && !pvpTransport.isAuthority()?gm:logicGM,(BYTE*)ui);
        if (GetTickCount() - titleCheck >= 1000) {
            wchar_t currentTitle[64] = {};
            if (titleWindow && GetWindowTextW(titleWindow, currentTitle, 64) >= 0 && wcscmp(currentTitle, gameTitle))
                setGameTitle((BYTE*)system);
            titleCheck = GetTickCount();
        }
        if (++frames % 600 == 0) {
            fprintf(logfile, "Frame %lu\n", frames);
            fflush(logfile);
        }
#ifdef REBORN_GUNPLAY_QA
        LARGE_INTEGER prePaceQpc={};QueryPerformanceCounter(&prePaceQpc);
#endif
        if(legacyPacing)Sleep(1);
        else {
            const bool minimized=titleWindow && IsIconic(titleWindow);
#if defined(REBORN_GUNPLAY_QA) || defined(REBORN_MOVEMENT_QA)
            const bool unfocused=false; // Offscreen QA stays unfocused by design; exercise the full foreground pacing target.
#else
            const bool unfocused=titleWindow && GetForegroundWindow()!=titleWindow;
#endif
            framePacer.waitNextFrame(minimized,unfocused);
        }
#ifdef REBORN_GUNPLAY_QA
        LARGE_INTEGER postPaceQpc={};QueryPerformanceCounter(&postPaceQpc);
        if(frameFrequency.QuadPart>0 && frames>10 && breakdownCount<_countof(runUsSamples)) {
            const LONGLONG dtQpc=highResDelta.lastQpc();
            const LONGLONG inQpc=qaLastMousePollQpc;
            auto toUs=[&](LONGLONG a,LONGLONG b)->ULONGLONG{return (a && b && b>=a)?(ULONGLONG)((b-a)*1000000ULL/frameFrequency.QuadPart):0ULL;};
            runUsSamples[breakdownCount]=toUs(preRunQpc.QuadPart,postRunQpc.QuadPart);
            preDtUsSamples[breakdownCount]=toUs(preRunQpc.QuadPart,dtQpc);
            dtToInUsSamples[breakdownCount]=toUs(dtQpc,inQpc);
            inToEndUsSamples[breakdownCount]=toUs(inQpc,postRunQpc.QuadPart);
            postRunUsSamples[breakdownCount]=toUs(postRunQpc.QuadPart,prePaceQpc.QuadPart);
            paceUsSamples[breakdownCount]=toUs(prePaceQpc.QuadPart,postPaceQpc.QuadPart);
            ++breakdownCount;
            if(breakdownCount==_countof(runUsSamples)) {
                auto median=[](ULONGLONG* arr,unsigned n){ULONGLONG tmp[64];memcpy(tmp,arr,n*sizeof(ULONGLONG));std::sort(tmp,tmp+n);return tmp[n/2];};
                fprintf(logfile,"QA_FRAME_BREAKDOWN n=%u run_p50_us=%llu preDt_p50_us=%llu dtToIn_p50_us=%llu inToEnd_p50_us=%llu postrun_p50_us=%llu pace_p50_us=%llu iconic=%d dt_samples=%llu dt_last_us=%llu\n",
                    breakdownCount,median(runUsSamples,breakdownCount),median(preDtUsSamples,breakdownCount),median(dtToInUsSamples,breakdownCount),median(inToEndUsSamples,breakdownCount),
                    median(postRunUsSamples,breakdownCount),median(paceUsSamples,breakdownCount),
                    (titleWindow && IsIconic(titleWindow))?1:0,highResDelta.samples(),highResDelta.lastUs());
                fflush(logfile);
            }
        }
#endif
    }
    logline("Frame loop ended");
    fprintf(logfile,"Native PVP knife death transitions=%u\n",nativePvpDeathFix.transitions());
    fprintf(logfile,"Native PVP death pose interruptions=%u\n",nativePvpDeathFix.poseInterruptions());
#ifdef REBORN_GUNPLAY_QA
    if(inputLatencyCount) {
        ULONGLONG ordered[_countof(inputLatenciesUs)];memcpy(ordered,inputLatenciesUs,inputLatencyCount*sizeof(ULONGLONG));
        std::sort(ordered,ordered+inputLatencyCount);
        fprintf(logfile,"QA_INPUT_LATENCY_SUMMARY count=%u min_us=%llu p50_us=%llu max_us=%llu\n",
            inputLatencyCount,(unsigned long long)ordered[0],
            (unsigned long long)ordered[inputLatencyCount/2],
            (unsigned long long)ordered[inputLatencyCount-1]);fflush(logfile);
    }
    gunplayRestoreHooks();
#endif
#ifdef REBORN_LOCAL_PVP_QA
    cooperativeQaRestore();
#endif
    botController.logSummary(logfile);
    botVisibleMotion.restore(logfile);
#ifdef REBORN_MOVEMENT_QA
    movementQa.restore();
#endif
    ellipsoidHighRefresh.restore();
    nonBlockingRun.restore();
    highResDelta.restore();
    loadingScreenFix.restore();
    reborn::solo::spread.restore();
    reborn::solo::tickOrder.restore();
    meleeHitFix.restore();
    pveHitSelfFilterFix.restore();
    if(sharedBattle){fprintf(logfile,"PvP transport sent=%lu received=%lu poseEvaluations=%lu\n",pvpTransport.sent,pvpTransport.received,playerPoseEvaluations);
        pvpTransportGuard.release();
        if(lobbyGone && hasReentry && !nativeMatchEnded)pvpTransport.detach();else pvpTransport.close();}
    destroy();
    uninstallDx9Compatibility();
    soundLoadingFix.logSummary(logfile);
    soundLoadingFix.restore();
    logline("Shutdown complete");
    closeMatchLog();
    return lobbyGone?11:0;
}
