#pragma once
#include "fw_visual_geometry_rules.h"

#if defined(_WIN32)
#include <windows.h>
#include <new>

namespace fw_visual::geometry {

struct Settings {
    bool enabled=false;
    unsigned passes=1;
    int lod_percent=100;
    Limits limits;
};
inline const Settings& settings() {
    static const Settings value=[] {
        Settings s;
        char path[4096]{};
        const DWORD length=GetFullPathNameA("FederationWar\\visuals.ini",
                                           static_cast<DWORD>(sizeof(path)),path,nullptr);
        if(!length||length>=sizeof(path)) return s;
        // Missing configuration retains the Classic path.
        s.enabled=GetPrivateProfileIntA("Visuals","Enabled",0,path)!=0&&
                  GetPrivateProfileIntA("Geometry","Enabled",0,path)!=0;
        const bool quality_preset=GetPrivateProfileIntA("Visuals","QualityPreset",1,path)!=0;
        s.passes=effective_passes(GetPrivateProfileIntA("Geometry","CurvedSurfacePasses",1,path),quality_preset);
        s.lod_percent=lod_distance_percent(static_cast<int>(GetPrivateProfileIntA(
            "Geometry","LODDistancePercent",default_lod_distance_percent(quality_preset),path)));
        s.limits.vertices=std::clamp(GetPrivateProfileIntA("Geometry","MaxVerticesPerNode",4096,path),128u,4096u);
        s.limits.triangles=std::clamp(GetPrivateProfileIntA("Geometry","MaxTrianglesPerNode",4096,path),128u,4096u);
        return s;
    }();
    return value;
}
inline float native_lod_distance_squared(float native) {
    const auto& config=settings();
    return lod_distance_squared(native,config.enabled,config.lod_percent);
}

template<class T> inline T read(const void* p,std::size_t offset) {
    T value{};std::memcpy(&value,static_cast<const std::uint8_t*>(p)+offset,sizeof(T));return value;
}
struct Entry {
    const void* original_vertices=nullptr;
    const void* original_faces=nullptr;
    std::uint32_t vertices=0,faces=0;
    Mesh detail;
};
struct Cache {
    std::map<const void*,Entry> nodes;
    std::size_t bytes=0;
};
inline Cache& cache() {static Cache value;return value;}
inline void invalidate_cache() {cache().nodes.clear();cache().bytes=0;}

// Native driver uses an 8-byte vertex cache indexed from 0x10039fd8 and
// 16-bit batch indices. Limit every generated node to 4096 vertices, even
// though the original cache region is larger. Original large nodes bypass us.
inline std::uint8_t* render_node(std::uint8_t* node,std::uint32_t lod,void* shadow) {
    static_assert(sizeof(void*)==4,"Legacy geometry adapter is Win32-only");
    const auto& config=settings();
    if(!config.enabled||lod!=0||!node) return node;
    const auto nv=read<std::uint32_t>(node,0x34),nf=read<std::uint32_t>(node,0x38);
    if(!nv||!nf||nv>config.limits.vertices||nf>config.limits.triangles) return node;
    const auto* vertices=read<const void*>(node,0x64);
    const auto* faces=read<const void*>(node,0x68);
    if(!vertices||!faces) return node;
    auto& store=cache();
    try {
        auto found=store.nodes.find(node);
        if(found!=store.nodes.end()&&
           (found->second.original_vertices!=vertices||found->second.original_faces!=faces||
            found->second.vertices!=nv||found->second.faces!=nf)) {
            store.bytes-=found->second.detail.vertices.size()*sizeof(Vertex)+
                         found->second.detail.faces.size()*sizeof(Face);
            store.nodes.erase(found);found=store.nodes.end();
        }
        if(found==store.nodes.end()) {
            constexpr std::size_t max_bytes=32u*1024u*1024u,max_nodes=2048;
            if(store.nodes.size()>=max_nodes||store.bytes>=max_bytes) return node;
            Entry entry;entry.original_vertices=vertices;entry.original_faces=faces;
            entry.vertices=nv;entry.faces=nf;
            Mesh source;source.vertices.resize(nv);source.faces.resize(nf);
            std::memcpy(source.vertices.data(),vertices,nv*sizeof(Vertex));
            std::memcpy(source.faces.data(),faces,nf*sizeof(Face));
            for(unsigned pass=0;pass<config.passes;++pass) {
                auto result=refine(source,config.limits);
                if(result.faces.empty()) break;
                source=std::move(result);
            }
            if(source.faces.size()>nf) entry.detail=std::move(source);
            const auto bytes=entry.detail.vertices.size()*sizeof(Vertex)+entry.detail.faces.size()*sizeof(Face);
            if(bytes>max_bytes-store.bytes) return node;
            found=store.nodes.emplace(node,std::move(entry)).first;store.bytes+=bytes;
        }
        const auto& detail=found->second.detail;
        if(detail.faces.empty()) return node;
        // Current native flags (including fade) are refreshed on every draw.
        shadow_header(node,shadow,static_cast<std::uint32_t>(detail.vertices.size()),
                      static_cast<std::uint32_t>(detail.faces.size()),
                      static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(detail.vertices.data())),
                      static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(detail.faces.data())));
        return static_cast<std::uint8_t*>(shadow);
    } catch(const std::bad_alloc&) {
        return node; // Memory pressure never replaces the native geometry.
    }
}

} // namespace fw_visual::geometry
#endif
