#pragma once
// Cosmetic upload policy for the pinned legacy D3D renderer. No game data is
// modified: a successful upload adds one high-resolution level above the exact
// native mip chain. The original opaque algorithm is also the fallback used by
// fw_visual_texture_source.h when an installed full-color source is unavailable.
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

namespace fw031::texture_hd {
struct Format {
    std::uint32_t bits=0, red=0, green=0, blue=0, alpha=0;
    bool operator==(const Format&) const = default;
};
inline bool channel_mask(std::uint32_t mask) {
    if(!mask) return false;
    while(!(mask&1u)) mask>>=1;
    return mask<=255u && (mask&(mask+1u))==0;
}
inline bool supported(Format f) {
    if(f.bits!=16 && f.bits!=32) return false;
    if(!channel_mask(f.red)||!channel_mask(f.green)||!channel_mask(f.blue)) return false;
    if(f.alpha&&!channel_mask(f.alpha)) return false;
    if((f.red&f.green)||(f.red&f.blue)||(f.green&f.blue)||
       (f.alpha&(f.red|f.green|f.blue))) return false;
    return f.bits==32 || ((f.red|f.green|f.blue|f.alpha)>>16)==0;
}
inline bool world_texture(std::string_view directory,std::string_view name) {
    if(directory.size()>260 || name.empty() || name.size()>40) return false;
    std::string path;
    path.reserve(directory.size()+name.size()+2);
    path.push_back('/');
    for(char c:directory) {
        if(c=='\\') c='/';
        if(c>='A'&&c<='Z') c=static_cast<char>(c-'A'+'a');
        path.push_back(c);
    }
    if(path.back()!='/') path.push_back('/');
    for(char c:name) {
        if(c>='A'&&c<='Z') c=static_cast<char>(c-'A'+'a');
        path.push_back(c);
    }
    // Allow whole families of 3D source materials, not UI atlases, portraits,
    // fonts, movies or sprites. A bounded full native directory is required.
    const bool model=path.find("/export/pows/tsource/")!=std::string::npos;
    const auto terrain=path.find("/export/terrain/");
    const bool map=terrain!=std::string::npos &&
        path.find("/tsource/",terrain+16)!=std::string::npos;
    return (model||map) && path.ends_with(".ppm");
}
struct Image {
    std::uint32_t width=0,height=0;
    Format format;
    std::vector<std::uint8_t> pixels;
};
inline std::size_t byte_size(std::uint32_t w,std::uint32_t h,Format f) {
    return static_cast<std::size_t>(w)*h*(f.bits/8u);
}
inline bool valid(const Image& image) {
    return image.width>0 && image.height>0 && image.width<=2048 && image.height<=2048 &&
        supported(image.format) && image.pixels.size()==byte_size(image.width,image.height,image.format);
}
inline std::uint32_t pixel(const Image& image,std::uint32_t x,std::uint32_t y) {
    std::uint32_t p=0;
    const std::size_t stride=image.format.bits/8u;
    std::memcpy(&p,image.pixels.data()+(static_cast<std::size_t>(y)*image.width+x)*stride,stride);
    return p;
}
inline void pixel(Image& image,std::uint32_t x,std::uint32_t y,std::uint32_t p) {
    const std::size_t stride=image.format.bits/8u;
    std::memcpy(image.pixels.data()+(static_cast<std::size_t>(y)*image.width+x)*stride,&p,stride);
}
inline bool opaque(const Image& image) {
    if(!valid(image)) return false;
    if(!image.format.alpha) return true;
    for(std::uint32_t y=0;y<image.height;++y)
        for(std::uint32_t x=0;x<image.width;++x)
            if((pixel(image,x,y)&image.format.alpha)!=image.format.alpha) return false;
    return true;
}
inline unsigned shift(std::uint32_t mask) {
    unsigned n=0;
    while(mask && !(mask&1u)) { mask>>=1; ++n; }
    return n;
}
inline int decode(std::uint32_t p,std::uint32_t mask) {
    const unsigned s=shift(mask);
    const std::uint32_t max=mask>>s;
    return static_cast<int>((((p&mask)>>s)*255u+max/2u)/max);
}
inline std::uint32_t encode(int value,std::uint32_t mask) {
    const unsigned s=shift(mask);
    return ((static_cast<std::uint32_t>(value)*(mask>>s)+127u)/255u)<<s;
}
inline bool expand_opaque(const Image& source,Image& output) {
    if(!opaque(source)||source.width>1024||source.height>1024) return false;
    Image high{source.width*2u,source.height*2u,source.format,{}};
    high.pixels.resize(byte_size(high.width,high.height,high.format));
    const std::array<std::uint32_t,3> masks{source.format.red,source.format.green,source.format.blue};
    const std::uint32_t rgb=masks[0]|masks[1]|masks[2];
    for(std::uint32_t y=0;y<source.height;++y) {
        const std::array<std::uint32_t,2> ys{y?y-1:y,std::min(y+1,source.height-1)};
        for(std::uint32_t x=0;x<source.width;++x) {
            const std::array<std::uint32_t,2> xs{x?x-1:x,std::min(x+1,source.width-1)};
            const std::uint32_t center=pixel(source,x,y);
            for(unsigned dy=0;dy<2;++dy) for(unsigned dx=0;dx<2;++dx) {
                const std::uint32_t h=pixel(source,xs[dx],y),v=pixel(source,x,ys[dy]);
                const std::uint32_t d=pixel(source,xs[dx],ys[dy]);
                // Alpha and reserved format bits retain the source value.
                std::uint32_t result=center&~rgb;
                if((h&rgb)==(v&rgb) && (h&rgb)!=(pixel(source,xs[1-dx],y)&rgb) &&
                   (v&rgb)!=(pixel(source,x,ys[1-dy])&rgb)) result|=h&rgb;
                else for(const std::uint32_t mask:masks) {
                    const int c=decode(center,mask),a=decode(h,mask),b=decode(v,mask),e=decode(d,mask);
                    const int blend=(9*c+3*a+3*b+e+8)/16;
                    const int sharpen=(2*c-a-b)/10;
                    result|=encode(std::clamp(blend+sharpen,std::min({c,a,b,e}),std::max({c,a,b,e})),mask);
                }
                pixel(high,2*x+dx,2*y+dy,result);
            }
        }
    }
    output=std::move(high);
    return true;
}
inline bool upgrade_chain(const std::vector<Image>& source,bool mipmapped,std::vector<Image>& output) {
    if(source.empty()||(!mipmapped&&source.size()!=1)||source.size()>12) return false;
    for(std::size_t i=0;i<source.size();++i) {
        if(!valid(source[i])||source[i].format!=source[0].format) return false;
        if(i && (source[i].width!=std::max(1u,source[i-1].width/2u)||
                 source[i].height!=std::max(1u,source[i-1].height/2u))) return false;
    }
    Image high;
    if(!expand_opaque(source[0],high)) return false;
    std::vector<Image> result;
    result.reserve(source.size()+1);
    result.push_back(std::move(high));
    // Native mipmap bytes are never regenerated from the enhanced image.
    if(mipmapped) result.insert(result.end(),source.begin(),source.end());
    output=std::move(result);
    return true;
}
struct Allocation { std::uintptr_t surface=0; std::uint64_t bytes=0; };
struct Budget {
    std::array<Allocation,8192> active{};
    std::uint64_t used=0;
    bool available(std::uint64_t bytes,std::uint64_t limit) const {
        if(bytes>limit||used>limit-bytes) return false;
        for(const auto& item:active) if(!item.surface) return true;
        return false;
    }
    bool add(std::uintptr_t surface,std::uint64_t bytes,std::uint64_t limit) {
        if(!surface||!available(bytes,limit)) return false;
        for(const auto& item:active) if(item.surface==surface) return false;
        for(auto& item:active) if(!item.surface) { item={surface,bytes}; used+=bytes; return true; }
        return false;
    }
    void release(std::uintptr_t surface) {
        for(auto& item:active) if(item.surface==surface && surface) {
            used-=item.bytes; item={}; return;
        }
    }
};
} // namespace fw031::texture_hd
