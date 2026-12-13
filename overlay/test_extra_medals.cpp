#ifdef NDEBUG
#undef NDEBUG
#endif
#include "fw_career_extra.h"
#include <cassert>
#include <cmath>
#include <iostream>

int main() {
    using namespace fw031::extra;
    fw031::Rules r;r.enabled=true;
    static_assert(defaults.size()==11);
    assert(fw031::medal_defaults.size()==20 && valid_award_word(pack(award_mask)));
    assert(awards(pack(award_mask))==0x7ffu);
    assert(!valid_award_word(stamp|0x800u));
    assert(!valid_award_word(0xdeadbeefu) && awards(0xdeadbeefu)==0);
    for(unsigned mask=0;mask<=award_mask;++mask) {
        fw031::Stats expected{};
        int range=0,medic=0,engineer=0;
        for(std::size_t j=0;j<defaults.size();++j) if(mask&(1u<<j)) {
            const auto& award=defaults[j];
            range+=award.fire_range;
            if(award.medic_wins) medic=std::max(medic,award.action_speed);
            if(award.engineer_wins) engineer=std::max(engineer,award.action_speed);
            for(std::size_t k=0;k<expected.size();++k) expected[k]+=award.bonus[k];
        }
        assert(bonus(pack(mask))==expected&&fire_range_bonus(pack(mask))==range);
        assert(action_speed(pack(mask),Role::medic)==medic&&action_speed(pack(mask),Role::engineer)==engineer);
    }
    assert(!valid_progress(0x00001500u));
    assert(!valid_progress(0x00000015u));
    std::uint32_t word=0,prog=0;
    for(int i=0;i<5;++i){
        auto s=settle(r,word,prog,{"C2M1",0,i+1,0,false,(i+1)*1000},
                      116,0);
        word=s.word;prog=s.progress;
        assert(engineer_wins(prog)==static_cast<unsigned>(i+1));
        assert(medic_wins(prog)==0u);
        if(i<4)assert((awards(word)&(1u<<5))==0);
    }
    assert((awards(word)&(1u<<5))!=0);
    assert(action_speed(word,Role::engineer)==50);
    assert(action_speed(word,Role::medic)==0);
    assert(settle(r,word,prog,{"C2M1",0,5,0,false,5000},116,0).progress==prog);
    auto medically=settle(r,0,base_progress(100),{"C2M1",0,101,0,false,1000},120,0);
    assert(medic_wins(medically.progress)==1);
    assert(engineer_wins(medically.progress)==0);
    for(int n=102;n<=105;++n)
        medically=settle(r,medically.word,medically.progress,{"C2M1",0,n,0,false,1000},121,0);
    assert(medic_wins(medically.progress)==5u && (awards(medically.word)&(1u<<6)));
    assert(action_speed(medically.word,Role::medic)==50);
    // All tier boundaries, incremental permanent stats and role-specific actions.
    for(const Role specialist : {Role::engineer,Role::medic}) {
        const bool engineer=specialist==Role::engineer;
        const int suit=engineer?116:120;
        const unsigned a=1u<<(engineer?5:6),b=1u<<(engineer?7:8),c=1u<<(engineer?9:10);
        auto state=Settlement{0,base_progress(100)};
        for(int n=1;n<=21;++n) {
            state=settle(r,state.word,state.progress,{"C2M1",0,100+n,0,false,0},suit,0);
            const int expected=n>=20?100:n>=10?75:n>=5?50:0;
            const int spd=n>=20?50:n>=10?35:n>=5?20:0;
            assert((awards(state.word)&(a|b|c))==(n>=20?(a|b|c):n>=10?(a|b):n>=5?a:0u));
            assert(action_speed(state.word,specialist)==expected);
            assert(action_speed(state.word,engineer?Role::medic:Role::engineer)==0);
            assert(action_speed(state.word,Role::ordinary)==0);
            assert(bonus(state.word)[4]==spd);
            assert((engineer?engineer_wins(state.progress):medic_wins(state.progress))==
                   static_cast<unsigned>(std::min(n,20)));
            assert((engineer?medic_wins(state.progress):engineer_wins(state.progress))==0u);
            const auto repeated=settle(r,state.word,state.progress,{"C2M1",0,100+n,0,false,0},suit,0);
            assert(repeated.word==state.word&&repeated.progress==state.progress);
            std::uint32_t loaded_word=0,loaded_progress=0;
            char saved[18]{};
            std::snprintf(saved,sizeof(saved),"%08X,%08X",static_cast<unsigned>(state.word),static_cast<unsigned>(state.progress));
            assert(decode_pair(saved,loaded_word,loaded_progress));
            assert(loaded_word==state.word&&loaded_progress==state.progress);
        }
        // A capped old V3 Tier I counter resumes at five, never invents history.
        auto upgraded=Settlement{pack(a),base_progress(100)|(engineer?5u:0x500u)};
        for(int n=101;n<=115;++n)
            upgraded=settle(r,upgraded.word,upgraded.progress,{"C2M1",0,n,0,false,0},suit,0);
        assert((awards(upgraded.word)&(a|b|c))==(a|b|c));
        assert(action_speed(upgraded.word,specialist)==100);
        assert(bonus(pack(a|b|c))[4]==50);
        assert(bonus(pack(a|b|c))[engineer?6:3]==(engineer?35:40));
    }
    auto mixed=Settlement{0,base_progress(100)};
    for(int n=1;n<=40;++n)
        mixed=settle(r,mixed.word,mixed.progress,{"C2M1",0,100+n,0,false,0},n%2?116:120,0);
    assert(engineer_wins(mixed.progress)==20&&medic_wins(mixed.progress)==20);
    assert(action_speed(mixed.word,Role::engineer)==100&&action_speed(mixed.word,Role::medic)==100);
    assert(action_speed(mixed.word,Role::ordinary)==0);
    // This veteran already qualifies for Bastion of Terra; make sure that
    // one Medic sortie cannot accidentally grant the five-Medic award.
    assert((awards(settle(r,0,base_progress(200),
        {"C2M1",0,201,0,false,0},120,0).word)&(1u<<6))==0);
    assert(awards(settle(r,0,base_progress(200),{"TRAIN",10000,300,75,false,60000},120,7).word)==0);
    for(int i=0;i<5;++i){
        const auto& g=defaults[i];
        auto s=settle(r,0,base_progress(1),{"C2M1",g.kills,g.wins>1?g.wins:2,g.personal,false,g.xp},
                      0,g.planet);
        assert(awards(s.word)&(1u<<i));
    }
    auto complete=settle(r,pack(3),base_progress(100),
        {"C2M1",2500,101,75,false,60000},0,7);
    assert((awards(complete.word)&0x1f)==0x1f);
    assert(fire_range_bonus(complete.word)==20);
    assert(std::fabs(fw031::engagement_range(r,0,0,60.f,true,20)-72.f)<0.0001f);
    assert(std::fabs(fw031::engagement_range(r,8,20000,60.f,true,20)-97.2f)<0.0001f);
    assert(std::fabs(fw031::engagement_range(r,8,20000,60.f,false,20)-60.f)<0.0001f);
    assert((bonus(pack((1u<<5)|(1u<<6)))==fw031::Stats{0,0,0,20,40,0,15}));
    assert(accelerated_recovery(10.f,20.f,100.f,25)==22.5f);
    assert(accelerated_recovery(10.f,20.f,100.f,50)==25.f);
    assert(accelerated_recovery(10.f,20.f,100.f,75)==27.5f);
    assert(accelerated_recovery(10.f,20.f,100.f,100)==30.f);
    assert(accelerated_recovery(95.f,99.f,100.f,100)==100.f);
    assert(accelerated_recovery(95.f,99.f,100.f,25)==100.f);
    std::uint32_t loaded=0,history=0;
    assert(decode_pair("4653007F,00640505",loaded,history));
    assert(awards(loaded)==0x7f && engineer_wins(history)==5 && medic_wins(history)==5);
    assert(last_missions(history)==100);
    assert(decode_pair("465307FF,00641414",loaded,history));
    assert(awards(loaded)==0x7ffu&&engineer_wins(history)==20&&medic_wins(history)==20);
    assert(!decode_pair("465307FF,00641514",loaded,history));
    assert(!decode_pair("46530800,00641414",loaded,history));
    assert(!decode_pair("BAD,00640505",loaded,history));
    std::cout<<"Veteran/support awards: 11 medals, 5/10/20 role-win tiers, capped range, 50/75/100-percent treatment speed and V3 decoding passed\n";
}
