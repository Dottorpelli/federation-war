#if !defined(_MSC_VER) || !defined(_M_IX86)
#error This test must execute the real native x87 callback on Windows x86.
#endif

#include <array>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using std::uint8_t;
using std::uint32_t;

namespace {
int checks = 0;
int failures = 0;
void check(bool good, const char* expression, int line) {
    ++checks;
    if (!good) {
        ++failures;
        std::fprintf(stderr, "line %d: %s\n", line, expression);
    }
}
#define CHECK(expression) check((expression), #expression, __LINE__)
uint32_t native_filter_enabled = 0;
uint32_t native_filter_mask = 0;
std::vector<std::string> log_lines;
template<class T> T& at(void* p, std::size_t offset) {
    return *reinterpret_cast<T*>(static_cast<uint8_t*>(p) + offset);
}
struct alignas(4) Object { std::array<uint8_t, 0x17c> bytes{}; };
static_assert(sizeof(Object) == 0x17c && alignof(Object) == 4,
              "Fixture records retain the native x86 unit size and alignment");
struct Context {
    void* unused;
    void** output;
    const uint32_t* capacity;
    uint32_t count;
};
static_assert(sizeof(void*) == 4 && sizeof(Context) == 16);
using Collector = int (__cdecl*)(void*, void*, void*);
void* sentinel() { return reinterpret_cast<void*>(static_cast<std::uintptr_t>(0x6a7b8c90u)); }
void initialize(Object& query, Object& candidate, float separation = 1.0f) {
    query = Object{};
    candidate = Object{};
    at<float>(query.bytes.data(), 0x88) = 1.0f;
    at<uint32_t>(query.bytes.data(), 0x14) = 0x20;
    at<float>(candidate.bytes.data(), 0xa4) = 1.0f;
    at<float>(candidate.bytes.data(), 0x20) = separation;
    at<uint32_t>(candidate.bytes.data(), 0x40) = 0x100;
    native_filter_enabled = 0;
    native_filter_mask = 0;
}
}

namespace re {
void log(const char* format, ...) {
    char buffer[256]{};
    va_list arguments;
    va_start(arguments, format);
    std::vsnprintf(buffer, sizeof buffer, format, arguments);
    va_end(arguments);
    log_lines.emplace_back(buffer);
}
}

#include "fw_crowd_neighbour_extract.h"

namespace {
void saturating_query(Collector collect, uint32_t capacity, uint32_t initial,
                      bool expect_old_overwrite) {
    Object query{}, candidate{};
    initialize(query, candidate);
    const uint32_t storage = capacity > initial ? capacity : initial;
    std::vector<void*> output(static_cast<std::size_t>(storage) + 2, sentinel());
    Context context{nullptr, output.data(), &capacity, initial};
    for (unsigned attempt = 0; attempt < 110; ++attempt) {
        CHECK(collect(query.bytes.data(), candidate.bytes.data(), &context) == 1);
    }
    const uint32_t expected_count = initial > capacity ? initial : capacity;
    CHECK(context.count == expected_count);
    CHECK(at<uint32_t>(candidate.bytes.data(), 0x40) == 0x120);
    if (initial <= capacity) {
        for (uint32_t index = 0; index < initial; ++index) CHECK(output[index] == sentinel());
        for (uint32_t index = initial; index < capacity; ++index)
            CHECK(output[index] == candidate.bytes.data());
    }
    // The pinned predecessor repeatedly writes output[capacity]. The fixture
    // provides that extra cell deliberately, so reproducing it is bounded.
    CHECK(output[storage] == (expect_old_overwrite ? candidate.bytes.data() : sentinel()));
    CHECK(output[static_cast<std::size_t>(storage) + 1] == sentinel());
}

void original_predicates() {
    const uint32_t capacity = 4;
    for (const float distance : {0.0f, 1.0f, 1.999f, 2.0f, 2.001f, 5.0f}) {
        for (const uint32_t enabled : {0u, 1u}) {
            for (const uint32_t candidate_mask : {0u, 1u, 2u, 3u}) {
                Object query_a{}, query_b{}, candidate_a{}, candidate_b{};
                initialize(query_a, candidate_a, distance);
                initialize(query_b, candidate_b, distance);
                native_filter_enabled = enabled;
                native_filter_mask = 2;
                at<uint32_t>(candidate_a.bytes.data(), 0x14) = candidate_mask;
                at<uint32_t>(candidate_b.bytes.data(), 0x14) = candidate_mask;
                std::array<void*, 5> a{}, b{};
                a.fill(sentinel()); b.fill(sentinel());
                Context ca{nullptr, a.data(), &capacity, 0};
                Context cb{nullptr, b.data(), &capacity, 0};
                CHECK(native_collect_current(query_a.bytes.data(), candidate_a.bytes.data(), &ca) == 1);
                CHECK(native_collect_legacy(query_b.bytes.data(), candidate_b.bytes.data(), &cb) == 1);
                const bool accepted = distance < 2.0f && (!enabled || !(candidate_mask & 2u));
                CHECK(ca.count == (accepted ? 1u : 0u));
                CHECK(ca.count == cb.count);
                CHECK(at<uint32_t>(candidate_a.bytes.data(), 0x40) ==
                      at<uint32_t>(candidate_b.bytes.data(), 0x40));
                CHECK(a[0] == (accepted ? candidate_a.bytes.data() : sentinel()));
                CHECK(b[0] == (accepted ? candidate_b.bytes.data() : sentinel()));
                CHECK(a[1] == sentinel() && b[1] == sentinel());
            }
        }
    }
}

void packed_arena() {
    // Same 2000 * 100 pointer capacity and packing rule as the unit manager.
    // Each query receives valid live fixture objects; no proprietary assets.
    constexpr uint32_t query_count = 2000;
    constexpr uint32_t per_query = 100;
    constexpr uint32_t arena_capacity = query_count * per_query;
    std::vector<void*> arena(static_cast<std::size_t>(arena_capacity) + 1, sentinel());
    Object query{};
    std::array<Object, 103> candidates{};
    for (auto& candidate : candidates) initialize(query, candidate);
    uint32_t cursor = 0;
    for (uint32_t index = 0; index < query_count; ++index) {
        Context context{nullptr, arena.data() + cursor, &per_query, 0};
        for (auto& candidate : candidates)
            CHECK(native_collect_current(query.bytes.data(), candidate.bytes.data(), &context) == 1);
        CHECK(context.count == per_query);
        for (uint32_t offset = 0; offset < per_query; ++offset)
            CHECK(arena[cursor + offset] == candidates[offset].bytes.data());
        cursor += context.count;
        CHECK(arena[cursor] == sentinel());
    }
    CHECK(cursor == arena_capacity);
    CHECK(arena.back() == sentinel());
    for (const auto& candidate : candidates)
        CHECK(*reinterpret_cast<const uint32_t*>(candidate.bytes.data() + 0x40) == 0x120);
}

void packed_variable_lengths() {
    std::array<void*, 103> arena{};
    arena.fill(sentinel());
    Object query{}, candidate{};
    initialize(query, candidate);
    uint32_t cursor = 0;
    for (const uint32_t accepted : {0u, 1u, 7u, 25u, 67u}) {
        const uint32_t remaining = 100 - cursor;
        Context context{nullptr, arena.data() + cursor, &remaining, 0};
        for (uint32_t i = 0; i < accepted; ++i)
            CHECK(native_collect_current(query.bytes.data(), candidate.bytes.data(), &context) == 1);
        CHECK(context.count == accepted);
        cursor += context.count;
        CHECK(arena[cursor] == sentinel());
    }
    CHECK(cursor == 100);
    const uint32_t zero = 0;
    Context exhausted{nullptr, arena.data() + cursor, &zero, 0};
    CHECK(native_collect_current(query.bytes.data(), candidate.bytes.data(), &exhausted) == 1);
    CHECK(exhausted.count == 0 && arena[100] == sentinel());
}
}

int main() {
    original_predicates();
    for (const uint32_t capacity : {0u, 1u, 99u, 100u}) {
        saturating_query(&native_collect_legacy, capacity, 0, true);
        saturating_query(&native_collect_current, capacity, 0, false);
        saturating_query(&native_collect_current, capacity, capacity, false);
        saturating_query(&native_collect_current, capacity, capacity + 1, false);
    }
    packed_arena();
    packed_variable_lengths();
    CHECK(!log_lines.empty());
    for (const auto& line : log_lines)
        CHECK(line.find("FW CROWD: neighbour-list-full") == 0);
    std::printf("Crowd neighbour native x86: %d checks, %d failures; legacy overwrite reproduced in guarded fixtures.\n",
                checks, failures);
    return failures ? 1 : 0;
}
