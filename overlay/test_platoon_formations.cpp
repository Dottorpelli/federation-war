#include "fw_platoon_formation_rules.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <string>

namespace {
int checks = 0;
void check(bool value, int line, const char* expression) {
    ++checks;
    if (!value) {
        std::fprintf(stderr, "Formation check failed at %d: %s\n", line, expression);
        std::exit(1);
    }
}
}
#define CHECK(expression) check((expression), __LINE__, #expression)

int main() {
    using namespace fw031::platoon_formations;
    constexpr std::array<const char*, 9> names{{
        "Launch_V", "TPL_ArrowHead", "TPL_SingleFile", "TPL_ExtendedLine",
        "TPL_Spearhead", "TPL_TwinFile", "TPL_Circle", "TPL_SemiCircle", "TPL_Scatter"
    }};
    // Synthetic fixtures contain no positions from the commercial asset.
    for (const char* name : names) {
        Expanded input{};
        const Shape shape = shape_for(name);
        for (int i = 0; i < native_template_count; ++i) {
            auto& record = input[static_cast<std::size_t>(i)];
            record.orientation[1] = 1.0f;
            record.actor_id = static_cast<std::uint32_t>(i + 123);
            record.actor_pointer = static_cast<std::uint32_t>(i + 456);
            record.offset[2] = 3.5f;
            if (shape == Shape::single) {
                record.offset[0] = 9.0f;
                record.offset[1] = static_cast<float>(i) * -2.0f;
            } else if (shape == Shape::paired || shape == Shape::semicircle) {
                record.offset[0] = static_cast<float>(i / 2 + 1) * (i % 2 ? 3.0f : -3.0f);
                record.offset[1] = static_cast<float>(i / 2) * -2.5f;
            } else if (shape == Shape::circle) {
                const float angle = 6.28318530718f * static_cast<float>(i) / 21.0f;
                record.offset[0] = 11.0f * std::cos(angle);
                record.offset[1] = 11.0f * std::sin(angle);
                record.orientation[0] = std::cos(angle);
                record.orientation[1] = std::sin(angle);
            } else {
                record.offset[0] = static_cast<float>(i % 6) * 2.0f;
                record.offset[1] = static_cast<float>(i / 6) * 2.5f;
            }
        }
        if (shape == Shape::circle || shape == Shape::semicircle) {
            input[21].offset[0] = 0.0f;
            input[21].offset[1] = 0.0f;
        }
        const Expanded before = input;
        Expanded output{};
        CHECK(expand_template(name, 22, 22, input.data(), 1, output));
        CHECK(std::memcmp(input.data(), before.data(), sizeof(input)) == 0);
        CHECK(std::memcmp(output.data(), input.data(), 22u * sizeof(Record)) == 0);
        float minimum = std::numeric_limits<float>::max();
        for (int i = 0; i < 22; ++i)
            for (int j = 0; j < i; ++j)
                minimum = std::min(minimum, distance_squared(input[static_cast<std::size_t>(i)],
                                                           input[static_cast<std::size_t>(j)]));
        for (int i = 22; i < capacity; ++i) {
            const auto& record = output[static_cast<std::size_t>(i)];
            CHECK(record.actor_id == std::numeric_limits<std::uint32_t>::max());
            CHECK(record.actor_pointer == 0);
            CHECK(record.offset[2] == 3.5f);
            for (float value : record.offset) CHECK(std::isfinite(value));
            for (int j = 0; j < i; ++j)
                CHECK(distance_squared(record, output[static_cast<std::size_t>(j)]) >= minimum * 0.81f);
            if (shape == Shape::circle) {
                int nearest = 0;
                for (int j = 1; j < 22; ++j)
                    if (distance_squared(record, input[static_cast<std::size_t>(j)]) <
                        distance_squared(record, input[static_cast<std::size_t>(nearest)])) nearest = j;
                CHECK(std::memcmp(record.orientation, input[static_cast<std::size_t>(nearest)].orientation,
                                  sizeof(record.orientation)) == 0);
            }
        }
        Expanded repeat{};
        CHECK(expand_template(name, 22, 22, input.data(), 1, repeat));
        CHECK(std::memcmp(repeat.data(), output.data(), sizeof(output)) == 0);
        std::string lower = name;
        for (char& c : lower) c = ascii_lower(c);
        CHECK(expand_template(lower, 22, 22, input.data(), 1, repeat));
        CHECK(std::memcmp(repeat.data(), output.data(), sizeof(output)) == 0);
        if (shape == Shape::single) {
            CHECK(output[27].offset[0] == input[21].offset[0]);
            CHECK(output[27].offset[1] == input[21].offset[1] - 12.0f);
        }

        Expanded sentinel{};
        std::memset(sentinel.data(), 0xa5, sizeof(sentinel));
        const Expanded untouched = sentinel;
        for (int count = 0; count <= 64; ++count) {
            if (count == 22) continue;
            CHECK(!expand_template(name, count, count, input.data(), 1, sentinel));
            CHECK(std::memcmp(sentinel.data(), untouched.data(), sizeof(sentinel)) == 0);
        }
        for (int tag : {-1, 0, 2, 3}) CHECK(!expand_template(name, 22, 22, input.data(), tag, sentinel));
        CHECK(!expand_template(name, 22, 40, input.data(), 1, sentinel));
        CHECK(!expand_template("custom", 22, 22, input.data(), 1, sentinel));
        CHECK(!expand_template(name, 22, 22, nullptr, 1, sentinel));
        input[4].offset[0] = std::numeric_limits<float>::quiet_NaN();
        CHECK(!expand_template(name, 22, 22, input.data(), 1, sentinel));
        input = before;
        input[4].orientation[0] = std::numeric_limits<float>::infinity();
        CHECK(!expand_template(name, 22, 22, input.data(), 1, sentinel));
        input = before;
        input[4] = input[3];
        CHECK(!expand_template(name, 22, 22, input.data(), 1, sentinel));
        CHECK(std::memcmp(sentinel.data(), untouched.data(), sizeof(sentinel)) == 0);
    }

    // Every launch ID fits after the old native object. Control fields +d0..f0
    // are canaries, and corrupt counts cannot read beyond the 28-ID tail.
    std::array<std::uint8_t, launch_allocation_size + 32> state{};
    state.fill(0xa5);
    const std::uint32_t full = capacity;
    std::memcpy(state.data() + 0x6c, &full, 4);
    for (std::uint32_t i = 0; i < full; ++i) {
        const std::uint32_t id = 1000u + i;
        std::memcpy(state.data() + launch_table_offset + i * 4u, &id, 4);
    }
    for (std::uint32_t i = 0; i < full; ++i) CHECK(launch_contains(state.data(), 1000u + i));
    CHECK(!launch_contains(state.data(), 999u) && !launch_contains(state.data(), 1028u));
    CHECK(!launch_contains(nullptr, 1000u));
    for (std::size_t byte = 0; byte < state.size(); ++byte) {
        const bool count_field = byte >= 0x6cu && byte < 0x70u;
        const bool table_field = byte >= static_cast<std::size_t>(launch_table_offset) &&
                                 byte < static_cast<std::size_t>(launch_allocation_size);
        if (!count_field && !table_field) CHECK(state[byte] == 0xa5);
    }
    const std::uint32_t empty = 0;
    std::memcpy(state.data() + 0x6c, &empty, 4);
    CHECK(!launch_contains(state.data(), 1000u));
    const std::uint32_t corrupt = std::numeric_limits<std::uint32_t>::max();
    std::memcpy(state.data() + 0x6c, &corrupt, 4);
    CHECK(!launch_contains(state.data(), 0xa5a5a5a5u));
    CHECK(launch_contains(state.data(), 1027u));

    std::printf("Platoon formations: PASS (%d checks; 9 synthetic shapes, immutable native prefix, 28-ID launch tail)\n", checks);
}
