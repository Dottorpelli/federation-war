"""Final arsenal/dossier overlay. Runs after all legacy UI and career adapters."""
from pathlib import Path
from apply_hud_scale import _function

def apply_final_arsenal(root,change):
    here=Path(__file__).resolve().parent
    for name in ("fw_ammunition_damage.h","fw_dossier.h","fw_dossier_geometry.h","fw_dossier_text.h",
                 "fw_medal_tip.h","fw_dossier_ui.h"):
        (root/"src/re/game"/name).write_bytes((here/name).read_bytes())
    path="src/re/game/text_4a.cpp"
    change(path,'#include "fw_arsenal_save.h"',
           '#include "fw_arsenal_save.h"\n#include "fw_ammunition_damage.h"\n#include "fw_command.h"')
    # Scale the already-computed native negative HP/ARM packet once, before
    # damage, effects, and notification. Verify the selected roster child.
    anchor="        const float fw_before=at<float>(dst,0x84);"
    change(path,anchor,"""        const int fw_type=at<int>(src,0x1c);
        const auto fw_src_flags=at<uint32_t>(src,0x18),fw_dst_flags=at<uint32_t>(dst,0x18);
        if(fw031::ammunition_damage::compatible(fw_type,fw_src_flags,fw_dst_flags)) {
            void* controller=re::orig<void* __cdecl()>(0x4efff0)();
            void* owner=controller?at<void*>(controller,0x94):nullptr;
            if(fw031::arsenal::owns(owner,fw031::arsenal::Upgrade::ammunition)) {
                const auto lookup=re::orig<void* __cdecl(int)>(0x49ad60);
                for(int i=0;i<fw031::platoon::deployed_count;++i) {
                    const void* soldier=fw031::modules::soldier_at(owner,fw031::platoon::deployed_slot(i));
                    if(!fw031::ammunition_damage::loadout_match(owner,soldier,fw_type)) continue;
                    const void* actor=fw031::command::live_actor(soldier,lookup);
                    if(actor&&list_first(const_cast<uint8_t*>(static_cast<const uint8_t*>(actor))+0xd0)==src) {
                        fw031::ammunition_damage::apply(m.val_a,m.val_b,true,fw_type,fw_src_flags,fw_dst_flags);
                        break;
                    }
                }
            }
        }
"""+anchor)
    # Register the profile and medal hit areas after the native layout resolves.
    path="src/re/game/text_w24_11.cpp"
    change(path,'#include "fw_equipment_extensions_ui.h"',
           '#include "fw_equipment_extensions_ui.h"\n#include "fw_dossier_ui.h"')
    def callback(code):
        old="__declspec(naked) int __cdecl entry_2d_message_524800("
        if code.count(old)!=1: raise RuntimeError("Dossier callback anchor changed")
        code=code.replace(old,"__declspec(naked) int __cdecl fw_original_profile_524800(")
        at=code.index("RE_HOOK(")
        wrapper="""int __cdecl entry_2d_message_524800(void* self,int context,uint32_t message,void* data,void* extra) {
    if(fw031::dossier_ui::message(self,message,data)) return 0;
    void* panel=fw031::dossier_ui::panel_for(self);
    if(message==2) fw031::dossier_ui::close(panel);
    const int result=fw_original_profile_524800(self,context,message,data,extra);
    if(message==1) fw031::dossier_ui::prepare(fw031::dossier_ui::panel_for(self));
    return result;
}
"""
        return code[:at]+wrapper+code[at:]
    _function(root,path,"524800",callback,change)
    path="src/re/game/text_52.cpp"
    change(path,'#include "fw_career_runtime.h"',
           '#include "fw_career_runtime.h"\n#include "fw_dossier_ui.h"')
    # Retain the native campaign badge and all medal/header drawing.
    # The original stat loop remains the mandatory fallback if custom text
    # cannot be prepared; do not hide the stats merely because a panel exists.
    change(path,"    // Sieben Werte: Beschriftung, Wert (ganzzahlig), Abweichung zur Summe",
           """    if(fw031::dossier_ui::draw(view,p,font,u,sum)) return 0;
    // Sieben Werte: Beschriftung, Wert (ganzzahlig), Abweichung zur Summe""")
    (root/"fw_final_arsenal_tests.cpp").write_bytes((here/"test_final_arsenal.cpp").read_bytes())
    with (root/"CMakeLists.txt").open("a",encoding="utf-8") as out:
        out.write("\nadd_executable(fw_final_arsenal_tests fw_final_arsenal_tests.cpp)\n"
                  "target_include_directories(fw_final_arsenal_tests PRIVATE src/re/game)\n")
