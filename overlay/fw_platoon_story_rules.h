#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace fw031::platoon_story {

enum class SceneAction { ignore, begin, update, finish };
struct SceneGate {
    const void* owner = nullptr;
    bool active = false;
    SceneAction event(const void* scene, int message) noexcept {
        if (!scene) return SceneAction::ignore;
        if (message == 1) {
            owner = scene;
            active = true;
            return SceneAction::begin;
        }
        if (owner != scene || !active) return SceneAction::ignore;
        if (message == 8) return SceneAction::update;
        if (message == 2 || message == 0xc13) {
            owner = nullptr;
            active = false;
            return SceneAction::finish;
        }
        return SceneAction::ignore;
    }
};

struct Pose {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float radius = 0.0f;
};
struct Layout {
    float forward_x = 0.0f;
    float forward_y = 1.0f;
    float side_x = -1.0f;
    float side_y = 0.0f;
    float center_side = 0.0f;
    float rear = 0.0f;
    float spacing = 0.0f;
};

inline bool valid_pose(const Pose& pose) noexcept {
    return std::isfinite(pose.x) && std::isfinite(pose.y) && std::isfinite(pose.z) &&
           std::isfinite(pose.radius) && std::abs(pose.x) < 1000000.0f &&
           std::abs(pose.y) < 1000000.0f && std::abs(pose.z) < 1000000.0f &&
           pose.radius >= 0.01f && pose.radius <= 50.0f;
}
inline bool make_layout(const Pose* references, std::size_t count, float forward_x,
                        float forward_y, float maximum_extra_radius, Layout& output) noexcept {
    if (!references || count == 0 || count > 21 || !std::isfinite(forward_x) ||
        !std::isfinite(forward_y) || !std::isfinite(maximum_extra_radius) ||
        maximum_extra_radius < 0.01f || maximum_extra_radius > 50.0f) return false;
    const float length_squared = forward_x * forward_x + forward_y * forward_y;
    if (!std::isfinite(length_squared) || length_squared < 0.0001f) return false;
    const float length = std::sqrt(length_squared);
    Layout result;
    result.forward_x = forward_x / length;
    result.forward_y = forward_y / length;
    result.side_x = -result.forward_y;
    result.side_y = result.forward_x;
    float minimum_side = 0.0f;
    float maximum_side = 0.0f;
    float radius = maximum_extra_radius;
    bool away_from_uninitialized_origin = false;
    for (std::size_t i = 0; i < count; ++i) {
        const Pose& pose = references[i];
        if (!valid_pose(pose)) return false;
        // All mission actors are initially constructed at the origin before
        // their scripted sequence applies a pose. Wait for a real pose.
        away_from_uninitialized_origin |= std::abs(pose.x) + std::abs(pose.y) > 0.01f;
        const float side = pose.x * result.side_x + pose.y * result.side_y;
        const float forward = pose.x * result.forward_x + pose.y * result.forward_y;
        if (i == 0) {
            minimum_side = maximum_side = side;
            result.rear = forward;
        } else {
            minimum_side = std::min(minimum_side, side);
            maximum_side = std::max(maximum_side, side);
            result.rear = std::min(result.rear, forward);
        }
        radius = std::max(radius, pose.radius);
    }
    if (!away_from_uninitialized_origin) return false;
    result.center_side = (minimum_side + maximum_side) * 0.5f;
    result.spacing = radius * 2.0f + 0.25f;
    output = result;
    return true;
}

inline bool clear_of(const Pose& position, const Pose* occupied, std::size_t count) noexcept {
    if (!valid_pose(position) || (!occupied && count != 0) || count > 28) return false;
    for (std::size_t i = 0; i < count; ++i) {
        if (!valid_pose(occupied[i])) return false;
        const float x = position.x - occupied[i].x;
        const float y = position.y - occupied[i].y;
        const float minimum = position.radius + occupied[i].radius + 0.10f;
        if (x * x + y * y < minimum * minimum) return false;
    }
    return true;
}

// Trace must resolve terrain with the native engine. The helper supplies no
// authored coordinates or invented height, and publishes output only on success.
template<class Trace>
bool find_place(const Layout& layout, int extra_index, float radius,
                const Pose* occupied, std::size_t occupied_count,
                std::size_t reference_count, Trace&& trace, Pose& output) {
    if (!occupied || reference_count == 0 || reference_count > 21 ||
        occupied_count < reference_count || occupied_count > 28 || extra_index < 0 || extra_index >= 7 ||
        !std::isfinite(radius) || radius < 0.01f || radius > 50.0f ||
        !std::isfinite(layout.spacing) || layout.spacing <= 0.0f) return false;
    for (int attempt = 0; attempt < 24; ++attempt) {
        const float shift = attempt % 3 == 0 ? 0.0f : (attempt % 3 == 1 ? 0.5f : -0.5f);
        const float side = layout.center_side + (static_cast<float>(extra_index) - 3.0f + shift) * layout.spacing;
        const float rear = layout.rear - static_cast<float>(1 + attempt / 3) * layout.spacing;
        Pose desired{layout.side_x * side + layout.forward_x * rear,
                     layout.side_y * side + layout.forward_y * rear, 0.0f, radius};
        std::size_t nearest = 0;
        float distance = -1.0f;
        for (std::size_t i = 0; i < reference_count; ++i) {
            const float x = desired.x - occupied[i].x;
            const float y = desired.y - occupied[i].y;
            const float candidate = x * x + y * y;
            if (distance < 0.0f || candidate < distance) {
                distance = candidate;
                nearest = i;
            }
        }
        desired.z = occupied[nearest].z;
        if (!valid_pose(desired)) return false;
        Pose resolved = desired;
        if (!trace(occupied[nearest], desired, resolved)) continue;
        resolved.radius = radius;
        if (!clear_of(resolved, occupied, occupied_count)) continue;
        output = resolved;
        return true;
    }
    return false;
}

} // namespace fw031::platoon_story
