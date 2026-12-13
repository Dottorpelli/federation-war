#pragma once

#include "fw_platoon_layout.h"
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace fw031::platoon {

// Keep the native debrief state and its outcome word at their original offsets.
// Its old 21-record region is followed immediately by animation/control state;
// all 28 results therefore live in a new, non-overlapping allocation tail.
inline constexpr int debrief_endurance_offset = 0x310;
inline constexpr int debrief_bugs_offset = 0x314;
inline constexpr int debrief_results_offset = 0x320;
inline constexpr int debrief_allocation_size = debrief_results_offset + result_bytes;
static_assert(deployed_count<=32 && debrief_endurance_offset>=0x310);
static_assert(debrief_endurance_offset+sizeof(std::uint32_t)<=debrief_bugs_offset);
static_assert(debrief_bugs_offset+sizeof(std::uint32_t)<=debrief_results_offset);
static_assert(debrief_allocation_size == 0x6a0);

inline std::uint8_t* debrief_results(void* state) noexcept {
    return static_cast<std::uint8_t*>(state) + debrief_results_offset;
}

inline std::uint8_t* debrief_result(void* state, int index) noexcept {
    return state && index >= 0 && index < deployed_count
        ? debrief_results(state) + static_cast<std::size_t>(index) * result_stride
        : nullptr;
}

inline void initialize_debrief_results(void* state, const void* native_outcome) noexcept {
    if (!state) return;
    std::uint32_t outcome = 0;
    if (native_outcome) std::memcpy(&outcome, native_outcome, sizeof(outcome));
    std::memcpy(static_cast<std::uint8_t*>(state) + 0x30, &outcome, sizeof(outcome));
    std::uint32_t mask=0;
    if(outcome==1) {
        for(int i=0;i<deployed_count;++i)
            if(sortie_health()[i].endured) mask|=1u<<i;
    }
    std::memcpy(static_cast<std::uint8_t*>(state)+debrief_endurance_offset,&mask,sizeof(mask));
    const std::uint32_t bugs=outcome==1?sortie_bug_kills():0u;
    std::memcpy(static_cast<std::uint8_t*>(state)+debrief_bugs_offset,&bugs,sizeof(bugs));
    std::memcpy(debrief_results(state), mission_results(), static_cast<std::size_t>(result_bytes));
}

inline bool debrief_endurance(const void* state,int index) noexcept {
    if(!state||index<0||index>=deployed_count) return false;
    const auto* bytes=static_cast<const std::uint8_t*>(state);
    std::uint32_t outcome=0,mask=0;
    std::memcpy(&outcome,bytes+0x30,sizeof(outcome));
    std::memcpy(&mask,bytes+debrief_endurance_offset,sizeof(mask));
    return outcome==1&&(mask&(1u<<index))!=0;
}

constexpr bool ordinary_squad_leader(int deployed_index) noexcept {
    return deployed_index >= 0 && deployed_index < ordinary_count &&
           deployed_index % squad_ordinary_count == 0;
}

struct SectionStrength {
    int ordinary = 0;
    bool specialist = false;
    constexpr bool complete() const noexcept { return ordinary == squad_ordinary_count; }
    constexpr int survivors() const noexcept { return ordinary + (specialist ? 1 : 0); }
};

// Only the surviving first ordinary slot leads its own roster section.
// The assigned specialist counts towards command experience, but cannot
// fill a missing ordinary slot for the separate Section Leader medal.
template<class Alive>
constexpr SectionStrength section_strength(int deployed_index, Alive alive) noexcept {
    if (!ordinary_squad_leader(deployed_index) || !alive(deployed_index)) return {};
    const int squad = deployed_index / squad_ordinary_count;
    SectionStrength section{1, alive(squad_member(squad, squad_ordinary_count))};
    for (int j = 1; j < squad_ordinary_count; ++j)
        if (alive(squad_member(squad, j))) ++section.ordinary;
    return section;
}

} // namespace fw031::platoon
