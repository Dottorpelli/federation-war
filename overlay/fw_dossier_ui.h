#pragma once
#include "fw_dossier.h"
#include "fw_dossier_geometry.h"
#include "fw_dossier_text.h"
#include "fw_medal_tip.h"
#include "fw_hud_text.h"
#include "fw_career_runtime.h"
#include "fw_platoon_ui.h"
#include <new>

namespace fw031::dossier_ui {
using platoon_ui::ui_field;
namespace geometry=dossier_geometry;
constexpr int first_tab_id=0x40a;
constexpr int first_target_id=first_tab_id+static_cast<int>(dossier::tabs.size());
constexpr int first_medal_id=first_target_id+8;
constexpr unsigned value_rows_address=0x58b5d4;
constexpr unsigned medal_rows_address=0x58b628;

struct MedalSlot {
    void* button=nullptr;
    int id=-1;
    std::string tip;
};
struct Session {
    void* panel=nullptr;
    dossier::Selection selected{};
    geometry::Layout layout{};
    std::array<void*,11> controls{};
    std::array<MedalSlot,3> medals{};
    int hovered_medal=-1;
    std::uint32_t veteran_word=0;
    extra::Role role=extra::Role::ordinary;
    bool interactive=false;
    dossier_text::PageCache page;
};
inline Session& session() {static Session value;return value;}
inline void* panel_for(void* self) {
    void* instance=self?ui_field<void*>(self,0x2c):nullptr;
    return instance?ui_field<void*>(instance,8):nullptr;
}
inline geometry::Rect anchor(unsigned address,unsigned index) {
    void* r=re::global<void*>(address+index*0xc);
    if(!r) return {};
    return {static_cast<float>(ui_field<int>(r,0xc)),static_cast<float>(ui_field<int>(r,0x10)),
            static_cast<float>(ui_field<int>(r,0x14)),static_cast<float>(ui_field<int>(r,0x18))};
}
inline void clear_medal_tip(Session& state) {
    if(state.hovered_medal<0) return;
    state.hovered_medal=-1;
    re::orig<int __cdecl(const char*)>(0x47a510)(nullptr);
}
inline int visible_medal(void* panel,int slot) {
    // The native scroll index can skip any number of unearned medals.
    // Read exactly the three IDs drawn by 0x524e90.
    return ui_field<int>(panel,0x24+4*slot);
}
inline void refresh_medals(Session& state,void* soldier) {
    const auto earned=soldier?equipment::read_word(soldier,extra::awards_offset):0u;
    const auto role=extra::role(equipment::unit_type(soldier));
    const bool changed=earned!=state.veteran_word||role!=state.role;
    for(int i=0;i<static_cast<int>(state.medals.size());++i) {
        auto& slot=state.medals[static_cast<std::size_t>(i)];
        if(!slot.button) continue;
        int id=soldier?visible_medal(state.panel,i):-1;
        if(!medal_tip::valid(id)||!award_at(soldier,id)) id=-1;
        if(slot.id==id&&(!changed||id<medal_tip::veteran_start)) continue;
        if(state.hovered_medal==i) clear_medal_tip(state);
        const bool active=slot.id>=0;
        const char* name=id>=0&&id<medal_tip::original_count
            ?re::orig<const char* __cdecl(int)>(0x4aed50)(id):nullptr;
        slot.tip=medal_tip::make(runtime().rules,id,name,earned,role);
        slot.id=slot.tip.empty()?-1:id;
        if(active!=(slot.id>=0))
            re::orig<std::uint32_t __cdecl(void*,int)>(0x4056e0)(slot.button,slot.id>=0?1:0);
    }
    state.veteran_word=earned;
    state.role=role;
}
inline void set_interactive(Session& state,bool on) {
    if(on==state.interactive) return;
    for(void* button:state.controls)
        re::orig<std::uint32_t __cdecl(void*,int)>(0x4056e0)(button,on?1:0);
    state.interactive=on;
}
inline void prepare(void* panel) {
    auto& state=session();
    state={};
    if(!panel||!enabled()) return;
    void* list=ui_field<void*>(panel,0x18);
    if(!list) return;
    std::array<geometry::Rect,7> anchors{};
    for(unsigned i=0;i<anchors.size();++i) {
        anchors[i]=anchor(value_rows_address,i);
        // Some layouts omit the nominal text height. The plate size still
        // follows the native pitch and every row uses its own Y anchor.
        if(anchors[i].h==0.f) anchors[i].h=9.f;
    }
    if(!geometry::layout(anchors,state.layout)) return;
    void* source=platoon_ui::widget(list,0x7a);
    if(!source) return;

    // Reuse the profile's native list and hit testing. The original medal
    // arrows stay in their own cells. New controls have no tall arrow art.
    const auto target=[&](int id,geometry::Rect r) {
        void* button=platoon_ui::clone_button(list,source,id);
        platoon_ui::hide_button_images(button);
        platoon_ui::position_widget(button,{static_cast<int>(r.x),static_cast<int>(r.y)});
        ui_field<int>(button,0x28)=static_cast<int>(r.w);
        ui_field<int>(button,0x2c)=static_cast<int>(r.h);
        re::orig<std::uint32_t __cdecl(void*,int)>(0x4056e0)(button,0);
        return button;
    };
    const auto& tabs=state.layout.tabs;
    for(std::size_t i=0;i<state.controls.size();++i) {
        const auto r=i<tabs.size()?tabs[i]:state.layout.targets[i-tabs.size()];
        state.controls[i]=target(first_tab_id+static_cast<int>(i),r);
    }
    for(unsigned i=0;i<state.medals.size();++i) {
        const auto r=anchor(medal_rows_address,i);
        if(geometry::valid(r)&&r.w<=128.f&&r.h<=128.f)
            state.medals[i].button=target(first_medal_id+static_cast<int>(i),r);
    }
    state.panel=panel;

    re::orig<int __cdecl(void*,float,float)>(0x405600)(list,0.f,0.f);
}
inline void close(void* panel) {
    if(session().panel==panel) {
        clear_medal_tip(session());
        session()={};
    }
}
inline bool message(void* self,unsigned msg,void* control) {
    if(!self||(msg!=0x14u&&msg!=0x823u&&msg!=0x82eu)) return false;
    auto& state=session();
    if(!state.panel||state.panel!=panel_for(self)) return false;
    if(msg==0x14u) {
        // Selection changes can leave the pointer still over the old slot.
        refresh_medals(state,nullptr);
        state.page.invalidate();
        return false;
    }
    if(!control) return false;
    const int id=ui_field<int>(control,0x10);
    const auto show_tip=re::orig<int __cdecl(const char*)>(0x47a510);
    if(id>=first_medal_id&&id<first_medal_id+static_cast<int>(state.medals.size())) {
        const int index=id-first_medal_id;
        const auto& slot=state.medals[static_cast<std::size_t>(index)];
        if(slot.button!=control) return false;
        // Let the native cursor own its delay, fade, screen bounds and leave.
        if(msg==0x82eu&&slot.id>=0&&slot.id==visible_medal(state.panel,index)) {
            state.hovered_medal=index;
            show_tip(slot.tip.c_str());
        } else clear_medal_tip(state);
        return true;
    }
    if(msg==0x82eu) state.hovered_medal=-1;
    else clear_medal_tip(state);
    if(id<first_tab_id||id>=first_tab_id+static_cast<int>(state.controls.size())||
       state.controls[static_cast<std::size_t>(id-first_tab_id)]!=control) return false;
    if(!state.interactive) return true;
    if(id<first_target_id) {
        const auto tab=static_cast<std::size_t>(id-first_tab_id);
        if(msg==0x823u) state.selected.page=static_cast<dossier::Page>(tab);
        else show_tip(dossier::tab_tips[tab]);
    } else {
        const auto target=static_cast<unsigned>(id-first_target_id);
        const auto row=target==0?0u:target-1u;
        if(msg==0x823u) state.selected.select_row(row,target==0);
        else {
            // The profile can be redrawn while the native help is visible.
            static char tip[192]{};
            std::snprintf(tip,sizeof(tip),"%s",state.page.rows[row].tip.c_str());
            show_tip(tip);
        }
    }
    return true;
}

inline bool draw(void* view,void* panel,int font,void* soldier,const float* sum) {
    auto& state=session();
    if(!panel||state.panel!=panel) return false;
    if(!view||!font||!soldier||!sum) {
        state.page.invalidate();
        refresh_medals(state,nullptr);
        set_interactive(state,false);
        return false;
    }
    try {
        refresh_medals(state,soldier);
        auto* native=reinterpret_cast<std::uint8_t*>(static_cast<std::uintptr_t>(font));
        auto* selected_font=hud_text::draw_font(view,native);
        if(selected_font) {
            const auto& table=*reinterpret_cast<const hud_text::FontTable*>(selected_font);
            const auto sample=dossier_text::solid_sample(*reinterpret_cast<const hud_text::FontTable*>(native));
            const auto prepare_page=[&] {
                return state.page.prepare(state.selected,runtime().rules,soldier,sum,
                                          table,state.layout,sample);
            };
            bool ready=prepare_page();
            if(!ready&&state.selected.page!=dossier::Page::effective) {
                state.selected.page=dossier::Page::effective;
                ready=prepare_page();
            }
            if(ready) {
                set_interactive(state,true);
                const auto quad=re::orig<int __cdecl(void*,void*,float,float,std::uint32_t,std::uint32_t)>(0x53a900);
                for(auto& glyph:state.page.plan)
                    quad(view,&glyph.picture,glyph.x,glyph.y,0x3f800000u,glyph.color);
                return true;
            }
        }
    } catch(const std::bad_alloc&) {
        refresh_medals(state,nullptr);
        // Fall through to the original seven-row draw with no invisible controls.
    }
    state.page.invalidate();
    set_interactive(state,false);
    return false;
}
} // namespace fw031::dossier_ui
