#pragma once
#include "../letterbox.h"
#include <cstdint>

namespace fw031::display {
using U32 = std::uint32_t;

// The settings dialog owns the display. The menu still uses the original
// coordinate system. Never present it by switching the monitor to 640x480.
struct Profile {
    U32 width = 0, height = 0, mode = 0, scale = 1;
    bool valid() const noexcept { return width != 0; }
    bool desktop() const noexcept { return valid() && mode != 0; }

    void select(bool frontend, U32& w, U32& h, U32& exclusive) const noexcept {
        if (!valid()) return;
        w = frontend ? 640u : width / scale;
        h = frontend ? 480u : height / scale;
        exclusive = 0; // Both fullscreen choices use the native windowed DirectDraw branch.
    }

    bool protects(U32 offset) const noexcept {
        return valid() && (offset == 0x1a0u || offset == 0x1c4u || offset == 0x1c8u);
    }

    d3d::Box view(int w, int h, int logical_w, int logical_h) const noexcept {
        // Fractional fit keeps all four edges visible, including 4.5x at UHD.
        return desktop() ? d3d::letterbox(w, h, logical_w, logical_h)
                         : d3d::fit(w, h, logical_w, logical_h);
    }
};

// Match re-stta 0.3.1 launcher_save and ui_scale_pick. A missing, stale or
// invalid launcher profile must leave the complete original path available.
template<class Listed>
inline Profile choose(U32 w, U32 h, U32 mode, U32 ui, Listed listed) noexcept {
    if (mode > 2 || w < 640 || h < 480 || w > 16384 || h > 16384 || !listed(w, h)) return {};
    U32 factor = mode == 2 ? 1u : (ui && ui <= 3 ? ui : (h + 360u) / 720u);
    while (factor > 1 && (w % factor || h % factor || !listed(w / factor, h / factor))) --factor;
    return {w, h, mode, factor};
}
} // namespace fw031::display
