#ifdef NDEBUG
#undef NDEBUG
#endif
#include "fw_doctrine.h"
#include "fw_platoon_campaign_rules.h"
#include "fw_equipment_campaign_rules.h"
#include <cassert>
#include <cmath>
#include <iostream>

int main() {
    using namespace fw031;
    using namespace doctrine;
    static_assert(equipment::allocation_size==extra::extended_size);
    static_assert(custom_mission::parse("FW1K01").stage==0);
    static_assert(custom_mission::parse("fw7s99").stage==6);
    static_assert(!custom_mission::parse("FW1K00").valid());
    static_assert(!custom_mission::parse("FW8K01").valid());
    static_assert(!custom_mission::parse("FW1Q01").valid());
    assert(campaign("FW2M03")&&klendathu("fw7k11")&&!klendathu("FW7S11"));
    assert(!campaign("FW1K01-extra")&&!campaign("TRAIN")&&!campaign("C1M1A"));
    Rules rules;
    rules.enabled=true;
    const auto custom_awards=fw031::settle(rules,0,{"FW1K01",8,1,8,true,1000});
    assert(planet_wins(custom_awards)==1u && (awards(custom_awards)&1u));
    const auto early=platoon_campaign::limits_for_mission("FW1K01",24,4);
    const auto late=platoon_campaign::limits_for_mission("FW7S11",20,3);
    assert(early.known&&early.ordinary==12&&early.specialists==0);
    assert(late.known&&late.ordinary==20&&late.specialists==3);
    assert(equipment_campaign::progression_for_mission("FW1K01").common_multiplier==2);
    assert(equipment_campaign::progression_for_mission("FW4M01").common_multiplier==4);
    assert(!equipment_campaign::progression_for_mission("FW4Z01").enabled);
    std::array<Loadout,5> kits{};
    for(auto& k:kits) k.suit=122;
    kits[0].weapons[0]=190;
    kits[1].weapons[0]=156;
    kits[2].weapons[0]=192;
    kits[3].weapons[0]=160;
    kits[4].weapons[0]=190;kits[4].devices[3]=207;
    for(unsigned i=0;i<kits.size();++i)
        assert(primary(kits[i])==static_cast<Role>(i));
    auto marksman=kits[0];marksman.devices[2]=205;
    assert(primary(marksman)==Role::marksman);
    auto scout=kits[0];scout.suit=104;
    assert(primary(scout)==Role::recon);
    auto medic=kits[0];medic.suit=120;
    assert(primary(medic)==Role::none);
    auto unarmed=kits[0];unarmed.weapons[0]=-1;
    assert(primary(unarmed)==Role::none);
    std::uint32_t w=0,history=extra::base_progress(100);
    int mission=100;
    for(unsigned i=0;i<kits.size();++i) {
        const auto role=static_cast<Role>(i);
        for(int n=1;n<=21;++n) {
            ++mission;
            const Sortie sortie{"FW4K01",20,mission,1,false,20000};
            const auto prior=w;
            w=doctrine::settle(true,w,history,sortie,kits[i],5);
            assert(valid(w)&&count(w,role)==static_cast<unsigned>(std::min(n,5)));
            assert(tier(w,role)==(n>=5?3:n>=3?2:n>=1?1:0));
            history=extra::advance(history,mission,extra::Role::ordinary);
            assert(doctrine::settle(true,w,history,sortie,kits[i],5)==w);
            if(n==1||n==3||n==5) assert(!newly_qualified(prior,w).empty());
            else assert(newly_qualified(prior,w).empty());
        }
    }
    for(int n=1;n<=20;++n) {
        ++mission;
        const Sortie sortie{"C2M1",0,mission,0,false,20000,3};
        assert(doctrine::settle(true,w,history,sortie,kits[0],4)==w);
        assert(doctrine::settle(false,w,history,sortie,kits[0],5)==w);
        const auto prior=w;
        w=doctrine::settle(true,w,history,sortie,kits[0],5);
        assert(count(w,Role::leader)==static_cast<unsigned>(std::min(n,5)));
        assert(tier(w,Role::leader)==(n>=5?3:n>=3?2:1));
        assert((!newly_qualified(prior,w).empty())==(n==1||n==3||n==5));
        history=extra::advance(history,mission,extra::Role::ordinary);
        assert(doctrine::settle(true,w,history,sortie,kits[0],5)==w);
    }
    assert(tier(w,Role::leader)==3);
    assert(active_bonus(w,kits[0],5)==(Stats{0,9,0,15,15,0,0}));
    assert(active_bonus(w,kits[1],5)==(Stats{0,9,0,0,0,0,30}));
    assert(active_bonus(w,kits[2],4)==(Stats{0,15,0,0,0,0,0}));
    assert(active_bonus(w,kits[3],4)==(Stats{0,0,0,15,0,0,30}));
    assert(active_bonus(w,kits[4],4)==(Stats{0,0,30,0,15,0,0}));
    assert(active_bonus(w,medic,14)==Stats{});
    assert(heavy_capacity(10,w,kits[1],156)==13);
    assert(heavy_capacity(10,w,kits[0],190)==10);
    assert(heavy_capacity(10,w,kits[1],190)==10);
    assert(heavy_capacity(10,w,kits[1],157)==10);
    assert(heavy_capacity(10,0,kits[1],156)==10);
    assert(heavy_capacity(2147483647,w,kits[1],156)==2147483647);
    std::array<std::uint8_t,equipment::allocation_size> soldier{};
    equipment::write_word(soldier.data(),0x84,22); // portrait, never the role
    equipment::write_word(soldier.data(),0x48,122);
    equipment::write_word(soldier.data(),0x4c,0xffffffffu);
    equipment::write_word(soldier.data(),0x50,0xffffffffu);
    assert(equipment::unit_type(soldier.data())==122);
    for(int i=0;i<equipment::loadout_count;++i) equipment::write_loadout(soldier.data(),i,-1);
    equipment::write_loadout(soldier.data(),0,192);
    equipment::write_word(soldier.data(),offset,w);
    assert(fire_range(soldier.data(),192)==15&&fire_range(soldier.data(),190)==0);
    equipment::write_word(soldier.data(),0x4c,104);
    assert(equipment::unit_type(soldier.data())==104&&primary(loadout(soldier.data()))==Role::recon);
    equipment::write_word(soldier.data(),0x50,124);
    assert(equipment::unit_type(soldier.data())==124&&primary(loadout(soldier.data()))==Role::marksman);
    equipment::write_word(soldier.data(),0x50,116);
    assert(extra::role(equipment::unit_type(soldier.data()))==extra::Role::engineer);
    equipment::write_word(soldier.data(),0x50,120);
    assert(extra::role(equipment::unit_type(soldier.data()))==extra::Role::medic);
    assert(std::fabs(engagement_range(rules,0,0,100.f,true,20,15)-135.f)<0.001f);
    assert(std::fabs(engagement_range(rules,8,20000,100.f,true,20,15)-165.f)<0.001f);
    assert(engagement_range(rules,0,0,100.f,false,20,15)==100.f);
    assert(std::fabs(engagement_range(rules,0,0,100.f,true,20,15,15)-150.f)<0.001f);
    assert(std::fabs(engagement_range(rules,8,20000,100.f,true,20,15,15)-165.f)<0.001f);
    rules.enabled=false;
    assert(std::fabs(engagement_range(rules,8,20000,100.f,true,20,15,15)-115.f)<0.001f);
    rules.enabled=true;
    char hex[9]{};
    std::snprintf(hex,sizeof(hex),"%08X",static_cast<unsigned>(w));
    std::uint32_t restored=0;
    assert(extra::decode_hex(hex,restored)&&restored==w&&valid(restored));
    assert(!valid(0xc0000000u)&&!valid(tag|21u)&&!valid(0x00000005u));
    assert(increment(tag|21u,Role::assault)==(tag|21u));
    for(unsigned n=6;n<=20;++n) {
        const auto legacy=tag|n;
        assert(valid(legacy)&&count(legacy,Role::assault)==n&&tier(legacy,Role::assault)==3);
        assert(increment(legacy,Role::assault)==legacy);
    }
    const Sortie no_kills{"FW1K02",0,mission+1,0,false,20000};
    const auto fresh_history=extra::base_progress(mission);
    assert(count(doctrine::settle(true,0,fresh_history,no_kills,kits[0],0),Role::assault)==1u);
    auto mist_kit=kits[2];mist_kit.suit=124;
    assert(count(doctrine::settle(true,0,fresh_history,no_kills,mist_kit,0),Role::marksman)==1u);
    const Sortie small{"FW1K02",0,mission+1,0,false,20000,3};
    assert(count(doctrine::settle(true,0,fresh_history,small,mist_kit,5),Role::leader)==0u);
    assert(count(doctrine::settle(true,0,fresh_history,small,kits[0],5),Role::leader)==1u);
    assert(doctrine::settle(true,0,fresh_history,{"TRAIN",0,mission+1,0,false,20000,3},kits[0],5)==0);
    auto scout_heavy=kits[1];scout_heavy.suit=104;
    assert(primary(scout_heavy)==Role::recon);
    assert(count(doctrine::settle(true,0,fresh_history,no_kills,kits[4],0),Role::recon)==1u);
    assert(doctrine::settle(false,w,fresh_history,no_kills,kits[4],0)==w);
    assert(doctrine::settle(true,w,fresh_history,{"TRAIN",0,mission+1,1,true,20000},kits[0],5)==w);
    assert(doctrine::settle(true,w,fresh_history,no_kills,medic,14)==w);
    std::cout<<"Arsenal and Doctrine: six role counters, three tiers, active stats, heavy capacity, range, custom mission policy and save encoding passed\n";
}
