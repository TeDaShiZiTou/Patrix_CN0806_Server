#pragma once
static void testNativeSpecialSectionReader() {
    auto path=reborn::rootPath()+L"\\special-section-"+std::to_wstring(GetCurrentProcessId())+L".ini";
    check(reborn::atomicText(path,L"[Character]\r\nName=Unchanged\r\n[Special]\r\n;comment\r\n MixedKey = \" quoted interior \" \r\nDuplicate=first\r\ndUPLICATE=second\r\nSingle='single'\r\nEmpty=\r\n[Other]\r\nMixedKey=other\r\n"),"write profile parser compatibility fixture");
    {NativeSpecialSection section(path);NativeSpecialSectionScope scope(section);
        check(section.complete && specialRead(path,L"sPeCiAl",L"mixedkey")==L" quoted interior " && specialRead(path,L"Special",L"Duplicate")==L"first" && specialRead(path,L"Special",L"Single")==L"single" && specialRead(path,L"Special",L"Empty").empty(),"bulk reader preserves comments case spaces quotes and first duplicate key");
        check(specialRead(path,L"Other",L"MixedKey")==L"other" && specialRead(path,L"Character",L"Name")==L"Unchanged","bulk reader separates Special and other account sections");}
    const wchar_t* integers[]={L"",L"abc",L"12abc",L"010",L"0x10",L"-1",L"+12",L"  15  ",L"\"7\"",L"0o12",L"0b101",L"0Xff",L"0O17",L"0B11",L"2147483648",L"4294967296",L"-4294967297",L"\" 7 \"",L"0x",L"+",L"12.5"};
    std::wstring integerText=L"[Numbers]\r\n";
    for(unsigned i=0;i<_countof(integers);++i)integerText+=L"K"+std::to_wstring(i)+L"="+integers[i]+L"\r\n";
    check(reborn::atomicText(path,integerText),"write native decimal hex octal binary sign quote and overflow parity fixture");
    {NativeSpecialSection section(path);NativeSpecialSectionScope scope(section);
        for(unsigned i=0;i<_countof(integers);++i){auto key=L"K"+std::to_wstring(i);
            UINT actual=specialProfileInt(L"nUmBeRs",key.c_str(),12345,path.c_str()),expected=GetPrivateProfileIntW(L"Numbers",key.c_str(),12345,path.c_str());
            if(actual!=expected)printf("PROFILE_INT mismatch index=%u actual=%u expected=%u\n",i,actual,expected);
            check(actual==expected,"bulk integer reader matches the native Windows profile API");}
        check(specialProfileInt(L"Missing",L"K0",-1,path.c_str())==0xffffffffu && specialProfileInt(L"Numbers",L"Missing",12345,path.c_str())==12345,"bulk integer reader preserves missing section key and unsigned defaults");}
    reborn::CombatHistory combat;combat.seconds=180;combat.winStreak=2;combat.bestWinStreak=4;
    combat.modes[5]={6,10,23,9};reborn::WeaponStats weapon;weapon.item=210041500;weapon.shots=100;weapon.hits=30;weapon.finishers=2;weapon.kills=7;combat.weapons[weapon.item]=weapon;
    reborn::TeamCombat team;team.wins=3;team.losses=1;team.draws=2;team.points=17;combat.teams[5]=team;
    check(reborn::atomicText(path,reborn::combatHistoryText(combat)),"write nonzero combat modes weapon kills team records and streaks for reader parity");
    auto nativeCombat=reborn::readCombatHistory(path);NativeSpecialState bulkCombat=readSpecialState(path);
    check(reborn::combatHistoryText(nativeCombat)==reborn::combatHistoryText(bulkCombat.combat) && reborn::combatHistoryText(nativeCombat)==reborn::combatHistoryText(combat),"single snapshot combat reader retains every native version 3 statistic");
    NativeSpecialState fixture;
    for(DWORD n=0;n<2000;++n){fixture.receipts.insert(std::to_wstring(4000000000u+n)+L"_4000000000");fixture.deletedGifts.insert(std::to_wstring(4000000000u+n)+L"_4000000001");}
    check(reborn::atomicText(path,serializeSpecialState(fixture)),"write two 44000-character valid gift-history values");
    auto loaded=readSpecialState(path);
    check(loaded.receipts==fixture.receipts && loaded.deletedGifts==fixture.deletedGifts,"full-length claimed and deleted gift histories round trip exactly");
    NativeMail mail;mail.serial=1;mail.id=2;mail.to=3;mail.recipient="Projection";mail.subject=std::string(128,'s');mail.body=std::string(4096,'b');fixture.sentMail.push_back(mail);
    NativeGift gift;gift.serial=1;gift.to=3;gift.item=414013;gift.recipient="Projection";gift.message="preserved";fixture.outbox.push_back(gift);
    fixture.team=7;fixture.teamOwner=9;fixture.teamName="Metadata";fixture.blacklist.insert(13);fixture.readMail.insert(2);fixture.deletedMail.insert(4);
    check(reborn::atomicText(path,serializeSpecialState(fixture)),"write correspondence and social metadata projection fixture");
    auto metadata=readSpecialState(path,false);
    check(metadata.sentMail.empty() && metadata.outbox.empty() && metadata.team==7 && metadata.teamOwner==9 && metadata.teamName=="Metadata" && metadata.blacklist==fixture.blacklist &&
        metadata.readMail==fixture.readMail && metadata.deletedMail==fixture.deletedMail && metadata.receipts==fixture.receipts && metadata.deletedGifts==fixture.deletedGifts,
        "metadata reads exclude only correspondence bodies and preserve social and durable status fields");
    loaded=readSpecialState(path);
    check(loaded.sentMail.size()==1 && loaded.sentMail[0].body==mail.body && loaded.sentMail[0].subject==mail.subject && loaded.outbox.size()==1 && loaded.outbox[0].message==gift.message,
        "full read after metadata projection retains all original letters and attachments");
    DeleteFileW(path.c_str());
}
// Persist real sender rows once, then exercise the actual mailbox mutations at
// their declared limits. These disposable stores are not gameplay history.
static void testNativeMailCapacity() {
    testNativeSpecialSectionReader();
    auto savedRoot=std::wstring(root);
    auto folder=reborn::rootPath()+L"\\mail-capacity-checks-"+std::to_wstring(GetCurrentProcessId());
    CreateDirectoryW(folder.c_str(),nullptr);wcscpy_s(root,folder.c_str());
    check(loadAccount("CapacityB") && createAccountCharacter("CapacityB",77,150179999),"capacity recipient created");
    DWORD b=localUserId;auto pathB=accountFile;
    check(loadAccount("CapacityA") && createAccountCharacter("CapacityA",77,150179999),"capacity sender created");
    DWORD a=localUserId;auto pathA=accountFile;
    NativeAccountRecord cached;
    check(specialFindAccount(b,{},cached) && cached.experience==0,"populate recipient metadata cache");
    BY_HANDLE_FILE_INFORMATION oldStamp={};check(specialAccountStamp(pathB,oldStamp),"capture original metadata file identity");
    auto replacement=L"[Character]\r\nName=CapacityB\r\nCreated=1\r\n[Progress]\r\nExperience=7\r\n";
    check(reborn::atomicText(pathB,replacement),"atomically replace cached recipient metadata");
    check(specialFindAccount(b,{},cached) && cached.experience==7,"metadata cache invalidates an actual account replacement");
    BY_HANDLE_FILE_INFORMATION replacementStamp={};check(specialAccountStamp(pathB,replacementStamp),"capture equal-length metadata replacement stamp");
    check(reborn::atomicText(pathB,L"[Character]\r\nName=CapacityB\r\nCreated=1\r\n[Progress]\r\nExperience=8\r\n"),"replace cached metadata with equal-length contents");
    HANDLE stampHandle=CreateFileW(pathB.c_str(),FILE_WRITE_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    check(stampHandle!=INVALID_HANDLE_VALUE && SetFileTime(stampHandle,nullptr,nullptr,&replacementStamp.ftLastWriteTime),"preserve timestamp of equal-size atomic replacement");CloseHandle(stampHandle);
    check(specialFindAccount(b,{},cached) && cached.experience==8,"file identity invalidates metadata despite equal size and preserved timestamp");
    NativeSpecialState fullFixture;NativeMail cachedMail;cachedMail.serial=1;cachedMail.id=123;cachedMail.to=a;cachedMail.recipient="CapacityA";cachedMail.subject="Cache";cachedMail.body="first";fullFixture.sentMail.push_back(cachedMail);
    check(reborn::atomicText(pathB,L"[Character]\r\nName=CapacityB\r\nCreated=1\r\n"+serializeSpecialState(fullFixture)),"write complete correspondence cache fixture");
    auto cachedIncoming=specialIncomingMail();
    check(cachedIncoming.size()==1 && cachedIncoming[0].mail.body=="first","cold correspondence snapshot includes the committed complete body");
    BY_HANDLE_FILE_INFORMATION bodyStamp={};check(specialAccountStamp(pathB,bodyStamp),"capture cached complete-body identity");
    fullFixture.sentMail[0].body="later";
    check(reborn::atomicText(pathB,L"[Character]\r\nName=CapacityB\r\nCreated=1\r\n"+serializeSpecialState(fullFixture)),"replace equal-size full body atomically");
    stampHandle=CreateFileW(pathB.c_str(),FILE_WRITE_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    check(stampHandle!=INVALID_HANDLE_VALUE && SetFileTime(stampHandle,nullptr,nullptr,&bodyStamp.ftLastWriteTime),"preserve timestamp on complete-body replacement");CloseHandle(stampHandle);
    cachedIncoming=specialIncomingMail();
    check(cachedIncoming.size()==1 && cachedIncoming[0].mail.body=="later","complete-body cache invalidates file identity despite identical size and timestamp");
    check(reborn::atomicText(pathB,replacement),"restore empty recipient after full-cache isolation checks");
    for(DWORD n=0;n<4095;++n){NativeMail m;m.serial=n+1;m.id=0xf0000000u+n;m.to=b;m.time=1700000000+n;
        m.recipient="CapacityB";m.subject="capacity "+std::to_string(n);m.body="body";specialState.sentMail.push_back(m);}
    specialState.nextMail=4096;
    for(DWORD n=1;n<=2001;++n){NativeGift g;g.serial=n;g.to=b;g.item=414013;g.recipient="CapacityB";g.message="capacity gift";specialState.outbox.push_back(g);}
    specialState.nextGift=2002;
    check(saveAccount(),"4095 letters and 2001 real gift rows commit as one isolated fixture");
    check(loadAccount("CapacityA") && specialState.sentMail.size()==4095 && specialState.outbox.size()==2001,"large sender store round trips without lost rows");
    check(specialSendMail("CapacityB",std::string(128,'s'),std::string(4096,'b')),"4096th mail at exact subject and body limits commits");
    DWORD finalId=specialState.sentMail.back().id;DWORD serial=specialState.nextMail;
    check(!specialSendMail("CapacityB","overflow","body") && specialState.sentMail.size()==4096 && specialState.nextMail==serial,"4097th outgoing mail rejects without consuming serial");
    check(loadAccount("CapacityA") && specialState.sentMail.size()==4096 && specialState.sentMail.back().subject.size()==128 && specialState.sentMail.back().body.size()==4096,"full 4096-row outbox and maximum text survive relogin");
    check(loadAccount("CapacityB"),"load capacity recipient");
    auto incoming=specialIncomingMail();auto gifts=specialIncoming();
    check(incoming.size()==4096 && gifts.size()==2001,"recipient sees every bounded letter and gift");
    for(const auto& m:incoming)if(m.mail.id!=finalId){specialState.readMail.insert(m.mail.id);specialState.deletedMail.insert(m.mail.id);}
    for(unsigned i=0;i<1999;++i)specialState.deletedGifts.insert(gifts[i].receipt);
    check(saveAccount(),"4095 read/delete states and 1999 gift tombstones commit");
    check(loadAccount("CapacityB") && specialState.readMail.size()==4095 && specialState.deletedMail.size()==4095 && specialState.deletedGifts.size()==1999,"large recipient state survives relogin before final mutation");
    BYTE* reply=specialMailList();BYTE* rows=field<BYTE*>(reply,36);
    check(field<BYTE*>(reply,40)-rows==3*156,"capacity inbox contains one letter and two undeleted gifts");
    DWORD gold=accountGold,xp=accountExperience;auto owned=ownedItems;auto counts=itemCounts;auto claimed=specialState.receipts;
    check(specialMailStatus(finalId,false) && specialMailStatus(finalId,true),"4096th actual letter read and delete commit");
    check(specialMailStatus(finalId,false) && specialMailStatus(finalId,true),"full plain-mail status sets retain idempotence");
    check(specialMailStatus(gifts[1999].mail,true) && specialMailStatus(gifts[1999].mail,true),"2000th actual gift deletion commits and remains idempotent");
    check(!specialMailStatus(gifts[2000].mail,true) && specialState.deletedGifts.size()==2000,"2001st gift deletion rejects without losing attachment");
    check(loadAccount("CapacityB") && specialState.readMail.size()==4096 && specialState.deletedMail.size()==4096 && specialState.deletedGifts.size()==2000,"all maximum-size receipt sets survive final relogin");
    check(specialIncomingMail().empty() && specialIncoming().size()==1 && specialIncoming()[0].mail==gifts[2000].mail,"full statuses hide exactly the recorded mail and preserve rejected gift");
    check(accountGold==gold && accountExperience==xp && ownedItems==owned && itemCounts==counts && specialState.receipts==claimed,"capacity deletions never grant gold XP inventory or claim receipts");
    check(loadAccount("CapacityC") && createAccountCharacter("CapacityC",77,150179999),"second independent sender created");auto pathC=accountFile;
    check(specialSendMail("CapacityB","after full receipts","body"),"independent sender can deliver to recipient with full status history");
    check(loadAccount("CapacityB"),"reload full-history recipient for overflow request");
    incoming=specialIncomingMail();check(incoming.size()==1,"new independently sent letter remains visible");
    reply=specialMailList();DWORD overflow=incoming[0].mail.id;
    check(!specialMailStatus(overflow,false) && !specialMailStatus(overflow,true),"4097th actual read and delete reject at declared history limits");
    check(loadAccount("CapacityB") && specialIncomingMail().size()==1 && !specialState.readMail.count(overflow) && !specialState.deletedMail.count(overflow),"rejected overflow mutations preserve visible unread letter after relogin");
    accountLease.release();
    for(const auto& path:{pathA,pathB,pathC}){DeleteFileW(path.c_str());DeleteFileW((path+L".session.lock").c_str());}
    RemoveDirectoryW((folder+L"\\RebornData").c_str());RemoveDirectoryW(folder.c_str());wcscpy_s(root,savedRoot.c_str());
    (void)a;
}
