#pragma once
static void detailEquipmentSlots(const NativeAccountRecord& target,DWORD (&items)[6]) {
    const DWORD defaults[]={210041500,220014000,230014500,240135000,0,0};
    for(int slot=0;slot<6;++slot) {
        wchar_t key[16];swprintf_s(key,L"Slot%d",slot);
        DWORD id=target.id==localUserId?equippedItems[slot]:GetPrivateProfileIntW(L"Inventory",key,defaults[slot],target.path.c_str());
        auto item=nativeShopItem(id);
        if(id && (!item || item->group!=2 || id/10000000!=(DWORD)(21+slot)))id=defaults[slot];
        auto expires=target.special.expires.find(id);
        if(id && expires!=target.special.expires.end() && expires->second<=specialNow())id=defaults[slot];
        items[slot]=id;
    }
}
static std::string detailEquipment(const NativeAccountRecord& target) {
    DWORD items[6]={};detailEquipmentSlots(target,items);std::string result;
    for(DWORD id:items)if(id){if(!result.empty())result+='|';result+=std::to_string(id);}
    return result;
}
static reborn::lan::PlayerProfile detailProfile(const NativeAccountRecord& target,const std::vector<NativeAccountRecord>& accounts){
    reborn::lan::PlayerProfile p={};bool own=target.id==localUserId;
    p.peer.id=target.id;p.peer.sex=own?characterSex:target.sex;p.peer.avatar=own?avatarId:target.avatar;
    p.peer.experience=own?accountExperience:target.experience;strncpy_s(p.peer.name,(own?characterName:target.name).c_str(),_TRUNCATE);
    const auto& state=own?specialState:target.special;auto expiry=state.expires.find(p.peer.avatar);
    if(!nativeShopItem(p.peer.avatar) || (expiry!=state.expires.end() && expiry->second<=specialNow()))p.peer.avatar=150179999;
    p.gold=own?accountGold:GetPrivateProfileIntW(L"Progress",L"Gold",0,target.path.c_str());
    p.team=(own && reborn::lan::configured())?specialState.team:specialEffectiveTeam(target,accounts);
    p.seconds=state.combat.seconds;p.bestWinStreak=state.combat.bestWinStreak;
    const auto bitmap=achievementBitmap(state.achievementEarned);memcpy(p.achievements,bitmap.data(),sizeof(p.achievements));
    for(const auto& entry:state.combat.modes)if(p.modeCount<_countof(p.modes)){
        const auto& m=entry.second;p.modes[p.modeCount++]={entry.first,m.wins,m.games,m.kills,m.deaths};}
    for(const auto& entry:state.combat.weapons)if(p.weaponCount<_countof(p.weapons)){
        const auto& w=entry.second;p.weapons[p.weaponCount++]={w.item,w.shots,w.hits,w.kills,w.finishers};}
    detailEquipmentSlots(target,p.equipment);return p;
}
static bool nativeLanProfileEnabled(){
#ifdef REBORN_PAGE_QA
    if(GetEnvironmentVariableA("REBORN_PAGE_QA_PROFILE_BASELINE",nullptr,0))return false;
#endif
    return reborn::lan::configured();
}
static bool syncNativeLanProfile(bool force){
    static DWORD last=0,participant=0;static reborn::lan::PlayerProfile previous={};DWORD now=GetTickCount();
    if(!nativeLanProfileEnabled() || !characterCreated || (!force && now-last<2000))return false;last=now;
    if(!syncLanChatProfile())return false;
    auto accounts=specialAccounts();const NativeAccountRecord* own=nullptr;
    for(const auto& account:accounts)if(account.id==localUserId){if(own)return false;own=&account;}
    if(!own)return false;auto p=detailProfile(*own,accounts);if(!reborn::lan::validPlayerProfile(p))return false;
    if(participant==reborn::pvp::lanParticipant && !memcmp(&previous,&p,sizeof(p)))return true;
    std::vector<BYTE> reply;
    if(!sharedLobby.networkRequest(reborn::lan::PlayerProfileRegister,&p,sizeof(p),reply) || reply.size()!=1 || reply[0]!=1)return false;
    previous=p;participant=reborn::pvp::lanParticipant;
    if(logFile){fprintf(logFile,"PROFILE published id=%lu modes=%lu weapons=%lu bytes=%u\n",p.peer.id,p.modeCount,p.weaponCount,(unsigned)sizeof(p));fflush(logFile);}return true;
}
static bool lookupNativeLanProfile(DWORD id,reborn::lan::PlayerProfile& p,bool& online) {
    if(characterCreated && id!=localUserId && nativeLanProfileEnabled() && syncNativeLanProfile(true)){
        std::vector<BYTE> bytes;
        if(sharedLobby.networkRequest(reborn::lan::PlayerProfileLookup,&id,sizeof(id),bytes) && bytes.size()==sizeof(reborn::lan::PlayerProfileView)){
            reborn::lan::PlayerProfileView view={};memcpy(&view,bytes.data(),sizeof(view));
            if(view.online<=1 && view.profile.peer.id==id && reborn::lan::validPlayerProfile(view.profile)){
                p=view.profile;online=view.online!=0;return true;}
        }
    }
    return false;
}
static BYTE* playerDetail(DWORD id) {
    reborn::lan::PlayerProfile p={};bool online=false;
    bool remote=lookupNativeLanProfile(id,p,online),found=remote;
    if(characterCreated && !found){
        auto accounts=specialAccounts();const NativeAccountRecord* target=nullptr;unsigned count=0;
        for(const auto& account:accounts)if(account.id==id){target=&account;++count;}
        if(count==1){p=detailProfile(*target,accounts);online=specialAccountOnline(*target);found=true;}
    }
    if(!found) {
        BYTE* fail=freshCommand(0x2022,0x5004a0);field<DWORD>(fail,28)=1;response(fail);return fail;
    }
    BYTE* reply=freshCommand(0x2023,0x5008b4);BYTE* row=reply+28;
    field<BYTE*>(row,0)=va(0x5007d4);field<DWORD>(row,4)=p.peer.id;text(row+8,p.peer.name);
    field<WORD>(row,36)=(WORD)p.peer.sex;field<DWORD>(row,40)=p.peer.avatar;
    field<BYTE>(row,44)=online?1:0;field<DWORD>(row,48)=online?1:0;
    text(row+52,"");
    // 0x40F990 copies row+80 to the achievement comparison bitmap; 0x4100A0
    // tests its raw bits. Equipment text here fabricates unrelated achievements.
    text(row+80,std::string((const char*)p.achievements,sizeof(p.achievements)));
    DWORD stars=0;for(const auto& spec:nativeAchievements)
        if(p.achievements[spec.index/8]&(1u<<(spec.index%8)))stars+=spec.stars;
    field<DWORD>(row,108)=stars;
    // CPlayerDetail has two native vectors and an embedded CPlayerStatInfo.
    BYTE* modes=allocate(max(DWORD(1),p.modeCount)*32);DWORD index=0;
    for(DWORD i=0;i<p.modeCount;++i){BYTE* stat=modes+32*index++;const auto& m=p.modes[i];
        field<BYTE*>(stat,0)=va(0x4f5e2c);field<DWORD>(stat,4)=m.mode;field<DWORD>(stat,12)=m.wins;field<DWORD>(stat,16)=m.games;field<DWORD>(stat,20)=m.kills;field<DWORD>(stat,24)=m.deaths;}
    if(index)vector(row+112,modes,index,32);
    BYTE* weapons=allocate(max(DWORD(1),p.weaponCount)*32);index=0;
    for(DWORD i=0;i<p.weaponCount;++i){BYTE* stat=weapons+32*index++;const auto& w=p.weapons[i];
        field<BYTE*>(stat,0)=va(0x4f5e3c);field<DWORD>(stat,4)=w.item;field<DWORD>(stat,8)=w.shots;field<DWORD>(stat,12)=w.hits;field<DWORD>(stat,20)=w.kills;field<DWORD>(stat,28)=w.finishers;}
    if(index)vector(row+128,weapons,index,32);
    field<DWORD>(row,200)=p.seconds;
    field<BYTE*>(row,144)=va(0x4fc20c);field<DWORD>(row,148)=p.bestWinStreak;
    field<DWORD>(row,152)=p.peer.experience;field<DWORD>(row,156)=p.gold;
    field<DWORD>(row,160)=nativeAccountLevel(p.peer.experience);
    text(row+164,"");field<DWORD>(row,196)=p.team;
    response(reply);
    if(logFile){std::string equipment;unsigned earned=0;for(DWORD item:p.equipment)if(item){if(!equipment.empty())equipment+='|';equipment+=std::to_string(item);}
        for(BYTE bits:p.achievements)for(;bits;bits>>=1)earned+=bits&1;
        fprintf(logFile,"DETAIL player=%lu level=%lu avatar=%lu team=%lu online=%d equipment=%s equipmentSource=%s achievementBytes=64 recordedAchievements=%u\n",id,field<DWORD>(row,160),field<DWORD>(row,40),field<DWORD>(row,196),online,equipment.c_str(),remote?"lan-profile":"account-store",earned);fflush(logFile);}
    return reply;
}
static bool __fastcall nativeProfileViewAvailable(void* profile,void*,DWORD id) {
    if(((bool (__thiscall*)(void*,DWORD))va(0x427310))(profile,id))return true;
    std::lock_guard<std::mutex> lock(accountMutex);
    reborn::lan::PlayerProfile p={};bool online=false;return lookupNativeLanProfile(id,p,online);
}
static bool installNativeOfflineProfileViews() {
    // Only detail/compare actions use this predicate. List presence and other
    // online-only actions continue calling the original online-state query.
    const DWORD sites[]={0x440c4a,0x4235ad,0x4236e2,0x4237e2};
    for(DWORD address:sites){BYTE* call=va(address);if(call[0]!=0xe8 || call+5+field<LONG>(call,1)!=va(0x427310))return false;}
    for(DWORD address:sites){BYTE* call=va(address);DWORD protection=0;
        if(!VirtualProtect(call,5,PAGE_EXECUTE_READWRITE,&protection))return false;
        field<DWORD>(call,1)=(DWORD)((BYTE*)nativeProfileViewAvailable-(call+5));
        VirtualProtect(call,5,protection,&protection);FlushInstructionCache(GetCurrentProcess(),call,5);}
    return true;
}
