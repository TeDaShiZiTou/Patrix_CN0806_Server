#include "pve_settlement.h"
#include <cstdio>

static unsigned checks=0;
static void check(bool value,const char* label) {
    ++checks;if(!value){fprintf(stderr,"FAILED %s\n",label);ExitProcess(1);}
}
int wmain(int argc,wchar_t** argv) {
    if(argc!=2)return 2;
    std::wstring path=std::wstring(argv[1])+L"\\pending.match.ini",result=path+L".result.ini";
    if(GetFileAttributesW(path.c_str())!=INVALID_FILE_ATTRIBUTES)return 3;
    reborn::Profile source;source.mode=6;source.scene=1;source.session=L"settlement-round-1";
    source.settlementVersion=1;source.settlementOwner=42;source.experienceMultiplier=2;
    check(reborn::saveProfile(path,source),"write durable profile");
    const std::wstring outcome=L"[Result]\r\nSession=settlement-round-1\r\nComplete=1\r\nExperience=2000\r\nGold=1900\r\nWon=1\r\n";
    auto reset=[&](){check(reborn::saveProfile(path,source) && reborn::atomicText(result,outcome),"reset isolated pair");};
    auto status=[&](DWORD owner=42,const std::wstring& committed=L"") {
        reborn::Profile loaded;reborn::PveSettlement reward;
        return reborn::readPveSettlement(path,owner,committed,loaded,reward);
    };
    reset();reborn::Profile loaded;reborn::PveSettlement reward;
    check(reborn::readPveSettlement(path,42,L"",loaded,reward)==reborn::PveSettlementStatus::Ready && reward.experience==4000 && reward.gold==1900 && reward.won==1,"snapshot doubles only experience");
    check(status(42,source.session)==reborn::PveSettlementStatus::Committed,"committed session is idempotent");
    check(status(43)==reborn::PveSettlementStatus::Invalid,"different account cannot recover");
    for(const wchar_t* text:{L"-1",L"10000001",L"4294967296",L"2junk",L"",L"99999999999999999999999999999999999999"}) {
        reset();WritePrivateProfileStringW(L"Result",L"Experience",text,result.c_str());
        check(status()==reborn::PveSettlementStatus::Invalid,"invalid reward rejected");
    }
    reset();WritePrivateProfileStringW(L"Result",L"Complete",L"0",result.c_str());
    check(status()==reborn::PveSettlementStatus::None,"unfinished match never earns rewards");
    reset();WritePrivateProfileStringW(L"Result",L"Session",L"another-round",result.c_str());
    check(status()==reborn::PveSettlementStatus::Invalid,"stale result rejected");
    reset();WritePrivateProfileStringW(L"Result",L"Won",nullptr,result.c_str());
    check(status()==reborn::PveSettlementStatus::Invalid,"missing outcome rejected");
    reset();WritePrivateProfileStringW(L"Result",L"Won",L"2",result.c_str());
    check(status()==reborn::PveSettlementStatus::Invalid,"invalid outcome rejected");
    for(const wchar_t* key:{L"ExperienceMultiplier",L"GoldMultiplier"})for(const wchar_t* text:{L"0",L"3",L"2junk",L"-1"}) {
        reset();WritePrivateProfileStringW(L"Settlement",key,text,path.c_str());
        check(status()==reborn::PveSettlementStatus::Invalid,"invalid bonus rejected");
    }
    reset();WritePrivateProfileStringW(L"Settlement",L"Version",nullptr,path.c_str());
    check(status()==reborn::PveSettlementStatus::Legacy,"legacy bonus never guessed");
    reset();WritePrivateProfileStringW(L"Profile",L"Scene",L"2",path.c_str());
    check(status()==reborn::PveSettlementStatus::Invalid,"invalid PVE scene rejected");
    reset();WritePrivateProfileStringW(L"Profile",L"Mode",L"0",path.c_str());
    check(status()==reborn::PveSettlementStatus::None,"PVP excluded from recovery");
    reset();WritePrivateProfileStringW(L"Profile",L"Mode",L"6junk",path.c_str());
    check(status()!=reborn::PveSettlementStatus::Ready,"malformed mode rejected");
    reset();std::wstring longSession(160,L'x');
    WritePrivateProfileStringW(L"Profile",L"Session",longSession.c_str(),path.c_str());
    WritePrivateProfileStringW(L"Result",L"Session",longSession.c_str(),result.c_str());
    check(status()==reborn::PveSettlementStatus::Invalid,"truncated sessions cannot match");
    reset();source.experienceMultiplier=1;source.goldMultiplier=2;source.scene=0;
    check(reborn::saveProfile(path,source),"save sky bonus snapshot");
    WritePrivateProfileStringW(L"Result",L"Won",L"0",result.c_str());
    check(reborn::readPveSettlement(path,42,L"",loaded,reward)==reborn::PveSettlementStatus::Ready && reward.experience==2000 && reward.gold==3800 && reward.won==0,"defeat and independent gold bonus recover");
    source.pvpSession=L"cooperative-generation-1";source.pvpMask=15;
    for(int scene:{0,1})for(int seat=0;seat<reborn::maxPvpPlayers;++seat){
        source.scene=scene;source.pvpSeat=seat;source.experienceMultiplier=seat%2+1;source.goldMultiplier=(seat+1)%2+1;
        for(int i=0;i<reborn::maxPvpPlayers;++i)source.pvpIds[i]=i==seat?42:100+i;
        reset();
        check(reborn::readPveSettlement(path,42,L"",loaded,reward)==reborn::PveSettlementStatus::Ready && reward.experience==2000*source.experienceMultiplier && reward.gold==1900*source.goldMultiplier,"cooperative reward recovers using the original owner and bonus snapshot");
        check(status(43)==reborn::PveSettlementStatus::Invalid,"another account cannot recover cooperative reward");
        check(status(42,source.session)==reborn::PveSettlementStatus::Committed,"cooperative retry does not award twice");
        WritePrivateProfileStringW(L"PvP",(L"Player"+std::to_wstring(seat)+L"Id").c_str(),L"999",path.c_str());
        check(status()==reborn::PveSettlementStatus::Invalid,"cooperative owner outside roster is rejected");
    }
    DeleteFileW(path.c_str());DeleteFileW(result.c_str());
    printf("PVE settlement checks passed=%u\n",checks);return 0;
}
