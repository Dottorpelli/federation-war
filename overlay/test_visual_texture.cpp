#include "fw_visual_texture_rules.h"
#include <cstdlib>
#include <iostream>
#if defined(_WIN32)
#include "fw_visual_texture.h"
#include <memory>
#endif

namespace hd=fw031::texture_hd;
static void check(bool result,const char* message) {
    if(!result) { std::cerr<<message<<'\n'; std::exit(1); }
}
static hd::Image image(std::uint32_t side,hd::Format format,std::uint32_t value) {
    hd::Image result{side,side,format,{}};
    result.pixels.resize(hd::byte_size(side,side,format));
    for(std::uint32_t y=0;y<side;++y) for(std::uint32_t x=0;x<side;++x) hd::pixel(result,x,y,value);
    return result;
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
    if(driver.fail_create) { *out=nullptr; return -1; }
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
static void run_all() {
    run(false,-1,true); run(false,-1,false);
    run(true,-1,true); run(false,0,true); run(false,2,true);
}
} // namespace runtime_test
#endif
int main() {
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
}
