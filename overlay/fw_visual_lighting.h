#pragma once
#include "fw_visual_lighting_rules.h"
#include <windows.h>

namespace fw031::visual_lighting {

struct Settings {
    ToneCurve tone{};
    unsigned ambient_fill=0u;
};

inline const Settings& settings() {
    // Read once. Missing INI or master disabled preserves native ARGB exactly.
    // Existing HD installations get the mild default without rewriting files.
    static const Settings configured=[] {
        char path[MAX_PATH]{};
        const DWORD length=GetFullPathNameA("FederationWar\\visuals.ini",MAX_PATH,path,nullptr);
        if(!length||length>=MAX_PATH||
           GetPrivateProfileIntA("Visuals","Enabled",0,path)==0||
           GetPrivateProfileIntA("Lighting","Enabled",1,path)==0)
            return Settings{};
        const auto tone=GetPrivateProfileIntA("Lighting","ToneStrength",default_strength,path);
        // An older installation explicitly selecting zero tone retains its
        // old lighting unless it explicitly opts into the independent fill.
        const auto fill=GetPrivateProfileIntA("Lighting","AmbientFillStrength",
            tone==0u?0u:default_fill_strength,path);
        return Settings{ToneCurve{tone},fill_strength_or_default(fill)};
    }();
    return configured;
}
inline std::uint32_t grade_model_light(std::uint32_t native_argb) noexcept {
    return settings().tone.apply(native_argb);
}

inline void add_model_ambient_fill(float* total,const float* authored) noexcept {
    const auto strength=settings().ambient_fill;
    if(strength) apply_ambient_fill(total,authored,strength);
}

} // namespace fw031::visual_lighting
