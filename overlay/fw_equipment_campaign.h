#pragma once

#include "fw_equipment_campaign_rules.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace fw031::equipment_campaign {

inline constexpr std::size_t native_type_count = 214;
inline constexpr std::size_t native_limit_stride = 28;
inline constexpr std::size_t present_offset = 4;
inline constexpr std::size_t capacity_offset = 8;
inline constexpr std::size_t excluded_offset = 20;

// Call once, immediately after 52b5d0 has read ALL native interface sections.
// Each briefing load rebuilds these allowances from the mission file. Do not
// call from an assignment, removal, save or UI refresh: these are deployment
// caps, not persistent stock grants, and common caps use the fresh native value.
template <typename ResolveType>
inline int expand_loaded_limits(void* table, const char* mission_name,
                                ResolveType resolve_type) {
    if (!table || !mission_name) return 0;
    const Progression progression = progression_for_mission(mission_name);
    if (!progression.enabled) return 0;

    auto* const bytes = static_cast<std::uint8_t*>(table);
    std::array<bool, native_type_count> visited{};
    int changed = 0;
    for (const Device& device : devices) {
        const int index = resolve_type(device.type_name);
        if (index < 0 || static_cast<std::size_t>(index) >= native_type_count)
            continue;
        const auto row_index = static_cast<std::size_t>(index);
        if (visited[row_index]) continue;
        visited[row_index] = true;
        auto* const row = bytes + row_index * native_limit_stride;
        std::int32_t present = 0, capacity = 0, excluded = 0;
        std::memcpy(&present, row + present_offset, sizeof(present));
        std::memcpy(&capacity, row + capacity_offset, sizeof(capacity));
        std::memcpy(&excluded, row + excluded_offset, sizeof(excluded));
        const std::int32_t expanded = expanded_capacity(
            progression, device.family, capacity, present == 1, excluded == 1);
        if (expanded == capacity) continue;
        std::memcpy(row + capacity_offset, &expanded, sizeof(expanded));
        ++changed;
    }
    return changed;
}

} // namespace fw031::equipment_campaign
