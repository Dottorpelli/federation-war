"""Opt-in pilot campaign hooks for the actual legacy frontend and mission loader.

Run last, after the cumulative career/equipment/save overlays. The ordinary
Classic path is untouched except for a bounded original successor lookup.
"""
from pathlib import Path
from typing import Callable
from apply_hud_scale import _function


def apply_operation_pilot(root: Path, change: Callable[[str,str,str],None]) -> None:
    def replace(code,old,new):
        if code.count(old)!=1:
            raise RuntimeError(f"Pilot native anchor differs: {old[:120]!r}")
        return code.replace(old,new,1)
    def patch(file,address,old,new):
        _function(root,"src/re/game/"+file,address,lambda code:replace(code,old,new),change)
    def include(file,extra=""):
        change("src/re/game/"+file,'#include "re.h"',
               '#include "re.h"\n#include "fw_operation_native.h"'+extra)

    include("small.cpp")
    patch("small.cpp","52b910",
          '    return std::strncpy(&re::global<char>(0x5bb1a8), s, 0x104);',
          '    (void)fw031::operation_native::active();\n'
          '    return std::strncpy(&re::global<char>(0x5bb1a8), s, 0x104);')

    include("text_4a.cpp")
    patch("text_4a.cpp","4af050",
          '    return pl;',
          '    fw031::operation_native::start_new(pl);\n    return pl;')
    patch("text_4a.cpp","4afa00",
          '    const char* const path = static_cast<const char*>(path_v);',
          '''    const char* const path = static_cast<const char*>(path_v);
    if (!fw031::operation_native::save_path_allowed(path))
        fw031::operation_native::stop_pilot("Pilot save destination is outside its isolated save directory or linked.");''')
    patch("text_4a.cpp","4af440",
          '    void* p=fw_original_load_4af440(name);',
          '''    void* p=fw_original_load_4af440(name);
    fw031::operation_native::check_loaded(p);''')

    include("text_4b.cpp")
    patch("text_4b.cpp","4b1700",
          '    char* dst = static_cast<char*>(p) + 0xd8;\n'
          '    const int idx = index_by_name_59647c_4f0380(dst);',
          '''    if (fw031::operation_native::advance_if_pilot(p)) return 0;
    char* dst = static_cast<char*>(p) + 0xd8;
    const int idx = index_by_name_59647c_4f0380(dst);
    if (idx < 0 || idx >= 24) return 0;''')

    include("text_52.cpp")
    patch("text_52.cpp","529300",
          '    uint8_t* const lst = at<uint8_t*>(ctx, 0x18);',
          '''    uint8_t* const lst = at<uint8_t*>(ctx, 0x18);
    if (!fw031::operation_native::allow_launch(lst)) return 0;''')

    # The original briefing draw uses a numeric index only to look up a
    # localized title (0x436 + index). Keep the index contract unchanged;
    # pass the existing third stack argument (name) to the title adapter.
    include("text_w23_4.cpp",'''
namespace {
const char* __cdecl fw_operation_briefing_title(int base,int native_index,const char* name) {
    if(const char* title=fw031::operation_native::display_title(name)) return title;
    return re::orig<const char* __cdecl(int,int)>(0x401740)(base,native_index);
}
}
''')
    patch("text_w23_4.cpp","5298f0",
          '''        call dword ptr [index_by_name_59647c_4f0380]
        push eax
        push 0x436
        call dword ptr [locale_get_string_offset]''',
          '''        call dword ptr [index_by_name_59647c_4f0380]
        push eax
        push 0x436
        call fw_operation_briefing_title''')

    include("text_w24_12.cpp",'''
namespace {
int __cdecl fw_operation_filter_debug(int native_flag) {
    return fw031::operation_native::active()?0:native_flag;
}
int __cdecl fw_operation_frontend_launch(const void* platoon) {
    return fw031::operation_native::allow_launch(platoon,true)?1:0;
}
}
''')
    # Both original debug-selection copies must remain Classic-only; they
    # otherwise overwrite a newly initialized / loaded pilot CurrentLevel.
    patch("text_w24_12.cpp","52abf0",
          '''        mov dword ptr [ebx + 0x18], eax
        call dword ptr [table_58cd38_get4]
        add esp, 0x8
        cmp eax, 0x1
        jnz L_52afe2''',
          '''        mov dword ptr [ebx + 0x18], eax
        call dword ptr [table_58cd38_get4]
        add esp, 0x8
        push eax
        call fw_operation_filter_debug
        add esp, 4
        cmp eax, 0x1
        jnz L_52afe2''')
    patch("text_w24_12.cpp","52abf0",
          '''        mov dword ptr [ebx + 0x18], eax
        call dword ptr [table_58cd38_get4]
        add esp, 0x8
        cmp eax, edi
        jnz L_52b137''',
          '''        mov dword ptr [ebx + 0x18], eax
        call dword ptr [table_58cd38_get4]
        add esp, 0x8
        push eax
        call fw_operation_filter_debug
        add esp, 4
        cmp eax, edi
        jnz L_52b137''')
    # At overview->briefing and actual mission launch, require the pilot's
    # combat identity. This also defeats the native debug forced-launch path.
    patch("text_w24_12.cpp","52abf0",
          '''    L_52b1bf:
        mov edx, dword ptr [ebx + 0x18]''',
          '''    L_52b1bf:
        push dword ptr [ebx + 0x18]
        call fw_operation_frontend_launch
        add esp, 4
        test eax, eax
        jz L_52b40a
        mov edx, dword ptr [ebx + 0x18]''')
    patch("text_w24_12.cpp","52abf0",
          '''    L_52b30e:
        call dword ptr [global_5bb1a8_addr]''',
          '''    L_52b30e:
        push dword ptr [ebx + 0x18]
        call fw_operation_frontend_launch
        add esp, 4
        test eax, eax
        jz L_52b40a
        call dword ptr [global_5bb1a8_addr]''')

    include("text_w24_9.cpp",'''
namespace {
void __cdecl fw_operation_verify_world_launch(const void* platoon) {
    if(!fw031::operation_native::allow_launch(platoon))
        fw031::operation_native::stop_pilot("Operation cannot be launched. No terminal or unregistered pilot record may enter the native world loader.");
    fw031::operation_native::trace_world_entry(platoon);
}
}
''')
    patch("text_w24_9.cpp","4edb00",
          '''        mov dword ptr ds:[0x5b7f24], eax
        call dword ptr [engine_noop]
        mov eax, dword ptr ds:[0x5b7f24]''',
          '''        mov dword ptr ds:[0x5b7f24], eax
        call dword ptr [engine_noop]
        push dword ptr ds:[0x5b7f24]
        call fw_operation_verify_world_launch
        add esp, 4
        mov eax, dword ptr ds:[0x5b7f24]''')

    # Actual native COMM wrappers use the owned record's original allowance,
    # not a name comparison with the Classic array or the medal-adjusted copy.
    # The earlier extracted native fixture retains the Classic adapter; the
    # new registry fixture separately exercises this explicit override.
    include("text_w24_6.cpp")
    change("src/re/game/text_w24_6.cpp",
           '''        fw031::equipment_extensions::commander_comm_level());
}
static int __cdecl fw_comm_medevac_try_consume''',
           '''        fw031::equipment_extensions::commander_comm_level(),
        fw031::operation_native::authored_medevac(global_5b7f28_addr()));
}
static int __cdecl fw_comm_medevac_try_consume''')
    change("src/re/game/text_w24_6.cpp",
           '''        fw031::equipment_extensions::commander_comm_level()) ? 1 : 0;
}''',
           '''        fw031::equipment_extensions::commander_comm_level(),
        fw031::operation_native::authored_medevac(global_5b7f28_addr())) ? 1 : 0;
}''')
