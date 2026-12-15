#pragma once

namespace personal_profile {
// Shown everywhere in the app. The ids below keep the earlier "BatteryHub Personal" names on purpose:
// renaming them would orphan existing settings, history and the startup entry.
inline constexpr wchar_t name[] = L"Chargebar";
inline constexpr wchar_t folder[] = L"\\BatteryHubPersonal";
inline constexpr wchar_t settings[] = L"Software\\BatteryHubPersonal";
inline constexpr wchar_t startupValue[] = L"BatteryHubPersonal";
inline constexpr wchar_t windowClass[] = L"BatteryHubPersonalWnd";
inline constexpr wchar_t mutex[] = L"Local\\BatteryHubPersonalTray";
inline constexpr wchar_t dumpFile[] = L"Chargebar-dump.txt";
// Where the original BatteryHub (formerly Wireless Battery) keeps its data; read once to import it.
inline constexpr wchar_t legacySettings[] = L"Software\\WirelessBattery";
inline constexpr wchar_t legacyFolder[] = L"\\WirelessBattery";
}
