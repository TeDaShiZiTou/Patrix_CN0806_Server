#pragma once
static void testTeamRankPages() {
    std::wstring savedRoot=root,fixture=reborn::rootPath()+L"\\team-rank-checks-"+std::to_wstring(GetCurrentProcessId());
    CreateDirectoryW(fixture.c_str(),nullptr);CreateDirectoryW((fixture+L"\\RebornData").c_str(),nullptr);wcscpy_s(root,fixture.c_str());
    BYTE* reply=specialTeamRank(0,0,10,0);
    check(field<DWORD>(reply,28)==0 && field<BYTE*>(reply,40)==field<BYTE*>(reply,44),"native team ranking returns a valid empty page");
    std::vector<std::wstring> paths;std::vector<DWORD> teams;
    for(int i=0;i<12;++i) {
        std::string account="RankFixture"+std::to_string(i);ULONGLONG hash=14695981039346656037ULL;
        for(char ch:account){hash^=ch;hash*=1099511628211ULL;}
        wchar_t leaf[80];swprintf_s(leaf,L"\\RebornData\\native-%016llx.ini",hash);paths.push_back(fixture+leaf);
        DWORD id=(DWORD)((hash^(hash>>32))&0x7ffffffe)+1;teams.push_back(id);
        NativeSpecialState state;state.team=state.teamOwner=id;state.teamName=account;
        check(reborn::atomicText(paths.back(),L"[Character]\r\nCreated=1\r\nName="+wide(account)+L"\r\n"+serializeSpecialState(state)),"create disposable native rank entry");
    }
    std::sort(teams.begin(),teams.end());
    for(DWORD kind=0;kind<5;++kind) {
        auto expected=teams;
        if(kind==0){auto records=specialAccounts();std::sort(records.begin(),records.end(),[](const auto& a,const auto& b){return _stricmp(a.special.teamName.c_str(),b.special.teamName.c_str())<0;});expected.clear();for(const auto& record:records)expected.push_back(record.special.team);}
        reply=specialTeamRank(0,0,10,kind);BYTE* first=field<BYTE*>(reply,40);
        check(field<WORD>(reply,4)==0x7074 && field<DWORD>(reply,28)==12 && field<DWORD>(reply,32)==kind && field<BYTE*>(reply,44)-first==640,"native rank response retains total, sort and ten-row ABI");
        bool correct=true;for(int i=0;i<10;++i){BYTE* row=first+i*64;correct=correct && field<BYTE*>(row,0)==va(0x4fc23c) && field<DWORD>(row,4)==expected[i] && field<DWORD>(row,60)==(DWORD)i+1 && field<DWORD>(row,44)==0 && field<DWORD>(row,48)==0 && field<DWORD>(row,52)==1 && field<DWORD>(row,56)==0;}
        check(correct,"native team ordering is stable and battle stats are not invented");
    }
    reply=specialTeamRank(10,0,10,4);BYTE* first=field<BYTE*>(reply,40);
    check(field<DWORD>(reply,28)==12 && field<BYTE*>(reply,44)-first==128 && field<DWORD>(first,4)==teams[10] && field<DWORD>(first+64,60)==12,"second native rank page contains remaining teams and absolute positions");
    reply=specialTeamRank(-1,teams.back(),10,2);check(field<DWORD>(field<BYTE*>(reply,40),60)==11,"my-position query locates team on the correct page");
    reply=specialTeamRank(0x7fffffff,0,0xffffffff,0xffffffff);check(field<DWORD>(reply,28)==12 && field<DWORD>(reply,32)==4 && field<BYTE*>(reply,44)-field<BYTE*>(reply,40)==64,"invalid rank bounds cannot allocate unbounded rows or escape the final page");
    auto a=readSpecialState(paths[0]),b=readSpecialState(paths[1]);
    a.combat.teams[a.team]={1,3,0,6000};b.combat.teams[b.team]={3,1,0,1000};
    check(loadAccount("RankMember") && createAccountCharacter("RankMember",77,150179999),"create real member for team rank count");auto memberPath=accountFile;
    a.teamInvites[localUserId]=123;specialState.team=a.team;specialState.teamOwner=a.teamOwner;specialState.teamToken=123;check(saveAccount(),"persist accepted team membership for ranking");
    check(reborn::atomicText(paths[0],L"[Character]\r\nCreated=1\r\nName=RankFixture0\r\n"+serializeSpecialState(a)) && reborn::atomicText(paths[1],L"[Character]\r\nCreated=1\r\nName=RankFixture1\r\n"+serializeSpecialState(b)),"persist distinct real-shaped team contribution fixtures");
    for(DWORD kind=0;kind<5;++kind){reply=specialTeamRank(0,0,10,kind);BYTE* row=field<BYTE*>(reply,40);DWORD expected=kind==2?b.team:a.team;
        check(field<DWORD>(row,4)==expected && field<DWORD>(row,60)==1,"each native rank category sorts its actual name, points, win-rate, members or level");}
    reply=specialTeamRank(0,0,10,1);BYTE* ranked=field<BYTE*>(reply,40);
    check(field<DWORD>(ranked,8)==3 && field<DWORD>(ranked,44)==1 && field<DWORD>(ranked,48)==3 && field<DWORD>(ranked,52)==2 && field<DWORD>(ranked,56)==6000,"native rank ABI reports actual offline team level, wins, losses, membership and points");
    BYTE* detail=specialTeamDetail(a.team);check(detail!=nullptr,"current member may query native team detail");detail+=28;
    check(readText(detail+16)=="RankFixture0" && field<DWORD>(detail,44)==2 && field<DWORD>(detail,48)==1 && field<DWORD>(detail,52)==3 && field<DWORD>(detail,56)==6000,"team detail retains name string and distinct roster/statistic fields");
    std::wstring rules=fixture+L"\\RebornData\\team-rules.ini";
    check(reborn::atomicText(rules,L"[Rules]\r\nVersion=1\r\n[Levels]\r\nCount=2\r\nLevel1=100\r\nLevel2=500\r\n") && specialTeamLevel(99)==0 && specialTeamLevel(100)==1 && specialTeamLevel(500)==2,"offline team level thresholds are configurable with inclusive boundaries");
    check(reborn::atomicText(rules,L"[Rules]\r\nVersion=1\r\n[Levels]\r\nCount=2\r\nLevel1=500\r\nLevel2=100\r\n") && specialTeamLevel(6000)==0,"invalid decreasing thresholds cannot fabricate a team level");DeleteFileW(rules.c_str());
    accountLease.release();DeleteFileW(memberPath.c_str());for(const auto& path:paths)DeleteFileW(path.c_str());RemoveDirectoryW((fixture+L"\\RebornData").c_str());RemoveDirectoryW(fixture.c_str());wcscpy_s(root,savedRoot.c_str());
}
