// Saad Client v3 - smooth HUD, ClickGUI, HUD editor (Windows x64)
#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <windowsx.h>
#include <magnification.h>
#include <algorithm>
namespace Gdiplus { using std::min; using std::max; }
#include <objidl.h>
#include <gdiplus.h>
#include <atomic>
#include <cstdio>
#include <deque>
#include <string>
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "magnification.lib")
using namespace Gdiplus;

enum { KEYS, CPS, CLOCK, TODAY, SESSION, BATTERY, RAM, PING, WATCH, TOTAL, MARK,
       CROSS, STYLE, SERVER, SPRINT, SNEAK, ZOOM, RAINBOW, COUNT };
struct Mod { const wchar_t* name; bool on; int x, y, w, h; };
static Mod m_[COUNT] = {
 {L"Keystrokes",1,16,340,150,164},{L"CPS",1,16,64,150,30},{L"Clock",1,16,100,150,30},
 {L"Date",0,16,136,150,30},{L"Session",1,16,172,150,30},{L"Battery",0,16,208,150,30},
 {L"RAM",0,16,244,150,30},{L"Ping",0,16,280,150,30},{L"Stopwatch (F7)",0,180,64,150,30},
 {L"Click total",0,180,100,150,30},{L"Watermark",1,16,16,150,38},
 {L"Crosshair",0},{L"Cross style",1},{L"Ping server",1},
 {L"Auto Sprint",0},{L"Toggle Sneak (F8)",0},{L"Zoom (hold C)",0},{L"Rainbow",0}};

static const char* HOSTS[] = {"geo.hivebedrock.network","mco.cubecraft.net","play.nethergames.org"};
static const wchar_t* HNAMES[] = {L"Hive", L"CubeCraft", L"NetherGames"};
static std::atomic<int> server{0}, ping{-1};
static std::atomic<bool> quit{false}, wantPing{false};
static int style = 0, W = 800, H = 600, drag = -1, screenState = 0; // 0 game, 1 menu, 2 edit
static HMODULE g_module;
static HWND overlay, game;
static POINT grab;
static std::deque<ULONGLONG> lc, rc;
static ULONGLONG start, watchStart, watchSum, totalClicks;
static bool watching, sprinting, sneaking, sneakOn;
static float zoom = 1.0f;

static DWORD WINAPI pinger(LPVOID) {          // Bedrock (RakNet) unconnected ping
    WSADATA w; WSAStartup(MAKEWORD(2, 2), &w);
    while (!quit) {
        int result = -1;
        addrinfo hint{}, *a = nullptr;
        hint.ai_family = AF_INET; hint.ai_socktype = SOCK_DGRAM;
        if (wantPing && getaddrinfo(HOSTS[server], "19132", &hint, &a) == 0) {
            SOCKET s = socket(AF_INET, SOCK_DGRAM, 0);
            DWORD timeout = 1500;
            setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (char*)&timeout, sizeof(timeout));
            unsigned char p[33] = {1,0,0,0,0,0,0,0,0,
                0x00,0xff,0xff,0x00,0xfe,0xfe,0xfe,0xfe,0xfd,0xfd,0xfd,0xfd,0x12,0x34,0x56,0x78};
            char reply[1500];
            ULONGLONG t = GetTickCount64();
            connect(s, a->ai_addr, (int)a->ai_addrlen);
            send(s, (char*)p, sizeof(p), 0);
            if (recv(s, reply, sizeof(reply), 0) > 0) result = (int)(GetTickCount64() - t);
            closesocket(s); freeaddrinfo(a);
        }
        ping = result;
        for (int i = 0; i < 20 && !quit; i++) Sleep(100);
    }
    WSACleanup();
    return 0;
}

static Color accent(int alpha = 255) {
    if (!m_[RAINBOW].on) return Color(alpha, 140, 100, 255);
    int h = (int)((GetTickCount64() / 8) % 768), s = h % 256;
    if (h < 256) return Color(alpha, 255 - s, s, 140);
    if (h < 512) return Color(alpha, s / 2, 255 - s, 140 + s / 3);
    return Color(alpha, 128 + s / 2, s / 3, 225 - s / 3);
}
static void box(Graphics& g, RectF r, Color c, float rad = 10) {
    GraphicsPath p; float d = rad * 2;
    p.AddArc(r.X, r.Y, d, d, 180, 90);
    p.AddArc(r.GetRight() - d, r.Y, d, d, 270, 90);
    p.AddArc(r.GetRight() - d, r.GetBottom() - d, d, d, 0, 90);
    p.AddArc(r.X, r.GetBottom() - d, d, d, 90, 90);
    p.CloseFigure();
    SolidBrush b(c); g.FillPath(&b, &p);
}
static void text(Graphics& g, const std::wstring& s, RectF r, float size = 13, Color c = Color(245, 245, 250)) {
    Font f(L"Segoe UI", size, FontStyleBold, UnitPixel);
    StringFormat sf; sf.SetAlignment(StringAlignmentCenter); sf.SetLineAlignment(StringAlignmentCenter);
    SolidBrush b(c); g.DrawString(s.c_str(), -1, &f, r, &sf, &b);
}
static std::wstring mmss(ULONGLONG ms) {
    wchar_t b[32]; swprintf(b, 32, L"%02llu:%02llu", ms / 60000, ms / 1000 % 60); return b;
}
static RectF hudRect(int i) { return RectF((REAL)m_[i].x, (REAL)m_[i].y, (REAL)m_[i].w, (REAL)m_[i].h); }
static RectF menuRect() { return RectF(W / 2 - 300.0f, H / 2 - 190.0f, 600, 380); }
static RectF card(int i) {
    RectF m = menuRect();
    return RectF(m.X + 16 + (i % 4) * 143, m.Y + 64 + (i / 4) * 62, 135, 54);
}
static RectF editButton() { RectF m = menuRect(); return RectF(m.X + 380, m.Y + 16, 110, 32); }
static RectF ejectButton() { RectF m = menuRect(); return RectF(m.X + 500, m.Y + 16, 84, 32); }
static RectF doneButton() { return RectF(W / 2 - 70.0f, 20, 140, 36); }

static std::wstring value(int i) {
    ULONGLONG now = GetTickCount64(); SYSTEMTIME t; GetLocalTime(&t); wchar_t b[64];
    switch (i) {
    case CPS: return std::to_wstring(lc.size()) + L" | " + std::to_wstring(rc.size()) + L" CPS";
    case CLOCK: swprintf(b, 64, L"%02d:%02d", t.wHour, t.wMinute); return b;
    case TODAY: swprintf(b, 64, L"%02d/%02d/%d", t.wDay, t.wMonth, t.wYear); return b;
    case SESSION: return L"Played " + mmss(now - start);
    case BATTERY: { SYSTEM_POWER_STATUS p{}; GetSystemPowerStatus(&p);
        return p.BatteryLifePercent > 100 ? L"No battery" : L"Battery " + std::to_wstring(p.BatteryLifePercent) + L"%"; }
    case RAM: { MEMORYSTATUSEX s{sizeof(s)}; GlobalMemoryStatusEx(&s); return L"RAM " + std::to_wstring(s.dwMemoryLoad) + L"%"; }
    case PING: return std::wstring(HNAMES[server]) + L" " + (ping < 0 ? L"--" : std::to_wstring(ping.load()) + L" ms");
    case WATCH: return L"Timer " + mmss(watchSum + (watching ? now - watchStart : 0));
    case TOTAL: return std::to_wstring(totalClicks) + L" clicks";
    default: return L"SAAD CLIENT";
    }
}

static void draw(Graphics& g) {
    for (int i = KEYS; i <= MARK; i++) {
        if (!m_[i].on) continue;
        RectF r = hudRect(i);
        if (screenState == 2) box(g, RectF(r.X - 3, r.Y - 3, r.Width + 6, r.Height + 6), accent(150), 12);
        if (i == KEYS) {
            auto key = [&](float x, float y, float w, float h, const wchar_t* s, int vk) {
                bool d = screenState == 0 && (GetAsyncKeyState(vk) & 0x8000);
                RectF k(r.X + x, r.Y + y, w, h);
                box(g, k, d ? accent(230) : Color(150, 12, 12, 18), 8);
                text(g, s, k);
            };
            key(52, 0, 46, 46, L"W", 'W'); key(0, 50, 46, 46, L"A", 'A');
            key(52, 50, 46, 46, L"S", 'S'); key(104, 50, 46, 46, L"D", 'D');
            key(0, 100, 73, 34, L"LMB", VK_LBUTTON); key(77, 100, 73, 34, L"RMB", VK_RBUTTON);
            key(0, 138, 150, 26, L"SPACE", VK_SPACE);
        } else {
            box(g, r, Color(150, 12, 12, 18));
            box(g, RectF(r.X + 6, r.Y + 8, 3, r.Height - 16), accent(), 1.5f);
            text(g, value(i), r, i == MARK ? 17.0f : 13.0f, i == MARK ? accent() : Color(245, 245, 250));
        }
    }
    if (m_[CROSS].on && screenState == 0) {
        Pen p(accent(), 2); float x = W / 2.0f, y = H / 2.0f;
        if (style == 0) { g.DrawLine(&p, x - 9, y, x - 3, y); g.DrawLine(&p, x + 3, y, x + 9, y);
                          g.DrawLine(&p, x, y - 9, x, y - 3); g.DrawLine(&p, x, y + 3, x, y + 9); }
        else if (style == 1) { SolidBrush b(accent()); g.FillEllipse(&b, x - 3, y - 3, 6.0f, 6.0f); }
        else g.DrawEllipse(&p, x - 7, y - 7, 14.0f, 14.0f);
    }
    if (screenState == 2) {
        box(g, doneButton(), accent()); text(g, L"DONE", doneButton(), 15);
        text(g, L"Drag the boxes to move them", RectF(W / 2 - 150.0f, 60, 300, 24));
    }
    if (screenState != 1) return;
    RectF m = menuRect();
    box(g, m, Color(235, 14, 14, 20), 18);
    text(g, L"SAAD CLIENT", RectF(m.X + 16, m.Y + 14, 170, 36), 21, accent());
    box(g, editButton(), accent()); text(g, L"Edit HUD", editButton());
    box(g, ejectButton(), Color(255, 190, 60, 80)); text(g, L"Eject", ejectButton());
    const wchar_t* styles[] = {L"Cross", L"Dot", L"Circle"};
    for (int i = 0; i < COUNT; i++) {
        RectF r = card(i); bool pick = i == STYLE || i == SERVER, on = m_[i].on;
        box(g, r, on && !pick ? accent(90) : Color(255, 30, 30, 42));
        text(g, m_[i].name, RectF(r.X, r.Y + 5, r.Width, 22));
        std::wstring s = i == STYLE ? styles[style] : i == SERVER ? HNAMES[server] : on ? L"ON" : L"OFF";
        text(g, s, RectF(r.X, r.Y + 28, r.Width, 20), 11, on ? Color(255, 215, 200, 255) : Color(255, 130, 130, 150));
    }
}

static void render(int ox, int oy) {
    HDC screen = GetDC(nullptr), mem = CreateCompatibleDC(screen);
    BITMAPINFO bi{}; bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = W; bi.bmiHeader.biHeight = -H;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(screen, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    HGDIOBJ old = SelectObject(mem, bmp);
    {
        Bitmap surface(W, H, W * 4, PixelFormat32bppPARGB, (BYTE*)bits);
        Graphics g(&surface);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        if (screenState) g.Clear(Color(90, 0, 0, 0));
        draw(g);
    }
    POINT dst{ox, oy}, src{0, 0}; SIZE size{W, H};
    BLENDFUNCTION bf{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    UpdateLayeredWindow(overlay, screen, &dst, &size, mem, &src, 0, &bf, ULW_ALPHA);
    SelectObject(mem, old); DeleteObject(bmp); DeleteDC(mem); ReleaseDC(nullptr, screen);
}

static void holdKey(WORD vk, bool hold, bool& state) {
    if (hold == state) return;
    state = hold;
    INPUT in{}; in.type = INPUT_KEYBOARD; in.ki.wVk = vk;
    in.ki.wScan = (WORD)MapVirtualKeyW(vk, MAPVK_VK_TO_VSC);
    in.ki.dwFlags = hold ? 0 : KEYEVENTF_KEYUP;
    SendInput(1, &in, sizeof(in));
}
static void settings(bool save) {
    wchar_t path[MAX_PATH]; GetTempPathW(MAX_PATH, path); wcscat_s(path, L"saadclient.cfg");
    FILE* f = nullptr;
    if (_wfopen_s(&f, path, save ? L"w" : L"r") || !f) return;
    for (int i = 0; i < COUNT; i++) {
        int on = m_[i].on, x = m_[i].x, y = m_[i].y;
        if (save) fprintf(f, "%d %d %d\n", on, x, y);
        else if (fscanf_s(f, "%d %d %d", &on, &x, &y) == 3) { m_[i].on = on != 0; m_[i].x = x; m_[i].y = y; }
    }
    if (save) fprintf(f, "%d %d\n", style, server.load());
    else { int a = 0, b = 0; if (fscanf_s(f, "%d %d", &a, &b) == 2) { style = a % 3; server = b % 3; } }
    fclose(f);
}
static void setScreen(int s) {
    screenState = s; drag = -1;
    LONG_PTR ex = GetWindowLongPtrW(overlay, GWL_EXSTYLE), pass = WS_EX_TRANSPARENT | WS_EX_NOACTIVATE;
    SetWindowLongPtrW(overlay, GWL_EXSTYLE, s ? (ex & ~pass) : (ex | pass));
    if (s) { ClipCursor(nullptr); SetForegroundWindow(overlay); }
    else { settings(true); if (game) SetForegroundWindow(game); }
}

static LRESULT CALLBACK proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    int px = GET_X_LPARAM(lp), py = GET_Y_LPARAM(lp);
    PointF p((REAL)px, (REAL)py);
    if (msg == WM_LBUTTONDOWN && screenState == 1) {
        if (editButton().Contains(p)) setScreen(2);
        else if (ejectButton().Contains(p)) quit = true;
        else for (int i = 0; i < COUNT; i++) if (card(i).Contains(p)) {
            if (i == STYLE) style = (style + 1) % 3;
            else if (i == SERVER) { server = (server + 1) % 3; ping = -1; }
            else m_[i].on = !m_[i].on;
        }
        return 0;
    }
    if (msg == WM_LBUTTONDOWN && screenState == 2) {
        if (doneButton().Contains(p)) { setScreen(1); settings(true); return 0; }
        for (int i = KEYS; i <= MARK; i++)
            if (m_[i].on && hudRect(i).Contains(p)) {
                drag = i; grab = {px - m_[i].x, py - m_[i].y}; SetCapture(h); break;
            }
        return 0;
    }
    if (msg == WM_MOUSEMOVE && drag >= 0) { m_[drag].x = px - grab.x; m_[drag].y = py - grab.y; return 0; }
    if (msg == WM_LBUTTONUP && drag >= 0) { drag = -1; ReleaseCapture(); return 0; }
    return DefWindowProcW(h, msg, wp, lp);
}

static BOOL CALLBACK findProc(HWND h, LPARAM) {
    DWORD pid; GetWindowThreadProcessId(h, &pid);
    RECT r; GetClientRect(h, &r);
    if (pid == GetCurrentProcessId() && h != overlay && IsWindowVisible(h) && r.right > 300) { game = h; return FALSE; }
    return TRUE;
}
static bool pressed(int vk) {
    static bool was[256];
    bool now = (GetAsyncKeyState(vk) & 0x8000) != 0, hit = now && !was[vk];
    was[vk] = now; return hit;
}

static DWORD WINAPI run(LPVOID) {
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    ULONG_PTR token; GdiplusStartupInput input; GdiplusStartup(&token, &input, nullptr);
    bool mag = MagInitialize() != FALSE;
    start = GetTickCount64(); settings(false);
    HANDLE net = CreateThread(nullptr, 0, pinger, nullptr, 0, nullptr);
    WNDCLASSW wc{}; wc.lpfnWndProc = proc; wc.hInstance = g_module;
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512)); wc.lpszClassName = L"SaadOverlay3";
    RegisterClassW(&wc);
    overlay = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
        wc.lpszClassName, L"Saad Client", WS_POPUP, 0, 0, 100, 100, nullptr, nullptr, g_module, nullptr);
    ULONGLONG last = 0;
    while (overlay && !quit) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
        game = nullptr; EnumWindows(findProc, 0);
        HWND fg = GetForegroundWindow();
        bool focused = game && (fg == game || fg == overlay), playing = focused && !screenState;
        ULONGLONG now = GetTickCount64();
        bool l = pressed(VK_LBUTTON), r = pressed(VK_RBUTTON), sh = pressed(VK_RSHIFT),
             f7 = pressed(VK_F7), f8 = pressed(VK_F8);
        if (focused && sh) setScreen(screenState ? 0 : 1);
        if (playing) {
            if (l) { lc.push_back(now); totalClicks++; }
            if (r) { rc.push_back(now); totalClicks++; }
            if (f7) { if (watching) watchSum += now - watchStart; else watchStart = now; watching = !watching; }
            if (f8) sneakOn = !sneakOn;
        }
        while (!lc.empty() && now - lc.front() > 1000) lc.pop_front();
        while (!rc.empty() && now - rc.front() > 1000) rc.pop_front();
        wantPing = m_[PING].on;
        holdKey(VK_LCONTROL, playing && m_[SPRINT].on && (GetAsyncKeyState('W') & 0x8000), sprinting);
        holdKey(VK_LSHIFT, playing && m_[SNEAK].on && sneakOn, sneaking);
        if (now - last >= 16) {
            last = now;
            RECT c{}; POINT o{0, 0};
            if (game) { GetClientRect(game, &c); ClientToScreen(game, &o); W = c.right; H = c.bottom; }
            float target = (playing && m_[ZOOM].on && (GetAsyncKeyState('C') & 0x8000)) ? 3.0f : 1.0f;
            if (mag && zoom != target) {
                zoom += (target - zoom) * 0.35f;
                if (zoom < 1.01f) zoom = 1.0f;
                int sw = GetSystemMetrics(SM_CXSCREEN), sh2 = GetSystemMetrics(SM_CYSCREEN);
                MagSetFullscreenTransform(zoom, (int)(o.x + W / 2 - sw / (2 * zoom)),
                                                (int)(o.y + H / 2 - sh2 / (2 * zoom)));
            }
            ShowWindow(overlay, focused ? SW_SHOWNA : SW_HIDE);
            if (focused && W > 0 && H > 0) render(o.x, o.y);
        }
        Sleep(2);
    }
    quit = true;
    holdKey(VK_LCONTROL, false, sprinting); holdKey(VK_LSHIFT, false, sneaking);
    settings(true);
    if (mag) { MagSetFullscreenTransform(1.0f, 0, 0); MagUninitialize(); }
    if (net) { WaitForSingleObject(net, INFINITE); CloseHandle(net); }
    DestroyWindow(overlay); UnregisterClassW(wc.lpszClassName, g_module);
    GdiplusShutdown(token);
    if (game) SetForegroundWindow(game);
    FreeLibraryAndExitThread(g_module, 0);
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = module; DisableThreadLibraryCalls(module);
        HANDLE t = CreateThread(nullptr, 0, run, nullptr, 0, nullptr);
        if (t) CloseHandle(t);
    }
    return TRUE;
}
