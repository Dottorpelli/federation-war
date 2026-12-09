"""Apply the native, campaign-wide hive-pressure baseline for pinned v0.3.1.

The caller supplies the existing exact-anchor writer. This module copies its
own header and pure policy tests, and registers the test target. No original
mission file is distributed or rewritten. Native class 0xb5 still controls
every spawn and lifecycle event.
"""

from pathlib import Path
from typing import Callable


def apply_hive_pressure(root: Path, change: Callable[[str, str, str], None]) -> None:
    for name in ("text_43.cpp", "text_4f.cpp"):
        if not (root / "src/re/game" / name).is_file():
            raise RuntimeError(f"Missing pinned hive source: {name}")
    here = Path(__file__).resolve().parent
    (root / "src/re/game/fw_hive_pressure.h").write_bytes(
        (here / "fw_hive_pressure.h").read_bytes())
    (root / "fw_hive_pressure_tests.cpp").write_bytes(
        (here / "test_hive_pressure.cpp").read_bytes())

    holes = "src/re/game/text_43.cpp"
    change(holes, '#include "re.h"',
           '#include "re.h"\n#include "fw_hive_pressure.h"')
    change(holes,
           "void __cdecl send_300_mission_text_43cf10(int, void* obj, int target) {",
           "static void __cdecl fw_native_load_hive_text_43cf10(int, void* obj, int target) {")
    hook = ('RE_HOOK(0x43cf10, send_300_mission_text_43cf10, '
            '"8b 44 24 08 81 ec 04 01 00 00");')
    change(holes, hook, """// entry_b5_message_439d20 passes its initialized hive-state pointer as
// the otherwise-unused first argument. Apply after the native optional bh_*.txt
// parse and before its spawn timer and patrol group are created. The wrapper
// also covers unnamed holes and holes with no individual configuration file.
void __cdecl send_300_mission_text_43cf10(int state, void* obj, int target) {
    fw_native_load_hive_text_43cf10(state,obj,target);
    fw_enemy::apply_loaded_hive(reinterpret_cast<void*>(static_cast<std::uintptr_t>(state)));
}
""" + hook)

    mission = "src/re/game/text_4f.cpp"
    change(mission, '#include "re.h"',
           '#include "re.h"\n#include "fw_hive_pressure.h"')
    entry = "int __cdecl misscont_spawn_uber_bugholes_4f1330() {"
    change(mission, entry, entry + """
    // fn_4edb00 has just reset the live counter and copied Level+0xc4 into
    // this limit. Raise the native admission budget once, before creating
    // any nest; its check and every 40-child array remain unchanged.
    re::global<int>(0x5b8520)=fw_enemy::tune_live_limit(
        re::global<int>(0x5b8520),fw_enemy::enabled());""")

    cmake = root / "CMakeLists.txt"
    content = cmake.read_text(encoding="utf-8")
    if "fw_hive_pressure_tests" in content:
        raise RuntimeError("Hive-pressure test target is already registered")
    cmake.write_text(content + """
# Pure policy checks for the native campaign-wide hive baseline.
add_executable(fw_hive_pressure_tests fw_hive_pressure_tests.cpp)
target_include_directories(fw_hive_pressure_tests PRIVATE src/re/game)
""", encoding="utf-8")
