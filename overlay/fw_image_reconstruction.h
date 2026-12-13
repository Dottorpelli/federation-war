#pragma once
#include "fw_visual_texture_rules.h"
#include <cmath>

namespace fw031::image_reconstruction {
namespace pixels=fw031::texture_hd;
inline constexpr pixels::Format rgba8{32,0x00ff0000u,0x0000ff00u,0x000000ffu,0xff000000u};
struct Cell { int x=0,y=0,width=0,height=0; };
enum class Alpha { reconstruct,preserve_parent };

namespace detail {
struct Barriers {
    int width=0,height=0;
    std::vector<std::uint8_t> vertical,horizontal;
    bool build(int w,int h,const std::vector<Cell>& cells) {
        if(w<=0||h<=0||w>1024||h>1024||cells.size()>8192u) return false;
        width=w;height=h;
        if(cells.empty()) return true;
        vertical.resize(static_cast<std::size_t>(w+1)*static_cast<std::size_t>(h));
        horizontal.resize(static_cast<std::size_t>(h+1)*static_cast<std::size_t>(w));
        for(const auto c:cells) {
            if(c.x<0||c.y<0||c.width<=0||c.height<=0||c.width>w||c.height>h||
               c.x>w-c.width||c.y>h-c.height) return false;
            for(int y=c.y;y<c.y+c.height;++y) {
                vertical[static_cast<std::size_t>(y)*(w+1)+static_cast<std::size_t>(c.x)]=1;
                vertical[static_cast<std::size_t>(y)*(w+1)+static_cast<std::size_t>(c.x+c.width)]=1;
            }
            for(int x=c.x;x<c.x+c.width;++x) {
                horizontal[static_cast<std::size_t>(c.y)*w+static_cast<std::size_t>(x)]=1;
                horizontal[static_cast<std::size_t>(c.y+c.height)*w+static_cast<std::size_t>(x)]=1;
            }
        }
        return true;
    }
    bool crosses(int x,int y,int xx,int yy) const {
        if(vertical.empty()) return false;
        // Check every crossed edge, not just the nearest one: the direct
        // cubic footprint reaches two source texels from its owning texel.
        // Both rows/columns protect overlapping and nested B2D rectangles.
        for(int edge=std::min(x,xx)+1;edge<=std::max(x,xx);++edge)
            if(vertical[static_cast<std::size_t>(y)*(width+1)+static_cast<std::size_t>(edge)]||
               vertical[static_cast<std::size_t>(yy)*(width+1)+static_cast<std::size_t>(edge)]) return true;
        for(int edge=std::min(y,yy)+1;edge<=std::max(y,yy);++edge)
            if(horizontal[static_cast<std::size_t>(edge)*width+static_cast<std::size_t>(x)]||
               horizontal[static_cast<std::size_t>(edge)*width+static_cast<std::size_t>(xx)]) return true;
        return false;
    }
};
struct Sample {
    std::array<double,3> color{};
    std::array<double,3> premultiplied{};
    double alpha=0;
};
inline Sample decode(std::uint32_t p) {
    Sample result;
    result.alpha=static_cast<double>(p>>24);
    result.color={static_cast<double>((p>>16)&255u),
                  static_cast<double>((p>>8)&255u),static_cast<double>(p&255u)};
    for(unsigned channel=0;channel<3;++channel)
        result.premultiplied[channel]=result.color[channel]*result.alpha;
    return result;
}
// A 5-row ring covers the entire clamped source footprint. Each source
// texel is unpacked and premultiplied once, rather than up to 25 times.
struct DecodedPixel {
    std::uint32_t packed=0;
    Sample sample{};
};
class DecodedRows {
public:
    explicit DecodedRows(const pixels::Image& source):source_(source) {}
    const DecodedPixel* row(int y) {
        const auto slot=static_cast<std::size_t>(y)%rows_.size();
        auto& data=rows_[slot];
        if(tags_[slot]!=y) {
            data.resize(source_.width);
            for(unsigned x=0;x<source_.width;++x) {
                const auto p=pixels::pixel(source_,x,static_cast<unsigned>(y));
                data[x]={p,decode(p)};
            }
            tags_[slot]=y;
        }
        return data.data();
    }
private:
    const pixels::Image& source_;
    std::array<std::vector<DecodedPixel>,5> rows_{};
    std::array<int,5> tags_{{-1,-1,-1,-1,-1}};
};
struct Neighborhood {
    std::array<const Sample*,25> items{};
    const Sample& operator[](std::size_t i) const noexcept {return *items[i];}
};
struct Phase { int first=0;std::array<double,4> weights{}; };
inline Phase phase(int subpixel,int factor) {
    const double position=(static_cast<double>(subpixel)+.5)/factor-.5;
    const int base=static_cast<int>(std::floor(position));
    const double t=position-base,t2=t*t,t3=t2*t;
    // Interpolating Catmull--Rom, evaluated once per output phase directly
    // from original pixels. It does not recursively blur an enlarged image.
    return {base-1,{-.5*t+t2-.5*t3,1.-2.5*t2+1.5*t3,
                   .5*t+2.*t2-1.5*t3,-.5*t2+.5*t3}};
}
struct Filtered {std::array<double,3> premultiplied{};double alpha=0;};
template<class Samples>
inline std::array<Filtered,5> horizontal(const Samples& samples,const Phase& phase) {
    std::array<Filtered,5> result{};
    for(unsigned y=0;y<5;++y) for(unsigned x=0;x<4;++x) {
        const auto& sample=samples[y*5u+static_cast<std::size_t>(phase.first+static_cast<int>(x)+2)];
        result[y].alpha+=phase.weights[x]*sample.alpha;
        for(unsigned channel=0;channel<3;++channel)
            result[y].premultiplied[channel]+=phase.weights[x]*sample.premultiplied[channel];
    }
    return result;
}
template<class Samples>
inline std::uint32_t reconstruct(const Samples& samples,const std::array<Filtered,5>& rows,
                                 const Phase& xp,const Phase& yp,Alpha policy) {
    double coverage=0;
    std::array<double,3> weighted{};
    for(unsigned y=0;y<4;++y) {
        const auto& sample=rows[static_cast<std::size_t>(yp.first+static_cast<int>(y)+2)];
        const double weight=yp.weights[y];
        coverage+=weight*sample.alpha;
        for(unsigned channel=0;channel<3;++channel) weighted[channel]+=weight*sample.premultiplied[channel];
    }
    double alpha_min=255,alpha_max=0;
    std::array<double,3> low{255,255,255},high{};
    bool visible=false;
    for(int y=1;y<=2;++y) for(int x=1;x<=2;++x) {
        const auto& sample=samples[static_cast<std::size_t>(yp.first+y+2)*5u+
                                   static_cast<std::size_t>(xp.first+x+2)];
        alpha_min=std::min(alpha_min,sample.alpha);alpha_max=std::max(alpha_max,sample.alpha);
        if(sample.alpha<=0) continue;
        visible=true;
        for(unsigned channel=0;channel<3;++channel) {
            low[channel]=std::min(low[channel],sample.color[channel]);
            high[channel]=std::max(high[channel],sample.color[channel]);
        }
    }
    const double alpha=policy==Alpha::preserve_parent?samples[12].alpha:
        std::clamp(coverage,alpha_min,alpha_max);
    auto result=static_cast<std::uint32_t>(std::lround(alpha))<<24;
    // Cubic negative lobes must never invent a brighter/darker outline or
    // borrow a hidden transparent color. Clamp to the visible local 2x2
    // range, and bleed nearby visible RGB into zero-coverage output solely
    // for the subsequent hardware bilinear footprint.
    std::array<double,3> color=samples[12].color;
    if(visible&&coverage>0) {
        for(unsigned channel=0;channel<3;++channel)
            color[channel]=std::clamp(weighted[channel]/coverage,low[channel],high[channel]);
    } else {
        double weight=0;
        std::array<double,3> sum{};
        for(int y=1;y<=3;++y) for(int x=1;x<=3;++x) {
            const auto& sample=samples[static_cast<std::size_t>(y)*5u+static_cast<std::size_t>(x)];
            const double w=sample.alpha*(x==2||y==2?2.:1.);
            weight+=w;
            for(unsigned channel=0;channel<3;++channel) sum[channel]+=w*sample.color[channel];
        }
        if(weight>0) for(unsigned channel=0;channel<3;++channel) color[channel]=sum[channel]/weight;
    }
    if(visible) for(unsigned channel=0;channel<3;++channel)
        color[channel]=std::clamp(color[channel],low[channel],high[channel]);
    for(unsigned channel=0;channel<3;++channel)
        result|=static_cast<std::uint32_t>(std::clamp(std::lround(color[channel]),0l,255l))<<(16u-channel*8u);
    return result;
}
} // namespace detail

inline bool upscale(const pixels::Image& source,int factor,pixels::Image& output,
                    Alpha alpha=Alpha::reconstruct,const std::vector<Cell>& cells={}) {
    if(!pixels::valid(source)||(factor!=2&&factor!=4)||source.width>1024||source.height>1024||
       source.width>2048u/static_cast<unsigned>(factor)||source.height>2048u/static_cast<unsigned>(factor)) return false;
    detail::Barriers barriers;
    const int width=static_cast<int>(source.width),height=static_cast<int>(source.height);
    if(!barriers.build(width,height,cells)) return false;
    pixels::Image converted;
    const pixels::Image* original=&source;
    if(source.format!=rgba8) {
        converted={source.width,source.height,rgba8,{}};
        converted.pixels.resize(pixels::byte_size(converted.width,converted.height,rgba8));
        for(unsigned y=0;y<source.height;++y) for(unsigned x=0;x<source.width;++x) {
            const auto p=pixels::pixel(source,x,y);
            const auto f=source.format;
            const auto a=static_cast<std::uint32_t>(f.alpha?pixels::decode(p,f.alpha):255);
            const auto color=(a<<24)|(static_cast<std::uint32_t>(pixels::decode(p,f.red))<<16)|
                (static_cast<std::uint32_t>(pixels::decode(p,f.green))<<8)|static_cast<std::uint32_t>(pixels::decode(p,f.blue));
            pixels::pixel(converted,x,y,color);
        }
        original=&converted;
    }
    std::array<detail::Phase,4> phases{};
    for(int p=0;p<factor;++p) phases[static_cast<std::size_t>(p)]=detail::phase(p,factor);
    pixels::Image high{source.width*static_cast<unsigned>(factor),source.height*static_cast<unsigned>(factor),rgba8,{}};
    high.pixels.resize(pixels::byte_size(high.width,high.height,rgba8));
    detail::DecodedRows decoded(*original);
    for(int y=0;y<height;++y) {
        std::array<const detail::DecodedPixel*,5> scan{};
        for(int dy=-2;dy<=2;++dy)
            scan[static_cast<std::size_t>(dy+2)]=decoded.row(std::clamp(y+dy,0,height-1));
        for(int x=0;x<width;++x) {
            const auto& center=scan[2][x];
            detail::Neighborhood samples;
            bool uniform=true;
            for(int dy=-2;dy<=2;++dy) for(int dx=-2;dx<=2;++dx) {
                const int xx=std::clamp(x+dx,0,width-1),yy=std::clamp(y+dy,0,height-1);
                const auto& p=barriers.crosses(x,y,xx,yy)?center:
                    scan[static_cast<std::size_t>(dy+2)][xx];
                samples.items[static_cast<std::size_t>(dy+2)*5u+static_cast<std::size_t>(dx+2)]=&p.sample;
                uniform=uniform&&p.packed==center.packed;
            }
            if(uniform) {
                for(int dy=0;dy<factor;++dy) for(int dx=0;dx<factor;++dx)
                    pixels::pixel(high,static_cast<unsigned>(x*factor+dx),
                                 static_cast<unsigned>(y*factor+dy),center.packed);
                continue;
            }
            std::array<std::array<detail::Filtered,5>,4> rows{};
            for(int p=0;p<factor;++p)
                rows[static_cast<std::size_t>(p)]=detail::horizontal(samples,phases[static_cast<std::size_t>(p)]);
            for(int dy=0;dy<factor;++dy) for(int dx=0;dx<factor;++dx) {
                const auto p=detail::reconstruct(samples,rows[static_cast<std::size_t>(dx)],
                    phases[static_cast<std::size_t>(dx)],phases[static_cast<std::size_t>(dy)],alpha);
                pixels::pixel(high,static_cast<unsigned>(x*factor+dx),static_cast<unsigned>(y*factor+dy),p);
            }
        }
    }
    output=std::move(high);
    return true;
}
} // namespace fw031::image_reconstruction
