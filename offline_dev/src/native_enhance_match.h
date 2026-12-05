#pragma once
#include "native_enhance_rules.h"
#include <map>
#include <set>
static void (__thiscall* enhanceWeaponsOriginal)(void*,void*,BYTE*,BYTE*,BYTE*);
static void (__thiscall* enhanceAvatarOriginal)(void*,void*,BYTE*,BYTE*,BYTE*,DWORD);
static int (__thiscall* enhanceLoadoutOriginal)(void*,void*);
struct EnhanceWeaponStamp {DWORD ids[4]={};DWORD stats[18]={};};
static std::map<BYTE*,EnhanceWeaponStamp> enhanceWeaponStamps;
struct EnhanceAvatarStamp {DWORD ids[4]={};DWORD target=0;int hp=0,ap=0;};
static std::map<BYTE*,EnhanceAvatarStamp> enhanceAvatarStamps;
static void enhanceReadStamp(BYTE* weapon,EnhanceWeaponStamp& stamp) {
    DWORD offsets[]={888,952,956,960,964,968,972,976,1016,1020,1052};
    for(unsigned i=0;i<_countof(offsets);++i)stamp.stats[i]=*(DWORD*)(weapon+offsets[i]);
    unsigned index=11;for(DWORD offset:{916u,928u,940u}){DWORD* cell=*(DWORD**)(weapon+offset);stamp.stats[index++]=cell?*cell:0;}
    BYTE* attackOwner=*(BYTE**)(weapon+348);BYTE* attack=attackOwner?*(BYTE**)(attackOwner+16):nullptr;stamp.stats[14]=(DWORD)attack;
    if(attack){stamp.stats[15]=*(DWORD*)(attack+420);stamp.stats[16]=*(DWORD*)(attack+452);stamp.stats[17]=*(DWORD*)(attack+564);}
}
static int enhanceSeat(BYTE* player) {
    if(!player)return -1;
    BYTE* role=*(BYTE**)(player+56);
    if(!role)return -1;
    return resolveEnhanceSeat(sharedBattle,hasBotMatch,soloCleanPvP,*(DWORD*)role,localSeat0RoleId,
        reborn::bots::kBotRoleIdBase,localProfile.pvpMask,localProfile.pvpIds,reborn::maxPvpPlayers);
}
static void enhanceApplyWeapons(BYTE* player) {
    int seat=enhanceSeat(player);if(seat<0)return;
    BYTE* unit=*(BYTE**)(player+172);if(!unit)return;
    for(int slot=0;slot<4;++slot) {
        BYTE* weapon=*(BYTE**)(unit+144+4*slot);if(!weapon)continue;
        const DWORD* ids=localProfile.enhancements[seat][slot];bool any=false;for(int i=0;i<4;++i)if(ids[i])any=true;if(!any)continue;
        EnhanceWeaponStamp stamp;memcpy(stamp.ids,ids,sizeof(stamp.ids));enhanceReadStamp(weapon,stamp);
        auto previous=enhanceWeaponStamps.find(weapon);if(previous!=enhanceWeaponStamps.end() && !memcmp(&previous->second,&stamp,sizeof(stamp)))continue;
        DWORD target=sharedBattle?localProfile.pvpItems[seat][slot]:localProfile.equippedItems[slot];
        for(int i=0;i<4;++i)if(enhanceCompatible(ids[i],target)) {
            DWORD effect=enhanceEffect(ids[i]);int value=5,extra=0;
            switch(effect) {
            case 12:value=10;break;case 13:value=-10;break;case 14:value=-2;break;case 15:value=2;break;
            case 16:{
                int* clipCell=*(int**)(weapon+928);int* reserveCell=*(int**)(weapon+940);
                if(!clipCell || !reserveCell)continue;
                int clip=~*clipCell,reserve=~*reserveCell;value=max(1,clip/5);extra=max(1,reserve/5);break;
            }
            case 17:value=90;break;case 18:value=10;break;
            }
            ((void (__thiscall*)(void*,int,int,int))(battleCore+0x95a90))(weapon,(int)effect*1000000,value,extra);
            if(effect==16){
                DWORD* curClip=*(DWORD**)(weapon+924);DWORD* maxClip=*(DWORD**)(weapon+928);
                DWORD* curReserve=*(DWORD**)(weapon+936);DWORD* maxReserve=*(DWORD**)(weapon+940);
                if(curClip && maxClip)*curClip=*maxClip;
                if(curReserve && maxReserve)*curReserve=*maxReserve;
            }
            if(logfile)fprintf(logfile,"ENHANCE battle weapon seat=%d slot=%d item=%lu effect=%lu value=%d\n",seat,slot,ids[i],effect,value);
        }
        enhanceReadStamp(weapon,stamp);enhanceWeaponStamps[weapon]=stamp;
    }
    if(logfile)fflush(logfile);
}
static void __fastcall enhanceWeapons(BYTE* player,void*,void* allocator,BYTE* begin,BYTE* end,BYTE* capacity) {
    enhanceWeaponsOriginal(player,allocator,begin,end,capacity);
    enhanceApplyWeapons(player);
#ifdef REBORN_PAGE_QA
    BYTE* unit=*(BYTE**)(player+172);if(!unit)return;
    // Exercise the real retail reinitialization path without reallocating gear.
    static std::set<BYTE*> repeated;
    if(repeated.insert(player).second) {
        EnhanceWeaponStamp before[4],after;
        for(int slot=0;slot<4;++slot)if(BYTE* weapon=*(BYTE**)(unit+144+4*slot))enhanceReadStamp(weapon,before[slot]);
        for(int pass=0;pass<3;++pass)enhanceWeapons(player,nullptr,nullptr,nullptr,nullptr,nullptr);
        bool stable=true;
        for(int slot=0;slot<4;++slot)if(BYTE* weapon=*(BYTE**)(unit+144+4*slot)) {
            enhanceReadStamp(weapon,after);stable=stable && !memcmp(before[slot].stats,after.stats,sizeof(after.stats));
        }
        fprintf(logfile,"ENHANCE QA retail repeat initialization stable=%d passes=3 player=%p\n",stable,player);fflush(logfile);
    }
#endif
}
static int __fastcall enhanceLoadout(BYTE* unit,void*,void* loadout) {
    int result=enhanceLoadoutOriginal(unit,loadout);
    // Retail loadout refresh rebuilds weapon instances after initial enhancement.
    for(int slot=0;slot<4;++slot)enhanceWeaponStamps.erase(*(BYTE**)(unit+144+slot*4));
    if(battleSystem) {
        BYTE* managers[2]={*(BYTE**)(battleSystem+3712),nullptr};BYTE* server=*(BYTE**)(battleSystem+3148);
        if(server)managers[1]=*(BYTE**)(server+4);
        for(BYTE* manager:managers)if(manager)for(int seat=0;seat<(sharedBattle?reborn::maxPvpPlayers:1);++seat) {
            BYTE* player=*(BYTE**)(manager+28+seat*4);
            if(player && *(BYTE**)(player+172)==unit)enhanceApplyWeapons(player);
        }
    }
    return result;
}
static void __fastcall enhanceAvatar(BYTE* player,void*,void* allocator,BYTE* begin,BYTE* end,BYTE* capacity,DWORD avatar) {
    enhanceAvatarOriginal(player,allocator,begin,end,capacity,avatar);
    int seat=enhanceSeat(player);if(seat<0)return;
    BYTE* role=*(BYTE**)(player+56);BYTE* unit=*(BYTE**)(player+172);if(!role || !unit)return;
    int* hpCell=*(int**)(role+36);int* apCell=*(int**)(role+40);if(!hpCell || !apCell)return;
    DWORD target=sharedBattle?localProfile.pvpAvatars[seat]:localProfile.avatar;
    EnhanceAvatarStamp stamp;stamp.target=target;memcpy(stamp.ids,localProfile.enhancements[seat][4],sizeof(stamp.ids));
    stamp.hp=~*hpCell;stamp.ap=~*apCell;
    auto previous=enhanceAvatarStamps.find(role);bool same=previous!=enhanceAvatarStamps.end() && previous->second.target==target && !memcmp(previous->second.ids,stamp.ids,sizeof(stamp.ids));
    for(DWORD id:localProfile.enhancements[seat][4])if(enhanceCompatible(id,target)) {
        DWORD effect=enhanceEffect(id);int value=10;
        // Some retail avatars have no template row; initialization then keeps
        // existing maxima. Do not add the same effect again to those maxima.
        if(same && ((effect==80 && previous->second.hp==stamp.hp) || (effect==81 && previous->second.ap==stamp.ap)))continue;
        if(effect==81){int armor=~*apCell;value=max(1,armor/5);}
        ((int (__thiscall*)(void*,int,int,int,int,int))(battleCore+0x23720))(player,(int)effect*1000000,value,0,0,0);
        if(logfile)fprintf(logfile,"ENHANCE battle avatar seat=%d item=%lu effect=%lu value=%d\n",seat,id,effect,value);
    }
    // Keep the native base maxima consistent for PvE level-up and respawn.
    *(int*)(role+48)=~*hpCell;*(int*)(role+44)=~*apCell;if(logfile)fflush(logfile);
    stamp.hp=~*hpCell;stamp.ap=~*apCell;enhanceAvatarStamps[role]=stamp;
}
static bool installMatchEnhancements(BYTE* base) {
    const DWORD offsets[]={0x2d680,0x2ced0,0x2f860};void* callbacks[]={(void*)enhanceWeapons,(void*)enhanceAvatar,(void*)enhanceLoadout};void* stubs[3]={};
    auto cleanup=[&](){for(void* s:stubs)if(s)VirtualFree(s,0,MEM_RELEASE);};
    for(int i=0;i<3;++i) {
        BYTE* entry=base+offsets[i];const BYTE loadoutProlog[]={0x51,0x53,0x55,0x56,0x8b,0xd9,0x57};
        if(i==2?memcmp(entry,loadoutProlog,sizeof(loadoutProlog))!=0:(entry[0]!=0x6a || entry[1]!=0xff || entry[2]!=0x68)){cleanup();return false;}
        BYTE* stub=(BYTE*)VirtualAlloc(nullptr,12,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE);if(!stub){cleanup();return false;}
        memcpy(stub,entry,7);stub[7]=0xe9;*(DWORD*)(stub+8)=(DWORD)((entry+7)-(stub+12));
        FlushInstructionCache(GetCurrentProcess(),stub,12);
        stubs[i]=stub;
    }
    enhanceWeaponsOriginal=(decltype(enhanceWeaponsOriginal))stubs[0];enhanceAvatarOriginal=(decltype(enhanceAvatarOriginal))stubs[1];
    enhanceLoadoutOriginal=(decltype(enhanceLoadoutOriginal))stubs[2];
    for(int i=0;i<3;++i)redirectBattleCall(base+offsets[i],callbacks[i]);return true;
}
