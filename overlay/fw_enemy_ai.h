#pragma once

#include <chrono>
#include <cmath>
#include <limits>
#include <cstddef>
#include <cstdint>
#include "fw_hive_pressure.h"

namespace fw_enemy::ai {

// Capture the Computer side at each mission load. Never cache entity pointers,
// use unit IDs as persistent keys, or assume a fixed faction number.
inline int computer = 0;
inline constexpr unsigned lookahead = 20;
inline constexpr unsigned extra_checks = 5;
inline constexpr double contact = 1.8;
inline constexpr double pursuit = 2.0;
inline constexpr unsigned attackers = 6;

// A local neighbourhood can be empty, clipped or full of allies. Limit
// extra grid requests on misses. The table stores no entity references or
// target choices. A reused slot can delay a retry by at most one interval.
struct RetryBudget {
    struct Slot { unsigned key=0; std::uint32_t last=0; bool used=false; };
    Slot slots[4096]{};
    bool due(unsigned key, std::uint32_t now) noexcept {
        auto& slot=slots[key%4096];
        if (slot.used && key==slot.key && now-slot.last < 240u) return false;
        slot={key,now,true};
        return true;
    }
};
inline RetryBudget retries{};
inline bool retry_grid(int id) noexcept {
    using namespace std::chrono;
    const auto now=duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
    return retries.due(static_cast<unsigned>(id),static_cast<std::uint32_t>(now));
}

// The engine writes controller +0x38 *after* dispatch. Use the actual order
// while its handler is running, including transitions into scripted actions.
// The stack links exist only for the synchronous call and survive re-entry.
struct Action {
    inline static thread_local const Action* current = nullptr;
    void* actor;
    int order;
    const Action* outer;

    Action(void* p, int code) noexcept : actor(p), order(code), outer(current) { current = this; }
    ~Action() { current = outer; }
    Action(const Action&) = delete;
    Action& operator=(const Action&) = delete;
    static int executing(void* p, int last) noexcept {
        return current && current->actor == p ? current->order : last;
    }
};

// Only the contact and lock queries opt in. Other users of the same native
// callbacks (group orders, scripted attacks) keep their original radius.
struct Search {
    inline static thread_local void* active = nullptr;
    void* outer;
    Search(void* p, bool enabled) noexcept : outer(active) { active = enabled ? p : nullptr; }
    ~Search() { active = outer; }
    Search(const Search&) = delete;
    Search& operator=(const Search&) = delete;
    static bool matches(void* p) noexcept { return active && active == p; }
    static float radius(void* p, float original) noexcept {
        if (!matches(p) || !(original > 0.0f)) return original;
        const double expanded = original * contact;
        return expanded <= (std::numeric_limits<float>::max)() ? static_cast<float>(expanded) : original;
    }
};

inline int faction(bool active, int owner, std::string_view mission) noexcept {
    if (!active || !owner) return 0;
    if (same_mission(mission, "C1M2") || campaign_stage(mission) > 0 ||
        fw031::custom_mission::parse(mission).valid()) return owner;
    return 0;
}

// Native type catalogue: mobile combat bugs only. Exclude brains, workers,
// brood, scripted plasma bugs and non-combatants.
constexpr bool combat_bug(int kind) noexcept {
    return kind == 15 || kind == 17 || kind == 19 || (kind >= 22 && kind <= 26);
}
constexpr bool infantry(int kind) noexcept {
    return (kind >= 92 && kind <= 109) || (kind >= 116 && kind <= 128) ||
           kind == 134 || (kind >= 211 && kind <= 213);
}
constexpr bool autonomous(int side, int owner, int kind, int order, int state,
                          std::uint32_t flags, std::uint32_t control) noexcept {
    if (!side || owner != side || !combat_bug(kind)) return false;
    // Keep ordinary idle, acquisition and pursuit actions. Exclude scripted
    // routes, ambushes, explicit follows and incapacitated or suspended AI.
    switch (order) {
        case 0: case 2: case 3: case 4: case 6: case 7: case 8: case 9: case 0xa: case 0xc:
        case 0x11: case 0x17: case 0x25: case 0x2a: // chase to a point or wander
            break;
        default: return false;
    }
    return state != 0xb && state != 0xc && !(flags & 0x80220001u) && !(control & 0xadu);
}

// Keep the last known point briefly, never the object's current position.
// Zero, scripted off values, and the native uninitialized sentinel stay intact.
inline double memory(double seconds) noexcept {
    if (!(seconds > 0.0 && seconds < 1.0e6)) return seconds;
    return seconds + (seconds <= 4.0 ? seconds : 4.0);
}

struct Score {
    double cost;
    std::uint32_t tie;
    bool better_than(const Score& other) const noexcept {
        return cost < other.cost || (cost == other.cost && tie < other.tie);
    }
};

// Spread attackers over near-equivalent contacts while keeping a confirmed
// target through minor movements. No per-entity storage or game RNG.
inline Score score(double squared, int self, int target, int previous) noexcept {
    auto mix = static_cast<std::uint32_t>(self) * 0x9e3779b9u;
    mix ^= static_cast<std::uint32_t>(target) * 0x85ebca6bu;
    mix ^= mix >> 16;
    mix *= 0x7feb352du;
    mix ^= mix >> 15;
    const double bias = 1.0 + static_cast<double>(mix & 255u) * (0.32 / 255.0);
    return {squared * bias * (previous == target ? 0.68 : 1.0), mix};
}

} // namespace fw_enemy::ai
