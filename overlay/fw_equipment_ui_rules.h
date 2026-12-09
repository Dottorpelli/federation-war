#pragma once

#include "fw_equipment_layout.h"
#include <array>

namespace fw031::equipment_ui {

inline constexpr int editor_original_size = 0xb90;
inline constexpr int editor_devices_offset = 0xb90;
inline constexpr int editor_extra_records_offset = 0xba0;
inline constexpr int editor_allocation_size = 0xce0;
inline constexpr int mission_original_size = 0x4540;
inline constexpr int mission_devices_offset = 0x4540;
inline constexpr int mission_extra_records_offset = 0x4550;
inline constexpr int mission_allocation_size = 0x4690;
inline constexpr int button_record_size = 0xa0;
inline constexpr int editor_first_loadout_id = 0x8e;
inline constexpr int editor_first_device_id = 0x90;
inline constexpr int mission_extra_device_id = 0x400;

struct Position { int x; int y; };
struct Rectangle { int x; int y; int width; int height; };

// The native UEModelView reaches y329, through the loadout row at y295.
// Keep the name band clear and reserve a six-pixel gutter above that row.
inline constexpr Rectangle editor_original_preview{34, 70, 235, 259};
inline constexpr Rectangle editor_preview{34, 82, 235, 207};
inline constexpr float editor_preview_scale = 0.78f;
inline constexpr float editor_stock_number_inset = 3.0f;
constexpr float editor_preview_tangent(float native_tangent) noexcept {
    return native_tangent / editor_preview_scale;
}

constexpr int editor_loadout_index(int id) noexcept {
    const int index = id - editor_first_loadout_id;
    return equipment::valid_loadout_index(index) ? index : -1;
}
constexpr int mission_device_index(int id) noexcept {
    if (id == 0x2c || id == 0x2d) return id - 0x2c;
    if (id == mission_extra_device_id || id == mission_extra_device_id + 1)
        return id - mission_extra_device_id + 2;
    return -1;
}
constexpr int mission_device_id(int index) noexcept {
    return !equipment::valid_device_index(index) ? -1 :
        index < 2 ? 0x2c + index : mission_extra_device_id + index - 2;
}
constexpr Position editor_device_position(int index) noexcept {
    return {132 + 34 * index, 295};
}
// UnitEquipFront is only 285px wide; the old x280 control extended beyond it.
constexpr Position editor_reset_position() noexcept { return {269, 303}; }
constexpr Position mission_device_position(int index) noexcept {
    // The health dial, ammunition gauge and aggression controls occupy the
    // middle of UnitInfo. New controls flank its right edge, leaving both
    // the dial and the command strip below the panel unobstructed.
    return {index < 2 ? 6 : 158, 58 + 35 * (index % 2)};
}
constexpr bool overlaps(Rectangle a, Rectangle b) noexcept {
    return a.x < b.x + b.width && b.x < a.x + a.width &&
           a.y < b.y + b.height && b.y < a.y + a.height;
}
struct DeviceState {
    std::array<int, equipment::device_count> types{{-1, -1, -1, -1}};
    std::array<bool, equipment::device_count> used{};
};
constexpr int first_unused_matching(const DeviceState& state, int type) noexcept {
    if (type < 0 || type >= equipment::catalog_count) return -1;
    for (int i = 0; i < equipment::device_count; ++i)
        if (state.types[static_cast<std::size_t>(i)] == type &&
            !state.used[static_cast<std::size_t>(i)]) return i;
    return -1;
}

static_assert(editor_devices_offset >= editor_original_size);
static_assert(editor_extra_records_offset >= editor_devices_offset + equipment::device_count * 4);
static_assert(editor_extra_records_offset + 2 * button_record_size == editor_allocation_size);
static_assert(mission_devices_offset >= mission_original_size);
static_assert(mission_extra_records_offset >= mission_devices_offset + equipment::device_count * 4);
static_assert(mission_extra_records_offset + 2 * button_record_size == mission_allocation_size);
static_assert(mission_allocation_size % 4 == 0);

} // namespace fw031::equipment_ui
