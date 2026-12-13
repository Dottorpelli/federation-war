#pragma once
#include "fw_dossier_geometry.h"
#include <array>
#include <cmath>

namespace fw031::service {
inline constexpr int ribbon_rows=4;
inline constexpr int ribbon_controls=ribbon_rows+2;
struct RibbonLayout {
    // Ribbon rows first, then the previous and next page buttons.
    std::array<dossier_geometry::Rect,ribbon_controls> rects{};
};

inline bool ribbon_layout(dossier_geometry::Rect portrait,dossier_geometry::Rect badge,
                          dossier_geometry::Rect weapon,dossier_geometry::Rect armour,
                          RibbonLayout& out) noexcept {
    // UnitDescription positions the artwork by its top-left point. Some
    // layouts omit image dimensions, so use the native 32/64-unit artwork
    // and validate the shape of the column before adding any hit targets.
    for (const auto& r:{portrait,badge,weapon,armour}) {
        if (!std::isfinite(r.x)||!std::isfinite(r.y)||r.x<0||r.y<0||
            r.x>=2048||r.y>=2048||(r.x==0&&r.y==0&&r.w==0&&r.h==0)) return false;
    }
    if (std::abs(portrait.x-badge.x)>3 || std::abs(weapon.x-armour.x)>3 ||
        std::abs(portrait.y-weapon.y)>4 || std::abs(armour.x-badge.x-72)>4 ||
        std::abs(armour.y-weapon.y-34)>2 || std::abs(badge.y-armour.y-35)>2) return false;
    // Keep a one-unit inset on either side of the armour column. The
    // controls use the exact same rectangles as the native image quads.
    const float x=armour.x+1, y=badge.y+1;
    if (x+30>2048 || badge.y+48>2048) return false;
    for (int i=0;i<ribbon_rows;++i)
        out.rects[i]={x,y+9.f*static_cast<float>(i),30,8};
    // Two units below the last bar, with two more clear of the lower bevel.
    out.rects[ribbon_rows]  ={armour.x+3, badge.y+38,12,10};
    out.rects[ribbon_rows+1]={armour.x+17,badge.y+38,12,10};
    return true;
}

class RibbonPage {
    int first=0, count=0;
public:
    void reset(int total) noexcept {
        first=0;
        count=(std::max)(0,total);
    }
    int index(int row) const noexcept {
        return row>=0&&row<ribbon_rows&&row<count-first ? first+row : -1;
    }
    bool can_turn(bool next) const noexcept {
        return next ? count-first>ribbon_rows : first>0;
    }
    bool turn(bool next) noexcept {
        if (!can_turn(next)) return false;
        first+=next?ribbon_rows:-ribbon_rows;
        return true;
    }
};
} // namespace fw031::service
