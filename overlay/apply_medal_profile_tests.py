"""Exercise the actual dossier list, drawing and medal save adapters.

No renderer or save logic is reimplemented in the fixture. The exact patched
production bodies are inserted; only external engine/Win32 services are mocked.
"""
from pathlib import Path
import re


def _function(root: Path, source: str, address: str) -> str:
    text = (root / "src/re/game" / source).read_text(encoding="utf-8")
    marker = f"// FUNCTION: STTA 0x{address}\n"
    if text.count(marker) != 1:
        raise RuntimeError(f"Medal profile fixture: missing function {address}")
    body = text[text.index(marker) + len(marker):]
    hook = re.search(rf'RE_HOOK\(0x{address},[^\n]+\);', body)
    if not hook:
        raise RuntimeError(f"Medal profile fixture: missing hook {address}")
    return body[:hook.start()].rstrip()


def _inline(text: str, name: str) -> str:
    begin = text.index(name)
    opening = text.index("{", begin)
    depth = 1
    end = opening + 1
    while depth and end < len(text):
        depth += (text[end] == "{") - (text[end] == "}")
        end += 1
    if depth:
        raise RuntimeError(f"Medal fixture: unmatched body {name}")
    return text[begin:end]


def apply_medal_profile_tests(root: Path) -> None:
    here = Path(__file__).resolve().parent
    fixture = (here / "test_medal_profile.in.cpp").read_text(encoding="utf-8")
    runtime = (root / "src/re/game/fw_career_runtime.h").read_text(encoding="utf-8")
    render = (root / "src/re/game/fw_medal_render.h").read_text(encoding="utf-8")
    # Keep every production renderer statement and declaration; the fixture
    # supplies the platform services normally provided by the runtime header.
    render = render.replace("#pragma once\n", "", 1).replace('#include "fw_career_runtime.h"\n', "", 1)
    draw = _function(root, "text_52.cpp", "524e90")
    start = draw.index("    for (int i = 0; i < 3; ++i) {")
    finish = draw.index("    // Kopfzeilen", start)
    writer = _function(root, "text_4a.cpp", "4afa00")
    write_start = writer.index("    bool fw_section=false;")
    write_end = writer.index('    crt_fprintf(f, "\\n[FWPlatoonV1]', write_start)
    values = {
        "LIST": _function(root, "text_52.cpp", "525a40"),
        "DRAW": draw[start:finish],
        "RENDER": render,
        "AWARD_AT": _inline(runtime, "inline bool award_at("),
        "READER": _inline(runtime, "inline void read_metadata("),
        "WRITER": writer[write_start:write_end],
    }
    for token, body in values.items():
        placeholder = f"/* FW_NATIVE_MEDAL_{token} */"
        if fixture.count(placeholder) != 1:
            raise RuntimeError(f"Medal profile fixture: ambiguous token {token}")
        fixture = fixture.replace(placeholder, body)
    target = "fw_medal_profile_tests"
    (root / (target + ".cpp")).write_text(fixture, encoding="utf-8", newline="\n")
    with (root / "CMakeLists.txt").open("a", encoding="utf-8") as out:
        out.write(f"\nadd_executable({target} {target}.cpp)\n"
                  f"target_include_directories({target} PRIVATE src/re/game)\n")
