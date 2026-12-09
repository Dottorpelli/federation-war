"""Apply bounded, render-only PDO refinement to pinned legacy re-stta 0.3.1."""

from pathlib import Path
from typing import Callable


def apply_visual_geometry(root: Path, change: Callable[[str, str, str], None]) -> None:
    here = Path(__file__).resolve().parent
    for name in ("fw_visual_geometry.h", "fw_visual_geometry_rules.h"):
        (root / "src/re/game" / name).write_bytes((here / name).read_bytes())
    (root / "fw_visual_geometry_tests.cpp").write_bytes(
        (here / "test_visual_geometry.cpp").read_bytes())

    for file in ("text_53.cpp", "text_54.cpp"):
        change("src/re/game/" + file, '#include "re.h"',
               '#include "re.h"\n#include "fw_visual_geometry.h"')

    source = "src/re/game/text_54.cpp"
    before = '''        reinterpret_cast<Fn>(at<uint32_t>(g_ctx_5c4f48, 0xf4))(g_data_5c69ec, node, top + 0x20, mat, p4,
                                                               at<uint32_t>(rec, 4), &g_data_5c69f0, g_data_5be674);'''
    after = '''        // Only the synchronous driver argument sees the refined surface.
        // Native hierarchy, locators, simulation and source node stay intact.
        alignas(4) uint8_t fw_draw_node[0x7c];
        uint8_t* const fw_surface=fw_visual::geometry::render_node(node,g_index_5c0110,fw_draw_node);
        reinterpret_cast<Fn>(at<uint32_t>(g_ctx_5c4f48, 0xf4))(g_data_5c69ec, fw_surface, top + 0x20, mat, p4,
                                                               at<uint32_t>(rec, 4), &g_data_5c69f0, g_data_5be674);'''
    change(source, before, after)

    # This distance belongs only to object draw-LOD selection. Leave the
    # selector itself and its BSP caller untouched. The resulting level still
    # chooses the original hierarchy and is inherited by attached subobjects.
    change(source, '''            const uint32_t lv = level_by_threshold_535860(
                g_dat_5be670, d, at<uint32_t>(g_spw_types, at<int>(obj, 0x14) * 0x60 + 0x20) - 1);''',
           '''            const uint32_t lv = level_by_threshold_535860(
                g_dat_5be670, fw_visual::geometry::native_lod_distance_squared(d),
                at<uint32_t>(g_spw_types, at<int>(obj, 0x14) * 0x60 + 0x20) - 1);''')

    # Invalidate before any release, allocation/reuse or bone-set replacement.
    for path, anchor in (
        ("src/re/game/text_53.cpp", "int __cdecl spw_type_build_5340e0(uint8_t* obj, uint8_t* t, uint8_t* m, uint8_t* names, float scale) {"),
        ("src/re/game/text_53.cpp", "void* __cdecl spw_types_recreate_532c90() {"),
        (source, "int __cdecl spw_types_release_all_546fc0() {"),
        (source, "int __cdecl spw_type_load_bone_set_5485c0(uint32_t a1, int idx, const char* path, int* out_set, uint32_t a5) {"),
    ):
        change(path, anchor, anchor + "\n    fw_visual::geometry::invalidate_cache();")

    # A release request for a still-referenced type is a no-op. Do not clear
    # every cached surface when an individual soldier/bug merely loses a ref.
    change(source, """    const uint32_t f54 = at<uint32_t>(p, 0x54);
    if (f54 != 0) return static_cast<int>(f54);
    if (at<int>(p, 0x30) != 0) return anim_release_spw_block_5346b0(idx);""",
           """    const uint32_t f54 = at<uint32_t>(p, 0x54);
    if (f54 != 0) return static_cast<int>(f54);
    fw_visual::geometry::invalidate_cache();
    if (at<int>(p, 0x30) != 0) return anim_release_spw_block_5346b0(idx);""")

    cmake=root / "CMakeLists.txt"
    content=cmake.read_text(encoding="utf-8")
    if "fw_visual_geometry_tests" in content:
        raise RuntimeError("Visual geometry tests already registered")
    cmake.write_text(content + '''
# Pure surface and native-header invariants; no original game assets required.
add_executable(fw_visual_geometry_tests fw_visual_geometry_tests.cpp)
target_include_directories(fw_visual_geometry_tests PRIVATE src/re/game)
''', encoding="utf-8", newline="\n")
