// Compiled against the exact target search, native filters and FW helpers
// extracted by apply_enemy_ai.py. Stub only the surrounding engine services.
#include "fw_enemy_ai.h"
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <type_traits>
#ifndef _MSC_VER
#define __cdecl
#endif

namespace {
struct alignas(8) Entity { unsigned char bytes[0x140]{}; };
Entity faction_data;
void* class_context = nullptr;
void* nearby[32]{};
int assertions = 0, validations = 0, visits = 0;
#define FW_CHECK(expr) do { ++assertions; if (!(expr)) { \
    std::fprintf(stderr, "FW enemy AI line %d failed: %s\n", __LINE__, #expr); \
    std::exit(1); } } while (false)

template <class T> T& at(void* ptr, int off) {
#if INTPTR_MAX > INT32_MAX
    // Win32 builds test the original offsets. On 64-bit development hosts
    // pad the fixture's pointers and translate its 4-byte list stride.
    if constexpr (std::is_same_v<T, void*>) {
        if (ptr == static_cast<void*>(nearby)) {
            FW_CHECK(off >= 0 && off < 128);
            return nearby[off / 4];
        }
    }
    if constexpr (std::is_pointer_v<T>) {
        if (ptr == class_context && (off == 0 || off == 4 || off == 0x18)) off = 0x80 + off * 2;
        if (off == 0xf0) off = 0x110;
        if (off == 0x2c) off = 0x120;
        if (off == 0xc4) off = 0x130;
    }
    if constexpr (std::is_same_v<T, int>) {
        if (off == 4 || off == 8) off += 4;  // FwAiSearch prefix
    }
#endif
    return *reinterpret_cast<T*>(static_cast<unsigned char*>(ptr) + off);
}
int global_5b7ec4_get() { return 1; }
int global_5b7ff4_get() { return 2; }
float detection = 1.f, last_radius = 0.f;
int grid_count = 0;
int loads[32]{}, added = 0, released = 0, moves = 0, scans = 0;
void* controlled = nullptr;
Entity settings;
float catalogue[2048]{};
void* send_122_49ab00() { return &settings; }
void* send_11a_49ad60(int id) { return id >= 101 && id <= 132 ? nearby[id - 101] : nullptr; }
void* as_ptr(int value) {
    if (value == 888) return &detection;
    if (value == 999) return &faction_data;
    if (value == 777) return controlled;
    return send_11a_49ad60(value);
}
int ptr_to_int(void* p) { FW_CHECK(p == controlled); return 777; }
int input_dispatch(int endpoint, int msg, void*, void*) {
    if (msg == 0x123) return 999;
    if (msg == 0x250) return 888;
    if (msg == 0x229 && endpoint < 100) return endpoint;
    FW_CHECK(endpoint >= 101 && endpoint <= 132);
    auto& count = loads[endpoint - 101];
    if (msg == 0x22a) { ++count; ++added; }
    if (msg == 0x22b) { if (count) --count; ++released; }
    return count;
}
int input_dispatch_21c_43d690(int, void* entity) {
    ++validations;
    return at<int>(entity, 0x84);
}
float* fptr(void* obj, int off) { return &at<float>(obj, off); }
int field_dc_get_434d20(void* actor) { return at<int>(actor, 0xdc); }
double vec3_dist_sq_53c960(const float* a, const float* b) {
    double result = 0;
    for (int i = 0; i < 3; ++i) result += (a[i] - b[i]) * (a[i] - b[i]);
    return result;
}
int spray_from_target_434d60(void*, int*, void*) { return 0; }
void delta_from_obj(void*, int, void*, int) {}
int fn_43e730(void*, const void*) { return ++moves; }
void target_stop_43e890(void*) {}
constexpr float g_volume_min = 0.f, g_float_one = 1.f;
int __cdecl query_pick_in_front_43d1b0(void*, void*, void*);
int __cdecl nearest_by_class_435af0(void*, void*, void*);
int __cdecl nearest_by_class_prio_435a30(void*, void*, void*);
void grid_visit_cells_4a6e40(void* callback, void* data, int, void* obj, const float* pos,
                            float radius, uint32_t, uint32_t) {
    using Visitor = int(__cdecl*)(void*, void*, void*);
    const Visitor visit = callback == reinterpret_cast<void*>(0x43d1b0)
        ? query_pick_in_front_43d1b0 : reinterpret_cast<Visitor>(callback);
    ++scans;
    last_radius = radius;
    const bool locking = visit == nearest_by_class_435af0 || visit == nearest_by_class_prio_435a30;
    auto* raw = static_cast<int*>(data);
    static Entity ctx;
    ctx = Entity{};
    if (locking) {
        class_context = &ctx;
        at<void*>(&ctx, 0x18) = as_ptr(raw[6]);
        for (int i = 2; i < 5; ++i) at<uint32_t>(&ctx, i * 4) = static_cast<uint32_t>(raw[i]);
    }
    // A separate cell for each unit in the grid's XY box.
    const auto size = grid_count ? static_cast<uint32_t>(grid_count) : at<uint32_t>(obj, 0xf4);
    for (uint32_t i = 0; i < size; ++i) {
        if (std::abs(at<float>(nearby[i], 0x20) - pos[0]) > radius ||
            std::abs(at<float>(nearby[i], 0x24) - pos[1]) > radius) continue;
        ++visits;
        const int result = visit(obj, nearby[i], locking ? &ctx : data);
        FW_CHECK(result == -1 || result == 1);
    }
    if (locking) {
        for (int i = 0; i <= 1; ++i) {
            void* chosen = at<void*>(&ctx, 4 * i);
            raw[i] = chosen ? at<int>(chosen, 0x10) : 0;
        }
        class_context = nullptr;
    }
}
#include "fw_enemy_ai_extract.h"

struct Scenario {
    Entity actor, bug, facing, units[32];
    Scenario() {
        fw_enemy::ai::computer = 2;
        fw_enemy::ai::retries = {};
        grid_count = 0;
        visits = validations = scans = moves = added = released = 0;
        controlled = &actor;
        detection = 1.f;
        for (auto& n : loads) n = 0;
        at<void*>(&settings, 0xa0) = catalogue;
        for (int kind = 0; kind <= 28; ++kind) at<float>(catalogue, 0x48 + kind * 0x9c) = 40.f;
        at<float>(&actor, 0x13c) = 1.f;
        at<uint32_t>(&faction_data, 0x18) = 1;
        at<void*>(&actor, 0x2c) = &bug;
        at<int>(&actor, 0x38) = 6;
        at<int>(&bug, 0x10) = 42;
        at<int>(&bug, 0x14) = 2;
        at<int>(&bug, 0x1c) = 26;
        at<void*>(&bug, 0xc4) = &facing;
        at<float>(&facing, 0x54) = 1.f;
        at<void**>(&bug, 0xf0) = nearby;
        at<uint32_t>(&bug, 0xf4) = 2;
        for (int i = 0; i < 32; ++i) {
            void* entry = nearby[i] = &units[i];
            at<int>(entry, 0x10) = 101 + i;
            at<int>(entry, 0x14) = 1;
            at<int>(entry, 0xcc) = 101 + i;
            at<int>(entry, 0x1c) = 92;
            at<uint32_t>(entry, 0x18) = 0x400000;
            at<float>(entry, 0x20) = static_cast<float>(32 - i);
        }
    }
    int search(bool grid = false) {
        if (grid) at<uint32_t>(&actor, 0x58) |= 0x80000;
        const int result = target_find_43d090(&actor);
        if (grid) FW_CHECK(!(at<uint32_t>(&actor, 0x58) & 0x80000));
        return result ? at<int>(&actor, 0x4c) : 0;
    }
};

void mission_tests() {
    using namespace fw_enemy::ai;
    FW_CHECK(faction(false, 2, "C3M7") == 0);
    FW_CHECK(faction(true, 0, "C3M7") == 0);
    FW_CHECK(faction(true, 2, "C1M1") == 0);
    FW_CHECK(faction(true, 2, "unknown") == 0);
    FW_CHECK(faction(true, 4, "c1m2") == 4);
    FW_CHECK(faction(true, 2, "ENDGAME") == 2);
    FW_CHECK(faction(true, 2, "FW1K01") == 2);
    FW_CHECK(!combat_bug(18) && !combat_bug(20) && !combat_bug(21));
    FW_CHECK(!autonomous(2, 2, 26, 6, 11, 0, 0));
    FW_CHECK(!autonomous(2, 2, 26, 6, 1, 0x80000000u, 0));
    FW_CHECK(!autonomous(2, 2, 26, 6, 1, 0, 4));
    FW_CHECK(memory(0.0) == 0.0 && memory(-1.0) == -1.0);
    FW_CHECK(memory(4.0) == 8.0 && memory(10.0) == 14.0);
    FW_CHECK(memory(1.0e12) == 1.0e12);
    FW_CHECK(std::isnan(memory(std::numeric_limits<double>::quiet_NaN())));
}

void control_tests() {
    Scenario s;
    void* actor = &s.actor;
    fw_enemy::ai::computer = 0;
    FW_CHECK(s.search() == 101 && s.search(true) == 102);
    fw_enemy::ai::computer = 4;
    FW_CHECK(s.search() == 101);
    fw_enemy::ai::computer = 2;
    at<int>(actor, 0x38) = 0x14;
    FW_CHECK(s.search() == 101);
    at<int>(actor, 0x38) = 6;
    at<int>(&s.bug, 0x1c) = 18;
    FW_CHECK(s.search() == 101);
    at<int>(&s.bug, 0x1c) = 26;
    at<int>(actor, 0x5c) = 8;
    FW_CHECK(s.search() == 0);
    at<int>(actor, 0x5c) = 0;
    at<int>(actor, 0x4c) = 101;
    at<float>(actor, 0x48) = 4.5f;
    at<int>(actor, 0x38) = 0x25;
    FW_CHECK(fw_ai_continue(actor, 4) && !fw_ai_expired(actor, 4.0, 100.f));
    FW_CHECK(fw_ai_expired(actor, 4.0, 4.5f));
    at<int>(actor, 0x50) = 1;
    FW_CHECK(fw_ai_expired(actor, 4.0, 100.f));
    at<int>(actor, 0x50) = 0;
    fw_enemy::ai::computer = 0;
    FW_CHECK(!fw_ai_continue(actor, 4) && fw_ai_expired(actor, 4.0, 100.f));
    fw_enemy::ai::computer = 2;
    at<float>(actor, 0x48) = 8.1f;
    FW_CHECK(!fw_ai_continue(actor, 4) && fw_ai_expired(actor, 4.0, 100.f));
}

void search_tests() {
    Scenario s;
    at<float>(&s.units[0], 0x20) = 40.f;
    FW_CHECK(s.search() == 102);
    FW_CHECK(at<float>(&s.actor, 0x3c) == 31.f);
    at<float>(&s.units[0], 0x20) = 30.f;
    FW_CHECK(s.search() == 102);  // near tie, keep valid previous contact
    at<float>(&s.units[0], 0x20) = 10.f;
    at<float>(&s.units[0], 0x24) = 3.f;
    at<float>(&s.units[0], 0x28) = 4.f;
    FW_CHECK(s.search(true) == 101); // nearer contact survives a later grid cell
    FW_CHECK(at<float>(&s.actor, 0x3c) == 10.f && at<float>(&s.actor, 0x40) == 3.f &&
             at<float>(&s.actor, 0x44) == 4.f && at<float>(&s.actor, 0x48) == 0.f);
    FW_CHECK(validations == 6 && visits == 2);
    at<float>(&s.units[0], 0x20) = 80.f;
    FW_CHECK(s.search() == 102 && s.search(true) == 102);
    at<float>(&s.units[0], 0x20) = 10.f;
    at<int>(&s.units[0], 0x84) = 1;
    FW_CHECK(s.search() == 102);
    at<int>(&s.units[0], 0x84) = 0;
    at<int>(&s.units[0], 0x14) = 2;
    FW_CHECK(s.search() == 102 && s.search(true) == 102);
    at<int>(&s.units[0], 0x14) = 1;
    at<uint32_t>(&s.units[0], 0x18) |= 0xc8;
    FW_CHECK(s.search() == 102);
    at<uint32_t>(&s.units[0], 0x18) = 0x400000;
    at<int>(&s.bug, 0x1c) = 22;
    at<float>(&s.units[0], 0x20) = -2.f;
    FW_CHECK(s.search(true) == 102); // Rhino facing check retained
    at<int>(&s.units[0], 0x1c) = 9;
    FW_CHECK(s.search() == 101); // objectives remain in native order
    at<uint32_t>(&s.bug, 0xf4) = 0;
    FW_CHECK(s.search() == 0 && s.search(true) == 0);
}

void bounded_tests() {
    Scenario s;
    at<uint32_t>(&s.bug, 0xf4) = 32;
    for (int i = 0; i <= 5; ++i) at<float>(&s.units[i], 0x20) = 32.f / static_cast<float>(1 << i);
    FW_CHECK(s.search() == 106);
    FW_CHECK(validations == 1 + static_cast<int>(fw_enemy::ai::extra_checks));
    for (int i = 1; i <= 20; ++i) at<float>(&s.units[i], 0x20) = 50.f;
    FW_CHECK(s.search() == 101); // no scan beyond the lookahead
    at<uint32_t>(&s.bug, 0xf4) = 2;
    at<float>(&s.units[1], 0x20) = 32.f;
    int first = 0;
    visits = validations = 0;
    for (int i = 1; i <= 1000; ++i) {
        at<int>(&s.bug, 0x10) = 2000 + i;
        at<int>(&s.actor, 0x4c) = 0;
        const int choice = s.search(true);
        FW_CHECK(choice == 101 || choice == 102);
        first += choice == 101 ? 1 : 0;
        at<int>(&s.actor, 0x4c) = 0;
        FW_CHECK(s.search() == choice);
    }
    FW_CHECK(first > 0 && first < 1000);
    FW_CHECK(visits == 2000 && validations <= 4000);
}
void distance_tests() {
    using namespace fw_enemy::ai;
    Scenario s;
    void* p = &s.actor;
    void* o = &s.bug;
    void* t = nearby[0];
    at<uint32_t>(o, 0xf4) = 1;
    at<int>(p, 0x38) = 0xd;
    at<float>(t, 0x20) = 72.f;
    FW_CHECK(!s.search(true) && last_radius == 40.f);
    FW_CHECK(!within_range_43d730(o, t) && !candidate_valid_43e5d0(p, t, 1));
    {
        Action acquire(p, 3);
        at<int>(p, 0x50) = 1;
        FW_CHECK(s.search(true) == 101 && last_radius == 72.f && !at<int>(p, 0x50));
        FW_CHECK(!Search::matches(p) && !candidate_valid_43e5d0(p, t, 1));
        at<float>(t, 0x28) = 1.f;
        at<int>(p, 0x50) = 1;
        FW_CHECK(!s.search(true) && at<int>(p, 0x50) == 1);
        at<int>(o, 0x1c) = 19;
        FW_CHECK(s.search() == 101 && !at<int>(p, 0x50));
        at<int>(o, 0x1c) = 26;
        at<float>(t, 0x28) = 0.f;
        detection = 0.5f;
        FW_CHECK(!s.search(true) && !s.search());
        detection = 1.f;
        at<float>(p, 0x13c) = 0.5f;
        FW_CHECK(!s.search(true) && last_radius == 36.f);
        at<float>(p, 0x13c) = 1.f;
        at<int>(t, 0x1c) = 9;
        FW_CHECK(!s.search(true));
        at<int>(t, 0x1c) = 92;
        {
            Action route(p, 0x12);
            FW_CHECK(!s.search(true) && last_radius == 40.f);
        }
        FW_CHECK(s.search(true) == 101);
        at<float>(t, 0x20) = 80.f;
        FW_CHECK(!s.search(true));
        at<int>(p, 0xdc) = 101;
        FW_CHECK(fw_ai_validate(p, 1, true) == t);
        FW_CHECK(!dc_target_validate_43d6b0(p, 1) && !field_dc_get_434d20(p));
        at<int>(p, 0xdc) = 101;
        at<float>(t, 0x20) = 80.1f;
        FW_CHECK(!fw_ai_validate(p, 1, true) && !field_dc_get_434d20(p));
        at<float>(t, 0x20) = 75.f;
        at<int>(p, 0xdc) = 101;
        at<uint32_t>(&faction_data, 0x18) = 0;
        FW_CHECK(!fw_ai_validate(p, 1, true));
        at<uint32_t>(&faction_data, 0x18) = 1;
        at<int>(p, 0xdc) = 101;
        at<int>(t, 0x84) = 1;
        FW_CHECK(!fw_ai_validate(p, 1, true));
        at<int>(t, 0x84) = 0;
    }
    FW_CHECK(!fw_ai_active(p) && !Action::current && !Search::active);
    at<int>(p, 0x38) = 3;
    at<uint32_t>(p, 0x58) = 0x20000;
    FW_CHECK(!fw_ai_active(p));
}

void assignment_tests() {
    Scenario s;
    void* p = &s.actor;
    at<int>(p, 0x38) = 3;
    at<uint32_t>(&s.bug, 0xf4) = 1;
    at<float>(nearby[0], 0x20) = 68.f;
    loads[0] = 5;
    fn_435830(p, 0, 0, nullptr);
    FW_CHECK(field_dc_get_434d20(p) == 101 && loads[0] == 6 && last_radius == 72.f);
    for (int i = 0; i < 20; ++i) fn_435830(p, 0, i % 2, nullptr);
    FW_CHECK(loads[0] == 6 && released == 20 && added == 21 && scans == 21);
    at<uint32_t>(&s.bug, 0xf4) = 2;
    fn_435830(p, 0, 1, nullptr);
    FW_CHECK(field_dc_get_434d20(p) == 102 && loads[0] == 5 && loads[1] == 1);
    dispatch_22b_clear_dc_434c90(p);
    FW_CHECK(loads[1] == 0);
    at<int>(p, 0x38) = 0x11;
    at<int>(p, 0xdc) = 9999;
    at<int>(p, 0xf8) = 1;
    seek_target_436e90(p);
    FW_CHECK(!field_dc_get_434d20(p));
    seek_target_436e90(p);
    seek_target_436e90(p);
    FW_CHECK(loads[1] == 1 && moves == 2 && at<int>(p, 0x60) == 2 && last_radius == 72.f);
    dispatch_22b_clear_dc_434c90(p);
    FW_CHECK(loads[1] == 0);
    at<uint32_t>(&s.bug, 0xf4) = 1;
    at<int>(p, 0x38) = 0xd;
    fn_435830(p, 0, 0, nullptr);
    FW_CHECK(last_radius == 40.f && !field_dc_get_434d20(p));
}

void swarm_tests() {
    // Recycle a fixture controller as 1,000 different bugs. The trooper
    // counters persist across scans, exactly as they do within a mission.
    Scenario s;
    void* p = &s.actor;
    at<int>(p, 0x38) = 3;
    at<uint32_t>(&s.bug, 0xf4) = 32;
    for (int j = 0; j < 32; ++j) {
        at<float>(nearby[j], 0x20) = 45.f + static_cast<float>(j % 7);
        if (j >= 28) at<int>(nearby[j], 0x14) = 2;
    }
    for (int i = 0; i < 1000; ++i) {
        at<int>(&s.bug, 0x10) = 2001 + i;
        at<int>(p, 0xdc) = at<int>(p, 0xe0) = at<int>(p, 0x4c) = 0;
        fn_435830(p, 0, i % 2, nullptr);
        FW_CHECK(field_dc_get_434d20(p) >= 101 && field_dc_get_434d20(p) <= 128);
        if (i == 167) for (int j = 0; j < 28; ++j) FW_CHECK(loads[j] == 6);
    }
    FW_CHECK(scans == 1000 && visits == 32000 && validations == 28000);
    FW_CHECK(added == 1000 && released == 0);
    for (int i = 0; i < 32; ++i) FW_CHECK(i < 28 ? (loads[i] >= 6 && loads[i] < 80) : loads[i] == 0);
}

void crowd_recovery_tests() {
    auto& budget = fw_enemy::ai::retries;
    budget = {};
    FW_CHECK(budget.due(19,0xfffffff0u));
    FW_CHECK(!budget.due(19,20u) && budget.due(19,224u));
    {
        Scenario s;
        grid_count = 1;
        at<uint32_t>(&s.bug, 0xf4) = 0;
        FW_CHECK(s.search() == 101 && scans == 1);
        at<int>(&s.actor, 0x5c) = 8;
        FW_CHECK(!s.search() && scans == 1);
    }
    for (int kind : {15, 17, 19, 22, 23, 24, 25, 26}) {
        Scenario s;
        void* p = &s.actor;
        at<int>(&s.bug, 0x1c) = kind;
        at<uint32_t>(&s.bug, 0xf4) = 16;
        for (int j = 0; j < 16; ++j) at<int>(nearby[j], 0x14) = 2;
        grid_count = 17;
        at<int>(p, 0x38) = 2;
        FW_CHECK(s.search() == 117 && scans == 1);
        at<int>(p, 0x38) = 0x14;
        FW_CHECK(s.search() == 0 && scans == 1);
        at<int>(p, 0x38) = 0x11;
        at<int>(p, 0xf8) = 1;
        loads[16] = 6;
        seek_target_436e90(p);
        FW_CHECK(field_dc_get_434d20(p) == 117 && loads[16] == 7 && moves == 1);
        FW_CHECK(at<int>(p, 0x60) == 2);
        at<float>(nearby[16], 0x20) = 0.5f;
        seek_target_436e90(p);
        seek_target_436e90(p);
        FW_CHECK(at<int>(p, 0x60) == 5 && (at<uint32_t>(p, 0x58) & 0x2000));
        dispatch_22b_clear_dc_434c90(p);
        FW_CHECK(loads[16] == 6);
        at<int>(p, 0x38) = 3;
        for (int mode : {0, 1}) {
            fn_435830(p, 0, mode, nullptr);
            FW_CHECK(field_dc_get_434d20(p) == 117 && loads[16] == 7);
            dispatch_22b_clear_dc_434c90(p);
        }
        at<int>(nearby[16], 0x84) = 1;
        fn_435830(p, 0, 0, nullptr);
        FW_CHECK(!field_dc_get_434d20(p) && loads[16] == 6);
        at<int>(nearby[16], 0x84) = 0;
        fw_enemy::ai::computer = 0;
        fn_435830(p, 0, 0, nullptr);
        FW_CHECK(!field_dc_get_434d20(p) && loads[16] == 6);
    }
}

void class_tests() {
    Scenario s;
    static Entity ctx;
    ctx = Entity{};
    class_context = &ctx;
    at<int>(&s.actor, 0x38) = 3;
    void* const a = &s.units[0];
    void* const b = &s.units[1];
    const auto pick = [&](auto callback, bool reverse, bool enhanced = true) {
        ctx = Entity{};
        at<void*>(&ctx, 0x18) = &s.actor;
        at<uint32_t>(&ctx, 0x10) = 99999u;
        at<float>(&ctx, 8) = at<float>(&ctx, 0xc) = 1.e16f;
        fw_enemy::ai::Search search_scope(enhanced ? &s.actor : nullptr, enhanced);
        FW_CHECK(callback(&s.bug, reverse ? b : a, &ctx) == 1);
        FW_CHECK(callback(&s.bug, reverse ? a : b, &ctx) == 1);
        return at<void*>(&ctx, 0);
    };
    const auto nearest = nearest_by_class_435af0;
    const auto priority = nearest_by_class_prio_435a30;
    at<int>(a, 0xcc) = 2;
    at<int>(b, 0xcc) = 1;
    at<float>(a, 0x20) = 8.f;
    at<float>(b, 0x20) = 60.f;
    FW_CHECK(pick(nearest, true) == a);
    FW_CHECK(pick(priority, false) == b && pick(priority, true) == b);
    // The message returns the number of attackers already assigned to a unit.
    at<float>(b, 0x20) = 31.f;
    at<int>(a, 0xcc) = 3;
    FW_CHECK(pick(nearest, false, false) == b && at<void*>(&ctx, 4) == a);
    FW_CHECK(pick(priority, true, false) == b && at<void*>(&ctx, 4) == a);
    at<int>(a, 0xcc) = 5;
    at<int>(b, 0xcc) = 6;
    FW_CHECK(pick(nearest, false) == a && at<void*>(&ctx, 4) == b);
    FW_CHECK(pick(priority, true) == a && at<void*>(&ctx, 4) == b);
    at<int>(b, 0xcc) = 1;
    FW_CHECK(pick(nearest, false) == a);
    at<float>(a, 0x20) = 30.f;
    FW_CHECK(pick(nearest, false) == b); // Prefer the less crowded contact at similar distance.
    at<float>(a, 0x20) = 8.f;
    at<int>(a, 0xcc) = 1;
    at<int>(&s.actor, 0x4c) = at<int>(b, 0x10);
    FW_CHECK(pick(priority, true) == a); // A large distance advantage beats continuity.
    at<float>(a, 0x20) = 72.1f;
    at<float>(b, 0x20) = 73.f;
    FW_CHECK(!pick(nearest, false) && !pick(priority, false));
    at<float>(a, 0x20) = 71.9f;
    FW_CHECK(pick(nearest, false) == a && pick(priority, true) == a);

    // Both callbacks should spread close choices without depending on cell order.
    at<float>(a, 0x20) = 30.f;
    at<float>(b, 0x20) = 30.25f;
    int picked_a = 0, retained_b = 0;
    for (int i = 0; i < 1000; ++i) {
        at<int>(&s.bug, 0x10) = 2001 + i;
        at<int>(&s.actor, 0x4c) = 0;
        void* const choice = pick(nearest, false);
        FW_CHECK(choice == a || choice == b);
        FW_CHECK(pick(nearest, true) == choice && pick(priority, true) == choice);
        picked_a += choice == a ? 1 : 0;
        at<int>(&s.actor, 0x4c) = at<int>(b, 0x10);
        void* const retained = pick(priority, false);
        FW_CHECK(pick(nearest, true) == retained);
        retained_b += retained == b ? 1 : 0;
    }
    FW_CHECK(picked_a > 100 && picked_a < 900);
    FW_CHECK(retained_b == 1000);
    class_context = nullptr;
}


} // namespace

int main() {
    mission_tests();
    control_tests();
    search_tests();
    bounded_tests();
    class_tests();
    distance_tests();
    assignment_tests();
    swarm_tests();
    crowd_recovery_tests();
    std::printf("FW enemy AI passed %d checks including 1000 paired searches and 1000 acquisitions against 28 troopers.\n", assertions);
}
