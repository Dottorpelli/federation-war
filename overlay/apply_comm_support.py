"""Extend the existing fleet allowances for one qualified COMM commander.

Run after equipment_extensions is installed. No mission definition, native
support action, script unlock, or save serializer is replaced. Airstrike keeps
its monotonically increasing native use count; Medevac spends its native signed
balance and derives the temporary +2 allowance at every query/consumption.

Persistence audit for the pinned engine: 4afa00/4af440 serialize campaign PLT
rosters, upgrades and extension metadata, not a running mission snapshot.
4edb41 resets the Airstrike counter and copies a fresh mission configuration;
493700 message 1 initializes a new Medevac manager, destroyed before debrief
writes the PLT. Consequently this module adds no serialized state or reload
grant. Item identity/save validation belongs to equipment_extensions.
"""

from pathlib import Path
from typing import Callable


MEDEVAC_WRAPPERS = """// FW COMM: read-only allowance; spending changes only the native signed balance.
static int __cdecl fw_comm_medevac_remaining(int native_balance) {
    return fw031::comm_support::native_medevac_remaining(
        &re::global<std::uint8_t>(0x596478), global_5b7f28_addr(), native_balance,
        fw031::equipment_extensions::commander_comm_level());
}
static int __cdecl fw_comm_medevac_try_consume(void* manager_data) {
    return fw031::comm_support::native_try_consume_medevac(
        &re::global<std::uint8_t>(0x596478), global_5b7f28_addr(), manager_data,
        fw031::equipment_extensions::commander_comm_level()) ? 1 : 0;
}

"""

AIRSTRIKE_AVAILABLE = """// FUNCTION: STTA 0x4f22a0
int __cdecl counter_below_field_9c_4f22a0() {
    return fw031::comm_support::native_airstrike_remaining(
        global_5b7f28_addr(), g_counter_5b8370,
        fw031::equipment_extensions::commander_comm_level()) > 0 ? 1 : 0;
}
"""

AIRSTRIKE_REMAINING = """// FUNCTION: STTA 0x4f22c0
int __cdecl field_9c_minus_counter_clamped_4f22c0() {
    return fw031::comm_support::native_airstrike_remaining(
        global_5b7f28_addr(), g_counter_5b8370,
        fw031::equipment_extensions::commander_comm_level());
}
"""

MEDEVAC_CONSUME_OLD = """    L_4938aa:
        mov eax, dword ptr [edi + 0x8]
        test eax, eax
        jle L_4938dd
        mov ebp, dword ptr [esp + 0x20]
        dec eax
        mov dword ptr [edi + 0x8], eax
"""

MEDEVAC_CONSUME_NEW = """    L_4938aa:
        // ABWEICHUNG: spend native balance, never write back a bonus-adjusted query.
        push edi
        call fw_comm_medevac_try_consume
        add esp, 0x4
        test eax, eax
        jz L_4938dd
        mov ebp, dword ptr [esp + 0x20]
"""

MEDEVAC_QUERY_OLD = """        dec eax
        jnz L_4939f7
        mov eax, dword ptr [edi + 0x8]
        pop edi
"""

MEDEVAC_QUERY_NEW = """        dec eax
        jnz L_4939f7
        push dword ptr [edi + 0x8]
        call fw_comm_medevac_remaining
        add esp, 0x4
        pop edi
"""

AIRSTRIKE_CONFIRM_OLD = """        mov dword ptr [esp + 0x48], edx
        call dword ptr [counter_below_field_9c_4f22a0]
        test eax, eax
        jz L_4aaeaf
        test edi, edi
        jz L_4aaeaf
"""

AIRSTRIKE_CONFIRM_NEW = """        mov dword ptr [esp + 0x48], edx
        // ABWEICHUNG: recheck the native mission lock and commander at confirmation.
        // A selection change after targeting must not transfer this command.
        test dword ptr [ebp + 0x28], 0x800
        jnz L_4aaeaf
        test edi, edi
        jz L_4aaeaf
        call dword ptr [global_5b7e90_field_94_4f0290]
        test eax, eax
        jz L_4aaeaf
        mov eax, dword ptr [eax + 0x1f4]
        test eax, eax
        jz L_4aaeaf
        mov eax, dword ptr [eax + 0x40]
        cmp eax, dword ptr [edi + 0x10]
        jnz L_4aaeaf
        call dword ptr [counter_below_field_9c_4f22a0]
        test eax, eax
        jz L_4aaeaf
"""


def _function(root: Path, file: str, address: str) -> str:
    text = (root / "src/re/game" / file).read_text(encoding="utf-8")
    marker = f"// FUNCTION: STTA 0x{address}\n"
    if text.count(marker) != 1:
        raise RuntimeError(f"COMM support: ambiguous function {file}:{address}")
    begin = text.index(marker)
    end = text.index(f"RE_HOOK(0x{address},", begin)
    return text[begin:end]


def _replace_once(text: str, old: str, new: str) -> str:
    if text.count(old) != 1:
        raise RuntimeError(f"COMM support: native anchor changed: {old[:90]!r}")
    return text.replace(old, new, 1)


def build_comm_native_test(root: Path) -> None:
    """Execute real query bodies, Medevac handler and Airstrike confirmation.

    Import calls are bound to checked test doubles. The sole absolute heap read
    is redirected to a test-owned word; all branches, offsets, stack operations,
    consumption order, bug-recovery behavior and the native +3 event are retained.
    """
    queries = _function(root, "text_4f.cpp", "4f22a0")
    queries += _function(root, "text_4f.cpp", "4f22c0")
    medevac = _function(root, "text_w24_6.cpp", "493700")
    medevac = _replace_once(medevac, "dword ptr ds:[0x869d3c]",
                           "dword ptr [native_test_heap]")
    medevac = _replace_once(medevac, "dword ptr [__ftol]",
                           "dword ptr [comm_test_ftol_ptr]")
    command = _function(root, "text_4a_w201.cpp", "4a98f0")
    first, last = "    L_4aae44:\n", "    L_4aaeaf:\n"
    if command.count(first) != 1 or command.count(last) != 1:
        raise RuntimeError("COMM support: native Airstrike confirmation moved")
    begin = command.index(first)
    confirm = command[begin:command.index(last, begin)]
    confirm = confirm.replace("call dword ptr [counter_below_field_9c_4f22a0]",
                              "call counter_below_field_9c_4f22a0")
    scaffold = """
// Stack-local offsets match 4a98f0 after its 0xa8 frame and four saved registers.
__declspec(naked) void __cdecl native_comm_confirm_airstrike(void*, void*, void*) {
    __asm {
        push ebx
        push ebp
        push esi
        push edi
        sub esp, 0xa8
        mov eax, dword ptr [esp + 0xbc]
        mov dword ptr [esp + 0x14], eax
        mov ebp, dword ptr [esp + 0xc0]
        mov esi, dword ptr [esp + 0xc4]
        mov eax, 0xb
        jmp L_4aae44
""" + confirm + """
    L_4aaeaf:
    L_4aaebd:
        add esp, 0xa8
        pop edi
        pop esi
        pop ebp
        pop ebx
        ret
    }
}
"""
    generated = "// Generated from the current native COMM overlay. Do not edit.\n"
    generated += MEDEVAC_WRAPPERS + queries + medevac + scaffold
    (root / "fw_comm_support_native_extract.h").write_text(generated, encoding="utf-8", newline="\n")


def apply_comm_support(root: Path, change: Callable[[str, str, str], None]) -> None:
    here = Path(__file__).resolve().parent
    for name in ("fw_comm_support_rules.h", "fw_comm_support.h"):
        (root / "src/re/game" / name).write_bytes((here / name).read_bytes())

    available = _function(root, "text_4f.cpp", "4f22a0")
    if "return g_counter_5b8370 < at(global_5b7f28_addr(), 0x9c) ? 1 : 0;" not in available:
        raise RuntimeError("COMM support: native Airstrike availability changed")
    remaining = _function(root, "text_4f.cpp", "4f22c0")
    if "const int d = at(global_5b7f28_addr(), 0x9c) - g_counter_5b8370;" not in remaining:
        raise RuntimeError("COMM support: native Airstrike count changed")
    change("src/re/game/text_4f.cpp", available, AIRSTRIKE_AVAILABLE)
    change("src/re/game/text_4f.cpp", remaining, AIRSTRIKE_REMAINING)

    original = _function(root, "text_w24_6.cpp", "493700")
    updated = _replace_once(original, MEDEVAC_CONSUME_OLD, MEDEVAC_CONSUME_NEW)
    updated = _replace_once(updated, MEDEVAC_QUERY_OLD, MEDEVAC_QUERY_NEW)
    # Keep authored/medal initialization, the +3 event and bug branch byte-for-byte.
    for anchor in ("mov ecx, dword ptr [esi + 0x98]",
                   "add dword ptr [edi + 0x8], 0x3",
                   "test dword ptr [ebx + 0x18], 0x20000\n        jz L_4938aa"):
        if original.count(anchor) != 1 or updated.count(anchor) != 1:
            raise RuntimeError(f"COMM support: protected native Medevac path changed: {anchor}")
    change("src/re/game/text_w24_6.cpp", original, MEDEVAC_WRAPPERS + updated)

    original = _function(root, "text_4a_w201.cpp", "4a98f0")
    updated = _replace_once(original, AIRSTRIKE_CONFIRM_OLD, AIRSTRIKE_CONFIRM_NEW)
    change("src/re/game/text_4a_w201.cpp", original, updated)

    for file in ("text_4f.cpp", "text_w24_6.cpp"):
        change("src/re/game/" + file, '#include "re.h"',
               '#include "re.h"\n#include "fw_comm_support.h"\n#include "fw_equipment_extensions.h"')

    (root / "fw_comm_support_tests.cpp").write_bytes((here / "test_comm_support.cpp").read_bytes())
    build_comm_native_test(root)
    cmake = root / "CMakeLists.txt"
    text = cmake.read_text(encoding="utf-8")
    if "fw_comm_support_tests" in text:
        raise RuntimeError("COMM support tests already registered")
    cmake.write_text(text + """
# Fleet COMM accounting, authored mission gates and exact native support branches.
add_executable(fw_comm_support_tests fw_comm_support_tests.cpp)
target_include_directories(fw_comm_support_tests PRIVATE src/re/game)
add_executable(fw_comm_support_native_tests fw_comm_support_tests.cpp)
target_compile_definitions(fw_comm_support_native_tests PRIVATE FW_COMM_SUPPORT_NATIVE_TEST=1)
target_include_directories(fw_comm_support_native_tests PRIVATE src/re/game)
""", encoding="utf-8", newline="\n")
