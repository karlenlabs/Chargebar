#include "flyout.h"

#include "i18n.h"
#include "personal_profile.h"
#include "shapes.h"

#include <algorithm>
#include <cmath>
#include <ctime>

namespace {

constexpr wchar_t kClass[] = L"BatteryHubPersonalFlyout";
constexpr UINT_PTR kShowTimer = 1;
constexpr int kShowMs = 160;
constexpr int kWidth = 420, kRowH = 60, kPad = 6, kFooterH = 48;  // in 96-DPI pixels
constexpr wchar_t kRefreshGlyph = 0xE72C, kSettingsGlyph = 0xE713;

HWND g_wnd, g_owner;
UINT g_msg;
HINSTANCE g_inst;
bool g_light;
int g_dpi = 96;
std::vector<FlyoutRow> g_rows;
int g_hover = -1;  // row index, or kHoverRefresh / kHoverSettings
constexpr int kHoverRefresh = 1000, kHoverSettings = 1001;
ULONGLONG g_hiddenAt = 0, g_shownAt = 0;
int g_finalY = 0;

int S(int v) { return MulDiv(v, g_dpi, 96); }

struct Palette {
    shapes::Color bg, text, muted, hover, line, track, green, orange, red, blue, gray;
};
Palette P() {
    if (g_light)
        return { { 249, 249, 249 }, { 27, 27, 27 }, { 96, 96, 96 }, { 0, 0, 0 }, { 229, 229, 229 }, { 0, 0, 0 },
                 { 16, 124, 16 }, { 202, 110, 0 }, { 196, 30, 40 }, { 0, 120, 212 }, { 120, 120, 120 } };
    return { { 44, 44, 44 }, { 255, 255, 255 }, { 170, 170, 170 }, { 255, 255, 255 }, { 61, 61, 61 }, { 255, 255, 255 },
             { 108, 203, 95 }, { 255, 160, 40 }, { 255, 90, 90 }, { 96, 205, 255 }, { 150, 150, 150 } };
}

COLORREF Ref(shapes::Color c) { return RGB(c.r, c.g, c.b); }

// Same colors as the widget's level bar.
shapes::Color LevelColor(const FlyoutRow& r) {
    Palette p = P();
    if (r.asleep || r.offline) return p.gray;
    if (r.charging && !r.full) return p.blue;
    if (r.full) return p.green;
    if (r.low) return p.red;
    if (r.percent >= 0 && r.percent <= 30) return p.orange;
    if (r.hasAccent) return { r.accentR, r.accentG, r.accentB };
    return p.green;
}

bool AnimationsOn() {
    BOOL on = TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &on, 0);
    return on != FALSE;
}

HFONT Font(int px, int weight, const wchar_t* face, const wchar_t* fallback) {
    for (const wchar_t* f : { face, fallback }) {
        HFONT h = CreateFontW(-px, 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                              CLEARTYPE_QUALITY, DEFAULT_PITCH, f);
        if (f == fallback) return h;
        HDC dc = CreateCompatibleDC(nullptr);
        HGDIOBJ o = SelectObject(dc, h);
        wchar_t got[LF_FACESIZE] = {};
        GetTextFaceW(dc, LF_FACESIZE, got);
        SelectObject(dc, o);
        DeleteDC(dc);
        if (!_wcsicmp(got, f)) return h;
        DeleteObject(h);
    }
    return nullptr;
}

int ContentHeight() { return S(kPad) * 2 + S(kRowH) * (int)std::max<size_t>(1, g_rows.size()) + S(kFooterH); }

RECT RowRect(int i, int w) {
    int top = S(kPad) + i * S(kRowH);
    return { S(kPad), top, w - S(kPad), top + S(kRowH) };
}
RECT FooterButton(bool settings, int w, int h) {
    int top = h - S(kFooterH) + S(8), bottom = h - S(8), half = (w - S(kPad) * 2) / 2;
    return settings ? RECT{ S(kPad) + half, top, w - S(kPad), bottom } : RECT{ S(kPad), top, S(kPad) + half, bottom };
}

int HitTest(POINT pt, int w, int h) {
    for (int i = 0; i < (int)g_rows.size(); i++) {
        RECT r = RowRect(i, w);
        if (PtInRect(&r, pt)) return i;
    }
    for (bool settings : { false, true }) {
        RECT r = FooterButton(settings, w, h);
        if (PtInRect(&r, pt)) return settings ? kHoverSettings : kHoverRefresh;
    }
    return -1;
}

struct Pixels {
    DWORD* px;
    int w, h;
    void Blend(int x, int y, shapes::Color c, int a) {
        if (x < 0 || y < 0 || x >= w || y >= h || a <= 0) return;
        a = std::min(a, 255);
        DWORD& d = px[y * w + x];
        int dr = (d >> 16) & 255, dg = (d >> 8) & 255, db = d & 255;
        dr += (c.r - dr) * a / 255;
        dg += (c.g - dg) * a / 255;
        db += (c.b - db) * a / 255;
        d = 0xFF000000 | (dr << 16) | (dg << 8) | db;
    }
    void RoundRect(RECT r, int radius, shapes::Color c, int a) {
        for (int y = r.top; y < r.bottom; y++)
            for (int x = r.left; x < r.right; x++) {
                int dx = x < r.left + radius ? r.left + radius - x : (x >= r.right - radius ? x - (r.right - radius - 1) : 0);
                int dy = y < r.top + radius ? r.top + radius - y : (y >= r.bottom - radius ? y - (r.bottom - radius - 1) : 0);
                double d = std::sqrt((double)dx * dx + (double)dy * dy);
                double cover = std::clamp(radius + 0.5 - d, 0.0, 1.0);
                if (cover > 0) Blend(x, y, c, (int)(a * cover));
            }
    }
};

// The last 24 hours of a device's level, with a soft fill under the line. Gaps over 3 hours are left open.
void Sparkline(Pixels& px, RECT box, const FlyoutRow& row, shapes::Color c) {
    if (row.history.size() < 2) return;
    const int64_t now = (int64_t)std::time(nullptr), from = now - 24 * 3600;
    const double w = box.right - box.left, h = box.bottom - box.top;
    auto X = [&](int64_t t) { return box.left + w * std::clamp((double)(t - from) / (24.0 * 3600), 0.0, 1.0); };
    auto Y = [&](int pct) { return box.top + h * (1.0 - std::clamp(pct, 0, 100) / 100.0); };
    auto blend = [&](int x, int y, shapes::Color col, int a) { px.Blend(x, y, col, a); };
    for (size_t i = 1; i < row.history.size(); i++) {
        const auto& a = row.history[i - 1];
        const auto& b = row.history[i];
        if (b.first - a.first > 3 * 3600) continue;
        double ax = X(a.first), ay = Y(a.second), bx = X(b.first), by = Y(b.second);
        for (int x = (int)std::ceil(ax); x < (int)std::ceil(bx); x++) {  // fill under the segment
            double t = bx > ax ? (x - ax) / (bx - ax) : 0;
            double y = ay + (by - ay) * t;
            for (int yy = (int)std::ceil(y); yy < box.bottom; yy++)
                px.Blend(x, yy, c, (int)(46 * (1.0 - (yy - y) / std::max(1.0, box.bottom - y))));
        }
        shapes::Line(blend, ax, ay, bx, by, std::max(1.5, S(3) / 2.0), c, 255);
    }
}

void PaintTo(HDC target) {
    RECT client;
    GetClientRect(g_wnd, &client);
    const int w = client.right, h = client.bottom;
    if (w <= 0 || h <= 0) return;
    const Palette pal = P();
    HDC dc = CreateCompatibleDC(target);
    BITMAPINFO bi{};
    bi.bmiHeader = { sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB };
    void* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bmp) { DeleteDC(dc); return; }
    HGDIOBJ oldBmp = SelectObject(dc, bmp);
    Pixels px{ static_cast<DWORD*>(bits), w, h };
    const DWORD bg = 0xFF000000 | (pal.bg.r << 16) | (pal.bg.g << 8) | pal.bg.b;
    std::fill(px.px, px.px + (size_t)w * h, bg);

    // 1. Pixel work: hover plates, graphs, the footer line.
    if (g_hover >= 0 && g_hover < (int)g_rows.size()) px.RoundRect(RowRect(g_hover, w), S(6), pal.hover, g_light ? 10 : 15);
    if (g_hover == kHoverRefresh || g_hover == kHoverSettings)
        px.RoundRect(FooterButton(g_hover == kHoverSettings, w, h), S(6), pal.hover, g_light ? 10 : 15);
    for (int x = 0; x < w; x++) px.Blend(x, h - S(kFooterH), pal.line, 255);
    const int valueW = S(52), graphW = S(64);
    for (int i = 0; i < (int)g_rows.size(); i++) {
        const FlyoutRow& r = g_rows[i];
        RECT row = RowRect(i, w);
        RECT graph{ row.right - S(10) - valueW - S(8) - graphW, row.top + S(16), row.right - S(10) - valueW - S(8),
                    row.bottom - S(16) };
        Sparkline(px, graph, r, LevelColor(r));
    }
    GdiFlush();

    // 2. Text on top (GDI, ClearType on the opaque background).
    SetBkMode(dc, TRANSPARENT);
    HFONT glyphs = Font(S(16), FW_NORMAL, L"Segoe Fluent Icons", L"Segoe MDL2 Assets");
    HFONT name = Font(S(14), FW_NORMAL, L"Segoe UI Variable Text", L"Segoe UI");
    HFONT small = Font(S(12), FW_NORMAL, L"Segoe UI Variable Text", L"Segoe UI");
    HFONT value = Font(S(14), FW_SEMIBOLD, L"Segoe UI Variable Text", L"Segoe UI");
    HGDIOBJ oldFont = SelectObject(dc, name);
    if (g_rows.empty()) {
        SetTextColor(dc, Ref(pal.muted));
        RECT r = RowRect(0, w);
        DrawTextW(dc, T(L"No devices with battery info found"), -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }
    for (int i = 0; i < (int)g_rows.size(); i++) {
        const FlyoutRow& r = g_rows[i];
        RECT row = RowRect(i, w);
        RECT icon{ row.left + S(10), row.top + (S(kRowH) - S(32)) / 2, row.left + S(10) + S(32), row.top + (S(kRowH) + S(32)) / 2 };
        SelectObject(dc, glyphs);
        SetTextColor(dc, Ref(r.asleep || r.offline ? pal.muted : pal.text));
        std::wstring g(1, r.glyph);
        DrawTextW(dc, g.c_str(), 1, &icon, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        const int textLeft = icon.right + S(12), textRight = row.right - S(10) - valueW - S(8) - graphW - S(10);
        RECT nameBox{ textLeft, row.top + S(10), textRight, row.top + S(31) };
        SelectObject(dc, name);
        SetTextColor(dc, Ref(pal.text));
        DrawTextW(dc, r.name.c_str(), -1, &nameBox, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX | DT_BOTTOM);
        RECT detailBox{ textLeft, row.top + S(32), textRight, row.top + S(50) };
        SelectObject(dc, small);
        SetTextColor(dc, Ref(pal.muted));
        DrawTextW(dc, r.detail.c_str(), -1, &detailBox, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX | DT_TOP);
        RECT valueBox{ row.right - S(10) - valueW, row.top, row.right - S(10), row.bottom };
        SelectObject(dc, value);
        SetTextColor(dc, Ref(r.low ? pal.red : (r.asleep || r.offline) ? pal.muted : pal.text));
        DrawTextW(dc, r.value.c_str(), -1, &valueBox, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }
    for (bool settings : { false, true }) {
        RECT b = FooterButton(settings, w, h);
        std::wstring label = T(settings ? L"Settings" : L"Refresh now");
        SelectObject(dc, small);
        SIZE ts{};
        GetTextExtentPoint32W(dc, label.c_str(), (int)label.size(), &ts);
        int gw = S(16), gap = S(8), total = gw + gap + ts.cx;
        int x0 = (b.left + b.right - total) / 2;
        RECT gl{ x0, b.top, x0 + gw, b.bottom }, tl{ x0 + gw + gap, b.top, b.right, b.bottom };
        SetTextColor(dc, Ref(pal.text));
        SelectObject(dc, glyphs);
        std::wstring g(1, settings ? kSettingsGlyph : kRefreshGlyph);
        DrawTextW(dc, g.c_str(), 1, &gl, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(dc, small);
        DrawTextW(dc, label.c_str(), -1, &tl, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }
    SelectObject(dc, oldFont);
    for (HFONT f : { glyphs, name, small, value }) if (f) DeleteObject(f);

    BitBlt(target, 0, 0, w, h, dc, 0, 0, SRCCOPY);
    SelectObject(dc, oldBmp);
    DeleteObject(bmp);
    DeleteDC(dc);
}

void Close() {
    if (!g_wnd) return;
    KillTimer(g_wnd, kShowTimer);
    ShowWindow(g_wnd, SW_HIDE);
    g_hiddenAt = GetTickCount64();
    g_hover = -1;
}

LRESULT CALLBACK Proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(h, &ps);
            PaintTo(dc);
            EndPaint(h, &ps);
            return 0;
        }
        case WM_PRINTCLIENT:
            PaintTo((HDC)wp);
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_ACTIVATE:
            if (LOWORD(wp) == WA_INACTIVE) Close();
            return 0;
        case WM_KEYDOWN:
            if (wp == VK_ESCAPE) Close();
            return 0;
        case WM_MOUSEMOVE: {
            TRACKMOUSEEVENT t{ sizeof(t), TME_LEAVE, h, 0 };
            TrackMouseEvent(&t);
            RECT c;
            GetClientRect(h, &c);
            int hit = HitTest({ (short)LOWORD(lp), (short)HIWORD(lp) }, c.right, c.bottom);
            if (hit != g_hover) { g_hover = hit; InvalidateRect(h, nullptr, FALSE); }
            return 0;
        }
        case WM_MOUSELEAVE:
            if (g_hover != -1) { g_hover = -1; InvalidateRect(h, nullptr, FALSE); }
            return 0;
        case WM_LBUTTONUP: {
            RECT c;
            GetClientRect(h, &c);
            int hit = HitTest({ (short)LOWORD(lp), (short)HIWORD(lp) }, c.right, c.bottom);
            if (hit < 0) return 0;
            Close();
            if (hit == kHoverRefresh) PostMessageW(g_owner, g_msg, flyout::Refresh, 0);
            else if (hit == kHoverSettings) PostMessageW(g_owner, g_msg, flyout::Settings, 0);
            else PostMessageW(g_owner, g_msg, flyout::OpenHistory, hit);
            return 0;
        }
        case WM_TIMER:
            if (wp == kShowTimer) {
                // Slide up a few pixels while fading in, like the system flyouts.
                double e = shapes::EaseOut((double)(GetTickCount64() - g_shownAt) / kShowMs);
                SetLayeredWindowAttributes(h, 0, (BYTE)(255 * e), LWA_ALPHA);
                RECT r;
                GetWindowRect(h, &r);
                SetWindowPos(h, nullptr, r.left, g_finalY + (int)std::lround(S(12) * (1.0 - e)), 0, 0,
                             SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
                if (e >= 1.0) KillTimer(h, kShowTimer);
            }
            return 0;
        case WM_DPICHANGED:
            g_dpi = HIWORD(wp);
            return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

void ApplyCorners(HWND h) {
    // Rounded corners on Windows 11 (DWMWA_WINDOW_CORNER_PREFERENCE = 33, DWMWCP_ROUND = 2); ignored elsewhere.
    using SetAttr = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
    static HMODULE dwm = LoadLibraryExW(L"dwmapi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    static auto set = dwm ? reinterpret_cast<SetAttr>(reinterpret_cast<void*>(GetProcAddress(dwm, "DwmSetWindowAttribute"))) : nullptr;
    if (!set) return;
    DWORD round = 2;
    set(h, 33, &round, sizeof(round));
}

void Place(HWND anchor) {
    RECT a{};
    GetWindowRect(anchor, &a);
    MONITORINFO mi{ sizeof(mi) };
    GetMonitorInfoW(MonitorFromRect(&a, MONITOR_DEFAULTTONEAREST), &mi);
    const RECT wa = mi.rcWork;
    const int w = S(kWidth), h = ContentHeight(), gap = S(12);
    int x = std::clamp((int)a.right - w, (int)wa.left + gap, (int)wa.right - w - gap);
    int y;
    if (a.top >= wa.bottom - 1) y = wa.bottom - h - gap;          // taskbar at the bottom
    else if (a.bottom <= wa.top + 1) y = wa.top + gap;            // at the top
    else {                                                        // left or right taskbar
        y = std::clamp((int)a.bottom - h, (int)wa.top + gap, (int)wa.bottom - h - gap);
        x = a.left >= wa.right - 1 ? wa.right - w - gap : wa.left + gap;
    }
    g_finalY = y;
    SetWindowPos(g_wnd, HWND_TOPMOST, x, y, w, h, SWP_NOACTIVATE);
}

}  // namespace

namespace flyout {

void Show(HINSTANCE inst, HWND owner, UINT msg, HWND anchor, bool light, const std::vector<FlyoutRow>& rows) {
    g_inst = inst;
    g_owner = owner;
    g_msg = msg;
    g_light = light;
    g_rows = rows;
    UINT d = GetDpiForWindow(anchor);
    g_dpi = d ? (int)d : 96;
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc{ sizeof(wc) };
        wc.style = CS_DROPSHADOW;
        wc.lpfnWndProc = Proc;
        wc.hInstance = inst;
        wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
        wc.lpszClassName = kClass;
        registered = RegisterClassExW(&wc) != 0;
    }
    if (!g_wnd) {
        g_wnd = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_LAYERED, kClass, personal_profile::name, WS_POPUP,
                                0, 0, 1, 1, owner, nullptr, inst, nullptr);
        if (!g_wnd) return;
        ApplyCorners(g_wnd);
    }
    g_hover = -1;
    Place(anchor);
    const bool motion = AnimationsOn();
    SetLayeredWindowAttributes(g_wnd, 0, motion ? 0 : 255, LWA_ALPHA);
    if (motion) {
        RECT r;
        GetWindowRect(g_wnd, &r);
        SetWindowPos(g_wnd, nullptr, r.left, g_finalY + S(12), 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
    InvalidateRect(g_wnd, nullptr, FALSE);
    ShowWindow(g_wnd, SW_SHOW);
    SetForegroundWindow(g_wnd);
    SetFocus(g_wnd);
    g_shownAt = GetTickCount64();
    if (motion) SetTimer(g_wnd, kShowTimer, 15, nullptr);
}

void Update(const std::vector<FlyoutRow>& rows) {
    if (!Visible()) return;
    bool resize = rows.size() != g_rows.size();
    g_rows = rows;
    if (resize) {
        RECT r;
        GetWindowRect(g_wnd, &r);
        int h = ContentHeight();
        int bottom = g_finalY + (r.bottom - r.top);
        g_finalY = bottom - h;  // keep the bottom edge where it is (next to the taskbar)
        SetWindowPos(g_wnd, nullptr, r.left, g_finalY, r.right - r.left, h, SWP_NOZORDER | SWP_NOACTIVATE);
    }
    InvalidateRect(g_wnd, nullptr, FALSE);
}

void Hide() { Close(); }
bool Visible() { return g_wnd && IsWindowVisible(g_wnd); }
ULONGLONG HiddenAt() { return g_hiddenAt; }

}  // namespace flyout
