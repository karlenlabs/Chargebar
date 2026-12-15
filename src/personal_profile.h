#pragma once

namespace personal_profile {
inline constexpr wchar_t name[] = L"BatteryHub Personal";
inline constexpr wchar_t folder[] = L"\\BatteryHubPersonal";
inline constexpr wchar_t settings[] = L"Software\\BatteryHubPersonal";
inline constexpr wchar_t startupValue[] = L"BatteryHubPersonal";
inline constexpr wchar_t windowClass[] = L"BatteryHubPersonalWnd";
inline constexpr wchar_t mutex[] = L"Local\\BatteryHubPersonalTray";
inline constexpr wchar_t dumpFile[] = L"BatteryHubPersonal-dump.txt";
// Where the original BatteryHub (formerly Wireless Battery) keeps its data; read once to import it.
inline constexpr wchar_t legacySettings[] = L"Software\\WirelessBattery";
inline constexpr wchar_t legacyFolder[] = L"\\WirelessBattery";
}
