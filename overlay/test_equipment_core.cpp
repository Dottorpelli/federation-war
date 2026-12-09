#include "fw_equipment_core.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace {
int checks = 0;
void check(bool value, int line) {
    ++checks;
    if (!value) {
        std::fprintf(stderr, "Equipment core check failed at line %d\n", line);
        std::exit(1);
    }
}
#define CHECK(value) check((value), __LINE__)

std::string section(int omitted = -1) {
    std::string result("Version=1\0", 10);
    for (int i = 0; i < fw031::platoon::total_count; ++i) {
        if (i == omitted) continue;
        result += "Unit" + std::to_string(i) + "=" + std::to_string(i) + ",-1";
        result += '\0';
    }
    result += '\0';
    return result;
}
}

int main() {
    using namespace fw031::equipment;
    struct GuardedSoldier {
        std::array<std::uint8_t, 16> before{};
        std::array<std::uint8_t, allocation_size> data{};
        std::array<std::uint8_t, 16> after{};
    } soldier;
    soldier.before.fill(0x5a);
    soldier.data.fill(0xa7);
    soldier.after.fill(0xc3);
    const auto untouched = soldier;
    initialize_extra(soldier.data.data());
    CHECK(std::memcmp(soldier.data.data(), untouched.data.data(), legacy_allocation_size) == 0);
    CHECK(read_device(soldier.data.data(), 2) == -1 && read_device(soldier.data.data(), 3) == -1);
    CHECK(read_word(soldier.data.data(), consumed_offset) == 0);
    CHECK(soldier.before == untouched.before && soldier.after == untouched.after);

    clear_loadout(soldier.data.data());
    for (int i = 0; i < loadout_count; ++i) CHECK(read_loadout(soldier.data.data(), i) == -1);
    CHECK(first_free_device(soldier.data.data()) == 0);
    CHECK(write_loadout(soldier.data.data(), 0, 7));
    CHECK(write_loadout(soldier.data.data(), 1, 8));
    for (int i = 0; i < device_count; ++i) {
        CHECK(first_free_device(soldier.data.data()) == i);
        CHECK(write_device(soldier.data.data(), i, 20 + i));
        CHECK(read_loadout(soldier.data.data(), i + 2) == 20 + i);
        CHECK(find_loadout(soldier.data.data(), 20 + i) == i + 2);
    }
    CHECK(first_free_device(soldier.data.data()) == -1);
    CHECK(read_word(soldier.data.data(), 0x98) == 0xa7a7a7a7u);
    CHECK(read_word(soldier.data.data(), 0xb4) == 0xa7a7a7a7u);
    CHECK(read_word(soldier.data.data(), 0xb8) == 0xa7a7a7a7u);
    CHECK(read_loadout(soldier.data.data(), 0) == 7 && read_loadout(soldier.data.data(), 1) == 8);
    CHECK(find_loadout(soldier.data.data(), 199) == -1);

    const auto before_invalid = soldier;
    CHECK(!write_device(soldier.data.data(), -1, 7));
    CHECK(!write_device(soldier.data.data(), 4, 7));
    CHECK(!write_loadout(soldier.data.data(), 6, 7));
    CHECK(!write_device(soldier.data.data(), 0, 214));
    CHECK(!write_device(soldier.data.data(), 0, -2));
    CHECK(!write_device(nullptr, 0, 7));
    CHECK(!set_device_used(soldier.data.data(), 4, true));
    CHECK(!write_word(soldier.data.data(), allocation_size - 3, 0));
    CHECK(read_device(nullptr, 0) == -1 && read_device(soldier.data.data(), 4) == -1);
    CHECK(first_free_device(nullptr) == -1 && find_loadout(nullptr, -1) == -1);
    CHECK(soldier.data == before_invalid.data && soldier.before == before_invalid.before &&
          soldier.after == before_invalid.after);

    // All sixteen consumed-state combinations remain independent. Native
    // specialist/status flags and medals cannot be used as extra slot storage.
    constexpr std::uint32_t native_flags = 0xfedcba7fu & ~0x180u;
    for (int mask = 0; mask < 16; ++mask) {
        write_word(soldier.data.data(), 0x44, native_flags);
        write_word(soldier.data.data(), consumed_offset, 0);
        for (int i = 0; i < device_count; ++i)
            CHECK(set_device_used(soldier.data.data(), i, (mask & (1 << i)) != 0));
        for (int i = 0; i < device_count; ++i)
            CHECK(device_used(soldier.data.data(), i) == ((mask & (1 << i)) != 0));
        CHECK((read_word(soldier.data.data(), 0x44) & ~0x180u) == native_flags);
        CHECK(read_word(soldier.data.data(), consumed_offset) == static_cast<unsigned>(mask >> 2));
        clear_device_usage(soldier.data.data());
        CHECK(read_word(soldier.data.data(), 0x44) == native_flags);
        CHECK(read_word(soldier.data.data(), consumed_offset) == 0);
    }
    CHECK(soldier.before == untouched.before && soldier.after == untouched.after);
    CHECK(std::memcmp(soldier.data.data() + 0x98, untouched.data.data() + 0x98, 0x24) == 0);
    GuardedSoldier copied = untouched;
    std::memcpy(copied.data.data(), soldier.data.data(), allocation_size);
    CHECK(copied.data == soldier.data);
    CHECK(copied.before == untouched.before && copied.after == untouched.after);

    std::vector<std::uint8_t> catalog(static_cast<std::size_t>(catalog_count * catalog_stride), 0);
    const std::uint32_t device_flags = 0x20;
    for (int i : {20, 21, 22, 23, 213})
        std::memcpy(catalog.data() + i * catalog_stride + catalog_flags_offset, &device_flags, 4);
    CHECK(valid_catalog_device(-1, nullptr));
    CHECK(valid_catalog_device(213, catalog.data()));
    CHECK(!valid_catalog_device(214, catalog.data()));
    CHECK(!valid_catalog_device(7, catalog.data()));
    CHECK(!valid_catalog_device(20, nullptr));
    CHECK(valid_extra(extra_loadout(soldier.data.data()), catalog.data()));
    const auto before_bad_pair = soldier.data;
    CHECK(!apply_extra(soldier.data.data(), {22, 7}, catalog.data()));
    CHECK(soldier.data == before_bad_pair);
    CHECK(write_word(soldier.data.data(), consumed_offset, 3));
    CHECK(set_device_used(soldier.data.data(), 0, true));
    CHECK(apply_extra(soldier.data.data(), {213, -1}, catalog.data()));
    CHECK(read_device(soldier.data.data(), 2) == 213 && read_device(soldier.data.data(), 3) == -1);
    CHECK(read_device(soldier.data.data(), 0) == 20 && read_device(soldier.data.data(), 1) == 21);
    CHECK(read_word(soldier.data.data(), 0xb8) == 0xa7a7a7a7u);
    CHECK(read_word(soldier.data.data(), consumed_offset) == 0);
    CHECK(device_used(soldier.data.data(), 0));

    ExtraLoadout pair{20, 21};
    CHECK(parse_extra_pair("-1,-1", pair) && empty_extra(pair));
    CHECK(parse_extra_pair("0,213", pair) && pair.third == 0 && pair.fourth == 213);
    for (const char* bad : {"", "-1", "0", "1,", ",1", "-2,1", "1,-2", "214,0", "0,214",
                            "1,2,3", "1;2", "1,2x", "+1,2", "1, 2", "1,999999999999999999999"}) {
        pair = {20, 21};
        CHECK(!parse_extra_pair(bad, pair));
        CHECK(pair.third == 20 && pair.fourth == 21);
    }
    CHECK(!parse_extra_pair(nullptr, pair));
    CHECK(ascii_equal("fWeQuIpMeNtV1", "FWEquipmentV1"));
    CHECK(equipment_section_name("fwequipmentv2"));
    CHECK(!equipment_section_name("FWPlatoonV1"));

    SavedLoadouts loaded{};
    const auto good = section();
    CHECK(parse_saved_section(good.data(), good.size(), loaded));
    for (int i = 0; i < fw031::platoon::total_count; ++i) {
        CHECK(loaded[static_cast<std::size_t>(i)].third == i);
        CHECK(loaded[static_cast<std::size_t>(i)].fourth == -1);
    }
    for (int omit : {0, 35, 54, 60, 63}) {
        const auto missing = section(omit);
        CHECK(!parse_saved_section(missing.data(), missing.size(), loaded));
    }
    for (const char* bad_row : {"Version=1", "Version=2", "Unit0=1,2", "Unit64=-1,-1", "Unit999999=-1,-1",
                                "Unknown=1", "Unit63=bad"}) {
        auto bad = good;
        bad.pop_back();
        bad += bad_row;
        bad += '\0';
        bad += '\0';
        CHECK(!parse_saved_section(bad.data(), bad.size(), loaded));
        CHECK(loaded[0].third == 0 && loaded[63].third == 63);
    }
    CHECK(!parse_saved_section(good.data(), good.size() - 2, loaded));
    CHECK(!parse_saved_section(nullptr, 0, loaded));
    std::printf("Equipment core: %d checks passed\n", checks);
}
