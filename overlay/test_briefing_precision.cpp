#include "fw_briefing_emblem.h"
#include "fw_hud_detail_rules.h"
#include <cstdlib>
#include <iostream>

namespace {
namespace bp=fw031::briefing_precision;
namespace hd=fw031::hud_detail;
namespace px=fw031::texture_hd;
unsigned precision_checks=0;
void check(bool condition,const char* message) {
    ++precision_checks;
    if(!condition) { std::cerr<<"Briefing precision failed: "<<message<<'\n';std::exit(1); }
}
px::Image image(unsigned width,unsigned height,std::uint32_t color) {
    px::Image result{width,height,bp::rgba8,{}};
    result.pixels.resize(px::byte_size(width,height,result.format));
    for(unsigned y=0;y<height;++y) for(unsigned x=0;x<width;++x) px::pixel(result,x,y,color);
    return result;
}
px::Image picture(bool alpha) {
    auto result=image(32,32,0xff293951u);
    for(unsigned y=1;y<31;++y) for(unsigned x=1;x<31;++x) {
        const auto a=alpha?(x<7?0u:(x==7?96u:255u)):255u;
        const auto r=(x*13u+y*3u)%256u,g=(x*7u+y*11u)%256u,b=(x*5u+y*17u)%256u;
        px::pixel(result,x,y,(a<<24)|(r<<16)|(g<<8)|b);
    }
    return result;
}
void checked_picture(int factor,bool alpha) {
    const auto source=picture(alpha);
    const auto original_bytes=source.pixels;
    const std::vector<hd::Cell> cells{{0,0,32,32}};
    px::Image high;
    check(hd::upscale(source,cells,factor,false,high,true),"accepted reconstruction prepared");
    const auto baseline=high;
    check(bp::apply("common/unittextures/capma_32.ppm",source,cells,factor,high),"real contrast change");
    check(high.width==baseline.width&&high.height==baseline.height&&high.format==baseline.format,"dimensions and format retained");
    check(source.pixels==original_bytes,"source pixels retained");
    for(unsigned y=0;y<high.height;++y) for(unsigned x=0;x<high.width;++x) {
        const auto before=px::pixel(baseline,x,y),after=px::pixel(high,x,y);
        check((before>>24u)==(after>>24u),"coverage byte retained");
        if(!(before>>24u)) check(before==after,"transparent RGB retained");
        const auto distance=std::min({x,y,high.width-1u-x,high.height-1u-y});
        if(distance<=static_cast<unsigned>(factor)) check(before==after,"baked thumbnail frame retained");
        if(!(before>>24u)) continue;
        for(unsigned shift:{16u,8u,0u}) {
            unsigned low=255,maximum=0;
            for(int dy=-1;dy<=1;++dy) for(int dx=-1;dx<=1;++dx) {
                const auto xx=static_cast<unsigned>(std::clamp(static_cast<int>(x)+dx,0,static_cast<int>(high.width)-1));
                const auto yy=static_cast<unsigned>(std::clamp(static_cast<int>(y)+dy,0,static_cast<int>(high.height)-1));
                const auto sample=px::pixel(baseline,xx,yy);
                if(sample>>24u) { low=std::min(low,(sample>>shift)&255u);maximum=std::max(maximum,(sample>>shift)&255u); }
            }
            const auto value=(after>>shift)&255u;
            check(value>=low&&value<=maximum,"visible channel remains in local range");
        }
    }
    auto repeated=baseline;
    check(bp::apply("common/unittextures/capma_32.ppm",source,cells,factor,repeated)&&repeated.pixels==high.pixels,
          "snapshot calculation is deterministic");
    if(alpha) {
        auto poisoned=baseline;
        for(unsigned y=0;y<poisoned.height;++y) for(unsigned x=0;x<poisoned.width;++x)
            if(!(px::pixel(poisoned,x,y)>>24u)) px::pixel(poisoned,x,y,0x0000ff00u);
        check(bp::apply("common/unittextures/capma_32.ppm",source,cells,factor,poisoned),"transparent-neighbor comparison applied");
        for(unsigned y=0;y<poisoned.height;++y) for(unsigned x=0;x<poisoned.width;++x)
            if(px::pixel(high,x,y)>>24u) check(px::pixel(high,x,y)==px::pixel(poisoned,x,y),"hidden RGB cannot contaminate visible pixels");
    }
}
void guards() {
    const auto source=picture(false);
    const std::vector<hd::Cell> full{{0,0,32,32}};
    px::Image baseline;
    check(hd::upscale(source,full,4,false,baseline,true),"guard reconstruction prepared");
    const auto reject=[&](std::string_view name,const px::Image& input,const std::vector<hd::Cell>& cells,
                          int factor,px::Image result) {
        const auto bytes=result.pixels;
        const auto width=result.width,height=result.height;
        const auto format=result.format;
        check(!bp::apply(name,input,cells,factor,result),"unsupported input declined");
        check(result.pixels==bytes&&result.width==width&&result.height==height&&result.format==format,"declined result retained");
    };
    for(std::string_view name:{"fonts/textures/bigitalic.ppm","federationwar/ranks/rank-v6.ppm",
        "common/textures/rankicon.ppm","common/textures/bullets.ppm","common/textures/unknown.ppm",
        "common/unittextures/custom.ppm","common/unittextures/sub/capma_32.ppm","Common/unittextures/capma_32.ppm"})
        reject(name,source,full,4,baseline);
    for(const std::vector<hd::Cell>& cells:{std::vector<hd::Cell>{},std::vector<hd::Cell>{{0,0,16,32},{16,0,16,32}},
        std::vector<hd::Cell>{{0,0,32,32},{8,8,8,8}},std::vector<hd::Cell>{{1,0,31,32}},
        std::vector<hd::Cell>{{0,-1,32,33}},std::vector<hd::Cell>{{0,0,33,32}}})
        reject("common/textures/weapn_plas3.ppm",source,cells,4,baseline);
    for(int factor:{0,1,3,8}) reject("common/textures/weapn_plas3.ppm",source,full,factor,baseline);
    reject("common/textures/weapn_plas3.ppm",image(31,32,0xffaabbccu),full,4,baseline);
    reject("common/textures/weapn_plas3.ppm",source,full,2,baseline);
    auto short_source=source;short_source.pixels.pop_back();
    reject("common/textures/weapn_plas3.ppm",short_source,full,4,baseline);
    auto short_result=baseline;short_result.pixels.pop_back();
    reject("common/textures/weapn_plas3.ppm",source,full,4,short_result);
    auto native=source;native.format={16,0xf800,0x7e0,0x1f,0};native.pixels.resize(px::byte_size(32,32,native.format));
    reject("common/textures/weapn_plas3.ppm",native,full,4,baseline);
    auto neutral=image(32,32,0xff789abcu),neutral_high=image(128,128,0xff789abcu);
    reject("common/textures/weapn_plas3.ppm",neutral,full,4,neutral_high);
    auto invisible=image(32,32,0x00112233u),invisible_high=image(128,128,0x00ccbbaau);
    reject("common/textures/weapn_plas3.ppm",invisible,full,4,invisible_high);
    const std::vector<hd::Cell> panels{{0,6,256,98},{0,131,256,125}};
    const auto altered=image(256,256,0xffdac079u);
    check(bp::rgba_fingerprint(altered)!=bp::setup2_rgba_fingerprint,"custom panel is not authenticated");
    reject("interface/textures/setup2.ppm",altered,panels,2,image(512,512,0xffdac079u));
    check(bp::expected_cells(bp::Kind::emblem,panels),"installed panel cells recognized");
    check(bp::expected_cells(bp::Kind::emblem,{panels[1],panels[0]}),"cell order is immaterial");
    check(!bp::expected_cells(bp::Kind::emblem,{{0,0,256,256}}),"undocumented panel bounds declined");
    // The complete original badge remains a private-data audit input; no
    // copyrighted image or fabricated positive authentication is embedded here.
}
} // namespace

int run_briefing_precision_tests() {
    precision_checks=0;
    check(bp::unit_names.size()==44u&&bp::equipment_names.size()==104u,"explicit inventory size");
    for(const auto name:bp::unit_names)
        check(bp::classify(std::string("common/unittextures/")+std::string(name))==bp::Kind::thumbnail,"catalogued unit name");
    for(const auto name:bp::equipment_names)
        check(bp::classify(std::string("common/textures/")+std::string(name))==bp::Kind::thumbnail,"catalogued equipment name");
    for(int factor:{2,4}) for(bool alpha:{false,true}) checked_picture(factor,alpha);
    guards();
    std::cout<<"Briefing precision: "<<precision_checks<<" checks, 0 failures (alpha, local range, frames and fallback).\n";
    return 0;
}
