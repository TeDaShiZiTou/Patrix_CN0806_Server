#pragma once
#include "native_battle_stats.h"
static void testBattleStatistics() {
    static_assert(reborn::nativeBattleResultRecordSize==116,"native result record size must match 1070 layout");
    static_assert(reborn::nativeBattleSecondsOffset==64,"native seconds offset must match 1070 layout");
    BYTE record[116]={},weapons[64]={};
    field<DWORD>(record,64)=601;field<DWORD>(record,72)=0;field<DWORD>(record,80)=1;field<DWORD>(record,84)=1;
    field<DWORD>(record,88)=7;field<DWORD>(record,92)=2;
    field<BYTE*>(record,104)=weapons;field<BYTE*>(record,108)=weapons+64;
    field<DWORD>(weapons,4)=210041500;field<DWORD>(weapons,8)=50;field<DWORD>(weapons,12)=23;field<DWORD>(weapons,20)=7;field<DWORD>(weapons,28)=3;
    field<DWORD>(weapons+32,4)=220014000;
    auto stats=reborn::nativeBattleStats(record,0,1);
    check(stats.valid && stats.seconds==601 && stats.kills==7 && stats.deaths==2 && stats.wins==1 && stats.games==1 && stats.count==1 && stats.weapons[0].shots==50 && stats.weapons[0].hits==23 && stats.weapons[0].finishers==3,"116-byte native result supplies real duration, mode and weapon statistics");
    check(reborn::nativeBattleSecondsRaw(record)==601,"raw native seconds probe reads the DWORD at offset 64");
    field<DWORD>(record,64)=0;check(reborn::nativeBattleSecondsRaw(record)==0,"raw native seconds probe preserves a zero source value");field<DWORD>(record,64)=601;
    field<DWORD>(record,4)=0x12345678;auto probe=reborn::nativeBattleRecordProbe(record,2);
    check(probe.index==2 && probe.offset==232 && probe.roleId==0x12345678 && probe.seconds==601,"native record probe maps index, boundary, role ID and raw seconds only");
    check(!reborn::nativeBattleStats(record,6,1).valid,"wrong-mode native result cannot contaminate statistics");
    check(stats.weapons[0].kills==7,"native weapon kill counter comes from offset 20");
    field<DWORD>(weapons+32,20)=1;auto killOnly=reborn::nativeBattleStats(record,0,1);
    check(killOnly.count==2 && killOnly.weapons[1].kills==1 && !killOnly.weapons[1].shots,"kill-only native weapon row is retained even without shots");field<DWORD>(weapons+32,20)=0;
    field<BYTE*>(record,108)=weapons+63;check(!reborn::nativeBattleStats(record,0,1).valid,"misaligned native weapon vector is rejected");field<BYTE*>(record,108)=weapons+64;
    auto invalid=stats;invalid.wins=2;check(!reborn::validBattleStats(invalid),"impossible qualified win count is rejected");
    reborn::CombatHistory history;reborn::accumulateCombat(history,stats);reborn::accumulateCombat(history,stats);
    check(history.seconds==1202 && history.modes.at(0).kills==14 && history.weapons.at(210041500).hits==46,"combat history adds actual native counters across matches");
    check(!reborn::accumulateTeamCombat(history,stats,77,77,100) && !reborn::accumulateTeamCombat(history,stats,77,0,100) && history.teams.empty(),"same-team and unaffiliated duels cannot inflate team records");
    check(reborn::accumulateTeamCombat(history,stats,77,88,100) && history.teams.at(77).wins==1 && history.teams.at(77).points==100,"different-team result records a real win and awarded experience contribution");
    stats.outcome=2;reborn::accumulateTeamCombat(history,stats,77,88,40);stats.outcome=0;reborn::accumulateTeamCombat(history,stats,77,88,50);
    check(history.teams.at(77).wins==1 && history.teams.at(77).losses==1 && history.teams.at(77).draws==1 && history.teams.at(77).points==190,"draws remain separate from team losses and all valid contributions accumulate");
    stats.mode=6;check(!reborn::accumulateTeamCombat(history,stats,77,88,100),"PvE cannot count as a team duel");stats.mode=0;
    auto path=reborn::rootPath()+L"\\combat-checks-"+std::to_wstring(GetCurrentProcessId())+L".ini";
    check(reborn::atomicText(path,reborn::battleStatsText(stats)+reborn::combatHistoryText(history)),"write isolated combat statistics fixture");
    auto restored=reborn::readCombatHistory(path);auto roundtrip=reborn::readBattleStats(path);
    check(roundtrip.valid && roundtrip.kills==7 && roundtrip.count==1 && restored.seconds==1202 && restored.modes.at(0).games==2 && restored.weapons.at(210041500).shots==100 && restored.teams.at(77).points==190,"match counters and team contributions survive persistent round trip");
    check(roundtrip.weapons[0].kills==7 && restored.weapons.at(210041500).kills==14,"version two preserves actual per-weapon kills across matches");
    check(WritePrivateProfileStringW(L"BattleWeapon0",L"Kills",nullptr,path.c_str()) && !reborn::readBattleStats(path).valid,"version two rejects missing per-weapon kill field");
    check(WritePrivateProfileStringW(L"BattleStats",L"Version",L"1",path.c_str()) && reborn::readBattleStats(path).valid && reborn::readBattleStats(path).weapons[0].kills==0,"legacy version one has unknown zero per-weapon kills without fabricating history");
    check(WritePrivateProfileStringW(L"BattleStats",L"Kills",L"-1",path.c_str())!=FALSE && !reborn::readBattleStats(path).valid,"negative persisted match counters cannot wrap into profile totals");
    DeleteFileW(path.c_str());
    reborn::Profile profile;profile.pvpSession=L"TeamSnapshot";profile.pvpIds[0]=700;profile.pvpIds[1]=701;profile.pvpTeams[0]=77;profile.pvpTeams[1]=88;
    check(reborn::saveProfile(path,profile),"save frozen pre-match team identities");reborn::Profile loaded;
    check(reborn::loadProfile(path,loaded) && loaded.pvpTeams[0]==77 && loaded.pvpTeams[1]==88,"team transfer or departure during match cannot change its attribution");DeleteFileW(path.c_str());
}
