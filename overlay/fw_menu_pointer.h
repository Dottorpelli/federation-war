#pragma once
#include <algorithm>

namespace fw031::menu {
// Only the game's 640x480 front end on a real fullscreen flip chain.
// The renderer supplies the mode, even when the OS keeps a 640x480 client
// or the wrapper reports a popup window on the desktop.
constexpr bool use_relative(bool flip, bool hud, bool background, int w, int h) noexcept {
    return flip && !hud && !background && w == 640 && h == 480;
}

struct PointerSample {
    int x, y;
    bool discard_motion, discard_buttons;
};

struct Pointer {
    bool active = false;
    bool paused = false;
    bool wait_for_release = false;
    int x = 320, y = 240;

    void blur() noexcept { if (active) paused = true; }

    // read_mouse has already applied sensitivity, integrated motion and clamped
    // the coordinates. Never add the deltas a second time or warp the OS cursor.
    PointerSample sample(int native_x, int native_y, bool fresh, bool down) noexcept {
        const bool sync = paused;
        active = true;
        if (fresh && !sync) {
            x = std::clamp(native_x, 0, 639);
            y = std::clamp(native_y, 0, 479);
        }
        paused = !fresh;
        const bool quarantine = !fresh || sync || wait_for_release;
        wait_for_release = quarantine && down;
        return {x, y, !fresh || sync, quarantine};
    }
};
}  // namespace fw031::menu
