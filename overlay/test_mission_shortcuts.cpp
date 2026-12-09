// Native Win32 command-key -> HUD permission -> button event -> Stop regression.
// Device tables and engine endpoints are fixtures. Windows executes the actual
// extracted x86 branches; other hosts use the explicitly identified counterpart
// below, with reader/writer addresses extracted independently from production.
#include "fw_platoon_ui_rules.h"
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <type_traits>
#include <utility>
#include <vector>

#ifndef _MSC_VER
#define __cdecl
#endif

namespace {
int shortcut_checks=0,shortcut_failures=0;
void check(bool good,const char* expression,int line) {
    ++shortcut_checks;
    if(!good) { ++shortcut_failures; std::fprintf(stderr,"line %d: %s\n",line,expression); }
}
#define CHECK(expression) check((expression),#expression,__LINE__)
template<class T=int> T& at(void* value,int offset) {
    if constexpr(std::is_pointer_v<T> && sizeof(void*)!=4) {
        static std::map<std::pair<std::uintptr_t,int>,T> pointers;
        return pointers[{reinterpret_cast<std::uintptr_t>(value),offset}];
    } else {
        return *reinterpret_cast<T*>(static_cast<unsigned char*>(value)+offset);
    }
}
std::map<void*,int> shortcut_tokens;
std::map<int,void*> shortcut_addresses;
int pointer(void* value) {
    if(!value) return 0;
    if constexpr(sizeof(void*)==4) {
        return static_cast<int>(reinterpret_cast<std::uintptr_t>(value));
    } else {
        const auto found=shortcut_tokens.find(value);
        if(found!=shortcut_tokens.end()) return found->second;
        const int token=1000+static_cast<int>(shortcut_tokens.size());
        shortcut_tokens[value]=token; shortcut_addresses[token]=value; return token;
    }
}
void* as_ptr(int value) {
    if(!value) return nullptr;
    if constexpr(sizeof(void*)==4) {
        return reinterpret_cast<void*>(static_cast<std::uintptr_t>(static_cast<std::uint32_t>(value)));
    } else {
        return shortcut_addresses.at(value);
    }
}
struct CommandButton {
    alignas(8) std::array<unsigned char,0x68> widget{};
    alignas(8) std::array<unsigned char,0xa0> record{};
};
alignas(8) std::array<unsigned char,fw031::platoon_ui::mission_allocation_size> shortcut_panel{};
alignas(8) std::array<unsigned char,0x38> shortcut_self{},shortcut_state_self{};
alignas(8) std::array<unsigned char,0x10> shortcut_callback{},shortcut_state_callback{};
alignas(8) std::array<unsigned char,0x98> shortcut_command_state{};
alignas(8) std::array<unsigned char,0x290> shortcut_keyboard{};
alignas(8) std::array<unsigned char,0x100> shortcut_previous_keys{},shortcut_current_keys{};
alignas(8) std::array<unsigned char,0x50> shortcut_roster{},shortcut_soldier{};
std::array<CommandButton,17> shortcut_buttons{};
bool shortcut_unit_exists=true;
int shortcut_activations=0,shortcut_finish_calls=0;
struct Message { int target,message,data,extra; };
std::vector<Message> shortcut_input_events,shortcut_unit_events;

int __cdecl native_keyboard_commands(void*,int,int);
int __cdecl native_hud_accelerator(void*,int,unsigned,int,int);
int __cdecl native_hud_queue(void*,int,unsigned,int,int);
void __cdecl native_pending_stop(void*,void*);
int __cdecl engine_input_dispatch(int,int,int,int);
int __cdecl fixture_hud() { return pointer(shortcut_self.data()); }
int __cdecl fixture_roster() { return pointer(shortcut_roster.data()); }
int __cdecl fixture_find_soldier(int roster_value,int identity) {
    CHECK(roster_value==pointer(shortcut_roster.data()));
    CHECK(identity==at<int>(shortcut_panel.data(),0x30));
    return shortcut_unit_exists?pointer(shortcut_soldier.data()):0;
}
[[maybe_unused]] int __cdecl fixture_state() { return pointer(shortcut_state_self.data()); }
[[maybe_unused]] int __cdecl fixture_owner_flag(int* value) { *value=1; return 1; }
[[maybe_unused]] int __cdecl fixture_no_reserve_arrival() { return 0; }
[[maybe_unused]] int __cdecl fixture_sound(int,int) { return 0; }
[[maybe_unused]] int __cdecl fixture_log(int) { return 0; }
[[maybe_unused]] int __cdecl fixture_other_key(int) { CHECK(false); return 0; }
int __cdecl fixture_unit_command(int message,int data,int extra) {
    shortcut_unit_events.push_back({0,message,data,extra}); return 0;
}
int __cdecl fixture_finish(int value) { CHECK(value==0); ++shortcut_finish_calls; return 0; }
[[maybe_unused]] auto* const input_dispatch=&engine_input_dispatch;
[[maybe_unused]] auto* const global_5b7f08_thunk_4a71c0=&fixture_hud;
[[maybe_unused]] auto* const global_5b7e90_field_94_4f0290=&fixture_roster;
[[maybe_unused]] auto* const slot_by_field40_from_24_4b03e0=&fixture_find_soldier;
[[maybe_unused]] auto* const global_5b7ed0_get=&fixture_state;
[[maybe_unused]] auto* const owner_flags28_bit24_4ae3c0=&fixture_owner_flag;
[[maybe_unused]] auto* const owner_flags28_bit23_4ae3f0=&fixture_owner_flag;
[[maybe_unused]] auto* const counter_below_field_9c_4f22a0=&fixture_no_reserve_arrival;
[[maybe_unused]] auto* const sound_play_slot_plain_4f4870=&fixture_sound;
[[maybe_unused]] auto* const bt_log=&fixture_log;
[[maybe_unused]] auto* const send_72c_4adda0=&fixture_other_key;
[[maybe_unused]] auto* const send_125_49ab80=&fixture_unit_command;
}

#include "fw_mission_shortcuts_extract.h"

namespace {
#if !(defined(_MSC_VER) && defined(_M_IX86))
// Portable counterpart, not a claim of native instruction execution. The key
// edge function above is production C++; Windows also runs the real key scan.
int __cdecl native_keyboard_commands(void* device,int control,int alternate) {
    struct Binding { unsigned scan; int mode,bit; };
    const Binding bindings[]{
        {0x1e,control?0:1,control?13:2}, {0x30,1,10},
        {0x22,1,control?3:4}, {0x17,1,5}, {0x32,1,0},
        {0x19,1,control?8:6}, {0x13,control?0:1,control?12:(alternate?11:9)},
        {0x1f,1,1}, {0x16,1,7},
    };
    for(const auto& binding:bindings) {
        if(table_284_not_280_5334a0(device,binding.scan))
            return engine_input_dispatch(fixture_hud(),0x727,binding.mode,binding.bit);
    }
    return 0;
}
int __cdecl native_hud_accelerator(void* self,int,unsigned,int order_mode,int bit) {
    const int focused=at<int>(shortcut_panel.data(),0x30);
    if(!fixture_find_soldier(fixture_roster(),focused)) return 0;
    const int selected=at<int>(shortcut_panel.data(),0x38);
    if(selected==-1) return 0;
    const auto flag=std::uint32_t{1}<<bit;
    if(order_mode) {
        const int address=(selected*5+native_order_reader_bias)*4;
        if(!(at<std::uint32_t>(shortcut_panel.data(),address)&flag)) return 0;
        return engine_input_dispatch(pointer(self),0x81f,at<int>(shortcut_panel.data(),0x1d20+bit*4),0);
    }
    const auto allowed=at<std::uint32_t>(shortcut_panel.data(),native_ability_offset+selected*20);
    if(!(allowed&flag)) return 0;
    int rank=0;
    for(int lower=0;lower<bit;++lower) if(allowed&(std::uint32_t{1}<<lower)) ++rank;
    return engine_input_dispatch(pointer(self),0x81f,at<int>(shortcut_panel.data(),0x1d54+rank*4),0);
}
int __cdecl native_hud_queue(void*,int,unsigned,int data,int) {
    void* button=as_ptr(data);
    const int id=at<int>(button,0x10);
    if(id<0x19||id>0x29) return 0;
    at<int>(shortcut_panel.data(),0x2e38)=data;
    at<int>(shortcut_panel.data(),0x2e3c)=id;
    at<int>(shortcut_panel.data(),0x2e40)=id;
    if(void* record=as_ptr(at<int>(button,0x64)))
        at<int>(shortcut_panel.data(),0x2e44)=at<int>(record,0x9c);
    return 0;
}
void __cdecl native_pending_stop(void* panel_value,void* state_value) {
    fixture_find_soldier(fixture_roster(),at<int>(panel_value,0x30));
    if(at<int>(panel_value,0x2e38)&&at<int>(panel_value,0x2e3c)==0x1a) {
        fixture_unit_command(0x27b,0,0);
        fixture_unit_command(0x26b,0,0);
        at<int>(state_value,0x50)=0;
        at<int>(state_value,0x68)=4;
        if(at<int>(panel_value,0x3058)) fixture_finish(0);
    }
    at<int>(panel_value,0x2e3c)=-1;
}
#endif

int __cdecl engine_input_dispatch(int target,int message,int data,int extra) {
    CHECK(target==pointer(shortcut_self.data()));
    shortcut_input_events.push_back({target,message,data,extra});
    if(message==0x727) return native_hud_accelerator(as_ptr(target),0,static_cast<unsigned>(message),data,extra);
    if(message==0x81f) {
        ++shortcut_activations;
        return native_hud_queue(as_ptr(target),0,static_cast<unsigned>(message),data,extra);
    }
    CHECK(false); return 0;
}
int writer_address(int slot) { return (slot+native_order_writer_bias)*20; }
int legacy_address(int slot) { return 0xdc0+slot*20; }
void reset_shortcuts(int slot) {
    shortcut_panel.fill(0); shortcut_self.fill(0); shortcut_callback.fill(0);
    shortcut_command_state.fill(0); shortcut_state_self.fill(0); shortcut_state_callback.fill(0);
    shortcut_keyboard.fill(0); shortcut_previous_keys.fill(0); shortcut_current_keys.fill(0);
    shortcut_unit_exists=true; shortcut_activations=0; shortcut_finish_calls=0;
    shortcut_input_events.clear(); shortcut_unit_events.clear();
    at<int>(shortcut_self.data(),0x2c)=pointer(shortcut_callback.data());
    at<int>(shortcut_callback.data(),8)=pointer(shortcut_panel.data());
    at<int>(shortcut_state_self.data(),0x2c)=pointer(shortcut_state_callback.data());
    at<int>(shortcut_state_callback.data(),8)=pointer(shortcut_command_state.data());
    at<int>(shortcut_panel.data(),0x30)=12345;
    at<int>(shortcut_panel.data(),0x38)=slot;
    at<int>(shortcut_panel.data(),0x2e3c)=-1;
    at<int>(shortcut_command_state.data(),0x50)=4;
    at<int>(shortcut_command_state.data(),0x68)=1;
    at<std::uint8_t*>(shortcut_keyboard.data(),0x280)=shortcut_current_keys.data();
    at<std::uint8_t*>(shortcut_keyboard.data(),0x284)=shortcut_previous_keys.data();
    for(int i=0;i<17;++i) {
        auto& button=shortcut_buttons[static_cast<std::size_t>(i)];
        button.widget.fill(0); button.record.fill(0);
        at<int>(button.widget.data(),0x10)=0x19+i;
        at<int>(button.widget.data(),0x64)=pointer(button.record.data());
        at<int>(button.record.data(),0x9c)=i;
        at<int>(shortcut_panel.data(),0x1d20+i*4)=pointer(button.widget.data());
    }
}
void activate(int mode,int bit) { engine_input_dispatch(fixture_hud(),0x727,mode,bit); }
void check_pending(int index) {
    CHECK(shortcut_activations==1);
    CHECK(at<int>(shortcut_panel.data(),0x2e38)==pointer(shortcut_buttons[static_cast<std::size_t>(index)].widget.data()));
    CHECK(at<int>(shortcut_panel.data(),0x2e3c)==0x19+index);
    CHECK(at<int>(shortcut_panel.data(),0x2e44)==index);
}
void execute_and_check_stop(int callback_count) {
    native_pending_stop(shortcut_panel.data(),shortcut_command_state.data());
    CHECK(shortcut_unit_events.size()==2);
    if(shortcut_unit_events.size()==2) {
        CHECK(shortcut_unit_events[0].message==0x27b);
        CHECK(shortcut_unit_events[1].message==0x26b);
        CHECK(shortcut_unit_events[0].data==0&&shortcut_unit_events[0].extra==0);
        CHECK(shortcut_unit_events[1].data==0&&shortcut_unit_events[1].extra==0);
    }
    CHECK(at<int>(shortcut_command_state.data(),0x50)==0);
    CHECK(at<int>(shortcut_command_state.data(),0x68)==4);
    CHECK(at<int>(shortcut_panel.data(),0x2e3c)==-1);
    CHECK(shortcut_finish_calls==callback_count);
    native_pending_stop(shortcut_panel.data(),shortcut_command_state.data());
    CHECK(shortcut_unit_events.size()==2);
    CHECK(shortcut_finish_calls==callback_count);
}
void all_order_masks() {
    CHECK(native_order_writer_bias*20==fw031::platoon_ui::mission_states_offset+8);
    for(int slot=0;slot<fw031::platoon::deployed_count;++slot) {
        for(int bit=0;bit<13;++bit) {
            reset_shortcuts(slot);
            at<std::uint32_t>(shortcut_panel.data(),writer_address(slot))=std::uint32_t{1}<<bit;
            // Old storage stays empty: reproduces the observed lost shortcut.
            activate(1,bit);
            check_pending(bit);
            reset_shortcuts(slot);
            // Conversely, stale old bits must never authorize a forbidden order.
            at<std::uint32_t>(shortcut_panel.data(),legacy_address(slot))=0xffffffffu;
            activate(1,bit);
            CHECK(shortcut_activations==0);
            CHECK(at<int>(shortcut_panel.data(),0x2e3c)==-1);
            CHECK(shortcut_unit_events.empty());
        }
    }
}
void keyboard_stop_and_click() {
    for(int slot=0;slot<fw031::platoon::deployed_count;++slot) {
        reset_shortcuts(slot);
        at<std::uint32_t>(shortcut_panel.data(),writer_address(slot))=2u;
        shortcut_previous_keys[0x1f]=0x80;
        CHECK(native_key_edge(shortcut_keyboard.data(),0x1f)==1);
        if(slot%2) {
            if constexpr(sizeof(void*)==4)
                at<int>(shortcut_panel.data(),0x3058)=static_cast<int>(reinterpret_cast<std::uintptr_t>(&fixture_finish));
            else at<int>(shortcut_panel.data(),0x3058)=1;
        }
        native_keyboard_commands(shortcut_keyboard.data(),0,0);
        CHECK(!shortcut_input_events.empty());
        if(!shortcut_input_events.empty()) {
            CHECK(shortcut_input_events[0].message==0x727);
            CHECK(shortcut_input_events[0].data==1&&shortcut_input_events[0].extra==1);
        }
        check_pending(1);
        execute_and_check_stop(slot%2);
        const auto delivered=shortcut_input_events.size();
        shortcut_current_keys[0x1f]=0x80;
        CHECK(native_key_edge(shortcut_keyboard.data(),0x1f)==0);
        native_keyboard_commands(shortcut_keyboard.data(),0,0);
        CHECK(shortcut_input_events.size()==delivered);

        // A direct native HUD event takes the same queue and Stop path without
        // the accelerator permission read. This isolates the reported channel.
        reset_shortcuts(slot);
        engine_input_dispatch(fixture_hud(),0x81f,pointer(shortcut_buttons[1].widget.data()),0);
        check_pending(1);
        execute_and_check_stop(0);
    }
}
void other_bindings_and_guards() {
    struct KeyCase { unsigned scan; int control,alternate,bit; };
    const KeyCase cases[]{{0x32,0,0,0},{0x1f,0,0,1},{0x1e,0,0,2},{0x22,1,0,3},
        {0x22,0,0,4},{0x17,0,0,5},{0x19,0,0,6},{0x16,0,0,7},
        {0x19,1,0,8},{0x13,0,0,9},{0x30,0,0,10},{0x13,0,1,11}};
    for(const auto& item:cases) {
        reset_shortcuts(27);
        at<std::uint32_t>(shortcut_panel.data(),writer_address(27))=std::uint32_t{1}<<item.bit;
        shortcut_previous_keys[item.scan]=0x80;
        native_keyboard_commands(shortcut_keyboard.data(),item.control,item.alternate);
        check_pending(item.bit);
    }
    reset_shortcuts(27);
    at<std::uint32_t>(shortcut_panel.data(),writer_address(27))=0x1fffu;
    shortcut_unit_exists=false;
    activate(1,1);
    CHECK(shortcut_activations==0);
    CHECK(at<int>(shortcut_panel.data(),0x2e3c)==-1);
    reset_shortcuts(-1);
    shortcut_panel[0x4308]=0xff;
    activate(1,1);
    CHECK(shortcut_activations==0);
    CHECK(at<int>(shortcut_panel.data(),0x2e3c)==-1);
}
void ability_mode_unchanged() {
    const int bits[]{0,3,7,10};
    for(int slot=0;slot<fw031::platoon::deployed_count;++slot) {
        for(int rank=0;rank<4;++rank) {
            reset_shortcuts(slot);
            at<std::uint32_t>(shortcut_panel.data(),native_ability_offset+slot*20)=
                (1u<<bits[0])|(1u<<bits[1])|(1u<<bits[2])|(1u<<bits[3]);
            activate(0,bits[rank]);
            check_pending(13+rank);
        }
        reset_shortcuts(slot);
        at<std::uint32_t>(shortcut_panel.data(),0xdc4+slot*20)=0xffffffffu;
        activate(0,6);
        CHECK(shortcut_activations==0);
    }
}
}

int main() {
    all_order_masks();
    keyboard_stop_and_click();
    other_bindings_and_guards();
    ability_mode_unchanged();
#if defined(_MSC_VER) && defined(_M_IX86)
    const char* route="native Windows x86 branches";
#else
    const char* route="portable counterpart + production key edge/address extraction";
#endif
    std::printf("Mission shortcuts: %d checks, %d failures (%s)\n",shortcut_checks,shortcut_failures,route);
    return shortcut_failures?1:0;
}
