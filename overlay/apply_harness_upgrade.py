"""Add the 70-UP Harness Mk II through the native type-203 upgrade flag.

Run after platoon/equipment/career/ammunition overlays. The upgrade-dialog row
and icon substitution are deliberately separate. No catalog IDs, source data,
native simulation formulae, current ammunition, or save formats are changed.
"""

from pathlib import Path
from typing import Callable


def _function(root: Path, file: str, address: str) -> str:
    text = (root / "src/re/game" / file).read_text(encoding="utf-8")
    marker = f"// FUNCTION: STTA 0x{address}\n"
    if text.count(marker) != 1:
        raise RuntimeError(f"Harness upgrade: ambiguous function {file}:{address}")
    begin = text.index(marker)
    return text[begin:text.index(f"RE_HOOK(0x{address},", begin)]


def _replace(text: str, old: str, new: str, count: int = 1) -> str:
    if text.count(old) != count:
        raise RuntimeError(f"Harness upgrade: expected {count} instances of {old!r}, found {text.count(old)}")
    return text.replace(old, new)


_ACTIVE_PLATOON = """[]() -> const void* {
            const void* controller = re::orig<void* __cdecl()>(0x4efff0)();
            return controller ? fw031::harness_upgrade::native_pointer(controller, 0x94) : nullptr;
        }"""


def build_harness_upgrade_native_test(root: Path, here: Path) -> None:
    """Reuse actual grant/refill/reload/HUD functions with the new capacity query.

    The fixture binds engine allocation, lists and message dispatch, exactly as
    the existing ammunition integration test does. Stat copying and armour
    damage are extracted from production source, not a second implementation.
    """
    generated = (root / "fw_ammo_capacity_native_extract.h").read_text(encoding="utf-8")
    begin = generated.index("// FUNCTION: STTA 0x42e260\n")
    end = generated.index("// FUNCTION: STTA 0x49b590\n", begin)
    generated = generated[:begin] + _function(root, "text_42.cpp", "42e260") + "\n" + generated[end:]
    # Keep the existing test's overloaded dispatch boundary for the dual mount.
    mode_begin = generated.index("// FUNCTION: STTA 0x42e260\n")
    mode_end = generated.index("// FUNCTION: STTA 0x49b590\n", mode_begin)
    mode = generated[mode_begin:mode_end].replace("input_dispatch(", "test_input_dispatch(")
    generated = generated[:mode_begin] + mode + generated[mode_end:]
    generated = generated.replace("re::orig<void* __cdecl()>(0x4efff0)()", "test_harness_mission_controller()")
    generated = generated.replace("re::orig<void* __cdecl(int)>(0x49ad60)(actor_id)", "test_harness_lookup_actor(actor_id)")
    (root / "fw_harness_upgrade_native_extract.h").write_text(generated, encoding="utf-8", newline="\n")

    fixture = (here / "test_ammo_capacity_native.cpp").read_text(encoding="utf-8")
    fixture = _replace(fixture, '#include "fw_ammo_capacity_native_extract.h"',
                       '#include "fw_harness_upgrade_native_extract.h"')
    fixture = _replace(fixture, "int main() {", "int native_ammo_regression_checks() {")
    (root / "fw_harness_upgrade_ammo_fixture.h").write_text(fixture, encoding="utf-8", newline="\n")

    bodies = []
    for file, address in (
        ("text_4b.cpp", "4b17a0"), ("text_4b.cpp", "4b1750"),
        ("text_4b.cpp", "4b1830"), ("text_4b.cpp", "4b17e0"),
        ("text_4b.cpp", "4b1880"), ("text_4b.cpp", "4b1430"),
        ("text_4b.cpp", "4b13e0"), ("text_4b.cpp", "4b1470"),
        ("text_4a.cpp", "4a5660"),
        ("text_4a.cpp", "4aea70"), ("text_4a.cpp", "4aea90"),
    ):
        body = _function(root, file, address)
        body = body.replace("reinterpret_cast<uint8_t*>(0x56d318)",
                            "reinterpret_cast<uint8_t*>(harness_native_upgrades.data())")
        body = body.replace("&re::global<uint8_t>(0x56d318)",
                            "reinterpret_cast<uint8_t*>(harness_native_upgrades.data())")
        body = body.replace("re::orig<void* __cdecl()>(0x4efff0)()", "test_harness_mission_controller()")
        # The reused ammunition fixture declares this engine getter as an int
        # address; the stat file's native declaration returns uint8_t* instead.
        body = body.replace("global_5b7b3c_get()", "ammo_catalog.data()")
        bodies.append(body)

    # Execute the unchanged first portion of native message 0x233: seven max
    # stats to the controller, HP and ARM to the live actor. The rest of the
    # handler updates other stats and rendering and is outside this boundary.
    message = _function(root, "text_42_w201.cpp", "427ad0")
    start = message.index("    L_4283d0:\n") + len("    L_4283d0:\n")
    end = message.index("        mov edx, dword ptr [ebp]\n        mov eax, dword ptr [ebx + 0x4]", start)
    stats_message = """
__declspec(naked) void __cdecl harness_native_stats_message(void*, const float*) {
    __asm {
        push ebp
        push ebx
        push esi
        push edi
        mov ebp, dword ptr [esp + 0x14]
        mov ebx, dword ptr [esp + 0x18]
""" + message[start:end] + """
        pop edi
        pop esi
        pop ebx
        pop ebp
        ret
    }
}
"""
    enable_start = message.index("    L_428249:\n") + len("    L_428249:\n")
    enable_end = message.index("        jmp L_4295a7", enable_start)
    enable_message = """
__declspec(naked) void __cdecl harness_native_enable_message(void*) {
    __asm {
        push ebp
        mov ebp, dword ptr [esp + 0x8]
""" + message[enable_start:enable_end] + """
        pop ebp
        ret
    }
}
"""
    deployment = _function(root, "text_4f.cpp", "4f00e0")
    deployment = deployment.replace("input_dispatch(", "harness_deployment_dispatch(")
    runtime = (root / "src/re/game/fw_career_runtime.h").read_text(encoding="utf-8")
    start = runtime.index("inline void effective(void* u,float* out) {")
    end = runtime.index("inline void read_metadata(", start)
    effective = "namespace fw031 {\n" + runtime[start:end] + "}\n"
    (root / "fw_harness_upgrade_stats_extract.h").write_text(
        "// Generated from current production source. Only engine bindings change.\n" +
        effective + "\n".join(bodies) + stats_message + enable_message + deployment,
        encoding="utf-8", newline="\n")
    (root / "fw_harness_upgrade_native_tests.cpp").write_bytes((here / "test_harness_upgrade_native.cpp").read_bytes())


def apply_harness_upgrade(root: Path, change: Callable[[str, str, str], None]) -> None:
    here = Path(__file__).resolve().parent
    for name in ("fw_harness_upgrade.h", "fw_harness_upgrade_runtime.h"):
        (root / "src/re/game" / name).write_bytes((here / name).read_bytes())

    def function(file: str, address: str, replacements) -> None:
        before = _function(root, file, address)
        after = before
        for item in replacements:
            old, new, *expected = item
            after = _replace(after, old, new, expected[0] if expected else 1)
        change("src/re/game/" + file, before, after)

    for file in ("text_4b.cpp", "text_42.cpp", "text_4f.cpp", "text_52.cpp"):
        change("src/re/game/" + file, '#include "re.h"',
               '#include "re.h"\n#include "fw_harness_upgrade_runtime.h"')

    function("text_4b.cpp", "4b17a0", [
        ("    uint8_t* const base = reinterpret_cast<uint8_t*>(0x56d318);",
         "    if (value == fw031::harness_upgrade::type_id)\n"
         "        return reinterpret_cast<uint8_t*>(fw031::harness_upgrade::upgrade_entry());\n"
         "    uint8_t* const base = reinterpret_cast<uint8_t*>(0x56d318);"),
    ])
    function("text_4b.cpp", "4b1830", [
        ("    if (table_58cd38_get4(3) == 1) return 1;",
         "    if (table_58cd38_get4(3) == 1) return 1;\n"
         "    if (key == fw031::harness_upgrade::type_id)\n"
         "        return fw031::harness_upgrade::affordable(obj) ? 1 : 0;"),
    ])

    armour_call = ("fw031::harness_upgrade::runtime_armour(a, out, global_5b7b3c_get(),\n"
                   "        " + _ACTIVE_PLATOON + ");\n        fw031::effective(a,out);")
    function("text_4b.cpp", "4b1470", [
        ("fw031::effective(a,out);", armour_call, 2),
    ])

    old_return = """    return fw031::ammo_capacity::carrying_allowance(
        v, flags, at<uint32_t>(ammo, 0x94), at<float>(ammo, 0x58));"""
    new_return = """    const uint32_t ammo_flags = at<uint32_t>(ammo, 0x94);
    const float rounds = at<float>(ammo, 0x58);
    const int harness_i = fw031::ammo_capacity::carrying_allowance(v, flags, ammo_flags, rounds);
    if (!fw031::ammo_capacity::finite_carried_ammo(flags, ammo_flags, rounds)) return harness_i;
    const int ordinary = at<int>(row, 0x28) > 0 ? at<int>(row, 0x28) : 5;
    const int enhanced = at<int>(row, 0x2c) > 0 ? at<int>(row, 0x2c) : 10;
    return fw031::harness_upgrade::runtime_capacity(p, harness_i, ordinary, enhanced,
        """ + _ACTIVE_PLATOON + """,
        [](int actor_id) -> const void* { return re::orig<void* __cdecl(int)>(0x49ad60)(actor_id); }, id, fw031::enabled());"""
    function("text_42.cpp", "42e260", [(old_return, new_return)])

    # Bind the freshly created actor before Soldier+0x40 is published. This
    # handles initial grant queries as well as future native setup ordering.
    function("text_4f.cpp", "4f00e0", [
        ("        uint8_t* o = dispatch_113_49ade0(s, 0);\n        float buf[7];",
         "        uint8_t* o = dispatch_113_49ade0(s, 0);\n"
         "        fw031::equipment::reset_trauma(u);\n"
         "        const fw031::harness_upgrade::Scope harness_scope(\n"
         "            reinterpret_cast<void*>(static_cast<uintptr_t>(mc)), u, o);\n"
         "        float buf[7];"),
        ("        input_dispatch(at(o, 0xcc), 0x233, reinterpret_cast<int>(buf), 0);",
         "        input_dispatch(at(o, 0xcc), 0x233, reinterpret_cast<int>(buf), 0);\n"
         "        // ABWEICHUNG: the native Harness child does not activate mode2.\n"
         "        // Enable the new Mk II via the existing flag-only message BEFORE weapon grants.\n"
         "        if (fw031::harness_upgrade::eligible(\n"
         "                reinterpret_cast<void*>(static_cast<uintptr_t>(mc)), u))\n"
         "            input_dispatch(at(o, 0xcc), 0x23f, 0, 0);"),
    ])
    function("text_4f.cpp", "4f2740", [
        ("        at(u, 0x40) = at(body_obj, 0x10);\n        float block[7];",
         "        at(u, 0x40) = at(body_obj, 0x10);\n"
         "        const fw031::harness_upgrade::Scope harness_scope(create == 1 ? slots : nullptr, u, body_obj);\n"
         "        float block[7];"),
        ("        input_dispatch(at(body_obj, 0xcc), 0x233, w157_i32(block), 0);",
         "        input_dispatch(at(body_obj, 0xcc), 0x233, w157_i32(block), 0);\n"
         "        if (create == 1 && fw031::harness_upgrade::eligible(slots, u))\n"
         "            input_dispatch(at(body_obj, 0xcc), 0x23f, 0, 0);"),
    ])
    function("text_52.cpp", "524e90", [
        ("    float sum[7];\n    add_slot_block_4b1470(u, sum);",
         "    const fw031::harness_upgrade::Scope harness_scope(\n"
         "        at<void*>(at<uint8_t*>(p, 4), 0x18), u);\n"
         "    float sum[7];\n    add_slot_block_4b1470(u, sum);"),
    ])

    (root / "fw_harness_upgrade_tests.cpp").write_bytes((here / "test_harness_upgrade.cpp").read_bytes())
    build_harness_upgrade_native_test(root, here)
    cmake = root / "CMakeLists.txt"
    text = cmake.read_text(encoding="utf-8")
    if "fw_harness_upgrade_tests" in text:
        raise RuntimeError("Harness upgrade: tests already registered")
    cmake.write_text(text + """
# Mk II flag/cost, unchanged native ammo grants and native armour damage path.
add_executable(fw_harness_upgrade_tests fw_harness_upgrade_tests.cpp)
target_include_directories(fw_harness_upgrade_tests PRIVATE src/re/game)
add_executable(fw_harness_upgrade_native_tests fw_harness_upgrade_native_tests.cpp)
target_include_directories(fw_harness_upgrade_native_tests PRIVATE src/re/game)
""", encoding="utf-8", newline="\n")
