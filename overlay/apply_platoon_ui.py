"""Four native six-plus-one squads; append GUI storage rather than overlap it."""
from pathlib import Path
import re


def _function(root, path, address, transform, change):
    text = (root / path).read_text(encoding="utf-8")
    marker = f"// FUNCTION: STTA 0x{address}\n"
    if text.count(marker) != 1:
        raise RuntimeError(f"Platoon UI: {path} function {address} is not unique")
    start = text.index(marker)
    match = re.search(rf"RE_HOOK\(0x{address},[^\n]+\);", text[start:])
    if not match:
        raise RuntimeError(f"Platoon UI: missing hook {address}")
    end = start + match.end()
    old = text[start:end]
    new = transform(old)
    if new == old:
        raise RuntimeError(f"Platoon UI: no changes in {address}")
    change(path, old, new)


def _replace(code, old, new, count=1):
    if code.count(old) != count:
        raise RuntimeError(f"Platoon UI anchor {old!r}: {code.count(old)}, expected {count}")
    return code.replace(old, new)


def _states(code):
    # Address fields in the copied 0x14 state record, including indirect
    # (index+0xb0)*20 addressing of the old +0xdc0 flags word.
    for old, new in (("0xdbc", "0x4304"), ("0xdc4", "0x430c"), ("0xdc8", "0x4310")):
        code = re.sub(rf"\b{old}\b", new, code)
    code = code.replace("add eax, 0xb0", "add eax, 0x35a")
    return code


def apply_platoon_ui(root, change):
    root = Path(root)
    here = Path(__file__).resolve().parent
    for name in ("fw_platoon_ui_rules.h", "fw_platoon_ui.h", "fw_platoon_layout.h", "fw_platoon_campaign_rules.h"):
        (root / "src/re/game" / name).write_text((here / name).read_text(encoding="utf-8"),
                                               encoding="utf-8", newline="\n")
    for name in ("text_4a.cpp", "text_4a_w201.cpp", "text_51.cpp", "text_52.cpp", "text_w24_7.cpp", "text_w24_11.cpp", "text_w23_5.cpp"):
        change("src/re/game/" + name, '#include "re.h"',
               '#include "re.h"\n#include "fw_platoon_ui.h"')
    hud = "src/re/game/text_4a.cpp"
    _function(root, hud, "4a7160", lambda c: _replace(c, "8, 0x307c,", "8, 0x4540,"), change)

    def build_hud(code):
        code = _replace(code, "    obj_set_flag4_list_4056a0(obj, 1);",
            "    fw031::platoon_ui::prepare_mission(self);\n    obj_set_flag4_list_4056a0(obj, 1);")
        start = code.index("    for (int i = 0; i < 21; ++i) {")
        end = code.index("    uint8_t* const base =", start)
        code = code[:start] + code[end:]
        code = _replace(code, "i < 0x15", "i < 28")
        code = _replace(code, "list_find_obj_by_10_405530(obj, i)",
                        "list_find_obj_by_10_405530(obj, 0x100 + i)")
        code = _replace(code, "0x44 + i * 4", "0x3100 + i * 4")
        return _replace(code, "base + 0x98 +", "base + 0x3180 +")
    _function(root, hud, "4ad2a0", build_hud, change)
    # Neither old global coordinate block can hold 28 entries safely.
    change(hud, 'float (&g_float_pairs_5b7918)[42] = re::global<float[42]>(0x5b7918);\n'
                'float (&g_float_pairs_5b78f8)[6] = re::global<float[6]>(0x5b78f8);',
                'float* const fw_ammo_positions=fw031::platoon_ui::ammunition_positions().data();\n'
                'float* const fw_special_positions=fw031::platoon_ui::specialist_positions().data();\n'
                'float* const fw_special_begin=fw_special_positions+24*2+1;\n'
                'float* const fw_special_end=fw_special_positions+28*2+1;')

    def scan(code):
        code = _states(code)
        code = _replace(code, "off < 0x248", "off < 0x264")
        return _replace(code, "i == 0 || i == 6 || i == 12", "i == 0 || i == 6 || i == 12 || i == 18")
    _function(root, hud, "4a9820", scan, change)
    for address in ("4acc00", "4ab0c0"):
        def patch_slots(code, address=address):
            code = _states(code)
            code = code.replace("i < 0x15", "i < 28").replace("0x44 + i * 4", "0x3100 + i * 4")
            if address == "4ab0c0":
                code = _replace(code, "                case 0x37:\n                case 0x38:",
                    "                case 0x3c:\n                case 0x3d:\n                case 0x3e:\n                case 0x3f:")
            return code
        _function(root, hud, address, patch_slots, change)
    for address in ("4ac7a0", "4ac960"):
        _function(root, hud, address, _states, change)

    def group_dispatch(code):
        start = code.index("    const uint32_t hi")
        end = code.index("\n}\nRE_HOOK", start)
        return code[:start] + """    if(n<1||n>4) return 0;
    int result=0;
    for(int member=0;member<7;++member) {
        const int index=fw031::platoon::squad_member(n-1,member);
        result=slot_dispatch_w8(at(p,0x4304+index*0x14),msg);
    }
    return result;""" + code[end:]
    _function(root, hud, "4ace30", group_dispatch, change)

    def buttons(code):
        return _replace(_states(code), "mov dword ptr [esp + 0x24], 0x15",
                        "mov dword ptr [esp + 0x24], 0x1c")
    _function(root, hud, "4ab6f0", buttons, change)

    def bars(code):
        code = _states(code)
        code = _replace(code, "        mov eax, 0x5b78fc\n        sub eax, 0x90",
                        "        mov eax, dword ptr [fw_special_positions]\n        add eax, 4")
        code = _replace(code, "mov esi, 0x5b7918", "mov esi, dword ptr [fw_ammo_positions]")
        code = _replace(code, "cmp ecx, 0x5b78fc", "cmp ecx, dword ptr [fw_special_begin]")
        return _replace(code, "cmp eax, 0x5b7914", "cmp eax, dword ptr [fw_special_end]")
    _function(root, hud, "4abe30", bars, change)

    # The disabled-career original rank renderer still needs the larger
    # roster and relocated widget pointers. Its x87 geometry is preserved.
    def original_rank(code):
        code = _replace(code, "cmp edi,0x248", "cmp edi,0x264")
        # Native pointer address is panel + rosterOffset - 0x1b0.
        code = _replace(code, "- 0x1b0", "+ 0x2f0c")
        return _replace(code, "    const int owner=global_5b7e90_field_94_4f0290();",
            "    fw031::platoon_ui::draw_mission_group(reinterpret_cast<void*>(surf),reinterpret_cast<void*>(panel));\n"
            "    const int owner=global_5b7e90_field_94_4f0290();")
    _function(root, hud, "4abdb0", original_rank, change)

    def commands(code):
        code = _states(code)
        patterns = (("cmp eax, 0x15", "cmp eax, 0x1c", 1),
                    ("cmp ecx, 0x15", "cmp ecx, 0x1c", 1),
                    ("cmp edi, 0x15", "cmp edi, 0x1c", 1),
                    ("mov dword ptr [esp + 0x10], 0x15", "mov dword ptr [esp + 0x10], 0x1c", 2),
                    ("mov ebx, 0x15", "mov ebx, 0x1c", 2))
        for old, new, count in patterns: code = _replace(code, old, new, count)
        return code
    _function(root, "src/re/game/text_4a_w201.cpp", "4a98f0", commands, change)

    def hud_message(code):
        code = _states(code)
        # 0x727 keyboard orders use a differently factored address for the same
        # permission word that 4ab6f0 writes: old +0xdc0 -> appended +0x4308.
        # Preserve its native gate; stale legacy data must neither discard an
        # available order nor authorize a forbidden one. Clicks use 0x81f.
        code = _replace(code, "lea edx, dword ptr [eax + eax*4 + 0x370]",
                        "lea edx, dword ptr [eax + eax*4 + 0x10c2]")
        code = _replace(code, "[ebp + 0x44]", "[ebp + 0x3100]")
        code = _replace(code, "mov ecx, 0xc1f", "mov ecx, 0x1150")
        for old, new, count in (("mov dword ptr [esp + 0x18], 0x15", "mov dword ptr [esp + 0x18], 0x1c", 1),
                              ("mov dword ptr [esp + 0x10], 0x15", "mov dword ptr [esp + 0x10], 0x1c", 1),
                              ("mov ebx, 0x15", "mov ebx, 0x1c", 2),
                              ("cmp eax, 0x15", "cmp eax, 0x1c", 1),
                              ("cmp esi, 0x23c", "cmp esi, 0x254", 1)):
            code = _replace(code, old, new, count)
        # Portrait IDs are disjoint from all existing command/group IDs.
        # Decode only the four portrait predicates and the drag operands.
        for label in ("L_4a85d9", "L_4a8651", "L_4a8b73", "L_4a8c5e"):
            start = code.index("    " + label + ":")
            end = code.index("        cmp eax, 0x14", start)
            chunk = code[start:end]
            anchor = "        mov eax, dword ptr [edi + 0x10]"
            chunk = _replace(chunk, anchor, anchor + "\n        sub eax, 0x100")
            code = code[:start] + chunk + code[end:]
        code = _replace(code, "cmp eax, 0x14", "cmp eax, 0x1b", 4)
        code = _replace(code, "    L_4a876f:\n", "    L_4a876f:\n        add eax, 0x100\n")
        code = _replace(code, "    L_4a8d6a:\n", "    L_4a8d6a:\n        add eax, 0x100\n")
        code = _replace(code, "        mov ecx, dword ptr [edi + 0x10]\n        mov esi, dword ptr [eax + ecx*4 + 0x1f4]",
            "        mov ecx, dword ptr [edi + 0x10]\n        sub ecx, 0x100\n        mov esi, dword ptr [eax + ecx*4 + 0x1f4]")
        code = _replace(code, "        mov edi, dword ptr [edi + 0x10]\n        test edi, edi",
            "        mov edi, dword ptr [edi + 0x10]\n        sub edi, 0x100\n        test edi, edi")
        code = _replace(code, "cmp edi, 0x11", "cmp edi, 0x17")
        code = _replace(code, "        mov eax, dword ptr [ecx + 0x10]\n        test eax, eax\n        jle L_4a8f63\n        cmp eax, 0x11",
            "        mov eax, dword ptr [ecx + 0x10]\n        sub eax, 0x100\n        test eax, eax\n        jle L_4a8f63\n        cmp eax, 0x17")
        return _replace(code, "    fw031::hud_refresh_metrics();\n    return fw_scale_original_fn_4a73d0",
            "    fw031::hud_refresh_metrics();\n"
            "    if(fw031::platoon_ui::mission_message(self,message,data)) return 0;\n"
            "    return fw_scale_original_fn_4a73d0")
    _function(root, "src/re/game/text_w24_7.cpp", "4a73d0", hud_message, change)

    prep = "src/re/game/text_52.cpp"
    _function(root, prep, "520b00", lambda c: _replace(c, "8, 0xd94", "8, 0x2000"), change)
    def prep_ranks(code):
        code = _replace(code, "local < 0x248", "local < 0x264")
        return _replace(code, "local - 0x1d8", "local + 0xc0c")
    _function(root, prep, "521840", prep_ranks, change)

    def entries(code):
        code = _replace(code, "a3 + 0x1c", "a3 + 0xe00")
        code = _replace(code, "idx - 0x24 < 0x15", "idx - 0x24 < 28")
        code = _replace(code, "idx >= 0x36 && idx <= 0x38", "idx >= 0x3c && idx <= 0x3f")
        code = _replace(code, "idx >= 0x36 && idx <= 0x39", "idx >= 0x3c && idx <= 0x3f")
        code = _replace(code, "list_find_obj_by_10_405530(at<void*>(a3, 0x18), idx - 2)",
                        "fw031::platoon_ui::preparation_arrow(at<void*>(a3,0x18),idx-0x3c,false)")
        code = _replace(code, "list_find_obj_by_10_405530(at<void*>(a3, 0x18), idx + 1)",
                        "fw031::platoon_ui::preparation_arrow(at<void*>(a3,0x18),idx-0x3c,true)")
        start = code.index("    void* const lst =")
        end = code.index("\n}\nRE_HOOK", start)
        return code[:start] + """    int free_slots=std::clamp(at(at<uint8_t*>(a3,0xd90),0x94),0,4);
    for(int i=0;i<4;++i) if(at<void*>(a2,0x254+i*4)) --free_slots;
    for(int i=0;i<4;++i) {
        const bool occupied=at<void*>(a2,0x254+i*4)!=nullptr;
        const bool available=occupied||free_slots>0;
        if(!occupied&&available) --free_slots;
        obj_set_flag4_4056e0(at<void*>(a3,0xe00+(24+i)*4),available?1:0);
    }""" + code[end:]
    _function(root, prep, "5215c0", entries, change)

    def prep_message(code):
        code = _replace(code, "entry_2b_message_520b60(", "fw_platoon_original_entry_2b_message_520b60(")
        code = _replace(code, "[ebx + 0x1c]", "[ebx + 0xe00]", 2)
        code = _replace(code, "[ebx + 0x70]", "[ebx + 0xe80]")
        code = _replace(code, "mov dword ptr [esp + 0x14], 0x15", "mov dword ptr [esp + 0x14], 0x1c")
        code = _replace(code, "cmp eax, 0x15", "cmp eax, 0x1c")
        code = _replace(code, "lea ecx, dword ptr [edi + 0x16]", "lea ecx, dword ptr [edi + 0x2dc]")
        # Run before rectangle placement so the increased frame height and
        # every new widget use the same origin and hit-test transform.
        anchor = "        push eax\n        mov dword ptr [ebx + 0x18], eax\n        call dword ptr [obj_set_flag4_list_4056a0]"
        code = _replace(code, anchor, "        mov dword ptr [ebx + 0x18], eax\n"
            "        push eax\n        pushfd\n        pushad\n        push ebx\n"
            "        call fw_platoon_prepare_preparation\n        add esp, 4\n        popad\n        popfd\n"
            "        call dword ptr [obj_set_flag4_list_4056a0]")
        code = _replace(code, "[edx + eax*4 + 0x16c]", "[edx + eax*4 + 0x184]")
        code = _replace(code, "[edx + eax*4 + 0x160]", "[edx + eax*4 + 0x178]")
        code = _replace(code, "        cmp eax, 0x3a\n        jl L_5210c4\n        cmp eax, 0x4e",
            "        sub eax, 0x300\n        cmp eax, 0\n        jl L_5210c4\n        cmp eax, 0x1b")
        code = _replace(code, "[edx + eax*4 + 0x10c]", "[edx + eax*4 + 0x1f4]")
        code = _replace(code, "    L_5210c4:\n", "    L_5210c4:\n        add eax, 0x300\n")
        # Drag classification follows the stable roster index from the
        # control's record, not colliding frame-specific widget numbers.
        code = _replace(code, "        mov eax, dword ptr [edi + 0x10]\n        cmp eax, 0x55\n        setge cl\n"
            "        cmp eax, 0x4c\n        jz L_5211bd\n        cmp eax, 0x4d\n        jz L_5211bd\n"
            "        cmp eax, 0x4e\n        jz L_5211bd",
            "        mov eax, dword ptr [edi + 0x64]\n        mov eax, dword ptr [eax + 0x9c]\n"
            "        cmp eax, 0x24\n        setl cl\n        cmp eax, 0x3c\n        jl fw_ui_target_ordinary\n"
            "        cmp eax, 0x40\n        jl L_5211bd\n    fw_ui_target_ordinary:")
        code = _replace(code, "        mov eax, dword ptr [eax + 0x10]\n        cmp eax, 0x4c\n"
            "        jz L_5211df\n        cmp eax, 0x4d\n        jz L_5211df\n        cmp eax, 0x4e\n        jz L_5211df",
            "        mov eax, dword ptr [eax + 0x64]\n        mov eax, dword ptr [eax + 0x9c]\n"
            "        cmp eax, 0x3c\n        jl fw_ui_source_ordinary\n        cmp eax, 0x40\n"
            "        jl L_5211df\n    fw_ui_source_ordinary:")
        hook = code.index("RE_HOOK(")
        return code[:hook] + """int __cdecl entry_2b_message_520b60(void* self,int context,uint32_t message,void* data,void* extra) {
    if(fw031::platoon_ui::preparation_message(self,message,data)) return 0;
    return fw_platoon_original_entry_2b_message_520b60(self,context,message,data,extra);
}
""" + code[hook:]
    path = "src/re/game/text_w24_11.cpp"
    change(path, '#include "fw_platoon_ui.h"', '#include "fw_platoon_ui.h"\n'
        'namespace {\nvoid __cdecl fw_platoon_prepare_preparation(void* panel) {\n'
        '    fw031::platoon_ui::prepare_preparation(panel);\n}\n'
        'void __cdecl fw_platoon_prepare_reserve(void* panel) {\n'
        '    fw031::platoon_ui::prepare_reserve(panel);\n}\n'
        'void __cdecl fw_platoon_prepare_briefing(void* panel) {\n'
        '    fw031::platoon_ui::prepare_briefing_panels(panel);\n}\n}\n')
    _function(root, path, "520b60", prep_message, change)

    def reserve_message(code):
        anchor = "        push eax\n        mov dword ptr [ebx + 0x18], eax\n        call dword ptr [obj_set_flag4_list_4056a0]"
        code = _replace(code, anchor, "        mov dword ptr [ebx + 0x18], eax\n"
            "        push eax\n        pushfd\n        pushad\n        push ebx\n"
            "        call fw_platoon_prepare_reserve\n        add esp, 4\n        popad\n        popfd\n"
            "        call dword ptr [obj_set_flag4_list_4056a0]")
        # Source can be any of the four deployed specialists. Stable roster
        # metadata also works after the active portrait IDs are relocated.
        code = _replace(code, "        mov edi, dword ptr [edi + 0x10]",
                        "        mov edi, dword ptr [ebp + 0x9c]")
        code = _replace(code, "cmp edi, 0x4c", "cmp edi, 0x3c")
        code = _replace(code, "        jz L_52074a\n        cmp edi, 0x4d\n"
            "        jz L_52074a\n        cmp edi, 0x4e\n        jnz L_52075c",
            "        jl L_52075c\n        cmp edi, 0x40\n        jge L_52075c")
        code = _replace(code, "    L_52074a:\n", "")
        return code
    _function(root, path, "5201d0", reserve_message, change)
    # The platoon name moves from the removed metal footer to the dark top
    # margin. Keep the existing centered native font, with a legible color.
    _function(root, "src/re/game/text_w23_2.cpp", "5207d0",
              lambda c: _replace(c, "push 0xff3b3b3b", "push 0xffcfe1ff"), change)

    def briefing_message(code):
        anchor = "        mov edi, dword ptr [edx + 0x10]\n        push 0x1\n        mov eax, dword ptr [edi + 0x10]"
        return _replace(code, anchor,
            "        pushfd\n        pushad\n        push esi\n"
            "        call fw_platoon_prepare_briefing\n        add esp, 4\n        popad\n        popfd\n" + anchor)
    _function(root, path, "51cc70", briefing_message, change)
    _function(root, "src/re/game/text_51.cpp", "51d660", lambda c: _replace(c,
        "    object_with_children_free_539ca0(obj);\n    return 1;",
        "    object_with_children_free_539ca0(obj);\n"
        "    fw031::platoon_ui::fit_tactical_map(p,out);\n    return 1;"), change)

    draw_path="src/re/game/text_w23_5.cpp"
    change(draw_path, '#include "fw_platoon_ui.h"', '#include "fw_platoon_ui.h"\n'
        'namespace {\nint __cdecl fw_platoon_count_deployed(void* platoon) {\n'
        '    if(!platoon) return 0;\n    int count=0;\n'
        '    for(int i=0;i<fw031::platoon::deployed_count;++i)\n'
        '        if(fw031::platoon_ui::ui_field<void*>(platoon,fw031::platoon::active_offset+i*4)) ++count;\n'
        '    return count;\n}\n'
        'int __cdecl fw_platoon_capacity_ok(void* panel) {\n'
        '    using fw031::platoon_ui::ui_field;\n'
        '    void* const controller=ui_field<void*>(panel,0);\n'
        '    void* const platoon=ui_field<void*>(controller,0x18);\n'
        '    void* const config=ui_field<void*>(panel,0xd90);\n'
        '    const int ordinary=re::orig<int __cdecl(void*)>(0x4b0590)(platoon);\n'
        '    const int specialists=re::orig<int __cdecl(void*)>(0x4b05b0)(platoon);\n'
        '    return fw031::platoon_ui::capacity_valid(ordinary,specialists,\n'
        '        ui_field<int>(config,0x90),ui_field<int>(config,0x94))?1:0;\n'
        '}\n}\n')
    def preparation_draw(code):
        code = _replace(code, "ui_draw_slot_panel_5213a0(", "fw_platoon_original_ui_draw_slot_panel_5213a0(")
        code = _replace(code, "        mov edx, dword ptr [ecx + 0x90]",
                        "        mov edx, dword ptr [ecx + 0x90]\n        add edx, dword ptr [ecx + 0x94]")
        code = _replace(code, "call dword ptr [count_used_table1f4_4b0590]",
                        "call fw_platoon_count_deployed",2)
        code = _replace(code, "        xor edx, edx\n        cmp eax, ecx\n        setle dl",
            "        push ecx\n        push esi\n        call fw_platoon_capacity_ok\n"
            "        add esp, 4\n        pop ecx\n        xor edx, edx\n        test eax, eax\n        setne dl")
        hook = code.index("RE_HOOK(")
        return code[:hook] + """int __cdecl ui_draw_slot_panel_5213a0(void* target,void* context,void* node) {
    const int result=fw_platoon_original_ui_draw_slot_panel_5213a0(target,context,node);
    fw031::platoon_ui::draw_preparation_group(target,node);
    return result;
}
""" + code[hook:]
    _function(root, draw_path, "5213a0", preparation_draw, change)
    (root / "fw_platoon_ui_tests.cpp").write_text((here / "test_platoon_ui.cpp").read_text(encoding="utf-8"),
                                                encoding="utf-8", newline="\n")
    (root / "fw_platoon_ui_render_tests.cpp").write_text(
        (here / "test_platoon_ui_render.cpp").read_text(encoding="utf-8"),encoding="utf-8",newline="\n")
    mock=root / "fw_platoon_ui_mock"
    mock.mkdir(exist_ok=True)
    (mock / "re.h").write_text((here / "test_platoon_ui_re.h").read_text(encoding="utf-8"),
                               encoding="utf-8",newline="\n")
    with (root / "CMakeLists.txt").open("a", encoding="utf-8") as file:
        file.write("\nadd_executable(fw_platoon_ui_tests fw_platoon_ui_tests.cpp)\n"
                   "target_include_directories(fw_platoon_ui_tests PRIVATE src/re/game)\n"
                   "add_executable(fw_platoon_ui_render_tests fw_platoon_ui_render_tests.cpp)\n"
                   "target_include_directories(fw_platoon_ui_render_tests PRIVATE fw_platoon_ui_mock src/re/game)\n")
