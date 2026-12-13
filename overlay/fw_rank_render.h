#pragma once
#include "fw_career_runtime.h"
#include "fw_rank_layout.h"
#include "fw_hud_scale.h"
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace fw031 {
// Native 0x34 B2D icon record. Only a local copy is modified, immediately
// submitted to the original quad renderer; native tables remain unchanged.
struct RankPicture {
    int reserved[3]{};
    int ox=0,oy=0,width=12,height=12,flags=0;
    float u=0.f,v=0.f,du=1.f,dv=1.f;
    uint32_t texture=0;
};
static_assert(sizeof(RankPicture)==0x34 && offsetof(RankPicture,texture)==0x30);
static_assert(offsetof(RankPicture,width)==0x14 && offsetof(RankPicture,u)==0x20);
inline bool rank_asset_valid(const char* path) {
    WIN32_FILE_ATTRIBUTE_DATA attrs{};
    if(!GetFileAttributesExA(path,GetFileExInfoStandard,&attrs) ||
       (attrs.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY) ||
       attrs.nFileSizeHigh!=0||attrs.nFileSizeLow!=1048591u) return false;
    std::FILE* file=std::fopen(path,"rb");
    if(!file) return false;
    constexpr char expected[]="P7\n512 512\n255\n";
    char header[sizeof(expected)-1]{};
    const auto count=std::fread(header,1,sizeof(header),file);
    std::fclose(file);
    return count==sizeof(header)&&std::memcmp(header,expected,sizeof(header))==0;
}
inline bool load_rank_picture(void* view,void* soldier,void* native_picture,RankPicture& pic,
                              int size=12,RankStrip* strip=nullptr) {
    if(!view||!soldier||!enabled()) return false;
    const auto tile=rank_sample_tile(size,hud_detail_enabled()?
        hud_raster_percent_for_view(view):100);
    if(tile.size==0) return false;
    const int g=grade(runtime().rules,field<int>(soldier,0x54),field<int>(soldier,0x7c));
    if(g<0||g>=15) return false;
    // Validate the pair once per process, not once per frame. The native
    // loader rewrites to _l in low-detail mode and registers even missing
    // paths, so its successful ID lookup alone is insufficient validation.
    struct Asset {char path[128]{};int valid=0;};
    static std::array<Asset,15> assets{};
    auto& asset=assets[static_cast<std::size_t>(g)];
    if(asset.valid==0) {
        std::snprintf(asset.path,sizeof(asset.path),"FederationWar/ranks/grade%02d_v6.ppm",g);
        char low_path[128]{};
        std::snprintf(low_path,sizeof(low_path),"FederationWar/ranks/grade%02d_v6_l.ppm",g);
        asset.valid=rank_asset_valid(asset.path)&&rank_asset_valid(low_path)?1:-1;
    }
    if(asset.valid!=1) return false;
    void* display=field<void*>(view,0x50);
    if(!display) return false;
    if(native_picture) {
        const int w=field<int>(native_picture,0x14), h=field<int>(native_picture,0x18);
        if(w>=4&&w<=32&&h>=4&&h<=32) {
            std::memcpy(&pic,native_picture,sizeof(pic));
        }
    }
    // Changing source density must not enlarge the badge in layout space.
    pic.width=pic.height=size;
    pic.ox=pic.oy=0;
    pic.u=static_cast<float>(tile.x)/rank_atlas_size;
    pic.v=static_cast<float>(tile.y)/rank_atlas_size;
    pic.du=pic.dv=static_cast<float>(tile.size)/rank_atlas_size;
    // Load through the current native display under a temporary preload scope.
    // An ID without a ready surface must keep the original rank picture.
    const auto resolve=[&](std::uint32_t& id) {return hud_get_texture_ready(display,asset.path,id);};
    return strip?strip->texture(display,static_cast<std::size_t>(g),pic.texture,hud_texture_ready,resolve)
                :resolve(pic.texture);
}
}

