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
    for(int i=0;i<28;++i) {
        auto* soldier=soldiers[i].data();auto* actor=actors[i].data();
        soldier[0]='A';equipment::clear_loadout(soldier);
        equipment::write_word(soldier,0x84,22+i);
        equipment::write_word(soldier,0x48,i>=24?120:122);
        equipment::write_word(soldier,0x4c,0xffffffffu);
        equipment::write_word(soldier,0x50,0xffffffffu);
        equipment::write_word(soldier,0x40,static_cast<unsigned>(i+1));
        arsenal::write(owner.data(),platoon::slot_offset(platoon::deployed_slot(i)),
                       static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(soldier)));
        arsenal::write(actor,0x10,i+1);arsenal::write(actor,0xcc,1u);arsenal::write(actor,0x84,100.f);
    }
    Rules rules;
    rules.enabled=true;
    const auto get=[&](int i){return c::for_actor(rules,owner.data(),soldiers[i].data(),actors[i].data(),lookup);};
    for(int squad=0;squad<4;++squad) {
        const int leader=squad*6;
        equipment::write_word(soldiers[leader].data(),0x54,3);
        equipment::write_word(soldiers[leader].data(),0x7c,3500);
        assert(get(leader).accuracy==0);
        for(int j=1;j<6;++j) assert(get(leader+j).accuracy==5);
        assert(get(24+squad).accuracy==5);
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
        const auto expected=c::rank_bonus(fw031::grade(rules,grade.family,grade.xp));
        assert(get(1).accuracy==expected.accuracy&&get(1).range==expected.range);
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
    arsenal::write(actors[1].data(),0x20,45.f);
    assert(get(1).accuracy==30);
    arsenal::write(actors[1].data(),0x20,46.f);
    assert(get(1).accuracy==0);
    arsenal::write(actors[1].data(),0x20,0.f);
    std::uint32_t doctrine_word=0;
    for(int i=0;i<20;++i) doctrine_word=doctrine::increment(doctrine_word,doctrine::Role::leader);
    equipment::write_word(leader,doctrine::offset,doctrine_word);
    assert(get(1).accuracy==36);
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
    assert(get(1).accuracy==0);
    std::cout<<"Command doctrine: roster sections, live identity, proximity, officer tiers, Uplink and native hit threshold passed\n";
}
