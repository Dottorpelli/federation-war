"""Append two native devices to the pinned Soldier record and version its save data.

Apply after the existing career and 28-trooper platoon modules. The original
weapons, medals, career word, native 29-field unit rows and hook signatures stay
at their established offsets. Device/controller behavior is patched separately.
"""

from pathlib import Path
from typing import Callable
from apply_platoon_core import refresh_platoon_native_extract


def apply_equipment_core(root: Path, change: Callable[[str, str, str], None]) -> None:
    here = Path(__file__).resolve().parent
    for name in ("fw_equipment_layout.h", "fw_equipment_core.h", "fw_equipment_save.h"):
        (root / "src/re/game" / name).write_bytes((here / name).read_bytes())

    touched: set[str] = set()

    def function(file: str, address: str, replacements=()) -> None:
        relative = "src/re/game/" + file
        text = (root / relative).read_text(encoding="utf-8")
        begin = text.index("// FUNCTION: STTA 0x" + address + "\n")
        end = text.index("RE_HOOK(0x" + address + ",", begin)
        before = text[begin:end]
        after = before
        for item in replacements:
            old, new, *expected = item
            count = expected[0] if expected else 1
            if after.count(old) != count:
                raise RuntimeError(f"Equipment core {file}:{address}: expected {count} instances of {old!r}, "
                                   f"found {after.count(old)}")
            after = after.replace(old, new)
        if after == before:
            raise RuntimeError(f"Equipment core {file}:{address}: empty patch")
        change(relative, before, after)
        touched.add(relative)

    function("text_4a.cpp", "4aef70", [
        ("heap_alloc_zero(re::global<int>(0x869f38), 0xbc)",
         "heap_alloc_zero(re::global<int>(0x869f38), fw031::equipment::allocation_size)"),
        ("    strncpy64_4aef50(reinterpret_cast<char*>(u), str_at(0x56afd4));",
         "    fw031::equipment::initialize_extra(u);\n"
         "    strncpy64_4aef50(reinterpret_cast<char*>(u), str_at(0x56afd4));"),
    ])
    function("text_4b.cpp", "4b14f0", [
        ("memcpy(copy, x7_ptr(at<int>(src, off)), 0x2f * 4);",
         "memcpy(copy, x7_ptr(at<int>(src, off)), fw031::equipment::allocation_size);"),
    ])
    function("text_4b.cpp", "4b0490", [
        ("    at(p, 0x94) = at(e, 0x1c);",
         "    at(p, 0x94) = at(e, 0x1c);\n"
         "    fw031::equipment::initialize_extra(p);"),
    ])
    function("text_4b.cpp", "4b1330", [
        ("    return find_in_table(p, 0x88, 4, *value);",
         "    return value ? fw031::equipment::find_loadout(p, *value) : -1;"),
    ])
    function("text_4b.cpp", "4b00a0", [
        ("i < fw031::platoon::ordinary_count", "i < fw031::platoon::deployed_count"),
        ("if (s && (at(s, 0x90) == -1 || at(s, 0x94) == -1))",
         "if (s && fw031::equipment::first_free_device(s) >= 0)"),
    ])
    function("text_4b.cpp", "4b1560", [
        ("    at<uint32_t>(b, 0x44) = 0;",
         "    at<uint32_t>(b, 0x44) = 0;\n"
         "    fw031::equipment::write_word(b, fw031::equipment::consumed_offset, 0);"),
        ("i < 4", "i < fw031::equipment::loadout_count"),
        ("const int slot = at<int>(b, 0x88 + i * 4);",
         "const int slot = fw031::equipment::read_loadout(b, i);"),
        ("at<int>(b, 0x88 + i * 4) = first;",
         "fw031::equipment::write_loadout(b, i, first);"),
        ("at<int>(b, 0x88 + i * 4) = at<int>(e, 4);",
         "fw031::equipment::write_loadout(b, i, at<int>(e, 4));"),
    ])

    # Native 0x240 attaches a device child to the existing linked list; it has
    # no two-device allocation limit. Keep the two weapon messages unchanged.
    for address, actor in (("4f00e0", "o"), ("4f2740", "body_obj")):
        function("text_4f.cpp", address, [
            (f"        if (at(u, 0x90) != -1) input_dispatch(at({actor}, 0xcc), 0x240, at(u, 0x90), 0);\n"
             f"        if (at(u, 0x94) != -1) input_dispatch(at({actor}, 0xcc), 0x240, at(u, 0x94), 0);",
             "        for (int device = 0; device < fw031::equipment::device_count; ++device) {\n"
             "            const int device_type = fw031::equipment::read_device(u, device);\n"
             f"            if (device_type != -1) input_dispatch(at({actor}, 0xcc), 0x240, device_type, 0);\n"
             "        }"),
        ])
    function("text_4f.cpp", "4f1ee0", [
        ("    for (int i = 0; i < 4; ++i) at<int>(s, 0x88 + i * 4) = -1;",
         "    fw031::equipment::clear_loadout(s);"),
    ])

    # Validate and preserve the previous file before any writable open. The
    # checkpoint is independent of the existing 57 -> 64 owner backup.
    function("text_4a.cpp", "4afa00", [
        ("    if (!fw031::platoon::backup_legacy_save(path)) {",
         """    const void* const equipment_catalog = reinterpret_cast<const void*>(global_5b7b3c_get());
    if (!fw031::equipment::validate_save_loadouts(reinterpret_cast<const void*>(pl), equipment_catalog) ||
        !fw031::equipment::backup_legacy_save(path)) {
        re::log("FW equipment: save aborted before overwrite; invalid loadout or backup/version failure: %s", path);
        reinterpret_cast<void(__cdecl*)(const char*, ...)>(bt_fatal)(
            "Federation War: save stopped before overwrite. Invalid equipment loadout, unavailable backup "
            "or unsupported equipment save format: %s", path);
        return 0;
    }
    if (!fw031::platoon::backup_legacy_save(path)) {"""),
        ("        at<uint32_t>(u, 0x44) &= 0x21a;",
         "        at<uint32_t>(u, 0x44) &= 0x21a;\n"
         "        fw031::equipment::write_word(u, fw031::equipment::consumed_offset, 0);"),
        ('    crt_fprintf(f, "\\n[FWPlatoonV1]\\nVersion=1\\n");',
         """    crt_fprintf(f, "\\n[FWPlatoonV1]\\nVersion=1\\n");
    crt_fprintf(f, "\\n[FWEquipmentV1]\\nVersion=1\\n");
    for (int i = 0; i < fw031::platoon::total_count; ++i) {
        const auto* u = at<uint8_t*>(pl, fw031::platoon::slot_offset(i));
        const auto extra = fw031::equipment::persisted_soldier(u)
            ? fw031::equipment::extra_loadout(u) : fw031::equipment::ExtraLoadout{};
        crt_fprintf(f, "Unit%d=%d,%d\\n", i, extra.third, extra.fourth);
    }"""),
    ])
    function("text_4a.cpp", "4af440", [
        ("    fw031::read_metadata(p,name);",
         """    if (p && !fw031::equipment::finish_load(p, name, reinterpret_cast<const void*>(global_5b7b3c_get()))) {
        re::log("FW equipment: unsupported, malformed or mixed save layout rejected: %s", name);
        obj_free_with_slots_4aee70(p);
        return nullptr;
    }
    fw031::read_metadata(p,name);"""),
    ])

    for relative in sorted(touched):
        change(relative, '#include "re.h"', '#include "re.h"\n#include "fw_equipment_layout.h"')
    change("src/re/game/text_4a.cpp", '#include "fw_equipment_layout.h"',
           '#include "fw_equipment_layout.h"\n#include "fw_equipment_save.h"')

    for name in ("core", "save"):
        (root / f"fw_equipment_{name}_tests.cpp").write_bytes((here / f"test_equipment_{name}.cpp").read_bytes())
    cmake = root / "CMakeLists.txt"
    content = cmake.read_text(encoding="utf-8")
    if "fw_equipment_core_tests" in content:
        raise RuntimeError("Equipment core tests already registered")
    cmake.write_text(content + """
# Device slot layout, native flag isolation and versioned save migration.
add_executable(fw_equipment_core_tests fw_equipment_core_tests.cpp)
target_include_directories(fw_equipment_core_tests PRIVATE src/re/game)
add_executable(fw_equipment_save_tests fw_equipment_save_tests.cpp)
target_include_directories(fw_equipment_save_tests PRIVATE src/re/game)
""", encoding="utf-8")
    # Clone and deployment now use the equipment overlay. The integration test
    # must execute these current bodies, not the earlier two-device snapshot.
    refresh_platoon_native_extract(root)
