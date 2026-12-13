#pragma once

#include "fw_platoon_campaign_rules.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string_view>

namespace fw031::platoon_campaign {

inline constexpr std::size_t config_size = 200;
inline constexpr std::size_t config_count = 25;
inline constexpr std::size_t ordinary_limit_offset = 0x90;
inline constexpr std::size_t specialist_limit_offset = 0x94;

// Native readers retain the address of the mission record. These aligned,
// process-lifetime copies retain that identity while keeping the original
// executable table read-only. No campaign or platoon data lives here.
class ConfigOverlay {
public:
    void* get(int index, void* native_record, std::string_view name) noexcept {
        if (!native_record || index < 0 || static_cast<std::size_t>(index) >= config_count)
            return native_record;
        const Mission* const mission = find_mission(name);
        if ((!mission&&!custom_mission::parse(name).valid()) || (mission&&mission->tutorial)) return native_record;
        auto* const source = static_cast<std::uint8_t*>(native_record);
        std::int32_t ordinary = 0;
        std::int32_t specialists = 0;
        std::memcpy(&ordinary, source + ordinary_limit_offset, sizeof(ordinary));
        std::memcpy(&specialists, source + specialist_limit_offset, sizeof(specialists));
        const Limits limits = limits_for_mission(name, ordinary, specialists);
        auto& copy = records_[static_cast<std::size_t>(index)].bytes;
        std::memcpy(copy.data(), source, config_size);
        ordinary = limits.ordinary;
        specialists = limits.specialists;
        std::memcpy(copy.data() + ordinary_limit_offset, &ordinary, sizeof(ordinary));
        std::memcpy(copy.data() + specialist_limit_offset, &specialists, sizeof(specialists));
        return copy.data();
    }

private:
    struct alignas(4) Record { std::array<std::uint8_t, config_size> bytes{}; };
    std::array<Record, config_count> records_{};
};

inline void* mission_config(int index, void* native_record, const char* name) noexcept {
    static ConfigOverlay overlay;
    return overlay.get(index, native_record, name ? std::string_view{name} : std::string_view{});
}

} // namespace fw031::platoon_campaign
