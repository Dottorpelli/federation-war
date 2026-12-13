#include "fw_hive_pressure.h"

#include <array>
#include <cstdio>

using fw_enemy::HiveParameters;

bool runtime_owned_subspace_unchanged() {
    // Every byte outside the seven quota/timer/budget words and unit radius
    // belongs to the engine: IDs, activation/mode bits, species, patrol lists,
    // worker/centre counts and the 40-child array must survive byte-for-byte.
    alignas(void*) std::array<std::uint8_t,0x200> state;
    alignas(void*) std::array<std::uint8_t,0x100> unit;
    state.fill(0x5a); unit.fill(0xa5);
    using fw_enemy::native_field;
    native_field<void*>(state.data(),0)=unit.data();
    native_field<int>(state.data(),0x10)=1;
    native_field<std::uint32_t>(state.data(),0x18)=0x8001u;
    native_field<int>(state.data(),0x134)=1;
    native_field<int>(state.data(),0x138)=3;
    native_field<int>(state.data(),0x13c)=0;
    native_field<int>(state.data(),0x140)=20;
    native_field<int>(state.data(),0x1e8)=15000;
    native_field<int>(state.data(),0x1ec)=10000;
    native_field<int>(state.data(),0x1f0)=20000;
    native_field<float>(unit.data(),0x88)=60.0f;
    const auto state_before=state;
    const auto unit_before=unit;
    fw_enemy::apply_loaded_hive(state.data(),false);
    if(state!=state_before || unit!=unit_before) return false;
    fw_enemy::apply_loaded_hive(state.data(),true);
    constexpr std::array<std::size_t,7> writable{{0x134,0x138,0x13c,0x140,0x1e8,0x1ec,0x1f0}};
    for(std::size_t i=0;i<state.size();++i) {
        bool owned=true;
        for(const auto offset:writable) if(i>=offset && i<offset+sizeof(int)) owned=false;
        if(owned && state[i]!=state_before[i]) return false;
    }
    for(std::size_t i=0;i<unit.size();++i)
        if((i<0x88 || i>=0x88+sizeof(float)) && unit[i]!=unit_before[i]) return false;
    if(native_field<int>(state.data(),0x134)!=6 ||
       native_field<int>(state.data(),0x138)!=24 ||
       native_field<int>(state.data(),0x140)!=200 ||
       native_field<int>(state.data(),0x1e8)!=4000 ||
       native_field<int>(state.data(),0x1ec)!=1000 ||
       native_field<float>(unit.data(),0x88)!=150.0f) return false;

    native_field<int>(state.data(),0x140)=0;
    const auto disabled_before=state;
    const auto disabled_unit_before=unit;
    fw_enemy::apply_loaded_hive(state.data(),true);
    return state==disabled_before && unit==disabled_unit_before;
}

int main() {
    // A prior conservative mission-file modifier must not suppress the new
    // baseline: these are absolute floors, rather than a multiplier of 1/3/20.
    HiveParameters weak{1, 0, 1, 3, 0, 20, 15000, 10000, 20000, 60.0f};
    const auto strong=fw_enemy::tune(weak);
    if(strong.passive_quota!=6 || strong.alert_quota!=24 || strong.total_bugs!=200 ||
       strong.passive_ms!=4000 || strong.alert_ms!=1000 || strong.influence_radius!=150.0f)
        return 1;
    if(strong.special_quota!=0 || strong.special_ms!=weak.special_ms) return 2;
    if(fw_enemy::tune(weak,false)!=weak) return 3;

    // Native controls cannot be re-enabled by tuning. Inactive and dormant
    // ordinary holes receive their future quotas without changing those bits.
    auto off=weak; off.total_bugs=0;
    if(fw_enemy::tune(off)!=off) return 4;
    for(const std::uint32_t flag : {0x02000000u,0x04000000u,0x08000000u,0x10000000u}) {
        auto protected_hive=weak; protected_hive.flags=flag;
        if(fw_enemy::tune(protected_hive)!=protected_hive) return 5;
    }
    auto deferred=weak; deferred.flags=0x8001u;
    const auto future=fw_enemy::tune(deferred);
    if(future.flags!=deferred.flags || future.alert_quota!=24) return 6;

    // Ordinary walls include the final campaign's nests. Tanker-hole and egg
    // designators are ordinary production too; species never enter this policy.
    for(const std::uint32_t flag : {0x20000000u,0x00004000u,0x00080000u,0x00100000u}) {
        auto ordinary=weak; ordinary.kind=0; ordinary.flags=flag;
        const auto result=fw_enemy::tune(ordinary);
        if(result.alert_quota!=24 || result.flags!=flag || result.influence_radius!=225.0f)
            return 7;
    }

    // Positive special quotas can be accelerated, but special zero must keep
    // its original off semantics. Invisible spawn points retain their radius.
    HiveParameters point{2,0,0,5,5,-1,0,5000,2000,60.0f};
    const auto wave=fw_enemy::tune(point);
    if(wave.passive_quota!=6 || wave.alert_quota!=24 || wave.special_quota!=24 ||
       wave.special_ms!=1000 || wave.total_bugs!=-1 || wave.influence_radius!=60.0f ||
       wave.passive_ms!=4000) return 8;
    point.special_quota=0; point.special_ms=10;
    if(fw_enemy::tune(point).special_ms!=10 || fw_enemy::tune(point).special_quota!=0) return 9;

    // Keep an already larger native/modded quota, reservoir, or influence
    // radius. A faster passive clock is retained, combat cadence is one second.
    HiveParameters high{0,0,30,40,40,500,500,500,500,300.0f};
    const auto retained=fw_enemy::tune(high);
    if(retained.passive_quota!=30 || retained.alert_quota!=40 || retained.special_quota!=40 ||
       retained.total_bugs!=500 || retained.influence_radius!=300.0f || retained.passive_ms!=500 ||
       retained.alert_ms!=1000 || retained.special_ms!=1000) return 10;

    // This global is a signed numeric admission limit, not the per-hole
    // totalbugs reservoir: -1 is not an unlimited sentinel (0x4f15a0).
    if(fw_enemy::tune_live_limit(40)!=160 || fw_enemy::tune_live_limit(200)!=200 ||
       fw_enemy::tune_live_limit(-1)!=160 ||
       fw_enemy::tune_live_limit(40,false)!=40) return 11;

    // Reapplication cannot compound difficulty or turn any zero special or
    // disabled reservoir into an active spawner. Exercise every sentinel and
    // supported kind with ordinary and protected flags.
    constexpr std::array<int,7> values{{-1,0,1,6,24,40,200}};
    constexpr std::array<std::uint32_t,5> pressure_flags{{0,1,0x8000,0x20000000,0x08000000}};
    for(int kind=-1;kind<=3;++kind) for(auto flag:pressure_flags)
        for(int quota:values) for(int total:values) {
            HiveParameters p{kind,flag,quota,quota,quota,total,20000,5000,0,60.0f};
            const auto once=fw_enemy::tune(p);
            if(fw_enemy::tune(once)!=once) return 12;
            if((quota==0 && once.special_quota!=0) || (total==0 && once!=p)) return 13;
            if(fw_enemy::tune(p,false)!=p) return 14;
        }
    if(!runtime_owned_subspace_unchanged()) return 15;
    using namespace fw_enemy;
    constexpr std::array<std::string_view,20> missions{{
        "C1M2","C1M3","C1M4","C1M5","C1M6","C1M7",
        "C2M1","C2M2","C2M3","C2M4","C2M5","C2M6","C2M7",
        "C3M1","C3M2","C3M3","C3M4","C3M5","C3M6","C3M7"}};
    for(int stage=0;stage<=final_stage;++stage) {
        if(campaign_stage(missions[static_cast<std::size_t>(stage)])!=stage) return 16;
        const auto p=pressure(stage);
        if(p.passive<6||p.alert<24||p.alert>native_child_limit||p.special>native_child_limit||
           p.live_limit<160||p.live_limit>500||p.combat_ms<550||p.passive_ms<2000) return 17;
        if(stage>0) {
            const auto prior=pressure(stage-1);
            if(p.live_limit<=prior.live_limit||p.passive<prior.passive||p.alert<prior.alert||
               p.special<prior.special||p.finite_budget<prior.finite_budget||
               p.combat_ms>prior.combat_ms||p.passive_ms>prior.passive_ms) return 18;
        }
        auto scaled=tune(weak,true,stage);
        if(scaled.passive_quota!=p.passive||scaled.alert_quota!=p.alert||
           scaled.total_bugs!=p.finite_budget||scaled.alert_ms!=p.combat_ms||
           scaled.passive_ms!=p.passive_ms||tune(scaled,true,stage)!=scaled) return 19;
        if(tune(off,true,stage)!=off||tune(weak,false,stage)!=weak||
           tune_live_limit(100,true,stage)!=p.live_limit||
           tune_live_limit(100,false,stage)!=100) return 20;
        for(auto f:{0x02000000u,0x04000000u,0x08000000u,0x10000000u}) {
            auto prot=weak;prot.flags=f;
            if(tune(prot,true,stage)!=prot) return 21;
        }
        HiveParameters special{2,0,0,5,5,-1,0,5000,2000,60.f};
        const auto tuned=tune(special,true,stage);
        if(tuned.special_quota!=p.special||tuned.special_ms!=p.combat_ms||
           tuned.total_bugs!=-1||tuned.influence_radius!=60.f) return 22;
        special.special_quota=0;special.special_ms=10;
        if(tune(special,true,stage).special_ms!=10||tune(special,true,stage).special_quota!=0) return 23;
    }
    if(campaign_stage("c3m7")!=19||campaign_stage("ENDGAME")!=19||
       campaign_stage("C1M1C")!=0||campaign_stage("C3M7-extra")!=0||
       campaign_stage("FW7K01")!=19||campaign_stage("FW1K01")!=0||
       tune_live_limit(900,true,19)!=500||tune_live_limit(900,false,19)!=900) return 24;
    const auto final=pressure(19);
    if(final.passive!=12||final.alert!=36||final.special!=36||final.finite_budget!=500||
       final.passive_ms!=2000||final.combat_ms!=550||final.live_limit!=500) return 25;

    // Real state-field adapter for the native 0x21a damage-query hook.
    alignas(void*) std::array<std::uint8_t,0x200> state{};
    alignas(void*) std::array<std::uint8_t,0x100> unit{};
    native_field<void*>(state.data(),0)=unit.data();
    native_field<int>(unit.data(),0x1c)=hive_type;
    native_field<int>(state.data(),0xc)=2;
    native_field<int>(state.data(),0x10)=1;
    const auto flags=hopper_designator|scripted_immunity;
    native_field<std::uint32_t>(state.data(),0x18)=flags;
    const auto before=state;const auto unit_before=unit;
    if(!may_damage_hopper(state.data(),"C1M5",true)||
       !may_damage_hopper(state.data(),"c1m5",true)||
       may_damage_hopper(state.data(),"C1M6",true)||
       may_damage_hopper(state.data(),"C1M5",false)||
       stop_destroyed_hopper(state.data(),"C1M5",true)||
       state!=before||unit!=unit_before) return 26;
    for(int kind=0;kind<=2;++kind) for(int status=0;status<=3;++status) {
        native_field<int>(state.data(),0x10)=kind;
        native_field<int>(state.data(),0xc)=status;
        if(may_damage_hopper(state.data(),"C1M5",true)!=(kind<2&&status==2)) return 27;
        if(stop_destroyed_hopper(state.data(),"C1M5",true)!=(kind<2&&status==3)) return 28;
    }
    native_field<int>(state.data(),0x10)=1;native_field<int>(state.data(),0xc)=2;
    for(auto f:{scripted_immunity,hopper_designator,flags|0x04000000u,flags|0x08000000u,flags|0x10000000u,flags|0x02000000u}) {
        native_field<std::uint32_t>(state.data(),0x18)=f;
        if(may_damage_hopper(state.data(),"C1M5",true)) return 29;
    }
    native_field<std::uint32_t>(state.data(),0x18)=flags;
    native_field<int>(unit.data(),0x1c)=19; // Hopper insect, not a hole
    if(may_damage_hopper(state.data(),"C1M5",true)) return 30;
    native_field<int>(unit.data(),0x1c)=hive_type;
    native_field<int>(state.data(),0xc)=3;
    if(!stop_destroyed_hopper(state.data(),"C1M5",true)||
       stop_destroyed_hopper(state.data(),"C1M5",false)||
       stop_destroyed_hopper(state.data(),"C2M7",true)) return 31;
    // Check mission-aware quota writes without changing any other fields.
    native_field<int>(state.data(),0xc)=2;
    native_field<std::uint32_t>(state.data(),0x18)=flags;
    native_field<int>(state.data(),0x134)=1;native_field<int>(state.data(),0x138)=3;
    native_field<int>(state.data(),0x13c)=5;native_field<int>(state.data(),0x140)=20;
    native_field<int>(state.data(),0x1e8)=15000;native_field<int>(state.data(),0x1ec)=10000;
    native_field<int>(state.data(),0x1f0)=20000;native_field<float>(unit.data(),0x88)=60.f;
    apply_loaded_hive(state.data(),true,19);
    if(native_field<int>(state.data(),0x134)!=12||native_field<int>(state.data(),0x138)!=36||
       native_field<int>(state.data(),0x13c)!=36||native_field<int>(state.data(),0x140)!=500||
       native_field<int>(state.data(),0x1ec)!=550||native_field<std::uint32_t>(state.data(),0x18)!=flags||
       native_field<int>(state.data(),0xc)!=2) return 32;
    std::puts("Hive pressure policy: baseline to 500 live cap, 20 missions, native controls, and Fort Smith Hopper damage guards passed.");
    return 0;
}
