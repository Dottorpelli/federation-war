// The build inserts the actual patched 51fad0, 51f8c0 and 4b18f0 bodies below.
// Only external engine services are replaced with controlled test doubles.
#include "fw_platoon_debrief.h"
#include "fw_career_rules.h"
#include "fw_doctrine.h"
#include "fw_service_record.h"
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

static_assert(sizeof(void*)==4,"Native roster integration requires Win32 pointers");
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"Native platoon debrief failed at %d: %s\n",__LINE__,#x); std::exit(1); } } while (false)

namespace {
template<class T=int> T& at(void* value,int offset) {
    return *reinterpret_cast<T*>(static_cast<std::uint8_t*>(value)+offset);
}
std::vector<int> freed;
int notifications=0;
int count_used_table1f4_4b0590(void* platoon) {
    int count=0;
    for (int i=0;i<fw031::platoon::ordinary_count;++i)
        if (at<void*>(platoon,fw031::platoon::active_offset+4*i)) ++count;
    return count;
}
int ratio_scaled_ftol(int numerator,float denominator) {
    CHECK(numerator>=0 && denominator>0.f);
    return 17; // Isolate summation from the unchanged native x87 scaling.
}
const int* table_56cca8_by_threshold_4ae580(int) { static const int level=1; return &level; }
float x87_int_add_51(int delta,float value) { return value+static_cast<float>(delta); }
int table_field_c_gt_field54_4ae600(void* u) {return at<int>(u,0x54)==2?1:0;}
int table_56cca8_field_c_4ae5b0(int) {return 3;}
int slots_count_lt_limit_4ae650(void*,int family) {return family==3?1:0;}
void promote_apply_levels_4ae720(void* u,int grade) {CHECK(grade==3);at<int>(u,0x54)=grade;}
void unit_reset_field4c_notify_4b1390(int,void* u) {
    // The pinned native promotion may reset the loadout. Ensure that
    // the newly credited qualification uses the actual deployed role.
    at<int>(u,0x4c)=-1;
    at<int>(u,0x50)=-1;
    at<int>(u,0x88)=190;
}
int strcmpi_crt(const char*,const char*) { return 1; }
constexpr float g_float_55c398=1.2f;
int heap_free_4aee60(int value) { freed.push_back(value); return 1; }
int input_dispatch(int,int message,int,int) { CHECK(message==0x14); ++notifications; return 1; }
void sound_play_slot_plain_4f4870(int,void*) {}
}
namespace re {
void log(const char*,...) {}
template<class T> T& global(std::uint32_t address) {
    static int limit=1000000,bonus=23;
    CHECK(address==0x56d3c0 || address==0x56d3c4);
    return reinterpret_cast<T&>(address==0x56d3c0?limit:bonus);
}
}
namespace fw031 {
struct NativeDebriefRules { Rules rules; };
NativeDebriefRules& runtime() { static NativeDebriefRules value; value.rules.enabled=true; return value; }
bool enabled() { return true; }
template<class T> T& field(void* soldier,int offset) {return at<T>(soldier,offset);}
/* FW_NATIVE_CAREER_SETTLE */
}

/* FW_NATIVE_SETTLE */
/* FW_NATIVE_ADVANCE */
/* FW_NATIVE_SCORE */

int main() {
    using namespace fw031::platoon;
    alignas(4) std::array<std::uint8_t,debrief_allocation_size+16> state{};
    alignas(4) std::array<std::uint8_t,allocation_size+16> old_platoon{},new_platoon{};
    alignas(4) std::array<std::array<std::uint8_t,fw031::equipment::allocation_size>,deployed_count> old_units{},new_units{};
    alignas(4) std::array<std::uint8_t,0x20> session{},root{},mission{};
    for (int casualty_case=0;casualty_case<2;++casualty_case) {
        clear_mission_results();
        state.fill(0); old_platoon.fill(0); new_platoon.fill(0);
        for (auto& unit:old_units) unit.fill(0);
        for (auto& unit:new_units) unit.fill(0);
        at<void*>(state.data(),4)=session.data();
        at<void*>(session.data(),0x18)=old_platoon.data();
        at<void*>(state.data(),0)=root.data();
        at<void*>(state.data(),0x14)=mission.data();
        at<const char*>(mission.data(),4)="C3M6";
        at<void*>(state.data(),0x304)=new_platoon.data();
        at<int>(state.data(),0x2f4)=-1;
        for (int i=0;i<deployed_count;++i) {
            at<void*>(old_platoon.data(),active_offset+4*i)=old_units[static_cast<std::size_t>(i)].data();
            at<void*>(new_platoon.data(),active_offset+4*i)=new_units[static_cast<std::size_t>(i)].data();
            auto* const unit=new_units[static_cast<std::size_t>(i)].data();
            // First survivor crosses both the 500-kill and 20,000-XP gates
            // during the real settlement body, before awards are evaluated.
            at<int>(unit,0x7c)=i==0?19900:100;
            at<int>(unit,0x78)=i==0?500:10;
            at<int>(unit,0x80)=2;
            // Deliberately unrelated real portrait indices. Base, suit and
            // specialist override are exactly the pinned native fields.
            at<int>(unit,0x84)=22+i;
            at<int>(unit,0x48)=122;
            at<int>(unit,0x4c)=i==1?104:-1;
            at<int>(unit,0x50)=i==2?124:i>=24?(i%2==0?116:120):-1;
            at<int>(unit,0x54)=i==0?2:0;
            at<int>(unit,0x88)=i==0||i==1||i==3?156:i==2?192:i==4?160:i>=24?-1:190;
            at<int>(unit,0x8c)=-1;
            fw031::equipment::write_word(unit,fw031::extra::progress_offset,fw031::extra::base_progress(2));
            at<float>(unit,0x68)=50.f;
            at<int>(unit,0x90)=147;
            at<int>(unit,0x94)=153;
            if (casualty_case && (i==5 || i==17 || i==26)) {
                at<int>(unit,0x44)=2;
                at<int>(old_units[static_cast<std::size_t>(i)].data(),0x44)=2;
            }
            begin_health(i,200+i,120.f);
            sample_health(i,200+i,i%2?30.f:30.5f);
            auto* const result=mission_result(i);
            for (int f=0;f<8;++f) at<int>(result,f*4)=0;
            at<int>(result,8)=i+3;
            at<int>(result,0x10)=i+1;
            at<int>(result,0x14)=(i+1)*7;
        }
        for (int i=allocation_size;i<allocation_size+16;++i) {
            old_platoon[static_cast<std::size_t>(i)]=0xe7;
            new_platoon[static_cast<std::size_t>(i)]=0xe7;
        }
        for (int i=debrief_allocation_size;i<debrief_allocation_size+16;++i)
            state[static_cast<std::size_t>(i)]=0xe7;
        const std::uint32_t success=1;
        initialize_debrief_results(state.data(),&success);
        const int end=slots_add_score_promote_51fad0(state.data());
        CHECK(end==reinterpret_cast<int>(new_platoon.data()+upgrade_offset));
        int alive=0,leaders=0;
        for (int i=0;i<deployed_count;++i) {
            auto* const unit=new_units[static_cast<std::size_t>(i)].data();
            const bool dead=(at<int>(unit,0x44)&2)!=0;
            const int initial_xp=i==0?19900:100,initial_kills=i==0?500:10;
            CHECK(at<int>(unit,0x7c)==initial_xp+(dead?0:1000+(i+1)*7));
            CHECK(at<int>(unit,0x78)==initial_kills+(dead?0:i+1));
            CHECK(at<int>(unit,0x80)==(dead?2:3));
            CHECK(at<int>(unit,0x90)==147 && at<int>(unit,0x94)==153);
            if (!dead) ++alive;
            if (fw031::awards(at<std::uint32_t>(unit,0xb8))&512u) ++leaders;
            const unsigned medals=fw031::awards(at<std::uint32_t>(unit,0xb8));
            CHECK(((medals&(1u<<10))!=0)==(i==0));
            CHECK(((medals&(1u<<12))!=0)==(i==0));
            using D=fw031::doctrine::Role;
            const auto word=fw031::doctrine::word(unit);
            const D expected=i==0||i==3?D::heavy:i==1?D::recon:i==2?D::marksman:i==4?D::pioneer:i>=24?D::none:D::assault;
            CHECK(fw031::doctrine::valid(word));
            for(unsigned role=0;role<5;++role)
                CHECK(fw031::doctrine::count(word,static_cast<D>(role))==
                    (!dead&&static_cast<D>(role)==expected?1u:0u));
            CHECK(fw031::doctrine::count(word,D::leader)==(!dead&&i==0?1u:0u));
            const auto progress=fw031::equipment::read_word(unit,fw031::extra::progress_offset);
            CHECK(fw031::service::mission_bits(unit)==(dead?0u:1u<<18));
            CHECK(fw031::service::endurance(unit)==(!dead&&i%2!=0));
            CHECK(!(medals&256u)); // The cosmetic ribbon cannot add HP.
            CHECK(fw031::extra::last_missions(progress)==(dead?2u:3u));
            CHECK(fw031::extra::engineer_wins(progress)==(!dead&&i>=24&&i%2==0?1u:0u));
            CHECK(fw031::extra::medic_wins(progress)==(!dead&&i>=24&&i%2==1?1u:0u));
            if(i==0) CHECK(at<int>(unit,0x54)==3&&at<int>(unit,0x88)==190);
            if(!dead) {
                // Repeated career settlement for the same native mission
                // count must not duplicate doctrine or specialist credit.
                fw031::settle_soldier(unit,"C3M6",100,{squad_ordinary_count,true},fw031::doctrine::loadout(unit));
                fw031::settle_soldier(unit,"C3M7",100,{squad_ordinary_count,true},fw031::doctrine::loadout(unit));
                CHECK(fw031::service::mission_bits(unit)==(1u<<18));
                CHECK(fw031::doctrine::word(unit)==word);
                CHECK(fw031::equipment::read_word(unit,fw031::extra::progress_offset)==progress);
            }
        }
        CHECK(alive==(casualty_case?25:28));
        CHECK(leaders==(casualty_case?2:4));
        const int rating=score_rating_4b18f0(old_platoon.data(),new_platoon.data(),debrief_results(state.data()));
        CHECK(rating==17+23+2*(28*3+27*28/2));
        CHECK(at<int>(new_platoon.data(),0x15c)==28*29/2);

        // The native debrief iterator must present/free the fourth squad and
        // all four specialists exactly once, including casualties.
        freed.clear(); notifications=0;
        for (int i=0;i<deployed_count;++i) CHECK(advance_item_slot_51f8c0(state.data())==i);
        CHECK(advance_item_slot_51f8c0(state.data())==-1);
        CHECK(freed.size()==static_cast<std::size_t>(deployed_count));
        CHECK(notifications==deployed_count);
        for (int i=0;i<deployed_count;++i) {
            CHECK(freed[static_cast<std::size_t>(i)]==reinterpret_cast<int>(old_units[static_cast<std::size_t>(i)].data()));
            CHECK(at<void*>(old_platoon.data(),active_offset+4*i)==nullptr);
        }
        for (int i=allocation_size;i<allocation_size+16;++i) {
            CHECK(old_platoon[static_cast<std::size_t>(i)]==0xe7);
            CHECK(new_platoon[static_cast<std::size_t>(i)]==0xe7);
        }
        for (int i=debrief_allocation_size;i<debrief_allocation_size+16;++i)
            CHECK(state[static_cast<std::size_t>(i)]==0xe7);
    }
    // Sparse deployment in the fourth squad. Its own specialist can take it
    // from two to three. A neighbouring specialist cannot, and casualties
    // (including the leader) must not be counted.
    for (int scenario=0;scenario<4;++scenario) {
        state.fill(0); new_platoon.fill(0);
        at<void*>(state.data(),0x14)=mission.data();
        at<void*>(state.data(),0x304)=new_platoon.data();
        for (int i:{18,22,23,26,27}) {
            if (i==27&&scenario==0) continue;
            auto& record=new_units[static_cast<std::size_t>(i)];
            record.fill(0);
            auto* const unit=record.data();
            at<void*>(new_platoon.data(),active_offset+4*i)=unit;
            at<int>(unit,0x44)=(i==22||(i==27&&scenario==1)||(i==18&&scenario==3))?2:0;
            at<int>(unit,0x48)=122;
            at<int>(unit,0x4c)=-1;
            at<int>(unit,0x50)=i>=24?120:-1;
            at<int>(unit,0x54)=3;
            at<int>(unit,0x7c)=5500;
            at<int>(unit,0x88)=190;
            at<int>(unit,0x8c)=-1;
        }
        slots_add_score_promote_51fad0(state.data());
        for (int i:{18,22,23,26,27}) {
            auto* const unit=at<void*>(new_platoon.data(),active_offset+4*i);
            if (!unit) continue;
            CHECK((fw031::awards(at<std::uint32_t>(unit,0xb8))&512u)==0);
            CHECK(fw031::doctrine::count(fw031::doctrine::word(unit),fw031::doctrine::Role::leader)==
                  (i==18&&scenario==2?1u:0u));
        }
    }
    std::puts("Native platoon debrief: PASS (production career and native settlement, 28 units, casualties, real types, promotion snapshot, sparse command credit, memory guards)");
}
