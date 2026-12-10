#pragma once

#include "fw_equipment_core.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace fw031::equipment_extensions {

inline constexpr int ui_type = 214; // UI record only: never a native catalogue ID.
inline constexpr int save_version = 1;
inline constexpr const char* save_section = "FWCommV1";
inline constexpr const char* backup_suffix = ".pre-comm-v1.bak";
using SavedComm = std::array<std::uint32_t, platoon::total_count>;

static_assert(platoon::total_count == 64);
static_assert(platoon::active_offset == 0x1f4);
static_assert(ui_type == equipment::catalog_count && !equipment::valid_type_id(ui_type));

constexpr bool eligible_state(bool exact_commander, int family, std::uint32_t flags) noexcept {
    return exact_commander && family >= 4 && family <= 8 && (flags & 2u) == 0;
}
constexpr bool live_state(bool equipped, int entity_id, bool controller_present, bool dead) noexcept {
    return equipped && entity_id > 0 && controller_present && !dead;
}
inline std::uint32_t roster_word(const void* owner, int index) noexcept {
    std::uint32_t value = 0;
    if (owner && platoon::valid_slot(index))
        std::memcpy(&value, static_cast<const std::uint8_t*>(owner) + platoon::slot_offset(index), 4);
    return value;
}
inline void* native_pointer(std::uint32_t word) noexcept {
    return reinterpret_cast<void*>(static_cast<std::uintptr_t>(word));
}
inline void* soldier_at(const void* owner, int index) noexcept {
    return native_pointer(roster_word(owner, index));
}
inline void* commander(const void* owner) noexcept {
    return soldier_at(owner, platoon::deployed_slot(0));
}
inline bool eligible(const void* owner, const void* soldier) noexcept {
    if (!owner || !soldier || *static_cast<const std::uint8_t*>(soldier) == 0) return false;
    const auto address = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(soldier));
    return eligible_state(address != 0 && roster_word(owner, platoon::deployed_slot(0)) == address,
        static_cast<int>(equipment::read_word(soldier, 0x54)), equipment::read_word(soldier, 0x44));
}
inline int comm_slot(const void* soldier) noexcept { return equipment::comm_slot(soldier); }
inline bool is_comm_slot(const void* soldier, int slot) noexcept {
    return equipment::comm_reserved(soldier, slot) &&
        equipment::read_device(soldier, slot) == equipment::empty_device;
}
inline bool valid_metadata(const void* soldier) noexcept {
    const auto word = equipment::read_word(soldier, equipment::comm_offset);
    return word == 0 || (word <= static_cast<std::uint32_t>(equipment::device_count) &&
                        is_comm_slot(soldier, static_cast<int>(word) - 1));
}
inline void clear_comm(void* soldier) noexcept {
    equipment::write_word(soldier, equipment::comm_offset, 0);
}
inline bool set_comm(const void* owner, void* soldier, int slot) noexcept {
    if (!eligible(owner, soldier) || !equipment::valid_device_index(slot) || !valid_metadata(soldier))
        return false;
    if (!equipment::write_device(soldier, slot, equipment::empty_device)) return false;
    equipment::set_device_used(soldier, slot, false);
    return equipment::write_word(soldier, equipment::comm_offset, static_cast<std::uint32_t>(slot + 1));
}
inline bool has_comm(const void* owner, const void* soldier) noexcept {
    return eligible(owner, soldier) && is_comm_slot(soldier, comm_slot(soldier));
}
// Resolver overloads make the native32-bit roster contract testable on a
//64-bit host without truncating/dereferencing host pointers.
template<class Resolve>
inline bool commander_has_comm(const void* owner, Resolve resolve) noexcept {
    return has_comm(owner, resolve(roster_word(owner, platoon::deployed_slot(0))));
}
inline bool commander_has_comm(const void* owner) noexcept {
    return commander_has_comm(owner, native_pointer);
}
template<class Resolve>
inline bool validate_loadouts(const void* owner, Resolve resolve) noexcept {
    if (!owner) return false;
    for (int i = 0; i < platoon::total_count; ++i)
        if (!valid_metadata(resolve(roster_word(owner, i)))) return false;
    return true;
}
inline bool validate_loadouts(const void* owner) noexcept {
    return validate_loadouts(owner, native_pointer);
}
// Role changes can move a former commander into reserve. Release his virtual
// device instead of letting an ineligible owner retain an occupied slot. Check
// every representation first; a corrupt word or a native-item conflict is not
// silently repaired or allowed to destroy that real item.
template<class Resolve>
inline bool revalidate(const void* owner, Resolve resolve) noexcept {
    if (!validate_loadouts(owner, resolve)) return false;
    for (int i = 0; i < platoon::total_count; ++i) {
        void* const soldier = resolve(roster_word(owner, i));
        if (soldier && !eligible(owner, soldier)) clear_comm(soldier);
    }
    return true;
}
inline bool revalidate(const void* owner) noexcept { return revalidate(owner, native_pointer); }

inline bool comm_section_name(const char* name) noexcept {
    const char* prefix = "FWComm";
    if (!name) return false;
    while (*prefix) {
        if (equipment::ascii_lower(*name) != equipment::ascii_lower(*prefix)) return false;
        ++name;
        ++prefix;
    }
    return true;
}
// Win32 profile sections contain NUL-separated rows followed by a final NUL.
// Every roster position is explicit, including empty/dead/reserve owners.
inline bool parse_saved_section(const char* entries, std::size_t capacity, SavedComm& out) noexcept {
    if (!entries || capacity < 2) return false;
    SavedComm parsed{};
    std::array<bool, platoon::total_count> seen{};
    bool version_seen = false;
    std::size_t offset = 0;
    while (offset < capacity && entries[offset] != '\0') {
        const char* const row = entries + offset;
        std::size_t length = 0;
        while (offset + length < capacity && row[length] != '\0') ++length;
        if (offset + length >= capacity) return false;
        if (length == 9 && equipment::ascii_equal(row, "Version=1")) {
            if (version_seen) return false;
            version_seen = true;
        } else {
            if (length < 7 || equipment::ascii_lower(row[0]) != 'u' ||
                equipment::ascii_lower(row[1]) != 'n' || equipment::ascii_lower(row[2]) != 'i' ||
                equipment::ascii_lower(row[3]) != 't') return false;
            const char* cursor = row + 4;
            if (*cursor < '0' || *cursor > '9') return false;
            unsigned index = 0;
            while (*cursor >= '0' && *cursor <= '9') {
                index = index * 10u + static_cast<unsigned>(*cursor - '0');
                if (index >= static_cast<unsigned>(platoon::total_count)) return false;
                ++cursor;
            }
            if (*cursor++ != '=' || seen[index]) return false;
            if (*cursor < '0' || *cursor > '4' || cursor[1] != '\0') return false;
            parsed[index] = static_cast<unsigned>(*cursor - '0');
            seen[index] = true;
        }
        offset += length + 1;
    }
    if (offset >= capacity || !version_seen) return false;
    for (bool present : seen) if (!present) return false;
    out = parsed;
    return true;
}
template<class Resolve>
inline bool apply_saved(const void* owner, const SavedComm& values, Resolve resolve) noexcept {
    if (!owner) return false;
    for (int i = 0; i < platoon::total_count; ++i) {
        const auto value = values[static_cast<std::size_t>(i)];
        void* const soldier = resolve(roster_word(owner, i));
        if (value > static_cast<std::uint32_t>(equipment::device_count)) return false;
        if (value != 0 && (!equipment::persisted_soldier(soldier) || !eligible(owner, soldier) ||
            equipment::read_device(soldier, static_cast<int>(value) - 1) != equipment::empty_device))
            return false;
    }
    for (int i = 0; i < platoon::total_count; ++i)
        equipment::write_word(resolve(roster_word(owner, i)), equipment::comm_offset,
                              values[static_cast<std::size_t>(i)]);
    return true;
}
inline bool apply_saved(const void* owner, const SavedComm& values) noexcept {
    return apply_saved(owner, values, native_pointer);
}

} // namespace fw031::equipment_extensions
