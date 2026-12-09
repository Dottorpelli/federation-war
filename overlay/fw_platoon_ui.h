#pragma once
#include "re.h"
#include "fw_platoon_ui_rules.h"
#include "fw_platoon_campaign_rules.h"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>
#include <cstdio>

namespace fw031::platoon_ui {
template<class T> inline T& ui_field(void* p,int offset) {
    return *reinterpret_cast<T*>(static_cast<unsigned char*>(p)+offset);
}
inline void* list_first(void* list) {
    return re::orig<void* __cdecl(void*)>(0x53c140)(list);
}
inline void* list_next(void* list,void* item) {
    return re::orig<void* __cdecl(void*,void*)>(0x53bf90)(list,item);
}
inline void* widget(void* list,int id) {
    return re::orig<void* __cdecl(void*,int)>(0x405530)(list,id);
}
inline void* button_data(void* button) {
    return re::orig<void* __cdecl(void*)>(0x405570)(button);
}
inline int dispatch(void* target,int message,void* data=nullptr,void* extra=nullptr) {
    return re::orig<int __cdecl(void*,int,void*,void*)>(0x5381c0)(target,message,data,extra);
}
inline void* allocate(std::size_t bytes) {
    return re::orig<void* __cdecl(int,int)>(0x5323e0)(re::global<int>(0x869d3c),static_cast<int>(bytes));
}
inline void append(void* list,void* entry) {
    re::orig<void* __cdecl(void*)>(0x53bf30)(entry);
    re::orig<int __cdecl(void*,void*)>(0x53c0e0)(list,entry);
}
inline void require_ui(bool good) {
    if(good) return;
    // A partial 28-slot interface must never continue with overlapping or
    // absent native controls. Use the same fatal-error path as the GUI loader.
    re::orig<void __cdecl(const char*,...)>(0x531f30)(
        "Federation War: unable to allocate the four-squad interface.");
    std::abort();
}
inline void position_widget(void* node,Position position) {
    ui_field<int>(node,0x20)=position.x;
    ui_field<int>(node,0x24)=position.y;
}
inline void* clone_button(void* list,void* source,int id) {
    if(void* found=widget(list,id)) return found;
    require_ui(source!=nullptr);
    void* item=allocate(0xc);
    require_ui(item!=nullptr);
    void* instance=ui_field<void*>(source,0xc);
    require_ui(instance!=nullptr);
    // Native GUI_PUSHBUTTON creation owns its message instance, hit-test
    // rectangle and graphics data. No memcpy of object/list ownership links.
    void* result=re::orig<void* __cdecl(int,void*,int,int,int,const void*,const void*,int,int,int*)>(
        0x404a30)(ui_field<int>(source,0x1c),ui_field<void*>(source,0x50),
            ui_field<int>(instance,0x14),0xc3,0x10,
            &ui_field<std::uint32_t>(source,0x40),&ui_field<std::uint32_t>(source,0x30),
            ui_field<int>(source,8),0,nullptr);
    require_ui(result!=nullptr);
    ui_field<int>(result,0x10)=id;
    // The native release handler admits a drop only when this destination
    // mask accepts the source drag type. The constructor initializes both
    // fields to zero, so a visual clone alone cannot receive equipment.
    ui_field<int>(result,0x14)=ui_field<int>(source,0x14);
    ui_field<std::uint32_t>(result,0x18)=ui_field<std::uint32_t>(source,0x18);
    for(int offset=0x20;offset<=0x2c;offset+=4)
        ui_field<int>(result,offset)=ui_field<int>(source,offset);
    ui_field<float>(result,0x48)=ui_field<float>(source,0x48);
    void* source_data=button_data(source);
    void* target_instance=ui_field<void*>(result,0xc);
    require_ui(source_data&&target_instance);
    dispatch(target_instance,0x844,&ui_field<unsigned char>(source_data,0x2c),reinterpret_cast<void*>(4));
    dispatch(target_instance,0x844,&ui_field<unsigned char>(source_data,0x60),reinterpret_cast<void*>(2));
    dispatch(target_instance,0x844,&ui_field<unsigned char>(source_data,0x94),reinterpret_cast<void*>(1));
    ui_field<void*>(item,8)=result;
    append(list,item);
    ++ui_field<int>(list,0x10);
    return result;
}
inline void extend_frame_tail(void* frame,int original_height,bool preparation=false,bool number_backings=false) {
    if(!frame||ui_field<int>(frame,0x50)!=original_height) return;
    void* list=&ui_field<unsigned char>(frame,0x58);
    std::array<void*,64> fragments{};
    std::size_t count=0;
    std::array<unsigned char,0x34> number_source{};
    bool have_number_source=false;
    for(void* node=list_first(list);node;node=list_next(list,node)) {
        if(preparation&&ui_field<std::uint32_t>(node,0x30)==0&&
           ui_field<int>(node,0x10)>=preparation_header_reduction)
            ui_field<int>(node,0x10)-=preparation_header_reduction;
        if(ui_field<int>(node,0x14)<=0||ui_field<int>(node,0x18)<=0||
           ui_field<std::uint32_t>(node,0x30)==0) continue;
        const Rectangle bitmap{ui_field<int>(node,0xc),ui_field<int>(node,0x10),
            ui_field<int>(node,0x14),ui_field<int>(node,0x18)};
        const int sample_x=preparation?44:41;
        const int sample_y=preparation?57:24;
        if(number_backings&&bitmap.x<=sample_x&&bitmap.x+bitmap.width>sample_x&&
           bitmap.y<=sample_y&&bitmap.y+bitmap.height>=sample_y+15) {
            std::memcpy(number_source.data(),node,0x34);
            have_number_source=true;
        }
        const float u=ui_field<float>(node,0x20),v=ui_field<float>(node,0x24);
        const float du=ui_field<float>(node,0x28),dv=ui_field<float>(node,0x2c);
        const auto slices=squad_background_slices(bitmap,original_height,preparation,number_backings);
        if(!slices.count) continue;
        // Clone before changing the first descriptor, so every fragment
        // retains the same native texture and horizontal UV interval.
        for(std::size_t index=slices.count;index>0;--index) {
            const auto& slice=slices.values[index-1];
            void* target=node;
            if(index>1) {
                require_ui(count<fragments.size());
                target=allocate(0x34);
                require_ui(target!=nullptr);
                std::memcpy(target,node,0x34);
                ui_field<int>(target,8)=0; // no duplicate named anchor
                fragments[count++]=target;
            }
            ui_field<int>(target,0xc)=slice.destination.x;
            ui_field<int>(target,0x10)=slice.destination.y;
            ui_field<int>(target,0x14)=slice.destination.width;
            ui_field<int>(target,0x18)=slice.destination.height;
            ui_field<float>(target,0x20)=u+du*static_cast<float>(slice.source.x-bitmap.x)/static_cast<float>(bitmap.width);
            ui_field<float>(target,0x24)=v+dv*static_cast<float>(slice.source.y-bitmap.y)/static_cast<float>(bitmap.height);
            ui_field<float>(target,0x28)=du*static_cast<float>(slice.source.width)/static_cast<float>(bitmap.width);
            ui_field<float>(target,0x2c)=dv*static_cast<float>(slice.source.height)/static_cast<float>(bitmap.height);
        }
    }
    for(std::size_t i=0;i<count;++i) append(list,fragments[i]);
    if(number_backings) {
        require_ui(have_number_source);
        void* source=number_source.data();
        const int sample_x=preparation?44:41;
        const int sample_y=preparation?57:24;
        for(int row=0;row<platoon::squad_count;++row) {
            void* target=allocate(0x34);
            require_ui(target!=nullptr);
            std::memcpy(target,source,0x34);
            const Rectangle backing=group_number_backing(preparation,row);
            ui_field<int>(target,8)=0;
            ui_field<int>(target,0xc)=backing.x;
            ui_field<int>(target,0x10)=backing.y;
            ui_field<int>(target,0x14)=backing.width;
            ui_field<int>(target,0x18)=backing.height;
            // Sample the empty left column inside the original label. This
            // retains its dark backing/scanlines without distributing assets.
            ui_field<float>(target,0x20)=ui_field<float>(source,0x20)+ui_field<float>(source,0x28)*
                (static_cast<float>(sample_x-ui_field<int>(source,0xc))+0.5f)/static_cast<float>(ui_field<int>(source,0x14));
            ui_field<float>(target,0x24)=ui_field<float>(source,0x24)+ui_field<float>(source,0x2c)*
                static_cast<float>(sample_y-ui_field<int>(source,0x10))/static_cast<float>(ui_field<int>(source,0x18));
            ui_field<float>(target,0x28)=0.0f;
            ui_field<float>(target,0x2c)=ui_field<float>(source,0x2c)*
                static_cast<float>(backing.height)/static_cast<float>(ui_field<int>(source,0x18));
            append(list,target);
        }
    }
    ui_field<int>(frame,0x50)=original_height+added_frame_height-
        (preparation?preparation_header_reduction:0);
}
inline void resize_sidebar_button(void* node,Rectangle rectangle) {
    require_ui(node!=nullptr);
    position_widget(node,{rectangle.x,rectangle.y});
    ui_field<int>(node,0x28)=rectangle.width;
    ui_field<int>(node,0x2c)=rectangle.height;
    void* data=button_data(node);
    require_ui(data!=nullptr);
    for(int offset:{0x2c,0x60,0x94}) {
        ui_field<int>(data,offset+0xc)=0;
        ui_field<int>(data,offset+0x10)=0;
        ui_field<int>(data,offset+0x14)=rectangle.width;
        ui_field<int>(data,offset+0x18)=rectangle.height;
    }
}
inline void trim_reserve_frame(void* frame) {
    if(!frame||ui_field<int>(frame,0x50)!=301) return;
    void* list=&ui_field<unsigned char>(frame,0x58);
    std::array<void*,8> fragments{};
    std::size_t count=0;
    for(void* item=list_first(list);item;item=list_next(list,item)) {
        if(ui_field<int>(item,8)==1000&&ui_field<std::uint32_t>(item,0x30)==0) {
            ui_field<int>(item,0xc)=reserve_title.x;
            ui_field<int>(item,0x10)=reserve_title.y;
            ui_field<int>(item,0x14)=reserve_title.width;
            ui_field<int>(item,0x18)=reserve_title.height;
        }
        if(ui_field<std::uint32_t>(item,0x30)==0) continue;
        const Rectangle bitmap{ui_field<int>(item,0xc),ui_field<int>(item,0x10),
            ui_field<int>(item,0x14),ui_field<int>(item,0x18)};
        const auto slices=reserve_background_slices(bitmap);
        const float v=ui_field<float>(item,0x24),dv=ui_field<float>(item,0x2c);
        if(!slices.count) { ui_field<int>(item,0x18)=0; continue; }
        for(std::size_t index=slices.count;index>0;--index) {
            const auto& slice=slices.values[index-1];
            void* target=item;
            if(index>1) {
                require_ui(count<fragments.size());
                target=allocate(0x34);
                require_ui(target!=nullptr);
                std::memcpy(target,item,0x34);
                ui_field<int>(target,8)=0;
                fragments[count++]=target;
            }
            ui_field<int>(target,0x10)=slice.destination.y;
            ui_field<int>(target,0x18)=slice.destination.height;
            ui_field<float>(target,0x24)=v+dv*static_cast<float>(slice.source.y-bitmap.y)/
                static_cast<float>(bitmap.height);
            ui_field<float>(target,0x2c)=dv*static_cast<float>(slice.source.height)/
                static_cast<float>(bitmap.height);
        }
    }
    for(std::size_t i=0;i<count;++i) append(list,fragments[i]);
    ui_field<int>(frame,0x50)=reserve_frame_height;
}
inline void prepare_reserve(void* panel) {
    void* controller=ui_field<void*>(panel,0);
    void* header=ui_field<void*>(controller,0x10);
    void* frames=ui_field<void*>(header,0xc);
    void* frame=ui_field<void*>(frames,0x48);
    require_ui(frame!=nullptr);
    // Body through y260 retains all six full portrait bevels. Follow it with
    // the original blue closing line and four-pixel metal bottom edge.
    trim_reserve_frame(frame);
    trim_reserve_frame(ui_field<void*>(frames,0x94));
}
inline void compact_briefing_frame(void* frame,void* buttons,bool tactical_map) {
    if(!frame||ui_field<int>(frame,0x50)==reserve_frame_height) return;
    require_ui(ui_field<int>(frame,0x4c)==313&&
        (ui_field<int>(frame,0x50)==300||ui_field<int>(frame,0x50)==301));
    void* list=&ui_field<unsigned char>(frame,0x58);
    std::array<void*,24> fragments{};
    std::size_t count=0;
    for(void* node=list_first(list);node;node=list_next(list,node)) {
        const Rectangle bitmap{ui_field<int>(node,0xc),ui_field<int>(node,0x10),
            ui_field<int>(node,0x14),ui_field<int>(node,0x18)};
        if(ui_field<std::uint32_t>(node,0x30)==0) {
            const int id=ui_field<int>(node,8);
            if(tactical_map&&ui_field<int>(node,8)==1) {
                ui_field<int>(node,0xc)=briefing_map_slot.x;
                ui_field<int>(node,0x10)=briefing_map_slot.y;
                ui_field<int>(node,0x14)=briefing_map_slot.width;
                ui_field<int>(node,0x18)=briefing_map_slot.height;
            } else if(!tactical_map&&id>=1&&id<=3) {
                const Rectangle box=id==1?xenograph_picture:(id==2?xenograph_name:xenograph_description);
                ui_field<int>(node,0xc)=box.x;
                ui_field<int>(node,0x10)=box.y;
                ui_field<int>(node,0x14)=box.width;
                ui_field<int>(node,0x18)=box.height;
            } else {
                ui_field<int>(node,0x10)=briefing_panel_y(bitmap.y);
                // Footer title font metrics stay native; only its anchor moves.
                if(ui_field<int>(node,8)!=1000)
                    ui_field<int>(node,0x18)=briefing_panel_y(bitmap.y+bitmap.height)-briefing_panel_y(bitmap.y);
            }
            continue;
        }
        const auto slices=tactical_map?briefing_background_slices(bitmap):xenograph_background_slices(bitmap);
        const float v=ui_field<float>(node,0x24),dv=ui_field<float>(node,0x2c);
        for(std::size_t index=slices.count;index>0;--index) {
            const auto& slice=slices.values[index-1];
            void* target=node;
            if(index>1) {
                require_ui(count<fragments.size());
                target=allocate(0x34);
                require_ui(target!=nullptr);
                std::memcpy(target,node,0x34);
                ui_field<int>(target,8)=0;
                fragments[count++]=target;
            }
            ui_field<int>(target,0x10)=slice.destination.y;
            ui_field<int>(target,0x18)=slice.destination.height;
            ui_field<float>(target,0x24)=v+dv*static_cast<float>(slice.source.y-bitmap.y)/
                static_cast<float>(bitmap.height);
            ui_field<float>(target,0x2c)=dv*static_cast<float>(slice.source.height)/
                static_cast<float>(bitmap.height);
        }
    }
    for(std::size_t i=0;i<count;++i) append(list,fragments[i]);
    if(buttons) for(void* entry=list_first(buttons);entry;entry=list_next(buttons,entry)) {
        void* node=ui_field<void*>(entry,8);
        const int id=ui_field<int>(node,0x10);
        ui_field<int>(node,0x24)=!tactical_map&&id==13?112:
            (!tactical_map&&id==14?130:briefing_panel_y(ui_field<int>(node,0x24)));
    }
    ui_field<int>(frame,0x50)=reserve_frame_height;
}
inline void prepare_briefing_panels(void* panel) {
    void* controller=ui_field<void*>(panel,0);
    void* header=ui_field<void*>(controller,0x10);
    void* frames=ui_field<void*>(header,0xc);
    void* buttons=ui_field<void*>(header,0x10);
    compact_briefing_frame(ui_field<void*>(frames,0x20),ui_field<void*>(buttons,0x20),true);
    // Recover Xenograph height from its blank image margins. Both original
    // text rectangles and the native image height remain intact.
    compact_briefing_frame(ui_field<void*>(frames,0x24),ui_field<void*>(buttons,0x24),false);
}
inline void fit_tactical_map(void* panel,void* bitmap) {
    const int width=ui_field<int>(bitmap,0x14),height=ui_field<int>(bitmap,0x18);
    if(width<=0||height<=0) return;
    const float scale=std::min(1.0f,std::min(static_cast<float>(briefing_map_slot.width)/static_cast<float>(width),
        static_cast<float>(briefing_map_slot.height)/static_cast<float>(height)));
    if(scale>=1.0f) return;
    const int new_width=std::max(1,static_cast<int>(static_cast<float>(width)*scale+0.5f));
    const int new_height=std::max(1,static_cast<int>(static_cast<float>(height)*scale+0.5f));
    ui_field<int>(bitmap,0x14)=new_width;
    ui_field<int>(bitmap,0x18)=new_height;
    const float sx=static_cast<float>(new_width)/static_cast<float>(width);
    const float sy=static_cast<float>(new_height)/static_cast<float>(height);
    const auto point=[&](int offset) {
        if(ui_field<float>(panel,offset)<0.0f) return;
        ui_field<float>(panel,offset)*=sx;
        ui_field<float>(panel,offset+4)*=sy;
    };
    point(0xac);
    point(0xb8);
    for(int i=0;i<std::clamp(ui_field<int>(panel,0xb28),0,100);++i) point(0xc4+i*12);
    for(int i=0;i<std::clamp(ui_field<int>(panel,0xb2c),0,100);++i) point(0x574+i*12);
    // Marker sprites retain native size for readability; their centers follow
    // the same uniform scale as the map, preserving each authored location.
}
inline std::array<float,platoon::deployed_count*2>& ammunition_positions() {
    static std::array<float,platoon::deployed_count*2> value{};
    return value;
}
// Every slot has a valid pair; only indices24..27 are sampled for psi bars.
inline std::array<float,platoon::deployed_count*2+2>& specialist_positions() {
    // A final sentinel pair makes the native y-pointer loop bound a valid
    // array element; it is compared and never sampled.
    static std::array<float,platoon::deployed_count*2+2> value{};
    return value;
}
inline void hide_button_images(void* node) {
    void* data=button_data(node);
    require_ui(data!=nullptr);
    for(int offset:{0x2c,0x60,0x94}) {
        ui_field<int>(data,offset+8)=0; // same native presence gate as entries_apply
        ui_field<int>(data,offset+0x14)=0;
        ui_field<int>(data,offset+0x18)=0;
        ui_field<std::uint32_t>(data,offset+0x30)=0;
    }
}
inline void draw_group_numbers(void* view,void* node,bool preparation) {
    if(!view||!node) return;
    void* font=re::orig<void* __cdecl()>(0x402da0)();
    if(!font) return;
    const int font_height=ui_field<int>(font,0);
    const Position reference=preparation?preparation_position(0):mission_position(0);
    void* owner=ui_field<void*>(node,0x1c);
    if(!owner) return;
    // rect_update_all_405600 stores centers in the owner's hit-test space:
    // owner.origin + panel.origin + local.position + half_size. Text and
    // bitmap submission instead add their rendering view's origin/translation
    // themselves. Remove the owner origin once before entering that path.
    const float origin_x=ui_field<float>(node,0x40)+ui_field<float>(node,0x30)-
        ui_field<float>(owner,0x10)-static_cast<float>(reference.x);
    const float origin_y=ui_field<float>(node,0x44)+ui_field<float>(node,0x34)-
        ui_field<float>(owner,0x14)-static_cast<float>(reference.y);
    for(int row=0;row<platoon::squad_count;++row) {
        const Position center=group_number_center(preparation,row);
        const char number[2]={static_cast<char>('1'+row),0};
        re::orig<int __cdecl(void*,void*,const char*,float,float,float,std::uint32_t)>(0x5387f0)(
            view,font,number,origin_x+static_cast<float>(center.x),
            origin_y+static_cast<float>(center.y-font_height/2),1.0f,0xffcfe1ffu);
    }
}
inline void draw_mission_group(void* view,void* panel) {
    if(panel) draw_group_numbers(view,widget(ui_field<void*>(panel,0x40),mission_portrait_first_id),false);
}
inline void draw_preparation_group(void* view,void* node) {
    if(!node) return;
    void* panel=ui_field<void*>(node,8);
    if(panel) draw_group_numbers(view,widget(ui_field<void*>(panel,0x18),preparation_portrait_first_id),true);
}
inline void prepare_mission(void* panel) {
    void* header=ui_field<void*>(panel,0x10);
    void* frames=ui_field<void*>(header,0xc);
    void* list=ui_field<void*>(panel,0x40);
    require_ui(frames&&list);
    std::array<void*,21> native{};
    for(int i=0;i<21;++i) {
        const int slot=i<18?i:i+6;
        native[static_cast<std::size_t>(i)]=widget(list,mission_portrait_first_id+slot);
        if(!native[static_cast<std::size_t>(i)]) native[static_cast<std::size_t>(i)]=widget(list,i);
        require_ui(native[static_cast<std::size_t>(i)]!=nullptr);
    }
    for(int i=0;i<21;++i) {
        const int slot=i<18?i:i+6;
        ui_field<int>(native[static_cast<std::size_t>(i)],0x10)=mission_portrait_first_id+slot;
    }
    for(int slot=0;slot<platoon::deployed_count;++slot) {
        void* node=widget(list,mission_portrait_first_id+slot);
        if(!node) node=clone_button(list,native[static_cast<std::size_t>(native_template_slot(slot))],
                                  mission_portrait_first_id+slot);
        const Position position=mission_position(slot);
        position_widget(node,position);
        ui_field<void*>(panel,mission_pointers_offset+slot*4)=node;
        ammunition_positions()[static_cast<std::size_t>(slot*2)]=static_cast<float>(position.x+16);
        ammunition_positions()[static_cast<std::size_t>(slot*2+1)]=static_cast<float>(position.y+34);
        specialist_positions()[static_cast<std::size_t>(slot*2)]=static_cast<float>(position.x-3);
        specialist_positions()[static_cast<std::size_t>(slot*2+1)]=static_cast<float>(position.y+16);
    }
    void* group=clone_button(list,widget(list,21),mission_fourth_group_id);
    position_widget(group,{87,141});
    for(int i=0;i<3;++i) {
        void* group_node=widget(list,21+i);
        if(group_node) position_widget(group_node,{87,21+row_spacing*i});
    }
    resize_sidebar_button(widget(list,58),mission_sidebar_button);
    if(void* formation=widget(list,24)) position_widget(formation,{1,152});
    extend_frame_tail(ui_field<void*>(frames,0),138,false,true);
    // The alternate left-hand border frames also follow the taller strip.
    extend_frame_tail(ui_field<void*>(frames,4),137);
    extend_frame_tail(ui_field<void*>(frames,8),136);
}
inline void* preparation_arrow(void* list,int specialist,bool up) {
    if(specialist<0||specialist>=platoon::specialist_count) return nullptr;
    return widget(list,specialist<3?(up?55:52)+specialist:
        (up?preparation_fourth_up_id:preparation_fourth_down_id));
}
inline void prepare_preparation(void* panel) {
    void* list=ui_field<void*>(panel,0x18);
    void* controller=ui_field<void*>(panel,0);
    void* header=ui_field<void*>(controller,0x10);
    void* frame=ui_field<void*>(ui_field<void*>(header,0xc),0x44);
    require_ui(list&&frame);
    std::array<void*,21> native{};
    for(int i=0;i<21;++i) {
        const int slot=i<18?i:i+6;
        native[static_cast<std::size_t>(i)]=widget(list,preparation_portrait_first_id+slot);
        if(!native[static_cast<std::size_t>(i)]) native[static_cast<std::size_t>(i)]=widget(list,58+i);
        require_ui(native[static_cast<std::size_t>(i)]!=nullptr);
    }
    for(int i=0;i<21;++i) {
        const int slot=i<18?i:i+6;
        ui_field<int>(native[static_cast<std::size_t>(i)],0x10)=preparation_portrait_first_id+slot;
    }
    for(int slot=0;slot<platoon::deployed_count;++slot) {
        void* node=widget(list,preparation_portrait_first_id+slot);
        if(!node) node=clone_button(list,native[static_cast<std::size_t>(native_template_slot(slot))],
                                  preparation_portrait_first_id+slot);
        position_widget(node,preparation_position(slot));
        ui_field<void*>(panel,preparation_pointers_offset+slot*4)=node;
    }
    void* group=clone_button(list,widget(list,48),preparation_fourth_group_id);
    position_widget(group,{93,preparation_y(174)});
    void* down=clone_button(list,widget(list,52),preparation_fourth_down_id);
    void* up=clone_button(list,widget(list,55),preparation_fourth_up_id);
    position_widget(down,{297,preparation_y(185)});
    position_widget(up,{297,preparation_y(175)});
    void* capacity=clone_button(list,widget(list,48),preparation_capacity_id);
    position_widget(capacity,{preparation_counter.x,preparation_counter.y});
    ui_field<int>(capacity,0x28)=preparation_counter.width;
    ui_field<int>(capacity,0x2c)=preparation_counter.height;
    hide_button_images(capacity);
    // Existing arrows and group selectors align with the same four-row grid.
    for(int i=0;i<3;++i) {
        if(void* item=widget(list,48+i)) position_widget(item,{93,preparation_y(54)+row_spacing*i});
        if(void* item=widget(list,52+i)) position_widget(item,{297,preparation_y(65)+row_spacing*i});
        if(void* item=widget(list,55+i)) position_widget(item,{297,preparation_y(55)+row_spacing*i});
    }
    resize_sidebar_button(widget(list,47),preparation_sidebar_button);
    if(void* item=widget(list,51)) position_widget(item,{preparation_auto_select.x,preparation_auto_select.y});
    extend_frame_tail(frame,179,true,true);
    // The icon-display alternative is the following native frame in this set.
    void* alternate=ui_field<void*>(ui_field<void*>(header,0xc),0x90);
    if(alternate&&ui_field<int>(alternate,0x4c)==ui_field<int>(frame,0x4c)) extend_frame_tail(alternate,179,true);
}
inline bool control_held() {
    void* keyboard=re::orig<void* __cdecl(int)>(0x5337a0)(1);
    if(!keyboard) return false;
    const auto pressed=re::orig<int __cdecl(void*,int)>(0x533480);
    return pressed(keyboard,0x1d)||pressed(keyboard,0x9d);
}
inline void select_mission_group(void* panel,int group) {
    if(group<1||group>platoon::squad_count) return;
    void* selection=re::orig<void* __cdecl()>(0x4f0020)();
    if(!control_held()) dispatch(selection,0x11e);
    re::orig<int __cdecl(void*,int,int)>(0x4ace30)(panel,group,0x11f);
    ui_field<std::uint32_t>(panel,0x28)|=8u;
    re::orig<int __cdecl()>(0x4a7270)();
}
inline bool mission_message(void* self,unsigned message,void* data) {
    if(!data||(message!=0x81f&&message!=0x82e)) return false;
    if(ui_field<int>(data,0x10)!=mission_fourth_group_id) return false;
    if(message==0x82e) {
        re::orig<int __cdecl(const char*)>(0x47a170)("Squad 4: six troopers and one specialist (4)");
        return true;
    }
    void* panel=ui_field<void*>(ui_field<void*>(self,0x2c),8);
    select_mission_group(panel,4);
    return true;
}
inline bool preparation_message(void* self,unsigned message,void* data) {
    // Native 405c90 emits 0x822 while clearing a button state, including
    // refreshes caused by another control. Only 0x823 is activation (405a80).
    // Treating state cleanup as a click silently reselects the lieutenant.
    if(!data||(message!=0x823&&message!=0x82e)) return false;
    const int id=ui_field<int>(data,0x10);
    const bool captain=id==preparation_portrait_first_id;
    const bool capacity=id==preparation_capacity_id;
    if(id!=preparation_fourth_group_id&&id!=preparation_fourth_down_id&&id!=preparation_fourth_up_id&&
       !capacity&&!(captain&&message==0x823))
        return false;
    void* panel=ui_field<void*>(ui_field<void*>(self,0x2c),8);
    void* controller=ui_field<void*>(panel,0);
    void* platoon_data=ui_field<void*>(controller,0x18);
    if(message==0x82e) {
        if(capacity) {
            void* config=ui_field<void*>(panel,0xd90);
            const int ordinary_max=ui_field<int>(config,0x90);
            const int specialist_max=ui_field<int>(config,0x94);
            const char* name=ui_field<const char*>(config,4);
            const auto limits=platoon_campaign::limits_for_mission(name?name:"",ordinary_max,specialist_max);
            int ordinary=0,specialists=0;
            for(int index=0;index<platoon::deployed_count;++index) {
                if(!ui_field<void*>(platoon_data,platoon::active_offset+index*4)) continue;
                if(index<platoon::ordinary_count) ++ordinary; else ++specialists;
            }
            char text[320]{};
            std::snprintf(text,sizeof(text),"Deployment: %d/%d troopers + %d/%d specialists. "
                "Unlocked: %d troopers + %d specialists. Reserved for mission arrivals: %d troopers + %d specialists.",
                ordinary,ordinary_max,specialists,specialist_max,limits.unlocked_ordinary,
                limits.unlocked_specialists,limits.reserve_ordinary,limits.reserve_specialists);
            re::orig<int __cdecl(const char*)>(0x47a170)(text);
            return true;
        }
        const char* text=id==preparation_fourth_group_id?"Squad 4: inspect squad leader":
            (id==preparation_fourth_up_id?"Next specialist role":"Previous specialist role");
        re::orig<int __cdecl(const char*)>(0x47a170)(text);
        return true;
    }
    if(capacity) return true;
    void* parent=ui_field<void*>(self,0x14);
    if(captain) {
        if(void* soldier=ui_field<void*>(platoon_data,platoon::active_offset))
            dispatch(parent,0x15,reinterpret_cast<void*>(static_cast<std::uintptr_t>(
                ui_field<std::uint32_t>(soldier,0x40))));
    } else if(id==preparation_fourth_group_id) {
        for(int i=0;i<7;++i) {
            void* soldier=ui_field<void*>(platoon_data,platoon::active_offset+
                platoon::squad_member(3,i)*4);
            if(soldier) {
                dispatch(parent,0x15,reinterpret_cast<void*>(static_cast<std::uintptr_t>(
                    ui_field<std::uint32_t>(soldier,0x40))));
                break;
            }
        }
    } else {
        void* soldier=ui_field<void*>(platoon_data,platoon::specialist_offset+3*4);
        if(soldier) {
            const auto update=id==preparation_fourth_up_id?
                re::orig<int __cdecl(void*,void*)>(0x521920):
                re::orig<int __cdecl(void*,void*)>(0x521970);
            update(panel,soldier);
        }
    }
    dispatch(parent,0x14);
    return true;
}
} // namespace fw031::platoon_ui
