#pragma once
static void testNativeLanMailRecords(){
    auto previous=specialState;DWORD previousUser=localUserId;specialState={};localUserId=202;
    reborn::lan::MailEnvelope letter={};letter.from=101;letter.to=202;letter.serial=1;letter.time=42;
    strcpy_s(letter.sender,"Sender");strcpy_s(letter.recipient,"Recipient");
    memset(letter.subject,'s',128);memset(letter.body,'b',4096);letter.body[1]='\r';letter.body[2]='\n';letter.body[3]='\t';
    check(reborn::lan::validMail(letter),"maximum LAN envelope includes canonical padding and full byte limits");
    reborn::lan::MailEnvelope decoded={};auto text=nativeLanEnvelopeText(letter);
    check(nativeReadLanEnvelope(text,decoded) && !memcmp(&decoded,&letter,sizeof(letter)),"maximum LAN body, CRLF and tab round trip exact wire bytes");
    check(!nativeReadLanEnvelope(text+L":unexpected",decoded),"LAN journal rejects unexpected trailing fields");
    auto bad=letter;((BYTE*)&bad)[sizeof(bad)-1]=1;
    check(!reborn::lan::validMail(bad),"noncanonical LAN padding cannot enter a durable journal");
    NativeLanInbox ordinary;ordinary.mail=letter;ordinary.id=nativeLanInboxId(letter);specialState.lanInbox.push_back(ordinary);
    auto gift=letter;gift.kind=1;gift.item=414013;gift.serial^=0x01000000u;memset(gift.body,0,sizeof(gift.body));strcpy_s(gift.body,"Gift");
    check(((gift.from*16777619u)^gift.serial^0xa1000000u)==ordinary.id,"cross-kind fixture deliberately collides at the native mailbox ID");
    NativeLanInbox attachment;attachment.mail=gift;attachment.id=nativeLanInboxId(gift);specialState.lanInbox.push_back(attachment);
    check(attachment.id && attachment.id!=ordinary.id,"LAN ordinary mail and gift collisions get distinct durable IDs");
    specialState.lanRoutes.insert(nativeLanRoute(letter.kind,letter.serial));specialState.lanOutbox.push_back(letter);
    specialState.readMail.insert(ordinary.id);specialState.deletedMail.insert(ordinary.id);specialState.receipts.insert(nativeLanReceipt(gift));
    auto path=reborn::rootPath()+L"\\lan-mail-records-"+std::to_wstring(GetCurrentProcessId())+L".ini";
    check(reborn::atomicText(path,serializeSpecialState(specialState)),"persist independent LAN inbox, sender journal and statuses");
    auto loaded=readSpecialState(path);
    check(loaded.lanInbox.size()==2 && loaded.lanInbox[0].id==ordinary.id && loaded.lanInbox[1].id==attachment.id &&
        loaded.lanOutbox.size()==1 && !memcmp(&loaded.lanOutbox[0],&letter,sizeof(letter)) &&
        loaded.lanRoutes==specialState.lanRoutes && loaded.readMail==specialState.readMail &&
        loaded.deletedMail==specialState.deletedMail && loaded.receipts==specialState.receipts,
        "LAN IDs, wire payload, routing and claim/read/delete markers survive reload together");
    auto metadata=readSpecialState(path,false);
    check(metadata.lanRoutes==specialState.lanRoutes && metadata.lanInbox.empty() && metadata.lanOutbox.empty(),
        "metadata-only account scans retain routes without retaining correspondence bodies");
    specialState=loaded;
    auto incoming=specialIncoming(true);auto letters=specialIncomingMail(true);
    check(incoming.size()==1 && incoming[0].mail==attachment.id && incoming[0].time==gift.time && letters.size()==1 && letters[0].mail.id==ordinary.id,
        "native gift and plain-mail consumers retain assigned IDs and original received time");
    check(specialIncoming().empty() && specialIncomingMail().empty(),"closed LAN gift and deleted letter remain hidden after reload");
    DeleteFileW(path.c_str());specialState=previous;localUserId=previousUser;
}
