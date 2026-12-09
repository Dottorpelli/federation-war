#pragma once
#include "re.h"
#include "fw_hud_scale_rules.h"
#include "fw_hud_texture.h"
#include <windows.h>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <cstring>

namespace fw031 {
template<class T> inline T& hud_field(void* p,int off) {
    return *reinterpret_cast<T*>(static_cast<uint8_t*>(p)+off);
}
using HudPhysicalFn=uint32_t(__cdecl*)(void*,void*,uint32_t,uint32_t,uint32_t);
struct HudPhysicalBinding { void* table=nullptr; HudPhysicalFn original=nullptr; };
struct HudScaleState {
    bool configured=false,transforming=false,logical_hit=false;
    bool detail_enabled=true,compact=true;
    int requested=100,percent=100,draw_percent=100;
    float physical_width=0.f,physical_height=0.f;
    // Only the two dimension fields are read through this metrics proxy.
    // It is never installed as an owner, display, camera, or renderer.
    std::array<uint32_t,6> metrics{};
    hud::ViewRegistry views;
    std::array<HudPhysicalBinding,8> bindings{};
};
inline HudScaleState& hud_scale_state() { static HudScaleState state; return state; }
inline bool hud_install_physical_hook(void* display);
inline void hud_refresh_metrics() {
    auto& s=hud_scale_state();
    if(!s.configured) {
        char path[MAX_PATH]{};
        const DWORD length=GetFullPathNameA("FederationWar\\ui.ini",MAX_PATH,path,nullptr);
        if(length&&length<MAX_PATH) {
            s.requested=static_cast<int>(GetPrivateProfileIntA("HUD","ScalePercent",100,path));
            s.compact=GetPrivateProfileIntA("HUD","Compact",1,path)!=0;
            s.detail_enabled=GetPrivateProfileIntA("HUD","Detail",1,path)!=0;
        }
        s.configured=true;
    }
    void* const display=re::orig<void* __cdecl()>(0x402450)();
    if(!display) return;
    const float width=hud_field<float>(display,0x10);
    const float height=hud_field<float>(display,0x14);
    if(!(width>0.f&&height>0.f&&width<32768.f&&height<32768.f)) return;
    s.physical_width=width;
    s.physical_height=height;
    const int requested=hud::configured_percent(s.requested,s.compact);
    s.percent=hud::effective_percent(requested,static_cast<int>(width),static_cast<int>(height));
    // Installation precedes every proxy read. Failure retains native layout,
    // native input coordinates, and native drawing as one coherent fallback.
    const bool render_ready=s.percent==100||hud_install_physical_hook(display);
    s.percent=hud::effective_percent(requested,static_cast<int>(width),static_cast<int>(height),render_ready);
    const float logical_width=hud::to_logical(width,s.percent);
    const float logical_height=hud::to_logical(height,s.percent);
    std::memcpy(&s.metrics[4],&logical_width,4);
    std::memcpy(&s.metrics[5],&logical_height,4);
}
// Called from naked assembly with possible live x87 intermediates: this getter
// only returns an address. Refreshing metrics happens at the C++ entry wrappers.
inline uint8_t* __cdecl hud_display_metrics() {
    return reinterpret_cast<uint8_t*>(hud_scale_state().metrics.data());
}
inline bool hud_active() {
    return hud_scale_state().views.active();
}
inline bool hud_detail_enabled() {
    return hud_scale_state().detail_enabled;
}
inline int hud_percent_for_view(void* view) {
    auto& s=hud_scale_state();
    if(s.percent==100) return 100;
    for(int depth=0;view&&depth<32;++depth,view=hud_field<void*>(view,0x48))
        if(s.views.contains(view)) return s.percent;
    return 100;
}
inline int hud_raster_percent_for_view(void* view) {
    const int draw=std::max(hud_percent_for_view(view),hud_scale_state().draw_percent);
    if(!view) return draw;
    void* const display=hud_field<void*>(view,0x50);
    return hud_display_raster_percent(display,draw);
}
inline void hud_unregister_view(void* view) {
    hud_scale_state().views.remove(view);
}
inline uint32_t __cdecl hud_physical_polygon(void* display,void* vertices,uint32_t count,
                                           uint32_t textures,uint32_t texture) {
    auto& s=hud_scale_state();
    void* const reference=display?hud_field<void*>(display,0x74):nullptr;
    void* const table=reference?hud_field<void*>(reference,8):nullptr;
    HudPhysicalFn original=nullptr;
    for(const auto& binding:s.bindings) if(binding.table==table) { original=binding.original; break; }
    if(!original) return 0;
    if(s.draw_percent==100||s.transforming||!vertices||!count||textures>8||count>16384)
        return original(display,vertices,count,textures,texture);
    const size_t stride=0x14u+8u*textures;
    const size_t bytes=stride*count;
    alignas(4) std::array<uint8_t,4096> stack;
    uint8_t* copy=bytes<=stack.size()?stack.data():static_cast<uint8_t*>(std::malloc(bytes));
    if(!copy) return original(display,vertices,count,textures,texture);
    std::memcpy(copy,vertices,bytes);
    // Native physical FVF records contain color at +4, x/y/z at +8/+12/+16.
    // Texture coordinates, color, depth, and the caller's buffer stay intact.
    hud::scale_physical_vertices(copy,count,stride,s.draw_percent);
    s.transforming=true;
    const uint32_t result=original(display,copy,count,textures,texture);
    s.transforming=false;
    if(copy!=stack.data()) std::free(copy);
    return result;
}
inline bool hud_install_physical_hook(void* display) {
    if(!display) return false;
    void* const reference=hud_field<void*>(display,0x74);
    void* const table=reference?hud_field<void*>(reference,8):nullptr;
    if(!table) return false;
    auto& slot=hud_field<HudPhysicalFn>(table,0xec);
    auto& s=hud_scale_state();
    HudPhysicalBinding* target=nullptr;
    for(auto& binding:s.bindings) if(binding.table==table) { target=&binding; break; }
    if(slot==hud_physical_polygon) return target&&target->original;
    if(!slot) return false;
    if(!target) for(auto& binding:s.bindings) if(!binding.table) { target=&binding; break; }
    if(!target) return false;
    // display_create_5351e0 copies this dispatch table into a heap allocation.
    // Check access anyway so a differing driver cannot leave half-scaled UI.
    DWORD protection=0;
    if(!VirtualProtect(&slot,sizeof(slot),PAGE_READWRITE,&protection)) return false;
    target->table=table;
    target->original=slot;
    slot=hud_physical_polygon;
    DWORD ignored=0;
    VirtualProtect(&slot,sizeof(slot),protection,&ignored);
    return true;
}
inline void* __cdecl hud_view_create(int order,int depth,const int* rect,const int* origin,
                                    int type,int* camera,uint8_t* display,uint8_t* parent,
                                    int flags,int* extra) {
    hud_refresh_metrics();
    void* const view=re::orig<void* __cdecl(int,int,const int*,const int*,int,int*,uint8_t*,uint8_t*,int,int*)>(
        0x535ce0)(order,depth,rect,origin,type,camera,display,parent,flags,extra);
    if(!view) return nullptr;
    auto& s=hud_scale_state();
    s.views.add(view);
    re::log("FW mission HUD: layout=%d%%, logical=%.1fx%.1f, native_display=%.0fx%.0f, raster_density=%d%%, configured=%d%% Compact=%d",
        s.percent,hud::to_logical(s.physical_width,s.percent),hud::to_logical(s.physical_height,s.percent),
        s.physical_width,s.physical_height,hud_display_raster_percent(display,s.percent),s.requested,s.compact?1:0);
    return view;
}
struct HudDrawScope {
    int previous;
    explicit HudDrawScope(void* view):previous(hud_scale_state().draw_percent) {
        hud_refresh_metrics();
        hud_scale_state().draw_percent=hud_percent_for_view(view);
    }
    explicit HudDrawScope(int percent):previous(hud_scale_state().draw_percent) {
        hud_scale_state().draw_percent=percent;
    }
    ~HudDrawScope() { hud_scale_state().draw_percent=previous; }
};
// Used only for direct minimap reads. World/camera device fields are never edited.
inline int __cdecl hud_mouse_coordinate(int value) {
    return hud::mouse_coordinate(value,hud_scale_state().percent);
}
inline float __cdecl hud_mouse_delta(int value) {
    return hud::to_logical(static_cast<float>(value),hud_scale_state().percent);
}
inline void hud_input_point(int& x,int& y) {
    hud_refresh_metrics();
    if(!hud_active()||hud_scale_state().logical_hit) return;
    x=hud_mouse_coordinate(x);
    y=hud_mouse_coordinate(y);
}
// This predicate is also called by world picking with physical coordinates.
// The minimap's own two call sites have already converted their local reads.
inline int __cdecl hud_big_map_hit_logical(int x,int y) {
    auto& s=hud_scale_state();
    const bool saved=s.logical_hit;
    s.logical_hit=true;
    const int result=re::orig<int __cdecl(int,int)>(0x4f5900)(x,y);
    s.logical_hit=saved;
    return result;
}
inline uint32_t hud_float_bits(float value) {
    uint32_t bits; std::memcpy(&bits,&value,4); return bits;
}
inline float hud_bits_float(uint32_t value) {
    float result; std::memcpy(&result,&value,4); return result;
}
}  // namespace fw031
