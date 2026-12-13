"""Apply the native, campaign-wide hive-pressure baseline for pinned v0.3.2.

The caller supplies the existing exact-anchor writer. This module copies its
own header and pure policy tests, and registers the test target. No original
mission file is distributed or rewritten. Native class 0xb5 still controls
every spawn and lifecycle event.
"""

from pathlib import Path
from typing import Callable


def apply_hive_pressure(root: Path, change: Callable[[str, str, str], None]) -> None:
    for name in ("text_43.cpp", "text_4f.cpp", "text_43_w152.cpp", "text_w24_2.cpp",
                 "text_53.cpp", "text_w24_9.cpp"):
        if not (root / "src/re/game" / name).is_file():
            raise RuntimeError(f"Missing pinned hive source: {name}")
    here = Path(__file__).resolve().parent
    (root / "src/re/game/fw_hive_pressure.h").write_bytes(
        (here / "fw_hive_pressure.h").read_bytes())
    (root / "fw_hive_pressure_tests.cpp").write_bytes(
        (here / "test_hive_pressure.cpp").read_bytes())

    holes = "src/re/game/text_43.cpp"
    change(holes, '#include "re.h"',
           '#include "re.h"\n#include "fw_hive_pressure.h"')
    # 0xb5 has no shared template. 0x5379f0 allocates a fresh ref block of
    # exactly this size and normal instance release owns the entire block.
    change(holes, "table_entry_call(0xb5, 0x439d20, 0x1fc,",
           """table_entry_call(0xb5, 0x439d20,
        fw_enemy::expanded()?fw_enemy::hive_bytes:fw_enemy::native_hive_bytes,""")
    admission = "    if (at<int>(p, 0x144) >= 0x28) return 0;"
    bounded = "    if (!fw_enemy::can_register(p)) return 0;"
    change(holes, admission, bounded)
    change(holes, """    while (fn_4395c0(p, 0) != 0) {
    }""", """    const bool smooth=fw_enemy::limit_refill(p,fw_enemy::expanded(),
        fw_enemy::mission_name(re::global<const char*>(0x5b7f2c)));
    int remaining=fw_enemy::razor_wave_limit;
    while (fn_4395c0(p, 0) != 0) {
        if(smooth && --remaining==0) break;
    }""")
    change(holes, "at<int>(p, 0x148 + at<int>(p, 0x144) * 4) = at<int>(q, 0x10);",
           "fw_enemy::child_id(p, at<int>(p, 0x144)) = at<int>(q, 0x10);")
    change(holes, """    for (int i = 0; i < at<int>(obj, 0x144); ++i) {
        void* target = send_11a_49ad60(at<int>(obj, 0x148 + i * 4));""",
           """    const int capacity=fw_enemy::storage_capacity(obj);
    for (int i = 0; i < capacity && i < at<int>(obj, 0x144); ++i) {
        void* target = send_11a_49ad60(fw_enemy::child_id(obj,i));""")
    change(holes,
           "void __cdecl send_300_mission_text_43cf10(int, void* obj, int target) {",
           "static void __cdecl fw_native_load_hive_text_43cf10(int, void* obj, int target) {")
    hook = ('RE_HOOK(0x43cf10, send_300_mission_text_43cf10, '
            '"8b 44 24 08 81 ec 04 01 00 00");')
    change(holes, hook, """// entry_b5_message_439d20 passes its initialized hive-state pointer as
// the otherwise-unused first argument. Apply after the native optional bh_*.txt
// parse and before its spawn timer and patrol group are created. The wrapper
// also covers unnamed holes and holes with no individual configuration file.
void __cdecl send_300_mission_text_43cf10(int state, void* obj, int target) {
    fw_native_load_hive_text_43cf10(state,obj,target);
    const char* mission=re::global<const char*>(0x5b7f2c); // current Level+4
    fw_enemy::apply_loaded_hive(reinterpret_cast<void*>(static_cast<std::uintptr_t>(state)),
                               fw_enemy::enabled(),fw_enemy::stage_for(mission),
                               fw_enemy::mission_name(mission));
}
""" + hook)

    mission = "src/re/game/text_4f.cpp"
    change(mission, '#include "re.h"',
           '#include "re.h"\n#include "fw_hive_pressure.h"')
    entry = "int __cdecl misscont_spawn_uber_bugholes_4f1330() {"
    change(mission, entry, entry + """
    fw_enemy::census={};
    // fn_4edb00 has just reset the live counter and copied Level+0xc4 into
    // this limit. Tune the native admission budget once, before creating
    // any nest. The native child counter remains a separate admission check.
    const auto* fw_id=re::global<const char*>(0x5b7f2c);
    const auto fw_mission=fw_enemy::mission_name(fw_id);
    const int fw_stage=fw_enemy::stage_for(fw_id);
    re::global<int>(0x5b8520)=fw_enemy::tune_live_limit(
        re::global<int>(0x5b8520),fw_enemy::enabled(),fw_stage,fw_mission);
    const auto fw_profile=fw_enemy::pressure(fw_stage,fw_mission);
    if(fw_enemy::enabled()) re::log("FW hive pressure: stage %d, passive %d/%dms, alert %d/%dms, budget %d, feature %d, dynamic %d, global %d",
        fw_stage+1,fw_profile.passive,fw_profile.passive_ms,fw_profile.alert,
        fw_profile.combat_ms,fw_profile.finite_budget,
        static_cast<int>(fw_enemy::radius_floor(0,fw_stage)),
        static_cast<int>(fw_enemy::radius_floor(1,fw_stage)),re::global<int>(0x5b8520));""")

    # Original 0x21a query returns 1 for the scripted immunity bit at
    # state+0x18, 0x400000. Return the native vulnerable result only for
    # an open physical Hopper Bughole in Fort Smith, after checking type.
    # Do NOT clear the script flag or alter direction/species/capture events.
    callback = "src/re/game/text_w24_2.cpp"
    change(callback, '#include "re.h"',
           '#include "re.h"\n#include "fw_hive_pressure.h"\n'
           'namespace {\n'
           'void __cdecl fw_remove_hive_child(void* state,void* self,int id) {\n'
           '    fw_enemy::remove_child(state,self,id);\n'
           '}\n'
           'int __cdecl fw_fort_smith_hopper_vulnerable(void* state) {\n'
           '    return fw_enemy::may_damage_hopper(state,\n'
           '        fw_enemy::mission_name(re::global<const char*>(0x5b7f2c)),\n'
           '        fw_enemy::settings().hopper)?1:0;\n'
           '}\n}\n')
    wave = 'auto* const near_check_toggle_43ac00 = re::orig<void __cdecl(void* p)>(0x43ac00);'
    change(callback, wave, wave + """
void __cdecl fw_initial_wave(void* p,void* self) {
    fw_enemy::InitialWave wave(p,self);
    near_check_toggle_43ac00(p);
}""")
    change(callback, """        or eax, 0x1000000
        push esi
        mov dword ptr [esi + 0x18], eax
        call dword ptr [near_check_toggle_43ac00]
        add esp, 0x4
    L_439f65:""", """        or eax, 0x1000000
        push dword ptr [esp + 0x28]
        push esi
        mov dword ptr [esi + 0x18], eax
        call fw_initial_wave
        add esp, 0x8
    L_439f65:""")
    # Preserve native handling for 40 IDs and below. For an extended list,
    # compact across the 39/40 boundary without shifting the native clocks.
    # At this label ESP+0x28 is the entry's self parameter, EBP is the ID.
    change(callback, """    L_43a852:
        mov ecx, dword ptr [esi + 0x144]
        xor edx, edx""", """    L_43a852:
        mov ecx, dword ptr [esi + 0x144]
        cmp ecx, 0x28
        jle L_fw_native_hive_remove
        mov eax, dword ptr [esp + 0x28]
        push ebp
        push eax
        push esi
        call fw_remove_hive_child
        add esp, 0xc
        jmp L_43a56f
    L_fw_native_hive_remove:
        xor edx, edx""")
    change(callback, """    L_43a59e:
        mov eax, dword ptr [esi + 0x18]
        test eax, 0x400000""",
        """    L_43a59e:
        push esi
        call fw_fort_smith_hopper_vulnerable
        add esp, 4
        test eax, eax
        jnz L_43a5d0
        mov eax, dword ptr [esi + 0x18]
        test eax, 0x400000""")

    # Native destruction already deletes both timers and closes the hole.
    # Guard explicit spawn messages too, without changing ordinary hives.
    spawn = "src/re/game/text_43_w152.cpp"
    change(spawn, '#include "re.h"', '#include "re.h"\n#include "fw_hive_pressure.h"\n#include "list.h"')
    change(spawn, "    at<int>(p, 0x144) = 0;",
           "    fw_enemy::reset_children(p,vp(target));")
    # Run before spending a finite production allowance or consuming an RNG
    # draw. Direct mission placement through 0x113 is deliberately untouched.
    change(spawn, "    if (!global_5b851c_below_limit()) return 0;",
           """    if (!fw_enemy::counter_allows(fw_enemy::expanded(),
            global_5b851c_below_limit()!=0,kind_arg)) return 0;""")
    # Each successful branch calls the expensive checks exactly once. A
    # locally full nest now exits without visiting either list or the world.
    change(spawn, admission, bounded + """
    const auto fw_room=[&]() {
        if(!fw_enemy::expanded()) return true;
        const bool scripted=kind_arg!=0 ||
            (at<uint32_t>(p,0x18)&fw_enemy::protected_designators)!=0;
        const bool razor=fw_enemy::hell_razor(fw_enemy::mission_name(re::global<const char*>(0x5b7f2c)));
        if(!scripted && !fw_enemy::automatic_room(p,razor)) return false;
        int limit=re::global<int>(0x5b8520);
        if(razor && limit>fw_enemy::razor_live_limit) limit=fw_enemy::razor_live_limit;
        using Link=re::list::Node;
        const auto first=[](void* l) {return re::list::first(static_cast<Link*>(l));};
        const auto next=[](void* l,void* n) {return re::list::next(static_cast<Link*>(l),static_cast<Link*>(n));};
        int observed=0;
        const bool room=fw_enemy::spawn_allowed(send_122_49ab00(),limit,scripted,first,next,&observed);
        if(const int mark=fw_enemy::census.milestone(observed))
            re::log("FW SWARM: scenario occupied insect slots >= %d",mark);
        return room;
    };""")
    for spaces, statement in ((8,"kind = kind_arg;"), (12,"kind = 0x1b;")):
        anchor = " " * spaces + statement
        change(spawn, anchor, " " * spaces + "if (!fw_room()) return 0;\n" + anchor)
    normal = "        if (room && at<int>(p, 0x140) != 0 && !(at<uint32_t>(p, 0x18) & 0x1000000)) {"
    change(spawn, normal, normal + "\n            if (!fw_room()) return 0;")
    change(spawn,"int __cdecl fn_4395c0(void* p, int kind_arg) {",
           """int __cdecl fn_4395c0(void* p, int kind_arg) {
    if(fw_enemy::stop_destroyed_hopper(p,
        fw_enemy::mission_name(re::global<const char*>(0x5b7f2c)),fw_enemy::settings().hopper)) return 0;""")

    # Compile the exact production choice and refill loop in the native test.
    # Its substitutes count permission checks and random draws before placement.
    source = (root / spawn).read_text(encoding="utf-8")
    begin = source.index("    int kind;\n", source.index("const auto fw_room="))
    choice = source[begin:source.index("    void* o = at<void*>(p, 0);",begin)]
    source = (root / holes).read_text(encoding="utf-8")
    begin = source.index("    int remaining=fw_enemy::razor_wave_limit;")
    refill = source[begin:source.index("    const uint32_t f =",begin)]
    (root / "fw_spawn_choice.inc").write_text(choice,encoding="utf-8")
    (root / "fw_spawn_refill.inc").write_text(refill,encoding="utf-8")

    # 0x4981cf consumes a five-word descriptor. Leave the unrelated auxiliary
    # entries, team count and heap pointer as supplied by the mission loader.
    loader = "src/re/game/text_w24_9.cpp"
    change(loader, '#include "re.h"', """#include "re.h"
#include "fw_hive_pressure.h"
namespace {
void __cdecl fw_configure_swarm_descriptor(int* desc) {
    const auto& capacity=fw_enemy::pools();
    desc[0]=capacity.units;
    desc[2]=capacity.models;
}
}""")
    change(loader, """        mov dword ptr [esp + 0x60], edx
        call dword ptr [send_1118_to_5b191c_52c9f0]""",
           """        mov dword ptr [esp + 0x60], edx
        push esi
        call fw_configure_swarm_descriptor
        add esp, 4
        call dword ptr [send_1118_to_5b191c_52c9f0]""")

    # The subheaps are slices of SGE_SysGlobalBlock. Fund the exact sum
    # once, before any allocations. These sizes are fixed for the process.
    memory = "src/re/game/text_53.cpp"
    change(memory, '#include "re.h"', '#include "re.h"\n#include "fw_hive_pressure.h"')
    change(memory, "    g_dat_869f6c = bt_malloc(size);", """    const int extra_bytes=fw_enemy::pools().extra_bytes();
    if (size<0 || size>0x7fffffff-extra_bytes) return 0;
    size+=extra_bytes;
    g_dat_869f6c = bt_malloc(size);""")
    for anchor, field in (
        ("sub_heap(&re::global<const char>(0x5ac4bc), 0xf4240", "instances"),
        ("sub_heap(&re::global<const char>(0x5ac4b0), 0x186a0", "messages"),
        ("spw_pool_create(&s_SPW_BrkPtsMem_005ac608, 0x7a120", "animation_events"),
        ("spw_pool_create(&s_SPW_ObjsMem_005ac638, 0xf7f490", "objects"),
        ("spw_pool_create(&s_SPW_DObjectMem_005ac5e8, 0xa7d8c0", "geometry"),
    ):
        change(memory, anchor + ");", anchor + " + fw_enemy::pools()." + field + ");")

    # Record the two distinct failure points in the regular game log.
    # Neither the animation clock nor the order of native callbacks changes.
    change(memory, "    g_event_heap = spw_pool_create(&s_SPW_BrkPtsMem_005ac608, 0x7a120 + fw_enemy::pools().animation_events);",
           """    g_event_heap = spw_pool_create(&s_SPW_BrkPtsMem_005ac608, 0x7a120 + fw_enemy::pools().animation_events);
    re::log("FW animation: event pool %d bytes", fw_enemy::stock_event_bytes+fw_enemy::pools().animation_events);""")
    tracks = "src/re/game/objects.cpp"
    objects = (root / tracks).read_text(encoding="utf-8")
    # Compile the actual native animation and slot-speed paths in the
    # Win32 fixture with the upstream allocators and list operations.
    def extract(address):
        start = objects.index("// FUNCTION: STTA 0x" + address + "\n")
        return objects[start:objects.index("\nRE_HOOK(0x" + address + ",", start)]
    (root / "fw_animation_extract.h").write_text(
        extract("540300") + "\n" + extract("5422a0") + "\n", encoding="utf-8")
    change("src/re/game/text_54.cpp", """    uint8_t* n = static_cast<uint8_t*>(heap_alloc(g_event_heap, 0x24));
    if (!n) return 0;""", """    uint8_t* n = static_cast<uint8_t*>(heap_alloc(g_event_heap, 0x24));
    if (!n) {
        static unsigned failures=0;
        if (++failures && (failures & (failures-1)) == 0)
            re::log("FW animation: missed registration count=%u slot=%d", failures, idx);
        return 0;
    }""")
    for size, name in (("0x18", "tree"), ("0x24", "track")):
        original = "if (auto* copy = static_cast<Node*>(heap_alloc(g_event_heap, " + size + "))) {"
        change(tracks, original, """auto* copy = static_cast<Node*>(heap_alloc(g_event_heap, """ + size + """));
                if (!copy) {
                    static unsigned failures=0;
                    if (++failures && (failures & (failures-1)) == 0)
                        re::log("FW animation: missed """ + name + """ event count=%u", failures);
                }
                if (copy) {""")

    cmake = root / "CMakeLists.txt"
    content = cmake.read_text(encoding="utf-8")
    if "fw_hive_pressure_tests" in content:
        raise RuntimeError("Hive-pressure test target is already registered")
    cmake.write_text(content + """
# Pure policy checks for the native campaign-wide hive baseline.
add_executable(fw_hive_pressure_tests fw_hive_pressure_tests.cpp)
target_include_directories(fw_hive_pressure_tests PRIVATE src/re/game)
""", encoding="utf-8")
