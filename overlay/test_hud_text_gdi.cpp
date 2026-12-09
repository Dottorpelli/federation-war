#include "fw_hud_text_gdi.h"
#include <cstdio>
#include <cstdlib>

#if defined(_WIN32)
#include "fw_hud_texture.h"
using namespace fw031::hud_text;
namespace {
int checks=0;
void require(bool condition,const char* text) {
    ++checks;if(!condition) {std::fprintf(stderr,"FAIL: %s\n",text);std::exit(1);}
}
struct FakeRenderer {
    alignas(4) std::array<std::uint8_t,0x78> display{};
    alignas(4) std::array<std::uint8_t,12> reference{};
    alignas(4) std::array<std::uint8_t,0x3b4> context{};
    alignas(4) std::array<std::uint8_t,0x801c> textures{};
    alignas(4) std::array<std::uint8_t,24> entries{};
    alignas(4) std::array<std::uint8_t,4> surface{};
    alignas(4) std::array<std::uint8_t,0x64> vtable{};
    std::uint32_t preload=0;
    int calls=0,switches=0,mode=0;
    bool lost=false;
};
FakeRenderer* fake=nullptr;
std::uint32_t __cdecl fake_preload(std::uint32_t value) {
    const auto previous=fake->preload;fake->preload=value;++fake->switches;return previous;
}
HRESULT __stdcall fake_is_lost(void*) {return fake->lost?static_cast<HRESULT>(0x887601c2u):S_OK;}
int __cdecl fake_get(void* display,const char*,std::uint32_t* texture,int create) {
    require(display==fake->display.data()&&create==1,"native GetTexture called with the current display/create flag");
    require(fake->preload==1,"real upload switch enabled independently of create-ID flag");
    ++fake->calls;*texture=fake->mode==3?0x500u:1u;
    if(fake->mode==0)
        fw031::hud_texture_field<void*>(fake->entries.data()+12,8)=fake->surface.data();
    return fake->mode==2?-1:1;
}
void texture_loader_tests() {
    static_assert(sizeof(void*)==4,"Fake adapter mirrors the pinned Win32 ABI");
    FakeRenderer renderer;fake=&renderer;
    using fw031::hud_texture_field;
    hud_texture_field<void*>(renderer.display.data(),0x74)=renderer.reference.data();
    hud_texture_field<void*>(renderer.reference.data(),8)=renderer.context.data();
    hud_texture_field<float>(renderer.display.data(),0x10)=640.f;
    hud_texture_field<float>(renderer.display.data(),0x14)=480.f;
    hud_texture_field<int>(renderer.context.data(),0x1c4)=3840;
    hud_texture_field<int>(renderer.context.data(),0x1c8)=2160;
    hud_texture_field<int>(renderer.context.data(),0x3ac)=640;
    hud_texture_field<int>(renderer.context.data(),0x3b0)=480;
    require(fw031::hud_display_raster_percent(renderer.display.data(),100)==100,"restored saved mode cannot masquerade as an HD render target");
    hud_texture_field<int>(renderer.context.data(),0x3ac)=2880;
    hud_texture_field<int>(renderer.context.data(),0x3b0)=2160;
    require(fw031::hud_display_raster_percent(renderer.display.data(),100)==450,"actual4K-fit raster drives native badge/font density");
    hud_texture_field<void*>(renderer.context.data(),0x178)=renderer.textures.data();
    hud_texture_field<std::uint32_t>(renderer.textures.data(),0x8014)=2;
    hud_texture_field<void*>(renderer.textures.data(),0x8018)=renderer.entries.data();
    hud_texture_field<void*>(renderer.surface.data(),0)=renderer.vtable.data();
    hud_texture_field<decltype(&fake_is_lost)>(renderer.vtable.data(),0x60)=fake_is_lost;
    hud_texture_field<decltype(&fake_get)>(renderer.context.data(),0x7c)=fake_get;
    hud_texture_field<decltype(&fake_preload)>(renderer.context.data(),0x88)=fake_preload;
    std::uint32_t id=0;
    require(fw031::hud_get_texture_ready(renderer.display.data(),"font.ppm",id)&&id==1,"upload and readiness both required");
    require(renderer.preload==0&&renderer.switches==2,"previous preload setting restored on success");
    renderer.preload=7;renderer.mode=1;
    hud_texture_field<void*>(renderer.entries.data()+12,8)=nullptr;
    require(!fw031::hud_get_texture_ready(renderer.display.data(),"font.ppm",id),"successful ID without a surface falls back");
    require(renderer.preload==7,"previous preload setting restored on surface failure");
    renderer.mode=2;
    require(!fw031::hud_get_texture_ready(renderer.display.data(),"font.ppm",id)&&renderer.preload==7,"failed native lookup restores preload");
    renderer.mode=3;
    require(!fw031::hud_get_texture_ready(renderer.display.data(),"font.ppm",id),"out-of-range texture ID falls back");
    renderer.mode=0;renderer.lost=true;
    require(!fw031::hud_get_texture_ready(renderer.display.data(),"font.ppm",id),"lost source surface falls back");
    renderer.lost=false;
    require(fw031::hud_get_texture_ready(renderer.display.data(),"font.ppm",id),"native surface recovery is rechecked on next draw");
    hud_texture_field<std::uint32_t>(renderer.textures.data(),0x8014)=1;
    require(!fw031::hud_texture_ready(renderer.display.data(),1),"ID must be below current native count");
    hud_texture_field<std::uint32_t>(renderer.textures.data(),0x8014)=2;
    const int calls=renderer.calls,switches=renderer.switches;
    std::string too_long(MAX_PATH,'x');
    require(!fw031::hud_get_texture_ready(renderer.display.data(),too_long.c_str(),id),"long path rejected before native loader");
    require(!fw031::hud_get_texture_ready(renderer.display.data(),"",id),"empty path remains native");
    require(!fw031::hud_get_texture_ready(nullptr,"font.ppm",id),"missing display remains native");
    require(renderer.calls==calls&&renderer.switches==switches,"invalid requests never change renderer preload state");
    hud_texture_field<decltype(&fake_preload)>(renderer.context.data(),0x88)=nullptr;
    require(!fw031::hud_get_texture_ready(renderer.display.data(),"font.ppm",id),"missing preload callback falls back");
    hud_texture_field<decltype(&fake_preload)>(renderer.context.data(),0x88)=fake_preload;
    hud_texture_field<void*>(renderer.display.data(),0x74)=nullptr;
    require(!fw031::hud_get_texture_ready(renderer.display.data(),"font.ppm",id),"missing driver reference falls back");
    fake=nullptr;
}
}
int main() {
    texture_loader_tests();
    ArialRasterizer unknown(Profile::unknown);require(!unknown.ready(),"unknown font has no GDI replacement");
    for(const auto profile:{Profile::arial_bold_9,Profile::arial_9,Profile::arial_7}) {
        ArialRasterizer raster(profile);
        require(raster.ready(),"real installed Arial TrueType selected");
        for(const unsigned code:{65u,97u,103u,105u,48u,63u,0xfcu,0xdfu}) {
            const auto mask=raster.glyph(static_cast<std::uint8_t>(code));
            require(valid(mask)&&valid(ink(mask)),"real GDI glyph has a nonempty grayscale outline");
            const auto fitted=fit_ink(mask,{1,2,6,9},6,9,150);
            require(valid(fitted)&&fitted.width==9&&fitted.height==14,"GDI outline fits native metric box");
            const auto dense=fit_ink(mask,{1,2,6,9},6,9,450);
            require(valid(dense)&&dense.width==27&&dense.height==41,"real GDI outline retains4K frontend coverage");
            require(cell(static_cast<std::uint8_t>(code),dense,1024).replaced,"real4K glyph fits compact atlas without clipping");
            require(std::any_of(mask.alpha.begin(),mask.alpha.end(),[](auto a){return a!=0;}),"GDI alpha is visible");
        }
        const auto diagonal=raster.glyph('A');
        require(std::any_of(diagonal.alpha.begin(),diagonal.alpha.end(),[](auto a){return a>0&&a<255;}),
                "real GDI output retains antialiased edge coverage");
        const auto row_span=[&](int row) {
            int left=diagonal.width,right=-1;
            for(int x=0;x<diagonal.width;++x)
                if(diagonal.alpha[static_cast<std::size_t>(row*diagonal.width+x)]!=0) {
                    left=std::min(left,x);right=std::max(right,x);
                }
            return right>=left?right-left+1:0;
        };
        const auto bounds=ink(diagonal);
        require(row_span(bounds.top)<row_span(bounds.bottom-1),"GDI bitmap rows retain the upright glyph orientation");
        require(!valid(raster.glyph(0x81)),"undefined CP1252 glyph uses original bitmap");
    }
    ArialRasterizer bold_font(Profile::arial_bold_9),regular_font(Profile::arial_9);
    const auto bold_glyph=bold_font.glyph('A'),regular_glyph=regular_font.glyph('A');
    require(bold_glyph.alpha!=regular_glyph.alpha,"bold and regular use distinct actual font outlines");
    std::printf("HUD text Windows GDI: %d checks passed.\n",checks);return 0;
}
#else
int main() {std::fputs("Windows GDI test requires Windows.\n",stderr);return 1;}
#endif
