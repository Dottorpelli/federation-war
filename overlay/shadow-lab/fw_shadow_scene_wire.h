#pragma once
// Local diagnostic capture format shared by the Win32 draw adapter and
// the offline shadow lab. Only posed world-space triangle positions.
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace fw031::shadow_scene {

inline constexpr std::array<std::uint8_t,8> magic{{'F','W','S','C','E','0','0','1'}};
inline constexpr unsigned triangle_cap=65536,node_cap=4096,vertex_work_cap=262144,face_work_cap=131072;
inline constexpr std::array<std::uint8_t,8> magic_terrain{{'F','W','S','C','E','0','0','2'}};
inline constexpr std::array<std::uint8_t,8> magic_world{{'F','W','S','C','E','0','0','3'}};
inline constexpr unsigned header_bytes=64,terrain_header_bytes=68,world_header_bytes=128,triangle_bytes=36;
inline constexpr std::size_t max_file_bytes=world_header_bytes+static_cast<std::size_t>(triangle_cap)*triangle_bytes;
inline constexpr unsigned truncated=1u,invalid_node=2u,terrain_cropped=4u,terrain_unavailable=8u,
    static_cropped=16u,static_unavailable=32u;
inline constexpr unsigned static_triangle_cap=16384,static_tree_cap=4096,static_instance_cap=512;
inline constexpr unsigned terrain_cell_cap=4096,terrain_axis_cap=64;
inline constexpr unsigned terrain_triangle_cap=terrain_cell_cap*2u;
// An explicit local request permits one successful snapshot per process.
// An empty/too-small frame is not success. Retry slowly in real time,
// independent of the frame rate, and stop after a bounded number of tries.
inline constexpr unsigned capture_attempt_cap=64;
inline constexpr std::uint64_t capture_retry_ms=3000;
inline constexpr unsigned default_min_triangles=1024;
struct CaptureSchedule {
    unsigned target=60,minimum=default_min_triangles,attempts=0;
    std::uint64_t passes=0,last_attempt=0;
    bool complete=false;
    bool due(std::uint64_t now) noexcept {
        if(complete||attempts>=capture_attempt_cap) return false;
        if(passes!=(std::numeric_limits<std::uint64_t>::max)()) ++passes;
        if(passes<target||(attempts&&(now<last_attempt||now-last_attempt<capture_retry_ms))) return false;
        last_attempt=now;++attempts;return true;
    }
    bool enough(std::size_t triangles) const noexcept {
        return triangles>=minimum&&triangles<=triangle_cap;
    }
    void finish() noexcept {complete=true;}
    bool exhausted() const noexcept {return !complete&&attempts>=capture_attempt_cap;}
};

struct Point {float x=0,y=0,z=0;};
using Triangle=std::array<Point,3>;
struct Projection {
    float near_distance=0,far_distance=0,tan_vertical=0,aspect=0;
    bool absent() const noexcept {return near_distance==0&&far_distance==0&&tan_vertical==0&&aspect==0;}
    bool valid() const noexcept {
        return std::isfinite(near_distance)&&std::isfinite(far_distance)&&
               std::isfinite(tan_vertical)&&std::isfinite(aspect)&&near_distance>=.01f&&
               far_distance<=1.e5f&&far_distance-near_distance>=.01f&&
               tan_vertical>=.044f&&tan_vertical<=3.73f&&aspect>=.1f&&aspect<=8.f;
    }
};
struct LightEvidence {
    unsigned roots=0,lit_roots=0,selected=0,usable=0;
    Point ray{};
    float score=0;
};
struct Scene {
    Point camera{},forward{},up{};
    unsigned nodes_seen=0,nodes_saved=0,faces_filtered=0,flags=0;
    std::vector<Triangle> triangles;
    unsigned terrain_triangles=0; // suffix, after all model triangles
    bool extended=false;
    unsigned static_triangles=0,static_nodes=0,static_visited=0;
    Projection projection{};
    LightEvidence lights{};
    std::size_t model_triangles() const noexcept {return triangles.size()-terrain_triangles;}
    std::size_t dynamic_triangles() const noexcept {return model_triangles()-static_triangles;}
};
inline bool finite(Point p) noexcept {
    constexpr float limit=1.0e6f;
    return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z)&&
           std::abs(p.x)<=limit&&std::abs(p.y)<=limit&&std::abs(p.z)<=limit;
}
inline double dot(Point a,Point b) noexcept {
    return static_cast<double>(a.x)*b.x+static_cast<double>(a.y)*b.y+static_cast<double>(a.z)*b.z;
}
inline bool valid_camera(const Scene& s) noexcept {
    return finite(s.camera)&&finite(s.forward)&&finite(s.up)&&
           std::abs(dot(s.forward,s.forward)-1.0)<.005&&
           std::abs(dot(s.up,s.up)-1.0)<.005&&std::abs(dot(s.forward,s.up))<.005;
}
inline Point minus(Point a,Point b) noexcept {return {a.x-b.x,a.y-b.y,a.z-b.z};}
inline Point cross(Point a,Point b) noexcept {
    return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
}
inline Point unit(Point p) noexcept {
    if(!finite(p)) return {};
    const auto length=std::sqrt(dot(p,p));
    if(!std::isfinite(length)||length<1.e-6) return {};
    return {static_cast<float>(p.x/length),static_cast<float>(p.y/length),static_cast<float>(p.z/length)};
}
struct Plane {Point normal{},point{};};
inline bool valid_plane(Plane p) noexcept {
    const auto n=dot(p.normal,p.normal);
    return finite(p.normal)&&finite(p.point)&&n>=.98&&n<=1.02;
}
// GetSystemRenderState normals at +0x6c, points +0x4ec are used
// by the original world-space sphere cull. Recover a symmetric
// frustum only if all four side planes agree and pass through the eye.
inline Projection recover_projection(const Scene& s,std::span<const Plane> planes,
                                    float near_distance,float far_distance) noexcept {
    if(!valid_camera(s)||planes.size()<4||planes.size()>32) return {};
    const auto f=unit(s.forward),up=unit(s.up),right=unit(cross(f,up));
    std::array<double,4> sides{};
    std::array<bool,4> found{};
    for(auto p:planes) {
        if(!valid_plane(p)) return {};
        const auto n=unit(p.normal);
        const double x=dot(n,right),y=dot(n,up),z=dot(n,f);
        if(z<=.001||std::abs(dot(n,minus(s.camera,p.point)))>.25) continue;
        unsigned index=4;double tangent=0;
        if(std::abs(y)<.015&&std::abs(x)>.05) {
            index=x>0?0u:1u;tangent=z/std::abs(x);
        } else if(std::abs(x)<.015&&std::abs(y)>.05) {
            index=y>0?2u:3u;tangent=z/std::abs(y);
        }
        if(index==4||!std::isfinite(tangent)||tangent<.01||tangent>8.) continue;
        if(found[index]&&std::abs(sides[index]-tangent)>.01*std::max(sides[index],tangent)) return {};
        sides[index]=tangent;found[index]=true;
    }
    for(bool present:found) if(!present) return {};
    if(std::abs(sides[0]-sides[1])>.02*std::max(sides[0],sides[1])||
       std::abs(sides[2]-sides[3])>.02*std::max(sides[2],sides[3])) return {};
    const auto h=(sides[0]+sides[1])*.5,v=(sides[2]+sides[3])*.5;
    Projection result{near_distance,far_distance,static_cast<float>(v),static_cast<float>(h/v)};
    return result.valid()?result:Projection{};
}
inline bool sphere_visible(Point centre,float radius,std::span<const Plane> planes) noexcept {
    if(!finite(centre)||!std::isfinite(radius)||radius<0||radius>1.e6f||planes.empty()||planes.size()>32) return false;
    for(const auto p:planes) {
        if(!valid_plane(p)) return false;
        if(dot(unit(p.normal),minus(centre,p.point)) < -static_cast<double>(radius)) return false;
    }
    return true;
}
inline bool static_class(std::string_view name) noexcept {
    for(const std::string_view known:{"Building","Building Damaged","Bridge","Bridge Damaged",
        "Tree","Tree Damaged","Rock","Fort Wall","Fort Wall Broken","Fort Corner","Fort Gate",
        "Fort Ramp","Parapet","Maze Wall","Vertical Gate","Horizontal Gate","Gate Damaged",
        "Ammo Dump","Ammo Door","Heli Pad","Statue","Light Tower","Laser Fencing Post"})
        if(name==known) return true;
    return false;
}
inline bool valid_lights(const LightEvidence& l) noexcept {
    if(l.roots>node_cap||l.lit_roots>l.roots||l.selected>l.lit_roots*4u||l.usable>l.selected||
       !finite(l.ray)||!std::isfinite(l.score)) return false;
    if(!l.usable) return l.score==0&&dot(l.ray,l.ray)==0;
    return l.score>0&&l.score<=1.e6f&&std::abs(dot(l.ray,l.ray)-1.)<.005&&l.ray.z<-.05f;
}
inline void record_light(LightEvidence& l,Point centre,Point source,Point rgb,float attenuation) noexcept {
    // Diagnostic tangent of a selected local light, not a global sun.
    if(!finite(centre)||!finite(source)||!finite(rgb)||!std::isfinite(attenuation)||
       rgb.x<0||rgb.y<0||rgb.z<0||attenuation<=0||attenuation>1.001f) return;
    const auto ray=unit(minus(centre,source));
    const auto score=static_cast<float>(attenuation*(.2126*rgb.x+.7152*rgb.y+.0722*rgb.z));
    if(ray.z>=-.05f||!std::isfinite(score)||score<=0||score>1.e6f) return;
    ++l.usable;
    if(score>l.score) {l.score=score;l.ray=ray;}
}
inline bool valid(const Scene& s) noexcept {
    if(!valid_camera(s)||s.triangles.empty()||s.triangles.size()>triangle_cap||
       s.nodes_seen>node_cap||!s.nodes_saved||s.nodes_saved>s.nodes_seen||
       s.terrain_triangles>=s.triangles.size()||s.terrain_triangles>terrain_triangle_cap||
       (s.terrain_triangles&1u)||s.nodes_saved>s.model_triangles()||
       s.faces_filtered>face_work_cap||
       (s.flags&~(truncated|invalid_node|terrain_cropped|terrain_unavailable|static_cropped|static_unavailable))||
       ((s.flags&terrain_unavailable)&&s.terrain_triangles)||
       s.static_triangles>=s.model_triangles()||s.static_triangles>static_triangle_cap||
       s.static_nodes>s.nodes_saved||s.static_nodes>s.static_triangles||
       s.static_visited>static_tree_cap||s.static_nodes>static_instance_cap||
       ((s.static_triangles==0)!=(s.static_nodes==0))||
       (!s.projection.absent()&&!s.projection.valid())||!valid_lights(s.lights)||
       (!s.extended&&(s.static_triangles||s.static_nodes||s.static_visited||!s.projection.absent()||
                     s.lights.roots||(s.flags&(static_cropped|static_unavailable))))) return false;
    for(const auto& tri:s.triangles) for(const auto p:tri) if(!finite(p)) return false;
    return true;
}
inline void put(std::vector<std::uint8_t>& out,std::uint32_t n) {
    for(unsigned i=0;i<4u;++i) out.push_back(static_cast<std::uint8_t>(n>>(i*8u)));
}
inline void put(std::vector<std::uint8_t>& out,Point p) {
    put(out,std::bit_cast<std::uint32_t>(p.x));
    put(out,std::bit_cast<std::uint32_t>(p.y));
    put(out,std::bit_cast<std::uint32_t>(p.z));
}
inline std::uint32_t get(std::span<const std::uint8_t> in,std::size_t& offset) {
    std::uint32_t value=0;
    for(unsigned i=0;i<4u;++i) value|=static_cast<std::uint32_t>(in[offset++])<<(i*8u);
    return value;
}
inline Point get_point(std::span<const std::uint8_t> in,std::size_t& offset) {
    const float x=std::bit_cast<float>(get(in,offset));
    const float y=std::bit_cast<float>(get(in,offset));
    const float z=std::bit_cast<float>(get(in,offset));
    return {x,y,z};
}
inline bool encode(const Scene& scene,std::vector<std::uint8_t>& output) {
    if(!valid(scene)) return false;
    std::vector<std::uint8_t> bytes;
    const bool terrain_format=scene.terrain_triangles||(scene.flags&(terrain_cropped|terrain_unavailable));
    const auto& tag=scene.extended?magic_world:(terrain_format?magic_terrain:magic);
    bytes.reserve((scene.extended?world_header_bytes:(terrain_format?terrain_header_bytes:header_bytes))+
                  scene.triangles.size()*triangle_bytes);
    bytes.insert(bytes.end(),tag.begin(),tag.end());
    put(bytes,static_cast<std::uint32_t>(scene.triangles.size()));
    put(bytes,scene.nodes_seen);put(bytes,scene.nodes_saved);put(bytes,scene.faces_filtered);put(bytes,scene.flags);
    put(bytes,scene.camera);put(bytes,scene.forward);put(bytes,scene.up);
    if(terrain_format||scene.extended) put(bytes,scene.terrain_triangles);
    if(scene.extended) {
        put(bytes,scene.static_triangles);put(bytes,scene.static_nodes);put(bytes,scene.static_visited);
        for(float value:{scene.projection.near_distance,scene.projection.far_distance,
                         scene.projection.tan_vertical,scene.projection.aspect})
            put(bytes,std::bit_cast<std::uint32_t>(value));
        put(bytes,scene.lights.roots);put(bytes,scene.lights.lit_roots);
        put(bytes,scene.lights.selected);put(bytes,scene.lights.usable);
        put(bytes,scene.lights.ray);put(bytes,std::bit_cast<std::uint32_t>(scene.lights.score));
    }
    for(const auto& tri:scene.triangles) for(const auto p:tri) put(bytes,p);
    output=std::move(bytes);return true;
}
inline bool decode(std::span<const std::uint8_t> bytes,Scene& output) {
    if(bytes.size()<header_bytes||bytes.size()>max_file_bytes) return false;
    const bool world_format=std::equal(magic_world.begin(),magic_world.end(),bytes.begin());
    const bool terrain_format=std::equal(magic_terrain.begin(),magic_terrain.end(),bytes.begin());
    if(!world_format&&!terrain_format&&!std::equal(magic.begin(),magic.end(),bytes.begin())) return false;
    std::size_t offset=magic.size();
    const auto count=get(bytes,offset);
    const auto header=world_format?world_header_bytes:(terrain_format?terrain_header_bytes:header_bytes);
    if(!count||count>triangle_cap||bytes.size()!=header+static_cast<std::size_t>(count)*triangle_bytes)
        return false;
    Scene next;
    next.nodes_seen=get(bytes,offset);next.nodes_saved=get(bytes,offset);
    next.faces_filtered=get(bytes,offset);next.flags=get(bytes,offset);
    next.camera=get_point(bytes,offset);next.forward=get_point(bytes,offset);next.up=get_point(bytes,offset);
    if(terrain_format||world_format) next.terrain_triangles=get(bytes,offset);
    else if(next.flags&(terrain_cropped|terrain_unavailable)) return false;
    if(world_format) {
        next.extended=true;
        next.static_triangles=get(bytes,offset);next.static_nodes=get(bytes,offset);next.static_visited=get(bytes,offset);
        const auto scalar=[&]{return std::bit_cast<float>(get(bytes,offset));};
        next.projection={scalar(),scalar(),scalar(),scalar()};
        next.lights.roots=get(bytes,offset);next.lights.lit_roots=get(bytes,offset);
        next.lights.selected=get(bytes,offset);next.lights.usable=get(bytes,offset);
        next.lights.ray=get_point(bytes,offset);next.lights.score=scalar();
    }
    next.triangles.resize(count);
    for(auto& tri:next.triangles) for(auto& p:tri) p=get_point(bytes,offset);
    if(!valid(next)) return false;
    output=std::move(next);return true;
}
// Read-only full-resolution native height grid (not the adaptive draw LOD).
// Pinned grid_tri_height_544540: x/y = grid index * step, first float of
// each 16-byte vertex is height; odd cells split along (10)-(01).
struct TerrainGrid {
    unsigned width=0,height=0;
    float step=0;
    bool valid() const noexcept {
        return width>=2u&&height>=2u&&width<=257u&&height<=257u&&
               std::isfinite(step)&&step>=.001f&&step<=1000.f;
    }
};
struct TerrainRegion {
    unsigned x=0,y=0,width=0,height=0;
    bool cropped=false;
};
inline bool terrain_region(const Scene& scene,TerrainGrid grid,TerrainRegion& out) noexcept {
    if(!grid.valid()||scene.triangles.empty()||scene.triangles.size()>triangle_cap||
       scene.terrain_triangles) return false;
    double lo_x=1.e6,lo_y=1.e6,hi_x=-1.e6,hi_y=-1.e6;
    if(scene.static_triangles>=scene.triangles.size()) return false;
    for(const auto& tri:std::span<const Triangle>(scene.triangles).first(scene.dynamic_triangles())) for(const auto& p:tri) {
        if(!finite(p)) return false;
        lo_x=std::min(lo_x,static_cast<double>(p.x));hi_x=std::max(hi_x,static_cast<double>(p.x));
        lo_y=std::min(lo_y,static_cast<double>(p.y));hi_y=std::max(hi_y,static_cast<double>(p.y));
    }
    const double max_x=static_cast<double>(grid.width-1u)*grid.step;
    const double max_y=static_cast<double>(grid.height-1u)*grid.step;
    if(hi_x<0||hi_y<0||lo_x>max_x||lo_y>max_y) return false;
    const auto axis=[&](double lo,double hi,unsigned cells,unsigned& start,unsigned& count) {
        // Four complete native cells of surrounding terrain. Clamp prior
        // to integer conversion, including negative model coordinates.
        const auto first=static_cast<unsigned>(std::clamp(std::floor(lo/grid.step)-4.0,0.0,static_cast<double>(cells-1u)));
        const auto end=static_cast<unsigned>(std::clamp(std::ceil(hi/grid.step)+4.0,static_cast<double>(first+1u),static_cast<double>(cells)));
        start=first;count=end-first;
        if(count>terrain_axis_cap) {
            start+=(count-terrain_axis_cap)/2u;count=terrain_axis_cap;
        }
        return count!=end-first;
    };
    TerrainRegion next;
    const bool crop_x=axis(lo_x,hi_x,grid.width-1u,next.x,next.width);
    const bool crop_y=axis(lo_y,hi_y,grid.height-1u,next.y,next.height);
    next.cropped=crop_x||crop_y||lo_x<0||lo_y<0||hi_x>max_x||hi_y>max_y;
    const auto budget=std::min<std::size_t>(terrain_cell_cap,(triangle_cap-scene.triangles.size())/2u);
    if(!budget) return false;
    while(static_cast<std::size_t>(next.width)*next.height>budget) {
        next.cropped=true;
        if(next.width>=next.height&&next.width>1u) {
            if(next.width&1u) ++next.x;
            --next.width;
        } else {
            if(next.height<=1u) return false;
            if(next.height&1u) ++next.y;
            --next.height;
        }
    }
    out=next;return true;
}
inline std::array<Triangle,2> terrain_cell(unsigned x,unsigned y,
                                        Point p00,Point p10,Point p01,Point p11) noexcept {
    if((x^y)&1u) return {{Triangle{p00,p10,p01},Triangle{p10,p11,p01}}};
    return {{Triangle{p00,p10,p11},Triangle{p00,p11,p01}}};
}
template<class ReadHeight>
inline bool append_terrain(Scene& scene,TerrainGrid grid,ReadHeight&& height) {
    if(scene.terrain_triangles) return false;
    TerrainRegion region;
    if(!terrain_region(scene,grid,region)) {scene.flags|=terrain_unavailable;return false;}
    const unsigned stride=region.width+1u;
    std::vector<Point> points(static_cast<std::size_t>(stride)*(region.height+1u));
    for(unsigned y=0;y<=region.height;++y) for(unsigned x=0;x<=region.width;++x) {
        const unsigned gx=region.x+x,gy=region.y+y;
        auto& p=points[static_cast<std::size_t>(y)*stride+x];
        p.x=static_cast<float>(static_cast<double>(gx)*grid.step);
        p.y=static_cast<float>(static_cast<double>(gy)*grid.step);
        if(!height(gx,gy,p.z)||!finite(p)) {
            scene.flags|=terrain_unavailable;return false;
        }
    }
    std::vector<Triangle> staged;
    staged.reserve(static_cast<std::size_t>(region.width)*region.height*2u);
    for(unsigned y=0;y<region.height;++y) for(unsigned x=0;x<region.width;++x) {
        const auto i=static_cast<std::size_t>(y)*stride+x;
        const auto pair=terrain_cell(region.x+x,region.y+y,points[i],points[i+1u],
                                     points[i+stride],points[i+stride+1u]);
        staged.insert(staged.end(),pair.begin(),pair.end());
    }
    scene.triangles.insert(scene.triangles.end(),staged.begin(),staged.end());
    scene.terrain_triangles=static_cast<unsigned>(staged.size());
    scene.flags&=~terrain_unavailable;
    if(region.cropped) scene.flags|=terrain_cropped;
    return true;
}

struct Face {
    std::array<unsigned,3> indices{};
    bool opaque_candidate=false;
};
class Collector {
public:
    Scene scene;
    unsigned vertices_examined=0,faces_examined=0;
    // Read each vertex exactly once. Stage a whole node, so malformed
    // faces or the triangle cap cannot publish a partially saved node.
    template<class ReadVertex,class ReadFace>
    bool add(unsigned nv,unsigned nf,ReadVertex&& vertex,ReadFace&& face) {
        if(scene.nodes_seen>=node_cap||(scene.flags&truncated)) {
            scene.flags|=truncated;return false;
        }
        ++scene.nodes_seen;
        if(!nv&&!nf) return false;
        if(!nv||!nf||nv>4096u||nf>4096u) {
            scene.flags|=invalid_node;return false;
        }
        if(nv>vertex_work_cap-vertices_examined||nf>face_work_cap-faces_examined) {
            scene.flags|=truncated;return false;
        }
        vertices_examined+=nv;faces_examined+=nf;
        std::vector<Point> vertices(nv);
        for(unsigned i=0;i<nv;++i) if(!vertex(i,vertices[i])||!finite(vertices[i])) {
            scene.flags|=invalid_node;return false;
        }
        std::vector<Triangle> staged;
        staged.reserve(nf);
        unsigned filtered=0;
        for(unsigned i=0;i<nf;++i) {
            Face f{};
            if(!face(i,f)) {scene.flags|=invalid_node;return false;}
            for(const auto index:f.indices) if(index>=nv) {
                scene.flags|=invalid_node;return false;
            }
            if(!f.opaque_candidate) {++filtered;continue;}
            staged.push_back({vertices[f.indices[0]],vertices[f.indices[1]],vertices[f.indices[2]]});
        }
        scene.faces_filtered+=filtered;
        if(staged.size()>triangle_cap-scene.triangles.size()) {
            scene.flags|=truncated;return false;
        }
        if(staged.empty()) return false;
        scene.triangles.insert(scene.triangles.end(),staged.begin(),staged.end());
        ++scene.nodes_saved;
        return true;
    }
};

} // namespace fw031::shadow_scene
