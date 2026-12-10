#pragma once
#include "fw_career_rules.h"
#include <cstdio>
#include <initializer_list>

// Test the production rules and serialized representation, not a second model.
inline bool test_extended_medals() {
    using namespace fw031;
    auto check=[](bool pass,const char* label) {
        if(!pass) std::fprintf(stderr,"Extended medal test failed: %s\n",label);
        return pass;
    };
    Rules r;
    r.enabled=true;
    if(!check(r.valid()&&medal_defaults.size()==20,"default catalog")) return false;
    const auto has=[](uint32_t w,std::size_t i) { return (awards(w)&(1u<<static_cast<unsigned>(i)))!=0; };

    // V1 theatre bits sit where V2 medals10..12 live: exercise every old
    // combination, including reserved bit8, to prevent phantom new awards.
    for(unsigned a=0;a<1024;++a) for(unsigned p=0;p<8;++p) {
        const uint32_t old=legacy_magic|a|(p<<10);
        const uint32_t current=pack(a,p);
        if(!check(valid_word(old)&&awards(old)==a&&planet_wins(old)==p,"V1 decode")) return false;
        if(!check(current_valid_word(current)&&awards(current)==a&&planet_wins(current)==p,"V2 decode")) return false;
        if(!check(canonical_word(old)==current&&legacy_word(current)==old,"lossless V1 migration")) return false;
        if(!check(newly_earned(old,current).empty(),"migration must not announce old medals")) return false;
        if(!check(bonus(r,0,0,old)==bonus(r,0,0,current),"migration preserves old bonuses")) return false;
    }
    for(unsigned i=0;i<20;++i) {
        const uint32_t w=pack(1u<<i,7);
        if(!check(awards(w)==(1u<<i)&&planet_wins(w)==7,"all 20 isolated bits")) return false;
        if(!check(newly_earned(0,w)==medal_defaults[i].title,"full catalog notification")) return false;
    }
    const uint32_t full=pack(mask_bits,7);
    if(!check(awards(full)==mask_bits&&planet_wins(full)==7,"full V2 capacity")) return false;
    if(!check(legacy_word(full)==(legacy_magic|0x1fffu),"downgrade projection")) return false;
    if(!check(canonical_word(0)==0&&legacy_word(0)==0,"empty tail remains empty")) return false;
    for(unsigned bit=23;bit<32;++bit) {
        const uint32_t bad=pack(0,0)^(1u<<bit);
        if(!check(!valid_word(bad),"V2 tag corruption")) return false;
    }
    for(uint32_t foreign:{0u,123u,0xdeadbeefu,0xffffffffu,legacy_magic|0x2000u,legacy_magic|0x8000u}) {
        if(!check(!valid_word(foreign)&&awards(foreign)==0&&planet_wins(foreign)==0,"reject foreign tail")) return false;
        if(foreign!=0 && !check(settle(r,foreign,{"C2M1",2000,20,50,true,50000})==foreign,"do not overwrite foreign tail")) return false;
    }

    // Actual persisted hex, both versions, bounded parsing, repeated load,
    // corruption, format mismatch and a live record with conflicting metadata.
    char text[16]{};
    std::snprintf(text,sizeof(text),"%08X",static_cast<unsigned>(full));
    uint32_t out=0xdeadbeefu;
    if(!check(decode_metadata_word(text,2,out)&&out==full,"V2 save/reload")) return false;
    if(!check(restore_metadata_word(0,text,2,out)&&out==full,"restore empty record")) return false;
    if(!check(restore_metadata_word(full,text,2,out)&&out==full,"same metadata load is idempotent")) return false;
    if(!check(!restore_metadata_word(0xdeadbeefu,text,2,out),"foreign live record protected")) return false;
    if(!check(!restore_metadata_word(pack(1,0),text,2,out),"conflicting live award record protected")) return false;
    if(!check(!decode_metadata_word(text,1,out),"V1 section cannot carry V2")) return false;
    if(!check(decode_metadata_word("46571FDF",1,out)&&out==pack(0x3df,7),"legacy text imports to V2")) return false;
    if(!check(restore_metadata_word(0x46571fdfu,"46571FDF",1,out)&&out==pack(0x3df,7),"existing V1 tail normalizes")) return false;
    for(const char* bad:{"","4680000","468000000","0x46800000","4680000G"," 46800000","+4680000","FFFFFFFF","46571FDF"}) {
        out=0x12345678u;
        if(!check(!decode_metadata_word(bad,2,out)&&out==0x12345678u,"malformed V2 rejected without writes")) return false;
    }
    if(!check(!decode_metadata_word("46800000",3,out),"unknown metadata version")) return false;

    // Every threshold is inclusive and combines all specified criteria. Keep
    // the mission outside Klendathu so duplicate-award checks isolate medals.
    for(std::size_t i=legacy_medal_count;i<medal_defaults.size();++i) {
        const auto& goal=medal_defaults[i];
        Sortie at{"C2M1",goal.kills,goal.wins?goal.wins:1,goal.personal,false,goal.xp};
        if(goal.sorties>at.missions_total) at.missions_total=goal.sorties;
        if(!check(has(settle(r,0,at),i),"award at configured boundary")) return false;
        if(goal.kills) { auto below=at; --below.kills_total; if(!check(!has(settle(r,0,below),i),"kill threshold/combined criterion")) return false; }
        if(goal.wins) { auto below=at; --below.missions_total; if(!check(!has(settle(r,0,below),i),"win threshold/combined criterion")) return false; }
        if(goal.xp) { auto below=at; --below.xp_total; if(!check(!has(settle(r,0,below),i),"XP threshold/combined criterion")) return false; }
        if(goal.personal) { auto below=at; --below.personal; if(!check(!has(settle(r,0,below),i),"single-mission kills threshold")) return false; }
        const uint32_t awarded=settle(r,0,at);
        const uint32_t twice=settle(r,awarded,at);
        if(!check(twice==awarded&&newly_earned(awarded,twice).empty(),"no duplicate award or notification")) return false;
        if(!check(bonus(r,0,0,twice)==bonus(r,0,0,awarded),"no duplicate bonus")) return false;
    }
    if(!check(!has(settle(r,0,{"C2M1",500,1,0,false,0}),10)&&
              has(settle(r,0,{"C2M1",501,1,0,false,0}),10),"strictly above500 kills")) return false;
    if(!check(!has(settle(r,0,{"C2M1",0,1,0,false,19999}),12)&&
              has(settle(r,0,{"C2M1",0,1,0,false,20000}),12),"20000XP reached at debrief")) return false;
    if(!check(!has(settle(r,0,{"C2M1",500,10,49,false,0}),17),"lifetime kills cannot replace mission50")) return false;
    const auto veteran=settle(r,legacy_magic|0x3ffu,{"C2M1",2000,20,50,true,50000});
    if(!check(awards(veteran)==mask_bits,"existing veteran earns new goals next victory")) return false;
    const auto fresh=settle(r,0,{"C2M1",2000,20,50,true,50000});
    if(!check(!has(fresh,8),"Field Endurance remains reserved")) return false;
    const unsigned new_mask=mask_bits&~legacy_mask_bits;
    const auto new_stats=bonus(r,0,0,pack(new_mask,0));
    if(!check(new_stats==Stats{0,25,30,155,25,20,90},"sum new medal bonuses once")) return false;
    if(!check(bonus(r,0,0,pack(mask_bits,0),255u)==Stats{15,65,70,215,35,30,90},"rankless full catalog stacking")) return false;
    if(!check(armour_points(r,255u)==10,"new ARM does not invent flat armour")) return false;
    for(const char* mission:{"C1M1","C1M1A","CUSTOM",""})
        if(!check(settle(r,pack(1,0),{mission,2000,20,50,true,50000})==pack(1,0),"no unsupported-mission awards")) return false;
    r.enabled=false;
    if(!check(settle(r,veteran,{"C2M1",2000,20,50,true,50000})==veteran&&
              bonus(r,8,50000,veteran,255u)==Stats{},"career disabled preserves native behavior")) return false;

    for(std::size_t i=legacy_medal_count;i<medal_defaults.size();++i) {
        Rules invalid;
        auto& m=invalid.medals[i];
        m.wins=m.kills=m.sorties=m.personal=m.planet=m.xp=0;
        if(!check(!invalid.valid(),"zeroed goal is not a free medal")) return false;
    }
    for(int xp:{-1,10000001}) {
        Rules invalid; invalid.medals[12].xp=xp;
        if(!check(!invalid.valid(),"XP config bounds")) return false;
    }
    std::puts("FW extended medals: PASS (20 IDs, V1/V2 migration, persistence, thresholds, one-time bonuses)");
    return true;
}
