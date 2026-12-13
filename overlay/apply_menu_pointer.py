"""Use the integrated DirectInput position in exclusive fullscreen menus."""
from pathlib import Path


def apply_menu_pointer(root, change):
    here = Path(__file__).resolve().parent
    target = root / "src/re/game/fw_menu_pointer.h"
    target.write_bytes((here / target.name).read_bytes())
    # Read the actual surface creation branch. Windowed/borderless and the
    # native letterbox copy continue to publish their own image rectangles.
    path = "src/d3d/game/d3d_04.cpp"
    spot = "bool g_box_active = false;"
    change(path, spot, spot + "\nbool g_fw_flip_chain = false;")
    spot = "    g_box_active = d3d::letterbox_screen(ctx, &screen_w, &screen_h);"
    change(path, spot, spot + "\n    g_fw_flip_chain = !g_box_active && at(ctx, 0x1a0) == 1;")
    spot = 'extern "C" __declspec(dllexport) int __cdecl restta_view(RECT* r) {'
    change(path, spot, '''extern "C" __declspec(dllexport) int __cdecl FWFullscreenFlipV2() {
    return g_fw_flip_chain ? 1 : 0;
}

''' + spot)

    # Consult the existing HUD registry even for 640x480 missions.
    path = "src/re/game/frame.cpp"
    spot = '#include "fw_frame_telemetry.h"'
    change(path, spot, spot + '\nbool fw_gameplay_hud_active() { return fw031::hud_active(); }\n')
    path = "src/re/game/input.cpp"
    spot = '#include "mouse_scale.h"'
    change(path, spot, spot + r'''
#include "fw_menu_pointer.h"
#include "fw_menu_version.h"

bool fw_gameplay_hud_active();

namespace {
fw031::menu::Pointer fw_pointer;
const void* fw_fresh_mouse = nullptr;

bool fw_fullscreen_flip() {
    using Mode = int(__cdecl*)();
    static Mode query = nullptr;
    if (!query) {
        if (const auto dll = GetModuleHandleA("D3D.dll")) {
            auto address = GetProcAddress(dll, "FWFullscreenFlipV2");
            if (!address) address = GetProcAddress(dll, "_FWFullscreenFlipV2");
            static_assert(sizeof(query) == sizeof(address));
            std::memcpy(&query, &address, sizeof query);
        }
    }
    return query && query() != 0;
}
}  // namespace''')
    spot = "    m[kMouseY] = y;"
    change(path, spot, spot + "\n    fw_fresh_mouse = dev;")
    spot = "void mouse_capture_arm(bool armed) {"
    change(path, spot, spot + "\n    if (!armed) fw_pointer.blur();")
    spot = "void __cdecl input_poll() {\n    input_read_devices();"
    change(path, spot, """void __cdecl input_poll() {
    fw_fresh_mouse = nullptr;
    input_read_devices();""")
    spot = "        if (!GetCursorPos(&pt)) continue;"
    change(path, spot, r'''        // A wrapper can confine GetCursorPos to the upper-left rectangle.
        // Relative motion remains available even when that position is pinned.
        const bool frontend = dev[kMouseW] == 640 && dev[kMouseH] == 480;
        const bool relative = frontend && fw031::menu::use_relative(
            fw_fullscreen_flip(), fw_gameplay_hud_active(), re::background_mode(), dev[kMouseW], dev[kMouseH]);
        if (frontend) {
            static int logged = -1;
            const int route = relative ? 1 : 0;
            if (logged != route) {
                logged = route;
                RECT clip{}, client{};
                GetClipCursor(&clip);
                GetClientRect(window, &client);
                re::log("FW POINTER v2: %s | menu=%s logical=640x480 client=%ldx%ld clip=%ldx%ld\n",
                        fw031::menu::label, relative ? "relative" : "absolute",
                        client.right, client.bottom, clip.right - clip.left, clip.bottom - clip.top);
            }
        }
        if (relative) {
            // The foreground DirectInput device may belong to a wrapped window.
            const bool fresh = fw_fresh_mouse == dev && app_is_active() == 1 && !IsIconic(window);
            const auto sample = fw_pointer.sample(dev[kMouseX] - dev[kMouseMinX],
                                                  dev[kMouseY] - dev[kMouseMinY], fresh, dev[0x9f] != 0);
            dev[kMouseX] = dev[kMouseMinX] + sample.x;
            dev[kMouseY] = dev[kMouseMinY] + sample.y;
            // Do not deliver old button edges or a jump on focus loss/reacquire.
            if (sample.discard_buttons) std::memset(dev + 0x9f, 0, 4 * sizeof(int));
            if (sample.discard_motion) std::memset(dev + 0xa5, 0, 6 * sizeof(int));
            update_mouse_capture(window, dev[kMouseW], dev[kMouseH]);
            continue;  // Dispatch to all listeners below as usual.
        }
        if (fw_pointer.active) fw_pointer = {};
''' + spot)
    path = "tests/tests.cpp"
    inc = '#include "../src/re/game/fw_menu_version.h"'
    change(path, inc, inc + '\n#include "../src/re/game/fw_menu_pointer.h"')
    spot = "static void display_tests() {\n"
    change(path, spot, spot + (here / "test_fw_menu_pointer.h").read_text(encoding="utf-8") + "\n")
