#include "fw_equipment_extensions_rules.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace {
int checks = 0;
void check(bool value, int line) {
    ++checks;
    if (!value) {
        std::fprintf(stderr, "COMM equipment check failed at line %d\n", line);
        std::exit(1);
    }
}
#define CHECK(value) check((value), __LINE__)
using Soldier = std::array<std::uint8_t, fw031::equipment::allocation_size>;
using Owner = std::array<std::uint8_t, fw031::platoon::allocation_size>;
std::uint32_t token(void* p) { return static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(p)); }
void bind(Owner& owner, int index, void* soldier) {
    const auto value = token(soldier);
    std::memcpy(owner.data() + fw031::platoon::slot_offset(index), &value, 4);
}
std::string section(int omitted = -1) {
    std::string result("Version=1\0", 10);
    for (int i = 0; i < fw031::platoon::total_count; ++i) {
        if (i == omitted) continue;
        result += "Unit" + std::to_string(i) + "=" + (i == 36 ? "4" : "0");
        result += '\0';
    }
    result += '\0';
    return result;
}
}

int main() {
    namespace eq = fw031::equipment;
    namespace comm = fw031::equipment_extensions;
    Owner owner{};
    Soldier soldier{}, other{};
    soldier[0] = 'C';
    other[0] = 'O';
    eq::clear_loadout(soldier.data());
    eq::clear_loadout(other.data());
    eq::write_word(soldier.data(), 0x54, 4);
    eq::write_word(other.data(), 0x54, 8);
    eq::write_word(soldier.data(), 0xb8, 0xfeedcafeu);
    eq::write_word(soldier.data(), 0x98, 0x12345678u);
    bind(owner, 36, soldier.data());
    bind(owner, 37, other.data());
    const auto resolve = [&](std::uint32_t value) -> void* {
        return value == token(soldier.data()) ? soldier.data() :
               value == token(other.data()) ? other.data() : nullptr;
    };
    CHECK(comm::eligible(owner.data(), soldier.data()));
    CHECK(!comm::eligible(owner.data(), other.data()));
    CHECK(!comm::eligible(nullptr, soldier.data()) && !comm::eligible(owner.data(), nullptr));
    for (int family = 0; family <= 9; ++family) {
        eq::write_word(soldier.data(), 0x54, static_cast<std::uint32_t>(family));
        CHECK(comm::eligible(owner.data(), soldier.data()) == (family >= 4 && family <= 8));
    }
    eq::write_word(soldier.data(), 0x54, 4);
    eq::write_word(soldier.data(), 0x44, 2);
    CHECK(!comm::eligible(owner.data(), soldier.data()));
    eq::write_word(soldier.data(), 0x44, 0);

    for (int slot = 0; slot < eq::device_count; ++slot) {
        CHECK(comm::set_comm(owner.data(), soldier.data(), slot));
        CHECK(comm::commander_has_comm(owner.data(), resolve));
        CHECK(eq::read_device(soldier.data(), slot) == -1);
        CHECK(eq::first_free_device(soldier.data()) != slot);
        int marked = 0;
        for (int i = 0; i < eq::device_count; ++i) marked += comm::is_comm_slot(soldier.data(), i);
        CHECK(marked == 1 && comm::comm_slot(soldier.data()) == slot);
    }
    CHECK(eq::read_word(soldier.data(), 0xb8) == 0xfeedcafeu);
    CHECK(eq::read_word(soldier.data(), 0x98) == 0x12345678u);
    CHECK(!eq::valid_type_id(comm::ui_type));
    const auto before_bad = soldier;
    CHECK(!eq::write_device(soldier.data(), 3, comm::ui_type));
    CHECK(!comm::set_comm(owner.data(), soldier.data(), 4));
    CHECK(!comm::set_comm(owner.data(), other.data(), 0));
    CHECK(soldier == before_bad);
    CHECK(eq::write_device(soldier.data(), 0, 208));
    CHECK(eq::write_device(soldier.data(), 1, 203));
    CHECK(eq::write_device(soldier.data(), 2, 204));
    CHECK(eq::first_free_device(soldier.data()) == -1);
    CHECK(eq::find_loadout(soldier.data(), -1) < eq::weapon_count);
    eq::clear_device_usage(soldier.data());
    CHECK(comm::is_comm_slot(soldier.data(), 3));
    Soldier clone{};
    std::memcpy(clone.data(), soldier.data(), eq::allocation_size);
    CHECK(comm::is_comm_slot(clone.data(), 3));
    CHECK(eq::write_device(soldier.data(), 3, 209));
    CHECK(comm::comm_slot(soldier.data()) == -1 && eq::read_device(soldier.data(), 3) == 209);
    CHECK(comm::set_comm(owner.data(), soldier.data(), 3));
    CHECK(eq::write_device(soldier.data(), 3, -1));
    CHECK(comm::comm_slot(soldier.data()) == -1);
    CHECK(comm::set_comm(owner.data(), soldier.data(), 3));
    eq::initialize_extra(soldier.data());
    CHECK(comm::comm_slot(soldier.data()) == -1 && eq::read_device(soldier.data(), 0) == 208);
    CHECK(comm::set_comm(owner.data(), soldier.data(), 0));
    eq::clear_loadout(soldier.data());
    CHECK(comm::comm_slot(soldier.data()) == -1 && eq::first_free_device(soldier.data()) == 0);

    CHECK(comm::set_comm(owner.data(), soldier.data(), 2));
    bind(owner, 36, other.data());
    bind(owner, 37, soldier.data());
    CHECK(!comm::commander_has_comm(owner.data(), resolve));
    CHECK(comm::revalidate(owner.data(), resolve));
    CHECK(comm::comm_slot(soldier.data()) == -1);
    bind(owner, 36, soldier.data());
    bind(owner, 37, other.data());
    CHECK(comm::set_comm(owner.data(), soldier.data(), 2));
    eq::write_word(other.data(), eq::comm_offset, 5);
    const auto unchanged = soldier;
    CHECK(!comm::revalidate(owner.data(), resolve) && soldier == unchanged);
    CHECK(eq::first_free_device(other.data()) == -1);
    comm::clear_comm(other.data());
    eq::write_word(soldier.data(), eq::device_offset(2), 203);
    CHECK(!comm::valid_metadata(soldier.data()));
    CHECK(!comm::revalidate(owner.data(), resolve));
    eq::write_device(soldier.data(), 2, -1);

    comm::SavedComm saved{};
    const auto good = section();
    CHECK(comm::parse_saved_section(good.data(), good.size(), saved));
    CHECK(saved[36] == 4 && saved[0] == 0 && saved[63] == 0);
    CHECK(comm::apply_saved(owner.data(), saved, resolve));
    CHECK(comm::is_comm_slot(soldier.data(), 3));
    const auto loaded_soldier = soldier;
    const auto loaded_other = other;
    auto invalid = saved;
    invalid[37] = 1;
    CHECK(!comm::apply_saved(owner.data(), invalid, resolve));
    CHECK(soldier == loaded_soldier && other == loaded_other);
    invalid = saved;
    invalid[36] = 5;
    CHECK(!comm::apply_saved(owner.data(), invalid, resolve));
    for (int omit : {0, 36, 63}) {
        const auto bad = section(omit);
        CHECK(!comm::parse_saved_section(bad.data(), bad.size(), saved));
    }
    for (const char* row : {"Version=1", "Version=2", "Unit0=0", "Unit64=0", "Unknown=0", "Unit1=01"}) {
        auto bad = good;
        bad.pop_back(); bad += row; bad += '\0'; bad += '\0';
        CHECK(!comm::parse_saved_section(bad.data(), bad.size(), saved));
        CHECK(saved[36] == 4 && saved[0] == 0);
    }
    for (const char* value : {"5", "214", "-1", "", "x", "1x", "99999999999999999"}) {
        auto bad = section(36);
        bad.pop_back(); bad += std::string("Unit36=") + value; bad += '\0'; bad += '\0';
        CHECK(!comm::parse_saved_section(bad.data(), bad.size(), saved));
    }
    CHECK(!comm::parse_saved_section(good.data(), good.size() - 2, saved));
    CHECK(!comm::parse_saved_section(nullptr, 0, saved));
    CHECK(comm::apply_saved(owner.data(), comm::SavedComm{}, resolve));
    CHECK(comm::comm_slot(soldier.data()) == -1);
    CHECK(comm::live_state(true, 1, true, false));
    CHECK(!comm::live_state(false, 1, true, false));
    CHECK(!comm::live_state(true, 0, true, false));
    CHECK(!comm::live_state(true, -1, true, false));
    CHECK(!comm::live_state(true, 1, false, false));
    CHECK(!comm::live_state(true, 1, true, true));
    std::printf("COMM equipment: %d checks passed\n", checks);
}
