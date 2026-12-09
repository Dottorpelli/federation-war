"""Expand known campaign device caps after each fresh native interface read."""
from pathlib import Path
from typing import Callable

from apply_hud_scale import _function


def apply_equipment_campaign(root: Path, change: Callable[[str, str, str], None]) -> None:
    root = Path(root)
    here = Path(__file__).resolve().parent
    if not (root / "src/re/game/fw_platoon_campaign_rules.h").is_file():
        raise RuntimeError("Equipment campaign must follow the platoon campaign patch")

    path = "src/re/game/text_52.cpp"

    def loaded_limits(code: str) -> str:
        # The excluded/visitors sections must already have been read. Only this
        # final insertion point uses freshly reloaded native capacities.
        for section in ("58cb58", "58cb50", "58cb44", "58cb38", "58cb2c"):
            anchor = f"    ini_read_section(path, str(0x{section}),"
            if code.count(anchor) != 1:
                raise RuntimeError("Equipment campaign: native section read differs")
        old = '    bt_log(str(0x58cb0c), path);\n    return 1;'
        if code.count(old) != 1:
            raise RuntimeError("Equipment campaign: completed mission read anchor differs")
        return code.replace(old, '''    fw031::equipment_campaign::expand_loaded_limits(
        p, at<const char*>(a, 4), unit_type_index_by_name_49b890);
    bt_log(str(0x58cb0c), path);
    return 1;''')

    _function(root, path, "52b5d0", loaded_limits, change)
    change(path, '#include "re.h"', '#include "re.h"\n#include "fw_equipment_campaign.h"')

    for name in ("fw_equipment_campaign_rules.h", "fw_equipment_campaign.h"):
        (root / "src/re/game" / name).write_text(
            (here / name).read_text(encoding="utf-8"), encoding="utf-8", newline="\n")

    target = "fw_equipment_campaign_tests"
    (root / (target + ".cpp")).write_text(
        (here / "test_equipment_campaign.cpp").read_text(encoding="utf-8"),
        encoding="utf-8", newline="\n")
    with (root / "CMakeLists.txt").open("a", encoding="utf-8") as file:
        file.write(f"\nadd_executable({target} {target}.cpp)\n"
                   f"target_include_directories({target} PRIVATE src/re/game)\n")
