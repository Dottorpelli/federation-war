#pragma once
#include "fw_animation_tracks.h"
#include <cstdint>
#include <cstdio>
#include <cstring>

#if UINTPTR_MAX == UINT32_MAX
namespace fw_track_fixture {
using u32 = uint32_t;
template<class T = int> T& at(void* p, int offset) {
    return *reinterpret_cast<T*>(static_cast<uint8_t*>(p) + offset);
}
namespace re { inline void log(const char*, ...) {} }
alignas(4) uint8_t types[0x60]{}, animations[0xb4]{};
uint8_t* g_spw_types = types;
uint8_t* g_anim_table = animations;
void* g_main_heap = nullptr;
void* g_dat_5bc1cc = nullptr;
void* g_dat_5bc1d0 = nullptr;
float x87_sub_mul_w161(float time, float k, float m) { return (time-k)*m; }
float x87_lerp_scale_w161(float a, float b, float t, float s) { return (a+(b-a)*t)*s; }
// Every rotation in this fixture is the identity.
void quat_nlerp_53cde0(const float* a, float* b, float* out, float t) {
    for (int i=0; i<4; ++i) out[i] = a[i] + (b[i]-a[i])*t;
}
void quat_mul_53cef0(const float* a, const float*, float* out) { std::memmove(out,a,16); }
#include "fw_tracks_extract.h"

bool run() {
    // One part, two native groups. Each group has a (count, pointer)
    // pair followed by its own key words. The second ends at the sections.
    alignas(4) uint8_t block[0x138]{}, obj[0x16c]{}, storage[4*0x14]{};
    auto* slots = storage + 0x14; // spare slots on either side detect invalid writes
    u32 bone[0x4c/4]{};
    float positions[3][3]{{1,2,3},{5,6,7},{9,10,11}};
    float rotations[3][6]{{0,0,0,1,0,0.125f},{0,0,0,1,8,0.125f},{0,0,0,1,16,0}};
    g_dat_5bc1cc = positions;
    g_dat_5bc1d0 = rotations;
    fw_tracks::positions = fw_tracks::rotations = 3;
    auto* type = g_spw_types;
    at<u32>(g_anim_table,0xa4) = 1;
    at<u32>(block,0) = sizeof(block);
    at<u32>(type,0x1c) = at<u32>(block,0x18) = 2;
    at<u32>(type,0x20) = at<u32>(block,0x1c) = 1;
    at<u32>(type,0x24) = at<u32>(block,0x20) = 1;
    at<u32>(type,0x30) = at<u32>(type,0x38) = at<u32>(type,0x54) = 1;
    at<float>(type,0x58) = 2.f;
    at<uint8_t*>(type,0x5c) = block;
    at<uint8_t*>(type,0x28) = block+0xac;
    at<uint8_t*>(type,0x2c) = block+0x44;
    at<u32>(block,0xac) = 1;
    at<uint8_t*>(block,0xac+12) = block+0xbc;
    at<uint8_t*>(obj,0xe0) = slots;
    at<u32*>(obj,0xe4) = bone;
    uint8_t* refs[2]{block+0x44,block+0x68};
    for (int i=0; i<2; ++i) {
        at<uint8_t**>(slots,i*0x14+4) = &refs[i];
        at<u32>(slots,i*0x14+16) = 1;
        at<u32>(refs[i],0x1c) = 16;
        at<uint8_t*>(refs[i],0x20) = block+(i ? 0xa0 : 0x8c);
    }
    u32& count = at<u32>(block,0x8c);
    uint8_t*& keys = at<uint8_t*>(block,0x90);
    count = 3;
    keys = block+0x94;
    at<u32>(keys,4) = 0x10001;
    at<u32>(keys,8) = 0x20002;
    at<u32>(block,0xa0) = 1;
    at<uint8_t*>(block,0xa4) = block+0xa8;
    at<u32>(block,0xa8) = 0x20000;
    bone[2] = UINT32_MAX;
    auto sample = [&](float time) {
        at<float>(slots,8) = time;
        anim_track_sample_53f5d0(obj,bone,nullptr,nullptr);
        return at<float>(bone,0x1c);
    };
    auto unchanged = [&]() {
        u32 saved[8];
        std::memcpy(saved,bone+7,sizeof(saved));
        sample(4.f);
        return std::memcmp(saved,bone+7,sizeof(saved)) == 0;
    };
    int failures = 0;
    auto check = [&](bool ok, int line) {
        if (!ok) { ++failures; std::printf("Animation track failure at line %d\n",line); }
    };
    fw_tracks::remember(0,block,sizeof(block));
    check(sample(4.f)==6.f && sample(12.f)==14.f && bone[3]==1,__LINE__);
    check(sample(16.f)==18.f && bone[3]==2,__LINE__);
    check(sample(4.f)==6.f && bone[3]==0,__LINE__);
    bone[3] = UINT32_MAX;
    check(sample(12.f)==14.f,__LINE__);
    count = 0;
    check(unchanged(),__LINE__);
    count = 2;
    keys = block+0x9c; // first word exists, second crosses into the next channel
    check(unchanged(),__LINE__);
    keys = block+0x94;
    count = 4; // fourth word belongs to the next group's pair
    check(unchanged(),__LINE__);
    count = UINT32_MAX;
    check(unchanged(),__LINE__);
    bone[2] = 1;
    check(sample(4.f)==18.f,__LINE__);
    bone[2] = UINT32_MAX;
    count = 3;
    keys = nullptr;
    check(unchanged(),__LINE__);
    keys = block+sizeof(block)-4;
    check(unchanged(),__LINE__);
    keys = block+0x95;
    check(unchanged(),__LINE__);
    keys = block+0x94;
    bone[0] = 1;
    check(unchanged(),__LINE__);
    bone[0] = 0;
    bone[1] = 2;
    check(unchanged(),__LINE__);
    bone[1] = 0;
    bone[3] = 0;
    at<u32>(keys,8) = 0x20003;
    check(unchanged(),__LINE__);
    at<u32>(keys,8) = 0x20002;
    at<u32>(keys,0) = 3;
    check(unchanged(),__LINE__);
    at<u32>(keys,0) = 0x30000;
    check(unchanged(),__LINE__);
    at<u32>(keys,0) = 0;
    fw_tracks::forget(0);
    check(unchanged(),__LINE__);
    fw_tracks::remember(0,block,sizeof(block));
    check(sample(4.f)==6.f,__LINE__);
    auto select = [&](int idx) {
        return spw_entries_set_fields_flags_5405b0(obj,idx,UINT32_MAX,0,0,9,0x3f800000);
    };
    check(select(-1)==0 && select(2)==0,__LINE__);
    check(!at<u32>(storage,16) && !at<u32>(storage,3*0x14+16),__LINE__);
    check(select(1)==1 && bone[1]==1 && at<u32>(slots,0x14+16)==9,__LINE__);
    alignas(8) uint8_t pool_memory[1024]{};
    auto* pool = ::re::heap::init(pool_memory, sizeof(pool_memory), "FW tracks");
    auto* data = ::re::heap::alloc(pool, 3 * 0x24, 0);
    check(fw_tracks::allocation(pool,data,3,0x24),__LINE__);
    check(!fw_tracks::allocation(pool,data,4,0x24),__LINE__);
    check(!fw_tracks::allocation(pool,block,1,0x24),__LINE__);
    ::re::heap::free(data);
    check(!fw_tracks::allocation(pool,data,1,0x24),__LINE__);
    fw_tracks::forget(0);
    fw_tracks::positions = fw_tracks::rotations = 0;
    g_dat_5bc1cc = g_dat_5bc1d0 = nullptr;
    std::printf("FW animation tracks: two channels, rewind and invalid references, %d failures.\n",failures);
    return !failures;
}
} // namespace fw_track_fixture
#endif
