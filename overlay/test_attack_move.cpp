// Confirmed player orders and native response logic, with fixture endpoints.
#define FW_ATTACK_MOVE_FIXTURE
#include "fw_attack_move.h"
#include <cstdint>
#include <cstdio>
#include <cstring>
#ifndef _MSC_VER
#define __cdecl
#endif

namespace {
using std::uint8_t;
using std::uint32_t;
namespace am = fw031::attack_move;
int checks = 0, failures = 0;
void check(bool good, int line) {
    ++checks;
    if (!good) {
        ++failures;
        std::fprintf(stderr, "Attack move failure at %d\n", line);
    }
}
#define CHECK(x) check((x), __LINE__)
template<class T> T& at(void* p, int offset) {
    return *reinterpret_cast<T*>(static_cast<uint8_t*>(p) + offset);
}
alignas(8) uint8_t owner_data[256]{}, control[256]{}, order[64]{}, enemy[64]{}, state[384]{};
int last_event = 0, issued = 0, target_calls = 0;
bool has_order = false, contact = false;
float range_sq = 0;
int allowed = 1, step_result = 1, pose_starts = 0;
constexpr float g_float_55c468 = 144.f;
int list_last_or_dispatch_12a_49ae40(int) { return has_order ? 17 : 0; }
void* ptr_of(int n) { return n == 17 ? order : nullptr; }
int kind_class_423db0(void*) { return 0; }
int first_entry_type_in_set_42cfa0(void*) { return 0; }
void* target_find_nearest_423260(void*, float* distance, int* valid) {
    if (distance) *distance = range_sq;
    *valid = allowed;
    return contact ? enemy : nullptr;
}
int near_check_42a1b0(void*, void*) { return 0; }
int cmd_target_step_4241d0(int, void* unit, void*, void*, int valid) {
    ++target_calls;
    if (valid && !am::MarchProbe::active(unit)) ++pose_starts;
    if (step_result == 1) ++pose_starts;
    return step_result;
}
int input_dispatch(int, int msg, void*, void*) { last_event = msg; return 0; }
int object_near_and_aligned_423740(void*, void*) { return 0; }
int move_dir_set_424bf0(void*, const float*) { return 0; }

#if UINTPTR_MAX == UINT32_MAX
template<class T> T& at(int p, int offset) { return at<T>(reinterpret_cast<void*>(p), offset); }
int global_5b7ec4_get() { return 1; }
void list_push_back(void*, void*) { has_order = true; }
void list_push_front(void*, void*) { has_order = true; }
void* list_last(void*) { return has_order ? order : nullptr; }
int input_dispatch(int, int msg, int, int) {
    if (msg == 0x128) return reinterpret_cast<int>(order);
    if (msg == 0x129) has_order = false;
    return 0;
}
int __cdecl entry_add_back_49ae70(void*, const uint32_t*);
void c1m4_toggle_truck_flag_4ae500() { CHECK(!am::moves.issuing); }
int dispatch_736_4ae0c0() { return 1; }
int dispatch_125_49abe0(int, int, int, int) { CHECK(!am::moves.issuing); return 0; }
void select_release_47fb50(void*) { CHECK(!am::moves.issuing); }
void report_min_dist() { CHECK(!am::moves.issuing); }
void copy3(void* dst, void* src) { std::memcpy(dst, src, 12); }
int active_pos_copy_4ae4a0(float*) { return 0; }
float vec3_dist_sq_53c960(const float*, const float*) { return 0; }
constexpr float g_float_55c318 = 1.f;
#endif

void enqueue() {
    ++issued;
    uint32_t words[12]{};
    words[0] = 3;
    words[4] = 0x42c80000u;
#if UINTPTR_MAX == UINT32_MAX
    entry_add_back_49ae70(owner_data, words);
#else
    has_order = true;
    std::memcpy(order + 8, words, sizeof words);
    am::moves.queued(owner_data, order, words[0]);
#endif
}
int send_125_49ab80(int msg, int, int) {
    if (msg == 0x266) enqueue();
    else CHECK(!am::moves.issuing);
    last_event = msg;
    return 1;
}
int sub_47c8b0(void*, int msg, int propagate, int) {
    CHECK(propagate == 1);
    if (msg == 0x266) enqueue();
    else CHECK(!am::moves.issuing);
    last_event = msg;
    return 1;
}
int fn_48f060(int, int msg, int, int, int, int propagate, int, int) {
    if (msg == 0x266 && propagate) enqueue();
    else CHECK(!am::moves.issuing);
    return 43;
}
#include "fw_attack_move_extract.h"

void confirmations() {
    for (int mode : {0, 1, 2}) {
        am::moves = {};
        issued = 0;
        at<int>(state, 0x68) = mode;
        at<int>(state, 0x50) = mode ? 4 : 0;
        for (int flags : {0, 2, 3}) {
            at<int>(state, 0x5c) = flags;
            state_flag1_clear_dispatch_47dec0(state);
            CHECK(issued == 0 && !am::moves.issuing);
        }
        at<int>(state, 0x5c) = 1;
        state_flag1_clear_dispatch_47dec0(state);
        CHECK(issued == (mode == 2 ? 0 : 1));
        CHECK(last_event == (mode == 2 ? 0x26e : 0x283));
        CHECK(am::moves.contains(owner_data, order) == (mode != 2));
        CHECK(!am::moves.issuing);
    }
    CHECK(fw_map_ground_move(1, 0x266, 10, 0, 0, 1, 0, 1) == 43);
    CHECK(am::moves.contains(owner_data, order) && !am::moves.issuing);
    enqueue(); // script using the same pooled address
    CHECK(!am::moves.contains(owner_data, order));
#if UINTPTR_MAX == UINT32_MAX
    std::memset(state, 0, sizeof state);
    at<int>(state, 0x13c) = 1;
    at<int>(state, 0x108) = 1;
    rect_click_apply_47f4d0(state);
    CHECK(am::moves.contains(owner_data, order));
    CHECK(at<uint32_t>(order, 0x18) == 0x42c80000u && at<int>(order, 0x34) == 0);
    entry_pop_last_49afd0(owner_data);
    CHECK(!am::moves.contains(owner_data, order));
    issued = 0;
    at<uint8_t*>(state, 0xf4) = enemy;
    at<int>(state, 0x104) = 2;
    rect_click_apply_47f4d0(state);
    CHECK(issued == 0 && last_event == 0x264);
    at<int>(state, 0x50) = 2;
    at<int>(state, 0x68) = 5;
    rect_click_apply_47f4d0(state);
    CHECK(issued == 0 && at<int>(state, 0x50) == 9);
    at<uint8_t*>(state, 0xf4) = nullptr;
    at<int>(state, 0x50) = 4;
    at<int>(state, 0x68) = 0x1c;
    rect_click_apply_47f4d0(state);
    CHECK(issued == 0 && at<int>(state, 0x50) == 0xb);
    uint32_t other[12]{};
    other[0] = 3;
    entry_add_front_49b0c0(owner_data, other);
    CHECK(!am::moves.contains(owner_data, order));
#endif
}

void response() {
    at<uint8_t*>(control, 0) = owner_data;
    for (int stance = 0; stance < 4; ++stance) {
        for (bool player : {false, true}) {
            am::moves = {};
            {
                am::Scope context(player);
                enqueue();
            }
            at<int>(control, 0x64) = 0x40 | stance;
            range_sq = 64.f;
            allowed = 1;
            step_result = 1;
            for (bool visible : {false, true, false}) {
                contact = visible;
                last_event = target_calls = 0;
                dispatch_by_mode64_429e90(control);
                CHECK(at<int>(control, 0x64) == (0x40 | stance));
                CHECK(at<uint32_t>(order, 0x18) == 0x42c80000u && has_order);
                CHECK(target_calls == (visible && stance != 0 ? 1 : 0));
                if (!visible || !stance) CHECK(last_event == 0);
                else if (stance == 3) CHECK(last_event == 0x15);
                else CHECK(last_event == (stance == 2 || player ? 0x17 : 0));
            }
        }
    }
    // Host fixture uses eight-byte pointers, which overlap the native +4 ID.
    at<uint8_t*>(control, 0) = owner_data;
    at<int>(control, 0x64) = 1;
    contact = true;
    range_sq = 225.f;
    for (int result : {0, 1, 2, 3, 4}) for (int valid : {0, 1}) {
        step_result = result;
        allowed = valid;
        last_event = target_calls = pose_starts = 0;
        dispatch_by_mode64_429e90(control);
        const bool committed = valid && result == 1;
        CHECK(target_calls == valid && pose_starts == (committed ? 1 : 0));
        CHECK((last_event == 0x17) == committed);
        CHECK(!am::MarchProbe::active(control));
    }
    // Long strolls through intermittent and blocked contacts must neither
    // restart the attack pose nor stop the march. Confirmed contact still
    // interrupts the move once and a lost contact leaves it queued.
    last_event = target_calls = pose_starts = 0;
    for (int tick = 0; tick < 600; ++tick) {
        contact = tick % 3 != 0;
        allowed = tick % 3 == 2 ? 1 : 0;
        step_result = tick % 2 ? 0 : 2;
        dispatch_by_mode64_429e90(control);
        CHECK(has_order && last_event == 0 && pose_starts == 0);
    }
    CHECK(target_calls == 200);
    step_result = allowed = 1;
    dispatch_by_mode64_429e90(control);
    CHECK(has_order && last_event == 0x17 && pose_starts == 1);
    last_event = 0;
    contact = false;
    dispatch_by_mode64_429e90(control);
    CHECK(has_order && last_event == 0 && pose_starts == 1);
    contact = true;
    at<int>(order, 0x34) = 8; // native cancellation
    step_result = 1;
    last_event = 0;
    dispatch_by_mode64_429e90(control);
    CHECK(last_event == 0);
}

void selection() {
    am::moves = {};
    uint8_t members[28]{}, commands[28]{};
    {
        am::Scope context;
        for (int i = 0; i < 28; ++i) am::moves.queued(members + i, commands + i, 3);
        {
            am::Scope nested(false);
            CHECK(!am::moves.issuing);
        }
        CHECK(am::moves.issuing);
    }
    for (int i = 0; i < 28; ++i) {
        CHECK(am::moves.contains(members + i, commands + i));
        CHECK(!am::moves.contains(members + (i + 1) % 28, commands + i));
        am::moves.queued(members + i, commands + i, 5);
        CHECK(!am::moves.contains(members + i, commands + i));
    }
    CHECK(am::moves.count == 0 && !am::moves.issuing);
}
} // namespace

int main() {
    confirmations();
    response();
    selection();
    std::printf("Attack move: %d checks, %d failures.\n", checks, failures);
    return failures ? 1 : 0;
}
