"""Extend result settlement and the native debrief screen to all 28 participants.

Apply after the established career overlay. The animation/control state retains
its original offsets; only result storage is moved to a separately sized tail.
"""
from pathlib import Path
from typing import Callable
import re
from apply_hud_scale import _function


def _replace(code: str, old: str, new: str, count: int = 1) -> str:
    actual = code.count(old)
    if actual != count:
        raise RuntimeError(f"Platoon debrief anchor {old!r}: {actual}, expected {count}")
    return code.replace(old, new)


def apply_platoon_debrief(root: Path, change: Callable[[str, str, str], None]) -> None:
    here = Path(__file__).resolve().parent
    name = "fw_platoon_debrief.h"
    (root / "src/re/game" / name).write_text((here / name).read_text(encoding="utf-8"),
                                             encoding="utf-8", newline="\n")
    for path in ("src/re/game/text_51.cpp", "src/re/game/text_4b.cpp", "src/re/game/text_w24_11.cpp"):
        change(path, '#include "re.h"', '#include "re.h"\n#include "fw_platoon_debrief.h"')

    path = "src/re/game/text_51.cpp"
    _function(root, path, "51e4f0", lambda c: _replace(c, "8, 0x310, nullptr, 0",
              "8, fw031::platoon::debrief_allocation_size, nullptr, 0"), change)
    _function(root, path, "521ab0", lambda c: _replace(c, "i < 0x39", "i < fw031::platoon::total_count"), change)
    _function(root, path, "51f8c0", lambda c: _replace(c, "i < 0x15", "i < fw031::platoon::deployed_count"), change)
    _function(root, path, "51f9b0", lambda c: _replace(c, "static_cast<uint8_t*>(p) + 0x30",
              "fw031::platoon::debrief_results(p)"), change)

    def settle(code: str) -> str:
        code = _replace(code, "reinterpret_cast<int*>(p + 0x48)",
                        "reinterpret_cast<int*>(fw031::platoon::debrief_results(p) + 0x14)")
        code = _replace(code, "int n = 0x15", "int n = fw031::platoon::deployed_count")
        code = _replace(code, "const int i=0x15-n;", "const int i=fw031::platoon::deployed_count-n;")
        return _replace(code, "bool section=i<18 && i%6==0;",
                        "bool section=fw031::platoon::ordinary_squad_leader(i);")
    _function(root, path, "51fad0", settle, change)
    _function(root, path, "51f080", lambda c: _replace(c, "p + idx * 32 + 0x34",
              "fw031::platoon::debrief_result(p,idx)"), change)

    def score(code: str) -> str:
        code = _replace(code, "static_cast<uint8_t*>(c) + 0xc", "static_cast<uint8_t*>(c) + 0x8")
        return _replace(code, "i < 0x15", "i < fw031::platoon::deployed_count")
    _function(root, "src/re/game/text_4b.cpp", "4b18f0", score, change)

    path = "src/re/game/text_w24_11.cpp"
    change(path, '#include "fw_platoon_debrief.h"', '#include "fw_platoon_debrief.h"\n'
           'namespace {\n'
           'void __cdecl fw_platoon_debrief_init(void* state,const void* outcome) {\n'
           '    fw031::platoon::initialize_debrief_results(state,outcome);\n'
           '}\n}\n')
    def message(code: str) -> str:
        code = _replace(code, """        lea edi, dword ptr [ebx + 0x30]
        mov ecx, 0xa9
        mov dword ptr [ebx], ebp
        mov dword ptr [ebx + 0x4], edx
        rep movsd""", """        mov dword ptr [ebx], ebp
        mov dword ptr [ebx + 0x4], edx
        push esi
        push ebx
        call fw_platoon_debrief_init
        add esp, 0x8""")
        return _replace(code, "[ebx + edx*4 + 0x248]", "[ebx + edx*4 + 0x264]")
    _function(root, path, "51e550", message, change)

    test = "fw_platoon_debrief_tests"
    (root / (test + ".cpp")).write_text((here / "test_platoon_debrief.cpp").read_text(encoding="utf-8"),
                                        encoding="utf-8", newline="\n")
    with (root / "CMakeLists.txt").open("a", encoding="utf-8") as out:
        out.write(f"\nadd_executable({test} {test}.cpp)\n"
                  f"target_include_directories({test} PRIVATE src/re/game)\n")

    # Compile and execute the production C++ bodies with test doubles for
    # external engine calls. This catches an incorrect counter/result offset
    # in the actual adapters, independently of the portable rule tests.
    fixture = (here / "test_platoon_native_debrief.in.cpp").read_text(encoding="utf-8")
    # Use the actual production career adapter too; a mock that only called
    # the old medal settlement could not catch the portrait/type regression.
    career = (root / "src/re/game/fw_career_runtime.h").read_text(encoding="utf-8")
    begin = career.index("inline void settle_soldier(")
    end = career.index("inline void effective(",begin)
    placeholder = "/* FW_NATIVE_CAREER_SETTLE */"
    if fixture.count(placeholder) != 1:
        raise RuntimeError("Native career settlement fixture missing")
    fixture = fixture.replace(placeholder,career[begin:end])
    for token, source, address in (
            ("SETTLE", "text_51.cpp", "51fad0"),
            ("ADVANCE", "text_51.cpp", "51f8c0"),
            ("SCORE", "text_4b.cpp", "4b18f0")):
        code = (root / "src/re/game" / source).read_text(encoding="utf-8")
        marker = f"// FUNCTION: STTA 0x{address}\n"
        if code.count(marker) != 1:
            raise RuntimeError(f"Native debrief fixture: missing function {address}")
        body = code[code.index(marker) + len(marker):]
        hook = re.search(rf'RE_HOOK\(0x{address},[^\n]+\);', body)
        if not hook:
            raise RuntimeError(f"Native debrief fixture: missing hook {address}")
        body = body[:hook.start()].rstrip()
        placeholder = f"/* FW_NATIVE_{token} */"
        if fixture.count(placeholder) != 1:
            raise RuntimeError(f"Native debrief fixture: ambiguous token {token}")
        fixture = fixture.replace(placeholder, body)
    test = "fw_platoon_native_debrief_tests"
    (root / (test + ".cpp")).write_text(fixture, encoding="utf-8", newline="\n")
    with (root / "CMakeLists.txt").open("a", encoding="utf-8") as out:
        out.write(f"\nadd_executable({test} {test}.cpp)\n"
                  f"target_include_directories({test} PRIVATE src/re/game)\n")
