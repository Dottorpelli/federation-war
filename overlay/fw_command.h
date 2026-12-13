#pragma once
#include "fw_career_rules.h"
#include "fw_doctrine.h"
#include "fw_modules.h"
#include <cmath>
#include <cstdint>

namespace fw031::command {
// Roster sections, not mutable selection hotkeys. Each group consists of six
// ordinary slots and its associated specialist slot. Only the first ordinary
// slot can lead. No second leader or proximity stacking.
constexpr int squad_for(int deployed) noexcept {
    return deployed<0||deployed>=platoon::deployed_count?-1:
        deployed<platoon::ordinary_count?deployed/platoon::squad_ordinary_count:
            deployed-platoon::ordinary_count;
}
struct Bonus {
    int accuracy=0,range=0;
    bool operator==(const Bonus&) const = default;
};
struct Preview {
    int squad=-1;
    bool issuing=false;
    int grade=-1;
    int tier=0;
    bool uplink=false;
    Bonus bonus{};
    bool operator==(const Preview&) const = default;
};
constexpr Bonus rank_bonus(int grade) noexcept {
    return grade<5||grade>14?Bonus{}:
           grade==5?Bonus{5,0}:grade<=7?Bonus{10,0}:
           grade==8?Bonus{15,0}:Bonus{20,10};
}
constexpr Bonus uplink_bonus(bool installed) noexcept {
    return installed?Bonus{10,5}:Bonus{};
}
constexpr int leadership_hit(int tier) noexcept {return 2*tier;}
constexpr float radius(bool uplink) noexcept {return uplink?45.f:30.f;}
namespace detail {
struct Assignment {
    int squad=-1;
    bool issuing=false;
    const void* leader=nullptr;
};
inline Assignment assignment(const void* owner,const void* soldier) noexcept {
    for(int i=0;i<platoon::deployed_count;++i) {
        if(modules::soldier_at(owner,platoon::deployed_slot(i))!=soldier) continue;
        const int squad=squad_for(i);
        const int first=platoon::squad_member(squad,0);
        if(i==first) return {squad,true,soldier};
        return {squad,false,modules::soldier_at(owner,platoon::deployed_slot(first))};
    }
    return {};
}
inline Preview benefits(const Rules& rules,const void* owner,const Assignment& assigned) noexcept {
    Preview out{};
    out.squad=assigned.squad;
    out.issuing=assigned.issuing;
    const auto* leader=assigned.leader;
    if(!modules::eligible(leader)) return out;
    const int family=arsenal::read<int>(leader,0x54);
    if(family<3||family>8) return out;
    out.grade=grade(rules,family,arsenal::read<int>(leader,0x7c));
    out.tier=doctrine::tier(doctrine::word(leader),doctrine::Role::leader);
    out.uplink=modules::equipped(owner,leader,modules::Kind::uplink);
    out.bonus=rank_bonus(out.grade);
    const auto link=uplink_bonus(out.uplink);
    out.bonus.accuracy+=leadership_hit(out.tier)+link.accuracy;
    out.bonus.range+=link.range;
    return out;
}
} // namespace detail
// Planning reports the potential squad effect, including what a leader
// grants to others. Roster field +0x40 is not a live actor ID here.
inline Preview preview(const Rules& rules,const void* owner,const void* soldier) noexcept {
    if(!rules.enabled||!owner||!equipment::persisted_soldier(soldier)||
       (equipment::read_word(soldier,0x44)&2u)) return {};
    return detail::benefits(rules,owner,detail::assignment(owner,soldier));
}
inline bool within(const void* a,const void* b,float limit) noexcept {
    if(!a||!b) return false;
    double sum=0.;
    for(int i=0;i<3;++i) {
        const double x=arsenal::read<float>(a,0x20+i*4),y=arsenal::read<float>(b,0x20+i*4);
        if(!std::isfinite(x)||!std::isfinite(y)) return false;
        const double d=x-y;sum+=d*d;
    }
    return sum<=static_cast<double>(limit)*limit;
}
// Scoped to a single native callback. Only reuse the id/pointer pair
// just obtained from lookup. Validate live state on every use. A second
// unit (e.g. the leader) still goes through the native resolver.
template<class Lookup>
inline auto resolved_lookup(int id,const void* actor,Lookup lookup) noexcept {
    return [=](int requested)->const void* {
        return requested==id?actor:lookup(requested);
    };
}
template<class Lookup>
inline const void* live_actor(const void* soldier,Lookup lookup) noexcept {
    // 0x4f26e0 marks an evacuated soldier before the queued 0x114 removal.
    // The actor can still resolve during that interval, despite having left.
    if(!equipment::persisted_soldier(soldier)||(equipment::read_word(soldier,0x44)&3u)) return nullptr;
    const int id=arsenal::read<int>(soldier,0x40);
    if(id<=0) return nullptr;
    const void* actor=lookup(id);
    if(!actor||arsenal::read<int>(actor,0x10)!=id||!arsenal::read<unsigned>(actor,0xcc)) return nullptr;
    const float hp=arsenal::read<float>(actor,0x84);
    return std::isfinite(hp)&&hp>0.f?actor:nullptr;
}
template<class Lookup>
inline Bonus for_actor(const Rules& rules,const void* owner,const void* soldier,
                       const void* actor,Lookup lookup) noexcept {
    if(!rules.enabled||!owner||!soldier||!actor||live_actor(soldier,lookup)!=actor) return {};
    const auto assigned=detail::assignment(owner,soldier);
    if(!assigned.leader||assigned.issuing) return {};
    const auto effect=detail::benefits(rules,owner,assigned);
    if(effect.grade<0) return {};
    const void* body=live_actor(assigned.leader,lookup);
    return within(actor,body,radius(effect.uplink))?effect.bonus:Bonus{};
}
// Native roll compares [truncated accuracy input + 40] to a uniform 1..100.
// Scale that existing threshold rather than permanently modifying actor ACC.
inline float accuracy_input(float native,int percent) noexcept {
    if(percent<=0||!std::isfinite(native)||native<=-40.f||native>=60.f) return native;
    const int chance=static_cast<int>(native)+40;
    if(chance<=0) return native;
    const int enhanced=(std::min)(100,(chance*(100+std::clamp(percent,0,51))+50)/100);
    return static_cast<float>(enhanced-40);
}
} // namespace fw031::command
