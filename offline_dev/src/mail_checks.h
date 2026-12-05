#pragma once
static DWORD WINAPI releaseMailReadLock(void* handle){Sleep(20);CloseHandle((HANDLE)handle);return 0;}
static void testNativeMailPaging() {
    check(nativeMailTotalPages(0)==1 && nativeMailTotalPages(792)==99 && nativeMailTotalPages(793)==100 && nativeMailTotalPages(12288)==1536,
        "mail page count preserves empty and two-digit boundaries and supports large inboxes");
    const DWORD calls[]={0x43419f,0x43447a,0x434e0e,0x434e7d,0x43551c,0x45374d};
    check(!installNativeMailPaging(),"mail paging rejects unsupported renderer calls");
    for(DWORD address:calls){BYTE* p=va(address);p[0]=0xe8;field<LONG>(p,1)=(LONG)(va(0x433020)-(p+5));p[5]=0x7f;}
    va(calls[5])[0]=0x90;
    check(!installNativeMailPaging() && va(calls[0])+5+field<LONG>(va(calls[0]),1)==va(0x433020),"mail paging preflights every call before modifying the first");
    va(calls[5])[0]=0xe8;
    for(DWORD address:calls){DWORD ignored;VirtualProtect(va(address),5,PAGE_EXECUTE_READ,&ignored);}
    check(installNativeMailPaging(),"mail paging installs across shared read-only native code pages");
    for(DWORD address:calls){BYTE* p=va(address);MEMORY_BASIC_INFORMATION memory={};VirtualQuery(p,&memory,sizeof(memory));
        check(p[0]==0xe8 && p+5+field<LONG>(p,1)==(BYTE*)nativeMailPage && p[5]==0x7f && memory.Protect==PAGE_EXECUTE_READ,
            "mail paging preserves call boundaries and restores original read-only code permissions");}
    BYTE mail[184]={};BYTE* rows=allocate(113*156);field<BYTE*>(mail,68)=rows;field<BYTE*>(mail,72)=rows+113*156;field<DWORD>(mail,104)=112;
    normalizeNativeMailPage(mail);check(field<DWORD>(mail,104)==112 && field<DWORD>(mail,120)==15,"partial final mailbox page remains reachable");
    field<BYTE*>(mail,72)=rows+112*156;normalizeNativeMailPage(mail);
    check(field<DWORD>(mail,104)==104 && field<DWORD>(mail,120)==14,"deleting the only final row returns to the preceding mailbox page");
    field<BYTE*>(mail,72)=rows;normalizeNativeMailPage(mail);
    check(field<DWORD>(mail,104)==0 && field<DWORD>(mail,120)==1,"clear resets the native mailbox offset and page");
    field<BYTE*>(mail,72)=rows+49*156;field<DWORD>(mail,104)=112;normalizeNativeMailPage(mail);
    check(field<DWORD>(mail,104)==48 && field<DWORD>(mail,120)==7,"shorter refresh clamps a stale mailbox offset");
    field<DWORD>(mail,104)=40;normalizeNativeMailPage(mail);
    check(field<DWORD>(mail,104)==40 && field<DWORD>(mail,120)==6,"valid native mailbox page is retained on refresh");
}
static void testNativeMail() {
    auto savedRoot=std::wstring(root);auto folder=reborn::rootPath()+L"\\mail-checks-"+std::to_wstring(GetCurrentProcessId());
    CreateDirectoryW(folder.c_str(),nullptr);CreateDirectoryW((folder+L"\\RebornData").c_str(),nullptr);wcscpy_s(root,folder.c_str());
    check(loadAccount("MailA") && createAccountCharacter("MailA",77,150179999),"create isolated mail sender");DWORD a=localUserId;auto pathA=accountFile;
    check(loadAccount("MailB") && createAccountCharacter("MailB",77,150179999),"create isolated mail recipient");DWORD b=localUserId;auto pathB=accountFile;
    loadAccount("MailA");DWORD gold=accountGold,xp=accountExperience;auto owned=ownedItems;
    check(!specialSendMail("MailA","subject","body") && !specialSendMail("Missing","subject","body") && specialState.sentMail.empty(),"mail rejects self and unknown recipient without mutations");
    std::string subject=ansi(L"中文邮件：测试"),body="line1:=,\r\nline2\n"+ansi(L"正文");
    check(specialSendMail("MailB",subject,body) && specialState.nextMail==2 && specialState.sentMail.size()==1,"offline plain mail commits once in sender outbox");
    DWORD id=specialState.sentMail[0].id;
    check(accountGold==gold && accountExperience==xp && ownedItems==owned,"plain mail preserves currency, XP and inventory");
    loadAccount("MailB");auto incoming=specialIncomingMail();
    check(incoming.size()==1 && incoming[0].from==a && incoming[0].mail.to==b && incoming[0].mail.id==id && incoming[0].mail.subject==subject && incoming[0].mail.body==body,"recipient reads exact persisted sender, target, subject and multiline body");
    check(!specialMailStatus(id+1,false) && !specialMailStatus(id+1,true),"foreign mail status IDs are rejected");
    auto good=accountFile;accountFile=folder+L"\\missing\\unwritable.ini";
    check(!specialMailStatus(id,false) && specialState.readMail.empty(),"failed mail-read commit rolls back local status");accountFile=good;
    check(specialMailStatus(id,false) && specialMailStatus(id,false),"mark-read is idempotent");
    loadAccount("MailB");check(specialState.readMail.count(id) && specialIncomingMail().size()==1,"read status persists and retains inbox message");
    BYTE* readReply=specialMailList();BYTE* readRow=field<BYTE*>(readReply,36);
    check(field<WORD>(readRow,144)==1,"refreshed read message uses original native read flag");
    good=accountFile;accountFile=folder+L"\\missing\\unwritable.ini";
    check(!specialMailStatus(id,true) && specialState.deletedMail.empty(),"failed mail-delete commit restores inbox status");accountFile=good;
    check(specialMailStatus(id,true) && specialMailStatus(id,true),"delete receipt is idempotent");
    loadAccount("MailB");check(specialState.deletedMail.count(id) && specialIncomingMail().empty(),"deleted mail stays absent after relogin");
    check(specialRemoveFriend(a,true),"recipient can block sender");loadAccount("MailA");
    check(!specialSendMail("MailB","blocked","body") && specialState.nextMail==2,"recipient blacklist rejects mail even while offline");
    loadAccount("MailB");check(specialUnblock(a),"clear temporary mail blacklist");loadAccount("MailA");
    specialState.blacklist.insert(b);check(!specialSendMail("MailB","blocked","body"),"sender blacklist rejects outgoing mail");specialState.blacklist.erase(b);
    check(!specialSendMail("MailB",std::string(129,'s'),"body") && !specialSendMail("MailB","subject",std::string(4097,'b')),"oversized subject and body rejected before save");
    good=accountFile;accountFile=folder+L"\\missing\\unwritable.ini";
    check(!specialSendMail("MailB","failed","body") && specialState.nextMail==2 && specialState.sentMail.size()==1,"failed mail send restores outbox and next serial");accountFile=good;
    check(specialSendMail("MailB","second","body") && specialState.sentMail.back().id!=id,"second message receives independent persistent mail ID");
    loadAccount("MailB");BYTE* reply=specialMailList();BYTE* row=field<BYTE*>(reply,36);
    check(field<BYTE*>(reply,40)-row==156 && field<DWORD>(row,92)==a && field<DWORD>(row,124)==b && field<WORD>(row,136)==1 && field<WORD>(row,144)==4 && !field<DWORD>(row,132),"native inbox row has actual sender/recipient and unread plain-mail flags, no attachment");
    check(!specialClaim(field<DWORD>(row,140)) && !ownedItems.count(414013),"plain mail cannot be claimed as a gift attachment");
    loadAccount("MailA");NativeGift gift;gift.serial=1;gift.to=b;gift.item=414013;gift.recipient="MailB";gift.message="mixed mailbox fixture";
    specialState.outbox.push_back(gift);specialState.nextGift=2;
    DWORD collision=(a*16777619u)^gift.serial;if(!collision)collision=1;specialState.sentMail.back().id=collision;
    check(saveAccount(),"persist deliberate plain-mail and gift hash collision fixture");
    loadAccount("MailB");auto gifts=specialIncoming();
    check(gifts.size()==1 && gifts[0].mail!=collision && !specialClaim(collision),"gift probing reserves persistent plain-mail IDs and prevents wrong attachment claims");
    reply=specialMailList();row=field<BYTE*>(reply,36);
    check(field<BYTE*>(reply,40)-row==312 && field<WORD>(row,136)==8 && field<DWORD>(row,132)==414013 &&
        field<WORD>(row+156,136)==1 && !field<DWORD>(row+156,132),"mixed native inbox retains distinct gift and plain-mail attachment rows");
    check(specialClaim(gifts[0].mail) && itemCounts.at(414013)==1 && !specialClaim(gifts[0].mail) &&
        specialIncomingMail().size()==1,"mixed mailbox gift grants once while retaining plain letter");
    // Keep the earlier probed ID reserved after its claim.
    loadAccount("MailA");gift.serial=(a*16777619u)^(collision+2);gift.message="collision successor";
    specialState.outbox.push_back(gift);check(saveAccount(),"persist collision successor after earlier gift claim");
    loadAccount("MailB");gifts=specialIncoming();
    check(gifts.size()==1 && gifts[0].mail==collision+2 && specialIncoming(true).size()==2 && specialIncoming(true)[0].mail==collision+1,
        "claimed collision keeps its ID reserved for the next gift");
    auto successor=gifts[0];good=accountFile;accountFile=folder+L"\\missing\\unwritable.ini";
    check(!specialMailStatus(successor.mail,true) && specialState.deletedGifts.empty() && specialIncoming().size()==1,"failed gift deletion rolls back tombstone and keeps attachment available");accountFile=good;
    HANDLE reader=CreateFileW(accountFile.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    check(reader!=INVALID_HANDLE_VALUE,"open a transient reader that denies atomic replacement");
    check(!specialMailStatus(successor.mail,true) && specialState.deletedGifts.empty(),"persistent sharing conflict rolls back the gift deletion without grants");CloseHandle(reader);
    reader=CreateFileW(accountFile.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    check(reader!=INVALID_HANDLE_VALUE,"reopen the reader for bounded retry recovery");
    HANDLE release=CreateThread(nullptr,0,releaseMailReadLock,reader,0,nullptr);check(release!=nullptr,"release the temporary mail reader asynchronously");
    check(specialMailStatus(successor.mail,true),"mail status retries a short sharing conflict without granting an attachment");
    check(WaitForSingleObject(release,1000)==WAIT_OBJECT_0,"temporary mail reader was released");CloseHandle(release);
    check(specialMailStatus(successor.mail,false) && specialMailStatus(successor.mail,true) && specialMailStatus(successor.mail,true),"gift read and delete are idempotent without claim");
    loadAccount("MailB");check(specialIncoming().empty() && specialState.deletedGifts.count(successor.receipt) && !specialState.receipts.count(successor.receipt) &&
        itemCounts.at(414013)==1 && !specialClaim(successor.mail),"deleted attachment stays absent after relogin without grants or claim receipts");
    // More than forty gifts previously hid all ordinary letters. One atomic
    // fixture commit avoids confusing list coverage with repeated send timing.
    loadAccount("MailA");
    for(DWORD n=0;n<57;++n){NativeMail m;m.serial=specialState.nextMail++;m.id=0x100000+n;m.to=b;m.time=1700000000+n;
        m.recipient="MailB";m.subject="page "+std::to_string(n);m.body="body "+std::to_string(n);specialState.sentMail.push_back(m);}
    for(DWORD n=0;n<43;++n){NativeGift g;g.serial=100+n;g.to=b;g.item=414013;g.recipient="MailB";g.message="clear attachment "+std::to_string(n);specialState.outbox.push_back(g);}
    check(saveAccount(),"persist large mixed inbox fixture");
    loadAccount("MailB");gifts=specialIncoming();incoming=specialIncomingMail();reply=specialMailList();row=field<BYTE*>(reply,36);
    DWORD count=(DWORD)(field<BYTE*>(reply,40)-row)/156;std::set<DWORD> rowIds;DWORD plain=0,attachments=0;
    for(DWORD n=0;n<count;++n){BYTE* r=row+156*n;rowIds.insert(field<DWORD>(r,140));if(field<WORD>(r,136)==8)++attachments;else ++plain;}
    check(count==101 && attachments==43 && plain==58 && rowIds.size()==count,"complete native vector includes all letters and over-forty attachments with unique IDs");
    check(field<DWORD>(row+156*43,140)==0x100000 && field<DWORD>(row+156*(43+56),140)==0x100038,"oldest and newest dated letters remain reachable in original reverse-render order");
    gold=accountGold;xp=accountExperience;owned=ownedItems;auto counts=itemCounts;auto claimed=specialState.receipts;
    for(DWORD n=0;n<count;++n){DWORD mail=field<DWORD>(row+156*n,140);check(specialMailStatus(mail,false) && specialMailStatus(mail,true),"native Read/Delete clear pair commits for each complete-vector row");}
    loadAccount("MailB");reply=specialMailList();
    check(field<BYTE*>(reply,36)==field<BYTE*>(reply,40) && specialIncomingMail().empty() && specialIncoming().empty(),"clear removes every page after relogin");
    check(accountGold==gold && accountExperience==xp && ownedItems==owned && itemCounts==counts && specialState.receipts==claimed,
        "mixed inbox clear preserves currency XP inventory and genuine claim receipts");
    for(const auto& g:gifts)check(!specialClaim(g.mail),"cleared attachment cannot be granted later");
    loadAccount("MailA");check(specialSendMail("MailB","after clear","new body"),"sender can deliver new mail after large clear");
    loadAccount("MailB");check(specialIncomingMail().size()==1 && specialIncomingMail()[0].mail.subject=="after clear","new mail after clear survives old deletion tombstones");
    reply=specialMailList();DWORD freshId=field<DWORD>(field<BYTE*>(reply,36),140);loadAccount("MailA");
    check(!specialMailStatus(freshId,true),"mailbox status snapshot cannot delete a different account's letter");
    loadAccount("MailB");check(specialIncomingMail().size()==1,"foreign snapshot attempt preserves the actual recipient inbox");
    accountLease.release();DeleteFileW(pathA.c_str());DeleteFileW(pathB.c_str());
    DeleteFileW((pathA+L".session.lock").c_str());DeleteFileW((pathB+L".session.lock").c_str());
    RemoveDirectoryW((folder+L"\\RebornData").c_str());RemoveDirectoryW(folder.c_str());wcscpy_s(root,savedRoot.c_str());
}
