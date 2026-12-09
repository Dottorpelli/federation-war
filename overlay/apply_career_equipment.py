"""Preserve native officer armor eligibility after extended promotions.

Run after all career/equipment patches. Only the rank-table lookup changes;
the native side, specialization and campaign-class gates remain authoritative.
The test extracts the exact production gate and its previous reference.
"""
from pathlib import Path
import shutil


def _function(root: Path, file: str, address: str) -> str:
    text = (root / "src/re/game" / file).read_text(encoding="utf-8")
    marker = f"// FUNCTION: STTA 0x{address}\n"
    if text.count(marker) != 1:
        raise RuntimeError(f"Career equipment: ambiguous function {file}:{address}")
    start = text.index(marker)
    return text[start:text.index(f"RE_HOOK(0x{address},", start)]


def apply_career_equipment(root, change):
    root = Path(root)
    here = Path(__file__).resolve().parent
    native = (root / "src/re/game/text_4b.cpp").read_text(encoding="utf-8")
    if '#include "fw_career_runtime.h"' not in native:
        raise RuntimeError("Career equipment requires the native career runtime")
    previous = _function(root, "text_4b.cpp", "4b0f30")
    old = "    const int* t = &re::global<int>(0x56cffc + at(a, 0x54) * 0x48);"
    new = """    // ABWEICHUNG: newly reachable Major/Colonel use the existing officer row.
    const int family = fw031::armor_rule_family(fw031::runtime().rules, at(a, 0x54));
    const int* t = &re::global<int>(0x56cffc + family * 0x48);"""
    if previous.count(old) != 1:
        raise RuntimeError("Career equipment: native armor rank lookup changed")
    change("src/re/game/text_4b.cpp", previous, previous.replace(old, new, 1))

    generated = "// Generated from current production functions. Do not edit.\nnamespace {\n"
    generated += _function(root, "text_4b.cpp", "4b0f30")
    generated += previous.replace("slot_rule_check_4b0f30(", "previous_slot_rule_check_4b0f30(", 1)
    # Native collector uses int-sized pointer records. Compile it unchanged on
    # Win32; the gate above needs no ABI adapter and also executes portably.
    generated += "\n#if UINTPTR_MAX == UINT32_MAX\n"
    # text_52 declares the hooked gate's second parameter as void*, whereas
    # its implementation declares int*. Bind that original compatible ABI
    # explicitly when the two translation units are compiled into one test.
    generated += """
int __cdecl slot_rule_check_4b0f30(void* value, uint8_t* record, int campaign) {
    return slot_rule_check_4b0f30(value, reinterpret_cast<int*>(record), campaign);
}
"""
    generated += _function(root, "text_4a.cpp", "4aea70")
    generated += _function(root, "text_4a.cpp", "4aea90")
    marker = "uint8_t* record_with_flags(int idx, uint32_t mask) {"
    if native.count(marker) != 1:
        raise RuntimeError("Career equipment: native catalog enumeration changed")
    begin = native.index(marker)
    generated += native[begin:native.index("\n}\n", begin) + 3]
    generated += _function(root, "text_4b.cpp", "4b0c30")
    generated += _function(root, "text_52.cpp", "523ab0")
    generated += _function(root, "text_4b.cpp", "4b1390")
    generated += "#endif\n} // namespace\n"
    (root / "fw_career_equipment_extract.h").write_text(generated, encoding="utf-8", newline="\n")
    shutil.copyfile(here / "test_career_equipment.cpp", root / "fw_career_equipment_tests.cpp")
    cmake = root / "CMakeLists.txt"
    text = cmake.read_text(encoding="utf-8")
    if "fw_career_equipment_tests" in text:
        raise RuntimeError("Career equipment tests already registered")
    cmake.write_text(text + """
# Exact armor gate and Win32 native catalog/refresh route.
add_executable(fw_career_equipment_tests fw_career_equipment_tests.cpp)
target_include_directories(fw_career_equipment_tests PRIVATE src/re/game)
target_compile_features(fw_career_equipment_tests PRIVATE cxx_std_17)
if(MSVC)
    target_compile_options(fw_career_equipment_tests PRIVATE /W4 /WX)
endif()
""", encoding="utf-8", newline="\n")
