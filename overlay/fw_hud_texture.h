#pragma once
#include <windows.h>
#include <cstddef>
#include <cstdint>
#include "fw_hud_scale_rules.h"

namespace fw031 {
template<class T> inline T& hud_texture_field(void* p,int offset) {
    return *reinterpret_cast<T*>(static_cast<std::uint8_t*>(p)+offset);
}
inline int hud_display_raster_percent(void* display,int draw_percent) noexcept {
    if(!display) return draw_percent;
    void* const reference=hud_texture_field<void*>(display,0x74);
    void* const context=reference?hud_texture_field<void*>(reference,8):nullptr;
    if(!context) return draw_percent;
    return hud::raster_density_percent(draw_percent,hud_texture_field<float>(display,0x10),
        hud_texture_field<float>(display,0x14),hud_texture_field<int>(context,0x3ac),
        hud_texture_field<int>(context,0x3b0));
}
// TextureGetID may register a name even if the native surface could not be
// uploaded. Font/rank draw copies must not replace a valid original picture
// solely because an ID was returned. This is the pinned D3D display layout.
inline bool hud_texture_ready(void* display,uint32_t texture) noexcept {
    if(!display||texture>=0x400u) return false;
    void* const reference=hud_texture_field<void*>(display,0x74);
    void* const context=reference?hud_texture_field<void*>(reference,8):nullptr;
    void* const textures=context?hud_texture_field<void*>(context,0x178):nullptr;
    if(!textures||texture>=hud_texture_field<uint32_t>(textures,0x8014)) return false;
    auto* const entries=hud_texture_field<uint8_t*>(textures,0x8018);
    void* const surface=entries?hud_texture_field<void*>(entries+static_cast<size_t>(texture)*12u,8):nullptr;
    if(!surface) return false;
    void* const table=hud_texture_field<void*>(surface,0);
    if(!table) return false;
    using IsLost=HRESULT(__stdcall*)(void*);
    const auto is_lost=hud_texture_field<IsLost>(table,0x60);
    return is_lost&&is_lost(surface)>=0;
}
inline bool hud_get_texture_ready(void* display,const char* path,uint32_t& texture) noexcept {
    if(!display||!path||!*path) return false;
    size_t length=0;
    while(length<MAX_PATH&&path[length]) ++length;
    if(length>=MAX_PATH) return false; // Native loader uses MAX_PATH buffers.
    void* const reference=hud_texture_field<void*>(display,0x74);
    void* const context=reference?hud_texture_field<void*>(reference,8):nullptr;
    if(!context) return false;
    using GetTexture=int(__cdecl*)(void*,const char*,uint32_t*,int);
    using Preload=uint32_t(__cdecl*)(uint32_t);
    const auto get=hud_texture_field<GetTexture>(context,0x7c);
    const auto preload=hud_texture_field<Preload>(context,0x88);
    if(!get||!preload) return false;
    int result=0;
    {
        // GetTexture's last argument creates an ID; actual upload is controlled
        // by this separate native switch. Restore it even on an early return.
        struct Scope {
            Preload change;
            uint32_t previous;
            ~Scope() { change(previous); }
        } scope{preload,preload(1)};
        result=get(display,path,&texture,1);
    }
    // A lost surface keeps the original glyph until native renderer recovery
    // or display recreation. Do not Restore() an empty texture allocation.
    return result==1&&hud_texture_ready(display,texture);
}
} // namespace fw031
