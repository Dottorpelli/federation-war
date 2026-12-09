#include "fw_equipment_runtime.h"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <vector>

namespace eq = fw031::equipment;

#define CHECK(condition) do { if (!(condition)) { \
    std::fprintf(stderr, "CHECK failed at line %d: %s\n", __LINE__, #condition); \
    std::exit(1); } } while (false)

using Soldier = std::array<unsigned char, eq::allocation_size>;

Soldier used_gas() {
    Soldier soldier{};
    eq::clear_loadout(soldier.data());
    eq::write_word(soldier.data(), 0x44, 0x61au);
    for (int i = 0; i < eq::device_count; ++i) {
        CHECK(eq::write_device(soldier.data(), i, 0xc3));
        CHECK(eq::set_device_used(soldier.data(), i, true));
    }
    return soldier;
}

int main() {
    {
        auto soldier = used_gas();
        float supply = 12.0f;
        int notifications = 0;
        std::vector<int> attached;
        eq::refill_consumed_gas(soldier.data(), supply, 3.0f,
            [&](int slot) { attached.push_back(slot); return 1; },
            [&] { ++notifications; });
        CHECK((attached == std::vector<int>{2, 3, 4, 5}));
        CHECK(supply == 0.0f && notifications == 4);
        CHECK(eq::read_word(soldier.data(), 0x44) == 0x61au);
        CHECK(eq::read_word(soldier.data(), eq::consumed_offset) == 0u);
        for (int i = 0; i < eq::device_count; ++i) CHECK(!eq::device_used(soldier.data(), i));
        eq::refill_consumed_gas(soldier.data(), supply, 0.0f,
            [&](int) { CHECK(false); return 1; }, [] {});
    }
    {
        auto soldier = used_gas();
        float supply = 6.0f;
        int notifications = 0;
        std::vector<int> attempted;
        eq::refill_consumed_gas(soldier.data(), supply, 3.0f,
            [&](int slot) { attempted.push_back(slot); return slot == 2 ? 0 : 1; },
            [&] { ++notifications; });
        CHECK((attempted == std::vector<int>{2, 3, 4}));
        CHECK(eq::device_used(soldier.data(), 0));
        CHECK(!eq::device_used(soldier.data(), 1));
        CHECK(!eq::device_used(soldier.data(), 2));
        CHECK(eq::device_used(soldier.data(), 3));
        CHECK(supply == 0.0f && notifications == 2);
    }
    {
        auto soldier = used_gas();
        eq::write_device(soldier.data(), 0, 0xc4); // Nova Bomb is not supplied.
        eq::write_device(soldier.data(), 1, 0xd0); // Health Booster is not supplied.
        eq::set_device_used(soldier.data(), 2, false);
        float supply = 9.0f;
        int notifications = 0;
        eq::refill_consumed_gas(soldier.data(), supply, 3.0f,
            [](int slot) { CHECK(slot == 5); return 1; }, [&] { ++notifications; });
        CHECK(supply == 6.0f && notifications == 1);
        CHECK(eq::device_used(soldier.data(), 0) && eq::device_used(soldier.data(), 1));
        CHECK(!eq::device_used(soldier.data(), 2) && !eq::device_used(soldier.data(), 3));
    }
    {
        auto soldier = used_gas();
        float supply = std::numeric_limits<float>::quiet_NaN();
        eq::refill_consumed_gas(soldier.data(), supply, 3.0f,
            [](int) { CHECK(false); return 1; }, [] {});
        supply = 100.0f;
        eq::refill_consumed_gas(soldier.data(), supply, std::numeric_limits<float>::quiet_NaN(),
            [](int) { CHECK(false); return 1; }, [] {});
        CHECK(supply == 100.0f);
        for (int i = 0; i < eq::device_count; ++i) CHECK(eq::device_used(soldier.data(), i));
    }
    std::puts("equipment runtime: four-slot supply accounting and consumed state passed");
}
