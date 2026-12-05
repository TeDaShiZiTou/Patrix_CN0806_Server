#pragma once
static LONGLONG achievementMutualFriendCountForState(const NativeSpecialState& state,DWORD user,
    const std::vector<NativeAccountRecord>& accounts,const std::vector<reborn::lan::BuddyPeer>* peers) {
    std::set<DWORD> mutual;
    if(!peers)for(const auto& account:accounts) {
        if(!account.id || account.id==user || !state.friends.count(account.id) ||
           state.blacklist.count(account.id) || !account.special.friends.count(user) ||
           account.special.blacklist.count(user))continue;
        mutual.insert(account.id);
    }
    if(peers) {
        for(const auto& peer:*peers)
            if(peer.peer.id && peer.peer.id!=user && state.friends.count(peer.peer.id) &&
               !state.blacklist.count(peer.peer.id) && peer.followsYou && !peer.blockedYou)
                mutual.insert(peer.peer.id);
    }
    return (LONGLONG)mutual.size();
}
static LONGLONG achievementFriendAffectionCountForState(const NativeSpecialState& state,DWORD user,
    const std::vector<NativeAccountRecord>& accounts,const std::vector<reborn::lan::BuddyPeer>* peers) {
    constexpr DWORD affectionThreshold=100;
    std::set<DWORD> qualified;
    auto hasAffection=[&](DWORD id) {auto value=state.affection.find(id);return value!=state.affection.end() && value->second>=affectionThreshold;};
    if(peers) {
        for(const auto& peer:*peers)if(peer.peer.id && peer.peer.id!=user && state.friends.count(peer.peer.id) &&
            !state.blacklist.count(peer.peer.id) && peer.followsYou && !peer.blockedYou && hasAffection(peer.peer.id))
            qualified.insert(peer.peer.id);
    } else {
        for(const auto& friendEntry:state.friends) {
            const DWORD id=friendEntry.first;if(!id || id==user || state.blacklist.count(id) || !hasAffection(id))continue;
            const NativeAccountRecord* match=nullptr;unsigned matches=0;
            for(const auto& account:accounts)if(account.id==id){match=&account;++matches;}
            if(matches==1 && match->special.friends.count(user) && !match->special.blacklist.count(user))qualified.insert(id);
        }
    }
    return (LONGLONG)qualified.size();
}
static bool achievementConfirmedPartnerForState(const NativeSpecialState& state,DWORD user,DWORD other,
    DWORD remotePartner,DWORD remoteKind,bool remoteFollows,bool remoteBlocks,DWORD expectedKind) {
    constexpr DWORD affectionThreshold=1500;
    auto affection=state.affection.find(other);
    return other && other!=user && state.partner==other && state.partnerKind==expectedKind &&
        remotePartner==user && remoteKind==expectedKind && state.friends.count(other) && remoteFollows &&
        !state.blacklist.count(other) && !remoteBlocks && affection!=state.affection.end() &&
        affection->second>=affectionThreshold;
}
static LONGLONG achievementQualifiedPartnerForState(const NativeSpecialState& state,DWORD user,
    const std::vector<NativeAccountRecord>& accounts,const std::vector<reborn::lan::BuddyPeer>* peers,DWORD expectedKind) {
    if(peers) {
        for(const auto& peer:*peers)if(achievementConfirmedPartnerForState(state,user,peer.peer.id,
            peer.partnerKind?user:0,peer.partnerKind,peer.followsYou!=0,peer.blockedYou!=0,expectedKind))return 1;
    } else {
        const NativeAccountRecord* match=nullptr;unsigned matches=0;
        for(const auto& account:accounts)if(account.id==state.partner){match=&account;++matches;}
        if(matches==1 && achievementConfirmedPartnerForState(state,user,match->id,match->special.partner,
            match->special.partnerKind,match->special.friends.count(user)!=0,match->special.blacklist.count(user)!=0,expectedKind))return 1;
    }
    return 0;
}
static LONGLONG achievementPartnerHistoryCount(const std::set<DWORD>& history,DWORD user) {
    LONGLONG count=0;
    for(DWORD id:history)if(id && id<0x80000000u && id!=user)++count;
    return count;
}
static bool achievementRecordQualifiedPartner(NativeSpecialState& state,DWORD user,
    const std::vector<NativeAccountRecord>& accounts,const std::vector<reborn::lan::BuddyPeer>* peers,DWORD kind) {
    auto& history=kind==2?state.partnerHistory:state.coupleHistory;
    if(history.size()>=5 || !state.partner || state.partner==user || state.partner>=0x80000000u ||
       !achievementQualifiedPartnerForState(state,user,accounts,peers,kind))return false;
    return history.insert(state.partner).second;
}
static bool achievementRecordCurrentPartnerHistory() {
    if(!characterCreated || !localUserId)return false;
    bool changed=false;
    if(reborn::lan::configured()) {
        std::vector<reborn::lan::BuddyPeer> peers;if(!lanBuddyDirectory(peers))return false;
        changed|=achievementRecordQualifiedPartner(specialState,localUserId,{},&peers,2);
        changed|=achievementRecordQualifiedPartner(specialState,localUserId,{},&peers,1);
    } else {
        const auto accounts=specialAccounts();
        changed|=achievementRecordQualifiedPartner(specialState,localUserId,accounts,nullptr,2);
        changed|=achievementRecordQualifiedPartner(specialState,localUserId,accounts,nullptr,1);
    }
    return changed;
}
static void achievementSocialValues(NativeAchievementValues& values) {
    if(!characterCreated)return;
    values.value[36]=achievementPartnerHistoryCount(specialState.partnerHistory,localUserId);
    values.value[37]=achievementPartnerHistoryCount(specialState.coupleHistory,localUserId);
    if(reborn::lan::configured()) {
        std::vector<reborn::lan::BuddyPeer> peers;if(!lanBuddyDirectory(peers))return;
        values.value[34]=achievementMutualFriendCountForState(specialState,localUserId,{},&peers);
        values.value[35]=achievementFriendAffectionCountForState(specialState,localUserId,{},&peers);
        values.value[36]=max(values.value[36],achievementQualifiedPartnerForState(specialState,localUserId,{},&peers,2));
        values.value[37]=max(values.value[37],achievementQualifiedPartnerForState(specialState,localUserId,{},&peers,1));
    } else {
        const auto accounts=specialAccounts();
        values.value[34]=achievementMutualFriendCountForState(specialState,localUserId,accounts,nullptr);
        values.value[35]=achievementFriendAffectionCountForState(specialState,localUserId,accounts,nullptr);
        values.value[36]=max(values.value[36],achievementQualifiedPartnerForState(specialState,localUserId,accounts,nullptr,2));
        values.value[37]=max(values.value[37],achievementQualifiedPartnerForState(specialState,localUserId,accounts,nullptr,1));
    }
}
static NativeAchievementValues currentAchievementValues() {
    auto v=achievementCombatValues(specialState.combat);
    v.value[1]=nativeAccountLevel(accountExperience);
    v.value[22]=specialState.goldSpent;
    for(DWORD kind=25;kind<=30;++kind)v.value[kind]=-1;
    for(DWORD id:ownedItems)if(specialActive(id)) {
        DWORD family=id/10000000;
        if(family==21)++v.value[23];else if(family==22)++v.value[24];
        else if(family>=11 && family<=16)++v.value[family+14];
    }
    v.value[31]=1;for(DWORD kind=25;kind<=30;++kind)if(v.value[kind]<=0)v.value[31]=0;
    achievementSocialValues(v);
    return v;
}
static void syncAchievementBits() {
    BYTE* profile=field<BYTE*>(va(0x539670),0);
    auto assign=(void* (__thiscall*)(void*,const void*))field<void*>(va(0x4f4524),0);
    if(!characterCreated || !profile || !assign)return;
    const auto earned=achievementBitmap(specialState.achievementEarned),unread=achievementBitmap(specialState.achievementUnread);
    for(const auto& row:{std::make_pair(120,earned),std::make_pair(148,unread)})if(readText(profile+row.first)!=row.second) {
        BYTE value[28]={};text(value,row.second);assign(profile+row.first,value);HeapFree(GetProcessHeap(),0,field<void*>(value,4));
    }
    field<DWORD>(profile,48)=achievementStars(specialState.achievementEarned);
}
static bool awardAchievement(const NativeAchievementSpec& spec,const NativeAchievementValues& values) {
    if(!characterCreated || !achievementKindSupported(spec.kind))return false;
    DWORD code=spec.code;
    if(specialState.achievementEarned.count(code))return true;
    if(!achievementSpecAutoEvaluated(spec))return false;
    // The shipped catalogue is a prerequisite chain. A threshold alone must
    // never skip an earlier native award or its notification.
    if(spec.prerequisite && !specialState.achievementEarned.count(spec.prerequisite))return false;
    if(values.value[spec.kind]<spec.threshold)return false;
    specialState.achievementEarned.insert(code);specialState.achievementUnread.insert(code);
    if(!saveAccount()){specialState.achievementEarned.erase(code);specialState.achievementUnread.erase(code);return false;}
    BYTE* reply=freshCommand(0x7056,0x500370);field<DWORD>(reply,28)=code;field<DWORD>(reply,32)=achievementStars(specialState.achievementEarned);response(reply);
    if(logFile){fprintf(logFile,"ACHIEVEMENT granted code=%lu index=%lu kind=%lu value=%lld threshold=%lu stars=%lu total=%lu\n",code,spec.index,spec.kind,values.value[spec.kind],spec.threshold,spec.stars,field<DWORD>(reply,32));fflush(logFile);}
    return true;
}
static bool verifyAchievement(DWORD code) {
    auto spec=achievementSpec(code);
    if(!characterCreated || !spec || !achievementKindSupported(spec->kind))return false;
    return awardAchievement(*spec,currentAchievementValues());
}
static bool readAchievement(DWORD code) {
    if(!characterCreated || !achievementSpec(code) || !specialState.achievementEarned.count(code))return false;
    if(!specialState.achievementUnread.erase(code))return true;
    if(!saveAccount()){specialState.achievementUnread.insert(code);return false;}
    if(logFile){fprintf(logFile,"ACHIEVEMENT read code=%lu\n",code);fflush(logFile);}return true;
}
static void checkProgressAchievements() {
    // Re-evaluate the full shipped catalogue after durable account changes:
    // match settlement updates mode and weapon totals, purchases update gold
    // spending and inventory, and social actions update relationship counts.
    // Rows are ordered by their native prerequisite chain, so a newly earned
    // prerequisite can unlock its successor in this same pass.
    const auto earnedBefore=specialState.achievementEarned;
    const auto unreadBefore=specialState.achievementUnread;
    const auto partnerHistoryBefore=specialState.partnerHistory;
    const auto coupleHistoryBefore=specialState.coupleHistory;
    const bool historyChanged=achievementRecordCurrentPartnerHistory();
    const auto values=currentAchievementValues();
    std::vector<const NativeAchievementSpec*> newlyEarned;
    for(const auto& spec:nativeAchievements) {
        if(!achievementSpecAutoEvaluated(spec) || specialState.achievementEarned.count(spec.code) ||
           values.value[spec.kind]<spec.threshold ||
           (spec.prerequisite && !specialState.achievementEarned.count(spec.prerequisite)))continue;
        specialState.achievementEarned.insert(spec.code);
        specialState.achievementUnread.insert(spec.code);
        newlyEarned.push_back(&spec);
    }
    if(newlyEarned.empty() && !historyChanged)return;
    // Persist one ordered progress batch atomically. This avoids a burst of
    // full-account replacements on login while preserving native notification
    // order and rolling back all new bits if the commit fails.
    if(!saveAccount()) {
        specialState.achievementEarned=earnedBefore;
        specialState.achievementUnread=unreadBefore;
        specialState.partnerHistory=partnerHistoryBefore;
        specialState.coupleHistory=coupleHistoryBefore;
        InterlockedExchange(&achievementProgressPending,1);
        return;
    }
    DWORD stars=achievementStars(earnedBefore);
    for(const auto* spec:newlyEarned) {
        stars+=spec->stars;
        BYTE* reply=freshCommand(0x7056,0x500370);
        field<DWORD>(reply,28)=spec->code;
        field<DWORD>(reply,32)=stars;
        response(reply);
        if(logFile){fprintf(logFile,"ACHIEVEMENT granted code=%lu index=%lu kind=%lu value=%lld threshold=%lu stars=%lu total=%lu\n",
            spec->code,spec->index,spec->kind,values.value[spec->kind],spec->threshold,spec->stars,stars);fflush(logFile);}
    }
}
static void progressAchievementTick() {
    if(!InterlockedCompareExchange(&achievementProgressPending,0,0) || !characterCreated || matchRunning)return;
    BYTE* profile=field<BYTE*>(va(0x539670),0),*app=field<BYTE*>(va(0x53966c),0);
    BYTE* panel=app?field<BYTE*>(app+8344,4):nullptr;
    if(!profile || field<DWORD>(profile,4)!=localUserId || !panel || !field<void*>(panel,196))return;
    HMODULE gui=GetModuleHandleW(L"RMGUI.dll");
    auto manager=gui?(BYTE* (__cdecl*)())GetProcAddress(gui,"?GetGlobalGUIManager@CDXGUIManager@RMDXF@@SAPAV12@XZ"):nullptr;
    BYTE* m=manager?manager():nullptr;
    // Callback construction precedes the first active lobby root. A 7056
    // during that gap is consumed without displaying the native notification.
    if(!m || (!field<BYTE*>(m,512) && !field<BYTE*>(m,516)))return;
    static ULONGLONG last=0;ULONGLONG now=GetTickCount64();if(now-last<1000)return;last=now;
    std::lock_guard<std::mutex> lock(accountMutex);
#ifdef REBORN_PAGE_QA
    const bool qaObserve=logFile && GetEnvironmentVariableA("REBORN_PAGE_QA_ACHIEVEMENT_TICK",nullptr,0)!=0;
    static DWORD qaSequence=0;const DWORD qaTick=qaObserve?++qaSequence:0;
    if(qaObserve){fprintf(logFile,"ACHQA tick begin seq=%lu thread=%lu pending=%ld spent=%lu earned=%u stars=%lu profileUser=%lu localUser=%lu root=%u active=%u\n",
        qaTick,GetCurrentThreadId(),InterlockedCompareExchange(&achievementProgressPending,0,0),specialState.goldSpent,
        (unsigned)specialState.achievementEarned.size(),achievementStars(specialState.achievementEarned),field<DWORD>(profile,4),localUserId,
        field<BYTE*>(m,512)?1u:0u,field<BYTE*>(m,516)?1u:0u);fflush(logFile);}
#endif
    InterlockedExchange(&achievementProgressPending,0);
    field<DWORD>(profile,188)=specialState.goldSpent;
    field<DWORD>(profile,196)=specialState.combat.bestWinStreak;
    checkProgressAchievements();syncAchievementBits();
    // Keep unmet durable saves eligible for a bounded retry.
    auto values=currentAchievementValues();for(const auto& spec:nativeAchievements)
        if(achievementSpecAutoEvaluated(spec) && values.value[spec.kind]>=spec.threshold &&
           !specialState.achievementEarned.count(spec.code))InterlockedExchange(&achievementProgressPending,1);
#ifdef REBORN_PAGE_QA
    if(qaObserve){fprintf(logFile,"ACHQA tick end seq=%lu thread=%lu pending=%ld spent=%lu earned=%u stars=%lu profileSpent=%lu\n",
        qaTick,GetCurrentThreadId(),InterlockedCompareExchange(&achievementProgressPending,0,0),specialState.goldSpent,
        (unsigned)specialState.achievementEarned.size(),achievementStars(specialState.achievementEarned),field<DWORD>(profile,188));fflush(logFile);}
#endif
}
