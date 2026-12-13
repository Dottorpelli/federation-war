"""Apply bounded, render-only PDO refinement to pinned legacy re-stta 0.3.2."""

from pathlib import Path
from typing import Callable


def apply_visual_geometry(root: Path, change: Callable[[str, str, str], None]) -> None:
    here = Path(__file__).resolve().parent
    for name in ("fw_visual_geometry.h", "fw_visual_geometry_rules.h", "fw_visual_geometry_cache.h", "fw_model_focus.h",
                 "fw_model_capture_wire.h", "fw_model_capture.h",
                 "fw_model_replacement_wire.h", "fw_model_replacement.h", "fw_remastered_models.h"):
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
        const char* const fw_type_name=reinterpret_cast<const char*>(g_spw_types+
            at<int>(obj,0x14)*0x60+8);
        uint8_t* const fw_surface=fw_visual::geometry::render_node(node,g_index_5c0110,fw_draw_node,fw_type_name,idx);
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


    # A cached bone-set lookup does not mutate any draw-node data. Preserve
    # its existing geometry cache. Invalidate conservatively before a real
    # table growth or allocation/fill instead of before every file lookup.
    change(source, """        if (at<uint32_t>(type, 0x20) < n) {
            uint8_t* nb = static_cast<uint8_t*>(heap_alloc_zero(g_main_heap, static_cast<int>(n << 4)));""",
           """        if (at<uint32_t>(type, 0x20) < n) {
            fw_visual::geometry::invalidate_cache();
            uint8_t* nb = static_cast<uint8_t*>(heap_alloc_zero(g_main_heap, static_cast<int>(n << 4)));""")
    change(source, """        if (at<uint32_t>(at<uint8_t*>(type, 0x28), *out_set * 16) == 0) {
            at<uint32_t>(at<uint8_t*>(type, 0x28), *out_set * 16) = at<uint32_t>(data, 0x1c);""",
           """        if (at<uint32_t>(at<uint8_t*>(type, 0x28), *out_set * 16) == 0) {
            fw_visual::geometry::invalidate_cache();
            at<uint32_t>(at<uint8_t*>(type, 0x28), *out_set * 16) = at<uint32_t>(data, 0x1c);""")
    # Full bone-set construction is also a mutation, even when it ultimately
    # fails. Keep the original data lifetime boundary conservative.
    change(source, """    *out = 0;
    at<void*>(type, 0x28) = heap_alloc_zero(g_main_heap, at<int>(type, 0x20) << 4);""",
           """    *out = 0;
    fw_visual::geometry::invalidate_cache();
    at<void*>(type, 0x28) = heap_alloc_zero(g_main_heap, at<int>(type, 0x20) << 4);""")
    # Individual native entry releases can bypass the type-level release.
    # Erase that node before its arrays are freed; other nodes survive.
    change(source, """        uint8_t* e = at<uint8_t*>(entry, 0xc) + elem;
        heap_free(at<void*>(e, 0x64));""",
           """        uint8_t* e = at<uint8_t*>(entry, 0xc) + elem;
        fw_visual::geometry::invalidate_node(e);
        heap_free(at<void*>(e, 0x64));""")
    # Packed animation blocks have a distinct direct free path.
    change("src/re/game/text_53.cpp", """    flags = f & ~1u;
    uint8_t* spw = g_spw_types;
    return heap_free(at<void*>(spw, i * 0x60 + 0x5c));""",
           """    flags = f & ~1u;
    fw_visual::geometry::invalidate_cache();
    uint8_t* spw = g_spw_types;
    return heap_free(at<void*>(spw, i * 0x60 + 0x5c));""")

    cmake=root / "CMakeLists.txt"
    content=cmake.read_text(encoding="utf-8")
    if "fw_visual_geometry_tests" in content:
        raise RuntimeError("Visual geometry tests already registered")
    cmake.write_text(content + '''
# Pure surface and native-header invariants; no original game assets required.
add_executable(fw_visual_geometry_tests fw_visual_geometry_tests.cpp)
target_include_directories(fw_visual_geometry_tests PRIVATE src/re/game)
''', encoding="utf-8", newline="\n")
