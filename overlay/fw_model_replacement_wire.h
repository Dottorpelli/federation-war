#pragma once
#include "fw_model_capture_wire.h"
#include <set>

namespace fw_visual::geometry::replacement {

// Local-only authoring package. The captured source is embedded so runtime
// can compare exact records rather than trusting a supplied checksum.
// Source material handles are never used as live renderer handles.
inline constexpr std::array<std::uint8_t,8> magic{{'F','W','R','P','L','0','0','1'}};
inline constexpr std::size_t header_bytes=48;
struct Triangle {
    std::uint32_t donor=0;
    std::array<std::uint32_t,3> index{};
};
static_assert(sizeof(Triangle)==16);
inline constexpr std::size_t max_file_bytes=header_bytes+
    4096u*(2u*sizeof(Vertex)+sizeof(Face)+sizeof(Triangle));

inline std::uint32_t get_u32(const std::uint8_t* p) noexcept {
    return static_cast<std::uint32_t>(p[0])|
           (static_cast<std::uint32_t>(p[1])<<8u)|
           (static_cast<std::uint32_t>(p[2])<<16u)|
           (static_cast<std::uint32_t>(p[3])<<24u);
}
template<class T>
inline void read_records(const std::vector<std::uint8_t>& bytes,std::size_t& offset,
                         std::uint32_t count,std::vector<T>& records) {
    records.resize(count);
    const auto length=records.size()*sizeof(T);
    std::memcpy(records.data(),bytes.data()+offset,length);
    offset+=length;
}
inline bool matches_source(const Mesh& captured,const Mesh& live) {
    if(!valid(captured,{4096,4096})||!valid(live,{4096,4096})||
       captured.vertices.size()!=live.vertices.size()||captured.faces.size()!=live.faces.size()) return false;
    if(std::memcmp(captured.vertices.data(),live.vertices.data(),live.vertices.size()*sizeof(Vertex))) return false;
    std::map<std::uint32_t,std::uint32_t> forward,reverse;
    for(std::size_t i=0;i<live.faces.size();++i) {
        const auto& a=captured.faces[i];const auto& b=live.faces[i];
        // Layout assertions in the geometry header; compare all face
        // fields except the session-local material at byte zero.
        const auto* aa=reinterpret_cast<const std::uint8_t*>(&a);
        const auto* bb=reinterpret_cast<const std::uint8_t*>(&b);
        if(std::memcmp(aa+4,bb+4,sizeof(Face)-4u)) return false;
        if(!forward.emplace(a.material,b.material).second&&forward.at(a.material)!=b.material) return false;
        if(!reverse.emplace(b.material,a.material).second&&reverse.at(b.material)!=a.material) return false;
    }
    return true;
}
using DVec=std::array<double,3>;
inline DVec point64(Vec3 p) {return {p.x,p.y,p.z};}
inline double norm(DVec p) {return std::hypot(p[0],p[1],p[2]);}
inline double dot64(DVec a,DVec b) {return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
inline bool triangle_normal(const std::vector<Vertex>& vertices,
                            const std::array<std::uint32_t,3>& indices,DVec& result) {
    for(auto i:indices) if(i>=vertices.size()) return false;
    const auto a=point64(vertices[indices[0]].position);
    const auto b=point64(vertices[indices[1]].position);
    const auto c=point64(vertices[indices[2]].position);
    const DVec u{b[0]-a[0],b[1]-a[1],b[2]-a[2]},v{c[0]-a[0],c[1]-a[1],c[2]-a[2]};
    result={u[1]*v[2]-u[2]*v[1],u[2]*v[0]-u[0]*v[2],u[0]*v[1]-u[1]*v[0]};
    const double n=norm(result);
    if(!(n>0.0)||!std::isfinite(n)) return false;
    for(auto& q:result) q/=n;
    return true;
}
inline bool validate_and_bind(const Mesh& live,const std::vector<Vertex>& vertices,
                             const std::vector<Triangle>& triangles,Limits limits,Mesh& output) {
    if(!valid(live,{4096,4096})||vertices.empty()||triangles.empty()||
       vertices.size()>std::min<std::size_t>(limits.vertices,4096u)||
       triangles.size()>std::min<std::size_t>(limits.triangles,4096u)) return false;
    auto lo=point64(live.vertices.front().position),hi=lo;
    double radius=0;
    for(const auto& v:live.vertices) {
        const auto p=point64(v.position);
        for(unsigned j=0;j<3;++j) {lo[j]=std::min(lo[j],p[j]);hi[j]=std::max(hi[j],p[j]);}
        radius=std::max(radius,norm(p));
    }
    const auto epsilon=std::max(1.0e-7,radius*1.0e-6);
    for(const auto& v:vertices) {
        if(!finite(v.position)||!finite(v.normal)||!std::isfinite(v.u)||!std::isfinite(v.v)) return false;
        const auto p=point64(v.position);
        const auto n=norm(point64(v.normal));
        if(!(n>0.0&&n<=2.0)||norm(p)>radius+epsilon) return false;
        for(unsigned j=0;j<3;++j) if(p[j]<lo[j]-epsilon||p[j]>hi[j]+epsilon) return false;
    }
    using Family=std::array<std::uint32_t,3>;
    const auto family=[](const Face& f) {return Family{f.material,f.flags,f.reserved};};
    std::set<Family> required,used;
    std::set<std::array<std::uint32_t,6>> seen;
    for(const auto& f:live.faces) required.insert(family(f));
    Mesh candidate;
    candidate.vertices=vertices;
    candidate.faces.reserve(triangles.size());
    for(const auto& tri:triangles) {
        if(tri.donor>=live.faces.size()) return false;
        const auto& donor=live.faces[tri.donor];
        DVec before{},after{};
        if(!triangle_normal(live.vertices,donor.index,before)||
           !triangle_normal(vertices,tri.index,after)||!(dot64(before,after)>0.0)) return false;
        const auto f=family(donor);
        auto sorted=tri.index;std::sort(sorted.begin(),sorted.end());
        if(!seen.insert({f[0],f[1],f[2],sorted[0],sorted[1],sorted[2]}).second) return false;
        // Preserve the native orientation convention even when its stored
        // face normal points opposite the geometric triangle cross product.
        const auto alignment=dot64(before,point64(donor.normal));
        if(!std::isfinite(alignment)||alignment==0.0) return false;
        if(alignment<0.0) for(auto& q:after) q=-q;
        Face bound=donor;
        bound.index=tri.index;
        bound.normal={static_cast<float>(after[0]),static_cast<float>(after[1]),static_cast<float>(after[2])};
        candidate.faces.push_back(bound);
        used.insert(f);
    }
    if(used!=required||!valid(candidate,limits)) return false;
    output=std::move(candidate);
    return true;
}
inline bool decode_and_bind(const std::vector<std::uint8_t>& bytes,std::string_view model,
                            unsigned node,const Mesh& live,Limits limits,Mesh& output) {
    if(bytes.size()<header_bytes||bytes.size()>max_file_bytes||node>=capture::max_nodes||
       !valid_model_name(model)||!std::equal(magic.begin(),magic.end(),bytes.begin())) return false;
    const auto* field=reinterpret_cast<const char*>(bytes.data()+8);
    const auto name=model_name(field);
    if(!valid_model_name(name)||!same_model(name,model)) return false;
    for(std::size_t i=name.size();i<model_name_capacity;++i) if(field[i]!=0) return false;
    if(get_u32(bytes.data()+28)!=node) return false;
    const auto nv=get_u32(bytes.data()+32),nf=get_u32(bytes.data()+36);
    const auto cv=get_u32(bytes.data()+40),cf=get_u32(bytes.data()+44);
    if(!nv||!nf||!cv||!cf||nv>4096u||nf>4096u||cv>4096u||cf>4096u||
       nv!=live.vertices.size()||nf!=live.faces.size()||
       cv>limits.vertices||cf>limits.triangles) return false;
    const auto expected=header_bytes+static_cast<std::size_t>(nv)*sizeof(Vertex)+
        static_cast<std::size_t>(nf)*sizeof(Face)+static_cast<std::size_t>(cv)*sizeof(Vertex)+
        static_cast<std::size_t>(cf)*sizeof(Triangle);
    if(bytes.size()!=expected) return false;
    std::size_t offset=header_bytes;
    Mesh captured;
    read_records(bytes,offset,nv,captured.vertices);
    read_records(bytes,offset,nf,captured.faces);
    if(!matches_source(captured,live)) return false;
    std::vector<Vertex> vertices;
    std::vector<Triangle> triangles;
    read_records(bytes,offset,cv,vertices);
    read_records(bytes,offset,cf,triangles);
    return validate_and_bind(live,vertices,triangles,limits,output);
}

} // namespace fw_visual::geometry::replacement
