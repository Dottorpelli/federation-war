#pragma once

#include "fw_comm_support_rules.h"

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace fw031::comm_support {

inline constexpr std::size_t native_mission_count = 25;
inline constexpr std::size_t native_mission_stride = 0xc8;
inline constexpr std::size_t medevac_allowance_offset = 0x98;
inline constexpr std::size_t airstrike_allowance_offset = 0x9c;
inline constexpr std::size_t medevac_balance_offset = 0x8;

inline std::int32_t read_native_int(const void* record, std::size_t offset) noexcept {
    std::int32_t value = 0;
    if (record)
        std::memcpy(&value, static_cast<const std::uint8_t*>(record) + offset,
                    sizeof(value));
    return value;
}

// The runtime mission copy gets a native medal's +1 Medevac adjustment. Match
// its immutable class/name words back to the authored table, before that
// adjustment, so an underground/no-support mission cannot acquire COMM calls.
// These words are 32-bit engine values, including the name pointer. No string
// dereference or pointer-width assumption is needed in the portable tests.
inline int authored_medevac_allowance(const void* native_table,
                                      const void* current_mission) noexcept {
    if (!native_table || !current_mission) return 0;
    const auto key = read_native_int(current_mission, 0);
    const auto name = read_native_int(current_mission, 4);
    if (name == 0) return 0;
    const auto* const table = static_cast<const std::uint8_t*>(native_table);
    for (std::size_t i = 0; i < native_mission_count; ++i) {
        const auto* const row = table + i * native_mission_stride;
        if (read_native_int(row, 0) == key && read_native_int(row, 4) == name)
            return read_native_int(row, medevac_allowance_offset);
    }
    return 0;
}

inline int native_airstrike_remaining(const void* current_mission, int used,
                                      int comm_level) noexcept {
    return airstrike_remaining(read_native_int(current_mission, airstrike_allowance_offset),
                               used, comm_level);
}

inline int native_medevac_remaining(const void* native_table,
                                    const void* current_mission, int native_balance,
                                    int comm_level, int authored_override=-1) noexcept {
    const int authored=authored_override>=0?authored_override:
        authored_medevac_allowance(native_table,current_mission);
    return medevac_remaining(authored,native_balance,comm_level);
}

inline bool native_try_consume_medevac(const void* native_table,
                                      const void* current_mission, void* manager_data,
                                      int comm_level,int authored_override=-1) noexcept {
    if (!manager_data) return false;
    int balance = read_native_int(manager_data, medevac_balance_offset);
    const int authored=authored_override>=0?authored_override:
        authored_medevac_allowance(native_table,current_mission);
    if (!try_consume_medevac(authored,balance,comm_level)) return false;
    const auto word = static_cast<std::int32_t>(balance);
    std::memcpy(static_cast<std::uint8_t*>(manager_data) + medevac_balance_offset,
                &word, sizeof(word));
    return true;
}

} // namespace fw031::comm_support
