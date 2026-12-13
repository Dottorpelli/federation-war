#include "fw_platoon_debrief.h"
#include "fw_career_rules.h"
#include "fw_doctrine.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"Platoon debrief check failed at %d: %s\n",__LINE__,#x); std::exit(1); } } while (false)

static void check_endurance() {
    using namespace fw031::platoon;
    std::array<std::uint8_t,debrief_allocation_size> state{};
    const std::uint32_t success=1;
    const auto snapshot=[&] { initialize_debrief_results(state.data(),&success); };
    const auto earned=[&](int i) { return debrief_endurance(state.data(),i); };
    clear_mission_results();
    CHECK(!debrief_endurance(nullptr,0)&&!earned(-1)&&!earned(deployed_count));
    begin_health(-1,500,40.f);
    sample_health(deployed_count,500,1.f);
    missing_health(-1,500,0);
    sample_health(0,500,1.f);
    snapshot();
    CHECK(!earned(0));
    for(int i=0;i<deployed_count;++i) {
        begin_health(i,500+i,120.f);
        sample_health(i,500+i,30.f);
        sample_health(i,500+i,30.f);
    }
    snapshot();
    for(int i=0;i<deployed_count;++i) CHECK(earned(i));
    sample_health(0,500,std::nextafter(30.f,31.f)); // Healed above 25%.
    sample_health(1,501,std::nextafter(30.f,29.f));
    sample_health(2,502,0.f);
    sample_health(3,599,1.f);
    missing_health(4,504,1u); // Removed after successful evacuation.
    missing_health(5,505,0u);
    missing_health(6,506,3u);
    missing_health(7,507,5u);
    missing_health(8,599,1u);
    begin_health(9,609,120.f);
    sample_health(9,509,1.f);
    begin_health(10,510,120.f); // New deployment discards the old sample.
    begin_health(11,512,120.f); // Duplicate actor across two slots.
    sample_health(11,512,4.f);
    sample_health(12,512,4.f);
    snapshot();
    for(int i=0;i<deployed_count;++i) CHECK(earned(i)==(i==1||i==4||i>=13));
    for(float invalid:{0.f,-2.f,std::numeric_limits<float>::quiet_NaN(),std::numeric_limits<float>::infinity()}) {
        begin_health(0,500,invalid);
        sample_health(0,500,1.f);
        snapshot();
        CHECK(!earned(0));
        begin_health(0,500,100.f);
        sample_health(0,500,1.f);
        sample_health(0,500,invalid);
        snapshot();
        CHECK(!earned(0));
    }
    for(int invalid:{0,-1}) {
        begin_health(0,invalid,100.f);
        sample_health(0,invalid,1.f);
        snapshot();
        CHECK(!earned(0));
    }
    for(std::uint32_t failure:{0u,2u,0xffffffffu}) {
        initialize_debrief_results(state.data(),&failure);
        for(int i=0;i<deployed_count;++i) CHECK(!earned(i));
    }
    initialize_debrief_results(state.data(),nullptr);
    CHECK(!earned(27));
    snapshot();
    clear_mission_results();
    CHECK(earned(4)&&earned(27)); // Immutable debrief despite the next launch.
    sample_health(27,527,30.f);
    snapshot();
    for(int i=0;i<deployed_count;++i) CHECK(!earned(i));
}

int main() {
    using namespace fw031::platoon;
    check_endurance();
    // Distinct values for every field expose aliasing, truncation and the old
    // specialist boundary. Guard bytes expose writes into native control state.
    std::array<std::uint8_t, debrief_allocation_size + 32> state{};
    state.fill(0xa5);
    clear_mission_results();
    for (int i=0; i<deployed_count; ++i) {
        for (int field=0; field<8; ++field) {
            const std::uint32_t value=static_cast<std::uint32_t>((i+1)*100+field);
            std::memcpy(mission_result(i)+field*4,&value,4);
        }
    }
    const std::uint32_t outcome=1;
    initialize_debrief_results(state.data(),&outcome);
    CHECK(std::memcmp(state.data()+0x30,&outcome,4)==0);
    CHECK(std::memcmp(debrief_results(state.data()),mission_results(),result_bytes)==0);
    for (std::size_t i=0; i<state.size(); ++i) {
        const bool outcome_field=i>=0x30 && i<0x34;
        const bool health_field=i>=debrief_endurance_offset && i<debrief_endurance_offset+4;
        const bool bugs_field=i>=debrief_bugs_offset && i<debrief_bugs_offset+4;
        const bool record_field=i>=debrief_results_offset && i<debrief_allocation_size;
        if (!outcome_field && !health_field && !bugs_field && !record_field) CHECK(state[i]==0xa5);
    }
    CHECK(debrief_result(state.data(),-1)==nullptr);
    CHECK(debrief_result(state.data(),28)==nullptr);
    CHECK(debrief_result(nullptr,0)==nullptr);
    CHECK(debrief_result(state.data(),27)+result_stride==state.data()+debrief_allocation_size);

    // The debrief owns its snapshot: clearing/changing the live mission buffer
    // cannot erase a casualty or the fourth specialist's already copied result.
    clear_mission_results();
    std::uint32_t last=0;
    std::memcpy(&last,debrief_result(state.data(),27)+7*4,4);
    CHECK(last==2807);
    for (int i=0; i<result_bytes; ++i) CHECK(mission_results()[i]==0);
    initialize_debrief_results(state.data(),nullptr);
    std::memcpy(&last,state.data()+0x30,4);
    CHECK(last==0);

    // All four ordinary section leaders are eligible; specialist indices never
    // inherit an accidental leader award at the previous 18/21 boundaries.
    int leaders=0;
    fw031::Rules rules;
    rules.enabled=true;
    for (int i=0; i<deployed_count; ++i) {
        const bool leader=ordinary_squad_leader(i);
        if (leader) ++leaders;
        const auto earned=fw031::settle(rules,0,{"C3M6",0,1,0,leader});
        CHECK(((fw031::awards(earned)&512u)!=0)==leader);
        CHECK((fw031::awards(earned)&1u)!=0);
    }
    CHECK(leaders==4 && ordinary_squad_leader(18));
    CHECK(!ordinary_squad_leader(-6) && !ordinary_squad_leader(24));
    // Every combination of the six ordinary slots plus the attached
    // specialist. All other squads are full to expose cross-squad counts.
    namespace d=fw031::doctrine;
    d::Loadout kit{};
    kit.suit=122;
    for (int squad=0;squad<4;++squad) {
        const int lead=squad*6;
        for (int mask=0;mask<128;++mask) {
            std::array<bool,deployed_count> alive{};
            alive.fill(true);
            int survivors=0;
            for (int j=0;j<7;++j) {
                const int slot=j==6?24+squad:lead+j;
                alive[slot]=(mask&(1<<j))!=0;
                if (alive[slot]) ++survivors;
            }
            const auto present=[&](int i) {
                CHECK(i>=0&&i<deployed_count);
                return alive[i];
            };
            const auto section=section_strength(lead,present);
            CHECK(section.survivors()==(alive[lead]?survivors:0));
            CHECK(section.complete()==((mask&63)==63));
            for (int j=1;j<7;++j)
                CHECK(section_strength(j==6?24+squad:lead+j,present).survivors()==0);
            const fw031::Sortie sortie{"C3M6",0,1,0,section.complete(),5500,section.survivors()};
            const auto ledger=d::settle(true,0,0,sortie,kit,5);
            CHECK(d::count(ledger,d::Role::leader)==(alive[lead]&&survivors>=3?1u:0u));
            CHECK(((fw031::awards(fw031::settle(rules,0,sortie))&512u)!=0)==((mask&63)==63));
        }
    }
    std::puts("Platoon debrief: PASS (28 distinct results, final HP, evacuation, memory guards, outcome, snapshot lifetime, 512 squad rosters, command and medals)");
}
