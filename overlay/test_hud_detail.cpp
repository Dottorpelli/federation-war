#include "fw_hud_detail_rules.h"
#include <cstdlib>
#include <iostream>
#if defined(_WIN32)
#include "fw_hud_detail.h"
#include <memory>
#endif

int run_hud_detail_catalog_tests(int,char**);
int run_bitmap_font_precision_tests();
int run_briefing_precision_tests();
namespace hd=fw031::hud_detail;
namespace px=fw031::texture_hd;
namespace {
int checks=0;
void require(bool condition,const char* message) {
    ++checks;
    if(!condition) { std::cerr<<"HUD detail invariant failed: "<<message<<'\n'; std::exit(1); }
}
px::Image image(unsigned width,unsigned height,std::uint32_t color,px::Format format=hd::rgba8) {
    px::Image result{width,height,format,{}};
    result.pixels.resize(px::byte_size(width,height,format));
    for(unsigned y=0;y<height;++y) for(unsigned x=0;x<width;++x) px::pixel(result,x,y,color);
    return result;
}
void pixel_tests() {
    auto source=image(8,8,0x000000ffu);
    for(unsigned y=0;y<8;++y) for(unsigned x=4;x<8;++x) px::pixel(source,x,y,0xffffffffu);
    const auto original=source.pixels;
    px::Image high;
    require(hd::upscale(source,{{0,0,8,8}},2,false,high),"RGBA alpha edge enhanced");
    require(high.format==hd::rgba8&&high.width==16&&high.height==16,"ARGB8888 output size");
    bool intermediate=false;
    for(unsigned y=0;y<16;++y) for(unsigned x=0;x<16;++x) {
        const auto p=px::pixel(high,x,y),a=p>>24;
        if(a>0) require((p&0xffffffu)==0xffffffu,"Transparent blue RGB did not create a colored/dark halo");
        if(a>0&&a<255) intermediate=true;
    }
    require(intermediate,"Alpha interpolation retained more than binary coverage");
    for(unsigned y=0;y<16;++y) for(unsigned x=0;x<15;++x) {
        const auto a=px::pixel(high,x,y),b=px::pixel(high,x+1,y);
        if((a>>24)||(b>>24)) require((a&0xffffffu)==0xffffffu&&(b&0xffffffu)==0xffffffu,
            "Bilinear footprint cannot pull hidden transparent blue into the alpha edge");
    }
    require(source.pixels==original,"Native pixel bytes unchanged");
    auto packed=image(8,8,0u,{16,0x7c00,0x3e0,0x1f,0x8000});
    for(unsigned y=0;y<8;++y) for(unsigned x=4;x<8;++x) px::pixel(packed,x,y,0xffffu);
    require(hd::upscale(packed,{{0,0,8,8}},2,false,high)&&high.format==hd::rgba8,"1555 native source promoted to full alpha");
    intermediate=false;
    for(unsigned x=0;x<16;++x) { const auto a=px::pixel(high,x,8)>>24; intermediate=intermediate||(a>0&&a<255); }
    require(intermediate,"1555 source did not quantize enhanced alpha back to one bit");
    auto adjacent=image(8,8,0xffff0000u);
    for(unsigned y=0;y<8;++y) for(unsigned x=4;x<8;++x) px::pixel(adjacent,x,y,0xff0000ffu);
    require(hd::upscale(adjacent,{{0,0,4,8},{4,0,4,8}},4,false,high),"Adjacent atlas cells enhanced 4x");
    for(unsigned y=0;y<32;++y) for(unsigned x=0;x<32;++x)
        require(px::pixel(high,x,y)==(x<16?0xffff0000u:0xff0000ffu),"Adjacent cell color bleeding");
    auto overlapping=image(12,4,0xff0000ffu);
    for(unsigned y=0;y<4;++y) for(unsigned x=0;x<4;++x) px::pixel(overlapping,x,y,0xffff0000u);
    require(hd::upscale(overlapping,{{4,0,8,4},{0,0,5,4}},2,false,high),"Crossing B2D rectangles accepted");
    for(unsigned y=0;y<8;++y) require(px::pixel(high,8,y)==0xff0000ffu,"Overlapping smaller cell crossed larger cell perimeter");
    auto stem=image(8,8,0x00ffffffu);
    for(unsigned y=0;y<8;++y) px::pixel(stem,3,y,0xffffffffu);
    require(hd::upscale(stem,{{0,0,8,8}},2,true,high),"Crisp bitmap fallback enhanced");
    for(unsigned y=0;y<16;++y) {
        require(px::pixel(high,6,y)==0xffffffffu&&px::pixel(high,7,y)==0xffffffffu,"Thin glyph stem retained");
        require((px::pixel(high,5,y)>>24)==0&&(px::pixel(high,8,y)>>24)==0,"Glyph not broadened by generic blur");
    }
    require(!hd::upscale(stem,{{0,0,9,8}},2,false,high),"Out-of-bounds atlas cell rejected");
    require(!hd::upscale(stem,{{0,0,8,8}},3,false,high),"Unsupported texture density rejected");
    hd::Item low{"hud/test.ppm",{{4,4,8,8}},false,32,32};
    std::vector<hd::Cell> cells;
    require(hd::scaled_cells(low,16,16,cells)&&cells[0].x==2&&cells[0].width==4,"Low-resolution alias cells mapped exactly");
    low.cells[0].x=3;
    require(!hd::scaled_cells(low,16,16,cells),"Fractional low-resolution glyph boundary rejected");
    const std::vector<hd::Cell> atlas{{8,8,8,8}};
    auto clamp=hd::cell_uv_clamp(atlas,32,32,2,.25f,.25f,.5f,.5f,12,12);
    float u=.25f,v=.25f; clamp.apply(u,v);
    require(clamp.active&&u==.25f&&v==.25f,"150 percent HUD does not shift original UVs at 2x density");
    clamp=hd::cell_uv_clamp(atlas,32,32,2,.3f,.25f,.5f,.5f,48,48);
    u=.3f;v=.25f;clamp.apply(u,v);
    require(u==.3f&&v>.25f,"Clipped interior UV preserved while stretched cell edge guarded");
    std::vector<hd::Cell> many(32,hd::Cell{0,0,32,32});
    many.push_back({8,8,8,8});
    hd::CellClampCache cache;
    cache.prepare(many.size());
    for(int i=0;i<2;++i) {
        const auto repeated=cache.get(many,32,32,2,.25f,.25f,.5f,.5f,12,12);
        require(repeated.active&&repeated.left==.25f&&repeated.right==.5f,"Repeated quad uses tightest atlas cell");
    }
    const auto stretched=cache.get(many,32,32,2,.25f,.25f,.5f,.5f,48,48);
    require(stretched.active&&stretched.left>.25f,"Recompute inset at a new physical size");
    const auto wider=cache.get(many,32,32,2,.25f,.25f,.75f,.5f,48,48);
    require(wider.active&&wider.min_u==0.f,"Clipped extent distinguishes cells at the same origin");
    cache.get(many,32,32,2,.25f,.25f,.5f,.5f,12,12);
    many.pop_back();cache.prepare(many.size());
    require(cache.get(many,32,32,2,.25f,.25f,.5f,.5f,12,12).min_u==0.f,"Rebuilt atlas invalidates prior clamp");
    for(int percent:{125,150,200}) for(int width:{3,5,7,9}) for(int origin:{0,1,7}) {
        const int physical=(origin+width)*percent/100-origin*percent/100;
        const float first=static_cast<float>(width*2)/static_cast<float>(2*physical);
        require(first>=.5f,"Native minus-half-pixel alignment keeps HD linear footprint inside ordinary cell");
    }
}
void native_atlas_pixel_tests() {
    hd::Catalog catalog;
    require(catalog.add_native_ui(),"Native cell metadata available for source filtering");
    for(const char* path:{"sprites/cursor/select2.ppm","sprites/cursor/attackground.ppm","sprites/fonts/rom.ppm"}) {
        const auto* item=catalog.find(path);
        require(item!=nullptr,"Known native atlas descriptor");
        auto source=image(static_cast<unsigned>(item->width),static_cast<unsigned>(item->height),0u);
        const auto color=[](std::size_t n) {
            // Distinct colors and partial coverage make contamination between
            // neighboring animation/glyph cells observable without game art.
            return (static_cast<std::uint32_t>(33u+n%223u)<<24)|
                (static_cast<std::uint32_t>((n*47u)%256u)<<16)|
                (static_cast<std::uint32_t>((n*113u)%256u)<<8)|static_cast<std::uint32_t>((n*23u)%256u);
        };
        for(std::size_t i=0;i<item->cells.size();++i) {
            const auto c=item->cells[i];
            for(int y=c.y;y<c.y+c.height;++y) for(int x=c.x;x<c.x+c.width;++x)
                px::pixel(source,static_cast<unsigned>(x),static_cast<unsigned>(y),color(i));
        }
        const auto untouched=source.pixels;
        px::Image high;
        require(hd::upscale(source,item->cells,4,item->font,high),"Native cursor/ROM cell grid supports 4x treatment");
        require(source.pixels==untouched,"Original cursor/ROM pixels remain unchanged");
        for(std::size_t i=0;i<item->cells.size();++i) {
            const auto c=item->cells[i];
            for(const auto point:std::array<std::array<int,2>,5>{{
                {{c.x*4,c.y*4}},{{(c.x+c.width)*4-1,c.y*4}},
                {{c.x*4,(c.y+c.height)*4-1}},{{(c.x+c.width)*4-1,(c.y+c.height)*4-1}},
                {{(c.x+c.width/2)*4,(c.y+c.height/2)*4}}}})
                require(px::pixel(high,static_cast<unsigned>(point[0]),static_cast<unsigned>(point[1]))==color(i),
                        "Native animation/glyph cell edge retains its own RGB and alpha");
            auto clamp=hd::cell_uv_clamp(item->cells,item->width,item->height,4,
                static_cast<float>(c.x)/static_cast<float>(item->width),
                static_cast<float>(c.y)/static_cast<float>(item->height),
                static_cast<float>(c.x+c.width)/static_cast<float>(item->width),
                static_cast<float>(c.y+c.height)/static_cast<float>(item->height),
                static_cast<float>(c.width)*4.5f,static_cast<float>(c.height)*4.5f);
            require(clamp.active&&clamp.left>clamp.min_u&&clamp.right<clamp.max_u,
                    "4K native cell draw has an isolated linear sampling footprint");
        }
    }
}
void reconstruction_tests() {
    namespace reconstruction=fw031::image_reconstruction;
    auto flat=image(5,3,0x31739bc1u);
    const auto untouched=flat.pixels;
    for(int factor:{2,4}) for(auto policy:{reconstruction::Alpha::reconstruct,reconstruction::Alpha::preserve_parent}) {
        px::Image high;
        require(reconstruction::upscale(flat,factor,high,policy),"Direct source reconstruction supports both alpha policies and densities");
        bool exact=true;
        for(unsigned y=0;y<high.height;++y) for(unsigned x=0;x<high.width;++x)
            exact=exact&&px::pixel(high,x,y)==0x31739bc1u;
        require(exact,"Flat source color and fractional alpha stay exact");
    }
    require(flat.pixels==untouched,"Direct reconstruction never rewrites source pixels");
    auto edge=image(8,8,0x000000ffu);
    for(unsigned y=0;y<8;++y) for(unsigned x=4;x<8;++x) px::pixel(edge,x,y,0xffff6030u);
    px::Image high;
    require(hd::upscale(edge,{{0,0,8,8}},4,false,high,true),"Sharp HUD path reconstructs transparent edges");
    bool smooth=false,clean=true;
    for(unsigned y=0;y<32;++y) for(unsigned x=0;x<32;++x) {
        const auto p=px::pixel(high,x,y),alpha=p>>24;
        if(alpha>0) clean=clean&&(p&0xffffffu)==0xff6030u;
        if(alpha>0&&alpha<255) smooth=true;
        if(x<31) {
            const auto next=px::pixel(high,x+1,y);
            if(alpha||(next>>24)) clean=clean&&(p&0xffffffu)==0xff6030u&&(next&0xffffffu)==0xff6030u;
        }
    }
    require(smooth&&clean,"Direct premultiplied reconstruction has fractional coverage without hidden-blue or dark halos");
    auto atlas=image(12,4,0x3540a020u);
    for(unsigned y=0;y<4;++y) for(unsigned x=4;x<12;++x) px::pixel(atlas,x,y,0xc0d02080u);
    require(hd::upscale(atlas,{{0,0,4,4},{4,0,8,4},{4,0,5,4}},4,false,high,true),
            "Direct four-tap footprint supports adjacent and nested cells");
    bool isolated=true;
    for(unsigned y=0;y<16;++y) for(unsigned x=0;x<48;++x)
        isolated=isolated&&px::pixel(high,x,y)==(x<16?0x3540a020u:0xc0d02080u);
    require(isolated,"Wider cubic footprint cannot cross any recorded cell perimeter");
    auto alpha_grid=image(7,5,0u);
    for(unsigned y=0;y<5;++y) for(unsigned x=0;x<7;++x)
        px::pixel(alpha_grid,x,y,((x*31u+y*47u)%256u)<<24|((x*29u)<<16)|((y*43u)<<8)|127u);
    for(int factor:{2,4}) {
        require(reconstruction::upscale(alpha_grid,factor,high,reconstruction::Alpha::preserve_parent),
                "World reconstruction can preserve native parent alpha");
        bool exact=true;
        for(unsigned y=0;y<high.height;++y) for(unsigned x=0;x<high.width;++x)
            exact=exact&&(px::pixel(high,x,y)>>24)==(px::pixel(alpha_grid,x/static_cast<unsigned>(factor),y/static_cast<unsigned>(factor))>>24);
        require(exact,"Every world output alpha equals its native source parent exactly");
    }
    auto colors=image(8,8,0u);
    for(unsigned y=0;y<8;++y) for(unsigned x=0;x<8;++x)
        px::pixel(colors,x,y,((x+y)%2u)?0xffc0b090u:0xff304050u);
    px::Image legacy;
    require(hd::upscale(colors,{{0,0,8,8}},4,false,legacy,false)&&
            hd::upscale(colors,{{0,0,8,8}},4,false,high,true),"Legacy and direct quality paths remain separately selectable");
    require(high.pixels!=legacy.pixels,"New quality changes textured source output instead of only allocating more pixels");
    bool bounded=true;
    for(unsigned y=0;y<32;++y) for(unsigned x=0;x<32;++x) {
        const auto p=px::pixel(high,x,y);
        bounded=bounded&&(p>>24)==255u&&((p>>16)&255u)>=48u&&((p>>16)&255u)<=192u&&
            ((p>>8)&255u)>=64u&&((p>>8)&255u)<=176u&&(p&255u)>=80u&&(p&255u)<=144u;
    }
    require(bounded,"Cubic reconstruction cannot overshoot source colors or add bright/dark ringing");
    auto stem=image(8,8,0x00ffffffu);
    for(unsigned y=0;y<8;++y) px::pixel(stem,3,y,0xffffffffu);
    require(hd::upscale(stem,{{0,0,8,8}},4,true,high,true)&&hd::upscale(stem,{{0,0,8,8}},4,true,legacy,false),
            "Decorative bitmap glyphs retain the established crisp reconstruction");
    require(high.pixels==legacy.pixels,"Picture quality does not soften unchanged decorative glyph pixels");
    require((px::pixel(high,12,16)>>24)==255u&&(px::pixel(high,15,16)>>24)==255u&&
            (px::pixel(high,11,16)>>24)==0u&&(px::pixel(high,16,16)>>24)==0u,
            "Decorative one-texel stem retains its width and full coverage");
    const auto prior=high.pixels;
    require(!hd::upscale(stem,{{0,0,9,8}},4,true,high,true)&&high.pixels==prior,
            "Invalid reconstruction cells retain the previous output unchanged");
    auto wide=image(513,1,0xffffffffu);
    require(!reconstruction::upscale(wide,4,high)&&high.pixels==prior,
            "Direct reconstruction obeys the existing 2048-pixel output limit");
}
} // namespace

#if defined(_WIN32)
namespace runtime_test {
static_assert(sizeof(void*)==4,"HUD renderer test must run as Win32");
struct Surface {
    void** table=nullptr;
    unsigned refs=1;
    px::Desc desc{};
    std::vector<std::uint8_t> bytes;
    bool locked=false,fail_lock=false,lost=false;
};
struct Driver {
    void** table=nullptr;
    std::vector<std::unique_ptr<Surface>> surfaces;
    bool fail_create=false,fail_lock=false;
};
struct Device {
    void** table=nullptr;
    Surface* bound=nullptr;
    std::array<DWORD,3> sampler{1,1,1};
    int fail_get=-1,fail_set=-1;
    bool fail_texture=false;
    unsigned binds=0,sets=0,gets=0;
};
static ULONG __stdcall add_ref(void* p) { return ++static_cast<Surface*>(p)->refs; }
static ULONG __stdcall release(void* p) {
    auto& s=*static_cast<Surface*>(p);
    require(s.refs>0,"Surface reference released twice");
    --s.refs;
    require(s.refs||!s.locked,"Last surface reference released while locked");
    return s.refs;
}
static HRESULT __stdcall describe(void* p,void* out) {
    *static_cast<px::Desc*>(out)=static_cast<Surface*>(p)->desc; return 0;
}
static HRESULT __stdcall is_lost(void* p) {
    return static_cast<Surface*>(p)->lost?static_cast<HRESULT>(0x887601c2u):0;
}
static HRESULT __stdcall lock(void* p,void*,void* out,DWORD,void*) {
    auto& s=*static_cast<Surface*>(p);
    if(s.fail_lock||s.lost) return -1;
    require(!s.locked,"Surface double lock");
    auto d=s.desc; d[4]=d[3]*(d[21]/8u);
    d[9]=static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(s.bytes.data()));
    *static_cast<px::Desc*>(out)=d; s.locked=true; return 0;
}
static HRESULT __stdcall unlock(void* p,void*) {
    auto& s=*static_cast<Surface*>(p);
    require(s.locked,"Surface double unlock");s.locked=false;return 0;
}
static std::array<void*,33>& surface_table() {
    static std::array<void*,33> table{};
    table[1]=reinterpret_cast<void*>(&add_ref);table[2]=reinterpret_cast<void*>(&release);
    table[0x58/4]=reinterpret_cast<void*>(&describe);table[0x60/4]=reinterpret_cast<void*>(&is_lost);
    table[0x64/4]=reinterpret_cast<void*>(&lock);table[0x80/4]=reinterpret_cast<void*>(&unlock);
    return table;
}
static Surface* surface(Driver& driver,px::Desc desc) {
    auto item=std::make_unique<Surface>(); item->table=surface_table().data(); item->desc=desc;
    item->bytes.resize(static_cast<std::size_t>(desc[3])*desc[2]*(desc[21]/8u)); item->fail_lock=driver.fail_lock;
    auto* raw=item.get();driver.surfaces.push_back(std::move(item));return raw;
}
static HRESULT __stdcall create(void* p,void* desc,void** out,void*) {
    auto& driver=*static_cast<Driver*>(p);
    if(driver.fail_create) { *out=nullptr;return -1; }
    *out=surface(driver,*static_cast<px::Desc*>(desc));return 0;
}
static HRESULT __stdcall bind(void* p,DWORD,void* texture) {
    auto& d=*static_cast<Device*>(p);++d.binds;
    if(d.fail_texture) { d.fail_texture=false;return -1; }
    if(d.bound) release(d.bound);
    d.bound=static_cast<Surface*>(texture);if(d.bound) add_ref(d.bound);return 0;
}
static HRESULT __stdcall get_sampler(void* p,DWORD,DWORD type,DWORD* value) {
    auto& d=*static_cast<Device*>(p);++d.gets;
    if(d.fail_get==static_cast<int>(type)) { d.fail_get=-1;return -1; }
    if(type<16||type>18) return -1;
    *value=d.sampler[type-16];return 0;
}
static HRESULT __stdcall set_sampler(void* p,DWORD,DWORD type,DWORD value) {
    auto& d=*static_cast<Device*>(p);++d.sets;
    if(d.fail_set==static_cast<int>(type)) { d.fail_set=-1;return -1; }
    if(type<16||type>18) return -1;
    d.sampler[type-16]=value;return 0;
}
static void run() {
    auto& s=hd::state();s.configured=true;s.enabled=true;s.factor=2;s.requested_scale=150;s.limit=64u*1024u*1024u;
    s.catalog_ready=true;s.catalog.items.push_back({"hud/textures/demo.ppm",{{0,0,8,8}},false,8,8});
    std::array<void*,7> driver_table{};driver_table[6]=reinterpret_cast<void*>(&create);
    Driver driver;driver.table=driver_table.data();
    std::array<void*,38> device_table{};
    device_table[0x8c/4]=reinterpret_cast<void*>(&bind);device_table[0x90/4]=reinterpret_cast<void*>(&get_sampler);
    device_table[0x94/4]=reinterpret_cast<void*>(&set_sampler);
    Device device;device.table=device_table.data();
    px::Desc desc{};desc[0]=0x7c;desc[1]=0x1007;desc[2]=8;desc[3]=8;
    desc[18]=32;desc[19]=0x41;desc[21]=32;
    desc[22]=hd::rgba8.red;desc[23]=hd::rgba8.green;desc[24]=hd::rgba8.blue;desc[25]=hd::rgba8.alpha;
    desc[26]=0x1000;desc[27]=0x10;
    Surface* original=surface(driver,desc);original->bytes=image(8,8,0xffffffffu).pixels;
    alignas(4) std::array<std::uint8_t,0x3b4> owner{};
    alignas(4) std::array<std::uint8_t,12> entry{};
    alignas(4) std::array<std::uint8_t,0x38> name{};
    alignas(4) std::array<std::uint8_t,300> directory{};
    int hud=0,world=0;
    px::field<void*>(owner.data(),0x164)=&hud;
    px::field<int>(owner.data(),0x1c4)=1920;px::field<int>(owner.data(),0x1c8)=1080;
    px::field<int>(owner.data(),0x3ac)=1920;px::field<int>(owner.data(),0x3b0)=1080;
    px::field<void*>(owner.data(),0x354)=&driver;px::field<void*>(owner.data(),0x35c)=&device;
    px::field<void*>(entry.data(),8)=original;px::field<void*>(entry.data(),4)=name.data();
    px::field<void*>(name.data(),0x30)=directory.data();
    std::memcpy(name.data()+8,"demo.ppm",9);std::memcpy(directory.data()+8,"D:\\Game\\HUD\\textures\\",22);
    require(bind(&device,0,original)==0,"Native bind ready");
    const auto base_bytes=original->bytes;
    auto* record=hd::ready(owner.data(),entry.data());
    require(record&&record->enhanced&&record->enhanced!=reinterpret_cast<px::Surface>(original),"Independent HUD surface created");
    require(px::field<void*>(entry.data(),8)==original&&original->bytes==base_bytes,"Native cache entry/pixels unmodified");
    require(s.used==16u*16u*4u,"Independent HUD allocation counted");
    for(int frame=0;frame<2;++frame) {
        { hd::DrawScope draw(owner.data(),&hud,entry.data());
          require(device.bound==reinterpret_cast<Surface*>(record->enhanced),"HUD binds enhanced surface even with same cached texture ID");
          require(device.sampler==std::array<DWORD,3>{2,2,1},"HUD LINEAR sampler installed"); }
        require(device.bound==original&&device.sampler==std::array<DWORD,3>{1,1,1},"Native binding and sampler restored after each draw");
    }
    const auto prior_binds=device.binds,prior_gets=device.gets,prior_sets=device.sets;
    {
        hd::FanRun fans;
        for(unsigned i=0;i<64;++i) fans.bind(owner.data(),&hud,entry.data());
        require(device.bound==reinterpret_cast<Surface*>(record->enhanced),"Run keeps the HUD surface through consecutive fans");
        fans.finish();
    }
    require(device.bound==original&&device.sampler==std::array<DWORD,3>{1,1,1}&&
            device.binds-prior_binds==2&&device.gets-prior_gets==3&&device.sets-prior_sets==4,
            "One bind/restore per run with unchanged sampler state skipped");
    auto calls=device.binds;
    { hd::DrawScope draw(owner.data(),&world,entry.data()); }
    require(device.binds==calls&&device.bound==original,"World feature does not bind enhanced UI");
    s.requested_scale=100;
    { hd::DrawScope draw(owner.data(),&hud,entry.data());
      require(device.bound==reinterpret_cast<Surface*>(record->enhanced),"100 percent HUD still receives source detail on an HD raster"); }
    require(device.binds==calls+2&&device.bound==original,"HD detail remains scoped independently of logical HUD size");
    calls=device.binds;
    s.requested_scale=150;s.enabled=false;
    { hd::DrawScope draw(owner.data(),&hud,entry.data()); }
    require(device.binds==calls&&device.bound==original,"Detail zero retains exact native pointer");
    s.enabled=true;px::field<int>(owner.data(),0x3ac)=640;px::field<int>(owner.data(),0x3b0)=480;
    { hd::DrawScope draw(owner.data(),&hud,entry.data()); }
    require(device.binds==calls,"Actual640x480 raster retains native drawing despite a restored higher saved mode");
    px::field<int>(owner.data(),0x3ac)=1920;px::field<int>(owner.data(),0x3b0)=1080;
    device.fail_set=17;
    { hd::DrawScope draw(owner.data(),&hud,entry.data());
      require(device.bound==original&&device.sampler==std::array<DWORD,3>{1,1,1},"Partial SetTSS failure restores native state before drawing"); }
    device.fail_get=16;
    { hd::DrawScope draw(owner.data(),&hud,entry.data());require(device.bound==original,"GetTSS failure retains native surface"); }
    device.fail_texture=true;
    { hd::DrawScope draw(owner.data(),&hud,entry.data());
      require(device.bound==original&&device.sampler==std::array<DWORD,3>{1,1,1},"Failed enhanced bind restores native surface/state"); }
    auto* old=reinterpret_cast<Surface*>(record->enhanced);old->lost=true;
    auto* rebuilt=hd::ready(owner.data(),entry.data());
    require(rebuilt&&rebuilt->enhanced!=reinterpret_cast<px::Surface>(old)&&old->refs==0,"Lost optional surface recreated without native mutation");
    require(s.used==1024&&px::field<void*>(entry.data(),8)==original,"Lost-surface budget remains exact");
    hd::before_release(reinterpret_cast<px::Surface>(original));
    require(s.used==0&&original->refs==2,"Release frees HUD cache but retains native ownership");
    driver.fail_create=true;
    require(hd::ready(owner.data(),entry.data())==nullptr,"ARGB8888 rejection falls back to native");
    require(s.used==0&&px::field<void*>(entry.data(),8)==original,"CreateSurface failure cannot replace native entry");
    hd::before_release(reinterpret_cast<px::Surface>(original));driver.fail_create=false;driver.fail_lock=true;
    require(hd::ready(owner.data(),entry.data())==nullptr,"HD upload lock failure falls back to native");
    require(s.used==0,"Failed upload does not consume persistent budget");
    hd::before_release(reinterpret_cast<px::Surface>(original));
    require(bind(&device,0,nullptr)==0,"Native texture unbound");release(original);
    for(const auto& item:driver.surfaces) require(item->refs==0&&!item->locked,"No COM references/locks survive cache/device teardown");
    px::Image generated;
    std::string p7="P7\n2 1\n255\n";
    p7.append("\xff\xff\xff\x31\xff\xff\xff\xc7",8);
    require(hd::parse_generated_rgba(p7,2,1,generated),"Controlled GDI P7 parsed as full-alpha source");
    require((px::pixel(generated,0,0)>>24)==49u&&(px::pixel(generated,1,0)>>24)==199u,"GDI alpha bypasses legacy 1555/4444 quantization");
    require(!hd::parse_generated_rgba(p7,4,1,generated),"Generated font size mismatch rejected");
    p7.pop_back();require(!hd::parse_generated_rgba(p7,2,1,generated),"Truncated generated font rejected");
}
} // namespace runtime_test
#endif

int main() {
    run_hud_detail_catalog_tests(0,nullptr);
    run_bitmap_font_precision_tests();
    run_briefing_precision_tests();
    pixel_tests();
    native_atlas_pixel_tests();
    reconstruction_tests();
#if defined(_WIN32)
    runtime_test::run();
#endif
    std::cout<<"HUD detail pixel/cell/UV and available runtime invariants: "<<checks<<" passed\n";
}
