// Win32 integration: exact current native ammunition functions, upgrade
// purchase functions, stat aggregation and armour damage. Engine boundaries
// are fixtures; no original executable, campaign file or artwork is required.
#include "fw_harness_upgrade_runtime.h"
#include "fw_career_rules.h"
#include "fw_career_extra.h"

void* __cdecl test_harness_mission_controller();
void* __cdecl test_harness_lookup_actor(int id);
namespace fw031 { inline bool enabled(); }
#include "fw_harness_upgrade_ammo_fixture.h"

namespace fw031 {
struct HarnessCareerFixture { Rules rules; };
inline HarnessCareerFixture& runtime() { static HarnessCareerFixture value; return value; }
inline bool enabled() { return runtime().rules.enabled; }
template<class T> T& field(void* value, int offset) {
    return *reinterpret_cast<T*>(static_cast<unsigned char*>(value) + offset);
}
inline uint32_t word(void* soldier) { return soldier ? field<uint32_t>(soldier, 0xb8) : 0u; }
}

namespace {
namespace harness = fw031::harness_upgrade;
alignas(4) std::array<unsigned char, fw031::platoon::allocation_size> harness_platoon{};
alignas(4) std::array<unsigned char, fw031::equipment::allocation_size> harness_soldier{};
alignas(4) std::array<unsigned char, 0x100> harness_mission_controller{};
bool harness_active = false;
bool harness_lookup_matches = true;
bool harness_cheat = false;
int harness_device_attachments = 0;
std::vector<int> harness_deployment_messages;
constexpr float g_float_one = 1.0f;
std::array<std::array<int, 3>, 14> harness_native_upgrades{{
    {{156, 157, 55}}, {{158, 159, 47}}, {{160, 161, 46}}, {{165, 166, 63}},
    {{167, 168, 42}}, {{170, 171, 58}}, {{172, 173, 99}}, {{176, 177, 75}},
    {{178, 179, 45}}, {{188, 189, 50}}, {{190, 191, 38}}, {{204, 205, 35}},
    {{206, 207, 32}}, {{208, 209, 35}}
}};
int __cdecl table_58cd38_get4(int option) { CHECK(option == 3); return harness_cheat ? 1 : 0; }
const char* str_at(int) { return "deployment fixture"; }
uint8_t* __cdecl send_11b_49adc0() { return ammo_party.data(); }
uint8_t* __cdecl dispatch_113_49ade0(const int* description, int extra) {
    CHECK(extra == 0 && description[0] == at(ammo_body.data(), 0x1c));
    CHECK(at(ammo_context.data(), 0x2c) == 0); // Native unit_ai_init starts with no harness flag.
    return ammo_body.data();
}
int __cdecl harness_deployment_dispatch(int target, int message, int value, int extra);
}

void* __cdecl test_harness_mission_controller() {
    return harness_active ? harness_mission_controller.data() : nullptr;
}
void* __cdecl test_harness_lookup_actor(int id) {
    return harness_active && harness_lookup_matches && id == at(ammo_body.data(), 0x10)
        ? ammo_body.data() : nullptr;
}

#include "fw_harness_upgrade_stats_extract.h"

namespace {
int __cdecl harness_deployment_dispatch(int target, int message, int value, int extra) {
    harness_deployment_messages.push_back(message);
    if (target == manager_target) {
        CHECK(message == 0x11e || message == 0x11f);
        if (message == 0x11f) {
            CHECK(at(harness_soldier.data(), 0x40) == 10);
            CHECK(value == pointer(ammo_body.data()) && extra == at(ammo_body.data(), 0x14));
        } else {
            CHECK(value == 0 && extra == 0);
        }
        return 1;
    }
    CHECK(extra == 0);
    CHECK(target == unit_target);
    if (message == 0x233) {
        harness_native_stats_message(ammo_context.data(), static_cast<const float*>(as_ptr(value)));
        return 1;
    }
    if (message == 0x23f) {
        CHECK(value == 0);
        harness_native_enable_message(ammo_context.data()); // Exact native OR8 branch.
        return 1;
    }
    if (message == 0x23c) {
        // Model creation is an engine boundary. The native actor's 0x23c
        // handler then grants immediately through this unchanged function.
        add_weapon(value);
        return dispatch_23d_with_mode_42bdc0(unit_target, ammo_context.data(), value,
                                            at(ammo_body.data(), 0x1c));
    }
    CHECK(message == 0x240 && value == harness::type_id);
    ++harness_device_attachments;
    // Native class246/40e190 has no init action: attaching the child grants no
    // ammunition and does not set the flag. Capacity must be correct already.
    return 1;
}

void enable_harness(int device_slot = 0) {
    harness_active = true;
    harness_lookup_matches = true;
    harness_platoon.fill(0);
    harness_soldier.fill(0);
    harness_mission_controller.fill(0);
    fw031::equipment::clear_loadout(harness_soldier.data());
    fw031::equipment::write_device(harness_soldier.data(), device_slot, harness::type_id);
    at(harness_soldier.data(), 0x4c) = -1;
    at(harness_soldier.data(), 0x50) = -1;
    at(harness_soldier.data(), 0x40) = at(ammo_body.data(), 0x10);
    at(harness_platoon.data(), harness::flag_offset) = 1;
    at(harness_platoon.data(), fw031::platoon::active_offset) = pointer(harness_soldier.data());
    at(harness_mission_controller.data(), 0x94) = pointer(harness_platoon.data());
}

void native_harness_full_deployment() {
    for (bool upgraded : {false, true}) {
        reset(0x80, false);
        enable_harness();
        at(harness_platoon.data(), harness::flag_offset) = upgraded ? 1 : 0;
        at(harness_soldier.data(), 0x40) = 0; // ID is not yet published by 4f00e0.
        at(harness_soldier.data(), 0x48) = 0x80;
        at<float>(harness_soldier.data(), 0x68) = 100.0f;
        at(ammo_party.data(), 8) = at(ammo_body.data(), 0x14);
        fw031::equipment::write_loadout(harness_soldier.data(), 0, 190);
        harness_device_attachments = 0;
        harness_deployment_messages.clear();
        CHECK(misscont_create_units_4f00e0(harness_mission_controller.data()) == pointer(harness_platoon.data()));
        const int expected = upgraded ? 20 : 7;
        CHECK(ammo_grants == expected && reserve(7) == expected - 1);
        CHECK(loaded(0) == 150.0f && harness_device_attachments == 1);
        CHECK(at(ammo_context.data(), 0x2c) == (upgraded ? 8 : 0));
        CHECK(at(harness_soldier.data(), 0x40) == 10);
        CHECK(harness::context().platoon_data == nullptr);
        const std::vector<int> expected_messages = upgraded
            ? std::vector<int>{0x11e, 0x233, 0x23f, 0x23c, 0x240, 0x11f}
            : std::vector<int>{0x11e, 0x233, 0x23c, 0x240, 0x11f};
        CHECK(harness_deployment_messages == expected_messages);
        for (int repeat = 0; repeat < 20; ++repeat) {
            CHECK(allowance(190) == expected);
            CHECK(std::fabs(ratio(0) - 1.0) < 0.000001);
        }
        CHECK(ammo_grants == expected && reserve(7) == expected - 1);
        if (upgraded) {
            harness_native_enable_message(ammo_context.data()); // Idempotent; no extra grant.
            CHECK(ammo_grants == 20 && reserve(7) == 19 && allowance(190) == 20);
            resupply(50.0f);
            CHECK(reserve(7) == 19 && ammo_grants == 20);
            CHECK(at<float>(ammo_supply.data(), 0x36c) == 50.0f);
            spend(0, 150);
            resupply(50.0f);
            CHECK(reserve(7) == 19 && ammo_grants == 21 && loaded(0) == 150.f);
            CHECK(at<float>(ammo_supply.data(), 0x36c) == 0.0f);
        }
    }
    harness_active = false;
}

void native_upgrade_purchase() {
    harness_platoon.fill(0);
    const auto original_rows = harness_native_upgrades;
    CHECK(find_entry_56d318_4b17a0(203) == reinterpret_cast<uint8_t*>(harness::upgrade_entry()));
    at(harness_platoon.data(), harness::points_offset) = 69;
    CHECK(entry_56d318_take_4b1880(harness_platoon.data(), 203) == 0);
    CHECK(!harness::owns(harness_platoon.data()));
    CHECK(at(harness_platoon.data(), harness::points_offset) == 69);
    at(harness_platoon.data(), harness::points_offset) = 70;
    CHECK(entry_56d318_matches_4b17e0(harness_platoon.data(), 203) == 1);
    CHECK(entry_56d318_take_4b1880(harness_platoon.data(), 203) == 1);
    CHECK(harness::owns(harness_platoon.data()));
    CHECK(value_248_by_entry_4b1750(harness_platoon.data(), 203) == 1);
    CHECK(entry_56d318_matches_4b17e0(harness_platoon.data(), 203) == 1);
    CHECK(at(harness_platoon.data(), harness::points_offset) == 0);
    CHECK(entry_56d318_take_4b1880(harness_platoon.data(), 203) == 0);
    CHECK(at(harness_platoon.data(), harness::points_offset) == 0);
    for (const auto& entry : harness_native_upgrades) {
        harness_platoon.fill(0);
        at(harness_platoon.data(), harness::points_offset) = entry[2];
        CHECK(entry_56d318_matches_4b17e0(harness_platoon.data(), entry[0]) == 1);
        CHECK(entry_56d318_take_4b1880(harness_platoon.data(), entry[0]) == 1);
        CHECK(entry_56d318_matches_4b17e0(harness_platoon.data(), entry[1]) == 1);
        CHECK(at(harness_platoon.data(), harness::points_offset) == 0);
    }
    CHECK(harness_native_upgrades == original_rows);
}

void native_harness_ammunition() {
    // Mk III travels through the same actual native capacity, grant and refill paths.
    reset(0x80,true);
    enable_harness();
    fw031::arsenal::write(harness_platoon.data(),fw031::platoon::arsenal_offset,1u);
    CHECK(allowance(190)==26&&allowance(160)==20);
    CHECK(allowance(172)==7&&allowance(192)==1);
    add_weapon(190);
    deploy(190);
    CHECK(reserve(7)==25&&loaded(0)==150.f);
    resupply(100.f);
    CHECK(reserve(7)==25 && at<float>(ammo_supply.data(),0x36c)==100.f);
    spend(0, 75);
    check_bars(3825.0 / 3900.0, 0.0);
    resupply(25.f);
    CHECK(reserve(7) == 25 && loaded(0) == 150.f && at<float>(ammo_supply.data(), 0x36c) == 0.f);
    check_bars(1.0, 0.0);
    for(int i=0;i<20;++i) CHECK(allowance(190)==26);
    fw031::arsenal::write(harness_platoon.data(),fw031::platoon::arsenal_offset,0u);
    for (int device_slot = 0; device_slot < fw031::equipment::device_count; ++device_slot) {
        reset(0x80, true);
        enable_harness(device_slot);
        CHECK(allowance(190) == 20 && allowance(160) == 15);
        CHECK(allowance(172) == 7 && allowance(192) == 1); // Native special-weapon exclusions.
        add_weapon(190);
        add_weapon(160);
        const auto catalog_before = ammo_catalog;
        const auto soldier_before = harness_soldier;
        deploy(190);
        deploy(160);
        CHECK(reserve(7) == 19 && reserve(2) == 14);
        CHECK(loaded(0) == 150.0f && loaded(1) == 2.0f);
        CHECK(std::fabs(ratio(0) - 1.0) < 0.000001);
        spend(0, 150);
        spend(1, 2);
        CHECK(test_input_dispatch(unit_target, 0x261, 190, 0) == 1);
        resupply(100.0f);
        CHECK(reserve(7) == 19 && reserve(2) == 14);
        CHECK(at<float>(ammo_supply.data(), 0x36c) == 0.0f);
        resupply(100.0f);
        CHECK(reserve(7) == 19 && reserve(2) == 14);
        CHECK(at<float>(ammo_supply.data(), 0x36c) == 100.0f);
        at(ammo_reserves[7].data(), 0x68) = 2;
        at<float>(ammo_loaded[0].data(), 0x98) = 37.0f;
        const auto reserve_before = ammo_reserves[7];
        const auto loaded_before = ammo_loaded[0];
        for (int i = 0; i < 20; ++i) {
            CHECK(allowance(190) == 20);
            CHECK(std::fabs(ratio(0) - 337.0 / 3000.0) < 0.000001);
        }
        CHECK(ammo_reserves[7] == reserve_before && ammo_loaded[0] == loaded_before);
        CHECK(harness_soldier == soldier_before && ammo_catalog == catalog_before);
    }

    reset(0x80, true);
    enable_harness();
    add_weapon(190);
    add_weapon(156);
    deploy(190);
    deploy(156);
    CHECK(reserve(7) == 38); // Two normal slots, one shared reserve: 20 + 20 minus two loaded.
    spend(0, 150);
    spend(1, 150);
    check_bars(38.0 / 40.0, 38.0 / 40.0);
    resupply(100.0f);
    CHECK(reserve(7) == 38 && at<float>(ammo_supply.data(), 0x36c) == 0.0f);
    check_bars(1.0, 1.0);
    CHECK(ammo_refreshes == 1);

    // Combat Harness Mk III plus Heavy III. Both the native purchase and
    // the final partial magazine use the capacity of this exact soldier.
    reset(0x80, true);
    enable_harness();
    const bool previous_enabled = fw031::runtime().rules.enabled;
    fw031::runtime().rules.enabled = true;
    fw031::arsenal::write(harness_platoon.data(), fw031::platoon::arsenal_offset, 1u);
    at(harness_soldier.data(), 0x48) = 128;
    CHECK(fw031::equipment::write_loadout(harness_soldier.data(), 0, 156));
    auto& progress = at<uint32_t>(harness_soldier.data(), fw031::doctrine::offset);
    for (int i = 0; i < 5; ++i)
        progress = fw031::doctrine::increment(progress, fw031::doctrine::Role::heavy);
    add_weapon(156);
    CHECK(allowance(156) == 34);
    deploy(156);
    CHECK(reserve(7) == 33);
    spend(0, 150);
    CHECK(entry_consume_dispatch_113_42e050(ammo_weapons[0].data()) != 0);
    spend(0, 1);
    CHECK(reserve(7) == 32 && loaded(0) == 149.f);
    resupply(50.f + 50.f / 150.f);
    CHECK(reserve(7) == 33 && loaded(0) == 150.f && at<float>(ammo_supply.data(), 0x36c) == 0.f);
    check_bars(1.0, 0.0);
    fw031::runtime().rules.enabled = previous_enabled;

    reset(0x80, true);
    enable_harness();
    at(harness_platoon.data(), harness::flag_offset) = 0;
    CHECK(allowance(190) == 13);
    at(harness_platoon.data(), harness::flag_offset) = 1;
    at(harness_soldier.data(), 0x4c) = 108;
    CHECK(allowance(190) == 13); // Suit+harness cannot stack, even in a malformed loadout.
    at(harness_soldier.data(), 0x4c) = -1;
    fw031::equipment::clear_loadout(harness_soldier.data());
    CHECK(allowance(190) == 13);
    fw031::equipment::write_device(harness_soldier.data(), 0, harness::type_id);
    at(ammo_context.data(), 0x2c) = 0;
    CHECK(allowance(190) == 7); // The live actor must actually have attached its harness.
    at(ammo_context.data(), 0x2c) = 8;
    harness_lookup_matches = false;
    CHECK(allowance(190) == 13); // Matching numeric ID alone is insufficient.
    harness_lookup_matches = true;
    at(harness_soldier.data(), 0x40) = 99;
    CHECK(allowance(190) == 13);
    {
        // Native deployment has not published the live ID yet.
        harness::Scope scope(harness_platoon.data(), harness_soldier.data(), ammo_body.data());
        CHECK(allowance(190) == 20);
        add_weapon(190);
        deploy(190);
        CHECK(reserve(7) == 19 && loaded(0) == 150.0f);
    }
    CHECK(allowance(190) == 13);
    at(harness_soldier.data(), 0x40) = 10;
    at<float>(catalog_row(7), 0x58) = -1.0f;
    CHECK(allowance(190) == 10); // Unlimited magazine types never receive a finite-stock bonus.
    setup_type(180, 5, 10, 7, 150.0f, 0xe8020008u);
    CHECK(allowance(180) == 10); // Enemy attacks retain their original limits.
    setup_type(195, 5, 10, 7, 150.0f, 0x82010029u);
    CHECK(allowance(195) == 10); // Device charges are not carried weapon ammunition.
    harness_active = false;
}

void native_harness_armour() {
    reset(0x80, true);
    enable_harness();
    for (int type = 92; type <= 109; ++type) at<float>(catalog_row(type), 0x40) = 50.0f;
    at<float>(catalog_row(108), 0x40) = 25.0f;
    at<float>(catalog_row(109), 0x40) = 25.0f;
    at<float>(harness_soldier.data(), 0x68) = 100.0f; // Native HP index3.
    fw031::runtime().rules.enabled = false;
    std::array<float, 7> mk_i{}, mk_ii{}, scout{};
    at(harness_platoon.data(), harness::flag_offset) = 0;
    CHECK(add_slot_block_4b1470(harness_soldier.data(), mk_i.data()) == -1);
    at(harness_platoon.data(), harness::flag_offset) = 1;
    CHECK(add_slot_block_4b1470(harness_soldier.data(), mk_ii.data()) == -1);
    at(harness_soldier.data(), 0x4c) = 108;
    add_slot_block_4b1470(harness_soldier.data(), scout.data());
    at(harness_soldier.data(), 0x4c) = -1;
    CHECK(mk_i[6] == 0.0f && mk_ii[6] == 12.5f && scout[6] == 25.0f);
    CHECK(mk_i[3] == 100.0f && mk_ii[3] == 100.0f && scout[3] == 100.0f);

    const float hit[2] = {-10.0f, -10.0f};
    std::array<float, 3> remaining_hp{};
    const float* blocks[] = {mk_i.data(), mk_ii.data(), scout.data()};
    for (int index = 0; index < 3; ++index) {
        harness_native_stats_message(ammo_context.data(), blocks[index]);
        CHECK(at<float>(ammo_context.data(), 0x268) == blocks[index][6]);
        CHECK(at<float>(ammo_body.data(), 0x80) == blocks[index][6]);
        float_pair_step_4a5660(ammo_body.data(), hit, 0);
        float_pair_step_4a5660(ammo_body.data(), hit, 0);
        remaining_hp[static_cast<std::size_t>(index)] = at<float>(ammo_body.data(), 0x84);
    }
    CHECK(remaining_hp[0] == 80.0f && remaining_hp[1] == 90.0f && remaining_hp[2] == 100.0f);

    fw031::runtime().rules.enabled = true;
    for (const auto& grade : fw031::grade_defaults) {
        at(harness_soldier.data(), 0x54) = grade.family;
        at(harness_soldier.data(), 0x7c) = grade.xp;
        at(harness_platoon.data(), harness::flag_offset) = 0;
        add_slot_block_4b1470(harness_soldier.data(), mk_i.data());
        at(harness_platoon.data(), harness::flag_offset) = 1;
        add_slot_block_4b1470(harness_soldier.data(), mk_ii.data());
        at(harness_soldier.data(), 0x4c) = 108;
        add_slot_block_4b1470(harness_soldier.data(), scout.data());
        at(harness_soldier.data(), 0x4c) = -1;
        CHECK(mk_i[6] < mk_ii[6] && mk_ii[6] < scout[6]);
        CHECK(std::fabs(mk_ii[6] - (mk_i[6] + scout[6]) * 0.5f) < 0.0001f);
        CHECK(mk_i[3] == mk_ii[3]);
    }
    harness_active = false;
}
}

int main() {
    CHECK(native_ammo_regression_checks() == 0);
    native_upgrade_purchase();
    native_harness_full_deployment();
    native_harness_ammunition();
    native_harness_armour();
    std::printf("Native Harness Mk II: %d checks passed\n", checks);
    return 0;
}
