"""Install the optional x86 D3D7 scene bridge after the career overlays."""
from pathlib import Path


def apply_modern(root, change):
    root = Path(root)
    here = Path(__file__).resolve().parent
    for name in ("legacy_scene.h", "modern_client.h", "frame.h", "scene_pixels.h"):
        (root / "src/d3d/game" / name).write_bytes((here / name).read_bytes())

    # A missing optional export (including an original driver) is a no-op.
    # No borrowed DLL pointer is kept across a driver or mode change.
    relay = '''
namespace {
void fw_modern_signal(void* driver, const float* view, unsigned event) noexcept {
    const auto dll=GetModuleHandleA("D3D.dll");
    if (!dll) return;
    auto address=GetProcAddress(dll,"FWModernSceneV1");
    if (!address) address=GetProcAddress(dll,"_FWModernSceneV1");
    using Signal=void(__cdecl*)(void*,const float*,unsigned);
    Signal send=nullptr;
    static_assert(sizeof(send)==sizeof(address));
    std::memcpy(&send,&address,sizeof send);
    if (send) send(driver,view,event);
}
}
'''
    path = "src/re/game/text_54.cpp"
    anchor = '#include "fw_contact_shadows.h"'
    change(path, anchor, anchor + '\n#include <cstring>\n' + relay)
    anchor = '    fw031::contact_shadows::Pass fw_shadow_pass(scene,reinterpret_cast<void*>(g_data_5c69ec),'
    change(path, anchor, '''    if (g_flag_5ad10c==1) {
        const auto* fw_view_matrix=reinterpret_cast<const float*>(g_matrix_8628a0);
        const bool fw_single_world=scene&&scene==re::orig<std::uint8_t* __cdecl()>(0x4f0080)()&&
            fw031::contact_shadows::ViewInverse(fw_view_matrix).valid();
        fw_modern_signal(dev,
                         fw_single_world?fw_view_matrix:nullptr,1u);
    }
''' + anchor)

    path = "src/re/game/frame.cpp"
    anchor = '#include "fw_hud_scale.h"'
    change(path, anchor, anchor + '\n#include <cstring>\n' + relay)
    anchor = '                    NodeDrawState ret;'
    change(path, anchor, '''                    // Before the first registered, visible mission HUD root.
                    if (fw031::hud_scale_state().views.contains(n)) fw_modern_signal(nullptr,nullptr,2u);
''' + anchor)

    path = "src/d3d/game/d3d_08.cpp"
    change(path, '#include "fw_ui_density.h"', '#include "fw_ui_density.h"\n#include "legacy_scene.h"')
    anchor = '''    if (!bn) return 0;
    const int32_t idx = static_cast<int32_t>(u32(node) - at<uint32_t>(at<uint8_t*>(node, 0x14), 0x2c)) >> 5;'''
    change(path, anchor, anchor + '''
    if (at<void*>(node,0x14)==at<void*>(dev,0x164)) fw::modern::legacy::hud_draw(dev);''')

    # Physical HUD can be flushed before the UI tree callback, particularly
    # after the opening flyover. Finish the world before activating HUD state.
    anchor = 'int __cdecl feature_flush_10009dc0(uint8_t* f, int draw) {'
    change(path, anchor, anchor + '''
    auto& fw_scene=fw::modern::legacy::scene();
    if (draw && fw_scene.owner && fw_scene.world && !fw_scene.attempted &&
        at<void*>(fw_scene.owner,0x164)==f && at<void*>(f,0x3c)==fw_scene.owner &&
        at<uint32_t>(f,0xc) && list_first_10015fd0()(&at<uint32_t>(f,0x34))) {
        fw::modern::legacy::before_physical_hud(fw_scene.owner);
    }''')
    path = "src/d3d/game/d3d_00.cpp"
    change(path, '#include "fw_ui_density.h"', '#include "fw_ui_density.h"\n#include "legacy_scene.h"')
    anchor = '    return device_begin_scene_10004320(display) ? 1 : -1;'
    change(path, anchor, '''    const int fw_started=device_begin_scene_10004320(display);
    fw::modern::legacy::begin(fw_started==1?display:nullptr);
    return fw_started ? 1 : -1;''')
    anchor = '                             at<uint32_t>(vp, 0x58), 1.0f, 0u);'
    change(path, anchor, anchor + '\n    if (hr>=0 && (flags&3u)) fw::modern::legacy::clear(display,flags);')
    anchor = '''int __cdecl end_scene_10003670(void* obj) {
    uint8_t* display = display_of(obj);
    features_flush_opaque_10009eb0()(display);
    features_flush_sorted_10009f70()(display);
    feature_flush_10009dc0()(at<uint32_t>(display, 0x164), 1);'''
    change(path, anchor, '''int __cdecl end_scene_10003670(void* obj) {
    uint8_t* display = display_of(obj);
    if (fw::modern::legacy::eligible(display)) {
        // A mission without a registered HUD root can reach this boundary
        // with physical HUD vertices still in the native feature queue.
        features_flush_no_hud_10009f00()(display);
        features_flush_sorted_10009f70()(display);
        fw::modern::legacy::resolve_before_hud(device_end_scene_10004360,device_begin_scene_10004320);
    } else {
        features_flush_opaque_10009eb0()(display);
        features_flush_sorted_10009f70()(display);
    }
    feature_flush_10009dc0()(at<uint32_t>(display, 0x164), 1);
    fw::modern::legacy::end();''')
    anchor = '// Export SPPD_EndScene: 0x10009eb0, 0x10009f70, 0x10009dc0([display + 0x164], 1), einmal SetTexture(0, 0), dann alle'
    change(path, anchor, '''// Shared first-HUD boundary. eligible claims this scene before another
// flush can enter this function. The HUD callbacks execute after the
// no-HUD and sorted passes, restoring the native blend and texture state.
static void fw_finish_world(void* owner, fw::modern::legacy::Boundary where) noexcept {
    if (!fw::modern::legacy::eligible(owner,where)) return;
    features_flush_no_hud_10009f00()(owner);
    features_flush_sorted_10009f70()(owner);
    fw::modern::legacy::resolve_before_hud(device_end_scene_10004360,device_begin_scene_10004320);
}
void fw::modern::legacy::before_physical_hud(void* owner) noexcept {
    fw_finish_world(owner,fw::modern::legacy::Boundary::physical_hud);
}
// Synchronous handoff. No change to native driver ordinals.
extern "C" __declspec(dllexport) void __cdecl FWModernSceneV1(
        void* driver, const float* view, unsigned event) noexcept {
    if (!fw::modern::client::enabled()) return;
    auto* const owner=fw::modern::legacy::scene().owner;
    if (event==1u) fw::modern::legacy::world(driver,view);
    else if (event==2u) fw_finish_world(owner,fw::modern::legacy::Boundary::registered_hud);
}

''' + anchor)
