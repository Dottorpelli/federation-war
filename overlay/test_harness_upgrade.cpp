#include "fw_harness_upgrade.h"

#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>

namespace {
namespace harness = fw031::harness_upgrade;
namespace equipment = fw031::equipment;
int checks = 0;
void check(bool good, int line) {
    ++checks;
    if (!good) {
        std::fprintf(stderr, "Harness upgrade check failed at line %d\n", line);
        std::exit(1);
    }
}
#define CHECK(value) check((value), __LINE__)
using Platoon = std::array<std::uint8_t, fw031::platoon::allocation_size>;
using Soldier = std::array<std::uint8_t, equipment::allocation_size>;
using Catalog = std::array<std::uint8_t, equipment::catalog_count * equipment::catalog_stride>;

void purchase_and_persistence() {
    Platoon committed{};
    harness::write(committed.data(), harness::points_offset, std::int32_t{70});
    const auto original = committed;
    auto preview = committed;
    CHECK(harness::affordable(committed.data()));
    CHECK(!harness::owns(committed.data()));
    CHECK(harness::toggle_preview(committed.data(), preview.data(), true));
    CHECK(harness::owns(preview.data()));
    CHECK(harness::read<int>(preview.data(), harness::points_offset) == 0);
    CHECK(committed == original); // Opening/cancelling the dialog cannot buy it.
    CHECK(harness::toggle_preview(committed.data(), preview.data(), true));
    CHECK(preview == original); // Undo restores both the flag and all 70 UP.
    CHECK(harness::toggle_preview(committed.data(), preview.data(), true));
    committed = preview;
    CHECK(!harness::toggle_preview(committed.data(), preview.data(), true));
    CHECK(!harness::affordable(committed.data()));

    // Native clone/save storage still has the same 214 int flags. The only
    // persistent identity is the already valid catalog type 203.
    Platoon restored{};
    std::memcpy(restored.data(), committed.data(), committed.size());
    CHECK(harness::owns(restored.data()));
    CHECK(harness::upgrade_entry()[0] == 203 && harness::upgrade_entry()[1] == 203 &&
          harness::upgrade_entry()[2] == 70);
    CHECK(std::strcmp(harness::item_name(restored.data(), "Combat Harness"),
                      "Combat Harness Mk II") == 0);
    CHECK(std::strcmp(harness::icon_path(restored.data(), "native.ppm"),
                      "common/textures/harness2.ppm") == 0);

    committed = original;
    harness::write(committed.data(), harness::points_offset, std::int32_t{69});
    preview = committed;
    CHECK(!harness::affordable(committed.data()));
    CHECK(!harness::toggle_preview(committed.data(), preview.data(), true));
    CHECK(preview == committed);
    CHECK(!harness::toggle_preview(committed.data(), preview.data(), false, true));
    CHECK(!harness::toggle_preview(nullptr, preview.data(), true));
    CHECK(!harness::toggle_preview(committed.data(), committed.data(), true));
    CHECK(std::strcmp(harness::item_name(committed.data(), "Combat Harness"), "Combat Harness") == 0);
    CHECK(std::strcmp(harness::icon_path(committed.data(), "native.ppm"), "native.ppm") == 0);
    harness::write(preview.data(), harness::flag_offset, std::int32_t{2});
    const auto malformed = preview;
    CHECK(!harness::owns(preview.data()));
    CHECK(!harness::toggle_preview(committed.data(), preview.data(), true));
    CHECK(preview == malformed);

    preview = committed;
    CHECK(harness::toggle_preview(committed.data(), preview.data(), true, true));
    CHECK(harness::read<int>(preview.data(), harness::points_offset) == -1);
    CHECK(harness::toggle_preview(committed.data(), preview.data(), true, true));
    CHECK(preview == committed);
}

void equipment_and_armour() {
    Platoon platoon{};
    Soldier soldier{};
    equipment::clear_loadout(soldier.data());
    harness::write(soldier.data(), 0x4c, std::int32_t{-1});
    Catalog catalog{};
    for (int type = 92; type <= 109; ++type)
        harness::write(catalog.data(), type * equipment::catalog_stride + 0x40, 100.0f);
    harness::write(catalog.data(), 108 * equipment::catalog_stride + 0x40, 25.0f);
    harness::write(catalog.data(), 109 * equipment::catalog_stride + 0x40, 25.0f);
    const auto original_catalog = catalog;
    CHECK(harness::armour_bonus(catalog.data()) == 12.5f);
    CHECK(harness::armour_bonus(nullptr) == 0.0f);
    std::array<float, 7> base{{11, 22, 33, 100, 44, 55, 3}};
    for (int slot = 0; slot < equipment::device_count; ++slot) {
        equipment::clear_loadout(soldier.data());
        equipment::write_device(soldier.data(), slot, 203);
        auto stats = base;
        harness::write(platoon.data(), harness::flag_offset, std::int32_t{0});
        harness::add_armour(platoon.data(), soldier.data(), catalog.data(), stats.data());
        CHECK(stats == base); // Mk I is unchanged in every supported device slot.
        harness::write(platoon.data(), harness::flag_offset, std::int32_t{1});
        const auto soldier_before = soldier;
        harness::add_armour(platoon.data(), soldier.data(), catalog.data(), stats.data());
        CHECK(stats[6] == 15.5f);
        for (int i = 0; i < 6; ++i) CHECK(stats[static_cast<std::size_t>(i)] == base[static_cast<std::size_t>(i)]);
        CHECK(soldier == soldier_before);
        for (int suit = 92; suit <= 109; ++suit) {
            harness::write(soldier.data(), 0x4c, static_cast<std::int32_t>(suit));
            auto protected_stats = base;
            harness::add_armour(platoon.data(), soldier.data(), catalog.data(), protected_stats.data());
            CHECK(protected_stats == base);
        }
        harness::write(soldier.data(), 0x4c, std::int32_t{-1});
    }
    equipment::clear_loadout(soldier.data());
    equipment::write_loadout(soldier.data(), 0, 203); // A corrupt weapon slot is not a harness.
    CHECK(!harness::eligible(platoon.data(), soldier.data()));
    CHECK(catalog == original_catalog);
    catalog.fill(0);
    CHECK(harness::armour_bonus(catalog.data()) == 0.0f);
    harness::write(catalog.data(), 92 * equipment::catalog_stride + 0x40,
                   (std::numeric_limits<float>::quiet_NaN)());
    harness::write(catalog.data(), 94 * equipment::catalog_stride + 0x40,
                   (std::numeric_limits<float>::infinity)());
    harness::write(catalog.data(), 108 * equipment::catalog_stride + 0x40, 10.0f);
    CHECK(harness::armour_bonus(catalog.data()) == 5.0f); // Installed data remain authoritative.
}

void capacities_and_scopes() {
    CHECK(harness::ammunition_capacity(13, 5, 10, true) == 20);
    CHECK(harness::ammunition_capacity(10, 4, 8, true) == 15);
    CHECK(harness::ammunition_capacity(52, 20, 40, true) == 78);
    CHECK(harness::ammunition_capacity(13, 5, 10, false) == 13);
    CHECK(harness::ammunition_capacity(7, 5, 5, true) == 7);
    CHECK(harness::ammunition_capacity(1, 1, 1, true) == 1);
    CHECK(harness::ammunition_capacity(0, 5, 10, true) == 0);
    CHECK(harness::ammunition_capacity(-1, 5, 10, true) == -1);
    CHECK(harness::ammunition_capacity((std::numeric_limits<int>::max)(), 5, 10, true) ==
          fw031::ammo_capacity::maximum_per_weapon);
    int owner = 0, soldier = 0, actor = 0, other = 0;
    CHECK(harness::context().platoon_data == nullptr);
    {
        harness::Scope first(&owner, &soldier, &actor);
        CHECK(harness::context().platoon_data == &owner && harness::context().actor == &actor);
        {
            harness::Scope second(&other);
            CHECK(harness::context().platoon_data == &other && harness::context().soldier == nullptr);
        }
        CHECK(harness::context().platoon_data == &owner && harness::context().soldier == &soldier);
    }
    CHECK(harness::context().platoon_data == nullptr && harness::context().actor == nullptr);
}
}

int main() {
    purchase_and_persistence();
    equipment_and_armour();
    capacities_and_scopes();
    std::printf("Harness Mk II: %d checks passed\n", checks);
    return 0;
}
