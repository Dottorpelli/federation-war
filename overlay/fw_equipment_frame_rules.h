#pragma once

#include <algorithm>
#include <array>
#include <cstddef>

namespace fw031::equipment_frame {

struct Rectangle { int x=0,y=0,width=0,height=0; };
struct Slice { Rectangle source{},destination{}; };
struct Slices { std::array<Slice,5> values{}; std::size_t count=0; };

// interface.b2d UnitEquipFront and its device-selection highlight both
// contain an obsolete two-device bracket. Retain the stock column above it
// and form one continuous bracket around the four unchanged 32px controls.
inline constexpr Rectangle native_bracket{186,290,40,43};
inline constexpr Rectangle device_bracket{128,290,142,43};
inline constexpr int bracket_cap_width=8;
inline constexpr int front_frame_index=23;
inline constexpr int selected_front_frame_index=39;

constexpr bool native_right_quad(Rectangle r) noexcept {
    return r.x==180&&r.width==105&&
        ((r.y==152&&r.height==181)||(r.y==274&&r.height==57));
}

inline Slices expand_device_bracket(Rectangle bitmap) {
    Slices result;
    if(!native_right_quad(bitmap)) return result;
    const int split_y=native_bracket.y;
    const int bottom=bitmap.y+bitmap.height;
    const auto add=[&](Rectangle source,Rectangle destination) {
        if(source.width>0&&source.height>0&&destination.width>0&&destination.height>0)
            result.values[result.count++]={source,destination};
    };
    // Nothing above the assigned-device row moves, including all three stock
    // icons, their scrollbar surround and the angled connector into the row.
    add({bitmap.x,bitmap.y,bitmap.width,split_y-bitmap.y},
        {bitmap.x,bitmap.y,bitmap.width,split_y-bitmap.y});
    const int target_right=device_bracket.x+device_bracket.width;
    add({target_right,split_y,bitmap.x+bitmap.width-target_right,bottom-split_y},
        {target_right,split_y,bitmap.x+bitmap.width-target_right,bottom-split_y});

    const int cap=bracket_cap_width;
    const int height=std::min(bottom,native_bracket.y+native_bracket.height)-split_y;
    add({native_bracket.x,split_y,cap,height},
        {device_bracket.x,split_y,cap,height});
    add({native_bracket.x+cap,split_y,native_bracket.width-2*cap,height},
        {device_bracket.x+cap,split_y,device_bracket.width-2*cap,height});
    add({native_bracket.x+native_bracket.width-cap,split_y,cap,height},
        {device_bracket.x+device_bracket.width-cap,split_y,cap,height});
    return result;
}

} // namespace fw031::equipment_frame
