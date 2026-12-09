#pragma once
#include "fw_platoon_layout.h"
#include <array>
#include <algorithm>
#include <cstddef>

namespace fw031::platoon_ui {
// Appended storage. All legacy fixed fields retain their original addresses.
inline constexpr int mission_pointers_offset=0x3100;
inline constexpr int mission_records_offset=0x3180;
inline constexpr int mission_states_offset=0x4300;
inline constexpr int mission_allocation_size=0x4540;
inline constexpr int preparation_pointers_offset=0x0e00;
inline constexpr int preparation_records_offset=0x0e80;
inline constexpr int preparation_allocation_size=0x2000;
inline constexpr int mission_portrait_first_id=0x100;
inline constexpr int mission_fourth_group_id=0x200;
inline constexpr int preparation_portrait_first_id=0x300;
inline constexpr int preparation_fourth_group_id=0x210;
inline constexpr int preparation_fourth_down_id=0x211;
inline constexpr int preparation_fourth_up_id=0x212;
inline constexpr int preparation_capacity_id=0x213;
inline constexpr int portrait_size=32;
inline constexpr int row_spacing=40;
inline constexpr int added_frame_height=40;
inline constexpr int preparation_header_reduction=4;
inline constexpr int preparation_header_height=41;
inline constexpr int reserve_frame_height=265;
inline constexpr int briefing_body_top=12;
inline constexpr int briefing_body_height=220;
inline constexpr int briefing_height_reduction=36;
struct Position { int x=0,y=0; };
struct Rectangle { int x=0,y=0,width=0,height=0; };
constexpr bool intersects(Rectangle a,Rectangle b) {
    return a.x<b.x+b.width&&b.x<a.x+a.width&&a.y<b.y+b.height&&b.y<a.y+a.height;
}
inline constexpr Rectangle preparation_counter{75,28,47,8};
inline constexpr Rectangle preparation_auto_select{308,13,34,18};
inline constexpr Rectangle preparation_title{60,11,135,9};
inline constexpr Rectangle preparation_equipment_label{214,20,92,8};
inline constexpr Rectangle reserve_title{52,6,226,9};
inline constexpr Rectangle briefing_map_slot{54,12,220,220};
inline constexpr Rectangle xenograph_picture{38,18,252,128};
inline constexpr Rectangle xenograph_name{56,165,234,14};
inline constexpr Rectangle xenograph_description{39,182,251,48};
inline constexpr Rectangle preparation_sidebar_button{26,69,12,126};
inline constexpr Rectangle mission_sidebar_button{28,29,10,132};
inline constexpr int mission_frame_width=321;
inline constexpr int mission_frame_height=178;
inline constexpr int preparation_frame_width=366;
inline constexpr int preparation_frame_height=215;

// The native atlas contains the original three squad numerals. Repeat only
// the portrait grid: the narrow left ribbon needs a straight-body extension,
// while the four numerals are drawn separately over their native backing.
struct BitmapSlice { Rectangle source{},destination{}; };
struct BitmapSlices { std::array<BitmapSlice,64> values{}; std::size_t count=0; };
constexpr Rectangle group_number_backing(bool preparation,int row) {
    return preparation?Rectangle{44,57-preparation_header_reduction+40*row,12,15}:
                       Rectangle{42,24+40*row,10,13};
}
inline BitmapSlices squad_background_slices(Rectangle bitmap,int original_height,bool preparation,
                                            bool number_backings=false) {
    BitmapSlices result;
    if(bitmap.width<=0||bitmap.height<=0) return result;
    const int reduction=preparation?preparation_header_reduction:0;
    const int header=preparation?preparation_header_height:0;
    const int cut=original_height-added_frame_height;
    const auto add=[&](int left,int right,int top,int bottom,int destination_top,int destination_height) {
        const int x=std::max(bitmap.x,left),x2=std::min(bitmap.x+bitmap.width,right);
        const int y=std::max(bitmap.y,top),y2=std::min(bitmap.y+bitmap.height,bottom);
        if(x2<=x||y2<=y||bottom<=top) return;
        const int dy=destination_top+(y-top)*destination_height/(bottom-top);
        const int dy2=destination_top+(y2-top)*destination_height/(bottom-top);
        result.values[result.count++]={{x,y,x2-x,y2-y},{x,dy,x2-x,dy2-dy}};
    };
    // Keep the entire angled top border and shrink only its header by four
    // pixels. This frees the original reserve's complete last-row bevel.
    if(header) add(bitmap.x,bitmap.x+bitmap.width,0,header,0,header-reduction);
    const int ribbon_cut=preparation?99:70;
    add(bitmap.x,42,header,ribbon_cut,header-reduction,ribbon_cut-header);
    add(bitmap.x,42,ribbon_cut-1,ribbon_cut,ribbon_cut-reduction,added_frame_height);
    add(bitmap.x,42,ribbon_cut,original_height,ribbon_cut+added_frame_height-reduction,
        original_height-ribbon_cut);
    add(42,bitmap.x+bitmap.width,header,cut,header-reduction,cut-header);
    add(42,bitmap.x+bitmap.width,cut-added_frame_height,cut,cut-reduction,added_frame_height);
    add(42,bitmap.x+bitmap.width,cut,original_height,cut+added_frame_height-reduction,
        original_height-cut);
    if(!number_backings) return result;
    // HUD panels are translucent. Painting a clean texel over an old digit
    // would leave that digit visible underneath; remove its source quad area
    // first. Label rectangles are wholly inside the unscaled grid bands.
    for(int row=0;row<platoon::squad_count;++row) {
        const Rectangle hole=group_number_backing(preparation,row);
        BitmapSlices clipped;
        for(std::size_t i=0;i<result.count;++i) {
            const auto& slice=result.values[i];
            const Rectangle d=slice.destination;
            if(!intersects(d,hole)) { clipped.values[clipped.count++]=slice; continue; }
            const int x=std::max(d.x,hole.x),right=std::min(d.x+d.width,hole.x+hole.width);
            const int y=std::max(d.y,hole.y),bottom=std::min(d.y+d.height,hole.y+hole.height);
            const auto keep=[&](Rectangle piece) {
                if(piece.width<=0||piece.height<=0) return;
                const Rectangle source{
                    slice.source.x+(piece.x-d.x)*slice.source.width/d.width,
                    slice.source.y+(piece.y-d.y)*slice.source.height/d.height,
                    piece.width*slice.source.width/d.width,piece.height*slice.source.height/d.height};
                clipped.values[clipped.count++]={source,piece};
            };
            keep({d.x,d.y,d.width,y-d.y});
            keep({d.x,bottom,d.width,d.y+d.height-bottom});
            keep({d.x,y,x-d.x,bottom-y});
            keep({right,y,d.x+d.width-right,bottom-y});
        }
        result=clipped;
    }
    return result;
}
constexpr Position group_number_center(bool preparation,int row) {
    return preparation?Position{50,65-preparation_header_reduction+40*row}:
                       Position{47,31+40*row};
}
constexpr int preparation_y(int original_y) { return original_y-preparation_header_reduction; }
inline BitmapSlices reserve_background_slices(Rectangle bitmap) {
    BitmapSlices result;
    const auto add=[&](int top,int bottom,int shift) {
        const int y=std::max(bitmap.y,top),end=std::min(bitmap.y+bitmap.height,bottom);
        if(end>y) result.values[result.count++]={{bitmap.x,y,bitmap.width,end-y},
            {bitmap.x,y+shift,bitmap.width,end-y}};
    };
    add(0,reserve_frame_height-5,0);
    add(268,269,reserve_frame_height-5-268); // original blue grid closing edge
    add(297,301,reserve_frame_height-301);
    return result;
}
constexpr int briefing_panel_y(int y) {
    return y<=briefing_body_top?y:(y<268?
        briefing_body_top+(y-briefing_body_top)*briefing_body_height/256:y-briefing_height_reduction);
}
inline BitmapSlices briefing_background_slices(Rectangle bitmap) {
    BitmapSlices result;
    const auto add=[&](int top,int bottom) {
        const int y=std::max(bitmap.y,top),end=std::min(bitmap.y+bitmap.height,bottom);
        if(end<=y) return;
        result.values[result.count++]={{bitmap.x,y,bitmap.width,end-y},
            {bitmap.x,briefing_panel_y(y),bitmap.width,briefing_panel_y(end)-briefing_panel_y(y)}};
    };
    add(0,12);
    add(12,268);
    add(268,301);
    return result;
}
constexpr int xenograph_panel_y(int y) {
    return y<=12?y:(y<190?12+(y-12)*142/178:y-briefing_height_reduction);
}
inline BitmapSlices xenograph_background_slices(Rectangle bitmap) {
    BitmapSlices result;
    const auto add=[&](int top,int bottom) {
        const int y=std::max(bitmap.y,top),end=std::min(bitmap.y+bitmap.height,bottom);
        if(end<=y) return;
        result.values[result.count++]={{bitmap.x,y,bitmap.width,end-y},
            {bitmap.x,xenograph_panel_y(y),bitmap.width,xenograph_panel_y(end)-xenograph_panel_y(y)}};
    };
    add(0,12);
    add(12,190);
    add(190,301);
    return result;
}
static_assert(reserve_frame_height+preparation_frame_height==480);

// Vertical subdivision of a native bitmap quad. Source UVs stay inside the
// original quad, including signed dv. Inserting a row before the final 40px
// preserves the real bottom border instead of repeating it through a portrait.
struct VerticalSlice { int source_y=0,destination_y=0,height=0; float v=0,dv=0; };
struct VerticalSlices { std::array<VerticalSlice,3> values{}; std::size_t count=0; };
inline VerticalSlices insert_background_row(int y,int height,float v,float dv,int original_height) {
    VerticalSlices result;
    if(height<=0||original_height<added_frame_height*2) return result;
    const int cut=original_height-added_frame_height;
    const auto append_slice=[&](int source_top,int source_bottom,int offset) {
        const int top=std::max(y,source_top);
        const int bottom=std::min(y+height,source_bottom);
        if(bottom<=top) return;
        result.values[result.count++]={top,top+offset,bottom-top,
            v+dv*static_cast<float>(top-y)/static_cast<float>(height),
            dv*static_cast<float>(bottom-top)/static_cast<float>(height)};
    };
    append_slice(y,cut,0);
    append_slice(cut-added_frame_height,cut,added_frame_height);
    append_slice(cut,y+height,added_frame_height);
    return result;
}
constexpr int squad_for_slot(int slot) {
    return slot<0||slot>=platoon::deployed_count?-1:
        (slot<platoon::ordinary_count?slot/6:slot-platoon::ordinary_count);
}
constexpr int native_template_slot(int slot) {
    // The fourth squad uses the second squad's ordinary placeholders. Slot0
    // has the lieutenant's distinct backing in the preparation resources.
    return slot<0||slot>=platoon::deployed_count?-1:
        (slot<18?slot:(slot<24?slot-12:18+(slot-24)%3));
}
constexpr int mission_slot_from_id(int id) {
    const int slot=id-mission_portrait_first_id;
    return slot>=0&&slot<platoon::deployed_count?slot:-1;
}
constexpr Position mission_position(int slot) {
    constexpr std::array<int,6> columns{54,97,132,167,202,237};
    const int squad=squad_for_slot(slot);
    if(squad<0) return {-1,-1};
    return {slot<platoon::ordinary_count?columns[static_cast<std::size_t>(slot%6)]:280,
            12+row_spacing*squad};
}
constexpr Position preparation_position(int slot) {
    constexpr std::array<int,6> columns{60,105,142,178,215,252};
    const int squad=squad_for_slot(slot);
    if(squad<0) return {-1,-1};
    return {slot<platoon::ordinary_count?columns[static_cast<std::size_t>(slot%6)]:309,
            preparation_y(49)+row_spacing*squad};
}
constexpr bool ordinary_drag_slot(int slot) {
    // The lieutenant keeps native protection against dragging out of slot0.
    return slot>0&&slot<platoon::ordinary_count;
}
constexpr bool capacity_valid(int ordinary,int specialists,int ordinary_max,int specialist_max) {
    return ordinary>=0&&specialists>=0&&ordinary<=ordinary_max&&specialists<=specialist_max;
}
static_assert(mission_pointers_offset>=0x307c);
static_assert(mission_pointers_offset+platoon::deployed_count*4<=mission_records_offset);
static_assert(mission_records_offset+platoon::deployed_count*0xa0<=mission_states_offset);
static_assert(mission_states_offset+platoon::deployed_count*0x14<=mission_allocation_size);
static_assert(preparation_pointers_offset>=0xd94);
static_assert(preparation_pointers_offset+platoon::deployed_count*4<=preparation_records_offset);
static_assert(preparation_records_offset+platoon::deployed_count*0xa0<=preparation_allocation_size);
} // namespace fw031::platoon_ui
