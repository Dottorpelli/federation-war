// Corrected production target notification and follow-order completion.
// Message dispatch models the reviewed native 0x337/0x33a receiver boundary;
// the defective synchronous drain is neither included nor executed.
// Win32 uses native byte offsets. A 64-bit host keeps pointer fields separately
// for portable control-flow checks; that mode is not x86 ABI validation.
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <map>
#include <type_traits>
#include <vector>

#ifndef _MSC_VER
#define __cdecl
#endif

namespace {
using std::uint8_t;
using std::uint32_t;
int transfer_checks = 0;
int transfer_failures = 0;
void check(bool value, int line) {
    ++transfer_checks;
    if (!value) {
        ++transfer_failures;
        std::fprintf(stderr, "Target transfer check failed at line %d\n", line);
    }
}
#define CHECK(value) check((value), __LINE__)

struct alignas(8) NativeBlock { std::array<uint8_t, 0x180> bytes{}; };
#if UINTPTR_MAX > UINT32_MAX
struct alignas(8) PointerCell { std::array<uint8_t, 8> bytes{}; };
std::map<std::uintptr_t, PointerCell> pointer_fields;
#endif
template<class T = int> T& at(void* value, int offset) {
#if UINTPTR_MAX > UINT32_MAX
    if constexpr (std::is_pointer_v<T>) {
        const auto key = reinterpret_cast<std::uintptr_t>(value) + static_cast<unsigned>(offset);
        return *reinterpret_cast<T*>(pointer_fields[key].bytes.data());
    }
#endif
    return *reinterpret_cast<T*>(static_cast<uint8_t*>(value) + offset);
}
void pointer(void* object, int offset, void* value) {
    at<void*>(object, offset) = value;
#if UINTPTR_MAX > UINT32_MAX
    // Native source occasionally tests a pointer field through its 32-bit word.
    at<uint32_t>(object, offset) = value ? 1u : 0u;
#endif
}
void* data(NativeBlock& block) { return block.bytes.data(); }

struct Unit {
    NativeBlock object, controller, body, order;
};
struct Message { int target; int kind; void* argument; };
enum class Reply { native, reject, rotate };
std::map<int, Unit*> unit_ids;
std::map<int, Unit*> controller_ids;
std::map<void*, std::vector<void*>> child_lists;
std::vector<Message> messages;
std::vector<int> lookups;
std::vector<void*> deleted_orders;
Reply reply = Reply::native;
int route_result = 1;
int route_calls = 0;
int stop_calls = 0;
int warning_calls = 0;
const void* route_target = nullptr;

void* __cdecl send_11a_49ad60(int id) {
    lookups.push_back(id);
    const auto found = unit_ids.find(id);
    return found == unit_ids.end() ? nullptr : data(found->second->object);
}
void* __cdecl list_first(void* list) {
    const auto found = child_lists.find(list);
    return found == child_lists.end() || found->second.empty() ? nullptr : found->second.front();
}
void* __cdecl list_next(void* list, void* current) {
    const auto found = child_lists.find(list);
    if (found == child_lists.end()) return nullptr;
    const auto it = std::find(found->second.begin(), found->second.end(), current);
    return it == found->second.end() || it + 1 == found->second.end() ? nullptr : *(it + 1);
}
int __cdecl list_delete_wrapped_4392a0(void* node) {
    CHECK(std::find(deleted_orders.begin(), deleted_orders.end(), node) == deleted_orders.end());
    deleted_orders.push_back(node);
    return 1;
}
int __cdecl fn_43e730(void*, const void* target) {
    ++route_calls;
    route_target = target;
    return route_result;
}
void __cdecl target_stop_43e890(void* controller) {
    ++stop_calls;
    at<uint32_t>(controller, 0x58) &= ~0x10000u;
}
void __cdecl bt_message(const char*, ...) { ++warning_calls; }
int __cdecl input_dispatch(int target, int kind, void* argument, void* extra);

#include "fw_target_transfer_extract.h"

int __cdecl input_dispatch(int target, int kind, void* argument, void* extra) {
    messages.push_back({target, kind, argument});
    CHECK(extra == nullptr);
    const auto found = controller_ids.find(target);
    CHECK(found != controller_ids.end());
    if (found == controller_ids.end()) return 0;
    Unit& unit = *found->second;
    void* controller = data(unit.controller);
    if (kind == 0x33a) {
        // Native receiver updates the same key4/type0x14 order and its payload.
        void* order = data(unit.order);
        at<int>(order, 8) = 4;
        at<int>(order, 0xc) = 0x14;
        at<float>(order, 0x14) = 15.0f;
        at<int>(order, 0x18) = 1;
        pointer(order, 0x1c, argument);
        return 0;
    }
    CHECK(kind == 0x337);
    if (kind != 0x337) return 0;
    void* source = at<void*>(controller, 0x10c);
    if (reply == Reply::reject) return 0;
    if (reply == Reply::rotate) {
        if (source && at<int>(source, 0x98) >= 2)
            std::swap(at<int>(source, 0x48), at<int>(source, 0x4c));
        return 0;
    }
    // Native case0x337 adds to the destination first; on rejection it leaves
    // the old membership and state untouched. These array helpers are extracted.
    const int id = at<int>(data(unit.object), 0x10);
    void* accepted = array_add_unique_43edf0(argument, id);
    if (!accepted) return 0;
    if (source) array_remove_43ee40(source, id);
    pointer(controller, 0x10c, accepted);
    at<int>(controller, 0xf8) = 1;
    at<uint32_t>(controller, 0x5c) &= ~0x40u;
    return 1;
}

constexpr std::array<int, 20> captured_destination{
    2732, 2736, 2742, 2744, 2979, 2981, 2724, 2728, 2983, 2987,
    2991, 2995, 2726, 2730, 2997, 2999, 3001, 3004, 3007, 3009
};
void members(void* group, const int* ids, int count) {
    at<int>(group, 0x98) = count;
    for (int i = 0; i < 20; ++i) at<int>(group, 0x48 + i * 4) = i < count ? ids[i] : 0;
}
std::vector<int> members(void* group) {
    std::vector<int> result;
    for (int i = 0; i < at<int>(group, 0x98); ++i) result.push_back(at<int>(group, 0x48 + i * 4));
    return result;
}
struct Fixture {
    NativeBlock source, middle, destination, child;
    std::array<Unit, 3> units;
    explicit Fixture(int destination_count = 20) {
#if UINTPTR_MAX > UINT32_MAX
        pointer_fields.clear();
#endif
        unit_ids.clear();
        controller_ids.clear();
        child_lists.clear();
        messages.clear();
        lookups.clear();
        deleted_orders.clear();
        reply = Reply::native;
        route_result = 1;
        route_calls = stop_calls = warning_calls = 0;
        route_target = nullptr;
        const int pending[] = {2718, 2722};
        members(data(source), pending, 2);
        members(data(destination), captured_destination.data(), destination_count);
        at<int>(data(source), 0x9c) = 2;
        at<int>(data(destination), 0x9c) = 1;
        pointer(data(source), 0x10, data(middle));
        pointer(data(middle), 0x10, data(destination));
        pointer(data(destination), 0x10, nullptr);
        pointer(data(child), 0x10, data(source));
        at<int>(data(destination), 0x20) = 3;
        const std::array<int, 3> ids{2718, 2722, 2728};
        for (std::size_t i = 0; i < units.size(); ++i) {
            Unit& unit = units[i];
            const int id = ids[i];
            unit_ids[id] = &unit;
            controller_ids[id + 10000] = &unit;
            at<int>(data(unit.object), 0x10) = id;
            at<int>(data(unit.object), 0xcc) = id + 10000;
            pointer(data(unit.object), 0xc4, data(unit.body));
            pointer(data(unit.controller), 0x2c, data(unit.object));
            pointer(data(unit.controller), 0x10c, i < 2 ? data(source) : data(destination));
            at<int>(data(unit.controller), 0xf8) = 4;
            at<uint32_t>(data(unit.controller), 0x58) = 0x2003du;
            at<int>(data(unit.controller), 0x70) = 99;
            at<int>(data(unit.order), 8) = 4;
            at<int>(data(unit.order), 0xc) = 0x14;
            pointer(data(unit.order), 0x1c, data(source));
        }
    }
    void follow(std::size_t actor = 2) {
        Unit& unit = units[actor];
        follow_node_437790(data(unit.controller), data(unit.order), at<void*>(data(unit.order), 0x1c));
    }
    void child_notification() {
        const int child_ids[] = {4000, 4001};
        members(data(child), child_ids, 2);
        child_lists[static_cast<uint8_t*>(data(source)) + 8] = {data(child)};
    }
};

void full_destination_yields() {
    Fixture f;
    const auto source_before = f.source.bytes;
    const auto destination_before = f.destination.bytes;
    CHECK(targets_notify_43f190(data(f.source), data(f.destination)) == 2);
    CHECK(messages.size() == 1 && lookups.size() == 1);
    CHECK(messages.front().kind == 0x337 && messages.front().argument == data(f.destination));
    CHECK(f.source.bytes == source_before && f.destination.bytes == destination_before);
    CHECK(at<void*>(data(f.units[0].controller), 0x10c) == data(f.source));
    CHECK(at<void*>(data(f.units[1].controller), 0x10c) == data(f.source));
    CHECK(at<int>(data(f.destination), 0x98) == 20);
}

void successful_and_duplicate_transfers() {
    {
        Fixture f(17);
        at<uint32_t>(data(f.units[0].controller), 0x5c) = 0x1234c0u;
        CHECK(targets_notify_43f190(data(f.source), data(f.destination)) == 0);
        CHECK(messages.size() == 2 && lookups.size() == 2);
        CHECK(members(data(f.source)).empty());
        CHECK(at<int>(data(f.destination), 0x98) == 19);
        CHECK(at<int>(data(f.destination), 0x48 + 17 * 4) == 2718);
        CHECK(at<int>(data(f.destination), 0x48 + 18 * 4) == 2722);
        CHECK(at<void*>(data(f.units[0].controller), 0x10c) == data(f.destination));
        CHECK(at<void*>(data(f.units[1].controller), 0x10c) == data(f.destination));
        CHECK(at<int>(data(f.units[0].controller), 0xf8) == 1);
        CHECK(at<uint32_t>(data(f.units[0].controller), 0x5c) == 0x123480u);
    }
    {
        Fixture f;
        at<int>(data(f.destination), 0x48) = 2718;
        const auto destination_before = f.destination.bytes;
        CHECK(targets_notify_43f190(data(f.source), data(f.destination)) == 1);
        CHECK(messages.size() == 2);
        CHECK(members(data(f.source)) == std::vector<int>{2722});
        CHECK(f.destination.bytes == destination_before);
        CHECK(at<void*>(data(f.units[0].controller), 0x10c) == data(f.destination));
        CHECK(at<void*>(data(f.units[1].controller), 0x10c) == data(f.source));
    }
}

void unavailable_and_nonprogress_callbacks() {
    for (bool missing : {false, true}) {
        Fixture f;
        const int only[] = {2718};
        members(data(f.source), only, 1);
        if (missing) unit_ids.erase(2718);
        else at<int>(data(f.units[0].object), 0xcc) = 0;
        CHECK(targets_notify_43f190(data(f.source), data(f.destination)) == 0);
        CHECK(messages.empty() && lookups.size() == 1);
        CHECK(members(data(f.source)).empty());
        CHECK(at<int>(data(f.destination), 0x98) == 20);
    }
    for (Reply outcome : {Reply::reject, Reply::rotate}) {
        Fixture f(17);
        reply = outcome;
        const auto destination_before = f.destination.bytes;
        CHECK(targets_notify_43f190(data(f.source), data(f.destination)) == 2);
        CHECK(messages.size() == 1 && lookups.size() == 1);
        CHECK(at<int>(data(f.source), 0x98) == 2);
        CHECK(at<int>(data(f.source), 0x48) == (outcome == Reply::rotate ? 2722 : 2718));
        CHECK(f.destination.bytes == destination_before);
    }
}

void coordinator_retries_until_source_drains() {
    Fixture f;
    f.child_notification();
    for (int tick = 0; tick < 3; ++tick) {
        f.follow();
        CHECK(deleted_orders.empty());
        CHECK(at<int>(data(f.units[2].controller), 0xf8) == 4);
        CHECK(at<void*>(data(f.units[2].controller), 0x10c) == data(f.destination));
        CHECK(at<void*>(data(f.units[2].order), 0x1c) == data(f.source));
        CHECK(at<void*>(data(f.units[0].order), 0x1c) == data(f.child));
        CHECK(at<int>(data(f.source), 0x98) == 2);
        CHECK(messages.size() == static_cast<std::size_t>((tick + 1) * 2));
    }
    CHECK(route_calls == 0 && stop_calls == 0);
    CHECK(at<uint32_t>(data(f.units[2].controller), 0x58) == 0x20001u);
    CHECK(at<int>(data(f.units[2].controller), 0x70) == 0);
    CHECK(array_remove_43ee40(data(f.destination), 2732) == 1);
    f.follow();
    CHECK(deleted_orders.empty());
    CHECK(members(data(f.source)) == std::vector<int>{2722});
    CHECK(at<int>(data(f.destination), 0x98) == 20);
    CHECK(at<void*>(data(f.units[0].controller), 0x10c) == data(f.destination));
    CHECK(at<void*>(data(f.units[1].controller), 0x10c) == data(f.source));
    CHECK(array_remove_43ee40(data(f.destination), 2736) == 1);
    f.follow();
    CHECK(deleted_orders == std::vector<void*>{data(f.units[2].order)});
    CHECK(members(data(f.source)).empty());
    CHECK(at<int>(data(f.destination), 0x98) == 20);
    CHECK(at<void*>(data(f.units[1].controller), 0x10c) == data(f.destination));
    CHECK(route_calls == 0 && warning_calls == 0);
}

void transferred_coordinator_does_not_restart_movement() {
    Fixture f(19);
    f.follow(0);
    CHECK(members(data(f.source)) == std::vector<int>{2722});
    CHECK(at<void*>(data(f.units[0].controller), 0x10c) == data(f.destination));
    CHECK(at<int>(data(f.units[0].controller), 0xf8) == 4);
    CHECK(deleted_orders.empty());
    CHECK(messages.size() == 2);
    f.follow(0);
    CHECK(messages.size() == 3 && route_calls == 0);
    CHECK(at<int>(data(f.units[0].controller), 0xf8) == 4);
    CHECK(deleted_orders.empty());
    CHECK(array_remove_43ee40(data(f.destination), 2732) == 1);
    f.follow(0);
    CHECK(members(data(f.source)).empty());
    CHECK(deleted_orders == std::vector<void*>{data(f.units[0].order)});
    CHECK(route_calls == 0);
}

void reassigned_follow_order_starts_its_own_movement() {
    // All accepted, one accepted, or both rejected. A child always takes priority.
    for (int destination_count : {18, 19, 20}) {
        Fixture f(destination_count);
        f.child_notification();
        f.follow(0);
        CHECK(at<void*>(data(f.units[0].order), 0x1c) == data(f.child));
        CHECK(at<int>(data(f.units[0].controller), 0xf8) == 1);
        CHECK(deleted_orders.empty());
        CHECK(at<int>(data(f.source), 0x98) == destination_count - 18);
        CHECK(at<int>(data(f.destination), 0x98) == 20);
        CHECK(at<void*>(data(f.units[0].controller), 0x10c) ==
              (destination_count < 20 ? data(f.destination) : data(f.source)));
        CHECK(at<void*>(data(f.units[1].controller), 0x10c) ==
              (destination_count == 18 ? data(f.destination) : data(f.source)));
        CHECK(messages.size() == (destination_count == 20 ? 2u : 3u));
        CHECK(messages.front().kind == 0x33a && messages.front().argument == data(f.child));
        CHECK(route_calls == 0);
        const auto dispatches = messages.size();
        f.follow(0);
        CHECK(route_calls == 1);
        CHECK(route_target == static_cast<uint8_t*>(data(f.child)) + 0x28);
        CHECK(at<int>(data(f.units[0].controller), 0xf8) == 2);
        CHECK(messages.size() == dispatches && deleted_orders.empty());
    }
}

void normal_follow_phases_and_early_completion() {
    {
        Fixture f;
        void* actor = data(f.units[2].controller);
        void* object = data(f.units[2].object);
        void* source = data(f.source);
        members(source, nullptr, 0);
        at<int>(actor, 0xf8) = 1;
        at<int>(source, 0x34) = 123;
        at<float>(source, 0x28) = 10.0f;
        at<float>(source, 0x2c) = 20.0f;
        at<float>(source, 0x30) = 30.0f;
        at<float>(object, 0x20) = 1.0f;
        at<float>(object, 0x24) = 2.0f;
        at<float>(object, 0x28) = 3.0f;
        f.follow();
        CHECK(route_calls == 1 && route_target == static_cast<uint8_t*>(source) + 0x28);
        CHECK(at<int>(actor, 0xf8) == 2 && deleted_orders.empty());
        CHECK(at<int>(data(f.units[2].body), 0x50) == 123);
        at<uint32_t>(actor, 0x58) |= 0x10000u;
        f.follow();
        CHECK(at<int>(actor, 0xf8) == 2 && stop_calls == 0);
        at<uint32_t>(actor, 0x58) &= ~0x10000u;
        f.follow();
        CHECK(at<int>(actor, 0xf8) == 4 && stop_calls == 1);
        CHECK(at<float>(actor, 0x9c) == 9.0f && at<float>(actor, 0xa0) == 18.0f);
        CHECK(at<float>(actor, 0xa4) == 27.0f);
        CHECK(at<int>(actor, 0x60) == 8 && at<int>(actor, 0x64) == 1);
        f.follow();
        CHECK(messages.empty() && deleted_orders.empty());
        at<uint32_t>(actor, 0x5c) &= ~0x40u;
        f.follow();
        CHECK(deleted_orders == std::vector<void*>{data(f.units[2].order)});
        CHECK(messages.empty());
    }
    for (int reason = 0; reason < 4; ++reason) {
        Fixture f;
        void* actor = data(f.units[2].controller);
        if (reason == 0) pointer(data(f.units[2].order), 0x1c, nullptr);
        if (reason == 1) pointer(data(f.source), 0x10, nullptr);
        if (reason == 2) at<int>(data(f.source), 0x20) = 1;
        if (reason == 3) { at<int>(actor, 0xf8) = 1; route_result = 0; }
        f.follow();
        CHECK(deleted_orders == std::vector<void*>{data(f.units[2].order)});
        CHECK(messages.empty() && at<int>(data(f.source), 0x98) == 2);
    }
}
} // namespace

int main() {
    full_destination_yields();
    successful_and_duplicate_transfers();
    unavailable_and_nonprogress_callbacks();
    coordinator_retries_until_source_drains();
    transferred_coordinator_does_not_restart_movement();
    reassigned_follow_order_starts_its_own_movement();
    normal_follow_phases_and_early_completion();
#if UINTPTR_MAX == UINT32_MAX
    const char* mode = "Win32 native offsets, corrected production functions, modeled receiver boundary";
#else
    const char* mode = "corrected production functions; portable pointer fixture, not Win32 ABI";
#endif
    std::printf("FW target transfer: %d checks, %d failures (%s).\n", transfer_checks, transfer_failures, mode);
    return transfer_failures ? 1 : 0;
}
