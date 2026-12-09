#include "fw_ui_density_rules.h"
#include "letterbox.h"
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <vector>
#if defined(_WIN32)
#include "fw_ui_density.h"
#include <memory>
#endif

namespace ui = fw031::ui_density;
namespace {
unsigned checks = 0;
void check(bool value, int line) {
    ++checks;
    if (!value) {
        std::fprintf(stderr, "Frontend density check failed at line %d\n", line);
        std::exit(1);
    }
}
#define CHECK(value) check((value), __LINE__)
bool nearly_equal(double a, double b) { return std::abs(a - b) < 0.0003; }
struct Vertex {
    float x, y, z, rhw;
    std::uint32_t color, specular;
    float u, v;
};
static_assert(sizeof(Vertex) == 32, "Native TL vertex layout");
void extent_and_input_tests() {
    for (auto size : {ui::Extent{0, 0}, {-1, 960}, {640, 480}, {1280, 0},
                      {640, 960}, {1280, 480}, {16385, 1000}, {1000, 16385}}) {
        const auto result = ui::target_extent(size.width, size.height);
        CHECK(result.width == 640 && result.height == 480);
    }
    auto t = ui::target_extent(2880, 2160);
    CHECK(t.width == 2880 && t.height == 2160);
    t = ui::target_extent(5760, 4320);
    CHECK(t.width == 2880 && t.height == 2160);
    t = ui::target_extent(2880, 2160, 200);
    CHECK(t.width == 1280 && t.height == 960);
    t = ui::target_extent(2880, 2160, 99);
    CHECK(t.width == 640 && t.height == 480);
    t = ui::target_extent(2880, 2160, 10000);
    CHECK(t.width == 2880 && t.height == 2160);
    const auto window4k = d3d::fit(3840, 2160, 640, 480);
    CHECK(window4k.w == 2560 && window4k.h == 1920);
    const auto box4k = d3d::letterbox(3840, 2160, 640, 480);
    CHECK(box4k.w == 2880 && box4k.h == 2160);
    // Same native output rectangle is published to the unmodified cursor code.
    // Test clipping/input alignment including fractional fits and after resize;
    // a resize changes the output rectangle, not the live raster allocation.
    for (auto desktop : {ui::Extent{320, 240}, {800, 600}, {1280, 720}, {1920, 1080},
                         {2560, 1440}, {3440, 1440}, {3840, 2160}, {5120, 2160}, {7680, 4320}}) {
        for (int letterbox = 0; letterbox < 2; ++letterbox) {
            const auto view = letterbox ? d3d::letterbox(desktop.width, desktop.height, 640, 480)
                                        : d3d::fit(desktop.width, desktop.height, 640, 480);
            for (auto allocated : {ui::Extent{1280, 960}, {2560, 1920}, {2880, 2160}}) {
                const auto scale = ui::scale_for(allocated);
                for (int y = 0; y <= 480; y += 15) for (int x = 0; x <= 640; x += 16) {
                    const double raster_x = ui::pixel_coordinate(static_cast<float>(x) - .5f, scale.x) + .5;
                    const double raster_y = ui::pixel_coordinate(static_cast<float>(y) - .5f, scale.y) + .5;
                    const double screen_x = view.x + raster_x * view.w / allocated.width;
                    const double screen_y = view.y + raster_y * view.h / allocated.height;
                    CHECK(nearly_equal(screen_x, view.x + static_cast<double>(x) * view.w / 640));
                    CHECK(nearly_equal(screen_y, view.y + static_cast<double>(y) * view.h / 480));
                    CHECK(nearly_equal((screen_x - view.x) * 640 / view.w, x));
                    CHECK(nearly_equal((screen_y - view.y) * 480 / view.h, y));
                }
            }
        }
    }
}
void scene_extent_and_input_tests() {
    const ui::Extent logical{1280,720};
    auto extent=ui::target_extent(2560,1440,logical);
    CHECK(extent.width==2560&&extent.height==1440);
    extent=ui::target_extent(3840,2160,logical);
    CHECK(extent.width==3840&&extent.height==2160);
    extent=ui::target_extent(7680,4320,logical);
    CHECK(extent.width==3840&&extent.height==2160);
    extent=ui::target_extent(2560,1440,logical,150);
    CHECK(extent.width==1920&&extent.height==1080);
    extent=ui::target_extent(2560,1440,ui::Extent{2560,1440});
    CHECK(extent.width==2560&&extent.height==1440);
    for(auto invalid:{ui::Extent{0,720},{1280,-1},{16385,720}}) {
        extent=ui::target_extent(3840,2160,invalid);
        CHECK(extent.width==640&&extent.height==480);
    }
    for(auto native:{logical,ui::Extent{1920,1080},ui::Extent{2560,1440}}) {
        for(auto desktop:{ui::Extent{1280,720},{1920,1080},{2560,1440},{3440,1440},
                          {3840,2160},{5120,2160},{7680,4320},{16384,16384}}) {
            for(bool boxed:{false,true}) {
                const auto view=boxed?d3d::letterbox(desktop.width,desktop.height,native.width,native.height):
                                      d3d::fit(desktop.width,desktop.height,native.width,native.height);
                const auto raster=ui::target_extent(view.w,view.h,native);
                CHECK(raster.width>=native.width&&raster.height>=native.height);
                CHECK(static_cast<std::uint64_t>(raster.width)*raster.height<=ui::maximum_target_pixels);
                const auto scale=ui::scale_for(raster,native);
                CHECK(scale.x<=4.5f&&scale.y<=4.5f);
                // Projected world coordinates can straddle the clipped edges.
                // Preserve normalized camera position, FOV, depth and the
                // same published view rectangle used by native mouse picking.
                for(int y=-180;y<=native.height+180;y+=180) for(int x=-160;x<=native.width+160;x+=160) {
                    Vertex vertex{static_cast<float>(x)-.5f,static_cast<float>(y)-.5f,
                                  .63f,.25f,0xdeadbeefu,0x01020304u,.35f,.85f};
                    const Vertex original=vertex;
                    if(ui::expanded(scale)) CHECK(ui::scale_xy(&vertex,1,sizeof(Vertex),scale));
                    CHECK(std::memcmp(&vertex.z,&original.z,24)==0);
                    const double normalized_x=(static_cast<double>(vertex.x)+.5)/raster.width;
                    const double normalized_y=(static_cast<double>(vertex.y)+.5)/raster.height;
                    CHECK(nearly_equal(normalized_x,static_cast<double>(x)/native.width));
                    CHECK(nearly_equal(normalized_y,static_cast<double>(y)/native.height));
                    const double screen_x=view.x+normalized_x*view.w,screen_y=view.y+normalized_y*view.h;
                    CHECK(nearly_equal((screen_x-view.x)*native.width/view.w,x));
                    CHECK(nearly_equal((screen_y-view.y)*native.height/view.h,y));
                }
            }
        }
    }
}
void vertex_tests() {
    for (float scale : {1.25f, 1.5f, 2.f, 3.f, 4.f, 4.5f}) {
        std::array<Vertex, 1002> vertices{};
        for (std::size_t n = 0; n < vertices.size(); ++n)
            vertices[n] = {static_cast<float>(n % 641) - .5f, static_cast<float>(n % 481) - .5f,
                           .25f, .5f, 0x1234abcdu, 0x5a00000fu, .125f, .875f};
        const auto original = vertices;
        CHECK(ui::scale_xy(vertices.data() + 1, 1000, 32, {scale, scale}));
        CHECK(std::memcmp(&vertices[0], &original[0], sizeof(Vertex)) == 0);
        CHECK(std::memcmp(&vertices[1001], &original[1001], sizeof(Vertex)) == 0);
        for (std::size_t n = 1; n <= 1000; ++n) {
            CHECK(nearly_equal(vertices[n].x, (original[n].x + .5) * scale - .5));
            CHECK(nearly_equal(vertices[n].y, (original[n].y + .5) * scale - .5));
            CHECK(std::memcmp(&vertices[n].z, &original[n].z, 24) == 0);
        }
        CHECK(ui::pixel_coordinate(-.5f, scale) == -.5f);
        CHECK(nearly_equal(ui::pixel_coordinate(639.5f, scale), 640 * scale - .5));
        CHECK(nearly_equal(ui::pixel_coordinate(479.5f, scale), 480 * scale - .5));
    }
    std::array<Vertex, 2> vertices{{{-.0f, 479.5f, .6f, .7f, 0x7fffffffu, 2, .5f, .25f},
                                  {639.5f, -.5f, .8f, .9f, 0xffffffffu, 3, 1.f, 0.f}}};
    const auto original = vertices;
    for (auto scale : {ui::Scale{}, {0.f, 2.f}, {2.f, 1.f}, {4.51f, 2.f},
                       {std::numeric_limits<float>::infinity(), 2.f},
                       {2.f, std::numeric_limits<float>::quiet_NaN()}}) {
        CHECK(!ui::scale_xy(vertices.data(), 2, 32, scale));
        CHECK(std::memcmp(vertices.data(), original.data(), sizeof vertices) == 0);
    }
    CHECK(!ui::scale_xy(nullptr, 2, 32, {2.f, 2.f}));
    CHECK(!ui::scale_xy(vertices.data(), 1001, 32, {2.f, 2.f}));
    CHECK(!ui::scale_xy(vertices.data(), 2, 28, {2.f, 2.f}));
    CHECK(std::memcmp(vertices.data(), original.data(), sizeof vertices) == 0);
    unsigned unlocks = 0;
    for (int retry = 0; retry < 3; ++retry) {
        CHECK(ui::finish_vertices(vertices.data(), 2, 32, {4.5f, 4.5f}, [&] {
            ++unlocks;
            CHECK(nearly_equal(vertices[0].y, 2159.5));
            CHECK(nearly_equal(vertices[1].x, 2879.5));
            return -1;
        }) == -1);
        CHECK(std::memcmp(vertices.data(), original.data(), sizeof vertices) == 0);
    }
    CHECK(ui::finish_vertices(vertices.data(), 2, 32, {4.5f, 4.5f}, [&] {
        ++unlocks; CHECK(nearly_equal(vertices[1].x, 2879.5)); return 0;
    }) == 0);
    CHECK(unlocks == 4 && nearly_equal(vertices[1].x, 2879.5));
    const auto scaled = vertices;
    CHECK(ui::finish_vertices(nullptr, 2, 32, {4.5f, 4.5f}, [&] { ++unlocks; return 0; }) == 0);
    CHECK(unlocks == 5 && std::memcmp(vertices.data(), scaled.data(), sizeof vertices) == 0);
}

// Own, attach and device references are tracked independently. This mock is an
// executable failure-injection test of the production allocation transaction,
// including rollback failures; it is not a Windows driver benchmark.
struct Backend {
    struct Surface { unsigned refs = 0; ui::Extent extent{}; std::uintptr_t attachment = 0; };
    std::array<Surface, 5> surfaces{};
    bool color_fail = false, color_size_fail = false, depth_fail = false, depth_size_fail = false;
    bool attach_fail = false, get_view_fail = false, high_bind_fail = false, old_bind_fail = false;
    bool high_view_fail = false, old_view_fail = false, clear_fail = false, restore_fail = false;
    bool high_bind_changes_on_failure = false, old_bind_changes_on_failure = false, query_fail = false;
    unsigned allocations = 0, queries = 0;
    std::uintptr_t bound = 1;
    ui::Viewport viewport{};
    explicit Backend(ui::Extent logical={}) {
        surfaces[1] = {2, logical, 2}; surfaces[2] = {2, logical, 0};
        viewport.width=static_cast<std::uint32_t>(logical.width);
        viewport.height=static_cast<std::uint32_t>(logical.height);
    }
    std::uintptr_t create_color(ui::Extent e) {
        ++allocations; if (color_fail) return 0;
        surfaces[3] = {1, e, 0}; if (color_size_fail) --surfaces[3].extent.width; return 3;
    }
    std::uintptr_t create_depth(ui::Extent e) {
        ++allocations; if (depth_fail) return 0;
        surfaces[4] = {1, e, 0}; if (depth_size_fail) --surfaces[4].extent.height; return 4;
    }
    bool matches(std::uintptr_t id, ui::Extent e) {
        return surfaces[id].extent.width == e.width && surfaces[id].extent.height == e.height;
    }
    bool attach(std::uintptr_t c, std::uintptr_t d) {
        if (attach_fail) return false;
        surfaces[c].attachment = d; ++surfaces[d].refs; return true;
    }
    bool get_viewport(ui::Viewport& v) { v = viewport; return !get_view_fail; }
    bool set_target(std::uintptr_t id) {
        const bool fail = id == 1 ? old_bind_fail : high_bind_fail;
        const bool changes = id == 1 ? old_bind_changes_on_failure : high_bind_changes_on_failure;
        if (fail && !changes) return false;
        CHECK(surfaces[id].refs > 0);
        ++surfaces[id].refs; release(bound); bound = id; return !fail;
    }
    std::uintptr_t bound_target() { ++queries; return query_fail ? 0 : bound; }
    bool set_viewport(const ui::Viewport& v) {
        const bool original=v.width==static_cast<std::uint32_t>(surfaces[1].extent.width)&&
                            v.height==static_cast<std::uint32_t>(surfaces[1].extent.height);
        if (original?old_view_fail:high_view_fail) return false;
        viewport = v; return true;
    }
    bool clear(bool depth) { CHECK(!depth || surfaces[bound].attachment != 0); return !clear_fail; }
    bool restore(std::uintptr_t id) { CHECK(surfaces[id].refs > 0); return !restore_fail; }
    void release(std::uintptr_t id) {
        if (!id) return;
        CHECK(surfaces[id].refs > 0);
        if (--surfaces[id].refs == 0 && surfaces[id].attachment) {
            const auto depth = surfaces[id].attachment;
            surfaces[id].attachment = 0; release(depth);
        }
    }
    void shutdown(ui::Upgrade r) {
        release(bound); bound = 0;
        if (r.committed) { release(r.original.depth); release(r.original.color); release(r.live.depth); release(r.live.color); }
        else { release(2); release(1); }
        for (const auto& s : surfaces) CHECK(s.refs == 0);
    }
};
void allocation_tests() {
    ui::Target original{}; original.color = 1; original.depth = 2;
    for(auto logical:{ui::Extent{},ui::Extent{1280,720}}) for (unsigned fail = 0; fail <= 16; ++fail) {
        Backend api(logical);
        original.size=logical;
        const ui::Extent physical=logical.width==640?ui::Extent{2880,2160}:ui::Extent{2560,1440};
        switch (fail) {
        case 1: api.color_fail = true; break;
        case 2: api.color_size_fail = true; break;
        case 3: api.depth_fail = true; break;
        case 4: api.depth_size_fail = true; break;
        case 5: api.attach_fail = true; break;
        case 6: api.get_view_fail = true; break;
        case 7: api.high_bind_fail = true; break;
        case 8: api.high_view_fail = true; break;
        case 9: api.clear_fail = true; break;
        case 10: api.clear_fail = api.old_bind_fail = true; break;
        case 11: api.clear_fail = api.old_view_fail = true; break;
        case 12: api.high_bind_fail = api.high_bind_changes_on_failure = true; break;
        case 13: api.clear_fail = api.old_bind_fail = api.old_bind_changes_on_failure = true; break;
        case 14: api.clear_fail = api.old_bind_fail = api.query_fail = true; break;
        case 15: api.high_bind_fail = api.high_bind_changes_on_failure = api.old_bind_fail = api.query_fail = true; break;
        case 16: api.high_bind_fail = api.old_bind_fail = api.query_fail = true; break;
        }
        const auto upgrade = ui::allocate_target(api, original, physical, true);
        CHECK(upgrade.committed == (fail == 0 || fail == 10 || fail >= 14));
        CHECK(upgrade.pending_fallback == (fail == 10 || fail >= 14));
        CHECK(upgrade.pending_viewport == (fail == 11));
        CHECK(upgrade.binding_known == (fail < 14));
        if (upgrade.committed) {
            CHECK(api.bound == (fail == 16 ? 1u : 3u) && upgrade.live.color == 3 && upgrade.live.depth == 4);
            CHECK(api.surfaces[1].refs == (api.bound == 1 ? 2u : 1u) && api.surfaces[2].refs == 2);
            CHECK(api.surfaces[3].refs == (api.bound == 3 ? 2u : 1u) && api.surfaces[4].refs == 2);
            CHECK(upgrade.live.size.width == physical.width && upgrade.live.size.height == physical.height);
            if (fail == 10 || fail >= 14) {
                const auto failed_restore = ui::restore_target(api, upgrade.original);
                CHECK(!failed_restore.bound);
                CHECK(api.surfaces[3].refs == (api.bound == 3 ? 2u : 1u));
                api.old_bind_fail = false;
            }
            const auto restored = ui::restore_target(api, upgrade.original);
            CHECK(restored.bound && restored.viewport_restored && api.bound == 1);
        } else {
            CHECK(api.bound == 1 && api.surfaces[3].refs == 0 && api.surfaces[4].refs == 0);
            if (fail == 11) {
                CHECK(api.viewport.width == static_cast<std::uint32_t>(physical.width)&&
                      upgrade.original.viewport.width == static_cast<std::uint32_t>(logical.width));
                api.old_view_fail = false;
                CHECK(api.set_viewport(upgrade.original.viewport));
            }
            CHECK(api.viewport.width == static_cast<std::uint32_t>(logical.width)&&
                  api.viewport.height == static_cast<std::uint32_t>(logical.height));
        }
        api.shutdown(upgrade);
    }
    original.size={};
    Backend api;
    const auto disabled = ui::allocate_target(api, original, {640, 480}, true);
    CHECK(!disabled.committed && api.allocations == 0);
    api.shutdown(disabled);
    Backend no_depth;
    no_depth.release(2); no_depth.release(2); no_depth.surfaces[1].attachment = 0;
    original.depth = 0;
    const auto upgrade = ui::allocate_target(no_depth, original, {1280, 960}, false);
    CHECK(upgrade.committed && upgrade.live.depth == 0 && no_depth.allocations == 1);
    no_depth.shutdown(upgrade);
    // Nonstandard clip/depth conventions are retained, not reinterpreted. The
    // optional allocation is discarded before changing the device binding.
    for(int variant=0;variant<8;++variant) {
        Backend clipped({1280,720});
        ui::Target native{}; native.color=1;native.depth=2;native.size={1280,720};
        switch(variant) {
        case 0:clipped.viewport.x=1;break;
        case 1:clipped.viewport.y=1;break;
        case 2:--clipped.viewport.width;break;
        case 3:--clipped.viewport.height;break;
        case 4:clipped.viewport.minimum_z=-.1f;break;
        case 5:clipped.viewport.maximum_z=1.1f;break;
        case 6:clipped.viewport.minimum_z=1.f;clipped.viewport.maximum_z=0.f;break;
        case 7:clipped.viewport.minimum_z=std::numeric_limits<float>::quiet_NaN();break;
        }
        const auto rejected=ui::allocate_target(clipped,native,{2560,1440},true);
        CHECK(!rejected.committed&&!rejected.pending_fallback&&!rejected.pending_viewport);
        CHECK(clipped.bound==1&&clipped.surfaces[3].refs==0&&clipped.surfaces[4].refs==0);
        clipped.shutdown(rejected);
    }
    Backend depth_range({1280,720});
    depth_range.viewport.minimum_z=.2f;depth_range.viewport.maximum_z=.8f;
    original.size={1280,720};original.depth=2;
    const auto ranged=ui::allocate_target(depth_range,original,{2560,1440},true);
    CHECK(ranged.committed&&depth_range.viewport.minimum_z==.2f&&depth_range.viewport.maximum_z==.8f);
    CHECK(ui::restore_target(depth_range,ranged.original).viewport_restored);
    CHECK(depth_range.viewport.width==1280&&depth_range.viewport.height==720&&
          depth_range.viewport.minimum_z==.2f&&depth_range.viewport.maximum_z==.8f);
    depth_range.shutdown(ranged);
}
} // namespace

#if defined(_WIN32)
namespace native_test {
static_assert(sizeof(void*) == 4, "Native ABI fixtures require Win32");
struct Driver;
struct Surface {
    void** table = nullptr;
    Driver* driver = nullptr;
    unsigned refs = 1;
    ui::Extent extent{};
    Surface* depth = nullptr;
    bool lost = false, lost_query_error = false;
};
struct Device {
    void** table = nullptr;
    Driver* driver = nullptr;
    Surface* bound = nullptr;
    ui::Viewport viewport{};
};
struct Driver {
    void** table = nullptr;
    std::vector<std::unique_ptr<Surface>> surfaces;
    Device device{};
    bool fail_color = false, fail_depth = false, fail_bind = false, fail_rollback = false;
    bool fail_high_view = false, fail_old_view = false, fail_clear = false, fail_restore = false;
    bool high_changes_on_failure = false, old_changes_on_failure = false, fail_get_target = false;
    unsigned creates = 0, clears = 0, primitive_calls = 0, indexed_calls = 0, target_queries = 0;
    std::vector<Vertex> submitted;
    void* indexed_vb = nullptr;
    void* indexed_indices = nullptr;
    std::uint32_t indexed_capacity = 0, indexed_count = 0;
};
unsigned long __stdcall surface_release(void* object) {
    auto& s = *static_cast<Surface*>(object);
    CHECK(s.refs > 0);
    if (--s.refs == 0 && s.depth) { surface_release(s.depth); s.depth = nullptr; }
    return s.refs;
}
int __stdcall surface_attach(void* object, void* target) {
    auto& s = *static_cast<Surface*>(object);
    CHECK(s.depth == nullptr);
    s.depth = static_cast<Surface*>(target); ++s.depth->refs; return 0;
}
int __stdcall surface_describe(void* object, void* desc_ptr) {
    auto& s = *static_cast<Surface*>(object);
    auto* desc = static_cast<std::uint32_t*>(desc_ptr);
    CHECK(desc[0] == 124);
    desc[2] = static_cast<std::uint32_t>(s.extent.height);
    desc[3] = static_cast<std::uint32_t>(s.extent.width); return 0;
}
int __stdcall surface_lost(void* object) {
    const auto& s = *static_cast<Surface*>(object);
    if (s.lost_query_error) return -1;
    return s.lost ? static_cast<int>(0x887601c2u) : 0;
}
int __stdcall surface_restore(void* object) {
    auto& s = *static_cast<Surface*>(object);
    if (s.driver->fail_restore) return -1;
    s.lost = false; return 0;
}
std::array<void*, 33>& surface_table() {
    static std::array<void*, 33> table{};
    table[2] = reinterpret_cast<void*>(surface_release);
    table[3] = reinterpret_cast<void*>(surface_attach);
    table[22] = reinterpret_cast<void*>(surface_describe);
    table[24] = reinterpret_cast<void*>(surface_lost);
    table[27] = reinterpret_cast<void*>(surface_restore);
    return table;
}
Surface* make_surface(Driver& driver, ui::Extent e) {
    auto s = std::make_unique<Surface>();
    s->table = surface_table().data(); s->driver = &driver; s->extent = e;
    Surface* result = s.get(); driver.surfaces.push_back(std::move(s)); return result;
}
int __stdcall driver_create(void* object, void* desc_ptr, void** output, void*) {
    auto& d = *static_cast<Driver*>(object);
    const auto* desc = static_cast<const std::uint32_t*>(desc_ptr);
    CHECK(desc[0] == 124); ++d.creates; *output = nullptr;
    const bool depth = desc[26] == 0x24000u;
    CHECK(depth || desc[26] == 0x2040u);
    CHECK(desc[1] == (depth ? 0x1007u : 7u));
    if (depth) CHECK(desc[18] == 32 && desc[19] == 0x400u && desc[21] == 16 && desc[23] == 0xffffu);
    if (depth ? d.fail_depth : d.fail_color) return -1;
    *output = make_surface(d, {static_cast<int>(desc[3]), static_cast<int>(desc[2])}); return 0;
}
int __stdcall device_target(void* object, void* target, std::uint32_t flags) {
    auto& d = *static_cast<Device*>(object);
    auto* s = static_cast<Surface*>(target);
    CHECK(flags == 0 && s && s->refs > 0);
    const bool original=s==d.driver->surfaces.front().get();
    const bool fail = original ? d.driver->fail_rollback : d.driver->fail_bind;
    const bool changes = original ? d.driver->old_changes_on_failure : d.driver->high_changes_on_failure;
    if (fail && !changes) return -1;
    ++s->refs; if (d.bound) surface_release(d.bound); d.bound = s; return fail ? -1 : 0;
}
int __stdcall device_get_target(void* object, void** output) {
    auto& d = *static_cast<Device*>(object);
    ++d.driver->target_queries; *output = nullptr;
    if (d.driver->fail_get_target) return -1;
    CHECK(d.bound && d.bound->refs > 0);
    ++d.bound->refs; *output = d.bound; return 0;
}
int __stdcall device_get_view(void* object, ui::Viewport* viewport) {
    *viewport = static_cast<Device*>(object)->viewport; return 0;
}
int __stdcall device_set_view(void* object, const ui::Viewport* viewport) {
    auto& d = *static_cast<Device*>(object);
    const auto native=d.driver->surfaces.front()->extent;
    const bool original=viewport->width==static_cast<std::uint32_t>(native.width)&&
                        viewport->height==static_cast<std::uint32_t>(native.height);
    if (original ? d.driver->fail_old_view : d.driver->fail_high_view) return -1;
    d.viewport = *viewport; return 0;
}
int __stdcall device_clear(void* object, std::uint32_t count, void* rectangles,
                           std::uint32_t flags, std::uint32_t color, float z, std::uint32_t stencil) {
    auto& d = *static_cast<Device*>(object);
    CHECK(count == 0 && rectangles == nullptr && color == 0 && z == 1.f && stencil == 0);
    CHECK(flags == (d.bound->depth ? 3u : 1u));
    ++d.driver->clears; return d.driver->fail_clear ? -1 : 0;
}
int __stdcall device_primitive(void* object, std::uint32_t type, std::uint32_t fvf,
                               void* vertices, std::uint32_t count, std::uint32_t flags) {
    auto& d = *static_cast<Device*>(object);
    CHECK(type == 3u || type == 6u); CHECK(fvf == 0x1c4u && flags == 0);
    ++d.driver->primitive_calls;
    if (vertices && count <= 1000) {
        const auto* first = static_cast<const Vertex*>(vertices);
        d.driver->submitted.assign(first, first + count);
    }
    return 17;
}
int __stdcall device_indexed(void* object, std::uint32_t type, void* vb, std::uint32_t start,
                             std::uint32_t capacity, void* indices, std::uint32_t count, std::uint32_t flags) {
    auto& d = *static_cast<Device*>(object);
    CHECK(type == 4u && start == 0 && flags == 0);
    ++d.driver->indexed_calls; d.driver->indexed_vb = vb; d.driver->indexed_indices = indices;
    d.driver->indexed_capacity = capacity; d.driver->indexed_count = count; return 23;
}
struct Fixture {
    Driver driver{};
    std::array<void*, 31> dd_table{};
    std::array<void*, 49> device_table{};
    alignas(4) std::array<std::uint8_t, 0x3bc> owner{};
    alignas(4) std::array<std::uint8_t, 0x30> format{};
    Surface *original_color, *original_depth;
    explicit Fixture(ui::Extent logical={}) {
        ui::state() = {}; ui::state().configured = true;
        dd_table[6] = reinterpret_cast<void*>(driver_create); driver.table = dd_table.data();
        device_table[8] = reinterpret_cast<void*>(device_target);
        device_table[9] = reinterpret_cast<void*>(device_get_target);
        device_table[10] = reinterpret_cast<void*>(device_clear);
        device_table[13] = reinterpret_cast<void*>(device_set_view);
        device_table[15] = reinterpret_cast<void*>(device_get_view);
        device_table[25] = reinterpret_cast<void*>(device_primitive);
        device_table[32] = reinterpret_cast<void*>(device_indexed);
        driver.device.table = device_table.data(); driver.device.driver = &driver;
        original_color = make_surface(driver, logical); original_depth = make_surface(driver, logical);
        driver.device.viewport.width=static_cast<std::uint32_t>(logical.width);
        driver.device.viewport.height=static_cast<std::uint32_t>(logical.height);
        surface_attach(original_color, original_depth);
        device_target(&driver.device, original_color, 0);
        ui::field<void*>(owner.data(), 0x354) = &driver;
        ui::field<void*>(owner.data(), 0x35c) = &driver.device;
        ui::field<void*>(owner.data(), 0x368) = original_color;
        ui::field<void*>(owner.data(), 0x36c) = original_depth;
        ui::field<void*>(owner.data(), 0x39c) = format.data();
        ui::field<std::uint32_t>(format.data(), 0x10) = 16;
        ui::field<std::uint32_t>(format.data(), 0x18) = 0xffffu;
        ui::field<int>(owner.data(), 0x3ac) = logical.width; ui::field<int>(owner.data(), 0x3b0) = logical.height;
        // SPPD_Modify restores user settings after creating the temporary mode.
        ui::field<int>(owner.data(), 0x1c4) = logical.width==640?3840:logical.width;
        ui::field<int>(owner.data(), 0x1c8) = logical.width==640?2160:logical.height;
    }
    void upgrade(bool independent = true) {
        ui::ModeRequest request(0x83, 640, 480);
        ui::try_upgrade(owner.data(), independent, 2880, 2160);
        CHECK(ui::field<int>(owner.data(), 0x1c4) == 3840 && ui::field<int>(owner.data(), 0x1c8) == 2160);
    }
    void upgrade_scene(int output_width=2560,int output_height=1440,bool independent=true) {
        const auto logical=original_color->extent;
        ui::ModeRequest request(0x40,static_cast<std::uint32_t>(logical.width),static_cast<std::uint32_t>(logical.height));
        ui::try_upgrade(owner.data(),independent,output_width,output_height);
        CHECK(ui::field<int>(owner.data(),0x1c4)==logical.width&&ui::field<int>(owner.data(),0x1c8)==logical.height);
    }
    ~Fixture() {
        ui::before_driver_release(owner.data());
        surface_release(driver.device.bound); driver.device.bound = nullptr;
        surface_release(ui::field<void*>(owner.data(), 0x36c));
        surface_release(ui::field<void*>(owner.data(), 0x368));
        for (const auto& s : driver.surfaces) CHECK(s->refs == 0);
        CHECK(!ui::state().active && !ui::state().owner && !ui::state().pending_viewport);
    }
};
void tests() {
    {
        Fixture f;
        CHECK(!ui::state().requested_frontend);
        { ui::ModeRequest menu(0x83, 640, 480); CHECK(ui::state().requested_frontend);
          { ui::ModeRequest mission(0x40, 640, 480); CHECK(!ui::state().requested_frontend); }
          CHECK(ui::state().requested_frontend); }
        CHECK(!ui::state().requested_frontend);
        f.upgrade();
        CHECK(ui::state().active && ui::raster_scale(f.owner.data()).x == 4.5f);
        CHECK(ui::raster_scale(nullptr).x == 1.f);
        CHECK(ui::field<int>(f.owner.data(), 0x3ac) == 2880 && ui::field<int>(f.owner.data(), 0x3b0) == 2160);
        CHECK(f.original_color->refs == 1 && f.original_depth->refs == 2);
        std::array<Vertex, 2> points{{{-.5f, -.5f, .1f, 2.f, 1, 2, .25f, .75f},
                                     {639.5f, 479.5f, .8f, 1.f, 3, 4, 1.f, 0.f}}};
        const auto original = points;
        CHECK(ui::draw_primitive(f.owner.data(), 6, points.data(), 2) == 17);
        CHECK(f.driver.primitive_calls == 1 && f.driver.submitted.size() == 2);
        CHECK(std::memcmp(points.data(), original.data(), sizeof points) == 0);
        CHECK(f.driver.submitted[0].x == -.5f && f.driver.submitted[1].x == 2879.5f);
        CHECK(f.driver.submitted[1].y == 2159.5f);
        CHECK(std::memcmp(&f.driver.submitted[1].z, &points[1].z, 24) == 0);
        alignas(4) std::array<std::uint8_t, 0x30> batch{};
        std::array<std::uint16_t, 3> indices{0, 1, 0};
        ui::field<std::uint32_t>(batch.data(), 8) = 32;
        ui::field<std::uint32_t>(batch.data(), 0xc) = 1000;
        ui::field<std::uint32_t>(batch.data(), 0x10) = 2;
        ui::field<void*>(batch.data(), 0x14) = points.data();
        ui::field<void*>(batch.data(), 0x28) = &points;
        ui::field<void*>(batch.data(), 0x2c) = indices.data();
        ui::field<std::uint32_t>(batch.data(), 0x20) = 3;
        int unlocks = 0;
        CHECK(ui::finish_batch(f.owner.data(), batch.data(), [&](void* b) {
            ++unlocks; CHECK(b == batch.data() && points[1].x == 2879.5f); return -1;
        }) == -1);
        CHECK(std::memcmp(points.data(), original.data(), sizeof points) == 0);
        CHECK(ui::finish_batch(f.owner.data(), batch.data(), [&](void* b) {
            ++unlocks; CHECK(points[1].x == 2879.5f);
            ui::field<void*>(b, 0x14) = nullptr; ui::field<void*>(b, 0x18) = nullptr; return 0;
        }) == 0);
        CHECK(ui::finish_batch(f.owner.data(), batch.data(), [&](void*) { ++unlocks; return 0; }) == 0);
        CHECK(unlocks == 3 && points[1].x == 2879.5f);
        CHECK(ui::draw_indexed_batch(f.owner.data(), batch.data()) == 23);
        CHECK(f.driver.indexed_calls == 1 && f.driver.indexed_vb == &points &&
              f.driver.indexed_indices == indices.data() && f.driver.indexed_capacity == 1000 && f.driver.indexed_count == 3);
        CHECK(ui::recover_present(f.owner.data()));
        CHECK(!ui::state().active && ui::raster_scale(f.owner.data()).x == 1.f);
        CHECK(f.driver.device.bound == f.original_color && f.driver.device.viewport.width == 640);
        CHECK(ui::field<int>(f.owner.data(), 0x3ac) == 640 && ui::field<int>(f.owner.data(), 0x3b0) == 480);
        CHECK(f.driver.surfaces[2]->refs == 0 && f.driver.surfaces[3]->refs == 0);
        ui::begin_present(f.owner.data()); CHECK(!ui::state().pending_fallback);
    }
    for (unsigned fail = 0; fail <= 8; ++fail) {
        Fixture f;
        if (fail == 0) ui::state().enabled = false;
        if (fail == 2) f.driver.fail_color = true;
        if (fail == 3) f.driver.fail_depth = true;
        if (fail == 4) f.driver.fail_bind = true;
        if (fail == 5) f.driver.fail_high_view = true;
        if (fail == 6) f.driver.fail_clear = true;
        if (fail == 7) f.driver.fail_clear = f.driver.fail_rollback = true;
        if (fail == 8) f.driver.fail_clear = f.driver.fail_old_view = true;
        f.upgrade(fail != 1);
        CHECK(ui::state().active == (fail == 7));
        CHECK(ui::state().pending_viewport == (fail == 8));
        if (fail == 7) {
            CHECK(ui::state().pending_fallback && f.driver.device.bound != f.original_color);
            CHECK(!ui::recover_present(f.owner.data()));
            CHECK(f.original_color->refs == 1 && f.driver.surfaces[2]->refs == 2);
            f.driver.fail_rollback = false;
        }
        if (fail == 8) {
            CHECK(f.driver.device.bound == f.original_color && f.driver.device.viewport.width == 2880);
            CHECK(!ui::recover_present(f.owner.data()) && ui::state().pending_viewport);
            f.driver.fail_old_view = false;
        }
        ui::begin_present(f.owner.data());
        CHECK(!ui::state().active && !ui::state().pending_fallback && !ui::state().pending_viewport);
        CHECK(f.driver.device.bound == f.original_color && f.driver.device.viewport.width == 640);
        CHECK(ui::field<int>(f.owner.data(), 0x3ac) == 640);
    }
    {
        Fixture f; f.upgrade();
        f.original_color->lost = f.original_depth->lost = true;
        f.driver.fail_restore = true;
        CHECK(!ui::recover_present(f.owner.data()) && ui::state().active);
        f.driver.fail_restore = false; f.driver.fail_old_view = true;
        CHECK(ui::recover_present(f.owner.data()));
        CHECK(!ui::state().active && ui::state().pending_viewport && ui::state().owner == f.owner.data());
        CHECK(f.driver.device.bound == f.original_color && f.driver.surfaces[2]->refs == 0);
        f.driver.fail_old_view = false;
        ui::begin_present(f.owner.data());
        CHECK(!ui::state().owner && !ui::state().pending_viewport && f.driver.device.viewport.width == 640);
    }
    {
        Fixture f; f.upgrade();
        f.original_color->lost_query_error = true;
        CHECK(!ui::recover_present(f.owner.data()) && ui::state().active);
        CHECK(f.driver.device.bound != f.original_color && f.driver.surfaces[2]->refs == 2);
        f.original_color->lost_query_error = false;
        ui::begin_present(f.owner.data());
        CHECK(!ui::state().active && f.driver.device.bound == f.original_color);
    }
    {
        Fixture f; f.upgrade();
        auto* depth = static_cast<Surface*>(ui::field<void*>(f.owner.data(), 0x36c));
        depth->lost = true; f.driver.fail_restore = true;
        ui::restore_depth(f.owner.data());
        CHECK(ui::state().active && ui::state().pending_fallback);
        f.driver.fail_restore = false;
        ui::begin_present(f.owner.data());
        CHECK(!ui::state().active && f.driver.device.bound == f.original_color && depth->refs == 0);
    }
    {
        Fixture f;
        f.driver.fail_bind = f.driver.high_changes_on_failure = true;
        f.upgrade();
        CHECK(!ui::state().active && !ui::state().owner);
        CHECK(f.driver.device.bound == f.original_color && f.driver.device.viewport.width == 640);
        CHECK(f.original_color->refs == 2 && f.original_depth->refs == 2);
        CHECK(f.driver.surfaces[2]->refs == 0 && f.driver.surfaces[3]->refs == 0);
        CHECK(f.driver.target_queries == 1); // Failed high bind really changed target; query ref was released.
    }
    for (bool viewport_fail : {false, true}) {
        Fixture f;
        f.driver.fail_clear = f.driver.fail_rollback = f.driver.old_changes_on_failure = true;
        f.driver.fail_old_view = viewport_fail;
        f.upgrade();
        CHECK(!ui::state().active && ui::state().pending_viewport == viewport_fail);
        CHECK(f.driver.device.bound == f.original_color && ui::field<int>(f.owner.data(), 0x3ac) == 640);
        CHECK(f.original_color->refs == 2 && f.driver.surfaces[2]->refs == 0);
        CHECK(f.driver.target_queries == 1);
        if (viewport_fail) {
            CHECK(!ui::ready_for_scene(f.owner.data()));
            CHECK(ui::draw_primitive(f.owner.data(), 3, nullptr, 0) == -1);
            CHECK(f.driver.primitive_calls == 0);
            f.driver.fail_old_view = false;
            CHECK(ui::ready_for_scene(f.owner.data()));
        }
        CHECK(f.driver.device.viewport.width == 640);
    }
    {
        Fixture f; f.upgrade();
        f.driver.fail_rollback = f.driver.old_changes_on_failure = f.driver.fail_old_view = true;
        CHECK(ui::recover_present(f.owner.data()));
        CHECK(!ui::state().active && ui::state().pending_viewport && f.driver.device.bound == f.original_color);
        CHECK(f.driver.surfaces[2]->refs == 0 && f.original_color->refs == 2);
        CHECK(!ui::ready_for_scene(f.owner.data()) && !ui::begin_present(f.owner.data()));
        f.driver.fail_old_view = false;
        CHECK(ui::ready_for_scene(f.owner.data()));
        CHECK(!ui::state().owner && f.driver.device.viewport.width == 640);
    }
    for (bool high_changes : {false, true}) {
        Fixture f;
        f.driver.fail_bind = f.driver.fail_rollback = f.driver.fail_get_target = true;
        f.driver.high_changes_on_failure = high_changes;
        f.upgrade();
        CHECK(!ui::state().active && ui::state().pending_fallback && ui::state().staged.color != 0);
        CHECK(ui::field<void*>(f.owner.data(), 0x368) == f.original_color);
        CHECK(ui::field<void*>(f.owner.data(), 0x36c) == f.original_depth);
        CHECK(ui::field<int>(f.owner.data(), 0x3ac) == 640 && ui::raster_scale(f.owner.data()).x == 1.f);
        CHECK(f.driver.device.bound == (high_changes ? f.driver.surfaces[2].get() : f.original_color));
        CHECK(!ui::ready_for_scene(f.owner.data()) && !ui::begin_present(f.owner.data()));
        CHECK(ui::draw_primitive(f.owner.data(), 3, nullptr, 0) == -1);
        CHECK(ui::draw_indexed_batch(f.owner.data(), nullptr) == -1);
        CHECK(f.driver.primitive_calls == 0 && f.driver.indexed_calls == 0);
        CHECK(f.driver.surfaces[2]->refs == (high_changes ? 2u : 1u));
        f.driver.fail_rollback = false; // A successful binding remains sufficient even if queries are unavailable.
        CHECK(ui::ready_for_scene(f.owner.data()));
        CHECK(!ui::state().owner && !ui::state().staged.color && !ui::state().pending_fallback);
        CHECK(f.driver.device.bound == f.original_color && f.original_color->refs == 2);
        CHECK(f.driver.surfaces[2]->refs == 0 && f.driver.surfaces[3]->refs == 0);
    }
    {
        Fixture f; f.upgrade();
        f.driver.fail_rollback = f.driver.old_changes_on_failure = f.driver.fail_get_target = true;
        CHECK(!ui::recover_present(f.owner.data()));
        CHECK(ui::state().active && ui::state().pending_fallback && f.driver.device.bound == f.original_color);
        CHECK(ui::raster_scale(f.owner.data()).x == 1.f && !ui::ready_for_scene(f.owner.data()));
        CHECK(ui::draw_indexed_batch(f.owner.data(), nullptr) == -1 && f.driver.indexed_calls == 0);
        f.driver.fail_rollback = false;
        CHECK(ui::ready_for_scene(f.owner.data()));
        CHECK(!ui::state().active && !ui::state().owner && f.driver.surfaces[2]->refs == 0);
    }
    for (bool high_changes : {false, true}) {
        Fixture f;
        f.driver.fail_bind = f.driver.fail_rollback = f.driver.fail_get_target = true;
        f.driver.high_changes_on_failure = high_changes;
        f.upgrade();
        CHECK(ui::state().staged.color && !ui::ready_for_scene(f.owner.data()));
        // Destruction while binding is still unknown must balance both sets.
    }
    {
        Fixture f;
        ui::try_upgrade(f.owner.data(), true, 2880, 2160);
        CHECK(f.driver.creates == 0); // A 640x480 mission has no temporary-mode marker.
        { ui::ModeRequest mission(0x40, 640, 480); ui::try_upgrade(f.owner.data(), true, 2880, 2160); }
        CHECK(f.driver.creates == 0);
    }
}
void scene_tests() {
    CHECK(ui::State{}.scene_enabled&&ui::State{}.frontend_enabled&&ui::State{}.enabled);
    for(auto logical:{ui::Extent{1280,720},ui::Extent{1920,1080}}) {
        Fixture f(logical);
        ui::state().frontend_enabled=false; // Frontend and scene controls are independent.
        const auto original_owner=f.owner;
        f.driver.device.viewport.minimum_z=.15f;f.driver.device.viewport.maximum_z=.85f;
        f.upgrade_scene(logical.width*2,logical.height*2);
        CHECK(ui::state().active&&!ui::state().frontend&&ui::state().logical.width==logical.width);
        CHECK(ui::raster_scale(f.owner.data()).x==2.f&&ui::raster_scale(f.owner.data()).y==2.f);
        CHECK(f.driver.device.viewport.width==static_cast<std::uint32_t>(logical.width*2)&&
              f.driver.device.viewport.height==static_cast<std::uint32_t>(logical.height*2));
        CHECK(f.driver.device.viewport.minimum_z==.15f&&f.driver.device.viewport.maximum_z==.85f);
        CHECK(f.driver.device.bound->extent.width==logical.width*2&&
              f.driver.device.bound->depth->extent.height==logical.height*2);
        // The entire display context is unchanged except for its two live
        // surface handles and raster extents: saved mode, input and projection
        // setup do not receive the physical dimensions.
        for(std::size_t offset=0;offset<f.owner.size();++offset) {
            if((offset>=0x368&&offset<0x370)||(offset>=0x3ac&&offset<0x3b4)) continue;
            CHECK(f.owner[offset]==original_owner[offset]);
        }
        std::array<Vertex,3> points{{{-.5f,-.5f,.1f,2.f,1,2,.25f,.75f},
            {static_cast<float>(logical.width)-.5f,static_cast<float>(logical.height)-.5f,.8f,1.f,3,4,1.f,0.f},
            {static_cast<float>(logical.width)/2.f-.5f,static_cast<float>(logical.height)/2.f-.5f,.5f,.5f,5,6,.5f,.5f}}};
        const auto original=points;
        CHECK(ui::draw_primitive(f.owner.data(),6,points.data(),3)==17);
        CHECK(std::memcmp(points.data(),original.data(),sizeof points)==0);
        CHECK(f.driver.submitted[0].x==-.5f&&f.driver.submitted[1].x==static_cast<float>(logical.width*2)-.5f);
        CHECK(f.driver.submitted[1].y==static_cast<float>(logical.height*2)-.5f);
        CHECK(f.driver.submitted[2].x==static_cast<float>(logical.width)-.5f);
        CHECK(std::memcmp(&f.driver.submitted[2].z,&points[2].z,24)==0);
        for(std::uint32_t capacity:{256u,1000u}) {
            std::vector<Vertex> vertices(capacity,points[2]);
            std::vector<std::uint16_t> indices(capacity*3,0);
            const auto original_indices=indices;
            alignas(4) std::array<std::uint8_t,0x30> batch{};
            ui::field<std::uint32_t>(batch.data(),8)=32;
            ui::field<std::uint32_t>(batch.data(),0xc)=capacity;
            ui::field<std::uint32_t>(batch.data(),0x10)=capacity;
            ui::field<void*>(batch.data(),0x14)=vertices.data();
            ui::field<void*>(batch.data(),0x28)=&vertices;
            ui::field<void*>(batch.data(),0x2c)=indices.data();
            ui::field<std::uint32_t>(batch.data(),0x20)=capacity*3;
            CHECK(ui::finish_batch(f.owner.data(),batch.data(),[&](void* b) {
                ui::field<void*>(b,0x14)=nullptr;return 0;
            })==0);
            for(const auto& vertex:vertices) {
                CHECK(vertex.x==static_cast<float>(logical.width)-.5f&&vertex.y==static_cast<float>(logical.height)-.5f);
                CHECK(std::memcmp(&vertex.z,&points[2].z,24)==0);
            }
            CHECK(ui::draw_indexed_batch(f.owner.data(),batch.data())==23);
            CHECK(f.driver.indexed_capacity==capacity&&f.driver.indexed_count==capacity*3&&
                  f.driver.indexed_vb==&vertices&&f.driver.indexed_indices==indices.data());
            CHECK(indices==original_indices);
        }
        CHECK(ui::recover_present(f.owner.data()));
        CHECK(!ui::state().active&&f.driver.device.bound==f.original_color);
        CHECK(f.driver.device.viewport.width==static_cast<std::uint32_t>(logical.width)&&
              f.driver.device.viewport.height==static_cast<std::uint32_t>(logical.height));
        CHECK(f.driver.device.viewport.minimum_z==.15f&&f.driver.device.viewport.maximum_z==.85f);
        CHECK(f.owner==original_owner);
    }
    for(int fail=0;fail<8;++fail) {
        Fixture f({1280,720});
        if(fail==0) ui::state().scene_enabled=false;
        if(fail==2) f.driver.fail_depth=true;
        if(fail==3) f.driver.fail_clear=f.driver.fail_old_view=true;
        if(fail==4) f.driver.fail_bind=f.driver.high_changes_on_failure=true;
        if(fail==5) f.driver.fail_bind=f.driver.high_changes_on_failure=f.driver.fail_rollback=f.driver.fail_get_target=true;
        if(fail==6) f.driver.device.viewport.x=1;
        if(fail==7) ui::state().enabled=false;
        f.upgrade_scene(2560,1440,fail!=1);
        CHECK(!ui::state().active);
        CHECK(ui::field<int>(f.owner.data(),0x3ac)==1280&&ui::field<int>(f.owner.data(),0x3b0)==720);
        if(fail==3||fail==5) {
            CHECK(!ui::ready_for_scene(f.owner.data())&&!ui::begin_present(f.owner.data()));
            CHECK(ui::draw_primitive(f.owner.data(),3,nullptr,0)==-1&&f.driver.primitive_calls==0);
            CHECK(ui::draw_indexed_batch(f.owner.data(),nullptr)==-1&&f.driver.indexed_calls==0);
            f.driver.fail_old_view=false;f.driver.fail_rollback=false;
            CHECK(ui::ready_for_scene(f.owner.data())&&ui::begin_present(f.owner.data()));
            CHECK(f.driver.device.viewport.width==1280&&f.driver.device.viewport.height==720);
        }
        CHECK(f.driver.device.bound==f.original_color);
    }
    {
        Fixture f({2560,1440});f.upgrade_scene();
        CHECK(f.driver.creates==0&&!ui::state().active); // Already a full-resolution scene.
    }
    {
        Fixture f;ui::state().scene_enabled=false;f.upgrade();
        CHECK(ui::state().active&&ui::state().frontend); // SceneHD=0 leaves FrontendHD available.
    }
    {
        Fixture f({1280,720});f.upgrade_scene();
        f.driver.fail_rollback=f.driver.old_changes_on_failure=f.driver.fail_old_view=true;
        CHECK(ui::recover_present(f.owner.data()));
        CHECK(!ui::state().active&&ui::state().pending_viewport&&f.driver.device.bound==f.original_color);
        CHECK(!ui::ready_for_scene(f.owner.data()));
        f.driver.fail_old_view=false;
        CHECK(ui::ready_for_scene(f.owner.data())&&f.driver.device.viewport.width==1280);
        CHECK(ui::field<int>(f.owner.data(),0x3ac)==1280&&ui::raster_scale(f.owner.data()).x==1.f);
    }
    // Fixture destruction exercises the real release adapter after each
    // transition, including a dense scene abandoned without presentation.
    for(int transition=0;transition<9;++transition) {
        if(transition%3==1) {Fixture frontend;frontend.upgrade();CHECK(ui::state().frontend);}
        else {Fixture scene({1280,720});scene.upgrade_scene();CHECK(!ui::state().frontend);}
        CHECK(!ui::state().owner&&!ui::state().active&&!ui::state().staged.color);
    }
}
} // namespace native_test
#endif

int main() {
    extent_and_input_tests(); scene_extent_and_input_tests(); vertex_tests(); allocation_tests();
#if defined(_WIN32)
    native_test::tests();native_test::scene_tests();
    std::printf("Frontend density: %u checks, 0 failures (Win32 ABI, frontend/scene raster, camera coordinates, input rectangle and surface rollback).\n", checks);
#else
    std::printf("Frontend density: %u checks, 0 failures (portable rules; native Win32 interface cases not run).\n", checks);
#endif
    return 0;
}
