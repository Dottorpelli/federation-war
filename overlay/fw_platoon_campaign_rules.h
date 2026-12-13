#pragma once

#include "fw_custom_mission.h"
#include <array>
#include <cstddef>
#include <string_view>

namespace fw031::platoon_campaign {

inline constexpr int ordinary_capacity = 24;
inline constexpr int specialist_capacity = 4;

struct Limits {
    int ordinary = 0;
    int specialists = 0;
    int unlocked_ordinary = 0;
    int unlocked_specialists = 0;
    int reserve_ordinary = 0;
    int reserve_specialists = 0;
    int stage = -1;
    bool known = false;
    bool tutorial = false;
};

struct Mission {
    std::string_view name;
    int ordinary;
    int specialists;
    int reserve_ordinary;
    int reserve_specialists;
    int stage;
    bool tutorial;
};

// These are deployment allowances, not grants of recruits or new role types.
// The native interface.txt requirements/exclusions remain authoritative.
// Narrative reservations cover the original calls to 4f2740(create=1) and
// 4f1fa0. In particular, the six-person Bishop/Nixon party is in C2M5.
inline constexpr std::array<Mission, 25> missions{{
    {"C1M1A",  1, 0, 0, 0, -1, true},
    {"C1M1D", 12, 0, 0, 0, -1, true},
    {"C1M1B", 12, 0, 0, 0, -1, true},
    {"C1M1C", 12, 0, 0, 0, -1, true},
    {"C1M2",  12, 0, 0, 0,  0, false},
    {"C1M3",  12, 0, 5, 1,  0, false}, // Five wounded troopers and a Medic.
    {"C1M4",  14, 1, 0, 0,  1, false},
    {"C1M5",  14, 1, 0, 0,  1, false},
    {"C1M6",  16, 2, 1, 0,  2, false}, // James Owen.
    {"C1M7",  16, 2, 1, 0,  2, false}, // Naomi DeSilva.
    {"C2M1",  18, 2, 1, 0,  3, false}, // Alexander Bishop.
    {"C2M2",  18, 2, 0, 0,  3, false},
    {"C2M3",  18, 2, 1, 0,  3, false}, // Alexander Bishop.
    {"C2M4",  20, 3, 4, 0,  4, false}, // Munroe and three camera crew.
    {"C2M5",  20, 3, 6, 0,  4, false}, // Bishop, Nixon and four troopers.
    {"C2M6",  20, 3, 2, 1,  4, false}, // Bishop, Chaplin; MIST Kursov.
    {"C2M7",  22, 3, 1, 0,  5, false}, // Alexander Bishop.
    {"C3M1",  22, 3, 1, 0,  5, false}, // Kevin Peatree.
    {"C3M2",  22, 3, 0, 0,  5, false},
    {"C3M3",  22, 3, 0, 1,  5, false}, // Col. Cheng uses a specialist slot.
    {"C3M4",  24, 4, 0, 1,  6, false},
    {"C3M5",  24, 4, 0, 1,  6, false},
    {"C3M6",  24, 4, 0, 0,  6, false},
    {"C3M7",  24, 4, 0, 0,  6, false},
    {"ENDGAME",24,4, 0, 0,  6, false},
}};

constexpr int bounded(int value, int maximum) noexcept {
    return value < 0 ? 0 : (value > maximum ? maximum : value);
}

constexpr char ascii_upper(char value) noexcept {
    return value >= 'a' && value <= 'z' ? static_cast<char>(value - ('a' - 'A')) : value;
}

constexpr bool same_mission(std::string_view left, std::string_view right) noexcept {
    if (left.size() != right.size()) return false;
    for (std::size_t i = 0; i < left.size(); ++i)
        if (ascii_upper(left[i]) != ascii_upper(right[i])) return false;
    return true;
}

constexpr const Mission* find_mission(std::string_view name) noexcept {
    for (const auto& mission : missions)
        if (same_mission(name, mission.name)) return &mission;
    return nullptr;
}

constexpr Limits limits_for_mission(std::string_view name, int native_ordinary,
                                    int native_specialists) noexcept {
    Limits result;
    result.ordinary = bounded(native_ordinary, ordinary_capacity);
    result.specialists = bounded(native_specialists, specialist_capacity);
    result.unlocked_ordinary = result.ordinary;
    result.unlocked_specialists = result.specialists;
    const Mission* const mission = find_mission(name);
    if (!mission) {
        const auto custom=custom_mission::parse(name);
        if(!custom.valid()) return result;
        constexpr std::array<int,7> ordinary_stages{{12,14,16,18,20,22,24}};
        constexpr std::array<int,7> specialist_stages{{0,1,2,2,3,3,4}};
        const auto i=static_cast<std::size_t>(custom.stage);
        result.known=true;
        result.stage=custom.stage;
        result.unlocked_ordinary=ordinary_stages[i];
        result.unlocked_specialists=specialist_stages[i];
        // The author reserves story places in the authored allowance.
        result.ordinary=result.ordinary<result.unlocked_ordinary?result.ordinary:result.unlocked_ordinary;
        result.specialists=result.specialists<result.unlocked_specialists?result.specialists:result.unlocked_specialists;
        return result;
    }
    result.known = true;
    result.tutorial = mission->tutorial;
    result.stage = mission->stage;
    // OCS starts from a scripted preset. Never expand, reorder or recruit here.
    if (result.tutorial) return result;
    result.unlocked_ordinary = mission->ordinary;
    result.unlocked_specialists = mission->specialists;
    result.reserve_ordinary = mission->reserve_ordinary;
    result.reserve_specialists = mission->reserve_specialists;
    const int ordinary_room = ordinary_capacity - result.reserve_ordinary;
    const int specialist_room = specialist_capacity - result.reserve_specialists;
    result.ordinary = mission->ordinary < ordinary_room ? mission->ordinary : ordinary_room;
    result.specialists = mission->specialists < specialist_room ? mission->specialists : specialist_room;
    return result;
}

// A read-only UI count: capacity is different from the number of people the
// player owns. Recruitment remains the existing successful-debrief operation.
constexpr int available_for_deployment(int living_available, int allowance) noexcept {
    if (living_available <= 0 || allowance <= 0) return 0;
    return living_available < allowance ? living_available : allowance;
}

} // namespace fw031::platoon_campaign
