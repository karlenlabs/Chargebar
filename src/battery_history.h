#pragma once
#include <windows.h>
#include <cstdint>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace battery_history {
// Called once before polling starts. Demo data is ephemeral and never written to disk.
void Initialize(bool demo);
// Keys that had readings in the history file when Initialize() ran. Filled once before polling starts and
// never changed afterwards, so the poll thread may read it.
const std::set<std::wstring>& KeysAtStartup();
// Stores only valid, connected and awake readings (the caller enforces connection state).
void Observe(const std::wstring& key, int percent, bool charging);
// Non-modal native Win32 history viewer; device identity remains the original key.
void Show(HWND owner, const std::wstring& key, const std::wstring& displayName);
// The last `hours` of recorded levels as (UTC seconds, percent), oldest first (for the flyout graph).
std::vector<std::pair<int64_t, int>> Recent(const std::wstring& key, int hours);
// "~2 d 5 h left" when a discharge forecast is ready, otherwise empty.
std::wstring RemainingText(const std::wstring& key);
// Forecast hours to empty, or -1 when there is no ready forecast.
double RemainingHours(const std::wstring& key);
} // namespace battery_history
