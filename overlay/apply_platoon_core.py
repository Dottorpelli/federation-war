"""Extend the pinned native platoon lifecycle to 36 reserve + 24 + 4 owners.

Each edit is confined to a documented FUNCTION/RE_HOOK pair. The static native
template tables still have 57 entries; only allocated platoons have 64 owners.
"""

from pathlib import Path
from typing import Callable


def refresh_platoon_native_extract(root: Path) -> None:
    """Refresh the ordinary native integration fixture after all core overlays."""
    extract = []
    for file, addresses in (
        ("text_4a.cpp", ("4aedc0", "4aee70")),
        ("small.cpp", ("4b0650",)),
        ("text_4b.cpp", ("4b0010", "4b0190", "4b01b0", "4b0210", "4b0590",
                        "4b05b0", "4b0050", "4b01e0", "4b03a0", "4b03e0",
                        "4b08a0", "4b14f0")),
        ("text_4f.cpp", ("4f2640", "4f26b0", "4f00e0", "4f1fa0")),
        ("text_48_w151.cpp", ("48f270",)),
    ):
        source = (root / "src/re/game" / file).read_text(encoding="utf-8")
        for address in addresses:
            begin = source.index("// FUNCTION: STTA 0x" + address + "\n")
            end = source.index("RE_HOOK(0x" + address + ",", begin)
            extract.append(source[begin:end])
    (root / "fw_platoon_native_extract.h").write_text(
        "// Generated from the patched pinned native source. Do not edit.\n" + "\n".join(extract),
        encoding="utf-8")


def apply_platoon_core(root: Path, change: Callable[[str, str, str], None]) -> None:
    here = Path(__file__).resolve().parent
    for name in ("fw_platoon_layout.h", "fw_platoon_save.h"):
        (root / "src/re/game" / name).write_bytes((here / name).read_bytes())

    touched: set[str] = set()

    def function(file: str, address: str, replacements=(), transform=None) -> None:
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
                raise RuntimeError(f"Platoon core {file}:{address}: expected {count} instances of {old!r}, "
                                   f"found {after.count(old)}")
            after = after.replace(old, new)
        if transform is not None:
            after = transform(after)
        if after == before:
            raise RuntimeError(f"Platoon core {file}:{address}: empty patch")
        change(relative, before, after)
        touched.add(relative)

    total = "fw031::platoon::total_count"
    ordinary = "fw031::platoon::ordinary_count"
    deployed = "fw031::platoon::deployed_count"

    # Ownership and copy size. No new in-place pointers overlap the upgrades.
    function("text_4a.cpp", "4aedc0", [
        ("0x5a0", "fw031::platoon::allocation_size"),
    ])
    for address in ("4ae620", "4affd0", "4aee70"):
        function("text_4a.cpp", address, [("i < 0x39", "i < " + total)])
    for address in ("4b03a0", "4b03e0", "4b1600"):
        function("text_4b.cpp", address, [("i < 0x39", "i < " + total)])
    function("text_4b.cpp", "4b14f0", [
        ("0x168 * 4", "fw031::platoon::allocation_size"),
        ("i < 0x39", "i < " + total),
    ])
    for address in ("4af050", "4af160"):
        function("text_4a.cpp", address, [
            ("    return pl;", "    fw031::platoon::import_legacy_template(pl);\n    return pl;"),
        ])

    # Native save format/CRC stays in charge of all native soldier fields.
    # The version section is written before END and is covered by its checksum.
    function("text_4a.cpp", "4afa00", [
        ("    void* const f = crt_fopen(path, str_at(0x56dc60));",
         """    if (!fw031::platoon::backup_legacy_save(path)) {
        re::log("FW platoon: save aborted before overwrite; legacy backup/version check failed: %s", path);
        reinterpret_cast<void(__cdecl*)(const char*, ...)>(bt_fatal)(
            "Federation War: save stopped before overwrite. Unable to preserve the legacy backup "
            "or unsupported platoon save format: %s", path);
        return 0;
    }
    void* const f = crt_fopen(path, str_at(0x56dc60));"""),
        ("i < 0x39", "i < " + total),
        ("i >= 0x36 && i <= 0x38", "i >= 0x3c && i <= 0x3f"),
        ("0x248 + 4 * k", "fw031::platoon::upgrade_offset + 4 * k"),
        ("    crt_fprintf(f, str_at(0x56d948));",
         '    crt_fprintf(f, "\\n[FWPlatoonV1]\\nVersion=1\\n");\n'
         "    crt_fprintf(f, str_at(0x56d948));"),
    ])
    function("text_4a.cpp", "4af440", [
        ("cmp edi, 0x39", "cmp edi, 0x40"),
        ("[ebp + eax*4 + 0x248]", "[ebp + eax*4 + 0x264]"),
        ("    fw031::read_metadata(p,name);",
         """    if (p && !fw031::platoon::finish_load(p,name)) {
        re::log("FW platoon: unsupported or mixed save layout rejected: %s", name);
        obj_free_with_slots_4aee70(p);
        return nullptr;
    }
    fw031::read_metadata(p,name);"""),
    ])

    # All public roster helpers retain their original entry points and ABI.
    function("small.cpp", "4b0650", [
        ("    return at(p, 0x164 + i * 4);",
         "    return p && fw031::platoon::valid_slot(i) ? at(p, 0x164 + i * 4) : 0;"),
    ])
    function("text_4b.cpp", "4b0010", [("0x164, 0x39, value", "0x164, " + total + ", value")])
    function("text_4b.cpp", "4b01b0", [
        ("0x23c, 3, 0", "fw031::platoon::specialist_offset, fw031::platoon::specialist_count, 0"),
        ("i + 0x36", "i + fw031::platoon::specialist_first"),
    ])
    function("text_4b.cpp", "4b0590", [("0x1f4, 0x12", "0x1f4, " + ordinary)])
    function("text_4b.cpp", "4b05b0", [
        ("0x23c, 3", "fw031::platoon::specialist_offset, fw031::platoon::specialist_count"),
    ])
    function("text_4b.cpp", "4b01e0", [
        ("i < n", "i < fw031::platoon::bounded_specialists(n)"),
        ("0x23c + i * 4", "fw031::platoon::specialist_offset + i * 4"),
        ("i + 0x36", "i + fw031::platoon::specialist_first"),
    ])
    for address in ("4b00a0", "4b19a0", "4b0050", "4b00e0"):
        function("text_4b.cpp", address, [("i < 0x12", "i < " + ordinary)])
    for address in ("4b16d0", "4b05d0"):
        function("text_4b.cpp", address, [("i < 0x15", "i < " + deployed)])
    function("text_4b.cpp", "4b08a0", [
        ("    const int t = at(p, 0x164 + a * 4);",
         """    if (!p || !fw031::platoon::valid_slot(a) || !fw031::platoon::valid_slot(b)) return p;
    const int t = at(p, 0x164 + a * 4);"""),
    ])
    function("text_4b.cpp", "4b06f0", [
        ("    int end = count;\n    if (count >= 0) end = count + start;",
         """    if (!p || !fw031::platoon::valid_slot(start) || count < 0) return -1;
    const int room = fw031::platoon::total_count - start;
    const int end = start + (count < room ? count : room);"""),
    ])
    function("text_4b.cpp", "4b0760", [
        ("    int end = 0x39;\n    if (count >= 0) end = count + start;",
         """    if (!p || !fw031::platoon::valid_slot(start)) return -1;
    const int room = fw031::platoon::total_count - start;
    const int end = count >= 0 && count < room ? start + count : fw031::platoon::total_count;"""),
    ])
    function("text_4b.cpp", "4b07e0", [
        ("    if (mode != 1) return mode;",
         """    if (mode != 1) return mode;
    if (!p || !fw031::platoon::valid_slot(start)) return -1;"""),
    ])
    function("text_4b.cpp", "4b0850", [("i < 3", "i < fw031::platoon::squad_count")])
    function("text_4b.cpp", "4b1750", [("0x248 +", "fw031::platoon::upgrade_offset +", 2)])
    function("text_4b.cpp", "4b1880", [("0x248 + key", "fw031::platoon::upgrade_offset + key")])
    function("text_4a.cpp", "4ae240", [
        ("    const int e = at(o, 0x224);",
         """    if (const int e = at(o, 0x224)) at<uint32_t>(e, 0x44) |= 0x400;
    const int e = at(o, 0x23c);"""),
    ])

    # Native per-unit model/AI allocation, commands and pathfinding are reused.
    function("text_4f.cpp", "4f00e0", [
        ("    const int mc = at(obj, 0x94);",
         "    fw031::platoon::clear_mission_results();\n    const int mc = at(obj, 0x94);"),
        ("ebx < 0x39", "ebx < " + total),
        ("        add_slot_block_4b1470(u, buf);",
         "        add_slot_block_4b1470(u, buf);\n"
         "        fw031::platoon::begin_health(ebx - fw031::platoon::reserve_count, at(o, 0x10), buf[3], o);"),
    ])
    function("text_4f.cpp", "4f2640", [
        ("if (idx >= 0x24)", "if (fw031::platoon::deployed_slot_valid(idx))"),
        ("                std::memcpy(reinterpret_cast<void*>(0x5b7bdc + (idx - 0x24) * 0x20), s + 0x158, 0x20);",
         """                const int deployed_index = idx - fw031::platoon::reserve_count;
                const int actor_id = at(s, 0x10);
                const bool valid = actor_id == at(node, 0x40) && !(at<uint8_t>(node, 0x44) & 2);
                fw031::platoon::sample_health(deployed_index, actor_id, valid ? at<float>(s, 0x84) : 0.f);
                std::memcpy(fw031::platoon::mission_result(deployed_index), s + 0x158, 0x20);"""),
    ])
    function("text_4f.cpp", "4f26b0", [
        ("i < 0x15", "i < " + deployed),
        ("        if (n) unit_copy_block_158_4f2640(a, n);",
         """        if (!n || !unit_copy_block_158_4f2640(a, n))
            fw031::platoon::missing_health(i, n ? at(n, 0x40) : 0, n ? at<uint8_t>(n, 0x44) : 0u);"""),
    ])
    function("text_4f.cpp", "4f1740", [("i < 0x15", "i < " + deployed)])
    function("text_4f.cpp", "4f3470", [("off < 0x248", "off < fw031::platoon::upgrade_offset")])
    function("text_49.cpp", "497ba0", [("off < 0x248", "off < fw031::platoon::upgrade_offset")])
    function("text_49.cpp", "496f30", [
        ("int off = 0x23c", "int off = fw031::platoon::specialist_offset"),
        ("int i = 0x36; i <= 0x38", "int i = 0x3c; i <= 0x3f"),
    ])
    function("text_42.cpp", "42ce70", [
        ("0x24 + 0x15", "0x24 + " + deployed),
        ("idx == 0x24 || idx == 0x2a || idx == 0x30",
         "idx == 0x24 || idx == 0x2a || idx == 0x30 || idx == 0x36"),
    ])
    function("text_47.cpp", "47fe40", [
        ("cmp ebx, 0x248", "cmp ebx, 0x264"),
        # Old selection IDs occupy [esp+d8,esp+12c), exactly 21 words.
        # Give them 28 words and move the independent 50-ID candidate array.
        # Locals below d8 stay fixed; incoming arguments follow the new frame.
        ("sub esp, 0x1e4", "sub esp, 0x200"),
        ("add esp, 0x1e4", "add esp, 0x200", 8),
        ("[esp + 0x12c]", "[esp + 0x148]", 4),
        ("[esp + 0x1f8]", "[esp + 0x214]", 12),
        ("[esp + 0x20c]", "[esp + 0x228]"),
    ])

    # Four native group programs and four individual specialist shortcuts.
    # Key names come from the same existing table as the HUD's 1..9 hotkeys.
    function("text_48_w151.cpp", "48f270", [
        ("""    static const Entry table[7] = {
        {0x24, 0x56ad28, 6, 0x36}, {0x2a, 0x56ad20, 6, 0x37}, {0x30, 0x56ad18, 6, 0x38},  {0x36, 0x56ad10, 1, -1},
        {0x37, 0x56ad08, 1, -1},   {0x38, 0x56ad00, 1, -1},   {0x24, 0x56ac58, 0x15, -1},
    };
    for (uint32_t i = 0; i < 7; ++i) {""",
         """    const Entry table[9] = {
        {0x24, re::global<uint32_t>(0x56bd14), 6, 0x3c},
        {0x2a, re::global<uint32_t>(0x56bd18), 6, 0x3d},
        {0x30, re::global<uint32_t>(0x56bd1c), 6, 0x3e},
        {0x36, re::global<uint32_t>(0x56bd20), 6, 0x3f},
        {0x3c, re::global<uint32_t>(0x56bd24), 1, -1},
        {0x3d, re::global<uint32_t>(0x56bd28), 1, -1},
        {0x3e, re::global<uint32_t>(0x56bd2c), 1, -1},
        {0x3f, re::global<uint32_t>(0x56bd30), 1, -1},
        {0x24, 0x56ac58, fw031::platoon::deployed_count, -1},
    };
    for (uint32_t i = 0; i < 9; ++i) {"""),
    ])
    function("text_4e.cpp", "4ec850", [
        ("off < 0x248", "off < fw031::platoon::upgrade_offset"),
        ("if (i >= lo && i < lo + 6)",
         "if ((i >= lo && i < lo + 6) || (a >= 1 && a <= 4 && i == 24u + static_cast<uint32_t>(a - 1)))"),
    ])

    # Participant loops, not authored tutorial spawn coordinates.
    function("text_4d.cpp", "4d1e10", [
        ("    return strike_team_non_passive(0x23c, 0x248, 0x5757b0);",
         """    strike_team_non_passive(0x23c, 0x254, 0x5757e8);
    return strike_team_non_passive(0x254, 0x264, 0x5757b0);"""),
    ])
    function("text_w23_5.cpp", "50c110", [("cmp edi, 0x248", "cmp edi, 0x264")])
    function("text_w23_5.cpp", "50aa70", [
        ("__declspec(naked) int __cdecl c3m1_ss1_on_message_50aa70(",
         "__declspec(naked) int __cdecl fw_platoon_original_c3m1_ss1_on_message_50aa70("),
        ("cmp esi, 0x248", "cmp esi, 0x264"),
        # Point01..Point21 are authored script tracks, not an extensible
        # roster array. Preserve 18 ordinary + 3 specialist track bindings.
        ("        call dword ptr [global_5b7e90_field_94_4f0290]\n        mov eax, dword ptr [eax + edi*1]",
         """        call dword ptr [global_5b7e90_field_94_4f0290]
        cmp edi, 0x23c
        jb L_fw_c3m1_bind_roster
        add eax, 0x18
    L_fw_c3m1_bind_roster:
        mov eax, dword ptr [eax + edi*1]"""),
    ], transform=lambda code: code + """
// Additional physical slots have no Point22..Point28 tracks. The small scene
// adapter follows the completed native poses, and releases on normal end/skip.
int __cdecl c3m1_ss1_on_message_50aa70(void* self, int context, uint32_t message, void* data, int* extra) {
    if (message == 2 || message == 0xc13)
        fw031::platoon_story::scene_event(self, static_cast<int>(message));
    const int result = fw_platoon_original_c3m1_ss1_on_message_50aa70(self, context, message, data, extra);
    if (message == 1 || message == 8)
        fw031::platoon_story::scene_event(self, static_cast<int>(message));
    return result;
}

""")
    function("text_w24_9.cpp", "4edb00", [("cmp eax, 0x248", "cmp eax, 0x264")])

    # Briefing inventory/revalidation includes exactly the four specialist
    # owners. The old second pass started at +23c but erroneously iterated 21.
    function("text_52.cpp", "529aa0", [
        ("i < 0x39", "i < " + total),
        ("i < 0x15", "i < fw031::platoon::specialist_count"),
        ("0x23c + i * 4", "fw031::platoon::specialist_offset + i * 4"),
    ])
    function("text_52.cpp", "5220a0", [("i < 0x12", "i < " + ordinary)])

    # Campaign copies have already applied unlocks and narrative reservations
    # at cfg+90/+94. Bounds here also cover unknown/custom mission records.
    function("text_52.cpp", "521ae0", [
        ("    const int sqi = to_int_w17(sq);",
         """    const int sqi = to_int_w17(sq);
    const int ordinary_limit = fw031::platoon::bounded_ordinary(at(cfg, 0x90));
    const int specialist_limit = fw031::platoon::bounded_specialists(at(cfg, 0x94));
    const auto unavailable = [&]() {
        array164_clear_flag2_521ab0(sq);
        re::log("FW platoon: automatic selection stopped; no valid roster slot or eligible soldier");
        return 0;
    };"""),
        ("at(cfg, 0x90)", "ordinary_limit", 5),
        ("at(cfg, 0x94)", "specialist_limit", 3),
        # Restore the two initializers after replacing uses above.
        ("bounded_ordinary(ordinary_limit)", "bounded_ordinary(at(cfg, 0x90))"),
        ("bounded_specialists(specialist_limit)", "bounded_specialists(at(cfg, 0x94))"),
        ("0x24, 0x12", "0x24, " + ordinary, 2),
        ("k < 0x12", "k < " + ordinary),
        ("0x36, 3", "fw031::platoon::specialist_first, fw031::platoon::specialist_count"),
        ("            swap_slots_164_4b08a0(sq, a, b);",
         """            if (a < 0 || b < 0) return unavailable();
            swap_slots_164_4b08a0(sq, a, b);""", 2),
        ("            if (b == -1) break;", "            if (a == -1 || b == -1) break;"),
        ("                swap_slots_164_4b08a0(sq, s, best_slot_range_to39_4b0760(sq, 0, 0x24));",
         """                const int source = best_slot_range_to39_4b0760(sq, 0, 0x24);
                if (source < 0) return unavailable();
                swap_slots_164_4b08a0(sq, s, source);"""),
        ("                uint8_t* const u = array164_get_4b0650(sq, s);",
         """                uint8_t* const u = array164_get_4b0650(sq, s);
                if (!u) return unavailable();""", 3),
        ("                if (at<uint8_t>(u, 0x44) & 2) {",
         """                if (!u) return unavailable();
                if (at<uint8_t>(u, 0x44) & 2) {"""),
    ])

    # Include layout everywhere it is used, and Win32 save/migration helpers
    # only in the translation unit that owns the native serializer.
    for relative in sorted(touched):
        change(relative, '#include "re.h"', '#include "re.h"\n#include "fw_platoon_layout.h"')
    change("src/re/game/text_4a.cpp", '#include "fw_platoon_layout.h"',
           '#include "fw_platoon_layout.h"\n#include "fw_platoon_save.h"')

    (root / "fw_platoon_core_tests.cpp").write_bytes((here / "test_platoon_core.cpp").read_bytes())
    (root / "fw_platoon_save_tests.cpp").write_bytes((here / "test_platoon_save.cpp").read_bytes())
    (root / "fw_platoon_native_tests.cpp").write_bytes((here / "test_platoon_native.cpp").read_bytes())
    # Test the very same patched native bodies, not a second implementation
    # of their loops. Only the external engine services are replaced by fakes.
    refresh_platoon_native_extract(root)
    cmake = root / "CMakeLists.txt"
    content = cmake.read_text(encoding="utf-8")
    if "fw_platoon_core_tests" in content:
        raise RuntimeError("Platoon core tests already registered")
    cmake.write_text(content + """
# Expanded ownership, migration, group membership and real Win32 save guards.
add_executable(fw_platoon_core_tests fw_platoon_core_tests.cpp)
target_include_directories(fw_platoon_core_tests PRIVATE src/re/game)
add_executable(fw_platoon_save_tests fw_platoon_save_tests.cpp)
target_include_directories(fw_platoon_save_tests PRIVATE src/re/game)
add_executable(fw_platoon_native_tests fw_platoon_native_tests.cpp)
target_include_directories(fw_platoon_native_tests PRIVATE src/re/game)
""", encoding="utf-8")
