#pragma once
#include "local_pvp.h"
#include "match_settlement.h"

namespace reborn {
inline std::wstring battleReceiptEndpoint(){
    sockaddr_in address={};wchar_t host[16]={};
    if(!lan::startup() || !lan::endpoint(address) || !InetNtopW(AF_INET,&address.sin_addr,host,_countof(host)))return {};
    return std::wstring(host)+L":"+std::to_wstring(ntohs(address.sin_port));
}
inline bool issueBattleReceipt(Profile& profile){
    profile.receiptEndpoint=battleReceiptEndpoint();
    BYTE bytes[32]={};
    if(profile.receiptEndpoint.empty() || BCryptGenRandom(nullptr,bytes,sizeof(bytes),BCRYPT_USE_SYSTEM_PREFERRED_RNG)<0)return false;
    constexpr wchar_t hex[]=L"0123456789abcdef";
    for(BYTE value:bytes){profile.receiptToken+=hex[value>>4];profile.receiptToken+=hex[value&15];}
    if(profile.mode==6){
        if(BCryptGenRandom(nullptr,bytes,sizeof(bytes),BCRYPT_USE_SYSTEM_PREFERRED_RNG)<0)return false;
        for(BYTE value:bytes){profile.reentryToken+=hex[value>>4];profile.reentryToken+=hex[value&15];}
    }
    return true;
}
inline bool battleReceiptBytes(const Profile& profile,BYTE (&token)[32]){
    if(profile.receiptToken.size()!=2*sizeof(token) || profile.receiptEndpoint.empty() || profile.receiptEndpoint!=battleReceiptEndpoint())return false;
    auto digit=[](wchar_t c){return c>=L'0' && c<=L'9'?c-L'0':c>=L'a' && c<=L'f'?c-L'a'+10:-1;};
    bool any=false;
    for(size_t i=0;i<sizeof(token);++i){
        int hi=digit(profile.receiptToken[2*i]),lo=digit(profile.receiptToken[2*i+1]);
        if(hi<0 || lo<0)return false;
        token[i]=(BYTE)((hi<<4)|lo);any|=token[i]!=0;
    }
    return any;
}
inline bool battleReentryBytes(const Profile& profile,BYTE (&token)[32]){
    Profile credential=profile;credential.receiptToken=profile.reentryToken;
    return battleReceiptBytes(credential,token);
}
inline bool writeMatchResult(const std::wstring& path,const std::wstring& session,DWORD experience,DWORD gold,bool won,const BattleStats& stats){
    if(path.empty() || session.empty() || experience>10000000 || gold>10000000)return false;
    std::wstring text=L"[Result]\r\nSession="+session+L"\r\nComplete=1\r\nExperience="+std::to_wstring(experience)+L"\r\nGold="+std::to_wstring(gold)+L"\r\nWon="+std::to_wstring(won?1:0)+L"\r\n";
    return atomicText(path+L".result.ini",text+battleStatsText(stats));
}
enum class BattleReceiptRecovery { Missing, Restored, WriteFailed };
inline BattleReceiptRecovery recoverBattleReceipt(const std::wstring& path,DWORD role,const std::wstring& committed){
    Profile profile;lan::BattleReceiptQuery query={};
    if(readSettlementProfile(path,role,profile)!=MatchSettlementStatus::Ready || profile.session==committed || profile.pvpSession.empty() ||
       !battleReceiptBytes(profile,query.receipt) || !lan::battleOpen(profile.pvpSession,profile.pvpSeat,profile.pvpMask,query.battle))return BattleReceiptRecovery::Missing;
    wchar_t savedSession[128]={};
    DWORD length=GetPrivateProfileStringW(L"Result",L"Session",L"",savedSession,_countof(savedSession),(path+L".result.ini").c_str());
    if(length>=_countof(savedSession)-1 || (length && (profile.session==savedSession || committed!=savedSession)))return BattleReceiptRecovery::Missing;
    query.roleId=role;
    lan::Connection connection;std::vector<BYTE> reply;
    if(!connection.connectTo(sizeof(pvp::Lobby),sizeof(pvp::Result),pvp::version,500) || !(connection.capabilities&lan::battleReceiptCapability) ||
       !connection.request(lan::ReadBattleReceipt,&query,sizeof(query),reply) || reply.size()!=sizeof(pvp::Result))return BattleReceiptRecovery::Missing;
    pvp::Result result={};memcpy(&result,reply.data(),sizeof(result));
    if(result.id!=role || result.complete!=1 || result.won>1 || result.experience>10000000 || result.gold>10000000)return BattleReceiptRecovery::Missing;
    return writeMatchResult(path,profile.session,result.experience,result.gold,result.won!=0,result.stats)?BattleReceiptRecovery::Restored:BattleReceiptRecovery::WriteFailed;
}
}
