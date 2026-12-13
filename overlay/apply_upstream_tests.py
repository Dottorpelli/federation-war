"""Supply the extra FW dependencies to re-stta 0.3.2's six #3989 tests.

Run the functions extracted from the final DLL sources. Keep the upstream
assertions, loop limits and timeouts. The detailed FW tests additionally
exercise real list operations and the full cache selection policy.
"""


def apply_upstream_tests(change):
    def before_extract(test, code):
        inc = '#include "extract.h"'
        change(f"tests/crowd/crowd_{test}.cpp", inc, code + inc)

    before_extract("neighbour", """int rejected = 0;
void __cdecl fw_crowd_neighbour_limit(const void*) { ++rejected; }
""")
    change("tests/crowd/crowd_neighbour.cpp", "    CHECK(ctx[3] == 2);",
           "    CHECK(ctx[3] == 2);\n    CHECK(rejected == 2);")

    before_extract("path", """int exhaustion[2] = {};
void __cdecl fw_crowd_path_pool_empty(const void*, int stage) { ++exhaustion[stage]; }
// Route the inline reads through the original fixture's one-edge graph.
void* fw_path_link(void* p) { return p; }
void* fw_path_token(void* p) { return p; }
namespace re::list {
void* first(void* p) { return list_first(p); }
void* next(void* p, void* n) { return list_next(p, n); }
}  // namespace re::list
""")
    change("tests/crowd/crowd_path.cpp", "    return g_fail;",
           "    CHECK(exhaustion[0] == 1 && exhaustion[1] == 1);\n    return g_fail;")

    # A pending follow order owns its target at +0x1c. A different target
    # would exercise the child-order reassignment case instead of retry.
    change("tests/crowd/crowd_targets.cpp", "    g_p = t;",
           "    g_p = t;\n    at<void*>(node, 0x1c) = t;")

    path = "tests/crowd/crowd_lock.cpp"
    change(path, """auto list_is_empty_10015ff0() {
    return +[](uint32_t*) -> int { return g_free_list ? 0 : 1; };
}
auto list_first_10015fd0() {
    return +[](uint32_t*) -> uint32_t { return u32(g_cached); };
}""", """auto list_first_10015fd0() {
    return +[](uint32_t*) -> uint32_t { return g_free_list ? u32(g_cached) : 0u; };
}
auto list_next_10015ea0() {
    return +[](uint32_t, uint32_t*) -> uint32_t { return 0u; };
}
int g_vertex_buffer_count() { return 0; }
void fw_crowd_batch_event(const char*, unsigned&, uint32_t, uint32_t, int) {}
namespace fw::modern::raster {
void finish_batch(void*, void*, void* batch, void (*unlock)(void*)) { unlock(batch); }
}  // namespace fw::modern::raster""")
    # Give the cached candidate the actual model capacities, so the second
    # case exercises a busy compatible buffer rather than an undersized one.
    change(path, "    at<void*>(type, 0x3c) = owner;", """    at<void*>(type, 0x3c) = owner;
    at<uint32_t>(g_cached, 0xc) = 1000;
    at<uint32_t>(g_cached, 0x1c) = 3000;""")
