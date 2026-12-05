#include "native_battle_stats.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

static unsigned checks=0;
static void check(bool value,const char* label) {
    ++checks;
    if(!value){std::fprintf(stderr,"FAIL %s\n",label);std::exit(1);}
}

int main() {
    static_assert(reborn::nativeBattleResultRecordSize==116,"1070 record size");
    static_assert(reborn::nativeBattleRoleIdOffset==4,"1070 role ID offset");
    static_assert(reborn::nativeBattleSecondsOffset==64,"1070 seconds offset");
    BYTE records[3*reborn::nativeBattleResultRecordSize]={};
    for(size_t index=0;index<3;++index) {
        BYTE* record=records+index*reborn::nativeBattleResultRecordSize;
        DWORD roleId=0x1000u+(DWORD)index,seconds=index==1?0u:600u+(DWORD)index;
        std::memcpy(record+reborn::nativeBattleRoleIdOffset,&roleId,sizeof(roleId));
        std::memcpy(record+reborn::nativeBattleSecondsOffset,&seconds,sizeof(seconds));
        auto probe=reborn::nativeBattleRecordProbe(record,index);
        check(probe.index==index && probe.offset==index*116,"record index and byte boundary");
        check(probe.roleId==roleId,"role ID field only");
        check(probe.seconds==seconds,"raw seconds DWORD preserved");
        check(reborn::nativeBattleSecondsRaw(record)==seconds,"offset-64 access agrees with probe");
    }
    const BYTE* second=records+116;
    check(second[64]==0 && second[65]==0 && second[66]==0 && second[67]==0,"zero raw DWORD remains zero bytes");
    std::printf("%u native 1070 stats probe checks passed\n",checks);
}
