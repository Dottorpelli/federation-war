#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace fw031::ui_density {
constexpr std::uint32_t max_vertices = 1000;
constexpr std::uint32_t tl_stride = 32;
constexpr int logical_width = 640, logical_height = 480;
constexpr std::uint64_t maximum_target_pixels = 3840ull * 2160ull;
struct Scale { float x = 1.f, y = 1.f; };
struct Extent { int width = logical_width, height = logical_height; };
struct Viewport {
    std::uint32_t x = 0, y = 0, width = logical_width, height = logical_height;
    float minimum_z = 0.f, maximum_z = 1.f;
};
static_assert(sizeof(Viewport) == 24, "D3DVIEWPORT7 layout");
struct Target {
    std::uintptr_t color = 0, depth = 0;
    Extent size{};
    Viewport viewport{};
};
struct Upgrade {
    bool committed = false, pending_fallback = false, pending_viewport = false;
    bool binding_known = true;
    Target live{}, original{};
};
struct Restoration { bool bound = false, viewport_restored = false; };
struct Binding { bool accepted = false; std::uintptr_t actual = 0; };

// D3D7 can return a failure AND change its render target (including COM refs).
// A successful call establishes the requested target. A failed call requires
// GetRenderTarget; zero means unknown, never "the old target is still bound".
template<class Backend>
Binding bind_target(Backend& api, std::uintptr_t target) noexcept {
    const bool accepted = api.set_target(target);
    return {accepted, accepted ? target : api.bound_target()};
}

// Match the existing published output rectangle exactly. The caller deliberately
// computes that rectangle with the unchanged native logical mode and its
// fit/letterbox rule (640x480 frontend, configured mission canvas otherwise).
// Density selection happens only when the native display is recreated.
inline Extent target_extent(int output_width, int output_height, Extent logical,
                            int maximum_percent = 450) noexcept {
    if(logical.width<=0||logical.height<=0||logical.width>16384||logical.height>16384) return {};
    if (output_width <= logical.width || output_height <= logical.height ||
        output_width > 16384 || output_height > 16384 || maximum_percent <= 100||
        static_cast<std::uint64_t>(logical.width)*logical.height>=maximum_target_pixels) return logical;
    const int cap = std::min(maximum_percent, 450);
    const double pixels=static_cast<double>(output_width)*output_height;
    const double reduction = std::min({1.0, logical.width * cap / (100.0 * output_width),
        logical.height * cap / (100.0 * output_height),std::sqrt(static_cast<double>(maximum_target_pixels)/pixels)});
    return {std::max(logical.width, static_cast<int>(std::floor(output_width * reduction))),
            std::max(logical.height, static_cast<int>(std::floor(output_height * reduction)))};
}
inline Extent target_extent(int output_width,int output_height,int maximum_percent=450) noexcept {
    return target_extent(output_width,output_height,Extent{},maximum_percent);
}
inline Scale scale_for(Extent size,Extent logical={}) noexcept {
    if(logical.width<=0||logical.height<=0) return {};
    return {static_cast<float>(size.width) / static_cast<float>(logical.width),
            static_cast<float>(size.height) / static_cast<float>(logical.height)};
}
inline bool expanded(Scale scale) noexcept {
    return std::isfinite(scale.x) && std::isfinite(scale.y) &&
           scale.x > 1.f && scale.y > 1.f && scale.x <= 4.5f && scale.y <= 4.5f;
}
inline float pixel_coordinate(float value, float scale) noexcept {
    // Native x87_physical_vertex subtracts the verified 0x100231c4 = 0.5.
    // Keep pixel boundaries at -0.5 and target_size-0.5, including 450%.
    return (value + .5f) * scale - .5f;
}
inline bool scale_xy(void* bytes, std::uint32_t count, std::uint32_t stride, Scale scale) noexcept {
    if (!bytes || count > max_vertices || stride != tl_stride || !expanded(scale)) return false;
    auto* out = static_cast<std::uint8_t*>(bytes);
    for (std::uint32_t i = 0; i < count; ++i, out += stride) {
        float xy[2];
        std::memcpy(xy, out, sizeof xy);
        xy[0] = pixel_coordinate(xy[0], scale.x);
        xy[1] = pixel_coordinate(xy[1], scale.y);
        std::memcpy(out, xy, sizeof xy);
    }
    return true;
}

// The native unlock clears the mapped pointers on success. A failed unlock
// leaves them mapped, so restore the exact original XY bits before any retry.
// No batch generation, counters, indices, ownership or allocation path changes.
template<class Unlock>
int finish_vertices(void* bytes, std::uint32_t count, std::uint32_t stride,
                    Scale scale, Unlock unlock) noexcept {
    if (!bytes || count > max_vertices || stride != tl_stride || !expanded(scale)) return unlock();
    std::array<std::array<std::uint32_t, 2>, max_vertices> original{};
    auto* data = static_cast<std::uint8_t*>(bytes);
    for (std::uint32_t i = 0; i < count; ++i) std::memcpy(original[i].data(), data + i * stride, 8);
    scale_xy(data, count, stride, scale);
    const int result = unlock();
    if (result < 0)
        for (std::uint32_t i = 0; i < count; ++i) std::memcpy(data + i * stride, original[i].data(), 8);
    return result;
}

// This transaction is also exercised by the asset-free native-interface mock.
// The original references belong to the caller until a successful commit; the
// new references belong to this function until then. No device is recreated.
template<class Backend>
Upgrade allocate_target(Backend& api, Target original, Extent size, bool needs_depth) noexcept {
    Upgrade result{};
    if (!original.color || !expanded(scale_for(size,original.size))) return result;
    Target high{};
    high.size = size;
    high.viewport.width = static_cast<std::uint32_t>(size.width);
    high.viewport.height = static_cast<std::uint32_t>(size.height);
    const auto release_high = [&] { api.release(high.depth); api.release(high.color); };
    high.color = api.create_color(size);
    if (!high.color) return result;
    if (!api.matches(high.color, size)) { release_high(); return result; }
    if (needs_depth) {
        high.depth = api.create_depth(size);
        if (!high.depth || !api.matches(high.depth, size) || !api.attach(high.color, high.depth)) {
            release_high(); return result;
        }
    }
    if (!api.get_viewport(original.viewport)) { release_high(); return result; }
    // The pinned renderer creates one full-target viewport and clips its TL
    // geometry in logical coordinates. A different driver viewport retains
    // the native path; never silently replace its clip/depth convention.
    const auto& viewport=original.viewport;
    if(viewport.x||viewport.y||viewport.width!=static_cast<std::uint32_t>(original.size.width)||
       viewport.height!=static_cast<std::uint32_t>(original.size.height)||
       !std::isfinite(viewport.minimum_z)||!std::isfinite(viewport.maximum_z)||
       viewport.minimum_z<0.f||viewport.maximum_z>1.f||viewport.minimum_z>viewport.maximum_z) {
        release_high(); return result;
    }
    high.viewport.minimum_z=viewport.minimum_z;
    high.viewport.maximum_z=viewport.maximum_z;
    const Binding selected = bind_target(api, high.color);
    const bool ready = selected.accepted && api.set_viewport(high.viewport) && api.clear(needs_depth);
    if (!ready) {
        const Binding rollback = bind_target(api, original.color);
        if (rollback.actual == original.color) {
            // Even a failed SetRenderTarget can bind the original successfully.
            // Restore its viewport explicitly; D3D7 does not reset it for us.
            result.pending_viewport = !api.set_viewport(original.viewport);
            if (result.pending_viewport) result.original.viewport = original.viewport;
            release_high(); return result;
        }
        result.binding_known = rollback.actual == high.color;
    }
    // Retain both reference sets until the original binding is established.
    // If GetRenderTarget also failed, the caller stages high separately and
    // blocks drawing/presentation instead of publishing an assumed HD target.
    result.committed = true;
    result.pending_fallback = !ready;
    result.live = high;
    result.original = original;
    return result;
}
template<class Backend>
Restoration restore_target(Backend& api, const Target& original) noexcept {
    if (!original.color || !api.restore(original.color) ||
        (original.depth && !api.restore(original.depth))) return {};
    const Binding binding = bind_target(api, original.color);
    if (binding.actual != original.color) return {};
    return {true, api.set_viewport(original.viewport)};
}
} // namespace fw031::ui_density
