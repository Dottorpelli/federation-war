#pragma once
#include "fw_platoon_campaign_rules.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <string_view>

namespace fw031::operations {

// Checked independent operation chain. This pure header never registers a
// native mission. The authoring tool uses the same identity, stage and
// story-reservation contract.
inline constexpr std::size_t maximum_operations=64;
struct Operation {
    std::string_view id, donor, next;
    int ordinary=0, specialists=0;
};
constexpr bool canonical(std::string_view name) noexcept {
    for(char c:name) if(custom_mission::upper(c)!=c) return false;
    return true;
}
constexpr bool valid(const Operation& op) noexcept {
    const auto custom=custom_mission::parse(op.id);
    const auto* donor=platoon_campaign::find_mission(op.donor);
    if(!custom.valid()||!canonical(op.id)||!canonical(op.donor)||!donor||
       donor->tutorial||donor->name=="ENDGAME"||donor->stage>custom.stage) return false;
    if(!op.next.empty()&&(!custom_mission::parse(op.next).valid()||!canonical(op.next))) return false;
    const auto limit=platoon_campaign::limits_for_mission(op.id,op.ordinary,op.specialists);
    return op.ordinary>0&&op.specialists>=0&&limit.ordinary==op.ordinary&&
        limit.specialists==op.specialists&&
        op.ordinary<=platoon_campaign::ordinary_capacity-donor->reserve_ordinary&&
        op.specialists<=platoon_campaign::specialist_capacity-donor->reserve_specialists;
}
constexpr int find(std::span<const Operation> catalog,std::string_view id) noexcept {
    for(std::size_t i=0;i<catalog.size();++i)
        if(platoon_campaign::same_mission(catalog[i].id,id)) return static_cast<int>(i);
    return -1;
}
constexpr bool valid_chain(std::span<const Operation> catalog,std::string_view entry) noexcept {
    if(catalog.empty()||catalog.size()>maximum_operations||!canonical(entry)) return false;
    for(std::size_t i=0;i<catalog.size();++i) {
        if(!valid(catalog[i])) return false;
        for(std::size_t j=0;j<i;++j)
            if(platoon_campaign::same_mission(catalog[i].id,catalog[j].id)) return false;
    }
    std::array<bool,maximum_operations> visited{};
    int index=find(catalog,entry);
    std::size_t count=0;
    while(index>=0) {
        const auto i=static_cast<std::size_t>(index);
        if(visited[i]) return false;
        visited[i]=true;++count;
        const auto& op=catalog[i];
        if(op.next.empty()) return count==catalog.size();
        const int next=find(catalog,op.next);
        if(next<0||custom_mission::parse(catalog[static_cast<std::size_t>(next)].id).stage<
                   custom_mission::parse(op.id).stage) return false;
        index=next;
    }
    return false;
}

// Native 0x4edb00 copies exactly 0x32 DWORDs from the resolved Level
// record. The original C1M2..C3M7 records use unique script classes
// 9..28 (level table 0x596478, record size 0xc8). Preserve the donor
// class, original title/locale, world, all script/scene/environment
// parameters and authored support allowances. Only the name pointer and
// two deployment fields can change. The separate registry owns the name
// lifetime and enforces the explicit native loader activation boundary.
inline constexpr std::size_t record_bytes=0xc8,name_offset=4,
    ordinary_offset=0x90,specialist_offset=0x94,medevac_offset=0x98,airstrike_offset=0x9c;
using NativeRecord=std::array<std::uint8_t,record_bytes>;
inline std::uint32_t word(const NativeRecord& record,std::size_t offset) noexcept {
    std::uint32_t value=0;
    if(offset<=record_bytes-4) std::memcpy(&value,record.data()+offset,4);
    return value;
}
inline void put(NativeRecord& record,std::size_t offset,std::uint32_t value) noexcept {
    if(offset<=record_bytes-4) std::memcpy(record.data()+offset,&value,4);
}
constexpr int donor_script_class(std::string_view donor) noexcept {
    for(std::size_t i=4;i<24;++i)
        if(platoon_campaign::missions[i].name==donor) return static_cast<int>(i)+5;
    return -1;
}
inline bool make_native_record(const Operation& op,const NativeRecord& source,
                               std::uint32_t stable_name_address,NativeRecord& out) noexcept {
    if(!valid(op)||!stable_name_address||
       stable_name_address==word(source,name_offset)||word(source,name_offset)==0||
       word(source,0)!=static_cast<std::uint32_t>(donor_script_class(op.donor))) return false;
    NativeRecord copy=source;
    put(copy,name_offset,stable_name_address);
    put(copy,ordinary_offset,static_cast<std::uint32_t>(op.ordinary));
    put(copy,specialist_offset,static_cast<std::uint32_t>(op.specialists));
    out=copy;
    return true;
}
} // namespace fw031::operations
