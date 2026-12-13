#pragma once
#include "fw_arsenal_upgrade.h"
#include "fw_equipment_core.h"
#include <array>
#include <cstdint>
#include <limits>
#include <cmath>
#include <algorithm>

namespace fw031::modules {
enum class Kind : unsigned {none=0, armour=1, mobility=2, trauma=3, uplink=4};
constexpr int armour_token=215,mobility_token=216,trauma_token=217,uplink_token=218;
constexpr int stock_limit=6;
constexpr unsigned known_mask=15u;
constexpr int armour_cost=80,mobility_cost=65,trauma_cost=100,uplink_cost=95;
constexpr float trauma_threshold=0.25f,trauma_restore=0.35f;
constexpr int armour_percent=30,mobility_percent=25;
constexpr const char* armour_name="Reactive Armor Module";
constexpr const char* mobility_name="Powered Mobility Module";
constexpr const char* armour_tip="Reactive Armor Module: +30% existing armour before career modifiers. 6 per platoon; one per trooper. Passive.";
constexpr const char* mobility_tip="Powered Mobility Module: +25% movement before career modifiers. 6 per platoon; one per trooper. Passive.";
constexpr const char* armour_purchase_tip="Reactive Armor Module: 80 UP, unlocks 6 reusable infantry devices. Requires Health Booster Mk II.";
constexpr const char* mobility_purchase_tip="Powered Mobility Module: 65 UP, unlocks 6 reusable infantry devices. Requires Field Binoculars Mk II.";
constexpr const char* trauma_name="Emergency Trauma System";
constexpr const char* trauma_tip="Emergency Trauma System: at 25% HP after damage, restores 35% maximum HP once per mission; cannot revive. Passive.";
constexpr const char* trauma_purchase_tip="Emergency Trauma System: 100 UP, unlocks 6 automatic trauma devices. Requires committed Reactive Armor technology.";
constexpr const char* trauma_spent_tip="Emergency Trauma System: expended for this mission.";
constexpr const char* uplink_name="Tactical Uplink";
constexpr const char* uplink_tip="Tactical Uplink: Sergeant+ infantry. Squad leader extends command radius 30 to 45 units, +10% hit chance and +5% range. 4 devices.";
constexpr const char* uplink_purchase_tip="Tactical Uplink: 95 UP, unlocks 4 command devices. Requires committed Powered Mobility technology.";
constexpr bool valid_kind(Kind k) noexcept {return k==Kind::armour||k==Kind::mobility||k==Kind::trauma||k==Kind::uplink;}
inline constexpr std::array<Kind,4> kinds{{Kind::armour,Kind::mobility,Kind::trauma,Kind::uplink}};
constexpr int limit(Kind k) noexcept {return k==Kind::uplink?4:valid_kind(k)?stock_limit:0;}
constexpr unsigned bit(Kind k) noexcept {return valid_kind(k)?1u<<(static_cast<unsigned>(k)-1u):0u;}
constexpr Kind from_token(int token) noexcept {
    return token==armour_token?Kind::armour:token==mobility_token?Kind::mobility:token==trauma_token?Kind::trauma:token==uplink_token?Kind::uplink:Kind::none;
}
constexpr int token(Kind k) noexcept {return k==Kind::armour?armour_token:k==Kind::mobility?mobility_token:k==Kind::trauma?trauma_token:k==Kind::uplink?uplink_token:-1;}
constexpr Kind from_button(int id) noexcept {
    return id==0x2e?Kind::armour:id==0x2d?Kind::mobility:Kind::none;
}
constexpr int prerequisite_type(Kind k) noexcept {
    return k==Kind::armour||k==Kind::trauma?208:(k==Kind::mobility||k==Kind::uplink)?206:-1;
}
constexpr int cost(Kind k) noexcept {return k==Kind::armour?armour_cost:k==Kind::mobility?mobility_cost:k==Kind::trauma?trauma_cost:k==Kind::uplink?uplink_cost:0;}
constexpr const char* name(Kind k) noexcept {return k==Kind::armour?armour_name:k==Kind::trauma?trauma_name:k==Kind::uplink?uplink_name:mobility_name;}
constexpr const char* tip(Kind k) noexcept {return k==Kind::armour?armour_tip:k==Kind::trauma?trauma_tip:k==Kind::uplink?uplink_tip:mobility_tip;}
constexpr const char* purchase_tip(Kind k) noexcept {return k==Kind::armour?armour_purchase_tip:k==Kind::trauma?trauma_purchase_tip:k==Kind::uplink?uplink_purchase_tip:mobility_purchase_tip;}
inline unsigned flags(const void* owner) noexcept {return arsenal::read<unsigned>(owner,platoon::modules_offset);}
inline bool prerequisite(const void* owner,Kind k) noexcept {
    return owner&&valid_kind(k)&&arsenal::read<int>(owner,platoon::upgrade_offset+4*prerequisite_type(k))==1&&
        (k!=Kind::trauma||(flags(owner)&bit(Kind::armour))!=0)&&
        (k!=Kind::uplink||(flags(owner)&bit(Kind::mobility))!=0);
}
inline bool valid_flags(const void* owner,unsigned f) noexcept {
    return owner&&(f&~known_mask)==0&&
        (!(f&bit(Kind::armour))||prerequisite(owner,Kind::armour))&&
        (!(f&bit(Kind::mobility))||prerequisite(owner,Kind::mobility))&&
        (!(f&bit(Kind::trauma))||(f&bit(Kind::armour)))&&
        (!(f&bit(Kind::uplink))||(f&bit(Kind::mobility)));
}
inline bool owns(const void* owner,Kind k) noexcept {
    return valid_kind(k)&&valid_flags(owner,flags(owner))&&(flags(owner)&bit(k))!=0;
}
inline Kind upgrade_for_button(int id,const void* committed) noexcept {
    const auto k=from_button(id);
    if(k==Kind::armour&&owns(committed,Kind::armour)) return Kind::trauma;
    if(k==Kind::mobility&&owns(committed,Kind::mobility)) return Kind::uplink;
    return k;
}
inline arsenal::State state(const void* committed,const void* preview,Kind k,bool editable) noexcept {
    arsenal::State s;
    if(!committed||!preview||!valid_kind(k)) return s;
    s.bought=owns(preview,k);
    s.affordable=valid_flags(preview,flags(preview))&&prerequisite(preview,k)&&!s.bought&&
        arsenal::read<int>(preview,arsenal::points_offset)>=cost(k);
    s.editable=editable&&committed!=preview&&valid_flags(committed,flags(committed))&&
        valid_flags(preview,flags(preview))&&prerequisite(committed,k)&&prerequisite(preview,k)&&!owns(committed,k);
    return s;
}
inline bool toggle(const void* committed,void* preview,Kind k,bool editable) noexcept {
    const auto s=state(committed,preview,k,editable);
    if(!s.editable) return false;
    const int points=arsenal::read<int>(preview,arsenal::points_offset),price=cost(k);
    if(s.bought) {
        if(points>(std::numeric_limits<int>::max)()-price) return false;
        arsenal::write(preview,arsenal::points_offset,points+price);
        arsenal::write(preview,platoon::modules_offset,flags(preview)&~bit(k));
        return true;
    }
    if(!s.affordable) return false;
    arsenal::write(preview,arsenal::points_offset,points-price);
    arsenal::write(preview,platoon::modules_offset,flags(preview)|bit(k));
    return true;
}
inline void* soldier_at(const void* owner,int i) noexcept {
    if(!owner||!platoon::valid_slot(i)) return nullptr;
    return reinterpret_cast<void*>(static_cast<std::uintptr_t>(arsenal::read<std::uint32_t>(owner,platoon::slot_offset(i))));
}
inline bool contains(const void* owner,const void* soldier) noexcept {
    if(!owner||!soldier) return false;
    for(int i=0;i<platoon::total_count;++i) if(soldier_at(owner,i)==soldier) return true;
    return false;
}
inline bool eligible(const void* soldier) noexcept {
    if(!equipment::persisted_soldier(soldier)||(equipment::read_word(soldier,0x44)&2u)) return false;
    const auto type=equipment::unit_type(soldier);
    // Ordinary infantry only; preserve native special-role restrictions.
    return (type>=92&&type<=109)||type==122||type==123||type==128||type==134||(type>=211&&type<=213);
}
inline bool eligible_kind(const void* soldier,Kind k) noexcept {
    if(!valid_kind(k)||!eligible(soldier)) return false;
    const auto family=equipment::read_word(soldier,0x54);
    return k!=Kind::uplink||(family>=3u&&family<=8u);
}
inline unsigned raw_word(const void* soldier) noexcept {return equipment::read_word(soldier,equipment::modules_offset);}
inline unsigned word(const void* soldier) noexcept {return raw_word(soldier)&equipment::module_slot_mask;}
constexpr unsigned at(unsigned w,int slot) noexcept {return equipment::valid_device_index(slot)?(w>>(3*slot))&7u:0u;}
constexpr bool valid_word(unsigned w) noexcept {
    if(w>equipment::module_slot_mask) return false;
    unsigned seen=0;
    for(int i=0;i<equipment::device_count;++i) {
        const auto v=at(w,i);
        if(v>4u) return false;
        if(!v) continue;
        const unsigned b=1u<<(v-1u);
        if(seen&b) return false;
        seen|=b;
    }
    return true;
}
constexpr bool valid_legacy_word(unsigned w) noexcept {
    if(w>255u) return false;
    unsigned seen=0;
    for(int i=0;i<equipment::device_count;++i) {
        const auto v=(w>>(2*i))&3u;
        if(v==3u) return false;
        if(!v) continue;
        const auto b=1u<<(v-1u);
        if(seen&b) return false;
        seen|=b;
    }
    return true;
}
constexpr unsigned migrate_legacy_word(unsigned w) noexcept {
    unsigned out=0;
    for(int i=0;i<equipment::device_count;++i) out|=((w>>(2*i))&3u)<<(3*i);
    return out;
}
inline bool layout_ok(const void* soldier,unsigned w) noexcept {
    if(!valid_word(w)||(!soldier&&w)) return false;
    for(int i=0;i<equipment::device_count;++i)
        if(at(w,i)&&(equipment::read_device(soldier,i)!=equipment::empty_device||equipment::comm_reserved(soldier,i))) return false;
    return true;
}
inline bool has_word(unsigned w,Kind k) noexcept {
    if(!valid_kind(k)||!valid_word(w)) return false;
    for(int i=0;i<equipment::device_count;++i) if(at(w,i)==static_cast<unsigned>(k)) return true;
    return false;
}
inline bool equipped(const void* owner,const void* soldier,Kind k) noexcept {
    if(!eligible_kind(soldier,k)) return false;
    const auto w=word(soldier);
    return w&&owns(owner,k)&&has_word(w,k)&&layout_ok(soldier,w);
}
inline int count(const void* owner,Kind k) noexcept {
    int result=0;
    for(int i=0;i<platoon::total_count;++i) if(equipped(owner,soldier_at(owner,i),k)) ++result;
    return result;
}
inline bool validate_roster(const void* owner) noexcept {
    if(!valid_flags(owner,flags(owner))) return false;
    for(int i=0;i<platoon::total_count;++i) {
        const void* s=soldier_at(owner,i);
        if(!equipment::persisted_soldier(s)) continue;
        const auto w=word(s),raw=raw_word(s);
        if((raw&~(equipment::module_slot_mask|equipment::trauma_used_mask))||
           (equipment::trauma_used(s)&&!has_word(w,Kind::trauma))||!layout_ok(s,w)) return false;
        for(const auto k:kinds) if(has_word(w,k)&&!owns(owner,k)) return false;
    }
    for(const auto k:kinds) if(count(owner,k)>limit(k)) return false;
    return true;
}
inline bool revalidate(const void* owner) noexcept {
    if(!validate_roster(owner)) return false;
    for(int i=0;i<platoon::total_count;++i) {
        auto* s=soldier_at(owner,i);
        if(s&&!eligible(s)) equipment::write_word(s,equipment::modules_offset,0);
        else if(s&&!eligible_kind(s,Kind::uplink))
            for(int j=0;j<equipment::device_count;++j)
                if(equipment::module_at(s,j)==static_cast<unsigned>(Kind::uplink)) equipment::clear_module(s,j);
    }
    return true;
}
inline bool can_assign(const void* owner,const void* soldier,Kind k) noexcept {
    return eligible_kind(soldier,k)&&contains(owner,soldier)&&owns(owner,k)&&validate_roster(owner)&&
        !has_word(word(soldier),k)&&count(owner,k)<limit(k);
}
inline bool assign(const void* owner,void* soldier,int slot,Kind k) noexcept {
    if(!equipment::valid_device_index(slot)||!can_assign(owner,soldier,k)) return false;
    // Replacement uses the same native slot setter as other items, releasing
    // an old device or comm marker before storing the new virtual item.
    if(!equipment::write_device(soldier,slot,equipment::empty_device)) return false;
    equipment::set_device_used(soldier,slot,false);
    return equipment::write_word(soldier,equipment::modules_offset,raw_word(soldier)|(static_cast<unsigned>(k)<<(3*slot)));
}
inline void add_stats(const void* owner,const void* soldier,float* stats) noexcept {
    if(!stats) return;
    if(equipped(owner,soldier,Kind::armour)) stats[6]*=1.f+0.01f*armour_percent;
    if(equipped(owner,soldier,Kind::mobility)) stats[4]*=1.f+0.01f*mobility_percent;
}
// Evaluate only actual HP loss, never resurrect or grant a free heal.
inline float trauma_result(float before,float after,float maximum) noexcept {
    if(!std::isfinite(before)||!std::isfinite(after)||!std::isfinite(maximum)||
       !(maximum>0.f)||!(after>0.f)||!(after<before)||after>maximum*trauma_threshold)
        return after;
    return (std::min)(maximum,after+maximum*trauma_restore);
}
inline float activate_trauma(const void* owner,void* soldier,float before,float after,float maximum) noexcept {
    if(equipment::trauma_used(soldier)||!contains(owner,soldier)||!equipped(owner,soldier,Kind::trauma))
        return after;
    const float recovered=trauma_result(before,after,maximum);
    if(!(recovered>after)||!equipment::mark_trauma_used(soldier)) return after;
    return recovered;
}
} // namespace fw031::modules
