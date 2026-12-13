#pragma once
#include "fw_arsenal_upgrade.h"
#include <cmath>

namespace fw031::ammunition_damage {
// Only the three AF projectile variants in the pinned game catalog.
constexpr int flight_window(int type,int ms,bool active) noexcept {
    return active && type>=86 && type<=88 && ms>0 && ms<=0x3fffffff ? ms*2 : ms;
}
// Original game entity categories; do not infer ownership of detached
// projectiles from a shared unit type, side number or notification recipient.
constexpr bool compatible(int weapon,unsigned source_flags,unsigned target_flags) noexcept {
    return arsenal::stabilization_weapon(weapon)&&(source_flags&0x8u)&&!(source_flags&0x80u)&&
           (target_flags&0x20000u)&&!(target_flags&0x10000u);
}
inline bool loadout_match(const void* owner,const void* soldier,int weapon) noexcept {
    if(!soldier||!arsenal::owns(owner,arsenal::Upgrade::ammunition)||
       !arsenal::stabilization_weapon(weapon)||(equipment::read_word(soldier,0x44)&6u)) return false;
    for(int i=0;i<equipment::weapon_count;++i)
        if(equipment::read_loadout(soldier,i)==weapon) return true;
    return false;
}
inline float scale(float value) noexcept {
    if(!std::isfinite(value)||!(value<0.f)) return value;
    const float result=value*(1.f+0.01f*arsenal::ammunition_damage);
    return std::isfinite(result)?result:value;
}
inline void apply(float& hp,float& arm,bool verified,int weapon,unsigned source_flags,unsigned target_flags) noexcept {
    if(!verified||!compatible(weapon,source_flags,target_flags)) return;
    hp=scale(hp);arm=scale(arm);
}
} // namespace fw031::ammunition_damage
