#pragma once
// Native D3D7 boundary. All resources are borrowed for one render pass.
// No DirectDraw pointer, lock or game matrix crosses the process boundary.
#include "fw_ui_density.h"
#include "modern_client.h"
#include "raster.h"
#include "scene_pixels.h"
#include <ddraw.h>
#include <bit>
#include <cstdio>

namespace fw::modern::legacy {
namespace density = fw031::ui_density;
using density::field;
using Surface = IDirectDrawSurface7;

// Do not infer steady DLSS operation from a one-off successful frame.
// Each scene contributes to a bounded reporting window even if NGX never runs.
enum class Boundary { end_scene, registered_hud, physical_hud };
enum class Skip { none, camera, changed, overlay, host, backoff, target, transfer, native };
struct Scene {
    void* owner = nullptr;
    void* device = nullptr;
    Surface* color = nullptr;
    Surface* z = nullptr;
    unsigned width = 0, height = 0;
    unsigned low_width = 0, low_height = 0;
    float jitter_x=0, jitter_y=0;
    bool world = false, early_hud = false, mixed = false, attempted = false, resolved = false;
    bool registered_hud=false, early_vertices=false, incompatible_scale=false;
    Boundary boundary=Boundary::end_scene;
    Skip reason=Skip::none;
    Camera camera{};
};
// There is a single synchronous native render thread.
inline Scene& scene() noexcept { static Scene value; return value; }

// Do not reduce the raster until this exact surface pair has sustained
// native read / NGX / writeback. A gap requires another warmup.
struct History {
    void* owner=nullptr;
    Surface* color=nullptr;
    Surface* z=nullptr;
    unsigned width=0, height=0, streak=0, phase=0;
    bool same(const Scene& s) const noexcept {
        return s.owner==owner && s.color==color && s.z==z && s.width==width && s.height==height;
    }
};
inline BridgeBudget& budget() noexcept { static BridgeBudget b; return b; }
inline History& history() noexcept { static History value; return value; }
struct Continuity {
    unsigned count=0, rendered=0, reduced=0, physical=0, registered=0, at_end=0;
    unsigned camera=0, changed=0, overlay=0, host=0, backoff=0, target=0, transfer=0;
    unsigned vertices=0, scale=0, idle=0, native=0, full=0;
    void flush() noexcept {
        if (!count) return;
        char line[240]{};
        std::snprintf(line,sizeof line,
            "DLSS window | scenes=%u ok=%u reduced=%u physical=%u root=%u end=%u no_camera=%u mixed=%u early_hud=%u host=%u backoff=%u target=%u transfer=%u early_vb=%u scale=%u native=%u full=%u",
            count,rendered,reduced,physical,registered,at_end,camera,changed,overlay,host,backoff,target,transfer,vertices,scale,native,full);
        client::log(line);
        *this={};
    }
    void record(const Scene& s) noexcept {
        if (!s.owner || (!s.world&&!s.registered_hud)) {
            if (count && ++idle>=8u) flush();
            return;
        }
        idle=0;
        if (s.early_vertices) ++vertices;
        if (s.incompatible_scale) ++scale;
        if (s.resolved) {
            ++rendered;
            if (s.low_width==s.width && s.low_height==s.height) ++full;
            else if (s.low_width) ++reduced;
            if (s.boundary==Boundary::physical_hud) ++physical;
            else if (s.boundary==Boundary::registered_hud) ++registered;
            else ++at_end;
        } else {
            switch (s.reason) {
                case Skip::native: ++native; break;
                case Skip::camera: ++camera; break;
                case Skip::changed: ++changed; break;
                case Skip::overlay: ++overlay; break;
                case Skip::host: ++host; break;
                case Skip::backoff: ++backoff; break;
                case Skip::target: ++target; break;
                case Skip::transfer: ++transfer; break;
                default: if (!s.world) ++camera; else ++target; break;
            }
        }
        if (++count==240u) flush();
    }
};
inline Continuity& continuity() noexcept { static Continuity value;return value; }
void before_physical_hud(void* owner) noexcept;
inline void try_reduce(Scene& s) noexcept;
struct NextWorld {
    void* owner=nullptr;
    unsigned width=0,height=0,rest=0;
};
inline NextWorld& next_world() noexcept {static NextWorld value;return value;}
inline void begin(void* owner) noexcept {
    auto& r=capture::recorder();
    r.release();
    auto& s = scene();
    if (s.owner) { continuity().record(s);skip();history()={}; }
    s = {};
    if (client::enabled() && owner && field<int>(owner,0x1ac)==1 && field<int>(owner,0x1b4)==1) s.owner = owner;
    static bool announced=false;
    if (s.owner && !announced) { client::log("D3D7 bridge ready, waiting for a mission");announced=true; }
    raster::begin(s.owner);
    // Launch only after seeing a real mission camera. From the following
    // BeginScene, collect even the batches that precede that callback.
    auto& next=next_world();
    if(!s.owner||!client::geometry()||next.owner!=s.owner) return;
    if(next.rest) {--next.rest;return;}
    if((client::adaptive()&&budget().native)||density::drawing_blocked(owner)||
       (density::state().active&&density::state().frontend)||
       field<unsigned>(owner,0x3ac)!=next.width||field<unsigned>(owner,0x3b0)!=next.height) return;
    if(ready(next.width,next.height)) r.begin(owner);
}
inline void end() noexcept {
    auto& s = scene();
    capture::recorder().replay(nullptr);
    if(!s.world&&next_world().owner!=s.owner) next_world()={};
    raster::end();
    continuity().record(s);
    if (!s.resolved || s.mixed) { skip(); history()={}; }
    s = {};
}
inline void hud_draw(void* owner) noexcept {
    auto& s = scene();
    if (s.owner && owner == s.owner && !s.attempted) s.early_hud = true;
}
inline void before_clear(void* owner) noexcept {
    auto& r=capture::recorder();
    if(r.owner==owner&&!r.commands.empty()) r.replay("G8 native | mid-scene clear");
}
inline void clear(void* owner, unsigned flags=3u,unsigned color=0u) noexcept {
    auto& r=capture::recorder();
    if(r.owner==owner&&(flags&1u)) r.background=color;
    auto& s=scene();
    if (!s.owner || owner!=s.owner || s.attempted || !(flags&3u)) return;
    if (s.world) { s.mixed=true; return; }
    // A successful full clear discards prior overlay pixels. Geometry that
    // has already been queued stays a barrier to reduced rasterization.
    if ((flags&3u)!=3u || (!s.early_hud&&!s.mixed)) return;
    density::NativeBackend api{owner};
    density::Viewport vp{};
    if (api.bound_target()==reinterpret_cast<std::uintptr_t>(field<Surface*>(owner,0x368)) &&
        api.get_viewport(vp) && !vp.x && !vp.y && vp.width==field<unsigned>(owner,0x3ac) &&
        vp.height==field<unsigned>(owner,0x3b0) && !raster::pass().early) {
        s.early_hud=false; s.mixed=false;
    }
}
inline void world(void* owner, const float* view) noexcept {
    auto& s = scene();
    if (!s.owner || owner!=s.owner || s.attempted) return;
    if (!view || s.world) {
        if (s.owner && !s.world) notice("Missing or non-primary world camera");
        s.mixed = true;
        return;
    }
    s.world = true;
    s.device = field<void*>(owner,0x35c);
    s.color = field<Surface*>(owner,0x368);
    s.z = field<Surface*>(owner,0x36c);
    s.width = field<unsigned>(owner,0x3ac);
    s.height = field<unsigned>(owner,0x3b0);
    const bool geometry=client::geometry();
    if(geometry&&fw::modern::extent(s.width,s.height)&&
       static_cast<std::uint64_t>(s.width)*s.height<=density::maximum_target_pixels) {
        auto& next=next_world();
        if(next.owner!=owner||next.width!=s.width||next.height!=s.height) {
            next={owner,s.width,s.height,0};
            client::log("G8 D3D11 requested | waiting for geometry and x64 host");
            ready(s.width,s.height);
        }
    }
    if ((geometry||client::adaptive()) && fw::modern::extent(s.width,s.height)) {
        auto& b=budget();
        if (b.width!=s.width || b.height!=s.height) {
            b.select(s.width,s.height);
            char size[112]{};
            std::snprintf(size,sizeof(size),"Adaptive DLSS | output %ux%u | checking scene cost",s.width,s.height);
            client::log(size);
        }
        if (client::adaptive()&&b.native) { s.reason=Skip::native;return; }
        if(geometry) {
            auto& r=capture::recorder();
            if(!r.active) {s.reason=next_world().rest?Skip::backoff:Skip::native;return;}
            r.early=static_cast<unsigned>(r.vertices.size());
            s.early_vertices=r.early!=0;
        } else {
            // A world batch already queued at full density cannot be retroactively
            // reduced. Keep its exact pixels instead of sampling down and back up.
            density::Extent logical{};
            s.early_vertices=raster::pass().early;
            s.incompatible_scale=!s.early_vertices && (!field<void*>(owner,0x164) ||
                !raster::logical_extent(owner,{static_cast<int>(s.width),static_cast<int>(s.height)},logical));
            if (s.early_vertices||s.incompatible_scale) {
                s.reason=Skip::native;
                notice(s.early_vertices?"Native scene: world vertices already committed":
                                        "Native scene: incompatible native or SceneHD transform");
                return;
            }
        }
    }
    // Capture the mission projection before any overlay changes render state.
    // 0x1000ca70 uses RHW=k/Z and normalized depth a-b*RHW.
    const auto* vp = &d3d::global<float>(0x100baa94);
    const auto scale = density::raster_scale(owner);
    auto& c = s.camera;
    std::memcpy(c.view,view,sizeof c.view);
    c.sx = vp[0]*scale.x; c.sy = vp[1]*scale.y;
    c.cx = density::pixel_coordinate(vp[2],scale.x);
    c.cy = density::pixel_coordinate(vp[3],scale.y);
    c.a = vp[20]; c.b = vp[21]; c.k = d3d::global<float>(0x100231c0);
    if(!geometry) try_reduce(s);
}
inline bool dimensions(const Scene& s) noexcept {
    return fw::modern::extent(s.width,s.height) &&
           static_cast<std::uint64_t>(s.width)*s.height<=density::maximum_target_pixels;
}
inline bool bound(const Scene& s) noexcept {
    if (!s.device || !s.color || !s.z || s.z==s.color || density::drawing_blocked(s.owner) ||
        field<int>(s.owner,0x1ac)!=1 || field<int>(s.owner,0x1b4)!=1 ||
        field<void*>(s.owner,0x35c)!=s.device || field<Surface*>(s.owner,0x368)!=s.color ||
        field<Surface*>(s.owner,0x36c)!=s.z || field<unsigned>(s.owner,0x3ac)!=s.width ||
        field<unsigned>(s.owner,0x3b0)!=s.height) return false;
    density::NativeBackend api{s.owner};
    density::Viewport vp{};
    if (api.bound_target()!=reinterpret_cast<std::uintptr_t>(s.color) ||
        !api.get_viewport(vp) || vp.x || vp.y || vp.width!=s.width || vp.height!=s.height ||
        vp.minimum_z!=0.f || vp.maximum_z!=1.f) return false;
    DDSCAPS2 caps{}; caps.dwCaps = DDSCAPS_ZBUFFER;
    Surface* attached = nullptr;
    const auto hr = s.color->GetAttachedSurface(&caps,&attached);
    const bool match = SUCCEEDED(hr) && attached==s.z;
    if (attached) attached->Release();
    return match;
}
inline bool legacy_camera(const Camera& c) noexcept {
    // The pinned camera faces -Z. Reversed or degenerate depth is unsupported.
    return fw::modern::valid_camera(c) && c.a>0.f && c.b>0.f && c.k<0.f;
}
enum class Color { invalid, bgrx, rgbx, rgb565, rgb555 };
inline Color format(const DDPIXELFORMAT& p) noexcept {
    if (!(p.dwFlags&DDPF_RGB) || (p.dwFlags&~(DDPF_RGB|DDPF_ALPHAPIXELS))) return Color::invalid;
    const auto r=p.dwRBitMask, g=p.dwGBitMask, b=p.dwBBitMask;
    if (p.dwRGBBitCount==32 && g==0xff00u) {
        if (r==0xff0000u && b==255u) return Color::bgrx;
        if (b==0xff0000u && r==255u) return Color::rgbx;
    }
    if (p.dwRGBBitCount==16 && b==31u) {
        if (r==0xf800u && g==0x7e0u) return Color::rgb565;
        if (r==0x7c00u && g==0x3e0u) return Color::rgb555;
    }
    return Color::invalid;
}
inline std::uint32_t swap_rb(std::uint32_t rgb) noexcept {
    return ((rgb&255u)<<16)|(rgb&0xff00u)|((rgb>>16)&255u);
}
inline std::uint32_t unpack16(unsigned x, bool six) noexcept {
    const unsigned r=x>>(six?11:10)&31u, g=x>>5&(six?63u:31u), b=x&31u;
    return 0xff000000u|((r<<3)|(r>>2))|((six?((g<<2)|(g>>4)):((g<<3)|(g>>2)))<<8)|
           (((b<<3)|(b>>2))<<16);
}
inline std::uint16_t pack16(std::uint32_t rgba, bool six, unsigned original) noexcept {
    const unsigned r=rgba>>3&31u, g=(rgba>>(six?10:11))&(six?63u:31u), b=rgba>>19&31u;
    return static_cast<std::uint16_t>((six?0u:original&0x8000u)|(r<<(six?11:10))|(g<<5)|b);
}
struct ZFormat {
    unsigned bytes=0,shift=0;
    std::uint32_t mask=0;
    float scale=0;
};
inline ZFormat zformat(const DDPIXELFORMAT& p) noexcept {
    if (!(p.dwFlags&DDPF_ZBUFFER) || (p.dwFlags&~(DDPF_ZBUFFER|DDPF_STENCILBUFFER))) return {};
    const std::uint32_t bits=p.dwZBufferBitDepth, mask=p.dwZBitMask;
    if (!((bits==16 && mask==0xffffu) || (bits==24 && mask==0xffffffu) ||
          (bits==32 && (mask==0xffffffffu || mask==0xffffff00u || mask==0x00ffffffu)))) return {};
    if ((p.dwFlags&DDPF_STENCILBUFFER) &&
        (bits!=32u || !p.dwStencilBitMask || (p.dwStencilBitMask&mask))) return {};
    const auto shift=static_cast<unsigned>(std::countr_zero(mask));
    return {bits/8u,shift,mask,1.f/static_cast<float>(mask>>shift)};
}
inline bool describe(Surface* surface, const Scene& s, DDPIXELFORMAT& pixel) noexcept {
    DDSURFACEDESC2 d{}; d.dwSize=sizeof d;
    if (FAILED(surface->GetSurfaceDesc(&d)) || d.dwWidth!=s.width || d.dwHeight!=s.height ||
        (d.ddsCaps.dwCaps3&0xffu) || d.ddpfPixelFormat.dwSize!=sizeof pixel) return false;
    pixel=d.ddpfPixelFormat;
    return true;
}
inline void try_reduce(Scene& s) noexcept {
    const auto& prev=history();
    if (prev.streak<3u || !prev.same(s) || s.early_hud || s.mixed ||
        !dimensions(s) || !legacy_camera(s.camera) || !bound(s)) return;
    auto* const slot=client::link().staging();
    if (!slot || slot->width!=s.width || slot->height!=s.height) return;
    if (slot->source_width<320u || slot->source_height<200u ||
        slot->source_width>=s.width || slot->source_height>=s.height ||
        slot->source_width<s.width/2 || slot->source_height<s.height/2) {
        if (client::adaptive()) s.reason=Skip::native;
        return;
    }
    const auto jx=jitter(prev.phase,2),jy=jitter(prev.phase,3);
    if (!raster::arm(s.owner,slot->source_width,slot->source_height,jx,jy)) {
        s.early_vertices=raster::pass().early;
        s.incompatible_scale=!s.early_vertices;
        if (client::adaptive()) s.reason=Skip::native;
        notice(s.early_vertices?"Keeping full raster: world vertices already committed":
                              "Keeping full raster: incompatible native or SceneHD transform");
        return;
    }
    s.low_width=slot->source_width;s.low_height=slot->source_height;
    s.jitter_x=jx;s.jitter_y=jy;
}
class Locked {
    Surface* surface_=nullptr;
    DDSURFACEDESC2 d_{};
public:
    Locked()=default;
    Locked(const Locked&)=delete;
    Locked& operator=(const Locked&)=delete;
    bool open(Surface* surface, const Scene& s, unsigned bytes, DWORD flags, bool recover=false) noexcept {
        d_.dwSize=sizeof d_;
        auto result=surface->Lock(nullptr,&d_,flags|DDLOCK_DONOTWAIT,nullptr);
        if (result==DDERR_WASSTILLDRAWING) {
            LARGE_INTEGER frequency{},start{},current{};
            if (!QueryPerformanceFrequency(&frequency)||!QueryPerformanceCounter(&start)) return false;
            for (unsigned attempt=0;attempt<128u && result==DDERR_WASSTILLDRAWING;++attempt) {
                SwitchToThread();
                if (!QueryPerformanceCounter(&current)||current.QuadPart-start.QuadPart>=frequency.QuadPart/1000) break;
                d_={};d_.dwSize=sizeof d_;
                result=surface->Lock(nullptr,&d_,flags|DDLOCK_DONOTWAIT,nullptr);
            }
        }
        if (recover && result==DDERR_WASSTILLDRAWING) {
            // A reduced scene is already on screen. Complete a pending color
            // operation so the native stretch can fill the canvas on failure.
            d_={};d_.dwSize=sizeof d_;
            result=surface->Lock(nullptr,&d_,flags|DDLOCK_WAIT,nullptr);
        }
        if (FAILED(result)) return false;
        surface_=surface;
        // Reject non-linear or bottom-up storage. Never infer pitch from width.
        return d_.lpSurface && d_.lPitch>0 && static_cast<unsigned>(d_.lPitch)>=s.width*bytes &&
               d_.lPitch<=65536 && (!(d_.dwFlags&DDSD_WIDTH)||d_.dwWidth==s.width) &&
               (!(d_.dwFlags&DDSD_HEIGHT)||d_.dwHeight==s.height);
    }
    std::uint8_t* row(unsigned y) const noexcept {
        return static_cast<std::uint8_t*>(d_.lpSurface)+static_cast<std::size_t>(d_.lPitch)*y;
    }
    bool close() noexcept {
        auto* surface=surface_;
        surface_=nullptr;
        return !surface || SUCCEEDED(surface->Unlock(nullptr));
    }
    ~Locked() {close();}
};
inline bool read_z(const Scene& s, ZFormat fmt, float* dst) noexcept {
    Locked lock;
    if (!lock.open(s.z,s,fmt.bytes,DDLOCK_READONLY)) return false;
    const auto width=s.low_width?s.low_width:s.width;
    const auto height=s.low_height?s.low_height:s.height;
    if (fmt.bytes==3u && static_cast<unsigned>(lock.row(1)-lock.row(0))>=4u*s.width) return false;
#ifdef FW_SCENE_SIMD2
    const auto pitch=static_cast<std::size_t>(lock.row(1)-lock.row(0));
    // Keep full unsigned 32-bit and packed 24-bit precision on the scalar path.
    if (width && height && (fmt.bytes==2u || (fmt.bytes==4u && (fmt.mask>>fmt.shift)==0xffffffu))) {
        const auto* base=lock.row(0);
        const bool valid=fmt.bytes==2u?pixels::depth<2,0>(base,pitch,width,height,fmt.scale,dst):
            (fmt.shift?pixels::depth<4,8>(base,pitch,width,height,fmt.scale,dst):
                       pixels::depth<4,0>(base,pitch,width,height,fmt.scale,dst));
        return lock.close() && valid;
    }
#endif
    std::uint32_t lo=0xffffffffu, hi=0;
    bool interior=false;
    for (unsigned y=0;y<height;++y) {
        const auto* src=lock.row(y);
        for (unsigned x=0;x<width;++x,src+=fmt.bytes) {
            std::uint32_t raw=0;
            if (fmt.bytes==4) std::memcpy(&raw,src,4);
            else if (fmt.bytes==2) std::memcpy(&raw,src,2);
            else std::memcpy(&raw,src,3);
            raw=(raw&fmt.mask)>>fmt.shift;
            lo=std::min(lo,raw); hi=std::max(hi,raw);
            interior |= raw!=0 && raw!=(fmt.mask>>fmt.shift);
            *dst++=static_cast<float>(raw)*fmt.scale;
        }
    }
    return lock.close() && interior && lo<hi;
}
template<bool Write>
inline void convert(Locked& lock, unsigned width, unsigned height, Color fmt,
                    std::uint32_t* pixels) noexcept {
    const bool wide=fmt==Color::bgrx||fmt==Color::rgbx;
    for (unsigned y=0;y<height;++y) {
        auto* row=lock.row(y);
        unsigned start=0;
#ifdef FW_SCENE_SIMD2
        if (wide) start=fmt==Color::bgrx?fw::modern::pixels::wide<Write,true>(row,pixels,width):
                                          fw::modern::pixels::wide<Write,false>(row,pixels,width);
        else start=fmt==Color::rgb565?fw::modern::pixels::narrow<Write,true>(row,pixels,width):
                                       fw::modern::pixels::narrow<Write,false>(row,pixels,width);
        row+=start*(wide?4u:2u);
        pixels+=start;
#endif
        if (wide) {
            for (unsigned x=start;x<width;++x,row+=4,++pixels) {
                std::uint32_t p;
                std::memcpy(&p,row,4);
                if constexpr (Write) {
                    const auto rgb=fmt==Color::rgbx?*pixels:swap_rb(*pixels);
                    p=(p&0xff000000u)|(rgb&0xffffffu);
                    std::memcpy(row,&p,4);
                } else *pixels=0xff000000u|(fmt==Color::rgbx?p:swap_rb(p));
            }
        } else {
            for (unsigned x=start;x<width;++x,row+=2,++pixels) {
                std::uint16_t p;
                std::memcpy(&p,row,2);
                if constexpr (Write) {
                    p=pack16(*pixels,fmt==Color::rgb565,p);
                    std::memcpy(row,&p,2);
                } else *pixels=unpack16(p,fmt==Color::rgb565);
            }
        }
    }
}
// Expand the current scene in place from bottom right. Each source pixel is
// at or before its destination. This path also works after the IPC slot is
// released. Keep pitch, alpha, unused high bits and row padding intact.
inline void expand(Locked& lock,const Scene& s,unsigned bytes) noexcept {
    for (unsigned y=s.height;y--;) {
        const auto* src=lock.row(y*s.low_height/s.height);
        auto* dst=lock.row(y);
        for (unsigned x=s.width;x--;) {
            const auto sx=x*s.low_width/s.width;
            if (src+sx*bytes!=dst+x*bytes) std::memcpy(dst+x*bytes,src+sx*bytes,bytes);
        }
    }
}
// Only one lock is held, and the renderer sees host memory only. Even on
// timeout or host exit we retain the current compact image for expansion.
inline const char* process(const Scene& s, Frame* slot, Color color, ZFormat z) {
    const bool compact=s.low_width!=0u;
    const bool depth_ok=slot && z.bytes && !s.mixed && !s.early_hud && read_z(s,z,depth_data(slot));
    if (!compact && !depth_ok) return "D3D7 depth unavailable, busy or flat";
    const unsigned bytes=(color==Color::bgrx||color==Color::rgbx)?4u:2u;
    Locked lock;
    if (!lock.open(s.color,s,bytes,0,compact)) return "D3D7 color read/write lock unavailable";
    const char* error=nullptr;
    if (!depth_ok) error="Mixed scene or D3D7 depth unavailable, restoring full canvas";
    else {
        slot->compact=compact?1u:0u;
        slot->jitter_x=s.jitter_x;slot->jitter_y=s.jitter_y;
        convert<false>(lock,compact?s.low_width:s.width,compact?s.low_height:s.height,color,rgb(slot));
        try {
            if (resolve(s.camera,rgb(slot),depth_data(slot),output(slot)))
                convert<true>(lock,s.width,s.height,color,output(slot));
            else error="Host did not resolve this frame";
        } catch (...) {error="Scene resolve failed";}
    }
    if (error && compact) expand(lock,s,bytes);
    if (!lock.close()) return "D3D7 color unlock failed";
    return error;
}
struct Access {
    unsigned failures=0, cooldown=0;
    void failed() noexcept {
        if (++failures>=4u) {
            failures=0;cooldown=120;
            notice("Repeated surface or resolve failure, resting 120 mission frames");
        }
    }
};
inline Access& access_state() noexcept { static Access value;return value; }
inline bool eligible(void* owner, Boundary boundary=Boundary::end_scene) noexcept {
    auto& s=scene();
    if (!owner || s.owner!=owner || s.attempted) return false;
    if (boundary==Boundary::registered_hud) s.registered_hud=true;
    if (!s.world) {
        capture::recorder().replay(nullptr);
        return false;
    }
    if (!dimensions(s)) { capture::recorder().replay(nullptr);s.reason=Skip::target;return false; }
    s.attempted=true;
    s.boundary=boundary;
    if(client::geometry()) {
        auto& r=capture::recorder();
        if(!r.active) return false;
        density::Extent logical{};
        const bool scale=field<void*>(owner,0x164)&&raster::logical_extent(owner,
            {static_cast<int>(s.width),static_cast<int>(s.height)},logical);
        if(!scale||s.early_hud||s.mixed||!legacy_camera(s.camera)||!bound(s)) {
            s.incompatible_scale=!scale;
            s.reason=!scale?Skip::native:s.early_hud?Skip::overlay:s.mixed?Skip::changed:
                     !legacy_camera(s.camera)?Skip::camera:Skip::target;
            r.replay(!scale?"G8 native | scale":s.early_hud?"G8 native | early HUD":
                     s.mixed?"G8 native | mixed camera":!legacy_camera(s.camera)?
                     "G8 native | camera":"G8 native | target");
            return false;
        }
        s.reason=Skip::transfer;
        return true;
    }
    if (!s.low_width && s.reason==Skip::native) return false;
    s.reason=Skip::transfer;
    if (s.low_width) return true; // Always finish a reduced raster, including host failures.
    auto& gate=access_state();
    if (gate.cooldown) { --gate.cooldown;s.reason=Skip::backoff;return false; }
    if (!ready(s.width,s.height)) { s.reason=Skip::host;return false; }
    if (s.early_hud) { s.reason=Skip::overlay;notice("Physical HUD already drawn");return false; }
    if (s.mixed) { s.reason=Skip::changed;notice("Mixed scene or second camera");return false; }
    if (!legacy_camera(s.camera)) { s.reason=Skip::camera;notice("invalid mission camera"); return false; }
    if (!bound(s)) { s.reason=Skip::target;notice("incomplete D3D7 target or viewport"); return false; }
    return true;
}
struct Measurement {
    unsigned frames=0,warm=0;
    long long total=0;
    unsigned long long bytes=0,draws=0,vertices=0,early=0,reused=0;
    void finish(const Scene& s,const capture::Recorder& r,long long us,unsigned size,bool changed) noexcept {
        const auto& m=capture::materials();
        total+=us;bytes+=size;draws+=r.commands.size();vertices+=r.vertices.size();early+=r.early;reused+=r.reused;
        if(m.uploaded) ++warm;
        ++frames;
        if(!changed&&frames<240u) return;
        char line[240]{};
        std::snprintf(line,sizeof line,
            "G8 D3D11 world | %s %ux%u -> %ux%u | native HUD | frames=%u draws=%llu vertices=%llu early=%llu avg_bytes=%llu uploads=%u avg_us=%lld vb_reuse=%llu",
            client::link().dlaa()?"DLAA":"DLSS Quality",s.low_width,s.low_height,s.width,s.height,
            frames,draws/frames,vertices/frames,early,bytes/frames,warm,total/frames,reused);
        client::log(line);
        *this={};
    }
};
template<class Stop,class Start>
inline void resolve_world(Scene& s,Stop stop,Start start) noexcept {
    auto& r=capture::recorder();
    auto* f=client::link().staging();
    DDPIXELFORMAT pixel{};
    if(!r.active||r.commands.empty()||!f||!bound(s)||!describe(s.color,s,pixel)||
       format(pixel)==Color::invalid||s.mixed||s.early_hud||r.target!=s.color||r.dev!=s.device) {
        r.replay("G8 native | changed or empty scene");s.reason=Skip::native;return;
    }
    const Color fmt=format(pixel);
    const bool wide=fmt==Color::bgrx||fmt==Color::rgbx;
    const bool direct=wide&&!(pixel.dwFlags&DDPF_ALPHAPIXELS);
    auto& prev=history();
    const bool changed=!prev.same(s);
    if(changed) {skip();prev={s.owner,s.color,s.z,s.width,s.height,0,0};}
    const auto jx=jitter(prev.phase,2),jy=jitter(prev.phase,3);
    static const long long freq=[] {LARGE_INTEGER t{};return QueryPerformanceFrequency(&t)?t.QuadPart:0LL;}();
    LARGE_INTEGER before{},after{};
    QueryPerformanceCounter(&before);
    if(stop(s.owner)!=1) {
        r.replay("G8 native | EndScene failed");s.reason=Skip::transfer;return;
    }
    // No target or depth lock is held during rendering or IPC. The host can
    // abandon a request without damaging this frame's native fallback.
    const char* error=r.submit(*f,s.camera,jx,jy,direct&&fmt==Color::bgrx);
    if(!error) {
        Locked lock;
        if(!lock.open(s.color,s,wide?4u:2u,direct?DDLOCK_WRITEONLY:0)) error="G8 native | output busy";
        else {
            const auto pitch=s.width*4u;
            if(direct) {
                if(lock.row(1)-lock.row(0)==static_cast<std::ptrdiff_t>(pitch))
                    std::memcpy(lock.row(0),output(f),static_cast<std::size_t>(pitch)*s.height);
                else for(unsigned y=0;y<s.height;++y) std::memcpy(lock.row(y),output(f)+y*s.width,pitch);
            } else convert<true>(lock,s.width,s.height,fmt,output(f));
            if(!lock.close()) error="G8 native | output unlock";
        }
    }
    if(start(s.owner)!=1) {
        r.release();notice("G8 scene restart failed");s.reason=Skip::transfer;return;
    }
    if(error) {
        r.replay(error);s.reason=Skip::native;
        if(client::link().staging()&&std::strcmp(error,"G8 native | warming material cache")!=0) {
            auto& a=access_state();
            a.failed();
            if(a.cooldown) {next_world().rest=a.cooldown;a={};}
        }
        return;
    }
    QueryPerformanceCounter(&after);
    const auto delta=after.QuadPart-before.QuadPart;
    const auto us=delta>0&&freq>0&&delta<freq*60?delta*1000000LL/freq:0LL;
    access_state()={};
    s.low_width=f->source_width;s.low_height=f->source_height;
    s.resolved=true;s.reason=Skip::none;
    const bool expensive=client::adaptive()&&!capture::materials().uploaded&&budget().record(us);
    const auto& header=*stream::Packet(*f).h;
    const auto size=static_cast<unsigned>(sizeof(header)+header.images*sizeof(stream::Image)+
        capture::materials().uploaded+header.commands*sizeof(stream::Draw)+
        header.vertices*sizeof(stream::Vertex)+header.indices*sizeof(stream::I));
    static Measurement samples;
    samples.finish(s,r,us,size,changed||expensive);
    ++prev.phase;
    r.release();
    // The mapping holds the packet header. Only close it after the last
    // read and a successful full-size composite. Quality has its own budget.
    if(expensive) {
        if(client::link().retry_quality()) {
            budget()={};budget().select(s.width,s.height);
            history()={};
        } else client::log("Adaptive DLSS | native next frame | G8 world exceeded 12 ms for 18/24 steady frames");
    }
}

// Only interrupt the native device scene, never the outer SPPD lifecycle:
// SPPD_BeginScene presents the previous frame and must not run twice.
template<class Stop,class Start>
inline void resolve_before_hud(Stop stop,Start start) noexcept {
    auto& s=scene();
    raster::end();
    if(client::geometry()) {resolve_world(s,stop,start);return;}
    DDPIXELFORMAT color{},depth{};
    if (!bound(s) || !describe(s.color,s,color) || format(color)==Color::invalid) {
        s.reason=Skip::target;notice("Unsupported D3D7 color target or multisampling"); return;
    }
    const auto z=describe(s.z,s,depth)?zformat(depth):ZFormat{};
    auto* const slot=client::link().staging();
    if ((!slot||!z.bytes) && !s.low_width) { notice("No scene slot or unsupported depth format"); return; }
    LARGE_INTEGER before{},after{};
    static const long long ticks_per_second=[] {
        LARGE_INTEGER frequency{};
        return QueryPerformanceFrequency(&frequency)?frequency.QuadPart:0LL;
    }();
    QueryPerformanceCounter(&before);
    if (stop(s.owner)!=1) { notice("D3D7 EndScene failed"); return; }
    const char* error=nullptr;
    try { error=process(s,slot,format(color),z); }
    catch (...) { error="D3D7 resolve failed"; }
    // Every successful stop reaches this exact restart, even if a lock,
    // a conversion or the IPC operation failed. Never call Present here.
    if (start(s.owner)!=1) {
        notice("D3D7 scene restart failed");
        return;
    }
    if (error) {
        if (s.mixed) s.reason=Skip::changed;
        else if (s.early_hud) s.reason=Skip::overlay;
        notice(error);access_state().failed();
    }
    else {
        access_state()={};
        s.resolved=true;s.reason=Skip::none;
        auto& prev=history();
        if (!prev.same(s)) prev={s.owner,s.color,s.z,s.width,s.height,0,0};
        if (s.low_width && !prev.phase) {
            char info[132]{};
            std::snprintf(info,sizeof(info),"Reduced world raster active | %ux%u -> %ux%u | native HUD",
                          s.low_width,s.low_height,s.width,s.height);
            client::log(info);
        }
        if (prev.streak<3u) ++prev.streak;
        if (s.low_width) ++prev.phase;
        static unsigned composited=0,window=0,reduced=0;
        static long long ticks=0,end_ticks=0;
        static unsigned ends=0;
        QueryPerformanceCounter(&after);
        const auto elapsed=after.QuadPart-before.QuadPart;
        if (client::adaptive() && ticks_per_second>0 && before.QuadPart>0 && elapsed>0 &&
            elapsed<=ticks_per_second*60 && budget().record(elapsed*1000000LL/ticks_per_second)) {
            char info[192]{};
            std::snprintf(info,sizeof(info),"Adaptive DLSS | native %ux%u next frame | bridge above 12 ms for at least 18/24 frames",
                          s.width,s.height);
            client::log(info);
        }
        ticks+=elapsed;
        if(s.boundary==Boundary::end_scene) {
            end_ticks+=after.QuadPart-before.QuadPart;
            ++ends;
        }
        ++window;
        if (s.low_width) ++reduced;
        if (++composited==1u || composited%240u==0u || budget().native) {
            char info[200]{};
            const auto us=ticks_per_second>0?ticks*1000000/(ticks_per_second*window):0;
            std::snprintf(info,sizeof(info),"DLSS Quality composited before HUD | frames=%u %ux%u reduced=%u/%u mean_bridge_us=%lld",
                          composited,s.width,s.height,reduced,window,us);
            client::log(info);
            const auto mean_us=[](long long sum,unsigned n) {
                return n&&ticks_per_second>0?sum*1000000/(ticks_per_second*n):0LL;
            };
            std::snprintf(info,sizeof(info),"DLSS timing | hud_frames=%u hud_us=%lld end_frames=%u end_us=%lld",
                          window-ends,mean_us(ticks-end_ticks,window-ends),ends,mean_us(end_ticks,ends));
            client::log(info);
            ticks=0;window=0;reduced=0;ends=0;end_ticks=0;
        }
    }
}
} // namespace fw::modern::legacy
