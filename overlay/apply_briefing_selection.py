"""Build the regression for native briefing activation versus button cleanup.

The production correction lives in fw_platoon_ui.h, already copied by the
platoon UI module. Run this after all equipment/platoon patches so the test
extracts the exact callback and release route that the runtime will build.
"""
from pathlib import Path
import shutil


def apply_briefing_selection(root, change):
    root = Path(root)
    here = Path(__file__).resolve().parent
    ui = (root / "src/re/game/fw_platoon_ui.h").read_text(encoding="utf-8")
    controls = (root / "src/re/game/text_40.cpp").read_text(encoding="utf-8")
    buttons = (root / "src/re/game/text_w24_1.cpp").read_text(encoding="utf-8")

    def section(text, start, end):
        if text.count(start) != 1:
            raise RuntimeError(f"Briefing selection: ambiguous source anchor {start!r}")
        begin = text.index(start)
        finish = text.index(end, begin)
        return text[begin:finish]

    handler = section(ui, "inline bool preparation_message(", "\n} // namespace fw031::platoon_ui")
    release = section(controls, "int __cdecl message_82b_81a_dispatch_405a80(", "\nRE_HOOK(0x405a80,")
    state = section(buttons, "    L_40626b:\n", "    L_406340:\n")
    # Guard the original event semantics independently of our wrapper. The
    # native function also uses 0x821 when entering the opposite button state.
    if state.count("mov eax, 0x822") != 1 or state.count("mov eax, 0x821") != 1:
        raise RuntimeError("Briefing selection: native button notification contract changed")
    if release.count("0x823") != 2:
        raise RuntimeError("Briefing selection: native activation routes changed")
    generated = "// Generated from current production sources. Do not edit.\n"
    generated += "namespace fw031::platoon_ui {\n" + handler + "\n}\n"
    generated += "namespace {\n" + release + "\n"
    generated += """
#if defined(_MSC_VER) && defined(_M_IX86)
// Original 405c90 stack frame and its complete 0x81a branch. The base-class
// notification at the common return is an engine boundary outside this test.
__declspec(naked) int __cdecl native_button_state(void*, int, unsigned, void*, void*) {
    __asm {
        sub esp, 0x24
        push ebx
        push ebp
        push esi
        mov esi, dword ptr [esp + 0x3c]
        mov ebp, dword ptr [esp + 0x40]
        push edi
        mov edi, dword ptr [esp + 0x38]
        mov eax, dword ptr [edi + 0x2c]
        mov ebx, dword ptr [eax + 0x8]
        jmp L_40626b
""" + state + """
    L_406909:
    L_40690d:
    L_406911:
        xor eax, eax
        pop edi
        pop esi
        pop ebp
        pop ebx
        add esp, 0x24
        ret
    }
}
#endif
} // namespace
"""
    (root / "fw_briefing_selection_extract.h").write_text(generated, encoding="utf-8", newline="\n")
    shutil.copyfile(here / "test_briefing_selection.cpp", root / "fw_briefing_selection_tests.cpp")
    cmake = (root / "CMakeLists.txt").read_text(encoding="utf-8")
    if "fw_briefing_selection_tests" in cmake:
        raise RuntimeError("Briefing selection tests already installed")
    (root / "CMakeLists.txt").write_text(cmake + """
add_executable(fw_briefing_selection_tests fw_briefing_selection_tests.cpp)
target_include_directories(fw_briefing_selection_tests PRIVATE src/re/game)
""", encoding="utf-8", newline="\n")
