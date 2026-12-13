#include "fw_hud_detail_rules.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <string>
#if defined(_WIN32)
#include "fw_hud_detail.h"
#include <filesystem>
#include <fstream>
#include <memory>
#endif

namespace hd=fw031::hud_detail;
namespace px=fw031::texture_hd;
namespace {
int checks=0;
void check(bool value,int line) {
    ++checks;
    if(!value) {
        std::fprintf(stderr,"HUD icon density check failed at line %d\n",line);
        std::exit(1);
    }
}
#define CHECK(value) check((value),__LINE__)
std::string ppm(int width,int height,bool alpha,unsigned char coverage=255u) {
    std::string bytes=std::string(alpha?"P7":"P6")+"\n# Authored synthetic fixture\n"+
        std::to_string(width)+" "+std::to_string(height)+"\n255\n";
    for(int i=0;i<width*height;++i) {
        bytes.push_back('\x0a');bytes.push_back('\x0d');bytes.push_back('\x20');
        if(alpha) bytes.push_back(static_cast<char>(coverage));
    }
    return bytes;
}
// FNV-1a of 512x512 repeated RGBA (10,13,32,49), including a leading zero.
constexpr const char* service_path="federationwar/cache/hud-fonts/fw_service_v1_01581c2ee0022325.ppm";
constexpr const char* service_low="federationwar/cache/hud-fonts/fw_service_v1_01581c2ee0022325_l.ppm";
std::string service_ppm() {
    std::string bytes="P7\n512 512\n255\n";
    for(int i=0;i<512*512;++i) bytes.append("\x0a\x0d\x20\x31",4);
    return bytes;
}
void service_tests() {
    auto source=service_ppm();
    for(const char* name:{service_path,service_low}) {
        CHECK(hd::service_atlas_v1(name));
        CHECK(hd::service_source_matches(name,source));
    }
    for(const char* suffix:{"01581c2ee002232.ppm","01581c2ee00223255.ppm","01581c2ee002232g.ppm",
        "01581c2ee0022325_l_l.ppm","01581c2ee0022325.ppm.tmp","01581c2ee0022325_hd.ppm",
        "../01581c2ee0022325.ppm","01581c2ee0022325.png",""})
        CHECK(!hd::service_atlas_v1(std::string(hd::service_prefix)+suffix));
    CHECK(!hd::service_atlas_v1("other/cache/hud-fonts/fw_service_v1_01581c2ee0022325.ppm"));
    CHECK(!hd::service_atlas_v1("federationwar/cache/hud-fonts/fw_service_v2_01581c2ee0022325.ppm"));
    source[1]='6';CHECK(!hd::service_source_matches(service_path,source));
    source[1]='7';source.back()^=1;CHECK(!hd::service_source_matches(service_low,source));
    source.pop_back();CHECK(!hd::service_source_matches(service_path,source));
}
void codec_tests() {
    for(bool alpha:{false,true}) for(unsigned char coverage:std::array<unsigned char,4>{0,49,199,255}) {
        auto source=ppm(4,4,alpha,coverage);
        px::Image decoded;
        CHECK(hd::source_ppm(source,4,4,decoded));
        CHECK(decoded.width==4&&decoded.height==4&&decoded.format==hd::rgba8);
        for(unsigned y=0;y<4;++y) for(unsigned x=0;x<4;++x)
            CHECK(px::pixel(decoded,x,y)==((alpha?static_cast<std::uint32_t>(coverage):255u)<<24|0x000a0d20u));
        CHECK(hd::source_ppm(source,4,4,decoded,true)==alpha);
        CHECK(!hd::source_ppm(source,8,4,decoded));
        CHECK(!hd::source_ppm(source,4,8,decoded));
        source.pop_back();CHECK(!hd::source_ppm(source,4,4,decoded));
    }
    px::Image decoded;
    auto crlf=ppm(4,4,true,37);
    crlf.replace(crlf.find("\n255\n"),5,"\r\n255\r\n");
    CHECK(hd::source_ppm(crlf,4,4,decoded));
    CHECK(px::pixel(decoded,0,0)==0x250a0d20u);
    auto tokens=ppm(4,4,false);
    tokens.replace(tokens.find("4 4"),3,"4\t# width\r\n4");
    CHECK(hd::source_ppm(tokens,4,4,decoded));
    CHECK(px::pixel(decoded,0,0)==0xff0a0d20u);
    auto signed_tokens=ppm(4,4,false);
    signed_tokens.replace(signed_tokens.find("4 4"),3,"+4 +4");
    signed_tokens.replace(signed_tokens.find("255"),3,"+255");
    CHECK(hd::source_ppm(signed_tokens,4,4,decoded));
    CHECK(px::pixel(decoded,0,0)==0xff0a0d20u);
    auto invalid=ppm(4,4,true);
    invalid.replace(invalid.find("255"),3,"256");CHECK(!hd::source_ppm(invalid,4,4,decoded));
    invalid=ppm(4,4,true);invalid[1]='5';CHECK(!hd::source_ppm(invalid,4,4,decoded));
    invalid=ppm(4,4,true);invalid.push_back('\0');CHECK(!hd::source_ppm(invalid,4,4,decoded));
    CHECK(!hd::source_ppm("P7\nWIDTH4\nHEIGHT4\nENDHDR\n",4,4,decoded));
    CHECK(!hd::source_ppm("P6\n#"+std::string(4096,'a')+"\n4 4\n255\n",4,4,decoded));
    CHECK(!hd::source_ppm(ppm(4,4,true),-1,4,decoded));
    CHECK(!hd::source_ppm(ppm(4,4,true),2049,4,decoded));
    // Output remains the last successfully decoded image after a rejection.
    CHECK(decoded.width==4&&decoded.height==4&&px::pixel(decoded,0,0)==0xff0a0d20u);
    for(int grade=0;grade<15;++grade) {
        const auto number=(grade<10?"0":"")+std::to_string(grade);
        CHECK(hd::authored_rank_v6("federationwar/ranks/grade"+number+"_v6.ppm"));
        CHECK(hd::authored_rank_v6("federationwar/ranks/grade"+number+"_v6_l.ppm"));
    }
    for(const char* name:{"federationwar/ranks/grade15_v6.ppm","federationwar/ranks/grade-1_v6.ppm",
        "federationwar/ranks/grade00_v5.ppm","federationwar/ranks/grade0_v6.ppm",
        "federationwar/ranks/grade00_v6_hd.ppm","other/ranks/grade00_v6.ppm",
        "federationwar/ranks/grade00_v6.ppm.extra"}) CHECK(!hd::authored_rank_v6(name));
}
void density_tests() {
    CHECK(hd::detail_budget_mib(64,true)==128u);
    CHECK(hd::detail_budget_mib(64,false)==64u);
    CHECK(hd::detail_budget_mib(0,true)==0u);
    CHECK(hd::detail_budget_mib(32,true)==32u);
    CHECK(hd::detail_budget_mib(96,true)==96u);
    CHECK(hd::detail_budget_mib(128,false)==128u);
    CHECK(hd::detail_budget_mib(512,true)==128u);
    CHECK(hd::density_factor(2,true,32,32,1,1,48,48)==2);
    CHECK(hd::density_factor(2,true,32,32,1,1,64,64)==2);
    CHECK(hd::density_factor(2,true,32,32,1,1,144,144)==4);
    CHECK(hd::density_factor(2,true,256,256,.125f,.125f,144,144)==4);
    CHECK(hd::density_factor(2,false,32,32,1,1,144,144)==2);
    CHECK(hd::density_factor(4,false,32,32,1,1,32,32)==4);
    CHECK(hd::density_factor(2,true,64,64,1,1,144,144)==4);
    CHECK(hd::density_factor(2,true,64,64,1,1,72,72)==2);
    CHECK(hd::density_factor(4,true,1024,512,1,1,4000,2000)==2);
    CHECK(hd::density_factor(4,true,2048,512,1,1,4000,2000)==1);
    CHECK(hd::density_factor(1,true,32,32,1,1,144,144)==1);
    CHECK(hd::density_factor(2,true,32,32,0,1,144,144)==2);
    CHECK(hd::density_factor(2,true,32,32,1,1,std::numeric_limits<float>::infinity(),144)==2);
    CHECK(hd::density_factor(2,true,32,32,1,1,std::numeric_limits<float>::quiet_NaN(),144)==2);
    constexpr std::uint64_t mib=1024ull*1024ull;
    CHECK(hd::surface_bytes(512,512,4)==16*mib);
    CHECK(hd::surface_bytes(1024,512,4)==0);
    CHECK(hd::surface_bytes(1024,512,2)==8*mib);
    CHECK(hd::affordable_factor(512,512,4,16*mib)==4);
    CHECK(hd::affordable_factor(512,512,4,16*mib-1)==2);
    CHECK(hd::affordable_factor(512,512,4,4*mib)==2);
    CHECK(hd::affordable_factor(512,512,4,4*mib-1)==0);
    CHECK(hd::affordable_factor(1024,512,4,64*mib)==2);
    CHECK(hd::affordable_factor(2048,512,4,64*mib)==0);
    CHECK(hd::affordable_factor(-1,512,4,64*mib)==0);
    CHECK(hd::affordable_factor(0,512,4,64*mib)==0);
    // Adjacent sprite colors remain isolated at the density selected for4K.
    px::Image source{8,8,hd::rgba8,{}};
    source.pixels.resize(8u*8u*4u);
    for(unsigned y=0;y<8;++y) for(unsigned x=0;x<8;++x)
        px::pixel(source,x,y,x<4?0xff33bb22u:0xffdd1177u);
    px::Image high;
    CHECK(hd::upscale(source,{{0,0,4,8},{4,0,4,8}},4,false,high));
    for(unsigned y=0;y<32;++y) for(unsigned x=0;x<32;++x)
        CHECK(px::pixel(high,x,y)==(x<16?0xff33bb22u:0xffdd1177u));
}
} // namespace

#if defined(_WIN32)
namespace native_test {
static_assert(sizeof(void*)==4,"Native HUD surface fixtures require Win32 offsets");
struct Surface {
    void** table=nullptr;
    unsigned refs=1;
    px::Desc desc{};
    std::vector<std::uint8_t> bytes;
    bool locked=false,lost=false;
};
struct Driver {
    void** table=nullptr;
    std::vector<std::unique_ptr<Surface>> surfaces;
    bool fail_create=false;
    std::uint32_t max_width=2048;
};
ULONG __stdcall release(void* object) {
    auto& surface=*static_cast<Surface*>(object);
    CHECK(surface.refs>0&&!surface.locked);
    return --surface.refs;
}
HRESULT __stdcall describe(void* object,void* output) {
    *static_cast<px::Desc*>(output)=static_cast<Surface*>(object)->desc;return 0;
}
HRESULT __stdcall lost(void* object) { return static_cast<Surface*>(object)->lost?-1:0; }
HRESULT __stdcall lock(void* object,void*,void* output,DWORD,void*) {
    auto& surface=*static_cast<Surface*>(object);CHECK(!surface.locked);
    auto desc=surface.desc;desc[4]=desc[3]*(desc[21]/8u);
    desc[9]=static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(surface.bytes.data()));
    *static_cast<px::Desc*>(output)=desc;surface.locked=true;return 0;
}
HRESULT __stdcall unlock(void* object,void*) {
    auto& surface=*static_cast<Surface*>(object);CHECK(surface.locked);surface.locked=false;return 0;
}
std::array<void*,33>& surface_table() {
    static std::array<void*,33> table{};
    table[2]=reinterpret_cast<void*>(&release);table[0x58/4]=reinterpret_cast<void*>(&describe);
    table[0x60/4]=reinterpret_cast<void*>(&lost);table[0x64/4]=reinterpret_cast<void*>(&lock);
    table[0x80/4]=reinterpret_cast<void*>(&unlock);return table;
}
Surface* make(Driver& driver,const px::Desc& desc) {
    auto value=std::make_unique<Surface>();value->table=surface_table().data();value->desc=desc;
    value->bytes.resize(static_cast<std::size_t>(desc[3])*desc[2]*(desc[21]/8u));
    auto* raw=value.get();driver.surfaces.push_back(std::move(value));return raw;
}
HRESULT __stdcall create(void* object,void* desc,void** output,void*) {
    auto& driver=*static_cast<Driver*>(object);
    if(driver.fail_create||(*static_cast<px::Desc*>(desc))[3]>driver.max_width) { *output=nullptr;return -1; }
    *output=make(driver,*static_cast<px::Desc*>(desc));return 0;
}
struct Fixture {
    std::array<void*,7> driver_table{};
    Driver driver;
    alignas(4) std::array<std::uint8_t,0x3b4> owner{};
    alignas(4) std::array<std::uint8_t,12> entry{};
    alignas(4) std::array<std::uint8_t,0x38> name{};
    alignas(4) std::array<std::uint8_t,MAX_PATH+8> directory{};
    std::vector<std::uint8_t> slots=std::vector<std::uint8_t>(0x801c);
    Surface* original=nullptr;
    std::filesystem::path root;
    Fixture(int width=8,int height=8,const std::string& relative="common/profileicons/test/demo.ppm") {
        hd::state()=hd::State{};
        auto& state=hd::state();state.configured=true;state.enabled=true;state.factor=2;state.adaptive=true;
        state.catalog_ready=true;
        root=std::filesystem::temp_directory_path()/("fw_icon_density_"+std::to_string(GetCurrentProcessId()));
        std::filesystem::create_directories((root/relative).parent_path());
        state.root=root.string()+"\\";
        driver_table[6]=reinterpret_cast<void*>(&create);driver.table=driver_table.data();
        px::field<void*>(owner.data(),0x178)=slots.data();
        px::field<std::uint32_t>(slots.data(),0x8014)=1;
        px::field<void*>(slots.data(),0x8018)=entry.data();
        px::field<void*>(owner.data(),0x354)=&driver;
        px::field<int>(owner.data(),0x1c4)=3840;px::field<int>(owner.data(),0x1c8)=2160;
        px::field<int>(owner.data(),0x3ac)=2880;px::field<int>(owner.data(),0x3b0)=2160;
        const auto parent=(root/relative).parent_path().string()+"\\";
        const auto file=(root/relative).filename().string();
        CHECK(parent.size()<MAX_PATH&&file.size()<40u);
        std::memcpy(directory.data()+8,parent.c_str(),parent.size()+1u);
        std::memcpy(name.data()+8,file.c_str(),file.size()+1u);
        px::field<void*>(name.data(),0x30)=directory.data();px::field<void*>(entry.data(),4)=name.data();
        px::Desc desc{};desc[0]=0x7c;desc[1]=0x1007;desc[2]=static_cast<unsigned>(height);
        desc[3]=static_cast<unsigned>(width);desc[18]=32;desc[19]=0x41;desc[21]=16;
        desc[22]=0x7c00u;desc[23]=0x3e0u;desc[24]=0x1fu;desc[25]=0x8000u;
        desc[26]=0x1000;desc[27]=0x10;
        original=make(driver,desc);px::field<void*>(entry.data(),8)=original;
        write(relative,ppm(width,height,true,49));
    }
    void write(const std::string& relative,const std::string& bytes) {
        std::ofstream out(root/relative,std::ios::binary|std::ios::trunc);out.write(bytes.data(),static_cast<std::streamsize>(bytes.size()));
        CHECK(static_cast<bool>(out));
    }
    ~Fixture() {
        hd::before_release(reinterpret_cast<px::Surface>(original));release(original);
        CHECK(hd::state().used==0);
        for(const auto& item:driver.surfaces) CHECK(item->refs==0&&!item->locked);
        std::error_code error;std::filesystem::remove_all(root,error);
    }
};
void run() {
    {
        // Exercise the new pass through the actual native surface preparation,
        // including its switch, cached reuse and driver 4x-to-2x fallback.
        // Use a standalone native-catalog item: binoc1 is instead registered
        // by the installed B2D documents, which this synthetic fixture lacks.
        constexpr const char* path="common/textures/binoc3.ppm";
        Fixture fixture(32,32,path);
        std::string source="P7\n32 32\n255\n";
        for(unsigned y=0;y<32;++y) for(unsigned x=0;x<32;++x) {
            source.push_back(static_cast<char>((x*7u+y*3u)%256u));
            source.push_back(static_cast<char>((x*x+y*11u)%256u));
            source.push_back(static_cast<char>(x>y?185:43));
            source.push_back(static_cast<char>(64u+(x*3u+y*2u)%192u));
        }
        fixture.write(path,source);
        auto& state=hd::state();state.catalog.add_native_ui();state.briefing_precision=false;
        CHECK(state.catalog.find(path)!=nullptr);
        auto* plain=hd::ready(fixture.owner.data(),fixture.entry.data(),4);
        CHECK(plain&&plain->factor==4&&plain->local_source);
        const auto plain_pixels=reinterpret_cast<Surface*>(plain->enhanced)->bytes;
        CHECK(state.icon_precision==0u&&state.font_precision==0u);
        hd::before_release(reinterpret_cast<px::Surface>(fixture.original));
        state.briefing_precision=true;
        auto* refined=hd::ready(fixture.owner.data(),fixture.entry.data(),4);
        CHECK(refined&&refined->factor==4&&refined->local_source);
        const auto refined_pixels=reinterpret_cast<Surface*>(refined->enhanced)->bytes;
        CHECK(refined_pixels!=plain_pixels&&refined_pixels.size()==plain_pixels.size());
        for(std::size_t offset=3;offset<plain_pixels.size();offset+=4u)
            CHECK(refined_pixels[offset]==plain_pixels[offset]);
        CHECK(state.icon_precision==1u&&state.font_precision==0u);
        CHECK(state.used==128u*128u*4u);
        const auto surfaces=fixture.driver.surfaces.size();
        CHECK(hd::ready(fixture.owner.data(),fixture.entry.data(),4)==refined);
        CHECK(state.icon_precision==1u&&fixture.driver.surfaces.size()==surfaces);
        hd::before_release(reinterpret_cast<px::Surface>(fixture.original));
        fixture.driver.max_width=64u;
        auto* smaller=hd::ready(fixture.owner.data(),fixture.entry.data(),4);
        CHECK(smaller&&smaller->factor==2&&smaller->local_source);
        CHECK(state.icon_precision==2u&&state.used==64u*64u*4u);
        px::Image decoded,plain_two;
        CHECK(hd::source_ppm(source,32,32,decoded));
        CHECK(hd::upscale(decoded,{{0,0,32,32}},2,false,plain_two,true));
        CHECK(reinterpret_cast<Surface*>(smaller->enhanced)->bytes!=plain_two.pixels);
        CHECK(px::field<void*>(fixture.entry.data(),8)==fixture.original);
        CHECK(fixture.original->bytes==std::vector<std::uint8_t>(32u*32u*2u));
        hd::before_release(reinterpret_cast<px::Surface>(fixture.original));
        fixture.driver.max_width=2048u;state.reconstruct=false;
        auto* legacy=hd::ready(fixture.owner.data(),fixture.entry.data(),4);
        CHECK(legacy&&legacy->factor==4&&state.icon_precision==2u);
        px::Image legacy_expected;
        CHECK(hd::upscale(decoded,{{0,0,32,32}},4,false,legacy_expected,false));
        CHECK(reinterpret_cast<Surface*>(legacy->enhanced)->bytes==legacy_expected.pixels);
        hd::before_release(reinterpret_cast<px::Surface>(fixture.original));
        state.reconstruct=true;fixture.write(path,"missing original pixels");
        auto* cached_native=hd::ready(fixture.owner.data(),fixture.entry.data(),4);
        CHECK(cached_native&&!cached_native->local_source&&state.icon_precision==2u);
    }
    {
        Fixture fixture;
        std::string source="P6\n8 8\n255\n";
        for(unsigned y=0;y<8;++y) for(unsigned x=0;x<8;++x) {
            const auto v=static_cast<char>((x+y)%2u?192:48);
            source.push_back(v);source.push_back(v);source.push_back(v);
        }
        fixture.write("common/profileicons/test/demo.ppm",source);
        auto& state=hd::state();state.reconstruct=false;
        auto* legacy=hd::ready(fixture.owner.data(),fixture.entry.data(),4);
        CHECK(legacy&&legacy->factor==4&&legacy->local_source);
        const auto legacy_pixels=reinterpret_cast<Surface*>(legacy->enhanced)->bytes;
        px::Image decoded,expected;
        CHECK(hd::source_ppm(source,8,8,decoded)&&hd::upscale(decoded,{{0,0,8,8}},4,false,expected,false));
        CHECK(legacy_pixels==expected.pixels);
        hd::before_release(reinterpret_cast<px::Surface>(fixture.original));
        CHECK(state.used==0);
        state.reconstruct=true;
        auto* sharp=hd::ready(fixture.owner.data(),fixture.entry.data(),4);
        CHECK(sharp&&sharp->factor==4&&sharp->local_source);
        const auto& sharp_pixels=reinterpret_cast<Surface*>(sharp->enhanced)->bytes;
        CHECK(sharp_pixels!=legacy_pixels&&sharp_pixels.size()==legacy_pixels.size());
        CHECK(px::field<void*>(fixture.entry.data(),8)==fixture.original&&
              fixture.original->bytes==std::vector<std::uint8_t>(8u*8u*2u));
        CHECK(state.used==32u*32u*4u);
    }
    {
        Fixture fixture;
        auto& state=hd::state();
        auto* record=hd::ready(fixture.owner.data(),fixture.entry.data(),2);
        CHECK(record&&record->factor==2&&record->local_source);
        auto* surface=reinterpret_cast<Surface*>(record->enhanced);
        CHECK(surface->desc[3]==16u&&surface->desc[2]==16u&&surface->desc[21]==32u);
        CHECK(surface->bytes[0]==32u&&surface->bytes[1]==13u&&surface->bytes[2]==10u&&surface->bytes[3]==49u);
        CHECK(fixture.original->bytes==std::vector<std::uint8_t>(8u*8u*2u));
        state.requested_scale=100;CHECK(hd::active(fixture.owner.data()));
        px::field<int>(fixture.owner.data(),0x3ac)=640;px::field<int>(fixture.owner.data(),0x3b0)=480;
        CHECK(!hd::active(fixture.owner.data()));
        px::field<int>(fixture.owner.data(),0x3ac)=2880;px::field<int>(fixture.owner.data(),0x3b0)=2160;
        px::field<int>(fixture.owner.data(),0x1c4)=640;px::field<int>(fixture.owner.data(),0x1c8)=480;
        CHECK(hd::active(fixture.owner.data()));
        auto* original_enhanced=surface;
        struct Vertex { std::uint32_t unused=0,color=0xffffffffu;float x=0,y=0,z=0,u=0,v=0; };
        static_assert(sizeof(Vertex)==28);
        const std::array<Vertex,4> quad{{{0,0xffffffffu,0,0,0,0,0},{0,0xffffffffu,8,0,0,1,0},
            {0,0xffffffffu,8,8,0,1,1},{0,0xffffffffu,0,8,0,0,1}}};
        const auto clamp=hd::prepare_polygon(fixture.owner.data(),0,quad.data(),4,1,4.5f,4.5f);
        CHECK(clamp.active&&clamp.left>0.f&&clamp.top>0.f);
        record=hd::ready(fixture.owner.data(),fixture.entry.data(),4);
        CHECK(record&&record->factor==4&&original_enhanced->refs==0);
        CHECK(state.used==32u*32u*4u&&state.density_upgrades==1);
        const auto count=fixture.driver.surfaces.size();
        CHECK(hd::ready(fixture.owner.data(),fixture.entry.data(),4)==record&&fixture.driver.surfaces.size()==count);
        state.enabled=false;CHECK(!hd::ready(fixture.owner.data(),fixture.entry.data(),4));state.enabled=true;
    }
    {
        Fixture fixture;
        auto* record=hd::ready(fixture.owner.data(),fixture.entry.data(),2);
        CHECK(record&&record->factor==2);
        const auto old=record->enhanced;
        const auto bytes=hd::state().used;
        fixture.driver.fail_create=true;
        CHECK(hd::ready(fixture.owner.data(),fixture.entry.data(),4)==record);
        CHECK(record->factor==2&&record->enhanced==old&&hd::state().used==bytes);
        const auto count=fixture.driver.surfaces.size();fixture.driver.fail_create=false;
        CHECK(hd::ready(fixture.owner.data(),fixture.entry.data(),4)==record&&fixture.driver.surfaces.size()==count);
    }
    {
        Fixture fixture;
        hd::state().limit=16u*16u*4u;
        auto* record=hd::ready(fixture.owner.data(),fixture.entry.data(),4);
        CHECK(record&&record->factor==2&&hd::state().used==hd::state().limit);
        CHECK(hd::state().budget_fallbacks==1u);
    }
    {
        Fixture fixture;
        fixture.driver.max_width=16;
        auto* record=hd::ready(fixture.owner.data(),fixture.entry.data(),4);
        CHECK(record&&record->factor==2&&hd::state().used==16u*16u*4u);
    }
    {
        Fixture fixture;
        fixture.write("common/profileicons/test/demo.ppm","unsupported source");
        auto* record=hd::ready(fixture.owner.data(),fixture.entry.data(),2);
        CHECK(record&&!record->local_source&&record->factor==2);
    }
    {
        Fixture fixture(512,512,"federationwar/ranks/grade14_v6_l.ppm");
        auto* record=hd::ready(fixture.owner.data(),fixture.entry.data(),4);
        CHECK(record&&record->authored_rank&&record->factor==1&&record->local_source);
        CHECK(record->cells.empty()&&record->linear&&hd::state().used==512u*512u*4u);
        auto* surface=reinterpret_cast<Surface*>(record->enhanced);
        CHECK(surface->desc[3]==512u&&surface->bytes[3]==49u);
    }
    {
        Fixture fixture(8,8,"federationwar/ranks/grade00_v6.ppm");
        CHECK(!hd::ready(fixture.owner.data(),fixture.entry.data(),4)&&hd::state().used==0);
    }
    for(const char* path:{service_path,service_low}) {
        Fixture fixture(512,512,path);
        fixture.write(path,service_ppm());
        auto* record=hd::ready(fixture.owner.data(),fixture.entry.data(),4);
        CHECK(record&&record->service_atlas&&record->factor==1&&record->local_source);
        CHECK(record->cells.empty()&&record->linear&&hd::state().used==512u*512u*4u);
        auto* first=reinterpret_cast<Surface*>(record->enhanced);
        CHECK(first->bytes[0]==32u&&first->bytes[1]==13u&&first->bytes[2]==10u&&first->bytes[3]==49u);
        CHECK(hd::ready(fixture.owner.data(),fixture.entry.data(),4)==record&&fixture.driver.surfaces.size()==2u);
        first->lost=true;
        CHECK(hd::ready(fixture.owner.data(),fixture.entry.data(),4)==record&&first->refs==0u);
        CHECK(record->service_atlas&&record->factor==1&&hd::state().density_upgrades==0u);
        auto damaged=service_ppm();damaged.back()^=1;
        fixture.write(path,damaged);
        reinterpret_cast<Surface*>(record->enhanced)->lost=true;
        CHECK(!hd::ready(fixture.owner.data(),fixture.entry.data(),4)&&hd::state().used==0);
        CHECK(px::field<void*>(fixture.entry.data(),8)==fixture.original);
    }
    {
        Fixture fixture(8,8,service_path);
        fixture.write(service_path,service_ppm());
        CHECK(!hd::ready(fixture.owner.data(),fixture.entry.data(),4)&&hd::state().used==0);
    }
    {
        Fixture fixture(128,128,"sprites/cursor/select2.ppm");
        hd::state().catalog_ready=false;
        struct Vertex { std::uint32_t unused=0,color=0xffffffffu;float x=0,y=0,z=0,u=0,v=0; };
        static_assert(sizeof(Vertex)==28);
        const std::array<Vertex,4> frame{{{0,0xffffffffu,0,0,0,.5f,.25f},
            {0,0xffffffffu,32,0,0,.75f,.25f},{0,0xffffffffu,32,32,0,.75f,.5f},
            {0,0xffffffffu,0,32,0,.5f,.5f}}};
        const auto clamp=hd::prepare_polygon(fixture.owner.data(),0,frame.data(),4,1,4.5f,4.5f);
        CHECK(clamp.active&&clamp.left>.5f&&clamp.right<.75f&&clamp.top>.25f&&clamp.bottom<.5f);
        auto* record=hd::ready(fixture.owner.data(),fixture.entry.data());
        CHECK(record&&record->factor==4&&record->local_source&&record->cells.size()==16u);
        CHECK(hd::state().catalog_ready&&hd::state().catalog.find("sprites/cursor/select2.ppm"));
        auto* surface=reinterpret_cast<Surface*>(record->enhanced);
        CHECK(surface->desc[3]==512u&&surface->desc[2]==512u&&surface->bytes[3]==49u);
        CHECK(fixture.original->bytes==std::vector<std::uint8_t>(128u*128u*2u));
        CHECK(px::field<void*>(fixture.entry.data(),8)==fixture.original&&hd::state().used==1024u*1024u);
    }
    {
        Fixture fixture(32,32,"hud/textures/64truck move.ppm");
        hd::state().catalog_ready=false;
        auto* record=hd::ready(fixture.owner.data(),fixture.entry.data(),4);
        CHECK(record&&record->factor==4&&record->local_source&&record->cells.size()==1u);
        CHECK(hd::catalog_detail::cell_equal(record->cells[0],{0,0,32,32}));
        CHECK(hd::state().used==128u*128u*4u);
    }
    {
        Fixture fixture(128,128,"sprites/cursor/ingame.ppm");
        hd::state().catalog_ready=false;
        CHECK(!hd::ready(fixture.owner.data(),fixture.entry.data(),4));
        CHECK(hd::state().used==0&&px::field<void*>(fixture.entry.data(),8)==fixture.original);
    }
}
} // namespace native_test
#endif

int main() {
    codec_tests();density_tests();service_tests();
#if defined(_WIN32)
    native_test::run();
    const char* mode="Win32 native offsets and owned surface fixtures";
#else
    const char* mode="portable codec, density and cell fixtures";
#endif
    std::printf("HUD icon source/density: %d checks, 0 failures (%s).\n",checks,mode);
    return 0;
}
