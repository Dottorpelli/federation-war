#pragma once

#include "fw_equipment_extensions.h"
#include "fw_harness_upgrade.h"
#include "fw_equipment_ui.h"
#include "fw_hud_texture.h"
#include <array>
#include <cstdint>
#include <cstring>

namespace fw031::equipment_extensions_ui {
using platoon_ui::ui_field;

// Appended after the complete native icon table. No native unit/rank/misc
// index moves, and the virtual token is never a native catalog index.
inline constexpr int native_icons_size = 0x3810;
inline constexpr int comm_icon_offset = native_icons_size;
inline constexpr int harness_icon_offset = native_icons_size + 0x34;
inline constexpr int icons_allocation_size = native_icons_size + 0x68;
inline constexpr int harness_button_id = 0x402;
inline constexpr int harness_button_y = 238;
inline constexpr const char* comm_tip =
    "Fleet Commlink: commander Lt+. +2 airstrikes / +2 Medevac where allowed. "
    "Click equipped radio to remove.";
inline constexpr const char* harness_tip =
    "Combat Harness Mk II: 70 UP, +50% compatible ammo, "
    "+12.5 ARM before rank bonuses. No suit.";

inline const void*& preview_platoon() {
    static const void* value = nullptr;
    return value;
}
struct Scope {
    const void* previous;
    explicit Scope(const void* platoon) : previous(preview_platoon()) { preview_platoon() = platoon; }
    ~Scope() { preview_platoon() = previous; }
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;
};
inline void* active_platoon() {
    void* controller = re::orig<void* __cdecl()>(0x4efff0)();
    return controller ? ui_field<void*>(controller, 0x94) : nullptr;
}
inline const void* icon_platoon() {
    return preview_platoon() ? preview_platoon() : active_platoon();
}
inline int read_loadout(const void* soldier, int index) noexcept {
    if(index >= equipment::weapon_count &&
       equipment_extensions::is_comm_slot(soldier, index - equipment::weapon_count))
        return equipment_extensions::ui_type;
    return equipment::read_loadout(soldier, index);
}
inline int read_device(const void* soldier, int slot) noexcept {
    return equipment::valid_device_index(slot) ? read_loadout(soldier, slot + equipment::weapon_count) : -1;
}
inline int* comm_record() noexcept {
    // Only the ID is read by the UI. The record is deliberately not inserted
    // into the native 214-entry attribute/stock/factory arrays.
    static std::array<int, 0x9c / 4> record = [] {
        std::array<int, 0x9c / 4> result{};
        result[0] = equipment_extensions::ui_type;
        return result;
    }();
    return record.data();
}
inline void* record_for_loadout(void* catalog, const void* soldier, int index) noexcept {
    const int value = read_loadout(soldier, index);
    if(value == equipment_extensions::ui_type) return comm_record();
    if(value < 0 || value >= equipment::catalog_count || !catalog) return nullptr;
    return static_cast<unsigned char*>(catalog) + value * equipment::catalog_stride;
}
inline int comm_count(const void* owner) noexcept {
    if(!owner) return 0;
    int count = 0;
    for(int i = 0; i < platoon::total_count; ++i) {
        const void* soldier = equipment_extensions::soldier_at(owner, i);
        if(!soldier) continue;
        for(int slot = 0; slot < equipment::device_count; ++slot)
            if(equipment_extensions::is_comm_slot(soldier, slot)) { ++count; break; }
    }
    return count;
}
inline void load_icon(void* display, unsigned char* destination,
                      const unsigned char* native, const char* path) {
    std::memcpy(destination, native, 0x34);
    ui_field<int>(destination, 8) = 100;
    ui_field<int>(destination, 0xc) = 0;
    ui_field<int>(destination, 0x10) = 0;
    ui_field<int>(destination, 0x14) = 32;
    ui_field<int>(destination, 0x18) = 32;
    ui_field<float>(destination, 0x20) = 0.f;
    ui_field<float>(destination, 0x24) = 0.f;
    ui_field<float>(destination, 0x28) = 1.f;
    ui_field<float>(destination, 0x2c) = 1.f;
    std::uint32_t texture = 0;
    if(hud_get_texture_ready(display, path, texture)) {
        ui_field<std::uint32_t>(destination, 0x30) = texture;
    } else {
        // A missing installation asset must not produce an invalid texture
        // reference. Keep the known-good native harness image as fallback.
        std::memcpy(destination, native, 0x34);
    }
}
inline void load_icons(void* table, void* display) {
    auto* bytes = static_cast<unsigned char*>(table);
    const auto* source = bytes + harness_upgrade::type_id * 0x34;
    load_icon(display, bytes + comm_icon_offset, source, "common/textures/comm1.ppm");
    load_icon(display, bytes + harness_icon_offset, source, "common/textures/harness2.ppm");
}
inline void* extension_icon(void* table, int type) {
    if(!table) return nullptr;
    auto* bytes = static_cast<unsigned char*>(table);
    if(type == equipment_extensions::ui_type) return bytes + comm_icon_offset;
    if(type == harness_upgrade::type_id && harness_upgrade::owns(icon_platoon()))
        return bytes + harness_icon_offset;
    return nullptr;
}
inline const char* item_tip(const void* platoon, int type) {
    if(type == equipment_extensions::ui_type) return comm_tip;
    if(type == harness_upgrade::type_id && harness_upgrade::owns(platoon)) return harness_tip;
    return re::orig<const char* __cdecl(int, int)>(0x401740)(0, type);
}
inline void* editor_platoon(void* panel) {
    void* controller = panel ? ui_field<void*>(panel, 0) : nullptr;
    return controller ? ui_field<void*>(controller, 0x18) : nullptr;
}
inline void* editor_soldier(void* self) {
    if(!self) return nullptr;
    return reinterpret_cast<void*>(static_cast<std::uintptr_t>(
        re::orig<int __cdecl(int, int, int, int)>(0x5381c0)(
            ui_field<int>(self, 0x14), 0x17, 0, 0)));
}
inline bool editor_message(void* self, std::uint32_t message, void* control) {
    if(!self || !control || (message != 0x82e && message != 0x823)) return false;
    void* instance = ui_field<void*>(self, 0x2c);
    void* panel = instance ? ui_field<void*>(instance, 8) : nullptr;
    void* soldier = editor_soldier(self);
    if(!panel || !soldier) return false;
    const int id = ui_field<int>(control, 0x10);
    const int index = equipment_ui::editor_loadout_index(id);
    int type = -1;
    if(index >= 0) type = read_loadout(soldier, index);
    else if(id >= 0x8b && id <= 0x8d) {
        void* record = ui_field<void*>(control, 0x64);
        if(record) type = ui_field<int>(record, 0x9c);
    }
    const void* owner = editor_platoon(panel);
    if(message == 0x82e && (type == equipment_extensions::ui_type ||
       (type == harness_upgrade::type_id && harness_upgrade::owns(owner)))) {
        re::orig<int __cdecl(const char*)>(0x47a510)(item_tip(owner, type));
        return true;
    }
    if(message == 0x823 && index >= equipment::weapon_count &&
       type == equipment_extensions::ui_type) {
        equipment_extensions::clear_comm(soldier);
        re::orig<int __cdecl(void*)>(0x523f00)(panel);
        // The parent owns the overview portraits. Match native device edits so
        // removing the radio also refreshes equipment-mode strike-team icons.
        re::orig<int __cdecl(int, int, int, int)>(0x5381c0)(
            ui_field<int>(self, 0x14), 0x14, 0, 0);
        return true;
    }
    return false;
}
inline bool assign_comm(void* panel, void* soldier, int control) {
    const int slot = equipment_ui::editor_loadout_index(control) - equipment::weapon_count;
    return equipment_extensions::set_comm(editor_platoon(panel), soldier, slot);
}

inline void prepare_upgrade(void* panel) {
    if(!panel) return;
    void* list = ui_field<void*>(panel, 0x24);
    void* source = platoon_ui::widget(list, 0x2e);
    void* button = platoon_ui::clone_button(list, source, harness_button_id);
    platoon_ui::position_widget(button, {46, harness_button_y});
}
inline bool upgrade_message(void* self, std::uint32_t message, void* control) {
    // Native non-GUI messages may carry an integer or a smaller data record.
    // Inspect a control ID only after admitting click/tooltip messages.
    if(!self || (message != 0x823 && message != 0x82e) || !control ||
       ui_field<int>(control, 0x10) != harness_button_id) return false;
    void* instance = ui_field<void*>(self, 0x2c);
    void* panel = instance ? ui_field<void*>(instance, 8) : nullptr;
    if(!panel) return true;
    if(message == 0x82e) {
        re::orig<int __cdecl(const char*)>(0x47a510)(harness_tip);
        return true;
    }
    void* controller = ui_field<void*>(panel, 4);
    const void* committed = controller ? ui_field<void*>(controller, 0x18) : nullptr;
    void* preview = ui_field<void*>(panel, 0x304);
    harness_upgrade::toggle_preview(committed, preview, ui_field<int>(panel, 0x300) != 0);
    return true;
}
inline void draw_upgrade(void* view, void* panel, void* font, float offset) {
    if(!view || !panel || !font) return;
    void* controller = ui_field<void*>(panel, 4);
    const void* committed = controller ? ui_field<void*>(controller, 0x18) : nullptr;
    const void* preview = ui_field<void*>(panel, 0x304);
    const bool editable = ui_field<int>(panel, 0x300) != 0 && !harness_upgrade::owns(committed);
    const bool bought = harness_upgrade::owns(preview);
    const bool affordable = harness_upgrade::affordable(preview);
    const std::uint32_t color = !editable ? 0xff646464u :
        bought ? 0xff008000u : affordable ? 0xff00e600u : 0xffc80000u;
    void* button = platoon_ui::widget(ui_field<void*>(panel, 0x24), harness_button_id);
    re::orig<std::uint32_t __cdecl(void*, int)>(0x4056e0)(button, editable && (bought || affordable));
    re::orig<int __cdecl(void*, void*, const char*, float, float, float, std::uint32_t)>(0x5386a0)(
        view, font, "Combat Harness Mk II", offset + 59.f, 238.f, 1.f, color);
    re::orig<int __cdecl(void*, void*, const char*, float, float, float, std::uint32_t)>(0x538730)(
        view, font, "70", offset + 266.f, 238.f, 1.f, color);
}
} // namespace fw031::equipment_extensions_ui
