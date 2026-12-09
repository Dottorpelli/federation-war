#pragma once
// Native adaptive terrain policy, isolated from heightfield and collision data.
// In the pinned driver, terrain setup recomputes t+0x1dd4 every frame. This
// coefficient is consumed by node metrics (0x10013570) and the render-only
// point-distance test (0x10013b80). Smaller positive values retain more of the
// existing grid; no new points, heights, surface normals or BSP data are made.
#include <algorithm>
#include <cmath>

namespace fw031::terrain_hd {
inline int detail_percent(int value) { return std::clamp(value,100,250); }
inline int effective_detail_percent(int configured,bool quality_preset) {
    // Promote only the old shipping default. A deliberate custom value, or
    // QualityPreset=0, retains the requested policy within the finite cap.
    return detail_percent(quality_preset && configured==150 ? 225 : configured);
}
inline float render_factor(float native,bool enabled,int percent) {
    const int amount=detail_percent(percent);
    // Keep Classic bit-exact and preserve unusual upstream values instead of
    // converting a malformed input into a new rendering policy.
    if(!enabled || amount==100 || !std::isfinite(native) || !(native>0.f)) return native;
    const float result=native*(100.f/static_cast<float>(amount));
    return std::isfinite(result) && result>0.f ? result : native;
}
} // namespace fw031::terrain_hd
