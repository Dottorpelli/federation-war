"""Draw-only high-density Arial glyphs for identified native HUD fonts."""

from pathlib import Path
from typing import Callable


def apply_hud_text(root: Path, change: Callable[[str, str, str], None]) -> None:
    here = Path(__file__).resolve().parent
    for name in ("fw_hud_text_rules.h", "fw_hud_text_gdi.h", "fw_hud_text.h"):
        (root / "src/re/game" / name).write_bytes((here / name).read_bytes())
    for source, target in (("test_hud_text.cpp", "fw_hud_text_tests.cpp"),
                           ("test_hud_text_gdi.cpp", "fw_hud_text_gdi_tests.cpp")):
        (root / target).write_bytes((here / source).read_bytes())

    path = "src/re/game/text_53.cpp"
    change(path, '#include "re.h"', '#include "re.h"\n#include "fw_hud_text.h"')
    change(path,
           """    object_with_children_free_539ca0(obj);
    return out;
}
RE_HOOK(0x5383e0, font_frames_copy_5383e0,""",
           """    object_with_children_free_539ca0(obj);
    fw031::hud_text::register_font(out,a1,a2);
    return out;
}
RE_HOOK(0x5383e0, font_frames_copy_5383e0,""")
    unscaled = """int __cdecl glyphs_draw_538550(uint8_t* view, uint8_t* font, const uint8_t* s, int count, float x, float y, uint32_t a7,
                               uint32_t a8) {"""
    change(path, unscaled, unscaled + "\n    font=fw031::hud_text::draw_font(view,font);")
    scaled = """int __cdecl glyphs_draw_538dd0(void* view, uint8_t* font, const uint8_t* s, int len, float x, float y, int color_a,
                               float scale, int color_b, const float* clip) {"""
    change(path, scaled, scaled + "\n    font=fw031::hud_text::draw_font(view,font,scale);")
    change("src/re/game/text_40.cpp", '#include "re.h"',
           '#include "re.h"\n#include "fw_hud_text.h"')
    release = "int __cdecl free_ptrs_1c_402e40(void* p) {"
    change("src/re/game/text_40.cpp", release,
           release + "\n    fw031::hud_text::unregister_main_fonts(p);")

    cmake=root / "CMakeLists.txt"
    content=cmake.read_text(encoding="utf-8")
    if "fw_hud_text_tests" in content:
        raise RuntimeError("HUD text tests already registered")
    cmake.write_text(content + '''
# Pure metric/baseline invariants plus a real Windows GDI outline smoke test.
target_link_libraries(stta_re PRIVATE gdi32)
add_executable(fw_hud_text_tests fw_hud_text_tests.cpp)
target_include_directories(fw_hud_text_tests PRIVATE src/re/game)
add_executable(fw_hud_text_gdi_tests fw_hud_text_gdi_tests.cpp)
target_include_directories(fw_hud_text_gdi_tests PRIVATE src/re/game)
target_link_libraries(fw_hud_text_gdi_tests PRIVATE gdi32)
''', encoding="utf-8")
