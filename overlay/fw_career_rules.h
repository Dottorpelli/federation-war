#pragma once
#include "fw_custom_mission.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace fw031 {
using Stats = std::array<int,7>; // STR ACC RANGE HP SPD PSI ARM, percentage points
struct Grade { const char* short_name; const char* title; int family; int xp; Stats bonus; };
inline constexpr std::array<Grade,15> grade_defaults{{
    {"Pvt","Private",0,0,{0,0,0,0,0,0,0}},
    {"PFC","Private First Class",0,150,{5,5,4,7,3,5,4}},
    {"LCpl","Lance Corporal",1,450,{10,10,8,14,6,10,8}},
    {"Cpl","Corporal",2,1800,{15,15,12,21,9,15,12}},
    {"SrCpl","Senior Corporal",2,2400,{20,20,16,28,12,20,16}},
    {"Sgt","Sergeant",3,3500,{25,25,20,35,15,25,20}},
    {"SSgt","Staff Sergeant",3,4000,{30,30,24,42,18,30,24}},
    {"GySgt","Gunnery Sergeant",3,4500,{35,35,28,49,21,35,28}},
    {"MSgt","Master Sergeant",3,5000,{40,40,32,56,24,40,32}},
    {"SgtMaj","Sergeant Major",3,5500,{45,45,36,63,27,45,36}},
    {"3rd Lt","3rd Lieutenant",4,6000,{50,50,40,70,30,50,40}},
    {"2nd Lt","2nd Lieutenant",5,9500,{55,55,44,77,33,55,44}},
    {"1st Lt","1st Lieutenant",6,12500,{60,60,48,84,36,60,48}},
    {"Maj","Major",7,16000,{65,65,52,91,39,65,52}},
    {"Col","Colonel",8,20000,{70,70,56,98,42,70,56}}
}};
inline constexpr std::array<int,9> first_grade{0,2,3,5,10,11,12,13,14};
inline constexpr std::array<int,9> first_level{0,6,9,14,19,26,32,38,44};
// Appending XP preserves existing aggregate declarations and the first ten IDs.
struct Medal { const char* key; const char* title; const char* abbr; int wins,kills,sorties,personal,planet; Stats bonus; int xp=0; };
inline constexpr std::size_t legacy_medal_count=10, medal_count=20;
static_assert(medal_count==20,"V2 save word allocates exactly twenty medal bits");
inline constexpr std::array<Medal,medal_count> medal_defaults{{
    {"SealOfReturn","Seal of Return","SoR",1,0,0,0,0,{0,0,0,5,0,0,0}},
    {"FlintNeedle","Flint Needle","FN",0,25,0,0,0,{0,5,0,0,0,0,0}},
    {"WatchOrbit","Watch Orbit","WO",0,0,5,0,0,{0,0,10,0,0,0,0}},
    {"CopperBreach","Copper Breach","CB",3,50,0,0,0,{0,10,0,0,0,0,0}},
    {"BlackMeridian","Black Meridian","BM",0,0,20,0,0,{0,0,0,15,0,0,0}},
    {"BughouseI","Bughouse I","BH1",0,0,0,0,0,{0,0,5,0,0,0,0}},
    {"KlendathuService","Klendathu Service","KS",0,0,0,0,3,{0,0,0,10,0,0,0}},
    {"AssaultQualified","Assault Qualified","AQ",0,0,0,8,0,{0,15,0,0,0,0,0}},
    {"FieldEndurance","Field Endurance","FE",0,0,0,0,0,{0,0,0,10,0,0,0}},
    {"SectionLeader","Section Leader","SL",0,0,0,0,0,{0,0,15,0,0,0,0}},
    {"ArachnidReaper","Arachnid Reaper","AR",0,501,0,0,0,{0,10,0,15,0,0,0}},
    {"ExterminationCross","Extermination Cross","EC",0,1000,0,0,0,{0,15,0,0,0,0,20}},
    {"VeteranStar","Veteran Star","VS",0,0,0,0,0,{0,0,0,20,5,0,0},20000},
    {"MasterOfArms","Master of Arms","MA",0,0,0,0,0,{0,0,15,0,0,0,15},30000},
    {"LivingLegend","Living Legend","LL",0,0,0,0,0,{0,0,0,35,0,20,0},45000},
    {"IronVanguard","Iron Vanguard","IV",10,0,0,0,0,{0,0,0,20,0,0,15}},
    {"CampaignLaureate","Campaign Laureate","CL",15,0,0,0,0,{0,0,15,0,5,0,0}},
    {"Stormbreaker","Stormbreaker","SB",0,0,0,50,0,{0,0,0,15,10,0,0}},
    {"SteelGuardian","Steel Guardian","SG",20,0,0,0,0,{0,0,0,25,0,0,25}},
    {"FederationParagon","Federation Paragon","FP",15,1500,0,0,0,{0,0,0,25,5,0,15},30000}
}};
// Indexed by the eight native award words, not by locale-dependent names.
// Award 5 and 6 also grant flat armour points so unarmoured soldiers benefit.
inline constexpr std::array<Stats,8> vanilla_defaults{{
    {0,0,0,5,0,0,0}, // C1M3 mission award
    {0,5,0,0,0,0,0}, // C2M2 mission award
    {0,0,10,0,0,0,0}, // C3M3 mission award
    {5,5,0,0,0,0,0}, // 21 kills (native STR +20%)
    {0,0,0,5,5,0,0}, // 11 missions (native ACC, HP, RANGE +20%)
    {0,0,0,0,5,0,0}, // Special original award 5
    {0,0,0,10,0,0,0}, // Special original award 6 (native HP +20%)
    {10,0,0,0,0,10,0}, // Special original award 7
}};
inline constexpr std::array<int,8> vanilla_armour_defaults{0,0,0,0,0,5,5,0};
struct Rules {
    std::array<int,15> xp{};
    std::array<Stats,15> rank_bonus{};
    std::array<int,15> rank_armour{};
    std::array<int,15> fire_range{};
    std::array<int,9> limits{64,8,4,4,1,1,1,1,1};
    std::array<Medal,medal_count> medals=medal_defaults;
    std::array<Stats,8> vanilla_bonus=vanilla_defaults;
    std::array<int,8> vanilla_armour=vanilla_armour_defaults;
    int mission_xp=1000;
    bool enabled=false;
    Rules() { for(std::size_t i=0;i<xp.size();++i) { xp[i]=grade_defaults[i].xp; rank_bonus[i]=grade_defaults[i].bonus; rank_armour[i]=2*static_cast<int>(i); fire_range[i]=3*static_cast<int>(i); } }
    bool valid() const {
        // Accept the previous capacity in existing settings; runtime upgrades
        // that one structural quota before applying the career rules.
        if(xp[0]!=0 || mission_xp<0 || mission_xp>100000 || (limits[0]!=57 && limits[0]!=64)) return false;
        for(std::size_t i=1;i<xp.size();++i) if(xp[i]<=xp[i-1] || xp[i]>1000000) return false;
        for(std::size_t i=1;i<limits.size();++i) if(limits[i]<0 || limits[i]>64) return false;
        for(const auto& b:rank_bonus) for(int n:b) if(n<0 || n>100) return false;
        for(int n:rank_armour) if(n<0||n>100) return false;
        for(int n:fire_range) if(n<0||n>100) return false;
        for(const auto& b:vanilla_bonus) for(int n:b) if(n<0 || n>100) return false;
        for(int n:vanilla_armour) if(n<0 || n>100) return false;
        for(const auto& m:medals) {
            if(m.wins<0 || m.wins>100000 || m.kills<0 || m.kills>10000000 || m.sorties<0 || m.sorties>100000 ||
               m.personal<0 || m.personal>100000 || m.planet<0 || m.planet>7 || m.xp<0 || m.xp>10000000) return false;
            for(int n:m.bonus) if(n<0 || n>100) return false;
        }
        for(std::size_t i=legacy_medal_count;i<medals.size();++i) {
            const auto& m=medals[i];
            if(!(m.wins||m.kills||m.sorties||m.personal||m.planet||m.xp)) return false;
        }
        // Zero cannot silently turn a normal decoration into a free award.
        return medals[0].wins>0 && medals[1].kills>0 && medals[2].sorties>0 &&
               medals[3].wins>0 && medals[3].kills>0 && medals[4].sorties>0 &&
               medals[6].planet>=1 && medals[7].personal>0;
    }
};
inline int grade(const Rules& r,int family,int xp) {
    if(family<0 || family>8) return 0;
    int g=first_grade[static_cast<std::size_t>(family)];
    for(int i=g+1;i<15 && grade_defaults[static_cast<std::size_t>(i)].family==family;++i)
        if(xp>=r.xp[static_cast<std::size_t>(i)]) g=i;
    return g;
}
// The original equipment table has no armor entries for native families 7/8:
// those ranks originally had no promotion slots. Extended officers retain the
// highest native officer's armor choices. This is only a table lookup alias;
// saved rank, experience, class unlocks and specialization checks stay native.
inline int armor_rule_family(const Rules& r,int family) {
    return r.enabled && (family==7 || family==8) ? 6 : family;
}
// Only a positive native engagement distance of a verified roster weapon
// is scaled. No change to projectile or damage-source attributes.
inline float engagement_range(const Rules& r,int family,int xp,float native,bool verified,int medal_fire_range=0,int doctrine_fire_range=0,int equipment_fire_range=0,int command_fire_range=0) {
    if(!verified||family<0||family>8||!(native>0.f)) return native;
    const int career_pct=r.enabled?r.fire_range[static_cast<std::size_t>(grade(r,family,xp))]+
        std::clamp(medal_fire_range,0,25)+std::clamp(doctrine_fire_range,0,15):0;
    const int total=std::clamp(career_pct+std::clamp(equipment_fire_range,0,15)+(r.enabled?std::clamp(command_fire_range,0,15):0),0,65);
    return native*(1.f+0.01f*static_cast<float>(total));
}
inline bool infantry_weapon_type(int type) {
    // The pinned catalog has weapon types 143..200, with two technology entries.
    // The separate child-list and active-player-roster match is also mandatory.
    return type>=143 && type<=200 && type!=195 && type!=196;
}
struct Level { int level,xp,unknown,rank; };
static_assert(sizeof(Level)==16);
inline std::array<Level,50> levels(const Rules& r,const std::array<Level,50>& original) {
    auto out=original;
    for(std::size_t f=0;f<8;++f) {
        const int a=first_level[f],b=first_level[f+1];
        const int lo=r.xp[static_cast<std::size_t>(first_grade[f])];
        const int hi=r.xp[static_cast<std::size_t>(first_grade[f+1])];
        for(int i=a;i<b;++i) {
            // Require enough XP integers to preserve distinct level thresholds.
            out[static_cast<std::size_t>(i)].xp=lo+static_cast<int>(static_cast<int64_t>(hi-lo)*(i-a)/(b-a));
        }
    }
    const int base=r.xp[14];
    for(std::size_t i=44;i<out.size();++i) out[i].xp=base+original[i].xp-original[44].xp;
    return out;
}
inline bool monotonic(const std::array<Level,50>& a) {
    for(std::size_t i=1;i<a.size();++i) if(a[i].xp<=a[i-1].xp) return false;
    return true;
}
inline bool eq(std::string_view a,std::string_view b) {
    if(a.size()!=b.size()) return false;
    for(std::size_t i=0;i<a.size();++i) {
        auto up=[](char c){ return c>='a'&&c<='z'?static_cast<char>(c-'a'+'A'):c; };
        if(up(a[i])!=up(b[i])) return false;
    }
    return true;
}
inline bool campaign(std::string_view level) {
    if(eq(level,"ENDGAME")||custom_mission::parse(level).valid()) return true;
    if(level.size()!=4 || (level[0]!='C'&&level[0]!='c') || (level[2]!='M'&&level[2]!='m')) return false;
    return level[1]>='1'&&level[1]<='3'&&level[3]>='1'&&level[3]<='7'&&!eq(level,"C1M1");
}
inline bool klendathu(std::string_view level) {
    const auto custom=custom_mission::parse(level);
    return (custom.valid()&&custom.theatre=='K')||eq(level,"C1M2")||eq(level,"C1M3")||eq(level,"C3M4")||eq(level,"C3M5")||eq(level,"C3M6")||eq(level,"C3M7");
}
// The legacy record has eight original award words. Keep them untouched.
// The optional extension stays entirely within the existing DWORD at +0xb8.
// V1: 16-bit FW tag, three reserved zero bits, 3 theatre bits, 10 medals.
// V2: distinct 9-bit tag, 3 theatre bits, 20 medals. Never reinterpret V1 theatre
// bits as new medals. Both formats are decoded; all new settlements emit V2.
inline constexpr uint32_t legacy_magic=0x46570000u, legacy_mask_bits=0x3ffu;
inline constexpr uint32_t magic=0x46800000u, tag_mask=0xff800000u, mask_bits=0xfffffu;
inline bool legacy_valid_word(uint32_t w) { return (w&0xffff0000u)==legacy_magic && (w&0xe000u)==0; }
inline bool current_valid_word(uint32_t w) { return (w&tag_mask)==magic; }
inline bool valid_word(uint32_t w) { return legacy_valid_word(w)||current_valid_word(w); }
inline unsigned awards(uint32_t w) {
    if(legacy_valid_word(w)) return w&legacy_mask_bits;
    return current_valid_word(w)?w&mask_bits:0u;
}
inline unsigned planet_wins(uint32_t w) {
    if(legacy_valid_word(w)) return (w>>10)&7u;
    return current_valid_word(w)?(w>>20)&7u:0u;
}
inline uint32_t pack(unsigned a,unsigned p) { return magic|(a&mask_bits)|((p&7u)<<20); }
inline uint32_t canonical_word(uint32_t w) { return valid_word(w)?pack(awards(w),planet_wins(w)):w; }
inline uint32_t legacy_word(uint32_t w) {
    return valid_word(w)?legacy_magic|(awards(w)&legacy_mask_bits)|(planet_wins(w)<<10):w;
}
// Strict, bounded save metadata parsing shared by runtime and native-free tests.
// The section determines the expected format; malformed V2 cannot masquerade
// as a V1 record. Conversion happens before data reaches the soldier record.
inline bool decode_metadata_word(std::string_view encoded,unsigned version,uint32_t& out) {
    if(encoded.size()!=8 || (version!=1&&version!=2)) return false;
    uint32_t w=0;
    for(char c:encoded) {
        unsigned value;
        if(c>='0'&&c<='9') value=static_cast<unsigned>(c-'0');
        else if(c>='A'&&c<='F') value=static_cast<unsigned>(c-'A')+10u;
        else if(c>='a'&&c<='f') value=static_cast<unsigned>(c-'a')+10u;
        else return false;
        w=(w<<4)|value;
    }
    if(version==1 ? !legacy_valid_word(w) : !current_valid_word(w)) return false;
    out=canonical_word(w);
    return true;
}
inline bool restore_metadata_word(uint32_t current,std::string_view encoded,unsigned version,uint32_t& out) {
    uint32_t saved=0;
    if(!decode_metadata_word(encoded,version,saved)) return false;
    if(current!=0 && (!valid_word(current)||canonical_word(current)!=saved)) return false;
    out=saved;
    return true;
}
struct Sortie {
    std::string_view level;
    int kills_total,missions_total,personal;
    bool complete_section;
    int xp_total=0;
    int led_survivors=0; // Debrief only. Includes the leader and any surviving attached specialist.
};
inline uint32_t settle(const Rules& r,uint32_t old,const Sortie& s) {
    if(!r.enabled || !campaign(s.level) || (old!=0&&!valid_word(old))) return old;
    unsigned a=awards(old),p=planet_wins(old);
    if(klendathu(s.level)&&p<7) ++p;
    const auto& m=r.medals;
    // In the legacy campaign only completed victories of surviving soldiers
    // are committed. Native mission count is therefore the victory/survival count.
    if(s.missions_total>=m[0].wins) a|=1u;
    if(s.kills_total>=m[1].kills) a|=2u;
    if(s.missions_total>=m[2].sorties) a|=4u;
    if(s.missions_total>=m[3].wins&&s.kills_total>=m[3].kills) a|=8u;
    if(s.missions_total>=m[4].sorties) a|=16u;
    if(eq(s.level,"C1M2")) a|=32u;
    if(p>=static_cast<unsigned>(m[6].planet)) a|=64u;
    if(s.personal>=m[7].personal) a|=128u;
    // Field Endurance (bit 8) deliberately not awarded: no verified ending HP.
    if(s.complete_section) a|=512u;
    // Lifetime counters and XP are supplied AFTER native victory settlement.
    // New medals use conjunction for combined goals and their bit is permanent:
    // repeated qualifying victories cannot grant the same bonus more than once.
    for(std::size_t i=legacy_medal_count;i<m.size();++i) {
        const auto& goal=m[i];
        if((goal.wins||goal.kills||goal.sorties||goal.personal||goal.planet||goal.xp) &&
           s.missions_total>=goal.wins && s.kills_total>=goal.kills &&
           s.missions_total>=goal.sorties && s.personal>=goal.personal &&
           p>=static_cast<unsigned>(goal.planet) && s.xp_total>=goal.xp)
            a|=1u<<static_cast<unsigned>(i);
    }
    return pack(a,p);
}
// Iterate only present awards, in the same ascending order as the
// full scans. Ignore bits outside each table, including native padding.
template<std::size_t N,class F>
inline void for_each_award(unsigned mask,F visit) noexcept {
    static_assert(N>0&&N<32);
    for(mask&=(1u<<N)-1u;mask;mask&=mask-1u)
        visit(static_cast<std::size_t>(std::countr_zero(mask)));
}
inline Stats bonus(const Rules& r,int family,int xp,uint32_t w,unsigned native=0) {
    Stats out{};
    if(!r.enabled) return out;
    out=r.rank_bonus[static_cast<std::size_t>(grade(r,family,xp))];
    for_each_award<medal_defaults.size()>(awards(w),[&](std::size_t i) {
        for(std::size_t k=0;k<out.size();++k) out[k]+=r.medals[i].bonus[k];
    });
    for_each_award<vanilla_defaults.size()>(native,[&](std::size_t i) {
        for(std::size_t k=0;k<out.size();++k) out[k]+=r.vanilla_bonus[i][k];
    });
    return out;
}
inline int armour_points(const Rules& r,unsigned native,int family=0,int xp=0) {
    if(!r.enabled) return 0;
    int out=r.rank_armour[static_cast<std::size_t>(grade(r,family,xp))];
    for_each_award<vanilla_armour_defaults.size()>(native,[&](std::size_t i) {out+=r.vanilla_armour[i];});
    return out;
}
inline unsigned native_mask(const std::array<int,8>& state) {
    unsigned out=0;
    for(std::size_t i=0;i<state.size();++i) if(state[i]==1) out|=1u<<i;
    return out;
}
inline std::string newly_earned(uint32_t a,uint32_t b) {
    std::string result;
    const unsigned earned=awards(b)&~awards(a);
    for(std::size_t i=0;i<medal_defaults.size();++i) if(earned&(1u<<i)) {
        if(!result.empty()) result+=" / ";
        result+=medal_defaults[i].title;
    }
    return result;
}
}

