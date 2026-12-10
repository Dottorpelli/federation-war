#pragma once
#include "fw_hud_detail_catalog.h"
#include "fw_visual_texture_rules.h"

namespace fw031::briefing_precision {
namespace pixels=fw031::texture_hd;
using Cell=fw031::hud_detail::Cell;
inline constexpr pixels::Format rgba8{32,0xff0000u,0xff00u,0xffu,0xff000000u};
inline constexpr std::uint64_t setup2_rgba_fingerprint=0x7828e6f5b6e05881ull;

// These are the installed, isolated 32px equipment/unit pictures. A known
// filename alone is insufficient: apply() also requires one exact full cell.
inline constexpr std::array<std::string_view,44> unit_names{
    "cameraman.ppm",
    "capfe_32_fem.ppm",
    "capma_32.ppm",
    "chaplin_32.ppm",
    "colonel_owen_32.ppm",
    "com1_32_a1.ppm",
    "com1_32_d1.ppm",
    "com1_32_j1.ppm",
    "com2_32_a1.ppm",
    "com2_32_d1.ppm",
    "com2_32_j1.ppm",
    "com3_32_a1.ppm",
    "com3_32_d1.ppm",
    "com3_32_j1.ppm",
    "crmajor_bishop32.ppm",
    "engineer.ppm",
    "enign_desilva32.ppm",
    "major_munroe32.ppm",
    "mar1_32_a1.ppm",
    "mar1_32_d1.ppm",
    "mar1_32_j1.ppm",
    "mar2_32_a1.ppm",
    "mar2_32_d1.ppm",
    "mar2_32_j1.ppm",
    "mar3_32_a1.ppm",
    "mar3_32_d1.ppm",
    "mar3_32_j1.ppm",
    "medic.ppm",
    "medic_fem.ppm",
    "mist_32.ppm",
    "psyker_32.ppm",
    "psyker_fem.ppm",
    "sco1_32_a1.ppm",
    "sco1_32_d1.ppm",
    "sco1_32_j1.ppm",
    "sco2_32_a1.ppm",
    "sco2_32_d1.ppm",
    "sco2_32_j1.ppm",
    "sco3_32_a1.ppm",
    "sco3_32_d1.ppm",
    "sco3_32_j1.ppm",
    "sergeant_nixon_32.ppm",
    "sergeant_peatree32.ppm",
    "tcapfebutton_32.ppm",
};
inline constexpr std::array<std::string_view,104> equipment_names{
    "binoc1.ppm",
    "binoc2.ppm",
    "binoc3.ppm",
    "binoc4.ppm",
    "boost1.ppm",
    "boost2.ppm",
    "boost3.ppm",
    "boost4.ppm",
    "captroop32.ppm",
    "com1_32_a1.ppm",
    "com1_32_d1.ppm",
    "com1_32_j1.ppm",
    "com1d132.ppm",
    "com2_32_a1.ppm",
    "com2_32_d1.ppm",
    "com2_32_j1.ppm",
    "com2d132b.ppm",
    "com3_32_a1.ppm",
    "com3_32_d1.ppm",
    "com3_32_j1.ppm",
    "com3d132.ppm",
    "comm1.ppm",
    "comm2.ppm",
    "comm3.ppm",
    "comm4.ppm",
    "engd132.ppm",
    "grenhi.ppm",
    "grenhi1.ppm",
    "harness1.ppm",
    "harness2.ppm",
    "harness3.ppm",
    "harness4.ppm",
    "landmine1.ppm",
    "landmine2.ppm",
    "landmine3.ppm",
    "landmine4.ppm",
    "mar1_32_a1.ppm",
    "mar1_32_d1.ppm",
    "mar1_32_j1.ppm",
    "mar1d132.ppm",
    "mar2_32_a1.ppm",
    "mar2_32_d1.ppm",
    "mar2_32_j1.ppm",
    "mar2d132.ppm",
    "mar3_32.ppm",
    "mar3_32_a1.ppm",
    "mar3_32_d1.ppm",
    "mar3_32_j1.ppm",
    "medevac32.ppm",
    "medic.ppm",
    "medpack1.ppm",
    "medpack2.ppm",
    "medpack3.ppm",
    "medpack4.ppm",
    "myst32.ppm",
    "nova.ppm",
    "sco1_32_a1.ppm",
    "sco1_32_d1.ppm",
    "sco1_32_j1.ppm",
    "sco1d132.ppm",
    "sco2_32_a1.ppm",
    "sco2_32_d1.ppm",
    "sco2_32_j1.ppm",
    "sco2d132.ppm",
    "sco3_32_a1.ppm",
    "sco3_32_d1.ppm",
    "sco3_32_j1.ppm",
    "sco3d132.ppm",
    "spray1.ppm",
    "spray2.ppm",
    "spray3.ppm",
    "spray4.ppm",
    "targsys1.ppm",
    "targsys2.ppm",
    "targsys3.ppm",
    "targsys4.ppm",
    "weapn_capture1.ppm",
    "weapn_capture2.ppm",
    "weapn_chaincan1.ppm",
    "weapn_chaincan2.ppm",
    "weapn_flame1.ppm",
    "weapn_flame2.ppm",
    "weapn_flame3.ppm",
    "weapn_flame4.ppm",
    "weapn_gren1.ppm",
    "weapn_litecan1.ppm",
    "weapn_litecan2.ppm",
    "weapn_literif1.ppm",
    "weapn_literif2.ppm",
    "weapn_missile1.ppm",
    "weapn_missile2.ppm",
    "weapn_missile3.ppm",
    "weapn_missile4.ppm",
    "weapn_morita1.ppm",
    "weapn_morita2-.ppm",
    "weapn_plas1.ppm",
    "weapn_plas2.ppm",
    "weapn_plas3.ppm",
    "weapn_plas4.ppm",
    "weapn_shot1.ppm",
    "weapn_shot2.ppm",
    "weapn_shot3.ppm",
    "weapn_shot4.ppm",
    "weapn_sniper.ppm",
};

enum class Kind { none,thumbnail,emblem };
inline Kind classify(std::string_view name) {
    constexpr std::string_view units="common/unittextures/",equipment="common/textures/";
    if(name=="interface/textures/setup2.ppm") return Kind::emblem;
    if(name.starts_with(units)) {
        const auto file=name.substr(units.size());
        for(const auto known:unit_names) if(file==known) return Kind::thumbnail;
    } else if(name.starts_with(equipment)) {
        const auto file=name.substr(equipment.size());
        for(const auto known:equipment_names) if(file==known) return Kind::thumbnail;
    }
    return Kind::none;
}
inline bool same_cell(Cell a,Cell b) {
    return a.x==b.x&&a.y==b.y&&a.width==b.width&&a.height==b.height;
}
inline bool expected_cells(Kind kind,const std::vector<Cell>& cells) {
    if(kind==Kind::thumbnail) return cells.size()==1u&&same_cell(cells[0],{0,0,32,32});
    if(kind!=Kind::emblem||cells.size()!=2u) return false;
    const Cell top{0,6,256,98},panel{0,131,256,125};
    return (same_cell(cells[0],top)&&same_cell(cells[1],panel))||
           (same_cell(cells[1],top)&&same_cell(cells[0],panel));
}
inline std::uint64_t rgba_fingerprint(const pixels::Image& image) {
    if(!pixels::valid(image)||image.format!=rgba8) return 0;
    std::uint64_t value=0xcbf29ce484222325ull;
    for(unsigned y=0;y<image.height;++y) for(unsigned x=0;x<image.width;++x) {
        const auto p=pixels::pixel(image,x,y);
        for(unsigned shift:{16u,8u,0u,24u}) {
            value^=(p>>shift)&255u;value*=0x100000001b3ull;
        }
    }
    return value;
}
namespace detail {
inline unsigned channel(std::uint32_t color,unsigned index) {
    return (color>>(16u-index*8u))&255u;
}
inline double mask(Kind kind,int x,int y,int width,int height,int factor,std::uint32_t center) {
    if(kind==Kind::emblem) {
        // The original badge's metal is neutral gray. Limit enhancement to
        // its existing warm gold color; no new outline or emblem is drawn.
        const double warmth=(static_cast<double>(channel(center,0))+channel(center,1))*.5-channel(center,2);
        return std::clamp(warmth/12.,0.,1.);
    }
    const int distance=std::min({x,y,width-1-x,height-1-y});
    // Preserve the baked frame exactly, with a second native pixel of fade.
    return std::clamp(static_cast<double>(distance-factor)/factor,0.,1.);
}
} // namespace detail

// Optional post-reconstruction contrast, not additional authored detail.
// Returns true only when bytes changed. Every rejection/allocation failure
// leaves the accepted reconstruction intact. The original source is read-only.
inline bool apply(std::string_view name,const pixels::Image& original,const std::vector<Cell>& cells,
                  int factor,pixels::Image& upscaled) noexcept {
    try {
        const auto kind=classify(name);
        if(kind==Kind::none||(factor!=2&&factor!=4)||!expected_cells(kind,cells)||
           !pixels::valid(original)||!pixels::valid(upscaled)||original.format!=rgba8||upscaled.format!=rgba8) return false;
        const unsigned side=kind==Kind::emblem?256u:32u;
        if(original.width!=side||original.height!=side||upscaled.width!=side*static_cast<unsigned>(factor)||
           upscaled.height!=side*static_cast<unsigned>(factor)) return false;
        if(kind==Kind::emblem&&rgba_fingerprint(original)!=setup2_rgba_fingerprint) return false;
        const int width=static_cast<int>(upscaled.width),height=static_cast<int>(upscaled.height);
        const Cell region=kind==Kind::emblem?Cell{4*factor,147*factor,38*factor,47*factor}:Cell{0,0,width,height};
        const Cell boundary=kind==Kind::emblem?Cell{0,131*factor,width,125*factor}:Cell{0,0,width,height};
        // A complete working copy of the changeable rectangle is enough.
        // upscaled stays immutable until the final non-allocating commit.
        // Maximum temporary storage: 38*47*4*4*4 = 114304 bytes.
        std::vector<std::uint32_t> working(static_cast<std::size_t>(region.width)*static_cast<std::size_t>(region.height));
        bool changed=false;
        constexpr std::array<unsigned,5> weights4{1,4,6,4,1};
        constexpr std::array<unsigned,3> weights2{1,2,1};
        const int radius=factor/2;
        for(int y=region.y;y<region.y+region.height;++y) for(int x=region.x;x<region.x+region.width;++x) {
            const auto center=pixels::pixel(upscaled,static_cast<unsigned>(x),static_cast<unsigned>(y));
            auto result=center;
            const double strength=detail::mask(kind,x,y,width,height,factor,center);
            if((center>>24u)!=0u&&strength>0.) {
                std::array<unsigned,3> low{255,255,255},high{};
                std::array<std::uint64_t,3> weighted{};
                std::uint64_t coverage=0;
                for(int dy=-radius;dy<=radius;++dy) for(int dx=-radius;dx<=radius;++dx) {
                    const auto xx=static_cast<unsigned>(std::clamp(x+dx,boundary.x,boundary.x+boundary.width-1));
                    const auto yy=static_cast<unsigned>(std::clamp(y+dy,boundary.y,boundary.y+boundary.height-1));
                    const auto sample=pixels::pixel(upscaled,xx,yy),alpha=sample>>24u;
                    if(!alpha) continue; // Hidden RGB must never darken a visible edge.
                    const auto wx=factor==4?weights4[static_cast<std::size_t>(dx+radius)]:weights2[static_cast<std::size_t>(dx+radius)];
                    const auto wy=factor==4?weights4[static_cast<std::size_t>(dy+radius)]:weights2[static_cast<std::size_t>(dy+radius)];
                    const auto weight=static_cast<std::uint64_t>(wx)*wy*alpha;
                    coverage+=weight;
                    for(unsigned c=0;c<3;++c) {
                        const auto value=detail::channel(sample,c);
                        weighted[c]+=weight*value;
                        if(dx>=-1&&dx<=1&&dy>=-1&&dy<=1) {
                            low[c]=std::min(low[c],value);high[c]=std::max(high[c],value);
                        }
                    }
                }
                if(coverage) for(unsigned c=0;c<3;++c) {
                    const auto current=detail::channel(center,c);
                    const double blurred=static_cast<double>(weighted[c])/static_cast<double>(coverage);
                    const double precise=std::clamp(current+2.*(current-blurred),
                                                    static_cast<double>(low[c]),static_cast<double>(high[c]));
                    const auto value=static_cast<std::uint32_t>(std::clamp(std::lround(current+(precise-current)*strength),0l,255l));
                    const auto shift=16u-c*8u;
                    result=(result&~(255u<<shift))|(value<<shift);
                }
            }
            const auto index=static_cast<std::size_t>(y-region.y)*static_cast<std::size_t>(region.width)+
                             static_cast<std::size_t>(x-region.x);
            working[index]=result;changed=changed||result!=center;
        }
        if(!changed) return false;
        for(int y=0;y<region.height;++y) for(int x=0;x<region.width;++x)
            pixels::pixel(upscaled,static_cast<unsigned>(region.x+x),static_cast<unsigned>(region.y+y),
                          working[static_cast<std::size_t>(y)*static_cast<std::size_t>(region.width)+static_cast<std::size_t>(x)]);
        return true;
    } catch(...) { return false; }
}
} // namespace fw031::briefing_precision

