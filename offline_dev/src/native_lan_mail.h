#pragma once
static BYTE* specialMailList();
static bool nativeLanMailSynchronizing=false;
static bool nativeLanMailEnabled(){
#ifdef REBORN_PAGE_QA
    if(GetEnvironmentVariableA("REBORN_PAGE_QA_MAIL_BASELINE",nullptr,0))return false;
#endif
    return reborn::lan::configured();
}
static bool nativeLanMailProfile(){
    if(!nativeLanMailEnabled() || !syncLanChatProfile())return false;
    reborn::lan::ChatRegistration value={};value.peer.id=localUserId;value.peer.avatar=avatarId;
    value.peer.experience=accountExperience;value.peer.sex=characterSex;strncpy_s(value.peer.name,characterName.c_str(),_TRUNCATE);
    for(DWORD id:specialState.blacklist)value.blocked[value.blockedCount++]=id;
    static reborn::lan::ChatRegistration previous={};static DWORD identity=0;
    if(identity==reborn::pvp::participantId() && !memcmp(&previous,&value,sizeof(value)))return true;
    std::vector<BYTE> reply;
    if(!sharedLobby.networkRequest(reborn::lan::MailProfile,&value,sizeof(value),reply) || reply.size()!=1 || reply[0]!=1)return false;
    previous=value;identity=reborn::pvp::participantId();return true;
}
static bool nativeLanMailRecipient(DWORD id,const std::string& name,NativeAccountRecord& target){
    if(!nativeLanMailEnabled())return specialFindAccount(id,name,target);
    if(name.size()>=64 || name.find('\0')!=std::string::npos || !nativeLanMailProfile())return false;
    reborn::lan::MailQuery query={};query.id=id;memcpy(query.name,name.data(),name.size());std::vector<BYTE> reply;
    if(!sharedLobby.networkRequest(reborn::lan::MailLookup,&query,sizeof(query),reply) || reply.size()!=sizeof(reborn::lan::ChatPeer))return false;
    reborn::lan::ChatPeer peer={};memcpy(&peer,reply.data(),sizeof(peer));
    if(!peer.id || peer.id==localUserId || !reborn::lan::mailText(peer.name,true))return false;
    target={};target.id=peer.id;target.name=peer.name;target.avatar=peer.avatar;target.experience=peer.experience;target.sex=(WORD)peer.sex;
    // Affection requires an online, current reciprocal relationship. Cached
    // offline relationship proposals do not authorize a new affection gift.
    std::vector<reborn::lan::BuddyPeer> online;
    if(lanBuddyDirectory(online))for(const auto& value:online)if(value.peer.id==peer.id){target=specialLanAccount(value);break;}
    return true;
}
static reborn::lan::MailEnvelope nativeLanEnvelope(DWORD to,const std::string& recipient,DWORD kind,DWORD serial,
    const std::string& subject,const std::string& body,DWORD item=0,DWORD affection=0){
    reborn::lan::MailEnvelope m={};m.from=localUserId;m.to=to;m.kind=kind;m.serial=serial;m.item=item;m.affection=affection;m.time=specialNow();
    strncpy_s(m.sender,characterName.c_str(),_TRUNCATE);strncpy_s(m.recipient,recipient.c_str(),_TRUNCATE);
    strncpy_s(m.subject,(subject.empty()?" ":subject.c_str()),_TRUNCATE);strncpy_s(m.body,(body.empty()?" ":body.c_str()),_TRUNCATE);return m;
}
static bool nativeLanMailRequest(DWORD operation,const reborn::lan::MailEnvelope& m){
#ifdef REBORN_PAGE_QA
    if(operation==reborn::lan::MailCommit && GetEnvironmentVariableA("REBORN_PAGE_QA_MAIL_PAUSE_COMMIT",nullptr,0))return false;
#endif
    std::vector<BYTE> reply;
    return sharedLobby.networkRequest(operation,&m,sizeof(m),reply) && reply.size()==1 && reply[0]==1;
}
static std::wstring nativeLanReceipt(const reborn::lan::MailEnvelope& m){return L"lan_"+std::to_wstring(m.from)+L"_"+std::to_wstring(m.serial);}
static DWORD nativeLanInboxId(const reborn::lan::MailEnvelope& m){
    std::set<DWORD> used=specialState.readMail;used.insert(specialState.deletedMail.begin(),specialState.deletedMail.end());
    for(const auto& inbox:specialState.lanInbox)used.insert(inbox.id);
    auto accounts=specialAccounts(true);
    for(const auto& account:accounts)for(const auto& letter:account.special.sentMail)
        if(letter.to==localUserId && !account.special.lanRoutes.count(nativeLanRoute(0,letter.serial)))used.insert(letter.id);
    for(const auto& account:accounts)for(const auto& gift:account.special.outbox){
        if(gift.to!=localUserId || account.special.lanRoutes.count(nativeLanRoute(1,gift.serial)))continue;
        DWORD id=(account.id*16777619u)^gift.serial;if(!id)id=1;while(!used.insert(id).second)if(++id==0)id=1;
    }
    DWORD candidate=(m.from*16777619u)^m.serial^(m.kind?0xa1000000u:0xa0000000u);if(!candidate)candidate=1;
    while(used.count(candidate))if(++candidate==0)candidate=1;return candidate;
}
static void syncNativeLanMail(){
    if(nativeLanMailSynchronizing || !characterCreated || !nativeLanMailProfile())return;
    struct Guard{Guard(){nativeLanMailSynchronizing=true;}~Guard(){nativeLanMailSynchronizing=false;}} guard;
#ifdef REBORN_PAGE_QA
    if(GetEnvironmentVariableA("REBORN_PAGE_QA_MAIL_PAUSE_SYNC",nullptr,0))return;
#endif
    static DWORD user=0,identity=0;static ULONGLONG after=0;static size_t published=0;
    if(user!=localUserId || identity!=reborn::pvp::participantId()){user=localUserId;identity=reborn::pvp::participantId();after=0;published=0;}
    for(unsigned count=0;published<specialState.lanOutbox.size() && count<4;++count){const auto& m=specialState.lanOutbox[published];
        // A host restart retains reservations. A different host can accept the
        // committed sender journal again; receiver identity deduplicates it.
        if(!nativeLanMailRequest(reborn::lan::MailCommit,m) &&
           (!nativeLanMailRequest(reborn::lan::MailReserve,m) || !nativeLanMailRequest(reborn::lan::MailCommit,m)))break;
        ++published;
    }
    std::vector<BYTE> reply;
    if(!sharedLobby.networkRequest(reborn::lan::MailPoll,&after,sizeof(after),reply) || reply.size()%sizeof(reborn::lan::MailDelivery) || reply.size()>32*sizeof(reborn::lan::MailDelivery))return;
    if(reply.empty())return;
    auto before=specialState;bool changed=false;ULONGLONG next=after;
    for(size_t offset=0;offset<reply.size();offset+=sizeof(reborn::lan::MailDelivery)){
        reborn::lan::MailDelivery delivery={};memcpy(&delivery,reply.data()+offset,sizeof(delivery));const auto& m=delivery.mail;
        if(!reborn::lan::validMail(m) || m.to!=localUserId || delivery.sequence<=next || (m.kind && !nativeShopItem(m.item))){specialState=before;return;}
        auto found=std::find_if(specialState.lanInbox.begin(),specialState.lanInbox.end(),[&](const auto& old){return old.mail.from==m.from && old.mail.kind==m.kind && old.mail.serial==m.serial;});
        if(found!=specialState.lanInbox.end()){if(memcmp(&found->mail,&m,sizeof(m))){specialState=before;return;}}
        else {if(specialState.lanInbox.size()>=4096)break;NativeLanInbox entry;entry.mail=m;entry.id=nativeLanInboxId(m);specialState.lanInbox.push_back(entry);changed=true;}
        next=delivery.sequence;
    }
    if(changed && !saveAccount()){specialState=before;if(logFile){fprintf(logFile,"LANMAIL inbox-save committed=0 retry=1\n");fflush(logFile);}return;}
    after=next;
    if(changed && logFile){fprintf(logFile,"LANMAIL inbox-save committed=1 count=%u cursor=%llu\n",(unsigned)specialState.lanInbox.size(),after);fflush(logFile);}
    if(changed)specialMailList();
}
