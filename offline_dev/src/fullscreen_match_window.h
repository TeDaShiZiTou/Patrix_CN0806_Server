#pragma once
#include <shobjidl.h>
#pragma comment(lib, "ole32.lib")

namespace reborn {

class FullscreenMatchWindow {
public:
    void attach(HWND window) {
        window_ = window;
        taskbarCreated_ = RegisterWindowMessageW(L"TaskbarCreated");
        update(isForeground());
    }

    void handleMessage(UINT message, WPARAM wParam) {
        if (!window_) return;
        if (message == WM_ACTIVATE) {
            update(LOWORD(wParam) != WA_INACTIVE && !HIWORD(wParam) && IsWindowVisible(window_));
        } else if ((message == WM_ACTIVATEAPP && !wParam) ||
                   (message == WM_SIZE && wParam == SIZE_MINIMIZED) ||
                   (message == WM_SHOWWINDOW && !wParam)) {
            update(false);
        } else if ((message == WM_ACTIVATEAPP && wParam) ||
                   (message == WM_SIZE && wParam == SIZE_RESTORED) ||
                   (message == WM_SHOWWINDOW && wParam)) {
            update(isForeground());
        } else if (message == taskbarCreated_ && taskbarCreated_) {
            update(isForeground(), true);
        }
    }

    void synchronize() {
        if (!window_) return;
        const DWORD now = GetTickCount();
        if (now - lastSync_ < 250) return;
        lastSync_ = now;
        update(isForeground());
    }

    void detach() {
        if (window_ && IsWindow(window_)) update(false);
        window_ = nullptr;
        if (taskbar_) {
            taskbar_->Release();
            taskbar_ = nullptr;
        }
        if (comInitialized_) {
            CoUninitialize();
            comInitialized_ = false;
        }
        shellFullscreen_ = false;
    }

private:
    bool isForeground() const {
        HWND foreground = GetForegroundWindow();
        return (foreground == window_ || GetAncestor(foreground, GA_ROOTOWNER) == window_) &&
               IsWindowVisible(window_) && !IsIconic(window_);
    }

    void connectTaskbar() {
        if (!comInitialized_) {
            const HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
            if (FAILED(init) && init != RPC_E_CHANGED_MODE) return;
            comInitialized_ = SUCCEEDED(init);
        }
        ITaskbarList2* list = nullptr;
        if (SUCCEEDED(CoCreateInstance(__uuidof(TaskbarList), nullptr, CLSCTX_INPROC_SERVER,
                                       IID_PPV_ARGS(&list)))) {
            if (SUCCEEDED(list->HrInit())) taskbar_ = list;
            else list->Release();
        }
    }

    void update(bool active, bool shellRestart = false) {
        if (updating_) return;
        const LONG extended = GetWindowLongW(window_, GWL_EXSTYLE);
        if (active && (extended & WS_EX_NOACTIVATE)) return;
        updating_ = true;
        if (active && !taskbar_) connectTaskbar();
        if (taskbar_ && (active != shellFullscreen_ || (shellRestart && active))) {
            if (SUCCEEDED(taskbar_->MarkFullscreenWindow(window_, active))) shellFullscreen_ = active;
        }
        // Keep the render surface over the taskbar even when Explorer misses
        // the fullscreen notification. Release the topmost band on focus loss.
        const bool topmost = (GetWindowLongW(window_, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;
        bool taskbarAbove = false;
        if (active) for (HWND above = GetWindow(window_, GW_HWNDPREV); above; above = GetWindow(above, GW_HWNDPREV)) {
            wchar_t name[64] = {};
            if (!IsWindowVisible(above) || !GetClassNameW(above, name, _countof(name))) continue;
            if (wcscmp(name, L"Shell_TrayWnd") && wcscmp(name, L"Shell_SecondaryTrayWnd")) continue;
            RECT surface = {}, bar = {}, overlap = {};
            if (GetWindowRect(window_, &surface) && GetWindowRect(above, &bar) &&
                IntersectRect(&overlap, &surface, &bar)) { taskbarAbove = true; break; }
        }
        if (topmost != active || taskbarAbove || (shellRestart && active)) {
            SetWindowPos(window_, active ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
        }
        if (active) {
            MONITORINFO monitor = {sizeof(monitor)};
            RECT bounds = {};
            if (GetMonitorInfoW(MonitorFromWindow(window_, MONITOR_DEFAULTTONEAREST), &monitor) &&
                GetWindowRect(window_, &bounds) && !EqualRect(&bounds, &monitor.rcMonitor)) {
                const RECT& rect = monitor.rcMonitor;
                SetWindowPos(window_, HWND_TOPMOST, rect.left, rect.top, rect.right - rect.left,
                    rect.bottom - rect.top, SWP_NOACTIVATE | SWP_NOOWNERZORDER);
            }
        }
        updating_ = false;
    }

    HWND window_ = nullptr;
    ITaskbarList2* taskbar_ = nullptr;
    UINT taskbarCreated_ = 0;
    bool comInitialized_ = false;
    bool shellFullscreen_ = false;
    bool updating_ = false;
    DWORD lastSync_ = 0;
};

}
