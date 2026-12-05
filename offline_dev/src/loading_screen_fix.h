#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

namespace reborn {

// Provenance: patrix_md.dll (retail 08061301)
// Verified by IDA 9.4 disassembly + raw PE byte inspection on 2026-11-29:
//   - RVA 0x0BDBB0: CLoadingScreen::ReleaseBackgroundTexture()
//   - RVA 0x0BDBE0: CLoadingScreen::SetBackgroundTexture(const char* path)
//       Called by sub_100BE300 (RVA 0xBE33C) with off_10185BBC[rand()%2]
//       ("data/loading/pwb.jpg" / "data/loading/cyl.jpg" So COOL ads) and by
//       0x100ED44F with "<map>/loading.jpg". Rendered unscaled in a hardcoded
//       1024x768 top-left region on high-res displays.
//   - RVA 0x0BE690 (vtable slot at RVA 0x146D88): CLoadingScreen::OnLoadStep(int)
//       Never pumps Windows messages during multi-second map + 12..16 player
//       loading, causing Windows DWM Not-Responding ghosting / stall.
//   - RVA 0x0BE995..0x0BE9A4 inside sub_100BE900:
//       mov dword ptr [esp+30h], 400h ; mov dword ptr [esp+34h], 300h
//       Hardcoded 1024x768 black backdrop rect; patched to display.width x display.height.
class LoadingScreenFix {
    static constexpr DWORD kRvaReleaseBg      = 0x0BDBB0u;
    static constexpr DWORD kRvaSetBg          = 0x0BDBE0u;
    static constexpr DWORD kRvaOnLoadStep     = 0x0BE690u;
    static constexpr DWORD kRvaVtableStepSlot = 0x146D88u;
    static constexpr DWORD kRvaRenderRectW    = 0x0BE995u;
    static constexpr DWORD kRvaRenderRectH    = 0x0BE99Du;
    static constexpr DWORD kRedrawIntervalMs  = 250u;
    static constexpr DWORD kPumpIntervalMs    = 16u;
    static constexpr int   kMaxMsgsPerPump    = 64;

    using ReleaseBgFn  = int (__thiscall*)(void*);
    using OnLoadStepFn = void (__thiscall*)(void*, int);

    inline static LoadingScreenFix* active = nullptr;
    BYTE* core = nullptr;
    BYTE* loadingScreen = nullptr;
    BYTE originalSetBg[5] = {};
    bool setBgPatched = false;
    DWORD originalStepSlot = 0;
    bool stepSlotPatched = false;
    DWORD originalRectW = 0;
    DWORD originalRectH = 0;
    bool rectWPatched = false;
    bool rectHPatched = false;
    DWORD lastPumpTick = 0;
    DWORD lastDrawTick = 0;
    bool refreshing = false;
    unsigned long adsBlocked = 0;
    unsigned long stepCalls = 0;
    unsigned long messagesPumped = 0;

    static bool patchBytes(BYTE* dst, const void* src, size_t size) {
        DWORD old = 0;
        if (!VirtualProtect(dst, size, PAGE_EXECUTE_READWRITE, &old)) return false;
        memcpy(dst, src, size);
        VirtualProtect(dst, size, old, &old);
        FlushInstructionCache(GetCurrentProcess(), dst, size);
        return true;
    }

    static bool patchDword(BYTE* dst, DWORD value) {
        return patchBytes(dst, &value, sizeof(value));
    }

    void pumpMessages(bool force) {
        const DWORD now = GetTickCount();
        if (!force && lastPumpTick && (now - lastPumpTick) < kPumpIntervalMs) return;
        lastPumpTick = now;
        MSG msg = {};
        // Service sent window messages without dispatching queued game timers,
        // input, or close requests into partially constructed game objects.
        // The normal game loop handles the retained queue after loading.
        PeekMessageW(&msg, nullptr, 0, 0, PM_NOREMOVE | PM_QS_SENDMESSAGE);
        ++messagesPumped;
    }

    void redraw(BYTE* self, int arg, bool force) {
        if (refreshing || !self || !*(void**)(self + 0x50)) return;
        const DWORD now = GetTickCount();
        if (!force && lastDrawTick && now - lastDrawTick < kRedrawIntervalMs) return;
        lastDrawTick = now;
        refreshing = true;
        // OnLoadStep ticks native UI/sound before its own draw gate. Throttle
        // the whole callback rather than forcing thousands of UI ticks while
        // loading models. Retain the engine's own redraw interval.
        ((OnLoadStepFn)(core + kRvaOnLoadStep))(self, arg);
        refreshing = false;
    }

    static int __fastcall hookedSetBg(BYTE* self, void*, const char* /*path*/) {
        LoadingScreenFix* fix = active;
        if (!fix || !fix->core) return 0;
        fix->loadingScreen = self;
        ++fix->adsBlocked;
        auto releaseBg = (ReleaseBgFn)(fix->core + kRvaReleaseBg);
        releaseBg(self);
        fix->pumpMessages(false);
        return 0;
    }

    static void __fastcall hookedOnLoadStep(BYTE* self, void*, int arg) {
        LoadingScreenFix* fix = active;
        if (!fix || !fix->core) return;
        fix->loadingScreen = self;
        ++fix->stepCalls;
        fix->pumpMessages(false);
        fix->redraw(self, arg, false);
    }

public:
    bool install(BYTE* moduleBase, DWORD screenWidth, DWORD screenHeight, FILE* log) {
        if (active || !moduleBase) return false;

        const BYTE setBgExpected[16] = {
            0x56, 0x8B, 0xF1, 0x8B, 0x4E, 0x50, 0x8B, 0x01,
            0x8B, 0x50, 0x20, 0xFF, 0xD2, 0x8B, 0x10, 0x8B
        };
        const BYTE rectExpected[16] = {
            0xC7, 0x44, 0x24, 0x30, 0x00, 0x04, 0x00, 0x00,
            0xC7, 0x44, 0x24, 0x34, 0x00, 0x03, 0x00, 0x00
        };
        const DWORD expectedStepFn = (DWORD)(moduleBase + kRvaOnLoadStep);
        const DWORD actualStepSlot = *(DWORD*)(moduleBase + kRvaVtableStepSlot);

        if (memcmp(moduleBase + kRvaSetBg, setBgExpected, sizeof(setBgExpected)) != 0 ||
            memcmp(moduleBase + kRvaRenderRectW, rectExpected, sizeof(rectExpected)) != 0 ||
            actualStepSlot != expectedStepFn) {
            if (log) {
                fprintf(log, "Loading screen repair: signature mismatch (slot=%08lX expected=%08lX)\n",
                    (unsigned long)actualStepSlot, (unsigned long)expectedStepFn);
                fflush(log);
            }
            return false;
        }

        core = moduleBase;
        active = this;
        loadingScreen = nullptr;
        lastPumpTick = 0;
        lastDrawTick = 0;
        adsBlocked = 0;
        stepCalls = 0;
        messagesPumped = 0;

        // 1. Patch SetBackgroundTexture to drop 1024x768 retail ads (pwb.jpg / cyl.jpg) cleanly.
        BYTE* setBgTarget = moduleBase + kRvaSetBg;
        memcpy(originalSetBg, setBgTarget, sizeof(originalSetBg));
        BYTE jmpSetBg[5] = { 0xE9 };
        DWORD rel = (DWORD)((BYTE*)&hookedSetBg - (setBgTarget + 5));
        memcpy(jmpSetBg + 1, &rel, sizeof(rel));
        if (!patchBytes(setBgTarget, jmpSetBg, sizeof(jmpSetBg))) {
            restore();
            return false;
        }
        setBgPatched = true;

        // 2. Patch sub_100BE900 black backdrop rect from hardcoded 1024x768 to full screen size.
        const DWORD w = screenWidth ? screenWidth : 1024u;
        const DWORD h = screenHeight ? screenHeight : 768u;
        originalRectW = *(DWORD*)(moduleBase + kRvaRenderRectW + 4);
        originalRectH = *(DWORD*)(moduleBase + kRvaRenderRectH + 4);
        rectWPatched = patchDword(moduleBase + kRvaRenderRectW + 4, w);
        if (!rectWPatched) {
            restore();
            return false;
        }
        rectHPatched = patchDword(moduleBase + kRvaRenderRectH + 4, h);
        if (!rectHPatched) {
            restore();
            return false;
        }

        // 3. Wrap CLoadingScreen::OnLoadStep vtable slot for smooth animation + message pumping.
        originalStepSlot = actualStepSlot;
        if (!patchDword(moduleBase + kRvaVtableStepSlot, (DWORD)&hookedOnLoadStep)) {
            restore();
            return false;
        }
        stepSlotPatched = true;

        if (log) {
            fprintf(log, "Loading screen repair installed adRemoved=1 fullRect=%lux%lu stepHook=1\n",
                (unsigned long)w, (unsigned long)h);
            fflush(log);
        }
        return true;
    }

    void refresh(bool forceRedraw = false) {
        if (active != this || !core) return;
        pumpMessages(forceRedraw);
        redraw(loadingScreen, 0, forceRedraw);
    }

    void logSummary(FILE* log) const {
        if (!log) return;
        fprintf(log, "Loading screen repair summary adsBlocked=%lu stepCalls=%lu messagesPumped=%lu\n",
            adsBlocked, stepCalls, messagesPumped);
        fflush(log);
    }

    void restore() {
        if (core) {
            if (stepSlotPatched) {
                patchDword(core + kRvaVtableStepSlot, originalStepSlot);
                stepSlotPatched = false;
            }
            if (rectWPatched) {
                patchDword(core + kRvaRenderRectW + 4, originalRectW);
                rectWPatched = false;
            }
            if (rectHPatched) {
                patchDword(core + kRvaRenderRectH + 4, originalRectH);
                rectHPatched = false;
            }
            if (setBgPatched) {
                patchBytes(core + kRvaSetBg, originalSetBg, sizeof(originalSetBg));
                setBgPatched = false;
            }
        }
        if (active == this) active = nullptr;
        loadingScreen = nullptr;
        core = nullptr;
    }

    ~LoadingScreenFix() { restore(); }
};

} // namespace reborn
