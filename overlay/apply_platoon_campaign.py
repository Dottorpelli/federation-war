"""Override only the deployment fields in persistent native mission copies."""
from pathlib import Path
from typing import Callable
from apply_hud_scale import _function


def apply_platoon_campaign(root: Path, change: Callable[[str, str, str], None]) -> None:
    root = Path(root)
    here = Path(__file__).resolve().parent
    for name in ("fw_platoon_campaign_rules.h", "fw_platoon_campaign.h",
                 "fw_platoon_story_rules.h", "fw_platoon_story.h"):
        (root / "src/re/game" / name).write_text((here / name).read_text(encoding="utf-8"),
                                                encoding="utf-8", newline="\n")
    path = "src/re/game/small.cpp"
    change(path, '#include "re.h"', '#include "re.h"\n#include "fw_platoon_campaign.h"')
    change("src/re/game/text_w23_5.cpp", '#include "re.h"',
           '#include "re.h"\n#include "fw_platoon_story.h"')

    def mission_entry(code: str) -> str:
        old = '    return &re::global<uint8_t>(0x596478 + i * 200);'
        if code.count(old) != 1:
            raise RuntimeError("Platoon campaign: mission table entry anchor differs")
        return code.replace(old, '''    void* const native_record = &re::global<uint8_t>(0x596478 + i * 200);
    if (i < 0 || i >= 25) return native_record;
    const char* const name = at<const char*>(native_record, 4);
    return fw031::platoon_campaign::mission_config(i, native_record, name);''')
    _function(root, path, "4f03c0", mission_entry, change)

    target = "fw_platoon_campaign_tests"
    (root / (target + ".cpp")).write_text((here / "test_platoon_campaign.cpp").read_text(encoding="utf-8"),
                                          encoding="utf-8", newline="\n")
    with (root / "CMakeLists.txt").open("a", encoding="utf-8") as file:
        file.write(f"\nadd_executable({target} {target}.cpp)\n"
                   f"target_include_directories({target} PRIVATE src/re/game)\n")
