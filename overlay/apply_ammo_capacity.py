"""Increase native carried magazines without changing firing, reloads or saves.

Run after the equipment runtime overlay. Native armor and combat-harness mode
selection remain authoritative; one shared capacity query supplies deployment,
resupply and HUD denominators. No original data file is replaced or modified.
"""
from pathlib import Path
from typing import Callable


def _function(root: Path, file: str, address: str) -> str:
    text = (root / "src/re/game" / file).read_text(encoding="utf-8")
    marker = f"// FUNCTION: STTA 0x{address}\n"
    if text.count(marker) != 1:
        raise RuntimeError(f"Ammo capacity: ambiguous function {file}:{address}")
    begin = text.index(marker)
    end = text.index(f"RE_HOOK(0x{address},", begin)
    return text[begin:end]


def _section(text: str, start: str, end: str) -> str:
    if text.count(start) != 1:
        raise RuntimeError(f"Ammo capacity native test: ambiguous section {start!r}")
    begin = text.index(start)
    return text[begin:text.index(end, begin)]


def build_ammo_native_test(root: Path, here: Path) -> None:
    """Use production functions and exact native grant/deficit instructions."""
    functions = [
        ("text_41.cpp", "41fae0"),
        ("text_42.cpp", "42e310"),
        ("text_42.cpp", "42e3b0"),
        ("text_42.cpp", "42e010"),
        ("text_42.cpp", "423880"),
        ("text_42.cpp", "4238d0"),
        ("text_49.cpp", "49b550"),
        ("text_42.cpp", "42be30"),
        ("text_42.cpp", "42e260"),
        ("text_49.cpp", "49b590"),
        ("text_42.cpp", "42bdc0"),
        ("text_42.cpp", "42dab0"),
        ("text_42.cpp", "42e050"),
        ("text_46.cpp", "46cfd0"),
        ("text_46.cpp", "46d0d0"),
    ]
    bodies = []
    for file, address in functions:
        body = _function(root, file, address)
        # Native files declare this engine endpoint with either pointer or int
        # arguments. The test binds both ABIs to one checked message double.
        body = body.replace("input_dispatch(", "test_input_dispatch(")
        if address == "49b550":
            body = body.replace("const int r = send_122_49ab00();",
                                "const int r = pointer(send_122_49ab00());")
        bodies.append(body)

    message = _function(root, "text_42_w201.cpp", "427ad0")
    grant = _section(message, "    L_4285b1:\n", "    L_4286e1:\n")
    deficit = _section(message, "    L_4289e0:\n", "    L_428aae:\n")
    direct = ("mode_value_42e260", "entry_count_by_id_42be30", "list_find_by_id_423880",
              "list_find_first_not_in_set_4238d0", "first_of_list_i_49b550",
              "list_find_by_1c_42e010", "list_has_entries_42e310")
    # These are actual extracted functions rather than the production file's
    # re::orig function-pointer aliases. Only call binding changes, not flow.
    for name in direct:
        grant = grant.replace(f"call dword ptr [{name}]", f"call {name}")
        deficit = deficit.replace(f"call dword ptr [{name}]", f"call {name}")
    scaffold = """
// Reproduce the original 0x50-byte scratch frame and saved-register offsets.
// The engine's generic message routing is the test boundary; both native
// ammunition branches, including dual/shared-ammo handling, remain exact.
__declspec(naked) int __cdecl native_ammo_grant(void*, int, unsigned, int, int) {
    __asm {
        sub esp, 0x50
        push ebx
        push ebp
        push esi
        push edi
        mov ebp, dword ptr [esp + 0x64]
        jmp L_4285b1
""" + grant + """
    }
}
__declspec(naked) int __cdecl native_ammo_deficit(void*, int, unsigned, int, int) {
    __asm {
        sub esp, 0x50
        push ebx
        push ebp
        push esi
        push edi
        mov ebp, dword ptr [esp + 0x64]
        jmp L_4289e0
""" + deficit + """
    }
}
"""
    generated = "// Generated from the current cumulative native overlay. Do not edit.\n"
    generated += "\n".join(bodies) + scaffold
    (root / "fw_ammo_capacity_native_extract.h").write_text(generated, encoding="utf-8", newline="\n")
    (root / "fw_ammo_capacity_native_tests.cpp").write_bytes((here / "test_ammo_capacity_native.cpp").read_bytes())


def apply_ammo_capacity(root: Path, change: Callable[[str, str, str], None]) -> None:
    here = Path(__file__).resolve().parent
    (root / "src/re/game/fw_ammo_capacity.h").write_bytes((here / "fw_ammo_capacity.h").read_bytes())
    old = _function(root, "text_42.cpp", "42e260")
    if old.count("if (t > 0) return t;") != 1 or old.count("if (t > 0) v = t;") != 1:
        raise RuntimeError("Ammo capacity: native mode selector changed upstream")
    new = """// FUNCTION: STTA 0x42e260
int __cdecl mode_value_42e260(void* p, int id, int c) {
    if (!p) return 0;
    const unsigned u = static_cast<unsigned>(id_class_41fae0(c));
    int mode = (u == 0 || u > 2) ? 1 : 2;
    if (at<uint8_t>(p, 0x2c) & 8) mode = 2;
    int v = mode * 5;
    if (id == 0xc2) {
        void* n = list_find_by_id_423880(as_ptr(at<int>(p, 0)), 0xc2, 1);
        if (!n) return 0;
        id = input_dispatch(at<int>(n, 0xcc), 0x426, nullptr, nullptr);
    }
    if (!fw031::ammo_capacity::valid_type(id)) return 0;
    auto* const catalog = static_cast<uint8_t*>(as_ptr(global_5b7b3c_get()));
    if (!catalog) return v;
    void* const row = catalog + id * 0x9c;
    const int configured = at<int>(row, mode == 1 ? 0x28 : 0x2c);
    if (configured > 0) v = configured; // Preserve native 5/10 defaults.

    // ABWEICHUNG: increase only finite carried Terran weapon ammunition.
    // Keep native armor/harness selection and dual-mount sharing unchanged.
    // This query is read-only: loading a save cannot multiply current stock.
    const uint32_t flags = at<uint32_t>(row, 0x94);
    if ((flags & 0x10028u) != 0x10008u) return v;
    const int ammo_type = first_of_list_i_49b550(id);
    if (!fw031::ammo_capacity::valid_type(ammo_type)) return v;
    void* const ammo = catalog + ammo_type * 0x9c;
    return fw031::ammo_capacity::carrying_allowance(
        v, flags, at<uint32_t>(ammo, 0x94), at<float>(ammo, 0x58));
}
"""
    change("src/re/game/text_42.cpp", old, new)
    change("src/re/game/text_42.cpp", '#include "re.h"',
           '#include "re.h"\n#include "fw_ammo_capacity.h"')
    (root / "fw_ammo_capacity_tests.cpp").write_bytes((here / "test_ammo_capacity.cpp").read_bytes())
    build_ammo_native_test(root, here)
    cmake = root / "CMakeLists.txt"
    text = cmake.read_text(encoding="utf-8")
    if "fw_ammo_capacity_tests" in text:
        raise RuntimeError("Ammo capacity tests already registered")
    cmake.write_text(text + """
# Carrying allowance, native armor/harness modes, grants, reloads, HUD and supply.
add_executable(fw_ammo_capacity_tests fw_ammo_capacity_tests.cpp)
target_include_directories(fw_ammo_capacity_tests PRIVATE src/re/game)
add_executable(fw_ammo_capacity_native_tests fw_ammo_capacity_native_tests.cpp)
target_include_directories(fw_ammo_capacity_native_tests PRIVATE src/re/game)
""", encoding="utf-8", newline="\n")
