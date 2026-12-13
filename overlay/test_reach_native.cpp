// Win32 integration fixture. All distance decisions come from the applied
// text_42.cpp and text_49.cpp. The game, scene geometry and original data are not required.
#include "fw_command.h"
#include "fw_engineer.h"
#include "fw_reach.h"
#include "fw_supply_radius.h"
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <type_traits>

static_assert(sizeof(void*) == 4);
namespace {
void check(bool value, int line) {
    if (!value) {
        std::fprintf(stderr, "Native reach check failed at line %d\n", line);
        std::exit(1);
    }
}
#define CHECK(value) check((value), __LINE__)
template<class T = int> T& at(void* p, int off) {
    return *reinterpret_cast<T*>(static_cast<uint8_t*>(p) + off);
}
void* as_ptr(int v) { return reinterpret_cast<void*>(static_cast<intptr_t>(v)); }
int address_of(void* p) { return reinterpret_cast<int>(p); }

using Object = std::array<uint8_t, 0x300>;
alignas(4) Object fixture_controller{}, fixture_soldier{}, fixture_body{}, fixture_brain{}, fixture_left{}, fixture_right{}, fixture_mount{}, fixture_other{}, fixture_target{}, fixture_team{};
alignas(4) Object fixture_leader{}, fixture_leader_body{};
alignas(4) std::array<uint8_t, fw031::platoon::allocation_size> fixture_roster{};
uint8_t* fixture_neighbours[] = {fixture_target.data()};
void* fixture_selected = nullptr;
void* fixture_registered = nullptr;
float fixture_visibility = 1.f;
bool fixture_clear_line = true;
constexpr float g_volume_min = 0.f, g_float_one = 1.f;
constexpr float fw_supply_margin = 4.5f;
constexpr float g_float_55c358 = 1.f; // Synthetic approach margin.
constexpr int actor_id = 17, actor_endpoint = 11, mount_endpoint = 12, target_endpoint = 13;
constexpr int leader_id = 18, leader_endpoint = 14;
int fixture_roll = 1, fixture_draws = 0, fixture_hits = 0, fixture_misses = 0;

template<class T = int> T& at(int p, int off) { return at<T>(as_ptr(p), off); }
float observed_grid = 0.f;
int fixture_restores = 0;
int fixture_unexpected_messages = 0;
void grid_visit_cells_4a6e40(int callback, int* context, int, int actor, int position,
                            int radius, int, int) {
    CHECK(callback == 0x497ac0 && actor == address_of(fixture_body.data()));
    CHECK(position == actor + 0x20 && context[0] == actor && context[3] == 0);
    observed_grid = std::bit_cast<float>(radius);
    CHECK(observed_grid == at<float>(actor, 0x88));
    context[3] = 1;
}
void* __cdecl get_controller() { return fixture_controller.data(); }
void* __cdecl lookup_actor(int id) {
    if (id == leader_id) return fixture_leader_body.data();
    return id == actor_id ? fixture_registered : nullptr;
}
void* list_first(void* list) {
    if (list == fixture_body.data()+0xd0) return fixture_selected;
    if (list == fixture_left.data()+0xe0 || list == fixture_right.data()+0xe0 || list == fixture_other.data()+0xe0)
        return fixture_target.data();
    return nullptr;
}
uint8_t* obj_of(void* p) { return at<uint8_t*>(p, 0); }
uint8_t* unit_of_p(void* p) { return obj_of(p); }
int global_5b7ec4_get() { return 1; }
int input_dispatch(int endpoint, int msg, void* data, void*) {
    if (endpoint == mount_endpoint) {
        if (msg == 0x426) return at<int>(fixture_left.data(), 0x1c);
        if (msg == 0x427) return address_of(fixture_left.data());
        if (msg == 0x428) return address_of(fixture_right.data());
    }
    if (endpoint == 1 && msg == 0x123) return address_of(fixture_team.data());
    if (endpoint == target_endpoint && msg == 0x250) return address_of(&fixture_visibility);
    if (endpoint == target_endpoint && msg == 0x21c) return 0;
    if ((endpoint == actor_endpoint || endpoint == leader_endpoint) && msg == 0x235) {
        const auto* report = static_cast<const uint32_t*>(data);
        CHECK(report && report[6] + report[7] == 1u);
        if (report[6]) ++fixture_hits;
        if (report[7]) ++fixture_misses;
        return 0;
    }
    ++fixture_unexpected_messages;
    return 0;
}
int crt_rand_54e0bf() { ++fixture_draws; return fixture_roll - 1; }
int fn_4a6340(const float*, float*, const float*, const float*, int, void*) { return fixture_clear_line ? 1 : 0; }
int field1c_not_10_1b(void*) { return 1; }
int is_33_36_or_39_3b_4a5730(int) { return 0; }
int cmd_allowed_for_type_429d40(int, int, void*) { return 1; }
void list_select_entry_423930(void* unit, int slot, int mode) {
    CHECK(unit == fixture_brain.data() && slot == 2 && mode == 0);
    ++fixture_restores;
}
void locator_pos_dir_get_423de0(void*, uint32_t* pos, uint32_t*) { std::memset(pos, 0, 12); }
void locator_find_or_default_42d480(void*, int, int*, uint32_t*, void*) {}
void locator_resolve_checked_42d5d0(void* obj, int*, uint32_t* dst, void*) {
    CHECK(obj == fixture_target.data());
    std::memcpy(dst, fixture_target.data()+0x20, 12);
}
} // namespace

namespace re {
void log(const char*, ...) {}
template<class F> F* orig(unsigned address) {
    if constexpr (std::is_same_v<F, void* __cdecl()>) {
        CHECK(address == 0x4efff0);
        return &get_controller;
    } else {
        CHECK(address == 0x49ad60);
        return &lookup_actor;
    }
}
}
namespace fw031 {
struct TestRuntime { Rules rules; };
TestRuntime& runtime() { static TestRuntime state; return state; }
bool enabled() { return runtime().rules.enabled; }
}

#include "fw_reach_native_extract.h"

namespace {
void setup(int type, bool dual, bool active) {
    fw031::runtime().rules = fw031::Rules{};
    fw031::runtime().rules.enabled = active;
    fixture_roster.fill(0);
    fixture_leader.fill(0);
    fixture_leader_body.fill(0);
    for (auto* object : {&fixture_controller, &fixture_soldier, &fixture_body, &fixture_brain, &fixture_left, &fixture_right, &fixture_mount, &fixture_other, &fixture_target, &fixture_team})
        object->fill(0);
    fixture_selected = dual ? fixture_mount.data() : fixture_left.data();
    fixture_registered = fixture_body.data();
    fixture_visibility = 1.f;
    fixture_clear_line = true;
    at<void*>(fixture_controller.data(), 0x94) = fixture_roster.data();
    at<void*>(fixture_roster.data(), fw031::platoon::active_offset) = fixture_soldier.data();
    fixture_soldier[0] = 'A';
    fw031::equipment::clear_loadout(fixture_soldier.data());
    at<int>(fixture_soldier.data(), 0x40) = actor_id;
    at<int>(fixture_soldier.data(), 0x48) = 122;
    at<int>(fixture_soldier.data(), 0x4c) = at<int>(fixture_soldier.data(), 0x50) = -1;
    at<int>(fixture_soldier.data(), 0x88) = type;
    if (dual) at<int>(fixture_soldier.data(), 0x8c) = type;
    at<uint8_t*>(fixture_brain.data(), 0) = fixture_body.data();
    at<int>(fixture_brain.data(), 0x64) = 3;
    at<int>(fixture_body.data(), 0x10) = actor_id;
    at<int>(fixture_body.data(), 0x1c) = 122;
    at<int>(fixture_body.data(), 0xcc) = actor_endpoint;
    at<float>(fixture_body.data(), 0x84) = 100.f;
    at<float>(fixture_body.data(), 0x88) = 100.f;
    at<uint8_t**>(fixture_body.data(), 0xf0) = fixture_neighbours;
    at<int>(fixture_body.data(), 0xf4) = 1;
    at<int>(fixture_target.data(), 0x10) = 77;
    at<int>(fixture_target.data(), 0xcc) = target_endpoint;
    at<int>(fixture_target.data(), 0x1c) = 16;
    at<int>(fixture_target.data(), 0x14) = at<int>(fixture_team.data(), 0x18) = 2;
    at<int>(fixture_mount.data(), 0x1c) = 194;
    at<int>(fixture_mount.data(), 0xcc) = mount_endpoint;
    at<void*>(fixture_mount.data(), 0xf8) = fixture_body.data();
    at<float>(fixture_mount.data(), 0x88) = 100.f;
    for (auto* item : {&fixture_left, &fixture_right, &fixture_other}) {
        at<int>(item->data(), 0x1c) = type;
        at<void*>(item->data(), 0xf8) = dual ? fixture_mount.data() : fixture_body.data();
        at<float>(item->data(), 0x88) = 100.f;
    }
}
int attack(void* item, float distance, void* hint, float accuracy = 50.f) {
    const float dir[] = {1.f, 0.f, 0.f};
    int category = 0;
    void* found = nullptr;
    return attack_check_flags_42d650(distance, dir, item, &category, &found, dir, dir, dir, 77,
                                     2.f, 1.f, 0.9f, 1.5f, accuracy, hint);
}
void verify_gates(float limit, bool dual) {
    fixture_visibility = 1.f;
    int count = 8;
    observed_grid = 0.f;
    CHECK(grid_visit_cells_497a60(address_of(fixture_team.data()),address_of(fixture_body.data()),0,&count)==1);
    CHECK(count==1 && std::fabs(observed_grid-limit)<0.001f);
    CHECK(at<float>(fixture_body.data(),0x88)==100.f);
    float point[] = {limit - 0.05f, 0.f, 0.f};
    CHECK(range_flag_update_4235f0(fixture_brain.data(), point, 0, 0, 0, 0) == 1);
    CHECK((at<uint32_t>(fixture_brain.data(), 0x28) & 0x1000000u) != 0);
    point[0] = limit + 0.05f;
    CHECK(range_flag_update_4235f0(fixture_brain.data(), point, 0, 0, 0, 0) == 0);
    CHECK((at<uint32_t>(fixture_brain.data(), 0x28) & 0x1000000u) == 0);
    for (auto* item : {&fixture_left, &fixture_right}) {
        if (!dual && item == &fixture_right) continue;
        CHECK(attack(item->data(), limit - 0.05f, fixture_body.data()) == 0);
        CHECK(attack(item->data(), limit + 0.05f, fixture_body.data()) == 4);
        CHECK(attack(item->data(), limit - 0.05f, nullptr) == 0);
        CHECK(attack(item->data(), 1.f, fixture_body.data()) == 2);
        fixture_clear_line = false;
        CHECK(attack(item->data(), 90.f, fixture_body.data()) == 8);
        fixture_clear_line = true;
        CHECK(at<float>(item->data(), 0x88) == 100.f);
    }
    // Same type and owner link, but this object is not selected.
    CHECK(attack(fixture_other.data(), 110.f, fixture_body.data()) == 4);
    // A changed target must restore a temporary selection exactly once.
    fixture_restores = 0;
    at<int>(fixture_brain.data(), 0x24) = 2;
    at<uint32_t>(fixture_brain.data(), 0x2c) |= 0x100u;
    float distance2 = 0.f;
    int flag = -1;
    at<float>(fixture_target.data(), 0x20) = limit - g_float_55c358 - 0.05f;
    CHECK(target_find_nearest_423260(fixture_brain.data(), &distance2, &flag) == address_of(fixture_target.data()));
    CHECK(flag == 1);
    CHECK(fixture_restores == 1 && (at<uint32_t>(fixture_brain.data(), 0x2c) & 0x100u) == 0);
    at<float>(fixture_target.data(), 0x20) = limit - g_float_55c358 + 0.05f;
    CHECK(target_find_nearest_423260(fixture_brain.data(), nullptr, &flag) == address_of(fixture_target.data()));
    CHECK(flag == 0);
    at<float>(fixture_target.data(), 0x20) = limit + 0.05f;
    CHECK(target_find_nearest_423260(fixture_brain.data(), nullptr, &flag) == 0);
    fixture_visibility = 0.5f;
    at<float>(fixture_target.data(), 0x20) = 95.f;
    CHECK(target_find_nearest_423260(fixture_brain.data(), nullptr, &flag) == 0);
    CHECK(at<float>(fixture_body.data(), 0x88) == 100.f);
    CHECK(fixture_restores == 1 && fixture_unexpected_messages == 0);
}

// Drive all 100 native outcomes. Check flags, RNG consumption and the
// dispatched 0x235 result, without recomputing the policy under test.
void verify_rolls(void* item, void* hint, float accuracy, int expected_hits) {
    const int draws = fixture_draws, hits = fixture_hits, misses = fixture_misses;
    for (fixture_roll = 1; fixture_roll <= 100; ++fixture_roll) {
        const int flags = attack(item, 90.f, hint, accuracy);
        CHECK(flags == (fixture_roll <= expected_hits ? 0 : 0x80));
    }
    fixture_roll = 1;
    CHECK(fixture_draws - draws == 100);
    CHECK(fixture_hits - hits == (hint ? expected_hits : 0));
    CHECK(fixture_misses - misses == (hint ? 100 - expected_hits : 0));
    CHECK(fixture_unexpected_messages == 0);
}

void check_command(bool dual, float range, int hits) {
    const auto member = fixture_soldier, leader = fixture_leader;
    const auto body = fixture_body, officer = fixture_leader_body;
    verify_gates(range, dual);
    for (auto* item : {&fixture_left, &fixture_right}) {
        if (!dual && item == &fixture_right) continue;
        // Native accuracy 10.75 truncates to 10 before the +40 threshold.
        verify_rolls(item->data(), fixture_body.data(), 10.75f, hits);
        verify_rolls(item->data(), nullptr, 10.75f, hits);
    }
    CHECK(fixture_soldier == member && fixture_leader == leader);
    CHECK(fixture_body == body && fixture_leader_body == officer);
}

void set_deployed(int index, void* soldier) {
    using namespace fw031::platoon;
    at<void*>(fixture_roster.data(), slot_offset(deployed_slot(index))) = soldier;
}

void verify_live_command(bool dual) {
    namespace modules = fw031::modules;
    namespace platoon = fw031::platoon;
    setup(156, dual, true);
    if (dual) {
        at<int>(fixture_soldier.data(), 0x48) = 92;
        at<int>(fixture_body.data(), 0x1c) = 92;
    }
    void* const leader = fixture_leader.data();
    void* const officer = fixture_leader_body.data();
    void* const member = fixture_soldier.data();
    void* const item = fixture_left.data();
    set_deployed(0, leader);
    set_deployed(1, member);
    fixture_leader[0] = 'L';
    fw031::equipment::clear_loadout(leader);
    at<int>(leader, 0x40) = leader_id;
    at<int>(leader, 0x48) = 122;
    at<int>(leader, 0x4c) = at<int>(leader, 0x50) = -1;
    at<int>(officer, 0x10) = leader_id;
    at<int>(officer, 0x1c) = 122;
    at<int>(officer, 0xcc) = leader_endpoint;
    at<float>(officer, 0x84) = 100.f;
    at<float>(officer, 0x20) = 30.f;
    at<int>(leader, 0x54) = 2;
    at<int>(leader, 0x7c) = 20000; // XP alone cannot bypass the rank family.
    check_command(dual, 130.f, 50);
    at<int>(leader, 0x54) = 3;
    at<int>(leader, 0x7c) = 3500;
    check_command(dual, 130.f, 53); // 50 * 1.05 = 52.5, rounded up.
    verify_rolls(item, fixture_body.data(), -9.75f, 33); // 31 * 1.05 -> 33.
    at<int>(leader, 0x7c) = 4000;
    check_command(dual, 130.f, 55);
    at<int>(leader, 0x7c) = 5000;
    check_command(dual, 130.f, 58);
    at<int>(leader, 0x7c) = 5500;
    check_command(dual, 143.f, 60);
    at<float>(officer, 0x28) = 0.1f; // Just outside radius 30 in three dimensions.
    check_command(dual, 130.f, 50);
    at<float>(officer, 0x28) = 0.f;
    at<float>(officer, 0x20) = 45.f;
    at<int>(fixture_roster.data(), platoon::upgrade_offset + 206 * 4) = 1;
    at<unsigned>(fixture_roster.data(), platoon::modules_offset) =
        modules::bit(modules::Kind::mobility) | modules::bit(modules::Kind::uplink);
    check_command(dual, 130.f, 50); // Research by itself does not equip the leader.
    CHECK(modules::assign(fixture_roster.data(), leader, 0, modules::Kind::uplink));
    check_command(dual, 149.5f, 65);
    at<float>(officer, 0x20) = 45.01f;
    check_command(dual, 130.f, 50);
    at<float>(officer, 0x20) = 45.f;
    // Leader I/II/III alter the relative probability at 1/3/5 victories.
    auto& progress = at<uint32_t>(leader, fw031::doctrine::offset);
    for (int hits : {66, 66, 67, 67, 68}) {
        progress = fw031::doctrine::increment(progress, fw031::doctrine::Role::leader);
        check_command(dual, 149.5f, hits);
    }
    const auto plan = fw031::command::preview(fw031::runtime().rules, fixture_roster.data(), member);
    CHECK(!plan.issuing && plan.squad == 0 && plan.grade == 9 && plan.tier == 3 && plan.uplink);
    CHECK(plan.bonus.accuracy == 36 && plan.bonus.range == 15);
    verify_rolls(item, officer, 10.f, 68); // A different notification recipient is not the owner.
    verify_rolls(item, fixture_body.data(), 50.f, 100);
    verify_rolls(item, fixture_body.data(), -40.f, 0);
    verify_rolls(fixture_other.data(), fixture_body.data(), 10.f, 50);
    // Independent stabilization stacks once, including the 75.5 -> 76 tie.
    namespace arsenal = fw031::arsenal;
    at<int>(fixture_roster.data(), platoon::upgrade_offset + 204 * 4) = 1;
    at<unsigned>(fixture_roster.data(), platoon::arsenal_offset) =
        arsenal::bit(arsenal::Upgrade::targeting) | arsenal::bit(arsenal::Upgrade::stabilization);
    check_command(dual, 149.5f, 76);
    at<unsigned>(fixture_roster.data(), platoon::arsenal_offset) = 0;
    // A planning effect cannot keep a departed leader active in the simulation.
    at<int>(leader, 0x44) = 1; // Extracted, with the old actor still registered.
    check_command(dual, 130.f, 50);
    at<int>(leader, 0x44) = 0;
    at<float>(officer, 0x20) = (std::numeric_limits<float>::quiet_NaN)();
    check_command(dual, 130.f, 50);
    at<float>(officer, 0x20) = 45.f;
    at<float>(officer, 0x84) = 0.f;
    check_command(dual, 130.f, 50);
    at<float>(officer, 0x84) = 100.f;
    at<int>(officer, 0xcc) = 0;
    check_command(dual, 130.f, 50);
    at<int>(officer, 0xcc) = leader_endpoint;
    at<int>(officer, 0x10) = leader_id + 1;
    check_command(dual, 130.f, 50);
    at<int>(officer, 0x10) = leader_id;
    at<int>(leader, 0x44) = 2;
    check_command(dual, 130.f, 50);
    at<int>(leader, 0x44) = 0;
    at<float>(fixture_body.data(), 0x84) = 0.f;
    check_command(dual, 130.f, 50);
    at<float>(fixture_body.data(), 0x84) = 100.f;
    set_deployed(1, nullptr);
    set_deployed(7, member);
    check_command(dual, 130.f, 50); // Different squad at the same position.
    set_deployed(7, nullptr);
    if (!dual) {
        at<int>(member, 0x48) = at<int>(fixture_body.data(), 0x1c) = 120;
        set_deployed(24, member); // First squad's attached specialist.
        check_command(false, 149.5f, 68);
        set_deployed(24, nullptr);
        at<int>(member, 0x48) = at<int>(fixture_body.data(), 0x1c) = 122;
    }
    set_deployed(1, member);
    check_command(dual, 149.5f, 68);
    fw031::runtime().rules.enabled = false;
    check_command(dual, 100.f, 50);
    fw031::runtime().rules.enabled = true;
    set_deployed(1, nullptr);
    set_deployed(0, member);
    at<int>(member, 0x54) = 3;
    at<int>(member, 0x7c) = 5500;
    check_command(dual, 165.1f, 50); // Personal grade range only. No self-command.
}
}

namespace {
void verify_drop_grid() {
    setup(156, false, true);
    alignas(4) std::array<uint8_t, 214 * 0x9c> catalog{};
    void* const actor = fixture_body.data();
    void* const world = fixture_team.data();
    at<void*>(world, 0xa0) = catalog.data();
    // Deliberately use a catalog ID different from the callback class.
    at<int>(catalog.data(), 37 * 0x9c + 0x98) = 0xbe;
    auto query = [&](int type, float sight, float expected) {
        at<int>(actor, 0x1c) = type;
        at<float>(actor, 0x88) = sight;
        at<float>(actor, 0xa4) = .5f;
        int count = 8;
        CHECK(grid_visit_cells_497a60(address_of(world), address_of(actor), 0, &count) == 1);
        CHECK(count == 1 && observed_grid == expected);
        CHECK(at<float>(actor, 0x88) == sight && at<float>(actor, 0xa4) == .5f);
    };
    query(37, 0.f, 10.f);
    query(37, -1.f, -1.f);
    query(37, 4.f, 10.f);
    query(37, 30.f, 30.f);
    query(0xbe, 4.f, 4.f);
    query(-1, 4.f, 4.f);
    query(214, 4.f, 4.f);
    query(122, 0.f, 0.f);
    query(122, 4.f, 130.f);
    at<void*>(world, 0xa0) = nullptr;
    query(37, 4.f, 4.f);
}
} // namespace

int main() {
    verify_drop_grid();
    int variants = 0;
    for (int type = 143; type <= 200; ++type) {
        if (!fw031::reach::ranged(type)) continue;
        ++variants;
        for (bool dual : {false, true}) {
            setup(type, dual, false);
            verify_gates(100.f, dual);
            setup(type, dual, true);
            verify_gates(type > 157 ? 125.f : 130.f, dual);
            CHECK(fw_contact_radius(fixture_body.data(), 200.f) == 200.f);
            if (dual) {
                at<void*>(fixture_left.data(), 0xf8) = fixture_body.data();
                CHECK(attack(fixture_left.data(), 110.f, fixture_body.data()) == 4);
                CHECK(attack(fixture_right.data(), 110.f, fixture_body.data()) == 0);
                at<void*>(fixture_left.data(), 0xf8) = fixture_mount.data();
                at<void*>(fixture_mount.data(), 0xf8) = fixture_other.data();
                CHECK(attack(fixture_right.data(), 110.f, fixture_body.data()) == 4);
                at<void*>(fixture_mount.data(), 0xf8) = fixture_body.data();
            }
            fixture_selected = fixture_other.data();
            CHECK(attack(fixture_left.data(), 110.f, fixture_body.data()) == 4);
            fixture_selected = dual ? fixture_mount.data() : fixture_left.data();
            at<int>(fixture_soldier.data(), 0x44) = 2;
            CHECK(fw_contact_radius(fixture_body.data(), 100.f) == 100.f);
            CHECK(attack(fixture_left.data(), 110.f, fixture_body.data()) == 4);
            at<int>(fixture_soldier.data(), 0x44) = 0;
            fixture_registered = nullptr;
            CHECK(attack(fixture_left.data(), 110.f, fixture_body.data()) == 4);
            CHECK(fw_range_for_owner(fixture_body.data(), fixture_selected, 100.f) == 100.f);
        }
    }
    CHECK(variants == 28);
    setup(156, false, true);
    at<int>(fixture_soldier.data(), 0x54) = 3;
    at<int>(fixture_soldier.data(), 0x7c) = 3500;
    verify_gates(149.5f, false); // 100 * 1.15 (Sergeant) * 1.30.
    verify_live_command(false);
    verify_live_command(true);
    std::printf("Native reach: 28 variants, direct and twin, command, Uplink, qualification and %d native rolls passed\n",
                fixture_draws);
    return 0;
}
