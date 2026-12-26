// Saad Client - HUD overlay for Minecraft Bedrock (Windows x64)
// Reads no game memory and changes no gameplay.
#define NOMINMAX
#include <windows.h>
#include <deque>
#include <string>
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")

static HMODULE g_module;
static bool showKeys = true, showCps = true, showClock = true, showCross = false, showMenu = true;
static std::deque<ULONGLONG> leftClicks, rightClicks;
static ULONGLONG g_start;
static const COLORREF CLEAR = RGB(0, 0, 0);          // transparent colour
static const COLORREF PANEL = RGB(22, 22, 28);
static const COLORREF ACCENT = RGB(150, 90, 255);

static bool down(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }

static bool pressed(int vk) {                        // true once per press
    static bool was[256];
    bool now = down(vk), hit = now && !was[vk];
    was[vk] = now;
    return hit;
}

static BOOL CALLBACK findProc(HWND h, LPARAM out) {
    DWORD pid; GetWindowThreadProcessId(h, &pid);
    wchar_t cls[64]; GetClassNameW(h, cls, 64);
    RECT r; GetClientRect(h, &r);
    if (pid == GetCurrentProcessId() && IsWindowVisible(h) &&
        wcscmp(cls, L"SaadOverlay") != 0 && r.right > 300) {
        *(HWND*)out = h;
        return FALSE;
    }
    return TRUE;
}

static void box(HDC dc, int x, int y, int w, int h, const std::wstring& text, bool active) {
    RECT r{ x, y, x + w, y + h };
    HBRUSH b = CreateSolidBrush(active ? ACCENT : PANEL);
    FillRect(dc, &r, b);
    DeleteObject(b);
    DrawTextW(dc, text.c_str(), -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

static void draw(HDC dc, int w, int h) {
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(240, 240, 245));
    box(dc, 10, 10, 130, 26, L"SAAD CLIENT", true);
    int y = 42;
    if (showCps) {
        box(dc, 10, y, 130, 26, L"CPS " + std::to_wstring(leftClicks.size()) +
            L" | " + std::to_wstring(rightClicks.size()), false);
        y += 32;
    }
    if (showClock) {
        SYSTEMTIME t; GetLocalTime(&t);
        ULONGLONG s = (GetTickCount64() - g_start) / 1000;
        wchar_t buf[64];
        swprintf(buf, 64, L"%02d:%02d  +%llum", t.wHour, t.wMinute, s / 60);
        box(dc, 10, y, 130, 26, buf, false);
    }
    if (showKeys) {
        int x = 10, k = h - 190;
        box(dc, x + 44, k, 42, 42, L"W", down('W'));
        box(dc, x, k + 44, 42, 42, L"A", down('A'));
        box(dc, x + 44, k + 44, 42, 42, L"S", down('S'));
        box(dc, x + 88, k + 44, 42, 42, L"D", down('D'));
        box(dc, x, k + 88, 64, 30, L"LMB", down(VK_LBUTTON));
        box(dc, x + 66, k + 88, 64, 30, L"RMB", down(VK_RBUTTON));
        box(dc, x, k + 120, 130, 24, L"SPACE", down(VK_SPACE));
    }
    if (showCross) {
        HBRUSH b = CreateSolidBrush(ACCENT);
        RECT a{ w / 2 - 7, h / 2 - 1, w / 2 + 7, h / 2 + 1 };
        RECT c{ w / 2 - 1, h / 2 - 7, w / 2 + 1, h / 2 + 7 };
        FillRect(dc, &a, b); FillRect(dc, &c, b);
        DeleteObject(b);
    }
    if (showMenu) {
        int x = w / 2 - 120, m = 60;
        box(dc, x, m, 240, 28, L"Menu (Right Shift)", true);
        box(dc, x, m + 30, 240, 26, L"F6  Keystrokes", showKeys);
        box(dc, x, m + 58, 240, 26, L"F7  CPS counter", showCps);
        box(dc, x, m + 86, 240, 26, L"F8  Clock + session", showClock);
        box(dc, x, m + 114, 240, 26, L"F9  Crosshair", showCross);
        box(dc, x, m + 142, 240, 26, L"END  Eject", false);
    }
}

static DWORD WINAPI run(LPVOID) {
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    g_start = GetTickCount64();

    WNDCLASSW wc{};
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = g_module;
    wc.lpszClassName = L"SaadOverlay";
    RegisterClassW(&wc);
    HWND overlay = CreateWindowExW(
        WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
        L"SaadOverlay", L"Saad Client", WS_POPUP, 0, 0, 100, 100,
        nullptr, nullptr, g_module, nullptr);
    SetLayeredWindowAttributes(overlay, CLEAR, 0, LWA_COLORKEY);

    ULONGLONG lastDraw = 0;
    while (overlay) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);

        HWND game = nullptr;
        EnumWindows(findProc, (LPARAM)&game);
        bool focused = game && GetForegroundWindow() == game;
        ULONGLONG now = GetTickCount64();

        bool l = pressed(VK_LBUTTON), r = pressed(VK_RBUTTON);
        if (focused) {
            if (l) leftClicks.push_back(now);
            if (r) rightClicks.push_back(now);
            if (pressed(VK_RSHIFT)) showMenu = !showMenu;
            if (pressed(VK_F6)) showKeys = !showKeys;
            if (pressed(VK_F7)) showCps = !showCps;
            if (pressed(VK_F8)) showClock = !showClock;
            if (pressed(VK_F9)) showCross = !showCross;
            if (pressed(VK_END)) break;
        }
        while (!leftClicks.empty() && now - leftClicks.front() > 1000) leftClicks.pop_front();
        while (!rightClicks.empty() && now - rightClicks.front() > 1000) rightClicks.pop_front();

        if (now - lastDraw >= 16) {
            lastDraw = now;
            ShowWindow(overlay, focused ? SW_SHOWNOACTIVATE : SW_HIDE);
            if (focused) {
                RECT rc; GetClientRect(game, &rc);
                POINT p{ 0, 0 }; ClientToScreen(game, &p);
                int w = rc.right, h = rc.bottom;
                SetWindowPos(overlay, HWND_TOPMOST, p.x, p.y, w, h, SWP_NOACTIVATE);

                HDC screen = GetDC(overlay);
                HDC mem = CreateCompatibleDC(screen);
                HBITMAP bmp = CreateCompatibleBitmap(screen, w, h);
                HGDIOBJ old = SelectObject(mem, bmp);
                RECT all{ 0, 0, w, h };
                FillRect(mem, &all, (HBRUSH)GetStockObject(BLACK_BRUSH));
                draw(mem, w, h);
                BitBlt(screen, 0, 0, w, h, mem, 0, 0, SRCCOPY);
                SelectObject(mem, old);
                DeleteObject(bmp);
                DeleteDC(mem);
                ReleaseDC(overlay, screen);
            }
        }
        Sleep(2);
    }
    DestroyWindow(overlay);
    UnregisterClassW(L"SaadOverlay", g_module);
    FreeLibraryAndExitThread(g_module, 0);
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = module;
        DisableThreadLibraryCalls(module);
        HANDLE t = CreateThread(nullptr, 0, run, nullptr, 0, nullptr);
        if (t) CloseHandle(t);
    }
    return TRUE;
}
