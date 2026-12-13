// Win32 integration of bodies extracted from the patched production source.
// Only engine/global memory, the renderer and unit messages are test doubles.
#include "fw_platoon_layout.h"
#include "fw_platoon_debrief.h"
#include "fw_equipment_layout.h"
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <vector>

namespace {
using std::uint8_t;
using std::uint16_t;
using std::uint32_t;
int checks = 0;
void check(bool value, int line) {
    ++checks;
    if (!value) {
        std::fprintf(stderr, "Extracted native platoon check failed at line %d\n", line);
        std::exit(1);
    }
}
#define CHECK(value) check((value), __LINE__)
static_assert(sizeof(void*) == 4, "Extracted native platoon tests require Win32");
template<class T = int> T& at(void* p, int offset) {
    return *reinterpret_cast<T*>(static_cast<uint8_t*>(p) + offset);
}
template<class T = int> T& at(int p, int offset) {
    return at<T>(reinterpret_cast<void*>(static_cast<std::uintptr_t>(p)), offset);
}
void* x7_ptr(int value) { return reinterpret_cast<void*>(static_cast<std::uintptr_t>(value)); }
const char* str_at(int value) { return reinterpret_cast<const char*>(static_cast<std::uintptr_t>(value)); }
int pointer(void* value) { return static_cast<int>(reinterpret_cast<std::uintptr_t>(value)); }
std::map<void*, int> allocations;
int freed = 0;
int fatal = 0;
void* heap_alloc_zero(int, int size) {
    auto* const raw = static_cast<uint8_t*>(std::malloc(static_cast<std::size_t>(size) + 32));
    CHECK(raw != nullptr);
    std::memset(raw, 0xa5, static_cast<std::size_t>(size) + 32);
    std::memset(raw + 16, 0, static_cast<std::size_t>(size));
    allocations.emplace(raw + 16, size);
    return raw + 16;
}
int heap_free(void* value) {
    const auto found = allocations.find(value);
    CHECK(found != allocations.end());
    const auto* const data = static_cast<const uint8_t*>(value);
    for (int i = 0; i < 16; ++i) {
        CHECK(data[i - 16] == 0xa5);
        CHECK(data[found->second + i] == 0xa5);
    }
    allocations.erase(found);
    std::free(static_cast<uint8_t*>(value) - 16);
    ++freed;
    return 0;
}
int heap_free_4aee60(int value) { return heap_free(x7_ptr(value)); }
void* unit_new_4aef70() {
    void* const soldier = heap_alloc_zero(0, fw031::equipment::allocation_size);
    fw031::equipment::initialize_extra(soldier);
    return soldier;
}
void bt_fatal(const char*, ...) { ++fatal; }
void bt_log(const char*, ...) {}
int find_in_table(void* p, int offset, int count, int value) {
    for (int i = 0; i < count; ++i) if (at(p, offset + i * 4) == value) return i;
    return -1;
}
int count_nonzero(void* p, int offset, int count) {
    int n = 0;
    for (int i = 0; i < count; ++i) if (at(p, offset + i * 4)) ++n;
    return n;
}
std::map<uint32_t, std::array<uint32_t, 2>> globals;
alignas(4) std::array<std::array<uint8_t, 0x180>, 64> bodies{};
alignas(4) std::array<uint8_t, 0x20> owner{};
std::array<bool, 64> dead{};
std::array<std::vector<int>, 9> programs;
std::array<std::vector<int>, 64> equipment_attachments;
void* active = nullptr;
int created = 0;
int memberships = 0;
int resets = 0;
int global_5b7ec4_get() { return 77; }
int global_5b7e90_field_94_4f0290() { return pointer(active); }
uint8_t* send_11b_49adc0() { return owner.data(); }
void* send_11a_49ad60(int id) {
    return id >= 1000 && id < 1064 ? bodies[static_cast<std::size_t>(id - 1000)].data() : nullptr;
}
int input_dispatch(int target, int message, int a, int) {
    if (message == 0x11a) return pointer(send_11a_49ad60(a));
    if (message == 0x21c)
        return target >= 2000 && target < 2064 && dead[static_cast<std::size_t>(target - 2000)] ? 1 : 0;
    if (message == 0x11f) ++memberships;
    if (message == 0x11e) ++resets;
    if (message == 0x240) {
        CHECK(target >= 2000 && target < 2064);
        equipment_attachments[static_cast<std::size_t>(target - 2000)].push_back(a);
        return 1;
    }
    return 0;
}
int last_not_minus1_of3_at48_4aea90(int unit) { return at(unit, 0x48); }
uint8_t* dispatch_113_49ade0(int* data, int) {
    CHECK(created < 64);
    auto* const body = bodies[static_cast<std::size_t>(created)].data();
    at(body, 0x10) = 1000 + created;
    at(body, 0x14) = 1;
    at(body, 0x1c) = data[0];
    at(body, 0xcc) = 2000 + created;
    ++created;
    return body;
}
void add_slot_block_4b1470(void*, float* block) {
    for (int i = 0; i < 7; ++i) block[i] = 1.0f;
}
int slots_swap_best_count6_all_4b0850(int) { return 0; }
void prog0_setup_48ec20(int) {}
void dispatch_723_if_marked_4a7270() {}
int send_12f_48dc90(int, int name) { return name == 0x56ac58 ? 100 : 100 + name; }
void fn_48e9d0(int, uint8_t* program, uint8_t** units, uint32_t count) {
    const int id = pointer(program) - 100;
    CHECK(id >= 0 && id < 9);
    auto& result = programs[static_cast<std::size_t>(id)];
    result.clear();
    for (uint32_t i = 0; i < count; ++i) result.push_back(at(units[i], 0x10));
}
}

namespace re {
template<class T> T& global(uint32_t address) {
    return *reinterpret_cast<T*>(globals[address].data());
}
}

#include "fw_platoon_native_extract.h"

int main() {
    using namespace fw031::platoon;
    namespace equipment = fw031::equipment;
    for (int key = 1; key <= 9; ++key)
        re::global<uint32_t>(0x56bd10u + static_cast<uint32_t>(key) * 4) = static_cast<uint32_t>(key);

    // Allocate and populate every owner, including the final specialist.
    auto* const platoon = static_cast<uint8_t*>(platoon_new_4aedc0());
    CHECK(allocations[platoon] == allocation_size);
    for (int i = 0; i < total_count; ++i) {
        void* const unit = unit_new_4aef70();
        at<void*>(platoon, slot_offset(i)) = unit;
        std::memset(unit, i + 1, equipment::allocation_size);
        at(unit, 0x40) = i;
        at(unit, 0x44) = 0;
        at(unit, 0x48) = i >= specialist_first ? 0x78 : 0x7a;
        equipment::clear_loadout(unit);
        const std::array<int, 4> devices{{0xc3, 0xc4, 0xcb, 0xcc}};
        for (int device = 0; device < equipment::device_count; ++device) {
            const int type = devices[static_cast<std::size_t>((i + device) % equipment::device_count)];
            CHECK(equipment::write_device(unit, device, type));
            CHECK(equipment::set_device_used(unit, device, (i & (1 << device)) != 0));
        }
    }
    for (int i = 0; i < upgrade_count; ++i) at(platoon, upgrade_offset + i * 4) = 10000 + i;
    at(platoon,arsenal_offset)=3;
    at(platoon,modules_offset)=3;
    CHECK(count_used_table164_4b0210(platoon) == reserve_count);
    CHECK(count_used_table1f4_4b0590(platoon) == ordinary_count);
    CHECK(count_used_table23c_4b05b0(platoon) == specialist_count);
    CHECK(find_free_slot_table164_4b0190(platoon) == -1);
    CHECK(find_free_slot_36_4b0050(platoon, 1) == -1);
    CHECK(find_free_slot_table23c_4b01b0(platoon) == -1);
    CHECK(first_free_slot_23c_4b01e0(platoon, 1000000) == -1);
    CHECK(array164_get_4b0650(platoon, -1) == 0);
    CHECK(array164_get_4b0650(platoon, 64) == 0);
    std::array<uint8_t, allocation_size> snapshot{};
    std::memcpy(snapshot.data(), platoon, allocation_size);
    swap_slots_164_4b08a0(platoon, -1, 0);
    swap_slots_164_4b08a0(platoon, 63, 64);
    CHECK(std::memcmp(snapshot.data(), platoon, allocation_size) == 0);
    for (int i = 0; i < total_count; ++i) {
        const int unit = at(platoon, slot_offset(i));
        CHECK(find_slot_table164_4b0010(platoon, unit) == i);
        CHECK(slot_by_field40_164_4b03a0(platoon, i) == unit);
        CHECK(slot_by_field40_from_24_4b03e0(platoon, i) == (i >= reserve_count ? unit : 0));
    }

    // An actual native clone must own 64 different deep copies and all upgrades.
    auto* const clone = static_cast<uint8_t*>(platoon_clone_4b14f0(platoon));
    CHECK(allocations[clone] == allocation_size);
    for (int i = 0; i < total_count; ++i) {
        const auto* const a = at<uint8_t*>(platoon, slot_offset(i));
        const auto* const b = at<uint8_t*>(clone, slot_offset(i));
        CHECK(a != b);
        CHECK(allocations[at<void*>(clone, slot_offset(i))] == equipment::allocation_size);
        CHECK(std::memcmp(a, b, equipment::allocation_size) == 0);
        for (int device = 0; device < equipment::device_count; ++device) {
            CHECK(equipment::read_device(a, device) == equipment::read_device(b, device));
            CHECK(equipment::device_used(b, device) == ((i & (1 << device)) != 0));
        }
    }
    for (int i = 0; i < upgrade_count; ++i) CHECK(at(clone, upgrade_offset + i * 4) == 10000 + i);
    CHECK(at(clone,arsenal_offset)==3&&at(platoon,arsenal_offset)==3);
    CHECK(at(clone,modules_offset)==3&&at(platoon,modules_offset)==3);
    const int before_free = freed;
    obj_free_with_slots_4aee70(clone);
    CHECK(freed - before_free == total_count + 1);
    CHECK(allocations.size() == static_cast<std::size_t>(total_count + 1));

    // The real spawn loop dispatches each of the 28 slots and stores live IDs.
    active = platoon;
    alignas(4) std::array<uint8_t, 0x98> mission{};
    at<void*>(mission.data(), 0x94) = platoon;
    std::memset(mission_results(), 0xff, result_bytes);
    CHECK(misscont_create_units_4f00e0(mission.data()) == pointer(platoon));
    CHECK(created == deployed_count);
    CHECK(memberships == deployed_count);
    CHECK(resets == 1);
    for (int i = 0; i < deployed_count; ++i) {
        const auto* const soldier = at<uint8_t*>(platoon, slot_offset(deployed_slot(i)));
        CHECK(at(at(platoon, slot_offset(deployed_slot(i))), 0x40) == 1000 + i);
        const auto& attached = equipment_attachments[static_cast<std::size_t>(i)];
        CHECK(attached.size() == static_cast<std::size_t>(equipment::device_count));
        for (int device = 0; device < equipment::device_count; ++device)
            CHECK(attached[static_cast<std::size_t>(device)] == equipment::read_device(soldier, device));
        // The native actor's live HP and the Soldier's portrait occupy
        // different records at the same offset. Keep them distinct here.
        at<float>(bodies[static_cast<std::size_t>(i)].data(),0x84)=i%2?0.25f:0.26f;
        std::memset(bodies[static_cast<std::size_t>(i)].data() + 0x158, i + 20, result_stride);
    }
    for (int i = 0; i < result_bytes; ++i) CHECK(mission_results()[i] == 0);
    unit_copy_all_blocks_4f26b0(platoon);
    for (int i = 0; i < result_bytes; ++i)
        CHECK(mission_results()[i] == static_cast<uint8_t>(i / result_stride + 20));

    std::array<uint8_t,debrief_allocation_size> report{};
    const uint32_t victory=1;
    initialize_debrief_results(report.data(),&victory);
    for(int i=0;i<deployed_count;++i) CHECK(debrief_endurance(report.data(),i)==(i%2!=0));
    // A recovered trooper and a recycled ID must both lose earlier credit.
    at<float>(bodies[1].data(),0x84)=1.f;
    at(bodies[3].data(),0x10)=9999;
    unit_copy_all_blocks_4f26b0(platoon);
    initialize_debrief_results(report.data(),&victory);
    CHECK(!debrief_endurance(report.data(),1)&&!debrief_endurance(report.data(),3));
    CHECK(debrief_endurance(report.data(),27));
    at(bodies[3].data(),0x10)=1003;

    // Program 0 is all 28. Programs 1..4 are disjoint 6+1 memberships.
    progs_assign_units_48f270(77, platoon);
    CHECK(programs[0].size() == 28);
    for (int squad = 0; squad < 4; ++squad) {
        const auto& units = programs[static_cast<std::size_t>(squad + 1)];
        CHECK(units.size() == 7);
        for (int member = 0; member < 7; ++member)
            CHECK(units[static_cast<std::size_t>(member)] == 1000 + squad_member(squad, member));
        CHECK(programs[static_cast<std::size_t>(squad + 5)].size() == 1);
        CHECK(programs[static_cast<std::size_t>(squad + 5)][0] == 1024 + squad);
    }
    dead[27] = true;
    progs_assign_units_48f270(77, platoon);
    CHECK(programs[0].size() == 27);
    CHECK(programs[4].size() == 6);
    CHECK(programs[8].empty());
    dead[27] = false;

    // A narrative specialist cannot overwrite a full slot/upgrades; a freed
    // fourth specialist slot becomes assignable through the real native hook.
    void* const old_last = at<void*>(platoon, slot_offset(63));
    void* const story = unit_new_4aef70();
    at(story, 0x40) = 1030;
    at(story, 0x44) = 0;
    at(bodies[30].data(), 0x1c) = 0x78;
    at(bodies[30].data(), 0x14) = 1;
    CHECK(unit_slot_assign_4f1fa0(static_cast<uint8_t*>(story)) == 0);
    CHECK(at<void*>(platoon, slot_offset(63)) == old_last);
    at<void*>(platoon, slot_offset(63)) = nullptr;
    CHECK(find_free_slot_table23c_4b01b0(platoon) == 63);
    CHECK(first_free_slot_23c_4b01e0(platoon, 3) == -1);
    CHECK(first_free_slot_23c_4b01e0(platoon, 4) == 63);
    CHECK(unit_slot_assign_4f1fa0(static_cast<uint8_t*>(story)) == 1);
    CHECK(at<void*>(platoon, slot_offset(63)) == story);
    for (int i = 0; i < upgrade_count; ++i) CHECK(at(platoon, upgrade_offset + i * 4) == 10000 + i);
    heap_free(old_last);

    // The fourth ordinary squad is also available to native recruitment.
    void* const old_ordinary = at<void*>(platoon, slot_offset(59));
    at<void*>(platoon, slot_offset(59)) = nullptr;
    CHECK(find_free_slot_36_4b0050(platoon, 0) == 59);
    CHECK(find_free_slot_36_4b0050(platoon, 1) == 59);
    at(old_ordinary, 0x40) = 1031;
    at(bodies[31].data(), 0x1c) = 0x7a;
    CHECK(unit_slot_assign_4f1fa0(static_cast<uint8_t*>(old_ordinary)) == 1);
    CHECK(at<void*>(platoon, slot_offset(59)) == old_ordinary);
    CHECK(fatal == 0);
    obj_free_with_slots_4aee70(platoon);
    CHECK(allocations.empty());
    std::printf("Extracted native platoon: %d checks passed\n", checks);
}
