// Actual corrected spawn_pos_random_439940 and its native vector helpers.
// Win32 uses the original byte offsets/pointer width. On 64-bit hosts only the
// pointer fields use separate fixture storage; this is not x86 ABI validation.
// Every test below executes only the corrected production function.
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <type_traits>
#if UINTPTR_MAX > UINT32_MAX
#include <map>
#endif

#ifndef _MSC_VER
#define __cdecl
#endif

namespace {
using std::uint8_t;
using std::uint32_t;
using Vec = std::array<float, 3>;
int spawn_checks = 0;
int spawn_failures = 0;
void check(bool value, int line) {
    ++spawn_checks;
    if (!value) {
        ++spawn_failures;
        std::fprintf(stderr, "Crowd spawn check failed at line %d\n", line);
    }
}
#define CHECK(value) check((value), __LINE__)

struct alignas(8) NativeBlock { std::array<uint8_t, 0x100> bytes{}; };
#if UINTPTR_MAX > UINT32_MAX
struct alignas(8) PointerCell { std::array<uint8_t, 8> bytes{}; };
std::map<std::uintptr_t, PointerCell> spawn_pointer_fields;
#endif
template<class T = int> T& at(void* value, int offset) {
#if UINTPTR_MAX > UINT32_MAX
    if constexpr (std::is_pointer_v<T>) {
        const auto key = reinterpret_cast<std::uintptr_t>(value) + static_cast<unsigned>(offset);
        return *reinterpret_cast<T*>(spawn_pointer_fields[key].bytes.data());
    }
#endif
    return *reinterpret_cast<T*>(static_cast<uint8_t*>(value) + offset);
}

uint32_t bits(float value) { return std::bit_cast<uint32_t>(value); }
bool same_vec(const Vec& a, const Vec& b) {
    for (std::size_t i = 0; i < a.size(); ++i)
        if (bits(a[i]) != bits(b[i])) return false;
    return true;
}
Vec vector_at(const void* value) {
    Vec out{};
    std::memcpy(out.data(), value, sizeof out);
    return out;
}
bool near(float a, float b) {
    return std::fabs(a - b) <= 0.00002f * (1.0f + std::fabs(b));
}

// Native float constants: distance 10 + rand * (1/32767) * 5, spread pi or .5.
const float g_float_55c4ac = 0.0000305185095f;
const float g_float_55c344 = 5.0f;
const float g_float_55c3ec = 10.0f;
const float g_float_one = 1.0f;
int spawn_rng_calls = 0;
std::array<int, 2> spawn_random{};
int __cdecl crt_rand_54e0bf() {
    CHECK(spawn_rng_calls >= 0 && spawn_rng_calls < 2);
    if (spawn_rng_calls >= 2) return 0;
    return spawn_random[static_cast<std::size_t>(spawn_rng_calls++)];
}
int spawn_cos_calls = 0;
int spawn_sin_calls = 0;
std::array<float, 2> spawn_cos_angles{};
std::array<float, 2> spawn_sin_angles{};
float __cdecl fpu_cos(float value) {
    CHECK(spawn_cos_calls < 2);
    if (spawn_cos_calls < 2) spawn_cos_angles[static_cast<std::size_t>(spawn_cos_calls)] = value;
    ++spawn_cos_calls;
    return static_cast<float>(std::cos(static_cast<double>(value)));
}
float __cdecl fpu_sin(float value) {
    CHECK(spawn_sin_calls < 2);
    if (spawn_sin_calls < 2) spawn_sin_angles[static_cast<std::size_t>(spawn_sin_calls)] = value;
    ++spawn_sin_calls;
    return static_cast<float>(std::sin(static_cast<double>(value)));
}
int spawn_dispatch_calls = 0;
int __cdecl input_dispatch(int target, int message, int a, int b) {
    ++spawn_dispatch_calls;
    CHECK(target == 0x1234);
    CHECK(message == 0x21 && a == 0 && b == 0);
    return 17;
}

NativeBlock spawn_world;
void* g_node_5d20fc = spawn_world.bytes.data();
int spawn_collision_calls = 0;
int spawn_expected_ground = 0;
Vec spawn_received_base{};
Vec spawn_received_target{};
Vec spawn_received_direction{};
Vec spawn_collision_reply{};
void* spawn_expected_output = nullptr;
int spawn_collision_return = 0;
int __cdecl fn_49fc60(void* world, int ground, int collision_class, int height,
                      const void* base, const void* target, const void* direction,
                      void* out, void* secondary, int* slot, int flags) {
    ++spawn_collision_calls;
    CHECK(world == g_node_5d20fc);
    CHECK(ground == spawn_expected_ground && ground != 0);
    CHECK(collision_class == 0x77 && height == 17);
    CHECK(out == spawn_expected_output && flags == 3);
    CHECK(*slot == 0);
    const auto* scratch = static_cast<const int*>(secondary);
    CHECK(scratch[0] == 0 && scratch[1] == 0 && scratch[2] == 0);
    spawn_received_base = vector_at(base);
    spawn_received_target = vector_at(target);
    spawn_received_direction = vector_at(direction);
    std::memcpy(out, spawn_collision_reply.data(), sizeof spawn_collision_reply);
    static_cast<int*>(secondary)[0] = 4;
    static_cast<int*>(secondary)[1] = 5;
    static_cast<int*>(secondary)[2] = 6;
    *slot = 9;
    return spawn_collision_return;
}

#include "fw_crowd_spawn_extract.h"

struct Output {
    uint32_t before = 0x12345678u;
    Vec value{};
    uint32_t after = 0xfedcba98u;
};
static_assert(sizeof(Vec) == 12 && offsetof(Output, value) == 4 && offsetof(Output, after) == 16);

void run_position(int mode, int ground, bool tanker, int random_distance, int random_angle,
                  uint32_t z_bits, int collision_result) {
#if UINTPTR_MAX > UINT32_MAX
    spawn_pointer_fields.clear();
#endif
    NativeBlock hive, parent, created, body;
    void* h = hive.bytes.data();
    void* unit = parent.bytes.data();
    void* e = created.bytes.data();
    at<void*>(h, 0) = unit;
    at(h, 0x10) = mode;
    at<uint32_t>(h, 0x18) = tanker ? 0x4000u : 0u;
    at<float>(h, 0x58) = 0.6f;
    at<float>(h, 0x5c) = -0.8f;
    const Vec unit_base{101.25f, -23.5f, 4.25f};
    const Vec marker_base{-41.75f, 65.5f, 9.0f};
    std::memcpy(static_cast<uint8_t*>(unit) + 0x20, unit_base.data(), sizeof unit_base);
    std::memcpy(static_cast<uint8_t*>(h) + 0x64, marker_base.data(), sizeof marker_base);
    void* const chosen_z = mode == 2 ? static_cast<uint8_t*>(h) + 0x6c
                                     : static_cast<uint8_t*>(unit) + 0x28;
    std::memcpy(chosen_z, &z_bits, sizeof z_bits);
    at(h, 0x70) = ground;
    at<void*>(e, 0xc4) = body.bytes.data();
    at(e, 0xc8) = 0x1234;
    at(body.bytes.data(), 0x10) = 0x77;
    const auto hive_before = hive.bytes;
    const auto parent_before = parent.bytes;
    const auto created_before = created.bytes;
    const auto body_before = body.bytes;
    const Vec expected_base = vector_at(mode == 2 ? static_cast<uint8_t*>(h) + 0x64
                                                 : static_cast<uint8_t*>(unit) + 0x20);

    spawn_rng_calls = spawn_cos_calls = spawn_sin_calls = 0;
    spawn_dispatch_calls = spawn_collision_calls = 0;
    spawn_cos_angles.fill(0);
    spawn_sin_angles.fill(0);
    spawn_random = {random_distance, random_angle};
    spawn_expected_ground = ground;
    spawn_collision_return = collision_result;
    spawn_collision_reply = {83.125f, -14.5f, std::bit_cast<float>(z_bits)};
    Output output;
    output.value = {-999.0f, -998.0f, -997.0f};
    spawn_expected_output = output.value.data();

    spawn_pos_random_439940(h, e, output.value.data());
    spawn_expected_output = nullptr;

    CHECK(spawn_rng_calls == 2);
    CHECK(spawn_cos_calls == 2 && spawn_sin_calls == 2);
    CHECK(spawn_dispatch_calls == 1);
    CHECK(spawn_collision_calls == (ground ? 1 : 0));
    CHECK(output.before == 0x12345678u && output.after == 0xfedcba98u);
    CHECK(hive.bytes == hive_before && parent.bytes == parent_before);
    CHECK(created.bytes == created_before && body.bytes == body_before);
    CHECK(at<void*>(h, 0) == unit && at<void*>(e, 0xc4) == body.bytes.data());

    const float spread = mode == 1 ? 0.5f : std::bit_cast<float>(0x40490fdbu);
    const float angle = static_cast<float>((static_cast<double>(random_angle) * g_float_55c4ac * 2.0 - 1.0)
                                           * static_cast<double>(spread));
    for (std::size_t i = 0; i < 2; ++i) {
        CHECK(bits(spawn_cos_angles[i]) == bits(angle));
        CHECK(bits(spawn_sin_angles[i]) == bits(angle));
    }
    if (!ground) {
        CHECK(same_vec(output.value, expected_base));
        return;
    }
    CHECK(same_vec(output.value, spawn_collision_reply));
    CHECK(same_vec(spawn_received_base, expected_base));
    CHECK(bits(spawn_received_target[2]) == z_bits);
    CHECK(bits(spawn_received_direction[2]) == 0u);
    const double cosine = static_cast<float>(std::cos(static_cast<double>(angle)));
    const double sine = static_cast<float>(std::sin(static_cast<double>(angle)));
    const float dx = static_cast<float>(cosine * 0.6f - sine * -0.8f);
    const float dy = static_cast<float>(sine * 0.6f + cosine * -0.8f);
    float distance = static_cast<float>(10.0 + static_cast<double>(random_distance) * g_float_55c4ac * 5.0);
    if (tanker) distance = distance + distance;
    CHECK(near(spawn_received_direction[0], dx));
    CHECK(near(spawn_received_direction[1], dy));
    CHECK(near(spawn_received_target[0], expected_base[0] + distance * dx));
    CHECK(near(spawn_received_target[1], expected_base[1] + distance * dy));
}

} // namespace

int main() {
    // Check bit preservation across the upstream scalar assignment, including
    // both signs of zero, finite extremes and quiet NaN payloads.
    const std::array<uint32_t, 8> heights{
        0u, 0x80000000u, 0x42c80000u, 0xc1200000u, 0x7f7fffffu, 0xff7fffffu, 0x7fc12345u, 0xffc54321u
    };
    for (int mode : {0, 1, 2}) for (int ground : {0, 71}) for (bool tanker : {false, true})
        for (const auto& random : {std::array<int, 2>{0, 0}, std::array<int, 2>{32767, 32767},
                                  std::array<int, 2>{12345, 16384}})
            for (uint32_t height : heights)
                for (int result : {0, 1})
                    run_position(mode, ground, tanker, random[0], random[1], height, result);
    // Repeated production position calculations, not a claim of game/AI stress.
    for (int i = 0; i < 4096; ++i)
        run_position(i % 3, (i & 1) ? 71 : 0, i % 5 == 0,
                     (i * 73) % 32768, (i * 157) % 32768,
                     heights[static_cast<std::size_t>(i) % heights.size()], i & 1);
#if UINTPTR_MAX == UINT32_MAX
    const char* mode = "Win32 native offsets and corrected production function";
#else
    const char* mode = "corrected production function; portable pointer fixture, not Win32 ABI";
#endif
    std::printf("FW crowd spawn: %d checks, %d failures (%s).\n", spawn_checks, spawn_failures, mode);
    return spawn_failures ? 1 : 0;
}
