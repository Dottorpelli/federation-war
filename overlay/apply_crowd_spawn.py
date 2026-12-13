"""Exercise the native hive spawn position from re-stta 0.3.2 (#3989).

Upstream now copies the Z component as a scalar. Verify that contract before
extracting production code for the FW RNG, coordinate and collision tests.
"""
from pathlib import Path
from typing import Callable


def _function(text: str, address: str) -> str:
    begin = f"// FUNCTION: STTA 0x{address}\n"
    end = f"\nRE_HOOK(0x{address},"
    if text.count(begin) != 1 or text.count(end) != 1:
        raise RuntimeError(f"Crowd spawn: ambiguous native function {address}")
    return text[text.index(begin):text.index(end)]


def _helper(text: str, signature: str) -> str:
    if text.count(signature) != 1:
        raise RuntimeError(f"Crowd spawn: changed native helper {signature}")
    start = text.index(signature)
    return text[start:text.index("\n}\n", start) + 2]


def apply_crowd_spawn(root: Path, _change: Callable[[str, str, str], None]) -> None:
    root = Path(root)
    here = Path(__file__).resolve().parent
    relative = "src/re/game/text_43_w152.cpp"
    current = (root / relative).read_text(encoding="utf-8")
    function = _function(current, "439940")
    if function.count("pos[2] = base[2];") != 1 or "copy3(&pos[2]" in function:
        raise RuntimeError("Crowd spawn: expected the 0.3.2 scalar Z transfer")
    helpers = [_helper(current, signature) for signature in (
        "uint8_t* bytes_at(void* p, int offset) {",
        "float bitsf(int v) {",
        "void copy3(void* dst, const void* src) {",
    )]
    extract = "// Generated from corrected production source; no legacy defective body.\n"
    extract += "\n\n".join(helpers + [function]) + "\n"
    (root / "fw_crowd_spawn_extract.h").write_text(extract, encoding="utf-8", newline="\n")
    (root / "fw_crowd_spawn_tests.cpp").write_bytes((here / "test_crowd_spawn.cpp").read_bytes())
    cmake = root / "CMakeLists.txt"
    text = cmake.read_text(encoding="utf-8")
    if "fw_crowd_spawn_tests" in text:
        raise RuntimeError("Crowd spawn tests already installed")
    cmake.write_text(text + """
# Exact corrected hive spawn position, scalar Z bits and collision/RNG contract.
add_executable(fw_crowd_spawn_tests fw_crowd_spawn_tests.cpp)
target_compile_features(fw_crowd_spawn_tests PRIVATE cxx_std_20)
if(MSVC)
    target_compile_options(fw_crowd_spawn_tests PRIVATE /W4 /WX)
endif()
""", encoding="utf-8", newline="\n")
