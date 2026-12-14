// SPDX-License-Identifier: GPL-3.0-only
#include "stdafx.h"
#include "calendar.h"

namespace {
constexpr auto kTitle = L"中国调休日历";
constexpr auto kRunKey = LR"(Software\Microsoft\Windows\CurrentVersion\Run)";
constexpr UINT kTray = WM_APP + 1;
constexpr UINT_PTR kTick = 1;
enum Command : UINT { kToggle = 1, kStartup, kExit };

void Error(PCWSTR message) {
    MessageBox(nullptr, message, kTitle, MB_ICONERROR | MB_OK);
}

class Tray {
   public:
    int Run(HINSTANCE instance) {
        taskbarCreated = RegisterWindowMessage(L"TaskbarCreated");
        THROW_LAST_ERROR_IF(!taskbarCreated);
        WNDCLASS wc{};
        wc.hInstance = instance;
        wc.lpszClassName = L"ChinaCalendarTray";
        wc.lpfnWndProc = WindowProc;
        THROW_LAST_ERROR_IF(!RegisterClass(&wc));
        // A hidden top-level window receives TaskbarCreated after Explorer restarts.
        wil::unique_hwnd window(CreateWindow(wc.lpszClassName, kTitle, WS_POPUP,
            0, 0, 0, 0, nullptr, nullptr, instance, this));
        THROW_LAST_ERROR_IF_NULL(window);
        icon.cbSize = sizeof(icon);
        icon.hWnd = window.get();
        icon.uID = 1;
        icon.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP | NIF_SHOWTIP;
        icon.uCallbackMessage = kTray;
        icon.hIcon = LoadIcon(instance, MAKEINTRESOURCE(1));
        THROW_LAST_ERROR_IF_NULL(icon.hIcon);
        icon.uVersion = NOTIFYICON_VERSION_4;
        THROW_LAST_ERROR_IF(!SetTimer(window.get(), kTick, 1000, nullptr));
        calendar.Initialize();
        UpdateIcon();
        auto removeIcon = wil::scope_exit([this] { Shell_NotifyIcon(NIM_DELETE, &icon); });
        calendar.Refresh();

        MSG msg;
        while (true) {
            BOOL result = GetMessage(&msg, nullptr, 0, 0);
            THROW_LAST_ERROR_IF(result == -1);
            if (!result) {
                return static_cast<int>(msg.wParam);
            }
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
    }

   private:
    void UpdateIcon() {
        wcscpy_s(icon.szTip, calendar.Enabled() ? L"中国调休日历 · 标记已启用"
                                                : L"中国调休日历 · 标记已停用");
        if (Shell_NotifyIcon(NIM_MODIFY, &icon) || Shell_NotifyIcon(NIM_ADD, &icon)) {
            if (!Shell_NotifyIcon(NIM_SETVERSION, &icon)) {
                Shell_NotifyIcon(NIM_DELETE, &icon);
            } else {
                retries = 0;
                return;
            }
        }
        // The notification area may not be ready at sign-in.
        if (++retries == 30) {
            retries = 0;
            Error(L"无法显示托盘图标，日历将退出。请等待任务栏恢复后重试。");
            PostQuitMessage(1);
        }
    }

    void Menu(POINT point) {
        if (menuOpen) {
            return;
        }
        menuOpen = true;
        auto reset = wil::scope_exit([this] { menuOpen = false; });
        wil::unique_hmenu menu(CreatePopupMenu());
        THROW_LAST_ERROR_IF_NULL(menu);
        AppendMenu(menu.get(), MF_STRING, kToggle,
                   calendar.Enabled() ? L"停用日历标记" : L"启用日历标记");
        bool startup = false;
        try {
            RegistrySettings run(HKEY_CURRENT_USER, kRunKey, false);
            auto entry = run.GetString(calendar::kStartupValue);
            startup = entry == calendar::StartupCommand();
            if (entry && !startup) {
                AppendMenu(menu.get(), MF_GRAYED, kStartup, L"登录时启动（其他副本已设置）");
            } else {
                AppendMenu(menu.get(), startup ? MF_CHECKED : MF_STRING, kStartup,
                           L"登录时启动");
            }
        } catch (const std::exception&) {
            AppendMenu(menu.get(), MF_GRAYED, kStartup, L"登录时启动（不可用）");
        }
        AppendMenu(menu.get(), MF_SEPARATOR, 0, nullptr);
        AppendMenu(menu.get(), MF_STRING, kExit, L"退出");
        SetForegroundWindow(icon.hWnd);
        int action = TrackPopupMenu(menu.get(), TPM_RETURNCMD | TPM_RIGHTBUTTON,
                                    point.x, point.y, 0, icon.hWnd, nullptr);
        PostMessage(icon.hWnd, WM_NULL, 0, 0);
        switch (action) {
            case kToggle:
                calendar.Toggle();
                UpdateIcon();
                break;
            case kStartup:
                try {
                    RegistrySettings run(HKEY_CURRENT_USER, kRunKey, true);
                    calendar::SetStartup(run, !startup);
                } catch (const std::exception&) {
                    Error(L"无法修改登录启动项。请检查当前用户权限和程序路径长度。");
                }
                break;
            case kExit:
                PostQuitMessage(0);
                break;
        }
    }

    static LRESULT CALLBACK WindowProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        if (msg == WM_NCCREATE) {
            auto create = reinterpret_cast<CREATESTRUCT*>(lp);
            SetWindowLongPtr(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
        }
        auto self = reinterpret_cast<Tray*>(GetWindowLongPtr(hwnd, GWLP_USERDATA));
        if (self && self->icon.hWnd) {
            if (msg == self->taskbarCreated) {
                self->UpdateIcon();
                return 0;
            }
            if (msg == WM_TIMER && wp == kTick) {
                if (self->retries) {
                    self->UpdateIcon();
                }
                self->calendar.Refresh();
                return 0;
            }
            if (msg == kTray) {
                auto event = LOWORD(lp);
                if (event == WM_CONTEXTMENU || event == NIN_SELECT || event == NIN_KEYSELECT) {
                    try {
                        self->Menu({GET_X_LPARAM(wp), GET_Y_LPARAM(wp)});
                    } catch (const std::exception&) {
                        Error(L"操作失败。请检查便携包文件是否完整，且当前目录可写。");
                    }
                }
                return 0;
            }
            if (msg == WM_CLOSE || (msg == WM_ENDSESSION && wp)) {
                PostQuitMessage(0);
                return 0;
            }
        }
        return DefWindowProc(hwnd, msg, wp, lp);
    }

    calendar::Calendar calendar;
    NOTIFYICONDATA icon{};
    UINT taskbarCreated = 0;
    int retries = 0;
    bool menuOpen = false;
};
}  // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) try {
    if (GetSystemMetrics(SM_CLEANBOOT)) {
        return 0;
    }
    // Share the portable Windhawk mutex so two engines can't compete.
    wil::unique_handle mutex(CreateMutex(nullptr, FALSE, L"WindhawkDaemon"));
    auto status = GetLastError();
    THROW_LAST_ERROR_IF_NULL(mutex);
    if (status == ERROR_ALREADY_EXISTS) {
        return 0;
    }
    THROW_IF_FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED));
    auto uninitialize = wil::scope_exit([] { CoUninitialize(); });
    return Tray().Run(instance);
} catch (const std::exception&) {
    Error(L"启动失败。请将完整的日历便携包解压到本地可写目录后重试。");
    return 1;
}
