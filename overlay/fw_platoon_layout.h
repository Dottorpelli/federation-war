#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace fw031::platoon {

inline constexpr int squad_count = 4;
inline constexpr int squad_ordinary_count = 6;
inline constexpr int reserve_count = 36;
inline constexpr int ordinary_count = 24;
inline constexpr int specialist_count = 4;
inline constexpr int deployed_count = ordinary_count + specialist_count;
inline constexpr int total_count = reserve_count + deployed_count;
inline constexpr int roster_offset = 0x164;
inline constexpr int active_offset = 0x1f4;
inline constexpr int specialist_offset = 0x254;
inline constexpr int upgrade_offset = 0x264;
inline constexpr int upgrade_count = 214;
inline constexpr int arsenal_offset = 0x5bc;
inline constexpr int modules_offset = 0x5c0;
inline constexpr int allocation_size = 0x5c4;
inline constexpr int result_stride = 0x20;
inline constexpr int result_bytes = deployed_count * result_stride;
inline constexpr int legacy_total_count = 57;
inline constexpr int legacy_specialist_first = 54;
inline constexpr int specialist_first = reserve_count + ordinary_count;
inline constexpr int save_version = 1;
inline constexpr int legacy_intro_binding_count = 21;

static_assert(roster_offset + reserve_count * 4 == active_offset);
static_assert(active_offset + ordinary_count * 4 == specialist_offset);
static_assert(specialist_offset + specialist_count * 4 == upgrade_offset);
static_assert(upgrade_offset + upgrade_count * 4 == arsenal_offset);
static_assert(arsenal_offset + 4 == modules_offset);
static_assert(modules_offset + 4 == allocation_size);
static_assert(total_count == 64 && deployed_count == 28);

constexpr int slot_offset(int slot) noexcept { return roster_offset + 4 * slot; }
constexpr int deployed_slot(int index) noexcept { return reserve_count + index; }
constexpr int squad_member(int squad, int member) noexcept {
    return member < squad_ordinary_count ? squad * squad_ordinary_count + member
                                        : ordinary_count + squad;
}
constexpr int imported_slot(int legacy_slot) noexcept {
    return legacy_slot >= legacy_specialist_first && legacy_slot < legacy_total_count
               ? legacy_slot + specialist_first - legacy_specialist_first
               : legacy_slot;
}
constexpr bool valid_slot(int slot) noexcept {
    return slot >= 0 && slot < total_count;
}
constexpr bool deployed_slot_valid(int slot) noexcept {
    return slot >= reserve_count && slot < total_count;
}
constexpr int bounded_ordinary(int count) noexcept {
    return count < 0 ? 0 : count > ordinary_count ? ordinary_count : count;
}
constexpr int bounded_specialists(int count) noexcept {
    return count < 0 ? 0 : count > specialist_count ? specialist_count : count;
}
// C3M1 authors exactly Point01..Point21: 18 ordinary actors, then the
// original three specialist actors. The additional owners have no track.
constexpr int legacy_intro_slot(int point) noexcept {
    return point < 0 || point >= legacy_intro_binding_count ? -1
           : point < 18 ? reserve_count + point : specialist_first + point - 18;
}
constexpr bool extra_intro_slot(int slot) noexcept {
    return (slot >= 54 && slot < specialist_first) || slot == total_count - 1;
}

// Transient state only. The native 32-byte result record has no HP fields.
// Retain the actual deployed maximum, before post-mission promotions, and
// bind each result to the native actor occupying that deployment slot.
struct SortieHealth {
    int actor_id=0;
    float maximum=0;
    bool endured=false;
    const void* actor=nullptr; // Compare only. Never dereference a cached actor.

};
inline std::array<SortieHealth,deployed_count>& sortie_health() noexcept {
    static std::array<SortieHealth,deployed_count> data{};
    return data;
}
inline void begin_health(int index,int actor_id,float max_hp,const void* actor=nullptr) noexcept {
    if(index<0||index>=deployed_count) return;
    auto& records=sortie_health();
    auto& slot=records[index];
    slot={};
    if(actor_id<=0) return;
    slot.actor_id=actor_id;
    slot.actor=actor;
    if(std::isfinite(max_hp)&&max_hp>0.f) slot.maximum=max_hp;
    // Two simultaneous owners cannot both be authenticated by this ID.
    for(auto& other:records) if(&other!=&slot&&other.actor_id==actor_id) {
        other.maximum=slot.maximum=0.f;
        other.actor=slot.actor=nullptr;
        other.endured=false;
    }
}
inline void sample_health(int index,int actor_id,float hp) noexcept {
    if(index<0||index>=deployed_count) return;
    auto& slot=sortie_health()[index];
    // Latest sample wins. A subsequent recovery, death or invalid result
    // cancels an earlier low reading instead of recording a mission minimum.
    slot.endured=actor_id>0&&slot.actor_id==actor_id&&slot.maximum>0.f&&
        std::isfinite(hp)&&hp>0.f&&hp<=slot.maximum*0.25f;
}
inline void missing_health(int index,int actor_id,unsigned flags) noexcept {
    if(index<0||index>=deployed_count) return;
    auto& slot=sortie_health()[index];
    // 4f26e0 marks an evacuee before copying their last result and removing
    // the actor. A later unsuccessful lookup is expected only in that case.
    if((flags&7u)!=1u||slot.actor_id!=actor_id) slot.endured=false;
}

// Only count actual kill-credit packets from a deployed trooper. The
// native personal totals also include non-bug targets. Track attribution
// at the event so later evacuation, death or roster removal cannot erase it.
inline constexpr unsigned marshal_goal=10000u;
inline unsigned& sortie_bug_kills() noexcept {
    static unsigned kills=0;
    return kills;
}
inline void record_bug_kill(int victim,int credited,const void* actor,int actor_id) noexcept {
    if(victim<13||victim>28||credited!=1||!actor||actor_id<=0) return;
    for(const auto& record:sortie_health()) {
        if(record.actor!=actor||record.actor_id!=actor_id) continue;
        auto& kills=sortie_bug_kills();
        if(kills<marshal_goal) ++kills;
        return;
    }
}

// Every translation unit shares one extended result buffer. Native globals
// immediately following the original 21 records must never be overwritten.
inline std::uint8_t* mission_results() noexcept {
    alignas(4) static std::array<std::uint8_t, static_cast<std::size_t>(result_bytes)> data{};
    return data.data();
}
inline void clear_mission_results() noexcept {
    std::memset(mission_results(), 0, static_cast<std::size_t>(result_bytes));
    sortie_health()={};
    sortie_bug_kills()=0;
}
inline std::uint8_t* mission_result(int index) noexcept {
    return index >= 0 && index < deployed_count
               ? mission_results() + static_cast<std::size_t>(index) * result_stride
               : nullptr;
}

// Slots contain 32-bit native pointers even in the portable layout tests.
inline void migrate_legacy_slots(void* platoon) noexcept {
    if (!platoon) return;
    auto* bytes = static_cast<std::uint8_t*>(platoon);
    for (int i = 0; i < 3; ++i) {
        std::uint32_t value = 0;
        std::memcpy(&value, bytes + slot_offset(legacy_specialist_first + i), 4);
        std::memcpy(bytes + slot_offset(specialist_first + i), &value, 4);
        value = 0;
        std::memcpy(bytes + slot_offset(legacy_specialist_first + i), &value, 4);
    }
}

}  // namespace fw031::platoon
