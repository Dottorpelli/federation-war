#include "fw_platoon_debrief.h"
#include "fw_career_rules.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"Platoon debrief check failed at %d: %s\n",__LINE__,#x); std::exit(1); } } while (false)

int main() {
    using namespace fw031::platoon;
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
        const bool record_field=i>=debrief_results_offset && i<debrief_allocation_size;
        if (!outcome_field && !record_field) CHECK(state[i]==0xa5);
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
    std::puts("Platoon debrief: PASS (28 distinct results, memory guards, outcome, snapshot lifetime, four section leaders)");
}
