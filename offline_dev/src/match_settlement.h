#pragma once
#include "offline_frontend.h"

namespace reborn {
enum class MatchSettlementStatus { None, Ready, Committed, Invalid, Legacy };
struct MatchSettlement { DWORD experience=0,gold=0,won=0; };

inline bool recoverableSettlementMode(DWORD mode) { return mode==0 || mode==4 || mode==5 || mode==6; }
inline bool settlementNumber(const std::wstring& path,const wchar_t* section,const wchar_t* key,DWORD maximum,DWORD& result) {
    wchar_t text[32]={};
    DWORD length=GetPrivateProfileStringW(section,key,L"",text,_countof(text),path.c_str());
    if(!length || length>=_countof(text)-1)return false;
    DWORD value=0;
    for(DWORD i=0;i<length;++i) {
        if(text[i]<L'0' || text[i]>L'9')return false;
        DWORD digit=text[i]-L'0';
        if(digit>maximum || value>(maximum-digit)/10)return false;
        value=value*10+digit;
    }
    result=value;return true;
}
inline MatchSettlementStatus readSettlementProfile(const std::wstring& path,DWORD owner,Profile& profile) {
    DWORD mode=0;
    if(!settlementNumber(path,L"Profile",L"Mode",8,mode) || !recoverableSettlementMode(mode))return MatchSettlementStatus::None;
    // A finished match must use its original bonus snapshot, including at login.
    DWORD version=0;
    if(!settlementNumber(path,L"Settlement",L"Version",1,version)) {
        wchar_t value[32]={};
        return GetPrivateProfileStringW(L"Settlement",L"Version",L"",value,_countof(value),path.c_str())?
            MatchSettlementStatus::Invalid:MatchSettlementStatus::Legacy;
    }
    if(version!=1 || !loadProfile(path,profile))return MatchSettlementStatus::Invalid;
    DWORD recordedOwner=0,xpMultiplier=0,goldMultiplier=0,scene=0;
    if(!owner || !settlementNumber(path,L"Settlement",L"Owner",0x7fffffff,recordedOwner) || recordedOwner!=owner ||
       !settlementNumber(path,L"Settlement",L"ExperienceMultiplier",2,xpMultiplier) || !xpMultiplier ||
       !settlementNumber(path,L"Settlement",L"GoldMultiplier",2,goldMultiplier) || !goldMultiplier ||
       !settlementNumber(path,L"Profile",L"Scene",101,scene) ||
       (mode==6?(scene!=0 && scene!=1 && scene!=101):scene>7))return MatchSettlementStatus::Invalid;
    if(!profile.pvpSession.empty()) {
        wchar_t sharedSession[128]={};
        DWORD n=GetPrivateProfileStringW(L"PvP",L"Session",L"",sharedSession,_countof(sharedSession),path.c_str());
        DWORD seat=0,mask=0;
        if(!n || n>=_countof(sharedSession)-1 || profile.pvpSession!=sharedSession ||
           !settlementNumber(path,L"PvP",L"Seat",maxPvpPlayers-1,seat) ||
           !settlementNumber(path,L"PvP",L"Mask",pvpSeatMask,mask) || mask!=profile.pvpMask ||
           !(mask&1) || mask==1 || !(mask&(1u<<seat)))return MatchSettlementStatus::Invalid;
        for(DWORD i=0;i<maxPvpPlayers;++i)if(mask&(1u<<i)) {
            DWORD id=0;std::wstring key=L"Player"+std::to_wstring(i)+L"Id";
            if(!settlementNumber(path,L"PvP",key.c_str(),0x7fffffff,id) || !id ||
               id!=profile.pvpIds[i] || (i==seat && id!=owner))return MatchSettlementStatus::Invalid;
        }
    }
    if(profile.session.empty() || profile.session.size()>=127)return MatchSettlementStatus::Invalid;
    return MatchSettlementStatus::Ready;
}
inline MatchSettlementStatus readMatchSettlement(const std::wstring& path,DWORD owner,const std::wstring& committed,Profile& profile,MatchSettlement& result) {
    const std::wstring outcome=path+L".result.ini";
    DWORD complete=0;
    if(!settlementNumber(outcome,L"Result",L"Complete",1,complete) || complete!=1)return MatchSettlementStatus::None;
    auto status=readSettlementProfile(path,owner,profile);
    if(status!=MatchSettlementStatus::Ready)return status;
    wchar_t session[128]={},matchSession[128]={};
    DWORD n=GetPrivateProfileStringW(L"Result",L"Session",L"",session,_countof(session),outcome.c_str());
    DWORD m=GetPrivateProfileStringW(L"Profile",L"Session",L"",matchSession,_countof(matchSession),path.c_str());
    if(!n || n>=_countof(session)-1 || m!=n || wcscmp(session,matchSession) || profile.session!=session)return MatchSettlementStatus::Invalid;
    if(committed==session)return MatchSettlementStatus::Committed;
    DWORD experience=0,gold=0,won=0;
    if(!settlementNumber(outcome,L"Result",L"Experience",10000000,experience) ||
       !settlementNumber(outcome,L"Result",L"Gold",10000000,gold) ||
       !settlementNumber(outcome,L"Result",L"Won",1,won))return MatchSettlementStatus::Invalid;
    result={experience*profile.experienceMultiplier,gold*profile.goldMultiplier,won};
    return MatchSettlementStatus::Ready;
}
}
