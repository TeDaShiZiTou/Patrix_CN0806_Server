#pragma once
// The leader owns the durable invite list; each member owns their acceptance.
// Removing an invite revokes membership without writing another account file.
static DWORD specialOfferedTeam=0,specialOfferedToken=0,specialOfferedTo=0;
static void specialTeamLeftResponse() {
    BYTE* p=freshCommand(0x709c,0x4fe738);field<DWORD>(p,28)=localUserId;response(p);
}
static bool specialInviteTeam(DWORD target) {
    if(reborn::lan::configured())return nativeLanTeamMutation(reborn::lan::TeamInvite,target);
    reborn::StoreGate gate(root);if(!gate)return false;specialRefreshTeam();
    if(!characterCreated || !specialState.team || specialState.teamOwner!=localUserId || target==localUserId || specialState.nextTeamInvite==0xffffffffu)return false;
    auto accounts=specialAccounts();NativeAccountRecord recipient;bool found=false;
    for(const auto& r:accounts)if(r.id==target){if(found)return false;recipient=r;found=true;}
    if(!found || specialEffectiveTeam(recipient,accounts) || specialState.teamInvites.size()>=512)return false;
    auto before=specialState;specialState.teamInvites[target]=specialState.nextTeamInvite++;
    if(!saveAccount()){specialState=before;return false;}
    if(logFile){fprintf(logFile,"TEAM invite from=%lu to=%lu token=%lu committed=1\n",localUserId,target,specialState.teamInvites[target]);fflush(logFile);}
    specialSay(L"战队邀请已发送，对方登录大厅后可接受或拒绝。");return true;
}
static bool specialJoinTeam(DWORD team) {
    if(reborn::lan::configured())return team && team==nativeLanTeamState.offeredTeam && nativeLanTeamMutation(reborn::lan::TeamJoin);
    reborn::StoreGate gate(root);if(!gate)return false;specialRefreshTeam();
    if(!characterCreated || specialState.team || !team)return false;
    auto accounts=specialAccounts();
    for(const auto& owner:accounts)if(owner.special.team==team && owner.special.teamOwner==owner.id) {
        auto invite=owner.special.teamInvites.find(localUserId);auto declined=specialState.teamDeclined.find(team);
        if(invite==owner.special.teamInvites.end() || !invite->second || (declined!=specialState.teamDeclined.end() && declined->second==invite->second))return false;
        unsigned members=0;for(const auto& r:accounts)if(specialEffectiveTeam(r,accounts)==team)++members;
        if(members>=64)return false;
        auto before=specialState;specialState.team=team;specialState.teamOwner=owner.id;specialState.teamToken=invite->second;
        specialState.teamName=owner.special.teamName;specialState.teamMessage=owner.special.teamMessage;specialState.teamIcon=owner.special.teamIcon;specialState.iconHash=owner.special.iconHash;
        if(!saveAccount()){specialState=before;return false;}
        if(logFile){fprintf(logFile,"TEAM join player=%lu team=%lu token=%lu committed=1\n",localUserId,team,specialState.teamToken);fflush(logFile);}
        specialTeamDetail(team);specialSay(L"已加入战队。");return true;
    }return false;
}
static bool specialRejectTeam() {
    if(reborn::lan::configured())return nativeLanTeamMutation(reborn::lan::TeamReject);
    reborn::StoreGate gate(root);if(!gate || !characterCreated || specialOfferedTo!=localUserId || !specialOfferedTeam || !specialOfferedToken)return false;
    auto before=specialState;specialState.teamDeclined[specialOfferedTeam]=specialOfferedToken;
    if(!saveAccount()){specialState=before;return false;}return true;
}
static bool specialLeaveTeam(bool disband) {
    if(reborn::lan::configured()){
        bool ok=nativeLanTeamMutation(disband?reborn::lan::TeamDisband:reborn::lan::TeamLeave);
        if(ok && disband){BYTE* p=freshCommand(0x7095,0x5003f0);response(p);}return ok;
    }
    reborn::StoreGate gate(root);if(!gate)return false;specialRefreshTeam();
    if(!characterCreated || !specialState.team || (specialState.teamOwner==localUserId)!=disband)return false;
    auto before=specialState;
    if(!disband)specialState.teamDeclined[specialState.team]=specialState.teamToken;
    specialClearTeam(specialState);
    if(!saveAccount()){specialState=before;return false;}
    if(disband){BYTE* p=freshCommand(0x7095,0x5003f0);response(p);}else specialTeamLeftResponse();
    return true;
}
static bool specialKickTeam(DWORD member) {
    if(reborn::lan::configured())return nativeLanTeamMutation(reborn::lan::TeamKick,member);
    reborn::StoreGate gate(root);if(!gate)return false;specialRefreshTeam();
    if(!characterCreated || !specialState.team || specialState.teamOwner!=localUserId || member==localUserId || !specialState.teamInvites.count(member))return false;
    auto before=specialState;specialState.teamInvites.erase(member);specialState.teamOfficers.erase(member);
    if(!saveAccount()){specialState=before;return false;}specialTeamDetail(specialState.team);return true;
}
static bool specialTeamMessage(const std::string& message) {
    if(reborn::lan::configured())return nativeLanTeamMutation(reborn::lan::TeamAnnouncement,0,0,message);
    reborn::StoreGate gate(root);if(!gate)return false;specialRefreshTeam();
    if(!characterCreated || !specialState.team || specialState.teamOwner!=localUserId || message.size()>200)return false;
    auto before=specialState;specialState.teamMessage=message;
    if(!saveAccount()){specialState=before;return false;}specialTeamDetail(specialState.team);return true;
}
static bool specialInstateTeam(DWORD member,DWORD duty) {
    if(reborn::lan::configured())return nativeLanTeamMutation(reborn::lan::TeamDuty,member,duty);
    reborn::StoreGate gate(root);if(!gate || !specialRecoverTeamTransfer())return false;specialRefreshTeam();
    if(!characterCreated || !accountLease.owns(accountFile) || !specialState.team || specialState.teamOwner!=localUserId || member==localUserId || duty>2)return false;
    auto accounts=specialAccounts();NativeAccountRecord target;unsigned found=0;
    for(const auto& r:accounts)if(r.id==member && specialEffectiveTeam(r,accounts)==specialState.team){target=r;++found;}
    if(found!=1)return false;
    if(duty<2) {
        auto before=specialState;
        if(duty)specialState.teamOfficers.insert(member);else specialState.teamOfficers.erase(member);
        if(!saveAccount()){specialState=before;return false;}
    } else {
        if(specialState.nextTeamInvite==0xffffffffu || max(specialState.teamRevision,target.special.teamRevision)==0xffffffffu)return false;
        NativeSpecialState previous=specialState,next=target.special;
        DWORD revision=max(previous.teamRevision,next.teamRevision)+1;
        specialCopyTeam(next,previous);next.teamOwner=member;next.teamRevision=revision;
        next.teamOfficers.erase(member);next.teamOfficers.erase(localUserId);
        next.teamInvites[localUserId]=next.nextTeamInvite++;
        next.teamToken=target.special.teamToken;
        next.teamDeclined=target.special.teamDeclined;
        previous.teamOwner=member;previous.teamRevision=revision;
        previous.teamToken=next.teamInvites[localUserId];previous.teamInvites.clear();previous.teamOfficers=next.teamOfficers;
        if(!specialStageTeamTransfer(accountFile,previous,target.path,next))return false;
        // The intent is now durable. A failed materialization is completed by
        // recovery before the next account operation, never rolled back halfway.
        specialState=previous;bool applied=specialRecoverTeamTransfer();
        if(logFile){fprintf(logFile,"TEAM transfer team=%lu from=%lu to=%lu revision=%lu applied=%d\n",specialState.team,localUserId,member,revision,applied);fflush(logFile);}
        if(!applied){specialSay(L"转让已保存，等待存档恢复完成后刷新战队。");return true;}
    }
    if(logFile){fprintf(logFile,"TEAM duty player=%lu member=%lu duty=%lu committed=1\n",localUserId,member,duty);fflush(logFile);}
    specialTeamDetail(specialState.team);return true;
}
static void specialTeamTick() {
    if(reborn::lan::configured()){if(!matchRunning)nativeLanTeamTick();return;}
    static ULONGLONG last=0;ULONGLONG now=GetTickCount64();if(now-last<2000 || !characterCreated || matchRunning)return;last=now;
    reborn::StoreGate gate(root);if(!gate)return;
    DWORD previous=specialState.team;specialRefreshTeam();
    if(previous && !specialState.team)specialTeamLeftResponse();
    auto accounts=specialAccounts();
    static std::string lastRoster;
    std::string roster=std::to_string(localUserId)+":"+std::to_string(specialState.team)+":"+std::to_string(specialState.teamOwner)+":"+specialState.teamName+":"+specialState.teamMessage+":"+std::to_string(specialState.iconHash);
    for(DWORD officer:specialState.teamOfficers)roster+=":officer="+std::to_string(officer);
    for(const auto& r:accounts)if(specialState.team && specialEffectiveTeam(r,accounts)==specialState.team)roster+=":"+std::to_string(r.id)+":"+std::to_string(specialAccountOnline(r))+":"+std::to_string(r.avatar)+":"+std::to_string(nativeAccountLevel(r.experience))+":"+r.name;
    if(roster!=lastRoster){lastRoster=roster;if(specialState.team)specialTeamDetail(specialState.team);}
    if(specialState.team)return;
    static std::set<std::wstring> shown;
    for(const auto& owner:accounts)if(owner.special.team && owner.special.teamOwner==owner.id) {
        auto invite=owner.special.teamInvites.find(localUserId);auto declined=specialState.teamDeclined.find(owner.special.team);
        if(invite==owner.special.teamInvites.end() || !invite->second || (declined!=specialState.teamDeclined.end() && declined->second==invite->second))continue;
        std::wstring key=std::to_wstring(localUserId)+L":"+std::to_wstring(owner.special.team)+L":"+std::to_wstring(invite->second);
        if(!shown.insert(key).second)continue;
        specialOfferedTeam=owner.special.team;specialOfferedToken=invite->second;specialOfferedTo=localUserId;
        BYTE* p=freshCommand(0x7096,0x4fc100);field<DWORD>(p,28)=localUserId;field<DWORD>(p,32)=owner.special.team;
        text(p+36,owner.name);text(p+64,owner.special.teamName);response(p);break;
    }
}
