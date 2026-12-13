"""Enhance only the pinned native model-normal lighting output.

Do not change native light descriptors, transformed normals, shadow geometry,
fog/specular channels, vertex positions, materials, simulation or HUD.
"""
from pathlib import Path


def apply_visual_lighting(root, change):
    here=Path(__file__).resolve().parent
    for name in ("fw_visual_lighting.h","fw_visual_lighting_rules.h"):
        (root/"src/d3d/game"/name).write_text(
            (here/name).read_text(encoding="utf-8"),encoding="utf-8",newline="\n")
    (root/"src/d3d/game/fw_model_shadow_bridge.h").write_bytes(
        (here/"fw_model_shadow_bridge.h").read_bytes())
    path="src/d3d/game/d3d_08.cpp"
    change(path,'#include "../hook.h"',
           '''#include "../hook.h"
#include "fw_visual_lighting.h"
#include "fw_model_shadow_bridge.h"

// Optional, private, versioned bridge used only around a synchronous
// native model draw. All original exports and ordinals stay unchanged.
namespace {
thread_local fw031::model_shadow::ColorMask fw_receiver_mask,fw_ambient_mask;
thread_local fw031::model_shadow::LightProbe fw_light_probe;
}
extern "C" __declspec(dllexport) unsigned __cdecl FWShadowLightProbeV1(
    const void* vertices,const void* faces,unsigned count,const std::uint8_t*) noexcept {
    if(!vertices&&!faces&&!count) return fw_light_probe.finish()?1u:0u;
    return fw_light_probe.begin(vertices,faces,count)?1u:0u;
}
extern "C" __declspec(dllexport) unsigned __cdecl FWShadowShadeV1(
    const void* vertices,const void* faces,unsigned count,const std::uint8_t* factors) noexcept {
    if(!vertices&&!faces&&!count&&!factors) return fw_receiver_mask.clear();
    return fw_receiver_mask.begin(vertices,faces,count,factors)?1u:0u;
}
extern "C" __declspec(dllexport) unsigned __cdecl FWShadowShadeV2Ambient(
    const void* vertices,const void* faces,unsigned count,const std::uint8_t* factors) noexcept {
    if(!vertices&&!faces&&!count&&!factors) return fw_ambient_mask.clear();
    return fw_ambient_mask.begin(vertices,faces,count,factors)?1u:0u;
}''')
    # Attenuate only the copy of the authored constant ambient RGB, before
    # either native normal-dependent light addition. Leave the G6.1 fill
    # independent and keep every original light descriptor read-only.
    ambient_anchor='''    col[3] = amb[3];
    const float* zero = &g_float_zero_100231b0();
    x87_ambient_minus(g_10039fa8(), n, zero, g_100ba008(), col);'''
    change(path,ambient_anchor,ambient_anchor.replace('    const float* zero', '''    fw_light_probe.observe(g_100b9fec(),n);
    if(fw_ambient_mask.active()) {
        const auto factor=fw_ambient_mask.factor(g_100b9fec(),n);
        fw031::visual_lighting::occlude_authored_ambient(col,factor);
    }
    const float* zero'''))
    # Native 0x1000bd90 returns packed ARGB to the lit-model triangle paths.
    # Anchor the clamp and pack to this exact function. Only add bounded
    # ambient fill after native local lights and before the original clamp.
    before='''    for (int k = 0; k < 3; ++k) {
        if (col[k] > g_100231b8()) col[k] = 255.0f;
    }
    uint32_t out = 0;
    colour_float4_to_argb_10015a60()(col, &out);
    return out;
}
D3D_HOOK(0x1000bd90, light_colour_for_normal_1000bd90, "83 ec 10 a1 d0 9f 03 10");'''
    after='''    fw031::visual_lighting::add_model_ambient_fill(col, amb);
    for (int k = 0; k < 3; ++k) {
        if (col[k] > g_100231b8()) col[k] = 255.0f;
    }
    uint32_t out = 0;
    colour_float4_to_argb_10015a60()(col, &out);
    const auto graded=fw031::visual_lighting::grade_model_light(out);
    return fw_receiver_mask.active()?fw_receiver_mask.apply(g_100b9fec(),n,graded):graded;
}
D3D_HOOK(0x1000bd90, light_colour_for_normal_1000bd90, "83 ec 10 a1 d0 9f 03 10");'''
    change(path,before,after)
    (root/"fw_visual_lighting_tests.cpp").write_text(
        (here/"test_visual_lighting.cpp").read_text(encoding="utf-8"),
        encoding="utf-8",newline="\n")
    with (root/"CMakeLists.txt").open("a",encoding="utf-8") as file:
        file.write("\nadd_executable(fw_visual_lighting_tests fw_visual_lighting_tests.cpp)\n"
                   "target_include_directories(fw_visual_lighting_tests PRIVATE src/d3d/game)\n"
                   "target_compile_features(fw_visual_lighting_tests PRIVATE cxx_std_20)\n"
                   "if(MSVC)\n    target_compile_options(fw_visual_lighting_tests PRIVATE /W4 /WX)\nendif()\n")
