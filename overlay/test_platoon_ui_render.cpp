#include "fw_platoon_ui.h"
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {
using namespace fw031::platoon_ui;
int checks=0,failures=0;
void check(bool good,const char* expression,int line) {
    ++checks;
    if(!good) { ++failures; std::fprintf(stderr,"line %d: %s\n",line,expression); }
}
#define CHECK(expression) check((expression),#expression,__LINE__)
bool near(float a,float b) { return std::fabs(a-b)<0.0005f; }
struct Glyph { char number; float x,y,width,height; };
std::vector<Glyph> glyphs;
float physical_scale=1.0f;
std::array<unsigned char,64> font{};
struct WidgetList { int id; void* node; };
void* __cdecl get_font() { return font.data(); }
void* __cdecl find_widget(void* list,int id) {
    const auto* l=static_cast<WidgetList*>(list);
    return l&&id==l->id?l->node:nullptr;
}
int __cdecl draw_centered(void* view,void*,const char* text,float x,float y,float,std::uint32_t) {
    const float width=text[0]=='1'?5.0f:6.0f;
    // Native 5387f0 -> 5386e0 subtracts half the glyph advance. Native
    // 538550 -> 53a900 then adds view+0x10/+0x20, view+0x14/+0x24.
    const float left=x-width*0.5f+ui_field<float>(view,0x10)+ui_field<float>(view,0x20);
    const float top=y+ui_field<float>(view,0x14)+ui_field<float>(view,0x24);
    glyphs.push_back({text[0],left*physical_scale,top*physical_scale,
        width*physical_scale,8.0f*physical_scale});
    CHECK(text[1]==0);
    return 1;
}
void native_rect_update(void* node,void* owner,Position local,float panel_x,float panel_y) {
    // Direct model of the equations in native rect_update_all_405600. The
    // separate Position preserves the 32-bit struct contract on a 64-bit host.
    ui_field<void*>(node,0x1c)=owner;
    ui_field<float>(node,0x40)=static_cast<float>(local.x)+ui_field<float>(owner,0x10)+16.0f+panel_x;
    ui_field<float>(node,0x44)=static_cast<float>(local.y)+ui_field<float>(owner,0x14)+16.0f+panel_y;
    ui_field<float>(node,0x30)=-16.0f;
    ui_field<float>(node,0x34)=-16.0f;
}
void render_case(bool preparation,float width,float height,float scale,float viewport_x,float viewport_y,
                 float owner_x,float owner_y) {
    std::array<unsigned char,128> owner{},view{},portrait{},panel{},callback{};
    ui_field<float>(owner.data(),0x10)=owner_x;
    ui_field<float>(owner.data(),0x14)=owner_y;
    ui_field<float>(view.data(),0x10)=-width*0.5f;
    ui_field<float>(view.data(),0x14)=-height*0.5f;
    ui_field<float>(view.data(),0x20)=width*0.5f+viewport_x;
    ui_field<float>(view.data(),0x24)=height*0.5f+viewport_y;
    const float panel_x=width-static_cast<float>(preparation?preparation_frame_width:mission_frame_width);
    const float panel_y=height-static_cast<float>(preparation?preparation_frame_height:mission_frame_height);
    const Position local=preparation?preparation_position(0):mission_position(0);
    native_rect_update(portrait.data(),owner.data(),local,panel_x,panel_y);
    WidgetList widgets{preparation?preparation_portrait_first_id:mission_portrait_first_id,portrait.data()};
    ui_field<void*>(panel.data(),preparation?0x18:0x40)=&widgets;
    ui_field<void*>(callback.data(),8)=panel.data();
    physical_scale=scale;
    glyphs.clear();
    // Exercise the actual production callback helpers, including widget
    // lookup and draw_group_numbers; only original engine calls are bound.
    if(preparation) draw_preparation_group(view.data(),callback.data());
    else draw_mission_group(view.data(),panel.data());
    CHECK(glyphs.size()==4);
    for(std::size_t row=0;row<glyphs.size();++row) {
        const auto& g=glyphs[row];
        const Position center=group_number_center(preparation,static_cast<int>(row));
        const Rectangle plate=group_number_backing(preparation,static_cast<int>(row));
        const float expected_x=(viewport_x+panel_x+static_cast<float>(center.x))*scale;
        const float expected_y=(viewport_y+panel_y+static_cast<float>(center.y)-4.0f)*scale;
        CHECK(g.number==static_cast<char>('1'+row));
        CHECK(near(g.x+g.width*0.5f,expected_x));
        CHECK(near(g.y,expected_y));
        CHECK(g.x>=(viewport_x+panel_x+static_cast<float>(plate.x))*scale-0.001f);
        CHECK(g.x+g.width<=(viewport_x+panel_x+static_cast<float>(plate.x+plate.width))*scale+0.001f);
        CHECK(g.y>=(viewport_y+panel_y+static_cast<float>(plate.y))*scale-0.001f);
        CHECK(g.y+g.height+scale<=(viewport_y+panel_y+static_cast<float>(plate.y+plate.height))*scale+0.001f);
    }
}
void tactical_map_data() {
    for(const auto dims:{std::array<int,2>{256,256},std::array<int,2>{512,256},
                         std::array<int,2>{128,128}}) {
        alignas(8) std::array<unsigned char,0xb60> panel{};
        void* map=panel.data()+0x44;
        ui_field<int>(map,0x14)=dims[0];
        ui_field<int>(map,0x18)=dims[1];
        ui_field<float>(map,0x20)=0.125f;
        ui_field<float>(map,0x24)=0.25f;
        ui_field<float>(map,0x28)=0.5f;
        ui_field<float>(map,0x2c)=-0.75f;
        ui_field<float>(panel.data(),0xac)=static_cast<float>(dims[0])*0.25f;
        ui_field<float>(panel.data(),0xb0)=static_cast<float>(dims[1])*0.75f;
        ui_field<float>(panel.data(),0xb8)=-1.0f; // absent extraction marker
        ui_field<float>(panel.data(),0xbc)=-1.0f;
        ui_field<int>(panel.data(),0xb28)=2;
        ui_field<int>(panel.data(),0xb2c)=1;
        ui_field<float>(panel.data(),0xc4)=0.0f;
        ui_field<float>(panel.data(),0xc8)=static_cast<float>(dims[1]);
        ui_field<float>(panel.data(),0xd0)=static_cast<float>(dims[0]);
        ui_field<float>(panel.data(),0xd4)=0.0f;
        ui_field<float>(panel.data(),0x574)=static_cast<float>(dims[0])*0.5f;
        ui_field<float>(panel.data(),0x578)=static_cast<float>(dims[1])*0.5f;
        fit_tactical_map(panel.data(),map);
        const int width=ui_field<int>(map,0x14),height=ui_field<int>(map,0x18);
        CHECK(width<=220&&height<=220);
        CHECK(near(ui_field<float>(panel.data(),0xac),static_cast<float>(width)*0.25f));
        CHECK(near(ui_field<float>(panel.data(),0xb0),static_cast<float>(height)*0.75f));
        CHECK(ui_field<float>(panel.data(),0xb8)==-1.0f&&ui_field<float>(panel.data(),0xbc)==-1.0f);
        CHECK(near(ui_field<float>(panel.data(),0xc8),static_cast<float>(height)));
        CHECK(near(ui_field<float>(panel.data(),0xd0),static_cast<float>(width)));
        CHECK(near(ui_field<float>(panel.data(),0x574),static_cast<float>(width)*0.5f));
        CHECK(near(ui_field<float>(panel.data(),0x578),static_cast<float>(height)*0.5f));
        CHECK(ui_field<int>(panel.data(),0xb28)==2&&ui_field<int>(panel.data(),0xb2c)==1);
        CHECK(ui_field<float>(map,0x20)==0.125f&&ui_field<float>(map,0x24)==0.25f);
        CHECK(ui_field<float>(map,0x28)==0.5f&&ui_field<float>(map,0x2c)==-0.75f);
        // Native panel_434_draw_51d900 centers the resized bitmap in the
        // updated metadata rectangle. Even a corner marker stays above the
        // deployment header at265, including half its native14pxsprite.
        const float map_y=12.0f+(220.0f-static_cast<float>(height))*0.5f;
        CHECK(map_y>=12&&map_y+static_cast<float>(height)<=232);
        CHECK(map_y+static_cast<float>(height)+7.0f<reserve_frame_height);
    }
}
}

namespace fw_platoon_ui_test {
std::uintptr_t resolve(std::uint32_t address) {
    switch(address) {
        case 0x402da0:return reinterpret_cast<std::uintptr_t>(&get_font);
        case 0x405530:return reinterpret_cast<std::uintptr_t>(&find_widget);
        case 0x5387f0:return reinterpret_cast<std::uintptr_t>(&draw_centered);
        default:std::fprintf(stderr,"Unexpected native call %08x\n",address);std::abort();
    }
}
}

int main() {
    ui_field<int>(font.data(),0)=8;
    for(float scale:{1.0f,1.5f,2.0f}) {
        render_case(true,640,480,scale,0,0,-320,-240);
        render_case(true,640,480,scale,99,13,-320,-240);
        render_case(true,640,480,scale,17.25f,23.5f,-137.25f,-83.5f);
        for(const auto dims:{std::array<float,2>{1280,720},std::array<float,2>{1679,1049},
                             std::array<float,2>{1920,1080}}) {
            const float width=dims[0]/scale,height=dims[1]/scale;
            render_case(false,width,height,scale,0,0,-width*0.5f,-height*0.5f);
            render_case(false,width,height,scale,17.25f,23.5f,-width*0.5f,-height*0.5f);
        }
    }
    tactical_map_data();
    std::printf("Platoon label render path: %d checks, %d failures\n",checks,failures);
    return failures?1:0;
}
