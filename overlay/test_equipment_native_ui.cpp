// Win32 tests of the exact native routing/activation assembly extracted after
// the cumulative overlay. Only engine lookup/message endpoints are doubles.
#include "fw_equipment_ui_rules.h"
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace eq = fw031::equipment;
namespace eui = fw031::equipment_ui;
namespace {
static_assert(sizeof(void*) == 4, "Native equipment UI tests require Win32");
int checks = 0;
int unexpected_routes = 0;
void check(bool good, int line) {
    ++checks;
    if (!good) {
        std::fprintf(stderr, "Native equipment UI check failed at line %d\n", line);
        std::exit(1);
    }
}
#define CHECK(value) check((value), __LINE__)
template<class T = int> T& at(void* value, int offset) {
    return *reinterpret_cast<T*>(static_cast<unsigned char*>(value) + offset);
}
int pointer(void* value) { return static_cast<int>(reinterpret_cast<std::uintptr_t>(value)); }
alignas(4) std::array<unsigned char, eui::mission_allocation_size> panel{};
alignas(4) std::array<unsigned char, 0x80> commands{};
alignas(4) std::array<unsigned char, eq::allocation_size> mission_soldier_data{};
alignas(4) std::array<unsigned char, 0xd0> body{};
alignas(4) std::array<std::array<unsigned char, 0x68>, eq::device_count> controls{};
constexpr int identity = 1234;
constexpr int body_target = 4321;
constexpr int platoon_token = 5678;
bool deployed = true;
bool live = true;
int refreshes = 0;
struct Message { int target; int code; int value; int extra; };
std::vector<Message> messages;
int __cdecl engine_platoon() { return platoon_token; }
int __cdecl engine_slot(int owner, int id) {
    CHECK(owner == platoon_token);
    return deployed && id == identity ? pointer(mission_soldier_data.data()) : 0;
}
int __cdecl engine_body(void* value) {
    CHECK(value == mission_soldier_data.data());
    return live ? pointer(body.data()) : 0;
}
void __cdecl engine_log(const char*, ...) {}
int __cdecl engine_dispatch(int target, int code, int value, int extra) {
    if (code == 0x723) {
        CHECK(target == pointer(panel.data()));
        CHECK(value == 0 && extra == 0);
        ++refreshes;
    } else {
        CHECK(target == body_target);
        messages.push_back({target, code, value, extra});
    }
    return 1;
}
void __cdecl engine_refresh() { ++refreshes; }
auto* const global_5b7e90_field_94_4f0290 = &engine_platoon;
auto* const slot_by_field40_from_24_4b03e0 = &engine_slot;
auto* const slot_by_field40_164_4b03a0 = &engine_slot;
auto* const send_11a_if_cc_4ae390 = &engine_body;
auto* const bt_log = &engine_log;
auto* const input_dispatch = &engine_dispatch;
auto* const dispatch_723_if_marked_4a7270 = &engine_refresh;
}

#include "fw_equipment_native_ui_extract.h"

namespace {
void reset() {
    panel.fill(0);
    commands.fill(0);
    mission_soldier_data.fill(0);
    body.fill(0);
    eq::clear_loadout(mission_soldier_data.data());
    at(panel.data(), 0x30) = identity;
    at(mission_soldier_data.data(), 0x40) = identity;
    at(body.data(), 0xcc) = body_target;
    // Preserve unrelated native status and career data across consumption.
    eq::write_word(mission_soldier_data.data(), 0x44, 0x420u);
    eq::write_word(mission_soldier_data.data(), 0xb8, 0x13572468u);
    for (int i = 0; i < eq::device_count; ++i) {
        auto& control = controls[static_cast<std::size_t>(i)];
        control.fill(0);
        at(control.data(), 0x10) = eui::mission_device_id(i);
    }
    deployed = true;
    live = true;
    refreshes = 0;
    unexpected_routes = 0;
    messages.clear();
}
void click(int index) {
    native_device_click(panel.data(), commands.data(), controls[static_cast<std::size_t>(index)].data());
    CHECK(unexpected_routes == 0);
}
void unchanged_neighbors(int used) {
    for (int j = 0; j < eq::device_count; ++j)
        CHECK(eq::device_used(mission_soldier_data.data(), j) == (j == used));
    CHECK((eq::read_word(mission_soldier_data.data(), 0x44) & ~0x180u) == 0x420u);
    CHECK(eq::read_word(mission_soldier_data.data(), 0xb8) == 0x13572468u);
}
}

int main() {
    // Exercise native admission before dispatch (L4a8651), both native IDs and
    // both added IDs, then exact targeting and immediate activation branches.
    for (int index = 0; index < eq::device_count; ++index) {
        for (const int type : {0xc3, 0xc4}) {
            reset();
            CHECK(eq::write_device(mission_soldier_data.data(), index, type));
            click(index);
            CHECK(at<void*>(panel.data(), 0x1d14) == controls[static_cast<std::size_t>(index)].data());
            CHECK(at(panel.data(), 0x1d18) == identity);
            CHECK(at(commands.data(), 0x50) == (type == 0xc3 ? 6 : 4));
            CHECK(at(commands.data(), 0x68) == (type == 0xc3 ? 6 : 0x21));
            CHECK(messages.empty() && refreshes == 1);
            unchanged_neighbors(-1); // selecting a target must not consume it
            click(index); // second click cancels the native targeting mode
            CHECK(at(panel.data(), 0x1d14) == 0);
            CHECK(at(commands.data(), 0x50) == 0 && at(commands.data(), 0x68) == 0);
            unchanged_neighbors(-1);
            click(index);
            native_device_consumed(panel.data(), identity, type);
            CHECK(at(panel.data(), 0x1d14) == 0);
            unchanged_neighbors(index);
            const int previous_refreshes = refreshes;
            click(index);
            CHECK(at(panel.data(), 0x1d14) == 0 && refreshes == previous_refreshes);
        }
        for (const int type : {0xd0, 0xd1}) {
            reset();
            CHECK(eq::write_device(mission_soldier_data.data(), index, type));
            click(index);
            CHECK(messages.size() == 1);
            CHECK(messages[0].code == 0x27a && messages[0].value == type && messages[0].extra == 0);
            CHECK(at(panel.data(), 0x1d14) == 0 && refreshes == 1);
            unchanged_neighbors(index);
            click(index);
            CHECK(messages.size() == 1); // a spent booster cannot run again
        }
        // Keep native passive/specialist behavior, and fail closed for empty
        // slots, a missing deployed owner, or a soldier without a live body.
        for (const int type : {-1, 0xcb, 0xcc, 0xcd, 0xce, 0xcf}) {
            reset();
            CHECK(eq::write_device(mission_soldier_data.data(), index, type));
            click(index);
            CHECK(messages.empty() && at(panel.data(), 0x1d14) == 0);
            unchanged_neighbors(-1);
        }
        reset();
        CHECK(eq::write_device(mission_soldier_data.data(), index, 0xc3));
        deployed = false;
        click(index);
        CHECK(messages.empty() && at(panel.data(), 0x1d14) == 0);
        deployed = true;
        live = false;
        click(index);
        CHECK(messages.empty() && at(panel.data(), 0x1d14) == 0);
        unchanged_neighbors(-1);
    }
    // Native completion reports a device type; four duplicate consumables
    // must be exhausted individually without consuming another type or flag.
    reset();
    for (int i = 0; i < eq::device_count; ++i) CHECK(eq::write_device(mission_soldier_data.data(), i, 0xc3));
    for (int i = 0; i < eq::device_count; ++i) {
        click(i);
        CHECK(at<void*>(panel.data(), 0x1d14) == controls[static_cast<std::size_t>(i)].data());
        native_device_consumed(panel.data(), identity, 0xc3);
        for (int j = 0; j < eq::device_count; ++j)
            CHECK(eq::device_used(mission_soldier_data.data(), j) == (j <= i));
    }
    const auto consumed = mission_soldier_data;
    native_device_consumed(panel.data(), identity, 0xc4);
    CHECK(mission_soldier_data == consumed);
    std::printf("Extracted native equipment UI: %d checks passed\n", checks);
}
