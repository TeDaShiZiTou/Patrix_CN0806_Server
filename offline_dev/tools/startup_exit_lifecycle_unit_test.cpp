#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <atomic>

#include "../lan/lobby_client.h"
#include "../src/sound_loading_fix.h"
#include "../src/scope_mask_fix.h"
#include "../src/loading_art.h"

#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "user32.lib")

static int gPassed = 0;
static void check(bool ok, const char* msg) {
    if (!ok) {
        fprintf(stderr, "FAIL: %s\n", msg);
        ExitProcess(2);
    }
    ++gPassed;
}

static void testLobbyClientRequestClosing() {
    reborn::lan::LobbyClient client;
    // Request closing before calling request(): must abort immediately without sleeping 15s.
    client.requestClosing();

    DWORD t0 = GetTickCount();
    std::vector<BYTE> resp;
    bool ok = client.request(reborn::lan::LockLobby, resp);
    DWORD elapsed = GetTickCount() - t0;
    check(!ok, "LobbyClient::request returns false immediately when closing");
    check(elapsed < 500, "LobbyClient::request aborts in <500ms without 15s reconnect stall");

    client.close();
    check(!client.request(reborn::lan::LockLobby, resp),
          "LobbyClient::request stays closed after close()");
}

static void testSoundLoadingFixCommittedGuard() {
    // Allocate a synthetic ell_md.dll image matching exact retail 08061301 layout.
    BYTE* fakeEll = (BYTE*)VirtualAlloc(nullptr, 0x270000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    check(fakeEll != nullptr, "allocate synthetic ell_md image");
    memset(fakeEll, 0xCC, 0x270000);

    const BYTE prefix[4] = { 0x83, 0xEC, 0x28, 0xA1 };
    memcpy(fakeEll + 0x140C00, prefix, 4);
    *(DWORD*)(fakeEll + 0x140C04) = (DWORD)(fakeEll + 0x26DA5C);
    BYTE orig8[8] = {};
    memcpy(orig8, fakeEll + 0x140C00, 8);

    const int slots[9] = { 0, 2, 3, 13, 40, 41, 42, 30, 25 };
    const DWORD funcs[9] = { 0x141260, 0x140650, 0x1406C0, 0x140300, 0x140810, 0x140B00, 0x140740, 0x141150, 0x140A10 };
    void** vtable = (void**)(fakeEll + 0x21FFFC);
    for (int i = 0; i < 9; ++i) {
        vtable[slots[i]] = fakeEll + funcs[i];
    }

    reborn::SoundLoadingFix fix;
    check(fix.install(fakeEll, nullptr), "SoundLoadingFix installs cleanly on synthetic ell_md");
    for (int i = 0; i < 9; ++i) {
        check(vtable[slots[i]] != fakeEll + funcs[i], "SoundLoadingFix wraps CD3DSound3D vtable slot");
    }
    fix.restore();
    check(memcmp(fakeEll + 0x140C00, orig8, 8) == 0, "SoundLoadingFix restores exact cloneSound prologue");
    for (int i = 0; i < 9; ++i) {
        check(vtable[slots[i]] == fakeEll + funcs[i], "SoundLoadingFix restores exact CD3DSound3D vtable slot");
    }

    // Re-install and then release fakeEll BEFORE calling restore():
    // committed-readable check must skip touching unmapped memory without AV!
    check(fix.install(fakeEll, nullptr), "SoundLoadingFix reinstalls cleanly");
    VirtualFree(fakeEll, 0, MEM_RELEASE);
    fix.restore();
    check(true, "SoundLoadingFix::restore safely skips unmapped ell_md without AV");
}

static void testScopeMaskFixCommittedGuard() {
    BYTE* fakePatrix = (BYTE*)VirtualAlloc(nullptr, 0xF0000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    check(fakePatrix != nullptr, "allocate synthetic patrix_md image for ScopeMaskFix");
    memset(fakePatrix, 0xCC, 0xF0000);
    // Exact retail CALL at 0xEBDF5 targeting DrawScope at 0xE4CA0.
    const DWORD callSite = 0xEBDF5;
    const BYTE expected[5] = { 0xE8, 0xA6, 0x8E, 0xFF, 0xFF };
    memcpy(fakePatrix + callSite, expected, 5);

    reborn::ScopeMaskFix fix;
    check(fix.install(fakePatrix, nullptr), "ScopeMaskFix installs on verified CALL site");
    check(memcmp(fakePatrix + callSite, expected, 5) != 0, "ScopeMaskFix patches CALL displacement");
    fix.restore();
    check(memcmp(fakePatrix + callSite, expected, 5) == 0,
          "ScopeMaskFix restores exact original CALL bytes");

    check(fix.install(fakePatrix, nullptr), "ScopeMaskFix reinstalls cleanly");
    VirtualFree(fakePatrix, 0, MEM_RELEASE);
    fix.restore();
    check(true, "ScopeMaskFix::restore safely skips unmapped patrix_md without AV");
}

struct DeadlockTestCtx {
    HWND hwnd = nullptr;
    HANDLE stopEvent = nullptr;
    HANDLE workerEntered = nullptr;
    std::atomic<int> iterations{0};
};

static DWORD WINAPI titleWorkerProc(LPVOID param) {
    auto* ctx = (DeadlockTestCtx*)param;
    SetEvent(ctx->workerEntered);
    while (WaitForSingleObject(ctx->stopEvent, 10) == WAIT_TIMEOUT) {
        wchar_t buf[64] = {};
        DWORD_PTR len = 0;
        // Same non-blocking pattern used by native_backend.cpp title() & offline_host.cpp titleEarly()
        SendMessageTimeoutW(ctx->hwnd, WM_GETTEXT, 64, (LPARAM)buf,
                            SMTO_ABORTIFHUNG | SMTO_BLOCK, 100, &len);
        ctx->iterations.fetch_add(1, std::memory_order_relaxed);
    }
    return 0;
}

static void testCrossThreadTitleShutdownNoDeadlock() {
    WNDCLASSW wc = {};
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"PatrixShutdownDeadlockUnitTestWnd";
    RegisterClassW(&wc);
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"Patrix Test", WS_OVERLAPPEDWINDOW,
                                0, 0, 100, 100, nullptr, nullptr, wc.hInstance, nullptr);
    check(hwnd != nullptr, "create hidden test window for cross-thread WM_GETTEXT test");

    DeadlockTestCtx ctx;
    ctx.hwnd = hwnd;
    ctx.stopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    ctx.workerEntered = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    HANDLE thread = CreateThread(nullptr, 0, titleWorkerProc, &ctx, 0, nullptr);
    check(thread != nullptr, "spawn cross-thread title maintenance worker");
    WaitForSingleObject(ctx.workerEntered, 1000);
    // Let worker issue SendMessageTimeoutW while UI thread is NOT pumping messages
    // (the exact condition inside WM_DESTROY that deadlocked GetWindowTextW!).
    Sleep(40);
    DWORD t0 = GetTickCount();
    SetEvent(ctx.stopEvent);
    DWORD waitRes = WaitForSingleObject(thread, 1000);
    DWORD elapsed = GetTickCount() - t0;
    check(waitRes == WAIT_OBJECT_0, "title worker joins cleanly without deadlocking blocked UI thread");
    check(elapsed < 500, "title worker stops promptly within <500ms while UI thread does not pump");

    CloseHandle(thread);
    CloseHandle(ctx.workerEntered);
    CloseHandle(ctx.stopEvent);
    DestroyWindow(hwnd);
    UnregisterClassW(wc.lpszClassName, wc.hInstance);
}

static void testNonBlockingCrtAbortBehavior() {
    unsigned int prev = _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    unsigned int after = _set_abort_behavior(0, 0);
    check((after & (_WRITE_ABORT_MSG | _CALL_REPORTFAULT)) == 0,
          "_set_abort_behavior clears modal abort message and report fault flags");
    _set_abort_behavior(prev, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    unsigned int restored = _set_abort_behavior(0, 0);
    check((restored & (_WRITE_ABORT_MSG | _CALL_REPORTFAULT)) == (prev & (_WRITE_ABORT_MSG | _CALL_REPORTFAULT)),
          "_set_abort_behavior restores previous flag bits deterministically");
}

int main() {
    testLobbyClientRequestClosing();
    testSoundLoadingFixCommittedGuard();
    testScopeMaskFixCommittedGuard();
    testCrossThreadTitleShutdownNoDeadlock();
    testNonBlockingCrtAbortBehavior();
    printf("ALL PASS (%d checks)\n", gPassed);
    return 0;
}
