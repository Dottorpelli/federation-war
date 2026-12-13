#pragma once

// Render-only refinement of the legacy PDO surface. The original arrays,
// animation nodes, locators, collision data and all lower LODs stay untouched.
// Adapted from the project's earlier gfx/fw_visual_mesh.h, with bounded output,
// manifold/material checks and preservation of the original spatial bounds.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <map>
#include <utility>
#include <vector>

namespace fw_visual::geometry {

// Old installations preserve visuals.ini. The new quality preset promotes
// only the previous shipping pass count; disabling it restores literal values.
inline unsigned effective_passes(unsigned configured,bool quality_preset) {
    return quality_preset && configured==1u ? 2u : std::clamp(configured,1u,2u);
}
inline int default_lod_distance_percent(bool quality_preset) {
    return quality_preset ? 200 : 100;
}
inline int lod_distance_percent(int configured) {
    return std::clamp(configured,100,200);
}
// The native selector receives squared camera distance. Scaling by the square
// of the reciprocal keeps the original meshes and thresholds at up to twice
// their native range; simulation distance, culling and child poses are untouched.
inline float lod_distance_squared(float native,bool enabled,int percent) {
    const int amount=lod_distance_percent(percent);
    if(!enabled || amount==100 || !std::isfinite(native) || !(native>0.f)) return native;
    const float reciprocal=100.f/static_cast<float>(amount);
    const float result=native*(reciprocal*reciprocal);
    return std::isfinite(result) && result>0.f ? result : native;
}

struct Vec3 {
    float x = 0, y = 0, z = 0;
};
inline Vec3 operator+(Vec3 a, Vec3 b) { return {a.x+b.x,a.y+b.y,a.z+b.z}; }
inline Vec3 operator-(Vec3 a, Vec3 b) { return {a.x-b.x,a.y-b.y,a.z-b.z}; }
inline Vec3 operator*(Vec3 a, float b) { return {a.x*b,a.y*b,a.z*b}; }
inline float dot(Vec3 a, Vec3 b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
inline Vec3 cross(Vec3 a, Vec3 b) {
    return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
}
inline float length(Vec3 v) { return std::sqrt(dot(v,v)); }
inline Vec3 normalize(Vec3 v) {
    const float n=length(v);
    return n>1.0e-12f ? v*(1.0f/n) : Vec3{};
}
inline bool finite(Vec3 v) {
    return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z);
}

// Layout from spw_type_build_5340e0 / SPPD_RenderNode (0x1000ccf0).
struct Vertex {
    Vec3 position;
    Vec3 normal;
    std::uint32_t color=0x00ffffffu;
    float u=0,v=0;
};
struct Face {
    std::uint32_t material=0;
    Vec3 normal;
    std::uint32_t flags=0;
    std::array<std::uint32_t,3> index{};
    std::uint32_t reserved=0;
};
static_assert(sizeof(Vertex)==0x24 && sizeof(Face)==0x24);
static_assert(offsetof(Vertex,u)==0x1c && offsetof(Face,index)==0x14);

struct Mesh {
    std::vector<Vertex> vertices;
    std::vector<Face> faces;
};
struct Limits {
    std::size_t vertices=4096;
    std::size_t triangles=4096;
};

using Point=std::array<float,3>;
using EdgeKey=std::pair<Point,Point>;
using NormalKey=std::pair<Point,std::array<std::uint32_t,3>>;
inline Point point(Vec3 p) { return {p.x,p.y,p.z}; }
inline EdgeKey edge_key(Vec3 a,Vec3 b) {
    const auto p=point(a),q=point(b);
    return {std::min(p,q),std::max(p,q)};
}
struct Edge {
    Vec3 normal{};
    std::uint32_t material=0,flags=0,reserved=0;
    std::size_t uses=0;
    float priority=0;
    bool candidate=false,split=false;
};

inline bool valid(const Mesh& mesh,Limits limits) {
    if(mesh.vertices.empty()||mesh.faces.empty()||
       mesh.vertices.size()>limits.vertices||mesh.faces.size()>limits.triangles)
        return false;
    for(const auto& v:mesh.vertices)
        if(!finite(v.position)||!finite(v.normal)||!std::isfinite(v.u)||!std::isfinite(v.v))
            return false;
    for(const auto& f:mesh.faces) {
        if(!finite(f.normal)) return false;
        for(const auto i:f.index) if(i>=mesh.vertices.size()) return false;
    }
    return true;
}

inline std::uint32_t average_color(std::uint32_t a,std::uint32_t b) {
    return (a&b)+(((a^b)&0xfefefefeu)>>1);
}

// The default keeps the previous two-pass rule for unclassified models.
struct CurvePolicy {
    float min_alignment=.5f,max_alignment=.9995f;
    float strength=.18f,max_offset_ratio=.095f;
    bool preserve_reserved=false;
    bool angle_weighted=false;
};
// An incident patch has the same influence even when its triangles have
// been split unevenly. Use the actual corner angle, in radians.
inline float corner_angle(Vec3 a,Vec3 b) {
    a=normalize(a);b=normalize(b);
    return std::atan2(length(cross(a,b)),dot(a,b));
}
inline Vec3 surface_normal(Vec3 authored,Vec3 na,Vec3 nb,Vec3 delta,float alignment) {
    // Fit a normal perpendicular to the shared chord. Reject poorly
    // supported fits and respect the artist's hard edges and orientation.
    if(dot(na,nb)<alignment) return authored;
    const Vec3 axis=normalize(delta),sum=na+nb;
    const Vec3 fit=normalize(sum-axis*dot(sum,axis));
    if(dot(fit,authored)<.90f) return authored;
    return normalize(authored*2.f+fit);
}
inline NormalKey normal_key(Vec3 p,const Face& f,const CurvePolicy& policy) {
    return {point(p),{f.material,f.flags,policy.preserve_reserved?f.reserved:0u}};
}

// Empty output means that no useful, safe refinement exists. Planar surfaces,
// open boundaries, sharp creases and material seams do not acquire extra faces.
inline Mesh refine(const Mesh& source,Limits limits={},CurvePolicy policy={}) {
    if(!valid(source,limits)) return {};
    std::map<EdgeKey,Edge> edges;
    std::map<NormalKey,Vec3> normals;
    Vec3 lo=source.vertices.front().position,hi=lo;
    float radius_squared=0;
    for(const auto& v:source.vertices) {
        lo={std::min(lo.x,v.position.x),std::min(lo.y,v.position.y),std::min(lo.z,v.position.z)};
        hi={std::max(hi.x,v.position.x),std::max(hi.y,v.position.y),std::max(hi.z,v.position.z)};
        radius_squared=std::max(radius_squared,dot(v.position,v.position));
    }
    if(!std::isfinite(radius_squared)) return {};
    for(const auto& face:source.faces) {
        const auto a=source.vertices[face.index[0]].position;
        const auto b=source.vertices[face.index[1]].position;
        const auto c=source.vertices[face.index[2]].position;
        Vec3 n=normalize(cross(b-a,c-a));
        if(!finite(n)||dot(n,n)<0.5f||dot(face.normal,face.normal)<1.0e-12f)
            return {}; // malformed/degenerate surface: native fallback
        if(dot(n,face.normal)<0) n=n*(-1.f);
        for(std::size_t j=0;j<3;++j) {
            const auto p=source.vertices[face.index[j]].position;
            const auto q=source.vertices[face.index[(j+1)%3]].position;
            const auto nk=normal_key(p,face,policy);
            auto& accumulated=normals[nk];
            if(policy.angle_weighted) {
                const auto r=source.vertices[face.index[(j+2)%3]].position;
                accumulated=accumulated+n*corner_angle(q-p,r-p);
            } else accumulated=accumulated+n;
            auto& e=edges[edge_key(p,q)];
            if(e.uses==0) {
                e.normal=n;e.material=face.material;e.flags=face.flags;e.reserved=face.reserved;
            } else if(e.uses==1) {
                const float alignment=dot(e.normal,n);
                e.candidate=e.material==face.material&&e.flags==face.flags&&
                            (!policy.preserve_reserved||e.reserved==face.reserved)&&
                            alignment>policy.min_alignment&&alignment<policy.max_alignment;
                e.priority=length(q-p)*std::sqrt(std::max(0.f,1.f-alignment));
            } else e.candidate=false;
            ++e.uses;
        }
    }
    std::vector<Edge*> candidates;
    for(auto& [key,edge]:edges) {
        (void)key;
        if(edge.uses==2&&edge.candidate) candidates.push_back(&edge);
    }
    // Each selected manifold edge adds two triangles and at most two vertices
    // (UV seams may need distinct vertices). No pass grows faces beyond 2x.
    const auto face_target=std::min(limits.triangles,source.faces.size()*2);
    const auto budget=std::min((face_target-source.faces.size())/2,
                              (limits.vertices-source.vertices.size())/2);
    std::stable_sort(candidates.begin(),candidates.end(),
                     [](const Edge* a,const Edge* b){return a->priority>b->priority;});
    const auto count=std::min(candidates.size(),budget);
    if(count==0) return {};
    for(std::size_t i=0;i<count;++i) candidates[i]->split=true;

    Mesh result;
    result.vertices=source.vertices;
    result.vertices.reserve(std::min(limits.vertices,source.vertices.size()+count*2));
    result.faces.reserve(face_target);
    std::map<std::pair<std::uint32_t,std::uint32_t>,std::uint32_t> midpoints;
    bool changed_shape=false;
    for(const auto& face:source.faces) {
        std::array<std::uint32_t,3> middle{};
        std::array<bool,3> split{};
        int splits=0;
        for(std::size_t j=0;j<3;++j) {
            const auto ai=face.index[j],bi=face.index[(j+1)%3];
            const auto& a=source.vertices[ai];const auto& b=source.vertices[bi];
            if(!edges.at(edge_key(a.position,b.position)).split) continue;
            split[j]=true;++splits;
            const auto pair=std::minmax(ai,bi);
            const auto key=std::pair{pair.first,pair.second};
            const auto existing=midpoints.find(key);
            if(existing!=midpoints.end()) {middle[j]=existing->second;continue;}
            Vertex v=a;
            const Vec3 delta=b.position-a.position;
            const Vec3 na=normalize(normals.at(normal_key(a.position,face,policy)));
            const Vec3 nb=normalize(normals.at(normal_key(b.position,face,policy)));
            Vec3 offset=(nb*dot(delta,nb)-na*dot(delta,na))*policy.strength;
            const float maximum=policy.max_offset_ratio*length(delta),amount=length(offset);
            if(amount>maximum&&amount>0) offset=offset*(maximum/amount);
            const Vec3 midpoint=(a.position+b.position)*0.5f;
            Vec3 p=midpoint+offset;
            // Do not enlarge bounds that native culling already evaluated.
            p={std::clamp(p.x,lo.x,hi.x),std::clamp(p.y,lo.y,hi.y),std::clamp(p.z,lo.z,hi.z)};
            if(dot(p,p)>radius_squared) {
                // Clamp the displacement towards the midpoint, which lies in
                // the original bounding sphere and box, not towards origin.
                float begin=0.f,end=1.f;
                for(int k=0;k<16;++k) {
                    const float t=(begin+end)*0.5f;
                    if(dot(midpoint+(p-midpoint)*t,midpoint+(p-midpoint)*t)<=radius_squared) begin=t;
                    else end=t;
                }
                p=midpoint+(p-midpoint)*begin;
            }
            if(length(p-midpoint)>1.0e-6f*std::max(1.f,length(delta))) changed_shape=true;
            v.position=p;v.normal=normalize(a.normal+b.normal);
            if(policy.angle_weighted&&dot(normalize(a.normal),normalize(b.normal))>=policy.min_alignment)
                v.normal=surface_normal(v.normal,na,nb,delta,policy.min_alignment);
            v.u=(a.u+b.u)*0.5f;v.v=(a.v+b.v)*0.5f;
            v.color=average_color(a.color,b.color);
            const auto index=static_cast<std::uint32_t>(result.vertices.size());
            middle[j]=index;midpoints.emplace(key,index);result.vertices.push_back(v);
        }
        const auto add=[&](std::uint32_t a,std::uint32_t b,std::uint32_t c) {
            Face f=face;f.index={a,b,c};
            Vec3 n=normalize(cross(result.vertices[b].position-result.vertices[a].position,
                                   result.vertices[c].position-result.vertices[a].position));
            const auto original_cross=cross(source.vertices[face.index[1]].position-source.vertices[face.index[0]].position,
                                             source.vertices[face.index[2]].position-source.vertices[face.index[0]].position);
            if(dot(n,original_cross)<=0) return false;
            if(dot(n,face.normal)<0) n=n*(-1.f);
            f.normal=n;result.faces.push_back(f);return true;
        };
        if(splits==0) result.faces.push_back(face);
        else if(splits==3) {
            for(std::size_t j=0;j<3;++j)
                if(!add(face.index[j],middle[j],middle[(j+2)%3])) return {};
            if(!add(middle[0],middle[1],middle[2])) return {};
        } else {
            std::size_t i=0;
            while(split[i]!=(splits==1)) ++i;
            const auto j=(i+1)%3,k=(i+2)%3;
            if(splits==1) {
                if(!add(face.index[i],middle[i],face.index[k])||
                   !add(middle[i],face.index[j],face.index[k])) return {};
            } else {
                if(!add(face.index[k],middle[k],middle[j])||
                   !add(face.index[i],face.index[j],middle[j])||
                   !add(face.index[i],middle[j],middle[k])) return {};
            }
        }
    }
    // More triangles alone are not a visual improvement.
    if(!changed_shape||!valid(result,limits)) return {};
    return result;
}

// The only modified fields of the 0x7c-byte draw-node copy: array counts and
// addresses. Native child/parent links, animation, flags and bounds are copied.
inline void shadow_header(const void* native,void* shadow,std::uint32_t vertices,
                          std::uint32_t faces,std::uint32_t vertex_pointer,
                          std::uint32_t face_pointer) {
    std::memcpy(shadow,native,0x7c);
    auto* out=static_cast<std::uint8_t*>(shadow);
    std::memcpy(out+0x34,&vertices,4);std::memcpy(out+0x38,&faces,4);
    std::memcpy(out+0x64,&vertex_pointer,4);std::memcpy(out+0x68,&face_pointer,4);
}

} // namespace fw_visual::geometry
