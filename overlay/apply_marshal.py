"""Sky Marshal Commendation. Keep career V3 and the 8 native awards intact."""
from pathlib import Path


def apply_marshal(root,change):
    here=Path(__file__).resolve().parent
    for name in ("fw_marshal.h","fw_marshal_save.h"):
        (root/"src/re/game"/name).write_bytes((here/name).read_bytes())
    (root/"test_marshal.h").write_bytes((here/"test_marshal.h").read_bytes())

    # 42df10 has resolved both direct and forwarded credits. The hit/miss
    # packets, XP transfers and non-bug destruction are not additional kills.
    packet="    return input_dispatch(at<int>(target, 0xcc), 0x235, loc, nullptr);"
    change("src/re/game/text_42.cpp",packet,"""    if(loc[4]&&fw031::enabled())
        fw031::platoon::record_bug_kill(d,loc[4],target,at<int>(target,0x10));
"""+packet)

    # Work on the actual survivor clone, after the native mission total has
    # been incremented. The source platoon is immutable until acceptance.
    change("src/re/game/text_51.cpp","    sub_51fad0(p);","""    sub_51fad0(p);
    if(fw031::enabled()&&at<int>(p,0x30)==1) {
        void* const fw_before=at<void*>(at<void*>(p,4),0x18);
        void* const fw_after=at<void*>(p,0x304);
        const auto* fw_level=at<const char*>(at<void*>(p,0x14),4);
        const unsigned fw_bugs=at<unsigned>(p,fw031::platoon::debrief_bugs_offset);
        if(fw031::marshal::settle(fw_after,
                at<void*>(fw_before,fw031::platoon::active_offset),
                at<void*>(fw_after,fw031::platoon::active_offset),
                fw_level,1,fw_bugs))
            re::log("FW command award: Sky Marshal Commendation");
    }""")
    source="src/re/game/text_4a.cpp"
    change(source,'#include "fw_service_save.h"',
           '#include "fw_service_save.h"\n#include "fw_marshal_save.h"')
    change(source,"    fw031::operation_native::start_new(pl);",
           "    fw031::marshal::start(pl);\n    fw031::operation_native::start_new(pl);")
    change(source,"        if(!fw031::service::finish_load(p,name)) {","""        if(!fw031::marshal::finish_load(p,name)) {
            re::log("FW command award: invalid platoon service record");
            obj_free_with_slots_4aee70(p);
            return nullptr;
        }
        if(!fw031::service::finish_load(p,name)) {""")
    anchor="    if(!fw031::service::prepare_save(reinterpret_cast<const void*>(pl),path)) {"
    change(source,anchor,"""    fw031::marshal::Saved fw_marshal_record;
    if(!fw031::marshal::prepare_save(reinterpret_cast<const void*>(pl),path,fw_marshal_record)) {
        re::log("FW command award: invalid record or backup failure, save aborted before overwrite");
        return 0;
    }
"""+anchor)
    end="    crt_fprintf(f, str_at(0x56d948));"
    change(source,end,r'''    crt_fprintf(f,"\n[FWSkyMarshalV1]\nVersion=1\nRecord=%08X,%08X\n",
        static_cast<unsigned>(fw_marshal_record.slot+1),fw_marshal_record.value);
'''+end)
