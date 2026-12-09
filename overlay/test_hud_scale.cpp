#include "fw_hud_scale_rules.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>

#define CHECK(x) do { if(!(x)) { std::fprintf(stderr,"HUD scale check failed at %d: %s\n",__LINE__,#x); std::exit(1); } } while(false)
using namespace fw031::hud;
static bool near(float a,float b) { return std::fabs(a-b)<0.001f; }

int main() {
    CHECK(effective_percent(0,1684,1092)==150);
    CHECK(effective_percent(0,1920,1080)==150);
    CHECK(effective_percent(0,2560,1440)==200);
    CHECK(effective_percent(0,1280,720)==125);
    CHECK(effective_percent(200,640,480)==100);
    CHECK(effective_percent(200,800,600)==125);
    CHECK(effective_percent(150,1920,1080,false)==100);
    CHECK(effective_percent(-1,1920,1080)==100);
    CHECK(effective_percent(999,1920,1080)==200);

    // The logical640x480 frontend can now have an independent dense raster.
    // These decisions select source detail only; hit-test transforms stay native.
    CHECK(raster_density_percent(100,640,480,640,480)==100);
    CHECK(raster_density_percent(100,640,480,1280,960)==200);
    CHECK(raster_density_percent(100,640,480,1920,1440)==300);
    CHECK(raster_density_percent(100,640,480,2880,2160)==450);
    CHECK(raster_density_percent(150,3840,2160,3840,2160)==150);
    CHECK(raster_density_percent(200,1920,1080,3840,2160)==400);
    CHECK(raster_density_percent(150,640,480,0,0)==150);
    CHECK(raster_density_percent(150,std::numeric_limits<float>::quiet_NaN(),480,2880,2160)==150);
    CHECK(raster_density_percent(150,640,480,20000,2160)==150);
    CHECK(raster_density_percent(100,640,480,2881,2160)==451);
    CHECK(raster_density_percent(200,1,1,16384,16384)==1200);

    // A native 321x138 strike-team panel stays right/bottom anchored, and
    // inverse hit testing reaches the same logical button at every scale.
    for(int percent:{100,150,200}) {
        const float width=to_logical(1920.f,percent),height=to_logical(1080.f,percent);
        const Point corner={width-321.f,height-138.f};
        const Point physical=to_physical(corner,percent);
        CHECK(near(physical.x+to_physical(321.f,percent),1920.f));
        CHECK(near(physical.y+to_physical(138.f,percent),1080.f));
        const Point button={corner.x+46.f,corner.y+34.f};
        const Point hit=to_logical(to_physical(button,percent),percent);
        CHECK(near(hit.x,button.x)&&near(hit.y,button.y));
        const Rect logical=to_logical(Rect{0,0,1920,1080},percent);
        CHECK(near(logical.right,width)&&near(logical.bottom,height));
        // A recursive child receives a logical point once. A native dialog in
        // the same root list receives the unchanged physical point instead.
        const Point child=to_logical(hit,100);
        CHECK(child.x==hit.x&&child.y==hit.y);
        const Point native=to_logical(to_physical(button,percent),100);
        CHECK(near(native.x,to_physical(button.x,percent)));
        // Minimap points and drag deltas use the same inverse transform.
        CHECK(near(to_logical(to_physical(116.f,percent),percent),116.f));
        CHECK(near(to_logical(1.f,percent)*static_cast<float>(percent)*0.01f,1.f));
        CHECK(mouse_coordinate(1800,percent)==180000/percent);
        const Point tip=clamp_tooltip({width-2.f,height-2.f},160.f,26.f,width,height);
        CHECK(near(to_physical(tip.x+160.f,percent),1920.f));
        CHECK(near(to_physical(tip.y+26.f,percent),1080.f));
    }

    // Only the copied physical FVF x/y fields move. Native colors, texture
    // coordinates, z/depth, and the original source stay bit-identical.
    struct Vertex { uint32_t flags,color; float x,y,z,u,v; };
    const Vertex source[4]={{0,0xffaabbcc,10,20,1.5f,0,0},{0,0xffaabbcc,30,20,1.5f,1,0},
                            {0,0xffaabbcc,30,40,1.5f,1,1},{0,0xffaabbcc,10,40,1.5f,0,1}};
    Vertex copy[4]; std::memcpy(copy,source,sizeof(copy));
    scale_physical_vertices(reinterpret_cast<uint8_t*>(copy),4,sizeof(Vertex),150);
    for(int i=0;i<4;++i) {
        CHECK(near(copy[i].x,source[i].x*1.5f)&&near(copy[i].y,source[i].y*1.5f));
        CHECK(copy[i].flags==source[i].flags&&copy[i].color==source[i].color);
        CHECK(copy[i].z==source[i].z&&copy[i].u==source[i].u&&copy[i].v==source[i].v);
    }
    CHECK(source[0].x==10.f&&source[3].y==40.f);
    std::memcpy(copy,source,sizeof(copy));
    scale_physical_vertices(reinterpret_cast<uint8_t*>(copy),4,sizeof(Vertex),100);
    CHECK(std::memcmp(copy,source,sizeof(copy))==0);

    // Registration is idempotent and expires at native view destruction;
    // recycled addresses never retain an old mission's opt-in.
    ViewRegistry registry;
    int main_view=0,big_map=0,small_map=0,world_view=0;
    for(int mission=0;mission<100;++mission) {
        CHECK(!registry.active());
        CHECK(registry.add(&main_view)&&registry.add(&main_view));
        CHECK(registry.add(&big_map)&&registry.add(&small_map));
        CHECK(registry.contains(&main_view)&&registry.contains(&small_map));
        CHECK(!registry.contains(&world_view));
        registry.remove(&main_view); registry.remove(&big_map); registry.remove(&small_map);
        CHECK(!registry.contains(&main_view));
    }
    CHECK(!registry.add(nullptr)&&!registry.contains(nullptr));
    std::puts("HUD scale rules: passed geometry, clipping, input, identity, fallback, and view lifecycle checks");
}
