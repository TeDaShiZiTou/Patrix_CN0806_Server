#pragma once
// Opt-in read-only instrumentation. No runtime hook, input, clock adjustment,
// result mutation, or production fallback is installed by this header.
#ifdef REBORN_LOCAL_PVP_QA
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <limits>

namespace reborn {
template<class T> inline T nativeTimerProbeRead(const BYTE* source,size_t offset) {
    T value{};if(source)std::memcpy(&value,source+offset,sizeof(value));return value;
}
struct NativeMode5ElapsedProbe {
    bool getterVerified=false,timerPresent=false;
    const BYTE* ui=nullptr;const BYTE* timer=nullptr;
    const BYTE* client=nullptr;const BYTE* authority=nullptr;
    float getter=std::numeric_limits<float>::quiet_NaN();
    float field=std::numeric_limits<float>::quiet_NaN();
    BYTE paused=0;DWORD nativeHost=0,authoritySeat=0,state=0;
    DWORD clientMode=0,authorityMode=0,clientRound=0,authorityRound=0;
    float clientLimit=0,clientElapsed=0,authorityLimit=0,authorityElapsed=0;
};
inline NativeMode5ElapsedProbe nativeMode5ElapsedProbe(const BYTE* core,const BYTE* system) {
    NativeMode5ElapsedProbe value;if(!core || !system)return value;
    // Exact retail SHA is checked by the separate static verifier. Fail closed
    // here if either pure getter has a different live instruction sequence.
    static const BYTE getter[]={0x8b,0x49,0x34,0x85,0xc9,0x74,0x05,0xe9,0x74,0x9e,0xf9,0xff,0xd9,0xee,0xc3};
    static const BYTE leaf[]={0xd9,0x81,0xd0,0,0,0,0xc3};
    value.getterVerified=!std::memcmp(core+0xc0cc0,getter,sizeof(getter)) &&
                         !std::memcmp(core+0x5ab40,leaf,sizeof(leaf));
    value.ui=nativeTimerProbeRead<const BYTE*>(system,0xe90);
    value.timer=nativeTimerProbeRead<const BYTE*>(value.ui,0x34);
    value.timerPresent=value.timer!=nullptr;
    value.client=nativeTimerProbeRead<const BYTE*>(system,0xe80);
    const BYTE* logic=nativeTimerProbeRead<const BYTE*>(system,0xc4c);
    value.authority=nativeTimerProbeRead<const BYTE*>(logic,4);
    value.nativeHost=nativeTimerProbeRead<BYTE>(system,0xc3c);
    value.authoritySeat=nativeTimerProbeRead<DWORD>(system,0xc34);
    value.state=nativeTimerProbeRead<DWORD>(system,780);
    if(value.timerPresent){
        value.field=nativeTimerProbeRead<float>(value.timer,0xd0);
        value.paused=nativeTimerProbeRead<BYTE>(value.timer,0xd4);
        if(value.getterVerified)
            value.getter=((float (__thiscall*)(const void*))(core+0xc0cc0))(value.ui);
    }
    value.clientMode=nativeTimerProbeRead<DWORD>(value.client,360);
    value.authorityMode=nativeTimerProbeRead<DWORD>(value.authority,360);
    value.clientRound=nativeTimerProbeRead<DWORD>(value.client,392);
    value.authorityRound=nativeTimerProbeRead<DWORD>(value.authority,392);
    value.clientLimit=nativeTimerProbeRead<float>(value.client,400);
    value.clientElapsed=nativeTimerProbeRead<float>(value.client,404);
    value.authorityLimit=nativeTimerProbeRead<float>(value.authority,400);
    value.authorityElapsed=nativeTimerProbeRead<float>(value.authority,404);
    return value;
}
inline void logNativeMode5ElapsedProbe(FILE* log,const char* phase,const BYTE* core,
        const BYTE* system,int seat,DWORD mode,bool authority,bool ended,bool saved) {
    char enabled[8]={};
    if(!log || mode!=5 || !GetEnvironmentVariableA("REBORN_QA_CAPTURE_NATIVE_TIMER",enabled,sizeof(enabled)) || enabled[0]!='1')return;
    const auto v=nativeMode5ElapsedProbe(core,system);
    std::fprintf(log,"QA native timer phase=%s seat=%d mode=%lu authority=%u native_host=%lu authority_seat=%lu state=%lu getter_ok=%u timer_present=%u ui=%p timer=%p client=%p authority_manager=%p elapsed_getter=%.9g elapsed_field=%.9g paused=%u client_mode=%lu authority_mode=%lu client_round=%lu authority_round=%lu client_limit=%.9g client_elapsed=%.9g authority_limit=%.9g authority_elapsed=%.9g ended=%u saved=%u\n",
        phase,seat,mode,authority?1u:0u,v.nativeHost,v.authoritySeat,v.state,
        v.getterVerified?1u:0u,v.timerPresent?1u:0u,(const void*)v.ui,(const void*)v.timer,
        (const void*)v.client,(const void*)v.authority,v.getter,v.field,(unsigned)v.paused,
        v.clientMode,v.authorityMode,v.clientRound,v.authorityRound,
        v.clientLimit,v.clientElapsed,v.authorityLimit,v.authorityElapsed,ended?1u:0u,saved?1u:0u);
    std::fflush(log);
}
}
#endif
