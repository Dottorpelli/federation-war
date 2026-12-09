#pragma once

#include "fw_platoon_layout.h"
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace fw031::platoon {

// Keep the native debrief state and its outcome word at their original offsets.
// Its old 21-record region is followed immediately by animation/control state;
// all 28 results therefore live in a new, non-overlapping allocation tail.
inline constexpr int debrief_results_offset = 0x320;
inline constexpr int debrief_allocation_size = debrief_results_offset + result_bytes;
static_assert(debrief_results_offset >= 0x310);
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
    std::memcpy(debrief_results(state), mission_results(), static_cast<std::size_t>(result_bytes));
}

constexpr bool ordinary_squad_leader(int deployed_index) noexcept {
    return deployed_index >= 0 && deployed_index < ordinary_count &&
           deployed_index % squad_ordinary_count == 0;
}

} // namespace fw031::platoon
