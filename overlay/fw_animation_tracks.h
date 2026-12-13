#pragma once
#include <cstdint>
#include <cmath>
#if UINTPTR_MAX == UINT32_MAX
#include "heap.h"
#endif

namespace fw_tracks {
using std::uint32_t;
using std::uintptr_t;

// Native SPW type slots, not the number of instances in the mission.
// Keep the allocation extent from the loader, not a length recomputed
// from the animation being sampled. Reset it before each free or reuse.
inline constexpr unsigned type_count = 700;
struct Span {
    uintptr_t begin = 0, end = 0;
    bool contains(const void* ptr, uint32_t count, unsigned stride) const noexcept {
        const auto p = reinterpret_cast<uintptr_t>(ptr);
        return begin && !(p & 3u) && p >= begin && p <= end &&
               count <= (end - p) / stride;
    }
    bool group(const void* groups, uint32_t total, const void* sections,
               uint32_t levels, const void* records, uint32_t bones) const noexcept {
        return reinterpret_cast<uintptr_t>(groups) == begin + 0x44 &&
               contains(groups, total, 0x24) && levels && contains(sections, levels, 0x10) &&
               contains(records, bones, 0x7c);
    }
    // A group contains one (length, keys) pair per part and then its
    // packed keys. Never borrow words belonging to the next group.
    bool track(const void* pairs, uint32_t bones, const void* limit, const void* sections,
               const void* keys, uint32_t count) const noexcept {
        const auto end_of_group = reinterpret_cast<uintptr_t>(limit);
        if (!contains(pairs, bones, 8) || !contains(limit, 0, 1) ||
            end_of_group > reinterpret_cast<uintptr_t>(sections)) return false;
        const Span words{reinterpret_cast<uintptr_t>(pairs) + bones * 8u, end_of_group};
        return words.contains(keys, count, 4);
    }
};
inline Span models[type_count]{};
inline uint32_t rotations = 0, positions = 0;
inline void forget(unsigned id) noexcept {
    if (id < type_count) models[id] = {};
}
inline void clear_models() noexcept {
    for (auto& m : models) m = {};
}
inline void remember(unsigned id, const void* block, uint32_t size) noexcept {
    if (id >= type_count) return;
    const auto p = reinterpret_cast<uintptr_t>(block);
    models[id] = p && size >= 0x44 && p + size > p ? Span{p, p + size} : Span{};
}
inline bool valid_key(uint32_t key) noexcept {
    return (key & 0xffffu) < rotations && (key >> 16) < positions;
}

#if UINTPTR_MAX == UINT32_MAX
// The older POW loader allocates maps and keys separately in SPW_ObjsMem.
// Its records cannot be checked against the packed model's file extent.
inline bool allocation(void* heap, const void* data, uint32_t count, unsigned stride) noexcept {
    const auto* pool = static_cast<const re::heap::Pool*>(heap);
    const auto p = reinterpret_cast<uintptr_t>(data);
    const auto base = reinterpret_cast<uintptr_t>(pool);
    if (!pool || pool->self != pool || (p & 3u) || p < base || p-base < sizeof(re::heap::Pool) ||
        p-base >= pool->total) return false;
    const auto* header = reinterpret_cast<const re::heap::Block*>(p - sizeof(re::heap::Block));
    const auto bytes = header->size & ~3u;
    return header->next == pool && (header->size & 1u) && bytes <= pool->total - (p-base) &&
           count <= bytes / stride;
}
#endif

// The cached index is a hint. Time can rewind during an animation change.
// Select both keys before writing a pose or committing the new cursor.
template<class TimeAt>
inline bool segment(const uint32_t* keys, uint32_t count, float time, uint32_t& current,
                    uint32_t& next, TimeAt at_time) noexcept {
    if (!keys || !count || !std::isfinite(time)) return false;
    const uint32_t last = count - 1;
    auto read = [&](uint32_t i, float& out) {
        if (!valid_key(keys[i])) return false;
        out = at_time(keys[i]);
        return std::isfinite(out);
    };
    float finish;
    if (!read(last, finish)) return false;
    uint32_t i = current < count ? current : 0;
    if (time >= finish || !last) {
        current = next = last;
        return true;
    }
    float start;
    if (!read(i, start)) return false;
    if (time < start && i) {
        i = 0;
        if (!read(i, start)) return false;
    }
    while (i < last) {
        float stop;
        if (!read(i + 1, stop) || stop < start) return false;
        if (time < stop) {
            current = i;
            next = i + 1;
            return true;
        }
        ++i;
        start = stop;
    }
    return false;
}
} // namespace fw_tracks
