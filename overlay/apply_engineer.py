"""Tune the native Lay Mines action. Keep the original action and stock accounting."""
from pathlib import Path


def apply_engineer(root, change):
    here = Path(__file__).resolve().parent
    head = "fw_engineer.h"
    (root/"src/re/game"/head).write_bytes((here/head).read_bytes())
    path = "src/re/game/text_42.cpp"
    include = '#include "fw_career_runtime.h"'
    change(path, include, include+'\n#include "fw_engineer.h"')
    # Both the approach check and the action use the same career-aware range.
    anchor = "    return fw_range_with_command(platoon,s,weapon,native,command);"
    change(path, anchor, """    const float range=fw_range_with_command(platoon,s,weapon,native,command);
    if(fw031::engineer::eligible(fw031::enabled(),at<int>(weapon,0x1c),at<int>(actor,0x1c),
                                fw031::equipment::unit_type(s)))
        return fw031::engineer::extend(range);
    return range;""")
    anchor = "int __cdecl range_flag_update_4235f0("
    change(path, anchor, """// No equipment writes and no inherited bonus from another soldier.
fw031::engineer::Placement fw_engineer_placement(void* item,float span,float spread) {
    using namespace fw031::engineer;
    auto* actor=at<void*>(item,0xf8);
    const auto kind=at<int>(item,0x1c);
    const float reach=at<float>(item,0x88),rate=at<float>(item,0x90),cost=at<float>(item,0x98);
    const auto basic=settings(false,reach,rate,cost,span,spread);
    if(!fw031::enabled()||kind!=ability||!actor||!suit(at<int>(actor,0x1c))) return basic;
    const auto id=at<int>(actor,0x10);
    auto* soldier=fw_active_slot(fw_active_platoon(),id);
    if(!soldier||!eligible(true,kind,at<int>(actor,0x1c),fw031::equipment::unit_type(soldier))||
       re::orig<void* __cdecl(int)>(0x49ad60)(id)!=actor||
       list_first(static_cast<uint8_t*>(actor)+0xd0)!=item) return basic;
    const auto profile=settings(true,reach,rate,cost,span,spread);
    if(profile.negative_count==cost) return basic;
    auto result=profile;
    result.reach=fw_range_for_owner(actor,item,reach);
    return result;
}

""" + anchor)
    path = "src/re/game/text_w24_4.cpp"
    source = (root/path).read_text(encoding="utf-8")
    first = source.index("__declspec(naked) int __cdecl entry_dc_message_463580(")
    last = source.index("RE_HOOK(0x463580,", first)
    old = source[first:last]
    body = old

    def replace(token, value):
        nonlocal body
        if body.count(token) != 1:
            raise RuntimeError("Unexpected engineer callback layout at " + token)
        body = body.replace(token, value)

    replace("entry_dc_message_463580(", "fw_engineer_native(")
    replace("void* /*a5*/) {", "void* /*a5*/, fw031::engineer::Placement* /*profile*/) {")
    # Win32 cdecl. Local frame 0xb0 + four saved registers. Argument six
    # lives at esp+0xd8. Retain every register across these operand loads.
    def operand(token, instruction, offset, extra=0):
        replace(token, f"""push eax
        mov eax, dword ptr [esp + {0xdc + extra:#x}]
        {instruction} dword ptr [eax + {offset:#x}]
        pop eax""")

    operand("fld dword ptr [ecx + 0x88]", "fld", 0)
    operand("fdiv dword ptr [ecx + 0x90]", "fdiv", 4)
    operand("fld dword ptr [ecx + 0x98]", "fld", 8)
    replace("mov dword ptr [esp + 0x1c], 0xc0f00000", """push eax
        mov eax, dword ptr [esp + 0xdc]
        mov eax, dword ptr [eax + 0xc]
        mov dword ptr [esp + 0x20], eax
        pop eax""")
    operand("fmul dword ptr ds:[0x55c370]", "fmul", 20)
    # After the placement event the four cdecl arguments are still pushed.
    # Retain the single unmodified stock debit below L_463a50.
    replace("""fld dword ptr [eax + 0x98]
        fchs
        fdivr dword ptr ds:[0x55c4e4]""", """push eax
        mov eax, dword ptr [esp + 0xec]
        fld dword ptr [eax + 0x8]
        fchs
        fdivr dword ptr [eax + 0x10]
        pop eax""")
    operand("fld dword ptr [edx + 0x98]", "fld", 8)
    # Exhaustion of the game object pool must not dereference a missing
    # object. Charge once on partial success, zero on a declined first item.
    replace("call dword ptr [message_deliver]", """call dword ptr [message_deliver]
        test eax, eax
        jnz fw_item_ready
        add esp, 0x14
        mov edi, dword ptr [esp + 0x2c]
        cmp dword ptr [esp + 0x30], 0
        jnz L_463a50
        jmp L_463aa5
    fw_item_ready:
        push edx
        mov edx, dword ptr [esp + 0xf0]
        inc dword ptr [edx + 0x18]
        pop edx""")
    # At fw_item_ready the original call has 20 bytes of arguments on the
    # stack, plus our saved EDX. Count allocations even on partial success.
    # Preserve the table entry's original ABI and keep action data stack-local.
    wrapper = """
int __cdecl entry_dc_message_463580(void* self,int arg,uint32_t msg,void* data,void* extra) {
    if(msg!=0x23c) return fw_engineer_native(self,arg,msg,data,extra,nullptr);
    if(!self||!data) return 0x100;
    auto* handler=fw031::field<void*>(self,0x2c);
    if(!handler) return 0x100;
    auto* state=fw031::field<void*>(handler,8);
    if(!state) return 0x100;
    auto* item=fw031::field<void*>(state,0);
    if(!item) return 0x100;
    auto values=fw_engineer_placement(item,re::global<const float>(0x55c4e4),
                                            re::global<const float>(0x55c370));
    const auto result=fw_engineer_native(self,arg,msg,data,extra,&values);
    if(result==1) {
        static unsigned samples=0;
        if(++samples<=4u)
            re::log("FW Lay Mines | count=%u requested=%.0f range=%.2f rate=%.3f span=%.2f\\n",
                    values.placed,-values.negative_count,values.reach,values.rate,values.span);
    }
    return result;
}
"""
    change(path, old, body+wrapper)
    change(path, '#include "re.h"', '''#include "re.h"
#include "fw_career_runtime.h"
#include "fw_engineer.h"
fw031::engineer::Placement fw_engineer_placement(void*,float,float);''')
    if body.count("fadd dword ptr [edi + 0x98]")!=1 or body.count("fld dword ptr [eax + 0x98]")!=1:
        raise RuntimeError("Unexpected native action debit")

    # Run the production callback in the existing Win32 test binary. Only
    # external engine calls and immutable game constants are substituted.
    for address, name in (("55c30c","fw_one"),("55c324","fw_zero"),("55c6d0","fw_angle"),
                          ("55c340","fw_fraction"),("55c418","fw_height")):
        body=body.replace("ds:[0x"+address+"]","["+name+"]")
    if "ds:[" in body:
        raise RuntimeError("Unbound constant in placement test")
    import re
    body=re.sub(r"call dword ptr \[(\w+)\]",r"call mock_\1",body)
    fixture=(here/"test_engineer.in.cpp").read_text(encoding="utf-8")
    (root/"fw_engineer_test.cpp").write_text(fixture.replace("@NATIVE@",body),encoding="utf-8",newline="\n")
    change("CMakeLists.txt","add_executable(fw_extra_medals_tests fw_extra_medals_tests.cpp)",
           "add_executable(fw_extra_medals_tests fw_extra_medals_tests.cpp fw_engineer_test.cpp)")
    change("fw_extra_medals_tests.cpp","int main() {","void test_engineer();\nint main() {\n    test_engineer();")
