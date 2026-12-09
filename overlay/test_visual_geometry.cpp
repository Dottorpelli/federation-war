#include "fw_visual_geometry_rules.h"
#include <cstdio>
#include <cstdlib>
#include <limits>

using namespace fw_visual::geometry;
namespace {
int checks=0;
void require(bool condition,const char* text) {
    ++checks;
    if(!condition) {std::fprintf(stderr,"FAIL: %s\n",text);std::exit(1);}
}
bool equal(Vec3 a,Vec3 b,float tolerance=1.0e-5f) {return length(a-b)<tolerance;}
Face face(const std::vector<Vertex>& vertices,std::uint32_t a,std::uint32_t b,std::uint32_t c) {
    Face f;f.index={a,b,c};
    f.normal=normalize(cross(vertices[b].position-vertices[a].position,
                            vertices[c].position-vertices[a].position));
    return f;
}
Vertex vertex(Vec3 p,float u=0.f,float v=0.f) {
    Vertex out;out.position=p;out.normal=normalize(p);out.u=u;out.v=v;return out;
}
Mesh sphere() {
    // Invented octahedron projected onto a sphere, once subdivided. Separate
    // face vertices deliberately exercise UV seams and geometric adjacency.
    const std::array<Vec3,6> p{{{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}}};
    const std::array<std::array<unsigned,3>,8> base{{
        {4,0,2},{4,2,1},{4,1,3},{4,3,0},{5,2,0},{5,1,2},{5,3,1},{5,0,3}}};
    Mesh result;
    const auto triangle=[&](Vec3 a,Vec3 b,Vec3 c) {
        const auto start=static_cast<std::uint32_t>(result.vertices.size());
        const float island=static_cast<float>(result.faces.size());
        result.vertices.push_back(vertex(a,island,0.f));
        result.vertices.push_back(vertex(b,island+1.f,0.f));
        result.vertices.push_back(vertex(c,island,1.f));
        result.faces.push_back(face(result.vertices,start,start+1,start+2));
    };
    for(const auto& indices:base) {
        const auto a=p[indices[0]],b=p[indices[1]],c=p[indices[2]];
        const auto ab=normalize(a+b),bc=normalize(b+c),ca=normalize(c+a);
        triangle(a,ab,ca);triangle(ab,b,bc);triangle(ca,bc,c);triangle(ab,bc,ca);
    }
    return result;
}
void geometry_tests() {
    const Mesh source=sphere();
    const auto vertices_before=source.vertices;
    const auto faces_before=source.faces;
    auto detailed=refine(source);
    require(!detailed.faces.empty(),"curved closed mesh receives actual geometry refinement");
    require(detailed.faces.size()>source.faces.size(),"curved faces increase");
    require(detailed.faces.size()<=source.faces.size()*2,"one-pass face growth is capped at two times");
    require(std::memcmp(source.vertices.data(),vertices_before.data(),source.vertices.size()*sizeof(Vertex))==0,
            "source vertices, normals, colors and UVs are untouched");
    require(std::memcmp(source.faces.data(),faces_before.data(),source.faces.size()*sizeof(Face))==0,
            "source faces and material IDs are untouched");
    require(std::memcmp(detailed.vertices.data(),source.vertices.data(),source.vertices.size()*sizeof(Vertex))==0,
            "all original vertices survive byte-for-byte in the draw copy");
    std::map<EdgeKey,unsigned> uses;
    for(const auto& f:detailed.faces) {
        const auto center=(detailed.vertices[f.index[0]].position+detailed.vertices[f.index[1]].position+
                           detailed.vertices[f.index[2]].position)*(1.f/3.f);
        require(dot(center,f.normal)>0,"new face keeps outward winding and correct face normal");
        require(std::abs(length(f.normal)-1.f)<1.0e-5f,"new face normal is normalized");
        for(std::size_t j=0;j<3;++j)
            ++uses[edge_key(detailed.vertices[f.index[j]].position,
                            detailed.vertices[f.index[(j+1)%3]].position)];
    }
    for(const auto& [key,count]:uses) {(void)key;require(count==2,"UV seams remain watertight");}
    for(const auto& v:detailed.vertices) {
        require(dot(v.position,v.position)<=1.00001f,"draw surface stays inside original bounding sphere");
        require(std::abs(v.position.x)<=1&&std::abs(v.position.y)<=1&&std::abs(v.position.z)<=1,
                "draw surface stays inside original bounding box");
        require(v.color==0x00ffffffu,"uniform source color is unchanged");
    }
    bool curved=false;
    for(std::size_t i=source.vertices.size();i<detailed.vertices.size();++i) {
        const auto& v=detailed.vertices[i];
        bool is_midpoint=false;
        for(const auto& f:source.faces) for(std::size_t j=0;j<3;++j)
            if(equal(v.position,(source.vertices[f.index[j]].position+
                                 source.vertices[f.index[(j+1)%3]].position)*0.5f)) is_midpoint=true;
        curved=curved||!is_midpoint;
    }
    require(curved,"new geometry changes a curved contour rather than only adding planar triangles");
    const auto repeated=refine(source);
    require(repeated.vertices.size()==detailed.vertices.size()&&repeated.faces.size()==detailed.faces.size(),
            "refinement is deterministic");
    require(std::memcmp(repeated.vertices.data(),detailed.vertices.data(),detailed.vertices.size()*sizeof(Vertex))==0,
            "repeat has identical geometry and UVs");

    auto seams=source;
    for(std::size_t i=0;i<seams.faces.size();++i) seams.faces[i].material=static_cast<std::uint32_t>(i);
    require(refine(seams).faces.empty(),"material boundaries are not smoothed or split");
    for(std::size_t i=0;i<seams.faces.size();++i) {seams.faces[i].material=0;seams.faces[i].flags=static_cast<std::uint32_t>(i);}
    require(refine(seams).faces.empty(),"face flag boundaries are not smoothed");
    auto invalid=source;invalid.faces[0].index[0]=100000;
    require(refine(invalid).faces.empty(),"invalid indices use native fallback");
    invalid=source;invalid.vertices[0].position.x=std::numeric_limits<float>::quiet_NaN();
    require(refine(invalid).faces.empty(),"nonfinite input uses native fallback");
    invalid=source;invalid.faces[0].index[1]=invalid.faces[0].index[0];
    require(refine(invalid).faces.empty(),"degenerate geometry uses native fallback");
    require(refine(source,{source.vertices.size(),4096}).faces.empty(),"vertex budget cannot be overrun");
    require(refine(source,{4096,source.faces.size()}).faces.empty(),"triangle budget cannot be overrun");
    auto capped=refine(source,{source.vertices.size()+4,source.faces.size()+4});
    require(!capped.faces.empty()&&capped.faces.size()<=source.faces.size()+4&&
            capped.vertices.size()<=source.vertices.size()+4,"small budget produces bounded useful detail");
    const auto second=refine(detailed,{4096,96});
    require(second.faces.empty()||second.faces.size()<=96,"second optional pass respects absolute cap");

    Mesh plane;plane.vertices={vertex({0,0,0}),vertex({1,0,0}),vertex({1,1,0}),vertex({0,1,0})};
    plane.faces={face(plane.vertices,0,1,2),face(plane.vertices,0,2,3)};
    require(refine(plane).faces.empty(),"flat plane is not subdivided without visual improvement");
    Mesh corner=plane;corner.vertices[3].position={0,0,1};
    corner.faces[1]=face(corner.vertices,0,2,3);
    require(refine(corner).faces.empty(),"sharp or open corners retain native geometry");
}
void header_tests() {
    std::array<std::uint8_t,0x7c> original{},copy{};
    for(std::size_t i=0;i<original.size();++i) original[i]=static_cast<std::uint8_t>(i);
    const auto before=original;
    shadow_header(original.data(),copy.data(),900,1700,0x12345678,0x87654321);
    require(original==before,"shadow header does not write into native node");
    for(std::size_t i=0;i<copy.size();++i)
        if(!((i>=0x34&&i<0x3c)||(i>=0x64&&i<0x6c)))
            require(copy[i]==original[i],"parent/child, locators, animation, flags and bounds are unchanged");
    std::uint32_t n=0;std::memcpy(&n,copy.data()+0x34,4);require(n==900,"shadow vertex count");
    std::memcpy(&n,copy.data()+0x38,4);require(n==1700,"shadow triangle count");
    std::memcpy(&n,copy.data()+0x64,4);require(n==0x12345678,"shadow vertex address");
    std::memcpy(&n,copy.data()+0x68,4);require(n==0x87654321,"shadow face address");
    original[0x2c]=4;
    shadow_header(original.data(),copy.data(),900,1700,0x12345678,0x87654321);
    require(copy[0x2c]==4,"per-draw native fade flag is refreshed");
}
}
int main() {
    geometry_tests();header_tests();
    std::printf("Visual geometry: %d invariant checks passed.\n",checks);
    return 0;
}
