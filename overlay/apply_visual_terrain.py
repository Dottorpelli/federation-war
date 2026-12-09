"""Keep the existing legacy terrain grid detailed over longer view distances."""
from pathlib import Path


def apply_visual_terrain(root, change):
    root = Path(root)
    here = Path(__file__).resolve().parent
    for filename in ("fw_visual_terrain_rules.h", "fw_visual_terrain.h"):
        (root / "src/d3d/game" / filename).write_text(
            (here / filename).read_text(encoding="utf-8"), encoding="utf-8", newline="\n")
    path = "src/d3d/game/d3d_0e.cpp"
    change(path, '#include "../hook.h"', '#include "../hook.h"\n#include "fw_visual_terrain.h"')
    # Apply once to the freshly recomputed native coefficient. Both consumers
    # (block metrics and point selection) retain the same native value for the
    # rest of the frame. Never rescale the previous frame or modify grid data.
    old = """    fmul3_fstp(&at<float>(bp(g_100bb288()), 0xa8), k, g_100231d8(), k);
    uint32_t n = list_first_10015fd0()(up(g_100bb3dc() + 0x1ddc));"""
    new = """    fmul3_fstp(&at<float>(bp(g_100bb288()), 0xa8), k, g_100231d8(), k);
    *k = fw031::terrain_hd::native_render_factor(*k);
    uint32_t n = list_first_10015fd0()(up(g_100bb3dc() + 0x1ddc));"""
    change(path, old, new)
    (root / "fw_visual_terrain_tests.cpp").write_text(
        (here / "test_visual_terrain.cpp").read_text(encoding="utf-8"), encoding="utf-8", newline="\n")
    with (root / "CMakeLists.txt").open("a", encoding="utf-8", newline="\n") as file:
        file.write("\nadd_executable(fw_visual_terrain_tests fw_visual_terrain_tests.cpp)\n"
                   "target_include_directories(fw_visual_terrain_tests PRIVATE src/d3d/game)\n")
