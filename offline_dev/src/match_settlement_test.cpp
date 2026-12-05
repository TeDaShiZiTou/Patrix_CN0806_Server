#include "match_settlement.h"
#include <cstdio>

static unsigned checks=0;
static void check(bool value,const char* label) {
    ++checks;if(!value){fprintf(stderr,"FAILED %s\n",label);ExitProcess(1);}
}
int wmain(int argc,wchar_t** argv) {
    if(argc!=2)return 2;
    std::wstring path=std::wstring(argv[1])+L"\\pending.match.ini",result=path+L".result.ini";
    if(GetFileAttributesW(path.c_str())!=INVALID_FILE_ATTRIBUTES)return 3;
    reborn::Profile source;source.scene=4;source.session=L"settlement-round-1";
    source.settlementVersion=1;source.settlementOwner=42;source.pvpSession=L"room-round-1";source.pvpMask=15;
    for(int i=0;i<reborn::maxPvpPlayers;++i)source.pvpIds[i]=100+i;
    const std::wstring outcome=L"[Result]\r\nSession=settlement-round-1\r\nComplete=1\r\nExperience=2000\r\nGold=1900\r\nWon=1\r\n";
    auto reset=[&](){check(reborn::saveProfile(path,source) && reborn::atomicText(result,outcome),"reset isolated pair");};
    auto status=[&](DWORD owner=42,const std::wstring& committed=L"") {
        reborn::Profile loaded;reborn::MatchSettlement reward;
        return reborn::readMatchSettlement(path,owner,committed,loaded,reward);
    };
    using S=reborn::MatchSettlementStatus;
    for(int mode:{0,4,5})for(int seat=0;seat<reborn::maxPvpPlayers;++seat) {
        source.mode=mode;source.pvpSeat=seat;source.experienceMultiplier=seat%2+1;source.goldMultiplier=(seat+1)%2+1;
        for(int i=0;i<reborn::maxPvpPlayers;++i)source.pvpIds[i]=i==seat?42:100+i;
        reset();reborn::Profile loaded;reborn::MatchSettlement reward;
        check(reborn::readMatchSettlement(path,42,L"",loaded,reward)==S::Ready && loaded.pvpSeat==seat &&
              reward.experience==2000*source.experienceMultiplier && reward.gold==1900*source.goldMultiplier,"both PVP modes recover each seat with independent bonuses");
        check(status(42,source.session)==S::Committed,"committed result is idempotent");
        check(status(43)==S::Invalid,"foreign account cannot recover");
        WritePrivateProfileStringW(L"PvP",L"Seat",L"4",path.c_str());
        check(status()==S::Invalid,"seat outside four-player layout rejected");
        reset();std::wstring key=L"Player"+std::to_wstring(seat)+L"Id";
        WritePrivateProfileStringW(L"PvP",key.c_str(),nullptr,path.c_str());
        check(status()==S::Invalid,"missing owner seat id is not inferred");
        reset();WritePrivateProfileStringW(L"PvP",key.c_str(),L"77",path.c_str());
        check(status()==S::Invalid,"result cannot be claimed from another seat");
    }
    for(const wchar_t* key:{L"Experience",L"Gold"})for(const wchar_t* value:{L"-1",L"10000001",L"4294967296",L"2junk",L"",L"99999999999999999999999999999999999999"}) {
        reset();WritePrivateProfileStringW(L"Result",key,value,result.c_str());
        check(status()==S::Invalid,"malformed rewards rejected");
    }
    reset();WritePrivateProfileStringW(L"Result",L"Complete",L"0",result.c_str());
    check(status()==S::None,"unfinished match never recovers");
    reset();WritePrivateProfileStringW(L"Result",L"Session",L"another-round",result.c_str());
    check(status()==S::Invalid,"stale session rejected");
    reset();WritePrivateProfileStringW(L"Result",L"Won",nullptr,result.c_str());
    check(status()==S::Invalid,"missing outcome rejected");
    for(const wchar_t* value:{L"0",L"1",L"16",L"15junk",L"-1",L"7"}) {
        reset();WritePrivateProfileStringW(L"PvP",L"Mask",value,path.c_str());
        check(status()==S::Invalid,"owner must occupy a valid room mask");
    }
    reset();WritePrivateProfileStringW(L"PvP",L"Player0Id",L"42",path.c_str());
    check(status()==S::Invalid,"duplicate player ids rejected");
    reset();WritePrivateProfileStringW(L"PvP",L"Session",std::wstring(160,L'x').c_str(),path.c_str());
    check(status()==S::Invalid,"truncated shared session rejected");
    reset();WritePrivateProfileStringW(L"Settlement",L"Version",nullptr,path.c_str());
    check(status()==S::Legacy,"legacy bonuses never guessed");
    reset();WritePrivateProfileStringW(L"Settlement",L"Version",L"2",path.c_str());
    check(status()==S::Invalid,"unknown snapshot version rejected");
    for(const wchar_t* key:{L"ExperienceMultiplier",L"GoldMultiplier"})for(const wchar_t* value:{L"0",L"3",L"-1",L"2junk"}) {
        reset();WritePrivateProfileStringW(L"Settlement",key,value,path.c_str());
        check(status()==S::Invalid,"invalid bonuses rejected");
    }
    reset();WritePrivateProfileStringW(L"Profile",L"Scene",L"8",path.c_str());
    check(status()==S::Invalid,"invalid PVP map rejected");
    for(const wchar_t* mode:{L"1",L"2",L"3",L"7",L"8",L"5junk"}) {
        reset();WritePrivateProfileStringW(L"Profile",L"Mode",mode,path.c_str());
        check(status()==S::None,"unsupported modes do not recover");
    }
    reset();WritePrivateProfileStringW(L"Result",L"Experience",L"10000000",result.c_str());
    WritePrivateProfileStringW(L"Result",L"Gold",L"10000000",result.c_str());
    reborn::Profile loaded;reborn::MatchSettlement reward;
    check(reborn::readMatchSettlement(path,42,L"",loaded,reward)==S::Ready && reward.experience==20000000 && reward.gold==10000000,"maximum bonuses cannot overflow");
    DeleteFileW(path.c_str());DeleteFileW(result.c_str());
    printf("Match settlement checks passed=%u\n",checks);return 0;
}
