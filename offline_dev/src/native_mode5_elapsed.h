#pragma once
#include <windows.h>
#include <cmath>
#include <cstring>

namespace reborn {
// Call only from the authoritative, synchronous 1070 result callback while
// its battle objects remain owned by the native result producer.
struct NativeMode5ElapsedSnapshot {
    bool available=false;
    float seconds=0.0f;
};
inline NativeMode5ElapsedSnapshot nativeMode5ElapsedSnapshotValues(float getter,float field) {
    NativeMode5ElapsedSnapshot value;
    if(!std::isfinite(getter) || !std::isfinite(field) || getter<0.0f ||
       getter>86400.0f || field<0.0f || field>86400.0f || getter!=field)return value;
    value.available=true;value.seconds=getter;return value;
}
namespace nativeMode5ElapsedDetail {
// Separate POD-only SEH boundary: malformed or inaccessible native memory must
// retain the original raw result instead of unwinding through the result path.
inline bool read(const BYTE* core,const BYTE* system,float* getter,float* field) {
    if(!core || !system || !getter || !field)return false;
#if defined(_MSC_VER) && defined(_M_IX86)
    __try {
        static const BYTE expectedGetter[]={0x8b,0x49,0x34,0x85,0xc9,0x74,0x05,0xe9,0x74,0x9e,0xf9,0xff,0xd9,0xee,0xc3};
        static const BYTE expectedLeaf[]={0xd9,0x81,0xd0,0,0,0,0xc3};
        if(std::memcmp(core+0xc0cc0,expectedGetter,sizeof(expectedGetter)) ||
           std::memcmp(core+0x5ab40,expectedLeaf,sizeof(expectedLeaf)))return false;
        const BYTE* ui=*reinterpret_cast<const BYTE* const*>(system+0xe90);
        if(!ui)return false;
        const BYTE* timer=*reinterpret_cast<const BYTE* const*>(ui+0x34);
        if(!timer)return false;
        *field=*reinterpret_cast<const float*>(timer+0xd0);
        // Reject invalid fields before any native code call.
        if(!std::isfinite(*field) || *field<0.0f || *field>86400.0f)return false;
        *getter=reinterpret_cast<float (__thiscall*)(const void*)>(
            const_cast<BYTE*>(core)+0xc0cc0)(ui);
        // The verified getter is pure. An object swap during its read makes
        // this snapshot unavailable, even if the numerical value coincides.
        return *reinterpret_cast<const BYTE* const*>(system+0xe90)==ui &&
               *reinterpret_cast<const BYTE* const*>(ui+0x34)==timer;
    } __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
#else
    // This retail executable and its getter use the MSVC x86 ABI.
    return false;
#endif
}
}
inline NativeMode5ElapsedSnapshot nativeMode5ElapsedSnapshot(const BYTE* core,const BYTE* system) {
    float getter=0.0f,field=0.0f;
    if(!nativeMode5ElapsedDetail::read(core,system,&getter,&field))return {};
    return nativeMode5ElapsedSnapshotValues(getter,field);
}
// Candidate accounting policy. It never changes a retail result, reward,
// outcome, or a nonzero native record member.
struct NativeMode5SecondsDecision {
    DWORD seconds=0;
    bool usedElapsed=false;
};
inline NativeMode5SecondsDecision nativeMode5SecondsDecision(
        DWORD mode,DWORD rawSeconds,bool elapsedAvailable,float nativeElapsed) {
    NativeMode5SecondsDecision value{rawSeconds,false};
    if(mode!=5 || rawSeconds || !elapsedAvailable || !std::isfinite(nativeElapsed) ||
       nativeElapsed<0.0f || nativeElapsed>86400.0f)return value;
    value.seconds=static_cast<DWORD>(nativeElapsed); // Native seconds, truncate toward zero.
    value.usedElapsed=true;
    return value;
}
}
