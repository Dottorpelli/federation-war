#pragma once
#include "fw_service_art.h"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace fw031::service::atlas {
inline constexpr int dimension=512;
inline constexpr int ribbons=56;
inline constexpr int count=ribbons+2;
inline constexpr int max_scale=4;
struct Cell {int x,y,width,height;};

// Integer output ratios map 1:1. For a fractional raster use the next
// higher density, up to 4x, without changing the controls' logical sizes.
constexpr int scale_for_percent(int percent) noexcept {
    return ((std::clamp)(percent,100,100*max_scale)+99)/100;
}

// Thirteen rows of four bars, then two rows of two beside the taller
// arrows. Even at 4x the 128x34 slots leave at least two transparent
// texels between adjacent cells and at the edges of the atlas.
constexpr Cell cell(int id,int scale) noexcept {
    if(id<0||id>=count||scale<1||scale>max_scale) return {};
    constexpr int full_rows=13,split=full_rows*4;
    if(id>=ribbons) {
        const int col=2+id-ribbons;
        const int width=12*scale,height=10*scale;
        return {col*128+(128-width)/2,1+full_rows*34+(68-height)/2,width,height};
    }
    const int row=id<split?id/4:full_rows+(id-split)/2;
    const int col=id<split?id%4:(id-split)%2;
    const int width=30*scale,height=8*scale;
    return {col*128+(128-width)/2,1+row*34+(34-height)/2,width,height};
}

constexpr std::size_t offset(int x,int y) noexcept {
    return static_cast<std::size_t>(y*dimension+x)*4u;
}

inline std::vector<std::uint8_t> build(int scale) {
    if(scale<1||scale>max_scale) return {};
    std::vector<std::uint8_t> image(dimension*dimension*4u,0);
    for(int id=0;id<count;++id) {
        const auto tile=cell(id,scale);
        const auto source=art::pixels(id,tile.width,tile.height);
        const auto stride=static_cast<std::size_t>(tile.width)*4u;
        if(source.size()!=stride*static_cast<std::size_t>(tile.height)) return {};
        for(int y=0;y<tile.height;++y)
            std::copy_n(source.data()+static_cast<std::size_t>(y)*stride,stride,
                        image.data()+offset(tile.x,tile.y+y));
    }
    return image;
}
} // namespace fw031::service::atlas
