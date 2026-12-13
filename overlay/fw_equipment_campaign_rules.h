#pragma once

#include "fw_platoon_campaign_rules.h"

#include <array>
#include <cstdint>
#include <limits>
#include <string_view>

namespace fw031::equipment_campaign {

enum class Family {
    targeting_system,
    field_binoculars,
    health_booster,
    nerve_gas,
    combat_harness,
};

struct Device {
    const char* type_name;
    Family family;
};

// An explicit allowlist keeps weapons, ammunition and scripted Nova Bomb
// allowances out of this change. Mk1/Mk2 remain separate native table rows;
// the native assigned-item counter treats each pair as one shared family.
inline constexpr std::array<Device, 8> devices{{
    {"ST_UNIT_TYPE_TECH_TARGETING_SYSTEM_1", Family::targeting_system},
    {"ST_UNIT_TYPE_TECH_TARGETING_SYSTEM_2", Family::targeting_system},
    {"ST_UNIT_TYPE_TECH_FIELD_BINOCULARS_1", Family::field_binoculars},
    {"ST_UNIT_TYPE_TECH_FIELD_BINOCULARS_2", Family::field_binoculars},
    {"ST_UNIT_TYPE_TECH_COMBAT_BOOSTER_1", Family::health_booster},
    {"ST_UNIT_TYPE_TECH_COMBAT_BOOSTER_2", Family::health_booster},
    {"ST_UNIT_TYPE_TECH_NERVEGAS", Family::nerve_gas},
    {"ST_UNIT_TYPE_TECH_COMBAT_HARNESS", Family::combat_harness},
}};

struct Progression {
    bool enabled = false;
    int optics_capacity = 0;
    int common_multiplier = 1;
};

constexpr Progression progression_for_mission(std::string_view name) noexcept {
    const auto* const mission = platoon_campaign::find_mission(name);
    const auto custom=custom_mission::parse(name);
    if ((!mission&&!custom.valid()) || (mission&&mission->tutorial)) return {};
    // The existing platoon progression reaches stage 3 at C2M1.
    const bool later_campaign = (mission?mission->stage:custom.stage) >= 3;
    return {true, later_campaign ? 12 : 6, later_campaign ? 4 : 2};
}

constexpr std::int32_t expanded_capacity(Progression progression, Family family,
                                        std::int32_t native_capacity,
                                        bool present, bool excluded) noexcept {
    if (!progression.enabled || !present || excluded || native_capacity <= 0)
        return native_capacity;
    if (family == Family::targeting_system || family == Family::field_binoculars)
        return native_capacity < progression.optics_capacity
            ? progression.optics_capacity : native_capacity;

    const auto maximum = std::numeric_limits<std::int32_t>::max();
    const int multiplier = progression.common_multiplier;
    if (multiplier <= 1) return native_capacity;
    return native_capacity > maximum / multiplier
        ? maximum : native_capacity * multiplier;
}

} // namespace fw031::equipment_campaign
