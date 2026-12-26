// Saad Client v2 - ClickGUI + HUD mods for Minecraft Bedrock (Windows x64)
#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <deque>
#include <string>
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")

enum { KEYS, CPS, CLOCK, SESSION, BATTERY, WATCH, CROSS, SPRINT, RAINBOW, COUNT };
struct Mod { const wchar_t* name; const wchar_t* info; bool on; int x, y, w, h; };
static Mod mods[COUNT] = {
    { L"Keystrokes",  L"WASD, mouse, space",  true,  16, 300, 144, 160 },
    { L"CPS",         L"Clicks per second",   true,  16,  60, 144,  30 },
    { L"Clock",       L"Real time",           true,  16,  96, 144,  30 },
    { L"Session",     L"Time played",         true,  16, 132, 144,  30 },
    { L"Battery",     L"Laptop battery",      false, 16, 168, 144,  30 },
    { L"Stopwatch",   L"F7 start / stop",     false, 16, 204, 144,  30 },
    { L"Crosshair",   L"Custom crosshair",    false,  0,   0,   0,   0 },
    { L"Auto Sprint", L"Holds Ctrl with W",   false,  0,   0,   0,   0 },
    { L"Rainbow",     L"Colour cycling",      false,  0,   0,   0,   0 },
};

static HMODULE g_module;
static HWND g_overlay, g_game;
static bool menu = false, quit = false;
static int drag = -1, winW = 800, winH = 600;
static POINT grab;
static HFONT fBig, fNormal, fSmall;
static std::deque<ULONGLONG> lc, rc;
static ULONGLONG g_start, watchStart, watchTotal;
static bool watchRunning = false, sprinting = false;

static const COLORREF BG = RGB(16, 16, 22), CARD = RGB(30, 30, 40),
                      WHITE = RGB(240, 240, 248), GREY = RGB(140, 140, 160);

static COLORREF accent() {
    if (!mods[RAINBOW].on) return RGB(140, 100, 255);
    int h = (int)((GetTickCount64() / 8) % 768), s = h % 256;
    if (h < 256) return RGB(255 - s, s, 120);
    if (h < 512) return RGB(60, 255 - s, 120 + s / 2);
    return RGB(s, 60, 250 - s / 2);
}

static RECT menuRect() {
    int x = winW / 2 - 260, y = winH / 2 - 185;
    return { x, y, x + 520, y + 370 };
}
static RECT cardRect(int i) {
    RECT m = menuRect();
    int x = m.left + 16 + (i % 3) * 166, y = m.top + 64 + (i / 3) * 86;
    return { x, y, x + 156, y + 76 };
}
static RECT ejectRect() {
    RECT m = menuRect();
    return { m.right - 96, m.top + 16, m.right - 16, m.top + 44 };
}

static void round(HDC dc, RECT r, COLORREF c, int rad) {
    HBRUSH b = CreateSolidBrush(c);
    HPEN p = CreatePen(PS_SOLID, 1, c);
    HGDIOBJ ob = SelectObject(dc, b), op = SelectObject(dc, p);
    RoundRect(dc, r.left, r.top, r.right, r.bottom, rad, rad);
    SelectObject(dc, ob); SelectObject(dc, op);
    DeleteObject(b); DeleteObject(p);
}
static void text(HDC dc, RECT r, const std::wstring& s, COLORREF c, HFONT f, UINT align = DT_CENTER) {
    SelectObject(dc, f);
    SetTextColor(dc, c);
    DrawTextW(dc, s.c_str(), -1, &r, align | DT_VCENTER | DT_SINGLELINE);
}
static void chip(HDC dc, int i, const std::wstring& s) {
    Mod& m = mods[i];
    RECT r{ m.x, m.y, m.x + m.w, m.y + m.h };
    round(dc, r, BG, 12);
    round(dc, { r.left + 6, r.top + 8, r.left + 10, r.bottom - 8 }, accent(), 4);
    text(dc, r, s, WHITE, fNormal);
}
static void key(HDC dc, int x, int y, int w, int h, const wchar_t* s, bool down) {
    RECT r{ x, y, x + w, y + h };
    round(dc, r, down ? accent() : BG, 10);
    text(dc, r, s, WHITE, fNormal);
}
static std::wstring mmss(ULONGLONG ms) {
    wchar_t b[32];
    swprintf(b, 32, L"%02llu:%02llu", ms / 60000, ms / 1000 % 60);
    return b;
}

static void draw(HDC dc) {
    ULONGLONG now = GetTickCount64();
    SetBkMode(dc, TRANSPARENT);
    RECT tag{ 16, 14, 160, 48 };
    round(dc, tag, BG, 14);
    text(dc, tag, L"SAAD CLIENT", accent(), fBig);

    if (mods[CPS].on) chip(dc, CPS, std::to_wstring(lc.size()) + L" | " + std::to_wstring(rc.size()) + L" CPS");
    if (mods[CLOCK].on) {
        SYSTEMTIME t; GetLocalTime(&t);
        wchar_t b[16]; swprintf(b, 16, L"%02d:%02d", t.wHour, t.wMinute);
        chip(dc, CLOCK, b);
    }
    if (mods[SESSION].on) chip(dc, SESSION, L"Played " + mmss(now - g_start));
    if (mods[BATTERY].on) {
        SYSTEM_POWER_STATUS p{}; GetSystemPowerStatus(&p);
        chip(dc, BATTERY, p.BatteryLifePercent > 100 ? L"No battery" :
             L"Battery " + std::to_wstring(p.BatteryLifePercent) + L"%");
    }
    if (mods[WATCH].on)
        chip(dc, WATCH, L"Timer " + mmss(watchTotal + (watchRunning ? now - watchStart : 0)));
    if (mods[KEYS].on) {
        int x = mods[KEYS].x, y = mods[KEYS].y;
        auto d = [](int vk) { return !menu && (GetAsyncKeyState(vk) & 0x8000) != 0; };
        key(dc, x + 49, y, 46, 46, L"W", d('W'));
        key(dc, x, y + 49, 46, 46, L"A", d('A'));
        key(dc, x + 49, y + 49, 46, 46, L"S", d('S'));
        key(dc, x + 98, y + 49, 46, 46, L"D", d('D'));
        key(dc, x, y + 98, 70, 34, L"LMB", d(VK_LBUTTON));
        key(dc, x + 74, y + 98, 70, 34, L"RMB", d(VK_RBUTTON));
        key(dc, x, y + 135, 144, 25, L"SPACE", d(VK_SPACE));
    }
    if (mods[CROSS].on && !menu) {
        int cx = winW / 2, cy = winH / 2;
        round(dc, { cx - 9, cy - 1, cx - 3, cy + 1 }, accent(), 1);
        round(dc, { cx + 3, cy - 1, cx + 9, cy + 1 }, accent(), 1);
        round(dc, { cx - 1, cy - 9, cx + 1, cy - 3 }, accent(), 1);
        round(dc, { cx - 1, cy + 3, cx + 1, cy + 9 }, accent(), 1);
    }
    if (!menu) return;

    RECT m = menuRect();
    round(dc, m, BG, 22);
    text(dc, { m.left + 20, m.top + 12, m.left + 300, m.top + 48 }, L"SAAD CLIENT", accent(), fBig, DT_LEFT);
    round(dc, ejectRect(), RGB(190, 60, 80), 10);
    text(dc, ejectRect(), L"Eject", WHITE, fNormal);
    for (int i = 0; i < COUNT; i++) {
        RECT r = cardRect(i);
        round(dc, r, CARD, 14);
        text(dc, { r.left, r.top + 6, r.right, r.top + 28 }, mods[i].name, WHITE, fNormal);
        text(dc, { r.left, r.top + 26, r.right, r.top + 44 }, mods[i].info, GREY, fSmall);
        RECT b{ r.left + 12, r.bottom - 28, r.right - 12, r.bottom - 8 };
        round(dc, b, mods[i].on ? accent() : RGB(55, 55, 70), 10);
        text(dc, b, mods[i].on ? L"ON" : L"OFF", WHITE, fSmall);
    }
    text(dc, { m.left, m.bottom - 34, m.right, m.bottom - 10 },
         L"Drag HUD boxes to move them.  Right Shift to close.", GREY, fSmall);
}

static void sprintKey(bool hold) {
    if (hold == sprinting) return;
    sprinting = hold;
    INPUT in{};
    in.type = INPUT_KEYBOARD;
    in.ki.wVk = VK_LCONTROL;
    in.ki.wScan = (WORD)MapVirtualKeyW(VK_LCONTROL, MAPVK_VK_TO_VSC);
    in.ki.dwFlags = hold ? 0 : KEYEVENTF_KEYUP;
    SendInput(1, &in, sizeof(in));
}

static void setMenu(bool open) {
    menu = open;
    drag = -1;
    LONG_PTR ex = GetWindowLongPtrW(g_overlay, GWL_EXSTYLE);
    LONG_PTR pass = WS_EX_TRANSPARENT | WS_EX_NOACTIVATE;
    SetWindowLongPtrW(g_overlay, GWL_EXSTYLE, open ? (ex & ~pass) : (ex | pass));
    if (open) { sprintKey(false); ClipCursor(nullptr); SetForegroundWindow(g_overlay); }
    else if (g_game) SetForegroundWindow(g_game);
}

static LRESULT CALLBACK proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    POINT p{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
    if (msg == WM_LBUTTONDOWN && menu) {
        RECT e = ejectRect(), m = menuRect();
        if (PtInRect(&e, p)) { quit = true; return 0; }
        for (int i = 0; i < COUNT; i++) {
            RECT r = cardRect(i);
            if (PtInRect(&r, p)) { mods[i].on = !mods[i].on; return 0; }
        }
        if (PtInRect(&m, p)) return 0;
        for (int i = 0; i < COUNT; i++) {
            RECT r{ mods[i].x, mods[i].y, mods[i].x + mods[i].w, mods[i].y + mods[i].h };
            if (mods[i].on && PtInRect(&r, p)) {
                drag = i; grab = { p.x - r.left, p.y - r.top }; SetCapture(h); break;
            }
        }
        return 0;
    }
    if (msg == WM_MOUSEMOVE && drag >= 0) { mods[drag].x = p.x - grab.x; mods[drag].y = p.y - grab.y; return 0; }
    if (msg == WM_LBUTTONUP && drag >= 0) { drag = -1; ReleaseCapture(); return 0; }
    return DefWindowProcW(h, msg, wp, lp);
}

static BOOL CALLBACK findProc(HWND h, LPARAM out) {
    DWORD pid; GetWindowThreadProcessId(h, &pid);
    RECT r; GetClientRect(h, &r);
    if (pid == GetCurrentProcessId() && h != g_overlay && IsWindowVisible(h) && r.right > 300) {
        *(HWND*)out = h;
        return FALSE;
    }
    return TRUE;
}

static bool pressed(int vk) {
    static bool was[256];
    bool now = (GetAsyncKeyState(vk) & 0x8000) != 0, hit = now && !was[vk];
    was[vk] = now;
    return hit;
}

static HFONT font(int size, int weight) {
    return CreateFontW(-size, 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                       CLEARTYPE_QUALITY, 0, L"Segoe UI");
}

static DWORD WINAPI run(LPVOID) {
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    g_start = GetTickCount64();
    fBig = font(20, FW_BOLD); fNormal = font(16, FW_SEMIBOLD); fSmall = font(12, FW_NORMAL);

    WNDCLASSW wc{};
    wc.lpfnWndProc = proc;
    wc.hInstance = g_module;
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    wc.lpszClassName = L"SaadOverlay2";
    RegisterClassW(&wc);
    g_overlay = CreateWindowExW(
        WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
        wc.lpszClassName, L"Saad Client", WS_POPUP, 0, 0, 100, 100, nullptr, nullptr, g_module, nullptr);
    SetLayeredWindowAttributes(g_overlay, RGB(0, 0, 0), 0, LWA_COLORKEY);

    ULONGLONG lastDraw = 0;
    while (g_overlay && !quit) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);

        g_game = nullptr;
        EnumWindows(findProc, (LPARAM)&g_game);
        HWND fg = GetForegroundWindow();
        bool focused = g_game && (fg == g_game || fg == g_overlay);
        ULONGLONG now = GetTickCount64();

        bool l = pressed(VK_LBUTTON), r = pressed(VK_RBUTTON);
        bool shift = pressed(VK_RSHIFT), f7 = pressed(VK_F7);
        if (focused && shift) setMenu(!menu);
        if (focused && !menu) {
            if (l) lc.push_back(now);
            if (r) rc.push_back(now);
            if (f7 && mods[WATCH].on) {
                if (watchRunning) watchTotal += now - watchStart; else watchStart = now;
                watchRunning = !watchRunning;
            }
        }
        while (!lc.empty() && now - lc.front() > 1000) lc.pop_front();
        while (!rc.empty() && now - rc.front() > 1000) rc.pop_front();
        sprintKey(focused && !menu && mods[SPRINT].on && (GetAsyncKeyState('W') & 0x8000));

        if (now - lastDraw >= 16) {
            lastDraw = now;
            ShowWindow(g_overlay, focused ? SW_SHOWNA : SW_HIDE);
            if (focused) {
                RECT c; GetClientRect(g_game, &c);
                POINT o{ 0, 0 }; ClientToScreen(g_game, &o);
                winW = c.right; winH = c.bottom;
                SetWindowPos(g_overlay, HWND_TOPMOST, o.x, o.y, winW, winH, SWP_NOACTIVATE);
                HDC screen = GetDC(g_overlay), mem = CreateCompatibleDC(screen);
                HBITMAP bmp = CreateCompatibleBitmap(screen, winW, winH);
                HGDIOBJ old = SelectObject(mem, bmp);
                RECT all{ 0, 0, winW, winH };
                FillRect(mem, &all, (HBRUSH)GetStockObject(BLACK_BRUSH));
                draw(mem);
                BitBlt(screen, 0, 0, winW, winH, mem, 0, 0, SRCCOPY);
                SelectObject(mem, old);
                DeleteObject(bmp); DeleteDC(mem); ReleaseDC(g_overlay, screen);
            }
        }
        Sleep(2);
    }
    sprintKey(false);
    DestroyWindow(g_overlay);
    UnregisterClassW(L"SaadOverlay2", g_module);
    DeleteObject(fBig); DeleteObject(fNormal); DeleteObject(fSmall);
    if (g_game) SetForegroundWindow(g_game);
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
