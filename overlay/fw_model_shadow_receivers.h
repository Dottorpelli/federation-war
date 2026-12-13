#pragma once
// Receiver pilot: static feature -> dynamic model, and same-node
// self-occlusion, using native face colour rather than biased overlays.
#include "fw_model_shadow_bridge.h"
#include "fw_live_shadow_map.h"
#include "fw_shared_shadow_scene.h"
#include <memory>
#include <bit>

namespace fw031::model_shadow {
namespace mesh=fw031::contact_shadows::mesh_map;
namespace lab=fw031::shadow_lab;
inline constexpr unsigned node_cap=256,vertex_cap=65536,pass_face_cap=65536,
    static_cap=16384,self_side=128,static_side=1024;
inline constexpr std::uint64_t self_visit_cap=4194304,static_visit_cap=4194304;
inline constexpr int default_strength=18,max_strength=30;

inline constexpr unsigned ao_pass_face_cap=8192,ao_default_strength=10,ao_max_strength=20;

struct Budget {
    unsigned ao_faces=0,ao_shaded_faces=0;
    unsigned nodes=0,vertices=0,faces=0,masked_nodes=0,masked_faces=0;
    unsigned static_hits=0,static_faces=0,self_faces=0,bridge_calls=0;
    unsigned self_cache_hits=0,self_cache_misses=0,self_rasters=0;
    unsigned warm_queued=0,warm_batches=0,warm_jobs=0,warm_cached=0;
    std::uint64_t warm_visits=0;
    unsigned prefix_nodes=0,prefix_triangles=0,prefix_maps=0,prefix_rejected=0;
    unsigned prefix_sibling_faces=0,prefix_other_faces=0,prefix_changed_faces=0,prefix_new_dark_faces=0;
    unsigned prefix_index_builds=0,prefix_index_queries=0,prefix_index_triangles=0;
    std::uint64_t prefix_visits=0,prefix_checks=0,prefix_leaf_checks=0,prefix_pruned=0;
    std::uint64_t self_visits=0,static_visits=0,applied=0;
    bool reserve(unsigned nv,unsigned nf) noexcept {
        if(!nv||!nf||nv>4096u||nf>face_cap||nodes>=node_cap||
           nv>vertex_cap-vertices||nf>pass_face_cap-faces) return false;
        ++nodes;vertices+=nv;faces+=nf;return true;
    }
};
struct Face {
    std::array<unsigned,3> indices{};
    lab::Vec3 normal{}; // actual native normal transformed into world space
    bool opaque=false;
};
struct ReceiverProbe {
    lab::Vec3 relative{},world{},normal{};
    bool valid=false;
};
struct Node {
    std::vector<lab::Vec3> points,relative;
    std::vector<Face> faces;
    std::vector<lab::Triangle> casters;
    std::vector<ReceiverProbe> probes;
    std::vector<std::uint8_t> self_taps,factors;
};

// Content-addressed self-visibility, independent of world translation,
// strength and the current static map. Hashes route to a slot only;
// every position, topology, opacity and normal must also compare equal.
// No native addresses, approximate pose matches or stale world shadows.
inline constexpr unsigned self_cache_slots=256;
inline constexpr std::size_t self_cache_entry_cap=256u*1024u;
inline constexpr std::size_t self_cache_payload_cap=self_cache_slots*self_cache_entry_cap;
inline constexpr std::uint8_t fully_lit_taps=9;
inline bool equal_vec(lab::Vec3 a,lab::Vec3 b) noexcept {
    return a.x==b.x&&a.y==b.y&&a.z==b.z;
}
inline bool equal_face(const Face& a,const Face& b) noexcept {
    return a.indices==b.indices&&a.opaque==b.opaque&&equal_vec(a.normal,b.normal);
}
inline std::uint32_t self_key(const Node& node) noexcept {
    std::uint32_t h=2166136261u;
    const auto mix=[&](std::uint32_t v) {h=(h^v)*16777619u;};
    const auto scalar=[&](double v) {
        const auto bits=std::bit_cast<std::uint64_t>(v==0.?0.:v);
        mix(static_cast<std::uint32_t>(bits));
        mix(static_cast<std::uint32_t>(bits>>32u));
    };
    const auto vec=[&](lab::Vec3 v) {scalar(v.x);scalar(v.y);scalar(v.z);};
    mix(static_cast<std::uint32_t>(node.relative.size()));
    mix(static_cast<std::uint32_t>(node.faces.size()));
    for(const auto v:node.relative) vec(v);
    for(const auto& f:node.faces) {
        for(auto index:f.indices) mix(index);
        mix(f.opaque?1u:0u);vec(f.normal);
    }
    // The slot uses the low byte. Many exactly representable positions
    // and normals vary only in higher mantissa/exponent bits. Fold those
    // bits down with reversible operations; full equality still gates hits.
    h^=h>>16u;
    h*=0x7feb352du;
    return h^(h>>15u);
}
class SelfCache {
    struct Entry {
        std::uint32_t key=0;
        std::vector<lab::Vec3> relative;
        std::vector<Face> faces;
        std::vector<std::uint8_t> taps;
        std::size_t bytes() const noexcept {
            return relative.capacity()*sizeof(lab::Vec3)+faces.capacity()*sizeof(Face)+
                   taps.capacity()*sizeof(std::uint8_t);
        }
    };
public:
    const std::vector<std::uint8_t>* find(std::uint32_t key,const Node& node) const noexcept {
        const auto& e=entries_[key%self_cache_slots];
        if(e.key!=key||e.taps.empty()||e.relative.size()!=node.relative.size()||
           e.faces.size()!=node.faces.size()||e.taps.size()!=node.faces.size()) return nullptr;
        for(std::size_t i=0;i<e.relative.size();++i)
            if(!equal_vec(e.relative[i],node.relative[i])) return nullptr;
        for(std::size_t i=0;i<e.faces.size();++i)
            if(!equal_face(e.faces[i],node.faces[i])) return nullptr;
        return &e.taps;
    }
    bool store(std::uint32_t key,const Node& node) noexcept {
        if(node.relative.empty()||node.relative.size()>4096u||node.faces.empty()||
           node.faces.size()>face_cap||node.self_taps.size()!=node.faces.size()) return false;
        const auto bytes=node.relative.size()*sizeof(lab::Vec3)+node.faces.size()*sizeof(Face)+
            node.self_taps.size()*sizeof(std::uint8_t);
        if(bytes>self_cache_entry_cap) return false;
        for(auto tap:node.self_taps) if(tap>fully_lit_taps) return false;
        try {
            Entry next;next.key=key;next.relative=node.relative;
            next.faces=node.faces;next.taps=node.self_taps;
            if(next.bytes()>self_cache_entry_cap) return false;
            entries_[key%self_cache_slots]=std::move(next);return true;
        } catch(...) {return false;}
    }
    std::size_t payload_bytes() const noexcept {
        std::size_t total=0;for(const auto& e:entries_) total+=e.bytes();return total;
    }
private:
    std::array<Entry,self_cache_slots> entries_{};
};
inline SelfCache& self_cache() {
    static thread_local SelfCache cache;
    return cache;
}

inline bool fit(std::span<const lab::Triangle> triangles,unsigned side,double downstream,lab::Volume& volume) noexcept {
    if(triangles.empty()||triangles.size()>lab::max_triangles||side<32u||
       !std::isfinite(downstream)||downstream<0||downstream>200.) return false;
    const auto origin=triangles.front()[0];
    const auto f=lab::unit(mesh::ray),r=lab::unit(lab::cross(f,{0,0,1})),u=lab::unit(lab::cross(r,f));
    double min_x=0,max_x=0,min_y=0,max_y=0,min_z=0,max_z=0;
    for(const auto& tri:triangles) for(const auto v:tri) {
        if(!lab::bounded(v)) return false;
        const auto d=v-origin;
        const auto x=lab::dot(d,r),y=lab::dot(d,u),z=lab::dot(d,f);
        min_x=std::min(min_x,x);max_x=std::max(max_x,x);
        min_y=std::min(min_y,y);max_y=std::max(max_y,y);
        min_z=std::min(min_z,z);max_z=std::max(max_z,z);
    }
    // Fit both dimensions independently, with 4 texels of PCF margin.
    const auto hx=std::max(.05,(max_x-min_x)*.5)/(1.0-8.0/side);
    const auto hy=std::max(.05,(max_y-min_y)*.5)/(1.0-8.0/side);
    if(hx>256.||hy>256.||max_z-min_z>512.) return false;
    const auto centre=origin+r*((min_x+max_x)*.5)+u*((min_y+max_y)*.5)+f*((min_z+max_z)*.5);
    const auto half_z=(max_z-min_z)*.5;
    volume={centre,mesh::ray,hx,hy,-half_z-.10,half_z+.10+downstream};
    return true;
}
struct StaticMap {
    std::vector<lab::Triangle> triangles;
    lab::DepthMap depth;
};
class StaticCache {
public:
    std::shared_ptr<const StaticMap> prepare(std::span<const lab::Triangle> triangles,Budget& budget) noexcept {
        if(triangles.empty()||triangles.size()>static_cap) return {};
        if(last_&&mesh::same_triangles(last_->triangles,triangles)) {
            ++budget.static_hits;return last_;
        }
        try {
            lab::Volume volume;
            if(!fit(triangles,static_side,100.,volume)) return {};
            auto next=std::make_shared<StaticMap>();
            const auto result=next->depth.rebuild(volume,triangles,{static_side,static_visit_cap});
            budget.static_visits=result.stats.texel_visits;
            if(result.status!=lab::Status::ok) return {};
            next->triangles.assign(triangles.begin(),triangles.end());
            last_=next;return next;
        } catch(...) {return {};}
    }
private:
    std::shared_ptr<const StaticMap> last_;
};
inline StaticCache& static_cache() {
    static thread_local StaticCache cache;
    return cache;
}
class Frame {
public:
    Budget budget{};
    Node node;
    std::vector<lab::Triangle> static_triangles;
    std::shared_ptr<const StaticMap> structures;
    bool static_complete=true;
    void append_static(const mesh::Caster& caster) noexcept {
        if(!static_complete||!caster.complete||caster.triangles.empty()) return;
        if(caster.triangles.size()>static_cap-static_triangles.size()) {
            // Do not mistake a truncated static set for a complete one.
            static_complete=false;return;
        }
        try {static_triangles.insert(static_triangles.end(),caster.triangles.begin(),caster.triangles.end());}
        catch(...) {static_complete=false;}
    }
    void prepare_static() noexcept {
        structures=static_complete?static_cache().prepare(static_triangles,budget):nullptr;
    }
};

// Prepare the actual selected posed node once. Both the colour path
// and the sampled shared-scene audit consume these same validated inputs.
inline bool prepare_node(Node& node) {
    if(node.points.empty()||node.points.size()>4096u||node.faces.empty()||
       node.faces.size()>face_cap) return false;
    node.factors.assign(node.faces.size(),std::uint8_t{255});node.casters.clear();
    node.relative.resize(node.points.size());
    const auto origin=node.points.front();
    for(std::size_t i=0;i<node.points.size();++i) {
        if(!lab::bounded(node.points[i])) return false;
        node.relative[i]=node.points[i]-origin;
        if(!lab::bounded(node.relative[i])) return false;
    }
    node.probes.assign(node.faces.size(),ReceiverProbe{});
    node.casters.reserve(node.faces.size());
    const auto light=lab::unit(mesh::ray)*-1.;
    for(std::size_t i=0;i<node.faces.size();++i) {
        const auto& f=node.faces[i];
        for(auto index:f.indices) if(index>=node.points.size()) return false;
        if(!f.opaque) continue;
        const auto a=node.relative[f.indices[0]],b=node.relative[f.indices[1]],c=node.relative[f.indices[2]];
        node.casters.push_back({a,b,c});
        if(!lab::bounded(f.normal)) continue;
        const auto native_normal=lab::unit(f.normal);
        auto n=lab::unit(lab::cross(b-a,c-a));
        const auto alignment=lab::dot(n,native_normal);
        if(std::abs(alignment)<.75) continue;
        if(alignment<0) n=n*-1.;
        if(lab::dot(n,light)<.25) continue;
        const auto world=(node.points[f.indices[0]]+node.points[f.indices[1]]+
                          node.points[f.indices[2]])*(1./3.);
        node.probes[i]={(a+b+c)*(1./3.),world,n,true};
    }
    return !node.casters.empty();
}
// Owned by one visibility pass. Storage scales to the largest admitted
// node during that pass and is released when the pass ends.
struct AmbientCreaseWorkspace {
    struct Plane {lab::Vec3 normal{};double area=0.;};
    struct Edge {unsigned key,face,opposite;};
    std::vector<Plane> planes;
    std::vector<Edge> edges;
};

// Only connectivity survives a draw. Poses, opacity, normals and the
// resulting mask are always read or rebuilt from the current node. Every
// index triple must match, even for transparent and degenerate faces.
// At most 32 entries, each with 4096 triples and 6144 shared pairs.
struct CreaseTopology {
    struct Pair {std::uint16_t low,a,b,opposite_a,opposite_b;};
    using Triple=std::array<unsigned,3>;
    std::vector<Triple> indices;
    std::vector<Pair> pairs;
    bool matches(const Node& node) const noexcept {
        if(indices.size()!=node.faces.size()) return false;
        for(std::size_t i=0;i<indices.size();++i)
            if(indices[i]!=node.faces[i].indices) return false;
        return true;
    }
    void rebuild(const Node& node,std::vector<AmbientCreaseWorkspace::Edge>& edges) {
        // Publish only after all fallible work. Native pointers never escape.
        CreaseTopology next;
        next.indices.reserve(node.faces.size());
        next.pairs.reserve(node.faces.size()*3u/2u);
        edges.reserve(node.faces.size()*3u);
        for(unsigned i=0;i<node.faces.size();++i) {
            const auto& ids=node.faces[i].indices;
            next.indices.push_back(ids);
            for(unsigned k=0;k<3;++k) {
                const auto a=ids[k],b=ids[(k+1)%3];
                edges.push_back({std::min(a,b)*4096u+std::max(a,b),i,ids[(k+2)%3]});
            }
        }
        std::sort(edges.begin(),edges.end(),[](const auto& a,const auto& b){return a.key<b.key;});
        for(std::size_t first=0;first<edges.size();) {
            const auto& a=edges[first];
            auto end=first+1;
            while(end<edges.size()&&edges[end].key==a.key) ++end;
            if(end-first==2) {
                const auto& b=edges[first+1];
                if(a.face!=b.face)
                    next.pairs.push_back({static_cast<std::uint16_t>(a.key/4096u),
                        static_cast<std::uint16_t>(a.face),static_cast<std::uint16_t>(b.face),
                        static_cast<std::uint16_t>(a.opposite),static_cast<std::uint16_t>(b.opposite)});
            }
            first=end;
        }
        *this=std::move(next);
    }
};
inline CreaseTopology& crease_topology(const Node& node) {
    static thread_local std::array<CreaseTopology,32> slots;
    auto h=static_cast<unsigned>(node.faces.size());
    for(const auto i:node.faces[h/2].indices) h=(h^i)*16777619u;
    return slots[(h^(h>>16u))%slots.size()];
}

// Estimate near-field ambient loss where two opaque surfaces fold toward
// one another. Only genuine shared mesh indices count as a joint. Group all
// edge occurrences, including ineligible faces, so a nonmanifold seam cannot
// accidentally become a pair. Mobility, light direction and draw order do
// not enter the calculation for an admitted node.
inline bool ambient_crease_mask(const Node& node,unsigned strength,Budget& budget,
                                AmbientCreaseWorkspace& work,std::vector<std::uint8_t>& output) noexcept {
    output.clear();
    auto& planes=work.planes;
    auto& edges=work.edges;
    planes.clear();
    edges.clear();
    const auto count=node.faces.size();
    if(!strength||strength>ao_max_strength||count<2||count>face_cap||
       budget.ao_faces>ao_pass_face_cap||count>ao_pass_face_cap-budget.ao_faces||
       node.relative.empty()||node.relative.size()>4096u) return false;
    budget.ao_faces+=static_cast<unsigned>(count);
    try {
        // resize from size zero value-initializes every plane, including
        // slots this node will skip for transparent/degenerate faces.
        planes.resize(count);
        for(unsigned i=0;i<count;++i) {
            const auto& face=node.faces[i];
            const auto& ids=face.indices;
            for(auto v:ids) if(v>=node.relative.size()) return false;
            if(!face.opaque||!lab::bounded(face.normal)) continue;
            const auto a=node.relative[ids[0]],b=node.relative[ids[1]],c=node.relative[ids[2]];
            if(!lab::bounded(a)||!lab::bounded(b)||!lab::bounded(c)) return false;
            const auto cross=lab::cross(b-a,c-a);
            const double area=std::sqrt(lab::dot(cross,cross));
            if(area<=1.e-10) continue;
            const auto normal=cross*(1./area);
            const double alignment=lab::dot(normal,lab::unit(face.normal));
            if(std::abs(alignment)>=.75) planes[i]={alignment>0.?normal:normal*-1.,area};
        }
        auto& topology=crease_topology(node);
        if(!topology.matches(node)) topology.rebuild(node,edges);
        output.assign(count,std::uint8_t{255});
        unsigned shaded=0;
        for(const auto& pair:topology.pairs) {
            const auto& pa=planes[pair.a];const auto& pb=planes[pair.b];
            const auto base=node.relative[pair.low];
            if(pa.area>0.&&pb.area>0.&&
               lab::dot(pa.normal,node.relative[pair.opposite_b]-base)>0.&&
               lab::dot(pb.normal,node.relative[pair.opposite_a]-base)>0.) {
                const double bend=std::clamp(1.-lab::dot(pa.normal,pb.normal),0.,1.);
                const auto assign=[&](unsigned index,double coverage) {
                    const double loss=.01*strength*bend*std::min(1.,coverage);
                    const auto value=static_cast<std::uint8_t>(std::lround(255.*(1.-loss)));
                    if(value<output[index]) {
                        if(output[index]==255u) ++shaded;
                        output[index]=value;
                    }
                };
                assign(pair.a,pb.area/pa.area);
                assign(pair.b,pa.area/pb.area);
            }
        }
        if(shaded) {budget.ao_shaded_faces+=shaded;return true;}
    } catch(...) {} // Preserve the independently prepared native shadow mask.
    output.clear();
    return false;
}
// Copy only geometry and an evenly distributed subset of opaque,
// light-facing face centroids. A node without receiver probes can still
// cast a shadow. Root ordinals are assigned by the current visibility loop.
inline bool append_shared(lab::shared_scene::Scene& scene,unsigned root,const Node& node) noexcept {
    namespace ss=lab::shared_scene;
    if(!scene.room()) {scene.omit();return false;}
    try {
        std::vector<lab::Triangle> world;
        world.reserve(node.casters.size());
        for(const auto& f:node.faces) if(f.opaque) {
            if(f.indices[0]>=node.points.size()||f.indices[1]>=node.points.size()||
               f.indices[2]>=node.points.size()) {scene.omit();return false;}
            world.push_back({node.points[f.indices[0]],node.points[f.indices[1]],node.points[f.indices[2]]});
        }
        if(world.empty()) return false;
        unsigned available=0;
        for(const auto& probe:node.probes) if(probe.valid) ++available;
        const unsigned target=scene.full_receivers()?available:std::min(ss::probes_per_node,available);
        std::vector<ss::Receiver> receivers;receivers.reserve(target);
        unsigned ordinal=0,selected=0;
        for(std::size_t i=0;i<node.probes.size()&&selected<target;++i) {
            const auto& probe=node.probes[i];
            if(!probe.valid) continue;
            const auto wanted=((2u*selected+1u)*available)/(2u*target);
            if(ordinal++!=wanted) continue;
            receivers.push_back({static_cast<unsigned>(i),{probe.world,probe.normal,true}});
            ++selected;
        }
        return scene.append(root,world,receivers,static_cast<unsigned>(node.faces.size()));
    } catch(...) {scene.omit();return false;}
}
// Visible shared-occlusion pilot. The only available safe receiver
// boundary is the synchronous native RenderNode call. Include only
// earlier acquired opaque nodes from THIS visibility pass, and never
// replay pose callbacks or patch driver buffers that may have flushed.
// This is intentionally a partial, draw-order-dependent result.
namespace prefix {
namespace ss=lab::shared_scene;
inline constexpr unsigned map_cap=48,triangle_cap=65536,layer_triangle_cap=4096;
inline constexpr std::uint64_t visit_cap=1024u*1024u,layer_visit_cap=256u*1024u,check_cap=262144u;
inline constexpr lab::Filter filter{1,.035};

// Lazy, per-caster hierarchy of exact light-space triangle bounds.
// No quantization or approximate culling. Build only for an overlapping
// source that is large enough to benefit. Leaves and branches use the
// existing shared bounds-check allowance. Reorder accepted indices back
// to their original order before rasterization.
struct Query {
    double x0=0,x1=0,y0=0,y1=0,z1=0;
    bool overlaps(const ss::Bounds& b) const noexcept {
        return b.overlaps(x0,x1,y0,y1,z1);
    }
};
class TriangleIndex {
    struct Branch {
        ss::Bounds bounds;
        unsigned begin=0,end=0,left=0,right=0;
    };
public:
    bool collect(std::span<const ss::Bounds> bounds,const Query& query,unsigned room,
                 Budget& budget,std::vector<unsigned>& out,bool use_index=true) {
        out.clear();
        if(bounds.empty()||bounds.size()>layer_triangle_cap) return false;
        if(use_index&&bounds.size()>32u&&!attempted_) {
            attempted_=true;
            try {
                order_.resize(bounds.size());
                for(unsigned i=0;i<static_cast<unsigned>(bounds.size());++i) order_[i]=i;
                branches_.reserve(bounds.size());
                build(bounds,0,static_cast<unsigned>(bounds.size()));
                ++budget.prefix_index_builds;
                budget.prefix_index_triangles+=static_cast<unsigned>(bounds.size());
            } catch(...) {
                // Allocation failure does not invalidate the source.
                order_.clear();branches_.clear();
            }
        }
        bool complete=true;
        if(use_index&&!branches_.empty()&&order_.size()==bounds.size()) {
            ++budget.prefix_index_queries;
            complete=scan(0,bounds,query,room,budget,out);
            if(complete) restore_order(out,static_cast<unsigned>(bounds.size()));
        } else {
            for(unsigned i=0;i<static_cast<unsigned>(bounds.size());++i) {
                if(!leaf(i,bounds,query,room,budget,out)) {complete=false;break;}
            }
        }
        if(!complete) out.clear();
        return complete;
    }
private:
    // Each leaf is visited at most once. Recover native face order
    // without a comparison sort on dense overlaps (up to 4096 ids).
    static void restore_order(std::vector<unsigned>& out,unsigned count) noexcept {
        if(out.size()==count) {
            for(unsigned i=0;i<count;++i) out[i]=i;
        } else if(out.size()>=96u) {
            std::array<std::uint32_t,(layer_triangle_cap+31u)/32u> bits{};
            for(auto id:out) bits[id/32u]|=1u<<(id%32u);
            unsigned pos=0;
            for(unsigned i=0;i<(count+31u)/32u;++i) {
                for(auto mask=bits[i];mask;mask&=mask-1u)
                    out[pos++]=32u*i+static_cast<unsigned>(std::countr_zero(mask));
            }
        } else if(out.size()>1u) std::sort(out.begin(),out.end());
    }
    static double axis_value(lab::Vec3 p,unsigned axis) noexcept {
        return axis==0u?p.x:(axis==1u?p.y:p.z);
    }
    unsigned build(std::span<const ss::Bounds> bounds,unsigned begin,unsigned end) {
        Branch branch;branch.begin=begin;branch.end=end;
        for(unsigned i=begin;i<end;++i) {
            const auto& b=bounds[order_[i]];
            branch.bounds.add(b.lo);branch.bounds.add(b.hi);
        }
        const auto id=static_cast<unsigned>(branches_.size());
        branches_.push_back(branch);
        if(end-begin<=8u) return id;
        const auto extent=branch.bounds.hi-branch.bounds.lo;
        unsigned axis=extent.y>extent.x?1u:0u;
        if(extent.z>axis_value(extent,axis)) axis=2u;
        const unsigned mid=begin+(end-begin)/2u;
        const auto first=order_.begin();
        std::nth_element(first+static_cast<std::ptrdiff_t>(begin),
            first+static_cast<std::ptrdiff_t>(mid),first+static_cast<std::ptrdiff_t>(end),
            [&](unsigned a,unsigned b) {
                const auto& ba=bounds[a];const auto& bb=bounds[b];
                const auto x=axis_value(ba.lo,axis)+axis_value(ba.hi,axis);
                const auto y=axis_value(bb.lo,axis)+axis_value(bb.hi,axis);
                return x<y||(x==y&&a<b);
            });
        const auto left=build(bounds,begin,mid),right=build(bounds,mid,end);
        branches_[id].left=left;branches_[id].right=right;
        return id;
    }
    static bool charge(Budget& budget) noexcept {
        if(budget.prefix_checks>=check_cap) return false;
        ++budget.prefix_checks;return true;
    }
    static bool leaf(unsigned index,std::span<const ss::Bounds> bounds,const Query& query,
                     unsigned room,Budget& budget,std::vector<unsigned>& out) {
        if(!charge(budget)) return false;
        ++budget.prefix_leaf_checks;
        if(!query.overlaps(bounds[index])) return true;
        if(out.size()>=room) return false;
        out.push_back(index);return true;
    }
    bool scan(unsigned id,std::span<const ss::Bounds> bounds,const Query& query,unsigned room,
              Budget& budget,std::vector<unsigned>& out) const {
        if(!charge(budget)) return false;
        const auto& branch=branches_[id];
        if(!query.overlaps(branch.bounds)) {
            budget.prefix_pruned+=branch.end-branch.begin;return true;
        }
        if(branch.left) return scan(branch.left,bounds,query,room,budget,out)&&
                               scan(branch.right,bounds,query,room,budget,out);
        for(unsigned i=branch.begin;i<branch.end;++i)
            if(!leaf(order_[i],bounds,query,room,budget,out)) return false;
        return true;
    }
    bool attempted_=false;
    std::vector<unsigned> order_;
    std::vector<Branch> branches_;
};
inline bool work_room(const Budget& budget) noexcept {
    return budget.prefix_maps<map_cap&&budget.prefix_visits<visit_cap&&budget.prefix_checks<check_cap;
}
class Scene {
    struct Entry {
        unsigned root=0;
        ss::Bounds bounds;
        std::vector<lab::Triangle> triangles;
        std::vector<ss::Bounds> bounds_per_triangle;
        TriangleIndex index;
    };
public:
    Scene() noexcept {ready_=basis_.configure(mesh::ray);}
    bool append(unsigned root,const Node& node,Budget& budget) noexcept {
        if(!ready_||!root||!work_room(budget)||node.casters.empty()||entries_.size()>=node_cap||
           node.casters.size()>triangle_cap-triangles_||node.faces.size()>face_cap) return false;
        try {
            // Reuse projected points within this node only. Validate on
            // first opaque reference so unused vertices never reject a node.
            if(node.points.size()>4096u) return false;
            projected_.resize(node.points.size());
            valid_.assign(node.points.size(),std::uint8_t{0});
            Entry entry;entry.root=root;
            entry.triangles.reserve(node.casters.size());
            entry.bounds_per_triangle.reserve(node.casters.size());
            for(const auto& face:node.faces) {
                if(!face.opaque) continue;
                if(face.indices[0]>=node.points.size()||face.indices[1]>=node.points.size()||
                   face.indices[2]>=node.points.size()) return false;
                const lab::Triangle tri{node.points[face.indices[0]],node.points[face.indices[1]],node.points[face.indices[2]]};
                ss::Bounds bounds;
                for(const auto index:face.indices) {
                    if(!valid_[index]) {
                        const auto v=node.points[index];
                        if(!lab::bounded(v)) return false;
                        projected_[index]=basis_.project(v);
                        entry.bounds.add(projected_[index]);
                        valid_[index]=1;
                    }
                    bounds.add(projected_[index]);
                }
                entry.triangles.push_back(tri);entry.bounds_per_triangle.push_back(bounds);
            }
            if(entry.triangles.size()!=node.casters.size()) return false;
            const auto count=static_cast<unsigned>(entry.triangles.size());
            entries_.push_back(std::move(entry));
            triangles_+=count;++budget.prefix_nodes;budget.prefix_triangles+=count;
            return true;
        } catch(...) {return false;}
    }
    bool shade(unsigned root,Node& node,int strength,Budget& budget,bool use_index=true) noexcept {
        if(!ready_||!root||entries_.empty()||strength<=0||strength>max_strength||
           node.faces.empty()||node.faces.size()>face_cap||node.probes.size()!=node.faces.size()||
           node.factors.size()!=node.faces.size()||budget.prefix_maps>=map_cap||
           budget.prefix_visits>=visit_cap||budget.prefix_checks>=check_cap) return false;
        ss::Bounds probes;
        for(const auto& probe:node.probes) if(probe.valid) {
            if(!lab::bounded(probe.world)||!lab::bounded(probe.normal)) return false;
            probes.add(basis_.project(probe.world));
        }
        if(!probes.valid) return false;
        const double x=(probes.lo.x+probes.hi.x)*.5,y=(probes.lo.y+probes.hi.y)*.5;
        const double guard=1.0/(1.0-8.0/self_side);
        const double hx=std::max(.125,(probes.hi.x-probes.lo.x)*.5)*guard;
        const double hy=std::max(.125,(probes.hi.y-probes.lo.y)*.5)*guard;
        if(hx>256.||hy>256.) return false;
        const double margin=std::max(.10,16.0*std::max(hx,hy)/self_side);
        // Keep the base factors intact if a group cannot be built. An
        // earlier successful group remains usable, never multiplied.
        bool changed=false;
        for(bool sibling:{true,false}) {
            if(budget.prefix_maps>=map_cap||budget.prefix_visits>=visit_cap||
               budget.prefix_checks>=check_cap) break;
            try {
                auto& selected=selected_;selected.clear();
                double lo=probes.lo.z,hi=probes.hi.z;
                bool exceeded=false;
                const Query query{x-hx,x+hx,y-hy,y+hy,probes.hi.z+margin};
                auto& indices=indices_;
                for(auto& entry:entries_) {
                    if(budget.prefix_checks>=check_cap) {exceeded=true;break;}
                    ++budget.prefix_checks;
                    if((entry.root==root)!=sibling||!query.overlaps(entry.bounds)) continue;
                    const auto room=layer_triangle_cap-static_cast<unsigned>(selected.size());
                    if(!entry.index.collect(entry.bounds_per_triangle,query,room,budget,indices,use_index)) {
                        exceeded=true;break;
                    }
                    for(auto t:indices) {
                        const auto& bounds=entry.bounds_per_triangle[t];
                        selected.push_back(entry.triangles[t]);
                        lo=std::min(lo,bounds.lo.z);hi=std::max(hi,bounds.hi.z);
                    }
                }
                if(exceeded) {++budget.prefix_rejected;continue;}
                if(selected.empty()) continue;
                if(hi-lo+2.*margin>512.) {++budget.prefix_rejected;continue;}
                const double z=(lo+hi)*.5;
                const lab::Volume volume{basis_.world({x,y,z}),mesh::ray,hx,hy,lo-z-margin,hi-z+margin};
                const auto allowed=std::min(layer_visit_cap,visit_cap-budget.prefix_visits);
                lab::DepthMap map;++budget.prefix_maps;
                const auto result=map.rebuild(volume,selected,{self_side,allowed});
                budget.prefix_visits+=result.stats.texel_visits;
                if(result.status!=lab::Status::ok) {
                    budget.prefix_visits+=allowed-result.stats.texel_visits;
                    ++budget.prefix_rejected;continue;
                }
                for(std::size_t i=0;i<node.probes.size();++i) {
                    const auto& probe=node.probes[i];
                    if(!probe.valid) continue;
                    const auto v=map.visibility_on_plane(probe.world,probe.normal,filter);
                    if(!v.inside||v.lit_fraction>=1.) continue;
                    if(sibling) ++budget.prefix_sibling_faces;
                    else ++budget.prefix_other_faces;
                    const auto factor=static_cast<std::uint8_t>(std::lround(255.*(1.-strength*.01*(1.-v.lit_fraction))));
                    if(factor>=node.factors[i]) continue;
                    if(node.factors[i]==255u) ++budget.prefix_new_dark_faces;
                    node.factors[i]=factor;++budget.prefix_changed_faces;changed=true;
                }
            } catch(...) {++budget.prefix_rejected;}
        }
        return changed;
    }
private:
    ss::Basis basis_{};
    bool ready_=false;
    std::vector<Entry> entries_;
    // Scratch capacity lives for one visibility pass. No pointers or
    // world-space results are shared between separate scenes.
    std::vector<lab::Vec3> projected_;
    std::vector<std::uint8_t> valid_;
    std::vector<lab::Triangle> selected_;
    std::vector<unsigned> indices_;
    unsigned triangles_=0;
};
} // namespace prefix

// GPU cache fill for nodes that exceeded the current CPU self raster
// allowance. No delayed draw and no previous-frame world occlusion:
// only exact relative geometry, topology, opacity and normals are cached.
inline constexpr unsigned warm_job_cap=64;
inline constexpr std::size_t warm_face_cap=16384;
inline constexpr std::uint64_t warm_visit_cap=4u*1024u*1024u;
inline constexpr lab::Filter warm_filter{1,.035};
class SelfWarmQueue {
    struct Job {
        Node node;
        std::uint32_t key=0;
        lab::Volume volume{};
        std::vector<lab::batch::Probe> probes;
        std::vector<unsigned> indices;
    };
public:
    struct Work {
        lab::batch::Prepared packed;
        std::vector<unsigned> jobs;
    };
    bool push(const Node& node,std::uint32_t key) noexcept {
        if(jobs_.size()>=warm_job_cap||node.casters.size()<2u||
           node.casters.size()>warm_face_cap-triangles_||
           node.faces.empty()||node.faces.size()>warm_face_cap-faces_||
           node.relative.empty()||node.relative.size()>warm_face_cap-vertices_||
           node.probes.size()!=node.faces.size()) return false;
        for(const auto& job:jobs_) {
            if(job.key!=key||job.node.relative.size()!=node.relative.size()||
               job.node.faces.size()!=node.faces.size()) continue;
            bool same=true;
            for(std::size_t i=0;i<node.relative.size()&&same;++i)
                same=equal_vec(job.node.relative[i],node.relative[i]);
            for(std::size_t i=0;i<node.faces.size()&&same;++i)
                same=equal_face(job.node.faces[i],node.faces[i]);
            if(same) return false;
        }
        try {
            Job job;job.key=key;
            if(!fit(node.casters,self_side,0.,job.volume)) return false;
            for(std::size_t i=0;i<node.probes.size();++i) if(node.probes[i].valid) {
                job.probes.push_back({node.probes[i].relative,node.probes[i].normal,true});
                job.indices.push_back(static_cast<unsigned>(i));
            }
            if(job.probes.empty()) return false;
            job.node.relative=node.relative;job.node.faces=node.faces;job.node.casters=node.casters;
            jobs_.push_back(std::move(job));
            triangles_+=node.casters.size();faces_+=node.faces.size();vertices_+=node.relative.size();
            return true;
        } catch(...) {return false;}
    }
    std::size_t size() const noexcept {return jobs_.size();}
    bool pack(Work& output) const {
        namespace batch=lab::batch;
        Work next;next.packed.side=self_side;
        for(std::size_t i=0;i<jobs_.size();++i) {
            if(next.packed.visits>=warm_visit_cap) break;
            const auto& job=jobs_[i];batch::Prepared single;
            const std::array<batch::ItemView,1> view{{{job.volume,job.node.casters,job.probes}}};
            if(!batch::prepare_views(view,self_side,warm_filter,warm_visit_cap-next.packed.visits,
                                    single,mesh::root_visit_cap)) continue;
            const auto layer=static_cast<unsigned>(next.jobs.size());
            for(auto& vertex:single.vertices) vertex.layer=layer;
            for(auto& probe:single.probes) probe.layer=static_cast<float>(layer);
            next.packed.vertices.insert(next.packed.vertices.end(),single.vertices.begin(),single.vertices.end());
            next.packed.probes.insert(next.packed.probes.end(),single.probes.begin(),single.probes.end());
            next.packed.visits+=single.visits;
            next.jobs.push_back(static_cast<unsigned>(i));
        }
        next.packed.layers=static_cast<unsigned>(next.jobs.size());
        next.packed.bytes=static_cast<std::uint64_t>(self_side)*self_side*next.packed.layers*sizeof(float);
        if(next.jobs.empty()) return false;
        output=std::move(next);return true;
    }
    // Validate the entire readback before publishing any cache entry.
    // The CPU and GPU use the same nine-tap contract, not arbitrary
    // colour factors. An out-of-volume or invalid probe rejects the batch.
    bool publish(const Work& work,std::span<const lab::batch::Result> results,
                 SelfCache& cache,Budget& budget) {
        if(results.size()!=work.packed.probes.size()||work.jobs.size()!=work.packed.layers) return false;
        std::array<bool,warm_job_cap> seen{};
        std::size_t offset=0;
        std::vector<std::vector<std::uint8_t>> taps;
        taps.reserve(work.jobs.size());
        for(auto index:work.jobs) {
            if(index>=jobs_.size()||seen[index]) return false;
            seen[index]=true;
            const auto& job=jobs_[index];
            if(job.indices.size()!=job.probes.size()||job.indices.size()>results.size()-offset) return false;
            std::vector<std::uint8_t> counts(job.node.faces.size(),fully_lit_taps);
            for(auto face:job.indices) {
                const auto r=results[offset++];
                if(face>=counts.size()||r.inside!=1.f||!std::isfinite(r.lit)||r.lit<0.f||r.lit>1.f) return false;
                const double scaled=static_cast<double>(r.lit)*fully_lit_taps;
                const auto rounded=std::lround(scaled);
                if(std::abs(scaled-static_cast<double>(rounded))>1.e-4) return false;
                counts[face]=static_cast<std::uint8_t>(rounded);
            }
            taps.push_back(std::move(counts));
        }
        if(offset!=results.size()) return false;
        budget.warm_jobs+=static_cast<unsigned>(work.jobs.size());budget.warm_visits+=work.packed.visits;
        for(std::size_t i=0;i<work.jobs.size();++i) {
            auto& job=jobs_[work.jobs[i]];
            if(cache.find(job.key,job.node)) continue;
            job.node.self_taps=std::move(taps[i]);
            if(cache.store(job.key,job.node)) ++budget.warm_cached;
        }
        return true;
    }
private:
    std::vector<Job> jobs_;
    std::size_t triangles_=0,faces_=0,vertices_=0;
};
// Relative self geometry remains independent of translation. Static
// receiver samples use the current absolute position and current map.
inline bool shade_prepared(Node& node,const lab::DepthMap* structures,int strength,Budget& budget,
                           SelfCache* cache=nullptr,SelfWarmQueue* warm=nullptr) {
    if(strength<=0||strength>max_strength||node.casters.empty()||
       !std::any_of(node.probes.begin(),node.probes.end(),[](const ReceiverProbe& p){return p.valid;})) return false;
    const std::vector<std::uint8_t>* taps=nullptr;
    std::uint32_t key=0;
    if(node.casters.size()>1u) {
        if(cache) {
            key=self_key(node);taps=cache->find(key,node);
            if(taps) ++budget.self_cache_hits;
            else ++budget.self_cache_misses;
        }
        if(!taps&&budget.self_visits<self_visit_cap) {
            lab::Volume volume;
            if(fit(node.casters,self_side,0.,volume)) {
                lab::DepthMap self;
                const auto allowed=self_visit_cap-budget.self_visits;
                ++budget.self_rasters;
                const auto result=self.rebuild(volume,node.casters,{self_side,allowed});
                budget.self_visits+=result.stats.texel_visits;
                if(result.status==lab::Status::ok) {
                    node.self_taps.assign(node.faces.size(),fully_lit_taps);
                    for(std::size_t i=0;i<node.probes.size();++i) {
                        const auto& probe=node.probes[i];
                        if(!probe.valid) continue;
                        const auto v=self.visibility_on_plane(probe.relative,probe.normal,{1,.035});
                        if(v.inside) node.self_taps[i]=static_cast<std::uint8_t>(
                            std::lround(fully_lit_taps*v.lit_fraction));
                    }
                    taps=&node.self_taps;
                    if(cache) cache->store(key,node);
                } else budget.self_visits=self_visit_cap;
            }
        }
    }
    if(!taps&&cache&&warm&&budget.self_visits>=self_visit_cap&&warm->push(node,key)) ++budget.warm_queued;
    const bool static_ready=structures&&structures->ready();
    if(!taps&&!static_ready) return false;
    unsigned shaded=0;
    for(std::size_t i=0;i<node.probes.size();++i) {
        const auto& probe=node.probes[i];
        if(!probe.valid) continue;
        double lit=1.;
        if(taps&&(*taps)[i]<fully_lit_taps) {
            lit=static_cast<double>((*taps)[i])/fully_lit_taps;++budget.self_faces;
        }
        if(static_ready) {
            const auto v=structures->visibility_on_plane(probe.world,probe.normal,{1,.06});
            if(v.inside&&v.lit_fraction<1.) {lit=std::min(lit,v.lit_fraction);++budget.static_faces;}
        }
        if(lit==1.) {node.factors[i]=255u;continue;}
        const auto factor=static_cast<unsigned>(std::lround(255.*(1.-strength*.01*(1.-lit))));
        node.factors[i]=static_cast<std::uint8_t>(std::min(255u,factor));
        if(node.factors[i]<255u) ++shaded;
    }
    if(shaded) {++budget.masked_nodes;budget.masked_faces+=shaded;}
    return shaded!=0;
}
inline bool shade(Node& node,const lab::DepthMap* structures,int strength,Budget& budget,
                  SelfCache* cache=nullptr) {
    return strength>0&&strength<=max_strength&&prepare_node(node)&&
           shade_prepared(node,structures,strength,budget,cache);
}
} // namespace fw031::model_shadow
