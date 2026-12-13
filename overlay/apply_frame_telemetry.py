"""Add bounded QPC telemetry to the pinned native frame and view hooks."""
from pathlib import Path


def apply_frame_telemetry(root, change):
    here=Path(__file__).resolve().parent
    for name in ("fw_frame_telemetry_rules.h","fw_frame_telemetry.h"):
        (root/"src/re/game"/name).write_text(
            (here/name).read_text(encoding="utf-8"),encoding="utf-8",newline="\n")
    file="src/re/game/frame.cpp"
    change(file,'#include "fw_hud_scale.h"',
           '#include "fw_hud_scale.h"\n#include "fw_frame_telemetry.h"')
    change(file,"void __cdecl frame_stats_update() {\n    profile_frame_end(system_get(0));",
           "void __cdecl frame_stats_update() {\n"
           "    fw031::frame_telemetry::observe_frame();\n    profile_frame_end(system_get(0));")
    change(file,"void __cdecl views_render() {\n    namespace l = re::list;",
           "void __cdecl views_render() {\n"
           "    fw031::frame_telemetry::ViewScope fw_perf_scope;\n    namespace l = re::list;")
    (root/"fw_frame_telemetry_tests.cpp").write_text(
        (here/"test_frame_telemetry.cpp").read_text(encoding="utf-8"),
        encoding="utf-8",newline="\n")
    with (root/"CMakeLists.txt").open("a",encoding="utf-8") as file:
        file.write("\nadd_executable(fw_frame_telemetry_tests fw_frame_telemetry_tests.cpp)\n"
                   "target_include_directories(fw_frame_telemetry_tests PRIVATE src/re/game)\n"
                   "target_compile_features(fw_frame_telemetry_tests PRIVATE cxx_std_20)\n"
                   "if(MSVC)\n    target_compile_options(fw_frame_telemetry_tests PRIVATE /W4 /WX)\nendif()\n")
