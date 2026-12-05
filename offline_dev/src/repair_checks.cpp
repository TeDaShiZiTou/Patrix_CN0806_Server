// Console-only regression checks. Never load Game.exe, a game core or a GUI DLL.
#include "native_backend.cpp"
#include "native_match_rules.h"
#include "pve_rewards.h"
#include <cstdlib>

static void check(bool ok,const char* name) {
    printf("%s %s\n",ok?"PASS":"FAIL",name);fflush(stdout);
    if(!ok)ExitProcess(2);
}
#include "battle_stats_checks.h"
#include "mail_capacity_checks.h"
#include "pvp_checks.h"
static const wchar_t* chatText=L"中文聊天：黄金十二宫";
static ULONGLONG testRoom=0x123400000042ull;
static void testProfile() {
    std::wstring path=reborn::rootPath()+L"\\repair-profile-"+std::to_wstring(GetCurrentProcessId())+L".ini";
    for(int condition=0;condition<3;++condition) {
        reborn::Profile p;p.name=L"中文角色";p.overCondition=condition;p.gold=439;p.experience=339;
        check(reborn::saveProfile(path,p),"write profile fixture");
        reborn::Profile loaded;
        check(reborn::loadProfile(path,loaded) && loaded.overCondition==condition && loaded.name==p.name && loaded.gold==439 && loaded.experience==339,"room duration and character data round trip");
    }
    reborn::Profile p;p.overCondition=-1;reborn::normalize(p);check(p.overCondition==0,"invalid negative condition defaults");
    p.overCondition=3;reborn::normalize(p);check(p.overCondition==0,"invalid high condition defaults");
    check(reborn::atomicText(path,L"[Profile]\r\nName=Legacy\r\n"),"legacy profile fixture");
    check(reborn::loadProfile(path,p) && p.overCondition==0,"old profiles retain ten-minute default");
    DeleteFileW(path.c_str());RemoveDirectoryW(reborn::dataPath().c_str());
}
static DWORD invokeGuard(BYTE* site,void* object) {
    DWORD result=0;
    __asm { mov eax,object
            call site
            mov result,eax }
    return result;
}
static void testRendererGuard() {
    BYTE* module=(BYTE*)VirtualAlloc(nullptr,0x40000,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE);
    check(module!=nullptr,"synthetic renderer image allocation");
    const BYTE expected[]={0x8b,0x10,0x8b,0xc8,0x8b,0x42,0x30};
    check(!reborn::guardRendererFailure((HMODULE)module,nullptr),"reject unsupported renderer instructions");
    memcpy(module+0x375c6,expected,sizeof(expected));module[0x375cd]=0xc3;module[0x375ef]=0xc3;
    check(reborn::guardRendererFailure((HMODULE)module,nullptr),"install renderer failure guard");
    check(invokeGuard(module+0x375c6,nullptr)==0,"null renderer returns without access violation");
    DWORD table[16]={};table[12]=0x12345678;void* object=table;
    check(invokeGuard(module+0x375c6,&object)==0x12345678,"valid renderer preserves displaced instructions");
    BYTE installed[7];memcpy(installed,module+0x375c6,7);
    check(reborn::guardRendererFailure((HMODULE)module,nullptr) && !memcmp(installed,module+0x375c6,7),"renderer guard installation is idempotent");
    memcpy(module+0x375c6,expected,sizeof(expected));
    check(reborn::guardRendererFailure((HMODULE)module,nullptr) && invokeGuard(module+0x375c6,nullptr)==0,"reload at same image base reinstalls guard");
    // Keep this synthetic allocation alive until process exit, like the core.
}
static void testRoomRules() {
    check(reborn::pvp::sharedMode(0) && reborn::pvp::sharedMode(4) && reborn::pvp::sharedMode(5),"deathmatch, coin mode and team deathmatch use the shared lobby");
    check(reborn::pvp::sharedMode(6),"cooperative PVE uses the shared lobby with a separate outcome handler");
    for(int mode:{-1,1,2,3,7,8})check(!reborn::pvp::sharedMode(mode),"unimplemented modes do not enter the shared transport");
    {
        int coins[reborn::maxPvpPlayers]={35,20,10,5};
        bool valid[reborn::maxPvpPlayers]={true,true,true,true};
        auto c0=reborn::pvp::coinModeOutcome(coins,valid,0),c1=reborn::pvp::coinModeOutcome(coins,valid,1);
        check(c0.won==1 && c0.outcome==1 && c1.won==0 && c1.outcome==0,"coin mode sole leader wins and lower seats lose");
        coins[1]=35;
        auto t0=reborn::pvp::coinModeOutcome(coins,valid,0),t1=reborn::pvp::coinModeOutcome(coins,valid,1),t2=reborn::pvp::coinModeOutcome(coins,valid,2);
        check(t0.won==0 && t0.outcome==2 && t1.won==0 && t1.outcome==2 && t2.won==0 && t2.outcome==0,"coin mode top tie marks co-leaders as draw and others as loss");
        valid[3]=false;
        auto inv=reborn::pvp::coinModeOutcome(coins,valid,3);
        check(inv.won==0 && inv.outcome==0,"coin mode ignores absent seats");
    }
    reborn::pvp::Room room={};room.id=7;room.owner=100;room.generation=9;
    room.members[0].pid=100;room.members[0].id=11;room.members[0].ready=1;
    room.members[1].pid=200;room.members[1].id=22;room.members[1].ready=1;
    auto before=room;
    check(!reborn::pvp::kickGuest(room,200,22,11) && !reborn::pvp::kickGuest(room,100,12,22) &&
        !reborn::pvp::kickGuest(room,100,11,11) && !reborn::pvp::kickGuest(room,100,11,33) &&
        memcmp(&room,&before,sizeof(room))==0,"kick rejects guest, wrong identity, self and absent target without mutating room");
    room.started=1;check(!reborn::pvp::kickGuest(room,100,11,22),"active match cannot be kicked from lobby menu");room.started=0;
    check(reborn::pvp::kickGuest(room,100,11,22) && !room.members[1].pid && !room.members[1].id &&
        room.members[0].id==11 && !room.members[0].ready && room.generation==10,"host kick removes guest, cancels ready and advances room generation");
    check(!reborn::pvp::kickGuest(room,100,11,22) && room.generation==10,"repeated kick cannot mutate an empty seat");
    alignas(4) BYTE client[600]={},authority[600]={};
    field<float>(client,404)=17.0f;field<int>(authority,436)=50;
    reborn::Profile profile;
    for(int condition=0;condition<3;++condition) {
        profile.overCondition=condition;
        check(reborn::applyRoomDuration(profile,client,authority) && field<float>(client,400)==600.0f+300.0f*condition && field<float>(authority,400)==field<float>(client,400),"10/15/20 minute choices reach both native managers");
    }
    check(field<float>(client,404)==17.0f && field<int>(authority,436)==50,"duration update preserves elapsed clock and score limit");
    profile.mode=6;check(!reborn::applyRoomDuration(profile,client,authority) && field<float>(client,400)==1200.0f,"PvE completion rules untouched");
    profile.mode=3;check(!reborn::applyRoomDuration(profile,client,authority) && field<float>(authority,400)==1200.0f,"training completion rules untouched");
}
static void testPveRewards() {
    std::set<DWORD> experienceValues,goldValues;bool independent=false;
    for(int i=0;i<512;++i) {
        auto session=L"RewardQA-"+std::to_wstring(i);
        auto result=reborn::pveRewards(session,1997,1997),repeat=reborn::pveRewards(session,1997,1997);
        check(result.experience>=1798 && result.experience<=2196 && result.gold>=1798 && result.gold<=2196 && result.experience!=result.gold && result.experience==repeat.experience && result.gold==repeat.gold,"PvE rewards stay within ten percent and retries preserve independent amounts");
        experienceValues.insert(result.experience);goldValues.insert(result.gold);
        independent=independent || result.experience+result.gold!=3994;
    }
    check(experienceValues.size()>100 && goldValues.size()>100 && independent,"sessions vary both rewards without a fixed combined total");
    auto empty=reborn::pveRewards(L"zero",0,0),tiny=reborn::pveRewards(L"tiny",1,1),limit=reborn::pveRewards(L"limit",10000000,10000000);
    check(empty.experience==0 && empty.gold==0 && tiny.experience==1 && tiny.gold==1 && limit.experience<=10000000 && limit.gold<=10000000,"zero, tiny and capped native rewards retain valid bounds");
}
static int receivedChat=0;
static BYTE* purchaseReply=nullptr;
static LRESULT CALLBACK testMessages(HWND hwnd,UINT message,WPARAM value,LPARAM extra) {
    if(message==0x7024 || message==0x7025){purchaseReply=(BYTE*)value;return 0;}
    if(message==0x7075) {
        BYTE* packet=(BYTE*)value;
        check(field<DWORD>(packet,8)==2 && field<DWORD>(packet,28)==1,"native chat response sender and room channel");
        check(readText(packet+36)=="Peer" && readWideText(packet+64)==chatText,"native MSVC71 ANSI name and UTF-16 message layout");
        ++receivedChat;return 0;
    }
    return DefWindowProcW(hwnd,message,value,extra);
}
static int chatPeer(const wchar_t* name) {
    reborn::chat::Client peer;check(peer.open(name),"peer opens private chat mapping");
    HANDLE ready=OpenEventW(EVENT_MODIFY_STATE,FALSE,(std::wstring(name)+L".ready").c_str());
    HANDLE go=OpenEventW(SYNCHRONIZE,FALSE,(std::wstring(name)+L".go").c_str());
    check(ready && go,"peer synchronization handles");SetEvent(ready);
    check(WaitForSingleObject(go,5000)==WAIT_OBJECT_0,"peer waits for published messages");
    auto messages=peer.receive(GetCurrentProcessId(),2,testRoom,77);
    check(messages.size()==4,"cross-process lobby, room, private and team delivery; other scopes excluded");
    check(messages[0].channel==0 && messages[1].channel==1 && messages[2].channel==4 && messages[3].channel==8,"retail lobby=0 room=1 whisper=4 team=8 mapping");
    for(const auto& m:messages)check(std::wstring(m.body)==chatText,"Chinese message survives shared-memory transport");
    reborn::chat::Message reply={};reply.pid=GetCurrentProcessId();reply.sender=2;reply.channel=1;reply.room=testRoom;
    strcpy_s(reply.name,"Peer");wcscpy_s(reply.body,chatText);check(peer.publish(reply),"peer publishes Chinese reply");
    CloseHandle(ready);CloseHandle(go);return 0;
}
static void testChat() {
    reborn::chat::Message scoped={};scoped.pid=99999;scoped.channel=8;scoped.room=77;
    check(reborn::chat::accepts(scoped,1,2,0,77) && !reborn::chat::accepts(scoped,1,2,0,78) &&
        !reborn::chat::accepts(scoped,1,2,77,0) && !reborn::chat::accepts(scoped,99999,2,0,77),"native team channel eight isolates teams, rejects no-team and suppresses sender echo");
    scoped.channel=3;check(!reborn::chat::accepts(scoped,1,2,77,77),"temporary-party channel three cannot leak into team or lobby chat");
    std::wstring name=L"Repair.Chat."+std::to_wstring(GetCurrentProcessId())+L"."+std::to_wstring(GetTickCount64());
    check(localChat.open(name),"parent opens private chat mapping");
    reborn::chat::Client sender;check(sender.open(name),"sender shares private chat mapping");
    HANDLE ready=CreateEventW(nullptr,TRUE,FALSE,(name+L".ready").c_str());
    HANDLE go=CreateEventW(nullptr,TRUE,FALSE,(name+L".go").c_str());
    wchar_t executable[MAX_PATH];GetModuleFileNameW(nullptr,executable,_countof(executable));
    std::wstring command=L"\""+std::wstring(executable)+L"\" --chat-peer "+name;
    STARTUPINFOW startup={sizeof(startup)};PROCESS_INFORMATION process={};
    check(CreateProcessW(executable,command.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&startup,&process)!=FALSE,"start console chat peer without game or visible window");
    check(WaitForSingleObject(ready,5000)==WAIT_OBJECT_0,"chat peer ready");
    for(int i=0;i<7;++i) {
        reborn::chat::Message m={};m.pid=GetCurrentProcessId();m.sender=1;m.target=i==4?3:2;m.room=i==3?testRoom+1:testRoom;
        m.channel=i==0?0:(i==2 || i==4)?4:i>=5?8:1;if(i>=5)m.room=i==5?77:78;strcpy_s(m.name,"Parent");wcscpy_s(m.body,chatText);
        check(sender.publish(m),"publish bounded chat packet");
    }
    SetEvent(go);check(WaitForSingleObject(process.hProcess,6000)==WAIT_OBJECT_0,"chat peer exits naturally");
    DWORD exitCode=1;GetExitCodeProcess(process.hProcess,&exitCode);check(exitCode==0,"cross-process peer verification passed");
    CloseHandle(process.hThread);CloseHandle(process.hProcess);CloseHandle(ready);CloseHandle(go);
    auto replies=sender.receive(GetCurrentProcessId(),1,testRoom);
    check(replies.size()==1 && replies[0].sender==2 && std::wstring(replies[0].body)==chatText,"Chinese reply reaches parent with no duplicate local echo");
    WNDCLASSW cls={};cls.lpfnWndProc=testMessages;cls.hInstance=GetModuleHandleW(nullptr);cls.lpszClassName=L"RebornRepairChecks";
    check(RegisterClassW(&cls)!=0,"register invisible message-only receiver");
    HWND hwnd=CreateWindowExW(0,cls.lpszClassName,L"",0,0,0,0,0,HWND_MESSAGE,nullptr,cls.hInstance,nullptr);
    check(hwnd!=nullptr,"create message-only receiver");
    BYTE* center=allocate(790000);field<HWND>(center,789620)=hwnd;field<BYTE*>(va(0x532b70),0)=center;
    characterCreated=true;chatAvailable=true;localUserId=1;hasRoom=true;sharedRoomId=0;
    // Adapt the verified reply to this standalone room and feed the real adapter.
    reborn::chat::Message reply=replies[0];reply.room=chatRoom();check(sender.publish(reply),"publish adapter ABI fixture");
    receiveChat();MSG event={};while(PeekMessageW(&event,nullptr,0,0,PM_REMOVE)){TranslateMessage(&event);DispatchMessageW(&event);}
    check(receivedChat==1,"native response posts exactly one room reply");
    DestroyWindow(hwnd);field<BYTE*>(va(0x532b70),0)=nullptr;HeapFree(GetProcessHeap(),0,center);
    // Overflow evicts only the oldest messages; new subscribers see no history.
    reborn::chat::Client lagging;check(lagging.open(name),"open lagging subscriber");
    reborn::chat::Message m={};m.pid=GetCurrentProcessId()+1;m.sender=2;m.channel=0;
    bool published=true;for(DWORD i=0;i<reborn::chat::historySize+7;++i)published=sender.publish(m) && published;
    check(published,"publish beyond bounded ring capacity");
    check(lagging.receive(GetCurrentProcessId(),1,0).size()==reborn::chat::historySize,"bounded history retains latest messages after overflow");
    reborn::chat::Client newcomer;check(newcomer.open(name) && newcomer.receive(GetCurrentProcessId(),1,0).empty(),"new login does not replay old chat");
}
static void testCommerce() {
    bool pricesValid=true;int blades=0;
    for(const auto& item:nativeShopItems) {
        pricesValid=pricesValid && item.goldPrice>0 && item.goldPrice<= (item.id==414009?100000u:40000u);
        if(wcsstr(item.name,L"卓越之剑") || wcsstr(item.name,L"光剑")) {
            ++blades;pricesValid=pricesValid && item.goldPrice==30000;
        }
    }
    check(pricesValid && blades==19 && _countof(nativeShopItems)==570,"570 retail prices preserve 30000 G blade anchor and fixed-currency container face value");
    check(!nativeShopItem(210169900)->shopVisible && nativeShopItem(210189903)->shopVisible && !nativeShopItem(210201300)->shopVisible && !nativeShopItem(210179901)->shopVisible && nativeShopItem(210199904)->shopVisible,"corn and broom each keep one engine-backed offer while legacy duplicate IDs remain valid");
    int visible=0;for(const auto& item:nativeShopItems)if(item.shopVisible)++visible;
    check(visible==324,"324 distinct visible offers retain all 570 compatible retail IDs");
    HWND hwnd=CreateWindowExW(0,L"RebornRepairChecks",L"",0,0,0,0,0,HWND_MESSAGE,nullptr,GetModuleHandleW(nullptr),nullptr);
    check(hwnd!=nullptr,"commerce message-only receiver");
    BYTE* center=allocate(790000);field<HWND>(center,789620)=hwnd;field<BYTE*>(va(0x532b70),0)=center;
    wcscpy_s(root,reborn::rootPath().c_str());
    std::string login="RepairChecks-"+std::to_string(GetCurrentProcessId());
    loadAccount(login);
    check(!characterCreated && createAccountCharacter("RepairChecks",77,150179999) && accountGold==600000,"first successful character creation grants exactly 600000 G");
    loadAccount(login);check(characterCreated && accountGold==600000,"welcome gold survives relogin");
    accountGold=35000;
    check(createAccountCharacter("Repeated",77,110019999) && accountGold==35000 && characterName=="RepairChecks","repeated creation cannot reissue welcome gold or overwrite character");
    accountExperience=0;
    check(saveAccount(),"initialize isolated commerce account fixture");
    std::wstring goodFile=accountFile;
    auto buy=[](DWORD id,WORD group) {
        BYTE request[64]={};field<WORD>(request,4)=0x7023;field<WORD>(request,28)=group;field<DWORD>(request,32)=id;
        purchaseReply=nullptr;sendLocal(nullptr,nullptr,request);
        MSG event={};while(PeekMessageW(&event,nullptr,0,0,PM_REMOVE)){TranslateMessage(&event);DispatchMessageW(&event);}
        check(purchaseReply!=nullptr,"purchase produces native success or failure response");
        return field<WORD>(purchaseReply,4);
    };
    check(buy(230154600,1)==0x7025 && accountGold==5000 && ownedItems.count(230154600),"retail Arms=1 blade purchase debits exactly 30000 G and grants ownership");
    check(field<DWORD>(purchaseReply,48)==5000,"native purchase response refreshes displayed balance");
    check(field<DWORD>(purchaseReply,40)==100,"newly purchased weapon receives positive native durability");
    BYTE equip[64]={};field<WORD>(equip,4)=0x7052;field<DWORD>(equip,28)=230154600;field<DWORD>(equip,32)=equippedItems[2];sendLocal(nullptr,nullptr,equip);
    check(equippedItems[2]==230154600,"newly purchased weapon can replace the equipped melee item");
    check(GetPrivateProfileIntW(L"Progress",L"Gold",0,goodFile.c_str())==5000,"purchase balance persisted atomically");
    check(buy(230154600,1)==0x7024 && accountGold==5000,"duplicate permanent purchase cannot charge again");
    check(buy(210051600,1)==0x7024 && field<DWORD>(purchaseReply,28)==32545 && accountGold==5000 && !ownedItems.count(210051600),"insufficient funds use retail error and cannot underflow balance");
    check(buy(230154600,2)==0x7024 && buy(0xffffffffu,1)==0x7024 && accountGold==5000,"wrong group and unknown product rejected without charging");
    accountGold=50000;accountFile=reborn::rootPath()+L"\\missing-repair-directory-"+std::to_wstring(GetCurrentProcessId())+L"\\account.ini";
    check(buy(210051600,1)==0x7024 && accountGold==50000 && !ownedItems.count(210051600),"failed save rolls back both debit and new permanent item");
    check(GetPrivateProfileIntW(L"Progress",L"Gold",0,goodFile.c_str())==5000,"failed transaction leaves previous account file intact");
    check(buy(412001,4)==0x7024 && accountGold==50000 && !itemCounts.count(412001) && !ownedItems.count(412001),"failed save rolls back consumable count and ownership");
    accountFile=goodFile;accountGold=5000;
    check(buy(412001,4)==0x7025 && itemCounts.at(412001)==1 && accountGold==4500,"consumable purchase grants first unit");
    check(buy(412001,4)==0x7025 && itemCounts.at(412001)==2 && accountGold==4000 && field<DWORD>(purchaseReply,40)==2 && field<DWORD>(purchaseReply,44)==specialMinutes(412001),"repeat consumable purchase increments persisted and native response quantity");
    loadAccount(login);
    check(accountGold==4000 && ownedItems.count(230154600) && itemCounts.at(412001)==2,"relogin restores balance, blade and stacked consumables");
    check(buy(3111500,3)==0x7025 && accountGold==1000 && ownedItems.count(3111500),"upgrade purchase uses same authoritative price and debit path");
    itemCounts[412001]=1000000;
    check(buy(412001,4)==0x7024 && accountGold==1000 && itemCounts.at(412001)==1000000,"stack limit rejects transaction without charging");
    WritePrivateProfileStringW(L"Inventory",L"Count412001",nullptr,goodFile.c_str());
    loadAccount(login);check(itemCounts.at(412001)==1,"legacy owned consumable migrates to one unit");
    accountGold=20000;
    check(buy(110019999,2)==0x7025 && accountGold==8000 && field<DWORD>(purchaseReply,40)==100,"retail Raiment=2 purchase grants usable clothing and debits 12000 G");
    ownedItems.insert(210201300);check(saveAccount(),"persist legacy hidden corn ID fixture");
    loadAccount(login);check(ownedItems.count(210201300) && ownedItems.count(110019999) && equippedItems[2]==230154600,"hidden legacy purchases, clothing and equipment persist across relogin");
    accountFile=reborn::rootPath()+L"\\missing-repair-directory-"+std::to_wstring(GetCurrentProcessId())+L"\\new.ini";
    characterCreated=false;accountGold=7;auto beforeOwned=ownedItems;auto beforeName=characterName;DWORD beforeAvatar=avatarId;
    check(!createAccountCharacter("FailedCreate",77,120019999) && !characterCreated && accountGold==7 && ownedItems==beforeOwned && characterName==beforeName && avatarId==beforeAvatar,"failed initial save rolls back welcome gold and character inventory");
    DeleteFileW(goodFile.c_str());RemoveDirectoryW(reborn::dataPath().c_str());
    DestroyWindow(hwnd);field<BYTE*>(va(0x532b70),0)=nullptr;HeapFree(GetProcessHeap(),0,center);
}
#include "special_checks.h"
#include "team_checks.h"
#include "social_checks.h"
#include "mail_checks.h"
#include "team_rank_checks.h"
#include "player_detail_checks.h"
#include "achievement_checks.h"
#include "lan_mail_checks.h"
int wmain(int argc,wchar_t** argv) {
    if(argc==4 && !wcscmp(argv[1],L"--pvp-peer"))return pvpCheckPeer(argv[2],_wtoi(argv[3]));
    if(argc==5 && !wcscmp(argv[1],L"--account-peer"))return accountLeasePeer(argv[2],argv[3],!wcscmp(argv[4],L"1"));
    if(argc==3 && !wcscmp(argv[1],L"--chat-peer"))return chatPeer(argv[2]);
    testProfile();testRendererGuard();testRoomRules();testPveRewards();testPvPExpansion();
    game=(BYTE*)VirtualAlloc(nullptr,0x200000,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
    check(game!=nullptr,"synthetic retail globals allocation");
    BYTE* loadCall=va(0x448e63);const BYTE expected[]={0xff,0x15,0x0c,0x41,0x4f,0x00};
    protectNativeCoreLoad();check(loadCall[0]==0,"unsupported native loader call is left intact");
    memcpy(loadCall,expected,sizeof(expected));loadCall[6]=0x7f;protectNativeCoreLoad();
    check(loadCall[0]==0xe8 && loadCall[5]==0x90 && loadCall[6]==0x7f && *(DWORD*)(loadCall+1)==(DWORD)((BYTE*)loadGuardedCore-(loadCall+5)),"native core load is redirected before gameInit with exact version check");
    BYTE* mailCall=va(0x46275f);const BYTE mailExpected[]={0xff,0x15,0xc8,0x49,0x4f,0x00};
    check(!installNativeRoomMailRecipient() && mailCall[0]==0,"room recipient patch rejects unsupported native instructions");
    memcpy(mailCall,mailExpected,sizeof(mailExpected));mailCall[6]=0x7f;
    check(installNativeRoomMailRecipient() && mailCall[0]==0xe8 && mailCall[5]==0x90 && mailCall[6]==0x7f &&
        *(DWORD*)(mailCall+1)==(DWORD)((BYTE*)nativeRoomMailRecipient-(mailCall+5)),"room recipient detour preserves instruction boundary and exact native target");
    BYTE* app=allocate(10000);BYTE* profile=allocate(1000);
    field<BYTE*>(va(0x53966c),0)=app;field<BYTE*>(va(0x539670),0)=profile;
    ensureNativePlayerCache();check(field<BYTE*>(app,7824)==profile+516,"bind missing native player list before scene callbacks");
    field<BYTE*>(app,7824)=profile+700;ensureNativePlayerCache();check(field<BYTE*>(app,7824)==profile+700,"preserve active room player list");
    testNativeMailPaging();testBattleStatistics();testChat();testCommerce();testSpecialItems();testTeamsAndLeases();testSocialLifecycle();testLanBlockedPeerPersistence();testLanFriendPeerPersistence();testNativeMail();testNativeMailCapacity();testTeamGovernance();testTeamRankPages();testPlayerDetails();testNativeAchievements();testNativeLanMailRecords();printf("ALL REPAIR CHECKS PASSED\n");return 0;
}
