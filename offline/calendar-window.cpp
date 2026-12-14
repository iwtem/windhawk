// SPDX-License-Identifier: GPL-3.0-only
// Small read-only calendar view. Keep the window class used by the Windhawk tray.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <array>
#include <filesystem>
#include <format>
#include <string>
#include <string_view>
#include "schedule.inc"

namespace {
constexpr auto kClass = L"WindhawkTauriMainUI";
constexpr auto kTitle = L"中国调休日历";
constexpr int firstYear = kSchedule[0].first / 10000;
constexpr int lastYear = std::end(kSchedule)[-1].first / 10000;
int year;
int dpi;
std::wstring status;
int px(int logical) { return MulDiv(logical, dpi, 96); }

std::wstring configuration() {
    wchar_t path[32768]{};
    auto size = GetModuleFileNameW(nullptr, path, ARRAYSIZE(path));
    if (!size || size == ARRAYSIZE(path)) return L"无法读取本地配置";
    auto dir = std::filesystem::path(path).parent_path() / L"Data" / L"Engine" / L"Mods";
    auto ini = dir / L"china-holidays-offline.ini";
    auto dll = dir / L"64" / L"china-holidays-offline.dll";
    if (GetFileAttributesW(ini.c_str()) == INVALID_FILE_ATTRIBUTES ||
        GetFileAttributesW(dll.c_str()) == INVALID_FILE_ATTRIBUTES) return L"未找到日历插件或配置";
    return GetPrivateProfileIntW(L"Mod", L"Disabled", 1, ini.c_str())
        ? L"日历插件已停用" : L"日历插件已配置";
}

void paint(HWND w) {
    PAINTSTRUCT ps{};
    HDC dc = BeginPaint(w, &ps);
    RECT area;
    GetClientRect(w, &area);
    FillRect(dc, &area, GetSysColorBrush(COLOR_WINDOW));
    SetBkMode(dc, TRANSPARENT);
    auto label = [&](std::wstring_view str, int left, int top, int width, int size,
                     COLORREF color, int weight=400, UINT align=DT_LEFT) {
        auto font = CreateFontW(-px(size),0,0,0,weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Microsoft YaHei UI");
        auto previous = SelectObject(dc,font);
        SetTextColor(dc,color);
        RECT rect{px(left),px(top),px(left+width),px(top+size+12)};
        DrawTextW(dc,str.data(),static_cast<int>(str.size()),&rect,
                  DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX|align);
        SelectObject(dc,previous);
        DeleteObject(font);
    };
    auto line=[&](int y){
        RECT r{px(24),px(y),px(408),px(y)+1};
        FillRect(dc, &r, GetSysColorBrush(COLOR_3DLIGHT));
    };
    auto ink=GetSysColor(COLOR_WINDOWTEXT);
    label(std::format(L"{} 年",year),24,13,144,24,ink,600);
    label(status,166,20,242,14,ink,400,DT_RIGHT);
    line(60);
    int y=68;
    for (auto& day:kSchedule) {
        if (day.first/10000 != year) continue;
        bool work = std::wstring_view(day.label)==L"补班";
        auto text = std::format(L"{} 月 {} 日", day.first/100%100, day.first%100);
        if (day.first!=day.last) text += std::format(L" 至 {} 日",day.last%100);
        label(text,24,y,235,15,ink);
        label(day.label,262,y,80,15,work?RGB(186,53,31):RGB(0,96,178),600);
        label(work?L"上班":L"放假",350,y,58,14,ink,400,DT_RIGHT);
        y+=29;
    }
    line(453);
    label(L"请在 Windows 任务栏日历中开启简体中文农历。",24,462,396,14,ink);
    label(L"关闭此窗口后，托盘程序仍可继续运行。",24,489,396,14,ink);
    EndPaint(w,&ps);
}

LRESULT CALLBACK proc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    switch(msg) {
    case WM_CREATE: {
        auto button=[&](int id, int x, const wchar_t* caption) {
            auto control=CreateWindowW(L"BUTTON",caption,WS_CHILD|WS_VISIBLE|BS_PUSHBUTTON|WS_TABSTOP,
                px(x),px(534),px(115),px(34),w,reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),nullptr,nullptr);
            SendMessageW(control,WM_SETFONT,reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)),0);
        };
        button(1,24,L"上一年"); button(2,151,L"下一年"); button(3,293,L"关闭");
        break;
    }
    case WM_COMMAND:
        if(LOWORD(wp)==3){DestroyWindow(w);return 0;}
        if(LOWORD(wp)==1) year=std::max(firstYear,year-1);
        if(LOWORD(wp)==2) year=std::min(lastYear,year+1);
        break;
    case WM_KEYDOWN:
        if(wp==VK_ESCAPE){DestroyWindow(w);return 0;}
        if(wp==VK_LEFT || wp==VK_RIGHT) return SendMessageW(w,WM_COMMAND,wp==VK_LEFT?1:2,0);
        return 0;
    case WM_ACTIVATE: status=configuration(); break;
    case WM_PAINT: paint(w);return 0;
    case WM_DESTROY: PostQuitMessage(0);return 0;
    default: return DefWindowProcW(w,msg,wp,lp);
    }
    EnableWindow(GetDlgItem(w,1),year>firstYear);
    EnableWindow(GetDlgItem(w,2),year<lastYear);
    InvalidateRect(w,nullptr,TRUE);
    return 0;
}
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,PWSTR,int show) {
    if (HWND old=FindWindowW(kClass,kTitle)){
        ShowWindow(old,SW_RESTORE);SetForegroundWindow(old);return 0;
    }
    SetProcessDPIAware();
    dpi=GetDpiForSystem();
    SYSTEMTIME now; GetLocalTime(&now);
    year=std::clamp(static_cast<int>(now.wYear),firstYear,lastYear);
    WNDCLASSW cls{};
    cls.lpfnWndProc=proc; cls.hInstance=instance; cls.lpszClassName=kClass;
    cls.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(1));
    cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    if(!RegisterClassW(&cls)) return 1;
    constexpr DWORD style=WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX;
    RECT r{0,0,px(432),px(590)},screen{};
    AdjustWindowRect(&r,style,FALSE);
    SystemParametersInfoW(SPI_GETWORKAREA,0,&screen,0);
    auto width=r.right-r.left, height=r.bottom-r.top;
    auto w=CreateWindowW(kClass,kTitle,style,
        std::max(screen.left,(screen.left+screen.right-width)/2),
        std::max(screen.top,(screen.top+screen.bottom-height)/2),
        width,height,nullptr,nullptr,instance,nullptr);
    if(!w)return 2;
    ShowWindow(w,show);
    MSG msg{};
    while(GetMessageW(&msg,nullptr,0,0)>0) {
        if (msg.message==WM_KEYDOWN && (msg.wParam==VK_ESCAPE||msg.wParam==VK_LEFT||msg.wParam==VK_RIGHT))
            SendMessageW(w,WM_KEYDOWN,msg.wParam,0);
        else if (!IsDialogMessageW(w,&msg)) {TranslateMessage(&msg); DispatchMessageW(&msg);}
    }
    return 0;
}
