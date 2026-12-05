#pragma once
#include "battle_stats.h"
#include <cstddef>
#include <cstring>
namespace reborn {
inline constexpr size_t nativeBattleResultRecordSize=116;
inline constexpr int nativeBattleRoleIdOffset=4;
inline constexpr int nativeBattleSecondsOffset=64;
inline DWORD statWord(const BYTE* data,int offset){DWORD value;memcpy(&value,data+offset,4);return value;}
inline DWORD nativeBattleSecondsRaw(const BYTE* record){return statWord(record,nativeBattleSecondsOffset);}
struct NativeBattleRecordProbe {size_t index=0,offset=0;DWORD roleId=0,seconds=0;};
inline NativeBattleRecordProbe nativeBattleRecordProbe(const BYTE* record,size_t index) {
    NativeBattleRecordProbe value;value.index=index;value.offset=index*nativeBattleResultRecordSize;
    value.roleId=statWord(record,nativeBattleRoleIdOffset);value.seconds=nativeBattleSecondsRaw(record);return value;
}
inline BattleStats nativeBattleStats(const BYTE* record,DWORD expectedMode,DWORD outcome) {
    BattleStats s;s.valid=1;s.seconds=nativeBattleSecondsRaw(record);s.mode=statWord(record,72);
    s.wins=statWord(record,80);s.games=statWord(record,84);s.kills=statWord(record,88);s.deaths=statWord(record,92);s.outcome=outcome;
    uintptr_t first=statWord(record,104),end=statWord(record,108);
    if(s.mode!=expectedMode || end<first || (end-first)%32 || end-first>16*32 || (!first && end))return {};
    for(uintptr_t row=first;row<end;row+=32){auto* data=(const BYTE*)row;WeaponStats w;
        w.item=statWord(data,4);w.shots=statWord(data,8);w.hits=statWord(data,12);w.finishers=statWord(data,28);w.kills=statWord(data,20);
        if(!w.shots && !w.hits && !w.finishers && !w.kills)continue;
        s.weapons[s.count++]=w;
    }
    return validBattleStats(s)?s:BattleStats{};
}
}
