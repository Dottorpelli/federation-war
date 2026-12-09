#pragma once
#include "fw_ui_density_rules.h"
#include <windows.h>
#include <cstdio>

namespace fw031::ui_density {
template<class T> inline T& field(void* owner, std::size_t offset) noexcept {
    return *reinterpret_cast<T*>(static_cast<std::uint8_t*>(owner) + offset);
}
template<class Fn> inline Fn* method(void* object, std::size_t offset) noexcept {
    return reinterpret_cast<Fn*>((*static_cast<void***>(object))[offset / 4]);
}
inline void release(std::uintptr_t object) noexcept {
    if (object) {
        auto* p = reinterpret_cast<void*>(object);
        method<unsigned long __stdcall(void*)>(p, 8)(p);
    }
}
struct State {
    bool configured = false, enabled = true, requested_frontend = false;
    bool frontend_enabled = true, scene_enabled = true, frontend = false;
    bool active = false, pending_fallback = false, pending_viewport = false;
    void* owner = nullptr;
    Target original{}, staged{};
    Extent logical{};
    Scale scale{};
    unsigned fallback_count = 0, unsupported_count = 0;
};
inline State& state() noexcept { static State value; return value; }
inline void log(const char* event, Extent raster = {0,0}) noexcept {
    const auto& s=state();
    if(raster.width<=0||raster.height<=0) raster=s.logical;
    char text[320];
    const int count = std::snprintf(text, sizeof text,
        "%s HD: %s; logical=%dx%d raster=%dx%d (density chosen on display creation)\r\n",
        s.frontend?"Frontend":"Scene",event,s.logical.width,s.logical.height,raster.width,raster.height);
    if (count <= 0 || count >= static_cast<int>(sizeof text)) return;
    HANDLE file = CreateFileA("FederationWar\\ui-density.log", FILE_APPEND_DATA,
        FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return;
    DWORD written = 0;
    WriteFile(file, text, static_cast<DWORD>(count), &written, nullptr);
    CloseHandle(file);
}
inline bool configured() noexcept {
    auto& s = state();
    if (!s.configured) {
        s.configured = true;
        char path[MAX_PATH]{};
        const DWORD length = GetFullPathNameA("FederationWar\\ui.ini", MAX_PATH, path, nullptr);
        s.enabled = length && length < MAX_PATH && GetPrivateProfileIntA("HUD", "Detail", 1, path) != 0;
        if(length&&length<MAX_PATH) {
            s.frontend_enabled=GetPrivateProfileIntA("HUD", "FrontendHD", 1, path)!=0;
            s.scene_enabled=GetPrivateProfileIntA("HUD", "SceneHD", 1, path)!=0;
        }
    }
    return s.enabled;
}
class ModeRequest {
    bool previous_;
public:
    ModeRequest(std::uint32_t flags, std::uint32_t width, std::uint32_t height) noexcept
        : previous_(state().requested_frontend) {
        // Native front-end transition: temporary 640x480 with restore-mode flag.
        // A mission deliberately configured at 640x480 must remain native.
        state().requested_frontend = (flags & 0x80u) && width == 640 && height == 480;
    }
    ~ModeRequest() { state().requested_frontend = previous_; }
    ModeRequest(const ModeRequest&) = delete;
    ModeRequest& operator=(const ModeRequest&) = delete;
};
inline bool drawing_blocked(void* owner) noexcept {
    const auto& s = state();
    return s.owner == owner && (s.pending_fallback || s.pending_viewport || s.staged.color);
}
inline Scale raster_scale(void* owner) noexcept {
    const auto& s = state();
    return s.active && s.owner == owner && !drawing_blocked(owner) ? s.scale : Scale{};
}

struct NativeBackend {
    void* owner;
    void* device() const noexcept { return field<void*>(owner, 0x35c); }
    std::uintptr_t create(std::uint32_t* desc) noexcept {
        void* surface = nullptr;
        void* dd = field<void*>(owner, 0x354);
        const int result = method<int __stdcall(void*, void*, void**, void*)>(dd, 0x18)(
            dd, desc, &surface, nullptr);
        if (result < 0) { ui_density::release(reinterpret_cast<std::uintptr_t>(surface)); return 0; }
        return reinterpret_cast<std::uintptr_t>(surface);
    }
    std::uintptr_t create_color(Extent size) noexcept {
        std::uint32_t desc[31]{};
        desc[0] = 0x7c; desc[1] = 7; desc[2] = size.height; desc[3] = size.width;
        desc[0x1a] = 0x2040; // OFFSCREENPLAIN | 3DDEVICE, same format as native backbuffer
        return create(desc);
    }
    std::uintptr_t create_depth(Extent size) noexcept {
        void* format = field<void*>(owner, 0x39c);
        if (!format) return 0;
        std::uint32_t desc[31]{};
        desc[0] = 0x7c; desc[1] = 0x1007; desc[2] = size.height; desc[3] = size.width;
        desc[0x1a] = 0x24000; // ZBUFFER | VIDEOMEMORY, exactly the selected native depth format
        desc[0x12] = 0x20; desc[0x13] = 0x400;
        desc[0x15] = field<std::uint32_t>(format, 0x10);
        desc[0x17] = field<std::uint32_t>(format, 0x18);
        return create(desc);
    }
    bool matches(std::uintptr_t handle, Extent size) noexcept {
        auto* surface = reinterpret_cast<void*>(handle);
        std::uint32_t desc[31]{}; desc[0] = 0x7c;
        return method<int __stdcall(void*, void*)>(surface, 0x58)(surface, desc) >= 0 &&
            desc[3] == static_cast<std::uint32_t>(size.width) &&
            desc[2] == static_cast<std::uint32_t>(size.height);
    }
    bool attach(std::uintptr_t color, std::uintptr_t depth) noexcept {
        auto* surface = reinterpret_cast<void*>(color);
        return method<int __stdcall(void*, void*)>(surface, 0xc)(surface, reinterpret_cast<void*>(depth)) >= 0;
    }
    bool get_viewport(Viewport& viewport) noexcept {
        auto* d = device();
        return method<int __stdcall(void*, Viewport*)>(d, 0x3c)(d, &viewport) >= 0;
    }
    bool set_target(std::uintptr_t surface) noexcept {
        auto* d = device();
        return method<int __stdcall(void*, void*, std::uint32_t)>(d, 0x20)(
            d, reinterpret_cast<void*>(surface), 0u) >= 0;
    }
    std::uintptr_t bound_target() noexcept {
        auto* d = device();
        void* surface = nullptr;
        const int result = method<int __stdcall(void*, void**)>(d, 0x24)(d, &surface);
        if (result < 0 || !surface) return 0;
        // GetRenderTarget returns an additional owning reference. Only retain
        // the borrowed identity backed by the device and our target references.
        const auto identity = reinterpret_cast<std::uintptr_t>(surface);
        ui_density::release(identity);
        return identity;
    }
    bool set_viewport(const Viewport& viewport) noexcept {
        auto* d = device();
        return method<int __stdcall(void*, const Viewport*)>(d, 0x34)(d, &viewport) >= 0;
    }
    bool clear(bool depth) noexcept {
        auto* d = device();
        return method<int __stdcall(void*, std::uint32_t, void*, std::uint32_t,
                                    std::uint32_t, float, std::uint32_t)>(d, 0x28)(
            d, 0u, nullptr, depth ? 3u : 1u, 0u, 1.f, 0u) >= 0;
    }
    bool restore(std::uintptr_t handle) noexcept {
        auto* surface = reinterpret_cast<void*>(handle);
        const int status = method<int __stdcall(void*)>(surface, 0x60)(surface);
        if (status >= 0) return true;
        if (status != static_cast<int>(0x887601c2u)) return false;
        return method<int __stdcall(void*)>(surface, 0x6c)(surface) >= 0;
    }
    void release(std::uintptr_t surface) noexcept { ui_density::release(surface); }
};

inline void publish_target(void* owner, const Target& target) noexcept {
    field<void*>(owner, 0x368) = reinterpret_cast<void*>(target.color);
    field<void*>(owner, 0x36c) = reinterpret_cast<void*>(target.depth);
    field<int>(owner, 0x3ac) = target.size.width;
    field<int>(owner, 0x3b0) = target.size.height;
}
inline void try_upgrade(void* owner, bool independent_target, int output_width, int output_height) noexcept {
    auto& s = state();
    if (!owner || !configured() || s.owner) return;
    const Extent logical{field<int>(owner,0x3ac),field<int>(owner,0x3b0)};
    const bool native_frontend=logical.width==640&&logical.height==480;
    if(logical.width<640||logical.height<480||logical.width>16384||logical.height>16384) return;
    if(s.requested_frontend?(!s.frontend_enabled||!native_frontend):(!s.scene_enabled||native_frontend)) return;
    s.logical=logical; s.frontend=s.requested_frontend;
    if (!independent_target) {
        if (++s.unsupported_count == 1) log("exclusive flip-chain fullscreen uses native fallback; use windowed or borderless for HD");
        return;
    }
    const Extent size = target_extent(output_width, output_height,logical);
    if (!expanded(scale_for(size,logical))) return;
    Target original{};
    original.size=logical;
    original.color = reinterpret_cast<std::uintptr_t>(field<void*>(owner, 0x368));
    original.depth = reinterpret_cast<std::uintptr_t>(field<void*>(owner, 0x36c));
    NativeBackend api{owner};
    const Upgrade result = allocate_target(api, original, size, original.depth != 0);
    if (!result.committed) {
        if (result.pending_viewport) {
            s.owner = owner; s.original = {}; s.original.viewport = result.original.viewport;
            s.pending_viewport = true;
        }
        ++s.fallback_count; log("optional target allocation or validation failed; native target retained"); return;
    }
    s.owner = owner; s.original = result.original;
    s.pending_fallback = result.pending_fallback;
    if (!result.binding_known) {
        s.staged = result.live; s.scale = {}; s.active = false;
        log("target binding unavailable; both targets retained and drawing paused");
        return;
    }
    s.scale = scale_for(result.live.size,logical); s.active = true;
    publish_target(owner, result.live);
    log(result.pending_fallback ? "native target rollback deferred; drawing paused until retry" : "enabled",
        size);
}
inline bool recover_present(void* owner) noexcept {
    auto& s = state();
    if (s.owner != owner) return false;
    NativeBackend api{owner};
    if (s.pending_viewport) {
        if (!api.set_viewport(s.original.viewport)) return false;
        s.original = {}; s.owner = nullptr; s.pending_viewport = false;
        log("native viewport restored after driver retry");
        return true;
    }
    if (!s.active && !s.staged.color) return false;
    const auto result = restore_target(api, s.original);
    if (!result.bound) {
        s.pending_fallback = true;
        if (++s.fallback_count <= 3) log("native target temporarily unavailable; retaining live HD target");
        return false;
    }
    const auto color = s.staged.color ? s.staged.color :
        reinterpret_cast<std::uintptr_t>(field<void*>(owner, 0x368));
    const auto depth = s.staged.color ? s.staged.depth :
        reinterpret_cast<std::uintptr_t>(field<void*>(owner, 0x36c));
    const Viewport original_viewport = s.original.viewport;
    publish_target(owner, s.original);
    s.original = {}; s.staged = {}; s.scale = {}; s.active = false; s.pending_fallback = false;
    s.pending_viewport = !result.viewport_restored;
    s.owner = s.pending_viewport ? owner : nullptr;
    if (s.pending_viewport) s.original.viewport = original_viewport;
    api.release(depth); api.release(color);
    log(result.viewport_restored ? "presentation failed; native target and viewport restored" :
                                   "native target restored; viewport reset was rejected by the driver");
    return true;
}
inline bool ready_for_scene(void* owner) noexcept {
    if (drawing_blocked(owner)) recover_present(owner);
    return !drawing_blocked(owner);
}
inline bool begin_present(void* owner) noexcept { return ready_for_scene(owner); }
inline void restore_depth(void* owner) noexcept {
    if (!state().active || state().owner != owner) return;
    NativeBackend api{owner};
    const auto depth = reinterpret_cast<std::uintptr_t>(field<void*>(owner, 0x36c));
    if (depth && !api.restore(depth)) state().pending_fallback = true;
}
// Called only after the native purge has drawn/released any queued primitives,
// and before native driver_release releases the live color/depth/device fields.
inline void before_driver_release(void* owner) noexcept {
    auto& s = state();
    if (s.owner != owner) return;
    if (s.active) { release(s.original.depth); release(s.original.color); }
    else { release(s.staged.depth); release(s.staged.color); }
    s.original = {}; s.staged = {}; s.owner = nullptr; s.scale = {}; s.active = false;
    s.pending_fallback = false; s.pending_viewport = false;
}

template<class Unlock>
inline int finish_batch(void* owner, void* batch, Unlock native_unlock) noexcept {
    if (!batch || !expanded(raster_scale(owner))) return native_unlock(batch);
    const auto count = field<std::uint32_t>(batch, 0x10);
    if (count > field<std::uint32_t>(batch, 0xc)) return native_unlock(batch);
    return finish_vertices(field<void*>(batch, 0x14), count, field<std::uint32_t>(batch, 8),
                           raster_scale(owner), [&] { return native_unlock(batch); });
}
inline int draw_primitive(void* owner, std::uint32_t type, void* vertices, std::uint32_t count) noexcept {
    if (drawing_blocked(owner)) return -1;
    auto* d = field<void*>(owner, 0x35c);
    using Draw = int __stdcall(void*, std::uint32_t, std::uint32_t, void*, std::uint32_t, std::uint32_t);
    const Scale scale = raster_scale(owner);
    if (!expanded(scale) || !vertices || count > max_vertices)
        return method<Draw>(d, 0x64)(d, type, 0x1c4u, vertices, count, 0u);
    // Every submitted byte is initialized by this copy. Avoid zeroing the
    // entire maximum-sized buffer for each small world particle or line.
    alignas(4) std::array<std::uint8_t, max_vertices * tl_stride> copy;
    std::memcpy(copy.data(), vertices, count * tl_stride);
    scale_xy(copy.data(), count, tl_stride, scale);
    return method<Draw>(d, 0x64)(d, type, 0x1c4u, copy.data(), count, 0u);
}
inline int draw_indexed_batch(void* owner, void* batch) noexcept {
    if (drawing_blocked(owner)) return -1;
    auto* d = field<void*>(owner, 0x35c);
    using Draw = int __stdcall(void*, std::uint32_t, void*, std::uint32_t, std::uint32_t,
                              void*, std::uint32_t, std::uint32_t);
    // XY was transformed once while the original VB was still mapped. Keep the
    // native VB, declared capacity, indices, index count and flags verbatim.
    return method<Draw>(d, 0x80)(d, 4u, field<void*>(batch, 0x28), 0u,
        field<std::uint32_t>(batch, 0xc), field<void*>(batch, 0x2c), field<std::uint32_t>(batch, 0x20), 0u);
}
} // namespace fw031::ui_density
