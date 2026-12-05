#pragma once
// A durable intent is committed before either account is updated. All callers
// hold StoreGate; recovery rolls forward and merges only team fields.
static void specialCopyTeam(NativeSpecialState& to,const NativeSpecialState& from) {
    to.team=from.team;to.teamOwner=from.teamOwner;to.teamToken=from.teamToken;
    to.teamName=from.teamName;to.teamMessage=from.teamMessage;to.teamIcon=from.teamIcon;to.iconHash=from.iconHash;
    to.teamInvites=from.teamInvites;to.teamDeclined=from.teamDeclined;to.nextTeamInvite=from.nextTeamInvite;
    to.teamRevision=from.teamRevision;to.teamOfficers=from.teamOfficers;
}
static std::wstring specialTransferPath(const wchar_t* leaf) {return std::wstring(root)+L"\\RebornData\\"+leaf;}
static bool specialNativeAccountLeaf(const std::wstring& leaf) {
    if(leaf.size()!=27 || leaf.substr(0,7)!=L"native-" || leaf.substr(23)!=L".ini")return false;
    return leaf.find_first_not_of(L"0123456789abcdef",7)>22;
}
static bool specialReplaceTeam(const std::wstring& path,const NativeSpecialState& team) {
    NativeSpecialState merged=readSpecialState(path);
    if(merged.teamRevision>=team.teamRevision)return true;
    specialCopyTeam(merged,team);
    std::vector<wchar_t> names(65536);DWORD n=GetPrivateProfileSectionNamesW(names.data(),(DWORD)names.size(),path.c_str());
    if(!n || n>=names.size()-2)return false;
    std::wstring textValue;
    for(const wchar_t* section=names.data();*section;section+=wcslen(section)+1) {
        if(!_wcsicmp(section,L"Special") || !_wcsicmp(section,L"BoxHistory") || !_wcsnicmp(section,L"BoxReceipt",10) ||
           !_wcsnicmp(section,L"Combat",6) || !_wcsnicmp(section,L"TeamCombat",10))continue;
        std::vector<wchar_t> values(1024*1024);
        DWORD size=GetPrivateProfileSectionW(section,values.data(),(DWORD)values.size(),path.c_str());
        if(size>=values.size()-2)return false;
        textValue+=L"["+std::wstring(section)+L"]\r\n";
        for(const wchar_t* entry=values.data();*entry;entry+=wcslen(entry)+1)textValue+=std::wstring(entry)+L"\r\n";
    }
    return reborn::atomicText(path,textValue+serializeSpecialState(merged));
}
static bool specialRecoverTeamTransfer() {
    reborn::StoreGate gate(root);if(!gate)return false;
    auto pending=specialTransferPath(L"team-transfer.pending.ini");
    if(GetFileAttributesW(pending.c_str())==INVALID_FILE_ATTRIBUTES)return GetLastError()==ERROR_FILE_NOT_FOUND || GetLastError()==ERROR_PATH_NOT_FOUND;
    if(GetPrivateProfileIntW(L"Transfer",L"Version",0,pending.c_str())!=1)return false;
    for(int i=0;i<2;++i) {
        auto stage=specialTransferPath(i?L"team-transfer-1.ini":L"team-transfer-0.ini");
        auto leaf=specialRead(stage,L"Transfer",L"Target");
        if(!specialNativeAccountLeaf(leaf))return false;
        auto team=readSpecialState(stage);
        if(!team.teamRevision || !team.team || !team.teamOwner ||
           !specialReplaceTeam(specialTransferPath(leaf.c_str()),team))return false;
    }
    if(!DeleteFileW(pending.c_str()))return false;
    DeleteFileW(specialTransferPath(L"team-transfer-0.ini").c_str());
    DeleteFileW(specialTransferPath(L"team-transfer-1.ini").c_str());return true;
}
static bool specialStageTeamTransfer(const std::wstring& source,const NativeSpecialState& oldLeader,const std::wstring& target,const NativeSpecialState& newLeader) {
    reborn::StoreGate gate(root);if(!gate || !_wcsicmp(source.c_str(),target.c_str()))return false;
    if(!specialRecoverTeamTransfer())return false;
    const std::wstring paths[]={source,target};const NativeSpecialState* states[]={&oldLeader,&newLeader};
    for(int i=0;i<2;++i) {
        auto leaf=paths[i].substr(paths[i].find_last_of(L"\\/")+1);
        if(!specialNativeAccountLeaf(leaf) || _wcsicmp(paths[i].c_str(),specialTransferPath(leaf.c_str()).c_str()))return false;
        NativeSpecialState team;specialCopyTeam(team,*states[i]);
        if(!reborn::atomicText(specialTransferPath(i?L"team-transfer-1.ini":L"team-transfer-0.ini"),
            L"[Transfer]\r\nTarget="+leaf+L"\r\n"+serializeSpecialState(team)))return false;
    }
    return reborn::atomicText(specialTransferPath(L"team-transfer.pending.ini"),L"[Transfer]\r\nVersion=1\r\n");
}
static void specialSyncTeamState() {
    if(reborn::lan::configured())return;
    if(accountFile.empty())return;
    auto disk=readSpecialState(accountFile);
    if(disk.teamRevision>specialState.teamRevision)specialCopyTeam(specialState,disk);
}
