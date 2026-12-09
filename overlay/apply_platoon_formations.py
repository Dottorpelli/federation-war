"""Extend native formation inputs and launch lists to 28 without moving state."""
from pathlib import Path
from typing import Callable
from apply_hud_scale import _function


def _replace(code: str, old: str, new: str, count: int = 1) -> str:
    if code.count(old) != count:
        raise RuntimeError(f"Platoon formations: {old!r}: {code.count(old)}, expected {count}")
    return code.replace(old, new)


def apply_platoon_formations(root: Path, change: Callable[[str, str, str], None]) -> None:
    root = Path(root)
    here = Path(__file__).resolve().parent
    name = "fw_platoon_formation_rules.h"
    (root / "src/re/game" / name).write_text((here / name).read_text(encoding="utf-8"),
                                            encoding="utf-8", newline="\n")
    for path in ("src/re/game/text_49.cpp", "src/re/game/text_50.cpp", "src/re/game/text_50b.cpp"):
        change(path, '#include "re.h"', '#include "re.h"\n#include "fw_platoon_formation_rules.h"')

    path = "src/re/game/text_49.cpp"
    _function(root, path, "499cd0", lambda c: _replace(c, '    const int heap = at<int>(a, 0);', '''    fw031::platoon_formations::Expanded expanded;
    if (fw031::platoon_formations::expand_template(name ? name : "", n, m, src, tag, expanded)) {
        n = fw031::platoon_formations::capacity;
        m = n;
        src = expanded.data();
    }
    const int heap = at<int>(a, 0);'''), change)

    def formation_apply(code: str) -> str:
        code = _replace(code, "uint8_t* units[24];", "uint8_t* units[fw031::platoon_formations::capacity];")
        return _replace(code, "if (n >= 0x18) break;",
                        "if (n >= fw031::platoon_formations::capacity) break;")
    _function(root, path, "492390", formation_apply, change)

    def selected_formation(code: str) -> str:
        code = _replace(code, "int units[24];", "int units[fw031::platoon_formations::capacity];")
        return _replace(code, "reinterpret_cast<int>(units), 0x18)",
                        "reinterpret_cast<int>(units), fw031::platoon_formations::capacity)")
    _function(root, path, "492a40", selected_formation, change)
    _function(root, path, "492600", selected_formation, change)

    # The native launch list ends at +d0, immediately followed by camera state.
    # Move the whole ID array into an appended tail; no old state offset moves.
    path = "src/re/game/text_50b.cpp"
    def collect(code: str) -> str:
        code = _replace(code, "i < 0x15", "i < fw031::platoon_formations::capacity")
        code = _replace(code, "< 0x18", "< fw031::platoon_formations::capacity", 2)
        return _replace(code, "0x70 + at(p, 0x6c) * 4",
                        "fw031::platoon_formations::launch_table_offset + at(p, 0x6c) * 4", 3)
    _function(root, path, "50fc80", collect, change)
    _function(root, path, "50f6b0", lambda c: _replace(c,
              "0xf4, 0x50f730, 4, 0xf4, 0x589f08, 16",
              "0xf4, 0x50f730, 4, fw031::platoon_formations::launch_allocation_size, 0x589f08, 16"), change)

    def contains(code: str) -> str:
        start = code.index('{')
        end = code.rindex('}')
        return code[:start + 1] + '''
    return fw031::platoon_formations::launch_contains(p, static_cast<uint32_t>(v)) ? 1 : 0;
''' + code[end:]
    _function(root, "src/re/game/text_50.cpp", "50fda0", contains, change)

    def launch(code: str) -> str:
        code = _replace(code, "[esi + ecx*4 + 0x70]", "[esi + ecx*4 + 0xf4]")
        return _replace(code, "mov ecx, 0x3d", "mov ecx, 0x59")
    _function(root, "src/re/game/text_w24_10.cpp", "50f730", launch, change)

    target = "fw_platoon_formation_tests"
    (root / (target + ".cpp")).write_text((here / "test_platoon_formations.cpp").read_text(encoding="utf-8"),
                                          encoding="utf-8", newline="\n")
    with (root / "CMakeLists.txt").open("a", encoding="utf-8") as file:
        file.write(f"\nadd_executable({target} {target}.cpp)\n"
                   f"target_include_directories({target} PRIVATE src/re/game)\n")
