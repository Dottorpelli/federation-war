#pragma once
#include "fw_doctrine.h"
#include "fw_modules.h"
#include "fw_command.h"
#include "fw_arsenal_upgrade.h"
#include <array>
#include <cmath>
#include <cstdio>
#include <string>

namespace fw031::dossier {
enum class Page : unsigned {effective=0,breakdown=1,qualifications=2};
inline constexpr std::array<const char*,3> tabs{{"Stats","Bonus","Skills"}};
inline constexpr std::array<const char*,3> tab_tips{{
    "Base and final values. Select a stat to inspect its bonuses.",
    "Select Leader for squad bonuses. Use the arrows to change stat.",
    "Qualifications at 1, 3 and 5 victories. A star marks an active skill."
}};
inline constexpr std::array<const char*,7> stat_labels{{"STR:","ACC:","RNG:","HP:","SPD:","PSI:","ARM:"}};
inline constexpr std::array<const char*,7> stat_names{{
    "Strength","Accuracy","Range","Health","Speed","Psionics","Armour"
}};
inline constexpr std::array<const char*,6> short_roles{{"Aslt:","Hvy:","Mrks:","Pion:","Rcn:","Lead:"}};

struct Selection {
    Page page=Page::effective;
    unsigned stat=0;
    bool leader_detail=false;
    void select_tab(Page next) noexcept {
        page=next;
        leader_detail=false;
    }
    void select_row(unsigned index,bool left_half) noexcept {
        if(index>=stat_labels.size()) return;
        if(page==Page::effective) {
            stat=index;
            select_tab(Page::breakdown);
        } else if(page==Page::breakdown&&leader_detail) {
            if(index==0) leader_detail=false;
        } else if(page==Page::breakdown&&index==1) {
            leader_detail=true;
        } else if(page==Page::breakdown&&index==0) {
            const auto count=static_cast<unsigned>(stat_labels.size());
            stat=(stat+(left_half?count-1u:1u))%count;
        }
    }
};
struct Sources {
    Stats rank{},medals{},qualification{};
    int rank_armour=0,medal_armour=0;
};
inline Sources sources(const Rules& r,const void* soldier) noexcept {
    Sources out{};
    if(!soldier||!r.enabled) return out;
    const int family=static_cast<int>(equipment::read_word(soldier,0x54));
    const int xp=static_cast<int>(equipment::read_word(soldier,0x7c));
    if(family<0||family>8) return out;
    const auto g=static_cast<std::size_t>(grade(r,family,xp));
    out.rank=r.rank_bonus[g];out.rank_armour=r.rank_armour[g];
    std::array<int,8> native{};
    for(std::size_t i=0;i<native.size();++i)
        native[i]=static_cast<int>(equipment::read_word(soldier,0x98+4*static_cast<int>(i)));
    const unsigned earned=native_mask(native);
    const auto all=bonus(r,family,xp,equipment::read_word(soldier,0xb8),earned);
    const auto x=extra::bonus(equipment::read_word(soldier,extra::awards_offset));
    for(std::size_t i=0;i<out.medals.size();++i) out.medals[i]=all[i]-out.rank[i]+x[i];
    out.medal_armour=armour_points(r,earned,family,xp)-out.rank_armour;
    out.qualification=doctrine::active_bonus(soldier,static_cast<int>(g));
    return out;
}
inline float equipped_before_career(float effective,const Sources& s,int i) noexcept {
    if(i<0||i>=7||!std::isfinite(effective)) return effective;
    const auto k=static_cast<std::size_t>(i);
    const float fixed=i==6?static_cast<float>(s.rank_armour+s.medal_armour):0.f;
    const float multiplier=1.f+0.01f*(s.rank[k]+s.medals[k]+s.qualification[k]);
    return multiplier>0.f?(effective-fixed)/multiplier:effective;
}
// Keep labels and figures independent so the final value never shifts when
// the base, equipment or qualification changes width.
struct Row {
    std::string label,left,right,tip;
    int change=0;
    unsigned wins=0;
    bool active=false;
};
using Rows=std::array<Row,7>;

inline std::string number(float n) {
    if(!std::isfinite(n)) return "-";
    if(std::abs(n)<0.05f) return "0";
    char value[48]{};
    std::snprintf(value,sizeof(value),"%.1f",static_cast<double>(n));
    std::string text(value);
    if(text.ends_with(".0")) text.resize(text.size()-2);
    return text;
}
inline std::string delta(float n) {
    auto text=number(n);
    return n>0.f&&text!="0"&&text!="-"?"+"+text:text;
}
inline int direction(float n) noexcept {
    return n>=0.05f?1:n<=-0.05f?-1:0;
}
inline Row contribution(const char* label,int percent,int flat,const char* source) {
    Row row;
    row.label=label;
    row.right=delta(static_cast<float>(percent))+"%";
    row.tip=std::string(source)+" "+row.right+" of the equipped value.";
    if(flat) {
        row.left=row.right;
        row.right=delta(static_cast<float>(flat));
        row.tip+=" Also "+row.right+" armour points after scaling.";
    }
    row.change=percent||flat?1:0;
    return row;
}
// This page describes the squad's maximum conditional modifiers. Hit
// probability is a relative roll adjustment. Fire range is not sight (RNG).
// Neither belongs in the standing ACC or RNG totals.
inline std::string rate(int value) {
    return value>0?"+"+std::to_string(value)+"%":"-";
}
inline bool has_leader(const command::Preview& p) noexcept {
    return p.squad>=0&&p.squad<platoon::squad_count&&p.grade>=5&&p.grade<15&&p.bonus.accuracy>0;
}
inline std::string command_hint(const command::Preview& p) {
    if(p.squad<0) return "No active squad assignment. Reserves have no leader bonus.";
    std::string line="Squad "+std::to_string(p.squad+1)+" | ";
    if(!has_leader(p)) return line+"The first slot needs a living infantry Sergeant or higher.";
    line+=p.issuing?"Grants allies ":"Receives from leader ";
    line+=rate(p.bonus.accuracy)+" hit chance";
    if(p.bonus.range) line+=", "+rate(p.bonus.range)+" fire range";
    return line+" within "+std::to_string(static_cast<int>(command::radius(p.uplink)))+" units.";
}
inline Row command_summary(const command::Preview& p) {
    Row row;
    row.label="Leader:";
    row.right=p.squad<0?"Reserve":"No leader";
    if(has_leader(p)) {
        row.right=rate(p.bonus.accuracy)+" / "+rate(p.bonus.range);
        row.active=true;
    }
    row.tip=command_hint(p)+" Click for details.";
    return row;
}
inline Rows command_details(const command::Preview& p) {
    Rows rows{};
    const bool ready=has_leader(p);
    const auto rank=ready?command::rank_bonus(p.grade):command::Bonus{};
    const auto link=ready&&p.uplink;
    const auto reach=static_cast<int>(command::radius(link));
    rows[0]={"Bonus:","","Leader","Back to the selected stat and its permanent bonuses."};
    std::string status="Reserve";
    if(p.squad>=0) {
        status=std::to_string(p.squad+1);
        status+=ready?(p.issuing?" Grants":" Receives"):" Inactive";
    }
    rows[1]={"Squad:","",status,command_hint(p)};
    rows[2]={ready?std::to_string(reach)+" u:":"Area:","Hit","Range",
             "Both soldiers must be alive and within the displayed radius in mission. The leader cannot receive this bonus."};
    rows[3]={ready?std::string(grade_defaults[static_cast<std::size_t>(p.grade)].short_name)+":":"Rank:",
             rate(rank.accuracy),rate(rank.range),
             ready?std::string(grade_defaults[static_cast<std::size_t>(p.grade)].title)+" | Squad bonus from rank.":
                   "Assign a Sergeant or higher to the first ordinary slot. The attached specialist can receive the bonus."};
    const int tier=ready?std::clamp(p.tier,0,3):0;
    rows[4]={"Skill:",rate(command::leadership_hit(tier)),"-",
             tier?std::string("Combat Leader ")+doctrine::tier_names[static_cast<std::size_t>(tier)]+
                " | Squad hit bonus. The holder's personal ACC is already included under Skill.":
                "Combat Leader gives +2%, +4% or +6% relative hit chance at 1, 3 or 5 qualifying victories."};
    const auto equipment_bonus=command::uplink_bonus(link);
    rows[5]={"Link:",rate(equipment_bonus.accuracy),rate(equipment_bonus.range),
             link?"Tactical Uplink equipped. Command radius increases from 30 to 45 units.":
                  "Equip Tactical Uplink on the leader for +10% hit chance, +5% fire range and 45 units of coverage."};
    rows[6]={"Max:",ready?rate(p.bonus.accuracy):"-",ready?rate(p.bonus.range):"-",
             "Hit chance scales relatively up to 100%. Fire range shares the +65% cap. Neither changes standing ACC or sight."};
    return rows;
}
inline Rows breakdown(const Rules& rules,const void* soldier,const float* effective,unsigned stat,
                      const command::Preview& leader={}) {
    const auto sources_here=sources(rules,soldier);
    const int index=static_cast<int>(stat);
    const float base=arsenal::read<float>(soldier,0x5c+4*index);
    const float total=effective[stat];
    const float gear=equipped_before_career(total,sources_here,index)-base;
    const bool armour=stat==6;
    Rows rows{};
    rows[0]={"Stat:","",stat_names[stat],"Choose the previous or next stat. Select Stats for all values."};
    rows[1]=command_summary(leader);
    rows[2]={"Gear:","",delta(gear),"Equipment adjustment before applying career bonuses.",direction(gear)};
    rows[3]=contribution("Rank:",sources_here.rank[stat],armour?sources_here.rank_armour:0,"Rank");
    rows[4]=contribution("Medal:",sources_here.medals[stat],armour?sources_here.medal_armour:0,"Medals");
    rows[5]=contribution("Skill:",sources_here.qualification[stat],0,"Active qualifications");
    if(index==1&&rules.enabled) {
        const int personal=doctrine::personal_leadership(doctrine::word(soldier),equipment::unit_type(soldier),
            grade(rules,arsenal::read<int>(soldier,0x54),arsenal::read<int>(soldier,0x7c)));
        if(personal) rows[5].tip+=" Includes personal Combat Leader ACC "+rate(personal)+".";
    }
    rows[6]={"Total:",number(base),number(total),
             "Base "+number(base)+" to "+number(total)+" with equipment and personal bonuses. Squad effects apply only in mission.",
             direction(total-base)};
    return rows;
}
inline std::string support_tier_label(unsigned wins) {
    const char* tier=wins>=20?"III":wins>=10?"II":wins>=5?"I":"-";
    return std::string(tier)+" "+std::to_string(wins)+"/20";
}
inline Rows qualifications(const Rules& rules,const void* soldier) {
    Rows rows{};
    const auto word=doctrine::word(soldier);
    const auto loadout=doctrine::loadout(soldier);
    const auto primary=doctrine::primary(loadout);
    const int family=static_cast<int>(equipment::read_word(soldier,0x54));
    const int xp=static_cast<int>(equipment::read_word(soldier,0x7c));
    const bool leadership=doctrine::ordinary(loadout.suit)&&grade(rules,family,xp)>=5;
    for(unsigned i=0;i<doctrine::names.size();++i) {
        const auto role=static_cast<doctrine::Role>(i);
        const auto tier=static_cast<std::size_t>(doctrine::tier(word,role));
        Row& row=rows[i];
        row.label=short_roles[i];
        row.active=rules.enabled&&tier>0&&(role==primary||(role==doctrine::Role::leader&&leadership));
        row.wins=(std::min)(doctrine::count(word,role),doctrine::tier_three_wins);
        row.left=tier?doctrine::tier_names[tier]:"-";
        if(row.active) row.left+="*";
        row.right=std::to_string(row.wins)+"/5";
        row.tip=doctrine::names[i];
        if(row.active) row.tip+=" (active)";
        if(tier==3) row.tip+=". Maximum tier.";
        else {
            const unsigned next=tier==0?doctrine::tier_one_wins:
                tier==1?doctrine::tier_two_wins:doctrine::tier_three_wins;
            const auto need=next-row.wins;
            row.tip+=". "+std::to_string(need)+(need==1?" more victory":" more victories")+
                     " for tier "+doctrine::tier_names[tier+1]+".";
        }
    }
    const auto progress=equipment::read_word(soldier,extra::progress_offset);
    const unsigned eng=extra::engineer_wins(progress),med=extra::medic_wins(progress);
    rows[6]={"E/M:",std::to_string(eng)+"/20",std::to_string(med)+"/20",
             "Engineer "+support_tier_label(eng)+", Medic "+support_tier_label(med)+
             ". Medals at 5, 10 and 20 victories."};
    return rows;
}
inline Rows make(Selection selected,const Rules& rules,const void* soldier,const float* effective,
                 const command::Preview& leader={}) {
    if(!soldier||!effective||selected.stat>=stat_labels.size()) return {};
    if(selected.page==Page::qualifications) return qualifications(rules,soldier);
    if(selected.page==Page::breakdown)
        return selected.leader_detail?command_details(leader):breakdown(rules,soldier,effective,selected.stat,leader);
    Rows rows{};
    for(int i=0;i<7;++i) {
        const auto k=static_cast<std::size_t>(i);
        const float base=arsenal::read<float>(soldier,0x5c+i*4);
        const float change=effective[i]-base;
        auto& row=rows[k];
        row.label=stat_labels[k];
        row.left=number(base);
        row.right=number(effective[i]);
        row.tip=std::string(stat_names[k])+" "+row.left+" to "+row.right+
                " ("+delta(change)+"). Click for bonuses.";
        row.change=direction(change);
    }
    return rows;
}
} // namespace fw031::dossier
