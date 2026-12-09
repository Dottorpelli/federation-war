#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace fw031::hud {
struct Point { float x=0.f,y=0.f; };
struct Rect { float left=0.f,top=0.f,right=0.f,bottom=0.f; };
// Previous cumulative builds shipped 150%. The explicit compact policy changes
// only that stock value; custom percentages and 0 (automatic) keep their meaning.
// Compact=0 retains the old 150% layout without editing the saved percentage.
inline int configured_percent(int requested,bool compact) {
    return compact&&requested==150?100:requested;
}
inline int effective_percent(int requested,int width,int height,bool rendering_available=true) {
    if(!rendering_available) return 100;
    if(width<=0||height<=0) return 100;
    int desired=requested;
    if(desired==0) {
        desired=width>=1920&&height>=1440?200:
            width>=1280&&height>=900?150:
            width>=1024&&height>=720?125:100;
    }
    desired=std::max(100,std::min(200,desired));
    const int fit=std::max(100,std::min(width*100/640,height*100/480));
    return std::min(desired,fit);
}
inline float to_logical(float physical,int percent) {
    return percent==100?physical:physical*100.f/static_cast<float>(percent);
}
inline float to_physical(float logical,int percent) {
    return percent==100?logical:logical*static_cast<float>(percent)*0.01f;
}
// Source-detail selection uses the allocated raster, not the saved game mode.
// Frontend SPPD_Modify can restore the latter after allocating a different size.
// This does not change layout, input coordinates or the mission HUD transform.
inline int raster_density_percent(int draw_percent,float logical_width,float logical_height,
                                  int raster_width,int raster_height) {
    const int base=std::clamp(draw_percent,100,200);
    if(!std::isfinite(logical_width)||!std::isfinite(logical_height)||
       logical_width<=0.f||logical_height<=0.f||logical_width>16384.f||logical_height>16384.f||
       raster_width<=0||raster_height<=0||raster_width>16384||raster_height>16384) return base;
    const double ratio=std::max(static_cast<double>(raster_width)/logical_width,
                                static_cast<double>(raster_height)/logical_height);
    return static_cast<int>(std::ceil(std::clamp(static_cast<double>(base)*ratio,100.0,1200.0)));
}
inline int mouse_coordinate(int physical,int percent) {
    return percent==100?physical:static_cast<int>(static_cast<int64_t>(physical)*100/percent);
}
inline Point to_logical(Point p,int percent) {
    return {to_logical(p.x,percent),to_logical(p.y,percent)};
}
inline Point to_physical(Point p,int percent) {
    return {to_physical(p.x,percent),to_physical(p.y,percent)};
}
inline Rect to_logical(Rect r,int percent) {
    return {to_logical(r.left,percent),to_logical(r.top,percent),
            to_logical(r.right,percent),to_logical(r.bottom,percent)};
}
inline Point clamp_tooltip(Point p,float width,float height,float screen_w,float screen_h) {
    return {std::max(0.f,std::min(p.x,screen_w-width)),
            std::max(0.f,std::min(p.y,screen_h-height))};
}
struct ViewRegistry {
    std::array<void*,8> roots{};
    bool contains(void* view) const {
        if(!view) return false;
        for(void* root:roots) if(root==view) return true;
        return false;
    }
    bool add(void* view) {
        if(!view) return false;
        if(contains(view)) return true;
        for(void*& root:roots) if(!root) { root=view; return true; }
        return false;
    }
    void remove(void* view) { for(void*& root:roots) if(root==view) root=nullptr; }
    bool active() const { for(void* root:roots) if(root) return true; return false; }
};
inline void scale_physical_vertices(uint8_t* copy,uint32_t count,size_t stride,int percent) {
    if(percent==100) return;
    for(uint32_t i=0;i<count;++i) {
        float xy[2];
        std::memcpy(xy,copy+stride*i+8,sizeof(xy));
        xy[0]=to_physical(xy[0],percent);
        xy[1]=to_physical(xy[1],percent);
        std::memcpy(copy+stride*i+8,xy,sizeof(xy));
    }
}
}  // namespace fw031::hud
