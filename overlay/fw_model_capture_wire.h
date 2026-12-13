#pragma once
#include "fw_model_focus.h"
#include "fw_visual_geometry_rules.h"

namespace fw_visual::geometry::capture {

inline constexpr std::array<std::uint8_t,8> magic{{'F','W','M','S','H','0','0','1'}};
inline constexpr std::size_t header_bytes=40;
inline constexpr unsigned max_nodes=4096, max_records=128;

inline void put_u32(std::vector<std::uint8_t>& out,std::size_t offset,std::uint32_t value) {
    for(unsigned i=0;i<4;++i)
        out[offset+i]=static_cast<std::uint8_t>(value>>(i*8u));
}

// Local snapshot of the exact native surface only. No live pointers,
// skeleton, transforms, texture contents or native object header.
inline bool encode(std::string_view name,unsigned node,const Mesh& mesh,
                   std::vector<std::uint8_t>& output) {
    if(!valid_model_name(name)||node>=max_nodes||!valid(mesh,{4096,4096})) return false;
    const auto vb=mesh.vertices.size()*sizeof(Vertex),fb=mesh.faces.size()*sizeof(Face);
    std::vector<std::uint8_t> bytes(header_bytes+vb+fb,0);
    std::copy(magic.begin(),magic.end(),bytes.begin());
    std::memcpy(bytes.data()+8,name.data(),name.size());
    put_u32(bytes,28,node);
    put_u32(bytes,32,static_cast<std::uint32_t>(mesh.vertices.size()));
    put_u32(bytes,36,static_cast<std::uint32_t>(mesh.faces.size()));
    // Pinned little-endian Win32 native records; tests check their layout.
    std::memcpy(bytes.data()+header_bytes,mesh.vertices.data(),vb);
    std::memcpy(bytes.data()+header_bytes+vb,mesh.faces.data(),fb);
    output=std::move(bytes);
    return true;
}

} // namespace fw_visual::geometry::capture
