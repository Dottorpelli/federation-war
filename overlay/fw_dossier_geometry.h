#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace fw031::dossier_geometry {
struct Rect {float x=0,y=0,w=0,h=0;};
inline bool valid(Rect r) noexcept {
    return std::isfinite(r.x)&&std::isfinite(r.y)&&std::isfinite(r.w)&&std::isfinite(r.h)&&
        r.w>0.f&&r.h>0.f&&r.w<1024.f&&r.h<1024.f&&
        std::abs(r.x)<2048.f&&std::abs(r.y)<2048.f;
}
struct Columns {Rect label,value;};
struct Layout {
    std::array<Rect,3> tabs{};
    std::array<Columns,7> lines{};
    std::array<Rect,8> targets{}; // first row split for the two stat arrows
};

// UnitDescription has a 19-unit pitch and a shorter final gap. The text
// anchor ends at 266, but the metal plate begins at 201. Its bevel starts
// at 265. Work in the game's logical coordinates at every display density.
inline bool layout(const std::array<Rect,7>& anchors,Layout& result) noexcept {
    const auto first=anchors.front();
    const float step=anchors[1].y-first.y;
    if(!valid(first)||!std::isfinite(step)||step<12.f||step>64.f) return false;
    const float scale=step/19.f;
    const auto units=[scale](float value) {return std::round(value*scale);};
    const float edge=first.x+first.w;
    const float top=first.y-units(17);
    constexpr std::array<float,4> stops{{-86,-53,-19,13}};
    for(std::size_t i=0;i<result.tabs.size();++i) {
        const float left=edge+units(stops[i]);
        const float right=edge+units(stops[i+1]);
        result.tabs[i]={left,top,right-left,units(13)};
        if(!valid(result.tabs[i])) return false;
    }
    for(std::size_t i=0;i<anchors.size();++i) {
        const auto bar=anchors[i];
        if(!valid(bar)||std::abs(bar.x+bar.w-edge)>scale) return false;
        if(i) {
            const float distance=bar.y-anchors[i-1].y;
            if(distance<step*0.8f||distance>step*1.2f) return false;
        }
        // One pixel of planner padding above/below the nine-pixel native row.
        const float y=bar.y-units(1),height=units(11);
        const Rect label{edge-units(98),y,units(32),height};
        const Rect value{edge-units(65),y,units(65),height};
        if(!valid(label)||!valid(value)) return false;
        result.lines[i]={label,value};
        const float midpoint=value.x+std::floor(value.w*0.5f);
        const float hit_y=bar.y-units(2),hit_h=units(13);
        if(i==0) {
            result.targets[0]={label.x,hit_y,midpoint-label.x,hit_h};
            result.targets[1]={midpoint,hit_y,edge-midpoint,hit_h};
        } else result.targets[i+1]={label.x,hit_y,edge-label.x,hit_h};
    }
    return true;
}
inline Rect slice(Rect parent,float start,float end) noexcept {
    const auto left=std::round(parent.w*start/65.f);
    const auto right=std::round(parent.w*end/65.f);
    return {parent.x+left,parent.y,right-left,parent.h};
}
} // namespace fw031::dossier_geometry
