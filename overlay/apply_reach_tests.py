"""Compile the applied ownership helpers, both range gates and automatic acquisition."""
from pathlib import Path
import shutil


def apply_reach_tests(root: Path, change) -> None:
    del change
    root = Path(root)
    text = (root / "src/re/game/text_42.cpp").read_text(encoding="utf-8")

    def section(start, end):
        if text.count(start) != 1 or text.count(end) != 1:
            raise RuntimeError(f"Missing or ambiguous native reach test anchors: {start}, {end}")
        begin = text.index(start)
        return text[begin:text.index(end, begin)]

    parts = [section("// ---- Career weapon engagement helpers", "// No equipment writes")]
    for name in ("range_flag_update_4235f0", "attack_check_flags_42d650", "target_find_nearest_423260"):
        address = name.rsplit("_", 1)[1]
        parts.append(section(f"int __cdecl {name}(", f"RE_HOOK(0x{address},"))

    text = (root / "src/re/game/text_49.cpp").read_text(encoding="utf-8")
    parts.append(section("int __cdecl grid_visit_cells_497a60(", "RE_HOOK(0x497a60,"))

    cmake = root / "CMakeLists.txt"
    build = cmake.read_text(encoding="utf-8")
    if "fw_reach_native_tests" in build:
        raise RuntimeError("Native reach tests already installed")
    (root / "fw_reach_native_extract.h").write_text("\n".join(parts), encoding="utf-8", newline="\n")
    shutil.copyfile(Path(__file__).with_name("test_reach_native.cpp"), root / "fw_reach_native_tests.cpp")
    cmake.write_text(build + """
add_executable(fw_reach_native_tests fw_reach_native_tests.cpp)
target_include_directories(fw_reach_native_tests PRIVATE src/re/game)
""", encoding="utf-8", newline="\n")
