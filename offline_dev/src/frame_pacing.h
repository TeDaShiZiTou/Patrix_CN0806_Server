#pragma once
#include <windows.h>
#include <intrin.h>
#include <stdint.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace reborn { namespace pacing {

// Provenance: patrix_md.dll (retail 08061301, SHA-256 a34aab2445cf2be4db0368f377f2a6fb3b8d484578bb65691114d021bc55c05d)
// Verified by dumpbin /DISASM + raw PE byte check on 2026-11-27:
//   - RVA 0x0C36B4: gameInit push 1 (Vsync=true -> SIrrlichtCreationParameters+0x16 -> ell_md.dll 0x1005DBFF)
//   - RVA 0x0A25A0: SetFrameLimitEnabled(bool) writes [system+0x87]
//   - RVA 0x0A2E87: Run() je +0x57 to blocking GetMessageA/40ms WM_TIMER fallback when unfocused
//   - RVA 0x0A2EB2: Run() frame gate checks [system+0x87] and (nowMs - [system+0x7C]) < [system+0x80]
//   - RVA 0x0A2F21: OnTimer() je +0x09 renders unfocused frames on 40ms WM_TIMER (keep modal drag [edi+0xC3] path)
//   - RVA 0x0A3240: SetBackgroundTimer(bool) arms/kills 40ms SetTimer(hWnd, 0, 40, 0x100A23B0)
//   - RVA 0x0A48A9..0x0A48F7 (79 bytes): RenderAndTickFrame integer-ms dt computation; outputs ebx=nowMs, [esp+0x14]=dt
constexpr DWORD kRvaGameInitVsyncPush      = 0x0C36B4u;
constexpr DWORD kRvaSetFrameLimitEnabled   = 0x0A25A0u;
constexpr DWORD kRvaRunUnfocusedBranch     = 0x0A2E7Eu;
constexpr DWORD kRvaRunFrameGate           = 0x0A2EB2u;
constexpr DWORD kRvaOnTimerUnfocusedBranch = 0x0A2F1Fu;
constexpr DWORD kRvaSetBackgroundTimer     = 0x0A3240u;
constexpr DWORD kRvaRenderDtBlock          = 0x0A48A9u;
constexpr size_t kRenderDtBlockSize        = 79u;
constexpr DWORD kSystemFrameLimitFlagOff   = 0x87u;
constexpr int kBackgroundMaxFps            = 60;

constexpr float kMinDeltaSeconds           = 0.0001f;
constexpr float kMaxDeltaSeconds           = 0.2f; // Matches retail clamp at patrix_md.dll RVA 0x135618.

struct Config {
    int maxFps = 0;         // 0 = auto monitor refresh [60..240], >0 = explicit cap [30..360], <0 = uncapped
    bool vsync = false;     // false = D3DPRESENT_INTERVAL_IMMEDIATE (windowed DWM low latency), true = INTERVAL_ONE
    bool highResDelta = true;
};

inline int detectMonitorRefreshHz() {
    DEVMODEW mode = {};
    mode.dmSize = sizeof(mode);
    if (EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &mode) && mode.dmDisplayFrequency >= 30 && mode.dmDisplayFrequency <= 1000) {
        return (int)mode.dmDisplayFrequency;
    }
    return 0;
}

inline int resolveTargetFps(int configuredMaxFps, int detectedRefreshHz) {
    if (configuredMaxFps < 0) return 0; // uncapped
    if (configuredMaxFps > 0) {
        if (configuredMaxFps < 30) return 30;
        if (configuredMaxFps > 360) return 360;
        return configuredMaxFps;
    }
    if (detectedRefreshHz >= 60) {
        if (detectedRefreshHz > 240) return 240;
        return detectedRefreshHz;
    }
    return 144;
}

inline float clampDeltaSeconds(double seconds) {
    if (!std::isfinite(seconds) || seconds < (double)kMinDeltaSeconds) return kMinDeltaSeconds;
    if (seconds > (double)kMaxDeltaSeconds) return kMaxDeltaSeconds;
    return (float)seconds;
}

inline float computeDeltaSeconds(LONGLONG nowCounter, LONGLONG& lastCounter, bool& initialized,
                                 LONGLONG frequency, float fallbackDt) {
    if (frequency <= 0) return clampDeltaSeconds(fallbackDt);
    if (!initialized) {
        lastCounter = nowCounter;
        initialized = true;
        return clampDeltaSeconds(fallbackDt);
    }
    LONGLONG delta = nowCounter - lastCounter;
    lastCounter = nowCounter;
    if (delta <= 0) return kMinDeltaSeconds;
    return clampDeltaSeconds((double)delta / (double)frequency);
}

struct ScheduleState {
    bool active = false;
    double deadlineTicks = 0.0;

    void reset() {
        active = false;
        deadlineTicks = 0.0;
    }

    // Advances to the next frame deadline without cumulative rounding drift.
    // Snaps forward if the process stalled by more than 2 frame periods.
    LONGLONG advanceDeadline(LONGLONG nowTicks, LONGLONG frequency, int targetFps) {
        if (frequency <= 0 || targetFps <= 0) {
            reset();
            return nowTicks;
        }
        const double period = (double)frequency / (double)targetFps;
        const double now = (double)nowTicks;
        if (!active || now > deadlineTicks + period * 2.0 || deadlineTicks > now + period * 4.0) {
            deadlineTicks = now + period;
            active = true;
        } else {
            deadlineTicks += period;
        }
        return (LONGLONG)llround(deadlineTicks);
    }
};

class TimerPeriodGuard {
    using TimePeriodFn = UINT (WINAPI*)(UINT);
    using SetProcInfoFn = BOOL (WINAPI*)(HANDLE, PROCESS_INFORMATION_CLASS, LPVOID, DWORD);
    HMODULE winmm = nullptr;
    TimePeriodFn endPeriod = nullptr;
    UINT period = 0;

    static void disableTimerResolutionThrottling() {
        HMODULE k32 = GetModuleHandleW(L"kernel32.dll");
        if (!k32) return;
        auto setProcInfo = (SetProcInfoFn)GetProcAddress(k32, "SetProcessInformation");
        if (!setProcInfo) return;
        struct PowerThrottlingStateLocal {
            ULONG Version;
            ULONG ControlMask;
            ULONG StateMask;
        };
        // PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION = 0x4 (Windows 11 22H2+):
        // setting ControlMask=0x4, StateMask=0 asks the OS to keep respecting timeBeginPeriod(1)
        // even when the window loses foreground focus or runs borderless/offscreen.
        PowerThrottlingStateLocal state = { 1u, 0x4u, 0u };
        setProcInfo(GetCurrentProcess(), ProcessPowerThrottling, &state, sizeof(state));
    }
public:
    explicit TimerPeriodGuard(UINT requestedMs = 1) {
        if (!requestedMs) return;
        disableTimerResolutionThrottling();
        winmm = LoadLibraryW(L"winmm.dll");
        if (!winmm) return;
        auto beginPeriod = (TimePeriodFn)GetProcAddress(winmm, "timeBeginPeriod");
        endPeriod = (TimePeriodFn)GetProcAddress(winmm, "timeEndPeriod");
        if (beginPeriod && endPeriod && beginPeriod(requestedMs) == 0) {
            period = requestedMs;
        } else {
            FreeLibrary(winmm);
            winmm = nullptr;
            endPeriod = nullptr;
        }
    }
    ~TimerPeriodGuard() {
        if (period && endPeriod) endPeriod(period);
        if (winmm) FreeLibrary(winmm);
    }
    TimerPeriodGuard(const TimerPeriodGuard&) = delete;
    TimerPeriodGuard& operator=(const TimerPeriodGuard&) = delete;
    bool active() const { return period != 0; }
};

class HybridPacer {
    LONGLONG frequency = 0;
    int targetFps = 0;
    LONGLONG frameStart = 0;
    ScheduleState schedule;
public:
    void configure(int resolvedTargetFps) {
        LARGE_INTEGER freq = {};
        QueryPerformanceFrequency(&freq);
        frequency = freq.QuadPart;
        targetFps = resolvedTargetFps;
        frameStart = 0;
        schedule.reset();
    }
    int fps() const { return targetFps; }
    LONGLONG qpcFrequency() const { return frequency; }
    void reset() { frameStart = 0; schedule.reset(); }

    void beginFrame() {
        LARGE_INTEGER now = {};
        QueryPerformanceCounter(&now);
        frameStart = now.QuadPart;
    }

    void waitNextFrame(bool minimized, bool unfocused = false) {
        if (minimized) {
            schedule.reset();
            frameStart = 0;
            Sleep(33);
            return;
        }
        int effectiveFps = targetFps;
        if (unfocused) {
            effectiveFps = (effectiveFps <= 0 || effectiveFps > kBackgroundMaxFps) ? kBackgroundMaxFps : effectiveFps;
        }
        if (effectiveFps <= 0 || frequency <= 0) return;

        LARGE_INTEGER now = {};
        QueryPerformanceCounter(&now);
        const LONGLONG anchor = frameStart ? frameStart : now.QuadPart;
        const LONGLONG deadline = schedule.advanceDeadline(anchor, frequency, effectiveFps);
        for (;;) {
            QueryPerformanceCounter(&now);
            const LONGLONG remaining = deadline - now.QuadPart;
            if (remaining <= 0) break;
            const double remainingMs = ((double)remaining * 1000.0) / (double)frequency;
            if (remainingMs > 2.2) {
                Sleep(1);
            } else if (remainingMs > 0.25) {
                SwitchToThread();
            } else {
                _mm_pause();
            }
        }
    }
};

class GameInitVsyncPatch {
    BYTE* site = nullptr;
    bool patched = false;
public:
    GameInitVsyncPatch(BYTE* core, bool enableVsync, FILE* log) {
        if (!core || enableVsync) return;
        const BYTE expected[] = {0x6A, 0x01, 0x6A, 0x00, 0x6A, 0x00, 0x51, 0x6A};
        BYTE* target = core + kRvaGameInitVsyncPush;
        if (memcmp(target, expected, sizeof(expected)) != 0) {
            if (log) { fprintf(log, "Frame pacing: gameInit VSync signature mismatch; retaining retail VSync\n"); fflush(log); }
            return;
        }
        DWORD old = 0;
        if (!VirtualProtect(target + 1, 1, PAGE_EXECUTE_READWRITE, &old)) return;
        target[1] = 0x00;
        VirtualProtect(target + 1, 1, old, &old);
        FlushInstructionCache(GetCurrentProcess(), target, 2);
        site = target;
        patched = true;
    }
    ~GameInitVsyncPatch() {
        if (!patched || !site) return;
        DWORD old = 0;
        if (VirtualProtect(site + 1, 1, PAGE_EXECUTE_READWRITE, &old)) {
            site[1] = 0x01;
            VirtualProtect(site + 1, 1, old, &old);
            FlushInstructionCache(GetCurrentProcess(), site, 2);
        }
    }
    bool applied() const { return patched; }
};

class HighResDeltaPatch {
    inline static HighResDeltaPatch* active = nullptr;
    BYTE* site = nullptr;
    BYTE original[kRenderDtBlockSize] = {};
    LARGE_INTEGER frequency = {};
    LONGLONG lastCounter = 0;
    bool initialized = false;
    float fallbackDt = 1.0f / 144.0f;
    ULONGLONG lastDeltaUs = 0;
    ULONGLONG sampleCount = 0;
    LONGLONG lastSampleQpc = 0;

    static float __cdecl computeHookedDelta() {
        if (!active) return 1.0f / 60.0f;
        LARGE_INTEGER now = {};
        QueryPerformanceCounter(&now);
        active->lastSampleQpc = now.QuadPart;
        const float dt = computeDeltaSeconds(now.QuadPart, active->lastCounter, active->initialized,
                                             active->frequency.QuadPart, active->fallbackDt);
        active->lastDeltaUs = (ULONGLONG)llround((double)dt * 1000000.0);
        ++active->sampleCount;
        return dt;
    }

public:
    static bool disableCoarseLimiter(BYTE* core, BYTE* system, FILE* log) {
        if (!core || !system) return false;
        const BYTE setLimitExpected[] = {0x8A, 0x44, 0x24, 0x04, 0x88, 0x81, 0x87, 0x00, 0x00, 0x00, 0xC2, 0x04, 0x00};
        const BYTE runGateExpected[]  = {0x38, 0x87, 0x87, 0x00, 0x00, 0x00, 0x74, 0x0D};
        if (memcmp(core + kRvaSetFrameLimitEnabled, setLimitExpected, sizeof(setLimitExpected)) != 0 ||
            memcmp(core + kRvaRunFrameGate, runGateExpected, sizeof(runGateExpected)) != 0) {
            if (log) { fprintf(log, "Frame pacing: coarse limiter signature mismatch\n"); fflush(log); }
            return false;
        }
        auto setLimit = (void (__thiscall*)(void*, bool))(core + kRvaSetFrameLimitEnabled);
        setLimit(system, false);
        return system[kSystemFrameLimitFlagOff] == 0;
    }

    bool install(BYTE* core, int targetFps, FILE* log) {
        if (active || !core) return false;
        BYTE expected[kRenderDtBlockSize] = {
            0xD9, 0xEE, 0x8B, 0x47, 0x7C, 0x8B, 0x9C, 0x24, 0x24, 0x01, 0x00, 0x00,
            0xD9, 0x5C, 0x24, 0x14, 0x3B, 0xD8, 0x76, 0x20, 0x8B, 0xCB, 0x2B, 0xC8,
            0x85, 0xC9, 0x89, 0x4C, 0x24, 0x14, 0xDB, 0x44, 0x24, 0x14, 0x7D, 0x06,
            0xD8, 0x05, 0x78, 0x40, 0x13, 0x10, 0xDC, 0x35, 0x98, 0x50, 0x13, 0x10,
            0xD9, 0x5C, 0x24, 0x14, 0xD9, 0x44, 0x24, 0x14, 0xDC, 0x1D, 0x40, 0x58,
            0x13, 0x10, 0xDF, 0xE0, 0xF6, 0xC4, 0x41, 0x75, 0x0A, 0xD9, 0x05, 0x18,
            0x56, 0x13, 0x10, 0xD9, 0x5C, 0x24, 0x14
        };
        // Apply base relocations for the four absolute .rdata operands when patrix_md.dll rebases.
        const DWORD rdata0 = (DWORD)(core + 0x134078u);
        const DWORD rdata1 = (DWORD)(core + 0x135098u);
        const DWORD rdata2 = (DWORD)(core + 0x135840u);
        const DWORD rdata3 = (DWORD)(core + 0x135618u);
        memcpy(expected + 38, &rdata0, sizeof(rdata0));
        memcpy(expected + 44, &rdata1, sizeof(rdata1));
        memcpy(expected + 58, &rdata2, sizeof(rdata2));
        memcpy(expected + 71, &rdata3, sizeof(rdata3));
        BYTE* target = core + kRvaRenderDtBlock;
        if (memcmp(target, expected, sizeof(expected)) != 0 || target[kRenderDtBlockSize] != 0xE8) {
            if (log) { fprintf(log, "Frame pacing: RenderAndTickFrame dt block signature mismatch\n"); fflush(log); }
            return false;
        }
        QueryPerformanceFrequency(&frequency);
        if (frequency.QuadPart <= 0) return false;
        fallbackDt = targetFps > 0 ? clampDeltaSeconds(1.0 / (double)targetFps) : (1.0f / 144.0f);
        lastCounter = 0;
        initialized = false;
        lastDeltaUs = 0;
        sampleCount = 0;

        memcpy(original, target, kRenderDtBlockSize);
        BYTE patch[kRenderDtBlockSize];
        memset(patch, 0x90, sizeof(patch));
        // mov ebx, dword ptr [esp+124h]  (preserves nowMs expected by RenderAndTickFrame)
        const BYTE loadNowMs[] = {0x8B, 0x9C, 0x24, 0x24, 0x01, 0x00, 0x00};
        memcpy(patch, loadNowMs, sizeof(loadNowMs));
        // call computeHookedDelta        (__cdecl float returned in ST(0))
        patch[7] = 0xE8;
        const DWORD rel = (DWORD)((BYTE*)&computeHookedDelta - (target + 12));
        memcpy(patch + 8, &rel, sizeof(rel));
        // fstp dword ptr [esp+14h]       (stores float dt and pops ST(0))
        const BYTE storeDt[] = {0xD9, 0x5C, 0x24, 0x14};
        memcpy(patch + 12, storeDt, sizeof(storeDt));
        // jmp +0x3D -> lands directly at RVA 0xA48F8 (call 100A08A0)
        patch[16] = 0xEB;
        patch[17] = (BYTE)(kRenderDtBlockSize - 18);

        DWORD old = 0;
        if (!VirtualProtect(target, kRenderDtBlockSize, PAGE_EXECUTE_READWRITE, &old)) return false;
        active = this;
        memcpy(target, patch, kRenderDtBlockSize);
        VirtualProtect(target, kRenderDtBlockSize, old, &old);
        FlushInstructionCache(GetCurrentProcess(), target, kRenderDtBlockSize);
        site = target;
        return true;
    }

    void restore() {
        if (active != this || !site) return;
        DWORD old = 0;
        if (VirtualProtect(site, kRenderDtBlockSize, PAGE_EXECUTE_READWRITE, &old)) {
            memcpy(site, original, kRenderDtBlockSize);
            VirtualProtect(site, kRenderDtBlockSize, old, &old);
            FlushInstructionCache(GetCurrentProcess(), site, kRenderDtBlockSize);
        }
        site = nullptr;
        active = nullptr;
        initialized = false;
    }

    ~HighResDeltaPatch() { restore(); }
    bool installed() const { return active == this && site != nullptr; }
    ULONGLONG lastUs() const { return lastDeltaUs; }
    ULONGLONG samples() const { return sampleCount; }
    LONGLONG lastQpc() const { return lastSampleQpc; }
};

class NonBlockingRunPatch {
    BYTE* runJeSite = nullptr;
    BYTE* timerJeSite = nullptr;
    bool active = false;

    static bool patchTwoBytes(BYTE* dst, BYTE b0, BYTE b1) {
        DWORD old = 0;
        if (!VirtualProtect(dst, 2, PAGE_EXECUTE_READWRITE, &old)) return false;
        dst[0] = b0;
        dst[1] = b1;
        VirtualProtect(dst, 2, old, &old);
        FlushInstructionCache(GetCurrentProcess(), dst, 2);
        return true;
    }

public:
    bool install(BYTE* core, BYTE* system, FILE* log) {
        if (active || !core || !system) return false;
        // Run() @ 0xA2E7E: 85 C0 8B 07 8B 50 68 8B CF 74 57 (je +0x57 -> GetMessageA 40ms timer fallback)
        const BYTE runExpected[] = {0x85, 0xC0, 0x8B, 0x07, 0x8B, 0x50, 0x68, 0x8B, 0xCF, 0x74, 0x57};
        // OnTimer() @ 0xA2F1F: 85 C0 74 09 80 BF C3 00 00 00 00 74 6D (je +0x09 -> unfocused WM_TIMER render)
        const BYTE timerExpected[] = {0x85, 0xC0, 0x74, 0x09, 0x80, 0xBF, 0xC3, 0x00, 0x00, 0x00, 0x00, 0x74, 0x6D};
        // SetBackgroundTimer(bool) @ 0xA3240 prologue check
        const BYTE setTimerExpected[] = {0x80, 0x7C, 0x24, 0x04, 0x00, 0x56, 0x8B, 0xF1};

        BYTE* runCheck = core + kRvaRunUnfocusedBranch;
        BYTE* timerCheck = core + kRvaOnTimerUnfocusedBranch;
        BYTE* setTimerFn = core + kRvaSetBackgroundTimer;
        if (memcmp(runCheck, runExpected, sizeof(runExpected)) != 0 ||
            memcmp(timerCheck, timerExpected, sizeof(timerExpected)) != 0 ||
            memcmp(setTimerFn, setTimerExpected, sizeof(setTimerExpected)) != 0) {
            if (log) { fprintf(log, "Frame pacing: non-blocking Run/OnTimer signature mismatch\n"); fflush(log); }
            return false;
        }
        BYTE* rJe = runCheck + 9;
        BYTE* tJe = timerCheck + 2;
        if (!patchTwoBytes(tJe, 0x90, 0x90)) return false;
        if (!patchTwoBytes(rJe, 0x90, 0x90)) {
            patchTwoBytes(tJe, 0x74, 0x09);
            return false;
        }
        // Kill the startup 40ms background timer; modal drag/resize still uses [edi+0xC3].
        auto setBgTimer = (void (__thiscall*)(void*, bool))setTimerFn;
        setBgTimer(system, false);
        runJeSite = rJe;
        timerJeSite = tJe;
        active = true;
        return true;
    }

    void restore() {
        if (!active) return;
        if (runJeSite) patchTwoBytes(runJeSite, 0x74, 0x57);
        if (timerJeSite) patchTwoBytes(timerJeSite, 0x74, 0x09);
        runJeSite = nullptr;
        timerJeSite = nullptr;
        active = false;
    }

    ~NonBlockingRunPatch() { restore(); }
    bool installed() const { return active; }
};


// Provenance: ell_md.dll (retail 08061301)
// Verified by IDA 9.4 disassembly + raw PE byte inspection on 2026-11-29:
//   - RVA 0x0AFCC0 (CEllipsoidCollider::move): splits integer dtMs (ebp) into 16ms substeps:
//       edi = ebp >> 4; ebp &= 0xF;
//       if (ebp >= 8) ++edi; else ebp += 16;   // BUG when dtMs < 8 (>125 FPS): edi == 0 yet ebp += 16!
//     The final substep scales frame displacement by (float)ebp / (float)dtMs, multiplying local
//     player movement speed by (dtMs + 16) / dtMs (3.67x at 165 FPS, 5.00x at 240 FPS)!
//   - Exact 21-byte in-place fix at RVA 0x0AFCF4:
//       if (edi == 0 || ebp >= 8) ++edi; else ebp += 16;
//     Preserves 1.000x displacement scaling for all dtMs >= 1 and bit-identical retail behavior for dtMs >= 16.
constexpr DWORD kRvaEllipsoidSubstepSplit  = 0x0AFCF4u;
constexpr size_t kEllipsoidSubstepSize     = 21u;

inline void computeEllipsoidSubsteps(unsigned int dtMs, unsigned int& outLoopSteps, unsigned int& outFinalStepMs) {
    if (dtMs == 0) {
        outLoopSteps = 0;
        outFinalStepMs = 0;
        return;
    }
    unsigned int q = dtMs >> 4;
    unsigned int r = dtMs & 0xFu;
    if (q == 0 || r >= 8u) {
        ++q;
    } else {
        r += 16u;
    }
    outLoopSteps = (q > 1u) ? (q - 1u) : 0u;
    outFinalStepMs = r;
}

class EllipsoidHighRefreshPatch {
    BYTE* site = nullptr;
    BYTE original[kEllipsoidSubstepSize] = {};
    bool active = false;

public:
    static constexpr BYTE kExpected[kEllipsoidSubstepSize] = {
        0x8B, 0xFD, 0x83, 0xE5, 0x0F, 0xC1, 0xEF, 0x04,
        0x83, 0xFD, 0x08, 0x73, 0x05, 0x83, 0xC5, 0x10,
        0xEB, 0x03, 0x83, 0xC7, 0x01
    };
    static constexpr BYTE kPatched[kEllipsoidSubstepSize] = {
        0x8B, 0xFD, 0x83, 0xE5, 0x0F, 0xC1, 0xEF, 0x04,
        0x74, 0x0A, 0x83, 0xFD, 0x08, 0x73, 0x05, 0x83,
        0xC5, 0x10, 0xEB, 0x01, 0x47
    };

    bool install(HMODULE ellModule, FILE* log) {
        if (active || !ellModule) return false;
        BYTE* target = (BYTE*)ellModule + kRvaEllipsoidSubstepSplit;
        if (memcmp(target, kExpected, kEllipsoidSubstepSize) != 0) {
            if (log) { fprintf(log, "Frame pacing: ell_md.dll substep signature mismatch\n"); fflush(log); }
            return false;
        }
        memcpy(original, target, kEllipsoidSubstepSize);
        DWORD old = 0;
        if (!VirtualProtect(target, kEllipsoidSubstepSize, PAGE_EXECUTE_READWRITE, &old)) return false;
        memcpy(target, kPatched, kEllipsoidSubstepSize);
        VirtualProtect(target, kEllipsoidSubstepSize, old, &old);
        FlushInstructionCache(GetCurrentProcess(), target, kEllipsoidSubstepSize);
        site = target;
        active = true;
        return true;
    }

    void restore() {
        if (!active || !site) return;
        DWORD old = 0;
        if (VirtualProtect(site, kEllipsoidSubstepSize, PAGE_EXECUTE_READWRITE, &old)) {
            memcpy(site, original, kEllipsoidSubstepSize);
            VirtualProtect(site, kEllipsoidSubstepSize, old, &old);
            FlushInstructionCache(GetCurrentProcess(), site, kEllipsoidSubstepSize);
        }
        site = nullptr;
        active = false;
    }

    ~EllipsoidHighRefreshPatch() { restore(); }
    bool installed() const { return active; }
};

} }
