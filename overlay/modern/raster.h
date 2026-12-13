#pragma once
#include "fw_ui_density.h"
#include "world_capture.h"

// D3D7 submits projected XYZRHW vertices. Keep the native or SceneHD target
// and viewport bound. Put the mission in the NGX input rectangle at (0,0).
// The game's camera, clipping planes, layout, mouse mapping and HUD stay native.
namespace fw::modern::raster {
namespace hd = fw031::ui_density;
struct Pass {
    void* owner = nullptr;
    hd::Scale scale{};
    float jx = 0.f, jy = 0.f;
    bool early = false, armed = false;
};
inline Pass& pass() noexcept { static Pass value; return value; }
inline void begin(void* owner) noexcept { pass() = Pass{owner}; }
inline void end() noexcept { pass() = {}; }
inline bool active(void* owner) noexcept {
    const auto& p = pass();
    return p.armed && p.owner == owner;
}

// The caller has checked the actual render target, attached depth and
// full-size viewport. Match the XY transform used by its camera snapshot.
// 0x10005040 copies the logical display mode to the backbuffer size.
// SceneHD alone can subsequently enlarge it. In native mode the density
// state's logical size may still belong to an earlier display or menu.
inline bool logical_extent(void* owner, hd::Extent target, hd::Extent& logical) noexcept {
    const auto& s = hd::state();
    if (hd::drawing_blocked(owner)) return false;
    const auto scale = hd::raster_scale(owner);
    if (!s.active) {
        if (s.owner || scale.x != 1.f || scale.y != 1.f ||
            hd::field<int>(owner,0x1c4) != target.width ||
            hd::field<int>(owner,0x1c8) != target.height) return false;
        logical = target;
        return true;
    }
    if (s.owner != owner || s.frontend || !hd::expanded(scale) ||
        s.logical.width <= 0 || s.logical.height <= 0) return false;
    const auto expected = hd::scale_for(target, s.logical);
    if (scale.x != expected.x || scale.y != expected.y) return false;
    logical = s.logical;
    return true;
}

// A released nonempty VB can be drawn much later. Once its XY has been
// committed at full density we cannot switch scales, even before a Draw call.
inline bool arm(void* owner, unsigned srcW, unsigned srcH, float jx, float jy) noexcept {
    auto& p = pass();
    if (!owner || p.owner != owner || p.armed || p.early ||
        srcW < 320u || srcH < 200u || !hd::field<void*>(owner,0x164) ||
        !std::isfinite(jx) || !std::isfinite(jy) || std::abs(jx) > .5f || std::abs(jy) > .5f)
        return false;
    const hd::Extent target{hd::field<int>(owner,0x3ac), hd::field<int>(owner,0x3b0)};
    hd::Extent logical{};
    if (target.width <= 0 || target.height <= 0 ||
        srcW >= static_cast<unsigned>(target.width) || srcH >= static_cast<unsigned>(target.height) ||
        !logical_extent(owner, target, logical)) return false;
    p.scale = hd::scale_for({static_cast<int>(srcW),static_cast<int>(srcH)}, logical);
    p.jx = jx; p.jy = jy;
    p.armed = true;
    return true;
}

// The physical feature is the HUD. A null feature denotes an immediate
// projected world line. Deferred lines execute after the scene has ended.
inline bool world_draw(void* owner, void* feature, std::uint32_t count) noexcept {
    auto& p = pass();
    if (!count || !owner || owner != p.owner ||
        (feature && feature == hd::field<void*>(owner,0x164))) return false;
    if (!p.armed) p.early = true;
    return p.armed;
}

using XY = std::array<std::uint32_t, 2>;
inline bool valid_batch(void* batch, std::uint32_t count) noexcept {
    return count && count <= hd::max_vertices && count <= hd::field<std::uint32_t>(batch,0xc) &&
           hd::field<std::uint32_t>(batch,8) == hd::tl_stride;
}
inline void transform(std::uint8_t* v, std::uint32_t count, XY* saved) noexcept {
    const auto& p = pass();
    for (std::uint32_t i = 0; i < count; ++i, v += hd::tl_stride) {
        float xy[2];
        if (saved) std::memcpy(saved[i].data(), v, sizeof xy);
        std::memcpy(xy, v, sizeof xy);
        xy[0] = hd::pixel_coordinate(xy[0], p.scale.x) - p.jx;
        xy[1] = hd::pixel_coordinate(xy[1], p.scale.y) - p.jy;
        std::memcpy(v, xy, sizeof xy);
    }
}

template<class Unlock>
inline int finish_batch(void* owner, void* feature, void* batch, Unlock unlock) noexcept {
    auto& recording=capture::recorder();
    if(recording.active) {
        if(recording.finished(owner,feature,batch)) return 0;
        // Copy after the native density transform, before the COM mapping
        // expires. Keep the original VB usable for a native continuation.
        return hd::finish_batch(owner,batch,[&](void* b) {
            recording.mapped(owner,feature,b);
            const int result=unlock(b);
            if(result<0) recording.replay("G8 native | VB unlock");
            return result;
        });
    }
    if (!batch || !world_draw(owner, feature, hd::field<std::uint32_t>(batch,0x10)))
        return hd::finish_batch(owner, batch, unlock);
    auto* v = hd::field<std::uint8_t*>(batch,0x14);
    const auto count = hd::field<std::uint32_t>(batch,0x10);
    if (!v || !valid_batch(batch, count)) return unlock(batch);
    std::array<XY, hd::max_vertices> original;
    transform(v, count, original.data());
    const int hr = unlock(batch);
    // Success invalidates the mapping. Only a failed unlock allows restoration.
    if (hr < 0)
        for (std::uint32_t i = 0; i < count; ++i)
            std::memcpy(v + i*hd::tl_stride, original[i].data(), sizeof(XY));
    return hr;
}

inline int draw_indexed_batch(void* owner, void* feature, void* batch) noexcept {
    // All coordinates were finalized exactly once while the VB was mapped.
    if (!batch) return -1;
    if(capture::recorder().indexed(owner,feature,batch)) return 0;
    const auto indices = hd::field<std::uint32_t>(batch,0x20);
    if (world_draw(owner, feature, indices)) {
        // A failed native unlock leaves the batch mapped with restored XY.
        // Reject that draw and malformed batches instead of mixing resolutions.
        if (hd::field<void*>(batch,0x14) || indices > hd::field<std::uint32_t>(batch,0x1c) ||
            !valid_batch(batch, hd::field<std::uint32_t>(batch,0x10))) return -1;
    }
    return hd::draw_indexed_batch(owner, batch);
}

inline int draw_primitive(void* owner, void* feature, std::uint32_t type,
                          void* vertices, std::uint32_t count) noexcept {
    auto& recording=capture::recorder();
    if(recording.active&&vertices&&count&&count<=hd::max_vertices) {
        alignas(4) std::array<std::uint8_t,hd::max_vertices*hd::tl_stride> full;
        std::memcpy(full.data(),vertices,count*hd::tl_stride);
        hd::scale_xy(full.data(),count,hd::tl_stride,hd::raster_scale(owner));
        if(recording.primitive(owner,feature,type,full.data(),count)) return 0;
    } else if(recording.active&&count) recording.replay("G8 native | invalid primitive");
    if (!world_draw(owner, feature, count))
        return hd::draw_primitive(owner, type, vertices, count);
    // Never mix an unscaled primitive into an already reduced world.
    if (!vertices || count > hd::max_vertices || hd::drawing_blocked(owner)) return -1;
    alignas(4) std::array<std::uint8_t, hd::max_vertices * hd::tl_stride> copy;
    std::memcpy(copy.data(), vertices, count * hd::tl_stride);
    transform(copy.data(), count, nullptr);
    auto* d = hd::field<void*>(owner,0x35c);
    using Draw = int __stdcall(void*, std::uint32_t, std::uint32_t, void*, std::uint32_t, std::uint32_t);
    return hd::method<Draw>(d,0x64)(d, type, 0x1c4u, copy.data(), count, 0u);
}
} // namespace fw::modern::raster
