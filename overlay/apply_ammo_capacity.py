"""Increase native carried magazines without changing firing, reloads or saves.

Run after the equipment runtime overlay. Native armor and combat-harness mode
selection remain authoritative; one shared capacity query supplies deployment,
resupply and HUD denominators. No original data file is replaced or modified.
"""
from pathlib import Path
from typing import Callable


_POOL = """
// 0x23d gives a twin mount two magazines. 0x261 combines the allowances of
// two different equipped items when their first catalogue link is the same.
// Count that reserve once, and inspect only the owner's two native slots.
namespace {
struct FwAmmoPool {
    int kinds[2]{};
    float* clips[2]{};
    int count = 0;
    int mounted = 0;
    double rounds = 0.0;
    bool matched = false;
    bool twin = false;
};

FwAmmoPool fw_ammo_pool(void* owner, int requested, int ammo_id) {
    FwAmmoPool pool;
    if (!owner || !fw031::ammo_capacity::valid_type(ammo_id) || id_in_set_42e3b0(requested)) return pool;
    void* catalog = as_ptr(global_5b7b3c_get());
    if (!catalog) return pool;
    void* ammo_row = ptr_at(catalog, ammo_id * 0x9c);
    auto visit = [&](void* item) {
        if (!item || pool.count == 2) return;
        const int kind = at<int>(item, 0x1c);
        if (!fw031::ammo_capacity::valid_type(kind) || id_in_set_42e3b0(kind) ||
            !fw031::ammo_capacity::finite_carried_ammo(at<uint32_t>(catalog, kind * 0x9c + 0x94),
                at<uint32_t>(ammo_row, 0x94), at<float>(ammo_row, 0x58)) ||
            first_of_list_i_49b550(kind) != ammo_id) return;
        if (kind == requested) pool.matched = true;
        pool.kinds[pool.count++] = kind;
        void* clip = list_first(ptr_at(item, 0xe0));
        if (clip && at<int>(clip, 0x1c) == ammo_id && at<float>(clip, 0x98) > 0.0f) {
            pool.clips[pool.mounted] = &at<float>(clip, 0x98);
            ++pool.mounted;
            pool.rounds += at<float>(clip, 0x98);
        }
    };
    void* slots = ptr_at(owner, 0xd0);
    for (void* n = list_first(slots); n && pool.count < 2; n = list_next(slots, n)) {
        if (at<int>(n, 0x1c) != 0xc2) {
            visit(n);
        } else if (at<int>(n, 0xcc)) {
            // Same two queries as entry_state_collect_42dc10.
            void* left = as_ptr(input_dispatch(at<int>(n, 0xcc), 0x427, nullptr, nullptr));
            void* right = as_ptr(input_dispatch(at<int>(n, 0xcc), 0x428, nullptr, nullptr));
            visit(left);
            if (right != left) visit(right);
            pool.twin = true;
        }
    }
    return pool;
}
}  // namespace
"""


_SETTLE = """
// 0x23d already supplied any affordable whole grants. Now settle only
// the remainder which the integer 0x261 result cannot express.
bool fw031::ammo_capacity::finish_resupply(const SupplyQuery& request, void* selected, float& balance) {
    if (!request.controller || !selected || !(balance > 0.f) ||
        at<void*>(request.controller, 0) != request.owner) return false;
    const auto pool = fw_ammo_pool(request.owner, request.kind, request.ammo);
    if (!pool.matched || !pool.count) return false;
    void* store = list_find_by_1c_42e010(request.owner, request.ammo);
    if (!store || at<int>(store, 0x68) < 0) return false;
    const bool paired = at<int>(selected, 0x1c) == 0xc2;
    if (paired && (!pool.twin || pool.count != 2 || !at<int>(selected, 0xcc))) return false;
    void* row = ptr_at(as_ptr(global_5b7b3c_get()), request.ammo * 0x9c);
    const float rate = at<float>(row, 0x30);
    const float size = at<float>(row, 0x58);
    int& reserve = at<int>(store, 0x68);
    int capacity = 0;
    for (int i = 0; i < pool.count; ++i)
        capacity += mode_value_42e260(request.controller, pool.kinds[i], at<int>(request.owner, 0x1c));
    const int occupied = carried(reserve, pool.mounted);
    if (occupied > capacity) return false; // Preserve older surplus saves without adding to them.
    bool changed = false;
    for (int i = 0; i < pool.mounted; ++i) {
        float& current = *pool.clips[i];
        if (!(current > 0.f && current < size)) continue;
        const double missing = (static_cast<double>(size) - current) / size;
        if (pay_fraction(balance, rate, paired, missing, request.opening)) {
            current = size;
            changed = true;
        }
    }
    // The usual grant always adds two for a twin. Buy the unmatched
    // magazine at half the native pair price, then let 0x244 load it.
    if (paired && capacity - occupied == 1 && pay_fraction(balance, rate, true, 1.0, request.opening)) {
        ++reserve;
        if (pool.mounted < 2)
            input_dispatch(at<int>(selected, 0xcc), 0x244, as_ptr(1), nullptr);
        changed = true;
    }
    return changed;
}
"""


def _apply_ammo_accounting(root: Path, change: Callable[[str, str, str], None]) -> None:
    source = "src/re/game/text_42.cpp"
    # 0x261 subtracts this count from the combined allowance before dividing
    # by two for a twin grant. Charge only for genuinely missing magazines.
    before = _function(root, "text_42.cpp", "42be30")
    if before.count("    return c;") != 1:
        raise RuntimeError("Ammo deficit count changed upstream")
    change(source, before, _POOL + before.replace("    return c;", """    const auto pool = fw_ammo_pool(as_ptr(*p), id, i);
    if (pool.matched) fw031::ammo_capacity::SupplyQuery::observe(as_ptr(*p), id, i, p);
    return pool.matched ? fw031::ammo_capacity::carried(c, pool.mounted) : c;"""))
    marker = "// FUNCTION: STTA 0x42dab0\n"
    change(source, marker, _SETTLE + marker)
    # The native ratio is also consumed by action availability. Keep the
    # original path for charges, devices and non-finite catalogue entries.
    anchor = "                acc = static_cast<float>(static_cast<double>(at<int>(it, 0x68)) *"
    change(source, anchor, """                const int ammo_id = at<int>(it, 0x1c);
                const auto pool = fw_ammo_pool(*a1, at<int>(b, 0x1c), ammo_id);
                if (pool.matched) {
                    int capacity = 0;
                    for (int i = 0; i < pool.count; ++i)
                        capacity += mode_value_42e260(a1, pool.kinds[i], at<int>(*a1, 0x1c));
                    const float rounds = at<float>(as_ptr(global_5b7b3c_get()), 0x58 + ammo_id * 0x9c);
                    return fw031::ammo_capacity::pool_fraction(at<int>(it, 0x68), at<float>(it, 0x98),
                        pool.rounds, capacity, rounds, pool.twin || acc > 0.0f);
                }
""" + anchor)
    supply = "src/re/game/text_46.cpp"
    change(supply, '#include "fw_equipment_runtime.h"',
           '#include "fw_equipment_runtime.h"\n#include "fw_ammo_capacity.h"')
    need = "                    const int need = input_dispatch(at<int>(elem(), 0xcc), 0x261, kind, 0);"
    change(supply, need, """                    fw031::ammo_capacity::SupplyQuery query(elem(), kind, slot, at<float>(p, 0x36c));
                    bool supplied = false;
""" + need)
    change(supply, """                                list_entry_set_flag8_496fb0(at<int>(elem(), 0x10));
                                dispatch_723_if_marked_4a7270();
                                at<float>(p, 0x36c) = at<float>(p, 0x36c) - static_cast<float>(cnt) * price;
                                if (at<int>(n, 0x1c) != 0xb9) last_id = at<int>(n, 0x10);
                            }
                        }
                    }""", """                                supplied = true;
                                at<float>(p, 0x36c) = at<float>(p, 0x36c) - static_cast<float>(cnt) * price;
                            }
                        }
                    }
                    if (fw031::ammo_capacity::finish_resupply(query, n, at<float>(p, 0x36c)) || supplied) {
                        list_entry_set_flag8_496fb0(at<int>(elem(), 0x10));
                        dispatch_723_if_marked_4a7270();
                        if (at<int>(n, 0x1c) != 0xb9) last_id = at<int>(n, 0x10);
                    }""")


def _function(root: Path, file: str, address: str) -> str:
    text = (root / "src/re/game" / file).read_text(encoding="utf-8")
    marker = f"// FUNCTION: STTA 0x{address}\n"
    if text.count(marker) != 1:
        raise RuntimeError(f"Ammo capacity: ambiguous function {file}:{address}")
    begin = text.index(marker)
    end = text.index(f"RE_HOOK(0x{address},", begin)
    return text[begin:end]


def _section(text: str, start: str, end: str) -> str:
    if text.count(start) != 1:
        raise RuntimeError(f"Ammo capacity native test: ambiguous section {start!r}")
    begin = text.index(start)
    return text[begin:text.index(end, begin)]


def build_ammo_native_test(root: Path, here: Path) -> None:
    """Use production functions and exact native grant/deficit instructions."""
    functions = [
        ("text_41.cpp", "41fae0"),
        ("text_42.cpp", "42e310"),
        ("text_42.cpp", "42e3b0"),
        ("text_42.cpp", "42e010"),
        ("text_42.cpp", "423880"),
        ("text_42.cpp", "4238d0"),
        ("text_49.cpp", "49b550"),
        ("text_42.cpp", "42be30"),
        ("text_42.cpp", "42e260"),
        ("text_49.cpp", "49b590"),
        ("text_42.cpp", "42bdc0"),
        ("text_42.cpp", "42dab0"),
        ("text_42.cpp", "42dc10"),
        ("text_42.cpp", "42e050"),
        ("text_46.cpp", "46b940"),
        ("text_46.cpp", "46cfd0"),
        ("text_46.cpp", "46d0d0"),
    ]
    bodies = []
    for file, address in functions:
        body = _function(root, file, address)
        if address == "42be30":
            body = _POOL + body
        if address == "42dab0":
            body = _SETTLE + body
        if address == "46b940":
            body = body.replace("g_float_one", "ammo_one")
        # Native files declare this engine endpoint with either pointer or int
        # arguments. The test binds both ABIs to one checked message double.
        body = body.replace("input_dispatch(", "test_input_dispatch(")
        if address == "49b550":
            body = body.replace("const int r = send_122_49ab00();",
                                "const int r = pointer(send_122_49ab00());")
        bodies.append(body)

    message = _function(root, "text_42_w201.cpp", "427ad0")
    grant = _section(message, "    L_4285b1:\n", "    L_4286e1:\n")
    deficit = _section(message, "    L_4289e0:\n", "    L_428aae:\n")
    direct = ("mode_value_42e260", "entry_count_by_id_42be30", "list_find_by_id_423880",
              "list_find_first_not_in_set_4238d0", "first_of_list_i_49b550",
              "list_find_by_1c_42e010", "list_has_entries_42e310")
    # These are actual extracted functions rather than the production file's
    # re::orig function-pointer aliases. Only call binding changes, not flow.
    for name in direct:
        grant = grant.replace(f"call dword ptr [{name}]", f"call {name}")
        deficit = deficit.replace(f"call dword ptr [{name}]", f"call {name}")
    scaffold = """
// Reproduce the original 0x50-byte scratch frame and saved-register offsets.
// The engine's generic message routing is the test boundary; both native
// ammunition branches, including dual/shared-ammo handling, remain exact.
__declspec(naked) int __cdecl native_ammo_grant(void*, int, unsigned, int, int) {
    __asm {
        sub esp, 0x50
        push ebx
        push ebp
        push esi
        push edi
        mov ebp, dword ptr [esp + 0x64]
        jmp L_4285b1
""" + grant + """
    }
}
__declspec(naked) int __cdecl native_ammo_deficit(void*, int, unsigned, int, int) {
    __asm {
        sub esp, 0x50
        push ebx
        push ebp
        push esi
        push edi
        mov ebp, dword ptr [esp + 0x64]
        jmp L_4289e0
""" + deficit + """
    }
}
"""
    generated = "// Generated from the current cumulative native overlay. Do not edit.\n"
    generated += "\n".join(bodies) + scaffold
    (root / "fw_ammo_capacity_native_extract.h").write_text(generated, encoding="utf-8", newline="\n")
    (root / "fw_ammo_capacity_native_tests.cpp").write_bytes((here / "test_ammo_capacity_native.cpp").read_bytes())


def apply_ammo_capacity(root: Path, change: Callable[[str, str, str], None]) -> None:
    here = Path(__file__).resolve().parent
    (root / "src/re/game/fw_ammo_capacity.h").write_bytes((here / "fw_ammo_capacity.h").read_bytes())
    old = _function(root, "text_42.cpp", "42e260")
    if old.count("if (t > 0) return t;") != 1 or old.count("if (t > 0) v = t;") != 1:
        raise RuntimeError("Ammo capacity: native mode selector changed upstream")
    new = """// FUNCTION: STTA 0x42e260
int __cdecl mode_value_42e260(void* p, int id, int c) {
    if (!p) return 0;
    const unsigned u = static_cast<unsigned>(id_class_41fae0(c));
    int mode = (u == 0 || u > 2) ? 1 : 2;
    if (at<uint8_t>(p, 0x2c) & 8) mode = 2;
    int v = mode * 5;
    if (id == 0xc2) {
        void* n = list_find_by_id_423880(as_ptr(at<int>(p, 0)), 0xc2, 1);
        if (!n) return 0;
        id = input_dispatch(at<int>(n, 0xcc), 0x426, nullptr, nullptr);
    }
    if (!fw031::ammo_capacity::valid_type(id)) return 0;
    auto* const catalog = static_cast<uint8_t*>(as_ptr(global_5b7b3c_get()));
    if (!catalog) return v;
    void* const row = catalog + id * 0x9c;
    const int configured = at<int>(row, mode == 1 ? 0x28 : 0x2c);
    if (configured > 0) v = configured; // Preserve native 5/10 defaults.

    // ABWEICHUNG: increase only finite carried Terran weapon ammunition.
    // Keep native armor/harness selection and dual-mount sharing unchanged.
    // This query is read-only: loading a save cannot multiply current stock.
    const uint32_t flags = at<uint32_t>(row, 0x94);
    if ((flags & 0x10028u) != 0x10008u) return v;
    const int ammo_type = first_of_list_i_49b550(id);
    if (!fw031::ammo_capacity::valid_type(ammo_type)) return v;
    void* const ammo = catalog + ammo_type * 0x9c;
    return fw031::ammo_capacity::carrying_allowance(
        v, flags, at<uint32_t>(ammo, 0x94), at<float>(ammo, 0x58));
}
"""
    change("src/re/game/text_42.cpp", old, new)
    change("src/re/game/text_42.cpp", '#include "re.h"',
           '#include "re.h"\n#include "fw_ammo_capacity.h"')
    _apply_ammo_accounting(root, change)
    (root / "fw_ammo_capacity_tests.cpp").write_bytes((here / "test_ammo_capacity.cpp").read_bytes())
    build_ammo_native_test(root, here)
    cmake = root / "CMakeLists.txt"
    text = cmake.read_text(encoding="utf-8")
    if "fw_ammo_capacity_tests" in text:
        raise RuntimeError("Ammo capacity tests already registered")
    cmake.write_text(text + """
# Carrying allowance, native armor/harness modes, grants, reloads, HUD and supply.
add_executable(fw_ammo_capacity_tests fw_ammo_capacity_tests.cpp)
target_include_directories(fw_ammo_capacity_tests PRIVATE src/re/game)
add_executable(fw_ammo_capacity_native_tests fw_ammo_capacity_native_tests.cpp)
target_include_directories(fw_ammo_capacity_native_tests PRIVATE src/re/game)
""", encoding="utf-8", newline="\n")
