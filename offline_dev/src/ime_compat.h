#pragma once
#include <windows.h>
#include <cstring>

namespace reborn {
namespace detail {
inline bool patchImeBytes(BYTE* target, const BYTE* expected, const BYTE* replacement, size_t size) {
    if (!target || memcmp(target, expected, size) != 0) return false;
    DWORD old = 0;
    if (!VirtualProtect(target, size, PAGE_EXECUTE_READWRITE, &old)) return false;
    memcpy(target, replacement, size);
    VirtualProtect(target, size, old, &old);
    FlushInstructionCache(GetCurrentProcess(), target, size);
    return true;
}
inline void __fastcall ignoreRetailInputLangChange(void*, void*, HKL) {}
}

inline int restoreModernIme() {
    BYTE* gui = (BYTE*)GetModuleHandleW(L"RMGUI.dll");
    if (!gui) return 0;
    int patched = 0;
    // Retail CDXIMEEditBox / CDXIMETextArea constructors call
    // ImmDisableTextFrameService(-1), disabling TSF on their UI thread.
    // Current Microsoft Pinyin uses TSF. Keep native IMM composition handlers,
    // context ownership and edit controls, and omit only those two calls.
    for (DWORD offset : {0x17ce8u, 0x43288u}) {
        BYTE* call = gui + offset;
        if (call[0] != 0xff || call[1] != 0x15 || *(DWORD*)(call + 2) != (DWORD)(gui + 0xb3100)) continue;
        const BYTE replacement[] = {0x83, 0xc4, 0x04, 0x33, 0xc0, 0x90};
        DWORD old = 0;
        if (!VirtualProtect(call, sizeof(replacement), PAGE_EXECUTE_READWRITE, &old)) continue;
        memcpy(call, replacement, sizeof(replacement));
        VirtualProtect(call, sizeof(replacement), old, &old);
        FlushInstructionCache(GetCurrentProcess(), call, sizeof(replacement));
        ++patched;
    }
    return patched;
}

// Game.exe (build 08061301) forces LoadKeyboardLayoutW("00000804", KLF_ACTIVATE)
// and ActivateKeyboardLayout on UI init (0x419CC5 / 0x41A131), and inside its
// WM_INPUTLANGCHANGE handler (0x4512A2 -> 0x4198E0) calls ActivateKeyboardLayout
// again whenever the active HKL differs from its cached layout. On Windows 10/11
// TSF this creates an infinite high-speed IME switching loop that blocks typing.
// Neutralize those layout hijacks while leaving WM_INPUTLANGCHANGE forwarding to
// RMGUI.dll (0x4512BC) intact so OS IME switching and Chinese input work cleanly.
inline int stabilizeGameImeLayout(BYTE* gameBase) {
    if (!gameBase) return 0;
    int patched = 0;
    // 1. WM_INPUTLANGCHANGE callback call at 0x004512A2 -> 0x004198E0 (thiscall, 1 arg).
    {
        BYTE* call = gameBase + 0x512a2u;
        const BYTE expected[] = {0xe8, 0x39, 0x86, 0xfc, 0xff};
        BYTE replacement[5] = {0xe8, 0, 0, 0, 0};
        *(DWORD*)(replacement + 1) = (DWORD)((BYTE*)&detail::ignoreRetailInputLangChange - (call + 5));
        if (detail::patchImeBytes(call, expected, replacement, sizeof(expected))) ++patched;
    }
    // 2. Startup LoadKeyboardLayoutW("00000804", KLF_ACTIVATE=1) at 0x00419CC5:
    //    drop KLF_ACTIVATE (1 -> 0) so opening the window does not hijack user IME.
    {
        BYTE* pushFlag = gameBase + 0x19cc5u;
        const BYTE expected[] = {0x6a, 0x01, 0x8b, 0xf1, 0x68, 0xb0, 0x6c, 0x4f, 0x00};
        BYTE replacement[sizeof(expected)];
        memcpy(replacement, expected, sizeof(expected));
        replacement[1] = 0x00;
        if (detail::patchImeBytes(pushFlag, expected, replacement, sizeof(expected))) ++patched;
    }
    // 3. Startup ActivateKeyboardLayout call at 0x0041A131 (stdcall, 2 args)
    //    and chat CN/EN toggle ActivateKeyboardLayout calls at 0x00418190 / 0x004181AC.
    const BYTE expectedActivate[] = {0xff, 0x15, 0x64, 0x4b, 0x4f, 0x00};
    const BYTE nopStdcall2[] = {0x83, 0xc4, 0x08, 0x33, 0xc0, 0x90};
    for (DWORD rva : {0x1a131u, 0x18190u, 0x181acu}) {
        if (detail::patchImeBytes(gameBase + rva, expectedActivate, nopStdcall2, sizeof(expectedActivate))) ++patched;
    }
    return patched;
}

// patrix_md.dll (build 08061301) calls ActivateKeyboardLayout(initialHkl, KLF_SETFORPROCESS)
// at RVA 0x9D269 whenever focusing an in-match edit control, overriding user IME switches.
inline int stabilizeMatchImeLayout(BYTE* patrixBase) {
    if (!patrixBase) return 0;
    BYTE* call = patrixBase + 0x9d269u;
    if (call[0] != 0xff || call[1] != 0x15 || *(DWORD*)(call + 2) != (DWORD)(patrixBase + 0x132458u)) return 0;
    const BYTE nopStdcall2[] = {0x83, 0xc4, 0x08, 0x33, 0xc0, 0x90};
    DWORD old = 0;
    if (!VirtualProtect(call, sizeof(nopStdcall2), PAGE_EXECUTE_READWRITE, &old)) return 0;
    memcpy(call, nopStdcall2, sizeof(nopStdcall2));
    VirtualProtect(call, sizeof(nopStdcall2), old, &old);
    FlushInstructionCache(GetCurrentProcess(), call, sizeof(nopStdcall2));
    return 1;
}
}
