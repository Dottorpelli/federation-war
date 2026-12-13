#pragma once

#include "fw_equipment_extensions_rules.h"
#include "fw_arsenal_upgrade.h"
#include "re.h"

namespace fw031::equipment_extensions {

// The no-argument adapter is mission-only. UI eligibility deliberately omits
// these live-world checks: briefing records do not yet have spawned bodies.
inline int commander_comm_level() noexcept {
    const void* const controller = re::orig<void* __cdecl()>(0x4efff0)();
    if (!controller) return false;
    std::uint32_t owner_word = 0;
    std::memcpy(&owner_word, static_cast<const std::uint8_t*>(controller) + 0x94, 4);
    const void* const owner = native_pointer(owner_word);
    void* const soldier = commander(owner);
    if (!has_comm(owner, soldier)) return false;
    const int entity_id = static_cast<int>(equipment::read_word(soldier, 0x40));
    if (entity_id <= 0) return false;
    // Match native command availability: stale roster IDs after removal or
    // evacuation must not keep granting fleet support without a live body.
    const int body = re::orig<int __cdecl(void*)>(0x4ae390)(soldier);
    if (!body) return false;
    std::uint32_t body_controller = 0;
    std::memcpy(&body_controller, static_cast<const std::uint8_t*>(
        native_pointer(static_cast<std::uint32_t>(body))) + 0xcc, 4);
    if (!body_controller) return false;
    const bool dead = re::orig<int __cdecl(int, int, int, int)>(0x5381c0)(
        static_cast<int>(body_controller), 0x21c, 0, 0) != 0;
    if(!live_state(true,entity_id,true,dead)) return 0;
    return arsenal::owns(owner,arsenal::Upgrade::fleet)?2:1;
}

inline bool commander_has_comm() noexcept {return commander_comm_level()>0;}

} // namespace fw031::equipment_extensions
