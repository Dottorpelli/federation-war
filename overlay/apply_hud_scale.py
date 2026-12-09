"""Mission-only logical HUD canvas for the pinned native v0.3.1 overlay.

No renderer resolution, world view, input device, or camera dimensions change.
Only the three known mission UI view roots and their widget trees opt in.
"""
from pathlib import Path
from typing import Callable
import re


def _function(root: Path, path: str, address: str, transform, change) -> None:
    text = (root / path).read_text(encoding="utf-8")
    marker = f"// FUNCTION: STTA 0x{address}\n"
    if text.count(marker) != 1:
        raise RuntimeError(f"{path}: missing unique function {address}")
    start = text.index(marker)
    hook = re.search(rf'RE_HOOK\(0x{address},[^\n]+\);', text[start:])
    if not hook:
        raise RuntimeError(f"{path}: missing hook {address}")
    end = start + hook.end()
    old = text[start:end]
    new = transform(old)
    if new == old:
        raise RuntimeError(f"{path}: no scale patch at {address}")
    change(path, old, new)


def _dimensions(code: str, expected: int, getter: str = "sub_402450") -> str:
    # Replace only getters whose returned EAX is actually read for dimensions.
    # Getter calls that feed view creation, asset loading, or a driver keep the
    # real display pointer. Other functions in the large assembly TU are untouched.
    lines = code.splitlines(keepends=True)
    changed = 0
    for i, line in enumerate(lines):
        if f"call dword ptr [{getter}]" not in line:
            continue
        for following in lines[i + 1:i + 13]:
            if re.search(r"\bcall\b", following):
                break
            if re.search(r"\[eax \+ 0x1[04]\]", following):
                lines[i] = line.replace(f"[{getter}]", "[fw_hud_metrics_display]")
                changed += 1
                break
            if re.search(r"\b(?:mov|lea|pop) eax,", following):
                break
    if changed != expected:
        raise RuntimeError(f"HUD metrics anchor count {changed}, expected {expected}")
    return "".join(lines)


def _message(code: str, name: str, empty_signature: bool = False) -> str:
    original = "fw_scale_original_" + name
    declaration = f"__declspec(naked) int __cdecl {name}("
    code = code.replace(declaration, f"__declspec(naked) int __cdecl {original}(", 1)
    if empty_signature:
        code = code.replace(f"{original}()", f"{original}(void*,int,uint32_t,void*,void*)", 1)
    hook = code.index("RE_HOOK(")
    wrapper = f"""int __cdecl {name}(void* self,int context,uint32_t message,void* data,void* extra) {{
    fw031::hud_refresh_metrics();
    return {original}(self,context,message,data,extra);
}}
"""
    return code[:hook] + wrapper + code[hook:]


def _mouse_reads(code: str, expected: int) -> str:
    # Preserve flags and every general register around the local conversion.
    # The original input device is never modified. The destination register's
    # saved pushad slot is the only result that replaces an original MOV.
    slots = {"eax": "0x1c", "ecx": "0x18", "edx": "0x14"}
    pattern = r"        mov (eax|ecx|edx), dword ptr \[(eax|ecx|edx|esi|edi) \+ (0x28c|0x290)\]"
    def replace(match):
        target = match.group(1)
        return match.group(0) + f"""
        pushfd
        pushad
        push {target}
        call dword ptr [fw_hud_mouse_coordinate]
        add esp, 0x4
        mov dword ptr [esp + {slots[target]}], eax
        popad
        popfd"""
    code, count = re.subn(pattern, replace, code)
    if count != expected:
        raise RuntimeError(f"HUD mouse anchor count {count}, expected {expected}")
    return code


def apply_hud_scale(root: Path, change: Callable[[str, str, str], None]) -> None:
    here = Path(__file__).resolve().parent
    for name in ("fw_hud_scale_rules.h", "fw_hud_scale.h", "fw_hud_texture.h"):
        (root / "src/re/game" / name).write_text((here / name).read_text(encoding="utf-8"),
                                               encoding="utf-8", newline="\n")
    files = ("frame.cpp", "text_40.cpp", "text_47.cpp", "text_4a.cpp", "text_4f.cpp",
             "text_53.cpp", "text_w24_7.cpp", "text_w24_9.cpp")
    for name in files:
        change("src/re/game/" + name, '#include "re.h"',
               '#include "re.h"\n#include "fw_hud_scale.h"')
    aliases = """
namespace {
auto* const fw_hud_metrics_display=&fw031::hud_display_metrics;
auto* const fw_hud_create_view=&fw031::hud_view_create;
auto* const fw_hud_mouse_coordinate=&fw031::hud_mouse_coordinate;
auto* const fw_hud_mouse_delta=&fw031::hud_mouse_delta;
auto* const fw_hud_big_hit_logical=&fw031::hud_big_map_hit_logical;
}
"""
    for name in ("text_w24_7.cpp", "text_w24_9.cpp"):
        change("src/re/game/" + name, '#include "fw_hud_scale.h"',
               '#include "fw_hud_scale.h"\n' + aliases)
    change("src/re/game/text_4a.cpp", '#include "fw_hud_scale.h"',
           '#include "fw_hud_scale.h"\nnamespace {\n'
           'auto* const fw_hud_metrics_display=&fw031::hud_display_metrics;\n}\n')

    # Rendering opt-in is scoped to the node, including its callbacks/children.
    # The physical polygon hook copies final vertices and changes x/y only.
    change("src/re/game/frame.cpp",
           "        auto* n = reinterpret_cast<SceneNode*>(it);",
           "        auto* n = reinterpret_cast<SceneNode*>(it);\n"
           "        fw031::HudDrawScope fw_hud_draw_scope(n);")
    change("src/re/game/text_53.cpp",
           "int __cdecl view_node_destroy_535f00(uint8_t* p) {\n    if (!p) return 0;",
           "int __cdecl view_node_destroy_535f00(uint8_t* p) {\n    if (!p) return 0;\n"
           "    fw031::hud_unregister_view(p);")

    def main_message(code):
        code = _dimensions(code, 6)
        if code.count("call dword ptr [view_node_create_535ce0]") != 1:
            raise RuntimeError("Main HUD view creation anchor mismatch")
        code = code.replace("call dword ptr [view_node_create_535ce0]",
                            "call dword ptr [fw_hud_create_view]", 1)
        return _message(code, "fn_4a73d0", True)
    _function(root, "src/re/game/text_w24_7.cpp", "4a73d0", main_message, change)
    _function(root, "src/re/game/text_w24_7.cpp", "4a90f0", lambda c: _dimensions(c, 3), change)

    def map_message(code, small):
        code = _dimensions(code, 8 if small else 6)
        if code.count("call dword ptr [view_node_create_535ce0]") != 1:
            raise RuntimeError("Tactical map view creation anchor mismatch")
        code = code.replace("call dword ptr [view_node_create_535ce0]",
                            "call dword ptr [fw_hud_create_view]", 1)
        code = _mouse_reads(code, 2 if small else 10)
        if small:
            # Keep fractional logical deltas: a 1px physical movement at 150%
            # is 2/3px in the map, so slow drags do not disappear into truncation.
            for offset in ("0x294", "0x298"):
                old = f"        fild dword ptr [eax + {offset}]"
                if code.count(old) != 1:
                    raise RuntimeError("Minimap drag anchor mismatch")
                code = code.replace(old, f"""        pushfd
        pushad
        push dword ptr [eax + {offset}]
        call dword ptr [fw_hud_mouse_delta]
        add esp, 0x4
        popad
        popfd""", 1)
        else:
            if code.count("call dword ptr [in_view_range_4f5900]") != 2:
                raise RuntimeError("Big-map local hit anchor mismatch")
            code = code.replace("call dword ptr [in_view_range_4f5900]",
                                "call dword ptr [fw_hud_big_hit_logical]")
        return _message(code, "entry_c6_message_4f7c90" if small else "entry_c7_message_4f5a10")
    _function(root, "src/re/game/text_w24_9.cpp", "4f5a10", lambda c: map_message(c, False), change)
    _function(root, "src/re/game/text_w24_9.cpp", "4f7c90", lambda c: map_message(c, True), change)
    _function(root, "src/re/game/text_w24_9.cpp", "4f6c80", lambda c: _dimensions(c, 1), change)

    def panel_layout(code):
        code = code.replace("display_get(0, nullptr, 0)", "fw031::hud_display_metrics()")
        return code.replace("void* p) {", "void* p) {\n    fw031::hud_refresh_metrics();", 1)
    _function(root, "src/re/game/text_4a.cpp", "4ad1f0", panel_layout, change)
    # Initial layout and the portrait health/ammo clipping rectangle also read
    # the dimensions directly, before/alongside the main layout refresh.
    _function(root, "src/re/game/text_4a.cpp", "4ad2a0",
              lambda c: c.replace("display_get(0, nullptr, 0)", "fw031::hud_display_metrics()"), change)
    _function(root, "src/re/game/text_4a.cpp", "4ad880",
              lambda c: c.replace("const int disp = display_get(0, nullptr, 0);",
                                  "void* const disp = fw031::hud_display_metrics();"), change)
    _function(root, "src/re/game/text_4a.cpp", "4abe30",
              lambda c: _dimensions(c, 2, "display_get"), change)
    def panel_hit(code):
        code = code.replace("display_ptr()", "fw031::hud_display_metrics()")
        return code.replace("int x, int y) {", "int x, int y) {\n    fw031::hud_input_point(x,y);", 1)
    _function(root, "src/re/game/text_4a.cpp", "4a72b0", panel_hit, change)
    def map_hit(code):
        code = code.replace("display_get()", "fw031::hud_display_metrics()")
        return code.replace("int a, int b) {", "int a, int b) {\n    fw031::hud_input_point(a,b);", 1)
    for address in ("4f5900", "4f7790"):
        _function(root, "src/re/game/text_4f.cpp", address, map_hit, change)

    def widget_hit(code):
        # A mixed root list may contain native dialogs and scaled mission views.
        # Convert each root widget independently; descendants inherit that
        # logical point once, without scaling again during recursive traversal.
        split = code.index("    for (void* node = list_last(list);")
        body = code[split:]
        body = re.sub(r"\ba8\b", "fw_point_x", body)
        body = re.sub(r"\ba9\b", "fw_point_y", body)
        old = """        float R[4] = {a2, a3, a4, a5};
        float fx = a6;
        float fv7 = a7;"""
        new = """        const int fw_percent=at<int>(node,0x50)==0?
            fw031::hud_percent_for_view(at<void*>(node,0x1c)):100;
        const float fw_point_x=fw031::hud::to_logical(a8,fw_percent);
        const float fw_point_y=fw031::hud::to_logical(a9,fw_percent);
        const auto fw_rect=fw031::hud::to_logical(fw031::hud::Rect{a2,a3,a4,a5},fw_percent);
        float R[4] = {fw_rect.left,fw_rect.top,fw_rect.right,fw_rect.bottom};
        float fx = fw031::hud::to_logical(a6,fw_percent);
        float fv7 = fw031::hud::to_logical(a7,fw_percent);"""
        if body.count(old) != 1:
            raise RuntimeError("Widget hit geometry anchor mismatch")
        body = body.replace(old, new, 1)
        body = body.replace("fx = a6 +", "fx = fw031::hud::to_logical(a6,fw_percent) +")
        body = body.replace("fv7 = a7 +", "fv7 = fw031::hud::to_logical(a7,fw_percent) +")
        return code[:split] + body
    _function(root, "src/re/game/text_40.cpp", "4047b0", widget_hit, change)

    def tooltip(code):
        name = "text_box_draw_47a330"
        original = "fw_scale_original_" + name
        code = code.replace(f"int __cdecl {name}(", f"int __cdecl {original}(", 1)
        index = code.index("RE_HOOK(")
        wrapper = """int __cdecl text_box_draw_47a330(void* tooltip,void* view,int text,int xb,int yb,int depth,int color) {
    fw031::hud_refresh_metrics();
    auto& scale=fw031::hud_scale_state();
    const int percent=fw031::hud_active()?scale.percent:100;
    if(percent==100||!tooltip||!view||!text)
        return fw_scale_original_text_box_draw_47a330(tooltip,view,text,xb,yb,depth,color);
    alignas(4) std::array<uint8_t,0x68> local_view;
    std::memcpy(local_view.data(),view,local_view.size());
    for(int offset=0x10;offset<=0x24;offset+=4)
        fw031::hud_field<float>(local_view.data(),offset)=fw031::hud::to_logical(
            fw031::hud_field<float>(view,offset),percent);
    void* const font=re::orig<void* __cdecl()>(0x402da0)();
    const int text_width=re::orig<int __cdecl(void*,const char*)>(0x5384b0)(
        font,reinterpret_cast<const char*>(text));
    const float width=static_cast<float>(text_width+fw031::hud_field<int>(tooltip,0x1f4)+
                                        fw031::hud_field<int>(tooltip,0x25c));
    const float height=static_cast<float>(fw031::hud_field<int>(tooltip,0x22c));
    const auto point=fw031::hud::clamp_tooltip(
        {fw031::hud::to_logical(fw031::hud_bits_float(static_cast<uint32_t>(xb)),percent),
         fw031::hud::to_logical(fw031::hud_bits_float(static_cast<uint32_t>(yb)),percent)},
        width,height,fw031::hud::to_logical(scale.physical_width,percent),
        fw031::hud::to_logical(scale.physical_height,percent));
    fw031::HudDrawScope scope(percent);
    return fw_scale_original_text_box_draw_47a330(tooltip,local_view.data(),text,
        static_cast<int>(fw031::hud_float_bits(point.x)),static_cast<int>(fw031::hud_float_bits(point.y)),
        depth,color);
}
"""
        return code[:index] + wrapper + code[index:]
    _function(root, "src/re/game/text_47.cpp", "47a330", tooltip, change)

    (root / "fw_hud_scale_tests.cpp").write_text((here / "test_hud_scale.cpp").read_text(encoding="utf-8"),
                                               encoding="utf-8", newline="\n")
    with (root / "CMakeLists.txt").open("a", encoding="utf-8") as file:
        file.write("\nadd_executable(fw_hud_scale_tests fw_hud_scale_tests.cpp)\n"
                   "target_include_directories(fw_hud_scale_tests PRIVATE src/re/game)\n")
