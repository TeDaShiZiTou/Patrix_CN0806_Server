#pragma once
#include "match_settlement.h"

namespace reborn {
// Retain the PVE-only reader for its existing boundary checks and callers.
using PveSettlementStatus=MatchSettlementStatus;
using PveSettlement=MatchSettlement;
inline bool pveSettlementNumber(const std::wstring& path,const wchar_t* section,const wchar_t* key,DWORD maximum,DWORD& result) {
    return settlementNumber(path,section,key,maximum,result);
}
inline PveSettlementStatus readPveSettlement(const std::wstring& path,DWORD owner,const std::wstring& committed,Profile& profile,PveSettlement& result) {
    if(GetPrivateProfileIntW(L"Profile",L"Mode",-1,path.c_str())!=6)return PveSettlementStatus::None;
    return readMatchSettlement(path,owner,committed,profile,result);
}
}
