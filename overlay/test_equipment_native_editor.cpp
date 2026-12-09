// Win32 integration: production clone, rectangle calculation, hit test, native
// drag/drop admission and the real equipment-assignment assembly. Engine
// allocation, linked-list primitives, catalog and messaging are test doubles.
#include "fw_equipment_ui_rules.h"
#include "fw_platoon_ui_rules.h"
#include "fw_hud_scale_rules.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <vector>

void __cdecl native_editor_assign(void*, void*, void*, void*);
namespace eq = fw031::equipment;
namespace eui = fw031::equipment_ui;
namespace {
using std::uint8_t;
using std::uint32_t;
static_assert(sizeof(void*) == 4, "Native equipment editor tests require Win32");
int checks = 0;
int drops = 0;
int refreshed = 0;
int unexpected_weapon_routes = 0;
int stock_limit = 12;
int global_5d2224 = 0;
bool selected = true;
constexpr int editor_token = 777;
constexpr int owner_token = 888;
void check(bool good, int line) {
    ++checks;
    if (!good) {
        std::fprintf(stderr, "Native equipment editor check failed at line %d\n", line);
        std::exit(1);
    }
}
#define CHECK(value) check((value), __LINE__)
template<class T = int> T& at(void* value, int offset) {
    return *reinterpret_cast<T*>(static_cast<unsigned char*>(value) + offset);
}
int pointer(void* value) { return static_cast<int>(reinterpret_cast<std::uintptr_t>(value)); }
void* as_ptr(int value) { return reinterpret_cast<void*>(static_cast<std::uintptr_t>(value)); }
alignas(4) std::array<unsigned char, eui::editor_allocation_size> editor{};
alignas(4) std::array<unsigned char, 0x1820> controller{};
alignas(4) std::array<unsigned char, 0x30> editor_self{};
alignas(4) std::array<unsigned char, eq::allocation_size> editor_soldier_data{};
alignas(4) std::array<unsigned char, 0xa0> stock_record{};
alignas(4) std::array<unsigned char, 0x1c> stock_entry{};
alignas(4) std::array<unsigned char, 0x68> view{};
alignas(4) std::array<unsigned char, 0x14> inventory{};
alignas(4) std::array<unsigned char, 0x14> hit_roots{};
std::vector<std::unique_ptr<unsigned char[]>> allocations;
std::map<void*, std::vector<void*>> lists;
std::map<void*, void*> button_images;
std::map<void*, void*> instance_buttons;
std::array<void*, 4> buttons{};
void* stock_button = nullptr;
void* allocate(std::size_t count) {
    auto value = std::make_unique<unsigned char[]>(count);
    void* result = value.get();
    allocations.push_back(std::move(value));
    return result;
}
void* list_first(void* list) {
    const auto& nodes = lists[list];
    return nodes.empty() ? nullptr : nodes.front();
}
void* list_next(void* list, void* node) {
    const auto& nodes = lists[list];
    const auto found = std::find(nodes.begin(), nodes.end(), node);
    return found == nodes.end() || found + 1 == nodes.end() ? nullptr : *(found + 1);
}
void* list_last(void* list) {
    const auto& nodes = lists[list];
    return nodes.empty() ? nullptr : nodes.back();
}
void* list_prev(void* list, void* node) {
    const auto& nodes = lists[list];
    const auto found = std::find(nodes.begin(), nodes.end(), node);
    return found == nodes.end() || found == nodes.begin() ? nullptr : *(found - 1);
}
int list_is_empty(void* list) { return lists[list].empty() ? 1 : 0; }
auto* const native_first = &list_first;
auto* const native_next = &list_next;
const float native_half = 0.5f;
int __cdecl view_point_from_root_535a60(void*, const float* p, float* out) {
    out[0] = p[0]; out[1] = p[1]; return 1;
}
void vec2_sub_chain_404410(void*, const float* p, float* out) {
    out[0] = p[0]; out[1] = p[1];
}
void* __cdecl constructor(int owner, void* parent, int message_parent, int kind, int size,
                        const void* position, const void* rectangle, int order, int callback, int*) {
    CHECK(kind == 0xc3 && size == 0x10 && parent == nullptr && callback == 0);
    void* node = allocate(0x6c);
    void* instance = allocate(0x30);
    void* images = allocate(0xc8);
    at(node, 0x1c) = owner;
    at(node, 8) = order;
    at<void*>(node, 0xc) = instance;
    at(node, 0x4c) = 4;
    at(instance, 0x14) = message_parent;
    if (position) std::memcpy(&at<float>(node, 0x40), position, 8);
    if (rectangle) std::memcpy(&at<float>(node, 0x30), rectangle, 16);
    // Native 404a30 starts drag type and destination acceptance at zero.
    CHECK(at(node, 0x14) == 0 && at(node, 0x18) == 0);
    button_images[node] = images;
    instance_buttons[instance] = node;
    lists[hit_roots.data()].push_back(node);
    return node;
}
void* widget(void* list, int id) {
    for (void* entry : lists[list]) {
        void* node = at<void*>(entry, 8);
        if (at(node, 0x10) == id) return node;
    }
    return nullptr;
}
void append(void* list, void* entry) { lists[list].push_back(entry); }
void* button_data(void* node) { return button_images.at(node); }
int dispatch_image(void* instance, int message, void* image, void* state) {
    CHECK(message == 0x844);
    const int flag = pointer(state);
    CHECK(flag == 1 || flag == 2 || flag == 4);
    const int offset = flag == 4 ? 0x2c : flag == 2 ? 0x60 : 0x94;
    std::memcpy(&at<unsigned char>(button_data(instance_buttons.at(instance)), offset), image, 0x34);
    return 1;
}
int __cdecl engine_dispatch(int target, int message, void* data, void* extra) {
    CHECK(target == editor_token);
    if (message == 0x17) return selected ? pointer(editor_soldier_data.data()) : 0;
    if (message == 0x14) { ++refreshed; return 0; }
    if (message == 0x825) return 0;
    CHECK(message == 0x826);
    ++drops;
    native_editor_assign(editor.data(), editor_self.data(), data, extra);
    return 1;
}
int __cdecl engine_message(int target, int, int message, int, int) {
    if (message == 0x82b) {
        void* node = instance_buttons.at(as_ptr(target));
        return at(button_data(node), 8);
    }
    CHECK(message == 0x818 || message == 0x81a || message == 0x823);
    return 0;
}
int __cdecl engine_release(int) { global_5d2224 = 0; return 1; }
void* __cdecl engine_chain(void* node) { return button_data(node); }
int __cdecl engine_find_slot(int owner, void* unit) {
    CHECK(owner == owner_token && unit == editor_soldier_data.data()); return 36;
}
void* __cdecl engine_catalog(void* table, int) {
    CHECK(table == controller.data() + 0xa8);
    at(stock_entry.data(), 8) = stock_limit;
    return stock_entry.data();
}
int __cdecl engine_count(int owner, int type) {
    CHECK(owner == owner_token);
    int count = 0;
    for (int i = 0; i < eq::device_count; ++i)
        if (eq::read_device(editor_soldier_data.data(), i) == type) ++count;
    return count;
}
void __cdecl engine_copy(void* panel) { CHECK(panel == editor.data()); }
auto* const input_dispatch = &engine_dispatch;
auto* const message_deliver = &engine_message;
auto* const message_deliver_814_404300 = &engine_release;
auto* const chain_405570 = &engine_chain;
auto* const find_slot_table164_4b0010 = &engine_find_slot;
auto* const entry1c_if_state1_52b580 = &engine_catalog;
auto* const count_matching_88_all_5220a0 = &engine_count;
auto* const copy7_28_to_44_524750 = &engine_copy;
auto* const copy_fields_44_to_28_call_523f00_524770 = &engine_copy;
}
namespace re {
template<class T> T* orig(std::uintptr_t address) {
    CHECK(address == 0x404a30);
    return reinterpret_cast<T*>(&constructor);
}
}
namespace fw031 {
int hud_percent_for_view(void*) { return 100; } // preparation is a native canvas
namespace platoon_ui {
template<class T> T& ui_field(void* node, int offset) { return at<T>(node, offset); }
void require_ui(bool good) { CHECK(good); }
using ::allocate;
using ::append;
using ::button_data;
using ::widget;
int dispatch(void* instance, int message, void* image, void* state) {
    return dispatch_image(instance, message, image, state);
}
}
}

#include "fw_equipment_native_editor_extract.h"

namespace {
void* make_button(int id, int x, int type, int mask) {
    const float position[2] = {0, 0};
    const float rectangle[4] = {-16, -16, 16, 16};
    void* node = constructor(pointer(view.data()), nullptr, editor_token, 0xc3, 0x10,
                             position, rectangle, 0, 0, nullptr);
    at(node, 0x10) = id;
    at(node, 0x14) = type;
    at(node, 0x18) = mask;
    at(node, 0x20) = x;
    at(node, 0x24) = 295;
    at(node, 0x28) = 32;
    at(node, 0x2c) = 32;
    at<float>(node, 0x48) = 1.5f;
    void* record = allocate(0xa0);
    at(record, 0x9c) = -1;
    at<void*>(node, 0x64) = record;
    void* entry = allocate(0xc);
    at<void*>(entry, 8) = node;
    append(inventory.data(), entry);
    return node;
}
void release_on(void* target) {
    global_5d2224 = pointer(stock_button);
    message_82b_81a_dispatch_405a80(1, 1, pointer(stock_button), pointer(target));
    CHECK(unexpected_weapon_routes == 0);
}
}

int main() {
    at<void*>(editor.data(), 0) = controller.data();
    at<void*>(editor.data(), 0x18) = editor_self.data();
    at(editor_self.data(), 0x14) = editor_token;
    at(controller.data(), 0x18) = owner_token;
    eq::clear_loadout(editor_soldier_data.data());
    eq::write_word(editor_soldier_data.data(), 0xb8, 0x13572468u);
    at<float>(view.data(), 0x20) = 70.0f;
    at<float>(view.data(), 0x24) = 90.0f;
    // Original frame metadata: inventory drag type5 accepts stock type3.
    buttons[0] = make_button(0x90, 190, 5, 8);
    buttons[1] = make_button(0x91, 228, 5, 8);
    buttons[2] = fw031::platoon_ui::clone_button(inventory.data(), buttons[0], 0x92);
    buttons[3] = fw031::platoon_ui::clone_button(inventory.data(), buttons[0], 0x93);
    for (int i = 0; i < eq::device_count; ++i) {
        void* node = buttons[static_cast<std::size_t>(i)];
        CHECK(at(node, 0x14) == 5 && at(node, 0x18) == 8);
        CHECK(at(node, 0x10) == 0x90 + i);
        const auto p = eui::editor_device_position(i);
        fw031::platoon_ui::position_widget(node, {p.x, p.y});
        at(button_data(node), 8) = 0x200; // native empty inventory destination
    }
    stock_button = make_button(0x8b, 245, 3, 0);
    at(stock_button, 0x24) = 176;
    at<void*>(stock_button, 0x64) = stock_record.data();
    at(button_data(stock_button), 8) = 0x110; // pressed draggable stock item
    at(stock_record.data(), 0x9c) = 0xc3;
    rect_update_all_405600(inventory.data(), 0.0f, 0.0f);
    for (int i = 0; i < eq::device_count; ++i) {
        void* node = buttons[static_cast<std::size_t>(i)];
        const auto p = eui::editor_device_position(i);
        const float x = static_cast<float>(p.x + 16) + 70.0f;
        const float y = static_cast<float>(p.y + 16) + 90.0f;
        // The real hit routine must find the visible slot, including both
        // moved original controls. Rendering uses these same cached centers.
        CHECK(child_hit_test_4047b0(hit_roots.data(), 0, 0, 640, 480, 0, 0, x, y) == node);
        CHECK(at<float>(node, 0x40) + at<float>(view.data(), 0x20) == x);
        CHECK(at<float>(node, 0x44) + at<float>(view.data(), 0x24) == y);
        release_on(node);
        CHECK(drops == i + 1 && refreshed == i + 1);
        CHECK(eq::read_device(editor_soldier_data.data(), i) == 0xc3);
    }
    CHECK(eq::read_word(editor_soldier_data.data(), 0xb8) == 0x13572468u);
    // Reproduce the old clone's zero-mask failure through native admission.
    at(buttons[2], 0x18) = 0;
    const int before = drops;
    release_on(buttons[2]);
    CHECK(drops == before);
    at(buttons[2], 0x18) = 8;
    // Wrong-category weapon drops remain rejected by the same native mask.
    at(stock_button, 0x14) = 2;
    release_on(buttons[0]);
    CHECK(drops == before);
    at(stock_button, 0x14) = 3;
    // All four devices remain editable after assigning them, including both
    // originals; campaign stock limits still stop unavailable assignments.
    at(stock_record.data(), 0x9c) = 0xd1;
    for (int i = 0; i < eq::device_count; ++i) {
        release_on(buttons[static_cast<std::size_t>(i)]);
        CHECK(eq::read_device(editor_soldier_data.data(), i) == 0xd1);
    }
    at(stock_record.data(), 0x9c) = 0xc4;
    stock_limit = 0;
    release_on(buttons[0]);
    CHECK(eq::read_device(editor_soldier_data.data(), 0) == 0xd1);
    stock_limit = 12;
    selected = false;
    release_on(buttons[1]);
    CHECK(eq::read_device(editor_soldier_data.data(), 1) == 0xd1);
    std::printf("Extracted native equipment editor: %d checks passed\n", checks);
}
