#pragma once
#include "fw_dossier.h"
#include "fw_dossier_geometry.h"
#include "fw_dossier_text.h"
#include "fw_medal_tip.h"
#include "fw_hud_text.h"
#include "fw_career_runtime.h"
#include "fw_platoon_ui.h"
#include "fw_service.h"
#include "fw_service_layout.h"
#include "fw_service_render.h"
#include <cstring>
#include <new>

namespace fw031::dossier_ui {
using platoon_ui::ui_field;
namespace geometry=dossier_geometry;
constexpr int first_tab_id=0x40a;
constexpr int first_target_id=first_tab_id+static_cast<int>(dossier::tabs.size());
constexpr int first_medal_id=first_target_id+8;
constexpr int first_ribbon_id=first_medal_id+3;
constexpr unsigned value_rows_address=0x58b5d4;
constexpr unsigned medal_rows_address=0x58b628;
constexpr unsigned portrait_address=0x58b4d8;

// The parent retains its widget list on close. Remember identities only,
// never dereference a button from an earlier session. The live list is the
// authority on re-entry. Leave other extensions' controls untouched.
struct RibbonBindings {
    std::uintptr_t list=0;
    std::array<std::uintptr_t,service::ribbon_controls> ids{};
};
inline RibbonBindings& bindings() {static RibbonBindings value;return value;}

struct MedalSlot {
    void* button=nullptr;
    int id=-1;
    std::string tip;
};
struct RibbonControl {
    void* button=nullptr;
    bool active=false;
    std::string tip;
};
struct Ribbons {
    service::RibbonLayout layout{};
    std::array<RibbonControl,service::ribbon_controls> controls{};
    service::Rack items{};
    service::RibbonPage page{};
    const void* owner=nullptr;
    std::array<std::uint8_t,equipment::allocation_size> record{};
    int hovered=-1;
    bool dirty=true;
};
struct Session {
    void* panel=nullptr;
    dossier::Selection selected{};
    geometry::Layout layout{};
    std::array<void*,11> controls{};
    std::array<MedalSlot,3> medals{};
    Ribbons ribbons{};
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
inline void clear_ribbon_tip(Ribbons& rack) {
    if(rack.hovered<0) return;
    rack.hovered=-1;
    re::orig<int __cdecl(const char*)>(0x47a510)(nullptr);
}
inline void enable_ribbon(Ribbons& rack,int index,bool active) {
    auto& control=rack.controls[index];
    if(!control.button||control.active==active) return;
    if(!active&&rack.hovered==index) clear_ribbon_tip(rack);
    control.active=active;
    re::orig<std::uint32_t __cdecl(void*,int)>(0x4056e0)(control.button,active?1:0);
}
inline void invalidate_ribbons(Ribbons& rack) {
    clear_ribbon_tip(rack);
    for(int i=0;i<service::ribbon_controls;++i) enable_ribbon(rack,i,false);
    rack.dirty=true;
}
inline void reset_ribbons(Ribbons& rack) {
    invalidate_ribbons(rack);
    rack.owner=nullptr;
    rack.page.reset(0);
}
inline void draw_ribbons(Ribbons& rack,void* view,void* soldier) {
    if(!rack.controls[0].button) return;
    service::begin_frame();
    if(!view||!soldier) {reset_ribbons(rack);return;}
    const auto items=service::collect(soldier);
    // Soldier records can change in place. Never carry a hint or page from
    // one trooper to another, even if the native selection message was absent.
    const bool changed=rack.owner!=soldier||rack.items!=items;
    if(changed||std::memcmp(rack.record.data(),soldier,rack.record.size())) {
        invalidate_ribbons(rack);
        rack.items=items;
        if(changed) {
            rack.page.reset(std::clamp(items.count,0,static_cast<int>(items.ids.size())));
            re::log("FW profile: ribbons=%d, first page\n",items.count);
        }
        std::memcpy(rack.record.data(),soldier,rack.record.size());
        rack.owner=soldier;
    }
    for(int i=0;i<service::ribbon_controls;++i) {
        auto& control=rack.controls[i];
        const auto& box=rack.layout.rects[i];
        bool drawn=false;
        if(i<service::ribbon_rows) {
            const int pos=rack.page.index(i);
            if(pos>=0&&pos<rack.items.count&&pos<static_cast<int>(rack.items.ids.size())) {
                const int id=rack.items.ids[pos];
                if(id<0||id>=service::atlas::ribbons) {enable_ribbon(rack,i,false);continue;}
                if(rack.dirty) control.tip=service::tooltip(id,soldier);
                drawn=service::draw(view,id,box.x,box.y);
            }
        } else {
            const bool next=i==service::ribbon_rows+1;
            if(rack.page.can_turn(next)) {
                if(rack.dirty) control.tip=next?"Next service ribbons":"Previous service ribbons";
                drawn=service::draw_arrow(view,next,box.x,box.y);
            }
        }
        // A missing texture must never leave an invisible button behind.
        enable_ribbon(rack,i,drawn&&!control.tip.empty()&&control.tip.size()<192);
    }
    rack.dirty=false;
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
inline void disable_controls(void* list) {
    // 524800 enables every member on entry, even on an unsupported layout.
    // Only touch controls found on this live list.
    for(int id=first_tab_id;id<first_ribbon_id+service::ribbon_controls;++id) {
        void* button=platoon_ui::widget(list,id);
        if(!button) continue;
        if(id>=first_ribbon_id&&(bindings().list!=reinterpret_cast<std::uintptr_t>(list)||
           bindings().ids[id-first_ribbon_id]!=reinterpret_cast<std::uintptr_t>(button))) continue;
        re::orig<std::uint32_t __cdecl(void*,int)>(0x4056e0)(button,0);
    }
}
inline void prepare(void* panel) {
    auto& state=session();
    clear_medal_tip(state);
    clear_ribbon_tip(state.ribbons);
    state={};
    if(!panel) return;
    void* list=ui_field<void*>(panel,0x18);
    if(!list) return;
    disable_controls(list);
    if(!enabled()) return;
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
    // Four native image anchors: portrait, campaign badge, weapon, armour.
    // Keep an unfamiliar layout or another mod's controls intact.
    auto& rack=state.ribbons;
    if(service::ribbon_layout(anchor(portrait_address,0),anchor(portrait_address,1),
                              anchor(portrait_address,2),anchor(portrait_address,3),rack.layout)) {
        auto& previous=bindings();
        bool available=true;
        int reused=0;
        for(int i=0;i<service::ribbon_controls;++i) {
            void* existing=platoon_ui::widget(list,first_ribbon_id+i);
            if(!existing) continue;
            if(previous.list!=reinterpret_cast<std::uintptr_t>(list)||
               previous.ids[i]!=reinterpret_cast<std::uintptr_t>(existing)) available=false;
            else ++reused;
        }
        if(available) {
            previous.list=reinterpret_cast<std::uintptr_t>(list);
            for(int i=0;i<service::ribbon_controls;++i) {
                // clone_button resolves the existing widget by ID first.
                void* button=target(first_ribbon_id+i,rack.layout.rects[i]);
                rack.controls[i].button=button;
                previous.ids[i]=reinterpret_cast<std::uintptr_t>(button);
            }
        }
        re::log("FW profile: open, ribbon controls=%d, reused=%d\n",
                available?service::ribbon_controls:0,reused);
    }
    state.panel=panel;

    re::orig<int __cdecl(void*,float,float)>(0x405600)(list,0.f,0.f);
}
inline void close(void* panel) {
    if(panel&&session().panel==panel) {
        if(void* list=ui_field<void*>(panel,0x18)) disable_controls(list);
        clear_medal_tip(session());
        clear_ribbon_tip(session().ribbons);
        session()={};
    }
}
inline bool message(void* self,unsigned msg,void* control) {
    if(msg!=0x14u&&msg!=0x823u&&msg!=0x82eu) return false;
    // The native hover branch looks up 0xd8 + 1 + button ID. Never pass
    // custom IDs there, even during reparenting or a late cursor event.
    if(msg!=0x14u&&!control) return true;
    const int id=msg==0x14u?-1:ui_field<int>(control,0x10);
    const bool custom=id>=first_tab_id&&id<first_ribbon_id+service::ribbon_controls;
    const bool consume=custom||(msg==0x82eu&&static_cast<unsigned>(id)>=1104u-0xd9u);
    auto& state=session();
    if(!state.panel||state.panel!=panel_for(self)) return consume;
    if(msg==0x14u) {
        // Selection changes can leave the pointer still over the old slot.
        refresh_medals(state,nullptr);
        reset_ribbons(state.ribbons);
        state.page.invalidate();
        return false;
    }
    const auto show_tip=re::orig<int __cdecl(const char*)>(0x47a510);
    auto& rack=state.ribbons;
    if(id>=first_ribbon_id&&id<first_ribbon_id+service::ribbon_controls) {
        const int index=id-first_ribbon_id;
        const auto& slot=rack.controls[index];
        if(slot.button!=control) return true;
        if(msg==0x82eu&&slot.active) {
            state.hovered_medal=-1;
            rack.hovered=index;
            show_tip(slot.tip.c_str());
        } else {
            clear_ribbon_tip(rack);
            if(msg==0x823u&&slot.active&&index>=service::ribbon_rows&&
               rack.page.turn(index==service::ribbon_rows+1)) {
                invalidate_ribbons(rack);
                re::log("FW profile: first ribbon=%d\n",rack.page.index(0));
            }
        }
        return true;
    }
    if(msg==0x82eu) rack.hovered=-1;
    else clear_ribbon_tip(rack);
    if(id>=first_medal_id&&id<first_medal_id+static_cast<int>(state.medals.size())) {
        const int index=id-first_medal_id;
        const auto& slot=state.medals[static_cast<std::size_t>(index)];
        if(slot.button!=control) return true;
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
       state.controls[static_cast<std::size_t>(id-first_tab_id)]!=control) return consume;
    if(!state.interactive) return true;
    if(id<first_target_id) {
        const auto tab=static_cast<std::size_t>(id-first_tab_id);
        if(msg==0x823u) state.selected.select_tab(static_cast<dossier::Page>(tab));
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
        reset_ribbons(state.ribbons);
        set_interactive(state,false);
        return false;
    }
    try {
        refresh_medals(state,soldier);
        draw_ribbons(state.ribbons,view,soldier);
        auto* native=reinterpret_cast<std::uint8_t*>(static_cast<std::uintptr_t>(font));
        auto* selected_font=hud_text::draw_font(view,native);
        if(selected_font) {
            const auto& table=*reinterpret_cast<const hud_text::FontTable*>(selected_font);
            const auto sample=dossier_text::solid_sample(*reinterpret_cast<const hud_text::FontTable*>(native));
            // Same planning platoon as the native campaign badge.
            void* context=ui_field<void*>(panel,4);
            const void* owner=context?ui_field<void*>(context,0x18):nullptr;
            const auto prepare_page=[&] {
                return state.page.prepare(state.selected,runtime().rules,soldier,sum,
                                          table,state.layout,sample,owner);
            };
            bool ready=prepare_page();
            if(!ready&&state.selected.page!=dossier::Page::effective) {
                state.selected.select_tab(dossier::Page::effective);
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
        reset_ribbons(state.ribbons);
        // Fall through to the original seven-row draw with no invisible controls.
    }
    state.page.invalidate();
    set_interactive(state,false);
    return false;
}
} // namespace fw031::dossier_ui
