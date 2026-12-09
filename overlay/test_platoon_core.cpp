#include "fw_platoon_layout.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {
int checks = 0;
void check(bool value, int line) {
    ++checks;
    if (!value) {
        std::fprintf(stderr, "Platoon core check failed at line %d\n", line);
        std::exit(1);
    }
}
#define CHECK(value) check((value), __LINE__)
std::uint32_t read(const std::uint8_t* p, int offset) {
    std::uint32_t value = 0;
    std::memcpy(&value, p + offset, 4);
    return value;
}
void write(std::uint8_t* p, int offset, std::uint32_t value) {
    std::memcpy(p + offset, &value, 4);
}
}

int main() {
    using namespace fw031::platoon;
    std::array<int, deployed_count> seen{};
    for (int squad = 0; squad < squad_count; ++squad) {
        for (int member = 0; member < 7; ++member) {
            const int index = squad_member(squad, member);
            CHECK(index >= 0 && index < deployed_count);
            CHECK(deployed_slot_valid(deployed_slot(index)));
            CHECK(member < 6 ? index / 6 == squad : index == ordinary_count + squad);
            ++seen[static_cast<std::size_t>(index)];
        }
    }
    for (const int count : seen) CHECK(count == 1);
    std::array<int, total_count> track_owners{};
    for (int point = 0; point < legacy_intro_binding_count; ++point) {
        const int slot = legacy_intro_slot(point);
        CHECK(valid_slot(slot));
        CHECK(!extra_intro_slot(slot));
        CHECK(slot == (point < 18 ? 36 + point : 60 + point - 18));
        CHECK(++track_owners[static_cast<std::size_t>(slot)] == 1);
    }
    CHECK(legacy_intro_slot(-1) == -1);
    CHECK(legacy_intro_slot(21) == -1);
    CHECK(legacy_intro_slot(27) == -1);
    for (int slot = reserve_count; slot < total_count; ++slot)
        CHECK((track_owners[static_cast<std::size_t>(slot)] != 0) != extra_intro_slot(slot));
    for (int i = -10; i < 80; ++i) {
        CHECK(valid_slot(i) == (i >= 0 && i < 64));
        CHECK(deployed_slot_valid(i) == (i >= 36 && i < 64));
        CHECK(bounded_ordinary(i) >= 0 && bounded_ordinary(i) <= 24);
        CHECK(bounded_specialists(i) >= 0 && bounded_specialists(i) <= 4);
        CHECK(imported_slot(i) == (i >= 54 && i <= 56 ? i + 6 : i));
    }
    for (unsigned mask = 0; mask < 8; ++mask) {
        std::array<std::uint8_t, allocation_size + 32> guarded{};
        guarded.fill(0xa5);
        auto* const platoon = guarded.data() + 16;
        std::memset(platoon, 0, allocation_size);
        for (int slot = 0; slot < legacy_total_count; ++slot) {
            const auto token = slot >= 54 && !(mask & (1u << static_cast<unsigned>(slot - 54)))
                                   ? 0u : static_cast<std::uint32_t>(0x800000 + 188 * slot);
            write(platoon, slot_offset(slot), token);
        }
        for (int i = 0; i < upgrade_count; ++i)
            write(platoon, upgrade_offset + i * 4, static_cast<std::uint32_t>(i + 123));
        const auto before = guarded;
        migrate_legacy_slots(platoon);
        for (int slot = 0; slot < 54; ++slot)
            CHECK(read(platoon, slot_offset(slot)) == read(before.data() + 16, slot_offset(slot)));
        for (int i = 0; i < 3; ++i) {
            CHECK(read(platoon, slot_offset(54 + i)) == 0);
            CHECK(read(platoon, slot_offset(60 + i)) == read(before.data() + 16, slot_offset(54 + i)));
        }
        for (int i = 57; i <= 59; ++i) CHECK(read(platoon, slot_offset(i)) == 0);
        CHECK(read(platoon, slot_offset(63)) == 0);
        for (int i = 0; i < upgrade_count; ++i)
            CHECK(read(platoon, upgrade_offset + i * 4) == static_cast<std::uint32_t>(i + 123));
        for (int i = 0; i < 16; ++i) {
            CHECK(guarded[static_cast<std::size_t>(i)] == 0xa5);
            CHECK(guarded[static_cast<std::size_t>(allocation_size + 16 + i)] == 0xa5);
        }
    }
    clear_mission_results();
    CHECK(mission_result(-1) == nullptr);
    CHECK(mission_result(28) == nullptr);
    for (int i = 0; i < deployed_count; ++i)
        std::memset(mission_result(i), i + 1, result_stride);
    for (int i = 0; i < result_bytes; ++i)
        CHECK(mission_results()[i] == static_cast<std::uint8_t>(i / result_stride + 1));
    clear_mission_results();
    for (int i = 0; i < result_bytes; ++i) CHECK(mission_results()[i] == 0);
    std::printf("Platoon core: %d checks passed\n", checks);
}
