#pragma once
// Owned same-pass opaque geometry and receiver-to-caster planning.
// No native addresses, game state, device API or previous-frame data.
#include "fw_shadow_batch.h"
#include <atomic>

namespace fw031::shadow_lab::shared_scene {
namespace batch=fw031::shadow_lab::batch;
inline constexpr unsigned node_cap=256,node_face_cap=4096,probes_per_node=16;
inline constexpr std::size_t scene_probe_cap=node_cap*probes_per_node;
inline constexpr unsigned map_side=128;
inline constexpr Filter filter{1,.035};
enum class Source : unsigned { sibling=0,other_root=1 };
struct Receiver {
    unsigned face=0;
    batch::Probe probe{};
};
struct Node {
    unsigned root=0,face_count=0;
    std::vector<Triangle> triangles;
    std::vector<Receiver> receivers;
};
inline std::uint64_t next_scene_serial() noexcept {
    static std::atomic<std::uint64_t> next{1};
    return next.fetch_add(1,std::memory_order_relaxed);
}
class Scene {
public:
    explicit Scene(bool full_receivers=false) noexcept:full_receivers_(full_receivers) {}
    Scene(const Scene&)=delete;
    Scene& operator=(const Scene&)=delete;
    bool append(unsigned root,std::span<const Triangle> triangles,
                std::span<const Receiver> receivers,unsigned face_count=0) noexcept {
        if(!face_count) {
            face_count=static_cast<unsigned>(std::min(triangles.size(),static_cast<std::size_t>(node_face_cap)));
            if(!receivers.empty()&&receivers.back().face<node_face_cap)
                face_count=std::max(face_count,receivers.back().face+1u);
        }
        if(!root||triangles.empty()||triangles.size()>node_face_cap||
           nodes_.size()>=node_cap||triangles.size()>max_triangles-triangles_||
           !face_count||face_count>node_face_cap||triangles.size()>face_count||
           receivers.size()>(full_receivers_?node_face_cap:probes_per_node)||
           receivers.size()>(full_receivers_?batch::probe_cap:scene_probe_cap)-probes_) {
            omit();return false;
        }
        for(const auto& tri:triangles) for(const auto v:tri)
            if(!bounded(v)) {omit();return false;}
        unsigned last_face=0;bool first=true;
        for(const auto& receiver:receivers) {
            const auto& probe=receiver.probe;
            if(receiver.face>=face_count||(!first&&receiver.face<=last_face)||
               !probe.plane||!bounded(probe.position)||!bounded(probe.normal)||
               dot(unit(probe.normal),unit(probe.normal))<.99) {omit();return false;}
            first=false;last_face=receiver.face;
        }
        try {
            Node next;next.root=root;next.face_count=face_count;
            next.triangles.assign(triangles.begin(),triangles.end());
            next.receivers.assign(receivers.begin(),receivers.end());
            nodes_.push_back(std::move(next));
            triangles_+=triangles.size();probes_+=receivers.size();++revision_;return true;
        } catch(...) {omit();return false;}
    }
    void omit() noexcept {if(omitted_!=0xffffffffu) ++omitted_;++revision_;}
    bool full_receivers() const noexcept {return full_receivers_;}
    std::uint64_t serial() const noexcept {return serial_;}
    std::uint64_t revision() const noexcept {return revision_;}
    bool room() const noexcept {return nodes_.size()<node_cap&&triangles_<max_triangles;}
    const std::vector<Node>& nodes() const noexcept {return nodes_;}
    std::size_t triangles() const noexcept {return triangles_;}
    std::size_t probes() const noexcept {return probes_;}
    unsigned omitted() const noexcept {return omitted_;}
    unsigned roots() const noexcept {
        std::array<unsigned,node_cap> seen{};
        unsigned count=0;
        for(const auto& node:nodes_) {
            bool found=false;
            for(unsigned i=0;i<count;++i) if(seen[i]==node.root) {found=true;break;}
            if(!found) seen[count++]=node.root;
        }
        return count;
    }
private:
    std::vector<Node> nodes_;
    std::size_t triangles_=0,probes_=0;
    unsigned omitted_=0;
    const bool full_receivers_;
    const std::uint64_t serial_=next_scene_serial();
    std::uint64_t revision_=0;
};
struct Bounds {
    Vec3 lo{},hi{};
    bool valid=false;
    void add(Vec3 p) noexcept {
        if(!valid) {lo=hi=p;valid=true;return;}
        lo={std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};
        hi={std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};
    }
    bool overlaps(double x0,double x1,double y0,double y1,double z1) const noexcept {
        return valid&&hi.x>=x0&&lo.x<=x1&&hi.y>=y0&&lo.y<=y1&&lo.z<=z1;
    }
};
struct Basis {
    Vec3 forward{},right{},up{};
    bool configure(Vec3 ray) noexcept {
        if(!bounded(ray)) return false;
        forward=unit(ray);
        const auto axis=std::abs(forward.z)<.95?Vec3{0,0,1}:Vec3{0,1,0};
        right=unit(cross(forward,axis));up=unit(cross(right,forward));
        return dot(forward,forward)>.99&&dot(right,right)>.99&&dot(up,up)>.99;
    }
    Vec3 project(Vec3 p) const noexcept {return {dot(p,right),dot(p,up),dot(p,forward)};}
    Vec3 world(Vec3 p) const noexcept {return right*p.x+up*p.y+forward*p.z;}
};
struct IndexedNode {
    Bounds bounds;
    std::vector<Bounds> triangles;
};
struct Job {
    unsigned node=0,root=0;
    Source source=Source::sibling;
    batch::Item item;
    std::vector<unsigned> faces;
};
struct Limits {
    unsigned layers=128,triangles_per_layer=4096;
    std::size_t triangle_copies=max_triangles;
    std::uint64_t visits=2u*1024u*1024u,layer_visits=512u*1024u;
    bool valid() const noexcept {
        return layers>0&&layers<=batch::layer_cap&&triangles_per_layer>0&&
               triangles_per_layer<=node_face_cap&&triangle_copies>0&&triangle_copies<=max_triangles&&
               visits>0&&visits<=max_texel_visits&&layer_visits>0&&layer_visits<=visits;
    }
};
enum class Coverage : std::uint8_t {unknown,empty,packed,rejected};
struct Plan {
    std::uint64_t scene_serial=0,scene_revision=0;
    std::vector<std::array<Coverage,2>> coverage;
    std::vector<Job> jobs;
    batch::Prepared packed;
    unsigned empty_pairs=0,skipped_pairs=0;
    std::size_t triangle_copies=0;
};

// One receiving node, two disjoint caster groups. Sibling maps exclude
// the receiving node itself; other-root maps exclude its entire root.
// Conservative light-space XY/depth bounds reject irrelevant triangles.
// A rejected resource budget skips the complete receiver/group job,
// never silently drops a subset of its overlapping caster triangles.
inline bool make_plan(const Scene& scene,Vec3 ray,Plan& output,Limits limits={}) {
    Basis basis;
    if(!limits.valid()||!basis.configure(ray)) return false;
    Plan next;next.packed.side=map_side;
    next.scene_serial=scene.serial();next.scene_revision=scene.revision();
    const auto& nodes=scene.nodes();
    next.coverage.resize(nodes.size());
    std::vector<IndexedNode> indexed(nodes.size());
    for(std::size_t i=0;i<nodes.size();++i) {
        auto& dst=indexed[i];dst.triangles.reserve(nodes[i].triangles.size());
        for(const auto& tri:nodes[i].triangles) {
            Bounds bounds;
            for(const auto v:tri) {
                const auto light=basis.project(v);
                bounds.add(light);dst.bounds.add(light);
            }
            dst.triangles.push_back(bounds);
        }
    }
    for(std::size_t receiver_index=0;receiver_index<nodes.size();++receiver_index) {
        const auto& receiver=nodes[receiver_index];
        if(receiver.receivers.empty()) continue;
        Bounds probes;
        for(const auto& r:receiver.receivers) probes.add(basis.project(r.probe.position));
        const double x=(probes.lo.x+probes.hi.x)*.5,y=(probes.lo.y+probes.hi.y)*.5;
        const double guard=1.0/(1.0-8.0/map_side);
        const double hx=std::max(.125,(probes.hi.x-probes.lo.x)*.5)*guard;
        const double hy=std::max(.125,(probes.hi.y-probes.lo.y)*.5)*guard;
        // Room for plane-corrected PCF depth offsets, even near grazing
        // accepted normals. This bound is in world units along the ray.
        const double margin=std::max(.10,16.0*std::max(hx,hy)/map_side);
        for(const auto group:{Source::sibling,Source::other_root}) {
            auto& coverage=next.coverage[receiver_index][static_cast<unsigned>(group)];
            coverage=Coverage::rejected;
            if(next.jobs.size()>=limits.layers||next.packed.visits>=limits.visits||
               hx>256.||hy>256.) {++next.skipped_pairs;continue;}
            Job job;job.node=static_cast<unsigned>(receiver_index);
            job.root=receiver.root;job.source=group;
            double lo=probes.lo.z,hi=probes.hi.z;
            bool exceeded=false;
            for(std::size_t source_index=0;source_index<nodes.size()&&!exceeded;++source_index) {
                if(source_index==receiver_index) continue;
                const auto& source=nodes[source_index];
                if((source.root==receiver.root)!=(group==Source::sibling)) continue;
                const auto& spatial=indexed[source_index];
                if(!spatial.bounds.overlaps(x-hx,x+hx,y-hy,y+hy,probes.hi.z+margin)) continue;
                for(std::size_t t=0;t<source.triangles.size();++t) {
                    const auto& bounds=spatial.triangles[t];
                    if(!bounds.overlaps(x-hx,x+hx,y-hy,y+hy,probes.hi.z+margin)) continue;
                    if(job.item.triangles.size()>=limits.triangles_per_layer||
                       job.item.triangles.size()>=limits.triangle_copies-next.triangle_copies) {
                        exceeded=true;break;
                    }
                    job.item.triangles.push_back(source.triangles[t]);
                    lo=std::min(lo,bounds.lo.z);hi=std::max(hi,bounds.hi.z);
                }
            }
            if(exceeded) {++next.skipped_pairs;continue;}
            if(job.item.triangles.empty()) {coverage=Coverage::empty;++next.empty_pairs;continue;}
            if(hi-lo+2.*margin>512.) {++next.skipped_pairs;continue;}
            const double z=(lo+hi)*.5;
            job.item.volume={basis.world({x,y,z}),ray,hx,hy,lo-z-margin,hi-z+margin};
            for(const auto& r:receiver.receivers) {
                job.faces.push_back(r.face);job.item.probes.push_back(r.probe);
            }
            batch::Prepared single;
            const std::array<batch::ItemView,1> views{{{job.item.volume,job.item.triangles,job.item.probes}}};
            if(!batch::prepare_views(views,map_side,filter,limits.visits-next.packed.visits,
                                     single,limits.layer_visits)||
               single.probes.size()>batch::probe_cap-next.packed.probes.size()) {
                ++next.skipped_pairs;continue;
            }
            const auto layer=static_cast<unsigned>(next.jobs.size());
            for(auto& vertex:single.vertices) vertex.layer=layer;
            for(auto& probe:single.probes) probe.layer=static_cast<float>(layer);
            next.packed.vertices.insert(next.packed.vertices.end(),single.vertices.begin(),single.vertices.end());
            next.packed.probes.insert(next.packed.probes.end(),single.probes.begin(),single.probes.end());
            next.packed.visits+=single.visits;
            next.triangle_copies+=job.item.triangles.size();
            next.jobs.push_back(std::move(job));coverage=Coverage::packed;
        }
    }
    next.packed.layers=static_cast<unsigned>(next.jobs.size());
    next.packed.bytes=static_cast<std::uint64_t>(map_side)*map_side*next.packed.layers*sizeof(float);
    output=std::move(next);return true;
}
inline bool evaluate_cpu(const Plan& plan,std::vector<batch::Result>& output,
                         std::uint64_t& visits) {
    std::vector<batch::Result> next;
    next.reserve(plan.packed.probes.size());
    std::uint64_t work=0;
    for(const auto& job:plan.jobs) {
        if(work>=max_texel_visits) return false;
        DepthMap map;
        const auto built=map.rebuild(job.item.volume,job.item.triangles,{map_side,max_texel_visits-work});
        if(built.status!=Status::ok) return false;
        work+=built.stats.texel_visits;
        for(const auto& probe:job.item.probes) {
            const auto v=map.visibility_on_plane(probe.position,probe.normal,filter);
            next.push_back({static_cast<float>(v.lit_fraction),v.inside?1.f:0.f});
        }
    }
    if(next.size()!=plan.packed.probes.size()||work>plan.packed.visits) return false;
    output=std::move(next);visits=work;return true;
}
struct Report {
    std::array<unsigned,2> probes{},occluded{},outside{};
    std::array<double,2> visibility_sum{};
};
inline bool summarize(const Plan& plan,std::span<const batch::Result> results,Report& output) noexcept {
    if(results.size()!=plan.packed.probes.size()) return false;
    Report next;
    std::size_t offset=0;
    for(const auto& job:plan.jobs) {
        const auto group=static_cast<unsigned>(job.source);
        if(group>1u||job.faces.size()!=job.item.probes.size()||
           job.faces.size()>results.size()-offset) return false;
        for(std::size_t i=0;i<job.faces.size();++i) {
            const auto r=results[offset++];
            if(!std::isfinite(r.lit)||r.lit<0.f||r.lit>1.f||
               (r.inside!=0.f&&r.inside!=1.f)) return false;
            if(r.inside==0.f) {++next.outside[group];continue;}
            ++next.probes[group];next.visibility_sum[group]+=r.lit;
            if(r.lit<1.f) ++next.occluded[group];
        }
    }
    if(offset!=results.size()) return false;
    output=next;return true;
}

// Ready-to-compose CPU face factors with explicit source coverage.
// A skipped group is unknown, not "fully lit". Never expose a mask
// as complete for a sampled scene, omitted geometry or rejected job.
// Binding is to the exact owned scene lifetime + revision, not a native
// address or a root ordinal that can repeat in the next frame.
struct NodeMask {
    std::vector<std::uint8_t> factors,known;
    unsigned dark_faces=0;
    bool complete=false;
};
struct Masks {
    std::uint64_t serial=0,revision=0;
    std::vector<NodeMask> nodes;
    unsigned dark_faces=0,complete_nodes=0;
    bool compose(const Scene& scene,unsigned node,std::span<std::uint8_t> base) const noexcept {
        if(serial!=scene.serial()||revision!=scene.revision()||node>=nodes.size()||
           !nodes[node].complete||base.size()!=nodes[node].factors.size()) return false;
        for(std::size_t i=0;i<base.size();++i) base[i]=std::min(base[i],nodes[node].factors[i]);
        return true;
    }
};
inline bool same_vec(Vec3 a,Vec3 b) noexcept {return a.x==b.x&&a.y==b.y&&a.z==b.z;}
inline bool route_masks(const Scene& scene,const Plan& plan,std::span<const batch::Result> results,
                        unsigned strength,Masks& output) {
    if(!scene.serial()||plan.scene_serial!=scene.serial()||plan.scene_revision!=scene.revision()||
       strength>30u||plan.coverage.size()!=scene.nodes().size()||
       plan.packed.layers!=plan.jobs.size()||results.size()!=plan.packed.probes.size()) return false;
    Masks next;next.serial=scene.serial();next.revision=scene.revision();
    next.nodes.resize(scene.nodes().size());
    std::vector<std::array<bool,2>> seen(scene.nodes().size());
    for(std::size_t i=0;i<scene.nodes().size();++i) {
        const auto& node=scene.nodes()[i];auto& mask=next.nodes[i];
        mask.factors.assign(node.face_count,std::uint8_t{255});mask.known.assign(node.face_count,std::uint8_t{0});
        for(unsigned g=0;g<2u;++g)
            if(plan.coverage[i][g]==Coverage::empty)
                for(const auto& r:node.receivers) mask.known[r.face]|=static_cast<std::uint8_t>(1u<<g);
    }
    std::size_t offset=0;
    for(const auto& job:plan.jobs) {
        const auto group=static_cast<unsigned>(job.source);
        if(group>1u||job.node>=next.nodes.size()||seen[job.node][group]||
           plan.coverage[job.node][group]!=Coverage::packed) return false;
        seen[job.node][group]=true;
        const auto& node=scene.nodes()[job.node];auto& mask=next.nodes[job.node];
        if(job.root!=node.root||job.faces.size()!=node.receivers.size()||
           job.item.probes.size()!=job.faces.size()||job.faces.size()>results.size()-offset) return false;
        for(std::size_t i=0;i<job.faces.size();++i) {
            const auto& receiver=node.receivers[i];const auto& probe=job.item.probes[i];
            if(job.faces[i]!=receiver.face||!probe.plane||
               !same_vec(probe.position,receiver.probe.position)||!same_vec(probe.normal,receiver.probe.normal)) return false;
            const auto r=results[offset++];
            if(!std::isfinite(r.lit)||r.lit<0.f||r.lit>1.f||(r.inside!=0.f&&r.inside!=1.f)) return false;
            if(r.inside==0.f) continue;
            const auto factor=static_cast<std::uint8_t>(std::lround(255.*(1.-strength*.01*(1.-r.lit))));
            mask.factors[receiver.face]=std::min(mask.factors[receiver.face],factor);
            mask.known[receiver.face]|=static_cast<std::uint8_t>(1u<<group);
        }
    }
    if(offset!=results.size()) return false;
    for(std::size_t i=0;i<next.nodes.size();++i) {
        const auto& node=scene.nodes()[i];auto& mask=next.nodes[i];
        for(unsigned g=0;g<2u;++g)
            if((plan.coverage[i][g]==Coverage::packed)!=seen[i][g]) return false;
        mask.complete=scene.full_receivers()&&!scene.omitted()&&!node.receivers.empty();
        for(const auto& r:node.receivers) {
            if(mask.known[r.face]!=3u) mask.complete=false;
            if(mask.factors[r.face]<255u) ++mask.dark_faces;
        }
        next.dark_faces+=mask.dark_faces;if(mask.complete) ++next.complete_nodes;
    }
    output=std::move(next);return true;
}
} // namespace fw031::shadow_lab::shared_scene
