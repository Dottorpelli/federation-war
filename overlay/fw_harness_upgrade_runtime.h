#pragma once

#include "fw_harness_upgrade.h"
#include "fw_doctrine.h"
#include "fw_modules.h"

namespace fw031::harness_upgrade {

// The native records store 32-bit pointers, independent of host pointer size.
inline const void* native_pointer(const void* value, int offset) noexcept {
    return reinterpret_cast<const void*>(static_cast<std::uintptr_t>(read<std::uint32_t>(value, offset)));
}
inline bool contains_soldier(const void* platoon_data, const void* soldier) noexcept {
    if (!platoon_data || !soldier) return false;
    for (int i = 0; i < platoon::total_count; ++i)
        if (native_pointer(platoon_data, platoon::slot_offset(i)) == soldier) return true;
    return false;
}
template<class ActivePlatoon>
inline const void* owner_for_soldier(const void* soldier, ActivePlatoon active_platoon) {
    const Context& scoped = context();
    if (scoped.platoon_data && (scoped.soldier == soldier ||
        (!scoped.soldier && contains_soldier(scoped.platoon_data, soldier))))
        return scoped.platoon_data;
    const void* owner = active_platoon();
    return contains_soldier(owner, soldier) ? owner : nullptr;
}
template<class ActivePlatoon, class LookupActor>
inline bool controller_eligible(const void* controller, ActivePlatoon active_platoon,
                                LookupActor lookup_actor) {
    // Mk II requires the native live harness flag as well as an owned item.
    // An armour suit, a foreign actor or an upgraded platoon without a harness
    // cannot acquire this reserve increase through the global flag alone.
    if (!controller || !(read<std::uint32_t>(controller, 0x2c) & 8u)) return false;
    const void* actor = native_pointer(controller, 0);
    if (!actor) return false;
    const Context& scoped = context();
    if (scoped.actor == actor && scoped.soldier)
        return eligible(scoped.platoon_data, scoped.soldier);
    const void* owner = active_platoon();
    if (!owns(owner)) return false;
    const int id = read<std::int32_t>(actor, 0x10);
    if (id <= 0 || lookup_actor(id) != actor) return false;
    for (int i = 0; i < platoon::deployed_count; ++i) {
        const void* soldier = native_pointer(owner, platoon::active_offset + 4 * i);
        if (soldier && read<std::int32_t>(soldier, 0x40) == id &&
            !(read<std::uint32_t>(soldier, 0x44) & 2u)) return equipped(soldier);
    }
    return false;
}
template<class ActivePlatoon,class LookupActor>
inline const void* doctrine_owner(const void* controller,ActivePlatoon active_platoon,
                                 LookupActor lookup_actor) {
    if(!controller) return nullptr;
    const void* actor=native_pointer(controller,0);
    if(!actor) return nullptr;
    const Context& scoped=context();
    if(scoped.actor==actor&&scoped.soldier&&scoped.platoon_data&&
       contains_soldier(scoped.platoon_data,scoped.soldier)&&
       !(read<std::uint32_t>(scoped.soldier,0x44)&2u)) return scoped.soldier;
    const void* owner=active_platoon();
    const int id=read<std::int32_t>(actor,0x10);
    if(!owner||id<=0||lookup_actor(id)!=actor) return nullptr;
    for(int i=0;i<platoon::deployed_count;++i) {
        const void* soldier=native_pointer(owner,platoon::active_offset+4*i);
        if(soldier&&read<std::int32_t>(soldier,0x40)==id&&
           !(read<std::uint32_t>(soldier,0x44)&2u)) return soldier;
    }
    return nullptr;
}
template<class ActivePlatoon, class LookupActor>
inline int runtime_capacity(const void* controller, int harness_i,
                             int native_ordinary, int native_harness,
                             ActivePlatoon active_platoon, LookupActor lookup_actor,
                             int weapon_type=-1,bool career_enabled=false) {
    const bool eligible_owner=controller_eligible(controller,active_platoon,lookup_actor);
    const auto& scoped=context();
    const void* owner=nullptr;
    if(eligible_owner)
        owner=scoped.actor==native_pointer(controller,0)&&scoped.soldier?
            scoped.platoon_data:active_platoon();
    const int base=ammunition_capacity(harness_i,native_ordinary,native_harness,
        eligible_owner,arsenal::owns(owner,arsenal::Upgrade::harness));
    if(!career_enabled||!doctrine::heavy_weapon(weapon_type)) return base;
    const void* soldier=doctrine_owner(controller,active_platoon,lookup_actor);
    return soldier?std::min(ammo_capacity::maximum_per_weapon,
        doctrine::heavy_capacity(base,doctrine::word(soldier),doctrine::loadout(soldier),weapon_type)):base;
}
template<class ActivePlatoon>
inline void runtime_armour(const void* soldier, float* stats, const void* catalog,
                           ActivePlatoon active_platoon) {
    const void* owner=owner_for_soldier(soldier,active_platoon);
    add_armour(owner,soldier,catalog,stats);
    arsenal::add_targeting_stats(owner,soldier,stats);
    modules::add_stats(owner,soldier,stats);
}

} // namespace fw031::harness_upgrade
