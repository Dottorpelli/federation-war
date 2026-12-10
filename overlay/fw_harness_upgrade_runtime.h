#pragma once

#include "fw_harness_upgrade.h"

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
template<class ActivePlatoon, class LookupActor>
inline int runtime_capacity(const void* controller, int harness_i,
                             int native_ordinary, int native_harness,
                             ActivePlatoon active_platoon, LookupActor lookup_actor) {
    return ammunition_capacity(harness_i, native_ordinary, native_harness,
                                controller_eligible(controller, active_platoon, lookup_actor));
}
template<class ActivePlatoon>
inline void runtime_armour(const void* soldier, float* stats, const void* catalog,
                           ActivePlatoon active_platoon) {
    add_armour(owner_for_soldier(soldier, active_platoon), soldier, catalog, stats);
}

} // namespace fw031::harness_upgrade
