#pragma once

#include "fw_equipment_ui_rules.h"
#include "fw_platoon_ui.h"
#include "fw_equipment_frame.h"
#include <cmath>
#include <cstring>

namespace fw031::equipment_ui {

using platoon_ui::ui_field;

inline int* editor_device_pointers(void* panel) {
    return &ui_field<int>(panel, editor_devices_offset);
}
inline void* mission_device_button(void* panel, int index) {
    return panel && equipment::valid_device_index(index)
        ? ui_field<void*>(panel, mission_devices_offset + index * 4) : nullptr;
}
inline void save_button_record(void* button, void* record) {
    void* data = platoon_ui::button_data(button);
    platoon_ui::require_ui(data != nullptr);
    ui_field<void*>(button, 0x64) = record;
    for (int i = 0; i < 3; ++i)
        std::memcpy(&ui_field<unsigned char>(record, i * 0x34),
                    &ui_field<unsigned char>(data, 0x2c + i * 0x34), 0x34);
    ui_field<int>(record, 0x9c) = -1;
    ui_field<std::uint32_t>(data, 0x24) = 0xffc8c8c8u;
    ui_field<std::uint32_t>(data, 0x20) = 0xffc8c8ffu;
    ui_field<std::uint32_t>(data, 8) &= ~0x300u;
}
inline void move_button(void* button, Position position) {
    platoon_ui::position_widget(button, {position.x, position.y});
}
inline void update_rectangles(void* list) {
    re::orig<int __cdecl(void*, float, float)>(0x405600)(list, 0.0f, 0.0f);
}
inline void prepare_editor(void* panel) {
    equipment_frame::prepare_editor(panel);
    void* list = ui_field<void*>(panel, 0x84);
    void* source = platoon_ui::widget(list, editor_first_device_id);
    platoon_ui::require_ui(source != nullptr);
    for (int i = 0; i < equipment::device_count; ++i) {
        void* button = i < 2 ? platoon_ui::widget(list, editor_first_device_id + i)
            : platoon_ui::clone_button(list, source, editor_first_device_id + i);
        platoon_ui::require_ui(button != nullptr);
        ui_field<void*>(panel, editor_devices_offset + i * 4) = button;
        if (i >= 2)
            save_button_record(button, &ui_field<unsigned char>(panel,
                editor_extra_records_offset + (i - 2) * button_record_size));
        move_button(button, editor_device_position(i));
    }
    update_rectangles(list);
    // The native reset control otherwise overlaps the fourth equipment icon.
    void* front = ui_field<void*>(panel, 0x70);
    void* reset = platoon_ui::widget(front, 0x80);
    platoon_ui::require_ui(reset != nullptr);
    move_button(reset, editor_reset_position());
    update_rectangles(front);

    // This is the texture-free UEModelView descriptor, not the name band or
    // any world camera. The native constructor reads it immediately below.
    void* preview = ui_field<void*>(panel, 0x20);
    platoon_ui::require_ui(preview != nullptr);
    ui_field<int>(preview, 0xc) = editor_preview.x;
    ui_field<int>(preview, 0x10) = editor_preview.y;
    ui_field<int>(preview, 0x14) = editor_preview.width;
    ui_field<int>(preview, 0x18) = editor_preview.height;
}
inline void fit_editor_preview(void* view) {
    platoon_ui::require_ui(view != nullptr);
    void* reference = ui_field<void*>(view, 0x54);
    platoon_ui::require_ui(reference != nullptr);
    void* projection = ui_field<void*>(reference, 8);
    platoon_ui::require_ui(projection != nullptr);
    // Native 534d80 projects against the display dimensions, not the local
    // clipping rectangle. Shrinking that rectangle alone would cut off the
    // model's feet. Reframe both axes of this private preview at the same
    // scale, retaining the native display aspect ratio and object pose.
    for (int axis = 0; axis < 2; ++axis) {
        const int angle_offset = 0x9c + axis * 4;
        const float tangent = editor_preview_tangent(
            std::tan(ui_field<float>(projection, angle_offset) * 0.5f));
        ui_field<float>(projection, angle_offset) = 2.0f * std::atan(tangent);
        ui_field<float>(projection, angle_offset + 8) = tangent;
    }
}
inline void release_editor(void* panel) {
    // These frame lists belong to the preparation controller and survive a
    // visit to the equipment screen. Keep their native-owned buttons, restore
    // the empty pictures, and detach every pointer into the departing editor.
    // prepare_editor binds the same buttons to the next editor's records.
    for (int i = 2; i < equipment::device_count; ++i) {
        void* button = ui_field<void*>(panel, editor_devices_offset + i * 4);
        if (!button) continue;
        void* data = platoon_ui::button_data(button);
        void* record = ui_field<void*>(button, 0x64);
        if (data && record) {
            for (int image = 0; image < 3; ++image)
                std::memcpy(&ui_field<unsigned char>(data, 0x2c + image * 0x34),
                            &ui_field<unsigned char>(record, image * 0x34), 0x34);
            ui_field<std::uint32_t>(data, 8) &= ~0x300u;
        }
        ui_field<void*>(button, 0x64) = nullptr;
        re::orig<std::uint32_t __cdecl(void*, int)>(0x4056e0)(button, 0);
        ui_field<void*>(panel, editor_devices_offset + i * 4) = nullptr;
    }
}
inline void prepare_mission(void* panel) {
    void* list = ui_field<void*>(panel, 0x1644);
    void* source = platoon_ui::widget(list, 0x2c);
    platoon_ui::require_ui(source != nullptr);
    for (int i = 0; i < equipment::device_count; ++i) {
        void* button = i < 2 ? platoon_ui::widget(list, mission_device_id(i))
            : platoon_ui::clone_button(list, source, mission_device_id(i));
        platoon_ui::require_ui(button != nullptr);
        ui_field<void*>(panel, mission_devices_offset + i * 4) = button;
        if (i >= 2)
            save_button_record(button, &ui_field<unsigned char>(panel,
                mission_extra_records_offset + (i - 2) * button_record_size));
        move_button(button, mission_device_position(i));
    }
    update_rectangles(list);
}
inline int mission_control_item(const void* soldier, int control) {
    return equipment::read_device(soldier, mission_device_index(control));
}
inline int usable_mission_control_item(const void* soldier, int control) {
    const int index = mission_device_index(control);
    return index < 0 || equipment::device_used(soldier, index)
        ? -1 : equipment::read_device(soldier, index);
}
inline void consume_matching_device(void* soldier, int type) {
    DeviceState state{};
    for (int i = 0; i < equipment::device_count; ++i) {
        state.types[static_cast<std::size_t>(i)] = equipment::read_device(soldier, i);
        state.used[static_cast<std::size_t>(i)] = equipment::device_used(soldier, i);
    }
    const int index = first_unused_matching(state, type);
    if (index >= 0) equipment::set_device_used(soldier, index, true);
}
inline void draw_consumed_devices(int surface, void* panel, const void* soldier) {
    if (!panel || !soldier) return;
    auto* const draw = re::orig<void __cdecl(int, void*, void*, int, void*, int)>(0x4accf0);
    for (int i = 0; i < equipment::device_count; ++i) {
        void* button = mission_device_button(panel, i);
        if(button&&((equipment::read_device(soldier,i)>=0&&equipment::device_used(soldier,i))||
                    (equipment::module_at(soldier,i)==3u&&equipment::trauma_used(soldier))))
            draw(surface, button, ui_field<void*>(panel, 0x24), -1, panel, 0x3f99999a);
    }
}

} // namespace fw031::equipment_ui
