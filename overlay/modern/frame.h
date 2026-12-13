#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <type_traits>

// Owned single-slot image exchange between the Win32 scene adapter
// and the x64 D3D11 renderer. No native game or graphics pointers.
namespace fw::modern {
// 0 = Quality, 1 = force a DLAA attempt, 2 = automatic. Never request
// a 1:1 raster from the old reduced-viewport path. No shared ABI changes.
constexpr bool prefer_dlaa(unsigned w,unsigned h,bool world,unsigned setting) noexcept {
    return world && (setting==1u || (setting==2u && std::uint64_t{w}*h<=2560ull*1600u));
}
// Render-thread policy only. This is not part of the shared Frame ABI.
// Commit to native before transforming the next frame, never mid-draw.
// Ignore isolated slow frames and re-evaluate after a resolution change.
struct BridgeBudget {
    unsigned width=0,height=0,samples=0,slow=0;
    bool native=false;
    void select(unsigned w,unsigned h) noexcept {
        if(width!=w||height!=h) *this={w,h,0,0,false};
    }
    bool record(long long us) noexcept {
        if(native||us<=0) return false;
        if(us>12000) ++slow;
        if(++samples<24u) return false;
        native=slow>=18u;
        samples=slow=0;
        return native;
    }
};

struct Camera {
    float view[16]; // row vector world -> view, translation at [12..14]
    float sx,sy,cx,cy,a,b,k;
};
inline constexpr std::uint32_t protocol=0x46574d03u;
enum class Reply : std::uint32_t { starting, ready, resolved, failed, stop };
struct alignas(8) Frame {
    std::uint32_t version,width,height,reset;
    std::uint64_t request,completed;
    std::uint32_t source_width,source_height;
    Reply state;
    float delta_ms;
    Camera camera;
    std::uint32_t compact;
    float jitter_x,jitter_y;
    char detail[104];
};
static_assert(sizeof(Camera)==92&&sizeof(Frame)==256&&offsetof(Frame,camera)==48);
static_assert(std::is_trivially_copyable_v<Frame>);
inline bool extent(unsigned w,unsigned h) noexcept {
    return w>=320&&h>=200&&w<=8192&&h<=4320&&std::uint64_t{w}*h<=12582912ull;
}
// RGB and depth are idle for a draw stream. Reuse their space for the
// packet, with a minimum working set for smaller output modes.
inline unsigned payload(unsigned w,unsigned h) noexcept {
    return std::max(24u*1024u*1024u,w*h*8u);
}
inline std::uint32_t bytes(unsigned w,unsigned h) noexcept {
    return extent(w,h)?256u+payload(w,h)+w*h*4u:0u;
}
inline bool valid_camera(const Camera& c) noexcept {
    for(float x:c.view) if(!std::isfinite(x)) return false;
    for(float x:{c.sx,c.sy,c.cx,c.cy,c.a,c.b,c.k}) if(!std::isfinite(x)) return false;
    if(std::abs(c.sx)<1.f||std::abs(c.sy)<1.f||std::abs(c.k)<.00001f||
       std::abs(c.b)<.000001f) return false;
    for(unsigned i=0;i<3;++i) for(unsigned j=i;j<3;++j) {
        float dot=0.f;
        for(unsigned t=0;t<3;++t) dot+=c.view[4*i+t]*c.view[4*j+t];
        if(!std::isfinite(dot)||std::abs(dot-(i==j?1.f:0.f))>.04f) return false;
    }
    return true;
}
inline std::uint32_t* rgb(Frame* f) noexcept {return reinterpret_cast<std::uint32_t*>(f+1);}
inline float* depth_data(Frame* f) noexcept {return reinterpret_cast<float*>(rgb(f)+f->width*f->height);}
inline std::uint32_t* output(Frame* f) noexcept {return rgb(f)+payload(f->width,f->height)/4u;}
inline float jitter(unsigned f,unsigned base) noexcept {
    unsigned n=f%32u+1u;float v=0.f,scale=1.f;
    do {scale/=static_cast<float>(base);v+=scale*static_cast<float>(n%base);n/=base;} while(n);
    return v-.5f;
}
} // namespace fw::modern
