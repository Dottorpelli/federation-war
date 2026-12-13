#pragma once
// Synthetic shared-scene fixture used by both CPU/native and GPU gates.
#include "fw_shared_shadow_scene.h"
namespace fw031::shadow_lab::shared_scene::fixtures {
inline bool populate(Scene& scene,bool reverse=false) {
    const std::array<Triangle,2> receiving{{
        Triangle{{{-.2,-.2,0},{.4,-.2,0},{.1,.4,0}}},
        Triangle{{{5.8,-.2,0},{6.4,-.2,0},{6.1,.4,0}}}}};
    // A roof owned by the receiving node itself must never appear in
    // either additional caster set, even over the second probe.
    const std::array<Triangle,4> own{{receiving[0],receiving[1],
        Triangle{{{5,-1,3},{7,-1,3},{7,1,3}}},
        Triangle{{{5,-1,3},{7,1,3},{5,1,3}}}}};
    const std::array<Receiver,2> receivers{{
        {0,{{.137,.193,0},{0,0,1},true}},
        {1,{{6.137,.193,0},{0,0,1},true}}}};
    const auto roof=[](double x,double z) {
        return std::array<Triangle,2>{{
            Triangle{{{x-2,-2,z},{x+2,-2,z},{x+2,2,z}}},
            Triangle{{{x-2,-2,z},{x+2,2,z},{x-2,2,z}}}}};
    };
    const auto sibling=roof(0,4),other=roof(0,6),unrelated=roof(100,8);
    if(reverse) return scene.append(3,unrelated,{})&&scene.append(2,other,{})&&
        scene.append(1,sibling,{})&&scene.append(1,own,receivers);
    return scene.append(1,own,receivers)&&scene.append(1,sibling,{})&&
           scene.append(2,other,{})&&scene.append(3,unrelated,{});
}
} // namespace fw031::shadow_lab::shared_scene::fixtures
