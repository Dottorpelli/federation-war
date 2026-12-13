// Actual native C++ search, pool helpers, heuristic, path clone and list core.
// Win32 uses the original byte offsets and pointer layout. The portable runner
// emulates only 32-bit pointer fields/list addresses; it runs the same extracted
// search and helpers, and does not claim x86 ABI validation.
#include "list.h"
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <set>
#include <type_traits>
#include <vector>

#ifndef _MSC_VER
#define __cdecl
#endif

namespace {
using std::uint8_t;
using std::uint32_t;
int pf_checks = 0;
int pf_failures = 0;
struct CheckedNullAccess {};
void check(bool good, int line) {
    ++pf_checks;
    if (!good) {
        ++pf_failures;
        std::fprintf(stderr, "Crowd pathfinding check failed at line %d\n", line);
    }
}
#define CHECK(value) check((value), __LINE__)

struct alignas(8) Block { std::array<uint8_t, 0x60> bytes{}; };
std::vector<std::unique_ptr<Block>> pf_blocks;
#if UINTPTR_MAX > UINT32_MAX
struct alignas(8) Cell { std::array<uint8_t, 8> bytes{}; };
std::map<std::uintptr_t, Cell> pf_cells;
std::map<void*, re::list::Node> pf_links;
std::map<re::list::Node*, void*> pf_link_tokens;

// Native list_clone copies its vertex pointer as a 32-bit int. The fixture
// restores the host pointer from that low word when the same slot is read as
// a pointer. Writes of integer zero to pointer fields remain native nulls.
std::uintptr_t restore_pointer(uint32_t value) {
    if (!value) return 0;
    for (const auto& block : pf_blocks) {
        const auto first = reinterpret_cast<std::uintptr_t>(block->bytes.data());
        const auto low = static_cast<uint32_t>(first);
        if (value >= low && value - low < block->bytes.size()) return first + value - low;
    }
    std::fprintf(stderr, "Unknown portable native pointer 0x%x\n", value);
    std::exit(2);
}
#endif

template<class T = int> T& at(void* value, int offset) {
    // The legacy comparison throws at its first bad access, before touching
    // invalid memory. Neither the test nor CI deliberately executes a fault.
    if (!value) throw CheckedNullAccess{};
#if UINTPTR_MAX == UINT32_MAX
    return *reinterpret_cast<T*>(static_cast<uint8_t*>(value) + offset);
#else
    const auto address = reinterpret_cast<std::uintptr_t>(value) + static_cast<unsigned>(offset);
    auto& cell = pf_cells[address];
    if constexpr (std::is_pointer<T>::value) {
        uint32_t low = 0;
        std::memcpy(&low, cell.bytes.data(), sizeof low);
        const auto restored = restore_pointer(low);
        std::memcpy(cell.bytes.data(), &restored, sizeof restored);
    }
    return *reinterpret_cast<T*>(cell.bytes.data());
#endif
}

re::list::Node* link(void* token) {
    if (!token) throw CheckedNullAccess{};
#if UINTPTR_MAX == UINT32_MAX
    return static_cast<re::list::Node*>(token);
#else
    auto* node = &pf_links[token];
    pf_link_tokens[node] = token;
    return node;
#endif
}
void* token(re::list::Node* node) {
    if (!node) return nullptr;
#if UINTPTR_MAX == UINT32_MAX
    return node;
#else
    return pf_link_tokens.at(node);
#endif
}
int list_init(void* head) { return re::list::init(link(head)); }
void* list_first(void* head) { return token(re::list::first(link(head))); }
void* list_last(void* head) { return token(re::list::last(link(head))); }
void* list_next(void* head, void* node) { return node ? token(re::list::next(link(head), link(node))) : nullptr; }
void* list_prev(void* head, void* node) { return node ? token(re::list::prev(link(head), link(node))) : nullptr; }
int list_remove(void* node) { return re::list::remove(link(node)); }
int list_push_front(void* head, void* node) { return re::list::insert_after(link(head), link(node)); }
int list_push_back(void* head, void* node) { return re::list::insert_before(link(head), link(node)); }
void* list_append_all(void* dst, void* src) { return token(re::list::append_all(link(dst), link(src))); }

void* allocate() {
    auto block = std::make_unique<Block>();
    void* result = block->bytes.data();
    pf_blocks.push_back(std::move(block));
    return result;
}
void* field(void* value, int offset) { return static_cast<uint8_t*>(value) + offset; }
void copy3(void* dst, const void* src) {
#if UINTPTR_MAX == UINT32_MAX
    for (int i = 0; i < 3; ++i) static_cast<uint32_t*>(dst)[i] = static_cast<const uint32_t*>(src)[i];
#else
    const auto address = reinterpret_cast<std::uintptr_t>(src);
    bool native_record = false;
    for (const auto& block : pf_blocks) {
        const auto first = reinterpret_cast<std::uintptr_t>(block->bytes.data());
        if (address >= first && address + 12 <= first + block->bytes.size()) native_record = true;
    }
    for (int i = 0; i < 3; ++i) {
        static_cast<uint32_t*>(dst)[i] = native_record
            ? at<uint32_t>(const_cast<void*>(src), i * 4) : static_cast<const uint32_t*>(src)[i];
    }
#endif
}
double sqrt_guarded_53c9f0(float value) { return std::sqrt(static_cast<double>(value)); }
void* x7_g_5b313c = nullptr;
void* x7_g_5b3140 = nullptr;
float x7_g_5b3114 = 0.0f;
const float g_volume_min = 0.0f;
std::vector<int> pf_diagnostic_phases;
void fw_crowd_path_pool_empty(const void* context, int expanding) {
    CHECK(context != nullptr);
    pf_diagnostic_phases.push_back(expanding);
}

// Identity casts on Win32. Portable tests already provide the same mapping
// for the 32-bit link fields used by the stock queue functions.
inline re::list::Node* fw_path_link(void* p) { return link(p); }
inline void* fw_path_token(re::list::Node* n) { return token(n); }
#include "fw_crowd_pathfinding_extract.h"

using Search = int (__cdecl*)(int, void*, void*, void*, void*, uint32_t, const float*, const float*, float);

std::vector<void*> members(void* head) {
    std::vector<void*> result;
    std::set<void*> seen;
    for (void* n = list_first(head); n; n = list_next(head, n)) {
        if (!seen.insert(n).second || result.size() >= 4096) {
            CHECK(false); // Catch a duplicate/cycle instead of hanging the test.
            break;
        }
        CHECK(link(n)->next->prev == link(n));
        CHECK(link(n)->prev->next == link(n));
        result.push_back(n);
    }
    CHECK(link(head)->next->prev == link(head));
    CHECK(link(head)->prev->next == link(head));
    return result;
}

struct Fixture {
    void* ctx = nullptr;
    void* graph = nullptr;
    void* path = nullptr;
    std::vector<void*> search_nodes;
    std::vector<void*> path_nodes;
    std::vector<void*> vertices;
    explicit Fixture(unsigned search_capacity, unsigned path_capacity = 32) {
        pf_blocks.clear();
#if UINTPTR_MAX > UINT32_MAX
        pf_cells.clear();
        pf_links.clear();
        pf_link_tokens.clear();
#endif
        pf_diagnostic_phases.clear();
        x7_g_5b313c = nullptr;
        x7_g_5b3140 = nullptr;
        x7_g_5b3114 = 0.0f;
        ctx = allocate();
        graph = allocate();
        path = allocate();
        list_init(field(graph, 8));
        list_init(path);
        for (int offset : {0x18, 0x20, 0x28, 0x30, 0x38}) list_init(field(ctx, offset));
        at<void*>(ctx, 0) = graph;
        at<uint32_t>(ctx, 0x10) = 2;
        at<uint32_t>(ctx, 0x14) = 3;
        at<uint32_t>(ctx, 0x40) = search_capacity;
        at<uint32_t>(ctx, 0x44) = path_capacity;
        for (unsigned i = 0; i < search_capacity; ++i) add_search_node();
        for (unsigned i = 0; i < path_capacity; ++i) {
            void* n = allocate();
            path_nodes.push_back(n);
            list_push_back(field(ctx, 0x30), n);
        }
    }
    void add_search_node() {
        void* n = allocate();
        search_nodes.push_back(n);
        list_push_back(field(ctx, 0x28), n);
    }
    void* vertex(float x, float y = 0.0f) {
        void* n = allocate();
        list_init(n);
        at<float>(n, 0x10) = x;
        at<float>(n, 0x14) = y;
        at<float>(n, 0x18) = 0.0f;
        at<float>(n, 0x1c) = 10.0f;
        void* entry = allocate();
        at<void*>(entry, 8) = n;
        list_push_back(field(graph, 8), entry);
        vertices.push_back(n);
        return n;
    }
    void connect(void* a, void* b, float cost = 1.0f, uint32_t weight = 0, uint32_t flags = 0) {
        void* edge = allocate();
        at<float>(edge, 0) = cost;
        at<float>(edge, 4) = cost;
        at<uint32_t>(edge, 8) = weight;
        at<void*>(edge, 0xc) = a;
        at<void*>(edge, 0x10) = b;
        at<uint32_t>(edge, 0x14) = flags;
        for (void* n : {a, b}) {
            void* entry = allocate();
            at<void*>(entry, 8) = edge;
            list_push_back(n, entry);
        }
    }
    int run(Search search, void* start, void* goal, uint32_t max_cost = 0xffffffffu,
            float min_width = 1.0f) {
        return search(0, ctx, start, goal, path, max_cost, nullptr, nullptr, min_width);
    }
    void check_reclaimed(uint32_t generation = 4) {
        const auto free = members(field(ctx, 0x28));
        CHECK(std::set<void*>(free.begin(), free.end()) == std::set<void*>(search_nodes.begin(), search_nodes.end()));
        CHECK(members(field(ctx, 0x18)).empty());
        CHECK(members(field(ctx, 0x20)).empty());
        CHECK(at<uint32_t>(ctx, 0x10) == generation);
        CHECK(at<uint32_t>(ctx, 0x14) == generation + 1);
    }
    void check_path(const std::vector<void*>& expected) {
        const auto route = members(path);
        CHECK(route.size() == expected.size());
        for (std::size_t i = 0; i < route.size() && i < expected.size(); ++i)
            CHECK(at<void*>(route[i], 8) == expected[i]);
        const auto free = members(field(ctx, 0x30));
        std::set<void*> all(free.begin(), free.end());
        all.insert(route.begin(), route.end());
        CHECK(all == std::set<void*>(path_nodes.begin(), path_nodes.end()));
        CHECK(free.size() + route.size() == path_nodes.size());
    }
    void recycle_path() { list_append_all_at30_48aef0(ctx, path); }
};

void ordinary_routes(Search search) {
    Fixture fixture(6);
    void* start = fixture.vertex(0);
    void* detour = fixture.vertex(1, 4);
    void* middle = fixture.vertex(1);
    void* goal = fixture.vertex(2);
    fixture.connect(start, detour, 8);
    fixture.connect(start, middle);
    fixture.connect(detour, goal, 8);
    fixture.connect(middle, goal);
    CHECK(fixture.run(search, start, goal) == 1);
    fixture.check_path({start, middle, goal});
    fixture.check_reclaimed();
    CHECK(pf_diagnostic_phases.empty());
    fixture.recycle_path();
    CHECK(fixture.run(search, goal, goal) == 1);
    fixture.check_path({goal});
    fixture.check_reclaimed(6);
    CHECK(pf_diagnostic_phases.empty());
}

void queue_equivalence() {
    // Include equal costs at both ends, equal interior keys, and moves to
    // the front. The previous comparator's tie order must survive unchanged.
    Fixture fixture(96);
    auto* head = field(fixture.ctx, 0x18);
    const auto run = [&](auto insert, auto reposition) {
        std::vector<std::vector<void*>> states;
        unsigned i = 0;
        for (void* n : fixture.search_nodes) {
            list_remove(n);
            at<float>(n, 0x20) = static_cast<float>((i++ * 67u) % 13u);
            CHECK(insert(fixture.ctx, n) == 1);
            states.push_back(members(head));
        }
        for (void* n : fixture.search_nodes) {
            at<float>(n, 0x20) -= static_cast<float>((i++ * 11u) % 7u);
            CHECK(reposition(fixture.ctx, n) == 1);
            states.push_back(members(head));
        }
        list_append_all(field(fixture.ctx, 0x28), head);
        return states;
    };
    const auto previous = run(legacy_sorted_insert_f20_48b250, legacy_list_reinsert_by_f20_48b1e0);
    CHECK(previous == run(sorted_insert_f20_48b250, list_reinsert_by_f20_48b1e0));
}

void unavailable_start(bool legacy) {
    Fixture fixture(0);
    void* start = fixture.vertex(0);
    void* goal = fixture.vertex(1);
    fixture.connect(start, goal);
    bool trapped = false;
    int result = -1;
    try { result = fixture.run(legacy ? legacy_path_search : native_path_search, start, goal); }
    catch (const CheckedNullAccess&) { trapped = true; }
    CHECK(trapped == legacy);
    if (legacy) return;
    CHECK(result == 0);
    CHECK(x7_g_5b313c == nullptr);
    CHECK(pf_diagnostic_phases == std::vector<int>({0}));
    fixture.check_reclaimed();
    fixture.check_path({});
    // A subsequently available pool is usable after the failed request.
    fixture.add_search_node();
    fixture.add_search_node();
    CHECK(fixture.run(native_path_search, start, goal) == 1);
    fixture.check_path({start, goal});
    fixture.check_reclaimed(6);
}

void exhausted_during_expansion(bool legacy, bool wrap) {
    Fixture fixture(3);
    void* start = fixture.vertex(0);
    void* middle = fixture.vertex(1);
    void* side = fixture.vertex(0, 5);
    void* goal = fixture.vertex(2);
    fixture.connect(start, middle);
    fixture.connect(start, side);
    fixture.connect(middle, goal);
    if (wrap) {
        at<uint32_t>(fixture.ctx, 0x10) = 0xfffffffeu;
        at<uint32_t>(fixture.ctx, 0x14) = 0xffffffffu;
    }
    bool trapped = false;
    int result = -1;
    try { result = fixture.run(legacy ? legacy_path_search : native_path_search, start, goal); }
    catch (const CheckedNullAccess&) { trapped = true; }
    CHECK(trapped == legacy);
    if (legacy) return;
    CHECK(result == 0);
    CHECK(x7_g_5b313c == nullptr);
    CHECK(pf_diagnostic_phases == std::vector<int>({1}));
    fixture.check_reclaimed(wrap ? 2 : 4);
    fixture.check_path({});
    if (wrap) for (void* n : fixture.vertices) CHECK(at<uint32_t>(n, 0x20) == 0);
    // All three records are returned, including the detached current node.
    // Reuse the same graph nodes and their old cached pointers/generation tags.
    CHECK(fixture.run(native_path_search, start, middle) == 1);
    fixture.check_path({start, middle});
    fixture.check_reclaimed(wrap ? 4 : 6);
    fixture.recycle_path();
    CHECK(fixture.run(native_path_search, start, goal) == 0);
    fixture.check_reclaimed(wrap ? 6 : 8);
    fixture.check_path({});
}

void normal_no_path_and_admission() {
    Fixture fixture(4);
    void* start = fixture.vertex(0);
    void* blocked = fixture.vertex(1);
    void* goal = fixture.vertex(2);
    fixture.connect(start, blocked, 1, 50);
    fixture.connect(blocked, goal);
    CHECK(fixture.run(native_path_search, start, goal, 49) == 0);
    fixture.check_reclaimed();
    fixture.check_path({});
    CHECK(x7_g_5b313c == nullptr);
    CHECK(pf_diagnostic_phases.empty());
    at<float>(blocked, 0x1c) = 0.5f;
    CHECK(fixture.run(native_path_search, start, goal, 50) == 0);
    fixture.check_reclaimed(6);
    CHECK(pf_diagnostic_phases.empty());
    at<float>(blocked, 0x1c) = 10.0f;
    at<uint32_t>(blocked, 0xc) = 0x10000;
    CHECK(fixture.run(native_path_search, start, goal, 50) == 0);
    fixture.check_reclaimed(8);
    at<uint32_t>(blocked, 0xc) = 0;
    CHECK(fixture.run(native_path_search, start, goal, 50) == 1);
    fixture.check_path({start, blocked, goal});
    fixture.check_reclaimed(10);
}

void native_capacity_boundary() {
    // Exactly the normal 800-record native pool, independent of enemy count.
    Fixture fixture(800, 804);
    void* start = fixture.vertex(0);
    void* previous = start;
    for (int i = 1; i <= 800; ++i) {
        void* n = fixture.vertex(static_cast<float>(i));
        fixture.connect(previous, n);
        previous = n;
    }
    CHECK(fixture.run(native_path_search, start, previous) == 0);
    fixture.check_reclaimed();
    fixture.check_path({});
    CHECK(pf_diagnostic_phases == std::vector<int>({1}));
    CHECK(fixture.run(native_path_search, start, fixture.vertices[799]) == 1);
    fixture.check_path(std::vector<void*>(fixture.vertices.begin(), fixture.vertices.begin() + 800));
    fixture.check_reclaimed(6);
}
} // namespace

int main() {
    try {
        queue_equivalence();
        ordinary_routes(legacy_path_search);
        ordinary_routes(native_path_search);
        unavailable_start(true);
        unavailable_start(false);
        exhausted_during_expansion(true, false);
        exhausted_during_expansion(false, false);
        exhausted_during_expansion(false, true);
        normal_no_path_and_admission();
        native_capacity_boundary();
    } catch (const CheckedNullAccess&) {
        CHECK(false);
        std::fprintf(stderr, "Unexpected checked null access in corrected search\n");
    }
#if UINTPTR_MAX == UINT32_MAX
    const char* mode = "native Win32 layout and extracted production C++";
#else
    const char* mode = "portable pointer fixture and extracted production C++";
#endif
    std::printf("Crowd pathfinding: %d checks, %d failures (%s)\n", pf_checks, pf_failures, mode);
    return pf_failures ? 1 : 0;
}
