#pragma once
static unsigned achievementResponses=0;
static DWORD achievementResponseCode=0,achievementResponseStars=0;
static LRESULT CALLBACK achievementTestWindow(HWND window,UINT message,WPARAM value,LPARAM extra) {
    if(message==0x7056){BYTE* packet=(BYTE*)value;++achievementResponses;achievementResponseCode=field<DWORD>(packet,28);achievementResponseStars=field<DWORD>(packet,32);
        check(field<BYTE*>(packet,0)==va(0x500370),"achievement response uses shipped 0x7056 vtable");return 0;}
    return DefWindowProcW(window,message,value,extra);
}
static void drainAchievementResponses(){MSG message;while(PeekMessageW(&message,nullptr,0,0,PM_REMOVE)){TranslateMessage(&message);DispatchMessageW(&message);}}
#include "achievement_expansion_checks.h"
static void testNativeAchievements() {
    std::wstring savedRoot=root,folder=reborn::rootPath()+L"\\achievement-checks-"+std::to_wstring(GetCurrentProcessId());
    CreateDirectoryW(folder.c_str(),nullptr);CreateDirectoryW((folder+L"\\RebornData").c_str(),nullptr);wcscpy_s(root,folder.c_str());
    WNDCLASSW type={};type.lpfnWndProc=achievementTestWindow;type.hInstance=GetModuleHandleW(nullptr);type.lpszClassName=L"AchievementChecks";RegisterClassW(&type);
    HWND window=CreateWindowW(type.lpszClassName,L"",0,0,0,0,0,HWND_MESSAGE,nullptr,type.hInstance,nullptr);
    BYTE* oldCenter=field<BYTE*>(va(0x532b70),0),*center=allocate(789624);field<HWND>(center,789620)=window;field<BYTE*>(va(0x532b70),0)=center;
    check(window && loadAccount("AchieveA") && createAccountCharacter("AchieveA",77,150179999),"create isolated achievement owner without game or GUI DLLs");
    DWORD owner=localUserId;std::wstring ownerFile=accountFile;
    const auto* spec=achievementSpec(3001);check(spec && spec->index==10 && spec->kind==10 && spec->threshold==10 && spec->stars==1,"first participation achievement retains original code index threshold and stars");
    check(!achievementSpec(0) && !achievementSpec(999999) && !achievementKindSupported(0) && !achievementKindSupported(2) && !achievementKindSupported(38),"unknown IDs and absent condition kinds cannot grant achievements");
    check(achievementKindSupported(34) && achievementKindSupported(35) && achievementKindSupported(36) && achievementKindSupported(37) &&
          achievementKindAutoEvaluated(34) && !achievementKindAutoEvaluated(35) && !achievementKindAutoEvaluated(36) && !achievementKindAutoEvaluated(37),
          "only the directly represented reciprocal-friend counter is auto-evaluated among social catalogue rows");
    bool prerequisiteCatalogValid=true;for(const auto& row:nativeAchievements)if(row.prerequisite){const auto* prerequisite=achievementSpec(row.prerequisite);prerequisiteCatalogValid=prerequisiteCatalogValid&&prerequisite&&prerequisite->index<row.index;}
    check(prerequisiteCatalogValid,"all shipped achievement prerequisites resolve to earlier catalogue rows");
    for(const auto& s:nativeAchievements)check(achievementKindSupported(s.kind),"all 105 shipped catalog rows retain native condition metadata and IDs");
    for(const auto& s:nativeAchievements){auto bits=achievementBitmap({s.code});unsigned set=0;for(unsigned char ch:bits)for(int i=0;i<8;++i)set+=(ch>>i)&1;
        check(bits.size()==64 && set==1 && ((unsigned char)bits[s.index/8]&(1u<<(s.index%8))) && achievementStars({s.code})==s.stars,"every shipped achievement code maps to exactly its native bit and star count");}
    DWORD gold=accountGold,xp=accountExperience;auto inventory=ownedItems;auto slots=equipmentText();
    specialState.combat.modes[6].games=50;
    check(!verifyAchievement(3002) && !specialState.achievementEarned.count(3002) && !specialState.achievementUnread.count(3002),
          "a chained achievement cannot bypass its missing native prerequisite");
    specialState.combat.modes[6].games=9;check(!verifyAchievement(3001) && specialState.achievementEarned.empty() && specialState.achievementUnread.empty(),"below-threshold combat history cannot grant a participation achievement");
    specialState.combat.modes[6].games=10;check(verifyAchievement(3001),"reaching original participation threshold atomically grants achievement");drainAchievementResponses();
    check(achievementResponses==1 && achievementResponseCode==3001 && achievementResponseStars==1 && readSpecialState(ownerFile).achievementEarned==std::set<DWORD>{3001} && readSpecialState(ownerFile).achievementUnread==std::set<DWORD>{3001},"durable earned unread and original response commit exactly once");
    check(verifyAchievement(3001),"duplicate achievement verification succeeds idempotently");drainAchievementResponses();check(achievementResponses==1,"duplicate grant posts no duplicate popup or stars");
    check(accountGold==gold && accountExperience==xp && ownedItems==inventory && equipmentText()==slots,"achievement grant preserves currency experience inventory and equipment");
    BYTE common[520]={};player(common,true);check(readText(common+120)==achievementBitmap({3001}) && readText(common+148)==achievementBitmap({3001}) && field<DWORD>(common,48)==1,"native common profile exposes earned unread and actual stars");
    for(int offset:{64,92,120,148})HeapFree(GetProcessHeap(),0,field<void*>(common+offset,4));HeapFree(GetProcessHeap(),0,field<void*>(common+8,4));
    HANDLE locked=CreateFileW(ownerFile.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,0,nullptr);check(locked!=INVALID_HANDLE_VALUE,"hold account without delete sharing to exercise actual atomic rename failure");
    check(!readAchievement(3001) && specialState.achievementUnread.count(3001) && readSpecialState(ownerFile).achievementUnread.count(3001),"failed read persistence restores unread in memory and on disk");
    specialState.combat.modes[6].games=100;check(!verifyAchievement(3002) && !specialState.achievementEarned.count(3002) && !specialState.achievementUnread.count(3002) && !readSpecialState(ownerFile).achievementEarned.count(3002),"failed grant persistence rolls back earned unread and sends no response");
    drainAchievementResponses();check(achievementResponses==1,"atomic rename failure cannot produce a native success response");CloseHandle(locked);
    check(readAchievement(3001) && readAchievement(3001) && !readAchievement(3002) && specialState.achievementUnread.empty(),"read is idempotent and an unearned award cannot be read");
    check(loadAccount("AchieveA") && specialState.achievementEarned==std::set<DWORD>{3001} && specialState.achievementUnread.empty(),"earned and read state persist through relogin");
    check(loadAccount("AchieveB") && createAccountCharacter("AchieveB",88,120019999) && specialState.achievementEarned.empty(),"second account starts without another account's achievements");std::wstring viewerFile=accountFile;
    BYTE* detail=playerDetail(owner);check(readText(detail+108)==achievementBitmap({3001}) && field<DWORD>(detail,136)==achievementStars({3001}) && specialState.achievementEarned.empty(),"native target detail contains target earned bitmap and stars while viewer remains isolated");
    auto malformed=folder+L"\\malformed.ini";check(reborn::atomicText(malformed,L"[Achievements]\r\nVersion=1\r\nEarned=3001,999999,3002x,-3003,+3004, 3005,3001\r\nUnread=3001,3002\r\n"),"write malformed persisted achievement fixture");
    auto restored=readSpecialState(malformed);check(restored.achievementEarned==std::set<DWORD>{3001} && restored.achievementUnread==std::set<DWORD>{3001},"malformed unknown duplicate and orphan unread IDs do not fabricate awards");
    check(reborn::atomicText(malformed,L"[Combat]\r\nVersion=1\r\nWeapons=1\r\n[CombatMode0]\r\nGames=99999\r\nKills=777\r\n[CombatWeapon0]\r\nItem=210041500\r\nShots=20\r\nHits=10\r\nFinishers=2\r\n"),"write old combat history without achievement records or weapon kills");
    restored=readSpecialState(malformed);check(restored.combat.weapons.at(210041500).kills==0 && restored.achievementEarned.empty() && restored.achievementUnread.empty(),"legacy weapon kills and earned achievement history are never invented");
    reborn::CombatHistory combat;combat.modes[0]={2,7,31,5};combat.modes[6]={1,3,11,4};combat.weapons[230154600]={230154600,0,0,2,6};combat.weapons[220014000]={220014000,20,10,0,4};
    auto values=achievementCombatValues(combat);check(values.value[10]==10 && values.value[11]==3 && values.value[12]==31 && values.value[13]==2 && values.value[14]==6 && values.value[19]==4 && values.value[21]==9 && values.value[32]==2 && values.value[33]==2,"native mode and weapon kinds use actual kill death win and selected finisher counters");
    BYTE modes[16]={},weapons[16]={};combatVectors(modes,weapons,combat);BYTE* mode=field<BYTE*>(modes,4),*weapon=field<BYTE*>(weapons,4);
    check(field<BYTE*>(modes,8)-mode==64 && field<BYTE*>(weapons,8)-weapon==64 && field<DWORD>(mode,20)==31 && field<DWORD>(weapon,20)==4 && field<DWORD>(weapon+32,20)==6,"login profile vectors preserve native row sizes and weapon kill offset 20");
    HeapFree(GetProcessHeap(),0,mode);HeapFree(GetProcessHeap(),0,weapon);
    testAchievementExpansion();
    accountLease.release();for(const auto& file:{ownerFile,viewerFile,malformed})DeleteFileW(file.c_str());RemoveDirectoryW((folder+L"\\RebornData").c_str());RemoveDirectoryW(folder.c_str());wcscpy_s(root,savedRoot.c_str());
    field<BYTE*>(va(0x532b70),0)=oldCenter;DestroyWindow(window);HeapFree(GetProcessHeap(),0,center);
}
