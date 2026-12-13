"""Route pinned re-stta display transitions through the saved launcher profile."""
from pathlib import Path


def apply_stable_display(root, change):
    here = Path(__file__).resolve().parent
    for name in ("fw_display.h", "fw_display_win.h"):
        (root / "src/d3d/game" / name).write_bytes((here / name).read_bytes())
    # Reuse the setup's pure #3787 selector rather than approximating it from
    # a scale factor. The selected logical mode can have a different aspect.
    core = (root / "src/setup/patchcore.h").read_text(encoding="utf-8")
    signature = "static DWORD ui_game_mode(DWORD w, DWORD h, DWORD setting, const DWORD* list, int n) {"
    if core.count(signature) != 1:
        raise RuntimeError("Expected re-stta 0.3.2 launcher mode selector")
    start = core.index(signature)
    selector = core[start:core.index("\n}\n", start) + 2]
    selector = selector.replace("static DWORD", "inline DWORD", 1).replace("DWORD", "U32")
    change("src/d3d/game/fw_display.h", "// @UPSTREAM_UI_GAME_MODE@", selector)
    common = "src/d3d/game/d3d_00.cpp"
    driver = "src/d3d/game/d3d_04.cpp"
    inc = '#include "fw_ui_density.h"'
    change(common, inc, inc + '\n#include "fw_display_win.h"')
    change(driver, inc, inc + '\n#include "fw_display_win.h"\n#include "modern_client.h"')

    # Configure the logical view before the engine calculates its inverse
    # dimensions. ModeRequest scopes the temporary menu through driver creation.
    spot = "    fw031::ui_density::ModeRequest fw_frontend_mode(flags, cur[0], cur[1]);"
    change(common, spot, spot + """
    fw031::display::profile().select(fw031::ui_density::state().requested_frontend, cur[0], cur[1], cur[4]);""")
    # Keep the original video card, Z/depth, texture and palette settings.
    # No temporary menu dimensions or windowed flags are written to disk.
    spot = "    if (d3d::background_mode() && g_test_prefs_set)"
    change(driver, spot, """    if (result == 1) {
        fw031::display::profile().select(fw031::ui_density::state().requested_frontend,
            at<uint32_t>(ctx, 0x1c4), at<uint32_t>(ctx, 0x1c8), at<uint32_t>(ctx, 0x1a0));
    }
""" + spot)
    spot = "                        RegSetValueExA(prefs, str(v[0]), 0, REG_DWORD, &at<BYTE>(ctx, static_cast<int>(v[1])), 4);"
    change(driver, spot, """                        // Allow an initial video setup to supply missing values.
                        if (fw031::display::profile().protects(v[1])) {
                            DWORD fw_type = 0, fw_size = 0;
                            if (RegQueryValueExA(prefs, str(v[0]), nullptr, &fw_type, nullptr, &fw_size) == ERROR_SUCCESS &&
                                fw_type == REG_DWORD && fw_size == 4) continue;
                        }
""" + spot)

    # Reuse the native window setup, clipper and absolute mouse mapping.
    spot = '    const bool borderless = own_setting("DisplayMode", 0) == 1 && !d3d::background_mode();'
    change(driver, spot, """    const auto& fw_profile = fw031::display::profile();
    const bool borderless = fw_profile.valid() ? fw_profile.desktop()
        : own_setting("DisplayMode", 0) == 1 && !d3d::background_mode();""")
    for start in ("g_view = ", "const auto fw_output = g_box_active ? g_box : "):
        change(driver, start + "d3d::fit(", start + "fw031::display::profile().view(")

    # Only at surface creation, including the menu. The DLSS scene log alone
    # cannot distinguish monitor dimensions from the logical canvas or raster.
    spot = "    fw031::ui_density::try_upgrade(ctx, g_box_active || at(ctx, 0x1a0) == 0, fw_output.w, fw_output.h);"
    change(driver, spot, spot + r"""
    const auto& fw_profile = fw031::display::profile();
    const auto fw_monitor = re::display::monitor_of(at<HWND>(ctx, 0x370)).rcMonitor;
    char fw_line[240]{};
    std::snprintf(fw_line, sizeof fw_line,
        "Display | %s %s | launcher=%ux%u scale=%u monitor=%ldx%ld client=%ldx%ld logical=%dx%d raster=%dx%d image=%dx%d",
        fw031::ui_density::state().requested_frontend ? "menu" : "game",
        !fw_profile.valid() ? "legacy" : (fw_profile.desktop() ? "desktop" : "window"),
        fw_profile.width, fw_profile.height, fw_profile.scale,
        fw_monitor.right - fw_monitor.left, fw_monitor.bottom - fw_monitor.top, fw_client.right, fw_client.bottom,
        at(ctx, 0x1c4), at(ctx, 0x1c8), at(ctx, 0x3ac), at(ctx, 0x3b0), fw_output.w, fw_output.h);
    (void)fw::modern::client::enabled();
    fw::modern::client::append_log(fw_line);""")
    path = "tests/tests.cpp"
    inc = '#include "../src/d3d/letterbox.h"'
    change(path, inc, inc + '\n#include "../src/d3d/game/fw_display.h"\n#include "../src/d3d/game/fw_ui_density_rules.h"')
    spot = "static void display_tests() {\n"
    change(path, spot, spot + (here / "test_fw_display.h").read_text(encoding="utf-8") + "\n")
