// Win32 integration tests: production capacity/HUD/reload/supply functions and
// exact native x86 grant/deficit branches. Engine allocation, lists, and message
// endpoints are controlled fixtures; no original game assets are required.
#include "fw_ammo_capacity.h"
#include "fw_equipment_runtime.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <vector>

namespace {
static_assert(sizeof(void*) == 4, "Native ammunition tests require Win32");
int checks = 0;
void check(bool good, int line) {
    ++checks;
    if (!good) {
        std::fprintf(stderr, "Native ammunition check failed at line %d\n", line);
        std::exit(1);
    }
}
#define CHECK(value) check((value), __LINE__)
template<class T = int> T& at(void* value, int offset) {
    return *reinterpret_cast<T*>(static_cast<unsigned char*>(value) + offset);
}
int pointer(const void* value) {
    return static_cast<int>(reinterpret_cast<std::uintptr_t>(value));
}
void* as_ptr(int value) { return reinterpret_cast<void*>(static_cast<std::intptr_t>(value)); }
template<class T = int> T& at(int value, int offset) { return at<T>(as_ptr(value), offset); }
void* ptr_at(void* value, int offset) { return static_cast<unsigned char*>(value) + offset; }
void* w18_ptr(int value) { return as_ptr(value); }

using Object = std::array<unsigned char, 0x300>;
alignas(4) std::array<unsigned char, 214 * 0x9c> ammo_catalog{};
alignas(4) std::array<std::array<unsigned char, 12>, 214> ammo_links{};
alignas(4) Object ammo_context{}, ammo_body{}, ammo_manager{}, ammo_supply_body{}, ammo_party{};
alignas(4) std::array<unsigned char, 0x380> ammo_supply{};
alignas(4) std::array<Object, 2> ammo_weapons{}, ammo_loaded{};
alignas(4) Object ammo_dual_wrapper{};
// Every type can have a reserve object, so unusual/custom attributes still
// exercise the native lookup instead of a test-only weapon allowlist.
alignas(4) std::array<Object, 214> ammo_reserves{};
std::map<void*, std::vector<void*>> ammo_lists;
std::array<void*, 1> ammo_supply_units{};
constexpr int unit_target = 4001;
constexpr int manager_target = 4002;
constexpr int dual_target = 5002;
constexpr int fallback_target = 5003;
constexpr int weapon_target = 5000;
int ammo_grants = 0;
int ammo_refreshes = 0;
int ammo_weapon_count = 0;
int selection_mode = -1;
int selection_key = -1;
bool ammo_dual = false;
constexpr float g_volume_min = 0.0f;
constexpr float g_float_55c718 = 4.5f;
constexpr float ammo_one = 1.0f;

// Peripheral 0x247 outputs for health, gas and engineer devices.
float __cdecl scale_by_mode_42b370(float value, int) { return value; }
int __cdecl entry_id_in_list_42e1d0(void*) { CHECK(false); return 0; }
int __cdecl entry_sum_42e440(void*, void*, int) { CHECK(false); return 0; }
void* __cdecl list_find_c8_42e400(void*) { CHECK(false); return nullptr; }

void* __cdecl engine_list_first(void* list) {
    const auto found = ammo_lists.find(list);
    return found == ammo_lists.end() || found->second.empty() ? nullptr : found->second.front();
}
void* __cdecl engine_list_next(void* list, void* node) {
    const auto found = ammo_lists.find(list);
    if (found == ammo_lists.end()) return nullptr;
    for (std::size_t i = 0; i + 1 < found->second.size(); ++i)
        if (found->second[i] == node) return found->second[i + 1];
    return nullptr;
}
void* __cdecl engine_first_weapon(void* owner) { return engine_list_first(ptr_at(owner, 0xd0)); }
void* __cdecl engine_manager() { return ammo_manager.data(); }
int __cdecl engine_catalog() { return pointer(ammo_catalog.data()); }
int __cdecl engine_manager_target() { return manager_target; }
int __cdecl engine_dispatch(int target, int message, int value, int extra);
int __cdecl test_input_dispatch(int target, int message, int value, int extra) {
    return engine_dispatch(target, message, value, extra);
}
int __cdecl test_input_dispatch(int target, int message, void* value, void* extra) {
    return engine_dispatch(target, message, pointer(value), pointer(extra));
}
auto* const list_first = &engine_list_first;
auto* const list_next = &engine_list_next;
auto* const list_first_atd0_423c80 = &engine_first_weapon;
auto* const send_122_49ab00 = &engine_manager;
auto* const global_5b7b3c_get = &engine_catalog;
auto* const global_5b7ec4_get = &engine_manager_target;
auto* const input_dispatch = &engine_dispatch;

// Peripheral engine boundaries in the full native supply function. The tests
// keep the supply's visual state in range, and have no spent gas devices.
int w18_ftol(float value) { return static_cast<int>(value); }
void __cdecl bt_log(const char*, ...) {}
void* __cdecl list_entry_set_flag8_496fb0(int id) { CHECK(id == 10); return ammo_body.data(); }
void __cdecl dispatch_723_if_marked_4a7270() { ++ammo_refreshes; }
void list_remove(void* item) {
    auto& items = ammo_lists[ptr_at(ammo_body.data(), 0xd0)];
    for (auto it = items.begin(); it != items.end(); ++it) {
        if (*it == item) {
            items.erase(it);
            return;
        }
    }
    CHECK(false);
}
void list_push_front(void* list, void* item) {
    CHECK(list == ptr_at(ammo_body.data(), 0xd0));
    auto& items = ammo_lists[list];
    items.insert(items.begin(), item);
}
void set_value_a0_422f10(void* context) { CHECK(context == ammo_context.data()); }
void flag_2000000_copy_128_42a520(void** context, int, int) {
    CHECK(static_cast<void*>(context) == ammo_context.data());
}
int __cdecl global_5b7e90_field_94_4f0290() { return 6001; }
int __cdecl slot_by_field40_164_4b03a0(void*, int) { return 0; }
void* __cdecl entry_in_slot_list_46cf30(void*, void* item) {
    CHECK(at(item, 0x1c) == 0xb9);
    return nullptr;
}
void __cdecl spw_field_set_float_scaled_5402d0(void*, unsigned, float) { CHECK(false); }
void __cdecl spw_entries_set_fields_flags_5405b0(void*, int, unsigned, unsigned, int, int, unsigned) { CHECK(false); }
void __cdecl sound_play_slot_plain_4f4870(int, void*) { CHECK(false); }
}

#include "fw_ammo_capacity_native_extract.h"

namespace {
void* catalog_row(int type) { return ammo_catalog.data() + type * 0x9c; }
void link_ammunition(int weapon_type, int ammo_type) {
    at(ammo_links[static_cast<std::size_t>(weapon_type)].data(), 8) = pointer(catalog_row(ammo_type));
    ammo_lists[ptr_at(catalog_row(weapon_type), 0x84)] =
        {ammo_links[static_cast<std::size_t>(weapon_type)].data()};
}
void setup_type(int type, int ordinary, int enhanced, int ammo_type,
                float rounds, unsigned flags = 0xea012209u) {
    void* row = catalog_row(type);
    at(row, 0x28) = ordinary;
    at(row, 0x2c) = enhanced;
    at<unsigned>(row, 0x94) = flags;
    if (ammo_type >= 0) {
        at<unsigned>(catalog_row(ammo_type), 0x94) = 0xe00100c0u;
        at<float>(catalog_row(ammo_type), 0x58) = rounds;
        at<float>(catalog_row(ammo_type), 0x30) = 50.0f;
        link_ammunition(type, ammo_type);
    }
}
void reset(int body_type = 0x80, bool harness = false) {
    ammo_catalog.fill(0);
    for (auto& value : ammo_links) value.fill(0);
    for (auto& value : ammo_weapons) value.fill(0);
    for (auto& value : ammo_loaded) value.fill(0);
    for (auto& value : ammo_reserves) value.fill(0);
    ammo_context.fill(0);
    ammo_body.fill(0);
    ammo_manager.fill(0);
    ammo_supply_body.fill(0);
    ammo_supply.fill(0);
    ammo_party.fill(0);
    ammo_dual_wrapper.fill(0);
    ammo_lists.clear();
    ammo_grants = ammo_refreshes = ammo_weapon_count = 0;
    selection_mode = selection_key = -1;
    ammo_dual = false;
    for (int type = 0; type < 214; ++type) at(catalog_row(type), 0) = type;
    at(ammo_manager.data(), 0xa0) = pointer(ammo_catalog.data());
    at(ammo_context.data(), 0) = pointer(ammo_body.data());
    at(ammo_context.data(), 0x2c) = harness ? 8 : 0;
    at(ammo_body.data(), 0x10) = 10;
    at(ammo_body.data(), 0x14) = 1;
    at(ammo_body.data(), 0x18) = 0x10000;
    at(ammo_body.data(), 0x1c) = body_type;
    at(ammo_body.data(), 0xcc) = unit_target;
    at(ammo_party.data(), 0x14) = 1;
    at(ammo_supply_body.data(), 0x10) = 20;
    at(ammo_supply_body.data(), 0x14) = 1;
    at<float>(ammo_supply_body.data(), 0xa4) = 20.0f;
    ammo_supply_units[0] = ammo_body.data();
    at(ammo_supply_body.data(), 0xf0) = pointer(ammo_supply_units.data());
    at(ammo_supply_body.data(), 0xf4) = 1;
    at(ammo_supply.data(), 0x364) = pointer(ammo_supply_body.data());
    at(ammo_supply.data(), 0x37c) = 1;
    setup_type(190, 5, 10, 7, 150.0f);
    setup_type(156, 5, 10, 7, 150.0f);
    setup_type(160, 4, 8, 2, 2.0f);
    setup_type(172, 5, 5, 5, 1.0f);
    setup_type(192, 1, 1, 210, 12.0f);
    setup_type(197, 2, 2, 12, 1.0f);
}
void add_weapon(int type) {
    CHECK(ammo_weapon_count < 2);
    const auto index = static_cast<std::size_t>(ammo_weapon_count);
    auto& object = ammo_weapons[index];
    at(object.data(), 0x1c) = type;
    at(object.data(), 0x10) = 100 + ammo_weapon_count;
    at(object.data(), 0xcc) = weapon_target + ammo_weapon_count;
    at(object.data(), 0xf8) = pointer(ammo_body.data());
    ammo_lists[ptr_at(ammo_body.data(), 0xd0)].push_back(object.data());
    ++ammo_weapon_count;
}
void use_dual_wrapper() {
    CHECK(ammo_weapon_count == 2);
    ammo_dual = true;
    at(ammo_dual_wrapper.data(), 0x1c) = 0xc2;
    at(ammo_dual_wrapper.data(), 0x10) = 102;
    at(ammo_dual_wrapper.data(), 0xcc) = dual_target;
    at(ammo_dual_wrapper.data(), 0xf8) = pointer(ammo_body.data());
    for (auto& object : ammo_weapons) at(object.data(), 0xf8) = pointer(ammo_dual_wrapper.data());
    ammo_lists[ptr_at(ammo_body.data(), 0xd0)] = {ammo_dual_wrapper.data()};
}
int reserve(int ammo_type) { return at(ammo_reserves[static_cast<std::size_t>(ammo_type)].data(), 0x68); }
float loaded(int index) { return at<float>(ammo_loaded[static_cast<std::size_t>(index)].data(), 0x98); }
int allowance(int type) {
    return mode_value_42e260(ammo_context.data(), type, at(ammo_body.data(), 0x1c));
}
double ratio(int index) {
    return list_e0_ratio_42dab0(reinterpret_cast<void**>(ammo_context.data()),
                               ammo_weapons[static_cast<std::size_t>(index)].data());
}
void check_bars(double primary, double secondary) {
    // The real 0x247 message packs both bars and resolves the twin children.
    alignas(4) unsigned char state[0x28]{};
    at(state, 4) = -1;
    at(ammo_context.data(), 0x20) = ammo_dual ? 102 : 100;
    CHECK(entry_state_collect_42dc10(ammo_context.data(), state) == 1);
    CHECK(std::fabs(at<float>(state, 8) - primary) < 0.000001);
    CHECK(std::fabs(at<float>(state, 0xc) - secondary) < 0.000001);
}
void spend(int index, int count) {
    auto& object = ammo_weapons[static_cast<std::size_t>(index)];
    for (int i = 0; i < count; ++i)
        CHECK(first_sub_98_46b940(object.data()) != nullptr);
    CHECK(loaded(index) >= 0.0f);
    if (loaded(index) == 0.0f)
        ammo_lists[ptr_at(object.data(), 0xe0)].clear(); // exhausted child retired by the engine
}
void deploy(int type) {
    CHECK(dispatch_23d_with_mode_42bdc0(unit_target, ammo_context.data(), type,
                                      at(ammo_body.data(), 0x1c)) == 1);
}
int __cdecl engine_dispatch(int target, int message, int value, int extra) {
    if (target == unit_target && message == 0x246) {
        selection_mode = extra;
        selection_key = value;
        return pointer(list_select_entry_423930(ammo_context.data(), value, extra));
    }
    CHECK(extra == 0);
    if (target == manager_target) {
        if (message == 0x123) return pointer(ammo_party.data());
        CHECK(message == 0x113);
        auto* description = static_cast<int*>(as_ptr(value));
        const int type = description[0];
        CHECK(type >= 0 && type < 214);
        void* const target_list = as_ptr(description[8]);
        void* object = nullptr;
        if (target_list == ptr_at(ammo_body.data(), 0xe0)) {
            object = ammo_reserves[static_cast<std::size_t>(type)].data();
        } else {
            for (int index = 0; index < ammo_weapon_count; ++index)
                if (target_list == ptr_at(ammo_weapons[static_cast<std::size_t>(index)].data(), 0xe0))
                    object = ammo_loaded[static_cast<std::size_t>(index)].data();
        }
        CHECK(object != nullptr);
        CHECK(ammo_lists[target_list].empty() || target_list == ptr_at(ammo_body.data(), 0xe0));
        at(object, 0x1c) = type;
        at<float>(object, 0x98) = at<float>(catalog_row(type), 0x58);
        ammo_lists[target_list].push_back(object);
        return pointer(object);
    }
    if (target == unit_target) {
        if (message == 0x413) return pointer(ammo_context.data());
        if (message == 0x23d) {
            ++ammo_grants;
            return native_ammo_grant(ammo_context.data(), 0, 0x23d, value, 0);
        }
        CHECK(message == 0x261);
        return native_ammo_deficit(ammo_context.data(), 0, 0x261, value, 0);
    }
    if (target == dual_target) {
        CHECK(ammo_dual);
        if (message == 0x426) return at(ammo_weapons[0].data(), 0x1c);
        if (message == 0x427 || message == 0x428)
            return pointer(ammo_weapons[static_cast<std::size_t>(message - 0x427)].data());
        CHECK(message == 0x244);
        int result = 0;
        for (auto& object : ammo_weapons) result |= entry_consume_dispatch_113_42e050(object.data());
        return result;
    }
    if (target == fallback_target) {
        if (message == 0x244) return 0;
        if (message == 0x245) return 0xd6;
        CHECK(message == 0x247);
        return 1;
    }
    CHECK(target >= weapon_target && target < weapon_target + ammo_weapon_count);
    auto& object = ammo_weapons[static_cast<std::size_t>(target - weapon_target)];
    if (message == 0x248) return list_has_entries_42e310(object.data());
    if (message == 0x246 || message == 0x247) return 1;
    if (message == 0x245) return first_of_list_i_49b550(at(object.data(), 0x1c));
    CHECK(message == 0x244);
    return entry_consume_dispatch_113_42e050(object.data());
}
void resupply(float budget) {
    at<float>(ammo_supply.data(), 0x36c) = budget;
    CHECK(unit_refill_in_range_46d0d0(ammo_supply.data()) == 1);
}
int active_slot(void* soldier) {
    alignas(4) unsigned char state[0x28]{};
    at(state, 0) = at(soldier, 0x88);
    at(state, 4) = at(soldier, 0x8c);
    CHECK(entry_state_collect_42dc10(ammo_context.data(), state) == 1);
    return entry_flag1_or_minus1_4ab320(state);
}

void check_identical_slots() {
    alignas(4) Object soldier{};
    void* const row = soldier.data();
    void* const actor = ammo_body.data();
    for (bool enhanced : {false, true}) {
        reset(0x80, enhanced);
        const int half = enhanced ? 13 : 7;
        const int full = 2 * half;
        at(row, 0x88) = at(row, 0x8c) = 190;
        add_weapon(190);
        at(ammo_context.data(), 0x20) = 100;
        deploy(190);
        add_weapon(190);
        deploy(190);
        CHECK(reserve(7) == full - 2 && ammo_grants == full);
        check_bars(1.0, 1.0);
        CHECK(active_slot(row) == 0);
        for (int desired : {1, 1, 0, 0, 1}) {
            native_slot_click(actor, row, desired);
            CHECK(selection_mode == 0 && selection_key == 100 + desired);
            CHECK(engine_first_weapon(actor) == ammo_weapons[static_cast<std::size_t>(desired)].data());
            CHECK(active_slot(row) == desired);
        }
        native_slot_toggle(actor, row, active_slot(row));
        CHECK(active_slot(row) == 0 && selection_key == 100);
        native_slot_toggle(actor, row, active_slot(row));
        CHECK(active_slot(row) == 1 && selection_key == 101);
        native_slot_toggle(actor, row, -1);
        CHECK(active_slot(row) == 1 && selection_key == 101);
        CHECK(ammo_grants == full && reserve(7) == full - 2);

        // The second object is now first in the live list. Drain both
        // through real reloads, then check the full deficit and debit once.
        for (int cycle = 0; cycle < half; ++cycle) {
            for (int index : {1, 0}) {
                spend(index, 150);
                if (cycle + 1 < half)
                    CHECK(entry_consume_dispatch_113_42e050(ammo_weapons[static_cast<std::size_t>(index)].data()) != 0);
            }
        }
        CHECK(reserve(7) == 0);
        check_bars(0.0, 0.0);
        CHECK(test_input_dispatch(unit_target, 0x261, 190, 0) == full);
        const int refreshes = ammo_refreshes;
        resupply(50.f * full + 17.f);
        CHECK(reserve(7) == full - 2 && loaded(0) == 150.f && loaded(1) == 150.f);
        CHECK(at<float>(ammo_supply.data(), 0x36c) == 17.f && ammo_refreshes == refreshes + 1);
        CHECK(ammo_grants == 2 * full && active_slot(row) == 1);
        check_bars(1.0, 1.0);
        resupply(1000.f);
        CHECK(ammo_grants == 2 * full && at<float>(ammo_supply.data(), 0x36c) == 1000.f);

        // Resume at the old 50% ceiling. A short drop must not create free
        // stock. Another visit can buy the rest, including partial clips.
        at(ammo_reserves[7].data(), 0x68) = half - 2;
        check_bars(0.5, 0.5);
        CHECK(test_input_dispatch(unit_target, 0x261, 190, 0) == half);
        resupply(50.f);
        CHECK(reserve(7) == half - 1 && at<float>(ammo_supply.data(), 0x36c) == 0.f);
        spend(1, 75);
        spend(0, 75);
        resupply(50.f * half);
        CHECK(at<float>(ammo_supply.data(), 0x36c) == 0.f && reserve(7) == full - 2);
        check_bars(1.0, 1.0);
        native_slot_click(actor, row, 0);
        CHECK(active_slot(row) == 0 && selection_key == 100);

        // After exhaustion the engine can place its fallback item first.
        // The first grant moves a live item ahead of it during supply iteration.
        alignas(4) Object fallback{};
        at(fallback.data(), 0x10) = 102;
        at(fallback.data(), 0x1c) = 0xb9;
        at(fallback.data(), 0xcc) = fallback_target;
        list_push_front(ptr_at(actor, 0xd0), fallback.data());
        at(ammo_reserves[7].data(), 0x68) = 0;
        spend(0, 150);
        spend(1, 150);
        CHECK(active_slot(row) == -1);
        resupply(50.f * full);
        CHECK(reserve(7) == full - 2 && at<float>(ammo_supply.data(), 0x36c) == 0.f);
        check_bars(1.0, 1.0);
        CHECK(active_slot(row) == 0);
        native_slot_click(actor, row, 1);
        CHECK(active_slot(row) == 1 && selection_key == 101);
        list_remove(fallback.data());
    }

    // Same ammunition, different equipment: retain type selection.
    reset();
    add_weapon(190);
    add_weapon(156);
    at(ammo_context.data(), 0x20) = 100;
    at(row, 0x8c) = 156;
    native_slot_click(actor, row, 1);
    CHECK(selection_mode == 1 && selection_key == 156 && active_slot(row) == 1);
    native_slot_click(actor, row, 0);
    CHECK(selection_key == 190 && active_slot(row) == 0);
    at(row, 0x8c) = -1;
    native_slot_click(actor, row, 1);
    CHECK(selection_key == 190);

    // A real twin is a single native item. Do not select either nested child.
    reset(92);
    add_weapon(190);
    add_weapon(190);
    use_dual_wrapper();
    at(row, 0x8c) = 190;
    at(ammo_context.data(), 0x20) = 102;
    native_slot_click(actor, row, 1);
    CHECK(selection_mode == 1 && selection_key == 190 && engine_first_weapon(actor) == ammo_dual_wrapper.data());
}
}

int main() {
    check_identical_slots();
    reset();
    add_weapon(190);
    const auto original_catalog = ammo_catalog;
    CHECK(allowance(190) == 7);
    deploy(190);
    CHECK(ammo_grants == 7 && reserve(7) == 6 && loaded(0) == 150.0f);
    CHECK(std::fabs(ratio(0) - 1.0) < 0.000001);
    CHECK(entry_consume_dispatch_113_42e050(ammo_weapons[0].data()) == 0);
    CHECK(reserve(7) == 6); // An already-loaded gun must not receive another magazine.
    spend(0, 1);
    CHECK(std::fabs(ratio(0) - 1049.0 / 1050.0) < 0.000001);
    check_bars(1049.0 / 1050.0, 0.0);
    resupply(0.0f);
    CHECK(ammo_refreshes == 0 && loaded(0) == 149.0f);
    resupply(0.25f);
    CHECK(loaded(0) == 149.0f && at<float>(ammo_supply.data(), 0x36c) == 0.25f);
    resupply(50.0f / 150.0f); // Exactly the remaining cost of a single round.
    CHECK(ammo_grants == 7 && loaded(0) == 150.0f && at<float>(ammo_supply.data(), 0x36c) == 0.0f);
    check_bars(1.0, 0.0);
    spend(0, 1);
    CHECK(unit_refill_in_range_46d0d0(ammo_supply.data()) == 1);
    CHECK(loaded(0) == 149.f && ammo_refreshes == 1); // No replenishment from an exhausted drop.
    // The engine removes an exhausted loaded child. The real reload helper
    // spends exactly one unchanged magazine from the enlarged reserve.
    spend(0, 149);
    check_bars(6.0 / 7.0, 0.0);
    CHECK(entry_consume_dispatch_113_42e050(ammo_weapons[0].data()) != 0);
    CHECK(reserve(7) == 5 && loaded(0) == 150.0f);
    check_bars(6.0 / 7.0, 0.0);
    CHECK(test_input_dispatch(unit_target, 0x261, 190, 0) == 1);
    resupply(50.0f);
    CHECK(reserve(7) == 6 && at<float>(ammo_supply.data(), 0x36c) == 0.0f);
    resupply(500.0f);
    CHECK(reserve(7) == 6 && at<float>(ammo_supply.data(), 0x36c) == 500.0f);
    CHECK(loaded(0) == 150.0f && ammo_refreshes == 2);
    check_bars(1.0, 0.0);
    at(ammo_reserves[7].data(), 0x68) = 7; // A surplus in a previous save is preserved.
    check_bars(1.0, 0.0);
    resupply(500.0f);
    CHECK(reserve(7) == 7 && at<float>(ammo_supply.data(), 0x36c) == 500.0f);
    CHECK(ammo_refreshes == 2 && ammo_grants == 8);
    CHECK(ammo_catalog == original_catalog);

    // A resumed state keeps spent reserve and a partly used magazine. Capacity
    // queries and HUD refreshes never refill or repeatedly multiply that state.
    at(ammo_reserves[7].data(), 0x68) = 2;
    at<float>(ammo_loaded[0].data(), 0x98) = 37.0f;
    const auto saved_body = ammo_body;
    const auto saved_context = ammo_context;
    const auto saved_reserve = ammo_reserves[7];
    const auto saved_loaded = ammo_loaded[0];
    for (int repeat = 0; repeat < 100; ++repeat) {
        CHECK(allowance(190) == 7);
        CHECK(std::fabs(ratio(0) - 337.0 / 1050.0) < 0.000001);
    }
    CHECK(ammo_body == saved_body && ammo_context == saved_context);
    CHECK(ammo_reserves[7] == saved_reserve && ammo_loaded[0] == saved_loaded);
    CHECK(ammo_catalog == original_catalog);
    resupply(250.f);
    CHECK(reserve(7) == 6 && loaded(0) == 150.f && ammo_grants == 12);
    CHECK(std::fabs(at<float>(ammo_supply.data(), 0x36c) - (50.f - 113.f / 3.f)) < 0.00001f);
    check_bars(1.0, 0.0);

    // Each original suit class keeps its native enhanced/ordinary selection.
    for (int suit = 92; suit <= 109; ++suit) {
        reset(suit);
        const bool enhanced = ((suit - 92) % 6) < 4;
        CHECK(allowance(190) == (enhanced ? 13 : 7));
        CHECK(allowance(160) == (enhanced ? 10 : 5));
        CHECK(allowance(172) == 7 && allowance(192) == 1 && allowance(197) == 3);
    }
    reset(0x80, true);
    CHECK(allowance(190) == 13 && allowance(160) == 10);
    // Harness mode does not stack a second multiplier on powered armor.
    reset(94, true);
    CHECK(allowance(190) == 13);
    for (int engineer : {116, 117}) {
        reset(engineer);
        CHECK(allowance(190) == 13);
    }

    // Two different weapons keep separate reserves, prices, and allowances.
    reset(0x80, true);
    add_weapon(190);
    add_weapon(160);
    deploy(190);
    deploy(160);
    CHECK(reserve(7) == 12 && reserve(2) == 9);
    CHECK(loaded(0) == 150.0f && loaded(1) == 2.0f);
    spend(0, 150);
    spend(1, 1);
    check_bars(12.0 / 13.0, 19.0 / 20.0);
    CHECK(test_input_dispatch(unit_target, 0x261, 190, 0) == 1);
    CHECK(test_input_dispatch(unit_target, 0x261, 160, 0) == 0);
    resupply(150.0f);
    CHECK(reserve(7) == 12 && reserve(2) == 9 && loaded(0) == 150.0f && loaded(1) == 2.0f);
    CHECK(at<float>(ammo_supply.data(), 0x36c) == 75.0f);
    check_bars(1.0, 1.0);
    resupply(150.0f);
    CHECK(at<float>(ammo_supply.data(), 0x36c) == 150.0f);

    // Two weapons using the same ammunition share the sum of their allowances.
    reset(0x80, true);
    add_weapon(190);
    add_weapon(156);
    deploy(190);
    deploy(156);
    CHECK(reserve(7) == 24 && loaded(0) == 150.0f && loaded(1) == 150.0f);
    check_bars(1.0, 1.0);
    spend(1, 75);
    check_bars(3825.0 / 3900.0, 3825.0 / 3900.0);
    spend(1, 75);
    spend(0, 150);
    CHECK(test_input_dispatch(unit_target, 0x261, 190, 0) == 2);
    resupply(150.0f);
    CHECK(reserve(7) == 24 && at<float>(ammo_supply.data(), 0x36c) == 50.0f);
    CHECK(ammo_refreshes == 1); // The second gun cannot buy the same deficit twice.
    check_bars(1.0, 1.0);
    at(ammo_reserves[7].data(), 0x68) = 0;
    spend(0, 150);
    check_bars(0.0, 1.0 / 26.0); // No available round in the primary slot.

    reset();
    setup_type(156, 4, 8, 7, 150.0f);
    add_weapon(190);
    add_weapon(156);
    deploy(190);
    deploy(156);
    CHECK(allowance(190) == 7 && allowance(156) == 5);
    spend(0, 150);
    check_bars(11.0 / 12.0, 11.0 / 12.0);
    spend(1, 75);
    resupply(75.f);
    CHECK(reserve(7) == 10 && loaded(0) == 150.f && loaded(1) == 150.f);
    CHECK(ammo_refreshes == 1 && at<float>(ammo_supply.data(), 0x36c) == 0.f);
    check_bars(1.0, 1.0);

    // First-class powered suits use the original twin-gun wrapper. One native
    // grant supplies both guns; deficit division and supply cost stay native.
    reset(92);
    add_weapon(190);
    add_weapon(190);
    use_dual_wrapper();
    CHECK(allowance(0xc2) == 13);
    deploy(0xc2);
    CHECK(ammo_grants == 13 && reserve(7) == 24);
    CHECK(loaded(0) == 150.0f && loaded(1) == 150.0f);
    check_bars(1.0, 1.0);
    CHECK(test_input_dispatch(unit_target, 0x261, 190, 0) == 0);
    spend(0, 1);
    check_bars(3899.0 / 3900.0, 3899.0 / 3900.0);
    spend(0, 149);
    CHECK(test_input_dispatch(unit_target, 0x261, 190, 0) == 0); // Paired grant only.
    resupply(24.f);
    CHECK(loaded(0) == 0.f && reserve(7) == 24 && at<float>(ammo_supply.data(), 0x36c) == 24.f);
    resupply(25.f);
    CHECK(loaded(0) == 150.f && reserve(7) == 24 && at<float>(ammo_supply.data(), 0x36c) == 0.f);
    check_bars(1.0, 1.0);
    spend(0, 75);
    spend(1, 75);
    resupply(25.f);
    CHECK(loaded(0) == 150.f && loaded(1) == 150.f && reserve(7) == 24);
    CHECK(ammo_grants == 13 && at<float>(ammo_supply.data(), 0x36c) == 0.f);
    spend(0, 150);
    spend(1, 150);
    CHECK(test_input_dispatch(unit_target, 0x261, 190, 0) == 1);
    resupply(100.0f);
    CHECK(reserve(7) == 24 && at<float>(ammo_supply.data(), 0x36c) == 50.0f);
    resupply(100.0f);
    CHECK(reserve(7) == 24 && at<float>(ammo_supply.data(), 0x36c) == 100.0f);
    at(ammo_reserves[7].data(), 0x68) = 11;
    check_bars(0.5, 0.5);
    resupply(325.f);
    CHECK(reserve(7) == 24 && at<float>(ammo_supply.data(), 0x36c) == 0.f);
    check_bars(1.0, 1.0);
    at(ammo_reserves[7].data(), 0x68) = 0;
    spend(0, 150);
    check_bars(1.0 / 26.0, 1.0 / 26.0);
    spend(1, 150);
    check_bars(0.0, 0.0);
    resupply(650.f);
    CHECK(reserve(7) == 24 && loaded(0) == 150.f && loaded(1) == 150.f);
    CHECK(at<float>(ammo_supply.data(), 0x36c) == 0.f);
    check_bars(1.0, 1.0);

    // Installed custom clip counts remain the source of truth; no fixed game
    // data is baked into the implementation or written back to the catalog.
    reset();
    setup_type(190, 20, 40, 7, 150.0f);
    CHECK(allowance(190) == 26);
    at(ammo_context.data(), 0x2c) = 8;
    CHECK(allowance(190) == 52);
    at(catalog_row(190), 0x2c) = 0; // Preserve native fallback, then round it once.
    CHECK(allowance(190) == 13);
    at(catalog_row(190), 0x2c) = -1;
    CHECK(allowance(190) == 13);
    at<float>(catalog_row(7), 0x58) = -1.0f; // Native unlimited ammunition sentinel.
    CHECK(allowance(190) == 10);
    setup_type(180, 5, 10, 7, 150.0f, 0xe8020008u); // Enemy weapon.
    CHECK(allowance(180) == 10);
    setup_type(195, 5, 10, 7, 150.0f, 0x82010029u); // Device with weapon bit set.
    CHECK(allowance(195) == 10);
    setup_type(203, 5, 10, 7, 150.0f, 0x80010021u); // Harness/charges.
    CHECK(allowance(203) == 10);
    setup_type(174, 5, 10, -1, 0.0f); // Weapon without a magazine child.
    CHECK(allowance(174) == 10);
    CHECK(allowance(0xc2) == 0); // Missing dual wrapper never invents ammunition.
    CHECK(allowance(-1) == 0 && allowance(214) == 0);
    CHECK(mode_value_42e260(nullptr, 190, 0x80) == 0);
    std::printf("Native ammunition: %d checks passed\n", checks);
    return 0;
}
