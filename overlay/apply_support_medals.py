"""Veteran Honors III: eleven extra medals, three support tiers, role counters, native action speed and V3 saves."""
from pathlib import Path
from typing import Callable

def apply_support_medals(root:Path,change:Callable[[str,str,str],None])->None:
    here=Path(__file__).resolve().parent
    for name in ("fw_career_extra.h","fw_career_extra_runtime.h",
                 "fw_service_record.h","fw_service_save.h"):
        (root/"src/re/game"/name).write_text((here/name).read_text(encoding="utf-8"),
                                              encoding="utf-8",newline="\n")
    # Two proven native distance checks: rank + veteran medals, bounded to 65%.
    # The shared helper already authenticates owner, selected weapon, family.
    source="src/re/game/text_42.cpp"
    before="""// FUNCTION: STTA 0x424f70
__declspec(naked) int __cdecl unit_command_update_424f70"""
    wrap=r"""// FW decorated support: preserve the unmodified native healer and engineer
// rate helpers for all undecorated or non-roster actors. Use the actual original
// 0x4231c0 / 0x423120 routines before applying bounded extra throughput.
static int __cdecl fw_support_speed(void* state,fw031::extra::Role expected) {
    if(!fw031::enabled()||!state) return 0;
    auto* actor=at<uint8_t*>(state,0);
    if(!actor||fw031::extra::role(at<int>(actor,0x1c))!=expected) return 0;
    const int id=at<int>(actor,0x10);
    auto* soldier=static_cast<uint8_t*>(fw_active_slot(fw_active_platoon(),id));
    if(!soldier||fw031::extra::role(fw031::equipment::unit_type(soldier))!=expected) return 0;
    return fw031::extra::action_speed(
        fw031::equipment::read_word(soldier,fw031::extra::awards_offset),expected);
}
static int __cdecl fw_support_heal_ramp(void* state,void* target,float limit) {
    const int percentage=fw_support_speed(state,fw031::extra::Role::medic);
    if(!percentage||!target) return ramp_value_84_4231c0(state,target,limit);
    const float before=at<float>(target,0x84);
    const int result=ramp_value_84_4231c0(state,target,limit);
    const float native_after=at<float>(target,0x84);
    if(std::isfinite(before)&&std::isfinite(native_after)&&std::isfinite(limit))
        at<float>(target,0x84)=fw031::extra::accelerated_recovery(
            before,native_after,limit,percentage);
    return result;
}
static int __cdecl fw_support_repair_ramp(void* state,void* target,float limit) {
    const int percentage=fw_support_speed(state,fw031::extra::Role::engineer);
    if(!percentage||!target) return ramp_value_80_423120(state,target,limit);
    const float before=at<float>(target,0x80);
    const int result=ramp_value_80_423120(state,target,limit);
    const float native_after=at<float>(target,0x80);
    if(std::isfinite(before)&&std::isfinite(native_after)&&std::isfinite(limit))
        at<float>(target,0x80)=fw031::extra::accelerated_recovery(
            before,native_after,limit,percentage);
    return result;
}
"""
    change(source,before,wrap+"\n"+before)
    change(source,"        call ramp_value_84_4231c0\n","        call fw_support_heal_ramp\n")
    change(source,"        call ramp_value_80_423120\n","        call fw_support_repair_ramp\n")
    change(source,'#include "fw_career_runtime.h"',
           '#include "fw_career_runtime.h"\n#include <cmath>')
    source="src/re/game/text_4a.cpp"
    change(source,'#include "fw_career_runtime.h"',
           '#include "fw_career_runtime.h"\n#include "fw_career_extra_runtime.h"\n'
           '#include "fw_arsenal_save.h"\n#include "fw_service_save.h"')
    # The native damage function applies the recovery before dispatching its
    # damage/death notification. Query the original 0x234 maximum-stat block,
    # after authenticating the actor against the deployed player roster.
    change(source,"        float_pair_step_4a5660(dst, &m.val_a, 0);",
           """        const float fw_before=at<float>(dst,0x84);
        float_pair_step_4a5660(dst, &m.val_a, 0);
        const float fw_after=at<float>(dst,0x84);
        if(fw_after>0.f&&fw_after<fw_before) {
            void* controller=re::orig<void* __cdecl()>(0x4efff0)();
            void* owner=controller?at<void*>(controller,0x94):nullptr;
            const int id=at<int>(dst,0x10);
            if(owner&&id>0&&re::orig<void* __cdecl(int)>(0x49ad60)(id)==dst) {
                for(int i=0;i<fw031::platoon::deployed_count;++i) {
                    void* soldier=fw031::modules::soldier_at(owner,fw031::platoon::deployed_slot(i));
                    if(!soldier||at<int>(soldier,0x40)!=id) continue;
                    if(!fw031::equipment::trauma_used(soldier)&&
                       fw031::modules::equipped(owner,soldier,fw031::modules::Kind::trauma)) {
                        const int packet=input_dispatch(at<int>(dst,0xcc),0x234,0,0);
                        if(packet) {
                            const float maximum=at<float>(reinterpret_cast<void*>(static_cast<uintptr_t>(packet)),0xc);
                            const float recovered=fw031::modules::activate_trauma(owner,soldier,fw_before,fw_after,maximum);
                            if(recovered>fw_after) {
                                at<float>(dst,0x84)=recovered;
                                re::log("FW trauma: automatic recovery for unit %d",id);
                            }
                        }
                    }
                    break;
                }
            }
        }""")
    # Validate qualifications before the existing writable open.
    change(source,"    const void* const equipment_catalog = reinterpret_cast<const void*>(global_5b7b3c_get());",
           """    if(!fw031::arsenal::prepare_save(reinterpret_cast<const void*>(pl),path)) {
        re::log("FW arsenal: unsupported upgrade data or backup failure; save aborted before overwrite");
        return 0;
    }
    if(!fw031::modules::prepare_save(reinterpret_cast<const void*>(pl),path)) {
        re::log("FW modules: invalid loadout or backup failure; save aborted before overwrite");
        return 0;
    }
    if(!fw031::extra::validate_doctrine_roster(reinterpret_cast<const void*>(pl))) {
        re::log("FW doctrine: invalid qualification record, save aborted before overwrite");
        return 0;
    }
    if(!fw031::service::prepare_save(reinterpret_cast<const void*>(pl),path)) {
        re::log("FW service: invalid mission history or backup failure, save aborted before overwrite");
        return 0;
    }
    const void* const equipment_catalog = reinterpret_cast<const void*>(global_5b7b3c_get());""")
    # Preserve the old career V1 and V2 projection. V3 is a distinct section,
    # written inside the native save and never changes the legacy checksum.
    marker="    crt_fprintf(f, str_at(0x56d948));"
    addition=r"""    crt_fprintf(f,"\n[FWCareerV3]\nVersion=1\n");
    for(int i=0;i<fw031::platoon::total_count;++i) {
        auto* u=at<uint8_t*>(pl,fw031::platoon::slot_offset(i));
        fw031::extra::Saved data{};
        if(u && !(at<uint8_t>(u,0x44)&4)) {
            if(!fw031::extra::save_record(u,data)) {
                re::log("FW extra medal: invalid save record slot %d",i);
                return 0;
            }
        }
        crt_fprintf(f,"Unit%d=%08X,%08X\n",i,
            static_cast<unsigned>(data.awards),static_cast<unsigned>(data.progress));
    }
    crt_fprintf(f,"\n[FWDoctrineV1]\nVersion=1\n");
    for(int i=0;i<fw031::platoon::total_count;++i) {
        auto* u=at<uint8_t*>(pl,fw031::platoon::slot_offset(i));
        const auto w=u && !(at<uint8_t>(u,0x44)&4)?fw031::doctrine::word(u):0u;
        crt_fprintf(f,"Unit%d=%08X\n",i,static_cast<unsigned>(w));
    }
    crt_fprintf(f,"\n[FWServiceV1]\nVersion=1\n");
    for(int i=0;i<fw031::platoon::total_count;++i) {
        const auto* u=at<uint8_t*>(pl,fw031::platoon::slot_offset(i));
        crt_fprintf(f,"Unit%d=%08X\n",i,static_cast<unsigned>(fw031::service::saved_word(u)));
    }
    crt_fprintf(f,"\n[FWArsenalV1]\nVersion=3\nFlags=%u\n",
        static_cast<unsigned>(fw031::arsenal::flags(reinterpret_cast<const void*>(pl))));
    crt_fprintf(f,"\n[FWModulesV1]\nVersion=3\nFlags=%u\n",
        fw031::modules::flags(reinterpret_cast<const void*>(pl)));
    for(int i=0;i<fw031::platoon::total_count;++i) {
        const auto* u=at<uint8_t*>(pl,fw031::platoon::slot_offset(i));
        crt_fprintf(f,"Unit%d=%03X\n",i,fw031::modules::saved_word(u));
    }
"""
    change(source,marker,addition+marker)
    change(source,"    fw031::read_metadata(p,name);",
           """    fw031::read_metadata(p,name);
    if(p) {
        const bool extra_ok=fw031::extra::read_metadata(p,name);
        if(!extra_ok) re::log("FW extra medal: invalid or unavailable V3 metadata; no new awards restored");
        if(!fw031::arsenal::finish_load(p,name)) {
            re::log("FW arsenal: invalid upgrade metadata, refusing campaign load");
            obj_free_with_slots_4aee70(p);
            return nullptr;
        }
        if(!fw031::extra::read_doctrine_metadata(p,name,extra_ok)) {
            re::log("FW doctrine: invalid qualification metadata, refusing campaign load");
            obj_free_with_slots_4aee70(p);
            return nullptr;
        }
        if(!fw031::service::finish_load(p,name)) {
            re::log("FW service: invalid personal mission history, refusing campaign load");
            obj_free_with_slots_4aee70(p);
            return nullptr;
        }
    }""")
    (root/"fw_service_record_tests.cpp").write_bytes((here/"test_service_record.cpp").read_bytes())
    (root/"fw_extra_medals_tests.cpp").write_text(
        (here/"test_extra_medals.cpp").read_text(encoding="utf-8"),
        encoding="utf-8",newline="\n")
    (root/"fw_doctrine_tests.cpp").write_text(
        (here/"test_doctrine.cpp").read_text(encoding="utf-8"),
        encoding="utf-8",newline="\n")
    (root/"fw_arsenal_upgrade_tests.cpp").write_text(
        (here/"test_arsenal_upgrade.cpp").read_text(encoding="utf-8"),
        encoding="utf-8",newline="\n")
    (root/"fw_modules_tests.cpp").write_text(
        (here/"test_modules.cpp").read_text(encoding="utf-8"),
        encoding="utf-8",newline="\n")
    (root/"fw_command_tests.cpp").write_text(
        (here/"test_command.cpp").read_text(encoding="utf-8"),
        encoding="utf-8",newline="\n")
    with (root/"CMakeLists.txt").open("a",encoding="utf-8") as out:
        out.write("\nadd_executable(fw_service_record_tests fw_service_record_tests.cpp)\n"
                  "target_include_directories(fw_service_record_tests PRIVATE src/re/game)\n")
        out.write("\nadd_executable(fw_command_tests fw_command_tests.cpp)\n"
                  "target_include_directories(fw_command_tests PRIVATE src/re/game)\n")
        out.write("\nadd_executable(fw_modules_tests fw_modules_tests.cpp)\n"
                  "target_include_directories(fw_modules_tests PRIVATE src/re/game)\n")
        out.write("\nadd_executable(fw_arsenal_upgrade_tests fw_arsenal_upgrade_tests.cpp)\n"
                  "target_include_directories(fw_arsenal_upgrade_tests PRIVATE src/re/game)\n")
        out.write("\nadd_executable(fw_doctrine_tests fw_doctrine_tests.cpp)\n"
                  "target_include_directories(fw_doctrine_tests PRIVATE src/re/game)\n")
        out.write("\nadd_executable(fw_extra_medals_tests fw_extra_medals_tests.cpp)\n"
                  "target_include_directories(fw_extra_medals_tests PRIVATE src/re/game)\n")
