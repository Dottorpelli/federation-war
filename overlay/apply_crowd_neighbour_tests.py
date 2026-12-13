"""Exercise the actual bounded neighbour callback and pinned re-stta 0.3.2.

Only the two original global filter addresses are bound to fixture globals.
Windows x86 executes the unchanged extracted x87 predicates and list writes.
"""
from pathlib import Path
import shutil
import subprocess


def _section(text: str, start: str, end: str) -> str:
    if text.count(start) != 1:
        raise RuntimeError(f"Crowd neighbour test: ambiguous anchor {start!r}")
    begin = text.index(start)
    return text[begin:text.index(end, begin)]


def _callback(text: str, name: str) -> str:
    code = _section(text, "__declspec(naked) int __cdecl grid_collect_in_range_497ac0(",
                    "\nRE_HOOK(0x497ac0,")
    for address, binding in (("0x5b4634", "native_filter_enabled"),
                             ("0x5b4638", "native_filter_mask")):
        old = f"dword ptr ds:[{address}]"
        if code.count(old) != 1:
            raise RuntimeError("Crowd neighbour test: native filter access changed")
        code = code.replace(old, f"dword ptr [{binding}]")
    return code.replace("grid_collect_in_range_497ac0(", name + "(", 1)


def apply_crowd_neighbour_tests(root: Path, change) -> None:
    del change
    root = Path(root)
    here = Path(__file__).resolve().parent
    relative = "src/re/game/text_w23_2.cpp"
    current = (root / relative).read_text(encoding="utf-8")
    upstream = subprocess.check_output(
        ["git", "-C", str(root), "show", "HEAD:" + relative], text=True, encoding="utf-8")
    diagnostic = _section(current, "void __cdecl fw_crowd_neighbour_limit(",
                          "\n}  // namespace\n")
    generated = "// Generated from the applied source and exact pinned upstream.\nnamespace {\n"
    generated += diagnostic + "\n" + _callback(current, "native_collect_current") + "\n"
    generated += _callback(upstream, "native_collect_upstream") + "\n} // namespace\n"
    (root / "fw_crowd_neighbour_extract.h").write_text(generated, encoding="utf-8", newline="\n")
    shutil.copyfile(here / "test_crowd_neighbour.cpp", root / "fw_crowd_neighbour_tests.cpp")
    cmake = root / "CMakeLists.txt"
    text = cmake.read_text(encoding="utf-8")
    if "fw_crowd_neighbour_tests" in text:
        raise RuntimeError("Crowd neighbour tests already installed")
    cmake.write_text(text + """
add_executable(fw_crowd_neighbour_tests fw_crowd_neighbour_tests.cpp)
""", encoding="utf-8", newline="\n")
