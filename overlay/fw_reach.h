#pragma once
#include <cmath>
#include <cstdint>
#include <limits>

namespace fw031::reach {
// Catalog indices in re-stta 0.3.2. Only equipment on a verified player
// roster entry is eligible. Abilities and the double mount itself are not.
constexpr bool trooper(int kind) noexcept {
    return (kind >= 92 && kind <= 109) || (kind >= 116 && kind <= 134) ||
           (kind >= 211 && kind <= 213);
}
constexpr bool ranged(int kind) noexcept {
    return (kind >= 156 && kind <= 161) || (kind >= 165 && kind <= 168) ||
           (kind >= 170 && kind <= 173) || (kind >= 176 && kind <= 179) ||
           kind == 185 || (kind >= 188 && kind <= 192) || (kind >= 197 && kind <= 200);
}
inline float extend(float previous, int kind, bool enabled) noexcept {
    if (!enabled || !ranged(kind) || !(previous > 0.f) || !std::isfinite(previous)) return previous;
    // Bound the product before it is narrowed, even for an extreme modded
    // input. A finite float times either multiplier always fits in double.
    const double result = static_cast<double>(previous) * (kind == 156 || kind == 157 ? 1.30 : 1.25);
    if (result > (std::numeric_limits<float>::max)()) return previous;
    return static_cast<float>(result);
}
inline float contact(float sight, float reach) noexcept {
    return sight > 0.f && reach > sight && std::isfinite(reach) ? reach : sight;
}

// The native grid reads the radius both when selecting cells and in its
// synchronous x87 callback. Restore the exact field before leaving the query.
class QueryRadius {
    float* changed_ = nullptr;
    float original_ = 0.f;
public:
    // An active ammo drop can scan for pickups with no sight of its own.
    // Keep zero sight disabled for every ordinary contact query.
    QueryRadius(float& field, float radius, bool allow_zero = false) noexcept {
        if ((field > 0.f || (allow_zero && field == 0.f)) && radius > field && std::isfinite(radius)) {
            changed_ = &field;
            original_ = field;
            field = radius;
        }
    }
    QueryRadius(const QueryRadius&) = delete;
    QueryRadius& operator=(const QueryRadius&) = delete;
    ~QueryRadius() { if (changed_) *changed_ = original_; }
};
} // namespace fw031::reach
