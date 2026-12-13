"""Keep the native path search's finite node-pool failure recoverable.

No graph, cost, heuristic, route ordering, capacity or successful path changes.
The focused test extracts the real search and its list/pool helpers. Its legacy
comparison traps a checked null access before dereferencing invalid memory.
"""
from pathlib import Path
from typing import Callable


def _function(root: Path, file: str, address: str) -> str:
    text = (root / "src/re/game" / file).read_text(encoding="utf-8")
    begin = f"// FUNCTION: STTA 0x{address}\n"
    end = f"\nRE_HOOK(0x{address},"
    if text.count(begin) != 1 or text.count(end) != 1:
        raise RuntimeError(f"Crowd pathfinding: ambiguous function {address}")
    return text[text.index(begin):text.index(end)]


def _replace_once(text: str, old: str, new: str) -> str:
    if text.count(old) != 1:
        raise RuntimeError(f"Crowd pathfinding: changed search anchor {old!r}")
    return text.replace(old, new, 1)


def _inline_walk(code: str, *reads: tuple[str, ...]) -> str:
    # These are the exact upstream list.h read operations used by list.cpp.
    # Skip indirect calls in the hot loops. Preserve the order of every
    # float comparison and leave all list mutations under native control.
    for operation, *args in reads:
        old = f"list_{operation}({', '.join(args)})"
        nodes = ", ".join(f"fw_path_link({arg})" for arg in args)
        new = f"fw_path_token(re::list::{operation}({nodes}))"
        code = _replace_once(code, old, new)
    return code


def build_crowd_pathfinding_test(root: Path, legacy: str, original_queue: str) -> None:
    here = Path(__file__).resolve().parent
    native = (root / "src/re/game/text_48.cpp").read_text(encoding="utf-8")
    start = "void* pop_first(void* p, int offset) {"
    if native.count(start) != 1:
        raise RuntimeError("Crowd pathfinding: native pool helper changed")
    begin = native.index(start)
    helpers = [native[begin:native.index("\n}\n", begin) + 2]]
    functions = [
        ("text_48.cpp", "48b190"),
        ("text_48.cpp", "48b2c0"),
        ("text_48.cpp", "48aec0"),
        ("small.cpp", "48b1c0"),
        ("small.cpp", "48b2f0"),
        ("small.cpp", "48b310"),
        ("small.cpp", "48aef0"),
        ("text_48.cpp", "48b250"),
        ("text_48.cpp", "48b1e0"),
        ("text_48.cpp", "48af10"),
        ("text_48.cpp", "48b320"),
        ("text_48.cpp", "48ae30"),
    ]
    helpers.extend(_function(root, file, address) for file, address in functions)
    current = _function(root, "text_48_w161.cpp", "48b3c0")
    if legacy.count("fn_48b3c0(") != 1 or current.count("fn_48b3c0(") != 1:
        raise RuntimeError("Crowd pathfinding: native entry signature changed")
    extracted = "// Generated from current production sources. Do not edit.\n"
    extracted += "\n\n".join(helpers)
    baseline = original_queue + "\n\n" + legacy.replace("fn_48b3c0(", "legacy_path_search(", 1)
    for symbol in ("sorted_insert_f20_48b250", "list_reinsert_by_f20_48b1e0"):
        baseline = baseline.replace(symbol + "(", "legacy_" + symbol + "(")
    extracted += "\n\n" + baseline
    extracted += "\n\n" + current.replace("fn_48b3c0(", "native_path_search(", 1) + "\n"
    (root / "fw_crowd_pathfinding_extract.h").write_text(
        extracted, encoding="utf-8", newline="\n")
    (root / "fw_crowd_pathfinding_tests.cpp").write_bytes(
        (here / "test_crowd_pathfinding.cpp").read_bytes())
    cmake = root / "CMakeLists.txt"
    text = cmake.read_text(encoding="utf-8")
    if "fw_crowd_pathfinding_tests" in text:
        raise RuntimeError("Crowd pathfinding tests already installed")
    cmake.write_text(text + """
# Native search-pool exhaustion, cleanup, generation tags and retry.
add_executable(fw_crowd_pathfinding_tests fw_crowd_pathfinding_tests.cpp)
target_include_directories(fw_crowd_pathfinding_tests PRIVATE src/re/game)
""", encoding="utf-8", newline="\n")


def apply_crowd_pathfinding(root: Path, change: Callable[[str, str, str], None]) -> None:
    root = Path(root)
    file = "src/re/game/text_48_w161.cpp"
    legacy = _function(root, "text_48_w161.cpp", "48b3c0")
    queue = "src/re/game/text_48.cpp"
    insert = _function(root, "text_48.cpp", "48b250")
    reorder = _function(root, "text_48.cpp", "48b1e0")
    change(queue, insert, _inline_walk(insert, ("last", "list"), ("first", "list"), ("next", "list", "n")))
    change(queue, reorder, _inline_walk(reorder, ("prev", "l", "node"), ("prev", "l", "n")))
    current = _inline_walk(legacy, ("first", "n"), ("next", "n", "it"))
    for src in (queue, file):
        change(src, '#include "re.h"', '''#include "re.h"
#include "list.h"
namespace {
inline re::list::Node* fw_path_link(void* p) { return static_cast<re::list::Node*>(p); }
inline void* fw_path_token(re::list::Node* n) { return n; }
}  // namespace
''')
    current = _replace_once(current, """    void* const n0 = list_pop_first_28_48b190(ctx);
    at<int>(n0, 0x18) = 0;""", """    void* const n0 = list_pop_first_28_48b190(ctx);
    if (!n0) {
        // ABWEICHUNG: an empty native search pool is a failed route, not a
        // null record. The existing caller already accepts no-path (zero).
        fw_crowd_path_pool_empty(ctx, 0);
        lists_merge_bump_48af10(ctx);
        x7_g_5b313c = nullptr;
        return 0;
    }
    at<int>(n0, 0x18) = 0;""")
    current = _replace_once(current, """                void* const m = list_pop_first_28_48b190(ctx);
                at<void*>(m, 0x14) = cur;""", """                void* const m = list_pop_first_28_48b190(ctx);
                if (!m) {
                    // ABWEICHUNG: cur was detached from the open list. Return
                    // it before the native merge recycles open/closed records
                    // and advances the generation used by graph-node tags.
                    fw_crowd_path_pool_empty(ctx, 1);
                    list_push_front_at28_48b2f0(ctx, cur);
                    lists_merge_bump_48af10(ctx);
                    x7_g_5b313c = nullptr;
                    return 0;
                }
                at<void*>(m, 0x14) = cur;""")
    change(file, legacy, current)
    change(file, '#include "re.h"', '''#include "re.h"

namespace {
void __cdecl fw_crowd_path_pool_empty(const void* context, int expanding) {
    // Same bounded sampling as the other crowd diagnostics: first four, then
    // powers of two. This counts failed searches, not visible enemies.
    static unsigned hits = 0;
    if (hits == 0xffffffffu) return;
    ++hits;
    if (hits > 4 && (hits & (hits - 1)) != 0) return;
    const auto* bytes = static_cast<const unsigned char*>(context);
    const unsigned capacity = *reinterpret_cast<const unsigned*>(bytes + 0x40);
    re::log("FW CROWD: path-search-pool-empty hits=%u capacity=%u phase=%s\\n",
            hits, capacity, expanding ? "expand" : "start");
}
}  // namespace
''')
    build_crowd_pathfinding_test(root, legacy, insert + "\n\n" + reorder)
