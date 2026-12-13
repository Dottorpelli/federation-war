// Portable accounting tests, plus a Win32 target executing extracted production
// support functions. Original game assets are neither needed nor reproduced.
#include "fw_comm_support.h"

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <vector>

namespace {
namespace comm = fw031::comm_support;
int checks = 0;
void check(bool good, int line) {
    ++checks;
    if (!good) {
        std::fprintf(stderr, "COMM support check failed at line %d\n", line);
        std::exit(1);
    }
}
#define CHECK(value) check((value), __LINE__)

void put(void* record, std::size_t offset, std::int32_t value) {
    std::memcpy(static_cast<std::uint8_t*>(record) + offset, &value, sizeof(value));
}
using Mission = std::array<std::uint8_t, comm::native_mission_stride>;
using MissionTable = std::array<Mission, comm::native_mission_count>;

void test_accounting() {
    // Authored zero never acquires an Airstrike, even if a device is present.
    for (bool equipped : {false, true}) {
        CHECK(comm::airstrike_remaining(0, 0, equipped) == 0);
        CHECK(comm::airstrike_remaining(-1, 0, equipped) == 0);
        CHECK(comm::airstrike_remaining(2, -1, equipped) == 0);
    }
    for (int base : {1, 2, 3}) {
        int used = 0;
        while (used < base) {
            CHECK(comm::airstrike_remaining(base, used, false) == base - used);
            ++used;
        }
        CHECK(comm::airstrike_remaining(base, used, false) == 0);
        // An exhausted ordinary allowance still has two COMM calls available.
        CHECK(comm::airstrike_remaining(base, used, true) == 2);
        ++used;
        CHECK(comm::airstrike_remaining(base, used, true) == 1);
        CHECK(comm::airstrike_remaining(base, used, false) == 0);
        CHECK(comm::airstrike_remaining(base, used, true) == 1);
        ++used;
        for (int refresh = 0; refresh < 20; ++refresh) {
            CHECK(comm::airstrike_remaining(base, used, false) == 0);
            CHECK(comm::airstrike_remaining(base, used, true) == 0);
        }
    }

    for(int level=0;level<=2;++level) {
        CHECK(comm::airstrike_remaining(3,3,level)==2*level);
        CHECK(comm::airstrike_remaining(0,0,level)==0);
        int stock=3;
        for(int i=0;i<3+2*level;++i) CHECK(comm::try_consume_medevac(3,stock,level));
        CHECK(stock==-2*level&&!comm::try_consume_medevac(3,stock,level));
    }
    CHECK(comm::airstrike_remaining(3,3,3)==0);
    int upgraded_balance=-2;
    CHECK(comm::medevac_remaining(3,upgraded_balance,2)==2);
    CHECK(comm::try_consume_medevac(3,upgraded_balance,2)&&upgraded_balance==-3);
    CHECK(!comm::try_consume_medevac(3,upgraded_balance,1));
    CHECK(comm::try_consume_medevac(3,upgraded_balance,2)&&upgraded_balance==-4);
    CHECK(!comm::try_consume_medevac(3,upgraded_balance,2));

    int balance = 3;
    for (int expected = 5; expected > 0; --expected) {
        CHECK(comm::medevac_remaining(3, balance, true) == expected);
        CHECK(comm::try_consume_medevac(3, balance, true));
    }
    CHECK(balance == -2);
    for (int refresh = 0; refresh < 20; ++refresh) {
        CHECK(!comm::try_consume_medevac(3, balance, false));
        CHECK(!comm::try_consume_medevac(3, balance, true));
        CHECK(balance == -2);
    }
    // Preserve native +3 events after bonus calls have already been spent.
    balance += 3;
    CHECK(balance == 1);
    CHECK(comm::medevac_remaining(3, balance, false) == 1);
    CHECK(comm::medevac_remaining(3, balance, true) == 3);
    CHECK(comm::try_consume_medevac(3, balance, false));
    CHECK(!comm::try_consume_medevac(3, balance, false));
    CHECK(comm::try_consume_medevac(3, balance, true));
    CHECK(comm::try_consume_medevac(3, balance, true));
    CHECK(!comm::try_consume_medevac(3, balance, true));
    CHECK(balance == -2);

    // Native medals/events can grant stock in a zero-base mission; COMM adds
    // nothing there and does not erase the native grant.
    for (int grant : {1, 3, 4}) {
        balance = grant;
        CHECK(comm::medevac_remaining(0, balance, true) == grant);
        for (int i = 0; i < grant; ++i)
            CHECK(comm::try_consume_medevac(0, balance, true));
        CHECK(balance == 0 && !comm::try_consume_medevac(0, balance, true));
    }
    balance = 4; // Three authored calls plus one native medal, plus two COMM.
    CHECK(comm::medevac_remaining(3, balance, true) == 6);
    CHECK(comm::medevac_remaining(3, balance, false) == 4);

    const int maximum = (std::numeric_limits<int>::max)();
    const int minimum = (std::numeric_limits<int>::min)();
    CHECK(comm::airstrike_limit(maximum, true) == maximum);
    CHECK(comm::airstrike_remaining(maximum, maximum - 1, true) == 1);
    CHECK(comm::airstrike_remaining(maximum, maximum, true) == 0);
    CHECK(comm::airstrike_remaining(minimum, 0, true) == 0);
    CHECK(comm::medevac_remaining(3, maximum, true) == maximum);
    CHECK(comm::medevac_remaining(3, minimum, true) == 0);
    balance = minimum;
    CHECK(!comm::try_consume_medevac(3, balance, true) && balance == minimum);
    balance = -3;
    CHECK(!comm::try_consume_medevac(3, balance, true) && balance == -3);
}

void test_native_layout() {
    MissionTable table{};
    Mission current{};
    std::array<std::uint8_t, 0xc> manager{};
    put(table[7].data(), 0, 88);
    put(table[7].data(), 4, 0x10203040);
    put(table[7].data(), 0x98, 3);
    put(table[7].data(), 0x9c, 1);
    current = table[7];
    put(current.data(), 0x98, 4); // Native medal does not alter source eligibility.
    put(manager.data(), 0, 0x1234);
    put(manager.data(), 4, 0x5678);
    put(manager.data(), 8, 4);
    CHECK(comm::authored_medevac_allowance(table.data(), current.data()) == 3);
    CHECK(comm::native_airstrike_remaining(current.data(), 1, true) == 2);
    CHECK(comm::native_medevac_remaining(table.data(), current.data(), 4, true) == 6);
    const auto source_before = table;
    const auto current_before = current;
    for (int i = 0; i < 6; ++i)
        CHECK(comm::native_try_consume_medevac(table.data(), current.data(), manager.data(), true));
    CHECK(comm::read_native_int(manager.data(), 8) == -2);
    CHECK(comm::read_native_int(manager.data(), 0) == 0x1234);
    CHECK(comm::read_native_int(manager.data(), 4) == 0x5678);
    CHECK(table == source_before && current == current_before);
    CHECK(!comm::native_try_consume_medevac(table.data(), current.data(), manager.data(), true));

    put(table[7].data(), 0x98, 0);
    CHECK(comm::authored_medevac_allowance(table.data(), current.data()) == 0);
    CHECK(comm::native_medevac_remaining(table.data(), current.data(), 1, true) == 1);
    put(table[7].data(), 0x98, 3);
    put(current.data(), 0, 89); // Name alone cannot match another mission class.
    CHECK(comm::authored_medevac_allowance(table.data(), current.data()) == 0);
    put(current.data(), 0, 88);
    put(current.data(), 4, 0x11223344);
    CHECK(comm::authored_medevac_allowance(table.data(), current.data()) == 0);
    CHECK(comm::authored_medevac_allowance(nullptr, current.data()) == 0);
    CHECK(comm::authored_medevac_allowance(table.data(), nullptr) == 0);
    CHECK(comm::native_airstrike_remaining(nullptr, 0, true) == 0);
    CHECK(!comm::native_try_consume_medevac(table.data(), current.data(), nullptr, true));
    current.fill(0);
    CHECK(comm::authored_medevac_allowance(table.data(), current.data()) == 0);
}
} // namespace

#if defined(FW_COMM_SUPPORT_NATIVE_TEST)
namespace {
static_assert(sizeof(void*) == 4, "Native COMM tests require Win32");
template<class T = int> T& at(void* value, int offset) {
    return *reinterpret_cast<T*>(static_cast<std::uint8_t*>(value) + offset);
}
int pointer(const void* value) {
    return static_cast<int>(reinterpret_cast<std::uintptr_t>(value));
}
void* as_ptr(int value) { return reinterpret_cast<void*>(static_cast<std::uintptr_t>(value)); }
using Object = std::array<std::uint8_t, 0x300>;
alignas(4) MissionTable native_test_table{};
alignas(4) Mission native_test_mission{};
alignas(4) Object native_test_self{}, native_test_context{}, native_test_bank{};
alignas(4) Object native_test_roster{}, native_test_hud{}, native_test_command{};
alignas(4) Object native_test_commander{}, native_test_other{};
alignas(4) std::array<Object, 16> native_test_units{};
alignas(4) std::array<std::array<std::uint8_t, 0x18>, 32> native_test_nodes{};
std::vector<void*> native_test_list;
int native_test_heap = 0;
int g_counter_5b8370 = 0;
int native_test_allocations = 0;
int native_test_timers = 0;
int native_test_bug_retrievals = 0;
int native_test_airstrikes = 0;
int native_test_logs = 0;
int native_test_comm = 0;
bool native_test_owner_present = true;
bool native_test_allocation_ok = true;
bool native_test_bug_allowed = true;

void* __cdecl engine_mission() { return native_test_mission.data(); }
int __cdecl engine_roster() { return native_test_owner_present ? pointer(native_test_roster.data()) : 0; }
void __cdecl engine_airstrike_used() { ++g_counter_5b8370; }
int __cdecl engine_list_init(void*) { native_test_list.clear(); return 1; }
void* __cdecl engine_list_first(void*) {
    return native_test_list.empty() ? nullptr : native_test_list.front();
}
void* __cdecl engine_list_next(void*, void* item) {
    for (std::size_t i = 0; i + 1 < native_test_list.size(); ++i)
        if (native_test_list[i] == item) return native_test_list[i + 1];
    return nullptr;
}
int __cdecl engine_list_push(void*, void* item) { native_test_list.push_back(item); return 1; }
int __cdecl engine_list_free(void*) { native_test_list.clear(); return 1; }
void* __cdecl engine_lookup(int id) {
    return id > 0 && id <= 16 ? native_test_units[static_cast<std::size_t>(id - 1)].data() : nullptr;
}
int __cdecl engine_soldier(void* soldier) {
    if (!soldier) return 0;
    void* unit = engine_lookup(at(soldier, 0x40));
    return unit && at(unit, 0xcc) ? pointer(unit) : 0;
}
void* __cdecl engine_allocate(void*, int size) {
    CHECK(size == 0x18);
    if (!native_test_allocation_ok) return nullptr;
    CHECK(native_test_allocations < static_cast<int>(native_test_nodes.size()));
    auto& node = native_test_nodes[static_cast<std::size_t>(native_test_allocations++)];
    node.fill(0);
    return node.data();
}
int __cdecl engine_dispatch(int, int message, int data, int) {
    if (message == 0x24c) return native_test_bug_allowed ? 1 : 0;
    if (message == 0x428) return 1;
    if (message == 0x276) {
        CHECK(data != 0);
        ++native_test_airstrikes;
        return 1;
    }
    CHECK(false);
    return 0;
}
int __cdecl engine_timer(int, int delay, int, int) {
    CHECK(delay == 0x3a98);
    return ++native_test_timers;
}
void __cdecl engine_delete_timer(int) {}
int __cdecl engine_sequence(const char*) { return 6001; }
int __cdecl engine_sequence_instance(int sequence, int, int) {
    CHECK(sequence == 6001);
    ++native_test_bug_retrievals;
    return 6002;
}
int __cdecl engine_position(int instance, const int*) { CHECK(instance == 6002); return 1; }
int __cdecl engine_message_end(int, int, int, int, int) { return 0; }
void __cdecl engine_log(const char*, ...) { ++native_test_logs; }
void __cdecl engine_sound(int, int) {}
__declspec(naked) void __cdecl engine_ftol() {
    __asm {
        sub esp, 0x8
        fistp qword ptr [esp]
        mov eax, dword ptr [esp]
        mov edx, dword ptr [esp + 0x4]
        add esp, 0x8
        ret
    }
}
auto* const global_5b7f28_addr = &engine_mission;
auto* const global_5b7e90_field_94_4f0290 = &engine_roster;
auto* const global_5b8370_inc = &engine_airstrike_used;
auto* const list_first = &engine_list_first;
auto* const list_next = &engine_list_next;
auto* const list_init = &engine_list_init;
auto* const list_push_back = &engine_list_push;
auto* const list_free_all = &engine_list_free;
auto* const send_11a_49ad60 = &engine_lookup;
auto* const send_11a_if_cc_4ae390 = &engine_soldier;
auto* const heap_alloc_zero = &engine_allocate;
auto* const input_dispatch = &engine_dispatch;
auto* const timer_ms_add_e0_537530 = &engine_timer;
auto* const timer_delete = &engine_delete_timer;
auto* const scripted_sequence_load_51ad50 = &engine_sequence;
auto* const table_instance_new_1f_51ba50 = &engine_sequence_instance;
auto* const obj_inner_set_1c_51cb70 = &engine_position;
auto* const message_on_2_release_notify_538140 = &engine_message_end;
auto* const bt_log = &engine_log;
auto* const sound_play_slot_plain_4f4870 = &engine_sound;
auto* const comm_test_ftol_ptr = &engine_ftol;
} // namespace

// Test boundaries stand in for loaded engine globals and item eligibility.
// The eligibility helper itself is covered by equipment_extensions tests.
namespace re {
template<class T> T& global(std::uintptr_t address) {
    CHECK(address == 0x596478);
    return *reinterpret_cast<T*>(native_test_table.data());
}
}
namespace fw031::equipment_extensions {
int commander_comm_level() { return native_test_comm; }
}

#include "fw_comm_support_native_extract.h"

namespace {
void reset_native(int airstrike = 2, int medevac = 3, int medal = 0) {
    native_test_table = {};
    auto& original = native_test_table[7];
    put(original.data(), 0, 88);
    put(original.data(), 4, 0x10203040);
    put(original.data(), 0x98, medevac);
    put(original.data(), 0x9c, airstrike);
    native_test_mission = original;
    put(native_test_mission.data(), 0x98, medevac + medal);
    native_test_self.fill(0);
    native_test_context.fill(0);
    native_test_bank.fill(0);
    native_test_roster.fill(0);
    native_test_hud.fill(0);
    native_test_command.fill(0);
    native_test_commander.fill(0);
    native_test_other.fill(0);
    for (int id = 1; id <= 16; ++id) {
        auto& unit = native_test_units[static_cast<std::size_t>(id - 1)];
        unit.fill(0);
        at(unit.data(), 0x10) = id;
        at(unit.data(), 0xcc) = 1000 + id;
    }
    at(native_test_self.data(), 0x2c) = pointer(native_test_context.data());
    at(native_test_context.data(), 8) = pointer(native_test_bank.data());
    at(native_test_roster.data(), 0x1f4) = pointer(native_test_commander.data());
    at(native_test_commander.data(), 0x40) = 1;
    at(native_test_other.data(), 0x40) = 2;
    native_test_list.clear();
    g_counter_5b8370 = native_test_allocations = native_test_timers = 0;
    native_test_bug_retrievals = native_test_airstrikes = native_test_logs = 0;
    native_test_comm = false;
    native_test_owner_present = native_test_allocation_ok = native_test_bug_allowed = true;
    entry_e1_message_493700(native_test_self.data(), 99, 1, nullptr, nullptr);
}
int query_medevac() {
    return entry_e1_message_493700(native_test_self.data(), 99, 0xf15, nullptr, nullptr);
}
int request_medevac(int id) {
    return entry_e1_message_493700(native_test_self.data(), 99, 0xf13, as_ptr(id), nullptr);
}
void confirm_airstrike(void* selected = nullptr) {
    native_comm_confirm_airstrike(selected ? selected : native_test_commander.data(),
                                   native_test_hud.data(), native_test_command.data());
}

void test_native_medevac() {
    reset_native();
    CHECK(query_medevac() == 3 && at(native_test_bank.data(), 8) == 3);
    native_test_comm = true;
    CHECK(query_medevac() == 5 && at(native_test_bank.data(), 8) == 3);
    const auto table_before = native_test_table;
    const auto mission_before = native_test_mission;
    for (int id = 1; id <= 5; ++id) {
        CHECK(query_medevac() == 6 - id);
        CHECK(request_medevac(id) != 0);
        CHECK(at(native_test_bank.data(), 8) == 3 - id);
        CHECK(request_medevac(id) == 0); // Pending duplicate does not consume.
        CHECK(at(native_test_bank.data(), 8) == 3 - id);
    }
    CHECK(query_medevac() == 0 && request_medevac(6) == 0);
    for (int i = 0; i < 20; ++i) {
        native_test_comm = !native_test_comm;
        CHECK(query_medevac() == 0 && request_medevac(6) == 0);
        CHECK(at(native_test_bank.data(), 8) == -2);
    }
    CHECK(native_test_table == table_before && native_test_mission == mission_before);
    CHECK(native_test_timers == 5 && native_test_allocations == 5);

    entry_e1_message_493700(native_test_self.data(), 99, 0xf14, nullptr, nullptr);
    CHECK(at(native_test_bank.data(), 8) == 1);
    CHECK(query_medevac() == 3);
    native_test_comm = false;
    CHECK(query_medevac() == 1);
    CHECK(request_medevac(6) != 0 && request_medevac(7) == 0);
    native_test_comm = true;
    CHECK(request_medevac(7) != 0 && request_medevac(8) != 0);
    CHECK(request_medevac(9) == 0 && at(native_test_bank.data(), 8) == -2);

    reset_native(2,3);
    native_test_comm=2;
    CHECK(query_medevac()==7);
    for(int id=1;id<=7;++id) {
        CHECK(request_medevac(id)!=0);
        CHECK(query_medevac()==7-id);
    }
    CHECK(at(native_test_bank.data(),8)==-4);
    native_test_comm=0;CHECK(query_medevac()==0);
    native_test_comm=1;CHECK(query_medevac()==0);
    native_test_comm=2;CHECK(query_medevac()==0&&request_medevac(8)==0);

    reset_native(0, 0, 1);
    native_test_comm = 2;
    CHECK(query_medevac() == 1); // Native medal retained; zero authored bonus.
    CHECK(request_medevac(1) != 0 && query_medevac() == 0);
    CHECK(request_medevac(2) == 0);
    entry_e1_message_493700(native_test_self.data(), 99, 0xf14, nullptr, nullptr);
    CHECK(query_medevac() == 3); // Later native +3 also stays exactly +3.

    reset_native(2, 3, 1);
    native_test_comm = true;
    CHECK(query_medevac() == 6 && at(native_test_bank.data(), 8) == 4);
    CHECK(request_medevac(-1) == 0 && at(native_test_bank.data(), 8) == 4);
    native_test_allocation_ok = false;
    CHECK(request_medevac(1) == 0);
    // Native order consumes before allocation; preserve that behavior.
    CHECK(at(native_test_bank.data(), 8) == 3 && native_test_logs == 1);

    reset_native(0, 0);
    at(native_test_units[14].data(), 0x18) = 0x20000;
    at(native_test_units[15].data(), 0x18) = 0x20000;
    CHECK(query_medevac() == 0);
    CHECK(request_medevac(15) != 0); // Captured bug retrieval has its own branch.
    CHECK(at(native_test_bank.data(), 8) == 0 && query_medevac() == 0);
    CHECK(native_test_bug_retrievals == 1 && native_test_timers == 0);
    native_test_bug_allowed = false;
    CHECK(request_medevac(16) == 0 && at(native_test_bank.data(), 8) == 0);
}

void test_native_airstrike() {
    reset_native(1);
    CHECK(counter_below_field_9c_4f22a0() == 1);
    CHECK(field_9c_minus_counter_clamped_4f22c0() == 1);
    confirm_airstrike();
    CHECK(g_counter_5b8370 == 1 && native_test_airstrikes == 1);
    confirm_airstrike();
    CHECK(g_counter_5b8370 == 1 && native_test_airstrikes == 1);
    native_test_comm = true;
    CHECK(field_9c_minus_counter_clamped_4f22c0() == 2);
    confirm_airstrike();
    CHECK(g_counter_5b8370 == 2 && native_test_airstrikes == 2);
    native_test_comm = false;
    confirm_airstrike();
    CHECK(g_counter_5b8370 == 2);
    native_test_comm = true;
    confirm_airstrike();
    confirm_airstrike();
    CHECK(g_counter_5b8370 == 3 && native_test_airstrikes == 3);
    CHECK(field_9c_minus_counter_clamped_4f22c0() == 0);
    CHECK(at(native_test_mission.data(), 0x9c) == 1);

    reset_native(1);
    native_test_comm=2;
    CHECK(field_9c_minus_counter_clamped_4f22c0()==5);
    for(int i=0;i<5;++i) confirm_airstrike();
    CHECK(g_counter_5b8370==5&&native_test_airstrikes==5);
    native_test_comm=0;confirm_airstrike();
    native_test_comm=2;confirm_airstrike();
    CHECK(g_counter_5b8370==5&&native_test_airstrikes==5);

    reset_native(0);
    native_test_comm = 2;
    confirm_airstrike();
    CHECK(g_counter_5b8370 == 0 && native_test_airstrikes == 0);

    reset_native(2);
    g_counter_5b8370 = 2;
    native_test_comm = true;
    at(native_test_hud.data(), 0x28) = 0x800; // Script locks win at confirmation.
    confirm_airstrike();
    CHECK(g_counter_5b8370 == 2 && native_test_airstrikes == 0);
    at(native_test_hud.data(), 0x28) = 0;
    confirm_airstrike(native_test_other.data()); // Selection changed after targeting.
    CHECK(g_counter_5b8370 == 2 && native_test_airstrikes == 0);
    native_test_owner_present = false;
    confirm_airstrike();
    CHECK(g_counter_5b8370 == 2);
    native_test_owner_present = true;
    at(native_test_roster.data(), 0x1f4) = 0;
    confirm_airstrike();
    CHECK(g_counter_5b8370 == 2);
    at(native_test_roster.data(), 0x1f4) = pointer(native_test_commander.data());
    at(native_test_units[0].data(), 0xcc) = 0;
    confirm_airstrike();
    CHECK(g_counter_5b8370 == 2);
    at(native_test_units[0].data(), 0xcc) = 1001;
    native_test_comm = false; // Item helper reports death/evacuation/ineligible rank.
    confirm_airstrike();
    CHECK(g_counter_5b8370 == 2);
    native_test_comm = true;
    confirm_airstrike();
    CHECK(g_counter_5b8370 == 3 && native_test_airstrikes == 1);
}
} // namespace
#endif

int main() {
    test_accounting();
    test_native_layout();
#if defined(FW_COMM_SUPPORT_NATIVE_TEST)
    test_native_medevac();
    test_native_airstrike();
    std::printf("COMM support native: %d checks passed\n", checks);
#else
    std::printf("COMM support: %d checks passed\n", checks);
#endif
    return 0;
}
