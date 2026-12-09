"""Add optional, surface-only Classic HD to the exact legacy D3D upload paths."""
from pathlib import Path


def apply_visual_texture(root, change):
    root = Path(root)
    here = Path(__file__).resolve().parent
    for filename in ("fw_visual_texture_rules.h", "fw_visual_texture_source.h", "fw_image_reconstruction.h",
                     "fw_visual_texture_quality.h", "fw_visual_texture.h"):
        (root / "src/d3d/game" / filename).write_text(
            (here / filename).read_text(encoding="utf-8"), encoding="utf-8", newline="\n")
    path = "src/d3d/game/d3d_0e.cpp"
    change(path, '#include "../hook.h"', '#include "../hook.h"\n#include "fw_visual_texture.h"')
    for address in ("100105c0", "100108d0"):
        p = root / path
        text = p.read_text(encoding="utf-8")
        start = text.index(f"// FUNCTION: D3D 0x{address}\n")
        end = text.index(f"D3D_HOOK(0x{address},", start)
        body = text[start:end]
        anchor = "    return 1;\n}"
        if body.count(anchor) != 1:
            raise RuntimeError(f"{path}: texture upload success anchor mismatch at {address}")
        updated = body.replace(anchor,
            "    fw031::texture_hd::after_upload(owner, entry);\n" + anchor, 1)
        change(path, body, updated)
    path = "src/d3d/game/d3d_10.cpp"
    change(path, '#include "../hook.h"', '#include "../hook.h"\n#include "fw_visual_texture.h"')
    # Both release helpers matter: one unloads an individual slot, the other
    # tears down complete path groups/texture tables on purge or device changes.
    for address in ("10010e40", "10011120"):
        p = root / path
        text = p.read_text(encoding="utf-8")
        start = text.index(f"// FUNCTION: D3D 0x{address}\n")
        end = text.index(f"D3D_HOOK(0x{address},", start)
        body = text[start:end]
        anchor = "if (w(entry, 8)) {" if address == "10010e40" else "if (result) {"
        if body.count(anchor) != 1:
            raise RuntimeError(f"D3D texture release anchor mismatch at {address}")
        spaces = "            " if address == "10010e40" else "        "
        updated = body.replace(anchor, anchor + "\n" + spaces +
            "fw031::texture_hd::before_release(w(entry, 8));", 1)
        change(path, body, updated)
    (root / "fw_visual_texture_tests.cpp").write_text(
        (here / "test_visual_texture.cpp").read_text(encoding="utf-8"), encoding="utf-8", newline="\n")
    with (root / "CMakeLists.txt").open("a", encoding="utf-8", newline="\n") as file:
        file.write("\nadd_executable(fw_visual_texture_tests fw_visual_texture_tests.cpp)\n"
                   "target_include_directories(fw_visual_texture_tests PRIVATE src/d3d/game)\n")
