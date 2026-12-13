#pragma once
#include "fw_display.h"
#include "fw_ui_density.h"
#include "../hook.h"

namespace fw031::display {
// One snapshot per process, shared by GetDefaultMode, Modify, driver creation
// and presentation. Recreating the display must not resample legacy options.
inline Profile read_launcher() noexcept {
    if (d3d::background_mode() || !ui_density::configured() ||
        !GetPrivateProfileIntW(L"HUD", L"StableDisplay", 1, L".\\FederationWar\\ui.ini")) return {};
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\re-stta", 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS)
        return {};
    const auto value = [key](const wchar_t* name, U32 fallback) {
        DWORD data = 0, type = 0, size = sizeof data;
        if (RegQueryValueExW(key, name, nullptr, &type, reinterpret_cast<BYTE*>(&data), &size) != ERROR_SUCCESS ||
            type != REG_DWORD || size != sizeof data) return fallback;
        return static_cast<U32>(data);
    };
    const U32 w = value(L"WindowWidth", 0), h = value(L"WindowHeight", 0);
    const U32 mode = value(L"DisplayMode", 3), ui = value(L"UiScale", 0);
    RegCloseKey(key);
    if (!w || !h || mode > 2) return {};

    // Use the same first 64 distinct resolutions as the settings dialog.
    U32 modes[64]{};
    unsigned count = 0;
    const auto listed = [&](U32 width, U32 height) {
        for (unsigned j = 0; j < count; ++j)
            if (modes[j] == ((width << 16) | height)) return true;
        return false;
    };
    DEVMODEW dm{};
    dm.dmSize = static_cast<WORD>(sizeof dm);
    for (DWORD i = 0; count < 64 && EnumDisplaySettingsW(nullptr, i, &dm); ++i) {
        if (dm.dmPelsWidth < 640 || dm.dmPelsHeight < 480 ||
            (dm.dmBitsPerPel != 16 && dm.dmBitsPerPel != 32)) continue;
        if (!listed(dm.dmPelsWidth, dm.dmPelsHeight))
            modes[count++] = (dm.dmPelsWidth << 16) | dm.dmPelsHeight;
    }
    return choose(w, h, mode, ui, listed);
}
inline const Profile& profile() noexcept {
    static const Profile settings = read_launcher();
    return settings;
}
} // namespace fw031::display
