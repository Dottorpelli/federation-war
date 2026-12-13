#include "fw_platoon_campaign.h"
#include "fw_platoon_story_rules.h"
#include "fw_operation_catalog.h"

#include <array>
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
        std::fprintf(stderr, "Campaign check failed at %d: %s\n", line, expression);
        std::exit(1);
    }
}
}
#define CHECK(expression) check((expression), __LINE__, #expression)

int main() {
    using namespace fw031::platoon_campaign;
    struct Expected { const char* name; int ordinary; int specialists; int reserve_ordinary; int reserve_specialists; };
    constexpr std::array<Expected, 21> expected{{
        {"C1M2",12,0,0,0}, {"C1M3",12,0,5,1},
        {"C1M4",14,1,0,0}, {"C1M5",14,1,0,0},
        {"C1M6",16,2,1,0}, {"C1M7",16,2,1,0},
        {"C2M1",18,2,1,0}, {"C2M2",18,2,0,0}, {"C2M3",18,2,1,0},
        {"C2M4",20,3,4,0}, {"C2M5",18,3,6,0}, {"C2M6",20,3,2,1},
        {"C2M7",22,3,1,0}, {"C3M1",22,3,1,0}, {"C3M2",22,3,0,0},
        {"C3M3",22,3,0,1}, {"C3M4",24,3,0,1}, {"C3M5",24,3,0,1},
        {"C3M6",24,4,0,0}, {"C3M7",24,4,0,0}, {"ENDGAME",24,4,0,0},
    }};
    int last_stage = -1;
    int last_ordinary = 0;
    int last_specialists = 0;
    for (const auto& entry : expected) {
        const Limits result = limits_for_mission(entry.name, 18, 3);
        CHECK(result.known && !result.tutorial);
        CHECK(result.ordinary == entry.ordinary);
        CHECK(result.specialists == entry.specialists);
        CHECK(result.reserve_ordinary == entry.reserve_ordinary);
        CHECK(result.reserve_specialists == entry.reserve_specialists);
        CHECK(result.ordinary + result.reserve_ordinary <= ordinary_capacity);
        CHECK(result.specialists + result.reserve_specialists <= specialist_capacity);
        CHECK(result.stage >= last_stage);
        CHECK(result.unlocked_ordinary >= last_ordinary);
        CHECK(result.unlocked_specialists >= last_specialists);
        last_stage = result.stage;
        last_ordinary = result.unlocked_ordinary;
        last_specialists = result.unlocked_specialists;
        std::string lower = entry.name;
        for (char& c : lower) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
        CHECK(limits_for_mission(lower, 1, 0).ordinary == entry.ordinary);
        CHECK(!limits_for_mission(std::string(entry.name) + "x", 7, 2).known);
    }
    CHECK(last_ordinary == 24 && last_specialists == 4 && last_stage == 6);
    for (const auto& mission : missions) {
        if (!mission.tutorial) continue;
        for (int ordinary = 0; ordinary <= 18; ++ordinary) {
            const auto result = limits_for_mission(mission.name, ordinary, 0);
            CHECK(result.known && result.tutorial && result.stage == -1);
            CHECK(result.ordinary == ordinary && result.specialists == 0);
            CHECK(result.reserve_ordinary == 0 && result.reserve_specialists == 0);
        }
    }
    for (const char* unknown : {"", "C4M1", "missions/c3m6", " C3M6", "C3M6 ", "C1M1"}) {
        const auto result = limits_for_mission(unknown, 13, 2);
        CHECK(!result.known && !result.tutorial && result.stage == -1);
        CHECK(result.ordinary == 13 && result.specialists == 2);
    }
    const auto bounded_result = limits_for_mission("custom", -1, 1000);
    CHECK(bounded_result.ordinary == 0 && bounded_result.specialists == 4);
    CHECK(limits_for_mission("custom", 1000, -1).ordinary == 24);

    // Roster availability is read-only and cannot create personnel on load.
    for (int owned = -1; owned <= 70; ++owned) {
        for (int allowance = 0; allowance <= 24; ++allowance) {
            const int available = available_for_deployment(owned, allowance);
            CHECK(available >= 0 && available <= allowance);
            CHECK(available <= (owned > 0 ? owned : 0));
            CHECK(available_for_deployment(owned, allowance) == available);
        }
    }
    CHECK(available_for_deployment(std::numeric_limits<int>::max(), 24) == 24);

    ConfigOverlay overlay;
    alignas(4) std::array<std::array<std::uint8_t, config_size>, config_count> source{};
    std::array<void*, config_count> pointers{};
    for (std::size_t i = 0; i < config_count; ++i) {
        for (std::size_t byte = 0; byte < config_size; ++byte)
            source[i][byte] = static_cast<std::uint8_t>((i * 43u + byte * 17u) & 255u);
        const std::int32_t native_ordinary = 12;
        const std::int32_t native_specialists = 1;
        std::memcpy(source[i].data() + ordinary_limit_offset, &native_ordinary, 4);
        std::memcpy(source[i].data() + specialist_limit_offset, &native_specialists, 4);
    }
    const auto before = source;
    for (std::size_t i = 0; i < config_count; ++i) {
        const auto& mission = missions[i];
        void* const pointer = overlay.get(static_cast<int>(i), source[i].data(), mission.name);
        pointers[i] = pointer;
        CHECK(pointer != nullptr);
        CHECK(reinterpret_cast<std::uintptr_t>(pointer) % 4u == 0);
        CHECK((pointer == source[i].data()) == mission.tutorial);
        const auto limits = limits_for_mission(mission.name, 12, 1);
        const auto* const bytes = static_cast<const std::uint8_t*>(pointer);
        std::int32_t ordinary = 0;
        std::int32_t specialists = 0;
        std::memcpy(&ordinary, bytes + ordinary_limit_offset, 4);
        std::memcpy(&specialists, bytes + specialist_limit_offset, 4);
        CHECK(ordinary == limits.ordinary && specialists == limits.specialists);
        for (std::size_t byte = 0; byte < config_size; ++byte) {
            if (byte >= ordinary_limit_offset && byte < specialist_limit_offset + 4) continue;
            CHECK(bytes[byte] == before[i][byte]);
        }
        for (int repeat = 0; repeat < 100; ++repeat) {
            CHECK(overlay.get(static_cast<int>(i), source[i].data(), mission.name) == pointer);
            CHECK(std::memcmp(source[i].data(), before[i].data(), config_size) == 0);
        }
        for (std::size_t previous = 0; previous < i; ++previous) CHECK(pointers[previous] != pointer);
    }
    CHECK(source == before);
    CHECK(overlay.get(-1, source[0].data(), "C3M7") == source[0].data());
    CHECK(overlay.get(25, source[0].data(), "C3M7") == source[0].data());
    CHECK(overlay.get(0, nullptr, "C3M7") == nullptr);
    CHECK(overlay.get(0, source[0].data(), "custom") == source[0].data());
    CHECK(overlay.get(0, source[0].data(), "C1M1A") == source[0].data());
    source[5][0x20] ^= 0x55u;
    const auto* refreshed = static_cast<const std::uint8_t*>(overlay.get(5, source[5].data(), "C1M3"));
    CHECK(refreshed == pointers[5] && refreshed[0x20] == source[5][0x20]);

    // The seven unbound C3M1 places use native traces around the 21 authored
    // actors. Synthetic coordinates exercise clearance and rotated headings.
    {
        using namespace fw031::platoon_story;
        std::array<Pose, 28> poses{};
        for (std::size_t i = 0; i < 21; ++i)
            poses[i] = {100.0f + static_cast<float>(i % 7) * 3.0f,
                        200.0f + static_cast<float>(i / 7) * 3.0f,
                        7.0f, 0.75f + static_cast<float>(i % 3) * 0.1f};
        const auto before_placement = poses;
        Layout layout;
        CHECK(make_layout(poses.data(), 21, 0.0f, 3.0f, 1.1f, layout));
        CHECK(layout.forward_y == 1.0f && layout.forward_x == 0.0f);
        std::size_t occupied = 21;
        int calls = 0;
        for (int extra = 0; extra < 7; ++extra) {
            Pose point;
            const auto native_trace = [&calls](const Pose& anchor, const Pose& desired, Pose& result) {
                ++calls;
                CHECK(valid_pose(anchor) && desired.z == anchor.z);
                result = desired;
                result.z = 8.25f; // Native terrain, not a height invented by the adapter.
                return true;
            };
            CHECK(find_place(layout, extra, 1.1f, poses.data(), occupied, 21, native_trace, point));
            CHECK(point.z == 8.25f && clear_of(point, poses.data(), occupied));
            poses[occupied++] = point;
        }
        CHECK(occupied == 28 && calls == 7);
        CHECK(std::memcmp(poses.data(), before_placement.data(), 21u * sizeof(Pose)) == 0);

        // A terrain trace may clamp two desired destinations to the same
        // point. Reject that overlap and try a new row instead of stacking.
        int clamped_calls = 0;
        Pose resolved;
        const auto clamp_then_pass = [&](const Pose&, const Pose& desired, Pose& result) {
            result = ++clamped_calls <= 3 ? poses[0] : desired;
            return true;
        };
        CHECK(find_place(layout, 0, 1.1f, poses.data(), 21, 21, clamp_then_pass, resolved));
        CHECK(clamped_calls == 4 && clear_of(resolved, poses.data(), 21));
        const Pose sentinel{77.0f, 88.0f, 99.0f, 1.0f};
        resolved = sentinel;
        calls = 0;
        const auto rejected_trace = [&calls](const Pose&, const Pose&, Pose&) { ++calls; return false; };
        CHECK(!find_place(layout, 0, 1.1f, poses.data(), 21, 21, rejected_trace, resolved));
        CHECK(calls == 24 && std::memcmp(&resolved, &sentinel, sizeof(Pose)) == 0);
        CHECK(!find_place(layout, 7, 1.1f, poses.data(), 21, 21, rejected_trace, resolved));
        CHECK(calls == 24);

        // Rigid rotations/translations preserve the layout and clearance.
        auto rotated = before_placement;
        for (std::size_t i = 0; i < 21; ++i) {
            rotated[i].x = -before_placement[i].y + 400.0f;
            rotated[i].y = before_placement[i].x - 300.0f;
        }
        Layout rotated_layout;
        CHECK(make_layout(rotated.data(), 21, -1.0f, 0.0f, 1.1f, rotated_layout));
        const auto identity_trace = [](const Pose&, const Pose& desired, Pose& result) { result = desired; return true; };
        Pose first, second;
        CHECK(find_place(layout, 0, 1.1f, before_placement.data(), 21, 21, identity_trace, first));
        CHECK(find_place(rotated_layout, 0, 1.1f, rotated.data(), 21, 21, identity_trace, second));
        CHECK(std::abs(second.x - (-first.y + 400.0f)) < 0.0001f);
        CHECK(std::abs(second.y - (first.x - 300.0f)) < 0.0001f);
        CHECK(!make_layout(nullptr, 21, 0.0f, 1.0f, 1.1f, layout));
        CHECK(!make_layout(poses.data(), 22, 0.0f, 1.0f, 1.1f, layout));
        CHECK(!make_layout(poses.data(), 21, 0.0f, 0.0f, 1.1f, layout));
        rotated[0].x = std::numeric_limits<float>::quiet_NaN();
        CHECK(!make_layout(rotated.data(), 21, 0.0f, 1.0f, 1.1f, layout));
        Pose unpositioned{0.0f, 0.0f, 0.0f, 1.0f};
        CHECK(!make_layout(&unpositioned, 1, 0.0f, 1.0f, 1.1f, layout));

        SceneGate gate;
        int scene_a = 0, scene_b = 0;
        CHECK(gate.event(&scene_a, 8) == SceneAction::ignore);
        CHECK(gate.event(&scene_a, 1) == SceneAction::begin);
        CHECK(gate.event(&scene_b, 8) == SceneAction::ignore);
        CHECK(gate.event(&scene_a, 8) == SceneAction::update);
        CHECK(gate.event(&scene_a, 0xc13) == SceneAction::finish);
        for (int i = 0; i < 100; ++i) CHECK(gate.event(&scene_a, 8) == SceneAction::ignore);
        CHECK(gate.event(&scene_a, 2) == SceneAction::ignore);
        CHECK(gate.event(&scene_b, 1) == SceneAction::begin);
        CHECK(gate.event(&scene_b, 2) == SceneAction::finish); // Skip before natural completion.
        CHECK(gate.event(&scene_b, 8) == SceneAction::ignore);
        CHECK(gate.event(nullptr, 1) == SceneAction::ignore);
    }

    {
        namespace op=fw031::operations;
        constexpr std::array<op::Operation,3> pilot{{
            {"FW1K01","C1M2","FW1K02",12,0},
            {"FW1K02","C1M3","FW2X01",12,0},
            {"FW2X01","C1M4","",14,1}
        }};
        static_assert(op::valid_chain(pilot,"FW1K01"));
        CHECK(op::valid_chain(pilot,"FW1K01"));
        CHECK(!op::valid_chain(pilot,"FW1K02"));
        CHECK(op::find(pilot,"fw1k02")==1&&op::find(pilot,"C1M3")==-1);
        auto chain=pilot;
        chain[2].next="FW1K01";CHECK(!op::valid_chain(chain,"FW1K01"));
        chain=pilot;chain[0].next="";CHECK(!op::valid_chain(chain,"FW1K01"));
        chain=pilot;chain[0].next="C1M3";CHECK(!op::valid_chain(chain,"FW1K01"));
        chain=pilot;chain[1].id=chain[0].id;CHECK(!op::valid_chain(chain,"FW1K01"));
        chain=pilot;chain[1].ordinary=13;CHECK(!op::valid_chain(chain,"FW1K01"));
        chain=pilot;chain[1].specialists=1;CHECK(!op::valid_chain(chain,"FW1K01"));
        chain=pilot;chain[0].donor="C1M1A";CHECK(!op::valid_chain(chain,"FW1K01"));
        chain=pilot;chain[0].donor="C2M3";CHECK(!op::valid_chain(chain,"FW1K01"));
        chain=pilot;chain[0].id="fw1k01";CHECK(!op::valid_chain(chain,"FW1K01"));
        CHECK(!op::valid({"FW7K01","C2M5","",19,4})); // six story troopers need room
        CHECK(op::valid({"FW7K01","C2M5","",18,4}));
        CHECK(!op::valid({"FW7K01","C3M5","",24,4})); // story specialist
        CHECK(op::valid({"FW7K01","C3M5","",24,3}));
        CHECK(!op::valid({"FW7K01","ENDGAME","",24,4}));
        CHECK(!op::valid({"FW7K00","C3M7","",24,4}));
        for(const auto& item:pilot) {
            op::NativeRecord donor{},out{};
            donor.fill(0x5a);out.fill(0xa5);
            op::put(donor,0,static_cast<std::uint32_t>(op::donor_script_class(item.donor)));
            op::put(donor,op::name_offset,0x59647cu);
            op::put(donor,op::ordinary_offset,18);
            op::put(donor,op::specialist_offset,3);
            op::put(donor,op::medevac_offset,0);
            op::put(donor,op::airstrike_offset,2);
            const auto donor_snapshot=donor;
            CHECK(op::make_native_record(item,donor,0x12345678u,out));
            CHECK(donor==donor_snapshot);
            CHECK(op::word(out,op::name_offset)==0x12345678u);
            CHECK(op::word(out,op::ordinary_offset)==static_cast<std::uint32_t>(item.ordinary));
            CHECK(op::word(out,op::specialist_offset)==static_cast<std::uint32_t>(item.specialists));
            CHECK(op::word(out,op::medevac_offset)==0&&op::word(out,op::airstrike_offset)==2);
            for(std::size_t i=0;i<out.size();++i) {
                if((i>=op::name_offset&&i<op::name_offset+4)||
                   (i>=op::ordinary_offset&&i<op::specialist_offset+4)) continue;
                CHECK(out[i]==donor_snapshot[i]);
            }
            const auto accepted=out;
            CHECK(!op::make_native_record(item,donor,0,out)&&out==accepted);
            CHECK(!op::make_native_record(item,donor,op::word(donor,op::name_offset),out)&&out==accepted);
            op::put(donor,0,99);
            CHECK(!op::make_native_record(item,donor,0x12345678u,out)&&out==accepted);
        }
    }

    std::printf("Platoon campaign: PASS (%d checks; 25 missions, config copies, story lifecycle, separate operation catalog and donor record contract)\n", checks);
}
