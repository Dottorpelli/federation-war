"""Private G7.1 menu and the re-stta fullscreen pointer fix for pinned 0.3.1."""
import os
from pathlib import Path
import re


def apply_frontend_display(root, change):
    # Adapted from Michael Malura's re-stta change #3788 (Apache-2.0),
    # c1192257c1a46a6ca3a60e8fe2dec9a15a73c3a5. Keep the one successful
    # GetCursorPos sample, including when a display has a negative origin.
    end = "}  // namespace re\n"
    change("src/re/game/cursor.h", end, r"""
// Fullscreen dgVoodoo stretched_ar centers the game on the actual monitor.
// Only fullscreen without an explicit renderer viewport uses this transform.
struct ImageBox {
    int x, y, w, h;
};

inline ImageBox aspect_fit(int mw, int mh, int gw, int gh) {
    mw = std::max(mw, 1);
    mh = std::max(mh, 1);
    gw = std::max(gw, 1);
    gh = std::max(gh, 1);
    if (static_cast<int64_t>(mw) * gh >= static_cast<int64_t>(mh) * gw) {
        const int w = std::max(1, static_cast<int>(static_cast<int64_t>(mh) * gw / gh));
        return {(mw - w) / 2, 0, w, mh};
    }
    const int h = std::max(1, static_cast<int>(static_cast<int64_t>(mw) * gh / gw));
    return {0, (mh - h) / 2, mw, h};
}

inline ImageBox fullscreen_view(int left, int top, int mw, int mh, int gw, int gh) {
    const auto box = aspect_fit(mw, mh, gw, gh);
    return {left + box.x, top + box.y, box.w, box.h};
}

""" + end)
    path = "src/re/game/input.cpp"
    spot = "        if (!GetCursorPos(&pt)) continue;\n"
    change(path, spot, spot + "        const POINT screen_pt = pt;\n")
    spot = """        }
        auto p = re::cursor_to_game(pt.x, pt.y, rc.right - rc.left, rc.bottom - rc.top, dev[kMouseMinX],"""
    change(path, spot, r"""        } else if (!(GetWindowLongA(window, GWL_STYLE) & WS_CAPTION)) {
            // The window client can still be 640x480 while the display is QHD.
            // Keep the native client fallback if monitor information is unavailable.
            MONITORINFO mi{sizeof mi};
            if (GetMonitorInfoA(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &mi)) {
                const RECT& m = mi.rcMonitor;
                const auto box = re::fullscreen_view(m.left, m.top, m.right - m.left, m.bottom - m.top,
                                                     dev[kMouseW], dev[kMouseH]);
                pt.x = screen_pt.x - box.x;
                pt.y = screen_pt.y - box.y;
                rc = {0, 0, box.w, box.h};
                static RECT last{};
                const RECT area{box.x, box.y, box.x + box.w, box.y + box.h};
                if (!EqualRect(&area, &last)) {
                    last = area;
                    re::log("FW POINTER v1: fullscreen image=(%d,%d) %dx%d logical=%dx%d\n",
                            box.x, box.y, box.w, box.h, dev[kMouseW], dev[kMouseH]);
                }
            }
""" + spot)

    # Deliver the same label to the Win32 renderer and its tests.
    build = os.getenv("GITHUB_RUN_NUMBER", "")
    if build and not re.fullmatch(r"[1-9][0-9]{0,9}", build):
        raise ValueError("Invalid private build number")
    here = Path(__file__).resolve().parent
    template = (here / "fw_menu_version.h").read_text(encoding="utf-8")
    if template.count("@BUILD@") != 1:
        raise RuntimeError("Missing or repeated menu build marker")
    version = template.replace("@BUILD@", "  #" + build if build else "")
    game = Path(root) / "src/re/game"
    (game / "fw_menu_version.h").write_text(version, encoding="utf-8", newline="\n")
    path = "src/re/game/text_w23_6.cpp"
    change(path, '#include "re.h"', '#include "re.h"\n#include "fw_menu_version.h"')
    spot = "// FUNCTION: STTA 0x52a000\n"
    change(path, spot, r"""// Only the menu's existing right-aligned version draw comes through here.
// The original arguments and the original draw result are preserved.
static int __cdecl fw_menu_draw_version(int view, int font, int text, float right, float top,
                                         float scale, uint32_t colour) {
    if (!font || !text) return string_draw_minus_width_538730(view, font, text, right, top, scale, colour);
    const auto footer = fw031::menu::place(right, top, *reinterpret_cast<const int*>(font),
        string_sum_table_1c_5384b0(font, reinterpret_cast<const char*>(text)),
        string_sum_table_1c_5384b0(font, fw031::menu::label));
    const int result = string_draw_minus_width_538730(view, font, text, right, top, scale, colour);
    if (footer.visible) {
        string_draw_minus_width_538730(view, font, reinterpret_cast<int>(fw031::menu::label),
                                      footer.right, footer.top, scale, 0xffcfe1ffu);
    }
    return result;
}

""" + spot)
    src = (Path(root) / path).read_text(encoding="utf-8")
    start = src.index("    L_52a238:")
    block = src[start:src.index("        mov eax, esi", start)]
    draw = "        call dword ptr [string_draw_minus_width_538730]"
    if block.count(draw) != 1 or block.count("call dword ptr [build_version]") != 1:
        raise RuntimeError("Unexpected original game version draw")
    change(path, block, block.replace(draw, "        call fw_menu_draw_version"))

    path = "tests/tests.cpp"
    inc = '#include "../src/re/game/cursor.h"'
    change(path, inc, inc + '\n#include "../src/re/game/fw_menu_version.h"')
    anchor = "static void display_tests() {\n"
    cases = (here / "test_fw_menu_version.h").read_text(encoding="utf-8")
    change(path, anchor, anchor + cases + "\n")
