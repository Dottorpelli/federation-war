#pragma once

#include "fw_equipment_frame_rules.h"
#include "fw_platoon_ui.h"
#include <array>
#include <cstring>

namespace fw031::equipment_frame {

inline void prepare_frame(void* frame) {
    using platoon_ui::ui_field;
    platoon_ui::require_ui(frame!=nullptr);
    void* list=&ui_field<unsigned char>(frame,0x58);
    std::array<void*,4> additions{};
    std::size_t addition_count=0;
    for(void* node=platoon_ui::list_first(list);node;node=platoon_ui::list_next(list,node)) {
        if(ui_field<std::uint32_t>(node,0x30)==0) continue;
        const Rectangle bitmap{ui_field<int>(node,0xc),ui_field<int>(node,0x10),
            ui_field<int>(node,0x14),ui_field<int>(node,0x18)};
        const auto slices=expand_device_bracket(bitmap);
        if(!slices.count) continue;
        const float u=ui_field<float>(node,0x20),v=ui_field<float>(node,0x24);
        const float du=ui_field<float>(node,0x28),dv=ui_field<float>(node,0x2c);
        const float width=static_cast<float>(bitmap.width),height=static_cast<float>(bitmap.height);
        // Clone before changing the first descriptor. These are native frame
        // list entries, so the normal frame destructor remains their owner.
        for(std::size_t i=slices.count;i>0;--i) {
            const auto& slice=slices.values[i-1];
            void* target=node;
            if(i>1) {
                platoon_ui::require_ui(addition_count<additions.size());
                target=platoon_ui::allocate(0x34);
                platoon_ui::require_ui(target!=nullptr);
                std::memcpy(target,node,0x34);
                ui_field<int>(target,8)=0;
                additions[addition_count++]=target;
            }
            ui_field<int>(target,0xc)=slice.destination.x;
            ui_field<int>(target,0x10)=slice.destination.y;
            ui_field<int>(target,0x14)=slice.destination.width;
            ui_field<int>(target,0x18)=slice.destination.height;
            ui_field<float>(target,0x20)=u+du*static_cast<float>(slice.source.x-bitmap.x)/width;
            ui_field<float>(target,0x24)=v+dv*static_cast<float>(slice.source.y-bitmap.y)/height;
            ui_field<float>(target,0x28)=du*static_cast<float>(slice.source.width)/width;
            ui_field<float>(target,0x2c)=dv*static_cast<float>(slice.source.height)/height;
        }
    }
    for(std::size_t i=0;i<addition_count;++i) platoon_ui::append(list,additions[i]);
}

inline void prepare_editor(void* panel) {
    using platoon_ui::ui_field;
    void* controller=ui_field<void*>(panel,0);
    void* header=ui_field<void*>(controller,0x10);
    void* frames=ui_field<void*>(header,0xc);
    platoon_ui::require_ui(frames!=nullptr);
    prepare_frame(ui_field<void*>(frames,front_frame_index*4));
    prepare_frame(ui_field<void*>(frames,selected_front_frame_index*4));
}

} // namespace fw031::equipment_frame
