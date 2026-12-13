#pragma once

#include "fw_ammo_capacity.h"
#include "fw_arsenal_upgrade.h"
#include "fw_equipment_layout.h"
#include "fw_platoon_layout.h"

#include <array>
#include <cstdint>
#include <cstring>
#include <limits>

namespace fw031::harness_upgrade {

// Keep the native Harness identity. The existing [UPGRADES] writer already
// persists every one of the 214 flags, including this previously unused flag.
inline constexpr int type_id = 203;
inline constexpr int upgrade_cost = 70;
inline constexpr int extra_ammo_percent = 50;
inline constexpr int points_offset = 0x158;
inline constexpr int flag_offset = platoon::upgrade_offset + type_id * 4;
inline constexpr int first_suit_type = 92;
inline constexpr int last_suit_type = 109;
inline constexpr const char* upgraded_name = "Combat Harness Mk II";
inline constexpr const char* upgraded_icon = "common/textures/harness2.ppm";

static_assert(type_id < platoon::upgrade_count);
static_assert(flag_offset + 4 <= platoon::allocation_size);

template<class T> inline T read(const void* value, int offset) noexcept {
    T out{};
    if (value) std::memcpy(&out, static_cast<const std::uint8_t*>(value) + offset, sizeof(T));
    return out;
}
template<class T> inline void write(void* value, int offset, T item) noexcept {
    if (value) std::memcpy(static_cast<std::uint8_t*>(value) + offset, &item, sizeof(T));
}

inline int* upgrade_entry() noexcept {
    static int entry[3] = {type_id, type_id, upgrade_cost};
    return entry;
}
inline bool owns(const void* platoon_data) noexcept {
    return platoon_data && read<std::int32_t>(platoon_data, flag_offset) == 1;
}
inline bool affordable(const void* platoon_data) noexcept {
    return platoon_data && read<std::int32_t>(platoon_data, flag_offset) == 0 &&
           read<std::int32_t>(platoon_data, points_offset) >= upgrade_cost;
}

// An upgrade dialog edits a clone. Only a purchase made in this dialog can be
// undone; an upgrade already present in the committed platoon cannot be sold.
// The native cheat option may allow a negative UP balance, just as for its
// original fourteen upgrades, but even that path must not overflow an int.
inline bool toggle_preview(const void* committed, void* preview, bool editable,
                           bool cheat = false) noexcept {
    if (!editable || !committed || !preview || committed == preview ||
        read<std::int32_t>(committed, flag_offset) != 0) return false;
    const auto flag = read<std::int32_t>(preview, flag_offset);
    const auto points = read<std::int32_t>(preview, points_offset);
    if (flag == 1) {
        if (points > (std::numeric_limits<std::int32_t>::max)() - upgrade_cost) return false;
        write(preview, points_offset, static_cast<std::int32_t>(points + upgrade_cost));
        write(preview, flag_offset, std::int32_t{0});
        return true;
    }
    if (flag != 0 || (!cheat && points < upgrade_cost) ||
        points < (std::numeric_limits<std::int32_t>::min)() + upgrade_cost) return false;
    write(preview, points_offset, static_cast<std::int32_t>(points - upgrade_cost));
    write(preview, flag_offset, std::int32_t{1});
    return true;
}

inline const char* item_name(const void* platoon_data, const char* native_name) noexcept {
    return arsenal::owns(platoon_data,arsenal::Upgrade::harness)?arsenal::harness_name:
        owns(platoon_data)?upgraded_name:native_name;
}
inline const char* icon_path(const void* platoon_data, const char* native_path) noexcept {
    return owns(platoon_data) ? upgraded_icon : native_path;
}

inline bool equipped(const void* soldier) noexcept {
    if (!soldier || read<std::int32_t>(soldier, 0x4c) != -1) return false;
    for (int device = 0; device < equipment::device_count; ++device)
        if (equipment::read_device(soldier, device) == type_id) return true;
    return false;
}
inline bool eligible(const void* platoon_data, const void* soldier) noexcept {
    return owns(platoon_data) && equipped(soldier);
}

// This input is the FINAL Mk I allowance, including the existing +30% mod
// allowance. Add 50%, rounding half a magazine upward: 13 -> 20, 10 -> 15.
// Native exceptions whose harness and ordinary clip limits are equal (e.g.
// nukes and sniper rifles) retain those limits. No live stock is read/written.
constexpr int ammunition_capacity(int harness_i, int native_ordinary,
                                  int native_harness, bool owner_eligible,bool mk_iii=false) noexcept {
    if (!owner_eligible || harness_i <= 0 || native_harness <= native_ordinary)
        return harness_i;
    const std::int64_t scaled = mk_iii?static_cast<std::int64_t>(harness_i)*2:
        (static_cast<std::int64_t>(harness_i)*3+1)/2;
    return scaled > ammo_capacity::maximum_per_weapon
        ? ammo_capacity::maximum_per_weapon : static_cast<int>(scaled);
}

// Use half the smallest positive suit ARM increment in the loaded catalog.
// Original data: Third Class Scout = +25 ARM, hence Mk II = +12.5 ARM.
// This is an equipment stat delta, before the same career/medal transform
// applied to suits; it neither changes hit points nor adds suit privileges.
inline float armour_bonus(const void* catalog) noexcept {
    if (!catalog) return 0.0f;
    float least = (std::numeric_limits<float>::max)();
    for (int type = first_suit_type; type <= last_suit_type; ++type) {
        const float value = read<float>(catalog, type * equipment::catalog_stride + 0x40);
        if (value > 0.0f && value < least) least = value;
    }
    return least < (std::numeric_limits<float>::max)() ? least * 0.5f : 0.0f;
}
inline void add_armour(const void* platoon_data, const void* soldier,
                       const void* catalog, float* stats) noexcept {
    if(stats&&eligible(platoon_data,soldier)) {
        const bool mk_iii=arsenal::owns(platoon_data,arsenal::Upgrade::harness);
        stats[6]+=armour_bonus(catalog)*(mk_iii?2.f:1.f);
        if(mk_iii) stats[4]*=1.f+0.01f*arsenal::harness_speed;
    }
}

// A synchronous setup/preview scope makes ownership explicit before the native
// deployment loop has published Soldier+0x40. It is never persisted or cached.
struct Context {
    const void* platoon_data = nullptr;
    const void* soldier = nullptr;
    const void* actor = nullptr;
};
inline Context& context() noexcept { static Context value; return value; }
class Scope {
    Context previous_;
public:
    explicit Scope(const void* platoon_data, const void* soldier = nullptr,
                   const void* actor = nullptr) noexcept : previous_(context()) {
        context() = {platoon_data, soldier, actor};
    }
    ~Scope() { context() = previous_; }
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;
};

} // namespace fw031::harness_upgrade
