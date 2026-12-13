#pragma once

#include <cmath>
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

// Grants transfer one whole magazine out of the reserve into each empty
// slot. A partially used magazine still occupies that slot at a supply point.
constexpr int carried(int reserve, int mounted) noexcept {
    constexpr int limit = (std::numeric_limits<int>::max)();
    return reserve > limit - mounted ? limit : reserve + mounted;
}

// The HUD also answers "can this slot still be used?". A distinct empty
// slot cannot spend its sibling's loaded rounds. A twin mount is one item.
constexpr double pool_fraction(int reserve, double per_reserve, double loaded,
                               int allowance, double per_magazine, bool usable) noexcept {
    if (!usable && reserve == 0) return 0.0;
    const double full = static_cast<double>(allowance) * per_magazine;
    const double current = static_cast<double>(reserve) * per_reserve + loaded;
    if (!(full > 0.0) || !(current > 0.0)) return 0.0;
    return current < full ? current / full : 1.0; // Older saves can hold surplus stock.
}

// A native 0x261 call returns the number of whole purchases, rounded down
// for twins. Capture its own controller during the synchronous query so
// the supply code can re-read the exact same configured capacity afterwards.
// No pointer survives the supply loop iteration or crosses a thread.
class SupplyQuery {
    inline static thread_local SupplyQuery* pending_ = nullptr;
    SupplyQuery* previous_ = pending_;
public:
    void* const owner;
    const int kind;
    const int ammo;
    const float opening;
    void* controller = nullptr;
    SupplyQuery(void* actor, int item, int resource, float budget) noexcept
        : owner(actor), kind(item), ammo(resource), opening(budget) { pending_ = this; }
    ~SupplyQuery() { pending_ = previous_; }
    SupplyQuery(const SupplyQuery&) = delete;
    SupplyQuery& operator=(const SupplyQuery&) = delete;
    static void observe(void* actor, int item, int resource, void* context) noexcept {
        auto* request = pending_;
        if (request && request->owner == actor && request->kind == item &&
            request->ammo == resource && !request->controller)
            request->controller = context;
    }
};

// Keep the catalogue rate per native purchase. A twin purchase covers two
// magazines. Reject invalid balances and charges too small to debit at all.
inline bool pay_fraction(float& balance, float rate, bool twin, double fraction, float opening) noexcept {
    if (!(balance > 0.f && rate > 0.f && fraction > 0.0 && fraction <= 1.0) ||
        !std::isfinite(balance) || !std::isfinite(rate)) return false;
    const float price = static_cast<float>(rate * (twin ? 0.5 : 1.0) * fraction);
    if (!(price > 0.f)) return false;
    // The native balance is a float. Compare a final combined invoice at
    // that same precision, e.g. 50 + 1/3 can leave slightly less than 1/3.
    const float invoice = (opening - balance) + price;
    const bool exact = opening > balance && invoice == opening;
    if (price > balance && !exact) return false;
    const float remaining = exact ? 0.f : balance - price;
    if (!(remaining < balance)) return false;
    balance = remaining;
    return true;
}

bool finish_resupply(const SupplyQuery& request, void* selected, float& balance);

} // namespace fw031::ammo_capacity
