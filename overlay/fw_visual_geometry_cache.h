#pragma once
#include "fw_visual_geometry_rules.h"
#include <unordered_map>

namespace fw_visual::geometry {

struct SourceIdentity {
    const void* vertices=nullptr;
    const void* faces=nullptr;
    std::uint32_t vertex_count=0,face_count=0;
    unsigned passes=0; // cache identity also binds the selected refinement policy
    bool replacement=false;
    unsigned remastered_family=0;
    bool operator==(const SourceIdentity&) const noexcept=default;
};

// The native node is a stable address until a lifecycle hook invalidates
// it. Check both backing arrays and counts on every lookup as before.
// Hash lookup avoids a tree traversal on every draw; mapped references
// stay valid on rehash, but never across erase/clear or native mutation.
class MeshCache {
public:
    explicit MeshCache(std::size_t max_bytes=32u*1024u*1024u,
                       std::size_t max_nodes=2048) noexcept:
        max_bytes_(max_bytes),max_nodes_(max_nodes) {}

    template<class Build>
    const Mesh* get(const void* node,SourceIdentity identity,Build&& build) {
        auto found=nodes_.find(node);
        if(found!=nodes_.end()&&!(found->second.identity==identity)) {
            erase_entry(found);
            found=nodes_.end();
        }
        if(found!=nodes_.end()) {
            const auto& entry=found->second;
            if(entry.required_bytes==0)
                return entry.detail.faces.empty()?nullptr:&entry.detail;
            // Do not repeatedly reconstruct a surface already known to
            // exceed the remaining budget. Retry if reclamation made room.
            if(entry.required_bytes>max_bytes_-bytes_) return nullptr;
            erase_entry(found);
        }
        if(nodes_.size()>=max_nodes_||bytes_>=max_bytes_) return nullptr;
        Mesh result=build();
        const auto size=mesh_bytes(result);
        Entry entry;
        entry.identity=identity;
        if(size>max_bytes_-bytes_) entry.required_bytes=size;
        else entry.detail=std::move(result);
        const auto inserted=nodes_.emplace(node,std::move(entry));
        const auto& stored=inserted.first->second;
        if(inserted.second) bytes_+=mesh_bytes(stored.detail);
        return stored.detail.faces.empty()?nullptr:&stored.detail;
    }

    void erase(const void* node) {
        const auto found=nodes_.find(node);
        if(found!=nodes_.end()) erase_entry(found);
    }
    void clear() noexcept {nodes_.clear();bytes_=0;}
    std::size_t bytes() const noexcept {return bytes_;}
    std::size_t size() const noexcept {return nodes_.size();}
private:
    struct Entry {
        SourceIdentity identity;
        Mesh detail;
        std::size_t required_bytes=0;
    };
    using Map=std::unordered_map<const void*,Entry>;
    static std::size_t mesh_bytes(const Mesh& mesh) noexcept {
        return mesh.vertices.size()*sizeof(Vertex)+mesh.faces.size()*sizeof(Face);
    }
    void erase_entry(Map::iterator found) {
        bytes_-=mesh_bytes(found->second.detail);
        nodes_.erase(found);
    }
    Map nodes_;
    std::size_t max_bytes_,max_nodes_,bytes_=0;
};

} // namespace fw_visual::geometry
