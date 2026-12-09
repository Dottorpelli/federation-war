#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string_view>

namespace fw031::platoon_formations {

inline constexpr int native_template_count = 22;
inline constexpr int capacity = 28;
inline constexpr int launch_table_offset = 0xf4;
inline constexpr int launch_allocation_size = launch_table_offset + capacity * 4;
static_assert(launch_allocation_size == 0x164);

// The engine's file parser builds 0x20-byte records, including two 32-bit
// actor fields. Keep this layout identical in 32- and 64-bit portable tests.
struct Record {
    float orientation[3];
    float offset[3];
    std::uint32_t actor_id;
    std::uint32_t actor_pointer;
};
static_assert(sizeof(Record) == 0x20);
static_assert(offsetof(Record, offset) == 0x0c);
static_assert(offsetof(Record, actor_id) == 0x18);

using Expanded = std::array<Record, static_cast<std::size_t>(capacity)>;

constexpr char ascii_lower(char c) noexcept {
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c + ('a' - 'A')) : c;
}
constexpr bool same_name(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i)
        if (ascii_lower(a[i]) != ascii_lower(b[i])) return false;
    return true;
}
enum class Shape { unknown, rows, single, paired, semicircle, circle };
constexpr Shape shape_for(std::string_view name) noexcept {
    if (same_name(name, "Launch_V") || same_name(name, "TPL_Spearhead") ||
        same_name(name, "TPL_Scatter")) return Shape::rows;
    if (same_name(name, "TPL_SingleFile")) return Shape::single;
    if (same_name(name, "TPL_ArrowHead") || same_name(name, "TPL_ExtendedLine") ||
        same_name(name, "TPL_TwinFile")) return Shape::paired;
    if (same_name(name, "TPL_SemiCircle")) return Shape::semicircle;
    if (same_name(name, "TPL_Circle")) return Shape::circle;
    return Shape::unknown;
}

inline float distance_squared(const Record& a, const Record& b) noexcept {
    const float x = a.offset[0] - b.offset[0];
    const float y = a.offset[1] - b.offset[1];
    return x * x + y * y;
}

// Append six places to the locally installed native templates. The original
// 22 records (positions, directions and opaque actor fields) remain byte exact.
// Names or record counts belonging to custom formations are left untouched.
// This only supplies data to the existing native formation/path algorithms.
inline bool expand_template(std::string_view name, int count, int allocated,
                            const void* source, int tag, Expanded& destination) noexcept {
    const Shape shape = shape_for(name);
    if (!source || tag != 1 || count != native_template_count || allocated != count ||
        shape == Shape::unknown) return false;

    Expanded result{};
    std::memcpy(result.data(), source, static_cast<std::size_t>(count) * sizeof(Record));
    float min_x = result[0].offset[0];
    float max_x = min_x;
    float min_y = result[0].offset[1];
    float nearest_squared = std::numeric_limits<float>::max();
    for (int i = 0; i < count; ++i) {
        const auto& record = result[static_cast<std::size_t>(i)];
        for (int axis = 0; axis < 3; ++axis) {
            if (!std::isfinite(record.offset[axis]) || std::abs(record.offset[axis]) > 100000.0f ||
                !std::isfinite(record.orientation[axis]) || std::abs(record.orientation[axis]) > 100.0f)
                return false;
        }
        min_x = std::min(min_x, record.offset[0]);
        max_x = std::max(max_x, record.offset[0]);
        min_y = std::min(min_y, record.offset[1]);
        for (int j = 0; j < i; ++j)
            nearest_squared = std::min(nearest_squared,
                distance_squared(record, result[static_cast<std::size_t>(j)]));
    }
    if (!std::isfinite(nearest_squared) || nearest_squared < 0.0001f) return false;
    const float spacing = std::sqrt(nearest_squared);
    const float center_x = (min_x + max_x) * 0.5f;

    float circle_radius = 0.0f;
    if (shape == Shape::circle) {
        for (int i = 0; i < count - 1; ++i)
            circle_radius = std::max(circle_radius,
                std::sqrt(distance_squared(result[static_cast<std::size_t>(i)], result[21])));
        circle_radius += spacing;
    }

    for (int added = 0; added < capacity - count; ++added) {
        const std::size_t index = static_cast<std::size_t>(count + added);
        Record record = result[0];
        record.actor_id = std::numeric_limits<std::uint32_t>::max();
        record.actor_pointer = 0;
        if (shape == Shape::single || shape == Shape::paired || shape == Shape::semicircle) {
            const int stride = shape == Shape::single ? 1 : 2;
            const int tail = shape == Shape::semicircle ? count - 1 : count;
            const int branch = added % stride;
            const int last = tail - stride + branch;
            const int previous = last - stride;
            const float factor = static_cast<float>(added / stride + 1);
            for (int axis = 0; axis < 3; ++axis) {
                record.offset[axis] = result[static_cast<std::size_t>(last)].offset[axis] + factor *
                    (result[static_cast<std::size_t>(last)].offset[axis] -
                     result[static_cast<std::size_t>(previous)].offset[axis]);
                record.orientation[axis] = result[static_cast<std::size_t>(last)].orientation[axis];
            }
        } else if (shape == Shape::circle) {
            constexpr float pi = 3.14159265358979323846f;
            const float angle = 2.0f * pi * static_cast<float>(added) / 6.0f;
            record.offset[0] = result[21].offset[0] + circle_radius * std::cos(angle);
            record.offset[1] = result[21].offset[1] + circle_radius * std::sin(angle);
            record.offset[2] = result[21].offset[2];
        } else {
            record.offset[0] = center_x + (static_cast<float>(added) - 2.5f) * spacing;
            record.offset[1] = min_y - spacing;
        }

        // A modified template may not retain its native tail pattern. Keep a
        // safe extra row available, still derived only from its local spacing.
        bool separated = true;
        for (std::size_t previous = 0; previous < index; ++previous)
            if (distance_squared(record, result[previous]) < nearest_squared * 0.81f)
                separated = false;
        if (!separated) {
            record = result[0];
            record.actor_id = std::numeric_limits<std::uint32_t>::max();
            record.actor_pointer = 0;
            record.offset[0] = center_x + (static_cast<float>(added) - 2.5f) * spacing;
            record.offset[1] = min_y - spacing * 2.0f;
            for (std::size_t previous = 0; previous < index; ++previous)
                if (distance_squared(record, result[previous]) < nearest_squared * 0.81f)
                    return false;
        }
        for (int axis = 0; axis < 3; ++axis)
            if (!std::isfinite(record.offset[axis]) || std::abs(record.offset[axis]) > 200000.0f)
                return false;
        // Circle and scatter templates intentionally face different ways.
        // Reuse the nearest native place's direction rather than imposing the
        // leader's facing on every added position.
        if (shape == Shape::circle || shape == Shape::rows || !separated) {
            int nearest = 0;
            float distance = distance_squared(record, result[0]);
            for (int previous = 1; previous < count; ++previous) {
                const float candidate = distance_squared(record, result[static_cast<std::size_t>(previous)]);
                if (candidate < distance) {
                    distance = candidate;
                    nearest = previous;
                }
            }
            for (int axis = 0; axis < 3; ++axis)
                record.orientation[axis] = result[static_cast<std::size_t>(nearest)].orientation[axis];
        }
        result[index] = record;
    }
    destination = result;
    return true;
}

inline bool launch_contains(const void* state, std::uint32_t id) noexcept {
    if (!state) return false;
    const auto* const bytes = static_cast<const std::uint8_t*>(state);
    std::uint32_t count = 0;
    std::memcpy(&count, bytes + 0x6c, sizeof(count));
    count = std::min(count, static_cast<std::uint32_t>(capacity));
    for (std::uint32_t i = 0; i < count; ++i) {
        std::uint32_t value = 0;
        std::memcpy(&value, bytes + launch_table_offset + i * 4u, sizeof(value));
        if (value == id) return true;
    }
    return false;
}

} // namespace fw031::platoon_formations
