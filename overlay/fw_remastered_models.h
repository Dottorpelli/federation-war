#pragma once
#include "fw_model_focus.h"
#include "fw_visual_geometry_rules.h"

namespace fw_visual::geometry::remastered {

enum class Family : unsigned {none=0,cap_trooper=1,warrior=2,tanker=3};

// Native type names are PDO keys (5456e0 matches the 20-byte type field
// to the basename used by 5344a0). Exact keys only, never substring guesses.
// The pinned upstream model_names tests document both tcap setup/anims
// paths; objekte-einheiten.md documents the cwarm and tanker PDO keys.
// Do not match weapons, gibs, Royal Warrior, Hopper or arbitrary aliases.
inline constexpr Family family(std::string_view name) noexcept {
    if(same_model(name,"tcapmamanims")||same_model(name,"tcapfemanims")||
       same_model(name,"tcapmahsetup")||same_model(name,"tcapfehsetup"))
        return Family::cap_trooper;
    if(same_model(name,"cwarm")) return Family::warrior;
    if(same_model(name,"tanker")) return Family::tanker;
    return Family::none;
}
inline constexpr const char* label(Family f) noexcept {
    switch(f) {
    case Family::cap_trooper:return "cap-trooper";
    case Family::warrior:return "warrior";
    case Family::tanker:return "tanker";
    default:return "none";
    }
}
inline constexpr unsigned multiplier(Family f) noexcept {
    switch(f) {
    case Family::cap_trooper:return 6u;
    case Family::warrior:case Family::tanker:return 8u;
    default:return 4u;
    }
}
inline constexpr CurvePolicy base_curve(Family f) noexcept {
    CurvePolicy policy;
    policy.angle_weighted=f!=Family::none;
    return policy;
}
inline constexpr CurvePolicy curve(Family f) noexcept {
    // The armor profile excludes stronger bends, and the added detail
    // displaces only a small fraction of each already-refined edge.
    // Organic profiles admit more curvature; heavy Tanker plates use
    // an intermediate bend threshold and displacement.
    switch(f) {
    case Family::cap_trooper:return {.80f,.99995f,.12f,.050f,true,true};
    case Family::warrior:return {.55f,.99995f,.18f,.085f,true,true};
    case Family::tanker:return {.68f,.99995f,.15f,.065f,true,true};
    default:return {};
    }
}
inline constexpr Family selected(bool enabled,bool focus_active,unsigned passes,std::string_view name) noexcept {
    return enabled&&!focus_active&&passes==2u?family(name):Family::none;
}
inline Mesh extra(const Mesh& baseline,std::size_t native_faces,Family f,Limits limits) {
    if(f==Family::none||!native_faces||native_faces>4096u||!valid(baseline,limits)) return {};
    limits.triangles=std::min(limits.triangles,native_faces*multiplier(f));
    if(baseline.faces.size()>=limits.triangles) return {};
    // Exactly one extra generation pass, never more than the original
    // per-node driver bounds. All baseline vertices stay byte-identical.
    // No original vertices, locators, material handles or poses are edited.
    return refine(baseline,limits,curve(f));
}
} // namespace fw_visual::geometry::remastered
