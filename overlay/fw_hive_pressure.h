#pragma once

#include <cstdint>
#include <cstring>
#include <string_view>
#include "fw_custom_mission.h"

namespace fw_enemy {

// Preserve the 0xb5 prefix verbatim. Its clocks and patrol data at
// +0x1e8..+0x1fb follow the original IDs; more IDs go AFTER those fields.
inline constexpr int native_child_limit = 40;
inline constexpr int previous_child_limit = 80;
inline constexpr int child_limit = 128;
inline constexpr int native_hive_bytes = 0x1fc;
constexpr int hive_size(int capacity) noexcept {
    return native_hive_bytes+(capacity-native_child_limit)*4;
}
inline constexpr int hive_bytes = hive_size(child_limit);
inline constexpr int passive_quota_floor = 6;
inline constexpr int alert_quota_floor = 24;
inline constexpr int special_quota_floor = 24;
inline constexpr int passive_interval_ms = 4000;
inline constexpr int combat_interval_ms = 1000;
inline constexpr int finite_budget_floor = 200;
inline constexpr int live_bug_limit_floor = 160;
inline constexpr int live_bug_limit_ceiling = 800;
// Keep the old emergency allowance for explicit mission requests. Neither
// the saved ID layout nor the animation pool depends on the new targets.
inline constexpr int scripted_ceiling = 1000;
inline constexpr int automatic_child_limit = 112;
inline constexpr int razor_child_limit = 80;
inline constexpr int razor_live_limit = 480;
inline constexpr int razor_wave_limit = 24;
inline constexpr int final_stage = 19; // C1M2 through C3M7, ENDGAME retains final stage
inline constexpr float feature_radius_floor = 225.0f;
inline constexpr float dynamic_radius_floor = 150.0f;

// bughole_read_key_43bae0: cage, hopper_cage, training_cage and queen are
// captive/tutorial/boss objects. A wall is an ordinary feature hole with a
// different placement, so its 0x20000000 flag is deliberately included.
inline constexpr std::uint32_t protected_designators = 0x1e000000u;

// Mission identity comes from the current native Level record, never from
// elapsed time or a save counter that might include repeated training.
constexpr char upper(char c) noexcept { return c>='a'&&c<='z'?static_cast<char>(c-'a'+'A'):c; }
constexpr bool same_mission(std::string_view a,std::string_view b) noexcept {
    if(a.size()!=b.size()) return false;
    for(std::size_t i=0;i<a.size();++i) if(upper(a[i])!=upper(b[i])) return false;
    return true;
}
constexpr int campaign_stage(std::string_view name) noexcept {
    if(same_mission(name,"ENDGAME")) return final_stage;
    if(name.size()==4&&upper(name[0])=='C'&&upper(name[2])=='M') {
        const int c=name[1]-'0',m=name[3]-'0';
        if(c==1&&m>=2&&m<=7) return m-2;
        if(c==2&&m>=1&&m<=7) return 6+m-1;
        if(c==3&&m>=1&&m<=7) return 13+m-1;
    }
    const auto custom=fw031::custom_mission::parse(name);
    if(custom.valid()) return (custom.stage*final_stage+3)/6;
    // Tutorials, unknown missions and startup keep the existing baseline.
    return 0;
}
constexpr int bounded_stage(int stage) noexcept {
    return stage<0?0:stage>final_stage?final_stage:stage;
}
constexpr int interpolate(int first,int last,int stage) noexcept {
    const int s=bounded_stage(stage);
    return first+((last-first)*s+((last>=first)?final_stage/2:-final_stage/2))/final_stage;
}
struct Pressure {
    int passive,alert,special,passive_ms,combat_ms,finite_budget,live_limit;
};
// Retain the G8.10 profile for invisible mission points and as the
// non-progressive baseline. The caller supplies -1 outside combat levels.
constexpr Pressure previous_pressure(int stage) noexcept {
    return {interpolate(passive_quota_floor,24,stage),
            interpolate(alert_quota_floor,72,stage),
            interpolate(special_quota_floor,72,stage),
            interpolate(passive_interval_ms,2000,stage),
            interpolate(combat_interval_ms,550,stage),
            interpolate(finite_budget_floor,1000,stage),
            interpolate(live_bug_limit_floor,live_bug_limit_ceiling,stage)};
}

constexpr int pressure_stage(std::string_view mission,bool progressive) noexcept {
    if(!progressive) return -1;
    const int stage=campaign_stage(mission);
    if(stage>0 || same_mission(mission,"C1M2") || fw031::custom_mission::parse(mission).valid())
        return stage;
    return -1;
}

// The stage number alone is ambiguous: FW4 custom levels share stage 10.
constexpr bool hell_razor(std::string_view mission) noexcept {
    return same_mission(mission,"C2M5");
}
constexpr Pressure pressure(int stage,std::string_view mission={}) noexcept {
    if(stage<0) return previous_pressure(0);
    const bool razor=hell_razor(mission);
    const int combat=razor?64:interpolate(36,96,stage);
    return {razor?22:interpolate(10,34,stage),combat,combat,
            interpolate(2500,1250,stage),interpolate(625,325,stage),
            interpolate(320,1400,stage),razor?razor_live_limit:previous_pressure(stage).live_limit};
}

// The physical marker uses this value for the group proximity test.
// Dynamic nests use the linked unit's radius directly for influence checks.
constexpr float radius_floor(int kind,int stage) noexcept {
    if(kind==0) return stage<0?feature_radius_floor:static_cast<float>(interpolate(360,450,stage));
    if(kind==1) return stage<0?dynamic_radius_floor:static_cast<float>(interpolate(240,300,stage));
    return 0.f;
}
constexpr int cap_clock(int current,int target) noexcept {
    return current<=0 || current>target ? target : current;
}

// 43ca20 marks directionless physical holes as Hopper Bughole. C1M5
// (Fort Smith) sends 0x35b(1) to every open hole. Only this physical
// Hopper subtype may ignore that scripted immunity in the damage query.
inline constexpr std::uint32_t hopper_designator=0x100000u;
inline constexpr std::uint32_t scripted_immunity=0x400000u;
inline constexpr int hive_type=0x22;
constexpr bool fort_smith_hopper(std::string_view mission,int kind,std::uint32_t flags) noexcept {
    return same_mission(mission,"C1M5")&&(kind==0||kind==1)&&
           (flags&hopper_designator)!=0&&(flags&protected_designators)==0;
}
constexpr bool override_immunity(std::string_view mission,int kind,int state,
                                 std::uint32_t flags,bool on=true) noexcept {
    return on&&state==2&&(flags&scripted_immunity)!=0&&fort_smith_hopper(mission,kind,flags);
}
constexpr bool block_destroyed_spawn(std::string_view mission,int kind,int state,
                                     std::uint32_t flags,bool on=true) noexcept {
    return on&&state==3&&fort_smith_hopper(mission,kind,flags);
}

struct HiveParameters {
    int kind = 0;                       // +0x10: feature 0, dynamic 1, spawn point 2
    std::uint32_t flags = 0;           // +0x18
    int passive_quota = 0;             // +0x134
    int alert_quota = 0;               // +0x138
    int special_quota = 0;             // +0x13c
    int total_bugs = 0;                // +0x140: 0 off, -1 unlimited, positive finite
    int passive_ms = 0;                // +0x1e8
    int alert_ms = 0;                  // +0x1ec
    int special_ms = 0;                // +0x1f0
    float influence_radius = 0.0f;     // linked unit +0x88

    constexpr bool operator==(const HiveParameters&) const = default;
};

constexpr bool eligible(const HiveParameters& p) {
    return p.kind >= 0 && p.kind <= 2 &&
           (p.flags & protected_designators) == 0 && p.total_bugs != 0;
}

constexpr int quota_floor(int original, int floor) {
    // Zero passive/alert quotas are the native idle baseline. Negative values
    // are not promoted to active quotas; no new meaning is assigned to them.
    return original >= 0 && original < floor ? floor : original;
}

constexpr HiveParameters tune(HiveParameters p, bool enabled = true,int stage=0,
                              std::string_view mission={}) {
    if (!enabled || !eligible(p)) return p;
    const bool boost=stage>=0 && p.kind!=2;
    const auto target=boost?pressure(stage,mission):previous_pressure(stage);
    p.passive_quota = quota_floor(p.passive_quota, target.passive);
    p.alert_quota = quota_floor(p.alert_quota, target.alert);
    if (p.passive_ms >= 0 &&
        (p.passive_ms == 0 || p.passive_ms > target.passive_ms))
        p.passive_ms = target.passive_ms;
    p.alert_ms = boost?cap_clock(p.alert_ms,target.combat_ms):target.combat_ms;

    // A positive special mode is another native combat-production mode.
    // Its zero quota is also used as a script-controlled off state and must
    // stay zero (including its original timer). The current mode is untouched.
    if (p.special_quota > 0) {
        p.special_quota = quota_floor(p.special_quota, target.special);
        p.special_ms = boost?cap_clock(p.special_ms,target.combat_ms):target.combat_ms;
    }
    if(boost) {
        const auto cap=hell_razor(mission)?target:pressure(final_stage);
        if(p.passive_quota>cap.passive) p.passive_quota=cap.passive;
        if(p.alert_quota>cap.alert) p.alert_quota=cap.alert;
        if(p.special_quota>cap.special) p.special_quota=cap.special;
    }
    if (p.total_bugs > 0 && p.total_bugs < target.finite_budget)
        p.total_bugs = target.finite_budget;

    // The invisible kind-2 points use scripted placement, not a physical
    // nest's influence/proximity radius. Keep those radii unchanged.
    const float minimum=radius_floor(p.kind,stage);
    if (p.kind!=2 && p.influence_radius<minimum) p.influence_radius=minimum;
    return p;
}

constexpr int tune_live_limit(int original, bool enabled = true,int stage=0,
                              std::string_view mission={}) {
    if(!enabled) return original;
    const int floor=pressure(stage,mission).live_limit;
    const int ceiling=stage<0?scripted_ceiling:
        hell_razor(mission)?razor_live_limit:live_bug_limit_ceiling;
    // Apply the same allowance to the original counter and the world scan.
    return original>ceiling?ceiling:
           original<floor?floor:original;
}

static_assert(passive_quota_floor <= native_child_limit);
static_assert(alert_quota_floor <= native_child_limit);
static_assert(special_quota_floor <= native_child_limit);
static_assert(pressure(final_stage).alert+16<=automatic_child_limit && automatic_child_limit<=child_limit);
static_assert(pressure(10,"C2M5").alert+16<=razor_child_limit);
static_assert(pressure(0).alert<=native_child_limit);
static_assert(pressure_stage("C1M1",true)==-1 && pressure_stage("C1M2",true)==0);
static_assert(pressure(final_stage).special<=child_limit);
static_assert(pressure(0).live_limit==160&&pressure(final_stage).live_limit==800);
static_assert(pressure(final_stage).passive_ms==1250&&pressure(final_stage).combat_ms==325);
static_assert(campaign_stage("C1M2")==0&&campaign_stage("C1M5")==3);
static_assert(campaign_stage("C2M1")==6&&campaign_stage("C3M7")==19);

template <class T>
inline T& native_field(void* p, int offset) {
    return *reinterpret_cast<T*>(static_cast<std::uint8_t*>(p) + offset);
}

// table_instance_new_5379f0 stores the allocation size and data pointer in
// ref_block_new_537910. Never infer the allocation from an INI or child count.
// Check the actual owner too, so unextended/restored records stay at 40.
inline void* read_ptr(void* p,int offset) {
    void* v;
    std::memcpy(&v,static_cast<std::uint8_t*>(p)+offset,sizeof(v));
    return v;
}
inline int storage_capacity(void* p,void* instance) {
    if(!p||!instance||native_field<int>(instance,0xc)!=0xb5) return native_child_limit;
    void* ref=read_ptr(instance,0x2c);
    if(!ref || read_ptr(ref,8)!=p) return native_child_limit;
    const int size=native_field<int>(ref,4);
    if(size==hive_bytes) return child_limit;
    if(size==hive_size(previous_child_limit)) return previous_child_limit;
    return native_child_limit;
}
// The constructor can synchronously populate a feature nest before the
// manager publishes unit+0xcc. Use only its own verified instance in that
// narrow callback, without writing or persisting an engine pointer.
class InitialWave {
    static inline const InitialWave* active = nullptr;
    const InitialWave* prior;
    void* state;
    void* instance;
public:
    InitialWave(void* p,void* self) noexcept : prior(active),state(p),instance(self) {active=this;}
    InitialWave(const InitialWave&)=delete;
    InitialWave& operator=(const InitialWave&)=delete;
    ~InitialWave(){active=prior;}
    static void* owner(void* p) noexcept {
        return active&&active->state==p?active->instance:nullptr;
    }
};
inline int storage_capacity(void* p) {
    if(void* self=InitialWave::owner(p)) return storage_capacity(p,self);
    void* unit=read_ptr(p,0);
    return storage_capacity(p,unit?read_ptr(unit,0xcc):nullptr);
}
inline bool can_register(void* p) {
    const int count=native_field<int>(p,0x144);
    if(count<native_child_limit) return count>=0;
    // Scripted points keep the previous capacity even when their record
    // shares the larger allocation with the two physical nest types.
    if(native_field<int>(p,0x10)==2 && count>=previous_child_limit) return false;
    return (native_field<std::uint32_t>(p,0x18)&protected_designators)==0 &&
           count<storage_capacity(p);
}
// Restrict only automatic production. Keep every existing child registered,
// including any beyond the new target when an older save is resumed.
inline bool physical_producer(void* p) {
    const int kind=native_field<int>(p,0x10);
    return (kind==0||kind==1) &&
        !(native_field<std::uint32_t>(p,0x18)&protected_designators);
}
inline bool automatic_room(void* p,bool razor) {
    return !physical_producer(p) ||
        native_field<int>(p,0x144)<(razor?razor_child_limit:automatic_child_limit);
}
// Only smooth the synchronous proximity refill if a normal timer can
// continue production. Preserve dormant, scripted and one-shot sources.
inline bool limit_refill(void* p,bool expanded,std::string_view mission) {
    return expanded && hell_razor(mission) && physical_producer(p) &&
        native_field<int>(p,0x20)!=0 && native_field<int>(p,0xc)==2 &&
        !(native_field<std::uint32_t>(p,0x18)&1u) && native_field<int>(p,0x140)!=0;
}
constexpr int child_offset(int i) {
    return i<native_child_limit?0x148+4*i:native_hive_bytes+4*(i-native_child_limit);
}
static_assert(child_offset(39)+4==0x1e8&&child_offset(40)==0x1fc&&child_offset(child_limit-1)+4==hive_bytes);
inline int& child_id(void* p,int i) {return native_field<int>(p,child_offset(i));}
inline void reset_children(void* p,void* instance) {
    native_field<int>(p,0x144)=0;
    const int extra=hive_size(storage_capacity(p,instance))-native_hive_bytes;
    if(extra>0) std::memset(static_cast<std::uint8_t*>(p)+native_hive_bytes,0,static_cast<std::size_t>(extra));
}
inline bool remove_child(void* p,void* instance,int id) {
    int& count=native_field<int>(p,0x144);
    if(count<1||count>storage_capacity(p,instance)) return false;
    for(int i=0;i<count;++i) {
        if(child_id(p,i)!=id) continue;
        for(int j=i+1;j<count;++j) child_id(p,j-1)=child_id(p,j);
        child_id(p,--count)=0;
        return true;
    }
    return false;
}

// 0x4981cf sizes manager storage, grid links, neighbours, and order lists
// from one descriptor. Each record requires 380+80+400+336 bytes before
// the separate 12-byte model links. Keep headroom for nested child units.
inline constexpr int unit_stride=0x17c;
struct Pools {
    int units,models,objects,instances,geometry,messages,animation_events;
    constexpr int extra_bytes() const {return objects+instances+geometry+messages+animation_events;}
};
inline constexpr int mib=1024*1024;
inline constexpr Pools classic_pools{2000,650,0,0,0,0,0};
inline constexpr Pools expanded_pools{4000,8000,8*mib,4*mib,24*mib,mib,8*mib};
// 541fc0 allocates persistent markers and 5422a0 copies each fired
// marker into a deferred list. Both use SPW_BrkPtsMem. A 36-byte
// marker needs a 16-byte Win32 block header. Budget for concurrent
// registration and delivery, including the full troop table (4212e0).
inline constexpr int event_bytes=0x24+0x10;
inline constexpr int stock_event_bytes=500000;
inline constexpr int event_stress_count=1000*48+28*(210+3);
static_assert(stock_event_bytes+expanded_pools.animation_events >
              2*event_stress_count*event_bytes);
static_assert(expanded_pools.objects>
    (expanded_pools.units-classic_pools.units)*(unit_stride+80+400+336)+
    (expanded_pools.models-classic_pools.models)*12);

// The original 0x5b851c ignores workers and insects placed outside nests.
// 0x4981cf zeroes new slots, 0x4999e0 marks recycled slots 0xd6. Count all
// 16 BUG_* types once, irrespective of faction, dormancy or registration.
// A dying bug occupies its slot until the engine actually frees it.
inline bool world_has_room(const void* slots,int capacity,int limit,int* observed=nullptr) {
    if(observed) *observed=0;
    if(!slots||capacity<=0||capacity>expanded_pools.units||limit<=0) return false;
    if(limit>scripted_ceiling) limit=scripted_ceiling;
    const int ceiling=limit;
    auto* data=static_cast<const std::uint8_t*>(slots);
    for(int i=0;i<capacity;++i) {
        int type;
        std::memcpy(&type,data+i*unit_stride+0x1c,sizeof(type));
        if(type>=13&&type<=28&&--limit==0) break;
    }
    if(observed) *observed=ceiling-limit;
    return limit>0;
}

// Only explicit species requests (e.g. C3M4 and C3M5) can use space above
// the campaign floor when the original combat-only counter has filled up.
// The all-insect ceiling and physical child limit still apply to those calls.
constexpr bool counter_allows(bool progressive,bool native_room,int requested) noexcept {
    return native_room || (progressive && requested>=13 && requested<=28);
}

// Report each observed hundred once per mission, reusing the admission scan.
// Stopping the scan at the admission limit yields a lower bound at saturation.
struct Census {
    int last=0;
    int milestone(int observed) noexcept {
        const int reached=observed/100*100;
        if(reached<=last) return 0;
        last=reached;
        return reached;
    }
};
inline Census census{};

// Never deny a mandatory direct 0x113 creation or alter its return value.
// Leave space for it (and its recursively constructed children) instead.
template<class First,class Next>
inline bool spawn_allowed(void* manager,int limit,bool scripted,First first,Next next,int* observed=nullptr) {
    if(observed) *observed=0;
    if(!manager) return false;
    auto enough=[&](int offset,int reserve) {
        void* list=static_cast<std::uint8_t*>(manager)+offset;
        void* node=first(list);
        for(int i=0;node&&i<reserve;++i) node=next(list,node);
        return node!=nullptr;
    };
    if(!enough(4,scripted?4:128)||!enough(0x14,scripted?4:128)) return false;
    const int automatic=limit>live_bug_limit_ceiling?live_bug_limit_ceiling:limit;
    return world_has_room(read_ptr(manager,0xa4),native_field<int>(manager,0x90),
                          scripted?scripted_ceiling:automatic,observed);
}

// The explicit switch keeps the memory adapter testable without a Windows
// process. The one-argument runtime wrapper below reads the independent INI.
inline bool may_damage_hopper(void* p,std::string_view mission,bool on) {
    if(!p||!on) return false;
    void* const unit=native_field<void*>(p,0);
    return unit&&native_field<int>(unit,0x1c)==hive_type&&
        override_immunity(mission,native_field<int>(p,0x10),native_field<int>(p,0xc),
                          native_field<std::uint32_t>(p,0x18),on);
}
inline bool stop_destroyed_hopper(void* p,std::string_view mission,bool on) {
    if(!p||!on) return false;
    void* const unit=native_field<void*>(p,0);
    return unit&&native_field<int>(unit,0x1c)==hive_type&&
        block_destroyed_spawn(mission,native_field<int>(p,0x10),native_field<int>(p,0xc),
                              native_field<std::uint32_t>(p,0x18),on);
}
inline void apply_loaded_hive(void* p, bool on,int stage=0,std::string_view mission={}) {
    if (!p || !on) return;
    void* const unit = native_field<void*>(p, 0);
    if (!unit) return;
    HiveParameters before;
    before.kind = native_field<int>(p, 0x10);
    before.flags = native_field<std::uint32_t>(p, 0x18);
    before.passive_quota = native_field<int>(p, 0x134);
    before.alert_quota = native_field<int>(p, 0x138);
    before.special_quota = native_field<int>(p, 0x13c);
    before.total_bugs = native_field<int>(p, 0x140);
    before.passive_ms = native_field<int>(p, 0x1e8);
    before.alert_ms = native_field<int>(p, 0x1ec);
    before.special_ms = native_field<int>(p, 0x1f0);
    before.influence_radius = native_field<float>(unit, 0x88);
    const HiveParameters after = tune(before,on,stage,mission);
    if (!eligible(before)) return;

    native_field<int>(p, 0x134) = after.passive_quota;
    native_field<int>(p, 0x138) = after.alert_quota;
    native_field<int>(p, 0x13c) = after.special_quota;
    native_field<int>(p, 0x140) = after.total_bugs;
    native_field<int>(p, 0x1e8) = after.passive_ms;
    native_field<int>(p, 0x1ec) = after.alert_ms;
    native_field<int>(p, 0x1f0) = after.special_ms;
    native_field<float>(unit, 0x88) = after.influence_radius;
    // Workers, centre/patrol capacities, species weights, IDs, total/current
    // child counts, start mode, activation and dormancy remain native.
}

}  // namespace fw_enemy

#if defined(_WIN32)
#include <windows.h>

namespace fw_enemy {

struct Settings {bool pressure=true,progressive=true,hopper=true,ai=true;};
inline const Settings& settings() {
    // Independent of Career and of the external mission-file editor.
    // Missing keys in previously installed INIs use the new defaults.
    static const Settings value=[] {
        char path[4096]{};
        const DWORD length=GetFullPathNameA("FederationWar\\enemies.ini",
            static_cast<DWORD>(sizeof(path)),path,nullptr);
        if(length==0||length>=sizeof(path)) return Settings{false,false,false,false};
        return Settings{
            GetPrivateProfileIntA("Enemies","HivePressure",1,path)!=0,
            GetPrivateProfileIntA("Enemies","ProgressivePressure",1,path)!=0,
            GetPrivateProfileIntA("Enemies","FortSmithHopperDestructible",1,path)!=0,
            GetPrivateProfileIntA("Enemies","EnemyAI",1,path)!=0};
    }();
    return value;
}
inline bool enabled() {return settings().pressure;}
inline bool expanded() {return enabled()&&settings().progressive;}
inline const Pools& pools() {return expanded()?expanded_pools:classic_pools;}
inline int stage_for(const char* mission) noexcept {
    return mission?pressure_stage(mission,settings().progressive):-1;
}
inline std::string_view mission_name(const char* mission) noexcept {
    return mission?std::string_view(mission):std::string_view{};
}

}  // namespace fw_enemy
#endif
