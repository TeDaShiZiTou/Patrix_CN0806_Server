#pragma once
static void testPlayerDetails() {
    const DWORD viewSites[]={0x440c4a,0x4235ad,0x4236e2,0x4237e2};
    check(!installNativeOfflineProfileViews(),"offline profile UI repair rejects unsupported native calls");
    for(DWORD address:viewSites){BYTE* call=va(address);call[0]=0xe8;field<DWORD>(call,1)=(DWORD)(va(0x427310)-(call+5));call[5]=0x7f;}
    check(installNativeOfflineProfileViews(),"offline profile repair binds only the four friend detail and comparison checks");
    bool exact=true;for(DWORD address:viewSites){BYTE* call=va(address);exact=exact && call[0]==0xe8 && call+5+field<LONG>(call,1)==(BYTE*)nativeProfileViewAvailable && call[5]==0x7f;}
    check(exact && *va(0x427310)==0 && *va(0x43dcc0)==0 && *va(0x43e427)==0,"offline profile repair preserves boundaries and original online list predicates");
    std::wstring savedRoot=root,folder=reborn::rootPath()+L"\\player-detail-checks-"+std::to_wstring(GetCurrentProcessId());
    CreateDirectoryW(folder.c_str(),nullptr);CreateDirectoryW((folder+L"\\RebornData").c_str(),nullptr);wcscpy_s(root,folder.c_str());
    check(loadAccount("DetailA") && createAccountCharacter("DetailA",77,150179999),"create isolated profile owner");
    DWORD a=localUserId;std::wstring pathA=accountFile;accountExperience=3240;ownedItems.insert(230154600);equippedItems[2]=230154600;specialState.team=specialState.teamOwner=a;specialState.teamName="DetailTeam";check(saveAccount(),"save actual level loadout and team for detail query");
    check(loadAccount("DetailB") && createAccountCharacter("DetailB",88,120019999),"create separate profile viewer");
    DWORD b=localUserId;std::wstring pathB=accountFile;accountExperience=800;check(saveAccount(),"save distinct viewer level");
    onlinePlayerList();BYTE* list=responses.at(0x2018);BYTE* first=field<BYTE*>(list,32);BYTE* end=field<BYTE*>(list,36);
    bool viewerFound=false,offlineFound=false;
    for(BYTE* item=first;item && item<end;item+=56){viewerFound|=field<DWORD>(item,4)==b;offlineFound|=field<DWORD>(item,4)==a;}
    check(viewerFound && !offlineFound,"native online player vector includes active lease and excludes offline account");
    reborn::pvp::Room shared={};shared.id=9;shared.slots=3;shared.members[0].pid=GetCurrentProcessId();shared.members[0].id=a;shared.members[1].pid=GetCurrentProcessId();shared.members[1].id=b;
    BYTE room[112]={};fillRoom(room,&shared);check(field<DWORD>(room,12)==3,"two room members serialize as occupied bits zero and one rather than numeric count");
    shared.members[1]={};fillRoom(room,&shared);check(field<DWORD>(room,12)==1,"empty guest clears only guest occupancy bit");
    DWORD gold=accountGold;std::string loadout=equipmentText();BYTE* reply=playerDetail(a);BYTE* row=reply+28;
    check(field<WORD>(reply,4)==0x2023 && field<BYTE*>(reply,0)==va(0x5008b4) && field<BYTE*>(row,0)==va(0x5007d4),"player detail uses native command and detail row vtables");
    check(field<DWORD>(row,4)==a && readText(row+8)=="DetailA" && field<WORD>(row,36)==77 && field<DWORD>(row,40)==150179999,"query target identity is not replaced by viewer identity");
    NativeAccountRecord target;check(specialFindAccount(a,{},target),"resolve target account without replacing viewer");
    check(field<DWORD>(row,160)==3 && field<DWORD>(row,196)==a && detailEquipment(target).find("230154600")!=std::string::npos,"detail level and team match target; separate account equipment retains saved melee");
    check(readText(row+80)==std::string(64,'\0'),"native detail achievement bitmap cannot interpret equipment digits as earned awards");
    check(field<BYTE>(row,44)==0 && field<DWORD>(row,48)==0 && field<BYTE*>(row,116)==nullptr && field<BYTE*>(row,132)==nullptr && field<BYTE*>(row,144)==va(0x4fc20c),"offline target and empty combat vectors retain the native detail ABI");
    check(localUserId==b && accountGold==gold && equipmentText()==loadout && accountExperience==800,"viewing another profile cannot switch account or mutate viewer progress");
    check(specialFindAccount(a,{},target) && target.experience==3240,"friend record loads persisted experience");
    BYTE buddy[68]={};specialBuddyRow(buddy,target);check(field<DWORD>(buddy,52)==3,"friend and team member rows expose actual native level");
    HeapFree(GetProcessHeap(),0,field<void*>(buddy+8,4));
    loadAccount("DetailA");reborn::BattleStats stats;stats.valid=1;stats.mode=0;stats.seconds=3601;stats.wins=1;stats.games=1;stats.kills=9;stats.deaths=4;stats.count=1;stats.weapons[0]={210041500,100,43,2};
    reborn::accumulateCombat(specialState.combat,stats);check(saveAccount(),"persist real-shaped combat counters for native card ABI fixture");loadAccount("DetailB");
    reply=playerDetail(a);row=reply+28;BYTE* mode=field<BYTE*>(row,116);BYTE* weapon=field<BYTE*>(row,132);
    check(mode && weapon && field<BYTE*>(row,120)-mode==32 && field<BYTE*>(row,136)-weapon==32 && field<BYTE*>(mode,0)==va(0x4f5e2c) && field<BYTE*>(weapon,0)==va(0x4f5e3c),"native profile exposes actual per-mode and per-weapon vector vtables and sizes");
    check(field<DWORD>(mode,12)==1 && field<DWORD>(mode,16)==1 && field<DWORD>(mode,20)==9 && field<DWORD>(mode,24)==4 && field<DWORD>(weapon,8)==100 && field<DWORD>(weapon,12)==43 && field<DWORD>(weapon,28)==2 && field<DWORD>(row,200)==3601 && field<DWORD>(row,160)==3,"native card receives wins, games, kills, deaths, accuracy, finishers and playtime without overwriting level");
    WritePrivateProfileStringW(L"Inventory",L"Slot2",L"999999999",pathA.c_str());reply=playerDetail(a);
    specialFindAccount(a,{},target);check(detailEquipment(target).find("230014500")!=std::string::npos,"invalid remote weapon falls back using account slot rules");
    WritePrivateProfileStringW(L"Inventory",L"Slot2",L"230154600",pathA.c_str());
    WritePrivateProfileStringW(L"Special",L"Expires",L"230154600:1,",pathA.c_str());reply=playerDetail(a);
    specialFindAccount(a,{},target);check(detailEquipment(target).find("230014500")!=std::string::npos,"expired remote weapon does not remain in account loadout query");
    reply=playerDetail(b);check(field<DWORD>(reply,32)==b && field<DWORD>(reply,188)==2 && field<BYTE>(reply,72)==1,"own profile query retains actual runtime level and online presence");
    loadAccount("DetailA");BYTE common[256]={};player(common,true);
    check(field<DWORD>(common,184)==3601,"login common profile retains recorded own playtime for battle comparison");
    reply=playerDetail(0);check(field<WORD>(reply,4)==0x2022 && field<BYTE*>(reply,0)==va(0x5004a0),"unknown player returns native failure rather than stale previous profile");
    accountLease.release();DeleteFileW(pathA.c_str());DeleteFileW(pathB.c_str());RemoveDirectoryW((folder+L"\\RebornData").c_str());RemoveDirectoryW(folder.c_str());wcscpy_s(root,savedRoot.c_str());
}
