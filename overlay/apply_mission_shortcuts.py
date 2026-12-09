"""Exercise native keyboard orders against the expanded HUD state records.

Run after the platoon UI overlay. The production correction is the guarded
address relocation in apply_platoon_ui.py; this module only builds its test.
Windows x86 executes the extracted keyboard, HUD and Stop instructions.
"""
from pathlib import Path
import re
import shutil


def _section(text, start, end):
    if text.count(start) != 1:
        raise RuntimeError(f"Mission shortcuts: ambiguous source anchor {start!r}")
    begin = text.index(start)
    return text[begin:text.index(end, begin)]


def _number(text, pattern):
    values = re.findall(pattern, text)
    if len(values) != 1:
        raise RuntimeError(f"Mission shortcuts: changed native addressing {pattern!r}")
    return int(values[0], 16)


def apply_mission_shortcuts(root, change):
    root = Path(root)
    here = Path(__file__).resolve().parent
    native = root / "src/re/game"
    keyboard = (native / "text_47.cpp").read_text(encoding="utf-8")
    device = (native / "text_53.cpp").read_text(encoding="utf-8")
    hud = (native / "text_w24_7.cpp").read_text(encoding="utf-8")
    commands = (native / "text_4a_w201.cpp").read_text(encoding="utf-8")
    display = (native / "text_4a.cpp").read_text(encoding="utf-8")

    edge = _section(device, "int __cdecl table_284_not_280_5334a0(", "\nRE_HOOK(0x5334a0,")
    edge = edge.replace("table_284_not_280_5334a0(", "native_key_edge(")
    keys = _section(keyboard, "    L_47ce84:\n", "    L_47d328:\n")
    accelerator = _section(hud, "    L_4a7d30:\n", "    L_4a7f61:\n")
    queue_predicate = _section(hud, "    L_4a8651:\n", "        lea edx, dword ptr [eax + eax*4]\n")
    queue = _section(hud, "    L_4a876f:\n", "    L_4a87a4:\n")
    pending = _section(commands, "    L_4a9e5a:\n", "        cmp eax, 2\n")
    stop = _section(commands, "    L_4a9ec0:\n", "    L_4a9f08:\n")
    writer = _section(display, "    L_4ab782:\n", "        lea eax, [ebx + 0x2804]\n")
    reader_bias = _number(accelerator, r"lea edx, dword ptr \[eax \+ eax\*4 \+ (0x[0-9a-f]+)\]")
    writer_bias = _number(writer, r"add eax, (0x[0-9a-f]+)\n        lea edx, \[eax \+ eax\*4\]")
    ability_offset = _number(accelerator, r"mov ebx, dword ptr \[ebp \+ edx\*4 \+ (0x[0-9a-f]+)\]")
    if keys.count("push 0x727") != 28 or stop.count("call dword ptr [send_125_49ab80]") != 2:
        raise RuntimeError("Mission shortcuts: native key/Stop command contract changed")
    if "push 0x27b" not in stop or "push 0x26b" not in stop:
        raise RuntimeError("Mission shortcuts: native Stop messages changed")

    # Keep the real HUD callback frame: incoming arguments and [esp+0x19c]
    # references in the extracted code retain their native x86 addresses.
    hud_frame = """
        mov ecx, dword ptr [esp + 0x4]
        sub esp, 0x188
        mov eax, dword ptr [ecx + 0x2c]
        push ebx
        mov ebx, dword ptr [esp + 0x1a0]
        push ebp
        mov ebp, dword ptr [eax + 0x8]
        push esi
        mov esi, dword ptr [esp + 0x1a0]
        push edi
        mov edi, dword ptr [esp + 0x1a8]
"""
    hud_return = """
    L_4a8f63:
        xor eax, eax
        pop edi
        pop esi
        pop ebp
        pop ebx
        add esp, 0x188
        ret
"""
    generated = "// Generated from current production sources. Do not edit.\nnamespace {\n"
    generated += f"constexpr int native_order_reader_bias=0x{reader_bias:x};\n"
    generated += f"constexpr int native_order_writer_bias=0x{writer_bias:x};\n"
    generated += f"constexpr int native_ability_offset=0x{ability_offset:x};\n"
    generated += edge + "\nauto* const table_284_not_280_5334a0=&native_key_edge;\n"
    generated += """
#if defined(_MSC_VER) && defined(_M_IX86)
// Device acquisition/modifier polling are fixture boundaries. All command-key
// branches, their actual edge predicate and dispatch operands are unchanged.
__declspec(naked) int __cdecl native_keyboard_commands(void*, int, int) {
    __asm {
        sub esp, 0x8
        push ebx
        push ebp
        push esi
        push edi
        mov esi, dword ptr [esp + 0x1c]
        mov ebp, dword ptr [esp + 0x20]
        mov ebx, dword ptr [esp + 0x24]
        jmp L_47ce84
""" + keys + """
    L_47d328:
        xor eax, eax
        pop edi
        pop esi
        pop ebp
        pop ebx
        add esp, 0x8
        ret
    }
}
// Event routing enters the actual 0x727 branch. Generic callback teardown at
// its common return belongs to the engine and is outside this focused test.
__declspec(naked) int __cdecl native_hud_accelerator(void*, int, unsigned, int, int) {
    __asm {
""" + hud_frame + "        jmp L_4a7d30\n" + accelerator + hud_return + """
    }
}
// The same native command predicate/queue is reached by the accelerator's
// synthesized 0x81f and by a direct HUD-button event. Portrait selection and
// unrelated command groups leave this test at the indicated branch boundary.
__declspec(naked) int __cdecl native_hud_queue(void*, int, unsigned, int, int) {
    __asm {
""" + hud_frame + "        jmp L_4a8651\n" + queue_predicate + "        jmp L_4a8f63\n" + queue + "    L_4a87a4:\n" + hud_return + """
    }
}
// Actual pending-command selection and Stop side effects from 4a98f0. Other
// orders, simulation recipients and later per-frame UI work are boundaries.
__declspec(naked) void __cdecl native_pending_stop(void*, void*) {
    __asm {
        sub esp, 0xa8
        push ebx
        push ebp
        push esi
        push edi
        mov ebp, dword ptr [esp + 0xbc]
        mov esi, dword ptr [esp + 0xc0]
        jmp L_4a9e5a
""" + pending + "        jmp L_4aa01c\n" + stop + """
    L_4a9ea0:
    L_4aa01c:
        mov dword ptr [ebp + 0x2e3c], 0xffffffff
        pop edi
        pop esi
        pop ebp
        pop ebx
        add esp, 0xa8
        ret
    }
}
#endif
} // namespace
"""
    (root / "fw_mission_shortcuts_extract.h").write_text(generated, encoding="utf-8", newline="\n")
    shutil.copyfile(here / "test_mission_shortcuts.cpp", root / "fw_mission_shortcuts_tests.cpp")
    cmake = (root / "CMakeLists.txt").read_text(encoding="utf-8")
    if "fw_mission_shortcuts_tests" in cmake:
        raise RuntimeError("Mission shortcut tests already installed")
    (root / "CMakeLists.txt").write_text(cmake + """
add_executable(fw_mission_shortcuts_tests fw_mission_shortcuts_tests.cpp)
target_include_directories(fw_mission_shortcuts_tests PRIVATE src/re/game)
""", encoding="utf-8", newline="\n")
