#pragma once
static reborn::lan::TeamPollReply nativeLanTeamState={};
static reborn::lan::TeamView nativeLanTeamPresented={};
static DWORD nativeLanTeamUser=0;
static DWORD nativeLanTeamAnnouncedUser=0,nativeLanTeamAnnouncedTeam=0;
static std::string nativeLanTeamAnnouncedMessage;
static void* __fastcall nativeLanTeamAppendAnnouncement(void* destination,void*,const char* message){
    auto append=field<void* (__thiscall*)(void*,const char*)>(va(0x4f484c),0);
    if(reborn::lan::configured()){
        std::string value=message?message:"";
        bool repeated=nativeLanTeamAnnouncedUser==localUserId && nativeLanTeamAnnouncedTeam==specialState.team && nativeLanTeamAnnouncedMessage==value;
        nativeLanTeamAnnouncedUser=localUserId;nativeLanTeamAnnouncedTeam=specialState.team;nativeLanTeamAnnouncedMessage=value;
        if(repeated)return destination;
    }
    return append(destination,message);
}
static bool installNativeLanTeamAnnouncement(){
    BYTE* call=va(0x4550bb);const BYTE expected[]={0xff,0x15,0x4c,0x48,0x4f,0x00};
    if(memcmp(call,expected,sizeof(expected)))return false;
    BYTE replacement[6]={0xe8,0,0,0,0,0x90};field<LONG>(replacement,1)=(LONG)((BYTE*)nativeLanTeamAppendAnnouncement-(call+5));
    DWORD protection=0;if(!VirtualProtect(call,sizeof(replacement),PAGE_EXECUTE_READWRITE,&protection))return false;
    memcpy(call,replacement,sizeof(replacement));VirtualProtect(call,sizeof(replacement),protection,&protection);
    FlushInstructionCache(GetCurrentProcess(),call,sizeof(replacement));return true;
}
static void nativeLanTeamChannel(){
    BYTE* app=field<BYTE*>(va(0x53966c),0),*combo=app?field<BYTE*>(app+6104,1252):nullptr;if(!combo)return;
    HMODULE gui=GetModuleHandleW(L"RMGUI.dll");
    auto item=(BYTE* (__thiscall*)(void*,unsigned))GetProcAddress(gui,"?GetItem@CDXComboBox@RMDXF@@QAEPAUComboBoxItem@2@I@Z");
    auto data=(void* (__thiscall*)(void*,int))GetProcAddress(gui,"?GetItemData@CDXComboBox@RMDXF@@QAEPAXH@Z");
    auto add=(DWORD (__thiscall*)(void*,const wchar_t*,void*,BYTE))GetProcAddress(gui,"?AddItem@CDXComboBox@RMDXF@@QAEJPB_WPAXF@Z");
    auto remove=(void (__thiscall*)(void*,unsigned))GetProcAddress(gui,"?RemoveItem@CDXComboBox@RMDXF@@QAEXI@Z");
    auto selected=(void* (__thiscall*)(void*))GetProcAddress(gui,"?GetSelectedData@CDXComboBox@RMDXF@@QAEPAXXZ");
    auto choose=(DWORD (__thiscall*)(void*,unsigned))GetProcAddress(gui,"?SetSelectedByIndex@CDXComboBox@RMDXF@@QAEJI@Z");
    if(!item || !data || !add || !remove || !selected || !choose)return;
    int found=-1;for(unsigned i=0;i<16 && item(combo,i);++i)if((DWORD)(ULONG_PTR)data(combo,(int)i)==8){found=(int)i;break;}
    if(specialState.team && found<0)add(combo,L"战队",(void*)8,0);
    if(!specialState.team && found>=0){if((DWORD)(ULONG_PTR)selected(combo)==8)choose(combo,0);remove(combo,(unsigned)found);}
}
static std::string nativeLanTeamEndpoint(){char value[128]={};GetEnvironmentVariableA("REBORN_LAN_ENDPOINT",value,sizeof(value));return value;}
static bool nativeLanTeamEnabled(){
#ifdef REBORN_PAGE_QA
    if(GetEnvironmentVariableA("REBORN_PAGE_QA_TEAM_BASELINE",nullptr,0))return false;
#endif
    return reborn::lan::configured() && characterCreated;
}
static bool nativeLanTeamRequest(const reborn::lan::TeamRequest& q){
    if(!nativeLanTeamEnabled() || !syncLanChatProfile())return false;
    std::vector<BYTE> reply;return sharedLobby.networkRequest(reborn::lan::TeamMutate,&q,sizeof(q),reply) && reply.size()==1 && reply[0]==1;
}
static NativeAccountRecord nativeLanTeamOwner(const reborn::lan::TeamSummary& s){
    NativeAccountRecord r;r.id=s.owner;r.special.team=s.id;r.special.teamOwner=s.owner;r.special.teamName=s.name;r.special.teamMessage=s.message;r.special.iconHash=s.iconHash;return r;
}
static BYTE* nativeLanTeamDetail(DWORD id){
    const auto& view=nativeLanTeamState.view;if(!id || id!=view.summary.id || nativeLanTeamUser!=localUserId)return nullptr;
    auto owner=nativeLanTeamOwner(view.summary);const reborn::lan::TeamMember* leader=nullptr;
    for(const auto& m:view.members)if(m.peer.id==view.summary.owner){leader=&m;owner.name=m.peer.name;owner.sex=(WORD)m.peer.sex;owner.avatar=m.peer.avatar;owner.experience=m.peer.experience;break;}
    if(!leader)return nullptr;
    BYTE* p=freshCommand(0x70a4,0x500864);BYTE* row=p+28;specialTeamBase(row,owner,view.summary.points);field<BYTE*>(row,0)=va(0x4fc314);text(row+64,owner.special.teamMessage);
    specialBuddyRow(row+92,owner,2);field<BYTE>(row+92,44)=leader->online?1:0;field<DWORD>(row+92,48)=leader->online;
    field<DWORD>(row,44)=view.summary.members;
    field<DWORD>(row,48)=view.summary.wins;field<DWORD>(row,52)=view.summary.losses;field<DWORD>(row,56)=view.summary.points;
    for(int group=0;group<2;++group){
        std::vector<const reborn::lan::TeamMember*> members;
        for(const auto& m:view.members)if(m.peer.id && m.duty!=2 && (m.duty==1)==(group==0))members.push_back(&m);
        BYTE* list=allocate(max(size_t(1),members.size())*68);
        for(size_t i=0;i<members.size();++i){reborn::lan::BuddyPeer peer={};peer.peer=members[i]->peer;
            BYTE* entry=list+68*i;specialBuddyRow(entry,specialLanAccount(peer),group==0?1:0);field<BYTE>(entry,44)=members[i]->online?1:0;field<DWORD>(entry,48)=members[i]->online;}
        vector(row+160+group*16,list,(DWORD)members.size(),68);
    }
    response(p);return p;
}
static bool nativeLanTeamValidView(const reborn::lan::TeamView& view){
    const auto& s=view.summary;if(!s.id){reborn::lan::TeamView empty={};return !memcmp(&view,&empty,sizeof(view));}
    if(s.id>=0x80000000u || !s.owner || !s.revision || !s.members || s.members>64 || !reborn::lan::mailText(s.name,true) ||
       !reborn::lan::mailText(s.message) || view.iconSize>4096)return false;
    std::set<DWORD> ids;DWORD owners=0;
    for(DWORD i=0;i<64;++i){const auto& m=view.members[i];reborn::lan::TeamMember empty={};
        if(i>=s.members){if(memcmp(&m,&empty,sizeof(m)))return false;continue;}
        if(!m.peer.id || m.peer.id>=0x80000000u || m.peer.sex>65535 || !reborn::lan::mailText(m.peer.name,true) ||
           m.online>1 || m.duty>2 || !m.token || !ids.insert(m.peer.id).second || ((m.duty==2)!=(m.peer.id==s.owner)))return false;
        owners+=m.duty==2;
    }
    if(owners!=1 || !ids.count(localUserId))return false;
    if(view.iconSize){std::string bytes((const char*)view.icon,view.iconSize);if(specialIconHash(bytes)!=s.iconHash)return false;}
    else if(s.iconHash)return false;
    for(size_t i=view.iconSize;i<sizeof(view.icon);++i)if(view.icon[i])return false;return true;
}
static bool nativeLanTeamSync(bool notify,bool force){
    static ULONGLONG last=0;ULONGLONG now=GetTickCount64();
    if(!nativeLanTeamEnabled())return false;
    if(nativeLanTeamUser!=localUserId){nativeLanTeamState={};nativeLanTeamPresented={};nativeLanTeamUser=localUserId;last=0;}
    // The 0x7018 login reply replaces retail profile storage. Publish team
    // notifications only after that reply has initialized the current player.
    BYTE* profile=field<BYTE*>(va(0x539670),0);
    notify=notify && responses.count(0x7018) && profile && field<DWORD>(profile,4)==localUserId;
    if(!force && now-last<500)return true;
    // Silent reads must not postpone the next native UI notification.
    if(notify)last=now;
    if(!syncLanChatProfile())return false;
    if(specialState.lanTeamPaid.action){
        if(specialState.lanTeamEndpoint!=nativeLanTeamEndpoint())return false;
        auto q=specialState.lanTeamPaid;
        if(q.action!=reborn::lan::TeamCreateReserve && q.action!=reborn::lan::TeamIconReserve)return false;
#ifdef REBORN_PAGE_QA
        if(GetEnvironmentVariableA("REBORN_PAGE_QA_TEAM_PAUSE_COMMIT",nullptr,0))return false;
#endif
        q.action=q.action==reborn::lan::TeamCreateReserve?reborn::lan::TeamCreateCommit:reborn::lan::TeamIconCommit;
        if(!nativeLanTeamRequest(q))return false;
        auto previous=specialState;specialState.lanTeamPaid={};specialState.lanTeamEndpoint.clear();
        if(!saveAccount()){specialState=previous;return false;}
        if(logFile){fprintf(logFile,"LANTEAM paid recovered team=%lu action=%lu serial=%lu\n",q.team,q.action,q.serial);fflush(logFile);}
    }
    auto contribution=specialState.combat.teams.find(specialState.team);
    if(specialState.team && contribution!=specialState.combat.teams.end()){
        const auto& stats=contribution->second;reborn::lan::TeamContribution value={specialState.team,stats.wins,stats.losses,stats.draws,stats.points};std::vector<BYTE> acknowledgement;
        sharedLobby.networkRequest(reborn::lan::TeamContributionPublish,&value,sizeof(value),acknowledgement);
    }
    std::vector<BYTE> reply;
    if(!sharedLobby.networkRequest(reborn::lan::TeamPoll,nullptr,0,reply) || reply.size()!=sizeof(reborn::lan::TeamPollReply))return false;
    reborn::lan::TeamPollReply next={};memcpy(&next,reply.data(),sizeof(next));
    if(!nativeLanTeamValidView(next.view) || !reborn::lan::mailText(next.inviter) || !reborn::lan::mailText(next.teamName) ||
       (next.offeredTeam && (!next.offeredToken || next.view.summary.id)))return false;
    // A broker reservation without a local debit is an interrupted, unpaid
    // attempt. Release it before it can block another name or leadership change.
    if(next.pending.action){reborn::lan::TeamRequest abort={};abort.action=reborn::lan::TeamPaidAbort;abort.team=next.pending.team;abort.serial=next.pending.serial;
        if(!nativeLanTeamRequest(abort))return false;next.pending={};}
    bool changed=memcmp(&next.view,&nativeLanTeamState.view,sizeof(next.view))!=0;
    nativeLanTeamState=next;specialClearTeam(specialState);
    const auto& view=next.view;const auto& s=view.summary;
    if(!s.id){nativeLanTeamAnnouncedUser=0;nativeLanTeamAnnouncedTeam=0;nativeLanTeamAnnouncedMessage.clear();}
    if(s.id){specialState.team=s.id;specialState.teamOwner=s.owner;specialState.teamName=s.name;specialState.teamMessage=s.message;
        specialState.teamRevision=s.revision;specialState.iconHash=s.iconHash;specialState.teamIcon.assign((const char*)view.icon,view.iconSize);
        for(const auto& m:view.members)if(m.peer.id){if(m.duty==1)specialState.teamOfficers.insert(m.peer.id);if(m.peer.id==localUserId)specialState.teamToken=m.token;}}
    if(notify && memcmp(&view,&nativeLanTeamPresented,sizeof(view))){
        DWORD old=nativeLanTeamPresented.summary.id;nativeLanTeamPresented=view;
        if(old && !s.id){BYTE* p=freshCommand(0x709c,0x4fe738);field<DWORD>(p,28)=localUserId;response(p);}
        if(s.id){if(old!=s.id){auto owner=nativeLanTeamOwner(s);BYTE* p=freshCommand(0x7092,0x5003d0);specialTeamBase(p+28,owner);response(p);}nativeLanTeamDetail(s.id);
            if(view.iconSize){BYTE* p=freshCommand(0x70a6,0x4ff154);field<DWORD>(p,28)=s.id;field<DWORD>(p,32)=s.iconHash;text(p+36,specialState.teamIcon);response(p);}}
    }
    if(changed && logFile){fprintf(logFile,"LANTEAM snapshot team=%lu owner=%lu members=%lu revision=%lu icon=%lu\n",s.id,s.owner,s.members,s.revision,s.iconHash);fflush(logFile);}
    return true;
}
static bool nativeLanTeamMutation(DWORD action,DWORD target=0,DWORD value=0,const std::string& message={}){
    if(!nativeLanTeamSync(true,true) || specialState.lanTeamPaid.action || message.size()>200 || message.find('\0')!=message.npos)return false;
    reborn::lan::TeamRequest q={};q.action=action;q.team=specialState.team;q.target=target;q.value=value;
    if(action==reborn::lan::TeamJoin || action==reborn::lan::TeamReject){q.team=nativeLanTeamState.offeredTeam;q.value=nativeLanTeamState.offeredToken;}
    memcpy(q.message,message.data(),message.size());if(!nativeLanTeamRequest(q))return false;
    if(logFile){fprintf(logFile,"LANTEAM mutation action=%lu team=%lu target=%lu value=%lu\n",action,q.team,target,q.value);fflush(logFile);}
    nativeLanTeamSync(true,true);return true;
}
static bool nativeLanTeamPaidMutation(reborn::lan::TeamRequest q,DWORD badge){
    if(!nativeLanTeamSync(true,true) || specialState.lanTeamPaid.action || specialState.nextLanTeamOperation==0xffffffffu || !specialActive(badge))return false;
    q.serial=specialState.nextLanTeamOperation;
    if(q.action==reborn::lan::TeamCreateReserve){
        if(specialState.team)return false;
        q.team=((localUserId^(q.serial*2654435761u)^GetTickCount())&0x7ffffffeu)+1;
    }else if(!specialState.team || specialState.teamOwner!=localUserId)return false;
    if(!nativeLanTeamRequest(q))return false;
    NativeSpecialSnapshot before;
    if(!specialConsume(badge))return false;
    specialState.lanTeamPaid=q;specialState.lanTeamEndpoint=nativeLanTeamEndpoint();++specialState.nextLanTeamOperation;
    if(!saveAccount()){
        before.restore();reborn::lan::TeamRequest abort={};abort.action=reborn::lan::TeamPaidAbort;abort.team=q.team;abort.serial=q.serial;nativeLanTeamRequest(abort);return false;
    }
    specialInventoryResponse(badge);
    if(!nativeLanTeamSync(true,true))specialSay(L"战队操作和道具扣除已保存，重新连接原房主后会继续提交，不会重复扣除。");
    return true;
}
static void nativeLanTeamTick(){
    if(!nativeLanTeamSync(true))return;
    const auto& next=nativeLanTeamState;if(specialState.team || !next.offeredTeam)return;
    static std::set<std::string> shown;
    auto key=nativeLanTeamEndpoint()+":"+std::to_string(localUserId)+":"+std::to_string(next.offeredTeam)+":"+std::to_string(next.offeredToken);
    if(!shown.insert(key).second)return;
    BYTE* p=freshCommand(0x7096,0x4fc100);field<DWORD>(p,28)=localUserId;field<DWORD>(p,32)=next.offeredTeam;text(p+36,next.inviter);text(p+64,next.teamName);response(p);
}
static std::vector<reborn::lan::TeamSummary> nativeLanTeams(){
    std::vector<BYTE> bytes;std::vector<reborn::lan::TeamSummary> result;
    if(!nativeLanTeamSync(false) || !sharedLobby.networkRequest(reborn::lan::TeamDirectory,nullptr,0,bytes) || bytes.size()%sizeof(reborn::lan::TeamSummary) || bytes.size()>512*sizeof(reborn::lan::TeamSummary))return result;
    result.resize(bytes.size()/sizeof(reborn::lan::TeamSummary));if(!bytes.empty())memcpy(result.data(),bytes.data(),bytes.size());
    for(const auto& s:result)if(!s.id || !s.owner || !s.members || s.members>64 || !reborn::lan::mailText(s.name,true) || !reborn::lan::mailText(s.message))return {};return result;
}
static BYTE* nativeLanTeamRank(int requested,DWORD ownTeam,DWORD requestedCount,DWORD kind){
    auto teams=nativeLanTeams();kind=min(4u,kind);
    std::sort(teams.begin(),teams.end(),[&](const auto& a,const auto& b){
        if(kind==0){int order=_stricmp(a.name,b.name);if(order)return order<0;}
        if(kind==1 && a.points!=b.points)return a.points>b.points;
        if(kind==2){ULONGLONG left=ULONGLONG(a.wins)*max(1u,b.wins+b.losses),right=ULONGLONG(b.wins)*max(1u,a.wins+a.losses);if(left!=right)return left>right;}
        if(kind==3 && a.members!=b.members)return a.members>b.members;
        if(kind==4){DWORD left=specialTeamLevel(a.points),right=specialTeamLevel(b.points);if(left!=right)return left>right;}
        return a.id<b.id;});
    DWORD limit=min(10u,max(1u,requestedCount)),offset=requested<0?0u:(DWORD)requested;
    if(requested==-1)for(size_t i=0;i<teams.size();++i)if(teams[i].id==ownTeam){offset=(DWORD)i/limit*limit;break;}
    offset=min(offset,teams.empty()?0u:(DWORD)teams.size()-1);DWORD count=min(limit,(DWORD)teams.size()-offset);
    BYTE* p=freshCommand(0x7074,0x500844);field<DWORD>(p,28)=(DWORD)teams.size();field<DWORD>(p,32)=kind;
    BYTE* rows=allocate(max(1u,count)*64);
    for(DWORD i=0;i<count;++i){BYTE* row=rows+i*64;const auto& s=teams[offset+i];specialTeamBase(row,nativeLanTeamOwner(s),s.points);field<BYTE*>(row,0)=va(0x4fc23c);field<DWORD>(row,44)=s.wins;field<DWORD>(row,48)=s.losses;field<DWORD>(row,52)=s.members;field<DWORD>(row,56)=s.points;field<DWORD>(row,60)=offset+i+1;}
    vector(p+36,rows,count,64);response(p);return p;
}
