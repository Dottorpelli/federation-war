#pragma once
#include "fw_career_runtime.h"
#include "fw_service_rules.h"

namespace fw031::service {
inline Rack collect(void* soldier) {
    if(!soldier||!enabled()) return {};
    // Same three permanent, null-terminated ID literals as 0x51fad0.
    static const Citations native=[] {
        Citations result{};
        for(unsigned i=0;i<3;++i) {
            const char* code=&re::global<char>(0x58b2d8u-8u*i);
            if(code[4]=='\0') result[i]=std::string_view(code,4);
        }
        return result;
    }();
    return rack_for(runtime().rules,soldier,native);
}
inline std::string tooltip(int id,void* soldier) {
    if(!soldier||!enabled()) return {};
    const int index=mission_for_tile(id);
    if(index>=0) {
        const int slot=operations::native_index(mission_ids[static_cast<std::size_t>(index)]);
        if(slot>=0&&slot<operations::native_record_count) {
            // Use the briefing's own localized title lookup.
            const char* title=re::orig<const char* __cdecl(int,int)>(0x401740)(0x436,slot);
            if(title) return describe(runtime().rules,id,soldier,title);
        }
    }
    return describe(runtime().rules,id,soldier);
}
} // namespace fw031::service
