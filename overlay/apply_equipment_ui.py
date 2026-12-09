"""Four real device controls in native equipment preparation and mission HUD.

Run after the cumulative platoon/HUD overlay and apply_equipment_core. Source
anchors fail closed; button objects and image records retain native ownership.
"""
from pathlib import Path
import re
from apply_platoon_ui import _function, _replace


def build_equipment_native_ui_test(root, here):
    """Compile the actual patched x86 routes, not a C++ replica of them."""
    source = (root / "src/re/game/text_w24_7.cpp").read_text(encoding="utf-8")
    ui = (root / "src/re/game/fw_equipment_ui.h").read_text(encoding="utf-8")
    switches = (root / "src/re/game/switch_tables.cpp").read_text(encoding="utf-8")

    def section(text, start, end):
        if text.count(start) != 1:
            raise RuntimeError(f"Equipment native UI test: ambiguous start {start!r}")
        begin = text.index(start)
        finish = text.index(end, begin)
        return text[begin:finish]

    # Native nonportrait admission, command routing, activation and the
    # completion notification keep their exact production instructions.
    route = section(source, "    L_4a8651:\n", "        lea edx, dword ptr [eax + eax*4]\n")
    route += "        jmp fw_native_unexpected_route\n"
    route += section(source, "    L_4a876f:\n", "    L_4a87c2:\n")
    activation = section(source, "    L_4a892a:\n", "    L_4a8a97:\n")
    consumed = section(source, "    L_4a8431:\n", "    L_4a848f:\n")
    helper = section(ui, "inline void consume_matching_device(", "inline void draw_consumed_devices(")
    wrappers = []
    for name in ("fw_equipment_mission_index", "fw_equipment_usable_device",
                 "fw_equipment_consume", "fw_equipment_consume_control"):
        match = re.search(rf"(?:int|void) __cdecl {name}\([^\n]*\) \{{\n.*?\n\}}\n", source, re.S)
        if not match:
            raise RuntimeError(f"Equipment native UI test: missing production helper {name}")
        wrappers.append(match.group(0))
    tables = []
    for name in ("re_sw_4a9084", "re_sw_4a90bc"):
        matches = re.findall(rf"const unsigned char {name}\[\d+\] = \{{[^\n]+\}};", switches)
        if len(matches) != 1:
            raise RuntimeError(f"Equipment native UI test: ambiguous switch {name}")
        tables.append(matches[0])
    prelude = """// Generated from the current patched native source. Do not edit.
namespace fw031::equipment_ui {
""" + helper + "}\nnamespace {\n" + "\n".join(wrappers + tables) + "\n}\n"
    # The scratch frame reproduces the offsets sampled by the native block:
    # +19c is the refresh target and +1a8 is the clicked widget. Engine message
    # boundaries are mocked by the test; instructions/ABI remain x86 native.
    scaffold = """
__declspec(naked) void __cdecl native_device_click(void*, void*, void*) {
    __asm {
        push ebx
        push ebp
        push esi
        push edi
        sub esp, 0x1b0
        mov ebp, dword ptr [esp + 0x1c4]
        mov ebx, dword ptr [esp + 0x1c8]
        mov edi, dword ptr [esp + 0x1cc]
        mov dword ptr [esp + 0x19c], ebp
        mov dword ptr [esp + 0x1a8], edi
        jmp L_4a8651
""" + route + activation + """
    L_4a87c2:
    L_4a816d:
    L_4a88b3:
    L_4a8a97:
    L_4a8ad1:
    L_4a8b0b:
    L_4a8b2b:
    L_4a882b:
    L_4a8895:
    fw_native_unexpected_route:
        inc dword ptr [unexpected_routes]
    L_4a8f63:
        add esp, 0x1b0
        pop edi
        pop esi
        pop ebp
        pop ebx
        ret
    }
}
__declspec(naked) void __cdecl native_device_consumed(void*, int, int) {
    __asm {
        push ebx
        push ebp
        push esi
        push edi
        mov ebp, dword ptr [esp + 0x14]
        mov edi, dword ptr [esp + 0x18]
        mov ebx, dword ptr [esp + 0x1c]
        jmp L_4a8431
""" + consumed + """
    L_4a8f63:
        pop edi
        pop esi
        pop ebp
        pop ebx
        ret
    }
}
"""
    (root / "fw_equipment_native_ui_extract.h").write_text(prelude + scaffold, encoding="utf-8", newline="\n")
    (root / "fw_equipment_native_ui_tests.cpp").write_bytes((here / "test_equipment_native_ui.cpp").read_bytes())


def build_equipment_native_editor_test(root, here):
    """Exercise native hit/drop admission through the real equipment write."""
    controls = (root / "src/re/game/text_40.cpp").read_text(encoding="utf-8")
    messages = (root / "src/re/game/text_w24_11.cpp").read_text(encoding="utf-8")
    platoon = (root / "src/re/game/fw_platoon_ui.h").read_text(encoding="utf-8")
    frame = (root / "src/re/game/frame.cpp").read_text(encoding="utf-8")

    def function(text, address):
        marker = f"// FUNCTION: STTA 0x{address}\n"
        if text.count(marker) != 1:
            raise RuntimeError(f"Native equipment editor: missing function {address}")
        start = text.index(marker) + len(marker)
        return text[start:text.index(f"RE_HOOK(0x{address},", start)]

    def section(text, start, end):
        if text.count(start) != 1:
            raise RuntimeError(f"Native equipment editor: ambiguous {start!r}")
        begin = text.index(start)
        return text[begin:text.index(end, begin)]

    clone = section(platoon, "inline void* clone_button(", "inline void extend_frame_tail(")
    move = section(platoon, "inline void position_widget(", "inline void* clone_button(")
    native_rect = function(controls, "405600")
    # Naked source parameters are read through ESP; omit unused C++ names so
    # this integration target stays clean under /W4 /WX without suppressions.
    native_rect = _replace(native_rect,
        "rect_update_all_405600(void* list, float dx, float dy)",
        "rect_update_all_405600(void*, float, float)")
    native_rect = _replace(native_rect, "mov eax, 0x53c140", "mov eax, dword ptr [native_first]")
    native_rect = _replace(native_rect, "mov eax, 0x53bf90", "mov eax, dword ptr [native_next]")
    if native_rect.count("dword ptr ds:[0x55c308]") != 2:
        raise RuntimeError("Native equipment editor: unexpected rectangle constant count")
    native_rect = native_rect.replace("dword ptr ds:[0x55c308]", "dword ptr [native_half]")
    setter = re.search(r"void __cdecl fw_equipment_editor_set\([^\n]*\) \{\n.*?\n\}\n", messages, re.S)
    if not setter:
        raise RuntimeError("Native equipment editor: missing production assignment helper")
    route = section(messages, "    L_523112:\n", "    L_523175:\n")
    assign = section(messages, "    L_5231bd:\n", "    L_523269:\n")
    generated = "// Generated from the current patched native source. Do not edit.\n"
    generated += "namespace fw031::platoon_ui {\n" + move + clone + "}\nnamespace {\n"
    generated += setter.group(0) + "\n" + native_rect
    generated += function(frame, "536130")
    generated += function(controls, "4047b0")
    for address in ("405800", "405820", "405a80"):
        generated += function(controls, address)
    generated += "}\n"
    generated += """
__declspec(naked) void __cdecl native_editor_assign(void*, void*, void*, void*) {
    __asm {
        push ebx
        push ebp
        push esi
        push edi
        sub esp, 0xb0
        mov ebx, dword ptr [esp + 0xc4]
        mov eax, dword ptr [esp + 0xc8]
        mov dword ptr [esp + 0x90], eax
        mov eax, dword ptr [esp + 0xcc]
        mov dword ptr [esp + 0x9c], eax
        mov eax, dword ptr [esp + 0xd0]
        mov dword ptr [esp + 0xa0], eax
        jmp L_523112
""" + route + assign + """
    L_523175:
        inc dword ptr [unexpected_weapon_routes]
    L_523415:
        add esp, 0xb0
        pop edi
        pop esi
        pop ebp
        pop ebx
        ret
    }
}
"""
    (root / "fw_equipment_native_editor_extract.h").write_text(generated, encoding="utf-8", newline="\n")
    (root / "fw_equipment_native_editor_tests.cpp").write_bytes((here / "test_equipment_native_editor.cpp").read_bytes())


def apply_equipment_ui(root, change):
    root = Path(root)
    here = Path(__file__).resolve().parent
    for name in ("fw_equipment_ui_rules.h", "fw_equipment_ui.h",
                 "fw_equipment_frame_rules.h", "fw_equipment_frame.h"):
        (root / "src/re/game" / name).write_text(
            (here / name).read_text(encoding="utf-8"), encoding="utf-8", newline="\n")
    for name in ("text_52.cpp", "text_w24_11.cpp", "text_4a.cpp",
                 "text_4a_w161.cpp", "text_w24_7.cpp"):
        change("src/re/game/" + name, '#include "re.h"',
               '#include "re.h"\n#include "fw_equipment_ui.h"')

    prep = "src/re/game/text_52.cpp"
    _function(root, prep, "5220e0", lambda c: _replace(c, "8, 0xb90", "8, 0xce0"), change)

    def inventory_count(code):
        code = _replace(code, "i < 4", "i < fw031::equipment::loadout_count")
        return _replace(code, "at<int>(p, 0x88 + i * 4)", "fw031::equipment::read_loadout(p, i)")
    _function(root, prep, "522050", inventory_count, change)
    _function(root, prep, "5220a0", lambda c: _replace(c,
        "fw031::platoon::ordinary_count", "fw031::platoon::deployed_count"), change)

    def overview(code):
        if "mode >= 1" in code:
            code = _replace(code, "mode <= 4", "mode <= fw031::equipment::loadout_count")
            return _replace(code, "at<int>(ent, 0x84 + mode * 4)",
                            "fw031::equipment::read_loadout(ent, mode - 1)")
        code = _replace(code, "m <= 4", "m <= fw031::equipment::loadout_count")
        return _replace(code, "at(v, 0x84 + m * 4)", "fw031::equipment::read_loadout(v, m - 1)")
    for address in ("5208e0", "5215c0"):
        _function(root, prep, address, overview, change)

    def availability(code):
        return _replace(code,
            "        if (entry1c_field14_52b5b0(tbl, at(e, 0x90)) == 1 || entry1c_field14_52b5b0(tbl, at(e, 0x94)) == 1)\n"
            "            unit_type_set_fields90_94_4b0490(e);",
            "        for (int device = 0; device < fw031::equipment::device_count; ++device) {\n"
            "            if (entry1c_field14_52b5b0(tbl, fw031::equipment::read_device(e, device)) != 1) continue;\n"
            "            unit_type_set_fields90_94_4b0490(e);\n"
            "            break;\n"
            "        }")
    _function(root, prep, "529aa0", availability, change)

    def autoselect(code):
        code = _replace(code, "for (int k = 0; k < fw031::platoon::ordinary_count; ++k)",
                        "for (int k = 0; k < fw031::platoon::deployed_count; ++k)")
        code = _replace(code, "at(u, 0x88 + s * 4) = -1;",
                        "fw031::equipment::write_loadout(u, s, -1);")
        code = _replace(code,
            "                if (at(u, 0x90) == -1) {\n"
            "                    at(u, 0x90) = v;\n"
            "                } else {\n"
            "                    at(u, 0x94) = v;\n"
            "                }",
            "                const int device = fw031::equipment::first_free_device(u);\n"
            "                if (device < 0 || !fw031::equipment::write_device(u, device, v)) return unavailable();")
        code = _replace(code,
            "                if (entry1c_field_c_521a60(sqi, tbl, at(u, 0x90)) == 0) {\n"
            "                    if (at(u, 0x90) == 0xcb) unit_apply_type_rows_4b0420(u);\n"
            "                    at(u, 0x90) = v;\n"
            "                } else if (entry1c_field_c_521a60(sqi, tbl, at(u, 0x94)) == 0) {\n"
            "                    if (at(u, 0x94) == 0xcb) unit_apply_type_rows_4b0420(u);\n"
            "                    at(u, 0x94) = v;\n"
            "                }\n"
            "                if (at(u, 0x90) == v && at(u, 0x94) == v) at<uint32_t>(u, 0x44) |= 2;",
            "                bool assigned = false;\n"
            "                for (int device = 0; device < fw031::equipment::device_count; ++device) {\n"
            "                    const int previous = fw031::equipment::read_device(u, device);\n"
            "                    if (entry1c_field_c_521a60(sqi, tbl, previous) != 0) continue;\n"
            "                    if (previous == 0xcb) unit_apply_type_rows_4b0420(u);\n"
            "                    assigned = fw031::equipment::write_device(u, device, v);\n"
            "                    break;\n"
            "                }\n"
            "                if (!assigned) return unavailable();\n"
            "                bool all_same = true;\n"
            "                for (int device = 0; device < fw031::equipment::device_count; ++device)\n"
            "                    all_same = all_same && fw031::equipment::read_device(u, device) == v;\n"
            "                if (all_same) at<uint32_t>(u, 0x44) |= 2;")
        return code
    _function(root, prep, "521ae0", autoselect, change)

    def editor_setup(code):
        code = _replace(code,
            "    int* const slots = &at<int>(obj, 0x88);\n"
            "    for (int k = 0; k < 4; ++k) {\n"
            "        arr[k * 2 + 1] = 0;\n"
            "        if (slots[k] == -1)\n"
            "            arr[k * 2] = 0;\n"
            "        else\n"
            "            arr[k * 2] = reinterpret_cast<int>(global_5b7b3c_get()) + slots[k] * 0x9c;\n"
            "    }",
            "    for (int k = 0; k < fw031::equipment::loadout_count; ++k) {\n"
            "        const int value = fw031::equipment::read_loadout(obj, k);\n"
            "        arr[k * 2 + 1] = 0;\n"
            "        arr[k * 2] = value == -1 ? 0 : reinterpret_cast<int>(global_5b7b3c_get()) + value * 0x9c;\n"
            "    }\n"
            "    int* const devices = fw031::equipment_ui::editor_device_pointers(p);")
        code = _replace(code,
            "    set_entry_states_524510(vp(at<int>(basep(), 0x1c)), arr + 4, p[0x21], p + 0x32, 2, 1, 1);\n"
            "    for (int k = 0; k < 3; ++k) obj_set_flag4_4056e0(vp(p[0x32 + k]), 1);",
            "    set_entry_states_524510(vp(at<int>(basep(), 0x1c)), arr + 4, p[0x21], devices,\n"
            "                           fw031::equipment::device_count, 1, 1);\n"
            "    for (int k = 0; k < fw031::equipment::device_count; ++k) obj_set_flag4_4056e0(vp(devices[k]), 1);")
        code = _replace(code,
            "        obj_set_flag4_4056e0(vp(p[0x32]), 0);\n"
            "        obj_set_flag4_4056e0(vp(p[0x33]), 0);",
            "        for (int k = 0; k < fw031::equipment::device_count; ++k) obj_set_flag4_4056e0(vp(devices[k]), 0);")
        return _replace(code, "const int w = slots[0];", "const int w = fw031::equipment::read_loadout(obj, 0);")
    _function(root, prep, "523f00", editor_setup, change)

    def stock_counts(code):
        # Native right-alignment is correct; its one-pixel inset puts the last
        # digit against the stock icon's raised border. Keep native metrics.
        for value in ("x1", "x2"):
            code = _replace(code, f"x87_int_sub_52({value}, g_float_one)",
                            f"x87_int_sub_52({value}, fw031::equipment_ui::editor_stock_number_inset)")
        return code
    _function(root, prep, "523830", stock_counts, change)

    messages = "src/re/game/text_w24_11.cpp"
    change(messages, '#include "fw_equipment_ui.h"', """#include "fw_equipment_ui.h"
namespace {
void __cdecl fw_equipment_prepare_editor(void* panel) {
    fw031::equipment_ui::prepare_editor(panel);
}
void __cdecl fw_equipment_fit_editor_preview(void* view) {
    fw031::equipment_ui::fit_editor_preview(view);
}
void __cdecl fw_equipment_release_editor(void* panel) {
    fw031::equipment_ui::release_editor(panel);
}
int __cdecl fw_equipment_editor_item(void* soldier, int control) {
    return fw031::equipment::read_loadout(soldier, fw031::equipment_ui::editor_loadout_index(control));
}
void __cdecl fw_equipment_editor_set(void* soldier, int control, int value) {
    fw031::equipment::write_loadout(soldier, fw031::equipment_ui::editor_loadout_index(control), value);
}
const char* __cdecl fw_equipment_editor_default_tip(int control) {
    // New empty controls have no entry in the original locale table.
    if (control == 0x92 || control == 0x93) return "";
    return re::orig<const char* __cdecl(int, int)>(0x401740)(0xd8, control);
}
}
""")

    def overview_cycle(code):
        return _replace(code, "cmp dword ptr [ebx + 0x1814], 0x5",
                        "cmp dword ptr [ebx + 0x1814], 0x7")
    _function(root, messages, "520b60", overview_cycle, change)

    def editor_message(code):
        code = _replace(code, "        jl L_522680\n        push ebx",
            "        jl L_522680\n        push ebx\n        call fw_equipment_prepare_editor\n"
            "        add esp, 4\n        push ebx")
        code = _replace(code, "        jnz L_522bc9\n        lea esi, dword ptr [ebx + 0x6c]",
            "        jnz L_522bc9\n        push ebx\n        call fw_equipment_release_editor\n"
            "        add esp, 4\n        lea esi, dword ptr [ebx + 0x6c]")
        code = _replace(code,
            "        mov dword ptr [ebx + 0xb70], eax\n"
            "        call dword ptr [field58_exchange_5365d0]",
            "        mov dword ptr [ebx + 0xb70], eax\n"
            "        push eax\n        call fw_equipment_fit_editor_preview\n"
            "        add esp, 4\n        call dword ptr [field58_exchange_5365d0]")
        code = _replace(code, "cmp ecx, 0x91", "cmp ecx, 0x93")
        code = _replace(code,
            "        mov edx, dword ptr [ecx + 0x10]\n        push edx\n        push 0xd8\n"
            "        call dword ptr [locale_get_string_offset]\n        push eax\n"
            "        call dword ptr [call_47a170_47a510]\n        add esp, 0xc\n        jmp L_523415",
            "        mov edx, dword ptr [ecx + 0x10]\n        push edx\n"
            "        call fw_equipment_editor_default_tip\n        push eax\n"
            "        call dword ptr [call_47a170_47a510]\n        add esp, 8\n        jmp L_523415")
        code = _replace(code, "        mov eax, dword ptr [eax + ecx*4 - 0x1b0]",
            "        push ecx\n        push eax\n        call fw_equipment_editor_item\n        add esp, 8")
        anchor = "        add eax, 0xffffff72\n        cmp eax, 0x3"
        code = _replace(code, anchor, "        add eax, 0xffffff72\n        cmp eax, 0x5")
        code = _replace(code,
            "        cmp eax, 3\n        je L_5231bd\n"
            "        int 3  // Sprungtabelle 0x52355c (4 Einträge), eax vorher geprüft",
            "        cmp eax, 3\n        je L_5231bd\n"
            "        cmp eax, 4\n        je L_5231bd\n"
            "        cmp eax, 5\n        je L_5231bd\n"
            "        int 3  // Six loadout controls, checked above")
        return _replace(code,
            "        push ebx\n        mov dword ptr [edi + ecx*4 - 0x1b0], eax\n"
            "        call dword ptr [copy7_28_to_44_524750]",
            "        push eax\n        push ecx\n        push edi\n"
            "        call fw_equipment_editor_set\n        add esp, 12\n"
            "        push ebx\n        call dword ptr [copy7_28_to_44_524750]")
    _function(root, messages, "522140", editor_message, change)

    hud = "src/re/game/text_4a.cpp"
    _function(root, hud, "4a7160", lambda c: _replace(c, "8, 0x4540,", "8, 0x4690,"), change)
    slots = "src/re/game/text_4a_w161.cpp"

    def mission_init(code):
        return _replace(code,
            "    for (int i = 0; i < 2; ++i) panel_obj_init_w161(p, 0x1790 + i * 4, p + 0x1798 + i * 0xa0, i + 0x2c);",
            "    for (int i = 0; i < 2; ++i) panel_obj_init_w161(p, 0x1790 + i * 4, p + 0x1798 + i * 0xa0, i + 0x2c);\n"
            "    fw031::equipment_ui::prepare_mission(p);")
    _function(root, slots, "4ad520", mission_init, change)

    def mission_refresh(code):
        code = _replace(code,
            "            const int base = j ? 0x1790 : 0x1648;\n"
            "            for (int k = 0; k < 2; ++k) {",
            "            const int base = j ? fw031::equipment_ui::mission_devices_offset : 0x1648;\n"
            "            const int count = j ? fw031::equipment::device_count : 2;\n"
            "            for (int k = 0; k < count; ++k) {")
        code = _replace(code,
            "    for (int k = 0; k < 2; ++k) {\n"
            "        void* const obj = at<void*>(p, 0x1790 + k * 4);",
            "    for (int k = 0; k < fw031::equipment::device_count; ++k) {\n"
            "        void* const obj = fw031::equipment_ui::mission_device_button(p, k);")
        return _replace(code, "const int v = at(slot, 0x90 + k * 4);",
                        "const int v = fw031::equipment::read_device(slot, k);")
    _function(root, slots, "4ab3c0", mission_refresh, change)

    mission = "src/re/game/text_w24_7.cpp"
    change(mission, '#include "fw_equipment_ui.h"', """#include "fw_equipment_ui.h"
namespace {
int __cdecl fw_equipment_mission_index(int id) {
    return fw031::equipment_ui::mission_device_index(id);
}
int __cdecl fw_equipment_usable_device(void* soldier, int index) {
    return fw031::equipment::device_used(soldier, index) ? -1 : fw031::equipment::read_device(soldier, index);
}
int __cdecl fw_equipment_mission_item(void* soldier, int id) {
    return fw031::equipment_ui::mission_control_item(soldier, id);
}
void __cdecl fw_equipment_consume(void* soldier, int type) {
    fw031::equipment_ui::consume_matching_device(soldier, type);
}
void __cdecl fw_equipment_consume_control(void* soldier, int id) {
    fw031::equipment::set_device_used(soldier, fw031::equipment_ui::mission_device_index(id), true);
}
void __cdecl fw_equipment_draw_used(int surface, void* panel, void* soldier) {
    fw031::equipment_ui::draw_consumed_devices(surface, panel, soldier);
}
}
""")

    def mission_message(code):
        code = _replace(code, "mov ecx, 0x1150", "mov ecx, 0x11a4")
        start = code.index("        mov ecx, dword ptr [eax + 0x44]\n", code.index("    L_4a8431:"))
        end = code.index("    L_4a848f:", start)
        code = code[:start] + """        push ebx
        push eax
        call fw_equipment_consume
        add esp, 8
        call dword ptr [dispatch_723_if_marked_4a7270]
        jmp L_4a8f63
""" + code[end:]
        code = _replace(code,
            "    L_4a87a4:\n        mov esi, dword ptr [edi + 0x10]\n",
            "    L_4a87a4:\n        mov esi, dword ptr [edi + 0x10]\n"
            "        cmp esi, 0x400\n        je L_4a892a\n"
            "        cmp esi, 0x401\n        je L_4a892a\n")
        code = _replace(code, "        sub edi, 0x2c\n",
            "        push edi\n        call fw_equipment_mission_index\n"
            "        add esp, 4\n        mov edi, eax\n")
        start = code.index("        mov eax, dword ptr [esp + 0x1a8]\n", code.index("    L_4a892a:"))
        end = code.index("    L_4a8996:\n", start)
        code = code[:start] + """        push edi
        push esi
        call fw_equipment_usable_device
        add esp, 8
        mov edi, eax
        mov dword ptr [esp + 0x10], edi
""" + code[end:]
        start = code.index("    L_4a8a3a:\n")
        end = code.index("    L_4a8a5e:\n", start)
        code = code[:start] + """    L_4a8a3a:
        mov ecx, dword ptr [esp + 0x1a8]
        mov eax, dword ptr [ecx + 0x10]
        push eax
        push esi
        call fw_equipment_consume_control
        add esp, 8
""" + code[end:]
        code = _replace(code,
            "    L_4a8eb5:\n        cmp eax, 0x2c",
            "    L_4a8eb5:\n        cmp eax, 0x400\n        je fw_equipment_device_tooltip\n"
            "        cmp eax, 0x401\n        je fw_equipment_device_tooltip\n        cmp eax, 0x2c")
        code = _replace(code,
            "        cmp eax, 0x2d\n        jg L_4a8f04\n        mov ecx, dword ptr [ebp + 0x30]",
            "        cmp eax, 0x2d\n        jg L_4a8f04\n    fw_equipment_device_tooltip:\n"
            "        mov ecx, dword ptr [ebp + 0x30]")
        code = _replace(code,
            "        cmp dword ptr [edi + 0x10], 0x2c\n        jnz L_4a8ee7\n"
            "        mov eax, dword ptr [eax + 0x90]\n        jmp L_4a8eed\n"
            "    L_4a8ee7:\n        mov eax, dword ptr [eax + 0x94]",
            "        mov ecx, dword ptr [edi + 0x10]\n        push ecx\n        push eax\n"
            "        call fw_equipment_mission_item\n        add esp, 8")
        return code
    def checked_mission_message(code):
        code = mission_message(code)
        # These native branch targets become fall-through points after the
        # shared four-slot helpers replace the two separate device branches.
        code = _replace(code, "    L_4a8996:\n", "")
        return _replace(code, "    L_4a8a5e:\n", "")
    _function(root, mission, "4a73d0", checked_mission_message, change)

    def mission_used_overlay(code):
        start = code.index("    L_4a9457:\n")
        end = code.index("    L_4a94a1:\n", start)
        return code[:start] + """    L_4a9457:
        push ebp
        push edi
        push esi
        call fw_equipment_draw_used
        add esp, 12
""" + code[end:]
    _function(root, mission, "4a90f0", mission_used_overlay, change)

    build_equipment_native_ui_test(root, here)
    build_equipment_native_editor_test(root, here)
    (root / "fw_equipment_ui_tests.cpp").write_bytes((here / "test_equipment_ui.cpp").read_bytes())
    (root / "fw_equipment_frame_tests.cpp").write_bytes((here / "test_equipment_frame.cpp").read_bytes())
    cmake = root / "CMakeLists.txt"
    content = cmake.read_text(encoding="utf-8")
    if "fw_equipment_ui_tests" in content:
        raise RuntimeError("Equipment UI tests already registered")
    cmake.write_text(content + """
# Device controls, independent appended UI records and consumed-state routing.
add_executable(fw_equipment_ui_tests fw_equipment_ui_tests.cpp)
target_include_directories(fw_equipment_ui_tests PRIVATE src/re/game)
add_executable(fw_equipment_native_ui_tests fw_equipment_native_ui_tests.cpp)
target_include_directories(fw_equipment_native_ui_tests PRIVATE src/re/game)
add_executable(fw_equipment_native_editor_tests fw_equipment_native_editor_tests.cpp)
target_include_directories(fw_equipment_native_editor_tests PRIVATE src/re/game)
add_executable(fw_equipment_frame_tests fw_equipment_frame_tests.cpp)
target_include_directories(fw_equipment_frame_tests PRIVATE src/re/game)
""", encoding="utf-8", newline="\n")
