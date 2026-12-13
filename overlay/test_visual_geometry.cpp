#include "fw_visual_geometry_cache.h"
#include "fw_model_focus.h"
#include "fw_model_capture_wire.h"
#include "fw_model_replacement_wire.h"
#include "fw_remastered_models.h"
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
void cache_tests() {
    // All keys and data are synthetic. A cache hit must not invoke the
    // expensive reconstruction path, even when the result is native-only.
    const auto source=sphere();
    const auto detail=refine(source);
    require(!detail.faces.empty(),"cache fixture has refined geometry");
    const auto bytes=detail.vertices.size()*sizeof(Vertex)+detail.faces.size()*sizeof(Face);
    int keys[4]{};
    const SourceIdentity identity{source.vertices.data(),source.faces.data(),
        static_cast<std::uint32_t>(source.vertices.size()),static_cast<std::uint32_t>(source.faces.size())};
    unsigned builds=0;
    const auto build=[&] {++builds;return detail;};
    const auto empty=[&] {++builds;return Mesh{};};
    MeshCache cache(bytes*2,4);
    const auto* first=cache.get(&keys[0],identity,build);
    require(first&&builds==1&&cache.bytes()==bytes,"first draw builds once");
    for(int draw=0;draw<10000;++draw)
        require(cache.get(&keys[0],identity,build)==first,"repeated draws use stable refined data");
    require(builds==1,"10000 cached draws require zero extra refinements");
    require(cache.get(&keys[1],identity,build)!=nullptr&&builds==2,"second surface cached");
    require(cache.bytes()==bytes*2&&cache.size()==2,"byte and node accounting");
    cache.erase(&keys[1]);
    require(cache.get(&keys[0],identity,build)==first&&builds==2,
            "individual node invalidation preserves other surface");
    require(cache.get(&keys[1],identity,empty)==nullptr&&builds==3,"native fallback is cached");
    require(cache.get(&keys[1],identity,empty)==nullptr&&builds==3,"native fallback not rebuilt");
    auto replaced=identity;replaced.face_count+=1;
    require(cache.get(&keys[1],replaced,build)!=nullptr&&builds==4,"changed source identity rebuilds");
    require(cache.bytes()==bytes*2,"identity replacement accounts for new mesh once");
    cache.clear();
    require(cache.bytes()==0&&cache.size()==0,"global lifetime reset releases all data");
    require(cache.get(&keys[0],identity,build)!=nullptr&&builds==5,"same addresses after reset rebuild");

    // With less than one mesh left, reject once and reuse the budget
    // decision until reclamation creates enough room.
    MeshCache bounded(bytes+bytes/2,4);
    require(bounded.get(&keys[0],identity,build)!=nullptr,"bounded first mesh");
    require(bounded.get(&keys[1],identity,build)==nullptr,"budget rejects second mesh");
    const unsigned blocked_builds=builds;
    for(int draw=0;draw<1000;++draw)
        require(bounded.get(&keys[1],identity,build)==nullptr,"budget fallback retained");
    require(builds==blocked_builds&&bounded.bytes()==bytes&&bounded.size()==2,
            "budget rejection avoids repeated reconstruction without charging bytes");
    bounded.erase(&keys[0]);
    require(bounded.get(&keys[1],identity,build)!=nullptr&&builds==blocked_builds+1,
            "previously blocked surface retries when enough space is available");
    MeshCache capped(bytes*4,1);
    require(capped.get(&keys[0],identity,empty)==nullptr&&capped.size()==1,"native entries count toward node cap");
    const unsigned capped_builds=builds;
    require(capped.get(&keys[1],identity,build)==nullptr&&builds==capped_builds,
            "node cap rejects before construction");
    capped.erase(&keys[0]);
    require(capped.get(&keys[1],identity,build)!=nullptr,"node slot reusable after erasure");
}
void focus_tests() {
    const ModelFocus normal;
    require(!normal.active()&&normal.passes_for(2,"anything")==2,"default keeps existing model policy");
    const ModelFocus selected{"Test Trooper",1,false};
    require(selected.active()&&selected.passes_for(2,"test trooper")==1,"exact case-insensitive model override");
    require(selected.passes_for(2,"Test Trooper XL")==2,"prefix is not a match");
    const ModelFocus isolated{"Test Trooper",2,true};
    require(isolated.passes_for(1,"Test Trooper")==2&&isolated.passes_for(2,"Other")==0,
            "focus-only comparison isolates exact model");
    const ModelFocus classic{"Test Trooper",0,false};
    require(classic.passes_for(2,"Test Trooper")==0&&classic.passes_for(2,"Other")==2,
            "selected model can retain native geometry");
    for(const auto name:{""," invalid","invalid ","bad=name","bad;name","bad\"name","012345678901234567890"}) {
        const ModelFocus invalid{name,2,true};
        require(!invalid.active()&&invalid.passes_for(2,"Other")==2,
                "invalid focus cannot disable existing geometry");
    }
    const ModelFocus invalid_passes{"Test Trooper",3,true};
    require(!invalid_passes.active()&&invalid_passes.passes_for(2,"Other")==2,"invalid passes keep default");
    const std::array<char,20> field{{'1','2','3','4','5','6','7','8','9','0',
                                     '1','2','3','4','5','6','7','8','9','0'}};
    require(model_name(field.data())=="12345678901234567890","full native field is bounded");
    require(model_name("short")=="short"&&model_name(nullptr).empty(),"native name termination");
    const ModelFocus max_name{model_name(field.data()),2,true};
    require(max_name.active()&&max_name.passes_for(1,model_name(field.data()))==2,
            "maximum native name accepted");
    auto source=sphere();
    const auto detail=refine(source);
    MeshCache cache;
    int key=0,builds=0;
    SourceIdentity identity{source.vertices.data(),source.faces.data(),
        static_cast<std::uint32_t>(source.vertices.size()),static_cast<std::uint32_t>(source.faces.size()),1};
    const auto build=[&]{++builds;return detail;};
    require(cache.get(&key,identity,build)&&builds==1,"first focus policy cached");
    require(cache.get(&key,identity,build)&&builds==1,"same policy cache reused");
    identity.passes=2;
    require(cache.get(&key,identity,build)&&builds==2,"policy change cannot reuse incompatible mesh");
}

void capture_wire_tests() {
    const auto mesh=sphere();
    std::vector<std::uint8_t> bytes;
    require(capture::encode("Synthetic Trooper",7,mesh,bytes),"local snapshot encoding");
    require(bytes.size()==capture::header_bytes+mesh.vertices.size()*sizeof(Vertex)+
            mesh.faces.size()*sizeof(Face),"snapshot has only bounded surface records");
    require(std::equal(capture::magic.begin(),capture::magic.end(),bytes.begin()),"snapshot magic");
    require(std::memcmp(bytes.data()+8,"Synthetic Trooper",17)==0&&bytes[25]==0,
            "snapshot name and zero padding");
    require(bytes[28]==7&&bytes[29]==0&&bytes[30]==0&&bytes[31]==0,"little-endian node identity");
    const auto vb=mesh.vertices.size()*sizeof(Vertex);
    require(std::memcmp(bytes.data()+capture::header_bytes,mesh.vertices.data(),vb)==0,
            "native vertex records exact");
    require(std::memcmp(bytes.data()+capture::header_bytes+vb,mesh.faces.data(),
                        mesh.faces.size()*sizeof(Face))==0,"native face records exact");
    const auto before=bytes;
    require(!capture::encode("Invalid;name",7,mesh,bytes)&&bytes==before,
            "invalid capture name cannot publish output");
    require(!capture::encode("Synthetic Trooper",capture::max_nodes,mesh,bytes)&&bytes==before,
            "out-of-range capture node rejected");
    auto invalid=mesh;invalid.faces[0].index[0]=100000;
    require(!capture::encode("Synthetic Trooper",7,invalid,bytes)&&bytes==before,
            "invalid source surface cannot publish output");
}

std::vector<std::uint8_t> replacement_fixture(const Mesh& donor,const Mesh& candidate,
                                                const std::vector<replacement::Triangle>& triangles) {
    std::vector<std::uint8_t> bytes(replacement::header_bytes,0);
    std::copy(replacement::magic.begin(),replacement::magic.end(),bytes.begin());
    constexpr char name[]="Synthetic Trooper";
    std::memcpy(bytes.data()+8,name,sizeof(name)-1u);
    capture::put_u32(bytes,28,7);
    capture::put_u32(bytes,32,static_cast<std::uint32_t>(donor.vertices.size()));
    capture::put_u32(bytes,36,static_cast<std::uint32_t>(donor.faces.size()));
    capture::put_u32(bytes,40,static_cast<std::uint32_t>(candidate.vertices.size()));
    capture::put_u32(bytes,44,static_cast<std::uint32_t>(triangles.size()));
    const auto append=[&](const auto& records) {
        const auto* begin=reinterpret_cast<const std::uint8_t*>(records.data());
        bytes.insert(bytes.end(),begin,begin+records.size()*sizeof(records[0]));
    };
    append(donor.vertices);append(donor.faces);append(candidate.vertices);append(triangles);
    return bytes;
}
void replacement_tests() {
    Mesh source;
    source.vertices={vertex({0,0,0}),vertex({1,0,0}),vertex({1,1,0}),vertex({0,1,0})};
    for(auto& v:source.vertices) v.normal={0,0,1};
    source.faces={face(source.vertices,0,1,2),face(source.vertices,0,2,3)};
    source.faces[0].material=7;source.faces[0].flags=1;
    source.faces[1].material=9;source.faces[1].flags=2;
    Mesh candidate=source;
    candidate.vertices.push_back(vertex({.5f,.5f,0}));
    candidate.vertices.back().normal={0,0,1};
    const std::vector<replacement::Triangle> tris{{0,{0,1,4}},{0,{1,2,4}},
                                                 {1,{0,4,3}},{1,{4,2,3}}};
    const auto bytes=replacement_fixture(source,candidate,tris);
    Mesh live=source;
    live.faces[0].material=101;live.faces[1].material=203;
    const auto original=live;
    Mesh output;
    require(replacement::decode_and_bind(bytes,"synthetic trooper",7,live,{4096,4096},output),
            "replacement accepts exact geometry with new session materials");
    require(output.vertices.size()==5&&output.faces.size()==4&&output.faces[0].material==101&&
            output.faces[3].material==203&&output.faces[3].flags==2,
            "replacement binds current material and original flags");
    require(std::memcmp(live.faces.data(),original.faces.data(),live.faces.size()*sizeof(Face))==0,
            "replacement never mutates live faces");
    const auto saved=output;
    const auto reject=[&](const std::vector<std::uint8_t>& data,const Mesh& current,
                          std::string_view model="Synthetic Trooper",unsigned node=7,Limits limits={4096,4096}) {
        require(!replacement::decode_and_bind(data,model,node,current,limits,output),"incompatible replacement rejected");
        require(output.vertices.size()==saved.vertices.size()&&output.faces.size()==saved.faces.size()&&
                std::memcmp(output.faces.data(),saved.faces.data(),saved.faces.size()*sizeof(Face))==0,
                "rejection leaves prior output unchanged");
    };
    reject(bytes,live,"Other");reject(bytes,live,"Synthetic Trooper",8);
    reject(bytes,live,"Synthetic Trooper",7,{4,4096});
    auto bad=bytes;bad.pop_back();reject(bad,live);
    bad=bytes;bad.push_back(0);reject(bad,live);
    bad=bytes;bad[0]=0;reject(bad,live);
    bad=bytes;capture::put_u32(bad,40,4097);reject(bad,live);
    auto changed=live;changed.vertices[0].u=.25f;reject(bytes,changed);
    changed=live;changed.faces[0].flags=4;reject(bytes,changed);
    changed=live;changed.faces[1].material=101;reject(bytes,changed);
    auto edited=candidate;edited.vertices[4].position.x=2.f;
    reject(replacement_fixture(source,edited,tris),live);
    edited=candidate;edited.vertices[4].normal={0,0,0};
    reject(replacement_fixture(source,edited,tris),live);
    auto invalid=tris;invalid[0].donor=20;reject(replacement_fixture(source,candidate,invalid),live);
    invalid=tris;std::swap(invalid[0].index[0],invalid[0].index[1]);
    reject(replacement_fixture(source,candidate,invalid),live);
    invalid=tris;invalid[0].index[0]=100;reject(replacement_fixture(source,candidate,invalid),live);
    invalid=tris;invalid.push_back(invalid.front());reject(replacement_fixture(source,candidate,invalid),live);
    invalid=tris;invalid.resize(2);reject(replacement_fixture(source,candidate,invalid),live);
    MeshCache cache;
    int key=0,builds=0;
    SourceIdentity id{live.vertices.data(),live.faces.data(),4,2,2,false};
    const auto build=[&]{++builds;return saved;};
    require(cache.get(&key,id,build)&&builds==1,"native policy cached");
    id.replacement=true;
    require(cache.get(&key,id,build)&&builds==2,"authored policy has separate cache identity");
}

void remastered_tests() {
    namespace r=fw_visual::geometry::remastered;
    const Vec3 x{1,0,0},y{0,1,0},z{0,0,1},diagonal{4,.125f,0};
    require(std::abs(corner_angle(x,y)-corner_angle(x,diagonal)-corner_angle(diagonal,y))<1.e-6f,
            "subdividing a fan leaves its angular weight unchanged");
    const Vec3 tilt=normalize({.12f,.1f,1.f});
    const Vec3 fit=surface_normal(z,tilt,tilt,x,.8f);
    require(std::abs(length(fit)-1.f)<1.e-6f&&std::abs(fit.x)<1.e-6f&&fit.y>0.f&&fit.y<tilt.y,
            "surface fit removes along-edge slope and blends only part of the correction");
    require(point(surface_normal(z,x,y,x,.8f))==point(z)&&
            point(surface_normal(z,y,y,x,.8f))==point(z)&&
            point(surface_normal(z,x,x,x,.8f))==point(z),
            "sharp, misoriented or unsupported fits preserve authored normals");
    require(!r::base_curve(r::Family::none).angle_weighted&&!r::curve(r::Family::none).angle_weighted,
            "unreviewed models retain legacy weights");
    require(r::family("tcapmamanims")==r::Family::cap_trooper&&
            r::family("TCAPFEMANIMS")==r::Family::cap_trooper&&
            r::family("tcapmahsetup")==r::Family::cap_trooper&&
            r::family("tcapfehsetup")==r::Family::cap_trooper,"exact Cap Trooper keys");
    require(r::family("cwarm")==r::Family::warrior&&r::family("Tanker")==r::Family::tanker,
            "exact reviewed bug keys");
    for(auto name:{"","tcap","tcapmamanims_extra","crwarm","tanker_gib","h1_wlr1m","hopper","cwarm2"})
        require(r::family(name)==r::Family::none,"unreviewed model key has old behavior");
    require(r::selected(true,false,2,"cwarm")==r::Family::warrior,"HD profile selects target");
    require(r::selected(false,false,2,"cwarm")==r::Family::none&&
            r::selected(true,true,2,"cwarm")==r::Family::none&&
            r::selected(true,false,1,"cwarm")==r::Family::none,"Classic and explicit focus/pass settings retain prior path");
    const auto source=sphere();
    const auto first=refine(source),baseline=refine(first);
    require(!baseline.faces.empty(),"synthetic donor baseline valid");
    const auto repeat=refine(first,{4096,4096},CurvePolicy{});
    require(repeat.vertices.size()==baseline.vertices.size()&&repeat.faces.size()==baseline.faces.size()&&
            std::memcmp(repeat.vertices.data(),baseline.vertices.data(),baseline.vertices.size()*sizeof(Vertex))==0&&
            std::memcmp(repeat.faces.data(),baseline.faces.data(),baseline.faces.size()*sizeof(Face))==0,
            "default policy retains previous refinement path");
    for(const auto family:{r::Family::cap_trooper,r::Family::warrior,r::Family::tanker}) {
        const auto base=r::base_curve(family);
        require(base.angle_weighted&&r::curve(family).angle_weighted,"weighted profile on all targeted passes");
        const auto pass1=refine(source,{},base),pass2=refine(pass1,{},base);
        const auto final_mesh=r::extra(pass2,source.faces.size(),family,{});
        require(!pass2.faces.empty()&&!final_mesh.faces.empty()&&
                final_mesh.faces.size()<=source.faces.size()*r::multiplier(family)&&
                std::memcmp(final_mesh.vertices.data(),source.vertices.data(),source.vertices.size()*sizeof(Vertex))==0,
                "full targeted path preserves the input vertex prefix and face budget");
        std::map<EdgeKey,unsigned> adjacency;
        for(const auto& f:final_mesh.faces) {
            for(unsigned j=0;j<3u;++j)
                ++adjacency[edge_key(final_mesh.vertices[f.index[j]].position,
                    final_mesh.vertices[f.index[(j+1u)%3u]].position)];
        }
        for(const auto& e:adjacency) require(e.second==2,"full targeted path preserves UV seam closure");
        for(const auto& v:final_mesh.vertices)
            require(dot(v.position,v.position)<=1.00001f&&std::abs(length(v.normal)-1.f)<1.e-5f&&
                    dot(v.position,v.normal)>.75f,"weighted model retains bounds, unit length and orientation");
        auto legacy_rule=r::curve(family);
        legacy_rule.angle_weighted=false;
        // A regular sphere has exact radial normals on symmetric edges.
        // Shear the fixture to exercise correction on all profiles.
        auto uneven=baseline;
        for(auto& v:uneven.vertices) v.position.x+=v.position.y*.16f+v.position.z*.09f;
        const auto legacy=refine(uneven,{4096,source.faces.size()*r::multiplier(family)},legacy_rule);
        const auto weighted=r::extra(uneven,source.faces.size(),family,{4096,4096});
        const auto candidate=r::extra(baseline,source.faces.size(),family,{4096,4096});
        require(weighted.vertices.size()==legacy.vertices.size(),"same density for the same final-pass input");
        bool new_shape=false,new_normals=false;
        for(std::size_t j=uneven.vertices.size();j<weighted.vertices.size();++j) {
            if(length(weighted.vertices[j].position-legacy.vertices[j].position)>1.e-5f) new_shape=true;
            if(length(weighted.vertices[j].normal-legacy.vertices[j].normal)>1.e-5f) new_normals=true;
        }
        require(new_shape&&new_normals,"both generated geometry and shading respond to corner weighting");
        require(!candidate.faces.empty()&&candidate.faces.size()>baseline.faces.size(),
                "targeted final pass produces additional curved triangles");
        require(candidate.faces.size()<=source.faces.size()*r::multiplier(family)&&
                candidate.vertices.size()<=4096u&&candidate.faces.size()<=4096u,
                "targeted face multiplier and original absolute driver caps");
        require(std::memcmp(candidate.vertices.data(),baseline.vertices.data(),baseline.vertices.size()*sizeof(Vertex))==0,
                "all source and preceding refined vertices stay exact");
        std::map<EdgeKey,unsigned> uses;
        for(const auto& f:candidate.faces) {
            require(dot(f.normal,(candidate.vertices[f.index[0]].position+
                candidate.vertices[f.index[1]].position+candidate.vertices[f.index[2]].position)*(1.f/3.f))>0.f,
                "new triangle retains outward orientation");
            for(unsigned j=0;j<3u;++j)
                ++uses[edge_key(candidate.vertices[f.index[j]].position,
                    candidate.vertices[f.index[(j+1u)%3u]].position)];
        }
        for(const auto& [key,count]:uses) {(void)key;require(count==2,"no cracks at split UV seams");}
        for(const auto& v:candidate.vertices)
            require(dot(v.position,v.position)<=1.00001f&&std::abs(v.position.x)<=1&&
                    std::abs(v.position.y)<=1&&std::abs(v.position.z)<=1,"native sphere and box bounds");
        require(r::extra(baseline,source.faces.size(),family,{4096,baseline.faces.size()}).faces.empty(),
                "no extra pass when existing triangle cap is reached");
        auto protected_faces=baseline;
        for(std::size_t j=0;j<protected_faces.faces.size();++j)
            protected_faces.faces[j].reserved=static_cast<std::uint32_t>(j);
        require(r::extra(protected_faces,source.faces.size(),family,{4096,4096}).faces.empty(),
                "final pass preserves reserved-word seams");
    }
    require(r::extra(baseline,source.faces.size(),r::Family::none,{4096,4096}).faces.empty(),
            "unreviewed assets do not receive a targeted final pass");
    MeshCache cache;
    int node=0,builds=0;
    SourceIdentity id{source.vertices.data(),source.faces.data(),
        static_cast<std::uint32_t>(source.vertices.size()),static_cast<std::uint32_t>(source.faces.size()),2,false};
    const auto builder=[&]{++builds;return baseline;};
    require(cache.get(&node,id,builder)&&builds==1,"baseline cached");
    id.remastered_family=static_cast<unsigned>(r::Family::warrior);
    require(cache.get(&node,id,builder)&&builds==2,"family identity invalidates incompatible cache entry");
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
    quality_policy_tests();geometry_tests();cache_tests();focus_tests();capture_wire_tests();replacement_tests();remastered_tests();header_tests();
    std::printf("Visual geometry: %d invariant checks passed.\n",checks);
    return 0;
}
