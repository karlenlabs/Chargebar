#pragma once
// Windows 11 style panel that opens above the taskbar widget on a left click: one row per device with its
// icon, name, connection and forecast, a 24-hour level graph and the percentage.
#include <windows.h>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

struct FlyoutRow {
    std::wstring name;
    std::wstring detail;        // "Bluetooth · about 2 d left"
    std::wstring value;         // "28%", or a coarse level / "×"
    wchar_t glyph = 0;          // Segoe Fluent Icons device glyph
    int percent = -1;           // level; -1 = unknown
    bool charging = false, full = false, low = false, asleep = false, offline = false;
    bool hasAccent = false;     // brand color for the graph
    int accentR = 0, accentG = 0, accentB = 0;
    std::vector<std::pair<int64_t, int>> history;  // (UTC seconds, percent), oldest first, last 24 hours
};

namespace flyout {
// Commands posted to the owner as (msg, command, row index).
enum Command : WPARAM { OpenHistory = 1, Refresh = 2, Settings = 3 };

// Opens the panel next to `anchor` (the widget strip that was clicked), or updates it if already open.
void Show(HINSTANCE inst, HWND owner, UINT msg, HWND anchor, bool light, const std::vector<FlyoutRow>& rows);
void Update(const std::vector<FlyoutRow>& rows);  // new levels while open
void Hide();
bool Visible();
// When the panel last closed. A click on the widget that closed the panel must not reopen it.
ULONGLONG HiddenAt();
}  // namespace flyout
