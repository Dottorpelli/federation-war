// Production briefing wrapper + native 405a80 release routing. Win32 also
// executes the original 405c90 button-state assembly, extracted at apply time.
// Engine message delivery and stock/render refreshes are controlled boundaries.
#if !defined(_MSC_VER)
#define __cdecl
#endif
#include "fw_platoon_ui_rules.h"
#include "fw_platoon_campaign_rules.h"
#include "fw_equipment_layout.h"
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <type_traits>
#include <vector>

namespace {
using std::uint32_t;
int checks=0, failures=0;
void check(bool good,const char* expression,int line) {
    ++checks;
    if(!good) { ++failures; std::fprintf(stderr,"line %d: %s\n",line,expression); }
}
#define CHECK(expression) check((expression),#expression,__LINE__)
template<class T=int> T& at(void* value,int offset) {
    if constexpr(std::is_pointer_v<T> && sizeof(void*)!=4) {
        // Keep native four-byte pointer fields distinct on a 64-bit test host.
        // The Windows x86 test uses the real byte layout and native assembly.
        static std::map<std::pair<std::uintptr_t,int>,T> pointers;
        return pointers[{reinterpret_cast<std::uintptr_t>(value),offset}];
    } else {
        return *reinterpret_cast<T*>(static_cast<unsigned char*>(value)+offset);
    }
}
std::map<void*,int> tokens;
std::map<int,void*> addresses;
int pointer(void* value) {
    if(!value) return 0;
    if constexpr(sizeof(void*)==4) {
        return static_cast<int>(reinterpret_cast<std::uintptr_t>(value));
    } else {
        auto found=tokens.find(value);
        if(found!=tokens.end()) return found->second;
        const int token=1000+static_cast<int>(tokens.size());
        tokens[value]=token; addresses[token]=value; return token;
    }
}
void* as_ptr(int value) {
    if(!value) return nullptr;
    if constexpr(sizeof(void*)==4) {
        return reinterpret_cast<void*>(static_cast<std::uintptr_t>(static_cast<uint32_t>(value)));
    } else {
        return addresses.at(value);
    }
}
struct Button {
    alignas(8) std::array<unsigned char,0x68> widget{};
    alignas(8) std::array<unsigned char,0x38> instance{};
    alignas(8) std::array<unsigned char,0x18> callback{};
    alignas(8) std::array<unsigned char,0xc8> data{};
};
alignas(8) std::array<unsigned char,0x38> panel_self{};
alignas(8) std::array<unsigned char,0x18> panel_callback{};
alignas(8) std::array<unsigned char,0xda0> briefing_panel_fixture{};
alignas(8) std::array<unsigned char,0x1820> briefing_controller_fixture{};
alignas(8) std::array<unsigned char,fw031::platoon::allocation_size> platoon{};
alignas(8) std::array<std::array<unsigned char,fw031::equipment::allocation_size>,64> soldiers{};
std::array<Button,5> buttons{};
int selected_id=0, selection_writes=0, refreshes=0, role_changes=0, tooltips=0;
int global_5d2224=0;
std::vector<unsigned> delivered_events;
void* last_role_soldier=nullptr;
int __cdecl native_button_state(void*,int,unsigned,void*,void*);
int dispatch_parent(void*,int,void*,void*);
int __cdecl engine_message(int,int,int,int,int);
int __cdecl engine_release(int);
auto* const message_deliver=&engine_message;
auto* const message_deliver_814_404300=&engine_release;
int input_dispatch_825_405800(int,int,void*) { CHECK(false); return 0; }
int input_dispatch_826_405820(int,int,int,int) { CHECK(false); return 0; }
int __cdecl tooltip(const char*) { ++tooltips; return 0; }
int __cdecl role_up(void*,void* soldier) { ++role_changes; last_role_soldier=soldier; return 0; }
int __cdecl role_down(void*,void* soldier) { --role_changes; last_role_soldier=soldier; return 0; }
}
namespace re {
inline std::uintptr_t resolve(std::uintptr_t address) {
    switch(address) {
        case 0x47a170:return reinterpret_cast<std::uintptr_t>(&tooltip);
        case 0x521920:return reinterpret_cast<std::uintptr_t>(&role_up);
        case 0x521970:return reinterpret_cast<std::uintptr_t>(&role_down);
        default:std::fprintf(stderr,"Unexpected native call %08x\n",static_cast<unsigned>(address));std::abort();
    }
}
template<class T> T* orig(std::uintptr_t address) { return reinterpret_cast<T*>(resolve(address)); }
}
namespace fw031::platoon_ui {
template<class T> T& ui_field(void* object,int offset) { return at<T>(object,offset); }
int dispatch(void* parent,int message,void* value=nullptr,void* extra=nullptr) {
    return dispatch_parent(parent,message,value,extra);
}
}
#include "fw_briefing_selection_extract.h"

namespace {
#if !(defined(_MSC_VER) && defined(_M_IX86))
// Portable counterpart of the extracted 405c90 0x81a branch. The release
// dispatcher and preparation handler above are production source on every OS.
int __cdecl native_button_state(void* self,int,unsigned,void* widget,void* clear) {
    void* data=at<void*>(at<void*>(self,0x2c),8);
    uint32_t& flags=at<uint32_t>(data,8);
    const int target=at<int>(at<void*>(widget,0xc),0x14);
    if(clear) {
        if((flags&2u)&&target) engine_message(target,0,0x822,pointer(at<void*>(data,0)),0);
        flags&=~2u;
    } else if(!(flags&2u)) {
        if(target) engine_message(target,0,0x821,pointer(at<void*>(data,0)),0);
        engine_message(pointer(self),0,0x819,pointer(widget),1);
        engine_message(pointer(self),0,0x818,pointer(widget),1);
        flags|=2u;
    }
    return 0;
}
#endif
int dispatch_parent(void* parent,int message,void* value,void*) {
    CHECK(parent==briefing_controller_fixture.data());
    if(message==0x15) {
        selected_id=static_cast<int>(reinterpret_cast<std::uintptr_t>(value));
        ++selection_writes;
    } else if(message==0x14) {
        ++refreshes;
    } else CHECK(false);
    return 0;
}
Button* button_for_instance(int target) {
    for(auto& button:buttons) if(pointer(button.instance.data())==target) return &button;
    return nullptr;
}
int __cdecl engine_message(int target,int,int message,int data,int extra) {
    if(target==pointer(panel_self.data())) {
        delivered_events.push_back(static_cast<unsigned>(message));
        return fw031::platoon_ui::preparation_message(panel_self.data(),static_cast<unsigned>(message),as_ptr(data))?1:0;
    }
    Button* button=button_for_instance(target);
    CHECK(button!=nullptr);
    if(!button) return 0;
    if(message==0x82b) return at<int>(button->data.data(),8);
    if(message==0x81a)
        return native_button_state(button->instance.data(),0,0x81a,as_ptr(data),reinterpret_cast<void*>(static_cast<std::uintptr_t>(extra)));
    // Other state messages generated within 405c90 are outside the extracted
    // branch; they neither activate a preparation control nor change a soldier.
    CHECK(message==0x819||message==0x818);
    return 0;
}
void clear_button(Button& button) {
    native_button_state(button.instance.data(),0,0x81a,button.widget.data(),reinterpret_cast<void*>(1));
}
int __cdecl engine_release(int) {
    // Native 404300 releases mouse capture. Its other engine notifications
    // are outside this harness; 405a80 itself emits the real0x823 activation.
    global_5d2224=0;
    return 1;
}
void set_slot(int active_index,void* soldier) {
    at<void*>(platoon.data(),fw031::platoon::active_offset+active_index*4)=soldier;
}
void setup() {
    using namespace fw031::platoon_ui;
    at<void*>(panel_self.data(),0x2c)=panel_callback.data();
    at<void*>(panel_callback.data(),8)=briefing_panel_fixture.data();
    at<void*>(panel_self.data(),0x14)=briefing_controller_fixture.data();
    at<void*>(briefing_panel_fixture.data(),0)=briefing_controller_fixture.data();
    at<void*>(briefing_controller_fixture.data(),0x18)=platoon.data();
    const int ids[]={preparation_portrait_first_id,preparation_fourth_group_id,
        preparation_fourth_down_id,preparation_fourth_up_id,preparation_portrait_first_id+4};
    for(std::size_t i=0;i<buttons.size();++i) {
        auto& b=buttons[i];
        at<int>(b.widget.data(),0x10)=ids[i];
        at<void*>(b.widget.data(),0xc)=b.instance.data();
        at<int>(b.widget.data(),0xc)=pointer(b.instance.data());
        at<void*>(b.instance.data(),0x2c)=b.callback.data();
        at<void*>(b.callback.data(),8)=b.data.data();
        at<int>(b.instance.data(),0x14)=pointer(panel_self.data());
        at<void*>(b.data.data(),0)=b.widget.data();
        at<uint32_t>(b.data.data(),8)=0x10;
    }
    for(int i=0;i<64;++i) {
        at<int>(soldiers[static_cast<std::size_t>(i)].data(),0x40)=100+i;
        fw031::equipment::clear_loadout(soldiers[static_cast<std::size_t>(i)].data());
    }
    for(int i=0;i<fw031::platoon::deployed_count;++i) set_slot(i,nullptr);
    set_slot(0,soldiers[0].data());
    set_slot(18,soldiers[18].data());
    set_slot(27,soldiers[27].data());
}
void actual_click(Button& button) {
    at<uint32_t>(button.data.data(),8)=0x12;
    global_5d2224=pointer(button.widget.data());
    CHECK(message_82b_81a_dispatch_405a80(1,1,global_5d2224,global_5d2224)==1);
    CHECK(!delivered_events.empty()&&delivered_events.back()==0x823);
}
void refresh_does_not_change_selection() {
    // Different ordinary/reserve/specialist identities, all four equipment
    // slots and repeated changes cover the user's multi-soldier editing loop.
    for(int index:{1,5,17,18,23,27,42,63}) {
        selected_id=100+index;
        for(int repeat=0;repeat<3;++repeat) {
            for(int slot=0;slot<4;++slot) {
                CHECK(fw031::equipment::write_device(soldiers[static_cast<std::size_t>(index)].data(),slot,20+slot+repeat));
                const int before=selection_writes;
                for(auto& button:buttons) {
                    at<uint32_t>(button.data.data(),8)|=2u;
                    clear_button(button);
                    CHECK(selected_id==100+index);
                    CHECK((at<uint32_t>(button.data.data(),8)&2u)==0);
                }
                CHECK(selection_writes==before);
                CHECK(fw031::equipment::read_device(soldiers[static_cast<std::size_t>(index)].data(),slot)==20+slot+repeat);
                CHECK(!fw031::platoon_ui::preparation_message(panel_self.data(),0x14,nullptr));
                CHECK(selected_id==100+index);
            }
        }
    }
}
void intentional_activations_and_roster_changes() {
    selected_id=142;
    actual_click(buttons[0]);
    CHECK(selected_id==100);
    actual_click(buttons[1]);
    CHECK(selected_id==118);
    // Moving the squad leader leaves the next real squad member as the native
    // fallback; an empty squad leaves the current selection alone.
    set_slot(18,nullptr); set_slot(19,soldiers[19].data());
    actual_click(buttons[1]); CHECK(selected_id==119);
    set_slot(19,nullptr);
    actual_click(buttons[1]); CHECK(selected_id==127);
    set_slot(27,nullptr);
    selected_id=142;
    actual_click(buttons[1]); CHECK(selected_id==142);
    set_slot(0,nullptr);
    actual_click(buttons[0]); CHECK(selected_id==142);
    set_slot(0,soldiers[0].data()); set_slot(27,soldiers[27].data());
    const int before_roles=role_changes;
    actual_click(buttons[3]); CHECK(role_changes==before_roles+1);
    CHECK(last_role_soldier==soldiers[27].data()&&selected_id==142);
    actual_click(buttons[2]); CHECK(role_changes==before_roles);
    CHECK(selected_id==142);
    at<uint32_t>(buttons[3].data.data(),8)|=2u;
    clear_button(buttons[3]); CHECK(role_changes==before_roles);
    CHECK(!fw031::platoon_ui::preparation_message(panel_self.data(),0x823,buttons[4].widget.data()));
    CHECK(selected_id==142); // ordinary portraits retain the native handler
    CHECK(!fw031::platoon_ui::preparation_message(panel_self.data(),0x823,nullptr));
    const int before_tips=tooltips;
    CHECK(fw031::platoon_ui::preparation_message(panel_self.data(),0x82e,buttons[1].widget.data()));
    CHECK(tooltips==before_tips+1&&selected_id==142);
}
}

int main() {
    setup();
    refresh_does_not_change_selection();
    intentional_activations_and_roster_changes();
#if defined(_MSC_VER) && defined(_M_IX86)
    std::printf("Native Win32 briefing state/activation: %d checks, %d failures\n",checks,failures);
#else
    std::printf("Portable briefing production-handler/release route: %d checks, %d failures\n",checks,failures);
#endif
    return failures?1:0;
}
