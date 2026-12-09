#pragma once

#include <cstdint>
#include <limits>

namespace fw031::ammo_capacity {

inline constexpr int catalog_count = 214;
inline constexpr int increase_numerator = 13;
inline constexpr int increase_denominator = 10;
// Native dual mounts double this value, and two weapons can share one reserve.
inline constexpr int maximum_per_weapon = (std::numeric_limits<int>::max)() / 2;

constexpr bool valid_type(int type) noexcept {
    return type >= 0 && type < catalog_count;
}

constexpr bool finite_carried_ammo(std::uint32_t weapon_flags,
                                   std::uint32_t ammo_flags,
                                   float rounds_per_magazine) noexcept {
    return (weapon_flags & 0x10008u) == 0x10008u &&
           (weapon_flags & 0x20u) == 0 &&
           (ammo_flags & 0x40u) != 0 &&
           rounds_per_magazine > 0.0f &&
           rounds_per_magazine <= (std::numeric_limits<float>::max)();
}

// Native reserves contain whole magazines (+0x68), separate from the loaded
// magazine's rounds (+0x98). Round the original allowance to the nearest whole
// magazine, with ties up: 5 -> 7, 10 -> 13, 4 -> 5, 8 -> 10, 1 -> 1.
// This function never changes the loaded magazine, live stock, or source table.
constexpr int carrying_allowance(int native_magazines,
                                 std::uint32_t weapon_flags,
                                 std::uint32_t ammo_flags,
                                 float rounds_per_magazine) noexcept {
    if (native_magazines <= 0 ||
        !finite_carried_ammo(weapon_flags, ammo_flags, rounds_per_magazine))
        return native_magazines;
    const std::int64_t scaled =
        (static_cast<std::int64_t>(native_magazines) * increase_numerator +
         increase_denominator / 2) / increase_denominator;
    return scaled > maximum_per_weapon ? maximum_per_weapon : static_cast<int>(scaled);
}

} // namespace fw031::ammo_capacity
