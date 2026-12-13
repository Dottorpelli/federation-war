#pragma once

#include "fw_equipment_core.h"
#include <array>
#include <bit>
#include <cstdint>
#include <string_view>

namespace fw031::service {

// Bit positions are part of FWServiceV1. Do not reorder or reuse them.
// Custom operation names are exact IDs, not theatre or stage aliases.
inline constexpr std::array<std::string_view,24> mission_ids{{
    "C1M2","C1M3","C1M4","C1M5","C1M6","C1M7",
    "C2M1","C2M2","C2M3","C2M4","C2M5","C2M6","C2M7",
    "C3M1","C3M2","C3M3","C3M4","C3M5","C3M6","C3M7",
    "FW1K01","FW1K02","FW2X01","ENDGAME"
}};
inline constexpr std::uint32_t tag=0x53000000u;
inline constexpr std::uint32_t bit_mask=0x00ffffffu;
// Keep cosmetic Field Endurance separate from the legacy medal and its
// stat multiplier. It may accompany any recorded victory, including a replay.
inline constexpr std::uint32_t endurance_flag=1u<<26;
static_assert((endurance_flag&(tag|bit_mask))==0);
static_assert((1u<<mission_ids.size())-1u==bit_mask);
static_assert(equipment::service_offset+4==equipment::marshal_offset);

constexpr bool same_id(std::string_view a,std::string_view b) noexcept {
    if(a.size()!=b.size()) return false;
    for(std::size_t i=0;i<a.size();++i)
        if(equipment::ascii_lower(a[i])!=equipment::ascii_lower(b[i])) return false;
    return true;
}
constexpr int mission_index(std::string_view level) noexcept {
    for(std::size_t i=0;i<mission_ids.size();++i)
        if(same_id(level,mission_ids[i])) return static_cast<int>(i);
    return -1;
}
constexpr bool valid_word(std::uint32_t value) noexcept {
    return value==0u || ((value&~(bit_mask|endurance_flag))==tag && (value&bit_mask)!=0u);
}
inline std::uint32_t mission_bits(const void* soldier) noexcept {
    const auto value=equipment::read_word(soldier,equipment::service_offset);
    return valid_word(value)?value&bit_mask:0u;
}
inline bool endurance(const void* soldier) noexcept {
    const auto value=equipment::read_word(soldier,equipment::service_offset);
    return valid_word(value)&&(value&endurance_flag)!=0;
}
// Called by the victory debrief on deployed survivors only. Never infer
// individual mission IDs from XP, total sorties or platoon progression.
inline void credit(void* soldier,std::string_view level,bool low_health=false) noexcept {
    if(!soldier||(equipment::read_word(soldier,0x44)&6u)) return;
    const int index=mission_index(level);
    if(index<0) return;
    const auto old=equipment::read_word(soldier,equipment::service_offset);
    if(!valid_word(old)) return;
    equipment::write_word(soldier,equipment::service_offset,old|tag|(1u<<index)|(low_health?endurance_flag:0u));
}

using Saved=std::array<std::uint32_t,platoon::total_count>;

inline std::uint32_t saved_word(const void* soldier) noexcept {
    return equipment::persisted_soldier(soldier)
        ?equipment::read_word(soldier,equipment::service_offset):0u;
}
inline bool matches_soldier(const void* soldier,std::uint32_t value) noexcept {
    if(value==0) return true;
    if(!valid_word(value)||!equipment::persisted_soldier(soldier)) return false;
    const auto sorties=equipment::read_word(soldier,0x80);
    return sorties<=0x7fffffffu &&
           static_cast<unsigned>(std::popcount(value&bit_mask))<=sorties;
}

// GetPrivateProfileSectionA emits a bounded double-NUL-terminated list.
// Require every slot, including reserves, empty positions and specialist 63.
inline bool parse_saved(std::string_view entries,Saved& out) noexcept {
    Saved parsed{};
    std::array<bool,platoon::total_count> seen{};
    bool version=false;
    while(!entries.empty()&&entries.front()!='\0') {
        const auto end=entries.find('\0');
        if(end==std::string_view::npos) return false;
        const auto row=entries.substr(0,end);
        entries.remove_prefix(end+1);
        if(same_id(row,"Version=1")) {
            if(version) return false;
            version=true;
            continue;
        }
        if((row.size()!=14&&row.size()!=15)||!same_id(row.substr(0,4),"Unit")) return false;
        const auto eq=row.size()-9;
        if(row[eq]!='='||(eq==6&&row[4]=='0')) return false;
        std::size_t slot=0;
        for(std::size_t i=4;i<eq;++i) {
            if(row[i]<'0'||row[i]>'9') return false;
            slot=slot*10+static_cast<unsigned>(row[i]-'0');
        }
        if(slot>=parsed.size()||seen[slot]) return false;
        seen[slot]=true;
        auto& value=parsed[slot];
        for(char c:row.substr(eq+1)) {
            const char ch=equipment::ascii_lower(c);
            const int digit=ch>='0'&&ch<='9'?ch-'0':ch>='a'&&ch<='f'?ch-'a'+10:-1;
            if(digit<0) return false;
            value=(value<<4)|static_cast<unsigned>(digit);
        }
        if(!valid_word(value)) return false;
    }
    if(!version||entries.empty()) return false;
    for(bool present:seen) if(!present) return false;
    out=parsed;
    return true;
}

// Validate the entire roster before writing anything, including when the
// last specialist has a missing or impossible personal record.
template<class Lookup>
inline bool restore(const Saved& data,Lookup lookup) noexcept {
    for(int i=0;i<platoon::total_count;++i)
        if(!matches_soldier(lookup(i),data[static_cast<std::size_t>(i)])) return false;
    for(int i=0;i<platoon::total_count;++i)
        if(void* soldier=lookup(i))
            equipment::write_word(soldier,equipment::service_offset,data[static_cast<std::size_t>(i)]);
    return true;
}

} // namespace fw031::service
