#pragma once

#include "fw_platoon_layout.h"
#include "fw_platoon_story_rules.h"
#include "re.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace fw031::platoon_story {

template<class T> inline T& field(void* pointer, int offset) noexcept {
    return *reinterpret_cast<T*>(static_cast<std::uint8_t*>(pointer) + offset);
}
inline auto* const current_platoon = re::orig<void* __cdecl()>(0x4f0290);
inline auto* const actor_by_id = re::orig<void* __cdecl(int)>(0x49ad60);
inline auto* const dispatch = re::orig<int __cdecl(int, int, int, int)>(0x5381c0);
inline auto* const world = re::orig<int __cdecl()>(0x4f0080);
inline auto* const trace_native = re::orig<int __cdecl(int, int, const float*, float,
                                                     const float*, float*)>(0x4a0350);
inline auto* const ground_native = re::orig<void __cdecl(float*)>(0x4fc030);
inline auto* const state_index = re::orig<int __cdecl(const char*)>(0x427880);
inline auto* const animation_index = re::orig<int __cdecl(const char*)>(0x427990);

struct SceneState {
    SceneGate gate;
    std::array<int, 7> frozen_ids{};
    int idle_state = -1;
    int idle_animation = -1;
};
inline SceneState& scene_state() noexcept { static SceneState state; return state; }

inline void* living_actor(void* native_platoon, int slot) noexcept {
    if (!native_platoon || !platoon::valid_slot(slot)) return nullptr;
    void* const soldier = field<void*>(native_platoon, platoon::slot_offset(slot));
    if (!soldier || (field<std::uint32_t>(soldier, 0x44) & 3u) != 0) return nullptr;
    const int id = field<int>(soldier, 0x40);
    void* const actor = id > 0 ? actor_by_id(id) : nullptr;
    return actor && field<int>(actor, 0x10) == id ? actor : nullptr;
}

inline bool read_pose(void* actor, Pose& pose) noexcept {
    if (!actor) return false;
    void* const body = field<void*>(actor, 0xc4);
    if (!body || field<int>(actor, 0xcc) == 0) return false;
    pose = {field<float>(actor, 0x20), field<float>(actor, 0x24),
            field<float>(actor, 0x28), field<float>(body, 0x10)};
    return valid_pose(pose);
}

inline void release_extra_actors(SceneState& state) noexcept {
    for (int& id : state.frozen_ids) {
        if (id > 0) {
            void* const actor = actor_by_id(id);
            if (actor && field<int>(actor, 0x10) == id && field<int>(actor, 0xcc) != 0)
                dispatch(field<int>(actor, 0xcc), 0x27f, 0, 0);
        }
        id = 0;
    }
}

// Called only by the C3M1 SS1 wrapper, while that scripted scene is active.
// Existing 21 track actors are read-only; only the seven new physical places
// can receive a pose or a temporary native scripted-idle state.
inline void place_extra_actors(SceneState& state, bool final_placement) noexcept {
    void* const native_platoon = current_platoon();
    if (!native_platoon) return;
    std::array<Pose, 28> occupied{};
    std::array<int, 21> reference_layers{};
    std::size_t count = 0;
    float forward_x = 0.0f;
    float forward_y = 0.0f;
    for (int i = 0; i < platoon::legacy_intro_binding_count; ++i) {
        void* const actor = living_actor(native_platoon, platoon::legacy_intro_slot(i));
        Pose pose;
        if (!read_pose(actor, pose)) continue;
        if (std::abs(pose.x) + std::abs(pose.y) <= 0.01f) continue;
        const int movement = field<int>(actor, 0xc8);
        if (!movement) continue;
        if (count == 0) {
            void* const body = field<void*>(actor, 0xc4);
            forward_x = field<float>(body, 0x54);
            forward_y = field<float>(body, 0x58);
        }
        reference_layers[count] = dispatch(movement, 0x21, 0, 0);
        occupied[count++] = pose;
    }
    const std::size_t references = count;
    std::array<void*, 7> extra{};
    std::array<float, 7> radii{};
    float maximum_radius = 0.01f;
    int extra_index = 0;
    for (int slot = platoon::reserve_count; slot < platoon::total_count; ++slot) {
        if (!platoon::extra_intro_slot(slot)) continue;
        void* const actor = living_actor(native_platoon, slot);
        Pose pose;
        if (read_pose(actor, pose)) {
            extra[static_cast<std::size_t>(extra_index)] = actor;
            radii[static_cast<std::size_t>(extra_index)] = pose.radius;
            maximum_radius = std::max(maximum_radius, pose.radius);
        }
        ++extra_index;
    }
    Layout layout;
    if (!make_layout(occupied.data(), references, forward_x, forward_y, maximum_radius, layout)) return;
    int missing = 0;
    for (std::size_t i = 0; i < extra.size(); ++i) {
        void* const actor = extra[i];
        if (!actor) continue;
        const int movement = field<int>(actor, 0xc8);
        const int controller = field<int>(actor, 0xcc);
        if (!movement || !controller) continue;
        Pose resolved;
        const bool found = find_place(layout, static_cast<int>(i), radii[i], occupied.data(), count,
            references, [&occupied, &reference_layers](const Pose& anchor, const Pose& desired, Pose& result) {
                const float position[3] = {anchor.x, anchor.y, anchor.z};
                const float delta[3] = {desired.x - anchor.x, desired.y - anchor.y, desired.z - anchor.z};
                float output[3]{};
                const std::size_t reference = static_cast<std::size_t>(&anchor - occupied.data());
                const int layer = reference_layers[reference];
                if (!trace_native(world(), layer, position, desired.radius, delta, output)) return false;
                // The collision trace alone need not update z. Reuse the native
                // grid/ray height resolver before sending the normal move pose.
                ground_native(output);
                result.x = output[0]; result.y = output[1]; result.z = output[2];
                return true;
            }, resolved);
        if (!found) { ++missing; continue; }
        const int id = field<int>(actor, 0x10);
        if (!final_placement && state.frozen_ids[i] != id && state.idle_state >= 0 && state.idle_animation >= 0) {
            dispatch(controller, 0x27e, state.idle_state, state.idle_animation);
            state.frozen_ids[i] = id;
        }
        const float position[3] = {resolved.x, resolved.y, resolved.z};
        const float facing[3] = {layout.forward_x, layout.forward_y, 0.0f};
        dispatch(controller, 0x24b, static_cast<int>(reinterpret_cast<std::uintptr_t>(position)),
                 static_cast<int>(reinterpret_cast<std::uintptr_t>(facing)));
        occupied[count++] = resolved;
    }
    if (final_placement && missing != 0)
        re::log("FW platoon C3M1: could not resolve %d extra positions; previous actor poses kept", missing);
}

// The wrapper calls 1/8 after the original callback, and 2/c13 before it.
// Both normal completion and skip/destruction release scripted state once.
inline void scene_event(void* scene, int message) noexcept {
    SceneState& state = scene_state();
    switch (state.gate.event(scene, message)) {
        case SceneAction::begin:
            release_extra_actors(state);
            state.idle_state = state_index("idle");
            state.idle_animation = animation_index("idle");
            place_extra_actors(state, false);
            break;
        case SceneAction::update:
            place_extra_actors(state, false);
            break;
        case SceneAction::finish:
            place_extra_actors(state, true);
            release_extra_actors(state);
            break;
        case SceneAction::ignore:
            break;
    }
}

} // namespace fw031::platoon_story
