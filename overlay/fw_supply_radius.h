#pragma once
#include <cmath>

namespace fw031::supply {
// The native drop checks the distance between centres. Double the complete
// radius, including the drop's footprint, without changing collision geometry.
inline float pickup_radius(float footprint, float margin) noexcept {
    const float radius = 2.f * (footprint + margin);
    return footprint >= 0.f && radius > 0.f && std::isfinite(radius) ? radius : 0.f;
}
} // namespace fw031::supply
