// Actual native D3D batch acquisition, allocation, mapping and cleanup routines.
// COM, engine heaps and intrusive-list endpoints are controlled boundaries.
// This test requires the Win32 layouts; there is no portable pass substitute.
#include <algorithm>
#include <array>
#include "src/d3d/game/fw_crowd_budget.h"
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <map>
#include <memory>
#include <string>
#include <vector>

static_assert(sizeof(void*) == 4, "Crowd render regressions require native Win32 pointer layouts");

namespace {
int crowd_checks = 0, crowd_failures = 0;
void check(bool good, const char* expression, int line) {
    ++crowd_checks;
    if (!good) { ++crowd_failures; std::fprintf(stderr, "line %d: %s\n", line, expression); }
}
#define CHECK(expression) check((expression), #expression, __LINE__)
template<class T = int> T& at(void* value, int offset) {
    return *reinterpret_cast<T*>(static_cast<std::uint8_t*>(value) + offset);
}
template<class F> F* vfn(void* object, int offset) {
    return *reinterpret_cast<F**>(*static_cast<std::uint8_t**>(object) + offset);
}
std::uint32_t u32(const void* value) {
    return static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(value));
}
std::uint32_t* p32(std::uint32_t value) {
    return reinterpret_cast<std::uint32_t*>(static_cast<std::uintptr_t>(value));
}
using FeatureCb2 = void(__cdecl*)(std::uint8_t*, std::uint32_t);
constexpr std::uint8_t crowd_guard = 0xa7;
constexpr std::size_t crowd_guard_size = 16;
constexpr std::uint32_t crowd_heap_id = 0x13572468;
constexpr int crowd_failed_hresult = static_cast<int>(0x887601c2u);

struct HeapBlock {
    std::unique_ptr<std::uint8_t[]> storage;
    std::size_t size = 0;
    bool freed = false;
    explicit HeapBlock(std::size_t bytes) : storage(new std::uint8_t[bytes + 2 * crowd_guard_size]), size(bytes) {
        std::memset(storage.get(), crowd_guard, bytes + 2 * crowd_guard_size);
        std::memset(data(), 0, bytes);
    }
    std::uint8_t* data() const { return storage.get() + crowd_guard_size; }
    void verify_guards() const {
        for (std::size_t i = 0; i < crowd_guard_size; ++i) {
            CHECK(storage[i] == crowd_guard);
            CHECK(storage[crowd_guard_size + size + i] == crowd_guard);
        }
    }
};
struct VertexBuffer {
    std::uint8_t* vtable = nullptr;
    std::unique_ptr<HeapBlock> bytes;
    bool cached = false, released = false;
    int lock_result = 0, unlock_result = 0;
    int lock_calls = 0, unlock_calls = 0, release_calls = 0;
    std::uint32_t last_flags = 0;
    std::uint8_t* record = nullptr;
};
struct Direct3D { std::uint8_t* vtable = nullptr; };

alignas(8) std::array<std::uint8_t, 0x380> crowd_device{};
alignas(8) std::array<std::uint8_t, 0x48> crowd_feature{};
alignas(8) std::array<std::uint8_t, 0x20> crowd_node{};
alignas(8) std::array<std::uint8_t, 0x18> crowd_vb_table{}, crowd_d3d_table{};
Direct3D crowd_d3d;
std::vector<std::unique_ptr<VertexBuffer>> crowd_buffers;
std::vector<std::unique_ptr<HeapBlock>> crowd_blocks;
std::map<std::uint32_t, std::vector<std::uint32_t*>> crowd_lists;
std::vector<std::string> crowd_events;
int crowd_live_buffers = 0, crowd_create_calls = 0, crowd_heap_calls = 0, crowd_free_calls = 0;
int crowd_fail_heap_call = 0, crowd_create_result = 0, crowd_fresh_lock_result = 0;
std::size_t crowd_heap_budget = 0, crowd_heap_used = 0;
int crowd_bind_calls = 0, crowd_release_callbacks = 0;
std::uint16_t crowd_serial = 23;
std::uint8_t* crowd_expected_old = nullptr;
std::uint32_t crowd_last_vertices = 0;
int crowd_flush_calls = 0;
bool crowd_flush_recovers = false;
std::uint32_t crowd_draw_device = 0, crowd_draw_vertices = 0, crowd_draw_matrix = 0;
std::uint32_t crowd_frame_stamp = 77, crowd_specular = 0xff000000u, crowd_clipped_count = 5;
float crowd_zero = 0.0f, crowd_one = 1.0f, crowd_half = 0.5f;
std::array<float, 3> crowd_eye{};
alignas(8) std::array<std::uint8_t, 0x24> crowd_triangle{};
alignas(8) std::array<std::uint8_t, 3 * 0x24> crowd_source_vertices{};
alignas(8) std::array<std::uint8_t, 12 * sizeof(float)> crowd_transform{};
struct VertexCache { std::uint32_t stamp; std::uint16_t index, serial; };
static_assert(sizeof(VertexCache) == 8, "Native vertex-cache layout");
std::array<VertexCache, 3> crowd_vertex_cache{};
alignas(8) std::array<std::array<std::uint8_t, 0x1c>, 9> crowd_clipped_vertices{};
std::array<std::uint32_t, 18> crowd_clipped_list{};

// Original absolute addresses are rebound to fixture state or engine endpoints.
// The extracted instructions and all native count/index writes remain intact.
std::uint32_t va_10001b40 = 0, va_10009950 = 0, va_10009eb0 = 0;
std::uint32_t va_1000bd90 = 0, va_10015c30 = 0;
std::uint32_t va_100231b0 = 0, va_100231c0 = 0, va_10039fb4 = 0, va_10039fb8 = 0;
std::uint32_t va_10039fd8 = 0, va_10039fdc = 0, va_10039fde = 0;
std::uint32_t va_100b9fe4 = 0, va_100b9fe8 = 0, va_100b9fec = 0;
std::uint32_t va_100b9ff0 = 0, va_100b9ff4 = 0, va_100b9ff8 = 0;
std::uint32_t va_100baa94 = 0, va_100baa98 = 0, va_100baa9c = 0, va_100baaa0 = 0;
std::uint32_t va_100baae4 = 0, va_100baae8 = 0;

int& g_vertex_buffer_count() { return crowd_live_buffers; }
std::uint16_t& g_100b9fd8() { return crowd_serial; }
std::uint32_t* free_head() { return reinterpret_cast<std::uint32_t*>(crowd_device.data() + 0x120); }
std::uint32_t* node_head() { return reinterpret_cast<std::uint32_t*>(crowd_node.data() + 8); }
std::uint32_t* feature_head() { return reinterpret_cast<std::uint32_t*>(crowd_feature.data() + 0x34); }
bool owned_by(std::uint32_t* head, const void* item) {
    const auto found = crowd_lists.find(u32(head));
    return found != crowd_lists.end() &&
        std::find(found->second.begin(), found->second.end(), item) != found->second.end();
}
bool owned_anywhere(const void* item) {
    for (const auto& entry : crowd_lists)
        if (std::find(entry.second.begin(), entry.second.end(), item) != entry.second.end()) return true;
    return false;
}
std::uint32_t __cdecl fixture_list_first(std::uint32_t* head) {
    const auto& entries = crowd_lists[u32(head)];
    return entries.empty() ? 0 : u32(entries.front());
}
int __cdecl fixture_list_empty(std::uint32_t* head) { return fixture_list_first(head) == 0 ? 1 : 0; }
std::uint32_t __cdecl fixture_list_next(std::uint32_t head, std::uint32_t* item) {
    const auto& entries = crowd_lists[head];
    const auto current = std::find(entries.begin(), entries.end(), item);
    CHECK(current != entries.end());
    if (current == entries.end() || current + 1 == entries.end()) return 0;
    return u32(*(current + 1));
}
int __cdecl fixture_list_push(std::uint32_t* head, std::uint32_t* item) {
    CHECK(!owned_anywhere(item));
    crowd_lists[u32(head)].push_back(item);
    return 1;
}
int __cdecl fixture_list_unlink(std::uint32_t* item) {
    int removed = 0;
    for (auto& entry : crowd_lists) {
        const auto current = std::find(entry.second.begin(), entry.second.end(), item);
        if (current != entry.second.end()) { entry.second.erase(current); ++removed; }
    }
    CHECK(removed == 1);
    return 1;
}
auto list_first_10015fd0() { return &fixture_list_first; }
auto list_is_empty_10015ff0() { return &fixture_list_empty; }
auto list_next_10015ea0() { return &fixture_list_next; }
auto list_push_back_10015ec0() { return &fixture_list_push; }
auto list_unlink_10015f00() { return &fixture_list_unlink; }

std::uint32_t __cdecl fixture_heap_allocate(std::uint32_t heap, std::uint32_t size) {
    CHECK(heap == crowd_heap_id);
    ++crowd_heap_calls;
    if (crowd_heap_calls == crowd_fail_heap_call) return 0;
    const std::size_t cost = size + 16u;
    if (crowd_heap_budget && cost > crowd_heap_budget - crowd_heap_used) return 0;
    crowd_blocks.push_back(std::make_unique<HeapBlock>(size));
    crowd_heap_used += cost;
    return u32(crowd_blocks.back()->data());
}
int __cdecl fixture_heap_free(std::uint32_t address) {
    for (auto& block : crowd_blocks) {
        if (u32(block->data()) == address) {
            CHECK(!block->freed);
            CHECK(crowd_heap_used >= block->size + 16u);
            crowd_heap_used -= block->size + 16u;
            block->verify_guards();
            block->freed = true;
            ++crowd_free_calls;
            crowd_events.push_back("heap-free");
            return 1;
        }
    }
    CHECK(false);
    return 0;
}
auto heap_alloc_10016510() { return &fixture_heap_allocate; }
auto heap_free_10016620() { return &fixture_heap_free; }

std::uint32_t __stdcall fixture_vb_release(void* object) {
    auto* buffer = static_cast<VertexBuffer*>(object);
    CHECK(!buffer->released);
    buffer->released = true;
    ++buffer->release_calls;
    crowd_events.push_back("vb-release");
    return 0;
}
int __stdcall fixture_vb_lock(void* object, std::uint32_t flags, std::uint32_t* output, std::uint32_t reserved) {
    auto* buffer = static_cast<VertexBuffer*>(object);
    CHECK(!buffer->released);
    CHECK(reserved == 0);
    CHECK(flags == 0x2800u || flags == 0x2801u);
    CHECK(at<std::uint8_t*>(crowd_node.data(), 0x10) == crowd_expected_old);
    CHECK(crowd_bind_calls == 0 && crowd_release_callbacks == 0);
    if (buffer->cached) CHECK(owned_by(free_head(), buffer->record));
    ++buffer->lock_calls;
    buffer->last_flags = flags;
    crowd_events.push_back(buffer->cached ? "cached-lock" : "fresh-lock");
    // Even a failing COM boundary dirties the output: production must clear it.
    *output = u32(buffer->bytes->data());
    return buffer->lock_result;
}
int __stdcall fixture_vb_unlock(void* object) {
    auto* buffer = static_cast<VertexBuffer*>(object);
    CHECK(!buffer->released);
    ++buffer->unlock_calls;
    crowd_events.push_back("old-unlock");
    return buffer->unlock_result;
}
int __stdcall fixture_create_vb(void* object, std::uint32_t* descriptor, std::uint32_t* output, std::uint32_t reserved) {
    CHECK(object == &crowd_d3d);
    CHECK(reserved == 0);
    CHECK(descriptor[0] == 0x10 && descriptor[1] == 0x10001 && descriptor[2] == 0x1c4);
    ++crowd_create_calls;
    crowd_last_vertices = descriptor[3];
    crowd_events.push_back("create");
    if (crowd_create_result < 0) return crowd_create_result;
    auto buffer = std::make_unique<VertexBuffer>();
    buffer->vtable = crowd_vb_table.data();
    buffer->bytes = std::make_unique<HeapBlock>(static_cast<std::size_t>(descriptor[3]) * 32);
    buffer->lock_result = crowd_fresh_lock_result;
    *output = u32(buffer.get());
    crowd_buffers.push_back(std::move(buffer));
    return 0;
}
void __cdecl fixture_release_callback(std::uint8_t* selected_node, std::uint32_t value) {
    CHECK(selected_node == crowd_node.data());
    CHECK(p32(value) == reinterpret_cast<std::uint32_t*>(crowd_expected_old));
    CHECK(at<std::uint8_t*>(selected_node, 0x10) == crowd_expected_old);
    ++crowd_release_callbacks;
    crowd_events.push_back("release-callback");
}
void __cdecl fixture_bind_callback(std::uint8_t* selected_node, std::uint32_t value) {
    CHECK(selected_node == crowd_node.data());
    auto* batch = reinterpret_cast<std::uint8_t*>(p32(value));
    CHECK(at<std::uint8_t*>(selected_node, 0x10) == batch);
    CHECK(at<std::uint32_t>(batch, 0x14) != 0 && at<std::uint32_t>(batch, 0x18) != 0);
    CHECK(owned_by(node_head(), batch));
    CHECK(!owned_by(free_head(), batch));
    ++crowd_bind_calls;
    crowd_events.push_back("bind-callback");
}
void fw_crowd_batch_event(const char* event, unsigned&, std::uint32_t, std::uint32_t, int) {
    crowd_events.push_back(event);
}
int __cdecl features_flush_opaque_10009eb0(std::uint8_t* device) {
    CHECK(device == crowd_device.data());
    CHECK(at<std::uint8_t*>(crowd_node.data(), 0x10) == crowd_expected_old);
    CHECK(crowd_bind_calls == 0 && crowd_release_callbacks == 0);
    ++crowd_flush_calls;
    crowd_events.push_back("flush");
    if (crowd_flush_recovers) crowd_create_result = 0;
    return 0;
}
std::uint32_t* __cdecl fixture_clip_triangle(std::uint8_t* triangle, std::uint32_t extra,
                                           std::uint32_t* count, std::uint32_t planes,
                                           std::uint32_t mode) {
    CHECK(triangle == crowd_triangle.data());
    CHECK(extra == 1 && mode == 1 && planes == 3);
    CHECK(*count == 3);
    *count = crowd_clipped_count;
    return crowd_clipped_list.data();
}
std::uint32_t __cdecl fixture_light_colour(const float* normal) {
    CHECK(normal == reinterpret_cast<const float*>(crowd_triangle.data() + 4));
    return 0xffffffffu;
}
float* __cdecl fixture_transform_vertex(const float*, const float* input, float* output) {
    // Cache-hit coverage must never need a new transformed vertex.
    CHECK(false);
    for (int i = 0; i < 3; ++i) output[i] = input[i];
    return output;
}
}  // namespace

namespace d3d { void log(const char*, ...) {} }

#include "fw_crowd_render_extract.h"

namespace {
VertexBuffer* buffer_of(std::uint8_t* batch) { return at<VertexBuffer*>(batch, 0x28); }
template<class F> std::uint32_t function_address(F* function) {
    return static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(function));
}
void bind_draw_state() {
    crowd_triangle.fill(0); crowd_source_vertices.fill(0); crowd_transform.fill(0);
    crowd_vertex_cache.fill({0, 0, 0}); crowd_clipped_list.fill(0);
    crowd_eye.fill(0.0f);
    crowd_draw_device = u32(crowd_device.data());
    crowd_draw_vertices = u32(crowd_source_vertices.data());
    crowd_draw_matrix = u32(crowd_transform.data());
    crowd_frame_stamp = 77; crowd_clipped_count = 5;
    at<std::uint8_t*>(crowd_device.data(), 0x160) = crowd_feature.data();
    at<std::uint8_t*>(crowd_feature.data(), 0x2c) = crowd_node.data();
    at<std::uint32_t>(crowd_triangle.data(), 0x10) = 1;
    for (std::size_t i = 0; i < 3; ++i)
        at<std::uint32_t>(crowd_triangle.data(), 0x14 + static_cast<int>(i) * 4) = static_cast<std::uint32_t>(i);
    for (std::size_t i = 0; i < crowd_clipped_vertices.size(); ++i) {
        auto& vertex = crowd_clipped_vertices[i]; vertex.fill(0);
        at<std::uint32_t>(vertex.data(), 4) = 0xffffffffu;
        at<float>(vertex.data(), 8) = static_cast<float>(i) * 0.1f;
        at<float>(vertex.data(), 0xc) = static_cast<float>(i) * 0.2f;
        at<float>(vertex.data(), 0x10) = 1.0f;
        at<float>(vertex.data(), 0x14) = 0.25f;
        at<float>(vertex.data(), 0x18) = 0.75f;
        crowd_clipped_list[i * 2] = u32(vertex.data());
    }
    va_10001b40 = function_address(&fixture_clip_triangle);
    va_10009950 = function_address(&node_acquire_vertex_batch_10009950);
    va_10009eb0 = function_address(&features_flush_opaque_10009eb0);
    va_1000bd90 = function_address(&fixture_light_colour);
    va_10015c30 = function_address(&fixture_transform_vertex);
    va_100231b0 = u32(&crowd_zero); va_100231c0 = u32(&crowd_one);
    va_10039fb4 = u32(&crowd_specular); va_10039fb8 = u32(&crowd_frame_stamp);
    va_10039fd8 = u32(crowd_vertex_cache.data());
    va_10039fdc = va_10039fd8 + 4; va_10039fde = va_10039fd8 + 6;
    va_100b9fe4 = u32(&crowd_draw_device); va_100b9fe8 = u32(&crowd_draw_matrix);
    va_100b9fec = u32(&crowd_draw_vertices);
    va_100b9ff0 = u32(crowd_eye.data()); va_100b9ff4 = va_100b9ff0 + 4; va_100b9ff8 = va_100b9ff0 + 8;
    va_100baa94 = u32(&crowd_one); va_100baa98 = u32(&crowd_one);
    va_100baa9c = u32(&crowd_zero); va_100baaa0 = u32(&crowd_zero);
    va_100baae4 = u32(&crowd_one); va_100baae8 = u32(&crowd_half);
}
void reset() {
    crowd_lists.clear(); crowd_blocks.clear(); crowd_buffers.clear(); crowd_events.clear();
    crowd_device.fill(0); crowd_feature.fill(0); crowd_node.fill(0);
    crowd_vb_table.fill(0); crowd_d3d_table.fill(0);
    at<decltype(&fixture_vb_release)>(crowd_vb_table.data(), 8) = &fixture_vb_release;
    at<decltype(&fixture_vb_lock)>(crowd_vb_table.data(), 0xc) = &fixture_vb_lock;
    at<decltype(&fixture_vb_unlock)>(crowd_vb_table.data(), 0x10) = &fixture_vb_unlock;
    at<decltype(&fixture_create_vb)>(crowd_d3d_table.data(), 0x14) = &fixture_create_vb;
    crowd_d3d.vtable = crowd_d3d_table.data();
    at<Direct3D*>(crowd_device.data(), 0x358) = &crowd_d3d;
    at<std::uint32_t>(crowd_device.data(), 0x114) = crowd_heap_id;
    at<std::uint8_t*>(crowd_feature.data(), 0x3c) = crowd_device.data();
    at<FeatureCb2>(crowd_feature.data(), 0x20) = &fixture_release_callback;
    at<FeatureCb2>(crowd_feature.data(), 0x1c) = &fixture_bind_callback;
    at<std::uint8_t*>(crowd_node.data(), 0x14) = crowd_feature.data();
    crowd_live_buffers = crowd_create_calls = crowd_heap_calls = crowd_free_calls = 0;
    crowd_fail_heap_call = crowd_create_result = crowd_fresh_lock_result = 0;
    crowd_heap_budget = crowd_heap_used = 0;
    crowd_bind_calls = crowd_release_callbacks = 0;
    crowd_serial = 23;
    crowd_expected_old = nullptr;
    crowd_last_vertices = 0;
    crowd_flush_calls = 0; crowd_flush_recovers = false;
    bind_draw_state();
}
std::uint8_t* make_batch(std::uint32_t vertices, std::uint32_t indices, bool cached) {
    auto* batch = vertex_batch_create_100091d0(crowd_device.data(), vertices, indices);
    CHECK(batch != nullptr);
    if (!batch) return nullptr;
    buffer_of(batch)->record = batch;
    buffer_of(batch)->cached = cached;
    if (cached) fixture_list_push(free_head(), reinterpret_cast<std::uint32_t*>(batch));
    return batch;
}
std::uint8_t* make_current() {
    auto* current = make_batch(1000, 3000, false);
    if (!current) return nullptr;
    CHECK(vertex_buffer_lock_10009280(current, 1) == 1);
    at<std::uint32_t>(current, 0x10) = 17;
    at<std::uint32_t>(current, 0x20) = 27;
    at<std::uint8_t*>(crowd_node.data(), 0x10) = current;
    fixture_list_push(node_head(), reinterpret_cast<std::uint32_t*>(current));
    fixture_list_push(feature_head(), reinterpret_cast<std::uint32_t*>(crowd_node.data()));
    crowd_expected_old = current;
    return current;
}
void clear_observations() {
    crowd_events.clear();
    crowd_create_calls = crowd_heap_calls = crowd_free_calls = 0;
    crowd_bind_calls = crowd_release_callbacks = 0;
    crowd_flush_calls = 0;
    for (auto& buffer : crowd_buffers) buffer->lock_calls = buffer->unlock_calls = buffer->release_calls = 0;
}
void verify_guards() {
    for (const auto& block : crowd_blocks) block->verify_guards();
    for (const auto& buffer : crowd_buffers) buffer->bytes->verify_guards();
}
bool enough(std::uint8_t* batch, std::uint32_t vertices, std::uint32_t indices) {
    return batch && at<std::uint32_t>(batch, 0xc) >= vertices && at<std::uint32_t>(batch, 0x1c) >= indices;
}
void check_published(std::uint8_t* batch, std::uint16_t serial_before, bool had_old) {
    CHECK(batch != nullptr);
    CHECK(at<std::uint8_t*>(crowd_node.data(), 0x10) == batch);
    CHECK(owned_by(node_head(), batch));
    CHECK(!owned_by(free_head(), batch));
    CHECK(owned_by(feature_head(), crowd_node.data()));
    CHECK(crowd_bind_calls == 1);
    CHECK(crowd_release_callbacks == (had_old ? 1 : 0));
    CHECK(crowd_serial == static_cast<std::uint16_t>(serial_before + 1));
    if (batch) CHECK(at<std::uint16_t>(batch, 0x24) == serial_before);
    if (had_old) CHECK(buffer_of(crowd_expected_old)->unlock_calls == 1);
    verify_guards();
}
void check_failed(const std::array<std::uint8_t, 0x20>& saved_node, int live_before) {
    CHECK(crowd_node == saved_node);
    CHECK(crowd_serial == 23);
    CHECK(crowd_bind_calls == 0 && crowd_release_callbacks == 0);
    CHECK(crowd_live_buffers == live_before);
    if (crowd_expected_old) CHECK(buffer_of(crowd_expected_old)->unlock_calls == 0);
    verify_guards();
}

void previous_capacity_contract(bool require_safe) {
    reset();
    auto* terrain = make_batch(256, 768, true);
    clear_observations();
    auto* result = previous_node_acquire_vertex_batch_10009950(crowd_node.data(), 1000, 3000);
    CHECK(result == terrain);
    if (require_safe) CHECK(enough(result, 1000, 3000));
    else CHECK(!enough(result, 1000, 3000));
    CHECK(crowd_create_calls == 0);
    verify_guards();
}

void capacity_selection() {
    const std::uint32_t sizes[][2] = {{256, 768}, {256, 3000}, {1000, 768}};
    for (const auto& size : sizes) {
        reset(); make_current();
        auto* smaller = make_batch(size[0], size[1], true);
        auto* suitable = make_batch(1000, 3000, true);
        clear_observations();
        auto* result = node_acquire_vertex_batch_10009950(crowd_node.data(), 1000, 3000);
        CHECK(result == suitable);
        CHECK(enough(result, 1000, 3000));
        CHECK(owned_by(free_head(), smaller));
        CHECK(buffer_of(smaller)->lock_calls == 0);
        CHECK(buffer_of(suitable)->lock_calls == 1 && buffer_of(suitable)->last_flags == 0x2800);
        CHECK(crowd_create_calls == 0 && crowd_heap_calls == 0);
        CHECK((crowd_events == std::vector<std::string>{"cached-lock", "old-unlock", "release-callback", "bind-callback"}));
        check_published(result, 23, true);
    }
    reset();
    auto* larger = make_batch(2000, 6000, true);
    clear_observations();
    auto* result = node_acquire_vertex_batch_10009950(crowd_node.data(), 1000, 3000);
    CHECK(result == larger && crowd_create_calls == 0);
    check_published(result, 23, false);

    reset();
    auto* smaller = make_batch(256, 768, true);
    clear_observations();
    result = node_acquire_vertex_batch_10009950(crowd_node.data(), 1000, 3000);
    CHECK(result != smaller && enough(result, 1000, 3000));
    CHECK(owned_by(free_head(), smaller) && buffer_of(smaller)->lock_calls == 0);
    CHECK(crowd_create_calls == 1 && crowd_last_vertices == 1000 && crowd_heap_calls == 2);
    CHECK(buffer_of(result)->last_flags == 0x2801);
    check_published(result, 23, false);
}

void retained_failed_cache() {
    for (bool fail_create : {false, true}) {
        reset(); make_current();
        auto* cached = make_batch(1000, 3000, true);
        buffer_of(cached)->lock_result = crowd_failed_hresult;
        at<std::uint32_t>(cached, 0x14) = 0x11223344;
        at<std::uint32_t>(cached, 0x18) = 0x55667788;
        const auto saved_node = crowd_node;
        const int live_before = crowd_live_buffers;
        clear_observations();
        if (fail_create) crowd_create_result = crowd_failed_hresult;
        auto* result = node_acquire_vertex_batch_10009950(crowd_node.data(), 1000, 3000);
        CHECK(owned_by(free_head(), cached));
        CHECK(buffer_of(cached)->lock_calls == 1 && !buffer_of(cached)->released);
        CHECK(at<std::uint32_t>(cached, 0x14) == 0 && at<std::uint32_t>(cached, 0x18) == 0);
        CHECK(crowd_create_calls == 1);
        if (fail_create) { CHECK(result == nullptr); check_failed(saved_node, live_before); }
        else { CHECK(enough(result, 1000, 3000)); check_published(result, 23, true); }
    }
}

void retry_compatible_cache() {
    // The first fitting buffer is busy but the second is ready. Allocation
    // would fail in this scenario, so reuse must occur before creating.
    reset(); make_current();
    auto* busy = make_batch(1000, 3000, true);
    auto* small = make_batch(256, 768, true);
    auto* ready = make_batch(1000, 3000, true);
    auto* spare = make_batch(1000, 3000, true);
    buffer_of(busy)->lock_result = crowd_failed_hresult;
    at<std::uint32_t>(busy, 0x14) = 0x11223344;
    at<std::uint32_t>(busy, 0x18) = 0x55667788;
    clear_observations();
    crowd_create_result = crowd_failed_hresult;
    auto* result = node_acquire_vertex_batch_10009950(crowd_node.data(), 1000, 3000);
    CHECK(result == ready);
    CHECK(crowd_create_calls == 0 && crowd_heap_calls == 0);
    CHECK(buffer_of(busy)->lock_calls == 1 && buffer_of(busy)->last_flags == 0x2800);
    CHECK(buffer_of(ready)->lock_calls == 1 && buffer_of(ready)->last_flags == 0x2800);
    CHECK(buffer_of(small)->lock_calls == 0 && buffer_of(spare)->lock_calls == 0);
    CHECK(owned_by(free_head(), busy) && owned_by(free_head(), small) && owned_by(free_head(), spare));
    CHECK(at<std::uint32_t>(busy, 0x14) == 0 && at<std::uint32_t>(busy, 0x18) == 0);
    CHECK((crowd_events == std::vector<std::string>{"cached-lock", "cached-batch-lock-failed-retained",
        "cached-lock", "old-unlock", "release-callback", "bind-callback"}));
    check_published(result, 23, true);

    // Probe cap includes compatible candidates only. Preserve every busy
    // entry, then use the established fresh allocation/failure path.
    for (bool fail_create : {false, true}) {
        reset(); make_current();
        std::array<std::uint8_t*, 5> cached{};
        for (std::size_t i = 0; i < cached.size(); ++i) {
            cached[i] = make_batch(1000, 3000, true);
            if (i < 4) buffer_of(cached[i])->lock_result = crowd_failed_hresult;
        }
        const auto saved_node = crowd_node;
        const int live_before = crowd_live_buffers;
        clear_observations();
        if (fail_create) crowd_create_result = crowd_failed_hresult;
        result = node_acquire_vertex_batch_10009950(crowd_node.data(), 1000, 3000);
        CHECK(crowd_create_calls == 1);
        for (std::size_t i = 0; i < cached.size(); ++i) {
            CHECK(owned_by(free_head(), cached[i]));
            CHECK(buffer_of(cached[i])->lock_calls == (i < 4 ? 1 : 0));
            CHECK(!buffer_of(cached[i])->released);
        }
        if (fail_create) {
            CHECK(result == nullptr);
            check_failed(saved_node, live_before);
        } else {
            CHECK(enough(result, 1000, 3000));
            CHECK(buffer_of(result)->last_flags == 0x2801);
            check_published(result, 23, true);
        }
    }

    // Swarm-style repeated acquisitions: many free candidates, exactly one
    // ready cached buffer after three busy candidates. No extra allocation
    // or lost ownership, even with repeated driver-lock pressure.
    for (int scenario = 0; scenario < 32; ++scenario) {
        reset(); make_current();
        std::array<std::uint8_t*, 4> candidates{};
        for (std::size_t i = 0; i < candidates.size(); ++i) {
            candidates[i] = make_batch(1000, 3000, true);
            if (i < 3) buffer_of(candidates[i])->lock_result = crowd_failed_hresult;
        }
        clear_observations();
        result = node_acquire_vertex_batch_10009950(crowd_node.data(), 1000, 3000);
        CHECK(result == candidates.back() && crowd_create_calls == 0);
        for (std::size_t i = 0; i < 3; ++i)
            CHECK(owned_by(free_head(), candidates[i]) && buffer_of(candidates[i])->lock_calls == 1);
        check_published(result, 23, true);
    }
}

void fresh_failure_cleanup() {
    // Fail CreateVertexBuffer, index allocation, record allocation or fresh Lock.
    for (int failure = 0; failure != 4; ++failure) {
        reset(); make_current();
        auto* smaller = make_batch(256, 768, true);
        const auto saved_node = crowd_node;
        const int live_before = crowd_live_buffers;
        const std::size_t buffers_before = crowd_buffers.size();
        clear_observations();
        if (failure == 0) crowd_create_result = crowd_failed_hresult;
        if (failure == 1) crowd_fail_heap_call = 1;
        if (failure == 2) crowd_fail_heap_call = 2;
        if (failure == 3) crowd_fresh_lock_result = crowd_failed_hresult;
        auto* result = node_acquire_vertex_batch_10009950(crowd_node.data(), 1000, 3000);
        CHECK(result == nullptr);
        CHECK(owned_by(free_head(), smaller) && buffer_of(smaller)->lock_calls == 0);
        CHECK(crowd_create_calls == 1);
        CHECK(crowd_heap_calls == (failure == 0 ? 0 : (failure == 1 ? 1 : 2)));
        CHECK(crowd_free_calls == (failure < 2 ? 0 : failure - 1));
        if (failure == 0) CHECK(crowd_buffers.size() == buffers_before);
        else {
            CHECK(crowd_buffers.size() == buffers_before + 1);
            const auto& failed = crowd_buffers.back();
            CHECK(failed->released && failed->release_calls == 1);
            CHECK(failed->lock_calls == (failure == 3 ? 1 : 0));
            if (failure == 3) {
                CHECK(failed->last_flags == 0x2801);
                const auto& failed_record = crowd_blocks.back();
                CHECK(failed_record->freed && failed_record->size == 0x30);
                CHECK(at<std::uint32_t>(failed_record->data(), 0x14) == 0);
                CHECK(at<std::uint32_t>(failed_record->data(), 0x18) == 0);
                CHECK(at<std::uint32_t>(failed_record->data(), 0x28) == 0);
                CHECK(at<std::uint32_t>(failed_record->data(), 0x2c) == 0);
            }
        }
        check_failed(saved_node, live_before);
    }
    reset();
    const auto empty_node = crowd_node;
    crowd_create_result = crowd_failed_hresult;
    CHECK(node_acquire_vertex_batch_10009950(crowd_node.data(), 1000, 3000) == nullptr);
    CHECK(!owned_by(feature_head(), crowd_node.data()));
    check_failed(empty_node, 0);
    CHECK(vertex_buffer_lock_10009280(nullptr, 0) == 0);
    CHECK(vertex_buffer_unlock_100092e0(nullptr) == 0);
}

void shared_heap_pressure() {
    // Controlled contention, not a reconstruction of actual driver occupancy.
    // A model batch takes 6000 bytes of indices and 48 bytes of metadata.
    // COM vertex storage is separate from the shared device heap.
    using namespace fw031::crowd_budget;
    for (int success : {1,2,0}) {
        int calls=0;
        int storage=0;
        const auto block=reserve(3700000u,[&](std::uint32_t requested)->void* {
            ++calls;
            CHECK(requested==(calls==1?6700000u:3700000u));
            return calls==success?&storage:nullptr;
        });
        CHECK(calls==(success==1?1:2));
        CHECK(block.memory==(success?&storage:nullptr));
        CHECK(block.bytes==700000u+block.shared);
        CHECK(block.shared==(success==1?6000000u:3000000u));
    }
    for (bool expanded : {false, true}) {
        reset();
        crowd_heap_budget = stock_bytes + (expanded ? extra_bytes : 0u);
        // Thirteen native feature tables, 1024 buckets apiece. Model
        // their 26 headers plus the two headers of every individual batch.
        constexpr std::uint32_t tables = 13u * (0x48u + 0x400u * 0x20u + 32u);
        const auto competing = fixture_heap_allocate(crowd_heap_id, tables - 16u);
        CHECK(competing != 0);
        std::vector<std::uint8_t*> batches;
        const int seed = expanded ? 899 : 459;
        for (int i = 0; i < seed; ++i) {
            // The mix is synthetic. The original log only records the total.
            auto* batch = i<49 ? make_batch(256,768,false) : make_batch(1000,3000,false);
            if (!batch) return;  // make_batch already reports unexpected exhaustion.
            batches.push_back(batch);
        }
        CHECK(crowd_live_buffers == seed);
        const auto saved_node = crowd_node;
        const auto used = crowd_heap_used;
        clear_observations();
        auto* result = node_acquire_vertex_batch_10009950(crowd_node.data(), 1000, 3000);
        CHECK(crowd_create_calls == 1);
        if (expanded) {
            CHECK(enough(result, 1000, 3000));
            if (!result) return;
            CHECK(crowd_live_buffers == 900 && crowd_heap_used == used + 6080u);
            check_published(result, 23, false);
            CHECK(vertex_buffer_unlock_100092e0(result) == 0);
            fixture_list_unlink(reinterpret_cast<std::uint32_t*>(result));
            fixture_list_unlink(reinterpret_cast<std::uint32_t*>(crowd_node.data()));
            at<std::uint8_t*>(crowd_node.data(), 0x10) = nullptr;
            batches.push_back(result);
        } else {
            CHECK(result == nullptr && crowd_heap_calls == 1 && crowd_heap_used == used);
            CHECK(crowd_buffers.back()->release_calls == 1);
            CHECK(std::find(crowd_events.begin(), crowd_events.end(), "batch-create-failed") != crowd_events.end());
            CHECK(std::find(crowd_events.begin(), crowd_events.end(), "batch-indices-full") != crowd_events.end());
            check_failed(saved_node, 459);
        }
        for (auto* batch : batches) {
            vertex_buffer_release_10009160(buffer_of(batch));
            object_free_with_buffer2c_100088f0(0, batch);
        }
        fixture_heap_free(competing);
        CHECK(crowd_heap_used == 0 && crowd_live_buffers == 0);
        for (const auto& buffer : crowd_buffers) CHECK(buffer->release_calls == 1);
        for (const auto& block : crowd_blocks) CHECK(block->freed);
        verify_guards();
    }
}

std::uint8_t* geometry_batch(std::uint32_t vertices, std::uint32_t indices) {
    auto* batch = make_current();
    at<std::uint32_t>(batch, 0x10) = vertices;
    at<std::uint32_t>(batch, 0x20) = indices;
    at<std::uint32_t>(batch, 0x18) = at<std::uint32_t>(batch, 0x14) + vertices * 32;
    for (std::size_t i = 0; i < crowd_vertex_cache.size(); ++i)
        crowd_vertex_cache[i] = {crowd_frame_stamp, static_cast<std::uint16_t>(i), at<std::uint16_t>(batch, 0x24)};
    clear_observations();
    return batch;
}
bool index_guard_intact(std::uint8_t* batch) {
    auto* indices = at<std::uint8_t*>(batch, 0x2c);
    const auto size = static_cast<std::size_t>(at<std::uint32_t>(batch, 0x1c)) * 2;
    for (std::size_t i = 0; i < crowd_guard_size; ++i)
        if (indices[size + i] != crowd_guard) return false;
    return true;
}
void check_fan(std::uint8_t* batch, std::uint32_t start, std::uint32_t base, std::uint32_t vertices) {
    const auto* indices = at<std::uint16_t*>(batch, 0x2c);
    for (std::uint32_t i = 1; i + 1 < vertices; ++i) {
        const auto offset = start + (i - 1) * 3;
        CHECK(indices[offset] == base);
        CHECK(indices[offset + 1] == base + i);
        CHECK(indices[offset + 2] == base + i + 1);
    }
}
void previous_index_contract(bool require_safe) {
    reset();
    auto* batch = geometry_batch(600, 2994);
    // The full old x87 writer writes three extra index words into deliberately
    // allocated guard storage, never past the fixture allocation itself.
    previous_clipped_triangle(crowd_triangle.data(), 3);
    CHECK(at<std::uint32_t>(batch, 0x10) == 605);
    CHECK(at<std::uint32_t>(batch, 0x20) == 3003);
    CHECK(crowd_create_calls == 0 && crowd_flush_calls == 0);
    check_fan(batch, 2994, 600, 5);
    if (require_safe) CHECK(index_guard_intact(batch));
    else CHECK(!index_guard_intact(batch));
}
void clipped_index_capacity() {
    reset();
    auto* old = geometry_batch(600, 2991);
    auto* vertices = buffer_of(old)->bytes.get();
    const std::vector<std::uint8_t> vertex_snapshot(vertices->data(), vertices->data() + vertices->size);
    const auto previous_write = at<std::uint32_t>(old, 0x18);
    // Run the actual ordinary opaque writer with three cache hits: indices
    // grow by three while vertices and their backing bytes remain unchanged.
    native_cached_triangle(crowd_triangle.data());
    CHECK(at<std::uint32_t>(old, 0x10) == 600);
    CHECK(at<std::uint32_t>(old, 0x20) == 2994);
    CHECK(at<std::uint32_t>(old, 0x18) == previous_write);
    CHECK(std::memcmp(vertices->data(), vertex_snapshot.data(), vertices->size) == 0);
    CHECK(crowd_create_calls == 0);
    native_clipped_triangle(crowd_triangle.data(), 3);
    auto* result = at<std::uint8_t*>(crowd_node.data(), 0x10);
    CHECK(result != old && enough(result, 5, 9));
    CHECK(at<std::uint32_t>(old, 0x10) == 600 && at<std::uint32_t>(old, 0x20) == 2994);
    CHECK(at<std::uint32_t>(result, 0x10) == 5 && at<std::uint32_t>(result, 0x20) == 9);
    CHECK(crowd_create_calls == 1 && crowd_flush_calls == 0);
    check_fan(result, 0, 0, 5);
    check_published(result, 23, true);

    // Exact index boundaries retain the current batch and native triangulation.
    for (std::uint32_t count : {3u, 4u, 5u, 6u}) {
        reset();
        const std::uint32_t required = 3 * (count - 2);
        auto* current = geometry_batch(600, 3000 - required);
        crowd_clipped_count = count;
        native_clipped_triangle(crowd_triangle.data(), 3);
        CHECK(at<std::uint8_t*>(crowd_node.data(), 0x10) == current);
        CHECK(at<std::uint32_t>(current, 0x10) == 600 + count);
        CHECK(at<std::uint32_t>(current, 0x20) == 3000);
        CHECK(crowd_create_calls == 0 && crowd_flush_calls == 0);
        CHECK(crowd_bind_calls == 0 && crowd_release_callbacks == 0 && crowd_serial == 23);
        check_fan(current, 3000 - required, 600, count);
        verify_guards();
    }
    // Acquisition failure retains the existing flush-and-retry path. If both
    // attempts fail, the old node, indices and callbacks remain untouched.
    for (bool recover : {false, true}) {
        reset();
        auto* current = geometry_batch(600, 2994);
        const auto saved_node = crowd_node;
        const int live_before = crowd_live_buffers;
        crowd_create_result = crowd_failed_hresult;
        crowd_flush_recovers = recover;
        native_clipped_triangle(crowd_triangle.data(), 3);
        CHECK(crowd_flush_calls == 1 && crowd_create_calls == 2);
        CHECK(at<std::uint32_t>(current, 0x10) == 600 && at<std::uint32_t>(current, 0x20) == 2994);
        if (recover) {
            auto* next = at<std::uint8_t*>(crowd_node.data(), 0x10);
            CHECK(next != current);
            CHECK(at<std::uint32_t>(next, 0x10) == 5 && at<std::uint32_t>(next, 0x20) == 9);
            check_fan(next, 0, 0, 5);
            check_published(next, 23, true);
        } else check_failed(saved_node, live_before);
    }
}
void polygon_room_and_fan() {
    for (std::uint32_t available : {6u, 9u}) {
        reset();
        auto* old = geometry_batch(600, 3000 - available);
        auto* result = batch_with_room(crowd_node.data(), old, 5);
        CHECK((result == old) == (available == 9));
        CHECK(at<std::uint32_t>(result, 0x1c) - at<std::uint32_t>(result, 0x20) >= 9);
        const auto start = at<std::uint32_t>(result, 0x20);
        const auto base = at<std::uint32_t>(result, 0x10);
        const auto used = fan_indices(result, 5);
        CHECK(used == start + 9 && used <= at<std::uint32_t>(result, 0x1c));
        check_fan(result, start, base, 5);
        verify_guards();
    }
}
}  // namespace

int main(int argc, char** argv) {
    if (argc == 2 && std::strcmp(argv[1], "--previous-capacity-contract") == 0) {
        previous_capacity_contract(true);
        std::printf("Pre-fix native batch contract: %d checks, %d failures (failure is the expected reproduction).\n",
                    crowd_checks, crowd_failures);
        return crowd_failures ? 1 : 0;
    }
    if (argc == 2 && std::strcmp(argv[1], "--previous-index-contract") == 0) {
        previous_index_contract(true);
        std::printf("Pre-fix native clipped-fan contract: %d checks, %d failures (failure is the expected reproduction).\n",
                    crowd_checks, crowd_failures);
        return crowd_failures ? 1 : 0;
    }
    if (argc != 1) { std::fprintf(stderr, "Unknown crowd-render test argument.\n"); return 2; }
    previous_capacity_contract(false);
    capacity_selection();
    retained_failed_cache();
    retry_compatible_cache();
    fresh_failure_cleanup();
    shared_heap_pressure();
    if (!crowd_failures) std::puts("FW crowd heap: mixed 459-buffer saturation, 900 with reserve, fallback and cleanup passed.");
    previous_index_contract(false);
    clipped_index_capacity();
    polygon_room_and_fan();
    std::printf("Native Win32 crowd render: %d checks, %d failures; both pre-fix capacity defects reproduced safely.\n",
                crowd_checks, crowd_failures);
    return crowd_failures ? 1 : 0;
}
