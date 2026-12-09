#pragma once
#include "fw_visual_terrain_rules.h"
#include <windows.h>

namespace fw031::terrain_hd {
struct Settings {
    bool configured=false,enabled=false;
    int percent=150;
};
inline Settings& settings() {
    static Settings value;
    if(!value.configured) {
        value.configured=true;
        char path[MAX_PATH]{};
        const DWORD length=GetFullPathNameA("FederationWar\\visuals.ini",MAX_PATH,path,nullptr);
        if(length && length<MAX_PATH) {
            value.enabled=GetPrivateProfileIntA("Visuals","Enabled",0,path)!=0 &&
                GetPrivateProfileIntA("Geometry","Enabled",0,path)!=0;
            value.percent=detail_percent(static_cast<int>(GetPrivateProfileIntA(
                "Geometry","TerrainDetailPercent",150,path)));
        }
    }
    return value;
}
inline float native_render_factor(float native) {
    const auto& config=settings();
    return render_factor(native,config.enabled,config.percent);
}
} // namespace fw031::terrain_hd
