#pragma once
#include "fw_hud_detail_catalog.h"
#include "fw_visual_texture_rules.h"
#include <cmath>

namespace fw031::hud_detail {
namespace pixels=fw031::texture_hd;
inline constexpr pixels::Format rgba8{32,0xff0000u,0xff00u,0xffu,0xff000000u};
inline constexpr std::size_t source_header_limit=4096u;
inline constexpr std::size_t source_file_limit=16u*1024u*1024u+source_header_limit;

// Original game P6/P7 files use the four-token legacy PNM header, including
// Photoshop comments, rather than the newer PAM P7 key/value header.
// Read the installed source before the native cache quantizes RGB or alpha.
inline bool source_ppm(std::string_view bytes,int expected_width,int expected_height,
                       pixels::Image& output,bool alpha_required=false) {
    if(bytes.empty()||bytes.size()>source_file_limit||expected_width<=0||expected_height<=0||
       expected_width>2048||expected_height>2048) return false;
    const auto space=[](char c) { return c==' '||c=='\t'||c=='\r'||c=='\n'||c=='\f'||c=='\v'; };
    std::array<std::string_view,4> tokens{};
    std::size_t at=0;
    for(auto& token:tokens) {
        for(;;) {
            while(at<bytes.size()&&at<source_header_limit&&space(bytes[at])) ++at;
            if(at>=bytes.size()||at>=source_header_limit) return false;
            if(bytes[at]!='#') break;
            while(at<bytes.size()&&at<source_header_limit&&bytes[at]!='\n'&&bytes[at]!='\r') ++at;
        }
        const auto begin=at;
        while(at<bytes.size()&&at<source_header_limit&&!space(bytes[at])&&bytes[at]!='#') ++at;
        if(at==begin||at-begin>32u) return false;
        token=bytes.substr(begin,at-begin);
    }
    const bool alpha=tokens[0]=="P7";
    int width=0,height=0,maximum=0;
    if((tokens[0]!="P6"&&!alpha)||(alpha_required&&!alpha)||
       !catalog_detail::integer(tokens[1],width)||!catalog_detail::integer(tokens[2],height)||
       !catalog_detail::integer(tokens[3],maximum)||width!=expected_width||height!=expected_height||maximum!=255)
        return false;
    // Exactly one separator (or CRLF) precedes binary data. Skipping arbitrary
    // whitespace here would eat valid first pixels such as RGB 10,13,32.
    if(at>=bytes.size()||!space(bytes[at])) return false;
    if(bytes[at]=='\r'&&at+1u<bytes.size()&&bytes[at+1u]=='\n') at+=2u;
    else ++at;
    const std::size_t count=static_cast<std::size_t>(width)*static_cast<std::size_t>(height);
    const std::size_t channels=alpha?4u:3u;
    if(bytes.size()-at!=count*channels) return false;
    pixels::Image result{static_cast<std::uint32_t>(width),static_cast<std::uint32_t>(height),rgba8,{}};
    result.pixels.resize(count*4u);
    for(std::size_t i=0;i<count;++i) {
        const auto source=at+i*channels,target=i*4u;
        result.pixels[target]=static_cast<std::uint8_t>(bytes[source+2u]);
        result.pixels[target+1u]=static_cast<std::uint8_t>(bytes[source+1u]);
        result.pixels[target+2u]=static_cast<std::uint8_t>(bytes[source]);
        result.pixels[target+3u]=alpha?static_cast<std::uint8_t>(bytes[source+3u]):255u;
    }
    output=std::move(result);
    return true;
}
inline bool authored_rank_v6(std::string_view name) {
    constexpr std::string_view prefix="federationwar/ranks/grade";
    if(!name.starts_with(prefix)) return false;
    name.remove_prefix(prefix.size());
    if(name.size()<2u||name[0]<'0'||name[0]>'1'||name[1]<'0'||name[1]>'9') return false;
    const int grade=(name[0]-'0')*10+name[1]-'0';
    if(grade>14) return false;
    name.remove_prefix(2u);
    return name=="_v6.ppm"||name=="_v6_l.ppm";
}
inline std::uint64_t surface_bytes(int width,int height,int factor) {
    if(width<=0||height<=0||factor<=0||factor>4||width>2048/factor||height>2048/factor) return 0;
    return static_cast<std::uint64_t>(width)*static_cast<std::uint64_t>(height)*
        static_cast<unsigned>(factor)*static_cast<unsigned>(factor)*4u;
}
inline int density_factor(int baseline,bool adaptive,int width,int height,
                          float span_u,float span_v,float drawn_width,float drawn_height) {
    if(baseline!=2&&baseline!=4) return 1;
    int desired=baseline;
    if(adaptive&&width>0&&height>0&&std::isfinite(span_u)&&std::isfinite(span_v)&&
       std::isfinite(drawn_width)&&std::isfinite(drawn_height)&&span_u>0.f&&span_v>0.f&&
       drawn_width>0.f&&drawn_height>0.f) {
        const float density=std::max(drawn_width/(span_u*static_cast<float>(width)),
                                     drawn_height/(span_v*static_cast<float>(height)));
        if(density>2.0001f) desired=4;
    }
    if(surface_bytes(width,height,desired)) return desired;
    return surface_bytes(width,height,2)?2:1;
}
inline int affordable_factor(int width,int height,int desired,std::uint64_t available) {
    for(int factor:std::array<int,2>{4,2}) {
        const auto bytes=surface_bytes(width,height,factor);
        if(factor<=desired&&bytes&&bytes<=available) return factor;
    }
    return 0;
}
inline bool cell_valid(Cell c,int width,int height) {
    return c.x>=0&&c.y>=0&&c.width>0&&c.height>0&&c.x<=width-c.width&&c.y<=height-c.height;
}
inline bool scaled_cells(const Item& item,int width,int height,std::vector<Cell>& result) {
    if(item.width<=0||item.height<=0||width<=0||height<=0||width>2048||height>2048||item.cells.empty()) return false;
    std::vector<Cell> cells;
    cells.reserve(item.cells.size());
    for(Cell c:item.cells) {
        // Integer cell boundaries must survive low-resolution aliases exactly.
        // Otherwise keep the native texture instead of sampling another glyph.
        const std::int64_t x=static_cast<std::int64_t>(c.x)*width;
        const std::int64_t y=static_cast<std::int64_t>(c.y)*height;
        const std::int64_t w=static_cast<std::int64_t>(c.width)*width;
        const std::int64_t h=static_cast<std::int64_t>(c.height)*height;
        if(x%item.width||w%item.width||y%item.height||h%item.height) return false;
        Cell scaled{static_cast<int>(x/item.width),static_cast<int>(y/item.height),
                    static_cast<int>(w/item.width),static_cast<int>(h/item.height)};
        if(!cell_valid(scaled,width,height)) return false;
        cells.push_back(scaled);
    }
    result=std::move(cells);
    return true;
}
inline bool rgba_image(const pixels::Image& source,pixels::Image& output) {
    if(!pixels::valid(source)) return false;
    pixels::Image result{source.width,source.height,rgba8,{}};
    result.pixels.resize(pixels::byte_size(result.width,result.height,rgba8));
    for(std::uint32_t y=0;y<source.height;++y) for(std::uint32_t x=0;x<source.width;++x) {
        const auto p=pixels::pixel(source,x,y);
        const auto r=pixels::decode(p,source.format.red),g=pixels::decode(p,source.format.green),b=pixels::decode(p,source.format.blue);
        const int a=source.format.alpha?pixels::decode(p,source.format.alpha):255;
        pixels::pixel(result,x,y,(static_cast<std::uint32_t>(a)<<24)|(static_cast<std::uint32_t>(r)<<16)|
            (static_cast<std::uint32_t>(g)<<8)|static_cast<std::uint32_t>(b));
    }
    output=std::move(result);
    return true;
}
inline bool equivalent(std::uint32_t a,std::uint32_t b) {
    return a==b || (!(a&0xff000000u)&&!(b&0xff000000u));
}
inline std::uint32_t filtered(std::uint32_t center,std::uint32_t h,std::uint32_t v,std::uint32_t d) {
    const std::array<std::uint32_t,4> p{center,h,v,d};
    constexpr std::array<int,4> weights{9,3,3,1};
    std::array<int,4> a{};
    int coverage=0;
    for(std::size_t i=0;i<4;++i) { a[i]=static_cast<int>(p[i]>>24); coverage+=weights[i]*a[i]; }
    const int alpha=(coverage+8)/16;
    if(!coverage) return center&0x00ffffffu;
    std::uint32_t result=static_cast<std::uint32_t>(alpha)<<24;
    for(unsigned shift:{16u,8u,0u}) {
        int sum=0;
        std::array<int,4> values{};
        for(std::size_t i=0;i<4;++i) {
            values[i]=static_cast<int>((p[i]>>shift)&255u);
            sum+=weights[i]*a[i]*values[i];
        }
        int value=(sum+coverage/2)/coverage;
        if(coverage==16*255) value=std::clamp(value+(2*values[0]-values[1]-values[2])/10,
            std::min({values[0],values[1],values[2],values[3]}),std::max({values[0],values[1],values[2],values[3]}));
        result|=static_cast<std::uint32_t>(value)<<shift;
    }
    return result;
}
inline bool expand_cells_once(const pixels::Image& source,const std::vector<Cell>& cells,bool crisp,
                              pixels::Image& output) {
    if(!pixels::valid(source)||source.format!=rgba8||source.width>1024||source.height>1024||cells.empty()||cells.size()>8192)
        return false;
    const int width=static_cast<int>(source.width),height=static_cast<int>(source.height);
    std::vector<std::uint8_t> vertical(static_cast<std::size_t>(width+1)*height,0);
    std::vector<std::uint8_t> horizontal(static_cast<std::size_t>(height+1)*width,0);
    for(const Cell c:cells) {
        if(!cell_valid(c,width,height)) return false;
        // Every cell perimeter is a sampling barrier, including overlapping
        // and nested rectangles. Choosing only the smallest owning cell would
        // allow a sample to cross a larger cell's edge inside an overlap.
        for(int y=c.y;y<c.y+c.height;++y) {
            vertical[static_cast<std::size_t>(y)*(width+1)+static_cast<std::size_t>(c.x)]=1;
            vertical[static_cast<std::size_t>(y)*(width+1)+static_cast<std::size_t>(c.x+c.width)]=1;
        }
        for(int x=c.x;x<c.x+c.width;++x) {
            horizontal[static_cast<std::size_t>(c.y)*width+static_cast<std::size_t>(x)]=1;
            horizontal[static_cast<std::size_t>(c.y+c.height)*width+static_cast<std::size_t>(x)]=1;
        }
    }
    pixels::Image high{source.width*2u,source.height*2u,rgba8,{}};
    high.pixels.resize(pixels::byte_size(high.width,high.height,rgba8));
    for(int y=0;y<height;++y) for(int x=0;x<width;++x) {
        const auto center=pixels::pixel(source,static_cast<std::uint32_t>(x),static_cast<std::uint32_t>(y));
        const auto sample=[&](int xx,int yy) {
            xx=std::clamp(xx,0,width-1); yy=std::clamp(yy,0,height-1);
            if(xx!=x) {
                const auto edge=static_cast<std::size_t>(std::max(x,xx));
                if(vertical[static_cast<std::size_t>(y)*(width+1)+edge]||
                   vertical[static_cast<std::size_t>(yy)*(width+1)+edge]) return center;
            }
            if(yy!=y) {
                const auto edge=static_cast<std::size_t>(std::max(y,yy))*width;
                if(horizontal[edge+static_cast<std::size_t>(x)]||horizontal[edge+static_cast<std::size_t>(xx)]) return center;
            }
            return pixels::pixel(source,static_cast<std::uint32_t>(xx),static_cast<std::uint32_t>(yy));
        };
        const auto up=sample(x,y-1),down=sample(x,y+1),left=sample(x-1,y),right=sample(x+1,y);
        std::uint32_t transparent_rgb=center&0xffffffu;
        if(!(center&0xff000000u)) {
            // Hardware bilinear sampling interpolates straight RGB before
            // alpha blending. Bleed nearby visible color into zero-alpha
            // texels, without changing coverage or crossing any cell barrier.
            // Otherwise a hidden blue/black texel can tint the smooth edge.
            std::array<int,3> sum{};
            int weight=0;
            for(int sy=-1;sy<=1;++sy) for(int sx=-1;sx<=1;++sx) {
                const auto p=sample(x+sx,y+sy);
                const int a=static_cast<int>(p>>24)*(sx==0||sy==0?2:1);
                weight+=a;
                sum[0]+=a*static_cast<int>((p>>16)&255u);sum[1]+=a*static_cast<int>((p>>8)&255u);sum[2]+=a*static_cast<int>(p&255u);
            }
            if(weight) transparent_rgb=(static_cast<std::uint32_t>((sum[0]+weight/2)/weight)<<16)|
                (static_cast<std::uint32_t>((sum[1]+weight/2)/weight)<<8)|static_cast<std::uint32_t>((sum[2]+weight/2)/weight);
        }
        for(unsigned dy=0;dy<2;++dy) for(unsigned dx=0;dx<2;++dx) {
            std::uint32_t p=center;
            if(crisp) {
                // Scale2x-style edge reconstruction preserves narrow glyph
                // stems. Transparent RGB is ignored when comparing corners.
                const auto horizontal_pixel=dx?right:left,vertical_pixel=dy?down:up;
                if(!equivalent(up,down)&&!equivalent(left,right)&&equivalent(horizontal_pixel,vertical_pixel)) p=horizontal_pixel;
            } else {
                const int xx=x+(dx?1:-1),yy=y+(dy?1:-1);
                p=filtered(center,sample(xx,y),sample(x,yy),sample(xx,yy));
            }
            if(!(p&0xff000000u)) p=transparent_rgb;
            pixels::pixel(high,static_cast<std::uint32_t>(2*x)+dx,static_cast<std::uint32_t>(2*y)+dy,p);
        }
    }
    output=std::move(high);
    return true;
}
inline bool upscale(const pixels::Image& source,const std::vector<Cell>& cells,int factor,bool crisp,
                    pixels::Image& output) {
    if(factor!=2&&factor!=4) return false;
    pixels::Image rgba,high;
    if(!rgba_image(source,rgba)||!expand_cells_once(rgba,cells,crisp,high)) return false;
    if(factor==4) {
        auto larger=cells;
        for(auto& c:larger) { c.x*=2; c.y*=2; c.width*=2; c.height*=2; }
        pixels::Image highest;
        if(!expand_cells_once(high,larger,crisp,highest)) return false;
        high=std::move(highest);
    }
    output=std::move(high);
    return true;
}
struct UvClamp {
    bool active=false;
    float left=0.f,top=0.f,right=1.f,bottom=1.f;
    float min_u=0.f,min_v=0.f,max_u=1.f,max_v=1.f;
    float epsilon_u=0.f,epsilon_v=0.f;
    void apply(float& u,float& v) const {
        if(!active) return;
        if(std::abs(u-min_u)<=epsilon_u) u=std::max(u,left);
        if(std::abs(u-max_u)<=epsilon_u) u=std::min(u,right);
        if(std::abs(v-min_v)<=epsilon_v) v=std::max(v,top);
        if(std::abs(v-max_v)<=epsilon_v) v=std::min(v,bottom);
    }
};
inline UvClamp cell_uv_clamp(const std::vector<Cell>& cells,int width,int height,int factor,
                            float min_u,float min_v,float max_u,float max_v,
                            float physical_width,float physical_height) {
    UvClamp result;
    if(width<=0||height<=0||factor<1||!std::isfinite(min_u)||!std::isfinite(min_v)||
       !std::isfinite(max_u)||!std::isfinite(max_v)||min_u>=max_u||min_v>=max_v) return result;
    const float fw=static_cast<float>(width),fh=static_cast<float>(height);
    const float epsilon_u=0.002f/fw,epsilon_v=0.002f/fh;
    const Cell* match=nullptr;
    for(const Cell& c:cells) {
        if(min_u+epsilon_u<static_cast<float>(c.x)/fw||min_v+epsilon_v<static_cast<float>(c.y)/fh||
           max_u-epsilon_u>static_cast<float>(c.x+c.width)/fw||max_v-epsilon_v>static_cast<float>(c.y+c.height)/fh) continue;
        if(!match||c.width*c.height<match->width*match->height) match=&c;
    }
    if(!match) return result;
    result.active=true;
    result.min_u=static_cast<float>(match->x)/fw; result.max_u=static_cast<float>(match->x+match->width)/fw;
    result.min_v=static_cast<float>(match->y)/fh; result.max_v=static_cast<float>(match->y+match->height)/fh;
    result.epsilon_u=epsilon_u; result.epsilon_v=epsilon_v;
    // At 150% display scale with a 2x source, the first covered screen pixel
    // already samples inside the cell. Do not shift such glyphs unnecessarily.
    const float span_x=(max_u-min_u)*static_cast<float>(width*factor);
    const float span_y=(max_v-min_v)*static_cast<float>(height*factor);
    const float inset_u=physical_width>span_x?0.5f/static_cast<float>(width*factor):0.f;
    const float inset_v=physical_height>span_y?0.5f/static_cast<float>(height*factor):0.f;
    result.left=result.min_u+inset_u; result.right=result.max_u-inset_u;
    result.top=result.min_v+inset_v; result.bottom=result.max_v-inset_v;
    return result;
}
} // namespace fw031::hud_detail
