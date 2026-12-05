#pragma once
#include <windows.h>
#include <string>

namespace reborn {
struct PveRewards { DWORD experience,gold; };
inline unsigned long long rewardMix(unsigned long long value) {
    value=(value^(value>>30))*0xbf58476d1ce4e5b9ULL;
    value=(value^(value>>27))*0x94d049bb133111ebULL;
    return value^(value>>31);
}
inline DWORD varyReward(DWORD base,unsigned long long sample) {
    DWORD spread=base/10;
    DWORD low=base-spread,high=(DWORD)min(10000000ULL,(unsigned long long)base+spread);
    return low+(DWORD)(sample%(high-low+1));
}
inline PveRewards pveRewards(const std::wstring& session,DWORD experience,DWORD gold) {
    // Session-keyed samples keep retries identical and both currencies independent.
    unsigned long long seed=14695981039346656037ULL;
    for(wchar_t value:session){seed^=(unsigned short)value;seed*=1099511628211ULL;}
    PveRewards result={varyReward(experience,rewardMix(seed^0x455850ULL)),varyReward(gold,rewardMix(seed^0x474f4c44ULL))};
    if(result.experience==result.gold && gold/10) {
        DWORD high=(DWORD)min(10000000ULL,(unsigned long long)gold+gold/10);
        result.gold=result.gold<high?result.gold+1:result.gold-1;
    }
    return result;
}
}
