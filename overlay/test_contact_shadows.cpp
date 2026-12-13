#include "fw_contact_shadow_rules.h"
#include "fw_projected_shadow.h"
#include "fw_live_shadow_map.h"
#include "fw_model_shadow_receivers.h"
#include "fw_terrain_gpu_queue.h"
#include "fw_shared_shadow_fixtures.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>

namespace shadow=fw031::contact_shadows;
namespace {
unsigned checks=0;
void verify(bool ok,int line) {
    ++checks;
    if(!ok) {
        std::fprintf(stderr,"Contact shadow failure at %d\n",line);
        std::exit(1);
    }
}
}
#define CHECK(x) verify((x),__LINE__)

namespace {
void check_model_demand() {
    namespace model=fw031::model_shadow;
    model::LightProbe probe;
    std::array<std::uint8_t,72> faces{};
    std::array<std::uint8_t,36> vertices{};
    const auto* v=vertices.data();
    const auto* f=faces.data();
    CHECK(!probe.begin(v,f,model::face_cap+1u)&&!probe.finish());
    CHECK(probe.begin(v,f,2)&&!probe.begin(v,f,2));
    probe.observe(v+1,f+4);probe.observe(v,f+3);probe.observe(v,f+41);
    CHECK(!probe.finish());
    CHECK(probe.begin(v,f,2));
    probe.observe(v,f+40);
    CHECK(probe.finish()&&!probe.finish());
    probe.observe(v,f+4);
    CHECK(!probe.finish());
    model::LightDemand state;
    for(unsigned i=0;i<100u;++i) state.finish_pass(0,false);
    CHECK(!state.idle());
    for(unsigned i=0;i<31u;++i) state.finish_pass(100,false);
    CHECK(!state.idle()&&!state.confirmed());
    state.finish_pass(1,false);
    CHECK(state.idle());
    state.finish_pass(1,true);
    CHECK(!state.idle()&&state.confirmed());
    for(unsigned i=0;i<300u;++i) state.finish_pass(8,false);
    CHECK(!state.idle()&&state.confirmed());
    model::LightDemand sparse;
    for(unsigned i=0;i<255u;++i) sparse.finish_pass(1,false);
    CHECK(!sparse.idle());
    sparse.finish_pass(1,false);
    CHECK(sparse.idle());
    // Fully lit faces count too, even with no visible darkening.
    model::LightDemand lit;
    lit.finish_pass(1,true);
    for(unsigned i=0;i<300u;++i) lit.finish_pass(9,false);
    CHECK(lit.confirmed()&&!lit.idle());
}
void check_readback_recovery() {
    {
        using Policy=shadow::terrain_gpu::ReadbackPolicy;
        Policy gpu;
        CHECK(gpu.begin_pass()&&!gpu.ready_for_warm());
        gpu.timeout();
        CHECK(!gpu.available()&&!gpu.ready_for_warm()&&gpu.timeouts()==1u);
        CHECK(!gpu.success()); // rejected same-pass work cannot publish
        gpu.timeout();
        CHECK(gpu.timeouts()==1u);
        for(unsigned pass=0;pass<Policy::cooldown_passes;++pass)
            CHECK(!gpu.begin_pass()&&!gpu.available()&&!gpu.ready_for_warm());
        CHECK(gpu.begin_pass()&&!gpu.ready_for_warm());
        CHECK(gpu.success()&&gpu.ready_for_warm()&&gpu.timeouts()==0u);
        CHECK(!gpu.success()&&gpu.ready_for_warm()); // one recovery event
        for(unsigned failure=1;failure<=Policy::timeout_limit;++failure) {
            gpu.timeout();
            CHECK(gpu.timeouts()==failure&&!gpu.ready_for_warm()&&!gpu.available());
            if(failure<Policy::timeout_limit) {
                for(unsigned pass=0;pass<Policy::cooldown_passes;++pass) CHECK(!gpu.begin_pass());
                CHECK(gpu.begin_pass()&&!gpu.ready_for_warm());
            }
        }
        CHECK(gpu.disabled());
        for(unsigned pass=0;pass<=Policy::cooldown_passes;++pass) CHECK(!gpu.begin_pass());
        Policy fatal;
        CHECK(!fatal.success()&&fatal.ready_for_warm());
        fatal.disable();
        CHECK(fatal.disabled()&&!fatal.begin_pass()&&!fatal.ready_for_warm());
    }
}

void check_wide_rows() {
    namespace lab=fw031::shadow_lab;
    const lab::Volume volume{{0.,0.,0.},{0.,0.,-1.},1.,1.,0.,2.};
    lab::DepthMap map;
    // At 64x64, these wide triangles straddle pixel centres exactly.
    // The full bounding box remains charged even when rows are shortened.
    for(bool reverse:{false,true}) {
        std::array<lab::Triangle,1> triangles{{
            lab::Triangle{{{-1.,-1.,-1.},{1.,-1.,-1.},{1.,1.,-1.}}}
        }};
        if(reverse) std::swap(triangles[0][1],triangles[0][2]);
        const auto result=map.rebuild(volume,triangles,{64,4096});
        CHECK(result.status==lab::Status::ok&&result.stats.texel_visits==4096u);
        CHECK(result.stats.depth_writes==2080u);
        for(unsigned y=0;y<64u;++y) for(unsigned x=0;x<64u;++x)
            CHECK(map.depths()[64u*y+x]==(x>=y?.5f:1.f));
        CHECK(map.rebuild(volume,triangles,{64,4095}).status==lab::Status::work_limit);
        CHECK(map.ready()&&map.depths()[0]==.5f);
    }
}

void check_pcf() {
    namespace lab=fw031::shadow_lab;
    // A diagonal edge exercises mixed interior kernels, and probes in
    // the outermost cells exercise the clipped, outside-is-lit path.
    lab::DepthMap map;
    lab::LightFrame frame;
    const lab::Volume volume{{0.,0.,0.},{0.,0.,-1.},1.,1.,0.,2.};
    const std::array<lab::Triangle,1> triangles{{
        lab::Triangle{{{-1.,-1.,-1.},{1.,-1.,-1.},{1.,1.,-1.}}}
    }};
    constexpr unsigned side=16;
    CHECK(frame.configure(volume));
    CHECK(map.rebuild(volume,triangles,{side}).status==lab::Status::ok);
    const lab::Vec3 normal{.4,-.3,1.};
    double sx=0.,sy=0.;
    CHECK(frame.plane_slopes(normal,side,sx,sy));
    for(unsigned radius=0;radius<=2;++radius) {
        const auto r=static_cast<int>(radius);
        const auto n=(2*r+1)*(2*r+1);
        for(int y=0;y<16;++y) for(int x=0;x<16;++x) {
            const lab::Vec3 p{(x+.25)/8.-1.,(y+.75)/8.-1.,-1.02};
            lab::Sample q{};
            CHECK(frame.project(p,side,q));
            const auto v=map.visibility(p,{radius,0.});
            const auto w=map.visibility_on_plane(p,normal,{radius,0.});
            int lit=0,sloped=0;
            for(int j=y-r;j<=y+r;++j) for(int i=x-r;i<=x+r;++i) {
                if(i<0||j<0||i>=16||j>=16) {++lit;++sloped;continue;}
                const auto stored=map.depths()[static_cast<unsigned>(j*16+i)];
                const double bias=2.*std::numeric_limits<float>::epsilon();
                if(q.depth-bias<=stored) ++lit;
                const auto z=q.depth+sx*(i+.5-q.x)+sy*(j+.5-q.y);
                if(z<0.||z>1.||z-bias<=stored) ++sloped;
            }
            CHECK(v.inside&&v.lit_fraction==static_cast<double>(lit)/n);
            CHECK(w.inside&&w.lit_fraction==static_cast<double>(sloped)/n);
        }
    }
}

void check_ambient_creases() {
    namespace receiver=fw031::model_shadow;
    namespace lab=fw031::shadow_lab;
    // Two perpendicular triangles share the y-axis. The floor's +z and
    // wall's +x normals both face the open interior of the corner.
    receiver::Node corner;
    corner.points={{0,0,0},{0,1,0},{1,0,0},{0,0,1}};
    corner.faces={{{0,2,1},{0,0,1},true},{{0,1,3},{1,0,0},true}};
    receiver::Budget budget;
    std::vector<std::uint8_t> ambient;
    receiver::AmbientCreaseWorkspace work;
    CHECK(receiver::prepare_node(corner));
    CHECK(receiver::ambient_crease_mask(corner,10u,budget,work,ambient));
    CHECK(ambient.size()==2u&&ambient[0]==ambient[1]&&ambient[0]>=229u&&ambient[0]<=230u);
    const auto reference=ambient;
    CHECK(receiver::ambient_crease_mask(corner,20u,budget,work,ambient));
    CHECK(ambient[0]==204u&&ambient[1]==204u);
    CHECK(!receiver::ambient_crease_mask(corner,0u,budget,work,ambient)&&ambient.empty());
    // Preserve native shadow factors while generating the separate ambient mask.
    CHECK(corner.factors.size()==2u&&corner.factors[0]==255u&&corner.factors[1]==255u);

    auto flipped=corner;
    std::swap(flipped.faces[0].indices[1],flipped.faces[0].indices[2]);
    CHECK(receiver::prepare_node(flipped)&&receiver::ambient_crease_mask(flipped,10u,budget,work,ambient));
    CHECK(ambient==reference);
    auto transformed=corner;
    const auto rotate=[](lab::Vec3 p) {return lab::Vec3{p.z,p.x,p.y};};
    for(auto& p:transformed.points) p=rotate(p)+lab::Vec3{16,-20,32};
    for(auto& f:transformed.faces) f.normal=rotate(f.normal);
    CHECK(receiver::prepare_node(transformed)&&receiver::ambient_crease_mask(transformed,10u,budget,work,ambient));
    CHECK(ambient==reference);

    const auto expect_open=[&](receiver::Node surface) {
        ambient=reference;
        CHECK(receiver::prepare_node(surface));
        CHECK(!receiver::ambient_crease_mask(surface,10u,budget,work,ambient)&&ambient.empty());
    };
    auto flat=corner;
    flat.points[3]={-1,0,0};
    flat.faces[1].normal={0,0,1};
    expect_open(flat);
    flat.points[3].z=1e-6;
    flat.faces[1].normal={1e-6,0,1};
    expect_open(flat);
    auto convex=corner;
    convex.points[3].z=-1.;
    convex.faces[1].normal={-1,0,0};
    expect_open(convex);
    auto translucent=corner;
    translucent.faces[1].opaque=false;
    expect_open(translucent);
    auto invalid_normal=corner;
    invalid_normal.faces[0].normal={0,(std::numeric_limits<double>::quiet_NaN)(),0};
    expect_open(invalid_normal);
    auto nonmanifold=corner;
    nonmanifold.points.push_back({1,0,1});
    nonmanifold.faces.push_back({{0,1,4},{1,0,-1},true});
    expect_open(nonmanifold);
    auto open_seam=corner;
    open_seam.points.push_back(corner.points[0]);
    open_seam.points.push_back(corner.points[1]);
    open_seam.faces[1].indices={4,5,3};
    expect_open(open_seam);

    // Repeat the exact sequence in one pass. A transparent face at the
    // slot used by a previous opaque wall must lose its former plane.
    const auto plane_storage=work.planes.data();
    const auto edge_storage=work.edges.data();
    for(unsigned iteration=0;iteration<3;++iteration) {
        CHECK(receiver::ambient_crease_mask(corner,10u,budget,work,ambient)&&ambient==reference);
        expect_open(translucent);
        expect_open(flat);
        CHECK(work.planes.data()==plane_storage&&work.edges.data()==edge_storage);
    }

    // Exercise the full 12-bit vertex range and all 12,288 edge uses.
    // The final pair must be eligible even with many unrelated duplicate
    // occurrences in the same bucket and a later transparent third face.
    auto dense=corner;
    dense.points.resize(4096);
    dense.points.back()=corner.points[1];
    dense.faces[0].indices[2]=4095u;
    dense.faces[1].indices[1]=4095u;
    dense.faces.insert(dense.faces.begin(),receiver::face_cap-2,
                       receiver::Face{{0,4,5},{0,0,1},false});
    receiver::Budget full;
    CHECK(receiver::prepare_node(dense));
    CHECK(receiver::ambient_crease_mask(dense,10u,full,work,ambient));
    CHECK(ambient.size()==receiver::face_cap&&ambient.front()==255u&&
          ambient[receiver::face_cap-2]==reference[0]&&ambient.back()==reference[1]);
    dense.faces.front().indices={4095u,0,4};
    CHECK(receiver::prepare_node(dense));
    CHECK(!receiver::ambient_crease_mask(dense,10u,full,work,ambient)&&ambient.empty());
    CHECK(full.ao_faces==receiver::ao_pass_face_cap&&full.ao_shaded_faces==2u);

    receiver::Budget exhausted;
    exhausted.ao_faces=receiver::ao_pass_face_cap;
    ambient=reference;
    CHECK(!receiver::ambient_crease_mask(corner,10u,exhausted,work,ambient)&&ambient.empty());
}
}

int main() {
    check_ambient_creases();
    check_model_demand();
    check_readback_recovery();
    check_wide_rows();
    check_pcf();
    const shadow::Grid grid{128,128,.25f,4.f};
    CHECK(grid.valid()&&grid.contains(20.f,20.f)&&grid.contains(0.f,0.f));
    CHECK(!grid.contains(508.f,20.f)&&!grid.contains(20.f,508.f));
    CHECK(!grid.contains(-.01f,20.f));
    CHECK(!grid.contains((std::numeric_limits<float>::infinity)(),20.f));
    CHECK(!(shadow::Grid{1,128,.25f,4.f}).valid());
    CHECK(!(shadow::Grid{8192,8192,.25f,4.f}).valid());
    CHECK(!(shadow::Grid{128,128,.3f,4.f}).valid());
    CHECK(shadow::eligible(20,0x8000,true,true));
    CHECK(!shadow::eligible(698,0,true,true));
    CHECK(!shadow::eligible(20,0x40,true,true));
    CHECK(!shadow::eligible(20,0x100000,true,true));
    CHECK(!shadow::eligible(20,0,false,true));
    CHECK(!shadow::eligible(20,0,true,false));

    unsigned calls=0;
    auto plane=[&](float x,float y,float& z) {++calls;z=2.f+.1f*x+.05f*y;return true;};
    shadow::Footprint first{};
    CHECK(shadow::build({20,20,6},5.f,2.f,grid,28,plane,first));
    CHECK(calls==9u&&first.alpha==71u);
    CHECK(first.vertices[0].z==5.f);
    CHECK(std::abs(first.vertices[1].x-21.5f)<.0001f);
    for(const auto& p:first.vertices)
        CHECK(std::abs(p.z-(2.f+.1f*p.x+.05f*p.y))<.0001f);
    shadow::Footprint moved{};
    CHECK(shadow::build({40,20,8},7.f,2.f,grid,28,plane,moved));
    CHECK(moved.vertices[0].x==40.f&&moved.vertices[0].z==7.f);
    shadow::Footprint raised{};
    CHECK(shadow::build({20,20,7},6.5f,2.f,grid,28,plane,raised));
    CHECK(raised.alpha<first.alpha&&raised.alpha>0);
    CHECK(!shadow::build({20,20,10},8.f,2.f,grid,28,plane,raised));
    CHECK(!shadow::build({20,20,0},3.f,2.f,grid,28,plane,raised));
    CHECK(!shadow::build({.1f,20,5},5.f,2.f,grid,28,plane,raised));
    CHECK(!shadow::build({20,20,5},5.f,1000.f,grid,28,plane,raised));
    CHECK(!shadow::build({20,20,5},5.f,.001f,grid,28,plane,raised));
    CHECK(!shadow::build({20,20,5},5.f,2.f,grid,0,plane,raised));
    CHECK(!shadow::build({20,20,5},5.f,2.f,grid,28,
        [](float,float,float&) {return false;},raised));
    CHECK(!shadow::build({20,20,5},5.f,2.f,grid,28,
        [](float x,float,float& z) {z=x>20.1f?20.f:5.f;return true;},raised));

    unsigned triangles=0;
    auto transform=[](shadow::Point p,shadow::Point& v) {v={p.x+1,p.y-2,-p.z};return true;};
    auto submit=[&](const std::array<shadow::DrawVertex,3>& tri) {
        ++triangles;
        CHECK(tri[0].color==(first.alpha<<24u));
        CHECK(tri[1].color==0&&tri[2].color==0);
        CHECK(tri[0].x==21.f&&tri[0].y==18.f&&tri[0].z==-5.f);
        for(const auto& v:tri) CHECK(v.zero==0&&v.u==.5f&&v.v==.5f);
    };
    CHECK(shadow::emit(first,transform,submit)&&triangles==8u);
    triangles=0;
    CHECK(!shadow::emit(first,[](shadow::Point p,shadow::Point& v) {
        v=p;return p.x<21.f;
    },submit));
    CHECK(triangles==0);

    // Dense battle fixture: every accepted footprint is independent and
    // the total number of submissions and terrain samples is bounded.
    shadow::Budget budget;
    unsigned submitted=0;
    calls=0;
    for(unsigned i=0;i<800u;++i) {
        if(!budget.try_candidate()) continue;
        const float x=20.f+static_cast<float>(i%40u)*8.f;
        const float y=20.f+static_cast<float>(i/40u)*8.f;
        const float z=2.f+.1f*x+.05f*y;
        shadow::Footprint p;
        CHECK(shadow::build({x,y,z},z,2.f,grid,28,plane,p));
        CHECK(shadow::emit(p,transform,[&](const auto&){++submitted;}));
        budget.submitted();
    }
    CHECK(budget.casters==640u&&budget.attempts==640u);
    CHECK(submitted==640u*8u&&calls==640u*9u);
    shadow::Budget rejected;
    unsigned attempted=0;
    for(unsigned i=0;i<1200u;++i) if(rejected.try_candidate()) ++attempted;
    CHECK(attempted==1024u&&rejected.casters==0);
    
    // Direction derives from the strongest usable native local light.
    // The projected ellipse still includes the caster's original footprint.
    shadow::Lights lights;
    CHECK(lights.push({{16,20,10},{255,255,255},.8f}));
    CHECK(lights.push({{24,20,10},{255,255,255},.3f}));
    CHECK(lights.push({{20,20,1},{255,255,255},1.f}));
    CHECK(lights.push({{20,20,10},{255,255,255},1.f}));
    CHECK(!lights.push({{0,0,0},{1,1,1},1.f}));
    shadow::Projection projection{};
    CHECK(shadow::strongest_projection(lights,{20,20,6},5.f,2.f,grid,projection));
    CHECK(projection.x>.999f&&std::abs(projection.y)<.001f&&
          projection.shift>0.f&&projection.shift<=4.f);
    shadow::Footprint projected{};
    calls=0;
    CHECK(shadow::project(first,{20,20,6},2.f,grid,lights,plane,projected));
    CHECK(calls==9u&&projected.alpha==first.alpha);
    CHECK(projected.vertices[0].x>first.vertices[0].x);
    CHECK(projected.vertices[1].x>first.vertices[1].x);
    CHECK(std::abs(projected.vertices[5].x-first.vertices[5].x)<.0001f);
    for(const auto& p:projected.vertices)
        CHECK(std::abs(p.z-(2.f+.1f*p.x+.05f*p.y))<.0001f);
    shadow::Lights opposite;
    CHECK(opposite.push({{24,20,10},{255,255,255},.8f}));
    shadow::Footprint reversed{};
    CHECK(shadow::project(first,{20,20,6},2.f,grid,opposite,plane,reversed));
    CHECK(reversed.vertices[0].x<first.vertices[0].x);
    const auto previous=projected;
    const auto unchanged=[&] {
        CHECK(projected.alpha==previous.alpha);
        for(std::size_t i=0;i<projected.vertices.size();++i)
            CHECK(projected.vertices[i].x==previous.vertices[i].x&&
                  projected.vertices[i].y==previous.vertices[i].y&&
                  projected.vertices[i].z==previous.vertices[i].z);
    };
    shadow::Lights none;
    CHECK(!shadow::project(first,{20,20,6},2.f,grid,none,plane,projected));
    unchanged();
    CHECK(!shadow::project(first,{20,20,6},2.f,grid,lights,
        [](float,float,float&) {return false;},projected));
    unchanged();
    CHECK(!shadow::project(first,{20,20,6},2.f,grid,lights,
        [](float x,float,float& z) {z=x>20.5f?50.f:5.f;return true;},projected));
    unchanged();
    shadow::Lights invalid;
    CHECK(invalid.push({{18,20,10},{255,255,255},
        (std::numeric_limits<float>::quiet_NaN)()}));
    CHECK(!shadow::strongest_projection(invalid,{20,20,6},5.f,2.f,grid,projection));
    invalid.count=5;
    CHECK(!shadow::strongest_projection(invalid,{20,20,6},5.f,2.f,grid,projection));

    // Scope identity prevents a recursive model or a second call from
    // capturing the root's light data. Nested scopes restore the parent.
    int root=0,child=0;
    shadow::Lights outer,inner;
    CHECK(shadow::LightCapture::begin(&root,1)==nullptr);
    {
        shadow::LightCapture capture(&root,outer,true);
        CHECK(shadow::LightCapture::begin(&child,1)==nullptr);
        {
            shadow::LightCapture nested(&child,inner,true);
            CHECK(shadow::LightCapture::begin(&root,1)==nullptr);
            CHECK(shadow::LightCapture::begin(&child,5)==nullptr);
            CHECK(shadow::LightCapture::begin(&child,1)==nullptr);
        }
        {
            shadow::LightCapture disabled(&child,inner,false);
            CHECK(shadow::LightCapture::begin(&root,1)==nullptr);
        }
        auto* captured=shadow::LightCapture::begin(&root,1);
        CHECK(captured==&outer);
        CHECK(captured->push(lights.values[0]));
        CHECK(shadow::LightCapture::begin(&root,1)==nullptr);
    }
    CHECK(outer.count==1u&&inner.count==0u);
    CHECK(shadow::LightCapture::begin(&root,1)==nullptr);

    // Dense directional fixture, no additional submitted triangles.
    shadow::Budget directional_budget;
    unsigned directed_triangles=0;
    calls=0;
    for(unsigned i=0;i<800u;++i) {
        if(!directional_budget.try_candidate()) continue;
        const float x=20.f+static_cast<float>(i%40u)*8.f;
        const float y=20.f+static_cast<float>(i/40u)*8.f;
        const float z=2.f+.1f*x+.05f*y;
        shadow::Footprint p,q;
        CHECK(shadow::build({x,y,z+1.f},z,2.f,grid,28,plane,p));
        shadow::Lights local;
        CHECK(local.push({{x-4.f,y,z+5.f},{255,255,255},1.f}));
        CHECK(shadow::project(p,{x,y,z+1.f},2.f,grid,local,plane,q));
        CHECK(shadow::emit(q,transform,[&](const auto&){++directed_triangles;}));
        directional_budget.submitted();
    }
    CHECK(directional_budget.casters==640u&&directed_triangles==640u*8u);
    CHECK(calls==640u*18u);


    // The pinned row-vector view transform must invert a rigid camera.
    const std::array<float,16> camera{{0,1,0,0,-1,0,0,0,0,0,1,0,10,20,-30,1}};
    const shadow::ViewInverse inverse(camera.data());
    CHECK(inverse.valid());
    shadow::Point pview{},pworld{};
    CHECK(shadow::affine_point(camera.data(),{20,21,6},pview));
    CHECK(pview.x==-11.f&&pview.y==40.f&&pview.z==-24.f);
    CHECK(inverse.apply(pview,pworld)&&pworld.x==20.f&&pworld.y==21.f&&pworld.z==6.f);
    auto broken=camera;broken[0]=2.f;
    CHECK(!shadow::ViewInverse(broken.data()).valid());

    shadow::PosePoints posed;
    const std::array<float,16> model_view{{0,1,0,0,-1,0,0,0,0,0,1,0,-10,40,-24,1}};
    const std::array<shadow::Point,8> model{{
        {-1,-.5f,0},{1,-.5f,0},{1,.5f,0},{-1,.5f,0},
        {-1,-.5f,1},{1,-.5f,1},{1,.5f,1},{-1,.5f,1}}};
    CHECK(shadow::sample_pose(posed,8u,model_view.data(),inverse,
        [&](unsigned i){return model[i];}));
    CHECK(posed.count==8u&&posed.values[0].x==19.f&&posed.values[0].y==19.5f);
    shadow::Footprint outline{};
    shadow::Lights local;
    CHECK(local.push({{16,20,12},{255,255,255},1.f}));
    CHECK(shadow::project_pose(first,{20,20,6},2.f,grid,local,posed,plane,outline));
    CHECK(outline.rim_count>=3u&&outline.rim_count<=8u&&outline.alpha==first.alpha);
    CHECK(outline.vertices[0].x>20.f);
    unsigned outline_triangles=0;
    CHECK(shadow::emit(outline,transform,[&](const auto&){++outline_triangles;}));
    CHECK(outline_triangles==outline.rim_count);
    const auto saved_outline=outline;
    CHECK(!shadow::project_pose(first,{20,20,6},2.f,grid,local,posed,
        [](float,float,float&) {return false;},outline));
    CHECK(outline.rim_count==saved_outline.rim_count&&outline.vertices[0].x==saved_outline.vertices[0].x);
    shadow::PosePoints degenerate;
    for(unsigned i=0;i<4u;++i) CHECK(degenerate.push({20,20,6}));
    CHECK(!shadow::project_pose(first,{20,20,6},2.f,grid,local,degenerate,plane,outline));
    auto excessive=posed;
    excessive.values[0].x=1000.f;
    CHECK(!shadow::project_pose(first,{20,20,6},2.f,grid,local,excessive,plane,outline));

    // Scoped pose collection only uses the same root and selected lights.
    shadow::PosePoints captured_pose,child_pose;
    {
        shadow::PoseCapture parent(&root,captured_pose,local,true);
        CHECK(shadow::PoseCapture::get(&root)==&captured_pose);
        CHECK(shadow::PoseCapture::get(&child)==nullptr);
        {
            shadow::PoseCapture nested(&child,child_pose,none,true);
            CHECK(shadow::PoseCapture::get(&child)==nullptr);
            CHECK(shadow::PoseCapture::get(&root)==nullptr);
        }
        CHECK(shadow::PoseCapture::get(&root)==&captured_pose);
        unsigned read_count=0;
        for(unsigned node=0;node<32u;++node)
            shadow::sample_pose(captured_pose,4096u,model_view.data(),inverse,
                [&](unsigned i){++read_count;return model[i%8u];});
        CHECK(captured_pose.count==shadow::maximum_pose_points&&read_count==shadow::maximum_pose_points);
        CHECK(shadow::PoseCapture::get(&root)==nullptr);
    }
    CHECK(shadow::PoseCapture::get(&root)==nullptr);
    shadow::Footprint invalid_outline=first;
    invalid_outline.rim_count=9;
    CHECK(!shadow::emit(invalid_outline,transform,[&](const auto&){++outline_triangles;}));

    namespace mesh=fw031::contact_shadows::mesh_map;
    namespace lab=fw031::shadow_lab;
    // An elevated non-symmetric caster should project a directional,
    // depth-tested mask onto the same plane used by contact shadows.
    mesh::Budget mb;
    CHECK(mb.reserve(2.f,grid));
    mesh::Caster caster;
    {
        mesh::Capture scope(&root,caster,mb,true);
        CHECK(mesh::Capture::get(&root)==&scope&&mesh::Capture::get(&child)==nullptr);
        const std::array<lab::Vec3,4> v{{{19.5,19.5,7},{20.5,19.5,7},
                                       {20.5,20.5,7},{19.5,20.5,7}}};
        const auto world_points=scope.add(4,2,[&](unsigned i,lab::Vec3& out){out=v[i];return true;},
            [](unsigned i,std::array<unsigned,3>& ids,bool& opaque) {
                ids=i?std::array<unsigned,3>{0,2,3}:std::array<unsigned,3>{0,1,2};
                opaque=true;return true;
            });
        CHECK(world_points.size()==v.size()&&world_points.data()==caster.scratch_vertices.data());
        for(unsigned i=0;i<v.size();++i)
            CHECK(fw031::model_shadow::equal_vec(v[i],world_points[i]));
    }
    CHECK(mesh::Capture::get(&root)==nullptr&&caster.complete&&caster.triangles.size()==2u);
    mesh::Patch mask;
    CHECK(mesh::build(caster,first,{20,20,6},2.f,grid,mb,plane,mask));
    CHECK(!mask.faces.empty()&&mask.peak>0&&mask.peak<=first.alpha&&
          mb.visits<=mesh::root_visit_cap&&mb.samples<=625u);
    unsigned mesh_triangles=0;
    CHECK(mesh::emit(mask,mb,transform,[&](const std::array<shadow::DrawVertex,3>& tri) {
        ++mesh_triangles;CHECK((tri[0].color&0xffffffu)==0u);
    }));
    CHECK(mesh_triangles==mask.faces.size()&&mb.submitted==1u&&mb.draws==mesh_triangles);
    {
        // The native layer projects both paths identically. Only omit
        // clipping if the whole transformed lattice is strictly inside.
        mesh::ClipVolume clip;
        const auto set_plane=[&](unsigned i,float nx,float ny,float nz,float d) {
            clip.words[123u+i*3u]=std::bit_cast<std::uint32_t>(nx);
            clip.words[124u+i*3u]=std::bit_cast<std::uint32_t>(ny);
            clip.words[125u+i*3u]=std::bit_cast<std::uint32_t>(nz);
            clip.words[443u+i]=std::bit_cast<std::uint32_t>(d);
        };
        set_plane(0,1.f,0.f,0.f,10.f);
        set_plane(1,-1.f,0.f,0.f,-30.f);
        set_plane(2,0.f,1.f,0.f,10.f);
        set_plane(3,0.f,-1.f,0.f,-30.f);
        set_plane(4,0.f,0.f,1.f,1.f);
        set_plane(5,0.f,0.f,-1.f,-10.f);
        const auto identity=[](shadow::Point p,shadow::Point& v){v=p;return true;};
        std::vector<shadow::DrawVertex> view(mask.samples.size());
        const auto* allocation=view.data();
        const auto verify_clip=[&](std::uint32_t expected) {
            mesh::Budget checked;
            std::size_t count=0;
            view.front().u=9.f;
            view.front().zero=123u;
            CHECK(mesh::emit_clipped(mask,checked,identity,
                [&](const auto& tri,std::uint32_t planes) {
                    CHECK(planes==expected&&count<mask.faces.size());
                    for(unsigned i=0;i<3u;++i) {
                        const auto& sample=mask.samples[mask.faces[count][i]];
                        CHECK(tri[i].x==sample.p.x&&tri[i].y==sample.p.y&&tri[i].z==sample.p.z&&
                              tri[i].color==(sample.alpha<<24u)&&tri[i].zero==0u&&
                              tri[i].u==.5f&&tri[i].v==.5f);
                    }
                    ++count;
                },&clip,&view));
            CHECK(view.data()==allocation&&view.front().u==.5f&&view.front().zero==0u);
            CHECK(count==mask.faces.size()&&checked.draws==count&&
                  checked.interior_draws==(expected?0u:count));
        };
        verify_clip(0xffffffffu);
        clip.words[11]=6u;
        verify_clip(0u);
        set_plane(1,-1.f,0.f,0.f,-20.f);
        verify_clip(0xffffffffu);
        set_plane(1,-1.f,0.f,0.f,-30.f);
        clip.words[11]=33u;
        verify_clip(0xffffffffu);
        clip.words[11]=1u;
        set_plane(0,1.f,0.f,0.f,20.f);
        CHECK(!clip.contains({20,20,20},{22,23,24}));
        CHECK(!clip.contains({20.00001f,20,20},{22,23,24}));
        set_plane(0,1.f,-1.f,1.f,16.f);
        CHECK(clip.contains({20,20,20},{22,23,24}));
        set_plane(0,1.f,-1.f,1.f,18.f);
        CHECK(!clip.contains({20,20,20},{22,23,24}));
        set_plane(0,std::numeric_limits<float>::quiet_NaN(),0.f,0.f,0.f);
        verify_clip(0xffffffffu);
    }
    const auto before=mesh_triangles;
    CHECK(!mesh::emit(mask,mb,[](shadow::Point,shadow::Point&){return false;},
        [&](const auto&){++mesh_triangles;}));
    CHECK(mesh_triangles==before);
    const auto saved=mask.faces.size();
    CHECK(!mesh::build(caster,first,{20,20,6},2.f,grid,mb,
        [](float,float,float&){return false;},mask)&&mask.faces.size()==saved);
    auto invalid_caster=caster;invalid_caster.complete=false;
    CHECK(!mesh::build(invalid_caster,first,{20,20,6},2.f,grid,mb,plane,mask));
    mesh::Budget capped;
    for(unsigned i=0;i<mesh::root_cap;++i) CHECK(capped.reserve(2.f,grid));
    CHECK(!capped.reserve(2.f,grid));
    mesh::Caster malformed;
    {
        mesh::Capture scope(&root,malformed,capped,true);
        const auto rejected_points=scope.add(3,1,[](unsigned,lab::Vec3& out){out={0,0,0};return true;},
            [](unsigned,std::array<unsigned,3>& ids,bool& opaque){ids={0,1,3};opaque=true;return true;});
        CHECK(rejected_points.empty()&&!malformed.complete&&mesh::Capture::get(&root)==nullptr);
    }
    mesh::Budget exhausted;exhausted.visits=mesh::pass_visit_cap;
    CHECK(!mesh::build(caster,first,{20,20,6},2.f,grid,exhausted,plane,mask));

    // Quality-first configuration and static/dynamic isolation.
    CHECK(mesh::dynamic_side==128u&&mesh::static_side==256u&&mesh::root_cap>=500u);
    mesh::Budget shared;
    {
        mesh::StaticPhase phase(shared);
        CHECK(shared.static_phase&&shared.map_side()==256u);
        CHECK(shared.reserve(12.f,grid));
        CHECK(shared.static_roots==1u&&shared.roots==0u);
        CHECK(shared.node(mesh::pass_vertex_cap/4u,mesh::pass_face_cap/4u));
        CHECK(!shared.node(1,1));
        CHECK(shared.sample(mesh::pass_sample_cap/4u)&&!shared.sample(1));
        shared.visits=mesh::pass_visit_cap/4u;
        CHECK(!shared.remaining_visits());
        shared.submitted_patch(mesh::pass_draw_cap/4u);
        CHECK(!shared.draw_room()&&shared.static_submitted==1u);
    }
    CHECK(!shared.static_phase&&shared.map_side()==128u&&shared.reserve(2.f,grid));
    CHECK(shared.node(1,1)&&shared.sample(1)&&shared.remaining_visits()>0&&shared.draw_room()>0);
    CHECK(!shared.reserve(12.f,grid));
    // Larger opaque roof casts a depth-tested ground patch, with
    // power-of-two receiver coarsening if necessary. Reuse the caster
    // buffers without retaining any geometry from the previous root.
    mesh::Budget static_budget;
    mesh::Caster structure;
    mesh::Patch static_mask;
    {
        mesh::StaticPhase phase(static_budget);
        CHECK(static_budget.reserve(6.f,grid));
        {
            mesh::Capture capture(&root,structure,static_budget,true);
            const std::array<lab::Vec3,4> roof{{{18,18,8},{22,18,8},{22,22,8},{18,22,8}}};
            capture.add(4,2,[&](unsigned i,lab::Vec3& v){v=roof[i];return true;},
                [](unsigned i,std::array<unsigned,3>& ids,bool& opaque) {
                    ids=i?std::array<unsigned,3>{0,2,3}:std::array<unsigned,3>{0,1,2};
                    opaque=true;return true;
                });
        }
        CHECK(mesh::build(structure,first,{20,20,7},6.f,grid,static_budget,plane,static_mask));
        CHECK(mesh::emit(static_mask,static_budget,transform,[](const auto&){}));
        CHECK(static_budget.static_submitted==1u&&static_budget.submitted==1u);
        const auto capacity=structure.triangles.capacity();
        {mesh::Capture capture(&child,structure,static_budget,false);}
        CHECK(structure.triangles.empty()&&structure.vertices==0u&&structure.faces==0u&&
              !structure.complete&&structure.triangles.capacity()==capacity);
    }

    // Cache uses a routing tag only; exact geometry and current terrain
    // must match. Cached visibility consumes samples/draws but no raster visits.
    mesh::PatchCache cache;
    mesh::Budget warm;
    mesh::Patch fresh;
    const auto* initial=mesh::build_cached(&cache,caster,first,{20,20,6},2.f,grid,warm,plane,fresh);
    CHECK(initial==&fresh&&warm.cache_misses==1u&&warm.visits>0u&&cache.payload_bytes()>0u);
    mesh::Budget repeated;
    mesh::Patch untouched;
    const auto* hit=mesh::build_cached(&cache,caster,first,{20,20,6},2.f,grid,repeated,plane,untouched);
    CHECK(hit&&hit!=&untouched&&repeated.cache_hits==1u&&repeated.visits==0u&&
          repeated.samples==hit->samples.size()&&hit->faces==fresh.faces);
    for(std::size_t i=0;i<fresh.samples.size();++i)
        CHECK(hit->samples[i].alpha==fresh.samples[i].alpha&&
              mesh::same_point(hit->samples[i].p,fresh.samples[i].p));
    {
        // A finished terrain job can donate all three vectors. Reuse
        // still checks the exact posed mesh and current terrain heights.
        mesh::PatchCache deferred_cache;
        mesh::Budget reuse;
        auto job=caster;
        auto patch=fresh;
        const auto* samples=patch.samples.data();
        const auto* faces=patch.faces.data();
        const auto& transferred=deferred_cache.store_completed(job,first,{20,20,6},2.f,grid,patch);
        CHECK(transferred.samples.data()==samples&&transferred.faces.data()==faces);
        CHECK(transferred.faces==fresh.faces&&transferred.peak==fresh.peak);
        CHECK(deferred_cache.find(caster,first,{20,20,6},2.f,grid,reuse,plane)==&transferred);
        CHECK(!deferred_cache.find(caster,first,{20,20,6},2.f,grid,reuse,
            [&](float x,float y,float& z){plane(x,y,z);z+=.01f;return true;}));
        job=caster;patch=fresh;
        job.triangles[0][0].x+=.001;
        CHECK(!deferred_cache.find(job,first,{20,20,6},2.f,grid,reuse,plane));
        for(unsigned i=1;i<8u;++i) {
            const auto& skipped=deferred_cache.store_completed(job,first,{20,20,6},2.f,grid,patch);
            CHECK(&skipped==&patch&&patch.faces==fresh.faces&&!job.triangles.empty());
        }
        // Oversized capacity, small payload: populate a compact entry.
        job.triangles.reserve(mesh::root_face_cap);
        const auto& compact=deferred_cache.store_completed(job,first,{20,20,6},2.f,grid,patch);
        CHECK(&compact!=&patch&&compact.faces==fresh.faces&&!job.triangles.empty());
        CHECK(deferred_cache.payload_bytes()<=mesh::cache_entry_bytes);
        job.triangles.resize(mesh::root_face_cap,caster.triangles[0]);
        CHECK(&deferred_cache.store_completed(job,first,{20,20,6},2.f,grid,patch)==&patch);
        CHECK(patch.faces==fresh.faces);
    }
    auto changed_mesh=caster;
    changed_mesh.triangles[0][0].x+=.01;
    mesh::Budget cache_rejected;
    CHECK(!cache.find(changed_mesh,first,{20,20,6},2.f,grid,cache_rejected,plane));
    auto changed_strength=first;--changed_strength.alpha;
    CHECK(!cache.find(caster,changed_strength,{20,20,6},2.f,grid,cache_rejected,plane));
    CHECK(!cache.find(caster,first,{20.01f,20,6},2.f,grid,cache_rejected,plane));
    CHECK(!cache.find(caster,first,{20,20,6},2.f,grid,cache_rejected,
        [&](float x,float y,float& z){plane(x,y,z);z+=.01f;return true;}));
    {
        mesh::StaticPhase phase(cache_rejected);
        CHECK(!cache.find(caster,first,{20,20,6},2.f,grid,cache_rejected,plane));
    }
    // Aligned native addresses can share a
    // direct-mapped slot. Every unchanged static patch must survive.
    {
        mesh::PatchCache structures_cache;
        mesh::Budget reuse;
        mesh::StaticPhase phase(reuse);
        auto keyed=caster;
        const auto set_key=[&](unsigned index) {
            keyed.cache_tag=static_cast<std::uintptr_t>(index+1u)*0x1000000u;
        };
        for(unsigned i=0;i<mesh::cache_slots_per_group;++i) {
            set_key(i);
            CHECK(structures_cache.store(keyed,first,{20,20,6},2.f,grid,true,fresh));
        }
        const auto lookup=[&](unsigned i) {
            set_key(i);
            return structures_cache.find(keyed,first,{20,20,6},2.f,grid,reuse,plane);
        };
        for(unsigned i=0;i<mesh::cache_slots_per_group;++i) CHECK(lookup(i)!=nullptr);
        CHECK(lookup(0)!=nullptr);
        set_key(mesh::cache_slots_per_group);
        CHECK(structures_cache.store(keyed,first,{20,20,6},2.f,grid,true,fresh));
        CHECK(!lookup(1)&&lookup(0)&&lookup(mesh::cache_slots_per_group));
        CHECK(reuse.visits==0&&structures_cache.payload_bytes()<=mesh::cache_payload_cap);
        keyed.triangles[0][0].x+=.001;
        CHECK(!lookup(0));
        keyed.triangles=caster.triangles;
        CHECK(!structures_cache.find(keyed,first,{20,20,6},2.f,grid,reuse,
            [&](float x,float y,float& z){plane(x,y,z);z+=.01f;return true;}));
    }
    auto oversized=caster;
    oversized.triangles.resize(mesh::root_face_cap,caster.triangles[0]);
    CHECK(!cache.store(oversized,first,{20,20,6},2.f,grid,true,fresh));
    CHECK(cache.payload_bytes()<=mesh::cache_payload_cap);

    {
        namespace receiver=fw031::model_shadow;
        // Exact normal pointer routing, copied factors, unchanged alpha
        // and no mask after scope close or on an unrelated draw.
        receiver::ColorMask colors;
        std::array<std::uint8_t,72> fake_faces{};
        std::array<std::uint8_t,36> fake_vertices{};
        std::array<std::uint8_t,2> factors{{128,255}};
        CHECK(colors.begin(fake_vertices.data(),fake_faces.data(),2,factors.data()));
        factors[0]=255;
        CHECK(colors.factor(fake_vertices.data(),fake_faces.data()+4)==128u);
        CHECK(colors.factor(fake_vertices.data(),fake_faces.data()+40)==255u);
        CHECK(colors.factor(fake_vertices.data(),fake_faces.data()+5)==255u);
        CHECK(colors.factor(nullptr,fake_faces.data()+4)==255u);
        CHECK(colors.apply(fake_vertices.data(),fake_faces.data()+4,0xab806040u)==0xab403020u);
        CHECK(colors.apply(fake_vertices.data(),fake_faces.data()+40,0xab806040u)==0xab806040u);
        CHECK(colors.apply(fake_vertices.data(),fake_faces.data()+5,0xab806040u)==0xab806040u);
        CHECK(colors.apply(nullptr,fake_faces.data()+4,0xab806040u)==0xab806040u);
        CHECK(colors.clear()==1u);
        CHECK(colors.factor(fake_vertices.data(),fake_faces.data()+4)==255u);
        CHECK(colors.apply(fake_vertices.data(),fake_faces.data()+4,0xab806040u)==0xab806040u);
        CHECK(receiver::shade_argb(0x7fabcdefu,255)==0x7fabcdefu);
        CHECK(!colors.begin(fake_vertices.data(),fake_faces.data(),receiver::face_cap+1u,factors.data()));

        // Broad elevated roof occludes the lower face in the explicit
        // HD light direction; its own plane remains lit.
        receiver::Node node;
        node.points={{-4,-4,4},{4,-4,4},{4,4,4},{-4,4,4},
                     {-.5,-.5,0},{.5,-.5,0},{0,.5,0}};
        node.faces={{{0,1,2},{0,0,1},true},{{0,2,3},{0,0,1},true},
                    {{4,5,6},{0,0,1},true}};
        receiver::Budget receiver_budget;
        CHECK(receiver_budget.reserve(7,3));
        CHECK(receiver::shade(node,nullptr,20,receiver_budget));
        CHECK(node.factors[0]==255u&&node.factors[1]==255u&&node.factors[2]<255u&&receiver_budget.self_faces>0u);
        // Relative geometry, rather than a native address, identifies
        // self visibility. Cache hits remain valid even after the raster
        // allowance is exhausted. Strength and static light are applied
        // afresh, never embedded in the cache.
        receiver::SelfCache self_cache;
        receiver::Budget cold_self;
        CHECK(receiver::shade(node,nullptr,20,cold_self,&self_cache));
        CHECK(cold_self.self_cache_misses==1u&&cold_self.self_rasters==1u&&cold_self.self_visits>0);
        const auto original_factors=node.factors;
        auto translated=node;
        for(auto& pt:translated.points) pt=pt+lab::Vec3{32,64,8};
        receiver::Budget warm_self;warm_self.self_visits=receiver::self_visit_cap;
        CHECK(receiver::shade(translated,nullptr,20,warm_self,&self_cache));
        CHECK(translated.factors==original_factors&&warm_self.self_cache_hits==1u&&warm_self.self_rasters==0);
        receiver::Budget dimmer;
        CHECK(receiver::shade(translated,nullptr,10,dimmer,&self_cache));
        CHECK(dimmer.self_cache_hits==1u&&translated.factors[2]>original_factors[2]);
        auto changed_pose=translated;changed_pose.points[0].x+=.125;
        receiver::Budget pose_budget;
        (void)receiver::shade(changed_pose,nullptr,20,pose_budget,&self_cache);
        CHECK(pose_budget.self_cache_hits==0&&pose_budget.self_cache_misses==1u&&pose_budget.self_rasters==1u);
        // Deliberately route unequal data to a populated key: full
        // equality, not just the hash, must reject it.
        receiver::Node changed_normal=node;changed_normal.faces[0].normal.x=.125;
        CHECK(!self_cache.find(receiver::self_key(node),changed_normal));
        auto changed_material=node;changed_material.faces[0].opaque=false;
        CHECK(!self_cache.find(receiver::self_key(node),changed_material));
        CHECK(self_cache.payload_bytes()>0&&self_cache.payload_bytes()<=receiver::self_cache_payload_cap);
        // Fractional binary heights used to alias in one cache slot even
        // when the full key differed. The final mix must distribute them.
        receiver::Node tiles;
        tiles.faces={{{0,1,2},{0,0,1},true},{{3,4,5},{0,0,1},true}};
        std::array<bool,receiver::self_cache_slots> occupied{};
        for(unsigned sample=0;sample<128u;++sample) {
            const double z=1.+sample/128.;
            tiles.points={{0,0,0},{5,0,0},{0,5,0},{0,0,z},{5,0,z},{0,5,z}};
            CHECK(receiver::prepare_node(tiles));
            occupied[receiver::self_key(tiles)%receiver::self_cache_slots]=true;
        }
        CHECK(std::count(occupied.begin(),occupied.end(),true)>=64);
        // CPU oracle simulates the validated GPU readback for an exact
        // exhausted-budget cache miss. The current frame is untouched.
        receiver::SelfCache warmed_cache;
        receiver::SelfWarmQueue warm_queue;
        receiver::Budget exhausted_self;exhausted_self.self_visits=receiver::self_visit_cap;
        CHECK(receiver::prepare_node(node));
        CHECK(!receiver::shade_prepared(node,nullptr,20,exhausted_self,&warmed_cache,&warm_queue)&&
              exhausted_self.warm_queued==1u&&warm_queue.size()==1u);
        CHECK(!receiver::shade_prepared(node,nullptr,20,exhausted_self,&warmed_cache,&warm_queue)&&warm_queue.size()==1u);
        receiver::SelfWarmQueue::Work warm_work;
        CHECK(warm_queue.pack(warm_work)&&warm_work.packed.layers==1u);
        lab::Volume warm_volume;
        CHECK(receiver::fit(node.casters,receiver::self_side,0.,warm_volume));
        lab::DepthMap warm_oracle;
        CHECK(warm_oracle.rebuild(warm_volume,node.casters,{receiver::self_side}).status==lab::Status::ok);
        std::vector<lab::batch::Result> warm_results;
        for(const auto& probe:node.probes) if(probe.valid) {
            const auto v=warm_oracle.visibility_on_plane(probe.relative,probe.normal,receiver::warm_filter);
            warm_results.push_back({static_cast<float>(v.lit_fraction),v.inside?1.f:0.f});
        }
        auto invalid_warm=warm_results;invalid_warm.front().lit=.123f;
        CHECK(!warm_queue.publish(warm_work,invalid_warm,warmed_cache,exhausted_self)&&warmed_cache.payload_bytes()==0u);
        CHECK(warm_queue.publish(warm_work,warm_results,warmed_cache,exhausted_self)&&exhausted_self.warm_cached==1u);
        CHECK(receiver::shade(node,nullptr,20,exhausted_self,&warmed_cache)&&node.factors==original_factors&&
              exhausted_self.self_cache_hits==1u&&exhausted_self.self_rasters==0u);
        receiver::StaticCache occluder;
        const std::array<lab::Triangle,2> roof{{lab::Triangle{node.points[0],node.points[1],node.points[2]},
                                             lab::Triangle{node.points[0],node.points[2],node.points[3]}}};
        receiver::Budget stat_budget;
        const auto first_map=occluder.prepare(roof,stat_budget);
        CHECK(first_map&&first_map->depth.ready()&&stat_budget.static_visits>0);
        const auto reused=occluder.prepare(roof,stat_budget);
        CHECK(reused==first_map&&stat_budget.static_hits==1u);
        auto moved_roof=roof;
        moved_roof[0][0].x-=.5;
        const auto changed=occluder.prepare(moved_roof,stat_budget);
        CHECK(changed&&changed!=first_map);
        receiver::Node below;
        below.points={node.points[4],node.points[5],node.points[6]};
        below.faces={{{0,1,2},{0,0,1},true}};
        CHECK(receiver::shade(below,&first_map->depth,20,stat_budget)&&
              below.factors[0]<255u&&stat_budget.static_faces>0u);
        // A self-cache hit may coexist with a different current world map;
        // the static contribution must never be copied from an older draw.
        receiver::Budget cache_with_static;
        CHECK(receiver::shade(node,&first_map->depth,20,cache_with_static,&self_cache));
        auto relocated=node;
        for(auto& pt:relocated.points) pt=pt+lab::Vec3{128,0,0};
        receiver::Budget outside_stat;
        CHECK(receiver::shade(relocated,&first_map->depth,20,outside_stat,&self_cache));
        CHECK(outside_stat.self_cache_hits==1u&&outside_stat.static_faces==0u&&
              relocated.factors==original_factors);
        below.faces[0].opaque=false;
        CHECK(!receiver::shade(below,&first_map->depth,20,stat_budget)&&below.factors[0]==255u);
        below.faces[0].indices[2]=3;
        CHECK(!receiver::shade(below,&first_map->depth,20,stat_budget));
        receiver::Budget capped_receiver;
        for(unsigned i=0;i<receiver::node_cap;++i) CHECK(capped_receiver.reserve(1,1));
        CHECK(!capped_receiver.reserve(1,1));
    }

    {
        namespace tg=fw031::contact_shadows::terrain_gpu;
        // Exact CPU sample lattice survives the deferred path. The
        // fixture uses the reference to stand in for the GPU readback.
        mesh::Budget immediate_budget,deferred_budget;
        mesh::Patch immediate,finished;
        CHECK(mesh::build(caster,first,{20,20,6},2.f,grid,immediate_budget,plane,immediate));
        tg::Queue deferred;
        for(unsigned i=0;i<tg::min_jobs;++i) {
            mesh::PreparedPatch work;
            CHECK(mesh::prepare_patch(caster,first,{20,20,6},2.f,grid,deferred_budget,plane,work));
            CHECK(deferred.push(caster,work,first,first,{20,20,6},2.f,false,false));
        }
        tg::batch::Prepared packed;
        CHECK(deferred.pack(mesh::pass_visit_cap,packed)&&packed.layers==tg::min_jobs&&
              packed.probes.size()==deferred.probes());
        CHECK(!deferred.prefer_gpu());
        // Direct projection of terrain samples has exactly the same bytes
        // as the original materialized probe arrays.
        std::vector<tg::batch::Item> copied;
        for(const auto& item:deferred.jobs) {
            tg::batch::Item original;
            original.volume=item.work.volume;
            original.triangles=item.caster.triangles;
            for(const auto& s:item.work.patch.samples)
                original.probes.push_back({mesh::convert(s.p),{},false});
            copied.push_back(std::move(original));
        }
        tg::batch::Prepared reference_pack;
        CHECK(tg::batch::prepare(copied,mesh::dynamic_side,{1,.02},mesh::pass_visit_cap,reference_pack));
        CHECK(reference_pack.visits==packed.visits&&reference_pack.layers==packed.layers&&
              reference_pack.probes.size()==packed.probes.size()&&
              reference_pack.vertices.size()==packed.vertices.size());
        CHECK(std::memcmp(reference_pack.vertices.data(),packed.vertices.data(),
                          packed.vertices.size()*sizeof(tg::batch::Vertex))==0);
        CHECK(std::memcmp(reference_pack.probes.data(),packed.probes.data(),
                          packed.probes.size()*sizeof(tg::batch::Projected))==0);
        auto heavy=deferred;
        while(heavy.probes()<tg::min_probes) {
            auto prepared=deferred.jobs.front().work;
            CHECK(heavy.push(caster,prepared,first,first,{20,20,6},2.f,false,false));
        }
        CHECK(heavy.prefer_gpu());
        heavy.clear();
        CHECK(!heavy.prefer_gpu());
        tg::batch::Prepared rejected_pack;
        CHECK(!deferred.pack(1,rejected_pack)&&rejected_pack.vertices.empty());
        auto& job=deferred.jobs.front();
        lab::DepthMap oracle;
        CHECK(oracle.rebuild(job.work.volume,job.caster.triangles,{mesh::dynamic_side}).status==lab::Status::ok);
        std::vector<tg::batch::Result> factors;
        for(const auto& s:job.work.patch.samples) {
            const auto v=oracle.visibility(mesh::convert(s.p),{1,.02});
            factors.push_back({static_cast<float>(v.lit_fraction),v.inside?1.f:0.f});
        }
        auto bad_factors=factors;bad_factors.front().lit=-1.f;
        CHECK(!tg::finish_gpu(job,deferred_budget,bad_factors,finished)&&finished.faces.empty());
        CHECK(tg::finish_gpu(job,deferred_budget,factors,finished));
        CHECK(finished.faces==immediate.faces&&finished.samples.size()==immediate.samples.size());
        for(std::size_t i=0;i<finished.samples.size();++i)
            CHECK(finished.samples[i].alpha==immediate.samples[i].alpha&&
                  mesh::same_point(finished.samples[i].p,immediate.samples[i].p));
        mesh::Patch cpu_retry;
        auto& next_job=deferred.jobs.back();
        CHECK(mesh::raster_prepared(next_job.work,next_job.caster.triangles,deferred_budget,cpu_retry));
        CHECK(cpu_retry.faces==immediate.faces&&cpu_retry.peak==immediate.peak);
        deferred.clear();CHECK(deferred.jobs.empty()&&deferred.probes()==0u);
    }

    {
        namespace ss=fw031::shadow_lab::shared_scene;
        ss::Scene scene;
        CHECK(ss::fixtures::populate(scene)&&scene.roots()==3u&&scene.nodes().size()==4u&&
              scene.triangles()==10u&&scene.probes()==2u);
        ss::Plan plan;
        CHECK(ss::make_plan(scene,{0,0,-1},plan)&&plan.jobs.size()==2u&&
              plan.triangle_copies==4u&&plan.packed.layers==2u&&plan.packed.probes.size()==4u);
        CHECK(plan.jobs[0].root==1u&&plan.jobs[0].source==ss::Source::sibling&&
              plan.jobs[1].source==ss::Source::other_root&&plan.jobs[0].faces[1]==1u);
        std::vector<ss::batch::Result> visibility;
        std::uint64_t work=0;
        CHECK(ss::evaluate_cpu(plan,visibility,work)&&work>0&&work<=plan.packed.visits);
        CHECK(visibility[0].lit==0.f&&visibility[1].lit==1.f&&
              visibility[2].lit==0.f&&visibility[3].lit==1.f);
        ss::Report report;
        CHECK(ss::summarize(plan,visibility,report)&&report.probes[0]==2u&&report.probes[1]==2u&&
              report.occluded[0]==1u&&report.occluded[1]==1u);
        ss::Scene reversed_scene;
        ss::Plan reordered;
        CHECK(ss::fixtures::populate(reversed_scene,true)&&ss::make_plan(reversed_scene,{0,0,-1},reordered));
        std::vector<ss::batch::Result> reordered_results;
        CHECK(ss::evaluate_cpu(reordered,reordered_results,work)&&reordered_results.size()==visibility.size());
        for(std::size_t i=0;i<visibility.size();++i)
            CHECK(reordered_results[i].lit==visibility[i].lit&&reordered_results[i].inside==visibility[i].inside);
        ss::Limits tight;tight.triangles_per_layer=1;
        ss::Plan limited;
        CHECK(ss::make_plan(scene,{0,0,-1},limited,tight)&&limited.jobs.empty()&&limited.skipped_pairs==2u);
        tight=ss::Limits{};tight.layers=1;
        CHECK(ss::make_plan(scene,{0,0,-1},limited,tight)&&limited.jobs.size()==1u&&limited.skipped_pairs==1u);
        auto invalid_results=visibility;invalid_results.front().lit=2.f;
        CHECK(!ss::summarize(plan,invalid_results,report)&&report.occluded[0]==1u);
        const auto before_nodes=scene.nodes().size();
        CHECK(!scene.append(0,scene.nodes().front().triangles,{})&&
              scene.nodes().size()==before_nodes&&scene.omitted()==1u);
        ss::Scene full_scene(true);
        CHECK(ss::fixtures::populate(full_scene));
        ss::Plan full_plan;
        CHECK(ss::make_plan(full_scene,{0,0,-1},full_plan));
        std::vector<ss::batch::Result> full_results;
        CHECK(ss::evaluate_cpu(full_plan,full_results,work));
        ss::Masks full_masks;
        CHECK(ss::route_masks(full_scene,full_plan,full_results,20,full_masks)&&
              full_masks.complete_nodes==1u&&full_masks.dark_faces==1u);
        std::array<std::uint8_t,4> base_colors{{220,240,255,255}};
        CHECK(full_masks.compose(full_scene,0,base_colors)&&base_colors[0]==204u&&base_colors[1]==240u&&
              base_colors[2]==255u&&base_colors[3]==255u);
        const auto composed=base_colors;
        CHECK(!full_masks.compose(scene,0,base_colors)&&base_colors==composed);
        ss::Limits one_group;one_group.layers=1;
        ss::Plan incomplete_plan;
        CHECK(ss::make_plan(full_scene,{0,0,-1},incomplete_plan,one_group));
        std::vector<ss::batch::Result> incomplete_results;
        CHECK(ss::evaluate_cpu(incomplete_plan,incomplete_results,work));
        ss::Masks incomplete_masks;
        CHECK(ss::route_masks(full_scene,incomplete_plan,incomplete_results,20,incomplete_masks)&&
              incomplete_masks.complete_nodes==0u&&!incomplete_masks.compose(full_scene,0,base_colors)&&base_colors==composed);
        auto wrong_route=full_plan;wrong_route.jobs[0].root=2;
        CHECK(!ss::route_masks(full_scene,wrong_route,full_results,20,full_masks)&&full_masks.complete_nodes==1u);
        full_scene.omit();
        CHECK(!full_masks.compose(full_scene,0,base_colors)&&
              !ss::route_masks(full_scene,full_plan,full_results,20,full_masks));
        namespace receivers=fw031::model_shadow;
        receivers::Node captured;
        captured.points={{0,0,0},{1,0,0},{0,1,0}};
        for(unsigned i=0;i<32u;++i) captured.faces.push_back({{0,1,2},{0,0,1},true});
        CHECK(receivers::prepare_node(captured));
        ss::Scene sampled;
        CHECK(receivers::append_shared(sampled,1,captured)&&sampled.triangles()==32u&&
              sampled.probes()==ss::probes_per_node);
        CHECK(sampled.nodes()[0].receivers.front().face==1u&&sampled.nodes()[0].receivers.back().face==31u);
        ss::Scene full_capture(true);
        CHECK(receivers::append_shared(full_capture,1,captured)&&full_capture.probes()==32u&&
              full_capture.nodes()[0].face_count==32u);
    }

    {
        namespace recv=fw031::model_shadow;
        namespace prefix=recv::prefix;
        namespace shared_scene=fw031::shadow_lab::shared_scene;
        // Two separate receiver faces and an elevated opaque roof.
        // The fixed art ray projects the roof onto only the first.
        recv::Node roof_node;
        roof_node.points={{-4,-4,4},{4,-4,4},{4,4,4},{-4,4,4}};
        roof_node.faces={{{0,1,2},{0,0,1},true},{{0,2,3},{0,0,1},true}};
        recv::Node lower_node;
        lower_node.points={{-.25,-.25,0},{.5,-.25,0},{.125,.5,0},
                          {11.75,-.25,0},{12.5,-.25,0},{12.125,.5,0}};
        lower_node.faces={{{0,1,2},{0,0,1},true},{{3,4,5},{0,0,1},true}};
        CHECK(recv::prepare_node(roof_node)&&recv::prepare_node(lower_node));
        prefix::Scene prefix_scene;
        recv::Budget prefix_budget;
        CHECK(!prefix_scene.shade(1,lower_node,20,prefix_budget)&&lower_node.factors[0]==255u);
        CHECK(prefix_scene.append(1,roof_node,prefix_budget));
        lower_node.factors[0]=230u;lower_node.factors[1]=240u;
        CHECK(prefix_scene.shade(1,lower_node,20,prefix_budget)&&
              lower_node.factors[0]==204u&&lower_node.factors[1]==240u&&
              prefix_budget.prefix_sibling_faces==1u&&prefix_budget.prefix_other_faces==0u);
        const auto prefix_factors=lower_node.factors;
        CHECK(!prefix_scene.shade(1,lower_node,20,prefix_budget)&&lower_node.factors==prefix_factors);
        CHECK(recv::prepare_node(lower_node));
        CHECK(prefix_scene.shade(2,lower_node,20,prefix_budget)&&
              lower_node.factors[0]==204u&&lower_node.factors[1]==255u&&prefix_budget.prefix_other_faces==1u);
        // Compare the actual live composition with the full-scene
        // reference for a fixture where all relevant casters precede it.
        shared_scene::Scene complete_scene(true);
        CHECK(recv::append_shared(complete_scene,1,roof_node)&&recv::append_shared(complete_scene,2,lower_node));
        shared_scene::Plan reference_plan;
        CHECK(shared_scene::make_plan(complete_scene,mesh::ray,reference_plan));
        std::vector<shared_scene::batch::Result> reference_results;
        std::uint64_t reference_visits=0;
        CHECK(shared_scene::evaluate_cpu(reference_plan,reference_results,reference_visits));
        shared_scene::Masks reference_masks;
        CHECK(shared_scene::route_masks(complete_scene,reference_plan,reference_results,20,reference_masks));
        CHECK(reference_masks.nodes[1].complete&&reference_masks.nodes[1].factors==lower_node.factors);
        // A new pass starts empty, not with old-world candidate shadows.
        prefix::Scene next_pass;
        recv::Budget next_budget;
        CHECK(recv::prepare_node(lower_node)&&!next_pass.shade(2,lower_node,20,next_budget)&&lower_node.factors[0]==255u);
        recv::Budget exhausted_prefix;exhausted_prefix.prefix_visits=prefix::visit_cap;
        CHECK(!prefix_scene.shade(2,lower_node,20,exhausted_prefix)&&lower_node.factors[0]==255u);
        CHECK(prefix_budget.prefix_maps<=prefix::map_cap&&prefix_budget.prefix_visits<=prefix::visit_cap&&
              prefix_budget.prefix_checks<=prefix::check_cap);
        auto invalid_roof=roof_node;invalid_roof.faces[0].indices[0]=99u;
        CHECK(!prefix_scene.append(1,invalid_roof,prefix_budget)&&prefix_budget.prefix_nodes==1u);
    }

    {
        namespace rcv=fw031::model_shadow;
        namespace px=rcv::prefix;
        namespace sc=fw031::shadow_lab::shared_scene;
        // Interleave distant triangles with local ones: the hierarchy
        // must preserve exact original order, not depend on mesh ordering.
        std::vector<sc::Bounds> boxes;
        for(unsigned i=0;i<1024u;++i) {
            const unsigned j=(i*313u)%1024u;
            const double x=static_cast<double>(j%32u)*4.,y=static_cast<double>(j/32u)*4.;
            sc::Bounds bounds;bounds.add({x,y,-2});bounds.add({x+1,y+1,-1});
            boxes.push_back(bounds);
        }
        px::TriangleIndex hierarchy,linear_search;
        const px::Query region{-.1,5.1,-.1,5.1,0};
        rcv::Budget indexed_budget,linear_budget;
        std::vector<unsigned> indexed_ids,linear_ids;
        CHECK(hierarchy.collect(boxes,region,4096,indexed_budget,indexed_ids)&&
              linear_search.collect(boxes,region,4096,linear_budget,linear_ids,false));
        CHECK(indexed_ids==linear_ids&&indexed_ids.size()==4u&&
              indexed_budget.prefix_index_builds==1u&&indexed_budget.prefix_index_queries==1u&&
              indexed_budget.prefix_checks<linear_budget.prefix_checks/4u&&indexed_budget.prefix_pruned>0);
        const auto first_ids=indexed_ids;
        CHECK(hierarchy.collect(boxes,region,4096,indexed_budget,indexed_ids)&&indexed_ids==first_ids&&
              indexed_budget.prefix_index_builds==1u&&indexed_budget.prefix_index_queries==2u);
        CHECK(!hierarchy.collect(boxes,region,3,indexed_budget,indexed_ids)&&indexed_ids.empty());
        // Broad queries exercise the dense ordering path, including
        // partial words, full coverage, and a failed query in between.
        for(double right:{40.5,160.,62.,21.}) {
            const px::Query wide{-.1,right,-.1,129.,0.};
            CHECK(hierarchy.collect(boxes,wide,4096,indexed_budget,indexed_ids)&&
                  linear_search.collect(boxes,wide,4096,linear_budget,linear_ids,false));
            CHECK(indexed_ids==linear_ids&&indexed_ids.size()>=96u);
            CHECK(!hierarchy.collect(boxes,wide,95,indexed_budget,indexed_ids)&&indexed_ids.empty());
        }
        const px::Query behind{-.1,5.1,-.1,5.1,-3};
        CHECK(hierarchy.collect(boxes,behind,4096,indexed_budget,indexed_ids)&&indexed_ids.empty());
        rcv::Budget capped_bounds;capped_bounds.prefix_checks=px::check_cap-1u;
        CHECK(!hierarchy.collect(boxes,region,4096,capped_bounds,indexed_ids)&&indexed_ids.empty()&&
              capped_bounds.prefix_checks==px::check_cap);
        // Compare both search paths through the actual receiver shading
        // function with a nontrivial, subdivided source mesh.
        rcv::Node tiled_roof;
        for(unsigned y=0;y<8u;++y) for(unsigned x=0;x<8u;++x) {
            const double a=static_cast<double>(x)-4.,b=static_cast<double>(y)-4.;
            const auto start=static_cast<unsigned>(tiled_roof.points.size());
            tiled_roof.points.insert(tiled_roof.points.end(),{{a,b,4},{a+1,b,4},{a+1,b+1,4},{a,b+1,4}});
            tiled_roof.faces.push_back({{start,start+1u,start+2u},{0,0,1},true});
            tiled_roof.faces.push_back({{start,start+2u,start+3u},{0,0,1},true});
        }
        rcv::Node target;
        target.points={{-.25,-.25,0},{.5,-.25,0},{.125,.5,0}};
        target.faces={{{0,1,2},{0,0,1},true}};
        CHECK(rcv::prepare_node(tiled_roof)&&rcv::prepare_node(target));
        auto target_linear=target;
        px::Scene accelerated_scene,linear_scene;
        rcv::Budget accelerated_budget,reference_budget;
        CHECK(accelerated_scene.append(1,tiled_roof,accelerated_budget)&&
              linear_scene.append(1,tiled_roof,reference_budget));
        CHECK(accelerated_scene.shade(2,target,20,accelerated_budget)&&
              linear_scene.shade(2,target_linear,20,reference_budget,false));
        CHECK(target.factors==target_linear.factors&&target.factors[0]==204u&&
              accelerated_budget.prefix_visits==reference_budget.prefix_visits&&
              accelerated_budget.prefix_new_dark_faces==1u&&accelerated_budget.prefix_index_builds==1u);
        CHECK(!accelerated_scene.shade(2,target,20,accelerated_budget)&&
              accelerated_budget.prefix_new_dark_faces==1u);
        // Reusing the same indices on the next node must read new points.
        // An invalid vertex matters only when an opaque face refers to it.
        auto invalid_roof=tiled_roof;
        invalid_roof.points[0].x=std::numeric_limits<double>::quiet_NaN();
        CHECK(!accelerated_scene.append(3,invalid_roof,accelerated_budget));
        tiled_roof.points.push_back(invalid_roof.points[0]);
        CHECK(accelerated_scene.append(3,tiled_roof,accelerated_budget));
        rcv::Budget no_room;no_room.prefix_maps=px::map_cap;
        CHECK(!accelerated_scene.append(3,tiled_roof,no_room)&&no_room.prefix_nodes==0u);
    }

    constexpr std::size_t high_header=sizeof("P6\n16 16\n255\n")-1u;
    constexpr std::size_t low_header=sizeof("P6\n8 8\n255\n")-1u;
    CHECK(shadow::white_high.size()==high_header+16u*16u*3u);
    CHECK(shadow::white_low.size()==low_header+8u*8u*3u);
    for(std::size_t i=high_header;i<shadow::white_high.size();++i) CHECK(shadow::white_high[i]==255u);
    for(std::size_t i=low_header;i<shadow::white_low.size();++i) CHECK(shadow::white_low[i]==255u);
    std::printf("Contact shadows: %u checks, 640 synthetic caster submissions bounded\n",checks);
    return 0;
}
