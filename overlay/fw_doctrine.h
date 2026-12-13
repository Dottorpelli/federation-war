#pragma once
#include "fw_career_extra.h"
#include "fw_equipment_layout.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <string>

namespace fw031::doctrine {
// Six tagged five-bit counters; the prior medal and specialist data is intact.
constexpr int offset=equipment::doctrine_offset;
// Keep the historical 0..20 encoding valid: old campaign progress is never
// truncated. Newly earned qualification credit stops at five wins.
constexpr unsigned max_wins=20u;
constexpr unsigned tier_one_wins=1u,tier_two_wins=3u,tier_three_wins=5u;
constexpr std::uint32_t tag=0x80000000u,tag_mask=0xc0000000u;
enum class Role: unsigned {assault,heavy,marksman,pioneer,recon,leader,none};
constexpr std::array<const char*,6> names{{"Assault Infantry","Heavy Weapons Specialist",
    "Marksman","Combat Pioneer","Recon Specialist","Combat Leader"}};
constexpr std::array<const char*,4> tier_names{{"","I","II","III"}};
constexpr unsigned index(Role role) noexcept {return static_cast<unsigned>(role);}
inline unsigned raw_count(std::uint32_t w,Role role) noexcept {
    return index(role)<names.size()?(w>>(5u*index(role)))&31u:0u;
}
inline bool valid(std::uint32_t w) noexcept {
    if(w==0) return true;
    if((w&tag_mask)!=tag) return false;
    for(unsigned i=0;i<names.size();++i)
        if(raw_count(w,static_cast<Role>(i))>max_wins) return false;
    return true;
}
inline unsigned count(std::uint32_t w,Role role) noexcept {
    return valid(w)?raw_count(w,role):0u;
}
inline int tier(std::uint32_t w,Role role) noexcept {
    const unsigned n=count(w,role);
    return n>=tier_three_wins?3:n>=tier_two_wins?2:n>=tier_one_wins?1:0;
}
inline std::uint32_t increment(std::uint32_t w,Role role) noexcept {
    if(!valid(w)||index(role)>=names.size()) return w;
    const unsigned current=raw_count(w,role);
    if(current>=tier_three_wins) return w;
    const unsigned shift=5u*index(role),n=current+1u;
    return tag|(w&~(31u<<shift))|(n<<shift);
}
struct Loadout {
    int suit=-1;
    std::array<int,equipment::weapon_count> weapons{{-1,-1}};
    std::array<int,equipment::device_count> devices{{-1,-1,-1,-1}};
};
inline Loadout loadout(const void* soldier) noexcept {
    Loadout l;
    if(!soldier) return l;
    l.suit=equipment::unit_type(soldier);
    for(int i=0;i<equipment::weapon_count;++i)
        l.weapons[static_cast<std::size_t>(i)]=equipment::read_loadout(soldier,i);
    for(int i=0;i<equipment::device_count;++i)
        l.devices[static_cast<std::size_t>(i)]=equipment::read_device(soldier,i);
    return l;
}
constexpr bool ordinary(int suit) noexcept {
    return (suit>=92&&suit<=109)||suit==122||suit==123||suit==128||
           suit==134||(suit>=211&&suit<=213);
}
constexpr bool mist(int type) noexcept {return type==124||type==125;}
constexpr bool qualification_eligible(int type) noexcept {return ordinary(type)||mist(type);}
constexpr bool heavy_weapon(int id) noexcept {
    return id==156||id==157||id==165||id==166||id==176||id==177||
           id==197||id==198||id==199;
}
constexpr bool pioneer_weapon(int id) noexcept {
    return id==158||id==159||id==160||id==161||(id>=170&&id<=173)||id==169;
}
constexpr bool assault_weapon(int id) noexcept {
    return id==167||id==168||id==178||id==179||id==185||(id>=188&&id<=191);
}
constexpr bool rifle_weapon(int id) noexcept {return assault_weapon(id)||id==192;}
inline bool has_device(const Loadout& l,int a,int b) noexcept {
    for(int id:l.devices) if(id==a||id==b) return true;
    return false;
}
inline Role primary(const Loadout& l) noexcept {
    if(mist(l.suit)) {
        for(int id:l.weapons) if(id==192) return Role::marksman;
        return Role::none;
    }
    if(!ordinary(l.suit)) return Role::none;
    // Native Scout suit defines the recon deployment role even with a
    // heavier built-in weapon. MIST specialist is explicitly marksman.
    if(l.suit>=104&&l.suit<=109) return Role::recon;
    // One primary qualification per sortie, using pinned catalog families.
    for(int id:l.weapons) if(id==192) return Role::marksman;
    for(int id:l.weapons) if(pioneer_weapon(id)) return Role::pioneer;
    if(has_device(l,195,196)) return Role::pioneer;
    for(int id:l.weapons) if(heavy_weapon(id)) return Role::heavy;
    if(has_device(l,206,207)) return Role::recon;
    if(has_device(l,204,205))
        for(int id:l.weapons) if(rifle_weapon(id)) return Role::marksman;
    for(int id:l.weapons) if(assault_weapon(id)) return Role::assault;
    return Role::none;
}
inline std::uint32_t settle(bool enabled,std::uint32_t w,std::uint32_t history,
                            const Sortie& s,const Loadout& l,int current_grade) noexcept {
    if(!enabled||!valid(w)||!extra::valid_progress(history)||!campaign(s.level)||
       s.missions_total<=0||s.missions_total>65535||
       static_cast<unsigned>(s.missions_total)<=extra::last_missions(history)||
       !qualification_eligible(l.suit)) return w;
    const Role role=primary(l);
    // This is a surviving qualifying deployment, not a kill challenge.
    // Count successful objective/noncombat missions too. The native
    // mission watermark still admits each committed victory only once.
    w=increment(w,role);
    if(ordinary(l.suit)&&current_grade>=5&&(s.complete_section||s.led_survivors>=3))
        w=increment(w,Role::leader);
    return w;
}
inline int personal_leadership(std::uint32_t w,int suit,int grade) noexcept {
    return ordinary(suit)&&grade>=5?3*tier(w,Role::leader):0;
}
inline Stats active_bonus(std::uint32_t w,const Loadout& l,int grade) noexcept {
    Stats out{};
    if(!qualification_eligible(l.suit)) return out;
    const Role role=primary(l);
    const int t=tier(w,role);
    switch(role) {
        case Role::assault: out[3]=5*t;out[4]=5*t;break;
        case Role::heavy: out[6]=10*t;break;
        case Role::marksman: out[1]=5*t;break;
        case Role::pioneer: out[3]=5*t;out[6]=10*t;break;
        case Role::recon: out[2]=10*t;out[4]=5*t;break;
        default: break;
    }
    // Personal leadership is limited to ordinary infantry, in addition
    // to the separately evaluated live squad aura.
    out[1]+=personal_leadership(w,l.suit,grade);
    return out;
}
inline std::uint32_t word(const void* soldier) noexcept {
    return equipment::read_word(soldier,offset);
}
inline Stats active_bonus(const void* soldier,int grade) noexcept {
    return active_bonus(word(soldier),loadout(soldier),grade);
}
inline int fire_range(const void* soldier,int weapon) noexcept {
    const auto l=loadout(soldier);
    if(primary(l)!=Role::marksman||!rifle_weapon(weapon)) return 0;
    if(std::find(l.weapons.begin(),l.weapons.end(),weapon)==l.weapons.end()) return 0;
    return 5*tier(word(soldier),Role::marksman);
}
inline int heavy_capacity(int native,std::uint32_t w,const Loadout& l,int weapon) noexcept {
    if(native<=0||primary(l)!=Role::heavy||!heavy_weapon(weapon)||
       std::find(l.weapons.begin(),l.weapons.end(),weapon)==l.weapons.end()) return native;
    const int pct=10*tier(w,Role::heavy);
    const std::int64_t scaled=(static_cast<std::int64_t>(native)*(100+pct)+50)/100;
    return static_cast<int>(std::min<std::int64_t>(scaled,std::numeric_limits<int>::max()));
}
inline std::string newly_qualified(std::uint32_t old,std::uint32_t now) {
    std::string result;
    for(unsigned i=0;i<names.size();++i) {
        const Role r=static_cast<Role>(i);
        const int t=tier(now,r);
        if(t<=tier(old,r)) continue;
        if(!result.empty()) result+=" / ";
        result+=names[i];result+=" ";result+=tier_names[static_cast<std::size_t>(t)];
    }
    return result;
}
}
