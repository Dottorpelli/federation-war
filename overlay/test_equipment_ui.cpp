#include "fw_equipment_ui_rules.h"
#include <cmath>
#include <cstdio>

namespace {
int checks = 0;
int failures = 0;
}
#define CHECK(expression) do { ++checks; if (!(expression)) { ++failures; \
    std::fprintf(stderr, "line %d: %s\n", __LINE__, #expression); } } while (false)

int main() {
    using namespace fw031;
    using namespace equipment_ui;
    for (int i = 0; i < equipment::loadout_count; ++i) {
        CHECK(editor_loadout_index(editor_first_loadout_id + i) == i);
        CHECK(equipment::loadout_offset(i) != 0x98);
        CHECK(equipment::loadout_offset(i) != 0x9c);
    }
    CHECK(editor_loadout_index(0x8d) == -1);
    CHECK(editor_loadout_index(0x94) == -1);
    CHECK(!overlaps(editor_preview, {34, 70, 235, 9})); // native name band
    CHECK(editor_preview.y + editor_preview.height + 6 <= editor_device_position(0).y);
    for (const int weapon_x : {44, 82})
        CHECK(!overlaps(editor_preview, {weapon_x, 295, 32, 32}));
    const auto reset = editor_reset_position();
    CHECK(reset.x + 16 <= 285 && reset.y + 16 <= 342); // actual UnitEquipFront
    CHECK(!overlaps(editor_preview, {reset.x, reset.y, 16, 16}));
    // The full old model viewport must fit after projection, including its
    // lowest point. Clipping-only changes fail this condition at scale 1.0.
    CHECK(editor_original_preview.width * editor_preview_scale < editor_preview.width);
    CHECK(editor_original_preview.height * editor_preview_scale < editor_preview.height);
    // Both projection axes get the same ratio, including wide display FOVs.
    for (const float tangent : {0.25f, 0.36397025f, 0.5f, 0.75f, 1.0f, 2.0f}) {
        const float reframed = editor_preview_tangent(tangent);
        CHECK(std::abs(tangent / reframed - editor_preview_scale) < 0.00001f);
    }
    for (int i = 0; i < equipment::device_count; ++i) {
        CHECK(mission_device_index(mission_device_id(i)) == i);
        const auto a = editor_device_position(i);
        const auto b = mission_device_position(i);
        const Rectangle editor{a.x, a.y, 32, 32};
        const Rectangle mission{b.x, b.y, 32, 32};
        CHECK(editor.x >= 114 && editor.x + 32 <= 327 && editor.y + 32 <= 355);
        CHECK(!overlaps(editor, {reset.x, reset.y, 16, 16}));
        CHECK(!overlaps(editor, editor_preview));
        CHECK(!overlaps(mission, {43, 13, 67, 32})); // native weapons
        CHECK(!overlaps(mission, {119, 33, 38, 82})); // native aggression controls
        CHECK(!overlaps(mission, {12, 158, 67, 316})); // native command buttons
        for (int j = 0; j < i; ++j) {
            const auto c = editor_device_position(j);
            const auto d = mission_device_position(j);
            CHECK(!overlaps(editor, {c.x, c.y, 32, 32}));
            CHECK(!overlaps(mission, {d.x, d.y, 32, 32}));
        }
    }
    for (int id : {0, 0x2b, 0x2e, 0x31, 0x3a, 0x100, 0x11b, 0x3ff, 0x402})
        CHECK(mission_device_index(id) == -1);
    DeviceState duplicate{{{0xc3, 0xc3, 0xc3, 0xc3}}, {{false, false, false, false}}};
    for (int i = 0; i < equipment::device_count; ++i) {
        CHECK(first_unused_matching(duplicate, 0xc3) == i);
        duplicate.used[static_cast<std::size_t>(i)] = true;
    }
    CHECK(first_unused_matching(duplicate, 0xc3) == -1);
    CHECK(first_unused_matching(duplicate, -1) == -1);
    CHECK(first_unused_matching(duplicate, 214) == -1);
    DeviceState extra{{{0xc3, 0xc4, 0xc5, 0xc6}}, {{true, true, false, false}}};
    CHECK(first_unused_matching(extra, 0xc5) == 2);
    CHECK(first_unused_matching(extra, 0xc6) == 3);
    CHECK(first_unused_matching(extra, 0xc7) == -1);
    std::printf("Equipment UI: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
