#include "fw_visual_geometry_rules.h"
#include <bit>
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
bool same(float a,float b) {
    return std::bit_cast<std::uint32_t>(a)==std::bit_cast<std::uint32_t>(b);
}
void quality_policy_tests() {
    require(effective_passes(1,true)==2,"quality preset upgrades the preserved one-pass default");
    require(effective_passes(1,false)==1,"quality opt-out keeps the preserved one-pass setting");
    require(effective_passes(2,true)==2&&effective_passes(2,false)==2,"custom two-pass setting is preserved");
    require(effective_passes(0,true)==1&&effective_passes(100,true)==2,"pass count retains original safe bounds");
    require(default_lod_distance_percent(true)==200&&default_lod_distance_percent(false)==100,
            "missing LOD setting follows the quality preset");
    require(lod_distance_percent(-1)==100&&lod_distance_percent(250)==200,
            "LOD range has a bounded two-times maximum");
    for(int percent=100;percent<=200;++percent)
        require(lod_distance_percent(percent)==percent,"valid explicit LOD range is preserved");
    for(const float input:{0.f,-0.f,-1.f,1.f,100.f,std::numeric_limits<float>::max(),
            std::numeric_limits<float>::denorm_min(),std::numeric_limits<float>::infinity(),
            -std::numeric_limits<float>::infinity(),std::bit_cast<float>(std::uint32_t{0x7fc12345})}) {
        require(same(lod_distance_squared(input,false,200),input),"disabled geometry keeps exact distance bits");
        require(same(lod_distance_squared(input,true,100),input),"literal 100 percent keeps exact distance bits");
        if(!(input>0.f)||!std::isfinite(input))
            require(same(lod_distance_squared(input,true,200),input),"invalid native distance is unchanged");
        else {
            const float result=lod_distance_squared(input,true,200);
            require(std::isfinite(result)&&result>0.f&&result<=input,"LOD scaling is finite and cannot underflow to zero");
        }
    }
    require(lod_distance_squared(400.f,true,200)==100.f,"twice the range uses one quarter of squared distance");
    require(std::abs(lod_distance_squared(225.f,true,150)-100.f)<0.0001f,
            "custom range scales squared rather than linear distance");
    // Representative six-threshold selector. The native selector is left in
    // place; this verifies level ordering, clamping, and a doubled transition
    // range without claiming these invented values are game constants.
    const auto select=[](float squared,unsigned max_level) {
        const std::array<float,6> thresholds{100.f,400.f,900.f,1600.f,2500.f,3600.f};
        unsigned level=0;
        for(const auto threshold:thresholds) {if(squared<threshold) break;++level;}
        return std::min(level,max_level);
    };
    for(unsigned max_level=0;max_level<=8;++max_level) for(int step=0;step<500;++step) {
        const float distance=static_cast<float>(step)*0.25f,squared=distance*distance;
        const auto native=select(squared,max_level);
        const auto high=select(lod_distance_squared(squared,true,200),max_level);
        require(high<=native,"longer draw range never selects a coarser original LOD");
        require(high==select(squared*0.25f,max_level),"every representative LOD transition doubles its range");
        require(select(lod_distance_squared(squared,false,200),max_level)==native,
                "disabled draw range leaves the selected level unchanged");
    }
}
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
    const auto twice=refine(detailed);
    require(twice.faces.size()>detailed.faces.size()&&twice.faces.size()<=source.faces.size()*4,
            "two useful passes remain at most four times the original faces");
    require(std::memcmp(twice.vertices.data(),source.vertices.data(),source.vertices.size()*sizeof(Vertex))==0,
            "two passes keep all original positions, normals, colors and UVs byte-identical");
    uses.clear();
    for(const auto& f:twice.faces) {
        const auto center=(twice.vertices[f.index[0]].position+twice.vertices[f.index[1]].position+
                           twice.vertices[f.index[2]].position)*(1.f/3.f);
        require(dot(center,f.normal)>0,"second pass preserves outward face winding");
        require(std::abs(length(f.normal)-1.f)<1.0e-5f,"second pass preserves unit face normals");
        for(std::size_t j=0;j<3;++j)
            ++uses[edge_key(twice.vertices[f.index[j]].position,twice.vertices[f.index[(j+1)%3]].position)];
    }
    for(const auto& [key,count]:uses) {(void)key;require(count==2,"two passes keep duplicated UV boundaries watertight");}
    for(const auto& v:twice.vertices) {
        require(dot(v.position,v.position)<=1.00001f,"two passes retain the original bounding sphere");
        require(std::abs(v.position.x)<=1&&std::abs(v.position.y)<=1&&std::abs(v.position.z)<=1,
                "two passes retain the original bounding box");
    }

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
    quality_policy_tests();geometry_tests();header_tests();
    std::printf("Visual geometry: %d invariant checks passed.\n",checks);
    return 0;
}
