"""Use the native stop-and-engage response for confirmed player ground moves."""
from pathlib import Path
import shutil


def _function(data, address):
    start = f"// FUNCTION: STTA 0x{address}\n"
    end = f"\nRE_HOOK(0x{address},"
    if data.count(start) != 1 or data.count(end) != 1:
        raise RuntimeError(f"Attack move: missing or repeated function {address}")
    return data[data.index(start):data.index(end)]


def apply_attack_move(root, change):
    root = Path(root)
    here = Path(__file__).resolve().parent
    game = root / "src/re/game"
    shutil.copyfile(here / "fw_attack_move.h", game / "fw_attack_move.h")
    motion = "src/re/game/text_47.cpp"
    click = "src/re/game/text_47_w181.cpp"
    tactical = "src/re/game/text_w24_9.cpp"
    queue = "src/re/game/text_49.cpp"
    response = "src/re/game/text_42_w161.cpp"
    for path in (motion, click, tactical, queue, response):
        change(path, '#include "re.h"', '#include "re.h"\n#include "fw_attack_move.h"')

    # Short ground click, including the native near-position shortcut.
    # Do not tag clicks on objects, attack targets or the alternate control path.
    change(click, """                    send_125_49ab80(0x266, reinterpret_cast<int>(pos), 0);""",
           """                    fw031::attack_move::Scope ground(at<int>(s, 0x50) == 0);
                    send_125_49ab80(0x266, reinterpret_cast<int>(pos), 0);""")
    change(click, """                fn_48f060(global_5b7ec4_get(), 0x266, reinterpret_cast<int>(s + 0xf8), 0, 0, 1, 0, 0);""",
           """                {
                    fw031::attack_move::Scope ground(at<int>(s, 0x50) == 0);
                    fn_48f060(global_5b7ec4_get(), 0x266, reinterpret_cast<int>(s + 0xf8), 0, 0, 1, 0, 0);
                }""")

    # Actual confirmation only. Leave preview updates and Bounce untouched.
    change(motion, """    if (mode == 1) {
        sub_47c8b0(p, 0x266, 1, 0);""", """    if (mode == 1) {
        {
            fw031::attack_move::Scope ground;
            sub_47c8b0(p, 0x266, 1, 0);
        }""")
    change(motion, """    sub_47c8b0(p, 0x266, 1, 0);
    return send_125_49ab80(0x283, 2, 0);""", """    {
        fw031::attack_move::Scope ground(at<int>(p, 0x50) == 0);
        sub_47c8b0(p, 0x266, 1, 0);
    }
    return send_125_49ab80(0x283, 2, 0);""")

    # Tactical map has a separate dispatch for ordinary and explicit Move.
    # Retain this caller's complete eight-word cdecl frame and native callee.
    decl = "auto* const fn_48f060 = re::orig<int __cdecl(int, int, int, int, int, int, int, int)>(0x48f060);"
    bridge = """int __cdecl fw_map_ground_move(int target, int msg, int point, int dir, int scale,
                                int propagate, int unused, int effect) {
    fw031::attack_move::Scope ground(msg == 0x266 && propagate != 0);
    return fn_48f060(target, msg, point, dir, scale, propagate, unused, effect);
}"""
    change(tactical, decl, decl + "\n" + bridge)
    call = """    L_4f6497:
        push 0x266
        call dword ptr [global_5b7ec4_get]
        push eax
        call dword ptr [fn_48f060]"""
    change(tactical, call, call.replace("call dword ptr [fn_48f060]", "call fw_map_ground_move"))

    # Track type 3 only at the queue's native append. Invalidate recycled
    # references at every allocation site and both removal sites.
    append = "    list_push_back(static_cast<uint8_t*>(a) + 8, reinterpret_cast<void*>(p));"
    change(queue, append, """    fw031::attack_move::moves.queued(a, reinterpret_cast<void*>(p), d[0]);
""" + append)
    front = "    list_push_front(static_cast<uint8_t*>(a) + 8, reinterpret_cast<void*>(p));"
    change(queue, front, "    fw031::attack_move::moves.forget(reinterpret_cast<void*>(p));\n" + front)
    insert = "    std::memcpy(static_cast<uint8_t*>(node) + 8, src, 0x30);"
    change(queue, insert, "    fw031::attack_move::moves.forget(node);\n" + insert)
    for address in ("49af40", "49afd0"):
        body = _function((root / queue).read_text(encoding="utf-8"), address)
        release = "input_dispatch(global_5b7ec4_get(), 0x129, reinterpret_cast<int>(n), 0);"
        if body.count(release) != 1:
            raise RuntimeError("Attack move: native release changed")
        indent = " " * (12 if address == "49af40" else 8)
        change(queue, body, body.replace(release, "fw031::attack_move::moves.forget(n);\n" + indent + release))

    # Preserve the selected stance. Normal uses the existing case 2 stop
    # decision at its usual detection range. Explicit modes keep their native
    # distance checks, stealth behavior and pursuit rules.
    change(response, "    switch (at<uint32_t>(p, 0x64) & 3) {", """    const uint32_t stance = at<uint32_t>(p, 0x64) & 3u;
    const bool marching = stance == 1 && ref && fw031::attack_move::moves.contains(owner, ptr_of(ref)) &&
                          at<int>(ptr_of(ref), 8) == 3 && !(at<uint8_t>(ptr_of(ref), 0x34) & 8);
    switch (marching ? 2u : stance) {""")
    # During ordinary movement, mere detection must not interrupt a
    # stride. Use the native range result and wait for a committed action.
    change(response, "            if (slot >= g_float_55c468) break;",
           """            if (marching ? !local : slot >= g_float_55c468) break;
            fw031::attack_move::MarchProbe fw_probe(marching ? p : nullptr);""")
    change(response, "if (r == 1 || (local != 0 && r != 4 && r != 3)) {",
           "if (r == 1 || (!marching && local != 0 && r != 4 && r != 3)) {")
    # 4241d0 starts the same animation before and after the readiness
    # check, even on a failed turn. Keep the native turn during the probe
    # and leave the single actual pose change on the success path.
    target = "src/re/game/text_42.cpp"
    change(target, '#include "re.h"', '#include "re.h"\n#include "fw_attack_move.h"')
    change(target, """    if (arg4) {
        start_move();
    } else if (at<int>(p, 0x3c) == 5) {""", """    if (arg4) {
        if (fw031::attack_move::MarchProbe::active(p))
            turn_toward_point_423eb0(p, q, goal, loc_f, loc_pos, loc_dir, nullptr, nullptr);
        else
            start_move();
    } else if (at<int>(p, 0x3c) == 5) {""")

    def get(path, address):
        return _function((root / path).read_text(encoding="utf-8"), address)

    fixture = [get(response, "429e90"), get(motion, "47dec0"), bridge]
    fixture.extend(["#if UINTPTR_MAX == UINT32_MAX", get(queue, "49ae70"), get(queue, "49b0c0"),
                    get(queue, "49afd0"), get(click, "47f4d0"), "#endif"])
    (root / "fw_attack_move_extract.h").write_text("\n\n".join(fixture) + "\n", encoding="utf-8", newline="\n")
    shutil.copyfile(here / "test_attack_move.cpp", root / "fw_attack_move_tests.cpp")
    with (root / "CMakeLists.txt").open("a", encoding="utf-8") as file:
        file.write("""
add_executable(fw_attack_move_tests fw_attack_move_tests.cpp)
target_include_directories(fw_attack_move_tests PRIVATE src/re/game)
target_compile_features(fw_attack_move_tests PRIVATE cxx_std_20)
if(MSVC)
    target_compile_options(fw_attack_move_tests PRIVATE /W4 /WX)
endif()
""")
