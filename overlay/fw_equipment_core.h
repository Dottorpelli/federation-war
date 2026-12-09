#pragma once

#include "fw_equipment_layout.h"
#include "fw_platoon_layout.h"

namespace fw031::equipment {

struct ExtraLoadout {
    int third = empty_device;
    int fourth = empty_device;
};

using SavedLoadouts = std::array<ExtraLoadout, platoon::total_count>;

constexpr char ascii_lower(char c) noexcept {
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c + ('a' - 'A')) : c;
}
inline bool ascii_equal(const char* a, const char* b) noexcept {
    if (!a || !b) return false;
    while (*a && *b && ascii_lower(*a) == ascii_lower(*b)) { ++a; ++b; }
    return *a == '\0' && *b == '\0';
}
inline bool equipment_section_name(const char* name) noexcept {
    const char* prefix = "FWEquipment";
    if (!name) return false;
    while (*prefix) {
        if (ascii_lower(*name) != ascii_lower(*prefix)) return false;
        ++name;
        ++prefix;
    }
    return true;
}

// The versioned save stores two catalog IDs, not pointers or consumed state.
// Native save/load already restores devices ready for the next deployment.
inline bool parse_saved_id(const char*& cursor, int& value) noexcept {
    if (!cursor || !*cursor) return false;
    if (cursor[0] == '-' && cursor[1] == '1') {
        cursor += 2;
        value = empty_device;
        return true;
    }
    if (*cursor < '0' || *cursor > '9') return false;
    unsigned n = 0;
    while (*cursor >= '0' && *cursor <= '9') {
        n = n * 10u + static_cast<unsigned>(*cursor - '0');
        if (n >= static_cast<unsigned>(catalog_count)) return false;
        ++cursor;
    }
    value = static_cast<int>(n);
    return true;
}
inline bool parse_extra_pair(const char* text, ExtraLoadout& out) noexcept {
    ExtraLoadout parsed;
    const char* cursor = text;
    if (!parse_saved_id(cursor, parsed.third) || *cursor != ',') return false;
    ++cursor;
    if (!parse_saved_id(cursor, parsed.fourth) || *cursor != '\0') return false;
    out = parsed;
    return true;
}
inline bool empty_extra(const ExtraLoadout& value) noexcept {
    return value.third == empty_device && value.fourth == empty_device;
}
inline ExtraLoadout extra_loadout(const void* soldier) noexcept {
    return {read_device(soldier, 2), read_device(soldier, 3)};
}
inline bool valid_extra(const ExtraLoadout& value, const void* catalog) noexcept {
    return valid_catalog_device(value.third, catalog) && valid_catalog_device(value.fourth, catalog);
}
inline bool apply_extra(void* soldier, const ExtraLoadout& value, const void* catalog) noexcept {
    if (!soldier || !valid_extra(value, catalog)) return false;
    write_device(soldier, 2, value.third);
    write_device(soldier, 3, value.fourth);
    write_word(soldier, consumed_offset, 0);
    return true;
}

// GetPrivateProfileSection returns a double-NUL-terminated list. Reject missing,
// repeated or unknown rows before mutating any soldier. Each of the 64 owner
// positions is explicit, including empty positions and the fourth specialist.
inline bool parse_saved_section(const char* entries, std::size_t capacity, SavedLoadouts& out) noexcept {
    if (!entries || capacity < 2) return false;
    SavedLoadouts parsed{};
    std::array<bool, platoon::total_count> seen{};
    bool version_seen = false;
    std::size_t offset = 0;
    while (offset < capacity && entries[offset] != '\0') {
        const char* row = entries + offset;
        std::size_t length = 0;
        while (offset + length < capacity && row[length] != '\0') ++length;
        if (offset + length >= capacity) return false;
        if (length == 9 && ascii_lower(row[0]) == 'v' && ascii_lower(row[1]) == 'e' &&
            ascii_lower(row[2]) == 'r' && ascii_lower(row[3]) == 's' && ascii_lower(row[4]) == 'i' &&
            ascii_lower(row[5]) == 'o' && ascii_lower(row[6]) == 'n' && row[7] == '=' && row[8] == '1') {
            if (version_seen) return false;
            version_seen = true;
        } else {
            if (length < 8 || ascii_lower(row[0]) != 'u' || ascii_lower(row[1]) != 'n' ||
                ascii_lower(row[2]) != 'i' || ascii_lower(row[3]) != 't') return false;
            const char* cursor = row + 4;
            if (*cursor < '0' || *cursor > '9') return false;
            unsigned index = 0;
            while (*cursor >= '0' && *cursor <= '9') {
                index = index * 10u + static_cast<unsigned>(*cursor - '0');
                if (index >= static_cast<unsigned>(platoon::total_count)) return false;
                ++cursor;
            }
            if (*cursor != '=' || seen[index]) return false;
            ++cursor;
            if (!parse_extra_pair(cursor, parsed[index])) return false;
            seen[index] = true;
        }
        offset += length + 1;
    }
    if (offset >= capacity || !version_seen) return false;
    for (bool present : seen) if (!present) return false;
    out = parsed;
    return true;
}

inline bool persisted_soldier(const void* soldier) noexcept {
    return soldier && *static_cast<const std::uint8_t*>(soldier) != 0 &&
           (read_word(soldier, 0x44) & 4u) == 0;
}

} // namespace fw031::equipment
