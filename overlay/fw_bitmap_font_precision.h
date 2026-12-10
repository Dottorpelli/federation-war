#pragma once
// Refine only the authenticated native BigItalic bitmap. Native glyph cells,
// advances, UVs, draw tint and the rotated title route remain untouched.
#include "fw_hud_detail_catalog.h"
#include "fw_visual_texture_source.h"
#include <cmath>

namespace fw031::bitmap_font_precision {
namespace detail {
namespace pixels=texture_hd;
using hud_detail::Cell;

struct Glyph { unsigned code; Cell cell; };
// Geometry from fonts/font.b2d and Fonts_eng.b2d; the last seven cells are
// the additional characters in Fonts_ger.b2d. No original pixel data is stored.
inline constexpr std::array<Glyph,73> glyphs{{
    {48,{4,131,7,7}}, {49,{16,131,4,7}}, {50,{26,131,7,7}},
    {51,{37,131,8,7}}, {52,{49,131,8,7}}, {54,{74,131,7,7}},
    {55,{86,131,7,7}}, {56,{98,131,6,7}}, {57,{110,131,6,7}},
    {67,{31,144,6,7}}, {66,{18,144,7,7}}, {69,{56,144,7,7}},
    {70,{68,144,7,7}}, {72,{94,144,7,7}}, {74,{117,144,6,7}},
    {75,{129,144,8,7}}, {76,{142,144,7,7}}, {77,{155,144,9,7}},
    {78,{170,144,7,7}}, {79,{185,144,6,7}}, {81,{211,144,7,8}},
    {82,{224,144,7,7}}, {84,{4,159,6,7}}, {86,{28,159,7,7}},
    {87,{40,159,11,7}}, {88,{55,159,8,7}}, {89,{68,159,7,7}},
    {90,{80,159,7,7}}, {97,{4,172,6,7}}, {99,{27,172,6,7}},
    {105,{102,172,3,7}}, {107,{118,172,7,7}}, {109,{138,172,10,7}},
    {104,{91,172,6,7}}, {110,{153,172,7,7}}, {111,{165,172,6,7}},
    {112,{176,172,7,9}}, {113,{188,172,6,9}}, {114,{199,172,5,7}},
    {115,{209,172,6,7}}, {116,{220,172,5,7}}, {117,{230,172,7,7}},
    {118,{3,185,8,7}}, {119,{15,185,9,7}}, {120,{29,185,7,7}},
    {122,{53,185,6,7}}, {91,{92,159,4,8}}, {93,{110,159,3,8}},
    {92,{101,159,4,7}}, {106,{110,171,3,10}}, {53,{62,131,7,7}},
    {102,{60,172,6,7}}, {101,{49,172,7,7}}, {100,{38,172,6,7}},
    {32,{243,169,6,7}}, {68,{43,144,7,7}}, {80,{198,144,7,7}},
    {65,{4,144,8,7}}, {71,{81,144,7,7}}, {73,{108,144,3,7}},
    {83,{238,144,6,7}}, {85,{16,159,7,7}}, {98,{15,172,7,7}},
    {103,{79,172,6,9}}, {108,{130,172,2,7}}, {121,{41,185,6,9}},
    {246,{84,185,6,7}}, {252,{94,185,5,7}}, {223,{102,185,7,7}},
    {196,{113,185,8,7}}, {214,{123,185,7,7}}, {220,{132,185,7,7}},
    {228,{74,185,6,7}}
}};
inline constexpr std::size_t base_glyphs=66u;
inline constexpr std::size_t max_mask_pixels=11u*10u*16u;
struct Mask {
    int width=0,height=0;
    std::array<std::uint8_t,max_mask_pixels> alpha{};
};
inline bool valid(const Mask& mask) {
    return mask.width>0&&mask.height>0&&mask.width<=44&&mask.height<=40&&
        static_cast<std::size_t>(mask.width)*static_cast<std::size_t>(mask.height)<=max_mask_pixels;
}
inline std::size_t count(const Mask& mask) {
    return static_cast<std::size_t>(mask.width)*static_cast<std::size_t>(mask.height);
}
inline std::size_t index(int x,int y,int width) {
    return static_cast<std::size_t>(y)*static_cast<std::size_t>(width)+static_cast<std::size_t>(x);
}
inline std::uint64_t mass(const Mask& mask) {
    std::uint64_t total=0;
    for(std::size_t i=0;i<count(mask);++i) total+=mask.alpha[i];
    return total;
}
inline bool same_cell(Cell a,Cell b) {
    return a.x==b.x&&a.y==b.y&&a.width==b.width&&a.height==b.height;
}
inline bool overlaps(Cell a,Cell b) {
    return a.x<b.x+b.width&&b.x<a.x+a.width&&a.y<b.y+b.height&&b.y<a.y+a.height;
}
inline bool cells_match(const std::vector<Cell>& cells) {
    if(cells.empty()||cells.size()>8192u) return false;
    std::array<bool,glyphs.size()> found{};
    for(const auto c:cells) {
        if(c.x<0||c.y<0||c.width<=0||c.height<=0||c.width>256||c.height>256||
           c.x>256-c.width||c.y>256-c.height) return false;
        for(std::size_t i=0;i<glyphs.size();++i) {
            if(same_cell(c,glyphs[i].cell)) found[i]=true;
            else if(overlaps(c,glyphs[i].cell)) return false;
        }
    }
    return std::all_of(found.begin(),found.begin()+static_cast<std::ptrdiff_t>(base_glyphs),
                       [](bool value) { return value; });
}
inline bool original_atlas(const pixels::Image& source) {
    if(!pixels::valid(source)||source.width!=256u||source.height!=256u||source.format!=pixels::source_rgba8)
        return false;
    std::uint64_t hash=14695981039346656037ull;
    for(std::uint32_t y=0;y<source.height;++y) for(std::uint32_t x=0;x<source.width;++x) {
        const auto value=pixels::pixel(source,x,y);
        if((value&0xffffffu)!=0xffffffu) return false;
        hash^=value>>24u;
        hash*=1099511628211ull;
    }
    return hash==0xbe4ae1fca7145a33ull;
}
inline Mask read_mask(const pixels::Image& image,Cell cell,int factor) {
    Mask mask;
    mask.width=cell.width*factor; mask.height=cell.height*factor;
    for(int y=0;y<mask.height;++y) for(int x=0;x<mask.width;++x)
        mask.alpha[index(x,y,mask.width)]=static_cast<std::uint8_t>(pixels::pixel(image,
            static_cast<std::uint32_t>(cell.x*factor+x),static_cast<std::uint32_t>(cell.y*factor+y))>>24u);
    return mask;
}
inline double cubic(double value) {
    value=std::abs(value);
    if(value<=1.0) return 1.5*value*value*value-2.5*value*value+1.0;
    if(value<2.0) return -0.5*value*value*value+2.5*value*value-4.0*value+2.0;
    return 0.0;
}
inline double sample(const Mask& source,int x,int y) {
    return source.alpha[index(std::clamp(x,0,source.width-1),std::clamp(y,0,source.height-1),source.width)];
}
inline bool reconstruct(const Mask& source,int factor,Mask& output) {
    if(!valid(source)||source.width>11||source.height>10||(factor!=2&&factor!=4)) return false;
    Mask result;
    result.width=source.width*factor; result.height=source.height*factor;
    const auto size=count(result);
    std::array<double,max_mask_pixels> raw{},fraction{};
    for(int y=0;y<result.height;++y) {
        const double sy=(static_cast<double>(y)+0.5)/static_cast<double>(factor)-0.5;
        const int iy=static_cast<int>(std::floor(sy));
        for(int x=0;x<result.width;++x) {
            const double sx=(static_cast<double>(x)+0.5)/static_cast<double>(factor)-0.5;
            const int ix=static_cast<int>(std::floor(sx));
            double value=0.0;
            for(int dy=-1;dy<=2;++dy) for(int dx=-1;dx<=2;++dx)
                value+=sample(source,ix+dx,iy+dy)*cubic(sx-static_cast<double>(ix+dx))*
                    cubic(sy-static_cast<double>(iy+dy));
            double low=255.0,high=0.0;
            for(int dy=0;dy<2;++dy) for(int dx=0;dx<2;++dx) {
                const double nearby=sample(source,ix+dx,iy+dy);
                low=std::min(low,nearby); high=std::max(high,nearby);
            }
            // Clamp the wider cubic stencil to the immediate four source
            // neighbors: no overshoot, ringing or foreign-cell sampling.
            raw[index(x,y,result.width)]=std::clamp(value,low,high);
        }
    }
    const auto target=mass(source)*static_cast<unsigned>(factor*factor);
    const auto coverage=[&](std::size_t i,double bias) {
        if(raw[i]<=0.0) return 0.0;
        if(raw[i]>=255.0) return 255.0;
        return std::clamp((raw[i]-127.5)*1.6+127.5+bias,0.0,255.0);
    };
    double low=-512.0,high=512.0,minimum=0.0,maximum=0.0;
    for(std::size_t i=0;i<size;++i) { minimum+=coverage(i,low); maximum+=coverage(i,high); }
    if(static_cast<double>(target)<minimum||static_cast<double>(target)>maximum) return false;
    // One monotone transfer curve for the entire glyph. Calibrate its offset
    // to the original total alpha, not separate source-pixel constraints.
    for(unsigned iteration=0;iteration<48u;++iteration) {
        const double middle=(low+high)*0.5;
        double sum=0.0;
        for(std::size_t i=0;i<size;++i) sum+=coverage(i,middle);
        if(sum>static_cast<double>(target)) high=middle;
        else low=middle;
    }
    std::array<std::size_t,max_mask_pixels> order{};
    std::uint64_t total=0;
    std::size_t eligible=0;
    for(std::size_t i=0;i<size;++i) {
        const double value=coverage(i,low);
        const auto rounded=static_cast<std::uint8_t>(std::floor(value));
        result.alpha[i]=rounded; total+=rounded;
        fraction[i]=value-static_cast<double>(rounded);
        if(rounded<255u&&fraction[i]>0.0) order[eligible++]=i;
    }
    if(total>target||target-total>eligible) return false;
    std::sort(order.begin(),order.begin()+static_cast<std::ptrdiff_t>(eligible),[&](std::size_t a,std::size_t b) {
        return fraction[a]!=fraction[b]?fraction[a]>fraction[b]:a<b;
    });
    for(std::size_t i=0;i<static_cast<std::size_t>(target-total);++i) ++result.alpha[order[i]];
    output=result;
    return true;
}

struct Shape {
    unsigned islands=0,holes=0;
    int left=0,top=0,right=-1,bottom=-1;
};
inline Shape shape(const Mask& mask,std::uint8_t threshold) {
    Shape result;
    result.left=mask.width; result.top=mask.height;
    std::array<std::uint8_t,max_mask_pixels> visited{};
    std::array<std::size_t,max_mask_pixels> queue{};
    for(int y=0;y<mask.height;++y) for(int x=0;x<mask.width;++x) {
        const auto first=index(x,y,mask.width);
        const bool foreground=mask.alpha[first]>=threshold;
        if(foreground) {
            result.left=std::min(result.left,x); result.right=std::max(result.right,x);
            result.top=std::min(result.top,y); result.bottom=std::max(result.bottom,y);
        }
        if(visited[first]) continue;
        std::size_t head=0,tail=0;
        queue[tail++]=first; visited[first]=1;
        bool border=false;
        while(head<tail) {
            const auto at=queue[head++];
            const int xx=static_cast<int>(at%static_cast<std::size_t>(mask.width));
            const int yy=static_cast<int>(at/static_cast<std::size_t>(mask.width));
            border=border||xx==0||yy==0||xx==mask.width-1||yy==mask.height-1;
            for(int dy=-1;dy<=1;++dy) for(int dx=-1;dx<=1;++dx) {
                // Eight-connected ink / four-connected background form a
                // complementary topology for diagonal strokes and counters.
                if((dx==0&&dy==0)||(!foreground&&dx!=0&&dy!=0)) continue;
                const int nx=xx+dx,ny=yy+dy;
                if(nx<0||ny<0||nx>=mask.width||ny>=mask.height) continue;
                const auto next=index(nx,ny,mask.width);
                if(visited[next]||(mask.alpha[next]>=threshold)!=foreground) continue;
                visited[next]=1; queue[tail++]=next;
            }
        }
        if(foreground) ++result.islands;
        else if(!border) ++result.holes;
    }
    return result;
}
inline bool preserves_shape(const Mask& previous,const Mask& candidate,int factor) {
    if(!valid(previous)||!valid(candidate)||previous.width!=candidate.width||
       previous.height!=candidate.height||(factor!=2&&factor!=4)) return false;
    for(const auto threshold:std::array<std::uint8_t,2>{1u,128u}) {
        const auto before=shape(previous,threshold),after=shape(candidate,threshold);
        if(before.islands!=after.islands||before.holes!=after.holes) return false;
        if(!before.islands) continue;
        // Logical cells/advances are exact. Ink bounding-box edges may move
        // at most half a source texel at either threshold. This does not claim
        // a pointwise distance bound for every reconstructed contour pixel.
        const int limit=factor/2;
        if(std::abs(before.left-after.left)>limit||std::abs(before.top-after.top)>limit||
           std::abs(before.right-after.right)>limit||std::abs(before.bottom-after.bottom)>limit) return false;
    }
    return true;
}
inline bool refine_cells(const pixels::Image& original,const std::vector<Cell>& cells,
                         int factor,pixels::Image& upscaled) {
    if((factor!=2&&factor!=4)||!pixels::valid(original)||!pixels::valid(upscaled)||
       original.width!=256u||original.height!=256u||original.format!=pixels::source_rgba8||
       upscaled.width!=original.width*static_cast<unsigned>(factor)||
       upscaled.height!=original.height*static_cast<unsigned>(factor)||
       upscaled.format!=pixels::source_rgba8||!cells_match(cells)) return false;
    // Copy before changing any texel (1 MiB at 2x, 4 MiB at 4x). Allocation
    // failure, invalid metadata or a rejected atlas leave the already working
    // bitmap result untouched. Accepted glyphs conserve original alpha mass;
    // rejected glyphs keep the prior bitmap, including its existing mass.
    auto result=upscaled;
    bool changed=false;
    for(const auto& glyph:glyphs) {
        const auto cell=glyph.cell;
        if(std::none_of(cells.begin(),cells.end(),[&](Cell c) { return same_cell(c,cell); })) continue;
        const auto source=read_mask(original,cell,1),previous=read_mask(upscaled,cell,factor);
        Mask candidate;
        if(!reconstruct(source,factor,candidate)||!preserves_shape(previous,candidate,factor)) continue;
        for(int y=0;y<candidate.height;++y) for(int x=0;x<candidate.width;++x) {
            const auto px=static_cast<std::uint32_t>(cell.x*factor+x);
            const auto py=static_cast<std::uint32_t>(cell.y*factor+y);
            const auto old=pixels::pixel(result,px,py);
            const auto value=(old&0xffffffu)|(static_cast<std::uint32_t>(candidate.alpha[index(x,y,candidate.width)])<<24u);
            changed=changed||old!=value;
            pixels::pixel(result,px,py,value);
        }
    }
    if(changed) upscaled.pixels.swap(result.pixels);
    return changed;
}
} // namespace detail

inline bool apply(std::string_view name,const texture_hd::Image& original,
                  const std::vector<hud_detail::Cell>& cells,int factor,texture_hd::Image& upscaled) {
    try {
        // The caller supplies the normalized catalog path. Edited/custom
        // fonts, low-resolution aliases and generated Arial atlases retain
        // their existing bitmap or native vector path without substitution.
        if(name!="fonts/textures/font.ppm"||!detail::original_atlas(original)) return false;
        return detail::refine_cells(original,cells,factor,upscaled);
    } catch(...) { return false; }
}
} // namespace fw031::bitmap_font_precision
