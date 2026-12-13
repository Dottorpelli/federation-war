#pragma once
#include "fw_career_rules.h"
#include "fw_equipment_core.h"
#include "fw_platoon_debrief.h"
#include <algorithm>
#include <cstdint>
#include <cstring>

namespace fw031::marshal {
// A nonzero tagged word belongs only to the player's own character.
// 14 bits for the platoon tally and 5 for campaign victories, both capped.
// In particular, do not spend a reserved V3 bit: old readers reject it.
constexpr unsigned goal=platoon::marshal_goal, required=20;
constexpr unsigned tag=0x53480000u, count_mask=0x3fffu, mission_mask=0x1fu;
constexpr unsigned kills(unsigned value) noexcept {return value&count_mask;}
constexpr unsigned missions(unsigned value) noexcept {return (value>>14)&mission_mask;}
constexpr unsigned pack(unsigned total,unsigned wins) noexcept {
    return tag|(std::min)(goal,total)|((std::min)(required,wins)<<14);
}
constexpr bool valid(unsigned value) noexcept {
    return value==pack(kills(value),missions(value));
}
inline unsigned word(const void* unit) noexcept {
    return equipment::read_word(unit,equipment::marshal_offset);
}
inline bool earned(const void* unit) noexcept {
    const auto wins=equipment::read_word(unit,0x80);
    return word(unit)==pack(goal,required)&&wins>=required&&wins<=65535u;
}

// The original 4af050 copies LtName and Profile into the player record.
// The slot alone could point at a substitute, and XP promotes other officers.
inline bool identity(const void* owner,const void* unit) noexcept {
    if(!owner||!equipment::persisted_soldier(unit)) return false;
    const auto* name=static_cast<const char*>(owner)+0x50;
    const auto* actual=static_cast<const char*>(unit);
    if(!*name||!std::memchr(name,0,64)||std::strncmp(name,actual,64)!=0) return false;
    return equipment::read_word(owner,0xd4)==equipment::read_word(unit,0x84);
}
inline bool consistent(const void* owner,const void* unit,unsigned value) noexcept {
    const auto wins=equipment::read_word(unit,0x80);
    return valid(value)&&wins<=65535u&&missions(value)<=wins&&identity(owner,unit);
}
struct Saved {
    int slot=-1;
    unsigned value=0;
    constexpr bool absent() const noexcept {return slot==-1&&value==0;}
    constexpr bool well_formed() const noexcept {
        return absent()||(platoon::valid_slot(slot)&&valid(value));
    }
};

// A pre-G8.9 file knows individual native totals, not species or departed
// troopers. Read the available roster once, before the next deployment.
template<class Lookup>
inline Saved legacy(const void* owner,Lookup at_slot) noexcept {
    constexpr int lead=platoon::reserve_count;
    const auto* commander=at_slot(lead);
    if(!identity(owner,commander)||(equipment::read_word(commander,0x44)&2u)) return {};
    const auto wins=equipment::read_word(commander,0x80);
    if(wins>65535u) return {};
    unsigned total=0;
    for(int i=0;i<platoon::total_count;++i) {
        const auto* unit=at_slot(i);
        if(!equipment::persisted_soldier(unit)) continue;
        const auto personal=equipment::read_word(unit,0x78);
        if(personal>0x7fffffffu) continue;
        bool duplicate=false;
        for(int j=0;j<i;++j) if(unit==at_slot(j)) {duplicate=true;break;}
        if(!duplicate) total+=(std::min)(personal,goal-total);
    }
    return {lead,pack(total,wins)};
}
template<class Lookup>
inline bool restore(const void* owner,Lookup at_slot,Saved record) noexcept {
    if(!record.well_formed()) return false;
    if(!record.absent()&&!consistent(owner,at_slot(record.slot),record.value)) return false;
    for(int i=0;i<platoon::total_count;++i)
        if(auto* unit=at_slot(i))
            equipment::write_word(unit,equipment::marshal_offset,i==record.slot?record.value:0u);
    return true;
}
template<class Lookup>
inline bool snapshot(const void* owner,Lookup at_slot,Saved& saved) noexcept {
    Saved result;
    for(int i=0;i<platoon::total_count;++i) {
        const auto* unit=at_slot(i);
        if(!equipment::persisted_soldier(unit)||!word(unit)) continue;
        if(!result.absent()||!consistent(owner,unit,word(unit))) return false;
        result={i,word(unit)};
    }
    saved=result;
    return true;
}

// The immutable pre-debrief unit and its survivor clone are distinct. A
// repeated pass over the same score must never add the same sortie twice.
inline bool settle(const void* owner,const void* previous,void* survivor,const char* level,
                   unsigned outcome,unsigned credited) noexcept {
    if(outcome!=1||!level||!campaign(level)||credited>goal||!previous||!survivor||
       previous==survivor||!identity(owner,previous)||!identity(owner,survivor)||
       (equipment::read_word(survivor,0x44)&2u)!=0) return false;
    const auto old=word(previous);
    const auto n=equipment::read_word(previous,0x80);
    if(n>=65535u||equipment::read_word(survivor,0x80)!=n+1u||
       !valid(old)||old!=word(survivor)||missions(old)>n) return false;
    const auto next=pack(kills(old)+credited,missions(old)+1u);
    if(next==old) return false;
    equipment::write_word(survivor,equipment::marshal_offset,next);
    return earned(survivor)&&!earned(previous);
}
} // namespace fw031::marshal
