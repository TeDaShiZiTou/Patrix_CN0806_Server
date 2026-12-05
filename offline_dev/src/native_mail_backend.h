#pragma once
struct NativeIncomingMail {DWORD from=0;std::string sender;NativeMail mail;};
struct NativeMailStatusTarget {bool gift=false;std::wstring receipt;};
static std::map<DWORD,NativeMailStatusTarget> specialMailSnapshot;
static std::wstring specialMailSnapshotAccount;
static std::vector<NativeIncomingMail> specialIncomingMail(bool includeDeleted=false,const std::vector<NativeAccountRecord>* snapshot=nullptr) {
    std::vector<NativeIncomingMail> result;
    auto loaded=snapshot?std::vector<NativeAccountRecord>():specialAccounts(true);
    const auto& accounts=snapshot?*snapshot:loaded;
    for(const auto& account:accounts)for(const auto& mail:account.special.sentMail)
        if(mail.to==localUserId && !account.special.lanRoutes.count(nativeLanRoute(0,mail.serial)) && (includeDeleted || !specialState.deletedMail.count(mail.id)))
            result.push_back({account.id,account.name,mail});
    for(const auto& entry:specialState.lanInbox){const auto& m=entry.mail;
        if(m.kind || m.to!=localUserId || (!includeDeleted && specialState.deletedMail.count(entry.id)))continue;
        NativeMail letter;letter.id=entry.id;letter.serial=m.serial;letter.to=m.to;letter.time=m.time;letter.recipient=m.recipient;letter.subject=m.subject;letter.body=m.body;
        result.push_back({m.from,m.sender,letter});}
    std::sort(result.begin(),result.end(),[](const auto& a,const auto& b){return a.mail.time!=b.mail.time?a.mail.time<b.mail.time:a.mail.id<b.mail.id;});
    return result;
}
static bool specialSendMail(const std::string& recipient,const std::string& subject,const std::string& body) {
    reborn::StoreGate gate(root);NativeAccountRecord target;
    if(!gate || !characterCreated || recipient.empty() || recipient.size()>48 || subject.size()>128 || body.size()>4096 ||
       subject.find('\0')!=std::string::npos || body.find('\0')!=std::string::npos ||
       !nativeLanMailRecipient(0,recipient,target) || target.id==localUserId ||
       specialState.blacklist.count(target.id) || target.special.blacklist.count(localUserId) ||
       specialState.sentMail.size()>=4096 || specialState.nextMail==0xffffffffu)return false;
    std::set<DWORD> used;auto accounts=specialAccounts(true);
    for(const auto& account:accounts)if(account.id==target.id)for(const auto& incoming:account.special.lanInbox)used.insert(incoming.id);
    for(const auto& account:accounts)for(const auto& m:account.special.sentMail)if(m.to==target.id)used.insert(m.id);
    for(const auto& account:accounts)for(const auto& gift:account.special.outbox)if(gift.to==target.id) {
        DWORD id=(account.id*16777619u)^gift.serial;if(!id)id=1;
        while(!used.insert(id).second)if(++id==0)id=1;
    }
    NativeMail mail;mail.serial=specialState.nextMail;mail.id=(localUserId*16777619u)^mail.serial^0x40000000u;
    if(!mail.id)mail.id=1;while(used.count(mail.id))if(++mail.id==0)mail.id=1;
    mail.to=target.id;mail.time=specialNow();mail.recipient=target.name;mail.subject=subject.empty()?" ":subject;mail.body=body.empty()?" ":body;
    bool network=nativeLanMailEnabled();reborn::lan::MailEnvelope envelope={};
    if(network){envelope=nativeLanEnvelope(mail.to,mail.recipient,0,mail.serial,mail.subject,mail.body);mail.time=envelope.time;if(!nativeLanMailRequest(reborn::lan::MailReserve,envelope))return false;}
    auto before=specialState;specialState.sentMail.push_back(mail);++specialState.nextMail;
    if(network){specialState.lanRoutes.insert(nativeLanRoute(0,mail.serial));specialState.lanOutbox.push_back(envelope);}
    if(!saveAccount()){specialState=before;return false;}
    bool delivered=!network || nativeLanMailRequest(reborn::lan::MailCommit,envelope);
    if(network && !delivered)specialSay(L"邮件已保存，正在等待房主确认投递。重新登录后会继续投递。");
    if(logFile){fprintf(logFile,"MAIL sent id=%lu from=%lu to=%lu serial=%lu committed=1\n",mail.id,localUserId,mail.to,mail.serial);fflush(logFile);}return true;
}
static BYTE* specialMailList() {
    syncNativeLanMail();
    reborn::StoreGate gate(root);if(!gate)return nullptr;
    auto accounts=specialAccounts(true);
    auto gifts=specialIncoming(false,&accounts);auto letters=specialIncomingMail(false,&accounts);DWORD count=(DWORD)(gifts.size()+letters.size());
    if(logFile){fprintf(logFile,"MAIL list user=%lu gifts=%u letters=%u count=%lu\n",localUserId,(unsigned)gifts.size(),(unsigned)letters.size(),count);fflush(logFile);}
    specialMailSnapshot.clear();specialMailSnapshotAccount=accountFile;
    for(const auto& g:gifts)specialMailSnapshot[g.mail]={true,g.receipt};
    for(const auto& m:letters)specialMailSnapshot[m.mail.id]={false,{}};
    BYTE* p=freshCommand(0x4012,0x5008e4);BYTE* rows=allocate((count?count:1)*156);field<WORD>(p,28)=15;
    DWORD i=0;
    // The native UI pages the complete vector eight rows at a time and clears
    // that entire vector. A 40-row truncation hides mail and limits Clear.
    // Keep the existing gift rows and reverse chronological plain-mail order.
    for(const auto& g:gifts){BYTE* row=rows+156*i++;field<BYTE*>(row,0)=va(0x4fcde0);
        auto giftItem=nativeShopItem(g.gift.item);
        text(row+8,characterName);text(row+36,ansi(L"礼物："+std::wstring(giftItem?giftItem->name:L"未知物品")));text(row+64,g.gift.message);
        field<DWORD>(row,92)=g.from;text(row+96,g.sender);field<DWORD>(row,124)=localUserId;field<DWORD>(row,132)=g.gift.item;
        field<WORD>(row,136)=8;field<DWORD>(row,140)=g.mail;field<WORD>(row,144)=8;field<DWORD>(row,148)=(DWORD)(g.time?g.time:specialNow());}
    for(const auto& m:letters){BYTE* row=rows+156*i++;field<BYTE*>(row,0)=va(0x4fcde0);
        text(row+8,m.mail.recipient);text(row+36,m.mail.subject);text(row+64,m.mail.body);
        field<DWORD>(row,92)=m.from;text(row+96,m.sender);field<DWORD>(row,124)=localUserId;
        field<WORD>(row,136)=1;field<DWORD>(row,140)=m.mail.id;field<WORD>(row,144)=specialState.readMail.count(m.mail.id)?1:4;
        field<DWORD>(row,148)=(DWORD)m.mail.time;field<DWORD>(row,152)=1440000;}
    vector(p+32,rows,count,156);response(p);return p;
}
static bool specialSaveMailStatus() {
    // A reader can briefly deny the atomic replacement. Retry the same status
    // mutation with at most 45 ms of retry delay; persistent failures roll back.
    for(unsigned attempt=0;attempt<4;++attempt){if(saveAccount())return true;if(attempt<3)Sleep(15);}
    return false;
}
static bool specialCommitMailStatus(DWORD id,bool remove,const NativeMailStatusTarget& target) {
    if(!target.gift) {
        auto& status=remove?specialState.deletedMail:specialState.readMail;
        if(status.count(id))return true;
        if(status.size()>=4096)return false;
        auto before=specialState;status.insert(id);
        if(!specialSaveMailStatus()){specialState=before;return false;}
        if(logFile){fprintf(logFile,"MAIL status id=%lu deleted=%d committed=1\n",id,remove);fflush(logFile);}return true;
    }
    // Native Clear sends Read + Delete for every row, including attachments.
    // Deletion is a separate tombstone, never an inventory grant/claim receipt.
    {
        if(!remove || specialState.receipts.count(target.receipt) || specialState.deletedGifts.count(target.receipt))return true;
        if(specialState.deletedGifts.size()>=2000)return false;
        auto before=specialState;specialState.deletedGifts.insert(target.receipt);
        if(!specialSaveMailStatus()){specialState=before;return false;}
        if(logFile){fprintf(logFile,"MAIL gift-delete id=%lu committed=1 granted=0\n",id);fflush(logFile);}return true;
    }
}
static bool specialMailStatus(DWORD id,bool remove) {
    if(!characterCreated || !id)return false;
    // A native clear sends two requests per immutable row from the last inbox
    // snapshot. Resolve that account-scoped snapshot without reloading every
    // other account for each row; each recipient status still commits atomically.
    if(specialMailSnapshotAccount==accountFile){auto found=specialMailSnapshot.find(id);
        if(found!=specialMailSnapshot.end())return specialCommitMailStatus(id,remove,found->second);}
    for(const auto& incoming:specialIncomingMail(true))if(incoming.mail.id==id)
        return specialCommitMailStatus(id,remove,{false,{}});
    for(const auto& gift:specialIncoming(true))if(gift.mail==id)
        return specialCommitMailStatus(id,remove,{true,gift.receipt});
    return false;
}
