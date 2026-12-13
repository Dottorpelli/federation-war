#pragma once
// First live, bounded mesh-depth terrain overlay. No device API here;
// the existing native layer-11 path submits the final shaded vertices.
#include "fw_projected_shadow.h"
#include <bit>
#include "fw_shadow_map_reference.h"

namespace fw031::contact_shadows::mesh_map {
namespace lab=fw031::shadow_lab;
// Quality-first desktop target. The legacy 32-bit native draw layer,
// rather than modern VRAM capacity, constrains this transitional CPU path.
// Static casters run first with at most a quarter of the shared resources.
inline constexpr unsigned root_cap=640,static_root_cap=64,
    root_vertex_cap=8192,root_face_cap=4096,
    pass_vertex_cap=1572864,pass_face_cap=1572864,
    dynamic_side=128,static_side=256,patch_axis_cap=48,
    root_draw_cap=2048,static_draw_cap=4096,pass_draw_cap=32768,
    pass_sample_cap=262144;
inline constexpr std::uint64_t root_visit_cap=2097152,pass_visit_cap=33554432;
inline constexpr lab::Vec3 ray{.4,.3,-1.}; // art-directed HD default, NOT native sun

struct Budget {
    unsigned roots=0,static_roots=0,vertices=0,faces=0,samples=0,draws=0,submitted=0;
    unsigned static_submitted=0,cache_hits=0,cache_misses=0,static_cache_hits=0;
    unsigned interior_draws=0;
    std::uint64_t visits=0,capture_ticks=0;
    bool static_phase=false;
    unsigned remaining(unsigned cap,unsigned used) const noexcept {
        const auto limit=static_phase?cap/4u:cap;
        return used<limit?limit-used:0u;
    }
    unsigned draw_room() const noexcept {return remaining(pass_draw_cap,draws);}
    unsigned draw_limit() const noexcept {return static_phase?static_draw_cap:root_draw_cap;}
    unsigned map_side() const noexcept {return static_phase?static_side:dynamic_side;}
    bool reserve(float radius,const Grid& g) noexcept {
        if(!g.valid()||!std::isfinite(radius)||radius<g.step*.015f||
           radius>g.step*(static_phase?8.f:2.f)||
           !remaining(pass_vertex_cap,vertices)||!remaining(pass_face_cap,faces)||
           !remaining(pass_sample_cap,samples)||!remaining_visits()||!draw_room()) return false;
        auto& count=static_phase?static_roots:roots;
        if(count>=(static_phase?static_root_cap:root_cap)) return false;
        ++count;return true;
    }
    bool node(unsigned nv,unsigned nf) noexcept {
        if(nv>remaining(pass_vertex_cap,vertices)||nf>remaining(pass_face_cap,faces)) return false;
        vertices+=nv;faces+=nf;return true;
    }
    bool sample(unsigned n) noexcept {
        if(n>remaining(pass_sample_cap,samples)) return false;
        samples+=n;return true;
    }
    std::uint64_t remaining_visits() const noexcept {
        const auto limit=static_phase?pass_visit_cap/4u:pass_visit_cap;
        return visits<limit?std::min(root_visit_cap,limit-visits):0u;
    }
    void submitted_patch(unsigned n) noexcept {
        draws+=n;++submitted;
        if(static_phase) ++static_submitted;
    }
};
class StaticPhase {
public:
    explicit StaticPhase(Budget& budget) noexcept:budget_(budget),previous_(budget.static_phase) {
        budget_.static_phase=true;
    }
    ~StaticPhase(){budget_.static_phase=previous_;}
    StaticPhase(const StaticPhase&)=delete;
    StaticPhase& operator=(const StaticPhase&)=delete;
private:
    Budget& budget_;
    bool previous_;
};
struct Caster {
    std::vector<lab::Triangle> triangles;
    std::vector<lab::Vec3> scratch_vertices; // reused across nodes and roots in the same pass
    unsigned vertices=0,faces=0;
    // Opaque cache routing tag only, never converted back to a pointer.
    std::uintptr_t cache_tag=0;
    bool complete=true;
};
class Capture;
inline Capture*& active() noexcept {static thread_local Capture* current=nullptr;return current;}
class Capture {
public:
    Capture(const void* root,Caster& caster,Budget& budget,bool enabled) noexcept:
        root_(root),caster_(caster),budget_(budget),previous_(active()) {
        caster_.triangles.clear();caster_.vertices=0;caster_.faces=0;
        caster_.cache_tag=enabled?reinterpret_cast<std::uintptr_t>(root):0u;
        caster_.complete=enabled;active()=enabled?this:nullptr;
    }
    ~Capture(){active()=previous_;}
    Capture(const Capture&)=delete;
    Capture& operator=(const Capture&)=delete;
    static Capture* get(const void* root) noexcept {
        auto* current=active();
        return current&&current->root_==root&&current->caster_.complete?current:nullptr;
    }
    void reject() noexcept {caster_.complete=false;}
    std::uint64_t& capture_ticks() noexcept {return budget_.capture_ticks;}
    // Geometry from the actual synchronous draw. Read each vertex once,
    // reject invalid indices/unknown materials, skip alpha candidates.
    // A partial/invalid root never replaces its contact fallback.
    template<class Vertex,class Face>
    std::span<const lab::Vec3> add(unsigned nv,unsigned nf,Vertex&& vertex,Face&& face) {
        if(!caster_.complete||!nf) return {};
        if(!nv||nv>4096u||nf>4096u||nv>root_vertex_cap-caster_.vertices||
           nf>root_face_cap-caster_.faces||!budget_.node(nv,nf)) {reject();return {};}
        caster_.vertices+=nv;caster_.faces+=nf;
        auto& points=caster_.scratch_vertices;
        points.resize(nv);
        for(unsigned i=0;i<nv;++i) {
            if(!vertex(i,points[i])||!lab::bounded(points[i])) {reject();return {};}
        }
        for(unsigned i=0;i<nf;++i) {
            std::array<unsigned,3> indices{};bool opaque=false;
            if(!face(i,indices,opaque)||indices[0]>=nv||indices[1]>=nv||indices[2]>=nv) {
                reject();return {};
            }
            if(opaque) caster_.triangles.push_back({points[indices[0]],points[indices[1]],points[indices[2]]});
        }
        // Same posed node only. The next add reuses this scratch buffer.
        return points;
    }
private:
    const void* root_;Caster& caster_;Budget& budget_;Capture* previous_;
};
struct Sample {Point p{};unsigned alpha=0;};
struct Patch {
    std::vector<Sample> samples;
    std::vector<std::array<unsigned,3>> faces;
    unsigned peak=0;
};
inline lab::Vec3 convert(Point p) noexcept {return {p.x,p.y,p.z};}

// Fit a separate compact orthographic map to one root and its sampled
// ground. It is the same depth/PCF kernel as the validated reference.
// The receiver grid subdivides native cells by a power of two, so the
// native alternating cell diagonals are reproduced even inside a patch.
struct PreparedPatch {
    lab::Volume volume{};
    Patch patch;
    unsigned ix=0,iy=0,width=0,height=0,subdiv=0,alpha=0,side=0,radius=0;
};
template<class Height>
bool prepare_patch(const Caster& caster,const Footprint& contact,Point centre,float radius,
                   const Grid& grid,Budget& budget,Height&& height,PreparedPatch& output) {
    if(!caster.complete||caster.triangles.empty()||caster.triangles.size()>root_face_cap||
       !contact.alpha||contact.alpha>255u||!grid.valid()||!finite(centre)||
       !std::isfinite(radius)||radius<grid.step*.015f||radius>grid.step*(budget.static_phase?8.f:2.f)||
       !finite(contact.vertices[0])||!budget.remaining_visits()||!budget.draw_room()) return false;
    const double ground=contact.vertices[0].z;
    const lab::Vec3 origin{centre.x,centre.y,ground};
    const auto forward=lab::unit(ray);
    const auto right=lab::unit(lab::cross(forward,{0,0,1}));
    const auto up=lab::unit(lab::cross(right,forward));
    double lo_x=centre.x,hi_x=centre.x,lo_y=centre.y,hi_y=centre.y;
    double half_x=.001,half_y=.001,near_depth=0,far_depth=0;
    const auto extent=[&](lab::Vec3 p) {
        const auto d=p-origin;
        half_x=std::max(half_x,std::abs(lab::dot(d,right)));
        half_y=std::max(half_y,std::abs(lab::dot(d,up)));
        const auto z=lab::dot(d,forward);
        near_depth=std::min(near_depth,z);far_depth=std::max(far_depth,z);
    };
    const double extent_limit=2.0*radius;
    const double extent_squared=extent_limit*extent_limit;
    for(const auto& tri:caster.triangles) for(const auto v:tri) {
        const double dx=v.x-centre.x,dy=v.y-centre.y;
        if(!lab::bounded(v)||dx*dx+dy*dy>extent_squared||
           std::abs(v.z-ground)>4.0*radius) return false;
        const double travel=(v.z-ground)/(-ray.z);
        const double x=v.x+ray.x*travel,y=v.y+ray.y*travel;
        lo_x=std::min(lo_x,x);hi_x=std::max(hi_x,x);lo_y=std::min(lo_y,y);hi_y=std::max(hi_y,y);
        extent(v);
    }
    unsigned subdiv=1;
    while(subdiv<256u&&static_cast<double>(grid.step)/subdiv>radius/8.0) subdiv*=2u;
    double step=0,x0=0,x1=0,y0=0,y1=0;
    // Large structures and elongated models use the finest lattice
    // that fits the patch, rather than silently abandoning their shadow.
    for(;;) {
        step=static_cast<double>(grid.step)/subdiv;
        if(!std::isfinite(step)||step<1.e-5) return false;
        const double margin=std::max(2.0*step,.30*radius);
        x0=std::floor((lo_x-margin)/step);x1=std::ceil((hi_x+margin)/step);
        y0=std::floor((lo_y-margin)/step);y1=std::ceil((hi_y+margin)/step);
        if(x1-x0<=patch_axis_cap&&y1-y0<=patch_axis_cap) break;
        if(subdiv==1u) return false;
        subdiv/=2u;
    }
    const double max_x=static_cast<double>(grid.width-1u)*subdiv;
    const double max_y=static_cast<double>(grid.height-1u)*subdiv;
    if(x0<0||y0<0||x1>=max_x||y1>=max_y||x1<=x0||y1<=y0) return false;
    const auto ix=static_cast<unsigned>(x0),iy=static_cast<unsigned>(y0);
    const auto width=static_cast<unsigned>(x1-x0),height_count=static_cast<unsigned>(y1-y0);
    const unsigned stride=width+1u,count=stride*(height_count+1u);
    if(!budget.sample(count)) return false;
    Patch next;
    next.samples.resize(count);
    for(unsigned y=0;y<=height_count;++y) for(unsigned x=0;x<=width;++x) {
        auto& sample=next.samples[static_cast<std::size_t>(y)*stride+x];
        auto& p=sample.p;
        p.x=static_cast<float>((ix+x)*step);p.y=static_cast<float>((iy+y)*step);
        if(!grid.contains(p.x,p.y)||!height(p.x,p.y,p.z)||!finite(p)||
           std::abs(static_cast<double>(p.z)-ground)>3.0*radius) return false;
        // Steep/discontinuous terrain remains on the existing fallback.
        const auto i=static_cast<std::size_t>(y)*stride+x;
        if(x&&std::abs(static_cast<double>(p.z)-next.samples[i-1u].p.z)>step) return false;
        if(y&&std::abs(static_cast<double>(p.z)-next.samples[i-stride].p.z)>step) return false;
        extent(convert(p));
    }
    // Guard the light-space map for up to two-texel PCF and depth bias.
    const auto side=budget.map_side();
    const double guard=1.0/(1.0-8.0/static_cast<double>(side));
    const lab::Volume volume{origin,ray,std::max(.01,half_x*guard),std::max(.01,half_y*guard),
        near_depth-.1,far_depth+.1};
    PreparedPatch prepared;
    prepared.volume=volume;prepared.patch=std::move(next);
    prepared.ix=ix;prepared.iy=iy;prepared.width=width;prepared.height=height_count;
    prepared.subdiv=subdiv;prepared.alpha=contact.alpha;prepared.side=side;
    prepared.radius=budget.static_phase?2u:1u;
    output=std::move(prepared);return true;
}

// Finalization is transactional at the output boundary. A failed GPU
// result can be retried on the CPU using the very same sampled heights.
template<class Evaluate>
bool finish_patch(PreparedPatch& work,Budget& budget,Evaluate&& evaluate,Patch& output) {
    const auto width=work.width,height_count=work.height,subdiv=work.subdiv;
    const auto ix=work.ix,iy=work.iy;
    if(!width||!height_count||width>patch_axis_cap||height_count>patch_axis_cap||
       !subdiv||subdiv>256u||(subdiv&(subdiv-1u))||!work.alpha||work.alpha>255u||
       work.side!=budget.map_side()||work.radius!=(budget.static_phase?2u:1u)||
       work.patch.samples.size()!=static_cast<std::size_t>(width+1u)*(height_count+1u)||
       !budget.draw_room()) return false;
    auto& next=work.patch;
    const unsigned stride=width+1u;
    next.faces.clear();next.peak=0;
    for(unsigned y=0;y<=height_count;++y) for(unsigned x=0;x<=width;++x) {
        const auto index=static_cast<std::size_t>(y)*stride+x;
        auto& sample=next.samples[index];
        const auto visibility=evaluate(index,convert(sample.p));
        if(!visibility.inside||!std::isfinite(visibility.lit_fraction)||
           visibility.lit_fraction<0.||visibility.lit_fraction>1.) return false;
        sample.alpha=static_cast<unsigned>(std::lround(work.alpha*(1.0-visibility.lit_fraction)));
        next.peak=std::max(next.peak,sample.alpha);
        if(sample.alpha&&(x==0||x==width||y==0||y==height_count)) return false;
    }
    if(next.peak<std::max(1u,work.alpha/4u)) return false;
    const auto add=[&](unsigned a,unsigned b,unsigned c) {
        if(!(next.samples[a].alpha||next.samples[b].alpha||next.samples[c].alpha)) return true;
        if(next.faces.size()>=budget.draw_limit()||next.faces.size()>=budget.draw_room()) return false;
        next.faces.push_back({a,b,c});return true;
    };
    for(unsigned y=0;y<height_count;++y) for(unsigned x=0;x<width;++x) {
        const unsigned a=y*stride+x,b=a+1u,c=a+stride,d=c+1u;
        if(!(next.samples[a].alpha|next.samples[b].alpha|next.samples[c].alpha|next.samples[d].alpha)) continue;
        // subdiv is a power of two, so this bit is the cell parity.
        const bool odd=(((ix+x)^(iy+y))&subdiv)!=0u;
        if(odd) {if(!add(a,b,c)||!add(b,d,c)) return false;}
        else {if(!add(a,b,d)||!add(a,d,c)) return false;}
    }
    if(next.faces.empty()) return false;
    output=std::move(next);return true;
}
inline bool raster_prepared(PreparedPatch& work,std::span<const lab::Triangle> casters,
                            Budget& budget,Patch& output) {
    const auto allowed=budget.remaining_visits();
    if(!allowed||work.side!=budget.map_side()) return false;
    lab::DepthMap map;
    const auto result=map.rebuild(work.volume,casters,{work.side,allowed});
    budget.visits+=result.stats.texel_visits;
    if(result.status!=lab::Status::ok) {
        budget.visits+=allowed-result.stats.texel_visits;return false;
    }
    return finish_patch(work,budget,[&](std::size_t,lab::Vec3 p) {
        return map.visibility(p,{work.radius,.02});
    },output);
}
template<class Height>
bool build(const Caster& caster,const Footprint& contact,Point centre,float radius,
           const Grid& grid,Budget& budget,Height&& height,Patch& output) {
    PreparedPatch work;
    return prepare_patch(caster,contact,centre,radius,grid,budget,height,work)&&
           raster_prepared(work,caster.triangles,budget,output);
}

// Exact world-space patch reuse. The routing tag alone is NEVER a
// cache hit: a recycled native address, animation, destroyed structure,
// changed LOD, strength, grid or terrain heights cannot reuse old shadows.
// Every accepted hit repeats the same bounded receiver height queries,
// but skips depth rasterization and PCF. The cache owns only copied data.
inline constexpr unsigned cache_slots_per_group=64;
inline constexpr std::size_t cache_entry_bytes=256u*1024u;
inline constexpr std::size_t cache_payload_cap=2u*cache_slots_per_group*cache_entry_bytes;
inline bool same_point(Point a,Point b) noexcept {
    return a.x==b.x&&a.y==b.y&&a.z==b.z;
}
inline bool same_grid(const Grid& a,const Grid& b) noexcept {
    return a.width==b.width&&a.height==b.height&&
           a.step==b.step&&a.inverse_step==b.inverse_step;
}
inline bool same_triangles(std::span<const lab::Triangle> a,
                           std::span<const lab::Triangle> b) noexcept {
    if(a.size()!=b.size()) return false;
    for(std::size_t i=0;i<a.size();++i) for(unsigned j=0;j<3u;++j) {
        const auto x=a[i][j],y=b[i][j];
        if(x.x!=y.x||x.y!=y.y||x.z!=y.z) return false;
    }
    return true;
}
class PatchCache {
    struct Entry {
        std::uintptr_t tag=0;
        Point centre{};
        Grid grid{};
        float radius=0,ground=0;
        unsigned alpha=0,misses_since_store=0;
        std::uint64_t last_used=0;
        std::vector<lab::Triangle> triangles;
        Patch patch;
        std::size_t bytes() const noexcept {
            return triangles.capacity()*sizeof(lab::Triangle)+
                   patch.samples.capacity()*sizeof(Sample)+
                   patch.faces.capacity()*sizeof(std::array<unsigned,3>);
        }
    };
public:
    template<class Height>
    const Patch* find(const Caster& caster,const Footprint& contact,Point centre,float radius,
                      const Grid& grid,Budget& budget,Height&& height) {
        if(!caster.cache_tag||!caster.complete||caster.triangles.empty()) return nullptr;
        auto& e=slot(caster.cache_tag,budget.static_phase);
        if(e.tag!=caster.cache_tag||e.patch.faces.empty()||
           !same_point(e.centre,centre)||e.radius!=radius||e.ground!=contact.vertices[0].z||
           e.alpha!=contact.alpha||!same_grid(e.grid,grid)||
           e.patch.faces.size()>budget.draw_limit()||e.patch.faces.size()>budget.draw_room()||
           !same_triangles(e.triangles,caster.triangles)) return nullptr;
        if(!budget.sample(static_cast<unsigned>(e.patch.samples.size()))) return nullptr;
        for(const auto& s:e.patch.samples) {
            float z=0;
            if(!grid.contains(s.p.x,s.p.y)||!height(s.p.x,s.p.y,z)||z!=s.p.z) return nullptr;
        }
        e.misses_since_store=0;
        if(budget.static_phase) e.last_used=++clock_;
        return &e.patch;
    }
    // Cache failure may not change the result of a freshly built patch.
    // Avoid copying constantly changing dynamic poses every pass: refresh
    // an occupied dynamic slot for the same root only every eighth miss.
    bool store(const Caster& caster,const Footprint& contact,Point centre,float radius,
               const Grid& grid,bool static_phase,const Patch& patch) noexcept {
        return store_impl<false>(caster,contact,centre,radius,grid,static_phase,patch)!=nullptr;
    }
    // A completed deferred job owns its last copy of the geometry and
    // mask. A rejected cache write leaves the caller's mask ready to draw.
    // As with find(), submit the returned patch before the next cache write.
    const Patch& store_completed(Caster& caster,const Footprint& contact,Point centre,float radius,
                                 const Grid& grid,Patch& patch) noexcept {
        const auto* stored=store_impl<true>(caster,contact,centre,radius,grid,false,patch);
        return stored?*stored:patch;
    }
    std::size_t payload_bytes() const noexcept {
        std::size_t result=0;
        for(const auto& e:entries_) result+=e.bytes();
        return result;
    }
private:
    template<bool consume,class Geometry,class Mask>
    const Patch* store_impl(Geometry& caster,const Footprint& contact,Point centre,float radius,
                            const Grid& grid,bool static_phase,Mask& patch) noexcept {
        if(!caster.cache_tag||!caster.complete||caster.triangles.empty()||
           caster.triangles.size()>root_face_cap||patch.faces.empty()||
           patch.faces.size()>(static_phase?static_draw_cap:root_draw_cap)||
           patch.samples.empty()||patch.samples.size()>(patch_axis_cap+1u)*(patch_axis_cap+1u)) return nullptr;
        const auto bytes=caster.triangles.size()*sizeof(lab::Triangle)+
            patch.samples.size()*sizeof(Sample)+patch.faces.size()*sizeof(std::array<unsigned,3>);
        if(bytes>cache_entry_bytes) return nullptr;
        auto& e=slot(caster.cache_tag,static_phase);
        if(!static_phase&&e.tag==caster.cache_tag&&++e.misses_since_store<8u) return nullptr;
        try {
            Entry next;
            next.tag=caster.cache_tag;next.centre=centre;next.radius=radius;
            next.ground=contact.vertices[0].z;next.alpha=contact.alpha;next.grid=grid;
            if constexpr(consume) {
                // Vector capacity can exceed the logical payload. Compact via
                // the existing copy path when keeping that storage costs too much.
                const auto allocated=caster.triangles.capacity()*sizeof(lab::Triangle)+
                    patch.samples.capacity()*sizeof(Sample)+patch.faces.capacity()*sizeof(std::array<unsigned,3>);
                if(allocated<=cache_entry_bytes) {
                    next.triangles=std::move(caster.triangles);
                    next.patch=std::move(patch);
                } else {
                    next.triangles=caster.triangles;next.patch=patch;
                }
            } else {
                next.triangles=caster.triangles;next.patch=patch;
            }
            if(next.bytes()>cache_entry_bytes) return nullptr;
            if(static_phase) next.last_used=++clock_;
            e=std::move(next);return &e.patch;
        } catch(...) {return nullptr;}
    }
    Entry& slot(std::uintptr_t tag,bool static_phase) noexcept {
        const auto hash=(tag>>4u)^(tag>>10u)^(tag>>17u);
        if(!static_phase) return entries_[hash%cache_slots_per_group];
        // Static instances often share address alignment. Direct mapping
        // made even two unchanged structures thrash on every pass. The
        // static working set is bounded at 64; keep its own LRU partition.
        // A tag only routes a lookup. Geometry and heights are still checked.
        Entry* oldest=&entries_[cache_slots_per_group];
        for(std::size_t i=cache_slots_per_group;i<entries_.size();++i) {
            auto& e=entries_[i];
            if(!e.tag||e.tag==tag) return e;
            if(e.last_used<oldest->last_used) oldest=&e;
        }
        return *oldest;
    }
    std::array<Entry,2u*cache_slots_per_group> entries_{};
    std::uint64_t clock_=0;
};
template<class Height>
const Patch* build_cached(PatchCache* cache,const Caster& caster,const Footprint& contact,
                          Point centre,float radius,const Grid& grid,Budget& budget,
                          Height&& height,Patch& scratch) {
    if(cache&&caster.cache_tag&&caster.complete&&!caster.triangles.empty()) {
        if(const auto* hit=cache->find(caster,contact,centre,radius,grid,budget,height)) {
            ++budget.cache_hits;
            if(budget.static_phase) ++budget.static_cache_hits;
            return hit;
        }
        ++budget.cache_misses;
    }
    if(!build(caster,contact,centre,radius,grid,budget,height,scratch)) return nullptr;
    if(cache) cache->store(caster,contact,centre,radius,grid,budget.static_phase,scratch);
    return &scratch;
}

// Pinned SPPD_GetSystemRenderState returns exactly 0x200 words. The
// native clipper uses the input normals at 0x100bac6c and offsets at
// 0x100bb16c, not the world-space planes used by frustum culling.
struct ClipVolume {
    std::array<std::uint32_t,512> words{};
    bool contains(Point lo,Point hi) const noexcept {
        const auto count=words[11];
        if(!count||count>32u||!finite(lo)||!finite(hi)||
           lo.x>hi.x||lo.y>hi.y||lo.z>hi.z) return false;
        for(unsigned i=0;i<count;++i) {
            const auto offset=123u+3u*i;
            const double nx=std::bit_cast<float>(words[offset]);
            const double ny=std::bit_cast<float>(words[offset+1u]);
            const double nz=std::bit_cast<float>(words[offset+2u]);
            const double d=std::bit_cast<float>(words[443u+i]);
            // Signed distance is affine. The nearest corner yields its
            // minimum. Bound rounding for every point in the box, even
            // if the native x87 operates at single precision.
            const double x=nx*(nx<0.?hi.x:lo.x);
            const double y=ny*(ny<0.?hi.y:lo.y);
            const double z=nz*(nz<0.?hi.z:lo.z);
            const double magnitude=std::abs(nx)*std::max(std::abs(lo.x),std::abs(hi.x))+
                std::abs(ny)*std::max(std::abs(lo.y),std::abs(hi.y))+
                std::abs(nz)*std::max(std::abs(lo.z),std::abs(hi.z))+std::abs(d);
            if(!(x+y+z-d>1.e-5*(1.+magnitude))) return false;
        }
        return true;
    }
};
template<class Transform,class Submit>
bool emit_clipped(const Patch& patch,Budget& budget,Transform&& transform,Submit&& submit,
                  const ClipVolume* clip,std::vector<DrawVertex>* workspace=nullptr) {
    if(patch.samples.empty()||patch.samples.size()>(patch_axis_cap+1u)*(patch_axis_cap+1u)||
       patch.faces.empty()||patch.faces.size()>budget.draw_limit()||patch.faces.size()>budget.draw_room()) return false;
    // Owned by this visibility pass only. Every transformed vertex is
    // overwritten, and the native layer receives independent triangle copies.
    std::vector<DrawVertex> local;
    auto& view=workspace?*workspace:local;
    view.resize(patch.samples.size());
    Point lo{},hi{};
    for(std::size_t i=0;i<view.size();++i) {
        Point p{};const auto& s=patch.samples[i];
        if(s.alpha>255u||!transform(s.p,p)||!finite(p)) return false;
        view[i]=DrawVertex{0u,s.alpha<<24u,p.x,p.y,p.z,.5f,.5f};
        if(clip) {
            if(!i) lo=hi=p;
            else {
                lo={std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};
                hi={std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};
            }
        }
    }
    for(const auto& f:patch.faces) for(auto i:f) if(i>=view.size()) return false;
    // Only a proven interior patch bypasses the x87 polygon clipper.
    // All other patches keep every clipping plane and the original order.
    const std::uint32_t planes=clip&&clip->contains(lo,hi)?0u:0xffffffffu;
    if(!planes) budget.interior_draws+=static_cast<unsigned>(patch.faces.size());
    for(const auto& f:patch.faces) {
        std::array<DrawVertex,3> tri{{view[f[0]],view[f[1]],view[f[2]]}};
        submit(tri,planes);
    }
    budget.submitted_patch(static_cast<unsigned>(patch.faces.size()));
    return true;
}
template<class Transform,class Submit>
bool emit(const Patch& patch,Budget& budget,Transform&& transform,Submit&& submit) {
    return emit_clipped(patch,budget,transform,
        [&](auto& tri,std::uint32_t){submit(tri);},nullptr);
}
} // namespace fw031::contact_shadows::mesh_map
