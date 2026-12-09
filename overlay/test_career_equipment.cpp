// Exact native armor gate, with catalog/configuration reads bound to fixtures.
// The Win32 build also executes the unmodified catalog collector and the native
// promotion armor reset. No original executable or artwork is required.
#include "fw_career_rules.h"
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <type_traits>

#ifndef _MSC_VER
#define __cdecl
#endif

namespace {
using std::uint8_t;
using std::uint32_t;
int equipment_checks = 0, equipment_failures = 0;
void check(bool good, const char* expression, int line) {
    ++equipment_checks;
    if (!good) { ++equipment_failures; std::fprintf(stderr, "line %d: %s\n", line, expression); }
}
#define CHECK(expression) check((expression), #expression, __LINE__)
template<class T = int> T& at(void* value, int offset) {
    return *reinterpret_cast<T*>(static_cast<uint8_t*>(value) + offset);
}
using Soldier = std::array<int, 0xc0 / 4>;
using CatalogRow = std::array<int, 0x9c / 4>;

// Small numeric contract fixture: suit categories 92..109 are documented by
// upstream. Row membership was independently checked against the available
// retail data; production reads its existing Nvidia table, not these values.
constexpr std::array<std::array<int, 18>, 9> equipment_rank_rows{{
    {-1},
    {108,109,102,103,-1},
    {108,109,106,107,102,103,100,101,-1},
    {108,109,106,107,104,105,102,103,100,101,98,99,96,97,-1},
    {98,99,96,97,94,95,-1},
    {98,99,96,97,94,95,-1},
    {96,97,94,95,92,93,-1},
    {}, {}
}};
std::array<std::array<int, 2>, 2> equipment_faces{{{0,0},{0,1}}};
std::array<CatalogRow, 0xd6> equipment_catalog{};
int equipment_last_family = -1;

void* __cdecl table_592488_entry(int index) {
    if (index < 0 || index > 1) throw std::runtime_error("unexpected face lookup");
    return equipment_faces[static_cast<std::size_t>(index)].data();
}
Soldier soldier(int family, int xp, int side, int specialist = -1) {
    Soldier value{};
    at(value.data(), 0x48) = 110 + side;
    at(value.data(), 0x4c) = -1;
    at(value.data(), 0x50) = specialist;
    at(value.data(), 0x54) = family;
    at(value.data(), 0x7c) = xp;
    at(value.data(), 0x84) = side;
    // Include a harness and the expanded equipment tail as read-only sentinels.
    at(value.data(), 0x88) = 167;
    at(value.data(), 0x8c) = -1;
    at(value.data(), 0x90) = 0xcb;
    at(value.data(), 0x94) = 0xcc;
    at(value.data(), 0xb0) = 0xce;
    at(value.data(), 0xb4) = 0xcf;
    at<uint32_t>(value.data(), 0xb8) = fw031::pack(35, 2);
    return value;
}
void reset_catalog() {
    for (std::size_t i = 0; i < equipment_catalog.size(); ++i) {
        equipment_catalog[i].fill(0);
        equipment_catalog[i][0] = static_cast<int>(i);
    }
    for (int id = 92; id <= 109; ++id) {
        auto* record = equipment_catalog[static_cast<std::size_t>(id)].data();
        at(record, 0x34) = ((id - 92) % 6) / 2;
        at<uint32_t>(record, 0x94) = 5u | (static_cast<uint32_t>(id & 1) << 1);
    }
}
#if UINTPTR_MAX == UINT32_MAX
int equipment_assignment_calls = 0;
int equipment_assignment_type = -1;
int equipment_assignment_soldier = 0;
uint8_t* __cdecl global_5b7b3c_get() {
    return reinterpret_cast<uint8_t*>(equipment_catalog.data());
}
int __cdecl unit_slot_assign_4aeec0(int owner, int value, int type) {
    CHECK(owner == 19);
    ++equipment_assignment_calls;
    equipment_assignment_soldier = value;
    equipment_assignment_type = type;
    return 17;
}
#endif
} // namespace

namespace fw031 {
// Bind only configuration loading. armor_rule_family is the production helper
// from fw_career_rules.h and the extracted native gate calls it directly.
struct EquipmentRuntimeFixture { Rules rules; };
inline EquipmentRuntimeFixture& runtime() { static EquipmentRuntimeFixture value; return value; }
}
namespace re {
template<class T> T& global(int address) {
    static_assert(std::is_same_v<T, int>);
    const int delta = address - 0x56cffc;
    if (delta < 0 || delta % 0x48 != 0 || delta / 0x48 > 8)
        throw std::runtime_error("unexpected armor table address");
    equipment_last_family = delta / 0x48;
    // The engine API returns a mutable reference, but this gate only reads it.
    return const_cast<T&>(equipment_rank_rows[static_cast<std::size_t>(equipment_last_family)][0]);
}
}

#include "fw_career_equipment_extract.h"

namespace {
void matrix() {
    reset_catalog();
    for (bool enabled : {false, true}) {
        fw031::runtime().rules.enabled = enabled;
        for (const auto& grade : fw031::grade_defaults) {
            const int expected_family = enabled && grade.family >= 7 ? 6 : grade.family;
            CHECK(fw031::armor_rule_family(fw031::runtime().rules, grade.family) == expected_family);
            for (int side = 0; side < 2; ++side) for (int specialist : {-1, 133}) {
                auto value = soldier(grade.family, grade.xp, side, specialist);
                const auto before = value;
                auto reference = value;
                at(reference.data(), 0x54) = expected_family;
                for (int campaign = 0; campaign < 3; ++campaign) for (int id = 92; id <= 109; ++id) {
                    auto* record = equipment_catalog[static_cast<std::size_t>(id)].data();
                    const auto record_before = equipment_catalog[static_cast<std::size_t>(id)];
                    const int expected = previous_slot_rule_check_4b0f30(reference.data(), record, campaign);
                    equipment_last_family = -1;
                    CHECK(slot_rule_check_4b0f30(value.data(), record, campaign) == expected);
                    CHECK(equipment_last_family == (specialist == -1 ? expected_family : -1));
                    CHECK(value == before);
                    CHECK(equipment_catalog[static_cast<std::size_t>(id)] == record_before);
                }
            }
        }
    }
    // Invalid native ranks are not silently reclassified by the new helper.
    for (int family : {-1, 9, 15, 100})
        CHECK(fw031::armor_rule_family(fw031::runtime().rules, family) == family);
}
void promotion_contract(bool previous_only) {
    reset_catalog();
    fw031::runtime().rules.enabled = true;
    for (int family : {7, 8}) for (int side = 0; side < 2; ++side) {
        auto value = soldier(family, family == 7 ? 16000 : 20000, side);
        auto* third_class = equipment_catalog[static_cast<std::size_t>(96 + side)].data();
        const int before = previous_slot_rule_check_4b0f30(value.data(), third_class, 0);
        if (previous_only) { CHECK(before == 0); continue; }
        CHECK(before == -1);
        CHECK(slot_rule_check_4b0f30(value.data(), third_class, 0) == 0);
        // First campaign still permits only Command III. Later class unlocks
        // and the native male/female variant test are unchanged.
        for (int campaign = 0; campaign < 3; ++campaign) {
            for (int cls = 0; cls < 3; ++cls) {
                auto* record = equipment_catalog[static_cast<std::size_t>(92 + 2 * cls + side)].data();
                CHECK(slot_rule_check_4b0f30(value.data(), record, campaign) == (cls >= 2 - campaign ? 0 : 1));
                CHECK(slot_rule_check_4b0f30(value.data(),
                    equipment_catalog[static_cast<std::size_t>(92 + 2 * cls + (1 - side))].data(), campaign) == -1);
            }
        }
        // Reusing the officer row does not grant Marauder/Scout suits or turn
        // an ordinary equipment item (harness) into an armor option.
        for (int id : {98, 99, 102, 103, 104, 105, 108, 109, 0xcb})
            CHECK(slot_rule_check_4b0f30(value.data(), equipment_catalog[static_cast<std::size_t>(id)].data(), 2) == -1);
        for (int campaign : {-1, 3})
            CHECK(slot_rule_check_4b0f30(value.data(), third_class, campaign) == 1);
    }
    if (previous_only) return;
    // Preserve native Lieutenant choices, including the deliberate change
    // from Marauder I at families4/5 to Command I at family6.
    for (int family : {4, 5, 6}) {
        auto value = soldier(family, 12500, 0);
        CHECK(slot_rule_check_4b0f30(value.data(), equipment_catalog[96].data(), 0) == 0);
        CHECK(slot_rule_check_4b0f30(value.data(), equipment_catalog[94].data(), 0) == 1);
        CHECK(slot_rule_check_4b0f30(value.data(), equipment_catalog[98].data(), 2) == (family < 6 ? 0 : -1));
        CHECK(slot_rule_check_4b0f30(value.data(), equipment_catalog[92].data(), 2) == (family < 6 ? -1 : 0));
    }
}
#if UINTPTR_MAX == UINT32_MAX
void native_catalog_and_promotion() {
    reset_catalog();
    fw031::runtime().rules.enabled = true;
    for (int family : {7, 8}) for (int side = 0; side < 2; ++side) {
        auto value = soldier(family, 20000, side);
        at(value.data(), 0x4c) = 96 + side;
        auto expected = value;
        at(expected.data(), 0x4c) = -1;
        equipment_assignment_calls = 0;
        CHECK(unit_reset_field4c_notify_4b1390(19, value.data()) == 17);
        CHECK(value == expected);
        CHECK(equipment_assignment_calls == 1);
        CHECK(equipment_assignment_soldier == reinterpret_cast<int>(value.data()));
        CHECK(equipment_assignment_type == 110 + side);
        std::array<int, 4> mission{};
        std::array<int, 14> output{};
        for (int campaign = 0; campaign < 3; ++campaign) {
            mission[3] = campaign;
            CHECK(collect_matching_records_523ab0(0, reinterpret_cast<int>(value.data()),
                reinterpret_cast<uint8_t*>(mission.data()), output.data(), 7, 0) == 0);
            int matches = 0;
            for (int i = 0; i < 7; ++i) {
                const int address = output[static_cast<std::size_t>(2 * i)];
                if (!address) { CHECK(output[static_cast<std::size_t>(2 * i + 1)] == -1); continue; }
                auto* record = reinterpret_cast<int*>(address);
                CHECK(output[static_cast<std::size_t>(2 * i + 1)] == 0);
                CHECK(record[0] == 96 - 2 * campaign + side + 2 * matches);
                ++matches;
            }
            CHECK(matches == campaign + 1);
            CHECK(value == expected);
        }
        // Armor catalog availability is still required, independently of rank.
        mission[3] = 0;
        at<uint32_t>(equipment_catalog[static_cast<std::size_t>(96 + side)].data(), 0x94) &= ~1u;
        CHECK(collect_matching_records_523ab0(0, reinterpret_cast<int>(value.data()),
            reinterpret_cast<uint8_t*>(mission.data()), output.data(), 7, 0) == 0);
        CHECK(output[0] == 0);
        reset_catalog();
        at<uint32_t>(equipment_catalog[static_cast<std::size_t>(110 + side)].data(), 0x94) = 0x10;
        CHECK(collect_matching_records_523ab0(0, reinterpret_cast<int>(value.data()),
            reinterpret_cast<uint8_t*>(mission.data()), output.data(), 7, 0) == 0);
        CHECK(output[0] == 0);
        reset_catalog();
    }
}
#endif
} // namespace

int main(int argc, char** argv) {
    if (argc == 2 && std::strcmp(argv[1], "--previous-armor-contract") == 0) {
        promotion_contract(true);
        std::printf("Pre-fix native officer armor: %d checks, %d failures (failure is the expected reproduction).\n",
                    equipment_checks, equipment_failures);
        return equipment_failures ? 1 : 0;
    }
    matrix();
    promotion_contract(false);
#if UINTPTR_MAX == UINT32_MAX
    native_catalog_and_promotion();
    const char* route = "Win32 native gate, collector and promotion reset";
#else
    const char* route = "native C++ gate; Win32 collector/reset not executed";
#endif
    std::printf("FW career equipment: %d checks, %d failures (%s).\n", equipment_checks, equipment_failures, route);
    return equipment_failures ? 1 : 0;
}
