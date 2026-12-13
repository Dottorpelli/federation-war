#pragma once
#include "fw_platoon_layout.h"
#include "fw_equipment_layout.h"
#include <cstdint>
#include <cstring>
#include <limits>

namespace fw031::arsenal {
enum class Upgrade : unsigned { harness=0, targeting=1, fleet=2, stabilization=3, ammunition=4 };
constexpr std::uint32_t known_mask=31u;
constexpr int points_offset=0x158;
constexpr int harness_cost=110,targeting_cost=90,fleet_cost=120,stabilization_cost=85,ammunition_cost=100;
constexpr int ammunition_damage=25;
constexpr int stabilization_accuracy=15;
constexpr int harness_speed=20,targeting_accuracy=15,targeting_range=15;
constexpr int targeting_button_id=0x2c; // Native upgrade table entry 11 (204/205).
constexpr int fleet_button_id=0x2d; // Mobility/Uplink research continuation.
constexpr const char* harness_name="Combat Harness Mk III";
constexpr const char* targeting_name="Targeting System Mk III";
constexpr const char* fleet_name="Fleet Commlink Mk II";
constexpr const char* stabilization_name="Weapon Stabilization";
constexpr const char* ammunition_name="Enhanced Ammunition";
constexpr const char* ammunition_tip="Enhanced Ammunition: 100 UP after Weapon Stabilization. +25% direct HP/ARM damage from compatible roster weapons against Arachnids.";
constexpr const char* fleet_tip="Fleet Commlink Mk II: 120 UP. +4 airstrikes / +4 Medevac where allowed. Living commander with radio required.";
constexpr const char* stabilization_tip="Weapon Stabilization: 85 UP after Targeting Mk III. +15% relative hit chance with compatible infantry weapons.";
constexpr const char* harness_tip="Combat Harness Mk III: 110 UP after Mk II. +100% compatible ammo vs Mk I, +25 ARM in original data, +20% movement. No suit.";
constexpr const char* targeting_tip="Targeting System Mk III: 90 UP after Mk II. +15% accuracy and up to +15% weapon engagement range. Equip a Targeting System.";
template<class T> inline T read(const void* owner,int offset) noexcept {
    T value{};
    if(owner) std::memcpy(&value,static_cast<const std::uint8_t*>(owner)+offset,sizeof(T));
    return value;
}
template<class T> inline void write(void* owner,int offset,T value) noexcept {
    if(owner) std::memcpy(static_cast<std::uint8_t*>(owner)+offset,&value,sizeof(T));
}
constexpr bool valid_upgrade(Upgrade u) noexcept {
    return u==Upgrade::harness||u==Upgrade::targeting||u==Upgrade::fleet||u==Upgrade::stabilization||u==Upgrade::ammunition;
}
constexpr unsigned bit(Upgrade u) noexcept {
    return valid_upgrade(u)?1u<<static_cast<unsigned>(u):0u;
}
constexpr int cost(Upgrade u) noexcept {
    return u==Upgrade::harness?harness_cost:u==Upgrade::targeting?targeting_cost:u==Upgrade::fleet?fleet_cost:u==Upgrade::stabilization?stabilization_cost:u==Upgrade::ammunition?ammunition_cost:0;
}
constexpr int prerequisite_type(Upgrade u) noexcept {
    return u==Upgrade::harness?203:(u==Upgrade::targeting||u==Upgrade::stabilization||u==Upgrade::ammunition)?204:u==Upgrade::fleet?206:-1;
}
inline bool native_prerequisite(const void* owner,Upgrade u) noexcept {
    return owner&&valid_upgrade(u)&&read<int>(owner,platoon::upgrade_offset+4*prerequisite_type(u))==1;
}
inline std::uint32_t flags(const void* owner) noexcept {
    return read<std::uint32_t>(owner,platoon::arsenal_offset);
}
inline bool prerequisite(const void* owner,Upgrade u) noexcept {
    return native_prerequisite(owner,u)&&
        (u!=Upgrade::stabilization||(flags(owner)&bit(Upgrade::targeting)))&&
        (u!=Upgrade::ammunition||(flags(owner)&bit(Upgrade::stabilization)))&&
        (u!=Upgrade::fleet||(read<std::uint32_t>(owner,platoon::modules_offset)&8u));
}
inline bool valid_flags(const void* owner,std::uint32_t value) noexcept {
    // Fleet's Uplink prerequisite is validated after the separate modules
    // section is restored. The native prerequisite is available immediately.
    return owner&&(value&~known_mask)==0u&&
        (!(value&bit(Upgrade::harness))||native_prerequisite(owner,Upgrade::harness))&&
        (!(value&bit(Upgrade::targeting))||native_prerequisite(owner,Upgrade::targeting))&&
        (!(value&bit(Upgrade::fleet))||native_prerequisite(owner,Upgrade::fleet))&&
        (!(value&bit(Upgrade::stabilization))||((value&bit(Upgrade::targeting))&&native_prerequisite(owner,Upgrade::stabilization)))&&
        (!(value&bit(Upgrade::ammunition))||((value&bit(Upgrade::stabilization))&&native_prerequisite(owner,Upgrade::ammunition)));
}
inline bool cross_section_valid(const void* owner,std::uint32_t value) noexcept {
    return valid_flags(owner,value)&&(!(value&bit(Upgrade::fleet))||prerequisite(owner,Upgrade::fleet));
}
inline bool owns(const void* owner,Upgrade u) noexcept {
    const auto value=flags(owner);
    return valid_upgrade(u)&&cross_section_valid(owner,value)&&(value&bit(u))!=0;
}
inline bool affordable(const void* owner,Upgrade u) noexcept {
    return valid_upgrade(u)&&cross_section_valid(owner,flags(owner))&&prerequisite(owner,u)&&
        !owns(owner,u)&&read<int>(owner,points_offset)>=cost(u);
}
struct State {bool editable=false,bought=false,affordable=false;};
inline State state(const void* committed,const void* preview,Upgrade u,bool editable) noexcept {
    State s;
    if(!committed||!preview||!valid_upgrade(u)) return s;
    s.bought=owns(preview,u);
    s.affordable=affordable(preview,u);
    s.editable=editable&&committed!=preview&&cross_section_valid(committed,flags(committed))&&
        cross_section_valid(preview,flags(preview))&&prerequisite(committed,u)&&
        prerequisite(preview,u)&&!owns(committed,u);
    return s;
}
inline bool toggle(const void* committed,void* preview,Upgrade u,bool editable) noexcept {
    const State s=state(committed,preview,u,editable);
    if(!s.editable) return false;
    const int points=read<int>(preview,points_offset),price=cost(u);
    if(s.bought) {
        if(points>(std::numeric_limits<int>::max)()-price) return false;
        write(preview,points_offset,points+price);
        write(preview,platoon::arsenal_offset,flags(preview)&~bit(u));
        return true;
    }
    if(!s.affordable) return false;
    write(preview,points_offset,points-price);
    write(preview,platoon::arsenal_offset,flags(preview)|bit(u));
    return true;
}
inline bool targeting_type(int type) noexcept {return type==204||type==205;}
inline bool targeting_equipped(const void* owner,const void* soldier) noexcept {
    if(!soldier||!owns(owner,Upgrade::targeting)||(equipment::read_word(soldier,0x44)&2u)) return false;
    for(int i=0;i<equipment::device_count;++i)
        if(targeting_type(equipment::read_device(soldier,i))) return true;
    return false;
}
inline void add_targeting_stats(const void* owner,const void* soldier,float* stats) noexcept {
    if(stats&&targeting_equipped(owner,soldier)) stats[1]*=1.f+0.01f*targeting_accuracy;
}
inline int fire_range(const void* owner,const void* soldier) noexcept {
    return targeting_equipped(owner,soldier)?targeting_range:0;
}
// Selected original infantry weapon IDs only. No projectile/factory changes.
constexpr bool stabilization_weapon(int type) noexcept {
    return type==156||type==157||type==165||type==166||type==167||type==168||
           type==176||type==177||type==178||type==179||type==185||
           (type>=188&&type<=192);
}
inline int stabilization_bonus(const void* owner,const void* soldier,int type) noexcept {
    if(!soldier||!owns(owner,Upgrade::stabilization)||!stabilization_weapon(type)||
       (equipment::read_word(soldier,0x44)&2u)) return 0;
    for(int i=0;i<equipment::weapon_count;++i)
        if(equipment::read_loadout(soldier,i)==type) return stabilization_accuracy;
    return 0;
}
} // namespace fw031::arsenal
