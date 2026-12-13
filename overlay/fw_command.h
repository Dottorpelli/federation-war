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
struct Bonus {int accuracy=0,range=0;};
constexpr Bonus rank_bonus(int grade) noexcept {
    return grade<5||grade>14?Bonus{}:
           grade==5?Bonus{5,0}:grade<=7?Bonus{10,0}:
           grade==8?Bonus{15,0}:Bonus{20,10};
}
constexpr float radius(bool uplink) noexcept {return uplink?45.f:30.f;}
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
    if(!equipment::persisted_soldier(soldier)||(equipment::read_word(soldier,0x44)&2u)) return nullptr;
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
    int deployed=-1;
    for(int i=0;i<platoon::deployed_count;++i)
        if(modules::soldier_at(owner,platoon::deployed_slot(i))==soldier) {deployed=i;break;}
    const int squad=squad_for(deployed);
    if(squad<0) return {};
    const int leader_index=platoon::squad_member(squad,0);
    if(deployed==leader_index) return {};
    const void* leader=modules::soldier_at(owner,platoon::deployed_slot(leader_index));
    if(!modules::eligible(leader)||leader==soldier) return {};
    const int family=arsenal::read<int>(leader,0x54),xp=arsenal::read<int>(leader,0x7c);
    if(family<3||family>8) return {};
    auto result=rank_bonus(grade(rules,family,xp));
    if(!result.accuracy) return {};
    const void* body=live_actor(leader,lookup);
    const bool uplink=modules::equipped(owner,leader,modules::Kind::uplink);
    if(!within(actor,body,radius(uplink))) return {};
    result.accuracy+=2*doctrine::tier(doctrine::word(leader),doctrine::Role::leader);
    if(uplink) {result.accuracy+=10;result.range+=5;}
    return result;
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
