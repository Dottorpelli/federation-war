"""Final arsenal/dossier overlay. Runs after all legacy UI and career adapters."""
from pathlib import Path
from apply_hud_scale import _function

def apply_final_arsenal(root,change):
    here=Path(__file__).resolve().parent
    for name in ("fw_ammunition_damage.h","fw_dossier.h","fw_dossier_geometry.h","fw_dossier_text.h",
                 "fw_medal_tip.h","fw_dossier_ui.h"):
        (root/"src/re/game"/name).write_bytes((here/name).read_bytes())
    # AF uses the same four timer arguments for targeted and ground shots.
    # Extend only its expiry, preserving native collision and victim selection.
    path="src/re/game/text_w24_3.cpp"
    change(path,'#include "switch_tables.h"', '#include "switch_tables.h"\n#include "fw_career_runtime.h"\n#include "fw_ammunition_damage.h"')
    timer='auto* const timer_ms_add_e0_537530 = re::orig<void* __cdecl(int, int, int*, int)>(0x537530);'
    change(path,timer,timer+"""
__declspec(noinline) void* __cdecl fw_af_timer(void* obj,int receiver,int ms,int* context,int flags) {
    const int type=obj?fw031::field<int>(obj,0x1c):-1;
    const int window=fw031::ammunition_damage::flight_window(type,ms,fw031::enabled());
    if(window!=ms) re::log("FW FLIGHT: type=%d native_ms=%d allowed_ms=%d",type,ms,window);
    return timer_ms_add_e0_537530(receiver,window,context,flags);
}
__declspec(noinline) void __cdecl fw_af_impact(void* state) {
    void* obj=fw031::field<void*>(state,0);
    if(!obj||!fw031::enabled()) return;
    const int type=fw031::field<int>(obj,0x1c);
    if(type>=86&&type<=88)
        re::log("FW FLIGHT: type=%d expired=%d candidates=%u",type,fw031::field<int>(state,0x24),
                fw031::field<unsigned>(obj,0xf4));
}
""")
    for label in ('L_45854b','L_45862a'):
        change(path,label+""":
        call dword ptr [timer_ms_add_e0_537530]
        mov dword ptr [esi + 0x28], eax
        mov eax, dword ptr [esi + 0x3c]
        add esp, 0x10""",label+""":
        push dword ptr [esi]
        call fw_af_timer
        mov dword ptr [esi + 0x28], eax
        mov eax, dword ptr [esi + 0x3c]
        add esp, 0x14""")
    anchor="""        xor edi, edi
        cmp dword ptr [ecx + 0xf4], ebx
        jbe L_457f9d"""
    change(path,anchor,"""        push esi
        call fw_af_impact
        add esp, 0x4
        mov ecx, dword ptr [esi]
"""+anchor)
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
    # The #154 fault at locale_get_string+0x4d occurred while testing a
    # non-null entry for empty text. Validate before reading the pointer.
    locale="src/re/game/locale.cpp"
    change(locale,"// Ohne Bereichsprüfung wie im Original. ABWEICHUNG:", "// FW: bounds-checked lookup. ABWEICHUNG:")
    change(locale,"    const char* s = locale_current()->lines[line];", """    const int language = locale_current_index();
    if (language < 0 || language >= kLocaleCount) return "";
    const auto* entry = locale_entry(language);
    if (!entry || !entry->lines || line < 0 || line >= entry->line_count) {
        static unsigned reported = 0;
        if (reported < 4) {
            ++reported;
            re::log("FW locale: skipped unavailable line %d\\n", line);
        }
        return "";
    }
    const char* s = entry->lines[line];""")
    change(locale,"    return locale_get_string(base + 1 + offset);", """    const long long line = static_cast<long long>(base) + 1 + offset;
    if (line < 0 || line > 0x7fffffffLL) return "";
    return locale_get_string(static_cast<int>(line));""")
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
    change(path,"    if (!u) return 0;", """    if (!u) {
        fw031::dossier_ui::draw(view,p,font,nullptr,nullptr);
        return 0;
    }""")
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
    from apply_medal_profile_tests import apply_reopen_tests
    apply_reopen_tests(root)
