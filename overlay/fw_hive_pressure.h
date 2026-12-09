#pragma once

#include <cstdint>

namespace fw_enemy {

// Original class 0xb5 has 40 child slots (+0x148, count +0x144). These
// settings only increase the existing native quotas; they do not bypass the
// native per-hole or global admission checks in fn_4395c0 (0x4395c0).
inline constexpr int native_child_limit = 40;
inline constexpr int passive_quota_floor = 6;
inline constexpr int alert_quota_floor = 24;
inline constexpr int special_quota_floor = 24;
inline constexpr int passive_interval_ms = 4000;
inline constexpr int combat_interval_ms = 1000;
inline constexpr int finite_budget_floor = 200;
inline constexpr int live_bug_limit_floor = 160;
inline constexpr float feature_radius_floor = 225.0f;
inline constexpr float dynamic_radius_floor = 150.0f;

// bughole_read_key_43bae0: cage, hopper_cage, training_cage and queen are
// captive/tutorial/boss objects. A wall is an ordinary feature hole with a
// different placement, so its 0x20000000 flag is deliberately included.
inline constexpr std::uint32_t protected_designators = 0x1e000000u;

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

constexpr HiveParameters tune(HiveParameters p, bool enabled = true) {
    if (!enabled || !eligible(p)) return p;
    p.passive_quota = quota_floor(p.passive_quota, passive_quota_floor);
    p.alert_quota = quota_floor(p.alert_quota, alert_quota_floor);
    if (p.passive_ms >= 0 &&
        (p.passive_ms == 0 || p.passive_ms > passive_interval_ms))
        p.passive_ms = passive_interval_ms;
    p.alert_ms = combat_interval_ms;

    // A positive special mode is another native combat-production mode.
    // Its zero quota is also used as a script-controlled off state and must
    // stay zero (including its original timer). The current mode is untouched.
    if (p.special_quota > 0) {
        p.special_quota = quota_floor(p.special_quota, special_quota_floor);
        p.special_ms = combat_interval_ms;
    }
    if (p.total_bugs > 0 && p.total_bugs < finite_budget_floor)
        p.total_bugs = finite_budget_floor;

    // The invisible kind-2 points use scripted placement, not a physical
    // nest's influence/proximity radius. Keep those radii unchanged.
    if (p.kind == 0 && p.influence_radius < feature_radius_floor)
        p.influence_radius = feature_radius_floor;
    if (p.kind == 1 && p.influence_radius < dynamic_radius_floor)
        p.influence_radius = dynamic_radius_floor;
    return p;
}

constexpr int tune_live_limit(int original, bool enabled = true) {
    return enabled && original < live_bug_limit_floor ? live_bug_limit_floor : original;
}

static_assert(passive_quota_floor <= native_child_limit);
static_assert(alert_quota_floor <= native_child_limit);
static_assert(special_quota_floor <= native_child_limit);

template <class T>
inline T& native_field(void* p, int offset) {
    return *reinterpret_cast<T*>(static_cast<std::uint8_t*>(p) + offset);
}

// The explicit switch keeps the memory adapter testable without a Windows
// process. The one-argument runtime wrapper below reads the independent INI.
inline void apply_loaded_hive(void* p, bool on) {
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
    const HiveParameters after = tune(before);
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

inline bool enabled() {
    // Independent of Career and of the external mission-file editor. Resolve
    // the INI first: WinAPI must not interpret a bare filename in WindowsDir.
    static const bool on = [] {
        char path[4096]{};
        const DWORD length = GetFullPathNameA(
            "FederationWar\\enemies.ini", static_cast<DWORD>(sizeof(path)), path, nullptr);
        if (length == 0 || length >= sizeof(path)) return false;
        return GetPrivateProfileIntA("Enemies", "HivePressure", 1, path) != 0;
    }();
    return on;
}

inline void apply_loaded_hive(void* p) {
    apply_loaded_hive(p, enabled());
}

}  // namespace fw_enemy
#endif
