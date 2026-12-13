"""Apply the isolated career extension to the exact public re-stta 0.3.2 source."""
import subprocess, sys
from pathlib import Path
from apply_hud_ranks import apply_hud_ranks
from apply_hive_pressure import apply_hive_pressure
from apply_hud_scale import apply_hud_scale
from apply_frame_telemetry import apply_frame_telemetry
from apply_visual_texture import apply_visual_texture
from apply_visual_geometry import apply_visual_geometry
from apply_visual_terrain import apply_visual_terrain
from apply_visual_lighting import apply_visual_lighting
from apply_contact_shadows import apply_contact_shadows
from apply_hud_detail import apply_hud_detail
from apply_hud_text import apply_hud_text
from apply_platoon_core import apply_platoon_core
from apply_platoon_campaign import apply_platoon_campaign
from apply_operation_pilot import apply_operation_pilot
from apply_platoon_formations import apply_platoon_formations
from apply_platoon_ui import apply_platoon_ui
from apply_platoon_debrief import apply_platoon_debrief
from apply_crowd_stability import apply_crowd_stability
from apply_equipment_core import apply_equipment_core
from apply_equipment_runtime import apply_equipment_runtime
from apply_equipment_campaign import apply_equipment_campaign
from apply_equipment_ui import apply_equipment_ui
from apply_briefing_selection import apply_briefing_selection
from apply_ammo_capacity import apply_ammo_capacity
from apply_mission_shortcuts import apply_mission_shortcuts
from apply_crowd_neighbour_tests import apply_crowd_neighbour_tests
from apply_crowd_render_tests import apply_crowd_render_tests
from apply_crowd_pathfinding import apply_crowd_pathfinding
from apply_career_equipment import apply_career_equipment
from apply_crowd_spawn import apply_crowd_spawn
from apply_upstream_tests import apply_upstream_tests
from apply_target_transfer import apply_target_transfer
from apply_ui_density import apply_ui_density
from apply_equipment_extensions import apply_equipment_extensions
from apply_harness_upgrade import apply_harness_upgrade
from apply_comm_support import apply_comm_support
from apply_equipment_extensions_ui import apply_equipment_extensions_ui
from apply_medal_profile_tests import apply_medal_profile_tests
from apply_support_medals import apply_support_medals
from apply_final_arsenal import apply_final_arsenal
root=Path(sys.argv[1]).resolve()
here=Path(__file__).resolve().parent
pin="4de6dc5cdf23a97ae2becd38c508d2681d1135b1"
if subprocess.check_output(["git","-C",str(root),"rev-parse","HEAD"],text=True).strip()!=pin:
    raise SystemExit("Require re-stta v0.3.2 exact commit")
if subprocess.check_output(["git","-C",str(root),"status","--porcelain"],text=True).strip():
    raise SystemExit("Require clean upstream")
def change(path, old, new):
    p=root/path
    s=p.read_text(encoding="utf-8")
    if s.count(old)!=1: raise RuntimeError(f"{path}: anchor {old[:100]!r} has {s.count(old)} matches")
    p.write_text(s.replace(old,new,1),encoding="utf-8",newline="\n")
def copy(src,dst):
    (root/dst).write_text((here/src).read_text(encoding="utf-8"),encoding="utf-8",newline="\n")
copy("fw_custom_mission.h","src/re/game/fw_custom_mission.h")
copy("fw_doctrine.h","src/re/game/fw_doctrine.h")
copy("fw_arsenal_upgrade.h","src/re/game/fw_arsenal_upgrade.h")
copy("fw_arsenal_save.h","src/re/game/fw_arsenal_save.h")
copy("fw_modules.h","src/re/game/fw_modules.h")
copy("fw_modules_save.h","src/re/game/fw_modules_save.h")
copy("fw_command.h","src/re/game/fw_command.h")
copy("fw_reach.h","src/re/game/fw_reach.h")
copy("fw_career_rules.h","src/re/game/fw_career_rules.h")
copy("fw_career_runtime.h","src/re/game/fw_career_runtime.h")
copy("fw_platoon_layout.h","src/re/game/fw_platoon_layout.h")
copy("fw_medal_render.h","src/re/game/fw_medal_render.h")
copy("fw_rank_render.h","src/re/game/fw_rank_render.h")
copy("fw_rank_layout.h","src/re/game/fw_rank_layout.h")
for f in ["text_4a.cpp","text_4b.cpp","text_42.cpp","text_51.cpp","text_52.cpp"]:
    change("src/re/game/"+f,'#include "re.h"','#include "re.h"\n#include "fw_career_runtime.h"\n#include "fw_arsenal_upgrade.h"')
apply_hud_ranks(root,change)
apply_hive_pressure(root,change)
from apply_enemy_ai import apply_enemy_ai
apply_enemy_ai(root,change)
apply_hud_scale(root,change)
apply_frame_telemetry(root,change)
apply_visual_texture(root,change)
apply_visual_geometry(root,change)
from apply_animation_tracks import apply_animation_tracks
apply_animation_tracks(root,change)
apply_visual_terrain(root,change)
apply_visual_lighting(root,change)
apply_contact_shadows(root,change)
apply_hud_detail(root,change)
apply_hud_text(root,change)
e="src/re/game/text_42.cpp"
change(e,'#include "fw_arsenal_upgrade.h"','#include "fw_arsenal_upgrade.h"\n#include "fw_command.h"\n#include "fw_reach.h"')
# Both native range gates are patched; no weapon attribute is overwritten.
change(e,"int __cdecl range_flag_update_4235f0(void* p1, const float* p2, int p3, int p4, int p5, int p6) {",
"""// ---- Career weapon engagement helpers (pinned legacy v0.3.2) ----
namespace {
void* fw_active_platoon() {
    // 0x4efff0 returns the mission controller base, as used by 0x4f0290.
    const auto get=re::orig<void* __cdecl()>(0x4efff0);
    void* controller=get();
    return controller?at<void*>(controller,0x94):nullptr;
}
void* fw_active_slot(void* platoon,int id) {
    if(!platoon||id<=0) return nullptr;
    for(int i=0;i<fw031::platoon::deployed_count;++i) {
        void* s=at<void*>(platoon,0x1f4+4*i);
        if(s && !(at<uint8_t>(s,0x44)&2) && at<int>(s,0x40)==id) return s;
    }
    return nullptr;
}
bool fw_eligible_weapon(void* weapon) {
    return weapon&&fw031::infantry_weapon_type(at<int>(weapon,0x1c));
}
int fw_range_kind(void* item) {
    const int kind=at<int>(item,0x1c);
    return kind==0xc2 ? input_dispatch(at<int>(item,0xcc),0x426,nullptr,nullptr) : kind;
}
bool fw_selected_item(void* actor,void* item) {
    void* selected=list_first(static_cast<uint8_t*>(actor)+0xd0);
    if(selected==item) return true;
    // 0xc2 copies the first child's stats but forwards each shot to
    // a child. Verify both ownership links and exact active child identity.
    if(!selected||at<int>(selected,0x1c)!=0xc2||at<void*>(selected,0xf8)!=actor||
       at<void*>(item,0xf8)!=selected) return false;
    const int mailbox=at<int>(selected,0xcc);
    const int child=reinterpret_cast<int>(item);
    return mailbox&&(input_dispatch(mailbox,0x427,nullptr,nullptr)==child||
                     input_dispatch(mailbox,0x428,nullptr,nullptr)==child);
}
float fw_range_with_command(void* platoon,void* soldier,void* weapon,float native,
                            const fw031::command::Bonus& command) {
    const int kind=fw_range_kind(weapon);
    const auto& rules=fw031::runtime().rules;
    const float previous=fw031::engagement_range(rules,at<int>(soldier,0x54),at<int>(soldier,0x7c),native,true,
        fw031::extra::fire_range_bonus(fw031::equipment::read_word(soldier,fw031::extra::awards_offset)),
        fw031::doctrine::fire_range(soldier,kind),fw031::arsenal::fire_range(platoon,soldier),
        command.range);
    const float effective=fw031::reach::extend(previous,kind,rules.enabled);
    if(effective>previous && fw031::reach::ranged(kind)) {
        static bool logged[201]{};
        if(!logged[kind]) {
            logged[kind]=true;
            re::log("FW REACH: type=%d base=%.3f career=%.3f effective=%.3f",kind,native,previous,effective);
        }
    }
    return effective;
}
float fw_range_for_owner(void* actor,void* weapon,float native) {
    if(!actor||!fw_eligible_weapon(weapon)||!(native>0.f)) return native;
    if(list_first(static_cast<uint8_t*>(actor)+0xd0)!=weapon) return native;
    const auto lookup=re::orig<void* __cdecl(int)>(0x49ad60);
    const int id=at<int>(actor,0x10);
    if(id<=0||lookup(id)!=actor) return native;
    void* platoon=fw_active_platoon();
    void* s=fw_active_slot(platoon,id);
    if(!s) return native;
    const auto resolved=fw031::command::resolved_lookup(id,actor,lookup);
    const auto command=fw031::command::for_actor(fw031::runtime().rules,platoon,s,actor,resolved);
    return fw_range_with_command(platoon,s,weapon,native,command);
}
struct FwAttackModifiers {float range,accuracy;};
FwAttackModifiers fw_attack_modifiers(void* weapon,void* hint,float native,float accuracy) {
    if(!fw_eligible_weapon(weapon)||!(native>0.f)) return {native,accuracy};
    void* platoon=fw_active_platoon();
    if(!platoon) return {native,accuracy};
    const auto lookup=re::orig<void* __cdecl(int)>(0x49ad60);
    auto evaluate=[&](void* soldier,void* actor,int id)->FwAttackModifiers {
        const auto resolved=fw031::command::resolved_lookup(id,actor,lookup);
        const auto command=fw031::command::for_actor(fw031::runtime().rules,platoon,soldier,actor,resolved);
        const int stabilization=fw031::command::live_actor(soldier,resolved)==actor?
            fw031::arsenal::stabilization_bonus(platoon,soldier,at<int>(weapon,0x1c)):0;
        return {fw_range_with_command(platoon,soldier,weapon,native,command),
                fw031::command::accuracy_input(accuracy,command.accuracy+stabilization)};
    };
    // Notification recipient is not necessarily the attacker. Only accept
    // exact selected-weapon pointer identity and an authenticated roster ID.
    if(hint) {
        const int id=at<int>(hint,0x10);
        void* s=fw_active_slot(platoon,id);
        if(s&&lookup(id)==hint&&fw_selected_item(hint,weapon))
            return evaluate(s,hint,id);
    }
    for(int i=0;i<fw031::platoon::deployed_count;++i) {
        void* s=at<void*>(platoon,0x1f4+4*i);
        if(!s||(at<uint8_t>(s,0x44)&2)) continue;
        const int id=at<int>(s,0x40);
        if(id<=0) continue;
        void* actor=lookup(id);
        if(actor&&at<int>(actor,0x10)==id&&fw_selected_item(actor,weapon))
            return evaluate(s,actor,id);
    }
    return {native,accuracy};
}
}  // namespace
// A contact can be rejected well before attack_check_flags. Obtain the
// current roster and selected item once per query, never per neighbour.
float fw_contact_radius(void* actor,float sight) {
    if(!actor||!(sight>0.f)||!fw031::reach::trooper(at<int>(actor,0x1c))||
       !fw031::runtime().rules.enabled) return sight;
    const int id=at<int>(actor,0x10);
    if(id<=0) return sight;
    void* platoon=fw_active_platoon();
    void* soldier=fw_active_slot(platoon,id);
    if(!soldier) return sight;
    const auto lookup=re::orig<void* __cdecl(int)>(0x49ad60);
    if(lookup(id)!=actor) return sight;
    void* item=list_first(static_cast<uint8_t*>(actor)+0xd0);
    if(!item||!fw031::reach::ranged(fw_range_kind(item))) return sight;
    const float base=at<float>(item,0x88);
    if(!(base>0.f)) return sight;
    const auto resolved=fw031::command::resolved_lookup(id,actor,lookup);
    const auto bonus=fw031::command::for_actor(fw031::runtime().rules,platoon,soldier,actor,resolved);
    return fw031::reach::contact(sight,fw_range_with_command(platoon,soldier,item,base,bonus));
}
int __cdecl range_flag_update_4235f0(void* p1, const float* p2, int p3, int p4, int p5, int p6) {""")
change(e,"        const float r = at<float>(n, 0x88);",
"        const float r = fw_range_for_owner(o,n,at<float>(n,0x88));")
change(e,"    if (p1 > at<float>(p3, 0x88)) flags = 4;",
"    const auto fw_mod=fw_attack_modifiers(p3,p15,at<float>(p3,0x88),p14);\n"
"    if (p1 > fw_mod.range) flags = 4;")
change(e,"    if (static_cast<int>(p14) + 0x28 < roll) {",
"    if (static_cast<int>(fw_mod.accuracy) + 0x28 < roll) {")
# Apply the same effective radius to nearby-cell collection and both target
# filters. Keep native masking, visibility factors, LOS and minimum distance.
change(e, "    int self_seen = 0;", """    int self_seen = 0;
    const float fw_sight=fw_contact_radius(unit_of_p(p),at<float>(unit_of_p(p),0x88));""")
change(e, "        const float range = at<float>(uu, 0x88);", "        const float range = fw_sight;")
change(e, "    auto self = [p]() { return static_cast<uint8_t*>(as_ptr(p[0])); };\n    float L[18] = {};",
"""    auto self = [p]() { return static_cast<uint8_t*>(as_ptr(p[0])); };
    const float fw_sight=fw_contact_radius(self(),at<float>(self(),0x88));
    float L[18] = {};""")
change(e,"        at<int>(&L[2], 0) = at<int>(s, 0x88);","        L[2] = fw_sight;")
change(e,"                             at<float>(first, 0x88));",
         "                             fw_range_for_owner(unit_of_p(p),first,at<float>(first,0x88)));")
grid="src/re/game/text_49.cpp"
change(grid,'#include "re.h"','''#include "re.h"
#include "fw_reach.h"
float fw_contact_radius(void* actor,float sight);
''')
change(grid,"    int local[4] = {b, c, reinterpret_cast<int>(out), 0};",
"""    int local[4] = {b, c, reinterpret_cast<int>(out), 0};
    auto* const actor=reinterpret_cast<void*>(b);
    auto& sight=at<float>(b,0x88);
    const fw031::reach::QueryRadius fw_radius(sight,fw_contact_radius(actor,sight));""")
a="src/re/game/text_4a.cpp"
change(a,"const char* __cdecl table_56cca8_by_threshold_4ae580(int x) {",
"""const char* __cdecl table_56cca8_by_threshold_4ae580(int x) {
    if(fw031::enabled()) return reinterpret_cast<const char*>(fw031::level_for(x));""")
change(a,"void* __cdecl table_56ccb8_by_key_4ae5d0(int x) {",
"""void* __cdecl table_56ccb8_by_key_4ae5d0(int x) {
    if(fw031::enabled() && x>=0 && x<9) return fw031::first_for(x);""")
change(a,"    return n < re::global<int>(0x56cfd8 + static_cast<uint32_t>(x) * 4) ? 1 : 0;",
"""    if(fw031::enabled() && x>=0 && x<9)
        return n<fw031::runtime().rules.limits[static_cast<std::size_t>(x)]?1:0;
    return n < re::global<int>(0x56cfd8 + static_cast<uint32_t>(x) * 4) ? 1 : 0;""")
# Optional section before native END; native checksum covers the whole file.
change(a,"    crt_fprintf(f, str_at(0x56d948));",
"""    bool fw_section=false;
    for(int i=0;i<fw031::platoon::total_count;++i) {
        auto* u=at<uint8_t*>(pl,0x164+4*i);
        if(!u || !u[0] || (at<uint8_t>(u,0x44)&4)) continue;
        const uint32_t w=fw031::word(u);
        if(!fw031::valid_word(w)) continue;
        if(!fw_section) { crt_fprintf(f,"[FWCareerV2]\\n"); fw_section=true; }
        crt_fprintf(f,"Unit%d=%08X\\n",i,static_cast<unsigned>(fw031::canonical_word(w)));
    }
    // Keep an explicit legacy projection so version selection can safely
    // restore the first ten awards and theatre history in earlier builds.
    fw_section=false;
    for(int i=0;i<fw031::platoon::total_count;++i) {
        auto* u=at<uint8_t*>(pl,0x164+4*i);
        if(!u || !u[0] || (at<uint8_t>(u,0x44)&4)) continue;
        const uint32_t w=fw031::word(u);
        if(!fw031::valid_word(w)) continue;
        if(!fw_section) { crt_fprintf(f,"[FWCareerV1]\\n"); fw_section=true; }
        crt_fprintf(f,"Unit%d=%08X\\n",i,static_cast<unsigned>(fw031::legacy_word(w)));
    }
    crt_fprintf(f, str_at(0x56d948));""")
# Wrap the existing exact naked loader; do not rewrite its assembly or its checksum.
change(a,"__declspec(naked) void* __cdecl fn_4af440(const char* /*name*/) {",
"__declspec(naked) void* __cdecl fw_original_load_4af440(const char* /*name*/) {")
change(a,'RE_HOOK(0x4af440, fn_4af440, "81 ec 70 07 00 00");',
"""void* __cdecl fn_4af440(const char* name) {
    void* p=fw_original_load_4af440(name);
    fw031::read_metadata(p,name);
    return p;
}
RE_HOOK(0x4af440, fn_4af440, "81 ec 70 07 00 00");""")
b="src/re/game/text_4b.cpp"
change(b,"    if (at(a, 0x4c) == -1 && at(a, 0x50) == -1) return -1;",
"""    if (at(a, 0x4c) == -1 && at(a, 0x50) == -1) {
        fw031::effective(a,out);
        return -1;
    }""")
change(b,"    return reinterpret_cast<int>(floats7_add_4b13e0(out, out, local));",
"""    const int result=reinterpret_cast<int>(floats7_add_4b13e0(out, out, local));
    fw031::effective(a,out);
    return result;""")
c="src/re/game/text_51.cpp"
# Capture the actual surviving deployment loadout BEFORE native promotion
# calls unit_reset_field4c_notify, which can reset the suit and weapons.
change(c,"        const int* t0 = table_56cca8_by_threshold_4ae580(at(u, 0x7c));",
         "        const auto fw_sortie_loadout=fw031::doctrine::loadout(u);\n"
         "        const int* t0 = table_56cca8_by_threshold_4ae580(at(u, 0x7c));")
change(c,"        const int a = *acc + 100;",
"        const int a = *acc + (fw031::enabled()?fw031::runtime().rules.mission_xp:100);")
change(c,"        if (at(u, 0xb4) == 2) at(u, 0xb4) = 1;",
"""        if (at(u, 0xb4) == 2) at(u, 0xb4) = 1;
        const int i=fw031::platoon::deployed_count-n;
        const auto section=fw031::platoon::section_strength(i,[&](int member_index) {
            const auto* member=at<uint8_t*>(base,fw031::platoon::active_offset+4*member_index);
            return member && !(member[0x44]&2);
        });
        fw031::settle_soldier(u,at<const char*>(at<uint8_t*>(p,0x14),4),acc[-1],section,fw_sortie_loadout,
                              fw031::platoon::debrief_endurance(p,i));""")
change(c,"    const char* t = locale_text_1a7(at<int>(b, 0x54));",
"    const char* t = fw031::enabled()?fw031::title(b,true):locale_text_1a7(at<int>(b, 0x54));")
change(c,"    if (au == bu) return au;",
"""    if(fw031::enabled() && !(at<uint8_t>(a,0x44)&2) && at<int>(p,0x2f8)<0) {
        std::string earned=fw031::newly_earned(fw031::word(a),fw031::word(b));
        if(earned.empty()) earned=fw031::doctrine::newly_qualified(fw031::doctrine::word(a),fw031::doctrine::word(b));
        if(!earned.empty()) {
            uint8_t* const g=layout_w181(0x58afac);
            const float yy=static_cast<float>(at<int>(g,0x10));
            const float xx=x87_add_int_w181(at<int>(g,0x14)/2+at<int>(g,0xc),off);
            string_draw_minus_scaled_width_5386e0(reinterpret_cast<void*>(view),global_5b1910_get(),
                reinterpret_cast<int>(earned.c_str()),xx,yy,0x3f800000,0xffff0000);
        }
    }
    if (au == bu && (!fw031::enabled() ||
        fw031::grade(fw031::runtime().rules,au,at<int>(a,0x7c))==fw031::grade(fw031::runtime().rules,bu,at<int>(b,0x7c)))) return au;""")
change(c,"    const char* const name = locale_text_1a7(bu);",
"    const char* const name = fw031::enabled()?fw031::title(b,false):locale_text_1a7(bu);")
d="src/re/game/text_52.cpp"
change(d,'#include "fw_career_runtime.h"','#include "fw_career_runtime.h"\n#include "fw_medal_render.h"\n#include "fw_rank_render.h"')
# Replace the rank picture at the shared personnel/strike-team thumbnail helper.
change(d,"    void* e = table_entry_4aeb50(tab, at<int>(reinterpret_cast<void*>(edi), 0x54));",
"""    void* e = table_entry_4aeb50(tab, at<int>(reinterpret_cast<void*>(edi), 0x54));
    fw031::RankPicture rank_pic{};
    const int rank_size=fw031::rank_size_for_portrait(12,at<int>(si,0x28),at<int>(si,0x2c));
    const bool custom_rank=fw031::load_rank_picture(p1,reinterpret_cast<void*>(edi),e,rank_pic,rank_size);
    if(custom_rank) e=&rank_pic;""")
change(d,"    quad_submit_rect_53aeb0(p1, e, static_cast<float>(x), static_cast<float>(y), 0x3fc00000, 0xffffffff);",
"""    if(custom_rank) {
        const auto corner=fw031::rank_top_right(at<float>(si,0x40)+at<float>(si,0x30),
            at<float>(si,0x44)+at<float>(si,0x34),at<int>(si,0x28),rank_pic.width);
        x=corner.x;
        y=corner.y;
    }
    quad_submit_rect_53aeb0(p1, e, static_cast<float>(x), static_cast<float>(y), 0x3fc00000, 0xffffffff);""")
change(d,"""    void* list = at<void*>(p1, 0x18);
    obj_set_flag4_4056e0(list_find_obj_by_10_405530(list, 0x79), 0);
    obj_set_flag4_4056e0(list_find_obj_by_10_405530(at<void*>(p1, 0x18), 0x7a), 0);
    if (at<int>(p1, 0x20) <= 0)
        at<int>(p1, 0x20) = 0;
    else
        obj_set_flag4_4056e0(list_find_obj_by_10_405530(at<void*>(p1, 0x18), 0x79), 1);
    if (at<int>(p1, 0x20) >= 8) at<int>(p1, 0x20) = 7;
    int* o = &at<int>(p1, 0x24);
    o[0] = o[1] = o[2] = -1;
    int r = -1;
    if (p2 != nullptr) {
        int i = at<int>(p1, 0x20);
        r = i;
        if (i < 8) {
            int cnt = 0;
            for (; i < 8; i++) {
                if (at<int>(p2, 0x98 + i * 4) == 1) {
                    if (cnt < 3) *o = i;
                    cnt++;
                    o++;
                }
            }
            r = 8;
            if (cnt > 3) r = obj_set_flag4_4056e0(list_find_obj_by_10_405530(at<void*>(p1, 0x18), 0x7a), 1);
        }
    }
    return r;""",
"""    // The native arrows add/subtract one at +0x20. Index earned awards
    // there, and leave the actual catalogue IDs in the three draw slots.
    const int limit=fw031::enabled()?fw031::medal_tip::count:fw031::medal_tip::original_count;
    int earned[fw031::medal_tip::count]{};
    int count=0;
    if(p2) {
        // The commendation leads the display. Preserve all historical IDs
        // and their relative order, including sparse and Classic lists.
        constexpr int highest=fw031::medal_tip::marshal_id;
        if(highest<limit&&fw031::award_at(p2,highest)) earned[count++]=highest;
        for(int id=0;id<limit&&id<highest;++id)
            if(fw031::award_at(p2,id)) earned[count++]=id;
    }
    const int last=count>3?count-3:0;
    int& first=at<int>(p1,0x20);
    if(first<0) first=0;
    if(first>last) first=last;
    for(int row=0;row<3;++row)
        at<int>(p1,0x24+4*row)=first+row<count?earned[first+row]:-1;
    void* list=at<void*>(p1,0x18);
    obj_set_flag4_4056e0(list_find_obj_by_10_405530(list,0x79),first>0?1:0);
    const int next=obj_set_flag4_4056e0(list_find_obj_by_10_405530(list,0x7a),first<last?1:0);
    return first<last?next:(p2?limit:-1);""")
change(d,"        if (v != -1) quad(row, table_entry_4aeb90(at<void*>(at<uint8_t*>(p, 4), 0x1c), v));",
"""        if(v>=0 && v<8) {
            void* native=table_entry_4aeb90(at<void*>(at<uint8_t*>(p,4),0x1c),v);
            // Historical medals are the original game atlas, always.
            // No custom asset lookup or replacement, even with career enabled.
            quad(row,native);
        }
        else if(v>=8 && v<8+static_cast<int>(fw031::medal_defaults.size()) && fw031::enabled()) {
            const float x=static_cast<float>(at<int>(row,0xc));
            const float y=static_cast<float>(at<int>(row,0x10));
            void* native=table_entry_4aeb90(at<void*>(at<uint8_t*>(p,4),0x1c),0);
            if(!fw031::draw_medal(view,native,v-8,x,y))
                string_draw_5386a0(view,font,fw031::medal_defaults[static_cast<std::size_t>(v-8)].abbr,
                    x,y,1.f,0xffffd080);
        }
        else if(v>=28 && v<28+static_cast<int>(fw031::extra::defaults.size()) && fw031::enabled()) {
            const float x=static_cast<float>(at<int>(row,0xc));
            const float y=static_cast<float>(at<int>(row,0x10));
            void* native=table_entry_4aeb90(at<void*>(at<uint8_t*>(p,4),0x1c),0);
            if(!fw031::draw_extra_medal(view,native,v-28,x,y))
                string_draw_5386a0(view,font,fw031::extra::defaults[static_cast<std::size_t>(v-28)].abbr,
                    x,y,1.f,0xffffd080);
        }
        else if(v==fw031::medal_tip::marshal_id && fw031::enabled()) {
            const float x=static_cast<float>(at<int>(row,0xc));
            const float y=static_cast<float>(at<int>(row,0x10));
            void* native=table_entry_4aeb90(at<void*>(at<uint8_t*>(p,4),0x1c),0);
            if(!fw031::draw_marshal_medal(view,native,x,y))
                string_draw_5386a0(view,font,"SMC",x,y,1.f,0xffffd080);
        }""")
change(d,"    head(0x58b514, locale_text_1b1(at<int>(u, 0x54)), 0xffcfe1ff);",
"""    const char* rank_name=fw031::enabled()?fw031::title(u,true):locale_text_1b1(at<int>(u,0x54));
    head(0x58b514,rank_name,0xffcfe1ff);
    if(fw031::enabled()) {
        auto* rank_row=layout_w194(0x58b514);
        const int free_width=at<int>(rank_row,0x14)-string_sum_table_1c_5384b0(font,rank_name);
        if(free_width>=14) {
            fw031::RankPicture rank_pic{};
            if(fw031::load_rank_picture(view,u,nullptr,rank_pic,12)) {
                quad_submit_53a900(view,&rank_pic,
                    static_cast<float>(at<int>(rank_row,0xc)+1),
                    static_cast<float>(at<int>(rank_row,0x10)),0x3f800000u,0xffffffffu);
            }
        }
    }""")
for name in ("fw_service_rules.h","fw_service.h","fw_service_layout.h","fw_service_render.h",
             "fw_service_atlas.h","fw_service_art.h"):
    copy(name,"src/re/game/"+name)
copy("test_service_layout.h","test_service_layout.h")
copy("test_service.cpp","fw_service_tests.cpp")
copy("test_career.cpp","fw_career_tests.cpp")
copy("test_medal_progression.h","test_medal_progression.h")
p=root/"CMakeLists.txt"
with p.open("a",encoding="utf-8") as f:
    f.write("\nadd_executable(fw_service_tests fw_service_tests.cpp)\ntarget_include_directories(fw_service_tests PRIVATE src/re/game)\n")
    f.write("\nadd_executable(fw_career_tests fw_career_tests.cpp)\ntarget_include_directories(fw_career_tests PRIVATE src/re/game)\n")
apply_platoon_core(root,change)
apply_platoon_campaign(root,change)
apply_platoon_formations(root,change)
apply_platoon_ui(root,change)
apply_platoon_debrief(root,change)
apply_crowd_stability(root,change)
apply_crowd_pathfinding(root,change)
apply_crowd_spawn(root,change)
apply_target_transfer(root,change)
apply_crowd_neighbour_tests(root,change)
apply_crowd_render_tests(root,change)
apply_equipment_core(root,change)
apply_equipment_runtime(root,change)
apply_equipment_campaign(root,change)
apply_equipment_ui(root,change)
apply_briefing_selection(root,change)
apply_ammo_capacity(root,change)
from apply_supply_radius import apply_supply_radius
apply_supply_radius(root,change)
apply_mission_shortcuts(root,change)
from apply_attack_move import apply_attack_move
apply_attack_move(root,change)
apply_career_equipment(root,change)
apply_ui_density(root,change)
apply_equipment_extensions(root,change)
apply_harness_upgrade(root,change)
apply_comm_support(root,change)
apply_equipment_extensions_ui(root,change)
apply_medal_profile_tests(root)
apply_support_medals(root,change)
from apply_engineer import apply_engineer
apply_engineer(root,change)
from apply_reach_tests import apply_reach_tests
apply_reach_tests(root,change)
apply_final_arsenal(root,change)
apply_operation_pilot(root,change)
from apply_marshal import apply_marshal
apply_marshal(root,change)
from modern.apply_modern import apply_modern
apply_modern(root,change)
from modern.apply_raster import apply_raster
apply_raster(root,change)
from apply_frontend_display import apply_frontend_display
apply_frontend_display(root,change)
from apply_menu_pointer import apply_menu_pointer
apply_menu_pointer(root,change)
from apply_stable_display import apply_stable_display
apply_stable_display(root,change)
apply_upstream_tests(change)
subprocess.run(["git","-C",str(root),"diff","--check"],check=True)
print("0.3.2 cumulative overlay with Fleet Commlink, Combat Harness Mk II and Sky Marshal Commendation (40 medals) applied")

