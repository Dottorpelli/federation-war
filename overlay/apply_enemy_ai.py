"""Refine autonomous bug contact choice in the two native search paths."""
from pathlib import Path


# Keep the original entry point for other native users (including 43d480).
# The expanded band is for valid troop contacts in these specific searches.
_RANGE = r"""
bool fw_ai_active(void* p) {
    if (!fw_enemy::ai::computer || !p) return false;
    void* o = at<void*>(p, 0x2c);
    return o && fw_enemy::ai::autonomous(fw_enemy::ai::computer, at<int>(o, 0x14),
        at<int>(o, 0x1c), fw_enemy::ai::Action::executing(p, at<int>(p, 0x38)), at<int>(p, 0x60),
        at<uint32_t>(p, 0x58), at<uint32_t>(p, 0x5c));
}

namespace {
bool fw_ai_troop(void* p, void* target) {
    return fw_enemy::ai::Search::matches(p) && fw_enemy::ai::infantry(at<int>(target, 0x1c))
           && at<int>(target, 0x14) != fw_enemy::ai::computer;
}

double fw_ai_cost(void* p, void* self, void* target, double d2, unsigned assigned) {
    const auto rank = fw_enemy::ai::score(d2, at<int>(self, 0x10), at<int>(target, 0x10), at<int>(p, 0x4c));
    return rank.cost * (1.0 + 0.25 * assigned);
}

int fw_ai_distance(void* a, void* b, double scale) {"""

_RANGE_END = r"""    if (scale > 1.0 && base > 0.0f && v > 0.0 && std::isfinite(v)) {
        const double limit = v * scale;
        return static_cast<double>(d2) <= limit * limit ? 1 : 0;
    }
    return (static_cast<double>(d2) > v * v) ? 0 : 1;
}
} // namespace

// FUNCTION: STTA 0x43d730
int __cdecl within_range_43d730(void* a, void* b) {
    return fw_ai_distance(a, b, 1.0);
}"""

_LOCK = r"""
namespace {
// Validate an existing lock using the same target visibility response as
// acquisition. Only retain an extra contact if it still passes hostility,
// target flags and the native exclusion query. Keep animation calls native.
double fw_ai_lock_scale(void* p, void* target, int excluded) {
    if (excluded || !fw_ai_active(p) || !fw_enemy::ai::infantry(at<int>(target, 0x1c)) ||
        (at<uint32_t>(target, 0x18) & 0x10040c8u)) return 1.0;
    void* o = at<void*>(p, 0x2c);
    const int side = at<int>(o, 0x14);
    if (side == at<int>(target, 0x14)) return 1.0;
    const int faction = input_dispatch(global_5b7ec4_get(), 0x123, as_ptr(side), nullptr);
    return faction && (at<uint32_t>(as_ptr(faction), 0x18) & at<uint32_t>(target, 0x14))
               ? fw_enemy::ai::pursuit : 1.0;
}

void* fw_ai_validate(void* a, int b, bool pursuing) {"""

_LOCK_END = r"""    return nullptr;
}
} // namespace

// FUNCTION: STTA 0x43d6b0
void* __cdecl dc_target_validate_43d6b0(void* a, int b) {
    return fw_ai_validate(a, b, false);
}"""


def _function(source, address):
    start = source.index("// FUNCTION: STTA 0x" + address + "\n")
    return source[start:source.index("\nRE_HOOK(0x" + address + ",", start)]


def _change_function(root, change, path, address, *edits):
    original = _function((root / path).read_text(encoding="utf-8"), address)
    updated = original
    for old, new, *count in edits:
        if updated.count(old) != (count[0] if count else 1):
            raise RuntimeError(f"{path} 0x{address}: unexpected anchor {old!r}")
        updated = updated.replace(old, new)
    change(path, original, updated)


def _apply_contact(root, change, logic, second):
    def edit(address, *edits):
        _change_function(root, change, logic, address, *edits)

    edit("43d730", ("*reinterpret_cast<float*>(static_cast<intptr_t>(r))", "*static_cast<float*>(as_ptr(r))"), ("// FUNCTION: STTA 0x43d730\nint __cdecl within_range_43d730(void* a, void* b) {", _RANGE),
         ("    return (static_cast<double>(d2) > v * v) ? 0 : 1;\n}", _RANGE_END))
    edit("43e5d0", ("within_range_43d730(at<void*>(a, 0x2c), b)",
         "fw_ai_distance(at<void*>(a, 0x2c), b, fw_ai_troop(a, b) ? fw_enemy::ai::contact : 1.0)"))
    edit("43d6b0", ("// FUNCTION: STTA 0x43d6b0\nvoid* __cdecl dc_target_validate_43d6b0(void* a, int b) {", _LOCK),
         ("if (input_dispatch_21c_43d690(ptr_to_int(a), t) != 1) {", """const int excluded = input_dispatch_21c_43d690(ptr_to_int(a), t);
                if (excluded != 1) {
                    const double scale = pursuing ? fw_ai_lock_scale(a, t, excluded) : 1.0;"""),
         ("within_range_43d730(at<void*>(a, 0x2c), t)", "fw_ai_distance(at<void*>(a, 0x2c), t, scale)"),
         ("    return nullptr;\n}", _LOCK_END))
    hold = ("dc_target_validate_43d6b0(p, 1)", "fw_ai_validate(p, 1, true)")
    for address, count in (("434f10", 1), ("4369f0", 3), ("4361e0", 3)):
        edit(address, (*hold, count))
    switch = "    switch (at<uint32_t>(q, 0xc)) {"
    edit("435240", (switch, "    fw_enemy::ai::Action fw_order(p, at<int>(q, 0xc));\n" + switch), (*hold, 3))

    # On a trooper 0x229 is Num Attackers, paired with 0x22a / 0x22b.
    # Preserve secondary targets and the priority callback's ordering.
    dist = "vec3_dist_sq_53c960(&at<float>(self, 0x20), &at<float>(cand, 0x20))"
    tier = ("if (cls <= 2) {", "if (fw_troop ? cls < fw_enemy::ai::attackers : cls <= 2) {")
    for address in ("435af0", "435a30"):
        edits = [tier]
        if address == "435af0":
            edits.append(("const double d = " + dist + ";", """void* const fw_controller = at<void*>(ctx, 0x18);
        const bool fw_troop = fw_ai_troop(fw_controller, cand);
        const double fw_raw = """ + dist + """;
        const double d = fw_troop
            ? fw_ai_cost(fw_controller, self, cand, fw_raw, cls) : fw_raw;"""))
        else:
            edits.append(("const float d = static_cast<float>(" + dist + ");",
                          "const float fw_raw = static_cast<float>(" + dist + ");"))
            edits.append(("    if (cls <= 2)", """    void* const fw_controller = at<void*>(ctx, 0x18);
    const bool fw_troop = fw_ai_troop(fw_controller, cand);
    const float d = fw_troop
        ? static_cast<float>(fw_ai_cost(fw_controller, self, cand, fw_raw,
              cls < fw_enemy::ai::attackers ? 0u : cls)) : fw_raw;
    if (cls <= 2)"""))
        edits.append(("    if (" + ("!" if address == "435a30" else "") + "candidate_valid_43e5d0(",
                      """    if (fw_enemy::ai::Search::matches(at<void*>(ctx, 0x18)) &&
        at<int>(self, 0x14) == at<int>(cand, 0x14)) return 1;
    if (""" + ("!" if address == "435a30" else "") + "candidate_valid_43e5d0("))
        edit(address, *reversed(edits))

    change(second, '#include "re.h"', '#include "re.h"\n#include "fw_enemy_ai.h"\n\nbool fw_ai_active(void* p);')
    radius = ("const float radius = search_radius(p, o);", """fw_enemy::ai::Search fw_query(p, fw_enabled);
        const float radius = fw_enemy::ai::Search::radius(p, search_radius(p, o));""")
    # Six assignments are a preference, not an exclusion. The native
    # secondary slot contains a candidate that already passed the same
    # range, visibility, faction and control checks. Only promote infantry
    # when no primary was available. Preserve scripted spray behavior.
    backup = """        if (fw_enabled && !ctx[0] && ctx[1] &&
            fw_enemy::ai::infantry(at<int>(as_ptr(ctx[1]), 0x1c))) ctx[0] = ctx[1];
"""
    _change_function(root, change, second, "435830", radius,
        ("    }\n    if (ctx[0] == 0) {", backup + "    }\n    if (ctx[0] == 0) {"),
        ("    const int old = field_dc_get_434d20(p);", """    const bool fw_enabled = fw_ai_active(p);
    const int old = field_dc_get_434d20(p);"""),
        ("    if (old) {", """    // 434c90 above already released the old assignment before ranking.
    if (old && !fw_enabled) {"""))
    _change_function(root, change, second, "436e90", radius,
        ("        ctx[2] = 0x5bb1a2bc;", """        ctx[2] = 0x5bb1a2bc;
        if (fw_enabled) ctx[3] = ctx[2]; // distance sentinel for the secondary slot"""),
        ("    if (field_dc_get_434d20(p) == 0) {", """    const bool fw_enabled = fw_ai_active(p);
    if (field_dc_get_434d20(p) == 0) {"""),
        ("""        if (ctx[0])
            replace_id_434cd0(p, at<int>(as_ptr(ctx[0]), 0x10));
        else""", backup + """        if (ctx[0]) {
            void* const fw_best = as_ptr(ctx[0]);
            replace_id_434cd0(p, at<int>(fw_best, 0x10));
            if (fw_enabled && fw_enemy::ai::infantry(at<int>(fw_best, 0x1c)))
                input_dispatch(at<int>(fw_best, 0xcc), 0x22a, nullptr, nullptr);
        } else"""),
        ("    if (!t) return;", """    if (!t) {
        if (fw_enabled && field_dc_get_434d20(p)) dispatch_22b_clear_dc_434c90(p);
        return;
    }"""))


_ADAPTER = r"""
namespace {
bool fw_ai_expired(void* unit, double expiry, float clock_stop) {
    const float age = at<float>(unit, 0x48);
    if (!(age > expiry)) return false;
    // Never hold a contact beyond the native clock's saturation point.
    return age >= clock_stop || !at<int>(unit, 0x4c) || at<int>(unit, 0x50) || !fw_ai_active(unit) ||
           age > fw_enemy::ai::memory(expiry);
}

bool fw_ai_continue(void* unit, int seconds) {
    const float age = at<float>(unit, 0x48);
    return static_cast<double>(seconds) > age ||
           (fw_ai_active(unit) && fw_enemy::ai::memory(seconds) > age);
}

bool fw_ai_score(void* self, void* candidate, int previous, fw_enemy::ai::Score& out) {
    if (!candidate || !fw_enemy::ai::infantry(at<int>(candidate, 0x1c))) return false;
    const int id = at<int>(candidate, 0x10);
    if (!id || at<int>(self, 0x14) == at<int>(candidate, 0x14)) return false;
    const double dx = static_cast<double>(at<float>(candidate, 0x20)) - at<float>(self, 0x20);
    const double dy = static_cast<double>(at<float>(candidate, 0x24)) - at<float>(self, 0x24);
    const double dz = static_cast<double>(at<float>(candidate, 0x28)) - at<float>(self, 0x28);
    const double d2 = dx * dx + dy * dy + (at<int>(self, 0x1c) == 19 ? 0.0 : dz * dz);
    if (!std::isfinite(d2)) return false;
    out = fw_enemy::ai::score(d2, at<int>(self, 0x10), id, previous);
    return true;
}

struct FwAiSearch {
    void* actor;
    int found;
    int flag;
    int previous;
    fw_enemy::ai::Score best;
    bool ranked;
};
static_assert(sizeof(void*) != 4 || (offsetof(FwAiSearch, found) == 4 && offsetof(FwAiSearch, flag) == 8));

// 0x4a6e40 stops only the current cell when the native callback returns -1.
// Retain that exit and every native check (including the Rhino's facing).
// A valid objective retains the original grid order, outside troop ranking.
int __cdecl fw_ai_pick_cell(void* self, void* candidate, void* data) {
    if (at<int>(self, 0x14) == at<int>(candidate, 0x14)) return 1;
    auto& ctx = *static_cast<FwAiSearch*>(data);
    void* p = ctx.actor;
    const int old_id = ctx.ranked ? at<int>(p, 0x4c) : 0;
    const int x = ctx.ranked ? at<int>(p, 0x3c) : 0;
    const int y = ctx.ranked ? at<int>(p, 0x40) : 0;
    const int z = ctx.ranked ? at<int>(p, 0x44) : 0;
    const int result = query_pick_in_front_43d1b0(self, candidate, data);
    if (result != -1) return result;
    fw_enemy::ai::Score next{};
    if (!fw_ai_score(self, candidate, ctx.previous, next)) {
        ctx.ranked = false;
    } else if (!ctx.ranked || next.better_than(ctx.best)) {
        ctx.best = next;
        ctx.ranked = true;
    } else {
        at<int>(p, 0x4c) = old_id;
        at<int>(p, 0x3c) = x;
        at<int>(p, 0x40) = y;
        at<int>(p, 0x44) = z;
    }
    return result;
}

// Start from an already accepted contact. Bound the additional work even
// when 1,000 active bugs share a small group of nearby troopers.
void* fw_ai_pick_neighbour(void* p, void* o, uint32_t first, void* accepted) {
    const int previous = at<int>(p, 0x4c);
    fw_enemy::ai::Score best{};
    if (!fw_ai_score(o, accepted, previous, best)) return accepted;
    unsigned checks = 0;
    const uint32_t count = at<uint32_t>(o, 0xf4);
    for (uint32_t j = first + 1; j < count && j - first <= fw_enemy::ai::lookahead; ++j) {
        void* other = at<void**>(o, 0xf0)[j];
        fw_enemy::ai::Score next{};
        if (!fw_ai_score(o, other, previous, next) || !next.better_than(best)) continue;
        if (candidate_valid_43e5d0(p, other, 1)) {
            accepted = other;
            best = next;
        }
        if (++checks >= fw_enemy::ai::extra_checks) break;
    }
    return accepted;
}
}  // namespace
"""


def apply_enemy_ai(root, change):
    root = Path(root)
    here = Path(__file__).resolve().parent
    destination = root / "src/re/game"
    (destination / "fw_enemy_ai.h").write_bytes((here / "fw_enemy_ai.h").read_bytes())
    mission = "src/re/game/text_4f.cpp"
    logic = "src/re/game/text_43.cpp"
    for src in (mission, logic):
        change(src, '#include "fw_hive_pressure.h"',
               '#include "fw_hive_pressure.h"\n#include "fw_enemy_ai.h"')
    comp = "        reinterpret_cast<uint8_t*>(static_cast<uintptr_t>(input_dispatch(global_5b7ec4_get(), 0x124, 0x56107c, 0)));"
    change(mission, comp, comp + r'''
    const bool fw_ai_enabled = fw_enemy::enabled() && fw_enemy::settings().ai;
    fw_enemy::ai::computer = fw_enemy::ai::faction(fw_ai_enabled, comp ? at(comp, 8) : 0,
        fw_enemy::mission_name(re::global<const char*>(0x5b7f2c)));
    if (fw_enemy::ai::computer)
        re::log("FW enemy AI: autonomous contacts, range x1.8, pursuit x2, prefer six attackers, shared fallback and grid retry");
''')

    second = "src/re/game/text_43_w151.cpp"
    _apply_contact(root, change, logic, second)
    marker = "// FUNCTION: STTA 0x43d090\n"
    change(logic, marker, _ADAPTER + marker)
    change(logic, """    struct Ctx {
        void* self;
        int found;
        int flag;
    } ctx = {p, 0, 0};""", """    const bool fw_active = fw_ai_active(p);
    fw_enemy::ai::Search fw_query(p, fw_active);
    FwAiSearch ctx{p, 0, 0, fw_active ? at<int>(p, 0x4c) : 0, {}, false};""")
    change(logic, "grid_visit_cells_4a6e40(reinterpret_cast<void*>(0x43d1b0), &ctx,",
           "void* const fw_visit = fw_active ? reinterpret_cast<void*>(fw_ai_pick_cell) : reinterpret_cast<void*>(0x43d1b0);\n"
           "        grid_visit_cells_4a6e40(fw_visit, &ctx,")
    change(logic, """        if (candidate_valid_43e5d0(p, e, 1)) {
            at<int>(p, 0x48) = 0;""", """        if (candidate_valid_43e5d0(p, e, 1)) {
            if (fw_active) e = fw_ai_pick_neighbour(p, o, i, e);
            at<int>(p, 0x48) = 0;""")
    _change_function(root, change, logic, "43d090",
        ("const float radius = query_radius_scaled_13c(p, o);",
         "const float radius = fw_enemy::ai::Search::radius(p, query_radius_scaled_13c(p, o));"),
        ("        return ctx.found;", """        if (ctx.found && ctx.ranked) at<int>(p, 0x50) = 0;
        return ctx.found;"""),
        ("        if (candidate_valid_43e5d0(p, e, 1)) {", """        if ((!fw_active || at<int>(o, 0x14) != at<int>(e, 0x14)) && candidate_valid_43e5d0(p, e, 1)) {"""),
        ("            at<int>(p, 0x48) = 0;", """            if (fw_ai_troop(p, e)) at<int>(p, 0x50) = 0;
            at<int>(p, 0x48) = 0;"""))
    # A packed or missing local list cannot suppress the grid query
    # indefinitely. A native request always runs and consumes no retry.
    _change_function(root, change, logic, "43d090",
        ("    if (at<uint32_t>(p, 0x58) & 0x80000) {",
         "    auto fw_grid = [&]() {"),
        ("    }\n    if (at<uint32_t>(o, 0xf4) == 0) return 0;", """    };
    if (at<uint32_t>(p, 0x58) & 0x80000) return fw_grid();
    auto fw_retry = [&]() {
        return fw_active && fw_enemy::ai::retry_grid(at<int>(o, 0x10)) ? fw_grid() : 0;
    };
    if (at<uint32_t>(o, 0xf4) == 0) return fw_retry();"""),
        ("    } while (i < at<uint32_t>(o, 0xf4));\n    return 0;",
         """    } while (i < at<uint32_t>(o, 0xf4));
    return fw_retry();"""))
    # Keep both the memory expiry and the follow-up order window in step.
    change(logic, "        if (at<float>(p, 0x48) > re::global<const float>(0x55c524)) {",
           "        if (fw_ai_expired(p, re::global<const float>(0x55c524), g_float_55c438)) {")
    change(logic, "                static_cast<double>(at<int>(e, 0x18)) > static_cast<double>(at<float>(c, 0x48)))",
           "                fw_ai_continue(c, at<int>(e, 0x18)))")
    source = (root / logic).read_text(encoding="utf-8")
    other = (root / second).read_text(encoding="utf-8")
    # Compile the actual patched code, radius lookups, both lock callbacks,
    # messages and movement decisions against fixture objects.
    extract = _function(source, "434c90") + "\n"
    for marker, address in ((_RANGE, "43d730"), (_LOCK, "43d6b0")):
        start = source.index(marker)
        extract += source[start:source.index("\nRE_HOOK(0x" + address + ",", start)] + "\n"
    for src, name in ((source, "query_radius_scaled_13c"), (other, "search_radius")):
        start = src.index("float " + name + "(void* p, void* o)")
        extract += src[start:src.index("\n}", start) + 2] + "\n"
    for symbol in ("43e5d0", "43d1b0", "435af0", "435a30", "434cd0"):
        extract += _function(source, symbol) + "\n"
    extract += _ADAPTER + _function(source, "43d090") + "\n"
    for symbol in ("435830", "436e90"):
        extract += _function(other, symbol) + "\n"
    (root / "fw_enemy_ai_extract.h").write_text(extract, encoding="utf-8", newline="\n")
    (root / "fw_enemy_ai_tests.cpp").write_bytes((here / "test_enemy_ai.cpp").read_bytes())
    with (root / "CMakeLists.txt").open("a", encoding="utf-8") as cmake:
        cmake.write("""
add_executable(fw_enemy_ai_tests fw_enemy_ai_tests.cpp)
target_include_directories(fw_enemy_ai_tests PRIVATE src/re/game)
if(MSVC)
    target_compile_options(fw_enemy_ai_tests PRIVATE /W4 /WX)
endif()
""")
