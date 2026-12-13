#pragma once

#include <array>
#include <cstdint>
#include <cstring>

namespace fw031::equipment {

inline constexpr int weapon_count = 2;
inline constexpr int device_count = 4;
inline constexpr int loadout_count = weapon_count + device_count;
inline constexpr int legacy_device_count = 2;
inline constexpr int extra_device_count = device_count - legacy_device_count;
inline constexpr int legacy_allocation_size = 0xbc;
inline constexpr int consumed_offset = 0xc4;
inline constexpr int comm_offset = 0xc8;
inline constexpr int career_extra_awards_offset = 0xcc;
inline constexpr int career_extra_progress_offset = 0xd0;
// Extra award and role-progress DWORDs: separate from original 20 award bits.
inline constexpr int doctrine_offset = 0xd4;
inline constexpr int modules_offset = 0xd8;
// This tail travels with the soldier through roster swaps and platoon clones.
// It is independent of equipment resets, suit changes and mission-local flags.
inline constexpr int service_offset = 0xdc;
inline constexpr int marshal_offset = 0xe0;
inline constexpr int allocation_size = 0xe4;
inline constexpr int empty_device = -1;
inline constexpr int catalog_count = 214;
inline constexpr int catalog_stride = 0x9c;
inline constexpr int catalog_flags_offset = 0x94;
inline constexpr int save_version = 1;

inline constexpr std::array<int, device_count> device_offsets{{0x90, 0x94, 0xbc, 0xc0}};
inline constexpr std::array<int, loadout_count> loadout_offsets{{0x88, 0x8c, 0x90, 0x94, 0xbc, 0xc0}};

static_assert(sizeof(std::uint32_t) == 4 && sizeof(std::int32_t) == 4);
static_assert(loadout_count == 6 && device_count == 4);
static_assert(device_offsets[2] == legacy_allocation_size);
static_assert(device_offsets[3] + 4 == consumed_offset);
static_assert(consumed_offset + 4 == comm_offset);
static_assert(comm_offset + 4 == career_extra_awards_offset);
static_assert(career_extra_awards_offset + 4 == career_extra_progress_offset);
static_assert(career_extra_progress_offset + 4 == doctrine_offset);
static_assert(doctrine_offset + 4 == modules_offset);
static_assert(modules_offset + 4 == service_offset);
static_assert(service_offset + 4 == marshal_offset);
static_assert(marshal_offset + 4 == allocation_size);

constexpr bool valid_device_index(int index) noexcept {
    return index >= 0 && index < device_count;
}
constexpr bool valid_loadout_index(int index) noexcept {
    return index >= 0 && index < loadout_count;
}
constexpr int device_offset(int index) noexcept {
    return valid_device_index(index) ? device_offsets[static_cast<std::size_t>(index)] : -1;
}
constexpr int loadout_offset(int index) noexcept {
    return valid_loadout_index(index) ? loadout_offsets[static_cast<std::size_t>(index)] : -1;
}
constexpr bool valid_type_id(int value) noexcept {
    return value == empty_device || (value >= 0 && value < catalog_count);
}

// Soldier offsets are byte offsets, independent of host alignment or pointer size.
// +0x98..+0xb4 are native medals and +0xb8 is the existing career word.
inline std::uint32_t read_word(const void* soldier, int offset) noexcept {
    std::uint32_t value = 0;
    if (soldier && offset >= 0 && offset <= allocation_size - 4)
        std::memcpy(&value, static_cast<const std::uint8_t*>(soldier) + offset, 4);
    return value;
}
inline bool write_word(void* soldier, int offset, std::uint32_t value) noexcept {
    if (!soldier || offset < 0 || offset > allocation_size - 4) return false;
    std::memcpy(static_cast<std::uint8_t*>(soldier) + offset, &value, 4);
    return true;
}
// Original 4aea70/4aea90: last non--1 unit type in the three native
// fields starting at 0x48 (base, suit, specialist/vehicle override).
// 0x84 is the portrait index into table 592488, NOT a unit type.
inline int unit_type(const void* soldier) noexcept {
    if(!soldier) return -1;
    for(const int off:std::array<int,3>{{0x50,0x4c,0x48}}) {
        const auto type=read_word(soldier,off);
        if(type==0xffffffffu) continue;
        return type<static_cast<std::uint32_t>(catalog_count)?static_cast<int>(type):-1;
    }
    return -1;
}
// COMM is a mod-owned device. Its native type word is always -1; this separate
// word reserves one of the four device positions without indexing catalogue214.
// 0 means absent, 1..4 identify the reserved device position.
inline int comm_slot(const void* soldier) noexcept {
    const std::uint32_t value = read_word(soldier, comm_offset);
    return value >= 1u && value <= static_cast<std::uint32_t>(device_count)
        ? static_cast<int>(value) - 1 : -1;
}
inline bool comm_reserved(const void* soldier, int index) noexcept {
    return soldier && valid_device_index(index) && comm_slot(soldier) == index;
}
// Three bits per real device slot; bit 12 is mission-local trauma usage.
// V1 two-bit save words are migrated before writing this runtime layout.
inline constexpr unsigned module_slot_mask=0xfffu,trauma_used_mask=0x1000u;
inline unsigned module_at(const void* soldier,int slot) noexcept {
    return valid_device_index(slot)?(read_word(soldier,modules_offset)>>(3*slot))&7u:0u;
}
inline bool trauma_used(const void* soldier) noexcept {
    return (read_word(soldier,modules_offset)&trauma_used_mask)!=0;
}
inline bool mark_trauma_used(void* soldier) noexcept {
    return write_word(soldier,modules_offset,read_word(soldier,modules_offset)|trauma_used_mask);
}
inline void reset_trauma(void* soldier) noexcept {
    write_word(soldier,modules_offset,read_word(soldier,modules_offset)&~trauma_used_mask);
}
inline bool module_reserved(const void* soldier,int slot) noexcept {
    return module_at(soldier,slot)!=0u;
}
inline bool virtual_reserved(const void* soldier,int slot) noexcept {
    return comm_reserved(soldier,slot)||module_reserved(soldier,slot);
}
inline bool clear_module(void* soldier,int slot) noexcept {
    if(!soldier||!valid_device_index(slot)) return false;
    const auto mask=(7u<<(3*slot))|(module_at(soldier,slot)==3u?trauma_used_mask:0u);
    return write_word(soldier,modules_offset,read_word(soldier,modules_offset)&~mask);
}
inline int read_loadout(const void* soldier, int index) noexcept {
    if (!soldier || !valid_loadout_index(index)) return empty_device;
    std::int32_t value = empty_device;
    std::memcpy(&value, static_cast<const std::uint8_t*>(soldier) + loadout_offset(index), 4);
    return value;
}
inline bool write_loadout(void* soldier, int index, int value) noexcept {
    if (!soldier || !valid_loadout_index(index) || !valid_type_id(value)) return false;
    // Both replacement with a native item and an explicit unequip release the
    // virtual device. set_comm writes the empty native word before reserving it.
    if(index>=weapon_count) {
        const int slot=index-weapon_count;
        if(comm_reserved(soldier,slot)) write_word(soldier,comm_offset,0);
        clear_module(soldier,slot);
    }
    const auto word = static_cast<std::int32_t>(value);
    std::memcpy(static_cast<std::uint8_t*>(soldier) + loadout_offset(index), &word, 4);
    return true;
}
inline int read_device(const void* soldier, int index) noexcept {
    return valid_device_index(index) ? read_loadout(soldier, index + weapon_count) : empty_device;
}
inline bool write_device(void* soldier, int index, int value) noexcept {
    return valid_device_index(index) && write_loadout(soldier, index + weapon_count, value);
}
inline int first_free_device(const void* soldier) noexcept {
    if (!soldier) return -1;
    if (read_word(soldier, comm_offset) > static_cast<std::uint32_t>(device_count)) return -1;
    for (int i = 0; i < device_count; ++i)
        if (!virtual_reserved(soldier, i) && read_device(soldier, i) == empty_device) return i;
    return -1;
}
inline int find_loadout(const void* soldier, int value) noexcept {
    if (!soldier) return -1;
    for (int i = 0; i < loadout_count; ++i)
        if (!(value == empty_device && i >= weapon_count && virtual_reserved(soldier, i - weapon_count)) &&
            read_loadout(soldier, i) == value) return i;
    return -1;
}

// Keep native flags 0x80/0x100 for the original two devices. The new devices
// use an appended word, so no unrelated native flag gains another meaning.
constexpr int usage_offset(int index) noexcept {
    return valid_device_index(index) ? (index < legacy_device_count ? 0x44 : consumed_offset) : -1;
}
constexpr std::uint32_t usage_mask(int index) noexcept {
    return !valid_device_index(index) ? 0u
           : index < legacy_device_count ? 0x80u << index
           : 1u << (index - legacy_device_count);
}
inline bool device_used(const void* soldier, int index) noexcept {
    return soldier && valid_device_index(index) &&
           (read_word(soldier, usage_offset(index)) & usage_mask(index)) != 0;
}
inline bool set_device_used(void* soldier, int index, bool used) noexcept {
    if (!soldier || !valid_device_index(index)) return false;
    const int offset = usage_offset(index);
    const std::uint32_t mask = usage_mask(index);
    const std::uint32_t old = read_word(soldier, offset);
    return write_word(soldier, offset, used ? old | mask : old & ~mask);
}
inline void clear_device_usage(void* soldier) noexcept {
    if (!soldier) return;
    write_word(soldier, 0x44, read_word(soldier, 0x44) & ~0x180u);
    write_word(soldier, consumed_offset, 0);
}
inline void initialize_extra(void* soldier) noexcept {
    if (!soldier) return;
    write_word(soldier, comm_offset, 0);
    write_word(soldier, modules_offset, 0);
    for (int i = legacy_device_count; i < device_count; ++i)
        write_device(soldier, i, empty_device);
    write_word(soldier, consumed_offset, 0);
}
inline void clear_loadout(void* soldier) noexcept {
    if (!soldier) return;
    write_word(soldier, comm_offset, 0);
    write_word(soldier, modules_offset, 0);
    for (int i = 0; i < loadout_count; ++i) write_loadout(soldier, i, empty_device);
    clear_device_usage(soldier);
}

inline bool valid_catalog_device(int value, const void* catalog) noexcept {
    if (value == empty_device) return true;
    if (!catalog || value < 0 || value >= catalog_count) return false;
    std::uint32_t flags = 0;
    std::memcpy(&flags, static_cast<const std::uint8_t*>(catalog) +
               value * catalog_stride + catalog_flags_offset, 4);
    return (flags & 0x20u) != 0;
}

} // namespace fw031::equipment
