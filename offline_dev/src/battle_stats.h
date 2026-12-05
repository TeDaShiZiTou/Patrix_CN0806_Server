#pragma once
#include <windows.h>
#include <string>
#include <map>
namespace reborn {
struct WeaponStats {DWORD item=0,shots=0,hits=0,finishers=0,kills=0;};
struct BattleStats {
    DWORD valid=0,seconds=0,mode=0,wins=0,games=0,kills=0,deaths=0,outcome=0,count=0;
    WeaponStats weapons[16]={};
};
struct ModeStats {DWORD wins=0,games=0,kills=0,deaths=0;};
struct TeamCombat {DWORD wins=0,losses=0,draws=0,points=0;};
struct CombatHistory {DWORD seconds=0,winStreak=0,bestWinStreak=0;std::map<DWORD,ModeStats> modes;std::map<DWORD,WeaponStats> weapons;std::map<DWORD,TeamCombat> teams;};
inline bool validBattleStats(const BattleStats& s) {
    if(s.valid!=1 || s.seconds>86400 || s.mode>8 || s.games>1 || s.wins>s.games ||
       s.kills>100000 || s.deaths>100000 || s.outcome>2 || s.count>16)return false;
    for(DWORD i=0;i<s.count;++i){const auto& w=s.weapons[i];
        if(w.item<210000000 || w.item>=250000000 || w.shots>1000000 || w.hits>1000000 || w.finishers>100000 || w.kills>100000)return false;
        for(DWORD j=0;j<i;++j)if(s.weapons[j].item==w.item)return false;
    }
    return true;
}
inline DWORD combatAdd(DWORD a,DWORD b){return (DWORD)((ULONGLONG(a)+b)>10000000?10000000:ULONGLONG(a)+b);}
inline void accumulateCombat(CombatHistory& h,const BattleStats& s) {
    if(!validBattleStats(s))return;
    // HonourListFile kind 20 says consecutive victories in any mode. Only
    // games/wins actually supplied by the native result qualify; never infer
    // a victory from kills, rewards, elapsed time, or an uncounted result.
    if(s.games){h.winStreak=s.wins?combatAdd(h.winStreak,1):0;h.bestWinStreak=max(h.bestWinStreak,h.winStreak);}
    h.seconds=combatAdd(h.seconds,s.seconds);auto& m=h.modes[s.mode];
    m.wins=combatAdd(m.wins,s.wins);m.games=combatAdd(m.games,s.games);m.kills=combatAdd(m.kills,s.kills);m.deaths=combatAdd(m.deaths,s.deaths);
    for(DWORD i=0;i<s.count;++i){const auto& w=s.weapons[i];auto& to=h.weapons[w.item];to.item=w.item;
        to.shots=combatAdd(to.shots,w.shots);to.hits=combatAdd(to.hits,w.hits);to.finishers=combatAdd(to.finishers,w.finishers);to.kills=combatAdd(to.kills,w.kills);}
}
inline bool accumulateTeamCombat(CombatHistory& h,const BattleStats& s,DWORD team,DWORD opponent,DWORD experience) {
    if(!validBattleStats(s) || s.mode!=0 || !team || !opponent || team==opponent || experience>20000000)return false;
    auto& t=h.teams[team];if(s.outcome==1)t.wins=combatAdd(t.wins,1);else if(s.outcome==0)t.losses=combatAdd(t.losses,1);else t.draws=combatAdd(t.draws,1);
    t.points=combatAdd(t.points,experience);return true;
}
inline std::wstring battleStatsText(const BattleStats& s) {
    if(!validBattleStats(s))return {};
    std::wstring out=L"[BattleStats]\r\nVersion=2\r\n";
    const wchar_t* keys[]={L"Valid",L"Seconds",L"Mode",L"Wins",L"Games",L"Kills",L"Deaths",L"Outcome",L"Count"};
    const DWORD values[]={s.valid,s.seconds,s.mode,s.wins,s.games,s.kills,s.deaths,s.outcome,s.count};
    for(int i=0;i<9;++i)out+=std::wstring(keys[i])+L"="+std::to_wstring(values[i])+L"\r\n";
    for(DWORD i=0;i<s.count;++i){const auto& w=s.weapons[i];out+=L"[BattleWeapon"+std::to_wstring(i)+L"]\r\nItem="+std::to_wstring(w.item)+L"\r\nShots="+std::to_wstring(w.shots)+L"\r\nHits="+std::to_wstring(w.hits)+L"\r\nFinishers="+std::to_wstring(w.finishers)+L"\r\nKills="+std::to_wstring(w.kills)+L"\r\n";}
    return out;
}
inline BattleStats readBattleStats(const std::wstring& path) {
    BattleStats s;
    DWORD version=GetPrivateProfileIntW(L"BattleStats",L"Version",0,path.c_str());if(version!=1 && version!=2)return s;
    const wchar_t* keys[]={L"Valid",L"Seconds",L"Mode",L"Wins",L"Games",L"Kills",L"Deaths",L"Outcome",L"Count"};
    DWORD* values[]={&s.valid,&s.seconds,&s.mode,&s.wins,&s.games,&s.kills,&s.deaths,&s.outcome,&s.count};
    for(int i=0;i<9;++i)*values[i]=GetPrivateProfileIntW(L"BattleStats",keys[i],0xffffffffu,path.c_str());
    if(s.count>16)return {};
    for(DWORD i=0;i<s.count;++i){auto section=L"BattleWeapon"+std::to_wstring(i);auto& w=s.weapons[i];
        w.item=GetPrivateProfileIntW(section.c_str(),L"Item",0,path.c_str());w.shots=GetPrivateProfileIntW(section.c_str(),L"Shots",0xffffffffu,path.c_str());
        w.hits=GetPrivateProfileIntW(section.c_str(),L"Hits",0xffffffffu,path.c_str());w.finishers=GetPrivateProfileIntW(section.c_str(),L"Finishers",0xffffffffu,path.c_str());
        w.kills=version==2?GetPrivateProfileIntW(section.c_str(),L"Kills",0xffffffffu,path.c_str()):0;}
    return validBattleStats(s)?s:BattleStats{};
}
inline CombatHistory readCombatHistory(const std::wstring& path,UINT (WINAPI* readInt)(LPCWSTR,LPCWSTR,INT,LPCWSTR)=GetPrivateProfileIntW) {
    CombatHistory h;DWORD version=readInt(L"Combat",L"Version",0,path.c_str());if(version!=1 && version!=2 && version!=3)return h;
    h.seconds=readInt(L"Combat",L"Seconds",0,path.c_str());if(h.seconds>10000000)h.seconds=0;
    if(version==3){DWORD current=readInt(L"Combat",L"WinStreak",0xffffffffu,path.c_str()),best=readInt(L"Combat",L"BestWinStreak",0xffffffffu,path.c_str());
        if(current<=best && best<=10000000){h.winStreak=current;h.bestWinStreak=best;}}
    for(DWORD i=0;i<9;++i){auto section=L"CombatMode"+std::to_wstring(i);ModeStats m;
        m.games=readInt(section.c_str(),L"Games",0,path.c_str());m.wins=readInt(section.c_str(),L"Wins",0,path.c_str());
        m.kills=readInt(section.c_str(),L"Kills",0,path.c_str());m.deaths=readInt(section.c_str(),L"Deaths",0,path.c_str());
        if(m.wins<=m.games && m.games<=10000000 && m.kills<=10000000 && m.deaths<=10000000 && (m.games || m.kills || m.deaths))h.modes[i]=m;}
    DWORD teams=readInt(L"Combat",L"Teams",0,path.c_str());
    if(teams<=512)for(DWORD i=0;i<teams;++i){auto section=L"TeamCombat"+std::to_wstring(i);TeamCombat t;
        DWORD id=readInt(section.c_str(),L"Id",0,path.c_str());
        t.wins=readInt(section.c_str(),L"Wins",0,path.c_str());t.losses=readInt(section.c_str(),L"Losses",0,path.c_str());
        t.draws=readInt(section.c_str(),L"Draws",0,path.c_str());t.points=readInt(section.c_str(),L"Points",0,path.c_str());
        if(id && t.wins<=10000000 && t.losses<=10000000 && t.draws<=10000000 && t.points<=10000000)h.teams.emplace(id,t);}
    DWORD count=readInt(L"Combat",L"Weapons",0,path.c_str());if(count>512)return h;
    for(DWORD i=0;i<count;++i){auto section=L"CombatWeapon"+std::to_wstring(i);WeaponStats w;
        w.item=readInt(section.c_str(),L"Item",0,path.c_str());w.shots=readInt(section.c_str(),L"Shots",0,path.c_str());
        w.hits=readInt(section.c_str(),L"Hits",0,path.c_str());w.finishers=readInt(section.c_str(),L"Finishers",0,path.c_str());
        w.kills=version>=2?readInt(section.c_str(),L"Kills",0xffffffffu,path.c_str()):0;
        if(w.item>=210000000 && w.item<250000000 && w.shots<=10000000 && w.hits<=10000000 && w.finishers<=10000000 && w.kills<=10000000)h.weapons.emplace(w.item,w);}
    return h;
}
inline std::wstring combatHistoryText(const CombatHistory& h) {
    std::wstring out=L"[Combat]\r\nVersion=3\r\nSeconds="+std::to_wstring(h.seconds)+L"\r\nWinStreak="+std::to_wstring(h.winStreak)+L"\r\nBestWinStreak="+std::to_wstring(h.bestWinStreak)+L"\r\nWeapons="+std::to_wstring(h.weapons.size())+L"\r\nTeams="+std::to_wstring(h.teams.size())+L"\r\n";
    DWORD index=0;for(const auto& entry:h.teams){const auto& t=entry.second;out+=L"[TeamCombat"+std::to_wstring(index++)+L"]\r\nRules=Offline\r\nId="+std::to_wstring(entry.first)+L"\r\nWins="+std::to_wstring(t.wins)+L"\r\nLosses="+std::to_wstring(t.losses)+L"\r\nDraws="+std::to_wstring(t.draws)+L"\r\nPoints="+std::to_wstring(t.points)+L"\r\n";}
    for(const auto& entry:h.modes){const auto& m=entry.second;out+=L"[CombatMode"+std::to_wstring(entry.first)+L"]\r\nWins="+std::to_wstring(m.wins)+L"\r\nGames="+std::to_wstring(m.games)+L"\r\nKills="+std::to_wstring(m.kills)+L"\r\nDeaths="+std::to_wstring(m.deaths)+L"\r\n";}
    DWORD i=0;for(const auto& entry:h.weapons){const auto& w=entry.second;out+=L"[CombatWeapon"+std::to_wstring(i++)+L"]\r\nItem="+std::to_wstring(w.item)+L"\r\nShots="+std::to_wstring(w.shots)+L"\r\nHits="+std::to_wstring(w.hits)+L"\r\nFinishers="+std::to_wstring(w.finishers)+L"\r\nKills="+std::to_wstring(w.kills)+L"\r\n";}
    return out;
}
}
