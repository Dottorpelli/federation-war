#pragma once
#include "fw_dossier_text.h"
#include "fw_service_rules.h"
#include "fw_service_atlas.h"
#include "fw_service_layout.h"
#include <climits>
#include <cstdlib>
#include <type_traits>
#ifndef _MSC_VER
#define __cdecl
#endif

// Mock only host services. The generator inserts the production profile,
// including prepare, close, hover, page changes, and both locale lookups.
namespace profile_test {
struct alignas(8) Object { unsigned char bytes[112]{}; };
inline Object list, panel, self, instance, source, buttons[20], anchors[14];
inline int created=0, drawn=0, hints=0;
inline bool ready=true;
inline std::string tip;
inline void check(bool result,int line) {
    if(!result) {
        std::fprintf(stderr,"Profile regression at line %d\n",line);
        std::exit(1);
    }
}
#define PROFILE_CHECK(x) profile_test::check((x),__LINE__)
template<class T> T& field(void* ptr,int off) {
    PROFILE_CHECK(ptr!=nullptr);
    if constexpr(sizeof(T)==8) {if(off==0x2c) off=0x58;}
    return *reinterpret_cast<T*>(static_cast<unsigned char*>(ptr)+off);
}
inline std::uint32_t toggle(void* b,int on) {
    field<int>(b,0x4c)=on;
    return 0;
}
inline int show(const char* text) {
    tip=text?text:"";
    PROFILE_CHECK(tip.size()<192);
    if(text) ++hints;
    return 1;
}
inline int position(void*,float,float) {return 1;}
inline const char* original(int) {return "Original award";}
inline unsigned anchor_address[14]{};
}
namespace re {
template<class T> T global(unsigned addr) {
    for(int i=0;i<14;++i)
        if(addr==profile_test::anchor_address[i]) return &profile_test::anchors[i];
    return nullptr;
}
template<class T> auto orig(int addr) {
    using namespace profile_test;
    if constexpr(std::is_same_v<T,decltype(toggle)>) {PROFILE_CHECK(addr==0x4056e0);return toggle;}
    else if constexpr(std::is_same_v<T,decltype(show)>) {PROFILE_CHECK(addr==0x47a510);return show;}
    else if constexpr(std::is_same_v<T,decltype(original)>) {PROFILE_CHECK(addr==0x4aed50);return original;}
    else {PROFILE_CHECK(addr==0x405600);return position;}
}
inline void log(const char*,...) {}
}
namespace fw031 {
struct TestRuntime {Rules rules;};
inline TestRuntime& runtime() {static TestRuntime r;return r;}
inline bool enabled() {return runtime().rules.enabled;}
inline bool award_at(void* unit,int id) {return unit&&medal_tip::valid(id);}
namespace platoon_ui {
template<class T> T& ui_field(void* obj,int off) {return profile_test::field<T>(obj,off);}
struct Position {int x,y;};
inline void position_widget(void*,Position) {}
inline void hide_button_images(void*) {}
inline void* widget(void*,int id) {
    if(id==0x7a) return &profile_test::source;
    for(int i=0;i<profile_test::created;++i)
        if(ui_field<int>(&profile_test::buttons[i],0x10)==id) return &profile_test::buttons[i];
    return nullptr;
}
inline void* clone_button(void* controls,void*,int id) {
    if(void* b=widget(controls,id)) return b;
    PROFILE_CHECK(profile_test::created<20);
    auto* button=&profile_test::buttons[profile_test::created++];
    ui_field<int>(button,0x10)=id;
    return button;
}
}
namespace service {
inline Rack collect(void* u) {return rack_for(runtime().rules,u);}
inline std::string tooltip(int id,void* u) {return describe(runtime().rules,id,u,"Localized title");}
inline void begin_frame() {profile_test::drawn=0;}
inline bool draw(void*,int id,float,float) {
    PROFILE_CHECK(id>=0&&id<atlas::ribbons);
    ++profile_test::drawn;
    return profile_test::ready;
}
inline bool draw_arrow(void*,bool,float,float) {return profile_test::ready;}
}
}
namespace profile_test {
constexpr int kLocaleCount=4, kExtraFirst=1002;
struct LocaleEntry {int line_count;const char** lines;};
inline const char* texts[1104]{};
inline int lang=0;
inline LocaleEntry locale{1104,texts};
inline int locale_current_index() {return lang;}
inline LocaleEntry* locale_entry(int) {return &locale;}
inline std::vector<std::string> load_extra_lines() {return {"Fallback"};}
#include "fw_profile_locale.inc"
}
#include "fw_profile_controls.inc"

namespace profile_test {
inline void exercise(void* officer) {
    namespace ui=fw031::dossier_ui;
    fw031::runtime().rules.enabled=true;
    std::array<std::uint8_t,fw031::equipment::allocation_size> newcomer{};
    field<void*>(&panel,0x18)=&list;
    field<void*>(&self,0x2c)=&instance;
    field<void*>(&instance,8)=&panel;
    const auto anchor=[](int index,unsigned addr,int x,int y,int w,int h) {
        anchor_address[index]=addr;
        auto& row=anchors[index];
        field<int>(&row,0xc)=x;field<int>(&row,0x10)=y;
        field<int>(&row,0x14)=w;field<int>(&row,0x18)=h;
    };
    for(int i=0;i<7;++i) anchor(i,ui::value_rows_address+12u*i,201,200+19*i,65,9);
    for(int i=0;i<3;++i) {
        anchor(i+7,ui::medal_rows_address+12u*i,15+35*i,150,32,64);
        field<int>(&panel,0x24+4*i)=39-i;
    }
    anchor(10,ui::portrait_address,14,12,64,64);
    anchor(11,ui::portrait_address+12,14,80,64,64);
    anchor(12,ui::portrait_address+24,86,11,32,32);
    anchor(13,ui::portrait_address+36,86,45,32,32);
    const auto button=[](int id){return fw031::platoon_ui::widget(&list,id);};
    for(int pass=0;pass<100;++pass) {
        for(int i=0;i<created;++i) toggle(&buttons[i],1); // 524800 on re-entry
        ui::prepare(&panel);
        auto& state=ui::session();
        auto& rack=state.ribbons;
        PROFILE_CHECK(created==20&&state.panel==&panel);
        ui::refresh_medals(state,officer);
        PROFILE_CHECK(ui::message(&self,0x82e,button(ui::first_medal_id)));
        PROFILE_CHECK(tip.starts_with("Sky Marshal"));
        for(int page=0;page<10;++page) {
            for(int frame=0;frame<24;++frame) {
                ui::draw_ribbons(rack,&self,officer);
                PROFILE_CHECK(drawn==4&&rack.items.count==40&&rack.page.index(0)==page*4);
            }
            for(int row=0;row<4;++row) {
                void* b=button(ui::first_ribbon_id+row);
                PROFILE_CHECK(field<int>(b,0x4c)==1&&ui::message(&self,0x82e,b));
                PROFILE_CHECK(!tip.empty()&&tip==fw031::service::tooltip(rack.items.ids[4*page+row],officer));
            }
            void* next=button(ui::first_ribbon_id+5);
            PROFILE_CHECK(field<int>(next,0x4c)==(page<9?1:0));
            PROFILE_CHECK(ui::message(&self,0x82e,next)&&ui::message(&self,0x823,next));
        }
        // Selection changes in place, lost texture and delayed cursor events.
        ui::draw_ribbons(rack,&self,newcomer.data());
        PROFILE_CHECK(drawn==0&&rack.page.index(0)==-1&&tip.empty());
        ready=false;
        ui::draw_ribbons(rack,&self,officer);
        for(auto& c:rack.controls) PROFILE_CHECK(!c.active);
        ready=true;
        ui::draw_ribbons(rack,&self,officer);
        PROFILE_CHECK(rack.page.index(0)==0&&rack.controls[0].active);
        PROFILE_CHECK(!ui::message(&self,0x14,nullptr));
        PROFILE_CHECK(!ui::message(&self,0x82e,&source));
        ui::close(&panel);
        for(auto& b:buttons) {
            PROFILE_CHECK(!field<int>(&b,0x4c));
            PROFILE_CHECK(ui::message(&self,0x82e,&b)&&ui::message(&self,0x823,&b));
        }
    }
    PROFILE_CHECK(hints>=4000&&ui::message(&self,0x82e,nullptr));
    Object foreign;
    field<int>(&foreign,0x10)=ui::first_ribbon_id;
    field<int>(&source,0x10)=0x7a;
    ui::prepare(&panel);
    PROFILE_CHECK(ui::message(&self,0x82e,&foreign)&&!ui::message(&self,0x82e,&source));
    ui::close(&panel);
    field<int>(&anchors[13],0x10)=300;
    for(auto& b:buttons) toggle(&b,1);
    ui::prepare(&panel);
    PROFILE_CHECK(!ui::session().ribbons.controls[0].button);
    PROFILE_CHECK(!field<int>(button(ui::first_ribbon_id),0x4c));
    PROFILE_CHECK(ui::message(&self,0x82e,button(ui::first_ribbon_id)));
    ui::close(&panel);
    texts[1103]="Last title";
    PROFILE_CHECK(std::string_view(locale_get_string_offset(0x436,24))=="Last title");
    PROFILE_CHECK(std::string_view(locale_get_string(1002))=="Fallback");
    for(int i=ui::first_tab_id;i<ui::first_ribbon_id+6;++i)
        PROFILE_CHECK(!*locale_get_string_offset(0xd8,i));
    PROFILE_CHECK(!*locale_get_string(-1)&&!*locale_get_string(1104));
    PROFILE_CHECK(!*locale_get_string_offset(INT_MAX,INT_MAX));
    lang=4;
    PROFILE_CHECK(!*locale_get_string(1103));
    lang=0;
    locale.lines=nullptr;
    PROFILE_CHECK(!*locale_get_string(1103));
    std::puts("FW profile passed 100 reopens, 40 ribbons, 24000 paints, delayed hover and locale bounds.");
}
}
#undef PROFILE_CHECK
