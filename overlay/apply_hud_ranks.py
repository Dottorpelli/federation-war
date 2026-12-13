"""Pinned v0.3.1 mission rank presentation patches.

Called by apply.py after its shared runtime include has been added. Gameplay
families, selection/status codes, and the original draw order stay native.
Only the portrait rank, rank tooltip, and existing world rank sprites change.
"""

from pathlib import Path
from typing import Callable


def apply_hud_ranks(root: Path, change: Callable[[str, str, str], None]) -> None:
    # Keep file existence failures local to this optional patch module; the main
    # apply script owns the exact-commit and clean-tree requirements.
    for name in ("text_4a.cpp", "text_w24_7.cpp", "text_49_w190.cpp"):
        if not (root / "src/re/game" / name).is_file():
            raise RuntimeError(f"Missing pinned mission HUD source: {name}")

    portrait = "src/re/game/text_4a.cpp"
    change(portrait, '#include "fw_career_runtime.h"',
           '#include "fw_career_runtime.h"\n#include "fw_rank_render.h"\n#include "fw_platoon_ui_rules.h"')
    # The original naked routine uses the actual 21 Soldier pointers at
    # platoon+0x1f4, not the live actor structures. Keep it byte-for-byte as the
    # disabled-extension fallback and retain its original RE_HOOK entry point.
    change(portrait,
           "__declspec(naked) void __cdecl slot_icons_submit_4abdb0(int surf, int panel) {",
           "__declspec(naked) void __cdecl fw_original_slot_icons_submit_4abdb0(int surf, int panel) {")
    hook = 'RE_HOOK(0x4abdb0, slot_icons_submit_4abdb0, "53 8b 5c 24 08 55");'
    change(portrait, hook, """// The mission strip is a separate renderer from the personnel thumbnails.
// Keep the native top-right anchor; the 10-pixel badge has a dedicated backing.
void __cdecl slot_icons_submit_4abdb0(int surf, int panel) {
    const int owner=global_5b7e90_field_94_4f0290();
    if(!surf||!panel||!owner) return;
    const int table=global_5b7ff0_get();
    if(!table) {
        fw_original_slot_icons_submit_4abdb0(surf,panel);
        return;
    }
    void* const view=reinterpret_cast<void*>(surf);
    const float inset=re::global<float>(0x55c358);
    fw031::RankStrip strip;
    for(int i=0;i<fw031::platoon::deployed_count;++i) {
        void* const soldier=at<void*>(owner,0x1f4+4*i);
        void* const node=at<void*>(panel,fw031::platoon_ui::mission_pointers_offset+4*i);
        if(!soldier||!node) continue;
        const int family=at<int>(soldier,0x54);
        if(family<0||family>=9) continue;
        void* picture=table_entry_4aeb50(reinterpret_cast<void*>(table),family);
        fw031::RankPicture rank_picture{};
        const int size=fw031::rank_size_for_portrait(
            10,at<int>(node,0x28),at<int>(node,0x2c));
        const bool custom=fw031::enabled()&&size>0&&
            fw031::load_rank_picture(view,soldier,picture,rank_picture,size,&strip);
        if(custom) picture=&rank_picture;
        if(!picture) continue;
        float x=static_cast<float>(at<int>(node,0x28))+
            at<float>(node,0x40)+at<float>(node,0x30)-
            static_cast<float>(at<int>(picture,0x14))-inset;
        float y=at<float>(node,0x44)+at<float>(node,0x34)+inset;
        if(custom) {
            const auto corner=fw031::rank_top_right(
                at<float>(node,0x40)+at<float>(node,0x30),
                at<float>(node,0x44)+at<float>(node,0x34),
                at<int>(node,0x28),size);
            x=corner.x;
            y=corner.y;
        }
        // 1.5 is the native vertex depth, not an image scaling factor.
        quad_submit_rect_53aeb0(view,picture,x,y,0x3fc00000u,0xffffffffu);
    }
}
""" + hook)

    tooltip = "src/re/game/text_w24_7.cpp"
    change(tooltip, '#include "re.h"',
           '#include "re.h"\n#include "fw_career_runtime.h"')
    tooltip_entry = ("// FUNCTION: STTA 0x4a73d0\n"
                     "__declspec(naked) int __cdecl fn_4a73d0() {")
    change(tooltip, tooltip_entry, """namespace {
const char* __cdecl fw_mission_rank_title(void* soldier) {
    if(!soldier) return "";
    return fw031::enabled()?fw031::title(soldier,true):
        locale_text_1a7(fw031::field<int>(soldier,0x54));
}
}  // namespace

""" + tooltip_entry)
    # ESI is the checked Soldier* from the same 21-slot roster. The first
    # push esi is still the following sprintf's soldier-name argument; only
    # the argument and target of this one cdecl rank lookup are changed.
    change(tooltip, """        mov edx, dword ptr [esi + 0x54]
        push esi
        push edx
        call dword ptr [locale_text_1a7]
        add esp, 0x4
        push eax
        lea eax, dword ptr [esp + 0xa0]""", """        mov edx, esi
        push esi
        push edx
        call fw_mission_rank_title
        add esp, 0x4
        push eax
        lea eax, dword ptr [esp + 0xa0]""")

    world = "src/re/game/text_49_w190.cpp"
    change(world, '#include "re.h"',
           '#include "re.h"\n#include "fw_rank_render.h"')
    world_entry = "// FUNCTION: STTA 0x495ea0\n"
    change(world, world_entry, """namespace {
// Native status 0..8 denotes a rank; 9..16 denotes equipment, actions, or
// casualties. Only substitute at the two existing rank-capable draw sites.
int __cdecl fw_world_rank_quad(void* overlay,int status,void* view,void* picture,
                              float x,float y,int depth,int color,const float* clip) {
    fw031::RankPicture rank_picture{};
    if(fw031::enabled()&&overlay&&picture&&status>=0&&status<=8) {
        const int id=at<int>(overlay,0x8);
        void* const platoon=re::orig<void* __cdecl()>(0x4f0290)();
        void* soldier=platoon?
            re::orig<void* __cdecl(void*,int)>(0x4b03a0)(platoon,id):nullptr;
        if(soldier&&at<int>(soldier,0x40)==id&&
           fw031::load_rank_picture(view,soldier,picture,rank_picture,16)) {
            // Retain the native horizontal center and lower edge so the
            // lieutenant frame, health bars, and screen clipping still align.
            x+=0.5f*static_cast<float>(at<int>(picture,0x14)-rank_picture.width);
            y+=static_cast<float>(at<int>(picture,0x18)-rank_picture.height);
            picture=&rank_picture;
        }
    }
    return re::orig<int __cdecl(void*,void*,float,float,int,int,const float*)>(0x53bc60)(
        view,picture,x,y,depth,color,clip);
}
}  // namespace

""" + world_entry)

    # At both calls the seven native arguments already occupy 0x1c bytes.
    # Original status [base+0x70] is now [esp+0x8c], and EBP has been restored
    # to the overlay object. Add two cdecl arguments and clean up 9*4 bytes.
    native_draw = """        mov eax, 0x53bc60
        call eax  // fn_53bc60
        add esp, 0x1c"""
    grade_draw = """        mov edx, dword ptr [esp + 0x8c]
        push edx
        push ebp
        call fw_world_rank_quad
        add esp, 0x24"""
    selected = """    L_49656f:
        fld dword ptr [esp + 0x10]
        fsub dword ptr ds:[0x0055c43c]
        lea ecx, [esi + 0x78]
        mov edx, dword ptr [esp + 0x70]
        push ecx
        push -1
        push 0x40000000
        push ecx
        mov eax, dword ptr [esi + edx*4 + 0x18]
        fstp dword ptr [esp]
        fld dword ptr [esp + 0x74]
        fsub dword ptr ds:[0x0055c728]
        push ecx
        fstp dword ptr [esp]
        push eax
        push edi
""" + native_draw
    change(world, selected, selected.replace(native_draw, grade_draw))
    leader = """    L_49667a:
        fld dword ptr [esp + 0x14]
        fsub dword ptr ds:[0x0055c43c]
        push -1
        push 0x40000000
        push ecx
        mov eax, dword ptr [esp + 0x80]
        fstp dword ptr [esp]
        fld dword ptr [esp + 0x74]
        fsub dword ptr ds:[0x0055c728]
        push ecx
        mov ecx, dword ptr [esi + eax*4 + 0x18]
        fstp dword ptr [esp]
        push ecx
        push edi
""" + native_draw
    change(world, leader, leader.replace(native_draw, grade_draw))

    here = Path(__file__).resolve().parent
    (root / "fw_hud_rank_density_tests.cpp").write_bytes((here / "test_hud_rank_density.cpp").read_bytes())
    cmake = root / "CMakeLists.txt"
    text = cmake.read_text(encoding="utf-8")
    if "fw_hud_rank_density_tests" in text:
        raise RuntimeError("Rank density tests already installed")
    cmake.write_text(text + """
# Higher source density retains the accepted insignia and logical portrait bounds.
add_executable(fw_hud_rank_density_tests fw_hud_rank_density_tests.cpp)
target_include_directories(fw_hud_rank_density_tests PRIVATE src/re/game)
target_compile_features(fw_hud_rank_density_tests PRIVATE cxx_std_20)
if(MSVC)
    target_compile_options(fw_hud_rank_density_tests PRIVATE /W4 /WX)
endif()
""", encoding="utf-8", newline="\n")
