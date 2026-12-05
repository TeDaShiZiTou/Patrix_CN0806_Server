#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdio>
#include <cmath>
#include <vector>
#include <algorithm>
#include "frame_pacing.h"
#include "pvp_bots.h"

static int passed = 0, failed = 0;
static void check(bool condition, const char* label) {
    if (condition) {
        ++passed;
    } else {
        ++failed;
        fprintf(stderr, "FAIL: %s\n", label);
    }
}

int main() {
    using namespace reborn::pacing;

    // 1. Target FPS resolution matrix
    check(resolveTargetFps(0, 165) == 165, "auto refresh picks 165 Hz");
    check(resolveTargetFps(0, 144) == 144, "auto refresh picks 144 Hz");
    check(resolveTargetFps(0, 60) == 60, "auto refresh picks 60 Hz");
    check(resolveTargetFps(0, 360) == 240, "auto refresh caps at 240 Hz");
    check(resolveTargetFps(0, 0) == 144, "auto refresh falls back to 144 when unknown");
    check(resolveTargetFps(0, 59) == 144, "auto refresh falls back to 144 when <60");
    check(resolveTargetFps(120, 60) == 120, "explicit MaxFPS overrides monitor refresh");
    check(resolveTargetFps(10, 165) == 30, "explicit MaxFPS clamps low bound to 30");
    check(resolveTargetFps(500, 165) == 360, "explicit MaxFPS clamps high bound to 360");
    check(resolveTargetFps(-1, 165) == 0, "negative MaxFPS requests uncapped");

    // 2. High-resolution QPC delta clamping & monotonicity
    LONGLONG last = 0;
    bool init = false;
    const LONGLONG freq = 10000000LL; // 10 MHz
    float dt0 = computeDeltaSeconds(1000000LL, last, init, freq, 1.0f / 165.0f);
    check(init && last == 1000000LL, "first call initializes counter");
    check(fabsf(dt0 - (1.0f / 165.0f)) < 1e-5f, "first call uses fallbackDt");

    // 165 Hz frame (~60606 ticks)
    float dt1 = computeDeltaSeconds(1060606LL, last, init, freq, 1.0f / 165.0f);
    check(fabsf(dt1 - 0.0060606f) < 1e-5f, "sub-ms 165 Hz dt preserved accurately");

    // Sub-millisecond frame (500 us = 5000 ticks) -> never rounds to 0!
    float dt2 = computeDeltaSeconds(1065606LL, last, init, freq, 1.0f / 165.0f);
    check(fabsf(dt2 - 0.0005f) < 1e-5f, "sub-1ms frame produces nonzero accurate dt");

    // Zero or backward counter -> clamped to kMinDeltaSeconds
    float dtZero = computeDeltaSeconds(1065606LL, last, init, freq, 1.0f / 165.0f);
    check(dtZero == kMinDeltaSeconds, "zero delta clamped to kMinDeltaSeconds");
    float dtBack = computeDeltaSeconds(1060000LL, last, init, freq, 1.0f / 165.0f);
    check(dtBack == kMinDeltaSeconds, "negative delta clamped to kMinDeltaSeconds");

    // Stall > 200 ms -> clamped to retail 0.2s max
    float dtSpike = computeDeltaSeconds(1060000LL + freq * 2, last, init, freq, 1.0f / 165.0f);
    check(fabsf(dtSpike - 0.2f) < 1e-6f, "2s stall clamped to 0.2s");

    // NaN/Inf safety: all non-finite inputs safely clamp to kMinDeltaSeconds (never leap 200ms)
    check(clampDeltaSeconds(NAN) == kMinDeltaSeconds, "NaN clamped to min");
    check(clampDeltaSeconds(INFINITY) == kMinDeltaSeconds, "+Inf clamped to safe min");
    check(clampDeltaSeconds(-INFINITY) == kMinDeltaSeconds, "-Inf clamped to min");
    {
        TimerPeriodGuard noopGuard(0);
        check(!noopGuard.active(), "TimerPeriodGuard(0) does not activate");
    }

    // 3. ScheduleState drift-free pacing at 165 Hz
    ScheduleState sched;
    LONGLONG now = 100000000LL;
    LONGLONG d1 = sched.advanceDeadline(now, freq, 165);
    check(llabs(d1 - (now + 60606LL)) <= 1, "first 165 Hz deadline is +60606 ticks");
    LONGLONG lastD = d1;
    for (int i = 0; i < 164; ++i) {
        lastD = sched.advanceDeadline(lastD, freq, 165);
    }
    // 165 frames at 165 Hz must equal 1.000000 second (10,000,000 ticks) with <= 1 tick drift!
    check(llabs((lastD - now) - freq) <= 1, "165 frames accumulate to exactly 1.0s with <= 0.1us drift");

    // Stall recovery: after 100 ms stall, deadline snaps forward instead of bursting catch-up frames
    LONGLONG stalledNow = lastD + freq / 10;
    LONGLONG dRecover = sched.advanceDeadline(stalledNow, freq, 165);
    check(llabs((dRecover - stalledNow) - 60606LL) <= 1, "stall recovery snaps deadline cleanly");

    // 4. Live HybridPacer wall-clock accuracy check at 165 Hz over 25 frames (~151 ms)
    {
        TimerPeriodGuard timerGuard(1);
        check(timerGuard.active(), "timeBeginPeriod(1) acquired cleanly");
        HybridPacer pacer;
        pacer.configure(165);
        std::vector<double> intervalsMs;
        LARGE_INTEGER prev = {}, cur = {};
        QueryPerformanceCounter(&prev);
        for (int i = 0; i < 25; ++i) {
            pacer.waitNextFrame(false);
            QueryPerformanceCounter(&cur);
            intervalsMs.push_back((double)(cur.QuadPart - prev.QuadPart) * 1000.0 / (double)pacer.qpcFrequency());
            prev = cur;
        }
        std::sort(intervalsMs.begin(), intervalsMs.end());
        double medianMs = intervalsMs[intervalsMs.size() / 2];
        printf("Live 165 Hz HybridPacer check: min=%.3fms median=%.3fms max=%.3fms\n",
               intervalsMs.front(), medianMs, intervalsMs.back());
        check(medianMs >= 5.5 && medianMs <= 6.6, "live 165 Hz median interval within 6.06ms +- 0.55ms");

        // 5. Frame-start anchored pacing: beginFrame() + work <= frame period stays locked to 165 Hz
        pacer.reset();
        std::vector<double> anchoredMs;
        QueryPerformanceCounter(&prev);
        for (int i = 0; i < 15; ++i) {
            pacer.beginFrame();
            Sleep(2);
            pacer.waitNextFrame(false, false);
            QueryPerformanceCounter(&cur);
            anchoredMs.push_back((double)(cur.QuadPart - prev.QuadPart) * 1000.0 / (double)pacer.qpcFrequency());
            prev = cur;
        }
        std::sort(anchoredMs.begin(), anchoredMs.end());
        double anchoredMedianMs = anchoredMs[anchoredMs.size() / 2];
        printf("Live 165 Hz anchored check: min=%.3fms median=%.3fms max=%.3fms\n",
               anchoredMs.front(), anchoredMedianMs, anchoredMs.back());
        check(anchoredMedianMs >= 5.5 && anchoredMedianMs <= 6.6, "anchored beginFrame()+2ms work stays at 6.06ms");

        // 6. Unfocused cap check: 165 Hz target with unfocused=true caps at 60 Hz (~16.67 ms)
        pacer.reset();
        std::vector<double> unfocusedMs;
        QueryPerformanceCounter(&prev);
        for (int i = 0; i < 8; ++i) {
            pacer.beginFrame();
            pacer.waitNextFrame(false, true);
            QueryPerformanceCounter(&cur);
            unfocusedMs.push_back((double)(cur.QuadPart - prev.QuadPart) * 1000.0 / (double)pacer.qpcFrequency());
            prev = cur;
        }
        std::sort(unfocusedMs.begin(), unfocusedMs.end());
        double unfocusedMedianMs = unfocusedMs[unfocusedMs.size() / 2];
        printf("Live unfocused 60 Hz cap check: min=%.3fms median=%.3fms max=%.3fms\n",
               unfocusedMs.front(), unfocusedMedianMs, unfocusedMs.back());
        check(unfocusedMedianMs >= 15.5 && unfocusedMedianMs <= 18.0, "unfocused cap throttles 165 Hz target to ~60 Hz");
    }

    // 7. EllipsoidHighRefreshPatch live x86 machine-code verification (dtMs = 1..120)
    {
        // Build two tiny RWX stubs running exact retail vs patched 21-byte sequences:
        //   uint64_t __cdecl fn(uint32_t dtMs) -> low32 = ebp (finalStepMs), high32 = edi (q)
        auto buildStub = [](const BYTE* seq, size_t len) -> BYTE* {
            BYTE* mem = (BYTE*)VirtualAlloc(nullptr, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
            BYTE* p = mem;
            *p++ = 0x55; *p++ = 0x57;                           // push ebp; push edi
            *p++ = 0x8B; *p++ = 0x6C; *p++ = 0x24; *p++ = 0x0C; // mov ebp, [esp+12] (dtMs)
            memcpy(p, seq, len); p += len;
            *p++ = 0x8B; *p++ = 0xC5;                           // mov eax, ebp (low32 = finalStepMs)
            *p++ = 0x8B; *p++ = 0xD7;                           // mov edx, edi (high32 = q)
            *p++ = 0x5F; *p++ = 0x5D; *p++ = 0xC3;              // pop edi; pop ebp; ret
            FlushInstructionCache(GetCurrentProcess(), mem, 64);
            return mem;
        };
        using SplitFn = uint64_t (__cdecl*)(uint32_t);
        BYTE* retailMem = buildStub(EllipsoidHighRefreshPatch::kExpected, kEllipsoidSubstepSize);
        BYTE* patchedMem = buildStub(EllipsoidHighRefreshPatch::kPatched, kEllipsoidSubstepSize);
        auto retailFn = (SplitFn)retailMem;
        auto patchedFn = (SplitFn)patchedMem;

        // Confirm retail bug at 165 FPS (dtMs=6 -> finalStepMs=22 => 3.67x) & 240 FPS (dtMs=4 -> 20 => 5.0x)
        uint64_t r6 = retailFn(6u);
        uint64_t r4 = retailFn(4u);
        check((uint32_t)r6 == 22u && (uint32_t)(r6 >> 32) == 0u, "retail ell_md bug reproduces 22/6=3.67x at 165 FPS");
        check((uint32_t)r4 == 20u && (uint32_t)(r4 >> 32) == 0u, "retail ell_md bug reproduces 20/4=5.00x at 240 FPS");

        bool allExact = true;
        bool allRetailMatchAbove15 = true;
        for (uint32_t dtMs = 1u; dtMs <= 120u; ++dtMs) {
            uint64_t res = patchedFn(dtMs);
            uint32_t finalMs = (uint32_t)res;
            uint32_t q = (uint32_t)(res >> 32);
            uint32_t loopSteps = (q > 1u) ? (q - 1u) : 0u;
            uint32_t totalMs = loopSteps * 16u + finalMs;
            unsigned int refLoop = 0, refFinal = 0;
            computeEllipsoidSubsteps(dtMs, refLoop, refFinal);
            if (totalMs != dtMs || loopSteps != refLoop || finalMs != refFinal || finalMs == 0u) {
                allExact = false;
            }
            if (dtMs >= 16u && res != retailFn(dtMs)) {
                allRetailMatchAbove15 = false;
            }
        }
        check(allExact, "patched ell_md x86 substep totalMs == dtMs (1.000x speed) for all dtMs=1..120");
        check(allRetailMatchAbove15, "patched ell_md x86 matches retail bit-for-bit for all dtMs=16..120");
        VirtualFree(retailMem, 0, MEM_RELEASE);
        VirtualFree(patchedMem, 0, MEM_RELEASE);
    }

    // 8. PVP bot movement speed & Msg 2100 wire scaling verification
    {
        using namespace reborn::bots;
        for (int k = 0; k <= 4; ++k) {
            ArchetypeTuning tune = archetypeTuning((WeaponArchetype)k);
            check(tune.moveSpeed >= 2.8f && tune.moveSpeed <= 3.75f, "bot archetype moveSpeed within retail human range");
        }
        MoveSyncPayload p = packMoveSyncPayload(10.0f, 1.5f, -4.0f, 3.30f, 0.0f, -1.65f, -5.0f, -90.0f, false);
        check(fabsf(p.charRot[0]) < 1e-5f && fabsf(p.charRot[1] - 270.0f) < 1e-4f && fabsf(p.charRot[2]) < 1e-5f,
              "Msg 2100 +32 carries character yaw in [0,360) instead of velocity");
        check(fabsf(p.unitVel[0] - (3.30f / 50.0f)) < 1e-6f && fabsf(p.unitVel[2] - (-1.65f / 50.0f)) < 1e-6f,
              "Msg 2100 +44 carries CUnit velocity scaled by 1/50");
        check(fabsf(p.unitAccel[0]) < 1e-6f && fabsf(p.unitAccel[1]) < 1e-6f && fabsf(p.unitAccel[2]) < 1e-6f,
              "Msg 2100 +56 carries zero ground acceleration");
        MoveSyncPayload air = packMoveSyncPayload(0.0f, 2.0f, 0.0f, 0.0f, 5.0f, 0.0f, 0.0f, 45.0f, true);
        check(fabsf(air.unitAccel[1] - (-20.0f / 50.0f)) < 1e-6f,
              "Msg 2100 +56 carries scaled airborne gravity");
    }

    printf("frame_pacing_test: passed=%d failed=%d\n", passed, failed);

    return failed ? 1 : 0;
}
