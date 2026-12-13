"""Native briefing/HUD/upgrades UI for the commander radio and Harness Mk II.

The radio's 214 token is confined to UI records. Every stock, picture, tooltip
and drop path intercepts it before any native catalog/cap/factory lookup.
Apply after the core radio, support, harness and all original UI overlays.
"""
from pathlib import Path
from apply_hud_scale import _function


def _replace(code, old, new, count=1):
    actual = code.count(old)
    if actual != count:
        raise RuntimeError(f"Equipment extensions UI anchor {old[:120]!r}: {actual}, expected {count}")
    return code.replace(old, new)


def _wrapper(code, name, interceptor):
    old = f"__declspec(naked) int __cdecl {name}("
    original = "fw_extensions_original_" + name
    code = _replace(code, old, f"__declspec(naked) int __cdecl {original}(")
    point = code.index("RE_HOOK(")
    wrapper = f"""int __cdecl {name}(void* self,int context,uint32_t message,void* data,void* extra) {{
    if(fw031::equipment_extensions_ui::{interceptor}(self,message,data)) return 0;
    return {original}(self,context,message,data,extra);
}}
"""
    return code[:point] + wrapper + code[point:]


def apply_equipment_extensions_ui(root, change):
    here = Path(__file__).resolve().parent
    name = "fw_equipment_extensions_ui.h"
    (root / "src/re/game" / name).write_text((here / name).read_text(encoding="utf-8"),
                                             encoding="utf-8", newline="\n")
    for source in ("text_4a.cpp", "text_52.cpp", "text_w24_11.cpp", "text_4a_w161.cpp",
                   "text_w24_7.cpp", "text_51_w161.cpp"):
        change("src/re/game/" + source, '#include "re.h"',
               '#include "re.h"\n#include "fw_equipment_extensions_ui.h"')

    icons = "src/re/game/text_4a.cpp"
    def icon_load(code):
        code = _replace(code, "heap_alloc_zero(re::global<int>(0x869f38), 0x3810)",
                        "heap_alloc_zero(re::global<int>(0x869f38), fw031::equipment_extensions_ui::icons_allocation_size)")
        return _replace(code, "    object_with_children_free_539ca0(root);\n    return t;",
                        "    object_with_children_free_539ca0(root);\n"
                        "    fw031::equipment_extensions_ui::load_icons(t, reinterpret_cast<void*>(display_get(1, nullptr, 0)));\n"
                        "    return t;")
    _function(root, icons, "4ae7e0", icon_load, change)
    _function(root, icons, "4aead0", lambda c: _replace(c,
        "    uint8_t* e = static_cast<uint8_t*>(base) + i * 0x34;",
        "    if(void* special = fw031::equipment_extensions_ui::extension_icon(base, i)) return special;\n"
        "    uint8_t* e = static_cast<uint8_t*>(base) + i * 0x34;"), change)

    prep = "src/re/game/text_52.cpp"
    def stock(code):
        code = _replace(code, "int __cdecl collect_entries_523cc0(",
                        "int __cdecl fw_native_collect_entries_523cc0(")
        point = code.index("RE_HOOK(")
        wrapper = """int __cdecl collect_entries_523cc0(uint8_t* caps,uint8_t* owner,uint8_t* soldier,int* out,int count,int skip) {
    if(count <= 0 || !out) return 0;
    int* records[5]{};
    int availability[5]{};
    int virtual_count=0;
    if(fw031::equipment_extensions::eligible(owner,soldier)) {
        records[virtual_count]=fw031::equipment_extensions_ui::comm_record();
        availability[virtual_count++]=fw031::equipment_extensions_ui::comm_count(owner)==0?0:-1;
    }
    for(const auto kind:fw031::modules::kinds) {
        if(!fw031::modules::eligible_kind(soldier,kind)||!fw031::modules::owns(owner,kind)) continue;
        records[virtual_count]=fw031::equipment_extensions_ui::module_record(kind);
        availability[virtual_count++]=fw031::modules::can_assign(owner,soldier,kind)?0:-1;
    }
    if(skip<0) skip=0;
    if(skip>=virtual_count)
        return fw_native_collect_entries_523cc0(caps,owner,soldier,out,count,skip-virtual_count);
    int written=0;
    for(int i=skip;i<virtual_count&&written<count;++i,++written) {
        out[2*written]=reinterpret_cast<int>(records[i]);
        out[2*written+1]=availability[i];
    }
    if(written==count) {
        if(skip+written<virtual_count) return 1;
        int next[2]{};
        fw_native_collect_entries_523cc0(caps,owner,soldier,next,1,0);
        return next[0]!=0;
    }
    return fw_native_collect_entries_523cc0(caps,owner,soldier,out+2*written,count-written,0);
}
"""
        return code[:point] + wrapper + code[point:]
    _function(root, prep, "523cc0", stock, change)

    def editor_setup(code):
        code = _replace(code,
            "    const int sel = input_dispatch(at<int>(vp(p[6]), 0x14), 0x17, 0, 0);",
            "    fw031::equipment_extensions::revalidate(vp(at<int>(basep(), 0x18)));\n"
            "    fw031::modules::revalidate(vp(at<int>(basep(), 0x18)));\n"
            "    const fw031::equipment_extensions_ui::Scope fw_scope(vp(at<int>(basep(), 0x18)));\n"
            "    const int sel = input_dispatch(at<int>(vp(p[6]), 0x14), 0x17, 0, 0);")
        code = _replace(code,
            "        const int value = fw031::equipment::read_loadout(obj, k);\n"
            "        arr[k * 2 + 1] = 0;\n"
            "        arr[k * 2] = value == -1 ? 0 : reinterpret_cast<int>(global_5b7b3c_get()) + value * 0x9c;",
            "        arr[k * 2 + 1] = 0;\n"
            "        arr[k * 2] = reinterpret_cast<int>(fw031::equipment_extensions_ui::record_for_loadout(\n"
            "            global_5b7b3c_get(), obj, k));")
        return code
    _function(root, prep, "523f00", editor_setup, change)

    def counts(code):
        code = _replace(code,
            "        uint8_t* const ent = static_cast<uint8_t*>(entry1c_if_state1_52b580(at<uint8_t*>(p, 0) + 0xa8, id));",
            "        const bool radio = id == fw031::equipment_extensions::ui_type;\n"
            "        const auto module=fw031::modules::from_token(id);\n"
            "        const bool virtual_item=radio||fw031::modules::valid_kind(module);\n"
            "        int radio_cap[7]{0,0,radio?1:fw031::modules::limit(module),0,0,0,0};\n"
            "        uint8_t* const ent = virtual_item ? reinterpret_cast<uint8_t*>(radio_cap) :\n"
            "            static_cast<uint8_t*>(entry1c_if_state1_52b580(at<uint8_t*>(p, 0) + 0xa8, id));\n"
            "        if(!ent) continue;")
        return _replace(code,
            "        const int cnt = count_matching_88_all_5220a0(at<uint8_t*>(at<uint8_t*>(p, 0), 0x18), at(o, 0x9c));",
            "        const int cnt = radio ? fw031::equipment_extensions_ui::comm_count(\n"
            "            at<uint8_t*>(at<uint8_t*>(p, 0), 0x18)) : fw031::modules::valid_kind(module)?\n"
            "            fw031::modules::count(at<uint8_t*>(at<uint8_t*>(p,0),0x18),module):\n"
            "            count_matching_88_all_5220a0(at<uint8_t*>(at<uint8_t*>(p, 0), 0x18), at(o, 0x9c));")
    _function(root, prep, "523830", counts, change)
    def reserve_icons(code):
        code = _replace(code, "    void* src = p2;",
                        "    const fw031::equipment_extensions_ui::Scope fw_scope(p2);\n    void* src = p2;")
        return _replace(code, "fw031::equipment::read_loadout(ent, mode - 1)",
                        "fw031::equipment_extensions_ui::read_loadout(ent, mode - 1)")
    _function(root, prep, "5208e0", reserve_icons, change)
    def deployed_icons(code):
        code = _replace(code, "    int* c = reinterpret_cast<int*>(a3 + 0xe00);",
                        "    const fw031::equipment_extensions_ui::Scope fw_scope(a2);\n"
                        "    int* c = reinterpret_cast<int*>(a3 + 0xe00);")
        return _replace(code, "fw031::equipment::read_loadout(v, m - 1)",
                        "fw031::equipment_extensions_ui::read_loadout(v, m - 1)")
    _function(root, prep, "5215c0", deployed_icons, change)

    messages = "src/re/game/text_w24_11.cpp"
    change(messages, '#include "fw_equipment_extensions_ui.h"',
           '#include "fw_equipment_extensions_ui.h"\nnamespace {\n'
           'int __cdecl fw_extensions_editor_assign(void* panel,void* soldier,int control,int token) {\n'
           '    return fw031::equipment_extensions_ui::assign_virtual(panel,soldier,control,token) ? 1 : 0;\n}\n'
           'void __cdecl fw_extensions_prepare_upgrade(void* panel) {\n'
           '    fw031::equipment_extensions_ui::prepare_upgrade(panel);\n}\n}\n')
    def editor_message(code):
        # Also reject a forged radio-to-weapon drop before catalog arithmetic.
        code = _replace(code, "    L_523175:\n        push eax",
                        "    L_523175:\n        cmp dword ptr [esi + 0x9c], 214\n"
                        "        jge L_523415\n        push eax")
        # The virtual branch occurs BEFORE both native cap and catalog lookups.
        code = _replace(code, "    L_5231bd:\n        mov eax, dword ptr [ebx + 0x18]",
                        "    L_5231bd:\n        cmp dword ptr [esi + 0x9c], 214\n"
                        "        jl fw_extensions_native_device\n"
                        "        mov ecx, dword ptr [esp + 0x20]\n"
                        "        push dword ptr [esi + 0x9c]\n        push ecx\n        push edi\n        push ebx\n"
                        "        call fw_extensions_editor_assign\n        add esp, 16\n"
                        "        test eax, eax\n        jz L_523415\n"
                        "        jmp fw_extensions_device_refresh\n"
                        "    fw_extensions_native_device:\n"
                        "        mov eax, dword ptr [ebx + 0x18]")
        code = _replace(code,
                        "        call fw_equipment_editor_set\n        add esp, 12\n        push ebx",
                        "        call fw_equipment_editor_set\n        add esp, 12\n"
                        "    fw_extensions_device_refresh:\n        push ebx")
        return _wrapper(code, "entry_2e_message_522140", "editor_message")
    _function(root, messages, "522140", editor_message, change)

    hud = "src/re/game/text_4a_w161.cpp"
    _function(root, hud, "4ab3c0", lambda c: _replace(c,
        "const int v = fw031::equipment::read_device(slot, k);",
        "const int v = fw031::equipment_extensions_ui::read_device(slot, k);"), change)
    hud_messages = "src/re/game/text_w24_7.cpp"
    change(hud_messages,
           "    return fw031::equipment_ui::mission_control_item(soldier, id);",
           "    return fw031::equipment_extensions_ui::read_device(soldier,\n"
           "        fw031::equipment_ui::mission_device_index(id));")
    change(hud_messages, '#include "fw_equipment_extensions_ui.h"',
           '#include "fw_equipment_extensions_ui.h"\nnamespace {\n'
           'const char* __cdecl fw_extensions_mission_tip(int base,int type) {\n'
           '    if(base==0 && (type>=214 || type==203 || type==204 || type==205))\n'
           '        return fw031::equipment_extensions_ui::item_tip(fw031::equipment_extensions_ui::active_platoon(),type);\n'
           '    return re::orig<const char* __cdecl(int,int)>(0x401740)(base,type);\n}\n}\n')
    change(hud_messages,
           "    L_4a8ef2:\n        push 0x0\n        call dword ptr [locale_get_string_offset]",
           "    L_4a8ef2:\n        push 0x0\n        call fw_extensions_mission_tip")

    def upgrade_message(code):
        code = _replace(code,
            "        call dword ptr [node_reparent_list_405710]\n"
            "        mov ecx, dword ptr [esi + 0xc]\n"
            "        mov eax, dword ptr [ebx + 0x24]",
            "        call dword ptr [node_reparent_list_405710]\n"
            "        push ebx\n        call fw_extensions_prepare_upgrade\n        add esp, 4\n"
            "        mov ecx, dword ptr [esi + 0xc]\n"
            "        mov eax, dword ptr [ebx + 0x24]")
        return _wrapper(code, "entry_2a_message_51e550", "upgrade_message")
    _function(root, messages, "51e550", upgrade_message, change)
    def draw_arsenal(code):
        # Use the existing targeting row only after the committed Mk II.
        code = _replace(code,
            "        if (value_248_by_entry_4b1750(ref, entry[0]) != 0 || at(p, 0x300) == 0) {",
            """        const bool fw_target=key==fw031::arsenal::targeting_button_id &&
            entry[0]==204 && entry[1]==205 &&
            fw031::arsenal::prerequisite(ref,fw031::arsenal::Upgrade::targeting);
        const auto fw_module=fw031::modules::upgrade_for_button(key,ref);
        const bool fw_module_row=fw031::modules::valid_kind(fw_module)&&
            entry[0]==fw031::modules::prerequisite_type(fw_module)&&entry[1]==entry[0]+1&&
            fw031::modules::prerequisite(ref,fw_module);
        const auto fw_cont=fw031::equipment_extensions_ui::arsenal_continuation(key,ref);
        const bool fw_fleet=fw_cont==fw031::arsenal::Upgrade::fleet&&fw_module_row&&entry[0]==206;
        const bool fw_stab=fw_cont==fw031::arsenal::Upgrade::stabilization&&fw_target;
        const bool fw_ammo=fw_cont==fw031::arsenal::Upgrade::ammunition&&fw_target;
        if(fw_target||fw_module_row) {
            const auto state=fw_fleet||fw_stab||fw_ammo?fw031::arsenal::state(ref,q,fw_cont,at(p,0x300)!=0):
                fw_target?fw031::arsenal::state(ref,q,fw031::arsenal::Upgrade::targeting,at(p,0x300)!=0):
                fw031::modules::state(ref,q,fw_module,at(p,0x300)!=0);
            color=!state.editable?0xff646464u:state.bought?0xff008000u:state.affordable?0xff00e600u:0xffc80000u;
            obj_set_flag4_4056e0(list_find_obj_by_10_405530(at<void*>(p,0x24),key),
                state.editable&&(state.bought||state.affordable));
        } else if (value_248_by_entry_4b1750(ref, entry[0]) != 0 || at(p, 0x300) == 0) {""")
        code = _replace(code,
            "locale_get_string_offset(0, entry[0]), rect_x(g, off)",
            "fw_ammo?fw031::arsenal::ammunition_name:fw_fleet?fw031::arsenal::fleet_name:fw_stab?fw031::arsenal::stabilization_name:fw_target?fw031::arsenal::targeting_name:fw_module_row?fw031::modules::name(fw_module):locale_get_string_offset(0,entry[0]), rect_x(g, off)")
        code = _replace(code,
            "va_format(str(0x5610d4), entry[2]), x, y",
            "va_format(str(0x5610d4),fw_fleet||fw_stab||fw_ammo?fw031::arsenal::cost(fw_cont):fw_target?fw031::arsenal::targeting_cost:fw_module_row?fw031::modules::cost(fw_module):entry[2]), x, y")
        return _replace(code,"    g = layout(0x58b1ec);",
            "    fw031::equipment_extensions_ui::draw_upgrade(view,p,font,off);\n    g = layout(0x58b1ec);")
    _function(root, "src/re/game/text_51_w161.cpp", "51fdd0", draw_arsenal, change)

    build_native_extension_ui_tests(root, here)
    build_extension_ui_guard_tests(root, here)


def build_native_extension_ui_tests(root, here):
    # This gate re-extracts the final x86 drop branch (after the virtual-item
    # patch) and exercises it with the existing native clone/hit-test/drag path.
    from apply_equipment_ui import build_equipment_native_editor_test
    build_equipment_native_editor_test(root, here)
    extract = root / "fw_equipment_native_editor_extract.h"
    text = extract.read_text(encoding="utf-8")
    text = """int __cdecl fw_extensions_editor_assign(void* panel,void* soldier,int control,int token) {
    return fw031::equipment_extensions_ui::assign_virtual(panel,soldier,control,token) ? 1 : 0;
}
""" + text
    extract.write_text(text, encoding="utf-8", newline="\n")
    # The full game and the extension's core tests cover ownership/save rules;
    # these doubles verify the actual patched UI reaches the dedicated route,
    # and never passes the radio token to native stock/weapon lookups.
    fixture_path = root / "fw_equipment_native_editor_tests.cpp"
    fixture = fixture_path.read_text(encoding="utf-8")
    marker = '#include "fw_equipment_native_editor_extract.h"'
    fixture = _replace(fixture, marker, """namespace fw031::equipment_extensions_ui {
inline bool assign_virtual(void* panel,void* soldier,int control,int token) {
    CHECK(panel == editor.data());
    CHECK(soldier == editor_soldier_data.data());
    const int index = eui::editor_loadout_index(control) - eq::weapon_count;
    if(!eq::valid_device_index(index) || eq::read_word(soldier,0x54) < 4) return false;
    if(token<214||token>218) return false;
    eq::write_device(soldier,index,-1);
    if(token==214) eq::write_word(soldier,eq::comm_offset,static_cast<std::uint32_t>(index+1));
    else eq::write_word(soldier,eq::modules_offset,eq::read_word(soldier,eq::modules_offset)|
        (static_cast<std::uint32_t>(token-214)<<(3*index)));
    return true;
}
}
""" + marker)
    # A dedicated scenario is appended by the accompanying source suffix.
    suffix = (here / "test_equipment_extensions_native_editor.inc").read_text(encoding="utf-8")
    fixture = _replace(fixture,
                       '    std::printf("Extracted native equipment editor: %d checks passed\\n", checks);',
                       suffix + '\n    std::printf("Final native equipment editor including Comm: %d checks passed\\n", checks);')
    fixture_path.write_text(fixture, encoding="utf-8", newline="\n")


def build_extension_ui_guard_tests(root, here):
    """Use production UI helpers and stock wrapper with controlled engine calls."""
    header = (root / "src/re/game/fw_equipment_extensions_ui.h").read_text(encoding="utf-8")
    first = header[header.index("using platoon_ui::ui_field;"):header.index("inline void load_icon(")]
    last = header[header.index("inline void* extension_icon("):header.rindex("} // namespace")]
    source = (root / "src/re/game/text_52.cpp").read_text(encoding="utf-8")
    begin = source.index("int __cdecl collect_entries_523cc0(")
    stock = source[begin:source.index("RE_HOOK(0x523cc0,", begin)]
    generated = "// Generated production UI helpers; engine calls are test boundaries.\n"
    generated += "namespace fw031::equipment_extensions_ui {\n" + first + last + "}\n" + stock
    (root / "fw_equipment_extensions_ui_extract.h").write_text(generated, encoding="utf-8", newline="\n")
    (root / "fw_equipment_extensions_ui_tests.cpp").write_bytes(
        (here / "test_equipment_extensions_ui.cpp").read_bytes())
    cmake = root / "CMakeLists.txt"
    text = cmake.read_text(encoding="utf-8")
    if "fw_equipment_extensions_ui_tests" in text:
        raise RuntimeError("Equipment extension UI tests already registered")
    cmake.write_text(text + """
# Production radio UI guards, native stock boundary, passive HUD and upgrade events.
add_executable(fw_equipment_extensions_ui_tests fw_equipment_extensions_ui_tests.cpp)
target_include_directories(fw_equipment_extensions_ui_tests PRIVATE src/re/game)
""", encoding="utf-8", newline="\n")
