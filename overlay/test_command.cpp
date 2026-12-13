#ifdef NDEBUG
#undef NDEBUG
#endif
#include "fw_command.h"
#include <cassert>
#include <cmath>
#include <iostream>

int main() {
    using namespace fw031;
    namespace c=command;
    namespace m=modules;
    static_assert(sizeof(void*)==4);
    static_assert(c::squad_for(0)==0&&c::squad_for(5)==0&&c::squad_for(6)==1);
    static_assert(c::squad_for(24)==0&&c::squad_for(27)==3&&c::squad_for(28)==-1);
    std::array<std::uint8_t,platoon::allocation_size> owner{};
    std::array<std::array<std::uint8_t,equipment::allocation_size>,28> soldiers{};
    std::array<std::array<std::uint8_t,0xd0>,28> actors{};
    const auto lookup=[&](int id)->const void* {
        return id>=1&&id<=28?actors[static_cast<std::size_t>(id-1)].data():nullptr;
    };
    const auto set_slot=[&](int slot,const void* soldier) {
        arsenal::write(owner.data(),platoon::slot_offset(slot),
                       static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(soldier)));
    };
    for(int i=0;i<28;++i) {
        auto* soldier=soldiers[i].data();auto* actor=actors[i].data();
        soldier[0]='A';equipment::clear_loadout(soldier);
        equipment::write_word(soldier,0x84,22+i);
        equipment::write_word(soldier,0x48,i>=24?120:122);
        equipment::write_word(soldier,0x4c,0xffffffffu);
        equipment::write_word(soldier,0x50,0xffffffffu);
        equipment::write_word(soldier,0x40,static_cast<unsigned>(i+1));
        set_slot(platoon::deployed_slot(i),soldier);
        arsenal::write(actor,0x10,i+1);arsenal::write(actor,0xcc,1u);arsenal::write(actor,0x84,100.f);
    }
    Rules rules;
    rules.enabled=true;
    const auto get=[&](int i){return c::for_actor(rules,owner.data(),soldiers[i].data(),actors[i].data(),lookup);};
    const auto plan=[&](int i){return c::preview(rules,owner.data(),soldiers[i].data());};
    assert(c::preview(rules,nullptr,soldiers[0].data())==c::Preview{});
    assert(c::preview(rules,owner.data(),nullptr)==c::Preview{});
    for(int squad=0;squad<4;++squad) {
        const int leader=squad*6;
        // A junior trooper in the first position is assigned but cannot issue a bonus.
        assert((plan(leader)==c::Preview{squad,true,-1,0,false,{}}));
        assert((plan(24+squad)==c::Preview{squad,false,-1,0,false,{}}));
        equipment::write_word(soldiers[leader].data(),0x54,3);
        equipment::write_word(soldiers[leader].data(),0x7c,3500);
        assert((plan(leader)==c::Preview{squad,true,5,0,false,{5,0}}));
        assert(get(leader).accuracy==0);
        const c::Preview expected{squad,false,5,0,false,{5,0}};
        for(int j=1;j<6;++j) {
            assert(plan(leader+j)==expected);
            assert(get(leader+j)==expected.bonus);
        }
        assert(plan(24+squad)==expected&&get(24+squad)==expected.bonus);
    }
    auto* leader=soldiers[0].data();
    const auto* member=soldiers[1].data();
    {
        unsigned calls=0;
        const auto resolved=c::resolved_lookup(2,lookup(2),[&](int id){++calls;return lookup(id);});
        assert(c::live_actor(member,resolved)==lookup(2)&&calls==0u);
        assert(c::for_actor(rules,owner.data(),member,lookup(2),resolved).accuracy==5&&calls==1u);
        arsenal::write(actors[1].data(),0x84,0.f);
        assert(!c::live_actor(member,resolved)&&calls==1u);
        arsenal::write(actors[1].data(),0x84,100.f);
    }
    for(const auto& grade:grade_defaults) {
        equipment::write_word(leader,0x54,grade.family);
        equipment::write_word(leader,0x7c,grade.xp);
        const int exact=fw031::grade(rules,grade.family,grade.xp);
        const auto expected=c::rank_bonus(exact);
        assert(plan(0).grade==(exact>=5?exact:-1));
        assert(plan(1).grade==plan(0).grade&&plan(1).bonus==expected);
        assert(get(1)==expected);
    }
    equipment::write_word(leader,0x54,3);equipment::write_word(leader,0x7c,5500);
    assert(get(1).accuracy==20&&get(1).range==10);
    arsenal::write(actors[1].data(),0x20,30.f);
    assert(get(1).accuracy==20);
    arsenal::write(actors[1].data(),0x20,31.f);
    assert(get(1).accuracy==0);
    assert(get(7).accuracy==5); // Different squad unaffected.
    arsenal::write(owner.data(),platoon::upgrade_offset+206*4,1);
    arsenal::write(owner.data(),platoon::modules_offset,10u);
    assert(m::assign(owner.data(),leader,0,m::Kind::uplink));
    assert(get(1).accuracy==30&&get(1).range==15);
    assert((plan(1)==c::Preview{0,false,9,0,true,{30,15}}));
    arsenal::write(actors[1].data(),0x20,45.f);
    assert(get(1).accuracy==30);
    arsenal::write(actors[1].data(),0x20,46.f);
    assert(get(1).accuracy==0&&plan(1).bonus.accuracy==30);
    arsenal::write(actors[1].data(),0x20,0.f);
    std::uint32_t doctrine_word=0;
    for(int wins=1;wins<=20;++wins) {
        doctrine_word=doctrine::increment(doctrine_word,doctrine::Role::leader);
        equipment::write_word(leader,doctrine::offset,doctrine_word);
        const int tier=wins<3?1:wins<5?2:3;
        const c::Bonus expected{30+2*tier,15};
        assert((plan(0)==c::Preview{0,true,9,tier,true,expected}));
        assert((plan(24)==c::Preview{0,false,9,tier,true,expected}));
        assert(get(0)==c::Bonus{}&&get(1)==expected&&get(24)==expected);
        assert(doctrine::active_bonus(leader,9)[1]==3*tier);
    }
    // Roster changes matter even when the inspected soldier's bytes don't change.
    const auto initial=plan(1);
    const auto* other=soldiers[6].data();
    set_slot(platoon::deployed_slot(0),other);
    set_slot(platoon::deployed_slot(6),leader);
    assert((plan(1)==c::Preview{0,false,5,0,false,{5,0}}));
    assert(plan(1)!=initial&&get(1)==plan(1).bonus);
    assert((plan(25)==c::Preview{1,false,9,3,true,{36,15}}));
    assert(get(25)==plan(25).bonus&&plan(0).squad==1&&get(0)==c::Bonus{});
    set_slot(platoon::deployed_slot(6),other);
    set_slot(platoon::deployed_slot(0),nullptr);
    set_slot(0,leader);
    assert(plan(0)==c::Preview{}&&get(0)==c::Bonus{});
    assert((plan(1)==c::Preview{0,false,-1,0,false,{}}));
    assert(get(1)==c::Bonus{});
    set_slot(0,nullptr);
    set_slot(platoon::deployed_slot(0),leader);
    assert(plan(1)==initial);
    // A profile may have no live ID. Only the mission checks current identity.
    equipment::write_word(leader,0x40,0);
    assert(plan(1)==initial&&get(1)==c::Bonus{});
    equipment::write_word(leader,0x40,1);
    equipment::write_word(leader,0x50,120);
    assert(plan(0).issuing&&plan(0).grade==-1&&plan(1).bonus==c::Bonus{});
    assert(get(1)==c::Bonus{});
    equipment::write_word(leader,0x50,0xffffffffu);
    for(int i:{0,1}) {
        auto* soldier=soldiers[i].data();
        equipment::write_word(soldier,0x44,1u); // extracted, still resolvable this frame
        assert(plan(1)==initial&&get(1)==c::Bonus{});
        for(unsigned flag:{2u,4u}) {
            equipment::write_word(soldier,0x44,flag);
            assert(plan(i)==c::Preview{}&&get(1)==c::Bonus{});
            if(i==0) assert((plan(1)==c::Preview{0,false,-1,0,false,{}}));
        }
        equipment::write_word(soldier,0x44,0);
        assert(plan(1)==initial&&get(1)==initial.bonus);
    }
    assert(c::accuracy_input(10.f,20)==20.f); // Native 50% -> 60%.
    assert(c::accuracy_input(10.f,36)==28.f); // Native 50% -> 68%.
    assert(c::accuracy_input(50.f,36)==60.f); // Cap at 100%.
    assert(c::accuracy_input(10.f,51)==36.f); // Native 50% -> 76% with maximum combined bonus.
    assert(c::accuracy_input(-40.f,36)==-40.f);
    assert(c::accuracy_input(10.5f,0)==10.5f);
    assert(std::fabs(engagement_range(rules,0,0,100.f,true,0,0,0,15)-115.f)<0.001f);
    assert(std::fabs(engagement_range(rules,8,20000,100.f,true,20,15,15,15)-165.f)<0.001f);
    arsenal::write(actors[0].data(),0x84,0.f);
    assert(get(1).accuracy==0&&get(1).range==0);
    arsenal::write(actors[0].data(),0x84,100.f);
    arsenal::write(actors[0].data(),0xcc,0u);
    assert(get(1).accuracy==0);
    arsenal::write(actors[0].data(),0xcc,1u);
    equipment::write_word(leader,0x44,2u);
    assert(get(1).accuracy==0);
    equipment::write_word(leader,0x44,0u);
    assert(c::for_actor(rules,owner.data(),member,actors[2].data(),lookup).accuracy==0);
    rules.enabled=false;
    assert(plan(0)==c::Preview{}&&plan(1)==c::Preview{}&&get(1).accuracy==0);
    std::cout<<"Command doctrine: roster preview, reassignment, live identity, extraction, proximity, tiers, Uplink and native hit threshold passed\n";
}
