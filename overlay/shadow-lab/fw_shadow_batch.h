#pragma once
// Standalone feasibility contract for independent per-node shadow maps.
// No native game pointers, no replacement renderer or game API selection.
#include "fw_shadow_map_reference.h"

namespace fw031::shadow_lab::batch {
inline constexpr unsigned layer_cap=640,min_batch_side=64,max_batch_side=256;
inline constexpr std::size_t probe_cap=65536;
inline constexpr std::uint64_t byte_cap=192ull*1024ull*1024ull;
struct Probe {Vec3 position{},normal{};bool plane=true;};
struct Item {
    Volume volume{};
    std::vector<Triangle> triangles;
    std::vector<Probe> probes;
};
struct ItemView {
    Volume volume{};
    std::span<const Triangle> triangles;
    std::span<const Probe> probes;
};
struct Vertex {float x,y,z;std::uint32_t layer;};
struct Projected {
    float x,y,z,layer;
    float slope_x,slope_y,bias,valid;
};
struct Result {float lit,inside;};
struct Parameters {std::uint32_t count,side,radius,layers;};
static_assert(sizeof(Vertex)==16&&sizeof(Projected)==32&&sizeof(Result)==8&&sizeof(Parameters)==16);
struct Prepared {
    unsigned side=0,layers=0;
    std::uint64_t visits=0,bytes=0;
    std::vector<Vertex> vertices;
    std::vector<Projected> probes;
};
template<class Source>
inline bool prepare_items(std::span<const Source> items,unsigned side,Filter filter,
                          std::uint64_t visit_limit,Prepared& output,
                          std::uint64_t layer_visit_limit) {
    if(items.empty()||items.size()>layer_cap||side<min_batch_side||
       side>max_batch_side||(side&(side-1u))||filter.radius>2u||
       !std::isfinite(filter.bias_world)||filter.bias_world<0||
       !visit_limit||visit_limit>max_texel_visits||!layer_visit_limit||
       layer_visit_limit>max_texel_visits) return false;
    Prepared next;
    next.side=side;next.layers=static_cast<unsigned>(items.size());
    next.bytes=static_cast<std::uint64_t>(side)*side*next.layers*sizeof(float);
    if(next.bytes>byte_cap) return false;
    std::size_t triangles=0,probes=0;
    for(const auto& item:items) {
        if(item.triangles.size()>max_triangles-triangles||
           item.probes.size()>probe_cap-probes) return false;
        triangles+=item.triangles.size();probes+=item.probes.size();
    }
    if(!probes) return false;
    next.vertices.reserve(triangles*3u);next.probes.reserve(probes);
    for(unsigned layer=0;layer<next.layers;++layer) {
        const auto& item=items[layer];
        const auto layer_begin=next.visits;
        LightFrame frame;
        if(!frame.configure(item.volume)||filter.bias_world>frame.depth_span()) return false;
        const double bias=filter.bias_world/frame.depth_span()+2.0*std::numeric_limits<float>::epsilon();
        for(const auto& tri:item.triangles) {
            std::array<Sample,3> samples{};
            for(unsigned k=0;k<3u;++k) {
                auto& p=samples[k];
                if(!frame.project(tri[k],side,p)) return false;
                const Vertex vertex{static_cast<float>(2.0*p.x/side-1.0),
                    static_cast<float>(1.0-2.0*p.y/side),static_cast<float>(p.depth),layer};
                if(!std::isfinite(vertex.x)||!std::isfinite(vertex.y)||!std::isfinite(vertex.z)) return false;
                next.vertices.push_back(vertex);
            }
            const double x0=std::max(0.0,std::floor(std::min({samples[0].x,samples[1].x,samples[2].x})));
            const double x1=std::min(static_cast<double>(side),std::ceil(std::max({samples[0].x,samples[1].x,samples[2].x})));
            const double y0=std::max(0.0,std::floor(std::min({samples[0].y,samples[1].y,samples[2].y})));
            const double y1=std::min(static_cast<double>(side),std::ceil(std::max({samples[0].y,samples[1].y,samples[2].y})));
            if(x1>x0&&y1>y0) {
                const auto work=static_cast<std::uint64_t>((x1-x0)*(y1-y0));
                if(work>visit_limit-next.visits||
                   work>layer_visit_limit-(next.visits-layer_begin)) return false;
                next.visits+=work;
            }
        }
        for(const auto& probe:item.probes) {
            Sample p{};double sx=0,sy=0;
            Projected result{};
            result.layer=static_cast<float>(layer);
            if(frame.project(probe.position,side,p)&&p.x>=0&&p.x<side&&p.y>=0&&p.y<side&&
               p.depth>=0&&p.depth<=1&&(!probe.plane||
                   frame.plane_slopes(probe.normal,side,sx,sy))) {
                result.x=static_cast<float>(p.x);result.y=static_cast<float>(p.y);
                result.z=static_cast<float>(p.depth);result.slope_x=static_cast<float>(sx);
                result.slope_y=static_cast<float>(sy);result.bias=static_cast<float>(bias);
                if(std::isfinite(result.slope_x)&&std::isfinite(result.slope_y))
                    result.valid=1.f;
            }
            next.probes.push_back(result);
        }
    }
    output=std::move(next);return true;
}
inline bool prepare(std::span<const Item> items,unsigned side,Filter filter,
                    std::uint64_t visit_limit,Prepared& output) {
    return prepare_items(items,side,filter,visit_limit,output,max_texel_visits);
}
inline bool prepare_views(std::span<const ItemView> items,unsigned side,Filter filter,
                          std::uint64_t visit_limit,Prepared& output,
                          std::uint64_t layer_visit_limit=max_texel_visits) {
    return prepare_items(items,side,filter,visit_limit,output,layer_visit_limit);
}
inline constexpr char vertex_shader[]=R"HLSL(
struct V {float4 pos : SV_Position; nointerpolation uint layer : LAYER;};
V main(float3 clip : POSITION,uint layer : LAYER) {
    V v; v.pos=float4(clip,1.0); v.layer=layer;return v;
}
)HLSL";
inline constexpr char geometry_shader[]=R"HLSL(
struct V {float4 pos : SV_Position; nointerpolation uint layer : LAYER;};
struct G {float4 pos : SV_Position; uint layer : SV_RenderTargetArrayIndex;};
[maxvertexcount(3)]
void main(triangle V input[3],inout TriangleStream<G> stream) {
    G g;g.layer=input[0].layer;
    [unroll] for(uint i=0;i<3;++i) {
        g.pos=input[i].pos;stream.Append(g);
    }
    stream.RestartStrip();
}
)HLSL";
inline constexpr char compute_shader[]=R"HLSL(
Texture2DArray<float> depths : register(t0);
struct Probe {float4 position;float4 plane;};
StructuredBuffer<Probe> probes : register(t1);
RWStructuredBuffer<float2> results : register(u0);
cbuffer Parameters : register(b0) {uint count;uint side;uint radius;uint layers;};
[numthreads(64,1,1)]
void main(uint3 id : SV_DispatchThreadID) {
    uint i=id.x;if(i>=count) return;
    Probe p=probes[i];int size=int(side);
    if(p.plane.w==0.0 || p.position.w<0.0 || p.position.w>=float(layers) ||
       p.position.x<0.0 || p.position.y<0.0 ||
       p.position.x>=float(side) || p.position.y>=float(side) ||
       p.position.z<0.0 || p.position.z>1.0) {
        results[i]=float2(1.0,0.0);return;
    }
    int layer=int(p.position.w);
    int2 cell=int2(floor(p.position.xy));int r=int(radius);
    uint lit=0,total=0;
    for(int y=-r;y<=r;++y) for(int x=-r;x<=r;++x) {
        int2 q=cell+int2(x,y);
        float depth=p.position.z+dot(p.plane.xy,float2(q)+0.5-p.position.xy);
        ++total;
        if(q.x<0||q.y<0||q.x>=size||q.y>=size||depth<0.0||depth>1.0) ++lit;
        else if(depth-p.plane.z<=depths.Load(int4(q,layer,0))) ++lit;
    }
    results[i]=float2(float(lit)/float(total),1.0);
}
)HLSL";
} // namespace fw031::shadow_lab::batch
