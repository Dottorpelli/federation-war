#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#if defined(_WIN32) && !defined(FW_ATTACK_MOVE_FIXTURE)
#include <windows.h>
#endif

namespace fw031::attack_move {

inline bool enabled() noexcept {
#if defined(_WIN32) && !defined(FW_ATTACK_MOVE_FIXTURE)
    static const bool value = GetPrivateProfileIntW(L"Orders", L"AttackMove", 1, L".\\FederationWar\\ui.ini") != 0;
    return value;
#else
    return true;
#endif
}

// The native input callback synchronously creates an order for each selected
// unit. Mark only those orders, never a unit's persistent response setting.
// Keep the association out of engine memory, command flags and save data.
struct Moves {
    struct Entry {
        const void* owner;
        const void* order;
    };
    // 28 selectable members. Native moves replace the previous order.
    std::array<Entry, 64> list{};
    // A negative lookup for unrelated actors should cost one indexed read.
    std::array<std::uint8_t, 256> buckets{};
    static std::size_t bucket(const void* order) noexcept {
        return (reinterpret_cast<std::uintptr_t>(order) >> 3) & 255u;
    }
    std::size_t count = 0;
    bool issuing = false;

    void forget(const void* order) noexcept {
        if (!buckets[bucket(order)]) return;
        for (std::size_t i = 0; i < count; ++i) {
            if (list[i].order != order) continue;
            --buckets[bucket(order)];
            list[i] = list[--count];
            return;
        }
    }

    void queued(const void* owner, const void* order, std::uint32_t kind) noexcept {
        // A pooled address can come back for a different order or owner.
        forget(order);
        if (!issuing || kind != 3 || !owner || !order) return;
        for (std::size_t i = 0; i < count; ++i) {
            if (list[i].owner != owner) continue;
            --buckets[bucket(list[i].order)];
            ++buckets[bucket(order)];
            list[i].order = order;
            return;
        }
        if (count < list.size()) {
            ++buckets[bucket(order)];
            list[count++] = {owner, order};
        }
    }

    bool contains(const void* owner, const void* order) const noexcept {
        if (!buckets[bucket(order)]) return false;
        for (std::size_t i = 0; i < count; ++i)
            if (list[i].owner == owner && list[i].order == order) return true;
        return false;
    }
};

// Commands and unit updates are synchronous on the game thread.
inline Moves moves{};

// Scope the deferred animation to this synchronous response only.
// The normal attack and the explicit stances retain their native timing.
class MarchProbe {
    inline static thread_local const void* current = nullptr;
    const void* previous;
public:
    explicit MarchProbe(const void* unit) noexcept : previous(current) { current = unit; }
    ~MarchProbe() { current = previous; }
    MarchProbe(const MarchProbe&) = delete;
    MarchProbe& operator=(const MarchProbe&) = delete;
    static bool active(const void* unit) noexcept { return unit && current == unit; }
};

class Scope {
    bool previous;
public:
    explicit Scope(bool ordinary = true) noexcept : previous(moves.issuing) {
        moves.issuing = ordinary && enabled();
    }
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;
    ~Scope() { moves.issuing = previous; }
};

}  // namespace fw031::attack_move
