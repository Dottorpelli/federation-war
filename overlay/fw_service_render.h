#pragma once
#include "fw_hud_text.h"
#include "fw_service_atlas.h"
#include <array>
#include <cmath>
#include <cstdio>
#include <new>
#include <optional>
#include <string>

namespace fw031::service {
namespace render {
// The native loader keys filenames on at most 40 characters and can add
// "_l" before the extension. A content key also avoids an old disk cache
// entry after an art change. Both names share identical straight RGBA.
inline std::string generate(int scale) noexcept {
    try {
        const auto image=atlas::build(scale);
        if(image.empty()) return {};
        const auto hash=hud_text::hash_bytes(14695981039346656037ull,image.data(),image.size());
        char relative[96]{};
        std::snprintf(relative,sizeof(relative),"FederationWar\\cache\\hud-fonts\\fw_service_v1_%016llx.ppm",
                      static_cast<unsigned long long>(hash));
        char absolute[MAX_PATH]{};
        const DWORD length=GetFullPathNameA(relative,MAX_PATH,absolute,nullptr);
        // Include both the low-detail suffix and write_atlas's ".tmp".
        if(!length||length>=MAX_PATH-6||!hud_text::ensure_cache_directory()) return {};
        std::string path(absolute,length);
        const auto low=path.substr(0,path.size()-4)+"_l.ppm";
        if(!hud_text::write_atlas(path,image,atlas::dimension)||
           !hud_text::write_atlas(low,image,atlas::dimension)) return {};
        return path;
    } catch(const std::bad_alloc&) {return {};}
}

struct Frame {
    void* view=nullptr;
    void* display=nullptr;
    int scale=0;
    std::uint32_t texture=0;
    bool ready=false;
};
inline Frame& frame() noexcept {static Frame value;return value;}

inline bool submit(void* view,int id,float x,float y) noexcept {
    if(!view||!std::isfinite(x)||!std::isfinite(y)) return false;
    void* const display=hud_field<void*>(view,0x50);
    if(!display) return false;
    const int scale=atlas::scale_for_percent(hud_raster_percent_for_view(view));
    auto& current=frame();
    if(current.view!=view||current.display!=display||current.scale!=scale) {
        current={view,display,scale};
        // Generate only the densities actually displayed. Remember failed
        // writes too, so a read-only installation never retries per frame.
        static std::array<std::optional<std::string>,atlas::max_scale> paths{};
        auto& path=paths[static_cast<std::size_t>(scale-1)];
        if(!path) path.emplace(generate(scale));
        current.ready=!path->empty()&&hud_get_texture_ready(display,path->c_str(),current.texture);
    } else if(current.ready&&!hud_texture_ready(display,current.texture)) {
        current.ready=false;
    }
    if(!current.ready) return false;
    const auto logical=atlas::cell(id,1);
    const auto source=atlas::cell(id,scale);
    hud_text::Picture picture{};
    picture.width=logical.width;
    picture.height=logical.height;
    picture.texture=current.texture;
    // Native POINT samples at pixel centres. Cell edges are exact fractions
    // of 512, so a half-texel correction here would shift the last sample.
    constexpr float step=1.f/atlas::dimension;
    picture.u=static_cast<float>(source.x)*step;
    picture.v=static_cast<float>(source.y)*step;
    picture.du=static_cast<float>(source.width)*step;
    picture.dv=static_cast<float>(source.height)*step;
    const auto quad=re::orig<int __cdecl(void*,void*,float,float,std::uint32_t,std::uint32_t)>(0x53a900);
    return quad(view,&picture,x,y,0x3f800000u,0xffffffffu)!=0;
}
} // namespace render

// Begin each profile paint with no retained native handles, even if a
// display reset reused the previous display object's address.
inline void begin_frame() noexcept {render::frame()={};}
inline bool draw(void* view,int id,float x,float y) noexcept {
    return id>=0&&id<atlas::ribbons&&render::submit(view,id,x,y);
}
inline bool draw_arrow(void* view,bool next,float x,float y) noexcept {
    return render::submit(view,atlas::ribbons+(next?1:0),x,y);
}
} // namespace fw031::service
