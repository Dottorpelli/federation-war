#pragma once
#include <cmath>
#include <cstddef>

// Mission-local tuning for the engineer's Lay Mines action (catalog 169).
// Keep the cost on the original equipment object. The display, loads and
// save format use that same cost. Only this invocation sees the larger set.
namespace fw031::engineer {
constexpr int ability=169;
constexpr bool suit(int id) noexcept {return id==116||id==117;}
constexpr bool eligible(bool enabled,int action,int actor,int roster) noexcept {
    return enabled&&action==ability&&suit(actor)&&suit(roster);
}
struct Placement {
    float reach,rate,negative_count,left,span,spread;
    unsigned placed=0;
};
static_assert(offsetof(Placement,reach)==0&&offsetof(Placement,rate)==4&&
              offsetof(Placement,negative_count)==8&&offsetof(Placement,left)==12&&
              offsetof(Placement,span)==16&&offsetof(Placement,spread)==20&&
              offsetof(Placement,placed)==24&&sizeof(Placement)==28);
inline float extend(float reach) noexcept {
    return reach>0.f&&std::isfinite(reach*1.5f)?reach*1.5f:reach;
}
inline Placement settings(bool active,float reach,float rate,float cost,float span,float spread) noexcept {
    Placement result{reach,rate,cost,-7.5f,span,spread};
    if(!active||!(cost<0&&cost>=-32.f)||std::trunc(cost)!=cost||
       !(rate>0.f&&std::isfinite(rate*2.f))||!(reach>0.f&&std::isfinite(reach*1.5f))) return result;
    result.reach=extend(reach);
    result.rate*=2.f;
    result.negative_count*=2.f;
    result.left*=1.5f;
    result.span*=1.5f;
    result.spread*=1.5f;
    return result;
}
} // namespace fw031::engineer
