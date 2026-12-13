#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <type_traits>

// Owned single-slot image exchange between the Win32 scene adapter
// and the x64 D3D11 renderer. No native game or graphics pointers.
namespace fw::modern {
struct Camera {
    float view[16]; // row vector world -> view, translation at [12..14]
    float sx,sy,cx,cy,a,b,k;
};
inline constexpr std::uint32_t protocol=0x46574d02u;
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
inline std::uint32_t bytes(unsigned w,unsigned h) noexcept {
    return extent(w,h)?256u+w*h*12u:0u;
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
inline std::uint32_t* output(Frame* f) noexcept {return reinterpret_cast<std::uint32_t*>(depth_data(f)+f->width*f->height);}
inline float jitter(unsigned f,unsigned base) noexcept {
    unsigned n=f%32u+1u;float v=0.f,scale=1.f;
    do {scale/=static_cast<float>(base);v+=scale*static_cast<float>(n%base);n/=base;} while(n);
    return v-.5f;
}
} // namespace fw::modern
