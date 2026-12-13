#pragma once
// Veteran Honors III: separate, bounded extra award word; the original V1/V2
// twenty-award record and all eight native award words remain untouched.
#include "fw_career_rules.h"
#include "fw_equipment_layout.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string_view>

namespace fw031::extra {
constexpr int awards_offset=equipment::career_extra_awards_offset,
              progress_offset=equipment::career_extra_progress_offset,
              extended_size=equipment::allocation_size;
constexpr std::uint32_t stamp=0x46530000u, word_mask=0xffff0000u, award_mask=0x7ffu;
constexpr unsigned max_role_wins=20u;
constexpr unsigned medic_type_a=120u, medic_type_b=121u;
constexpr unsigned engineer_type_a=116u, engineer_type_b=117u;
enum class Role: unsigned { ordinary=0, engineer=1, medic=2 };
inline Role role(int suit) noexcept {
    return suit==116||suit==117?Role::engineer:
           suit==120||suit==121?Role::medic:Role::ordinary;
}
struct ExtraMedal {
    const char* key; const char* title; const char* abbr;
    int wins,kills,personal,xp,planet;
    int engineer_wins,medic_wins;
    Stats bonus; int fire_range,action_speed;
};
inline constexpr std::array<ExtraMedal,11> defaults{{
    {"ScourgeOfHive","Scourge of the Hive","SH",0,2500,0,0,0,0,0,{0,0,0,15,0,0,20},5,0},
    {"EternalWatch","Eternal Watch","EW",0,0,0,60000,0,0,0,{0,0,20,0,5,0,0},10,0},
    {"BastionTerra","Bastion of Terra","BT",30,0,0,0,0,0,0,{0,0,0,20,0,0,10},0,0},
    {"Spearhead","Spearhead","SP",0,0,75,0,0,0,0,{0,0,0,0,10,0,10},5,0},
    {"KlendathuCross","Klendathu Campaign Cross","KC",0,0,0,0,5,0,0,{0,0,0,10,0,15,0},0,0},
    // Each higher award contributes incremental stats; treatment speed selects
    // the highest earned tier for the active specialist role (not a sum).
    {"FieldEngineer","Field Engineer I","FEG",0,0,0,0,0,5,0,{0,0,0,0,20,0,15},0,50},
    {"CombatMedic","Combat Medic I","CM",0,0,0,0,0,0,5,{0,0,0,20,20,0,0},0,50},
    {"FieldEngineerII","Field Engineer II","FE2",0,0,0,0,0,10,0,{0,0,0,0,15,0,10},0,75},
    {"CombatMedicII","Combat Medic II","CM2",0,0,0,0,0,0,10,{0,0,0,10,15,0,0},0,75},
    {"FieldEngineerIII","Field Engineer III","FE3",0,0,0,0,0,20,0,{0,0,0,0,15,0,10},0,100},
    {"CombatMedicIII","Combat Medic III","CM3",0,0,0,0,0,0,20,{0,0,0,10,15,0,0},0,100}
}};
inline bool valid_award_word(std::uint32_t w) noexcept {
    return w==0u || ((w&word_mask)==stamp && (w&~(word_mask|award_mask))==0);
}
inline unsigned awards(std::uint32_t w) noexcept {
    return valid_award_word(w)&&w!=0 ? (w&award_mask):0u;
}
inline std::uint32_t pack(unsigned a) noexcept { return a ? stamp|(a&award_mask) : 0u; }
inline unsigned engineer_wins(std::uint32_t p) noexcept { return std::min(p&255u,max_role_wins); }
inline unsigned medic_wins(std::uint32_t p) noexcept { return std::min((p>>8)&255u,max_role_wins); }
inline unsigned last_missions(std::uint32_t p) noexcept { return p>>16; }
inline std::uint32_t base_progress(int native_missions) noexcept {
    const unsigned n=static_cast<unsigned>(std::clamp(native_missions,0,65535));
    return n<<16;
}
inline bool valid_progress(std::uint32_t p) noexcept {
    return (p&255u)<=max_role_wins && ((p>>8)&255u)<=max_role_wins;
}
inline std::uint32_t advance(std::uint32_t p,int missions,Role specialist) noexcept {
    if(!valid_progress(p) || missions<0 || missions>65535) return p;
    const unsigned now=static_cast<unsigned>(missions),prev=last_missions(p);
    if(now<=prev) return p; // duplicate debrief, reload or loss cannot farm role wins
    unsigned eng=engineer_wins(p),med=medic_wins(p);
    if(specialist==Role::engineer) eng=std::min(max_role_wins,eng+1u);
    if(specialist==Role::medic) med=std::min(max_role_wins,med+1u);
    return (now<<16)|(med<<8)|eng;
}
struct Settlement { std::uint32_t word,progress; };
inline Settlement settle(const Rules& r,std::uint32_t previous,std::uint32_t progress,
                         const Sortie& sortie,int suit,unsigned planet) noexcept {
    if(!r.enabled||!campaign(sortie.level)||!valid_award_word(previous)||
       !valid_progress(progress)) return {previous,progress};
    const auto p=advance(progress,sortie.missions_total,role(suit));
    unsigned a=awards(previous);
    for(std::size_t i=0;i<defaults.size();++i) {
        const auto& m=defaults[i];
        if(sortie.missions_total>=m.wins && sortie.kills_total>=m.kills &&
           sortie.personal>=m.personal && sortie.xp_total>=m.xp &&
           planet>=static_cast<unsigned>(m.planet) &&
           engineer_wins(p)>=static_cast<unsigned>(m.engineer_wins) &&
           medic_wins(p)>=static_cast<unsigned>(m.medic_wins))
            a|=1u<<static_cast<unsigned>(i);
    }
    return {pack(a),p};
}
inline Stats bonus(std::uint32_t w) noexcept {
    Stats b{};
    for_each_award<defaults.size()>(awards(w),[&](std::size_t i) {
        for(std::size_t k=0;k<b.size();++k) b[k]+=defaults[i].bonus[k];
    });
    return b;
}
inline int fire_range_bonus(std::uint32_t w) noexcept {
    int b=0;
    for_each_award<defaults.size()>(awards(w),[&](std::size_t i) {b+=defaults[i].fire_range;});
    return b;
}
inline int action_speed(std::uint32_t w,Role r) noexcept {
    int speed=0;
    for_each_award<defaults.size()>(awards(w),[&](std::size_t i) {
        const auto& m=defaults[i];
        if((r==Role::engineer&&m.engineer_wins>0) ||
           (r==Role::medic&&m.medic_wins>0))
            speed=std::max(speed,m.action_speed);
    });
    return speed;
}
inline float accelerated_recovery(float before,float native_after,float max_value,int bonus_percent) noexcept {
    if(!(max_value>before)||!(native_after>before)||bonus_percent<=0 ||
       !(native_after<=max_value)) return native_after;
    const float boosted=before+(native_after-before)*(1.f+0.01f*bonus_percent);
    return std::min(max_value,boosted);
}
// Fixed-width 8-digit hexadecimal values, no sscanf overread; also used by CI.
inline bool decode_hex(std::string_view s,std::uint32_t& v) noexcept {
    if(s.size()!=8) return false;
    std::uint32_t n=0;
    for(char c:s) {
        unsigned nibble;
        if(c>='0'&&c<='9') nibble=static_cast<unsigned>(c-'0');
        else if(c>='a'&&c<='f') nibble=static_cast<unsigned>(c-'a'+10);
        else if(c>='A'&&c<='F') nibble=static_cast<unsigned>(c-'A'+10);
        else return false;
        n=(n<<4)|nibble;
    }
    v=n;return true;
}
inline bool decode_pair(std::string_view str,std::uint32_t& word,std::uint32_t& progress) noexcept {
    if(str.size()!=17||str[8]!=',') return false;
    std::uint32_t w=0,p=0;
    if(!decode_hex(str.substr(0,8),w)||!decode_hex(str.substr(9),p)||
       !valid_award_word(w)||!valid_progress(p)) return false;
    word=w;progress=p;return true;
}
} // namespace fw031::extra
