#pragma once
#include "../letterbox.h"
#include <algorithm>
#include <cstdint>

namespace fw031::display {
using U32 = std::uint32_t;

// The settings dialog owns the display. The menu still uses the original
// coordinate system. Never present it by switching the monitor to 640x480.
struct Profile {
    U32 width = 0, height = 0, mode = 0, scale = 1;
    U32 game_width = 0, game_height = 0;
    bool valid() const noexcept { return width != 0; }
    bool desktop() const noexcept { return valid() && mode != 0; }

    void select(bool frontend, U32& w, U32& h, U32& exclusive) const noexcept {
        if (!valid()) return;
        w = frontend ? 640u : game_width;
        h = frontend ? 480u : game_height;
        exclusive = 0; // Both fullscreen choices use the native windowed DirectDraw branch.
    }

    bool protects(U32 offset) const noexcept {
        return valid() && (offset == 0x1a0u || offset == 0x1c4u || offset == 0x1c8u);
    }

    d3d::Box view(int w, int h, int logical_w, int logical_h) const noexcept {
        // A rounded integer fit may crop up to 10% in windowed mode.
        // Keep the whole image clickable for a managed display profile.
        if (desktop()) return d3d::letterbox(w, h, logical_w, logical_h);
        const auto box = d3d::fit(w, h, logical_w, logical_h);
        if (valid() && (box.w > w || box.h > h))
            return d3d::letterbox(w, h, logical_w, logical_h);
        return box;
    }
};

// Keep the first 64 unique modes sorted like the launcher. Order breaks
// ties between compatible modes of equal area on ultrawide displays.
struct Modes {
    U32 values[64]{};
    int count = 0;

    static constexpr U32 pack(U32 w, U32 h) noexcept { return (w << 16) | h; }
    bool contains(U32 value) const noexcept {
        return std::binary_search(values, values + count, value);
    }
    void add(U32 w, U32 h) noexcept {
        if (count >= 64 || w < 640 || h < 480 || w > 65535 || h > 65535) return;
        const U32 value = pack(w, h);
        if (contains(value)) return;
        int i = count++;
        while (i > 0 && values[i - 1] > value) {
            values[i] = values[i - 1];
            --i;
        }
        values[i] = value;
    }
};

// Generated from re-stta v0.3.2 src/setup/patchcore.h (Apache-2.0).
// @UPSTREAM_UI_GAME_MODE@

inline Profile choose(U32 w, U32 h, U32 mode, U32 ui, const Modes& modes) noexcept {
    if (mode > 2 || w < 640 || h < 480 || w > 16384 || h > 16384) return {};
    const U32 output = Modes::pack(w, h);
    if (!modes.contains(output)) return {};
    const U32 game = mode == 2 ? output : ui_game_mode(w, h, ui <= 3 ? ui : 0u, modes.values, modes.count);
    const U32 gw = game >> 16, gh = game & 0xffffu;
    if (!gw || !gh) return {};
    return {w, h, mode, std::min(w / gw, h / gh), gw, gh};
}
} // namespace fw031::display
