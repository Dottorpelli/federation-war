#pragma once
#include "fw_career_rules.h"
#include "fw_platoon_debrief.h"
#include "fw_career_extra.h"
#include "fw_equipment_layout.h"
#include "fw_doctrine.h"
#include "fw_service_record.h"
#include "fw_marshal.h"
#include "fw_medal_tip.h"
#include "re.h"
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace fw031 {
template<class T> inline T& field(void* p,int offset) {
    return *reinterpret_cast<T*>(static_cast<unsigned char*>(p)+offset);
}
inline std::string absolute_path(const char* relative) {
    char path[4096]{};
    const DWORD n=GetFullPathNameA(relative,static_cast<DWORD>(sizeof(path)),path,nullptr);
    return n>0 && n<sizeof(path)?std::string(path):std::string();
}
inline int number(const std::string& path,const char* section,const char* key,int fallback,bool& ok) {
    char buf[64]{};
    const DWORD n=GetPrivateProfileStringA(section,key,"",buf,static_cast<DWORD>(sizeof(buf)),path.c_str());
    if(n==0) return fallback;
    char* end=nullptr;
    const long val=std::strtol(buf,&end,10);
    if(n>=sizeof(buf)-1 || end==buf || *end!='\0' || val<-10000000L || val>10000000L) {
        ok=false; return fallback;
    }
    return static_cast<int>(val);
}
struct Runtime {
    Rules rules;
    std::array<Level,50> table{};
    Runtime() {
        const auto progression=absolute_path("FederationWar\\progression.ini");
        const auto ranks=absolute_path("FederationWar\\ranks.ini");
        const auto medals=absolute_path("FederationWar\\medals.ini");
        if(progression.empty()||ranks.empty()||medals.empty()) return;
        bool ok=true;
        if(number(progression,"Career","Enabled",0,ok)!=1 || !ok) return;
        rules.mission_xp=number(progression,"Career","MissionXP",rules.mission_xp,ok);
        constexpr const char* keys[7]={"STR","ACC","RANGE","HP","SPD","PSI","ARM"};
        for(std::size_t i=0;i<rules.xp.size();++i) {
            const std::string sec="Grade"+std::to_string(i);
            rules.xp[i]=number(ranks,sec.c_str(),"XP",rules.xp[i],ok);
            for(std::size_t k=0;k<7;++k) rules.rank_bonus[i][k]=number(ranks,sec.c_str(),keys[k],rules.rank_bonus[i][k],ok);
            rules.rank_armour[i]=number(ranks,sec.c_str(),"ArmourPoints",rules.rank_armour[i],ok);
            rules.fire_range[i]=number(ranks,sec.c_str(),"FireRange",rules.fire_range[i],ok);
        }
        for(std::size_t i=0;i<rules.limits.size();++i) {
            const std::string key="Family"+std::to_string(i);
            rules.limits[i]=number(ranks,"Limits",key.c_str(),rules.limits[i],ok);
        }
        if(rules.limits[0]==platoon::legacy_total_count) rules.limits[0]=platoon::total_count;
        for(auto& m:rules.medals) {
            m.wins=number(medals,m.key,"Wins",m.wins,ok);
            m.kills=number(medals,m.key,"Kills",m.kills,ok);
            m.sorties=number(medals,m.key,"Sorties",m.sorties,ok);
            m.personal=number(medals,m.key,"PersonalKills",m.personal,ok);
            m.planet=number(medals,m.key,"TheatreWins",m.planet,ok);
            m.xp=number(medals,m.key,"XP",m.xp,ok);
            for(std::size_t k=0;k<7;++k) m.bonus[k]=number(medals,m.key,keys[k],m.bonus[k],ok);
        }
        for(std::size_t i=0;i<rules.vanilla_bonus.size();++i) {
            const std::string section="Vanilla"+std::to_string(i);
            for(std::size_t k=0;k<7;++k)
                rules.vanilla_bonus[i][k]=number(medals,section.c_str(),keys[k],rules.vanilla_bonus[i][k],ok);
            rules.vanilla_armour[i]=number(medals,section.c_str(),"ArmourPoints",rules.vanilla_armour[i],ok);
        }
        // The pinned Nvidia data layout is the same in image and hook modes.
        const auto& old=re::global<std::array<Level,50>>(0x56ccb8);
        if(!ok||!rules.valid()||old[0].level!=1||old[0].xp!=0||old[44].rank!=8||old[49].level!=50) {
            re::log("FW career disabled: invalid configuration or rank table");
            return;
        }
        table=levels(rules,old);
        if(!monotonic(table)) { re::log("FW career disabled: non-monotonic level thresholds"); return; }
        rules.enabled=true;
        re::log("FW career 0.3.2 enabled: native 9 families / 15 grade titles / 20 extension medals");
    }
};
inline Runtime& runtime() { static Runtime instance; return instance; }
inline bool enabled() { return runtime().rules.enabled; }
inline const Level* level_for(int xp) {
    auto& t=runtime().table;
    std::size_t i=0;
    while(i+1<t.size()&&xp>=t[i+1].xp) ++i;
    return &t[i];
}
inline Level* first_for(int rank) {
    if(rank<0||rank>8) return nullptr;
    return &runtime().table[static_cast<std::size_t>(first_level[static_cast<std::size_t>(rank)])];
}
inline uint32_t word(void* u) {
    return u?field<uint32_t>(u,0xb8):0u;
}
inline const char* title(void* u,bool short_name) {
    const auto g=static_cast<std::size_t>(grade(runtime().rules,field<int>(u,0x54),field<int>(u,0x7c)));
    return short_name?grade_defaults[g].short_name:grade_defaults[g].title;
}
inline bool award_at(void* u,int i) {
    if(!u||!medal_tip::valid(i)) return false;
    if(i==medal_tip::marshal_id) return marshal::earned(u);
    if(i<8) return field<int>(u,0x98+i*4)==1;
    if(i-8<static_cast<int>(medal_defaults.size()))
        return (awards(word(u))&(1u<<static_cast<unsigned>(i-8)))!=0;
    const int extended=i-8-static_cast<int>(medal_defaults.size());
    return extended>=0 && extended<static_cast<int>(extra::defaults.size()) &&
        (extra::awards(equipment::read_word(u,extra::awards_offset)) &
            (1u<<static_cast<unsigned>(extended)))!=0;
}
inline void settle_soldier(void* u,const char* level,int personal,platoon::SectionStrength section,
                           const doctrine::Loadout& sortie_loadout,bool low_health=false) {
    if(!enabled()||!u||!level) return;
    auto& w=field<uint32_t>(u,0xb8);
    if(w!=0&&!valid_word(w)) { re::log("FW career: unrecognized soldier tail; awards skipped"); return; }
    const Sortie sortie{level,field<int>(u,0x78),field<int>(u,0x80),personal,section.complete(),
                        field<int>(u,0x7c),section.survivors()};
    const uint32_t next=settle(runtime().rules,w,sortie);
    const std::string names=newly_earned(w,next);
    w=next;
    const auto old_extra=equipment::read_word(u,extra::awards_offset);
    const auto old_progress=equipment::read_word(u,extra::progress_offset);
    // The host commits the mission count before calling this survivor hook.
    // Share the specialist watermark, including for non-combat objectives.
    if(campaign(level)&&extra::valid_progress(old_progress)&&sortie.missions_total>0&&
       sortie.missions_total<=65535&&static_cast<unsigned>(sortie.missions_total)>extra::last_missions(old_progress))
        service::credit(u,level,low_health);
    const auto old_doctrine=doctrine::word(u);
    const auto new_doctrine=doctrine::settle(runtime().rules.enabled,old_doctrine,old_progress,sortie,
        sortie_loadout,grade(runtime().rules,field<int>(u,0x54),field<int>(u,0x7c)));
    if(new_doctrine!=old_doctrine) {
        equipment::write_word(u,doctrine::offset,new_doctrine);
        const auto qualified=doctrine::newly_qualified(old_doctrine,new_doctrine);
        if(!qualified.empty()) re::log("FW qualification: %s: %s",static_cast<const char*>(u),qualified.c_str());
    }
    const auto new_extra=extra::settle(runtime().rules,old_extra,old_progress,sortie,sortie_loadout.suit,planet_wins(next));
    if(new_extra.word!=old_extra && extra::valid_award_word(old_extra)) {
        const unsigned earned=extra::awards(new_extra.word)&~extra::awards(old_extra);
        for(std::size_t i=0;i<extra::defaults.size();++i) if(earned&(1u<<i))
            re::log("FW veteran award: %s: %s",static_cast<const char*>(u),extra::defaults[i].title);
    }
    equipment::write_word(u,extra::awards_offset,new_extra.word);
    equipment::write_word(u,extra::progress_offset,new_extra.progress);
    if(!names.empty()) re::log("FW award: %s: %s",static_cast<const char*>(u),names.c_str());
}
inline void effective(void* u,float* out) {
    if(!enabled()) return;
    std::array<int,8> native{};
    for(std::size_t i=0;i<native.size();++i) native[i]=field<int>(u,0x98+4*static_cast<int>(i));
    const unsigned earned=native_mask(native);
    const auto& rules=runtime().rules;
    const Stats b=bonus(rules,field<int>(u,0x54),field<int>(u,0x7c),word(u),earned);
    const Stats x=extra::bonus(equipment::read_word(u,extra::awards_offset));
    const Stats d=doctrine::active_bonus(u,grade(rules,field<int>(u,0x54),field<int>(u,0x7c)));
    for(std::size_t i=0;i<b.size();++i) out[i]*=1.f+0.01f*static_cast<float>(b[i]+x[i]+d[i]);
    out[6]+=static_cast<float>(armour_points(rules,earned,field<int>(u,0x54),field<int>(u,0x7c)));
}
inline void read_metadata(void* native_platoon,const char* path) {
    if(!native_platoon||!path) return;
    const std::string absolute=absolute_path(path);
    if(absolute.empty()) return;
    const bool extended=GetPrivateProfileIntA("FWPlatoonV1","Version",0,absolute.c_str())==static_cast<UINT>(platoon::save_version);
    const int count=extended?platoon::total_count:platoon::legacy_total_count;
    for(int i=0;i<count;++i) {
        const int slot=extended?i:platoon::imported_slot(i);
        void* u=field<void*>(native_platoon,platoon::slot_offset(slot));
        if(!u) continue;
        char key[24]{},buf[24]{};
        std::snprintf(key,sizeof(key),"Unit%d",i);
        DWORD n=GetPrivateProfileStringA("FWCareerV2",key,"\x01",buf,static_cast<DWORD>(sizeof(buf)),absolute.c_str());
        unsigned version=2;
        if(n==1&&buf[0]=='\x01') {
            version=1;
            n=GetPrivateProfileStringA("FWCareerV1",key,"",buf,static_cast<DWORD>(sizeof(buf)),absolute.c_str());
            if(n==0) continue;
        }
        uint32_t restored=0;
        if(n==8 && restore_metadata_word(word(u),std::string_view(buf,n),version,restored))
            field<uint32_t>(u,0xb8)=restored;
        else re::log("FW career: ignored invalid or conflicting save extension slot %d",i);
    }
}
}

