#pragma once
static std::map<DWORD,reborn::TeamCombat> specialTeamTotals(const std::vector<NativeAccountRecord>& accounts) {
    std::map<DWORD,reborn::TeamCombat> totals;
    for(const auto& account:accounts)for(const auto& entry:account.special.combat.teams){auto& to=totals[entry.first];const auto& t=entry.second;
        to.wins=reborn::combatAdd(to.wins,t.wins);to.losses=reborn::combatAdd(to.losses,t.losses);
        to.draws=reborn::combatAdd(to.draws,t.draws);to.points=reborn::combatAdd(to.points,t.points);}
    return totals;
}
static DWORD specialTeamLevel(DWORD points) {
    auto path=std::wstring(root)+L"\\RebornData\\team-rules.ini";
    std::vector<DWORD> thresholds={1000,3000,6000,10000,15000,22000,30000,40000,55000};
    DWORD attrs=GetFileAttributesW(path.c_str());
    if(attrs!=INVALID_FILE_ATTRIBUTES) {
        DWORD version=0,count=0;
        if(!lootNumber(path,L"Rules",L"Version",0,version) || version!=1 ||
           !lootNumber(path,L"Levels",L"Count",0,count) || count>9)return 0;
        thresholds.clear();DWORD previous=0;
        for(DWORD i=1;i<=count;++i){DWORD value=0;
            if(!lootNumber(path,L"Levels",(L"Level"+std::to_wstring(i)).c_str(),0,value) || value<=previous || value>10000000)return 0;
            thresholds.push_back(value);previous=value;}
    } else if(GetLastError()!=ERROR_FILE_NOT_FOUND && GetLastError()!=ERROR_PATH_NOT_FOUND)return 0;
    DWORD level=0;for(DWORD threshold:thresholds)if(points>=threshold)++level;return level;
}
