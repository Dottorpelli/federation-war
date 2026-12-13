#include "fw_visual_texture_quality.h"
#include <cstdlib>
#include <iostream>
#include <limits>
#if defined(_WIN32)
#include "fw_visual_texture.h"
#include <memory>
#endif

namespace hd=fw031::texture_hd;
static std::uint64_t checks=0;
static void check(bool result,const char* message) {
    ++checks;
    if(!result) { std::cerr<<message<<'\n'; std::exit(1); }
}
static hd::Image image(std::uint32_t side,hd::Format format,std::uint32_t value) {
    hd::Image result{side,side,format,{}};
    result.pixels.resize(hd::byte_size(side,side,format));
    for(std::uint32_t y=0;y<side;++y) for(std::uint32_t x=0;x<side;++x) hd::pixel(result,x,y,value);
    return result;
}
static hd::Image native_copy(const hd::Image& source,hd::Format format) {
    hd::Image result{source.width,source.height,format,{}};
    result.pixels.resize(hd::byte_size(result.width,result.height,format));
    const hd::NativePacking pack(format);
    for(std::uint32_t y=0;y<source.height;++y) for(std::uint32_t x=0;x<source.width;++x)
        hd::pixel(result,x,y,pack(hd::pixel(source,x,y)));
    return result;
}
static std::string source_bytes(const hd::Image& source,bool alpha) {
    std::string result=alpha?"P7\n":"P6\n";
    result+=std::to_string(source.width)+" "+std::to_string(source.height)+"\n255\n";
    for(std::uint32_t y=0;y<source.height;++y) for(std::uint32_t x=0;x<source.width;++x) {
        const auto p=hd::pixel(source,x,y);
        for(unsigned shift:{16u,8u,0u}) result.push_back(static_cast<char>((p>>shift)&255u));
        if(alpha) result.push_back(static_cast<char>(p>>24u));
    }
    return result;
}
static void source_rule_tests() {
    constexpr hd::Format rgb565{16,0xf800,0x7e0,0x1f,0};
    constexpr hd::Format rgb555{16,0x7c00,0x3e0,0x1f,0};
    constexpr hd::Format rgba1555{16,0x7c00,0x3e0,0x1f,0x8000};
    constexpr hd::Format rgba4444{16,0xf00,0xf0,0xf,0xf000};
    constexpr auto rgba8888=hd::source_rgba8;
    const auto world=hd::asset_policy("export/pows/tsource/","unit.ppm");
    const auto unknown=hd::asset_policy("sprites/effects/","unknown_l.ppm");
    check(world.eligible&&world.filter&&!world.effect,"World policy changed family");
    check(unknown.eligible&&!unknown.filter&&unknown.effect,"Unknown atlas allowed neighborhood filtering");
    check(hd::asset_policy("D:\\game\\Sprites\\Effects\\","AlphaSmoke2_L.PPM").grid==hd::CellGrid{4,4},
          "Known effect alias lost frame grid");
    check(hd::asset_policy("sprites/effects/","fx_01.ppm").grid==hd::CellGrid{2,2},"Effect quarter grid missing");
    check(hd::asset_policy("sprites/effects/","lighting1.ppm").filter,"Whole-image effect rejected");
    check(hd::asset_policy("sprites/icons/","retrieval.ppm").filter,"Retrieval marker rejected");
    for(const auto path:{"sprites/editor/","sprites/fonts/","hud/textures/","sprites/effects_fake/","movies/"})
        check(!hd::asset_policy(path,"world_destin.ppm").eligible,"Unrelated family entered world upload");
    for(const auto name:{"../unit.ppm","nested/unit.ppm","nested\\unit.ppm","unit.bmp","unit:alt.ppm"})
        check(!hd::asset_policy("export/pows/tsource/",name).eligible,"Invalid source filename accepted");
    check(hd::master_name("Warrior_L.PPM")=="Warrior.PPM","Master filename not derived conservatively");
    check(hd::master_name("unit.ppm").empty()&&hd::master_name("unit_l.ppm.bak").empty(),"False master filename");

    auto one=image(1,rgba8888,0x800a0d20u);
    for(bool alpha:{false,true}) {
        auto bytes=source_bytes(one,alpha);
        hd::Image parsed;
        bool kind=!alpha;
        check(hd::source_ppm(bytes,1,1,parsed,false,&kind)&&kind==alpha,"Legacy PNM source rejected");
        check(hd::pixel(parsed,0,0)==(alpha?0x800a0d20u:0xff0a0d20u),"First binary whitespace pixels consumed");
        const std::string header=alpha?"P7\r\n# test\r\n+1 # width\n+1\n+255\r\n":"P6\r\n# test\r\n+1 # width\n+1\n+255\r\n";
        bytes=header+bytes.substr(bytes.size()-(alpha?4u:3u));
        check(hd::source_ppm(bytes,1,1,parsed,false,&kind),"PNM comment/CRLF/plus compatibility regressed");
        const auto saved=parsed.pixels;
        for(const auto& bad:{bytes.substr(0,bytes.size()-1u),bytes+"x",std::string("P7\nWIDTH 1\nHEIGHT 1\nENDHDR\n"),
                           std::string("P6\n1 1\n256\nabc"),std::string("P6\n9999999999999999999999 1\n255\nabc"),
                           std::string("P6\n#")+std::string(4096u,'x')+"\n1 1\n255\nabc"}) {
            check(!hd::source_ppm(bad,1,1,parsed,false,&kind),"Malformed source accepted");
            check(parsed.pixels==saved&&kind==alpha,"Rejected source changed caller output");
        }
        check(!hd::source_ppm(bytes,2,1,parsed)&&!hd::source_ppm(bytes,0,1,parsed)&&
              !hd::source_ppm(bytes,2049,1,parsed),"Source dimension mismatch accepted");
        if(!alpha) check(!hd::source_ppm(bytes,1,1,parsed,true),"RGB source accepted as required RGBA");
    }

    const hd::NativePacking pack565(rgb565),pack1555(rgba1555),pack4444(rgba4444);
    for(std::uint32_t c=0;c<256u;++c) {
        const auto p=(c<<24u)|(c<<16u)|(c<<8u)|c;
        check(pack565(p)==((c>>3u)<<11u|((c>>2u)<<5u)|(c>>3u)),"565 truncation differs from native converter");
        check(pack1555(p)==((c>>7u)<<15u|((c>>3u)<<10u)|((c>>3u)<<5u)|(c>>3u)),"1555 truncation mismatch");
        check(pack4444(p)==((c>>4u)*0x1111u),"4444 truncation mismatch");
    }
    auto original=image(8,rgba8888,0xff000000u);
    for(std::uint32_t y=0;y<8u;++y) for(std::uint32_t x=0;x<8u;++x)
        hd::pixel(original,x,y,0xff000000u|((x*31u+y)<<16u)|((y*29u+x)<<8u)|(x*17u+y*13u));
    auto master=image(16,rgba8888,0xff000000u);
    for(std::uint32_t y=0;y<16u;++y) for(std::uint32_t x=0;x<16u;++x)
        hd::pixel(master,x,y,0xff000000u|((x*13u+y)<<16u)|((y*11u+x)<<8u)|((x+y)%2u?0xf0u:0x0fu));
    for(const auto f:{rgb565,rgb555,rgba1555,rgba4444,rgba8888}) {
        auto native=native_copy(original,f);
        if(f==rgb555) for(std::uint32_t y=0;y<8u;++y) for(std::uint32_t x=0;x<8u;++x)
            hd::pixel(native,x,y,hd::pixel(native,x,y)|0x8000u);
        const auto before=native.pixels;
        check(hd::source_matches_native(native,original),"Original packed source/cache identity failed");
        auto mismatched=original;
        hd::pixel(mismatched,0,0,0xffffffffu);
        check(!hd::source_matches_native(native,mismatched),"Divergent cache falsely matched source");
        std::vector<hd::Image> chain{native,image(4,f,f.alpha|hd::encode(127,f.red)),image(2,f,f.alpha|hd::encode(63,f.green))};
        const auto saved=chain;
        std::vector<hd::Image> result;
        hd::DetailSource selected=hd::DetailSource::Native;
        check(hd::upgrade_chain_from_sources(chain,true,result,world,true,&original,&master,&selected)&&
              selected==hd::DetailSource::Master,"Authored master not selected");
        const auto packed_master=native_copy(master,f);
        for(std::uint32_t y=0;y<16u;++y) for(std::uint32_t x=0;x<16u;++x) {
            const auto reserved=f==rgb555?0x8000u:0u;
            check(hd::pixel(result[0],x,y)==(hd::pixel(packed_master,x,y)|reserved),"Master pixel was interpolated or recolored");
        }
        for(std::size_t level=0;level<chain.size();++level) {
            check(result[level+1u].pixels==saved[level].pixels,"Enhanced chain altered a native mip byte");
            check(chain[level].pixels==saved[level].pixels,"Upgrade changed native source vector");
        }
        check(hd::upgrade_chain_from_sources(chain,false,result,world,true,&original,&master)==false,
              "Non-mipmapped surface accepted multiple levels");
        check(hd::upgrade_chain_from_sources({native},false,result,world,true,&original,nullptr,&selected)&&
              selected==hd::DetailSource::Original&&result.size()==1u,"Missing master did not fall back to source filter");
        check(hd::upgrade_chain_from_sources(chain,true,result,world,true,&mismatched,&master,&selected)&&
              selected==hd::DetailSource::Native,"Divergent source/master did not retain native filtering");
        std::vector<hd::Image> previous;
        check(hd::upgrade_chain(chain,true,previous),"Opaque baseline unexpectedly rejected");
        check(previous[0].pixels==result[0].pixels,"Native fallback changed historical opaque pixels");
        check(hd::upgrade_chain_from_sources(chain,true,result,world,false,nullptr,nullptr,&selected),"Legacy switches rejected opaque material");
        for(std::size_t level=0;level<previous.size();++level)
            check(result[level].pixels==previous[level].pixels,"All new switches disabled differs from pre-pass output");
        const auto sentinel=result;
        check(!hd::upgrade_chain_from_sources(chain,true,result,unknown,true,&original,nullptr),"Unknown atlas filtered without master");
        check(result[0].pixels==sentinel[0].pixels,"Atlas fallback destroyed caller output");
        check(hd::upgrade_chain_from_sources(chain,true,result,unknown,true,&original,&master,&selected)&&
              selected==hd::DetailSource::Master,"Unknown atlas rejected exact authored master");
        auto malformed_master=master; malformed_master.pixels.pop_back();
        check(!hd::upgrade_chain_from_sources(chain,true,result,unknown,true,&original,&malformed_master),"Malformed master accepted");
        check(native.pixels==before,"Source/native identity check mutated packed bytes");
    }
    auto transparent_original=original;
    hd::pixel(transparent_original,0,0,0x00000000u);
    const auto opaque_native=native_copy(original,rgb565);
    check(!hd::source_matches_native(opaque_native,transparent_original),"Source alpha silently discarded by RGB native format");
    auto transparent_master=master;
    hd::pixel(transparent_master,0,0,0x00000000u);
    std::vector<hd::Image> incompatible;
    check(!hd::upgrade_chain_from_sources({opaque_native},false,incompatible,unknown,true,&original,&transparent_master),
          "Master alpha silently discarded by RGB native format");

    for(const auto f:{rgba1555,rgba4444,rgba8888}) {
        auto rgba=image(16,rgba8888,0u);
        for(std::uint32_t y=0;y<16u;++y) for(std::uint32_t x=0;x<16u;++x)
            hd::pixel(rgba,x,y,((y*16u+x)<<24u)|0x3866b4u);
        const auto native=native_copy(rgba,f);
        hd::Image high;
        check(hd::expand_alpha_preserving(native,high),"Translucent/cutout expansion failed");
        const auto rgb=f.red|f.green|f.blue;
        for(std::uint32_t y=0;y<32u;++y) for(std::uint32_t x=0;x<32u;++x) {
            check((hd::pixel(high,x,y)&f.alpha)==(hd::pixel(native,x/2u,y/2u)&f.alpha),"Filtered alpha changed coverage");
            check((hd::pixel(high,x,y)&rgb)==(hd::pixel(native,x/2u,y/2u)&rgb),"Uniform visible color changed across alpha ramp");
        }
        for(int threshold=0;threshold<256;++threshold) {
            unsigned before=0,after=0;
            for(std::uint32_t y=0;y<16u;++y) for(std::uint32_t x=0;x<16u;++x)
                before+=hd::decode(hd::pixel(native,x,y),f.alpha)>=threshold?1u:0u;
            for(std::uint32_t y=0;y<32u;++y) for(std::uint32_t x=0;x<32u;++x)
                after+=hd::decode(hd::pixel(high,x,y),f.alpha)>=threshold?1u:0u;
            check(after==before*4u,"Alpha-test silhouette coverage changed at a threshold");
        }
        std::vector<hd::Image> result;
        check(!hd::upgrade_chain_from_sources({native},false,result,world,false),"Alpha switch disabled still upgraded cutout");
        check(hd::upgrade_chain_from_sources({native},false,result,world,true,&rgba),"Original alpha source filter failed");
        for(std::uint32_t y=0;y<32u;++y) for(std::uint32_t x=0;x<32u;++x)
            check((hd::pixel(result[0],x,y)&f.alpha)==(hd::pixel(native,x/2u,y/2u)&f.alpha),"Full-color source changed packed alpha coverage");
    }
    auto fringe=image(8,rgba8888,0x00ff0000u);
    for(std::uint32_t y=2;y<6;++y) for(std::uint32_t x=2;x<6;++x) hd::pixel(fringe,x,y,0xff0000ffu);
    hd::Image high;
    check(hd::expand_alpha_preserving(fringe,high),"Premultiplied boundary fixture failed");
    for(std::uint32_t y=0;y<16u;++y) for(std::uint32_t x=0;x<16u;++x)
        if(hd::pixel(high,x,y)&0xff000000u) check((hd::pixel(high,x,y)&0xffffffu)==0xffu,"Invisible red contaminated visible blue edge");
    for(bool alpha:{false,true}) {
        auto atlas=image(8,rgba8888,0u);
        const std::array<std::uint32_t,4> colors{0xffff0000u,0xff00ff00u,0xff0000ffu,0xffffffffu};
        for(std::uint32_t y=0;y<8u;++y) for(std::uint32_t x=0;x<8u;++x) {
            auto color=colors[(y/4u)*2u+x/4u];
            if(alpha) color&=0x40ffffffu;
            hd::pixel(atlas,x,y,color);
        }
        check(hd::expand_cells(atlas,{2,2},high),"Atlas cells could not expand");
        for(std::uint32_t y=0;y<16u;++y) for(std::uint32_t x=0;x<16u;++x)
            check(hd::pixel(high,x,y)==hd::pixel(atlas,x/2u,y/2u),"Neighbor animation frame contaminated a cell boundary");
        for(const auto grid:{hd::CellGrid{0,2},hd::CellGrid{2,0},hd::CellGrid{3,2},hd::CellGrid{64,64}})
            check(!hd::expand_cells(atlas,grid,high),"Invalid atlas grid accepted");
    }
    const auto tiny=image(4,rgb565,0x7654u);
    check(hd::expand_cells(tiny,{1,1},high)&&high.width==8u,"Four-pixel material failed safe expansion");
    auto invalid=tiny; invalid.pixels.pop_back();
    check(!hd::expand_cells(invalid,{1,1},high),"Truncated source passed extended filter");
}
#if defined(_WIN32)
namespace runtime_test {
static_assert(sizeof(void*)==4,"Legacy D3D runtime test must be Win32");
struct Surface {
    void** table=nullptr;
    unsigned refs=1;
    hd::Desc desc{};
    std::vector<std::uint8_t> bytes;
    Surface* child=nullptr;
    bool locked=false,fail_lock=false;
};
struct Driver {
    void** table=nullptr;
    std::vector<std::unique_ptr<Surface>> surfaces;
    bool fail_create=false;
    int fail_level=-1;
    unsigned max_width=2048;
    unsigned creates=0;
};
static ULONG __stdcall add_ref(void* p) { return ++static_cast<Surface*>(p)->refs; }
static ULONG __stdcall release(void* p) {
    auto& s=*static_cast<Surface*>(p);
    check(s.refs>0,"COM surface released twice");
    if(--s.refs==0) {
        check(!s.locked,"A locked surface was released");
        if(s.child) release(s.child);
    }
    return s.refs;
}
static HRESULT __stdcall describe(void* p,void* out) {
    *static_cast<hd::Desc*>(out)=static_cast<Surface*>(p)->desc;
    return 0;
}
static HRESULT __stdcall lock(void* p,void*,void* out,DWORD,void*) {
    auto& s=*static_cast<Surface*>(p);
    if(s.fail_lock) return -1;
    check(!s.locked,"COM surface double lock");
    auto d=s.desc;
    d[4]=d[3]*(d[21]/8u);
    d[9]=static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(s.bytes.data()));
    *static_cast<hd::Desc*>(out)=d;
    s.locked=true;
    return 0;
}
static HRESULT __stdcall unlock(void* p,void*) {
    auto& s=*static_cast<Surface*>(p);
    check(s.locked,"COM surface double unlock");
    s.locked=false;
    return 0;
}
static HRESULT __stdcall next(void* p,void*,void** out) {
    auto* child=static_cast<Surface*>(p)->child;
    if(!child) { *out=nullptr; return -1; }
    add_ref(child); *out=child; return 0;
}
static std::array<void*,33>& surface_table() {
    static std::array<void*,33> table{};
    table[1]=reinterpret_cast<void*>(&add_ref);
    table[2]=reinterpret_cast<void*>(&release);
    table[0x30/4]=reinterpret_cast<void*>(&next);
    table[0x58/4]=reinterpret_cast<void*>(&describe);
    table[0x64/4]=reinterpret_cast<void*>(&lock);
    table[0x80/4]=reinterpret_cast<void*>(&unlock);
    return table;
}
static Surface* create_chain(Driver& driver,hd::Desc spec) {
    Surface* first=nullptr;
    Surface* previous=nullptr;
    const unsigned count=(spec[1]&0x20000u)?spec[6]:1u;
    for(unsigned level=0;level<count;++level) {
        auto item=std::make_unique<Surface>();
        item->table=surface_table().data();
        item->desc=spec;
        item->bytes.resize(static_cast<std::size_t>(spec[3])*spec[2]*(spec[21]/8u));
        item->fail_lock=driver.fail_level==static_cast<int>(level);
        auto* raw=item.get();
        if(previous) previous->child=raw;
        else first=raw;
        previous=raw;
        driver.surfaces.push_back(std::move(item));
        spec[3]=std::max(1u,spec[3]/2u); spec[2]=std::max(1u,spec[2]/2u);
    }
    return first;
}
static HRESULT __stdcall create(void* p,void* desc,void** out,void*) {
    auto& driver=*static_cast<Driver*>(p);
    ++driver.creates;
    if(driver.fail_create||(*static_cast<hd::Desc*>(desc))[3]>driver.max_width) { *out=nullptr; return -1; }
    *out=create_chain(driver,*static_cast<hd::Desc*>(desc));
    return 0;
}
static void run(bool fail_create,int fail_level,bool mipped) {
    std::array<void*,7> driver_table{};
    driver_table[6]=reinterpret_cast<void*>(&create);
    Driver driver; driver.table=driver_table.data();
    hd::Desc native{};
    native[0]=0x7c; native[1]=mipped?0x21007u:0x1007u;
    native[2]=8; native[3]=8; native[6]=mipped?3u:0u;
    native[18]=32; native[19]=0x41; native[21]=32;
    native[22]=0xff0000; native[23]=0xff00; native[24]=0xff; native[25]=0xff000000;
    native[26]=mipped?0x401008u:0x1000u; native[27]=0x10;
    Surface* original=create_chain(driver,native);
    for(auto& surface:driver.surfaces) {
        auto pixels=image(surface->desc[3],hd::format(native),0xff000000u|surface->desc[3]*0x123456u);
        surface->bytes=std::move(pixels.pixels);
    }
    const auto source_pixels=original->bytes;
    driver.fail_create=fail_create; driver.fail_level=fail_level;
    alignas(4) std::array<std::uint8_t,0x360> owner{};
    alignas(4) std::array<std::uint8_t,12> entry{};
    hd::field<hd::Surface>(owner.data(),0x354)=reinterpret_cast<hd::Surface>(&driver);
    hd::field<hd::Surface>(entry.data(),8)=reinterpret_cast<hd::Surface>(original);
    hd::state().configured=true; hd::state().enabled=true; hd::state().limit=1048576;
    hd::state().quality=false; hd::state().scale=2;
    const bool success=hd::promote(owner.data(),entry.data());
    check(success==(!fail_create&&fail_level<0),"Unexpected driver fallback result");
    auto* result=reinterpret_cast<Surface*>(hd::field<hd::Surface>(entry.data(),8));
    if(success) {
        check(result!=original&&result->desc[3]==16,"Native surface not replaced by physical HD surface");
        check(original->refs==0,"Native surface ownership leaked after replacement");
        check(result->refs==1,"HD base surface references leaked");
        if(mipped) check(result->child&&result->child->bytes==source_pixels,"Native GPU mip bytes changed");
        else check(!result->child,"Mipmap-disabled surface gained a chain");
        check(hd::state().budget.used==(mipped?1024u:768u),"Runtime budget size incorrect");
    } else {
        check(result==original&&original->refs==1,"Driver failure changed native surface ownership");
        check(original->bytes==source_pixels,"Driver failure changed native pixels");
        check(hd::state().budget.used==0,"Rejected upgrade consumed budget");
    }
    hd::before_release(reinterpret_cast<hd::Surface>(result));
    release(result);
    check(hd::state().budget.used==0,"Runtime texture release did not recover budget");
    for(const auto& surface:driver.surfaces)
        check(surface->refs==0&&!surface->locked,"COM reference/lock survived complete texture teardown");
}
enum class SourceCase {
    MasterRgb,MasterAlpha,MasterMissing,CacheMismatch,MasterTypeMismatch,SourceFilesDisabled,
    SourceMastersDisabled,UnknownMaster,UnknownMissing,AlphaDisabled,EffectsDisabled,
    MissingSource,MalformedSource,Small4,Classic
};
struct FixtureReader {
    std::string source,master,base_path,master_path;
    std::vector<std::string>* reads=nullptr;
    bool operator()(const std::string& path,std::string& bytes) const {
        reads->push_back(path);
        check(path==base_path||path==master_path,"Source reader reached an unexpected native path");
        const auto& result=path==base_path?source:master;
        if(result.empty()) return false;
        bytes=result;
        return true;
    }
};
static unsigned source_scenarios=0;
static void run_source(SourceCase scenario,bool fail_create=false,int fail_level=-1,
                       bool quality=false,bool small_budget=false,unsigned max_width=2048u) {
    ++source_scenarios;
    const bool alpha=scenario==SourceCase::MasterAlpha||scenario==SourceCase::MasterTypeMismatch||
                     scenario==SourceCase::AlphaDisabled;
    const bool effect=scenario==SourceCase::UnknownMaster||scenario==SourceCase::UnknownMissing||
                      scenario==SourceCase::EffectsDisabled;
    const auto side=scenario==SourceCase::Small4?4u:8u;
    const hd::Format format=alpha?hd::Format{16,0xf00,0xf0,0xf,0xf000}:hd::Format{16,0xf800,0x7e0,0x1f,0};
    auto source=image(side,hd::source_rgba8,0xff000000u);
    auto master=image(side*2u,hd::source_rgba8,0xff000000u);
    for(std::uint32_t y=0;y<side;++y) for(std::uint32_t x=0;x<side;++x) {
        const auto a=alpha?((x+y)%4u)*85u:255u;
        hd::pixel(source,x,y,(a<<24u)|((x*23u)<<16u)|((y*29u)<<8u)|0x2du);
    }
    for(std::uint32_t y=0;y<side*2u;++y) for(std::uint32_t x=0;x<side*2u;++x) {
        const auto a=alpha?(((x+y)&1u)?0u:255u):255u;
        hd::pixel(master,x,y,(a<<24u)|((x*11u)<<16u)|((y*13u)<<8u)|(((x+y)&1u)?0x12u:0xefu));
    }
    const auto native_pixels=native_copy(source,format);
    std::array<void*,7> driver_table{};
    driver_table[6]=reinterpret_cast<void*>(&create);
    Driver driver; driver.table=driver_table.data();
    hd::Desc native{};
    native[0]=0x7c; native[1]=0x21007u; native[2]=side; native[3]=side; native[6]=3u;
    native[18]=32; native[19]=format.alpha?0x41u:0x40u; native[21]=format.bits;
    native[22]=format.red; native[23]=format.green; native[24]=format.blue; native[25]=format.alpha;
    native[26]=0x401008u; native[27]=0x10;
    Surface* original=create_chain(driver,native);
    original->bytes=native_pixels.pixels;
    std::vector<std::vector<std::uint8_t>> mip_bytes;
    for(const auto& surface:driver.surfaces) mip_bytes.push_back(surface->bytes);
    alignas(4) std::array<std::uint8_t,0x360> owner{};
    alignas(4) std::array<std::uint8_t,12> entry{};
    alignas(4) std::array<std::uint8_t,0x38> name{};
    alignas(4) std::array<std::uint8_t,0x10c> directory{};
    const std::string dir=effect?"D:\\Game\\Sprites\\Effects\\":"D:\\Game\\Export\\Pows\\tsource\\";
    const std::string file="fixture_l.ppm";
    std::memcpy(directory.data()+8,dir.c_str(),dir.size()+1u);
    std::memcpy(name.data()+8,file.c_str(),file.size()+1u);
    hd::field<void*>(name.data(),0x30)=directory.data();
    hd::field<void*>(entry.data(),4)=name.data();
    hd::field<hd::Surface>(owner.data(),0x354)=reinterpret_cast<hd::Surface>(&driver);
    hd::field<hd::Surface>(entry.data(),8)=reinterpret_cast<hd::Surface>(original);
    std::vector<std::string> reads;
    FixtureReader reader{source_bytes(source,alpha),source_bytes(master,alpha),dir+file,dir+"fixture.ppm",&reads};
    if(scenario==SourceCase::MasterMissing||scenario==SourceCase::UnknownMissing) reader.master.clear();
    if(scenario==SourceCase::MissingSource) reader.source.clear();
    if(scenario==SourceCase::MalformedSource) reader.source="P7\n8 8\n255\nshort";
    if(scenario==SourceCase::CacheMismatch) {
        auto wrong=source; hd::pixel(wrong,0,0,0xffffffffu);
        reader.source=source_bytes(wrong,alpha);
    }
    if(scenario==SourceCase::MasterTypeMismatch) reader.master=source_bytes(master,false);
    check(hd::state().budget.used==0,"Previous fixture leaked world budget");
    hd::state()=hd::State{};
    hd::state().configured=true; hd::state().enabled=scenario!=SourceCase::Classic;
    hd::state().quality=quality; hd::state().scale=2;
    hd::state().limit=small_budget?4u*native_pixels.pixels.size():1048576u;
    hd::state().source_files=scenario!=SourceCase::SourceFilesDisabled;
    hd::state().source_masters=scenario!=SourceCase::SourceMastersDisabled;
    hd::state().alpha=scenario!=SourceCase::AlphaDisabled;
    hd::state().effects=scenario!=SourceCase::EffectsDisabled;
    driver.fail_create=fail_create; driver.fail_level=fail_level;
    driver.max_width=max_width;
    const auto policy=hd::entry_source(entry.data()).policy;
    check(policy.eligible&&policy.effect==effect,"Native entry metadata not classified correctly");
    bool success=false;
    if(scenario==SourceCase::Classic) hd::after_upload(owner.data(),entry.data());
    else success=hd::promote(owner.data(),entry.data(),policy,reader);
    const bool rejected=scenario==SourceCase::UnknownMissing||scenario==SourceCase::AlphaDisabled||
                        scenario==SourceCase::EffectsDisabled||scenario==SourceCase::Classic;
    const bool expected=!rejected&&!fail_create&&(fail_level<0||(quality&&fail_level==4));
    check(success==expected,"Source runtime upload/fallback result differs from policy");
    const auto expected_reads=scenario==SourceCase::SourceFilesDisabled||scenario==SourceCase::AlphaDisabled||
                              scenario==SourceCase::EffectsDisabled||scenario==SourceCase::Classic?0u:
                              scenario==SourceCase::SourceMastersDisabled||scenario==SourceCase::CacheMismatch||
                              scenario==SourceCase::MissingSource||scenario==SourceCase::MalformedSource?1u:2u;
    check(reads.size()==expected_reads,"Source fallback/disable switch performed incorrect file I/O");
    check(hd::state().source_mismatch==(scenario==SourceCase::CacheMismatch?1u:0u),"Cache mismatch counter incorrect");
    auto* result=reinterpret_cast<Surface*>(hd::field<hd::Surface>(entry.data(),8));
    if(success) {
        const bool uses_original=scenario!=SourceCase::CacheMismatch&&scenario!=SourceCase::SourceFilesDisabled&&
                                 scenario!=SourceCase::MissingSource&&scenario!=SourceCase::MalformedSource;
        const bool uses_master=uses_original&&scenario!=SourceCase::MasterMissing&&
                               scenario!=SourceCase::MasterTypeMismatch&&scenario!=SourceCase::SourceMastersDisabled;
        check(hd::state().local_sources==(uses_original?1u:0u)&&hd::state().masters==(uses_master?1u:0u),
              "Runtime source/master selection metadata incorrect");
        check(original->refs==0&&result->refs==1,"Source upload transferred COM ownership incorrectly");
        const unsigned factor=quality&&!effect&&!small_budget&&max_width>=side*4u&&fail_level!=4?4u:2u;
        check(result->desc[3]==side*factor&&result->desc[21]==format.bits,"Source upload changed native format or target dimensions");
        check(hd::state().upgraded4==(factor==4u?1u:0u),"4x runtime counter differs from actual allocation");
        if(uses_master) {
            auto* exact=factor==4u?result->child:result;
            check(exact&&exact->bytes==native_copy(master,format).pixels,"Authored master changed before GPU upload");
        } else if(!uses_original&&!alpha&&!quality) {
            hd::Image baseline;
            check(hd::expand_opaque(native_pixels,baseline)&&result->bytes==baseline.pixels,"Source fallback changed old opaque upload");
        }
        if(alpha&&!uses_master) {
            hd::Image high{side*factor,side*factor,format,result->bytes};
            for(std::uint32_t y=0;y<side*factor;++y) for(std::uint32_t x=0;x<side*factor;++x)
                check((hd::pixel(high,x,y)&format.alpha)==(hd::pixel(native_pixels,x/factor,y/factor)&format.alpha),
                      "Rejected master type changed native cutout coverage");
        }
        auto* mip=result->child;
        if(factor==4u) {
            check(mip&&mip->desc[3]==side*2u,"4x texture omitted its intermediate mip level");
            mip=mip->child;
        }
        for(const auto& bytes:mip_bytes) {
            check(mip&&mip->bytes==bytes,"Source upload modified a native mip level");
            mip=mip->child;
        }
        check(!mip,"Source upgrade added unwanted lower mip levels");
        check(hd::state().budget.used==(factor==4u?20u:4u)*native_pixels.pixels.size(),"Source upload extra-memory accounting incorrect");
        if(quality&&!effect&&(small_budget||max_width<side*4u||fail_level==4))
            check(hd::state().quality_fallbacks==1u,"Bounded 2x fallback was not recorded");
    } else {
        check(result==original&&original->refs==1&&result->bytes==mip_bytes[0],"Failed source upgrade changed native ownership or pixels");
        check(hd::state().budget.used==0&&hd::state().upgraded==0&&hd::state().masters==0,"Failed source upgrade retained accounting");
    }
    hd::before_release(reinterpret_cast<hd::Surface>(result));
    release(result);
    check(hd::state().budget.used==0,"Source texture purge did not recover budget");
    for(const auto& surface:driver.surfaces)
        check(surface->refs==0&&!surface->locked,"Source fixture leaked a COM reference or lock");
}
static void run_all() {
    run(false,-1,true); run(false,-1,false);
    run(true,-1,true); run(false,0,true); run(false,2,true);
    for(const auto scenario:{SourceCase::MasterRgb,SourceCase::MasterAlpha,SourceCase::MasterMissing,
        SourceCase::CacheMismatch,SourceCase::MasterTypeMismatch,SourceCase::SourceFilesDisabled,
        SourceCase::SourceMastersDisabled,SourceCase::UnknownMaster,SourceCase::UnknownMissing,
        SourceCase::AlphaDisabled,SourceCase::EffectsDisabled,SourceCase::MissingSource,
        SourceCase::MalformedSource,SourceCase::Small4,SourceCase::Classic}) run_source(scenario);
    run_source(SourceCase::MasterRgb,true);
    run_source(SourceCase::MasterAlpha,false,0);
    run_source(SourceCase::MasterAlpha,false,3);
    std::cout<<"Texture source Win32 runtime: "<<source_scenarios<<" scenarios passed\n";
    const auto previous=source_scenarios;
    for(const auto scenario:{SourceCase::MasterRgb,SourceCase::MasterAlpha,SourceCase::MasterMissing,
        SourceCase::CacheMismatch,SourceCase::MasterTypeMismatch,SourceCase::SourceFilesDisabled,
        SourceCase::SourceMastersDisabled,SourceCase::UnknownMaster,SourceCase::UnknownMissing,
        SourceCase::AlphaDisabled,SourceCase::EffectsDisabled,SourceCase::MissingSource,
        SourceCase::MalformedSource,SourceCase::Small4,SourceCase::Classic}) run_source(scenario,false,-1,true);
    run_source(SourceCase::MasterRgb,true,-1,true);
    run_source(SourceCase::MasterAlpha,false,0,true);
    run_source(SourceCase::MasterAlpha,false,3,true);
    run_source(SourceCase::MasterAlpha,false,4,true);
    run_source(SourceCase::MasterRgb,false,-1,true,true);
    run_source(SourceCase::MasterRgb,false,-1,true,false,16u);
    std::cout<<"Texture quality Win32 runtime: "<<(source_scenarios-previous)<<" scenarios passed\n";
}
} // namespace runtime_test
#endif

namespace reconstruction=fw031::image_reconstruction;

// The previous gather-and-decode loop is retained as a test-only oracle.
// Both paths use the same cubic arithmetic; only decoded sample reuse differs.
static hd::Image reference_reconstruction(const hd::Image& source,int factor,
        reconstruction::Alpha alpha,const std::vector<reconstruction::Cell>& cells) {
    namespace detail=reconstruction::detail;
    namespace pixels=fw031::texture_hd;
    detail::Barriers barriers;
    const int width=static_cast<int>(source.width),height=static_cast<int>(source.height);
    check(barriers.build(width,height,cells),"Reference cell bounds rejected");
    const auto* original=&source;
    std::array<detail::Phase,4> phases{};
    for(int p=0;p<factor;++p) phases[static_cast<std::size_t>(p)]=detail::phase(p,factor);
    hd::Image high{source.width*static_cast<unsigned>(factor),
                   source.height*static_cast<unsigned>(factor),reconstruction::rgba8,{}};
    high.pixels.resize(hd::byte_size(high.width,high.height,high.format));
    for(int y=0;y<height;++y) for(int x=0;x<width;++x) {
        const auto center=pixels::pixel(*original,static_cast<unsigned>(x),static_cast<unsigned>(y));
        std::array<std::uint32_t,25> neighborhood{};
        bool uniform=true;
        for(int dy=-2;dy<=2;++dy) for(int dx=-2;dx<=2;++dx) {
            const int xx=std::clamp(x+dx,0,width-1),yy=std::clamp(y+dy,0,height-1);
            const auto p=barriers.crosses(x,y,xx,yy)?center:
                pixels::pixel(*original,static_cast<unsigned>(xx),static_cast<unsigned>(yy));
            neighborhood[static_cast<std::size_t>(dy+2)*5u+static_cast<std::size_t>(dx+2)]=p;
            uniform=uniform&&p==center;
        }
        if(uniform) {
            for(int dy=0;dy<factor;++dy) for(int dx=0;dx<factor;++dx)
                pixels::pixel(high,static_cast<unsigned>(x*factor+dx),static_cast<unsigned>(y*factor+dy),center);
            continue;
        }
        std::array<detail::Sample,25> samples{};
        for(std::size_t p=0;p<samples.size();++p) samples[p]=detail::decode(neighborhood[p]);
        std::array<std::array<detail::Filtered,5>,4> rows{};
        for(int p=0;p<factor;++p) rows[static_cast<std::size_t>(p)]=detail::horizontal(samples,phases[static_cast<std::size_t>(p)]);
        for(int dy=0;dy<factor;++dy) for(int dx=0;dx<factor;++dx) {
            const auto p=detail::reconstruct(samples,rows[static_cast<std::size_t>(dx)],phases[static_cast<std::size_t>(dx)],
                                             phases[static_cast<std::size_t>(dy)],alpha);
            pixels::pixel(high,static_cast<unsigned>(x*factor+dx),static_cast<unsigned>(y*factor+dy),p);
        }
    }
    return high;
}
static void reconstruction_reuse_tests() {
    std::uint32_t rng=0x5a17cd03u;
    std::uint64_t compared=0;
    for(const auto dims:{std::array<unsigned,2>{1,1},{1,9},{9,1},{2,3},{4,4},{7,11},{11,7},{16,16},{37,9},{9,37},{64,64}}) {
        for(unsigned pattern=0;pattern<4;++pattern) {
            hd::Image source{dims[0],dims[1],reconstruction::rgba8,{}};
            source.pixels.resize(hd::byte_size(source.width,source.height,source.format));
            for(unsigned y=0;y<source.height;++y) for(unsigned x=0;x<source.width;++x) {
                rng=rng*1664525u+1013904223u;
                const auto packed=pattern==0?0xff428e19u:
                    pattern==1?(rng|0xff000000u):
                    pattern==2?(rng&0x00ffffffu)|(((x+y)%3u==0?0u:255u)<<24u):rng;
                hd::pixel(source,x,y,packed);
            }
            const auto original=source.pixels;
            std::vector<std::vector<reconstruction::Cell>> grids(1);
            if(source.width>=4&&source.height>=4) {
                const int w=static_cast<int>(source.width),h=static_cast<int>(source.height);
                grids.push_back({{0,0,w/2,h},{w/2,0,w-w/2,h}});
                grids.push_back({{0,0,w,h},{1,1,w-2,h-2},{0,h/2,w,h-h/2}});
            }
            for(const auto& cells:grids) for(int factor:{2,4})
                for(auto alpha:{reconstruction::Alpha::reconstruct,reconstruction::Alpha::preserve_parent}) {
                    auto expected=reference_reconstruction(source,factor,alpha,cells);
                    hd::Image actual;
                    check(reconstruction::upscale(source,factor,actual,alpha,cells),"Cached reconstruction failed");
                    check(actual.width==expected.width&&actual.height==expected.height&&
                          actual.format==expected.format&&actual.pixels==expected.pixels,
                          "Cached reconstruction differs from previous output bytes");
                    compared+=static_cast<std::uint64_t>(actual.width)*actual.height;
                }
            check(source.pixels==original,"Cached reconstruction changed source bytes");
        }
    }
    std::cout<<"Decoded-row reconstruction: "<<compared<<" output pixels identical to previous loop\n";
}

static void smoke_alpha_tests() {
    const auto smoke=hd::asset_policy("sprites/effects/","AlphaSmoke2_l.ppm");
    check(smoke.eligible&&smoke.filter&&smoke.effect&&smoke.smooth_smoke&&
          smoke.grid==hd::CellGrid{4,4},"Verified smoke policy was not selected");
    for(const auto name:{"Effects.ppm","fx_01.ppm","LIGHTING1.ppm","world_bugs.ppm","unknown_l.ppm"})
        check(!hd::asset_policy("sprites/effects/",name).smooth_smoke,"Unreviewed effect selected for alpha grading");
    check(!hd::asset_policy("export/pows/tsource/","AlphaSmoke2.ppm").smooth_smoke,
          "Model material selected for alpha grading");
    auto original=image(16,hd::source_rgba8,0);
    // Each 4x4 atlas cell has a distinct color and partial opacity ramp.
    for(unsigned y=0;y<16;++y) for(unsigned x=0;x<16;++x) {
        const unsigned cell=x/4u+(y/4u)*4u;
        const unsigned alpha=((x%4u)+4u*(y%4u))*17u;
        const unsigned rgb=cell%2u?0x00ff0000u:0x000000ffu;
        hd::pixel(original,x,y,(alpha<<24u)|rgb);
    }
    const auto native=original;
    const std::vector<hd::Image> chain{native,image(8,hd::source_rgba8,0x33778899u),
                                      image(4,hd::source_rgba8,0x11887766u)};
    for(unsigned factor:{2u,4u}) {
        std::vector<hd::Image> classic,soft;
        check(hd::upgrade_quality_chain(chain,true,classic,smoke,true,&original,nullptr,nullptr,factor,false),
              "Prior smoke path rejected");
        check(hd::upgrade_quality_chain(chain,true,soft,smoke,true,&original,nullptr,nullptr,factor,true),
              "Soft smoke path rejected");
        unsigned changed=0;
        for(unsigned y=0;y<16;++y) for(unsigned x=0;x<16;++x) {
            const unsigned parent=hd::pixel(native,x,y)>>24u;
            unsigned sum=0;
            for(unsigned yy=0;yy<factor;++yy) for(unsigned xx=0;xx<factor;++xx) {
                const auto p=hd::pixel(soft[0],x*factor+xx,y*factor+yy);
                const auto old=hd::pixel(classic[0],x*factor+xx,y*factor+yy);
                const unsigned a=p>>24u;
                check((p&0xffffffu)==(old&0xffffffu),"Smoke alpha grade changed existing RGB");
                check(a<=parent+hd::smoke_alpha_delta&&parent<=a+hd::smoke_alpha_delta,
                      "Smoke alpha exceeded bounded variation");
                if(parent==0u||parent==255u) check(a==parent,"Smoke endpoint coverage changed");
                sum+=a;changed+=static_cast<unsigned>(p!=old);
            }
            check(sum==parent*factor*factor,"Smoke parent mean alpha changed");
        }
        check(changed>0,"Smoke alpha reconstruction produced no local variation");
        const auto prefix_count=factor==4u?2u:1u;
        for(std::size_t level=0;level<chain.size();++level)
            check(soft[level+prefix_count].pixels==chain[level].pixels,"Smoke changed native mip bytes");
        if(factor==4u) {
            std::vector<hd::Image> direct;
            check(hd::upgrade_quality_chain(chain,true,direct,smoke,true,&original,nullptr,nullptr,2u,true),
                  "Direct 2x smoke chain rejected");
            for(std::size_t level=0;level<direct.size();++level)
                check(direct[level].pixels==soft[level+1u].pixels,"Prepared 2x smoke fallback differs");
        }
        auto unreviewed=smoke;unreviewed.smooth_smoke=false;
        std::vector<hd::Image> other;
        check(hd::upgrade_quality_chain(chain,true,other,unreviewed,true,&original,nullptr,nullptr,factor,true)&&
              other[0].pixels==classic[0].pixels,"Unreviewed atlas alpha changed");
        auto low=native_copy(original,{16,0xf00,0xf0,0xf,0xf000});
        std::vector<hd::Image> low_before,low_after;
        check(hd::upgrade_quality_chain({low},false,low_before,smoke,true,&original,nullptr,nullptr,factor,false)&&
              hd::upgrade_quality_chain({low},false,low_after,smoke,true,&original,nullptr,nullptr,factor,true)&&
              low_before[0].pixels==low_after[0].pixels,"Low-precision alpha changed");
        check(!hd::upgrade_quality_chain(chain,true,other,smoke,false,&original,nullptr,nullptr,factor,true),
              "Disabled alpha policy was bypassed");
    }
    auto master=image(32,hd::source_rgba8,0);
    for(unsigned y=0;y<32;++y) for(unsigned x=0;x<32;++x)
        hd::pixel(master,x,y,(((x+y)%16u)*17u<<24u)|0x00336699u);
    std::vector<hd::Image> enhanced;
    check(hd::upgrade_quality_chain(chain,true,enhanced,smoke,true,&original,&master,nullptr,4u,true),
          "Soft smoke master path rejected");
    check(enhanced[1].pixels==master.pixels,"Authored 2x smoke master was changed");
    for(unsigned y=0;y<32;++y) for(unsigned x=0;x<32;++x) {
        unsigned sum=0;
        for(unsigned yy=0;yy<2;++yy) for(unsigned xx=0;xx<2;++xx)
            sum+=hd::pixel(enhanced[0],x*2u+xx,y*2u+yy)>>24u;
        check(sum==4u*(hd::pixel(master,x,y)>>24u),"Smoke master parent mean changed");
    }
    std::cout<<"Smoke alpha: verified atlas, exact parent coverage sums, bounded variation, native fallback\n";
}

static void independent_effect_frame_tests() {
    namespace reconstruction=fw031::image_reconstruction;
    unsigned different=0;
    for(const auto name:{"Effects.ppm","FX_01_l.PPM"}) {
        const auto policy=hd::asset_policy("sprites/effects/",name);
        check(policy.eligible&&policy.effect&&policy.filter&&policy.independent_effect_frames,
              "Verified effect atlas lacks standalone frame policy");
        const auto grid=policy.grid;
        check(grid==hd::CellGrid{4,4}||grid==hd::CellGrid{2,2},"Unexpected effect grid");
        auto original=image(16,hd::source_rgba8,0);
        const auto cw=original.width/grid.columns,ch=original.height/grid.rows;
        for(unsigned y=0;y<original.height;++y) for(unsigned x=0;x<original.width;++x) {
            const unsigned localx=x%cw,localy=y%ch;
            const unsigned cell=x/cw+(y/ch)*grid.columns;
            const unsigned a=(localx*31u+localy*17u+37u)%256u;
            const unsigned v=(localx*41u+localy*29u+13u)%256u;
            const unsigned rgb=cell%2u?(v<<16u):v;
            hd::pixel(original,x,y,(a<<24u)|rgb);
        }
        const auto before=original.pixels;
        const std::vector<hd::Image> chain{original,image(8,hd::source_rgba8,0x33778899u),
                                         image(4,hd::source_rgba8,0x11887766u)};
        for(unsigned factor:{2u,4u}) {
            hd::Image isolated;
            check(hd::reconstruct_effect_frames(original,factor,grid,isolated),
                  "Standalone frame reconstruction rejected");
            for(unsigned row=0;row<grid.rows;++row) for(unsigned col=0;col<grid.columns;++col) {
                hd::Image frame{cw,ch,hd::source_rgba8,{}};
                frame.pixels.resize(hd::byte_size(cw,ch,frame.format));
                for(unsigned y=0;y<ch;++y) for(unsigned x=0;x<cw;++x)
                    hd::pixel(frame,x,y,hd::pixel(original,col*cw+x,row*ch+y));
                const auto expected=reference_reconstruction(frame,static_cast<int>(factor),
                    reconstruction::Alpha::preserve_parent,{});
                for(unsigned y=0;y<ch*factor;++y) for(unsigned x=0;x<cw*factor;++x)
                    check(hd::pixel(isolated,col*cw*factor+x,row*ch*factor+y)==hd::pixel(expected,x,y),
                          "Atlas tile differs from independent legacy reference reconstruction");
            }
            std::vector<hd::Image> old,enhanced;
            check(hd::upgrade_quality_chain(chain,true,old,policy,true,&original,nullptr,nullptr,factor,false,false)&&
                  hd::upgrade_quality_chain(chain,true,enhanced,policy,true,&original,nullptr,nullptr,factor,false,true),
                  "Effect chain failed");
            check(enhanced[0].pixels==isolated.pixels,"Runtime chain did not use standalone frame result");
            for(unsigned y=0;y<isolated.height;++y) for(unsigned x=0;x<isolated.width;++x) {
                const auto p=hd::pixel(isolated,x,y);
                check((p>>24u)==(hd::pixel(original,x/factor,y/factor)>>24u),
                      "Standalone frame changed native alpha");
                different+=static_cast<unsigned>(p!=hd::pixel(old[0],x,y));
            }
            const auto prefix_count=factor==4u?2u:1u;
            for(std::size_t level=0;level<chain.size();++level)
                check(enhanced[level+prefix_count].pixels==chain[level].pixels,"Standalone frames changed native mips");
            if(factor==4u) {
                std::vector<hd::Image> direct;
                check(hd::upgrade_quality_chain(chain,true,direct,policy,true,&original,nullptr,nullptr,2u,false,true),
                      "Standalone 2x chain rejected");
                for(std::size_t level=0;level<direct.size();++level)
                    check(direct[level].pixels==enhanced[level+1u].pixels,"Standalone mip fallback differs");
            }
            const auto packed=native_copy(original,{16,0xf00,0xf0,0xf,0xf000});
            std::vector<hd::Image> low;
            check(hd::upgrade_quality_chain({packed},false,low,policy,true,&original,nullptr,nullptr,factor,false,true),
                  "Packed effect reconstruction failed");
            for(unsigned y=0;y<low[0].height;++y) for(unsigned x=0;x<low[0].width;++x)
                check((hd::pixel(low[0],x,y)&0xf000u)==(hd::pixel(packed,x/factor,y/factor)&0xf000u),
                      "Packed effect alpha changed");
        }
        auto master=image(32,hd::source_rgba8,0x88443322u);
        std::vector<hd::Image> master_chain;
        check(hd::upgrade_quality_chain(chain,true,master_chain,policy,true,&original,&master,nullptr,4u,false,true),
              "Standalone master reconstruction failed");
        check(master_chain[1].pixels==master.pixels,"Exact effect master was rewritten");
        check(original.pixels==before,"Standalone effect frames changed original");
        hd::Image rejected;
        check(!hd::reconstruct_effect_frames(original,4u,{3,3},rejected)&&rejected.pixels.empty(),
              "Unverified grid accepted");
        check(!hd::reconstruct_effect_frames(original,3u,grid,rejected)&&rejected.pixels.empty(),
              "Invalid factor accepted");
    }
    check(different>0,"Standalone frame fixture did not exercise the changed edge sampling");
    for(const auto name:{"AlphaSmoke2.ppm","LIGHTING1.ppm","LIGHTING2.ppm","LIGHTING3.ppm",
                         "world_target.ppm","unknown_l.ppm"})
        check(!hd::asset_policy("sprites/effects/",name).independent_effect_frames,
              "Standalone frame policy extended to an unreviewed sprite");
    check(!hd::asset_policy("export/pows/tsource/","Effects.ppm").independent_effect_frames,
          "Model material received effect frame policy");
    std::cout<<"Standalone effect frames: "<<different<<" changed edge pixels, reference isolation and native alpha/mips preserved\n";
}

static void quality_rule_tests() {
    check(hd::quality_factor(2,true,128,64)==4u,"Quality preset did not promote the distributed 2x setting");
    check(hd::quality_factor(2,false,128,64)==2u,"Legacy texture setting was not retained");
    check(hd::quality_factor(4,true,1024,256)==2u,"Texture dimension cap was not applied");
    for(unsigned value:{0u,1u,3u,5u,999u})
        check(hd::quality_factor(value,true,64,64)==0u,"Unsupported texture scale was silently promoted");
    check(hd::quality_factor(4,true,2048,64)==0u&&hd::quality_factor(4,true,0,64)==0u,
          "Invalid native dimensions entered quality reconstruction");
    const auto world=hd::asset_policy("export/pows/tsource/","unit.ppm");
    const auto unknown=hd::asset_policy("sprites/effects/","unknown_l.ppm");
    for(const hd::Format format:{hd::Format{16,0xf800,0x7e0,0x1f,0},hd::Format{16,0x7c00,0x3e0,0x1f,0},
                                hd::Format{16,0xf00,0xf0,0xf,0xf000},hd::source_rgba8}) {
        auto original=image(4,hd::source_rgba8,0xff000000u);
        for(unsigned y=0;y<4u;++y) for(unsigned x=0;x<4u;++x) {
            const auto alpha=format.alpha?((x+y)%4u)*85u:255u;
            hd::pixel(original,x,y,(alpha<<24u)|((x*61u)<<16u)|((y*59u)<<8u)|0x2du);
        }
        auto native=native_copy(original,format);
        const auto reserved=format.red==0x7c00u?0x8000u:0u;
        for(unsigned y=0;y<4u;++y) for(unsigned x=0;x<4u;++x)
            hd::pixel(native,x,y,hd::pixel(native,x,y)|reserved);
        const std::vector<hd::Image> chain{native,image(2,format,0x1234u),image(1,format,0x5678u)};
        for(unsigned factor:{2u,4u}) {
            std::vector<hd::Image> result;
            hd::DetailSource selected=hd::DetailSource::Native;
            check(hd::upgrade_quality_chain(chain,true,result,world,true,&original,nullptr,&selected,factor),
                  "Original-source quality chain rejected");
            const auto prefix=factor==4u?2u:1u;
            check(selected==hd::DetailSource::Original&&result.size()==chain.size()+prefix&&
                  result[0].width==native.width*factor,"Quality chain dimensions/source selection incorrect");
            for(unsigned level=0;level<chain.size();++level)
                check(result[level+prefix].pixels==chain[level].pixels,"Quality chain altered original mip bytes");
            for(unsigned y=0;y<result[0].height;++y) for(unsigned x=0;x<result[0].width;++x) {
                const auto p=hd::pixel(result[0],x,y),parent=hd::pixel(native,x/factor,y/factor);
                check((p&format.alpha)==(parent&format.alpha),"Quality filtering changed native alpha-test coverage");
                check((p&reserved)==reserved,"Quality filtering changed reserved packed bits");
            }
            const auto before=result[0].pixels;
            check(!hd::upgrade_quality_chain(chain,true,result,world,true,&original,nullptr,nullptr,3u)&&
                  result[0].pixels==before,"Invalid quality factor mutated caller output");
            check(hd::upgrade_quality_chain({native},false,result,world,true,&original,nullptr,nullptr,factor)&&
                  result.size()==1u,"Nonmipped quality surface gained mipmaps");
            const auto expected_bytes=static_cast<std::uint64_t>(native.pixels.size())*(factor==4u?20u:4u);
            check(hd::extra_texture_bytes(4,4,format,true,factor)==expected_bytes,
                  "Added quality mip-chain bytes are not accounted exactly");
        }
        auto master=image(8,hd::source_rgba8,0xff000000u);
        for(unsigned y=0;y<8u;++y) for(unsigned x=0;x<8u;++x)
            hd::pixel(master,x,y,((format.alpha&&((x+y)&1u)?85u:255u)<<24u)|
                                 ((x*31u)<<16u)|((y*29u)<<8u)|0x19u);
        std::vector<hd::Image> result;
        hd::DetailSource used=hd::DetailSource::Native;
        check(hd::upgrade_quality_chain(chain,true,result,world,true,&original,&master,&used,4u)&&
              used==hd::DetailSource::Master&&result[0].width==16u,"4x authored master recovery failed");
        std::vector<hd::Image> direct_two;
        check(hd::upgrade_quality_chain(chain,true,direct_two,world,true,&original,&master,nullptr,2u),
              "Direct 2x master chain rejected");
        check(direct_two.size()+1u==result.size(),"4x chain does not contain a complete 2x chain");
        for(std::size_t level=0;level<direct_two.size();++level)
            check(direct_two[level].width==result[level+1u].width&&
                  direct_two[level].height==result[level+1u].height&&
                  direct_two[level].format==result[level+1u].format&&
                  direct_two[level].pixels==result[level+1u].pixels,
                  "Reusable mip chain differs from direct 2x master reconstruction");
        const auto packed_master=native_copy(master,format);
        for(unsigned y=0;y<8u;++y) for(unsigned x=0;x<8u;++x)
            check(hd::pixel(result[1],x,y)==(hd::pixel(packed_master,x,y)|reserved),
                  "4x chain no longer contains the exact authored master");
        for(unsigned y=0;y<16u;++y) for(unsigned x=0;x<16u;++x)
            check((hd::pixel(result[0],x,y)&format.alpha)==(hd::pixel(packed_master,x/2u,y/2u)&format.alpha),
                  "Authored master transparency changed during 4x reconstruction");
        check(hd::upgrade_quality_chain(chain,true,result,unknown,true,&original,&master,&used,4u)&&
              result[0].width==8u&&result.size()==4u,"Unknown atlas was filtered beyond its exact master");
        check(!hd::upgrade_quality_chain(chain,true,result,unknown,true,&original,nullptr,nullptr,4u),
              "Unknown atlas without a master gained guessed pixels");
    }
    auto atlas=image(8,hd::source_rgba8,0xffff0000u);
    for(unsigned y=0;y<8u;++y) for(unsigned x=4;x<8u;++x) hd::pixel(atlas,x,y,0xff0000ffu);
    hd::Image high;
    check(hd::reconstruct_cells(atlas,4u,{2,2},high),"Verified atlas quality reconstruction failed");
    for(unsigned y=0;y<32u;++y) for(unsigned x=0;x<32u;++x)
        check(hd::pixel(high,x,y)==(x<16u?0xffff0000u:0xff0000ffu),"Quality sampling crossed an animation frame");
    check(!hd::reconstruct_cells(atlas,4u,{3,2},high),"Nonintegral effect frames were silently guessed");
    std::cout<<"Texture quality rules: source reconstruction, 4x chains, alpha, exact master and bounded fallback passed\n";
}
int main() {
    source_rule_tests();
    quality_rule_tests();
    reconstruction_reuse_tests();
    smoke_alpha_tests();
    independent_effect_frame_tests();
    constexpr hd::Format rgb565{16,0xf800,0x7e0,0x1f,0};
    constexpr hd::Format rgba1555{16,0x7c00,0x3e0,0x1f,0x8000};
    constexpr hd::Format rgba4444{16,0xf00,0xf0,0xf,0xf000};
    constexpr hd::Format rgba8888{32,0xff0000,0xff00,0xff,0xff000000};
    for(const auto format:{rgb565,rgba1555,rgba4444,rgba8888}) check(hd::supported(format),"Native packed format rejected");
    check(!hd::supported({8,0xe0,0x1c,3,0}),"Paletted format accepted");
    check(!hd::supported({16,0x7c00,0x3e0,0x1f,0x7c00}),"Overlapping masks accepted");
    check(!hd::supported({32,0x55,0xaa00,0xff0000,0}),"Noncontiguous masks accepted");
    check(hd::world_texture("D:\\Game\\export\\pows\\tsource\\","Warrior128.ppm"),"Model world path rejected");
    check(hd::world_texture("./export/terrain/c1m1a/tsource/","_11.ppm"),"Terrain path rejected");
    for(const auto dir:{"FederationWar/ranks/","interface/textures/","hud/textures/","common/profileicons/male/",
                         "sprites/effects/","fmv/","export/terrain/c1m1a/","export/pows/tsource_fake/"})
        check(!hd::world_texture(dir,"a.ppm"),"Non-world asset accepted");
    check(!hd::world_texture("export/pows/tsource/","a.avi"),"Video accepted");
    for(const auto format:{rgb565,rgba1555,rgba4444,rgba8888}) {
        const auto src=image(8,format,format.alpha|hd::encode(103,format.red)|hd::encode(155,format.green)|
                             hd::encode(201,format.blue));
        hd::Image high;
        check(hd::expand_opaque(src,high),"Opaque source did not upscale");
        check(high.width==16&&high.height==16,"Unexpected HD dimensions");
        for(std::uint32_t y=0;y<16;++y) for(std::uint32_t x=0;x<16;++x)
            check(hd::pixel(high,x,y)==hd::pixel(src,x/2,y/2),"Uniform source packed bytes changed");
    }
    auto alpha=image(8,rgba8888,0xff909090u);
    hd::pixel(alpha,3,3,0x80ff0000u);
    hd::Image unused;
    check(!hd::expand_opaque(alpha,unused),"Translucent/cutout material changed");
    check(unused.pixels.empty(),"Rejected alpha source allocated an output");
    auto edge=image(8,rgba8888,0xff000000u);
    for(std::uint32_t y=0;y<8;++y) for(std::uint32_t x=4;x<8;++x) hd::pixel(edge,x,y,0xffffffffu);
    hd::Image high;
    check(hd::expand_opaque(edge,high),"Edge source failed");
    for(std::uint32_t y=0;y<16;++y) for(std::uint32_t x=0;x<16;++x) {
        const auto p=hd::pixel(high,x,y);
        check((p&0xff000000u)==0xff000000u,"Opaque alpha changed");
        check(hd::decode(p,rgba8888.red)==hd::decode(p,rgba8888.green),"Neutral edge got a color cast");
    }
    std::vector<hd::Image> native{edge,image(4,rgba8888,0xff123456u),image(2,rgba8888,0xff876543u)};
    const auto before=native;
    std::vector<hd::Image> enhanced;
    check(hd::upgrade_chain(native,true,enhanced),"Mip chain enhancement failed");
    check(enhanced.size()==4,"Native mip count not retained below HD level");
    for(std::size_t level=0;level<native.size();++level) {
        check(native[level].pixels==before[level].pixels,"Source mip altered");
        check(enhanced[level+1].pixels==before[level].pixels,"Original mip bytes regenerated");
        check(enhanced[level+1].width==before[level].width,"Native mip dimensions altered");
    }
    check(hd::upgrade_chain({edge},false,enhanced)&&enhanced.size()==1,"Mipmap-disabled source gained mipmaps");
    native[1].width=3;
    check(!hd::upgrade_chain(native,true,enhanced),"Broken mip chain accepted");
    auto invalid=image(8,rgba8888,0xffffffffu); invalid.pixels.pop_back();
    check(!hd::expand_opaque(invalid,unused),"Truncated pixel buffer accepted");
    hd::Budget budget;
    check(budget.add(10,48,100),"Initial budget reservation failed");
    check(!budget.add(10,1,100),"Duplicate surface counted twice");
    check(!budget.add(11,60,100),"Budget cap exceeded");
    check(budget.add(11,50,100)&&budget.used==98,"Budget accounting incorrect");
    budget.release(10); budget.release(10);
    check(budget.used==50&&budget.add(12,48,100),"Released upload budget not reusable");
    budget.release(11); budget.release(12);
    check(budget.used==0,"Texture purge did not reclaim budget");
#if defined(_WIN32)
    runtime_test::run_all();
#endif
    std::cout<<"Classic HD texture rules: format, alpha, paths, exact mips, fallback and budget passed\n";
    std::cout<<"Texture source checks: "<<checks<<" passed\n";
}
