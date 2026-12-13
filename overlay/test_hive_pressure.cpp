#include "fw_hive_pressure.h"

#include <array>
#include <cstdio>
#include <vector>

using fw_enemy::HiveParameters;

// Runtime offsets are for x86. Use memcpy for pointer fixtures so the
// same policy can also be checked under a 64-bit alignment sanitizer.
void store_ptr(void* p,int offset,void* value) {
    std::memcpy(static_cast<std::uint8_t*>(p)+offset,&value,sizeof(value));
}

bool child_storage_lifecycle() {
    using namespace fw_enemy;
    alignas(void*) std::array<std::uint8_t,hive_bytes+16> state{};
    alignas(void*) std::array<std::uint8_t,0x100> unit{};
    alignas(void*) std::array<std::uint8_t,0x50> self{};
    alignas(void*) std::array<std::uint8_t,0x10> ref{};
    auto* p=state.data();
    state.fill(0x5a);
    store_ptr(p,0,unit.data());
    store_ptr(unit.data(),0xcc,self.data());
    native_field<int>(self.data(),0xc)=0xb5;
    store_ptr(self.data(),0x2c,ref.data());
    store_ptr(ref.data(),8,p);
    native_field<int>(ref.data(),4)=native_hive_bytes;
    native_field<std::uint32_t>(p,0x18)=0;
    int& count=native_field<int>(p,0x144);
    reset_children(p,self.data());
    auto add=[&](int id) {
        if(!can_register(p)) return false;
        child_id(p,count)=id;
        ++count;
        return true;
    };
    for(int id=1;id<=40;++id) if(!add(id)) return false;
    if(add(41)||storage_capacity(p)!=40) return false;
    for(int i=0x1e8;i<hive_bytes+16;++i) if(p[i]!=0x5a) return false;
    native_field<int>(p,0x10)=0;
    native_field<int>(ref.data(),4)=hive_size(previous_child_limit);
    reset_children(p,self.data());
    for(int id=1;id<=previous_child_limit;++id) if(!add(id)) return false;
    if(add(81)||!remove_child(p,self.data(),80)||count!=79) return false;
    for(int i=hive_size(previous_child_limit);i<hive_bytes+16;++i) if(p[i]!=0x5a) return false;
    native_field<int>(ref.data(),4)=hive_bytes;
    native_field<int>(p,0x10)=2;
    if(!add(80)||add(81)) return false;
    native_field<int>(p,0x10)=0;
    if(!add(81)) return false;
    count=40;
    native_field<std::uint32_t>(p,0x18)=protected_designators;
    if(can_register(p)) return false;
    native_field<std::uint32_t>(p,0x18)=0;
    store_ptr(ref.data(),8,unit.data());
    if(can_register(p)) return false;
    store_ptr(ref.data(),8,p);
    if(storage_capacity(p)!=child_limit) return false;
    store_ptr(unit.data(),0xcc,nullptr);
    if(can_register(p)) return false;
    {
        InitialWave outer(p,self.data());
        if(!can_register(p)) return false;
        {
            InitialWave nested(p,nullptr);
            if(can_register(p)) return false;
        }
        if(!can_register(p)) return false;
    }
    if(can_register(p)) return false;
    store_ptr(unit.data(),0xcc,self.data());
    for(int pass=0;pass<3;++pass) {
        reset_children(p,self.data());
        if(count!=0) return false;
        for(int i=40;i<child_limit;++i) if(child_id(p,i)!=0) return false;
        for(int id=1;id<=child_limit;++id) if(!add(id)) return false;
        if(add(child_limit+1)||remove_child(p,self.data(),999)||count!=child_limit) return false;
        if(!remove_child(p,self.data(),40)||child_id(p,39)!=41||
           child_id(p,child_limit-2)!=child_limit||child_id(p,child_limit-1)!=0||!add(child_limit+1)) return false;
        if(!remove_child(p,self.data(),child_limit+1)||count!=child_limit-1) return false;
        for(int k=1;k<=child_limit;++k) {
            if(k==40) continue;
            if(child_id(p,0)!=k||!remove_child(p,self.data(),k)) return false;
        }
        if(count||remove_child(p,self.data(),1)) return false;
        for(int i=0x1e8;i<native_hive_bytes;++i) if(p[i]!=0x5a) return false;
        for(int i=hive_bytes;i<hive_bytes+16;++i) if(p[i]!=0x5a) return false;
    }
    return true;
}

bool scenario_admission() {
    using namespace fw_enemy;
    alignas(void*) std::array<std::uint8_t,0x280> manager{};
    auto* mgr=manager.data();
    std::vector<std::uint8_t> slots(expanded_pools.units*unit_stride);
    native_field<int>(mgr,0x90)=expanded_pools.units;
    store_ptr(mgr,0xa4,slots.data());
    auto type=[&](int i,int value) {
        native_field<int>(slots.data(),i*unit_stride+0x1c)=value;
    };
    // Include all species, workers, and records outside the original pool.
    // No nest counters are supplied. Initial placements already cost slots.
    for(int i=0;i<799;++i) type(i*4,13+i%16);
    type(1,12);type(2,29);type(3,hive_type);
    int free_units=200,free_models=200,remaining=0;
    auto first=[&](void* list)->void* {
        remaining=list==mgr+4?free_units:free_models;
        return remaining?list:nullptr;
    };
    auto next=[&](void* list,void*)->void* {return --remaining?list:nullptr;};
    int observed=0;
    auto admit=[&](int limit,bool scripted=false) {
        return spawn_allowed(mgr,limit,scripted,first,next,&observed);
    };
    Census progress{};
    if(!admit(800)||observed!=799||progress.milestone(observed)!=700||
        progress.milestone(98)!=0||progress.milestone(799)!=0) return false;
    for(int kind:{0x12,0x17}) {
        if(counter_allows(false,false,kind)||!counter_allows(true,false,kind)||
           !admit(480,true)||observed!=799) return false;
    }
    if(counter_allows(true,false,0)||counter_allows(true,false,29)||
       !counter_allows(false,true,0)) return false;
    if(!admit(800)||admit(799)||admit(160)||!admit(160,true)) return false;
    for(int species=13;species<=28;++species) {
        type(3999,species);
        if(admit(800)||admit(1000)||admit(1200)||observed!=800) return false;
        if(!admit(480,true)||observed!=800 ||
           progress.milestone(observed)!=(species==13?800:0)) return false;
        type(3999,0xd6);
        if(!admit(800)) return false;
    }
    // Mission requests have their own reserve. Do not lose a scripted
    // placement or stop counting workers and preplaced insects.
    for(int i=799;i<999;++i) type(i*4,13+i%16);
    if(admit(800)||!admit(480,true)||observed!=999) return false;
    type(3999,27);
    if(admit(480,true)||observed!=1000) return false;
    type(3999,0xd6);
    for(int i=479;i<999;++i) type(i*4,0xd6);
    if(!admit(480)||observed!=479) return false;
    type(3999,28);
    if(admit(480)||observed!=480||!admit(480,true)) return false;
    type(3999,0xd6);
    free_units=128;
    if(admit(1000)||!admit(1000,true)) return false;
    free_units=129;free_models=128;
    if(admit(1000)||!admit(1000,true)) return false;
    free_models=129;
    if(!admit(1000)) return false;
    free_units=0;
    if(admit(1000,true)) return false;
    return !world_has_room(nullptr,4000,1000)&&!world_has_room(slots.data(),4001,1000)&&
           !world_has_room(slots.data(),0,1000)&&classic_pools.extra_bytes()==0&&
           expanded_pools.extra_bytes()==45*mib &&
           expanded_pools.animation_events==8*mib && classic_pools.animation_events==0;
}

namespace fw_spawn_fixture {
using std::uint32_t;
template<class T> T& at(void* p,int offset) {return fw_enemy::native_field<T>(p,offset);}
int probes=0,draws=0;
int weighted_pick_439bd0(void*) {++draws;return 13;}
int choose(void* p,int kind_arg,bool available) {
    const auto fw_room=[&] {++probes;return available;};
#include "fw_spawn_choice.inc"
    return kind;
}
int refill(bool smooth) {
    void* p=nullptr;
    int made=0;
    const auto fn_4395c0=[&](void*,int) {
        if(made==64) return 0;
        ++made;
        return 1;
    };
#include "fw_spawn_refill.inc"
    return made;
}
bool check() {
    alignas(void*) std::array<std::uint8_t,fw_enemy::hive_bytes> buf{};
    auto* p=buf.data();
    at<int>(p,0x140)=2;
    for(int i=0;i<1000;++i) if(choose(p,0,true)) return false;
    if(probes||draws||at<int>(p,0x140)!=2) return false;
    at<int>(p,0x12c)=1;
    if(choose(p,0,false)||probes!=1||draws||at<int>(p,0x140)!=2) return false;
    if(choose(p,0,true)!=13||probes!=2||draws!=1||at<int>(p,0x140)!=1) return false;
    at<int>(p,0x128)=1;
    at<int>(p,0x124)=1;
    if(choose(p,0,true)!=0x1b||choose(p,0,false)||probes!=4) return false;
    if(choose(p,18,true)!=18||choose(p,18,false)||probes!=6||draws!=1||
       at<int>(p,0x140)!=1) return false;
    return refill(true)==24 && refill(false)==64;
}
} // namespace fw_spawn_fixture

bool swarm_targets() {
    using namespace fw_enemy;
    constexpr int stage=pressure_stage("c2m5",true);
    static_assert(stage==10 && pressure_stage("FW4K01",true)==stage);
    const auto custom=pressure(stage,"FW4K01");
    const auto razor=pressure(stage,"c2M5");
    if(custom.alert!=68||custom.live_limit!=497||custom.passive!=23||
       razor.passive!=22||razor.alert!=64||razor.special!=64||razor.live_limit!=480||
       razor.finite_budget!=888 || razor.combat_ms!=467 || razor.passive_ms!=1842||
       radius_floor(0,stage)!=407.f||radius_floor(1,stage)!=272.f) return false;
    for(const int original:{-1,160,480,602,1000,1200})
        if(tune_live_limit(original,true,stage,"c2m5")!=480||
           tune_live_limit(original,false,stage,"C2M5")!=original) return false;
    if(tune_live_limit(602,true,-1,"C2M5")!=602 ||
       tune_live_limit(900,true,stage,"FW4K01")!=800) return false;
    alignas(void*) std::array<std::uint8_t,hive_bytes> buf{};
    auto* p=buf.data();
    native_field<int>(p,0xc)=2;
    native_field<int>(p,0x140)=-1;
    native_field<int>(p,0x20)=1;
    for(const int kind:{0,1,2}) {
        auto nest=HiveParameters{kind,0,40,112,112,1600,500,250,250,900.f};
        const auto cap=tune(nest,true,stage,"C2M5");
        const auto high=tune(nest,true,19,"C3M7");
        native_field<int>(p,0x10)=kind;
        if(kind<2) {
            if(cap.passive_quota!=22||cap.alert_quota!=64||cap.special_quota!=64||
               high.passive_quota!=34||high.alert_quota!=96||high.special_quota!=96||
               cap.influence_radius!=900.f||cap.alert_ms!=250||cap.total_bugs!=1600||
               tune(cap,true,stage,"C2M5")!=cap) return false;
        } else if(cap!=tune(nest,true,stage,"FW4K01")) return false;
        nest.special_quota=0;
        if(tune(nest,true,stage,"C2M5").special_quota!=0) return false;
        if(limit_refill(p,true,"C2M5")!=(kind<2)||limit_refill(p,false,"C2M5")||
           limit_refill(p,true,"FW4K01")) return false;
        for(int count=0;count<=child_limit;++count) {
            native_field<int>(p,0x144)=count;
            if(automatic_room(p,true)!=(kind==2||count<80)||
               automatic_room(p,false)!=(kind==2||count<112)) return false;
        }
    }
    native_field<int>(p,0x10)=0;
    for(const unsigned flag:{1u,0x02000000u,0x04000000u,0x08000000u,0x10000000u}) {
        native_field<unsigned>(p,0x18)=flag;
        if(limit_refill(p,true,"C2M5")) return false;
    }
    native_field<unsigned>(p,0x18)=0;
    for(int offset:{0x20,0xc,0x140}) {
        auto& current=native_field<int>(p,offset);
        const int before=current;
        current=0;
        if(limit_refill(p,true,"C2M5")) return false;
        current=before;
    }
    return true;
}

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
    if(native_field<int>(state.data(),0x134)!=10 ||
       native_field<int>(state.data(),0x138)!=36 ||
       native_field<int>(state.data(),0x140)!=320 ||
       native_field<int>(state.data(),0x1e8)!=2500 ||
       native_field<int>(state.data(),0x1ec)!=625 ||
       native_field<float>(unit.data(),0x88)!=240.0f) return false;

    native_field<int>(state.data(),0x140)=0;
    const auto disabled_before=state;
    const auto disabled_unit_before=unit;
    fw_enemy::apply_loaded_hive(state.data(),true);
    return state==disabled_before && unit==disabled_unit_before;
}

#if UINTPTR_MAX == UINT32_MAX
#include "heap.h"
#include "list.h"

namespace fw_anim_fixture {
using re::list::Node;
namespace l = re::list;
template<class T> T& at(void* p, int off) {
    return *reinterpret_cast<T*>(static_cast<uint8_t*>(p)+off);
}
alignas(8) uint8_t g_spw_types[0x60]{};
float g_time_scale=1.f;
re::heap::Pool* g_event_heap=nullptr;
int completed=0, dropped=0;
float frame_seconds_avg() {return 1.f/60.f;}
bool fcom_eq(float a,float b) {return !(a<b) && !(a>b);}
void bt_log(const char*) {++dropped;}
void* heap_alloc(re::heap::Pool* pool,uint32_t bytes) {return re::heap::alloc(pool,bytes,0);}
void __cdecl on_end(void*) {++completed;}
#include "fw_animation_extract.h"

// Drive native 60 Hz one-shot animation tracks through the last key.
// A stopped slot needs its queued end marker for the next state transition.
bool run(int extra,bool expect_delivery) {
    using namespace fw_enemy;
    std::vector<uint8_t> mem(static_cast<std::size_t>(stock_event_bytes+extra+0x68));
    g_event_heap=re::heap::init(mem.data(),static_cast<uint32_t>(mem.size()),"FW-event-test");
    if (!g_event_heap) return false;
    int staged=0;
    while (staged<event_stress_count && heap_alloc(g_event_heap,0x24)) ++staged;
    if ((staged==event_stress_count)!=expect_delivery) return false;
    alignas(8) uint8_t obj[0x170]{}, slot[0x14]{}, tracks[0x24]{}, owner[0x40]{}, marker[0x24]{};
    int ready=1;
    Node ring{}, *head=reinterpret_cast<Node*>(marker);
    Node* out=&at<Node>(owner,0x38);
    l::init(&ring);
    l::init(out);
    l::insert_before(&ring,head);
    at<float>(marker,8)=160.f;
    at<uint32_t>(g_spw_types,0x1c)=1;
    at<uint8_t*>(g_spw_types,0x2c)=tracks;
    at<uint32_t>(tracks,0x1c)=160;
    at<int*>(slot,4)=&ready;
    at<uint32_t>(slot,0x10)=9;
    at<void*>(obj,0xd4)=&ring;
    at<Node**>(obj,0xd8)=&head;
    at<uint8_t*>(obj,0xdc)=owner;
    at<uint8_t*>(obj,0xe0)=slot;
    at<uint8_t*>(obj,0x168)=slot;
    at<void(__cdecl*)(void*)>(obj,0x120)=on_end;
    completed=dropped=0;
    const int count=expect_delivery?event_stress_count:1;
    for (int i=0;i<count;++i) {
        at<float>(slot,8)=0.f;
        at<float>(slot,0xc)=1.f;
        spw_animate_object(obj);
        if (at<float>(slot,8)<79.f || at<float>(slot,8)>81.f) return false;
        spw_animate_object(obj);
        if (at<float>(slot,8)!=160.f || at<float>(slot,0xc)!=0.f) return false;
    }
    int received=0;
    while (Node* n=l::first(out)) {
        l::unlink(n);
        if (!re::heap::free(n)) return false;
        ++received;
    }
    std::printf("FW animation fixture: %d staged, %d completed, %d delivered, %d dropped.\n",
                staged,completed,received,dropped);
    return completed==count && received==(expect_delivery?count:0) && dropped==(expect_delivery?0:1);
}
} // namespace fw_anim_fixture
#endif

int main() {
#if UINTPTR_MAX == UINT32_MAX
    if (!fw_anim_fixture::run(0,false) ||
        !fw_anim_fixture::run(fw_enemy::expanded_pools.animation_events,true)) return 41;
#endif
    // A prior conservative mission-file modifier must not suppress the new
    // baseline: these are absolute floors, rather than a multiplier of 1/3/20.
    HiveParameters weak{1, 0, 1, 3, 0, 20, 15000, 10000, 20000, 60.0f};
    const auto strong=fw_enemy::tune(weak);
    if(strong.passive_quota!=10 || strong.alert_quota!=36 || strong.total_bugs!=320 ||
       strong.passive_ms!=2500 || strong.alert_ms!=625 || strong.influence_radius!=240.0f)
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
    if(future.flags!=deferred.flags || future.alert_quota!=36) return 6;

    // Ordinary walls include the final campaign's nests. Tanker-hole and egg
    // designators are ordinary production too; species never enter this policy.
    for(const std::uint32_t flag : {0x20000000u,0x00004000u,0x00080000u,0x00100000u}) {
        auto ordinary=weak; ordinary.kind=0; ordinary.flags=flag;
        const auto result=fw_enemy::tune(ordinary);
        if(result.alert_quota!=36 || result.flags!=flag || result.influence_radius!=360.0f)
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
    // radius. Keep faster authored clocks in all active modes.
    HiveParameters high{0,0,30,40,40,500,500,500,500,500.0f};
    const auto retained=fw_enemy::tune(high);
    if(retained.passive_quota!=30 || retained.alert_quota!=40 || retained.special_quota!=40 ||
       retained.total_bugs!=500 || retained.influence_radius!=500.0f || retained.passive_ms!=500 ||
       retained.alert_ms!=500 || retained.special_ms!=500) return 10;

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
        if(p.passive<10||p.alert<36||p.alert>child_limit||p.special>child_limit||
           p.live_limit<160||p.live_limit>800||p.combat_ms<325||p.passive_ms<1250) return 17;
        const auto old=previous_pressure(stage);
        if(pressure_stage(missions[static_cast<std::size_t>(stage)],true)!=stage ||
           pressure_stage(missions[static_cast<std::size_t>(stage)],false)!=-1 ||
           p.live_limit!=old.live_limit || p.passive<=old.passive || p.alert<=old.alert ||
           p.finite_budget<=old.finite_budget || p.combat_ms>=old.combat_ms ||
           p.passive_ms>=old.passive_ms || p.alert+16>child_limit) return 35;
        for(int kind:{0,1}) {
            auto physical=weak;physical.kind=kind;physical.special_quota=2;
            auto nest=tune(physical,true,stage);
            if(nest.influence_radius!=radius_floor(kind,stage) ||
               nest.special_quota!=p.alert || nest.special_ms!=p.combat_ms ||
               nest.alert_quota!=p.alert || nest.alert_ms!=p.combat_ms) return 36;
            if(stage>0 && nest.influence_radius<=radius_floor(kind,stage-1)) return 37;
            physical.influence_radius=700.f;physical.total_bugs=-1;
            physical.alert_ms=physical.special_ms=physical.passive_ms=250;
            nest=tune(physical,true,stage);
            if(nest.influence_radius!=700.f || nest.total_bugs!=-1 ||
               nest.special_ms!=250 || nest.alert_ms!=250 || nest.passive_ms!=250) return 38;
        }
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
        if(tuned.special_quota!=previous_pressure(stage).special||tuned.special_ms!=previous_pressure(stage).combat_ms||
           tuned.total_bugs!=-1||tuned.influence_radius!=60.f) return 22;
        special.special_quota=0;special.special_ms=10;
        if(tune(special,true,stage).special_ms!=10||tune(special,true,stage).special_quota!=0) return 23;
    }
    if(campaign_stage("c3m7")!=19||campaign_stage("ENDGAME")!=19||
       campaign_stage("C1M1C")!=0||campaign_stage("C3M7-extra")!=0||
       campaign_stage("FW7K01")!=19||campaign_stage("FW1K01")!=0||
       tune_live_limit(900,true,19)!=800||tune_live_limit(1100,true,19)!=800||
       tune_live_limit(1100,false,19)!=1100) return 24;
    const auto legacy=tune(weak,true,-1);
    if(legacy.passive_quota!=6 || legacy.alert_quota!=24 || legacy.alert_ms!=1000 ||
       legacy.influence_radius!=150.f || legacy.total_bugs!=200 ||
       pressure_stage("FW1K01",true)!=0 || pressure_stage("ENDGAME",true)!=19 ||
       pressure_stage("UNKNOWN",true)!=-1 || pressure_stage("C1M1C",true)!=-1 ||
       radius_floor(0,19)!=450.f || radius_floor(1,19)!=300.f) return 39;
    const auto final=pressure(19);
    if(final.passive!=34||final.alert!=96||final.special!=96||final.finite_budget!=1400||
       final.passive_ms!=1250||final.combat_ms!=325||final.live_limit!=800) return 25;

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
    if(native_field<int>(state.data(),0x134)!=34||native_field<int>(state.data(),0x138)!=96||
       native_field<int>(state.data(),0x13c)!=96||native_field<int>(state.data(),0x140)!=1400||
       native_field<int>(state.data(),0x1ec)!=325||native_field<std::uint32_t>(state.data(),0x18)!=flags||
       native_field<int>(state.data(),0xc)!=2) return 32;
    // A ten-second window of timer ticks with free global and local slots.
    // The engine still owns the tick phase and can refuse any actual spawn.
    for(int stage=0;stage<=final_stage;++stage) {
        const auto now=pressure(stage), old=previous_pressure(stage);
        if(10000/now.combat_ms <= 10000/old.combat_ms ||
           10000/now.passive_ms <= 10000/old.passive_ms) return 40;
    }
    if(!child_storage_lifecycle()) return 33;
    if(!scenario_admission()) return 34;
    if(!swarm_targets()) return 42;
    if(!fw_spawn_fixture::check()) return 43;
    std::puts("Hive pressure passed: 20 missions, 128 child IDs, 800 automatic, 480 in C2M5, 1000 scripted, pool reserves and Hopper guards.");
    return 0;
}
