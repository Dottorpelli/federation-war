#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

namespace fw031::hud_text {

// Original font_frames_copy_5383e0 layout. Font rendering advances by width;
// every metric and native record field is retained in the draw-only copy.
struct Picture {
    std::array<std::uint32_t,3> reserved{};
    int x=0,y=0,width=0,height=0,flags=0;
    float u=0,v=0,du=0,dv=0;
    std::uint32_t texture=0;
};
struct FontTable {int height=0,width=0;std::array<Picture,256> glyphs{};};
static_assert(sizeof(Picture)==0x34&&sizeof(FontTable)==0x3408);
static_assert(offsetof(Picture,width)==0x14&&offsetof(Picture,texture)==0x30);

enum class Profile : unsigned { unknown=0,arial_bold_9=1,arial_9=2,arial_7=3 };
inline std::string lower_path(std::string_view input) {
    std::string out;out.reserve(input.size());
    for(char c:input) {
        if(c=='\\') c='/';
        if(c>='A'&&c<='Z') c=static_cast<char>(c-'A'+'a');
        out.push_back(c);
    }
    return out;
}
inline Profile identify(std::string_view file,std::string_view frame) {
    const auto path=lower_path(file),name=lower_path(frame);
    const auto slash=path.find_last_of('/');
    if(slash==std::string::npos) return Profile::unknown;
    const auto base=path.substr(slash+1);
    if(base!="fonts_eng.b2d"&&base!="fonts_ger.b2d"&&base!="fonts.b2d"&&base!="font.b2d")
        return Profile::unknown;
    const auto directory=path.substr(0,slash);
    if(directory!="fonts"&&!directory.ends_with("/fonts")) return Profile::unknown;
    // The local original font.ppm itself labels the Arial families. BigItalic
    // and other decorative/unknown frames keep their native bitmap glyphs.
    if(name=="frontend") return Profile::arial_bold_9;
    if(name=="text blocks") return Profile::arial_9;
    if(name=="tooltips") return Profile::arial_7;
    return Profile::unknown;
}
inline int nominal_pixels(Profile profile) {return profile==Profile::arial_7?7:9;}
inline bool bold(Profile profile) {return profile==Profile::arial_bold_9;}
inline int density(int hud_percent,float glyph_scale) {
    if(hud_percent<=100||!std::isfinite(glyph_scale)||glyph_scale<=0) return 0;
    const float pixels=static_cast<float>(hud_percent)*glyph_scale;
    if(pixels<=100.f) return 0;
    // Bounded buckets prevent resizing the window from generating hundreds of
    // atlases. At the usual 125/150/175/200% HUD scales the match is exact.
    for(const int candidate:{125,150,175,200,250,300,350,400,450,500,600})
        if(pixels<=static_cast<float>(candidate)) return candidate;
    return 600;
}
inline std::uint32_t unicode(std::uint8_t code) {
    if(code<32||code==127) return 0;
    if(code<128||code>=160) return code;
    // The identified English/German assets use the Windows-1252 repertoire.
    constexpr std::array<std::uint32_t,32> high{{
        0x20ac,0,0x201a,0x0192,0x201e,0x2026,0x2020,0x2021,
        0x02c6,0x2030,0x0160,0x2039,0x0152,0,0x017d,0,
        0,0x2018,0x2019,0x201c,0x201d,0x2022,0x2013,0x2014,
        0x02dc,0x2122,0x0161,0x203a,0x0153,0,0x017e,0x0178}};
    return high[static_cast<std::size_t>(code-128)];
}

struct Mask {
    int width=0,height=0;
    std::vector<std::uint8_t> alpha;
};
inline bool valid(const Mask& mask) {
    return mask.width>0&&mask.height>0&&mask.width<=2048&&mask.height<=2048&&
           mask.alpha.size()==static_cast<std::size_t>(mask.width)*static_cast<std::size_t>(mask.height);
}
struct Bounds {int left=0,top=0,right=0,bottom=0;};
inline bool valid(Bounds b) {return b.right>b.left&&b.bottom>b.top;}
inline Bounds ink(const Mask& mask) {
    if(!valid(mask)) return {};
    Bounds b{mask.width,mask.height,0,0};
    for(int y=0;y<mask.height;++y) for(int x=0;x<mask.width;++x)
        if(mask.alpha[static_cast<std::size_t>(y*mask.width+x)]!=0) {
            b.left=std::min(b.left,x);b.top=std::min(b.top,y);
            b.right=std::max(b.right,x+1);b.bottom=std::max(b.bottom,y+1);
        }
    return valid(b)?b:Bounds{};
}
inline Mask crop(const Mask& source,Bounds b) {
    if(!valid(source)||!valid(b)||b.left<0||b.top<0||b.right>source.width||b.bottom>source.height)
        return {};
    Mask out;out.width=b.right-b.left;out.height=b.bottom-b.top;
    out.alpha.resize(static_cast<std::size_t>(out.width*out.height));
    for(int y=0;y<out.height;++y)
        std::copy_n(source.alpha.begin()+static_cast<std::ptrdiff_t>((y+b.top)*source.width+b.left),
                    out.width,out.alpha.begin()+static_cast<std::ptrdiff_t>(y*out.width));
    return out;
}

// Native P7 is RGBA with a PPM-style header, not PAM. Read only a white font
// mask here; the runtime additionally checks the inspected original's hash.
inline Mask parse_alpha(const std::vector<std::uint8_t>& bytes) {
    std::size_t position=0;
    const auto space=[](std::uint8_t c){return c==' '||c=='\t'||c=='\r'||c=='\n';};
    const auto token=[&]() {
        for(;;) {
            while(position<bytes.size()&&space(bytes[position])) ++position;
            if(position>=bytes.size()||bytes[position]!='#') break;
            while(position<bytes.size()&&bytes[position]!='\n') ++position;
        }
        std::string value;
        while(position<bytes.size()&&!space(bytes[position])&&bytes[position]!='#')
            value.push_back(static_cast<char>(bytes[position++]));
        return value;
    };
    if(token()!="P7") return {};
    const auto integer=[](const std::string& value) {
        if(value.empty()||value.size()>5) return -1;
        int out=0;for(char c:value) {if(c<'0'||c>'9') return -1;out=out*10+c-'0';}return out;
    };
    const int width=integer(token()),height=integer(token()),maximum=integer(token());
    if(width<=0||height<=0||width>2048||height>2048||maximum!=255||
       position>=bytes.size()||!space(bytes[position])) return {};
    const auto delimiter=bytes[position++];
    if(delimiter=='\r'&&position<bytes.size()&&bytes[position]=='\n') ++position;
    const auto pixels=static_cast<std::size_t>(width)*static_cast<std::size_t>(height);
    if(bytes.size()-position!=pixels*4) return {};
    Mask out;out.width=width;out.height=height;out.alpha.resize(pixels);
    for(std::size_t i=0;i<pixels;++i) {
        const auto p=position+i*4;
        if(bytes[p]!=255||bytes[p+1]!=255||bytes[p+2]!=255) return {};
        out.alpha[i]=bytes[p+3];
    }
    return out;
}
inline Mask glyph_mask(const Mask& source,const Picture& glyph) {
    if(!valid(source)||glyph.width<=0||glyph.height<=0||glyph.width>14||glyph.height>14||
       !std::isfinite(glyph.u)||!std::isfinite(glyph.v)||
       !std::isfinite(glyph.du)||!std::isfinite(glyph.dv)||
       glyph.u<0||glyph.v<0||glyph.du<=0||glyph.dv<=0||
       glyph.u>1.f||glyph.v>1.f||glyph.du>1.f||glyph.dv>1.f||
       glyph.u+glyph.du>1.00001f||glyph.v+glyph.dv>1.00001f) return {};
    const int left=static_cast<int>(std::lround(glyph.u*static_cast<float>(source.width)));
    const int top=static_cast<int>(std::lround(glyph.v*static_cast<float>(source.height)));
    const int width=static_cast<int>(std::lround(glyph.du*static_cast<float>(source.width)));
    const int height=static_cast<int>(std::lround(glyph.dv*static_cast<float>(source.height)));
    if(width!=glyph.width||height!=glyph.height) return {};
    return crop(source,{left,top,left+width,top+height});
}

// Average coverage, including transparent space outside the source. It avoids
// colour fringes and keeps original glyph padding/baseline at fractional scales.
inline std::uint8_t coverage(const Mask& source,double x0,double y0,double x1,double y1) {
    if(!(x1>x0&&y1>y0)) return 0;
    const double area=(x1-x0)*(y1-y0);
    double sum=0;
    const int begin_x=std::max(0,static_cast<int>(std::floor(x0)));
    const int begin_y=std::max(0,static_cast<int>(std::floor(y0)));
    const int end_x=std::min(source.width,static_cast<int>(std::ceil(x1)));
    const int end_y=std::min(source.height,static_cast<int>(std::ceil(y1)));
    for(int y=begin_y;y<end_y;++y) for(int x=begin_x;x<end_x;++x) {
        const double weight=(std::min(x1,static_cast<double>(x+1))-std::max(x0,static_cast<double>(x)))*
                            (std::min(y1,static_cast<double>(y+1))-std::max(y0,static_cast<double>(y)));
        if(weight>0) sum+=weight*source.alpha[static_cast<std::size_t>(y*source.width+x)];
    }
    return static_cast<std::uint8_t>(std::clamp(std::lround(sum/area),0l,255l));
}
inline Mask fit_ink(const Mask& high_resolution,Bounds original_ink,int logical_width,int logical_height,int percent) {
    if(!valid(high_resolution)||!valid(original_ink)||logical_width<=0||logical_height<=0||
       logical_width>14||logical_height>14||original_ink.left<0||original_ink.top<0||
       original_ink.right>logical_width||original_ink.bottom>logical_height||percent<125||percent>600)
        return {};
    const auto source=crop(high_resolution,ink(high_resolution));
    if(!valid(source)) return {};
    Mask result;result.width=(logical_width*percent+99)/100;result.height=(logical_height*percent+99)/100;
    result.alpha.resize(static_cast<std::size_t>(result.width*result.height));
    const double sx=static_cast<double>(source.width)/(original_ink.right-original_ink.left);
    const double sy=static_cast<double>(source.height)/(original_ink.bottom-original_ink.top);
    for(int y=0;y<result.height;++y) for(int x=0;x<result.width;++x) {
        const double x0=(static_cast<double>(x)*logical_width/result.width-original_ink.left)*sx;
        const double x1=(static_cast<double>(x+1)*logical_width/result.width-original_ink.left)*sx;
        const double y0=(static_cast<double>(y)*logical_height/result.height-original_ink.top)*sy;
        const double y1=(static_cast<double>(y+1)*logical_height/result.height-original_ink.top)*sy;
        result.alpha[static_cast<std::size_t>(y*result.width+x)]=coverage(source,x0,y0,x1,y1);
    }
    return result;
}

inline constexpr int gutter=4;
inline int atlas_dimension(int percent,int maximum_width=10,int maximum_height=9) {
    if(percent<125||percent>600||maximum_width<1||maximum_height<1||
       maximum_width>14||maximum_height>14) return 0;
    const int pixels=(std::max(maximum_width,maximum_height)*percent+99)/100;
    for(const int dimension:{512,1024,2048})
        if(dimension>=(percent<=200?512:1024)&&pixels+gutter*2<=dimension/16) return dimension;
    return 0;
}
struct Cell {int x=0,y=0,width=0,height=0;bool replaced=false;};
inline Cell cell(std::uint8_t code,const Mask& mask,int atlas_size) {
    if(atlas_size!=512&&atlas_size!=1024&&atlas_size!=2048) return {};
    const int cell_size=atlas_size/16;
    if(!valid(mask)||mask.width>cell_size-gutter*2||mask.height>cell_size-gutter*2) return {};
    return {(code%16)*cell_size+gutter,(code/16)*cell_size+gutter,mask.width,mask.height,true};
}
inline void patch_source(FontTable& copy,const void* native,const std::array<Cell,256>& cells,
                         std::uint32_t texture,int atlas_size) {
    std::memcpy(&copy,native,sizeof(copy));
    for(std::size_t i=0;i<cells.size();++i) if(cells[i].replaced) {
        auto& glyph=copy.glyphs[i];const auto& c=cells[i];
        const auto size=static_cast<float>(atlas_size);
        glyph.u=static_cast<float>(c.x)/size;glyph.v=static_cast<float>(c.y)/size;
        glyph.du=static_cast<float>(c.width)/size;glyph.dv=static_cast<float>(c.height)/size;
        glyph.texture=texture;
    }
}
inline void patch(FontTable& copy,const FontTable& native,const std::array<Cell,256>& cells,
                  std::uint32_t texture,int atlas_size) {
    patch_source(copy,&native,cells,texture,atlas_size);
}
// One draw table per generated density. The native table may be edited in
// place. Reuse only a byte-exact match to its immutable registration snapshot.
struct DrawTable {
    FontTable draw{};
    std::uint32_t texture=0;
    bool reusable=false;
    bool update(const void* native,const FontTable& original,const std::array<Cell,256>& cells,
                std::uint32_t current_texture,int dimension) {
        const bool same=std::memcmp(native,&original,sizeof(original))==0;
        if(reusable&&same&&texture==current_texture) return false;
        patch_source(draw,native,cells,current_texture,dimension);
        texture=current_texture;
        reusable=same;
        return true;
    }
};

} // namespace fw031::hud_text
