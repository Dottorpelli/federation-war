// Win32 tests of extracted production UI helpers. Item rules remain real;
// engine dispatch, widget ownership and drawing are the controlled boundaries.
#include "fw_equipment_extensions_rules.h"
#include "fw_harness_upgrade.h"
#include "fw_modules.h"
#include "fw_equipment_ui_rules.h"
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {
static_assert(sizeof(void*) == 4, "Native UI tests require Win32");
namespace eq = fw031::equipment;
namespace ext = fw031::equipment_extensions;
namespace harness = fw031::harness_upgrade;
int ui_test_checks = 0;
void ui_test_check(bool good, int line) {
    ++ui_test_checks;
    if(!good) { std::fprintf(stderr,"Extension UI check failed at %d\n",line); std::exit(1); }
}
#define CHECK(value) ui_test_check((value),__LINE__)
template<class T=int> T& ui_test_at(void* value,int offset) {
    return *reinterpret_cast<T*>(static_cast<unsigned char*>(value)+offset);
}
int ui_test_pointer(const void* value) { return static_cast<int>(reinterpret_cast<std::uintptr_t>(value)); }
using Owner=std::array<unsigned char,fw031::platoon::allocation_size>;
using Soldier=std::array<unsigned char,eq::allocation_size>;
using Object=std::array<unsigned char,0x400>;
alignas(4) Owner ui_test_owner{}, ui_test_preview{};
alignas(4) Soldier ui_test_commander{}, ui_test_other{};
alignas(4) Object ui_test_self{}, ui_test_instance{}, ui_test_panel{}, ui_test_controller{}, ui_test_control{}, ui_test_stock_record{}, ui_test_button{}, ui_test_source{};
alignas(4) std::array<unsigned char,0x3948> ui_test_icons{};
alignas(4) std::array<unsigned char,214*0x9c> ui_test_catalog{};
alignas(4) std::array<std::array<int,0x9c/4>,3> ui_test_stock{};
int ui_test_stock_calls=0, ui_test_stock_skip=-1, ui_test_refreshed=0, ui_test_parent_refreshed=0, ui_test_tips=0, ui_test_native_tips=0;
int ui_test_cloned=0, ui_test_drawn=0, ui_test_button_enabled=-1;
bool ui_test_selected=true;
const char* ui_test_last_tip=nullptr;
void* __cdecl ui_test_active_controller() { return ui_test_controller.data(); }
int __cdecl ui_test_dispatch(int target,int message,int,int) {
    CHECK(target==900);
    if(message==0x17) return ui_test_selected?ui_test_pointer(ui_test_commander.data()):0;
    CHECK(message==0x14); ++ui_test_parent_refreshed; return 0;
}
int __cdecl ui_test_refresh(void* value) { CHECK(value==ui_test_panel.data()); ++ui_test_refreshed; return 0; }
const char* __cdecl ui_test_native_tip(int base,int type) {
    CHECK(base==0 && type>=0 && type<214); ++ui_test_native_tips; return "native";
}
int __cdecl ui_test_show_tip(const char* value) { ui_test_last_tip=value; ++ui_test_tips; return 0; }
std::uint32_t __cdecl ui_test_enable_button(void* value,int enabled) {
    CHECK(value==ui_test_button.data()); ui_test_button_enabled=enabled; return 0;
}
int __cdecl ui_test_draw(void*,void*,const char*,float,float y,float,std::uint32_t) {
    CHECK(y==238.f); ++ui_test_drawn; return 0;
}
int __cdecl fw_native_collect_entries_523cc0(std::uint8_t*,std::uint8_t*,std::uint8_t*,
                                            int* out,int count,int skip) {
    ++ui_test_stock_calls; ui_test_stock_skip=skip;
    for(int i=0;i<count;++i) {
        out[2*i]=skip+i<3?ui_test_pointer(ui_test_stock[static_cast<std::size_t>(skip+i)].data()):0;
        out[2*i+1]=skip+i<3?0:-1;
    }
    return 3-skip>count;
}
}
namespace re {
template<class T> T* orig(std::uintptr_t address) {
    switch(address) {
        case 0x4efff0: return reinterpret_cast<T*>(&ui_test_active_controller);
        case 0x5381c0: return reinterpret_cast<T*>(&ui_test_dispatch);
        case 0x523f00: return reinterpret_cast<T*>(&ui_test_refresh);
        case 0x401740: return reinterpret_cast<T*>(&ui_test_native_tip);
        case 0x47a510: return reinterpret_cast<T*>(&ui_test_show_tip);
        case 0x4056e0: return reinterpret_cast<T*>(&ui_test_enable_button);
        case 0x5386a0: case 0x538730: return reinterpret_cast<T*>(&ui_test_draw);
        default: CHECK(false); return nullptr;
    }
}
}
namespace fw031::platoon_ui {
template<class T> T& ui_field(void* value,int offset) { return ui_test_at<T>(value,offset); }
struct Position { int x,y; };
void* widget(void* list,int id) {
    CHECK(list==ui_test_stock_record.data());
    CHECK(id==0x2e || id==0x402);
    return id==0x2e?ui_test_source.data():ui_test_button.data();
}
void* clone_button(void* list,void* original,int id) {
    CHECK(list==ui_test_stock_record.data() && original==ui_test_source.data() && id==0x402);
    ++ui_test_cloned; return ui_test_button.data();
}
void position_widget(void* value,Position position) {
    ui_test_at(value,0x20)=position.x; ui_test_at(value,0x24)=position.y;
}
}
#include "fw_equipment_extensions_ui_extract.h"

int main() {
    namespace ui=fw031::equipment_extensions_ui;
    eq::clear_loadout(ui_test_commander.data()); eq::clear_loadout(ui_test_other.data());
    ui_test_commander[0]='C'; ui_test_other[0]='O';
    eq::write_word(ui_test_commander.data(),0x54,4); eq::write_word(ui_test_other.data(),0x54,4);
    ui_test_at(ui_test_owner.data(),fw031::platoon::active_offset)=ui_test_pointer(ui_test_commander.data());
    ui_test_at(ui_test_owner.data(),fw031::platoon::active_offset+4)=ui_test_pointer(ui_test_other.data());
    ui_test_at<void*>(ui_test_controller.data(),0x18)=ui_test_owner.data(); ui_test_at<void*>(ui_test_controller.data(),0x94)=ui_test_owner.data();
    ui_test_at<void*>(ui_test_self.data(),0x2c)=ui_test_instance.data(); ui_test_at(ui_test_self.data(),0x14)=900;
    ui_test_at<void*>(ui_test_instance.data(),8)=ui_test_panel.data(); ui_test_at<void*>(ui_test_panel.data(),0)=ui_test_controller.data();
    ui_test_at<void*>(ui_test_panel.data(),4)=ui_test_controller.data(); ui_test_at<void*>(ui_test_panel.data(),0x304)=ui_test_preview.data();
    ui_test_at<void*>(ui_test_panel.data(),0x24)=ui_test_stock_record.data(); ui_test_at(ui_test_panel.data(),0x300)=1;
    for(int i=0;i<3;++i) ui_test_stock[static_cast<std::size_t>(i)][0]=200+i;
    int rows[6]{};
    CHECK(collect_entries_523cc0(nullptr,ui_test_owner.data(),ui_test_commander.data(),rows,3,0)==1);
    CHECK(*reinterpret_cast<int*>(static_cast<std::uintptr_t>(rows[0]))==214);
    CHECK(rows[1]==0 && rows[2]==ui_test_pointer(ui_test_stock[0].data()) && rows[4]==ui_test_pointer(ui_test_stock[1].data()));
    CHECK(ui_test_stock_skip==0);
    CHECK(collect_entries_523cc0(nullptr,ui_test_owner.data(),ui_test_commander.data(),rows,3,1)==0);
    CHECK(rows[0]==ui_test_pointer(ui_test_stock[0].data()) && ui_test_stock_skip==0);
    CHECK(collect_entries_523cc0(nullptr,ui_test_owner.data(),ui_test_commander.data(),rows,1,0)==1);
    CHECK(rows[0]==ui_test_pointer(ui::comm_record()));
    const int before=ui_test_stock_calls;
    CHECK(collect_entries_523cc0(nullptr,ui_test_owner.data(),ui_test_commander.data(),rows,0,0)==0);
    CHECK(ui_test_stock_calls==before);
    collect_entries_523cc0(nullptr,ui_test_owner.data(),ui_test_other.data(),rows,3,0);
    CHECK(rows[0]==ui_test_pointer(ui_test_stock[0].data()));

    CHECK(ext::set_comm(ui_test_owner.data(),ui_test_commander.data(),2));
    CHECK(ui::read_device(ui_test_commander.data(),2)==214 && eq::read_device(ui_test_commander.data(),2)==-1);
    CHECK(ui::record_for_loadout(ui_test_catalog.data(),ui_test_commander.data(),4)==ui::comm_record());
    CHECK(ui::comm_count(ui_test_owner.data())==1);
    collect_entries_523cc0(nullptr,ui_test_owner.data(),ui_test_commander.data(),rows,3,0);
    CHECK(rows[1]==-1);
    CHECK(ui::extension_icon(ui_test_icons.data(),214)==ui_test_icons.data()+0x3810);
    CHECK(ui::extension_icon(ui_test_icons.data(),213)==nullptr);
    CHECK(ui::extension_icon(ui_test_icons.data(),214)!=ui_test_icons.data()+214*0x34);
    CHECK(ui::extension_icon(ui_test_icons.data(),203)==nullptr);
    harness::write(ui_test_owner.data(),harness::flag_offset,1);
    CHECK(ui::extension_icon(ui_test_icons.data(),203)==ui_test_icons.data()+0x3844);
    { const ui::Scope scope(ui_test_preview.data()); CHECK(ui::extension_icon(ui_test_icons.data(),203)==nullptr); }
    CHECK(ui::extension_icon(ui_test_icons.data(),203)==ui_test_icons.data()+0x3844);

    ui_test_at(ui_test_control.data(),0x10)=0x92;
    CHECK(ui::editor_message(ui_test_self.data(),0x82e,ui_test_control.data()));
    CHECK(ui_test_last_tip==ui::comm_tip && ui_test_tips==1 && ui_test_native_tips==0);
    CHECK(ui::editor_message(ui_test_self.data(),0x823,ui_test_control.data()));
    CHECK(ext::comm_slot(ui_test_commander.data())==-1 && ui_test_refreshed==1 && ui_test_parent_refreshed==1);
    CHECK(!ui::editor_message(ui_test_self.data(),0x823,ui_test_control.data()));
    CHECK(!ui::editor_message(ui_test_self.data(),8,reinterpret_cast<void*>(1)));
    ui_test_at(ui_test_control.data(),0x10)=0x8b; ui_test_at<void*>(ui_test_control.data(),0x64)=ui_test_stock_record.data();
    ui_test_at(ui_test_stock_record.data(),0x9c)=214;
    CHECK(ui::editor_message(ui_test_self.data(),0x82e,ui_test_control.data()));
    CHECK(ui_test_native_tips==0);
    CHECK(ui::item_tip(ui_test_owner.data(),203)==ui::harness_tip);
    harness::write(ui_test_owner.data(),harness::flag_offset,0);
    CHECK(std::strcmp(ui::item_tip(ui_test_owner.data(),203),"native")==0 && ui_test_native_tips==1);

    ui::prepare_upgrade(ui_test_panel.data());
    CHECK(ui_test_cloned==1 && ui_test_at(ui_test_button.data(),0x20)==46 && ui_test_at(ui_test_button.data(),0x24)==238);
    CHECK(!ui::upgrade_message(ui_test_self.data(),1,reinterpret_cast<void*>(1)));
    CHECK(!ui::upgrade_message(ui_test_self.data(),8,reinterpret_cast<void*>(1)));
    ui_test_at(ui_test_control.data(),0x10)=0x402;
    harness::write(ui_test_preview.data(),harness::points_offset,100);
    CHECK(ui::upgrade_message(ui_test_self.data(),0x82e,ui_test_control.data()));
    CHECK(ui_test_last_tip==ui::harness_tip && !harness::owns(ui_test_preview.data()));
    CHECK(ui::upgrade_message(ui_test_self.data(),0x823,ui_test_control.data()));
    CHECK(harness::owns(ui_test_preview.data()) && harness::read<int>(ui_test_preview.data(),0x158)==30);
    CHECK(!harness::owns(ui_test_owner.data()));
    CHECK(ui::upgrade_message(ui_test_self.data(),0x823,ui_test_control.data()));
    CHECK(!harness::owns(ui_test_preview.data()) && harness::read<int>(ui_test_preview.data(),0x158)==100);
    ui_test_at(ui_test_panel.data(),0x300)=0;
    CHECK(ui::upgrade_message(ui_test_self.data(),0x823,ui_test_control.data()) && !harness::owns(ui_test_preview.data()));
    ui::draw_upgrade(ui_test_control.data(),ui_test_panel.data(),ui_test_self.data(),0.f);
    CHECK(ui_test_button_enabled==0 && ui_test_drawn==2);
    ui_test_at(ui_test_panel.data(),0x300)=1;
    ui::draw_upgrade(ui_test_control.data(),ui_test_panel.data(),ui_test_self.data(),0.f);
    CHECK(ui_test_button_enabled==1 && ui_test_drawn==4);
    namespace ar=fw031::arsenal;
    harness::write(ui_test_owner.data(),harness::flag_offset,1);
    harness::write(ui_test_preview.data(),harness::flag_offset,1);
    harness::write(ui_test_preview.data(),harness::points_offset,200);
    CHECK(ui::upgrade_message(ui_test_self.data(),0x82e,ui_test_control.data()));
    CHECK(ui_test_last_tip==ar::harness_tip);
    CHECK(ui::upgrade_message(ui_test_self.data(),0x823,ui_test_control.data()));
    CHECK(ar::owns(ui_test_preview.data(),ar::Upgrade::harness)&&harness::read<int>(ui_test_preview.data(),0x158)==90);
    CHECK(ui::item_tip(ui_test_preview.data(),203)==ar::harness_tip);
    CHECK(ui::upgrade_message(ui_test_self.data(),0x823,ui_test_control.data()));
    CHECK(!ar::owns(ui_test_preview.data(),ar::Upgrade::harness)&&harness::read<int>(ui_test_preview.data(),0x158)==200);
    ui_test_at(ui_test_control.data(),0x10)=ar::targeting_button_id;
    CHECK(!ui::upgrade_message(ui_test_self.data(),0x823,ui_test_control.data()));
    const int target_flag=fw031::platoon::upgrade_offset+204*4;
    harness::write(ui_test_owner.data(),target_flag,1);
    harness::write(ui_test_preview.data(),target_flag,1);
    CHECK(ui::upgrade_message(ui_test_self.data(),0x82e,ui_test_control.data())&&ui_test_last_tip==ar::targeting_tip);
    CHECK(ui::upgrade_message(ui_test_self.data(),0x823,ui_test_control.data()));
    CHECK(ar::owns(ui_test_preview.data(),ar::Upgrade::targeting)&&harness::read<int>(ui_test_preview.data(),0x158)==110);
    CHECK(ui::item_tip(ui_test_preview.data(),205)==ar::targeting_tip);
    CHECK(ui::upgrade_message(ui_test_self.data(),0x823,ui_test_control.data()));
    CHECK(!ar::owns(ui_test_preview.data(),ar::Upgrade::targeting)&&harness::read<int>(ui_test_preview.data(),0x158)==200);
    namespace mod=fw031::modules;
    eq::write_word(ui_test_commander.data(),0x84,22);
    eq::write_word(ui_test_other.data(),0x84,23);
    eq::write_word(ui_test_commander.data(),0x48,122);
    eq::write_word(ui_test_other.data(),0x48,123);
    for(auto* s:{ui_test_commander.data(),ui_test_other.data()}) {
        eq::write_word(s,0x4c,0xffffffffu);eq::write_word(s,0x50,0xffffffffu);
    }
    const int armour_flag=fw031::platoon::upgrade_offset+208*4;
    const int mobility_flag=fw031::platoon::upgrade_offset+206*4;
    for(const int flag:{armour_flag,mobility_flag}) {
        harness::write(ui_test_owner.data(),flag,1);
        harness::write(ui_test_preview.data(),flag,1);
    }
    ui_test_at(ui_test_control.data(),0x10)=0x2e;
    CHECK(ui::upgrade_message(ui_test_self.data(),0x82e,ui_test_control.data())&&ui_test_last_tip==mod::armour_purchase_tip);
    CHECK(ui::upgrade_message(ui_test_self.data(),0x823,ui_test_control.data())&&mod::owns(ui_test_preview.data(),mod::Kind::armour));
    CHECK(harness::read<int>(ui_test_preview.data(),0x158)==120);
    ui_test_at(ui_test_control.data(),0x10)=0x2d;
    CHECK(ui::upgrade_message(ui_test_self.data(),0x823,ui_test_control.data())&&mod::owns(ui_test_preview.data(),mod::Kind::mobility));
    CHECK(harness::read<int>(ui_test_preview.data(),0x158)==55);
    mod::state(ui_test_owner.data(),ui_test_preview.data(),mod::Kind::mobility,true);
    harness::write(ui_test_owner.data(),fw031::platoon::modules_offset,3u);
    CHECK(collect_entries_523cc0(nullptr,ui_test_owner.data(),ui_test_commander.data(),rows,3,0)==1);
    CHECK(rows[0]==ui_test_pointer(ui::comm_record()));
    CHECK(rows[2]==ui_test_pointer(ui::module_record(mod::Kind::armour)));
    CHECK(rows[4]==ui_test_pointer(ui::module_record(mod::Kind::mobility)));
    CHECK(rows[1]==0&&rows[3]==0&&rows[5]==0);
    CHECK(ui::assign_virtual(ui_test_panel.data(),ui_test_commander.data(),0x92,mod::armour_token));
    CHECK(ui::read_device(ui_test_commander.data(),2)==mod::armour_token);
    CHECK(eq::read_device(ui_test_commander.data(),2)==-1);
    CHECK(ui::record_for_loadout(ui_test_catalog.data(),ui_test_commander.data(),4)==ui::module_record(mod::Kind::armour));
    CHECK(ui::extension_icon(ui_test_icons.data(),mod::armour_token)==ui_test_icons.data()+0x3878);
    CHECK(ui::extension_icon(ui_test_icons.data(),mod::mobility_token)==ui_test_icons.data()+0x38ac);
    CHECK(ui::item_tip(ui_test_owner.data(),mod::armour_token)==mod::armour_tip);
    ui_test_at(ui_test_control.data(),0x10)=0x92;
    CHECK(ui::editor_message(ui_test_self.data(),0x823,ui_test_control.data()));
    CHECK(!eq::module_reserved(ui_test_commander.data(),2));
    // The armour research row advances to trauma only after committed purchase.
    harness::write(ui_test_preview.data(),fw031::platoon::modules_offset,3u);
    harness::write(ui_test_preview.data(),harness::points_offset,150);
    ui_test_at(ui_test_control.data(),0x10)=0x2e;
    CHECK(ui::upgrade_message(ui_test_self.data(),0x82e,ui_test_control.data())&&ui_test_last_tip==mod::trauma_purchase_tip);
    CHECK(ui::upgrade_message(ui_test_self.data(),0x823,ui_test_control.data())&&mod::owns(ui_test_preview.data(),mod::Kind::trauma));
    CHECK(harness::read<int>(ui_test_preview.data(),0x158)==50);
    harness::write(ui_test_owner.data(),fw031::platoon::modules_offset,7u);
    CHECK(collect_entries_523cc0(nullptr,ui_test_owner.data(),ui_test_commander.data(),rows,3,1)==1);
    CHECK(rows[4]==ui_test_pointer(ui::module_record(mod::Kind::trauma)));
    CHECK(ui::assign_virtual(ui_test_panel.data(),ui_test_commander.data(),0x92,mod::trauma_token));
    CHECK(ui::read_device(ui_test_commander.data(),2)==mod::trauma_token);
    CHECK(ui::extension_icon(ui_test_icons.data(),mod::trauma_token)==ui_test_icons.data()+0x38e0);
    CHECK(ui::item_tip(ui_test_owner.data(),mod::trauma_token)==mod::trauma_tip);
    CHECK(ui::editor_message(ui_test_self.data(),0x823,ui_test_control.data())==false);
    ui_test_at(ui_test_control.data(),0x10)=0x92;
    CHECK(ui::editor_message(ui_test_self.data(),0x823,ui_test_control.data()));
    CHECK(!eq::module_reserved(ui_test_commander.data(),2));
    harness::write(ui_test_preview.data(),fw031::platoon::modules_offset,7u);
    harness::write(ui_test_preview.data(),harness::points_offset,95);
    ui_test_at(ui_test_control.data(),0x10)=0x2d;
    CHECK(ui::upgrade_message(ui_test_self.data(),0x82e,ui_test_control.data())&&ui_test_last_tip==mod::uplink_purchase_tip);
    CHECK(ui::upgrade_message(ui_test_self.data(),0x823,ui_test_control.data())&&mod::owns(ui_test_preview.data(),mod::Kind::uplink));
    CHECK(harness::read<int>(ui_test_preview.data(),0x158)==0);
    harness::write(ui_test_owner.data(),fw031::platoon::modules_offset,15u);
    CHECK(collect_entries_523cc0(nullptr,ui_test_owner.data(),ui_test_commander.data(),rows,3,2)==1);
    CHECK(rows[4]==ui_test_pointer(ui::module_record(mod::Kind::uplink)));
    CHECK(ui::assign_virtual(ui_test_panel.data(),ui_test_commander.data(),0x92,mod::uplink_token));
    CHECK(ui::read_device(ui_test_commander.data(),2)==mod::uplink_token);
    CHECK(ui::extension_icon(ui_test_icons.data(),mod::uplink_token)==ui_test_icons.data()+0x3914);
    CHECK(ui::item_tip(ui_test_owner.data(),mod::uplink_token)==mod::uplink_tip);
    ui_test_at(ui_test_control.data(),0x10)=0x92;
    CHECK(ui::editor_message(ui_test_self.data(),0x823,ui_test_control.data()));
    CHECK(!eq::module_reserved(ui_test_commander.data(),2));
    // Extend existing research rows only after the committed prerequisites.
    harness::write(ui_test_preview.data(),fw031::platoon::modules_offset,15u);
    harness::write(ui_test_preview.data(),harness::points_offset,205);
    ui_test_at(ui_test_control.data(),0x10)=0x2d;
    CHECK(ui::upgrade_message(ui_test_self.data(),0x82e,ui_test_control.data())&&ui_test_last_tip==ar::fleet_tip);
    CHECK(ui::upgrade_message(ui_test_self.data(),0x823,ui_test_control.data())&&ar::owns(ui_test_preview.data(),ar::Upgrade::fleet));
    CHECK(harness::read<int>(ui_test_preview.data(),0x158)==85);
    CHECK(ui::item_tip(ui_test_preview.data(),214)==ar::fleet_tip);
    harness::write(ui_test_owner.data(),fw031::platoon::arsenal_offset,2u);
    harness::write(ui_test_preview.data(),fw031::platoon::arsenal_offset,6u);
    ui_test_at(ui_test_control.data(),0x10)=ar::targeting_button_id;
    CHECK(ui::upgrade_message(ui_test_self.data(),0x82e,ui_test_control.data())&&ui_test_last_tip==ar::stabilization_tip);
    CHECK(ui::upgrade_message(ui_test_self.data(),0x823,ui_test_control.data())&&ar::owns(ui_test_preview.data(),ar::Upgrade::stabilization));
    CHECK(harness::read<int>(ui_test_preview.data(),0x158)==0);
    harness::write(ui_test_owner.data(),fw031::platoon::arsenal_offset,10u);
    harness::write(ui_test_preview.data(),fw031::platoon::arsenal_offset,14u);
    harness::write(ui_test_preview.data(),harness::points_offset,100);
    ui_test_at(ui_test_control.data(),0x10)=ar::targeting_button_id;
    CHECK(ui::upgrade_message(ui_test_self.data(),0x82e,ui_test_control.data())&&ui_test_last_tip==ar::ammunition_tip);
    CHECK(ui::upgrade_message(ui_test_self.data(),0x823,ui_test_control.data())&&ar::owns(ui_test_preview.data(),ar::Upgrade::ammunition));
    CHECK(harness::read<int>(ui_test_preview.data(),0x158)==0);
    std::printf("Equipment extension UI: %d checks passed\n",ui_test_checks);
}
