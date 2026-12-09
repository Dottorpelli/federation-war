#include "fw_equipment_campaign.h"

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <string_view>

namespace {
int checks = 0;
void check(bool value, int line, const char* expression) {
    ++checks;
    if (!value) {
        std::fprintf(stderr, "Equipment campaign check failed at %d: %s\n", line, expression);
        std::exit(1);
    }
}
}
#define CHECK(expression) check((expression), __LINE__, #expression)

int main() {
    using namespace fw031::equipment_campaign;
    using Limits = std::numeric_limits<std::int32_t>;
    const auto early = progression_for_mission("C1M2");
    const auto later = progression_for_mission("C2M1");
    CHECK(early.enabled && early.optics_capacity == 6 && early.common_multiplier == 2);
    CHECK(later.enabled && later.optics_capacity == 12 && later.common_multiplier == 4);
    for (const auto& mission : fw031::platoon_campaign::missions) {
        const auto progression = progression_for_mission(mission.name);
        CHECK(progression.enabled == !mission.tutorial);
        if (mission.tutorial) continue;
        const bool first_campaign = mission.name.substr(0, 2) == "C1";
        CHECK(progression.optics_capacity == (first_campaign ? 6 : 12));
        CHECK(progression.common_multiplier == (first_campaign ? 2 : 4));
    }
    CHECK(progression_for_mission("c2m1").optics_capacity == 12);
    for (const char* name : {"", "C1M1", "C4M1", "C2M1-extra", " C2M1", "C2M1 "})
        CHECK(!progression_for_mission(name).enabled);

    // Both upgrade variants use this same family cap, not two grants.
    for (Family family : {Family::targeting_system, Family::field_binoculars}) {
        CHECK(expanded_capacity(early, family, 3, true, false) == 6);
        CHECK(expanded_capacity(later, family, 3, true, false) == 12);
        CHECK(expanded_capacity(later, family, 6, true, false) == 12);
        CHECK(expanded_capacity(later, family, 20, true, false) == 20);
    }
    struct StockCase { const char* name; Family family; int native; int expected; };
    constexpr std::array<StockCase, 14> stock_cases{{
        {"C1M2", Family::health_booster, 12, 24},
        {"C1M7", Family::health_booster, 12, 24},
        {"C2M1", Family::health_booster, 12, 48},
        {"C2M6", Family::health_booster, 14, 56},
        {"C2M7", Family::health_booster, 17, 68},
        {"C3M1", Family::health_booster, 17, 68},
        {"C3M2", Family::health_booster, 18, 72},
        {"C3M7", Family::health_booster, 18, 72},
        {"C1M5", Family::nerve_gas, 12, 24},
        {"C2M1", Family::nerve_gas, 12, 48},
        {"C3M1", Family::nerve_gas, 17, 68},
        {"C3M7", Family::nerve_gas, 18, 72},
        {"C1M2", Family::combat_harness, 3, 6},
        {"C2M1", Family::combat_harness, 3, 12},
    }};
    for (const auto& example : stock_cases)
        CHECK(expanded_capacity(progression_for_mission(example.name), example.family,
                                example.native, true, false) == example.expected);
    for (const auto& device : devices) {
        CHECK(expanded_capacity(later, device.family, 3, false, false) == 3);
        CHECK(expanded_capacity(later, device.family, 3, true, true) == 3);
        CHECK(expanded_capacity(later, device.family, 0, true, false) == 0);
        CHECK(expanded_capacity(later, device.family, -1, true, false) == -1);
        CHECK(expanded_capacity({}, device.family, 3, true, false) == 3);
    }
    CHECK(expanded_capacity(later, Family::health_booster, Limits::max(), true, false)
          == Limits::max());
    CHECK(expanded_capacity(later, Family::health_booster, Limits::max() / 4, true, false)
          == (Limits::max() / 4) * 4);
    CHECK(expanded_capacity(later, Family::health_booster, Limits::max() / 4 + 1, true, false)
          == Limits::max());

    // Ordinary C++ values stand in for the mission-limit table. No original
    // native routine, process address, game file or executable memory is used.
    struct Row {
        std::int32_t bugs, present, capacity, mandatory, mandatory_count, excluded, visitors;
    };
    static_assert(sizeof(Row) == native_limit_stride);
    static_assert(offsetof(Row, present) == present_offset);
    static_assert(offsetof(Row, capacity) == capacity_offset);
    static_assert(offsetof(Row, excluded) == excluded_offset);
    using Table = std::array<Row, native_type_count>;
    constexpr std::array<int, 8> indices{{11, 12, 17, 18, 40, 41, 90, 91}};
    const auto resolve = [&indices](const char* name) {
        for (std::size_t i = 0; i < devices.size(); ++i)
            if (std::string_view(name) == devices[i].type_name) return indices[i];
        return -1;
    };
    Table native{};
    for (std::size_t i = 0; i < native.size(); ++i)
        native[i] = {23, 1, 3, 1, 1, 0, 47};
    native[40].capacity = native[41].capacity = 12;
    native[90].capacity = 12;
    const auto verify_noncapacity_bytes = [&native](const Table& actual) {
        for (std::size_t i = 0; i < native.size(); ++i) {
            Row expected = native[i];
            expected.capacity = actual[i].capacity;
            CHECK(std::memcmp(&actual[i], &expected, sizeof(Row)) == 0);
        }
    };
    Table table = native;
    CHECK(expand_loaded_limits(table.data(), "C1M2", resolve) == 8);
    CHECK(table[11].capacity == 6 && table[12].capacity == 6);
    CHECK(table[17].capacity == 6 && table[18].capacity == 6);
    CHECK(table[40].capacity == 24 && table[41].capacity == 24);
    CHECK(table[90].capacity == 24 && table[91].capacity == 6);
    verify_noncapacity_bytes(table);
    // All non-allowlisted rows stand in for weapons, ammo or story items.
    for (std::size_t i = 0; i < native.size(); ++i) {
        bool allowed = false;
        for (int index : indices) allowed |= i == static_cast<std::size_t>(index);
        if (!allowed) CHECK(std::memcmp(&table[i], &native[i], sizeof(Row)) == 0);
    }
    // Reopening a briefing first rereads its native table. Repeated fresh
    // loads have the same caps and do not depend on the previously expanded one.
    const Table first_load = table;
    for (int reopen = 0; reopen < 3; ++reopen) {
        table = native;
        CHECK(expand_loaded_limits(table.data(), "C1M2", resolve) == 8);
        CHECK(std::memcmp(table.data(), first_load.data(), sizeof(Table)) == 0);
    }
    table = native;
    CHECK(expand_loaded_limits(table.data(), "C2M1", resolve) == 8);
    CHECK(table[11].capacity == 12 && table[12].capacity == 12);
    CHECK(table[40].capacity == 48 && table[41].capacity == 48);
    CHECK(table[90].capacity == 48 && table[91].capacity == 12);
    verify_noncapacity_bytes(table);

    // Missing/stale rows, exclusions and disabled caps retain every field.
    table = native;
    table[11].present = 0;
    table[12].present = 2;
    table[17].excluded = 1;
    table[18].capacity = 0;
    table[40].capacity = -1;
    const Table restricted = table;
    CHECK(expand_loaded_limits(table.data(), "C2M1", resolve) == 3);
    for (int index : {11, 12, 17, 18, 40})
        CHECK(std::memcmp(&table[index], &restricted[index], sizeof(Row)) == 0);
    for (const char* name : {"C1M1A", "C1M1B", "C1M1C", "C1M1D", "custom"}) {
        table = native;
        CHECK(expand_loaded_limits(table.data(), name, resolve) == 0);
        CHECK(std::memcmp(table.data(), native.data(), sizeof(Table)) == 0);
    }
    CHECK(expand_loaded_limits(nullptr, "C2M1", resolve) == 0);
    CHECK(expand_loaded_limits(table.data(), nullptr, resolve) == 0);
    for (int invalid : {-1, 214, Limits::max()}) {
        table = native;
        CHECK(expand_loaded_limits(table.data(), "C2M1", [invalid](const char*) { return invalid; }) == 0);
        CHECK(std::memcmp(table.data(), native.data(), sizeof(Table)) == 0);
    }
    CHECK(std::string_view(devices[6].type_name) == "ST_UNIT_TYPE_TECH_NERVEGAS");
    for (const auto& device : devices)
        CHECK(std::string_view(device.type_name) != "ST_UNIT_TYPE_TECH_NOVABOMB");

    std::printf("Equipment campaign checks passed: %d\n", checks);
    return 0;
}
