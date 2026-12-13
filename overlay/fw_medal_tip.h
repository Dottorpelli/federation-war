#pragma once
#include "fw_career_extra.h"
#include <array>
#include <string>
#include <string_view>

namespace fw031::medal_tip {
inline constexpr int original_count=static_cast<int>(vanilla_defaults.size());
inline constexpr int veteran_start=original_count+static_cast<int>(medal_count);
inline constexpr int marshal_id=veteran_start+static_cast<int>(extra::defaults.size());
inline constexpr int count=marshal_id+1;
static_assert(marshal_id==39);
inline constexpr std::array<const char*,7> labels{{"STR","ACC","RNG","HP","SPD","PSI","ARM"}};
inline constexpr std::array<const char*,8> fallback{{
    "Klendathu Badge","Mars Badge","Sirius Badge","Claw of Courage",
    "Bronze Eagle","Silver Bolt","Silver Cross","Bronze Cross"
}};
// Native debrief multipliers modify the base once. Keep them separate from
// the configurable career percentages that appear on the Bonus page.
inline constexpr std::array<const char*,8> citation{{
    "Bughouse II","Desert Swarm","Mindsnare","21 kills, base STR +20%",
    "11 missions, base ACC/HP/RNG +20%","Special citation",
    "Special citation, base HP +20%","Special citation"
}};
inline bool valid(int id) noexcept {return id>=0&&id<count;}
inline void append(std::string& line,const std::string& part) {
    if(!line.empty()) line+=", ";
    line+=part;
}
inline std::string goals(int wins,int kills,int personal,int xp,int planet) {
    std::string line;
    if(wins) append(line,std::to_string(wins)+(wins==1?" win":" wins"));
    if(kills) append(line,std::to_string(kills)+(kills==1?" kill":" kills"));
    if(personal) append(line,std::to_string(personal)+(personal==1?" kill in one mission":" kills in one mission"));
    if(xp) append(line,std::to_string(xp)+" XP");
    if(planet) append(line,std::to_string(planet)+(planet==1?" Klendathu win":" Klendathu wins"));
    return line;
}
inline std::string requirement(std::size_t index,const Medal& m) {
    // Mirror settle(): legacy entries have individual conditions. Only
    // later awards combine every configured goal. Both counters use wins.
    switch(index) {
    case 0:return goals(m.wins,0,0,0,0);
    case 1:return goals(0,m.kills,0,0,0);
    case 2:case 4:return goals(m.sorties,0,0,0,0);
    case 3:return goals(m.wins,m.kills,0,0,0);
    case 5:return "Survived Bughouse I";
    case 6:return goals(0,0,0,0,m.planet);
    case 7:return goals(0,0,m.personal,0,0);
    case 8:return "Reserved award";
    case 9:return "Led a full section home";
    default:return goals(std::max(m.wins,m.sorties),m.kills,m.personal,m.xp,m.planet);
    }
}
inline std::string modifiers(const Stats& values,int flat=0) {
    std::string line;
    const auto n=std::count_if(values.begin(),values.end(),[](int v){return v!=0;});
    if(n+(flat?1:0)<=4) {
        for(std::size_t i=0;i<values.size();++i)
            if(values[i]) append(line,std::string(labels[i])+" +"+std::to_string(values[i])+"%");
        if(flat) append(line,"ARM +"+std::to_string(flat)+" pts");
        return line;
    }
    // Dense custom settings must still fit a single 640-wide cursor strip.
    // Merge equal rates but never mix flat armour with a percentage.
    auto pending=values;
    for(std::size_t i=0;i<pending.size();++i) {
        if(!pending[i]) continue;
        if(!line.empty()) line+=' ';
        line+=labels[i];
        for(std::size_t j=i+1;j<pending.size();++j) {
            if(pending[j]!=pending[i]) continue;
            line+='/';
            line+=labels[j];
            pending[j]=0;
        }
        line+="+"+std::to_string(pending[i])+"%";
    }
    if(flat) line+=" ARM+"+std::to_string(flat)+"pt";
    return line;
}
inline std::string make(const Rules& rules,int id,const char* native_title,
                        std::uint32_t veteran_word,extra::Role role) {
    if(!rules.enabled||!valid(id)) return {};
    if(id==marshal_id)
        return "Sky Marshal Commendation | Commander, 20 missions, 10,000 platoon bug kills";
    std::string title,reason,effects;
    if(id<original_count) {
        const auto i=static_cast<std::size_t>(id);
        const std::string_view name=native_title?native_title:"";
        title=name.empty()||name.size()>40||name.find_first_of("\r\n\t")!=std::string_view::npos
            ?fallback[i]:native_title;
        reason=citation[i];
        effects=modifiers(rules.vanilla_bonus[i],rules.vanilla_armour[i]);
        if(title.size()+reason.size()+effects.size()>95) title=fallback[i];
    } else if(id<veteran_start) {
        const auto i=static_cast<std::size_t>(id-original_count);
        const auto& m=rules.medals[i];
        title=m.title;
        reason=requirement(i,m);
        effects=modifiers(m.bonus);
    } else {
        const auto& m=extra::defaults[static_cast<std::size_t>(id-veteran_start)];
        title=m.title;
        effects=modifiers(m.bonus);
        if(m.fire_range) append(effects,"Fire range +"+std::to_string(m.fire_range)+"%");
        if(m.action_speed) {
            const bool medic=m.medic_wins>0;
            const auto required=medic?extra::Role::medic:extra::Role::engineer;
            reason=std::to_string(medic?m.medic_wins:m.engineer_wins)+(medic?" medic wins":" engineer wins");
            std::string rate=medic?"Healing +":"Repair +";
            rate+=std::to_string(m.action_speed)+"%";
            if(extra::action_speed(veteran_word,required)>m.action_speed) rate+=" (superseded)";
            else if(role!=required) rate+=" (inactive)";
            append(effects,rate);
        } else reason=goals(m.wins,m.kills,m.personal,m.xp,m.planet);
    }
    if(effects.empty()) effects="No FW bonus";
    // The cursor draws only one line and copies it into 256 bytes. For
    // unusually dense custom INIs keep every bonus and condense the goals.
    if(title.size()+reason.size()+effects.size()>95&&id>=original_count&&
       reason.size()>18&&reason.find(',')!=std::string::npos)
        reason="Combined goals";
    auto text=title+" | "+reason+" | "+effects;
    return text.size()<192?text:std::string{};
}
} // namespace fw031::medal_tip
