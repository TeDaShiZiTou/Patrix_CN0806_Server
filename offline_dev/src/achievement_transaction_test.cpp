// Console-only production transaction checks. No retail executable or GUI DLL is loaded.
#include "native_backend.cpp"
#include <cstdio>
#include <stdexcept>
#include <vector>

static unsigned checks=0, purchaseOk=0, purchaseFailed=0;
static unsigned purchaseGrants=0,catalogAwards=0;
static std::vector<DWORD> granted;
static std::vector<DWORD> grantStars;
static void require(bool ok,const char* message) {
    std::printf("%s %s\n",ok?"PASS":"FAIL",message);std::fflush(stdout);
    if(!ok)throw std::runtime_error(message);++checks;
}
static LRESULT CALLBACK transactionReceiver(HWND window,UINT message,WPARAM value,LPARAM extra) {
    if(message==0x7056) {
        BYTE* packet=(BYTE*)value;
        if(field<BYTE*>(packet,0)!=va(0x500370))return -1;
        granted.push_back(field<DWORD>(packet,28));grantStars.push_back(field<DWORD>(packet,32));return 0;
    }
    if(message==0x7025){++purchaseOk;return 0;}
    if(message==0x7024){++purchaseFailed;return 0;}
    return DefWindowProcW(window,message,value,extra);
}
static void drainTransactions() {
    MSG message={};while(PeekMessageW(&message,nullptr,0,0,PM_REMOVE)){TranslateMessage(&message);DispatchMessageW(&message);}
}
static unsigned grantCount(DWORD code) {
    unsigned count=0;for(DWORD grantedCode:granted)if(grantedCode==code)++count;return count;
}
static void evaluateProductionProgress() {
    // This is the evaluator called by the real lobby tick. The GUI/root
    // eligibility gate remains outside this console-only transaction test.
    {std::lock_guard<std::mutex> lock(accountMutex);checkProgressAchievements();}
    drainTransactions();
}
static void buyOne() {
    BYTE packet[64]={};field<WORD>(packet,4)=0x7023;
    field<WORD>(packet,28)=4;field<DWORD>(packet,32)=414006;
    unsigned before=purchaseOk;
    require(sendLocal(nullptr,nullptr,packet)==1,"production request dispatcher accepts the native purchase command");
    drainTransactions();require(purchaseOk==before+1 && !purchaseFailed,"purchase emits one original success response");
}
static void markRead(DWORD code) {
    BYTE packet[64]={};field<WORD>(packet,4)=0x7057;field<DWORD>(packet,28)=code;
    require(sendLocal(nullptr,nullptr,packet)==1,"production request dispatcher accepts original achievement-read command");
    drainTransactions();
}
int wmain(int argc,wchar_t** argv) {
    int result=0;HWND window=nullptr;std::wstring ownerFile,viewerFile,evaluatorFile,socialOwnerFile,socialFriendFile,legacyHistoryFile;
    std::vector<std::wstring> socialHistoryFiles;
    try {
        const auto directory=reborn::rootPath();
        const std::wstring suffix=L"\\offline_dev\\test_runtime\\unit\\achievement-transactions";
        require(argc==3 && !wcscmp(argv[1],L"--qa-root") && !_wcsicmp(directory.c_str(),argv[2]) &&
            directory.size()>=suffix.size() && !_wcsicmp(directory.substr(directory.size()-suffix.size()).c_str(),suffix.c_str()),
            "test executable is restricted to its fixed QA unit subdirectory");
        require(!reborn::lan::configured(),"console transaction test has no LAN endpoint or service connection");
        require(!GetModuleHandleW(L"Game.exe") && !GetModuleHandleW(L"RMGUI.dll") && !GetModuleHandleW(L"patrix_md.dll"),
            "test starts without loading a retail executable, GUI or battle core");
        wcscpy_s(root,directory.c_str());
        game=(BYTE*)VirtualAlloc(nullptr,0x200000,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
        require(game!=nullptr,"allocate isolated retail global storage for native packet routing");
        BYTE* center=allocate(790000),*app=allocate(10000),*profile=allocate(1000);
        require(center && app && profile,"allocate isolated native packet center and account placeholders");
        field<BYTE*>(va(0x532b70),0)=center;field<BYTE*>(va(0x53966c),0)=app;field<BYTE*>(va(0x539670),0)=profile;
        WNDCLASSW type={};type.lpfnWndProc=transactionReceiver;type.hInstance=GetModuleHandleW(nullptr);type.lpszClassName=L"AchievementTransactionChecks";
        require(RegisterClassW(&type)!=0,"register the message-only native response receiver");
        window=CreateWindowW(type.lpszClassName,L"",0,0,0,0,0,HWND_MESSAGE,nullptr,type.hInstance,nullptr);
        require(window!=nullptr && !IsWindowVisible(window),"response receiver is a non-visible message-only window");
        field<HWND>(center,789620)=window;
        const std::string owner="AchievementPurchase-"+std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64());
        require(loadAccount(owner) && !characterCreated,"create a fresh isolated account without seeded progression");ownerFile=accountFile;
        require(createAccountCharacter("AchievementPurchaseQA",77,150179999),"production character creation commits its original welcome balance");
        require(accountGold==600000 && !accountExperience && !specialState.goldSpent && specialState.achievementEarned.empty(),"welcome balance is not spending and the new account has no achievements");
        legacyHistoryFile=directory+L"\\legacy-partner-history.ini";
        const char legacyHistoryText[]="[Special]\r\nVersion=1\r\nPartner=7002\r\nPartnerKind=2\r\n[Achievements]\r\nVersion=1\r\nEarned=4038,\r\n";
        HANDLE legacyFile=CreateFileW(legacyHistoryFile.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
        require(legacyFile!=INVALID_HANDLE_VALUE,"create a legacy-format migration fixture inside the fixed QA workspace");
        DWORD legacyWritten=0;bool legacyWriteOk=WriteFile(legacyFile,legacyHistoryText,(DWORD)(sizeof(legacyHistoryText)-1),&legacyWritten,nullptr) && legacyWritten==sizeof(legacyHistoryText)-1;
        CloseHandle(legacyFile);
        const auto legacyState=readSpecialState(legacyHistoryFile);
        require(legacyWriteOk && legacyState.partner==7002 && legacyState.partnerHistory.empty() && legacyState.coupleHistory.empty() &&
            DeleteFileW(legacyHistoryFile.c_str())!=0,
            "legacy current-partner data never fabricates either lifetime history");
        legacyHistoryFile.clear();
        const auto equipmentBefore=equipmentText();const auto combatBefore=specialState.combat;
        evaluateProductionProgress();
        require(grantCount(1001)==1 && !grantCount(4001) && specialState.achievementEarned==std::set<DWORD>{1001},"production progress evaluator grants only the natural new-character condition");
        const auto originalCombat=specialState.combat;specialState.combat.modes[6].games=50;
        require(!verifyAchievement(3002) && !specialState.achievementEarned.count(3002) &&
            !specialState.achievementUnread.count(3002) && !readSpecialState(ownerFile).achievementEarned.count(3002) &&
            !grantCount(3002),"production verifier blocks a qualified chained award until its native prerequisite is earned");
        specialState.combat=originalCombat;
        for(unsigned count=1;count<=4;++count){
            buyOne();evaluateProductionProgress();
            require(accountGold==600000-1000*count && specialState.goldSpent==1000*count && itemCounts.at(414006)==count,
                "real purchase atomically debits the catalog price and records spending and inventory");
            require(!specialState.achievementEarned.count(4001) && !readSpecialState(ownerFile).achievementEarned.count(4001) && !grantCount(4001),
                "each genuine below-threshold balance leaves the 5000-G achievement unearned");
        }
        buyOne();
        require(accountGold==595000 && specialState.goldSpent==5000 && itemCounts.at(414006)==5 && achievementProgressPending,
            "fifth real purchase reaches the threshold and marks production progress pending");
        evaluateProductionProgress();const auto saved=readSpecialState(ownerFile);
        require(grantCount(4001)==1 && grantCount(1001)==1 && granted.size()==2,"automatic evaluator emits exactly one original grant for the real spending threshold");
        require(saved.achievementEarned==std::set<DWORD>({1001,4001}) && saved.achievementUnread==saved.achievementEarned && achievementStars(saved.achievementEarned)==4 && saved.goldSpent==5000,
            "native earned bits, unread bits, stars and genuine spending are durable");
        evaluateProductionProgress();evaluateProductionProgress();
        require(granted.size()==2 && accountGold==595000 && !accountExperience && equipmentText()==equipmentBefore && specialState.combat.modes.empty() && combatBefore.modes.empty(),
            "repeated automatic checks duplicate neither awards nor currency and do not invent match history");
        markRead(1001);markRead(4001);
        require(readSpecialState(ownerFile).achievementUnread.empty(),"original read commands persist removal of both unread markers");
        require(loadAccount(owner) && accountGold==595000 && !accountExperience && specialState.goldSpent==5000 && itemCounts.at(414006)==5,
            "actual relogin restores all real purchase transactions without reissuing welcome gold");
        evaluateProductionProgress();
        require(granted.size()==2 && specialState.achievementEarned==std::set<DWORD>({1001,4001}) && specialState.achievementUnread.empty(),
            "relogin and automatic checking preserve earned/read state without replaying notifications");
        purchaseGrants=(unsigned)granted.size();
        require(loadAccount(owner+"-viewer") && !characterCreated && specialState.achievementEarned.empty() && !specialState.goldSpent,
            "another isolated identity cannot inherit spending or granted achievements");viewerFile=accountFile;
        const std::string evaluator=owner+"-catalog";
        require(loadAccount(evaluator) && createAccountCharacter("AchievementCatalogQA",77,150179999),
            "create an isolated account for automatic catalogue evaluator checks");
        evaluatorFile=accountFile;
        specialState.combat.modes[6].games=50;
        require(saveAccount(),"persist synthetic recorded-match counters for the production progress evaluator");
        granted.clear();grantStars.clear();
        HANDLE locked=CreateFileW(evaluatorFile.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,0,nullptr);
        require(locked!=INVALID_HANDLE_VALUE,"hold the synthetic account without delete sharing to force the ordered batch commit to fail");
        {std::lock_guard<std::mutex> lock(accountMutex);checkProgressAchievements();}
        drainTransactions();
        require(granted.empty() && specialState.achievementEarned.empty() && specialState.achievementUnread.empty() &&
            readSpecialState(evaluatorFile).achievementEarned.empty(),
            "failed catalogue batch rolls back all newly eligible bits and emits no partial notifications");
        CloseHandle(locked);
        evaluateProductionProgress();
        require(granted==std::vector<DWORD>({1001,3001,3002}) &&
            grantStars==std::vector<DWORD>({1,2,4}) &&
            specialState.achievementEarned==std::set<DWORD>({1001,3001,3002}) &&
            specialState.achievementUnread==specialState.achievementEarned,
            "automatic catalogue evaluation grants a threshold chain in native row order with one notification per award");
        const auto evaluatorSaved=readSpecialState(evaluatorFile);
        require(evaluatorSaved.combat.modes.at(6).games==50 &&
            evaluatorSaved.achievementEarned==specialState.achievementEarned &&
            evaluatorSaved.achievementUnread==specialState.achievementUnread,
            "synthetic match progress and ordered awards persist in the isolated account");
        catalogAwards=(unsigned)granted.size();
        const DWORD savedSocialUser=localUserId;const bool savedSocialCharacter=characterCreated;
        const auto savedSocialState=specialState;localUserId=7001;characterCreated=true;specialState={};
        const DWORD localFriend=7002,remoteFriend=7003;specialState.friends[localFriend]=3;
        NativeAccountRecord localFriendRecord;localFriendRecord.id=localFriend;localFriendRecord.special.friends[7001]=3;
        std::vector<NativeAccountRecord> localFriendAccounts={localFriendRecord};
        require(achievementKindAutoEvaluated(34) && !achievementKindAutoEvaluated(35) &&
            achievementMutualFriendCountForState(specialState,7001,localFriendAccounts,nullptr)==1,
            "only the catalogue-defined reciprocal-friend counter is enabled and both persisted follow lists count");
        require(achievementSpecAutoEvaluated(*achievementSpec(4037)) && achievementSpecAutoEvaluated(*achievementSpec(4038)) &&
            achievementSpecAutoEvaluated(*achievementSpec(4039)) && achievementSpecAutoEvaluated(*achievementSpec(4040)) &&
            achievementSpecAutoEvaluated(*achievementSpec(4041)),
            "current and lifetime relationship rows are enabled with separate evidence sources");
        specialState.affection[localFriend]=99;
        require(achievementFriendAffectionCountForState(specialState,7001,localFriendAccounts,nullptr)==0,
            "reciprocal friend affection below 100 does not satisfy the natural threshold");
        specialState.affection[localFriend]=100;
        require(achievementFriendAffectionCountForState(specialState,7001,localFriendAccounts,nullptr)==1,
            "a reciprocal friend with affection exactly 100 counts once");
        localFriendRecord.special.friends.clear();localFriendAccounts[0]=localFriendRecord;
        require(achievementMutualFriendCountForState(specialState,7001,localFriendAccounts,nullptr)==0 &&
            achievementFriendAffectionCountForState(specialState,7001,localFriendAccounts,nullptr)==0,
            "a one-way local follow cannot count toward friendship or affection achievements");
        localFriendRecord.special.friends[7001]=3;localFriendRecord.special.blacklist.insert(7001);localFriendAccounts[0]=localFriendRecord;
        require(achievementMutualFriendCountForState(specialState,7001,localFriendAccounts,nullptr)==0 &&
            achievementFriendAffectionCountForState(specialState,7001,localFriendAccounts,nullptr)==0,
            "the other account blocking the owner excludes reciprocal friendship and affection progress");
        localFriendRecord.special.blacklist.clear();localFriendAccounts[0]=localFriendRecord;specialState.blacklist.insert(localFriend);
        require(achievementMutualFriendCountForState(specialState,7001,localFriendAccounts,nullptr)==0 &&
            achievementFriendAffectionCountForState(specialState,7001,localFriendAccounts,nullptr)==0,
            "the owner blocking the other account excludes reciprocal friendship and affection progress");
        specialState.blacklist.clear();specialState.friends[remoteFriend]=3;
        reborn::lan::BuddyPeer remotePeer={};remotePeer.peer.id=remoteFriend;
        std::vector<reborn::lan::BuddyPeer> livePeers={remotePeer};
        require(achievementMutualFriendCountForState(specialState,7001,{},&livePeers)==0,
            "a LAN friend with no reciprocal follow is not counted");
        require(specialRefreshLanFriendPeerDirectory(livePeers),"LAN directory first records the connected friend state");
        livePeers[0].followsYou=1;
        require(specialRefreshLanFriendPeerDirectory(livePeers) &&
            achievementMutualFriendCountForState(specialState,7001,{},&livePeers)==1,
            "a LAN peer changing to follow the owner refreshes state and reaches the reciprocal counter");
        require(!specialRefreshLanFriendPeerDirectory(livePeers),"an unchanged LAN reciprocal state produces no repeated progress edge");
        livePeers[0].followsYou=0;
        require(specialRefreshLanFriendPeerDirectory(livePeers) &&
            achievementMutualFriendCountForState(specialState,7001,{},&livePeers)==0,
            "a LAN peer removing its follow refreshes the reciprocal counter to zero");
        livePeers[0].followsYou=1;livePeers[0].blockedYou=1;
        require(achievementMutualFriendCountForState(specialState,7001,{},&livePeers)==0,
            "a LAN peer blocking the owner cannot count as mutual friendship");
        specialState.affection[remoteFriend]=100;livePeers[0].blockedYou=0;
        require(achievementFriendAffectionCountForState(specialState,7001,{},&livePeers)==1,
            "a live reciprocal LAN friend at the affection threshold counts once");
        livePeers[0].blockedYou=1;
        require(achievementFriendAffectionCountForState(specialState,7001,{},&livePeers)==0,
            "a LAN block excludes an otherwise qualified affection friend");
        livePeers[0].blockedYou=0;specialState.partner=remoteFriend;specialState.partnerKind=2;
        livePeers[0].partnerKind=2;specialState.affection[remoteFriend]=1499;
        require(achievementQualifiedPartnerForState(specialState,7001,{},&livePeers,2)==0,
            "a reciprocal confirmed partner one point below 1500 cannot earn the partner row");
        specialState.affection[remoteFriend]=1500;
        require(achievementQualifiedPartnerForState(specialState,7001,{},&livePeers,2)==1 &&
            achievementQualifiedPartnerForState(specialState,7001,{},&livePeers,1)==0,
            "a mutual kind-2 partner at exactly 1500 qualifies only for the partner achievement");
        specialState.partnerKind=1;livePeers[0].partnerKind=1;
        require(achievementQualifiedPartnerForState(specialState,7001,{},&livePeers,1)==1 &&
            achievementQualifiedPartnerForState(specialState,7001,{},&livePeers,2)==0,
            "a mutual kind-1 partner qualifies only for the couple achievement");
        livePeers[0].followsYou=0;
        require(achievementQualifiedPartnerForState(specialState,7001,{},&livePeers,1)==0,
            "one-sided friendship cannot qualify a selected partner");
        livePeers[0].followsYou=1;livePeers[0].blockedYou=1;
        require(achievementQualifiedPartnerForState(specialState,7001,{},&livePeers,1)==0,
            "a partner who blocks the owner cannot qualify a relationship achievement");
        localUserId=savedSocialUser;characterCreated=savedSocialCharacter;specialState=savedSocialState;

        const auto socialEarned=specialState.achievementEarned;
        const auto socialUnread=specialState.achievementUnread;
        for(DWORD code:{4039u,4041u}) {
            const auto* spec=achievementSpec(code);
            require(spec!=nullptr,"shipped social achievement retains its catalogue row");
            specialState.achievementEarned=socialEarned;
            specialState.achievementUnread=socialUnread;
            std::vector<DWORD> prerequisiteChain;DWORD prerequisite=spec->prerequisite;
            while(prerequisite){prerequisiteChain.push_back(prerequisite);const auto* prior=achievementSpec(prerequisite);require(prior!=nullptr,"social prerequisite resolves in the native catalogue");prerequisite=prior->prerequisite;}
            for(auto it=prerequisiteChain.rbegin();it!=prerequisiteChain.rend();++it){specialState.achievementEarned.insert(*it);specialState.achievementUnread.insert(*it);}
            const auto before=specialState.achievementEarned;
            require(achievementSpecAutoEvaluated(*spec) && !awardAchievement(*spec,currentAchievementValues()) && specialState.achievementEarned==before &&
                !specialState.achievementUnread.count(code) && !grantCount(code),
                "five-partner rows remain unmet without five separately persisted identities");
        }
        specialState.achievementEarned=socialEarned;specialState.achievementUnread=socialUnread;
        const std::string socialOwnerName=owner+"-mutual-owner",socialFriendName=owner+"-mutual-friend";
        require(loadAccount(socialOwnerName) && createAccountCharacter("MutualFriendOwner",77,150179999),
            "create isolated owner for durable reciprocal-friend progress");
        const DWORD socialOwnerId=localUserId;socialOwnerFile=accountFile;
        require(loadAccount(socialFriendName) && createAccountCharacter("MutualFriendPeer",77,150179999),
            "create isolated peer for durable reciprocal-friend progress");
        const DWORD socialFriendId=localUserId;socialFriendFile=accountFile;
        require(socialOwnerId!=socialFriendId,"isolated reciprocal-friend accounts have distinct identities");
        require(specialFriend(socialOwnerId),"persist the peer's native one-way friend action");
        require(loadAccount(socialOwnerName) && currentAchievementValues().value[34]==0,
            "persisted one-way relationship remains below the mutual-friend threshold");
        specialState.affection[socialFriendId]=100;
        require(saveAccount() && currentAchievementValues().value[35]==0,
            "a one-way relationship cannot reach the affection-friend threshold even at 100");
        require(specialFriend(socialFriendId) && currentAchievementValues().value[34]==1 && currentAchievementValues().value[35]==1,
            "the owner's native follow action makes the 100-affection reciprocal friend eligible");
        granted.clear();grantStars.clear();
        HANDLE socialLocked=CreateFileW(socialOwnerFile.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,0,nullptr);
        require(socialLocked!=INVALID_HANDLE_VALUE,"hold the qualified social account without delete sharing");
        {std::lock_guard<std::mutex> lock(accountMutex);checkProgressAchievements();}
        drainTransactions();
        require(granted.empty() && specialState.achievementEarned.empty() && specialState.achievementUnread.empty() &&
            !readSpecialState(socialOwnerFile).achievementEarned.count(4036) && !readSpecialState(socialOwnerFile).achievementEarned.count(4037),
            "failed atomic save rolls back reciprocal-friend and affection awards without a success response");
        CloseHandle(socialLocked);
        evaluateProductionProgress();
        require(granted==std::vector<DWORD>({1001,4036,4037}) && grantStars==std::vector<DWORD>({1,3,7}) &&
            readSpecialState(socialOwnerFile).achievementEarned==std::set<DWORD>({1001,4036,4037}),
            "natural reciprocal friendship and affection commit the prerequisite chain in catalogue order");
        evaluateProductionProgress();
        require(granted==std::vector<DWORD>({1001,4036,4037}) && readSpecialState(socialOwnerFile).achievementUnread==std::set<DWORD>({1001,4036,4037}),
            "re-evaluation cannot duplicate durable reciprocal-friend or affection awards");

        specialState.partner=socialFriendId;specialState.partnerKind=2;specialState.affection[socialFriendId]=1499;
        require(saveAccount() && currentAchievementValues().value[36]==0,
            "a chosen kind-2 partner below 1500 affection does not qualify");
        require(loadAccount(socialFriendName),"load the reciprocal friend to commit the other side of the partner choice");
        specialState.partner=socialOwnerId;specialState.partnerKind=2;
        require(saveAccount(),"persist the reciprocal kind-2 partner selection");
        require(loadAccount(socialOwnerName) && currentAchievementValues().value[36]==0,
            "one-sided kind-2 selection and 1499 affection remain below the partner threshold");
        specialState.affection[socialFriendId]=1500;
        require(saveAccount() && currentAchievementValues().value[36]==1 && currentAchievementValues().value[37]==0,
            "mutually confirmed kind-2 partnership reaches exactly 1500 and does not imply a couple");
        HANDLE partnerLocked=CreateFileW(socialOwnerFile.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,0,nullptr);
        require(partnerLocked!=INVALID_HANDLE_VALUE,"hold the qualified partner account to exercise relationship-award rollback");
        const auto partnerEarnedBefore=specialState.achievementEarned;
        {std::lock_guard<std::mutex> lock(accountMutex);checkProgressAchievements();}
        drainTransactions();
        require(granted==std::vector<DWORD>({1001,4036,4037}) && specialState.achievementEarned==partnerEarnedBefore &&
            specialState.partnerHistory.empty() && readSpecialState(socialOwnerFile).partnerHistory.empty() &&
            !readSpecialState(socialOwnerFile).achievementEarned.count(4038),
            "failed relationship save rolls back both new history and its 4038 award");
        CloseHandle(partnerLocked);
        evaluateProductionProgress();
        require(granted==std::vector<DWORD>({1001,4036,4037,4038}) && grantStars.back()==12 &&
            readSpecialState(socialOwnerFile).achievementEarned.count(4038) &&
            readSpecialState(socialOwnerFile).partnerHistory==std::set<DWORD>({socialFriendId}),
            "the current mutual kind-2 partner and its history commit once after an atomic retry");

        specialState.partnerKind=1;specialState.affection[socialFriendId]=1499;
        require(saveAccount(),"persist a current kind-1 relationship below its affection threshold");
        require(loadAccount(socialFriendName),"reload the other account before switching its native relationship kind");
        specialState.partnerKind=1;require(saveAccount(),"persist the reciprocal kind-1 relationship choice");
        require(loadAccount(socialOwnerName) && currentAchievementValues().value[36]==1 && currentAchievementValues().value[37]==0,
            "kind-2 lifetime history remains one while a kind-1 couple at 1499 is not current-qualified");
        specialState.affection[socialFriendId]=1500;
        require(saveAccount() && currentAchievementValues().value[37]==1 && currentAchievementValues().value[36]==1,
            "the mutual kind-1 couple qualifies at 1500 while kind-2 lifetime history remains separate");
        evaluateProductionProgress();
        require(granted==std::vector<DWORD>({1001,4036,4037,4038,4040}) && grantStars.back()==17 &&
            readSpecialState(socialOwnerFile).achievementEarned.count(4040) &&
            !readSpecialState(socialOwnerFile).achievementEarned.count(4039) && !readSpecialState(socialOwnerFile).achievementEarned.count(4041) &&
            readSpecialState(socialOwnerFile).coupleHistory==std::set<DWORD>({socialFriendId}),
            "current kind-1 affection grants 4040 and records exactly one distinct couple");

        struct HistoryPeer {std::string name;DWORD id;};
        std::vector<HistoryPeer> historyPeers={{socialFriendName,socialFriendId}};
        for(unsigned i=0;i<3;++i) {
            const std::string peerName=socialOwnerName+"-history-"+std::to_string(i+1);
            require(loadAccount(peerName) && createAccountCharacter("PartnerHistoryQA",77,150179999),
                "create an isolated unique relationship-history peer");
            const DWORD peerId=localUserId;socialHistoryFiles.push_back(accountFile);
            require(peerId!=socialOwnerId,"history peer identity is distinct from the owner");
            require(loadAccount(socialOwnerName) && specialFriend(peerId),"persist the owner's reciprocal-history friend entry");
            require(loadAccount(peerName) && specialFriend(socialOwnerId),"persist the peer's reciprocal-history friend entry");
            require(loadAccount(socialOwnerName),"reload the history owner before setting verified affection");
            specialState.affection[peerId]=1500;
            require(saveAccount(),"persist the relationship-history affection threshold");
            require(loadAccount(peerName),"reload a new peer before its reciprocal kind-2 selection");
            specialState.partner=socialOwnerId;specialState.partnerKind=2;
            require(saveAccount(),"persist the peer's reciprocal kind-2 selection");
            require(loadAccount(socialOwnerName),"reload the owner before confirming a kind-2 history peer");
            require(specialChoosePartner(peerId,2),"the production relationship action accepts the fully reciprocal kind-2 peer");
            historyPeers.push_back({peerName,peerId});
            if(i==0) {
                HANDLE historyLocked=CreateFileW(socialOwnerFile.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,0,nullptr);
                require(historyLocked!=INVALID_HANDLE_VALUE,"hold the owner file to force a below-threshold history commit failure");
                evaluateProductionProgress();
                require(specialState.partnerHistory==std::set<DWORD>({socialFriendId}) &&
                    readSpecialState(socialOwnerFile).partnerHistory==std::set<DWORD>({socialFriendId}) &&
                    !specialState.achievementEarned.count(4039) && achievementProgressPending,
                    "a failed below-threshold save rolls back the new partner and schedules retry");
                CloseHandle(historyLocked);
                evaluateProductionProgress();
            } else evaluateProductionProgress();
            const size_t expected=i+2;
            require(specialState.partnerHistory.size()==expected && currentAchievementValues().value[36]==(LONGLONG)expected &&
                readSpecialState(socialOwnerFile).partnerHistory==specialState.partnerHistory,
                "each unique confirmed kind-2 player persists once before the five-player threshold");
            if(expected<5)require(!specialState.achievementEarned.count(4039),"four or fewer unique partners cannot earn 4039");
        }
        require(specialState.partnerHistory.size()==4 && specialState.coupleHistory.size()==1,
            "kind-2 partners do not inflate the independent kind-1 couple history");
        require(loadAccount(socialFriendName),"reload an existing kind-2 peer for duplicate-history coverage");
        specialState.partner=socialOwnerId;specialState.partnerKind=2;
        require(saveAccount(),"restore the peer's reciprocal kind-2 choice for the duplicate check");
        require(loadAccount(socialOwnerName) && specialChoosePartner(socialFriendId,2),"reselect an already counted kind-2 peer");
        evaluateProductionProgress();
        require(specialState.partnerHistory.size()==4 && !specialState.achievementEarned.count(4039),
            "reselecting a previously counted player does not advance 4-to-5 progress");

        const std::string fifthName=socialOwnerName+"-history-4";
        require(loadAccount(fifthName) && createAccountCharacter("PartnerHistoryQA",77,150179999),
            "create the fifth distinct kind-2 history peer");
        const DWORD fifthId=localUserId;socialHistoryFiles.push_back(accountFile);
        require(loadAccount(socialOwnerName) && specialFriend(fifthId),"persist the owner's fifth reciprocal-history friend entry");
        require(loadAccount(fifthName) && specialFriend(socialOwnerId),"persist the fifth peer's reciprocal-history friend entry");
        require(loadAccount(socialOwnerName),"reload the owner before setting the fifth peer's affection");
        specialState.affection[fifthId]=1500;
        require(saveAccount(),"persist the fifth peer's 1500 affection");
        require(loadAccount(fifthName),"reload the fifth peer before reciprocal selection");
        specialState.partner=socialOwnerId;specialState.partnerKind=2;
        require(saveAccount(),"persist the fifth peer's reciprocal kind-2 selection");
        require(loadAccount(socialOwnerName) && specialChoosePartner(fifthId,2),"confirm the fifth distinct kind-2 relationship");
        historyPeers.push_back({fifthName,fifthId});
        evaluateProductionProgress();
        require(specialState.partnerHistory.size()==5 && specialState.achievementEarned.count(4039) && grantCount(4039)==1 &&
            !specialState.achievementEarned.count(4041) && specialState.coupleHistory.size()==1,
            "the fifth distinct kind-2 partner earns 4039 without counting toward 4041");

        for(size_t i=0;i<historyPeers.size();++i) {
            const auto peer=historyPeers[i];
            require(loadAccount(peer.name),"reload a relationship-history peer before selecting kind 1");
            specialState.partner=socialOwnerId;specialState.partnerKind=1;
            require(saveAccount(),"persist the peer's reciprocal kind-1 selection");
            require(loadAccount(socialOwnerName) && specialChoosePartner(peer.id,1),
                "the production relationship action accepts the fully reciprocal kind-1 peer");
            evaluateProductionProgress();
            const size_t expected=i+1;
            require(specialState.coupleHistory.size()==expected && currentAchievementValues().value[37]==(LONGLONG)expected &&
                readSpecialState(socialOwnerFile).coupleHistory==specialState.coupleHistory,
                "kind-1 lifetime history counts distinct players independently");
            if(expected<5)require(!specialState.achievementEarned.count(4041),"four or fewer distinct couples cannot earn 4041");
        }
        require(specialState.achievementEarned.count(4041) && grantCount(4041)==1 && grantStars.back()==33 &&
            specialState.partnerHistory.size()==5 && specialState.coupleHistory.size()==5,
            "the fifth distinct kind-1 partner earns 4041 after its own five-person threshold");
        require(loadAccount(socialOwnerName) && specialState.achievementEarned==std::set<DWORD>({1001,4036,4037,4038,4039,4040,4041}) &&
            specialState.partnerHistory.size()==5 && specialState.coupleHistory.size()==5 &&
            currentAchievementValues().value[36]==5 && currentAchievementValues().value[37]==5,
            "relogin restores both capped histories and the complete relationship achievement chain");
        evaluateProductionProgress();
        require(grantCount(4039)==1 && grantCount(4041)==1 && specialState.achievementUnread==specialState.achievementEarned,
            "relogin and repeated evaluation preserve both histories and never duplicate notifications");
        unsigned socialAwards=0;for(DWORD code:granted)if(code>=4036 && code<=4041)++socialAwards;
        require(!GetModuleHandleW(L"Game.exe") && !GetModuleHandleW(L"RMGUI.dll") && !GetModuleHandleW(L"patrix_md.dll"),
            "transactions complete without loading the retail executable or GUI");
        std::printf("REAL TRANSACTION ACHIEVEMENT CHECKS PASSED checks=%u purchases=%u grants=%u catalog_awards=%u social_awards=%u\n",
            checks,purchaseOk,purchaseGrants,catalogAwards,socialAwards);
    } catch(const std::exception& error) {std::fprintf(stderr,"FAIL %s\n",error.what());result=2;}
    accountLease.release();
    for(const auto& path:{ownerFile,viewerFile,evaluatorFile,socialOwnerFile,socialFriendFile,accountFile,legacyHistoryFile})if(!path.empty() && GetFileAttributesW(path.c_str())!=INVALID_FILE_ATTRIBUTES)
        if(!DeleteFileW(path.c_str())){std::fprintf(stderr,"FAIL isolated account cleanup error=%lu\n",GetLastError());result=3;}
    for(const auto& path:socialHistoryFiles)if(!path.empty() && GetFileAttributesW(path.c_str())!=INVALID_FILE_ATTRIBUTES)
        if(!DeleteFileW(path.c_str())){std::fprintf(stderr,"FAIL isolated history account cleanup error=%lu\n",GetLastError());result=3;}
    if(window)DestroyWindow(window);
    return result;
}
