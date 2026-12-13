"""Extend the ammo drop's native search and pickup tests together."""
from pathlib import Path


def apply_supply_radius(root: Path, change) -> None:
    here = Path(__file__).resolve().parent
    game = "src/re/game/"
    (root / game / "fw_supply_radius.h").write_bytes((here / "fw_supply_radius.h").read_bytes())

    # 0x4979a5 creates the handler from catalog[kind]+0x98. Handler 0xbe
    # (0x46d730, ammo_drop.pow) is not the same thing as catalog kind 0xbe.
    # The existing guard covers both cell selection and the 0x497ac0 callback,
    # restoring the original field before the next simulation operation.
    change(game + "text_49.cpp", '#include "fw_reach.h"', '''#include "fw_reach.h"
#include "fw_supply_radius.h"
namespace {
const float& fw_supply_margin = re::global<const float>(0x55c718);
}''')
    change(game + "text_49.cpp",
           "    const fw031::reach::QueryRadius fw_radius(sight,fw_contact_radius(actor,sight));",
           """    // ABWEICHUNG: only ammo_drop.pow needs the larger pickup search.
    const unsigned kind = at<unsigned>(b, 0x1c);
    void* const catalog = at<void*>(a, 0xa0);
    const bool drop = catalog && kind < 214u && at<int>(catalog, static_cast<int>(kind) * 0x9c + 0x98) == 0xbe;
    const fw031::reach::QueryRadius fw_radius(sight, drop
        ? fw031::supply::pickup_radius(at<float>(b, 0xa4), fw_supply_margin)
        : fw_contact_radius(actor, sight), drop);""")

    # The drop only receives its candidate list once per grid update. Signal
    # contact on actual admission, not when a candidate merely shares a cell.
    before = """        const float r = at<float>(s, 0xa4) + g_float_55c718;
        const float d2 = dz * dz + dy * dy + dx * dx;
        in_range = 1;
        // FCOMPP, TEST AH,0x41: weiter nur bei r*r echt größer (NaN: nein).
        if (!(r * r > d2)) continue;"""
    after = """        const float r = fw031::supply::pickup_radius(at<float>(s, 0xa4), g_float_55c718);
        const float d2 = dz * dz + dy * dy + dx * dx;
        if (!(r * r > d2)) continue;
        in_range = 1;"""
    change(game + "text_46.cpp", '#include "fw_equipment_runtime.h"',
           '#include "fw_equipment_runtime.h"\n#include "fw_supply_radius.h"')
    change(game + "text_46.cpp", before, after)
    change(game + "text_46.cpp", "unter (s+0xa4 + 4.5)^2", "unter (2 * (s+0xa4 + 4.5))^2")

    # apply_ammo_capacity already extracted the native body. Keep that copy
    # (also used by Harness Mk II) and the production predicate identical.
    extract = "fw_ammo_capacity_native_extract.h"
    change(extract, before, after)
    change(extract, "// FUNCTION: STTA 0x46d0d0",
           '#include "fw_supply_radius.h"\n// FUNCTION: STTA 0x46d0d0')
    (root / "test_supply_radius.h").write_bytes((here / "test_supply_radius.h").read_bytes())
    change("fw_ammo_capacity_native_tests.cpp", "int main() {",
           '#include "test_supply_radius.h"\n\nint main() {\n    verify_supply_radius();')
