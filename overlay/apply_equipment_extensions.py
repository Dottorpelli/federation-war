"""Persist a virtual COMM in a real device position, without a native type ID.

Run after apply_equipment_core and apply_equipment_ui. UI and fleet-support
patches are separate consumers of the exported equipment_extensions API.
"""
from pathlib import Path
from typing import Callable

from apply_hud_scale import _function


def _replace(code: str, old: str, new: str) -> str:
    if code.count(old) != 1:
        raise RuntimeError(f"COMM equipment: expected one source anchor: {old!r}")
    return code.replace(old, new)


def apply_equipment_extensions(root: Path, change: Callable[[str, str, str], None]) -> None:
    root = Path(root)
    here = Path(__file__).resolve().parent
    native = root / "src/re/game"
    for file, address in (("text_4a.cpp", "4aef70"), ("text_4b.cpp", "4b14f0")):
        text = (native / file).read_text(encoding="utf-8")
        begin = text.index("// FUNCTION: STTA 0x" + address + "\n")
        end = text.index("RE_HOOK(0x" + address + ",", begin)
        if "fw031::equipment::allocation_size" not in text[begin:end]:
            raise RuntimeError("COMM equipment must follow the extended allocation/clone patch")
    for name in ("fw_equipment_layout.h", "fw_equipment_extensions_rules.h",
                 "fw_equipment_extensions.h", "fw_equipment_extensions_save.h"):
        (native / name).write_bytes((here / name).read_bytes())

    path = "src/re/game/text_4a.cpp"
    change(path, '#include "re.h"', '#include "re.h"\n#include "fw_equipment_extensions_save.h"\n#include "fw_modules_save.h"')

    def save(code: str) -> str:
        code = _replace(code, "    const char* const path = static_cast<const char*>(path_v);",
            """    const char* const path = static_cast<const char*>(path_v);
    if (!fw031::equipment_extensions::prepare_save(reinterpret_cast<void*>(pl), path)) {
        re::log("FW COMM: save aborted before overwrite; invalid equipment or backup/version failure: %s", path);
        reinterpret_cast<void(__cdecl*)(const char*, ...)>(bt_fatal)(
            "Federation War: save stopped before overwrite. Invalid COMM equipment, unavailable backup "
            "or unsupported COMM save format: %s", path);
        return 0;
    }""")
        return _replace(code, "    crt_fprintf(f, str_at(0x56d948));", """    crt_fprintf(f, "\\n[FWCommV1]\\nVersion=1\\n");
    for (int i = 0; i < fw031::platoon::total_count; ++i) {
        const auto* u = at<uint8_t*>(pl, fw031::platoon::slot_offset(i));
        const auto value = fw031::equipment_extensions::saved_word(reinterpret_cast<const void*>(pl), u);
        crt_fprintf(f, "Unit%d=%u\\n", i, static_cast<unsigned>(value));
    }
    crt_fprintf(f, str_at(0x56d948));""")

    _function(root, path, "4afa00", save, change)
    _function(root, path, "4af440", lambda code: _replace(code,
        "    fw031::read_metadata(p,name);", """    fw031::read_metadata(p,name);
    if (p && !fw031::equipment_extensions::finish_load(p, name)) {
        re::log("FW COMM: unsupported, malformed or conflicting equipment save rejected: %s", name);
        obj_free_with_slots_4aee70(p);
        return nullptr;
    }
    if(p&&(!fw031::modules::finish_load(p,name)||
        !fw031::arsenal::cross_section_valid(p,fw031::arsenal::flags(p)))) {
        re::log("FW modules: invalid device metadata or native-slot conflict");
        obj_free_with_slots_4aee70(p);
        return nullptr;
    }"""), change)

    path = "src/re/game/text_52.cpp"
    change(path, '#include "re.h"', '#include "re.h"\n#include "fw_equipment_extensions.h"\n#include "fw_modules.h"')

    def autoselect(code: str) -> str:
        code = _replace(code, "    int counters[0xd6];",
            "    if (!fw031::equipment_extensions::revalidate(sq)||!fw031::modules::revalidate(sq)) return unavailable();\n"
            "    int counters[0xd6];")
        code = _replace(code,
            "                    const int previous = fw031::equipment::read_device(u, device);",
            "                    if (fw031::equipment::virtual_reserved(u, device)) continue;\n"
            "                    const int previous = fw031::equipment::read_device(u, device);")
        return _replace(code, "    return slots_swap_best_count6_all_4b0850(sq);",
            "    const int result = slots_swap_best_count6_all_4b0850(sq);\n"
            "    if (!fw031::equipment_extensions::revalidate(sq)||!fw031::modules::revalidate(sq)) return unavailable();\n"
            "    return result;")

    _function(root, path, "521ae0", autoselect, change)
    for name in ("equipment_extensions", "equipment_extensions_save"):
        target = "fw_" + name + "_tests"
        (root / (target + ".cpp")).write_bytes((here / ("test_" + name + ".cpp")).read_bytes())
        cmake = root / "CMakeLists.txt"
        content = cmake.read_text(encoding="utf-8")
        if f"add_executable({target} " in content:
            raise RuntimeError("COMM equipment test target already installed")
        with cmake.open("a", encoding="utf-8") as file:
            file.write(f"\nadd_executable({target} {target}.cpp)\n"
                       f"target_include_directories({target} PRIVATE src/re/game)\n")
