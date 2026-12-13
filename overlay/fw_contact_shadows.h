#pragma once
#include "fw_contact_shadow_rules.h"
#include "fw_projected_shadow.h"
#include "fw_live_shadow_map.h"
#include "fw_model_shadow_receivers.h"
#include "fw_native_terrain_gpu.h"
#include "fw_shadow_scene_wire.h"
#include "fw_frame_telemetry_rules.h"
#include "fw_hud_texture.h"
#include "re.h"
#include <windows.h>
#include <cstring>

namespace fw031::contact_shadows {

struct Settings {
    bool enabled=false,directional=true,posed=true,mesh=true,structures=true,cache=true,receivers=true,gpu=true,receiver_cache=true,shared_scene=false,self_gpu_warm=true,shared_prefix=true,prefix_index=true;
    bool probe_receivers=true;
    int strength=default_strength,receiver_strength=model_shadow::default_strength;
    unsigned ambient_occlusion=0;
};
inline const Settings& settings() {
    static const Settings value=[] {
        Settings s;
        char path[MAX_PATH]{};
        const DWORD length=GetFullPathNameA("FederationWar\\visuals.ini",MAX_PATH,path,nullptr);
        if(!length||length>=MAX_PATH) return s;
        s.enabled=GetPrivateProfileIntA("Visuals","Enabled",0,path)!=0&&
                  GetPrivateProfileIntA("Shadows","ContactEnabled",1,path)!=0;
        s.directional=GetPrivateProfileIntA("Shadows","DirectionalEnabled",1,path)!=0;
        s.posed=GetPrivateProfileIntA("Shadows","ProjectedModelEnabled",1,path)!=0;
        s.mesh=GetPrivateProfileIntA("Shadows","MeshMapEnabled",
            GetPrivateProfileIntA("Visuals","QualityPreset",1,path)!=0?1:0,path)!=0;
        s.structures=GetPrivateProfileIntA("Shadows","MeshMapStaticEnabled",1,path)!=0;
        s.cache=GetPrivateProfileIntA("Shadows","MeshMapCacheEnabled",1,path)!=0;
        s.gpu=GetPrivateProfileIntA("Shadows","TerrainGpuBatchEnabled",1,path)!=0;
        s.receivers=GetPrivateProfileIntA("Shadows","ModelReceiversEnabled",1,path)!=0;
        s.probe_receivers=GetPrivateProfileIntA("Performance","ProbeModelLighting",1,path)!=0;
        s.receiver_cache=GetPrivateProfileIntA("Shadows","ModelReceiverCacheEnabled",1,path)!=0;
        // The sampled full-scene audit reruns the CPU rasterizer after
        // drawing. Keep it separate from visible, same-pass occlusion.
        s.shared_scene=GetPrivateProfileIntA("Performance","SharedSceneAudit",0,path)!=0&&
                       GetPrivateProfileIntA("Shadows","SharedSceneEnabled",1,path)!=0;
        s.self_gpu_warm=GetPrivateProfileIntA("Shadows","ModelSelfGpuWarmEnabled",1,path)!=0;
        s.shared_prefix=GetPrivateProfileIntA("Shadows","SharedPrefixEnabled",1,path)!=0;
        s.prefix_index=GetPrivateProfileIntA("Shadows","SharedPrefixIndexEnabled",1,path)!=0;
        s.receiver_strength=std::clamp(static_cast<int>(GetPrivateProfileIntA("Shadows",
            "ModelReceiverStrength",model_shadow::default_strength,path)),0,model_shadow::max_strength);
        if(GetPrivateProfileIntA("Lighting","Enabled",1,path)!=0) {
            const auto tone=GetPrivateProfileIntA("Lighting","ToneStrength",35,path);
            const auto fill=GetPrivateProfileIntA("Lighting","AmbientFillStrength",tone?18:0,path);
            const auto missing=(tone||fill)?model_shadow::ao_default_strength:0u;
            const auto strength=GetPrivateProfileIntA("Lighting","AmbientOcclusionStrength",
                                                      static_cast<int>(missing),path);
            s.ambient_occlusion=strength<=model_shadow::ao_max_strength?strength:missing;
        }
        s.strength=std::clamp(static_cast<int>(GetPrivateProfileIntA(
            "Shadows","ContactStrength",default_strength,path)),0,45);
        return s;
    }();
    return value;
}
template<class T> inline T field(const void* p,std::size_t offset) {
    T value{};std::memcpy(&value,static_cast<const std::uint8_t*>(p)+offset,sizeof(T));return value;
}
class WorkTimer {
public:
    explicit WorkTimer(std::uint64_t& total) noexcept:total_(total) {
        valid_=QueryPerformanceCounter(&start_)!=0;
    }
    ~WorkTimer() {
        LARGE_INTEGER end{};
        if(valid_&&QueryPerformanceCounter(&end)&&end.QuadPart>=start_.QuadPart)
            total_+=static_cast<std::uint64_t>(end.QuadPart-start_.QuadPart);
    }
    WorkTimer(const WorkTimer&)=delete;
    WorkTimer& operator=(const WorkTimer&)=delete;
private:
    std::uint64_t& total_;
    LARGE_INTEGER start_{};
    bool valid_=false;
};
// Invoked after the original per-object light selection, before children
// can change the native global list. A mismatched scope is a no-op.
inline void capture_native_lights(const void* root,std::uint8_t* const* list,unsigned count) noexcept {
    auto* out=LightCapture::begin(root,count);
    if(!out||!list) return;
    for(unsigned i=0;i<count;++i) {
        const auto* light=list[i];
        if(!light) continue;
        out->push({{field<float>(light,0x28),field<float>(light,0x2c),field<float>(light,0x30)},
                   {field<float>(light,0xa0),field<float>(light,0xa4),field<float>(light,0xa8)},
                    field<float>(light,0x5c)});
    }
}
// Called just before SPPD_RenderNode with the same posed matrix and
// surface selected for drawing. Attached subobjects have a different
// identity and are deliberately excluded from this first candidate.
inline void capture_native_pose(const void* root,const void* node,const float* model_view,
                               const float* world_view) noexcept {
    auto* out=PoseCapture::get(root);
    if(!out||!node||!model_view||!world_view) return;
    const auto count=field<unsigned>(node,0x34);
    const auto* vertices=field<const std::uint8_t*>(node,0x64);
    if(!vertices) return;
    const ViewInverse inverse(world_view);
    sample_pose(*out,count,model_view,inverse,[&](unsigned index) {
        const auto* record=vertices+static_cast<std::size_t>(index)*0x24u;
        return Point{field<float>(record,0),field<float>(record,4),field<float>(record,8)};
    });
}
// Same node/pose and material registry already verified by the local
// scene capture. The driver is [[display+74]+8], a 0x3bc-byte context,
// not a standalone function-table allocation.
inline std::span<const mesh_map::lab::Vec3> capture_native_mesh(const void* root,const void* node,const float* model_view,
                                const float* world_view,const void* display) noexcept {
    auto* out=mesh_map::Capture::get(root);
    if(!out||!node||!model_view||!world_view||!display) return {};
    WorkTimer timer(out->capture_ticks());
    const auto* slot=field<const std::uint8_t*>(display,0x74);
    const auto* driver=slot?field<const std::uint8_t*>(slot,8):nullptr;
    if(!driver) {out->reject();return {};}
    const auto nv=field<unsigned>(node,0x34),nf=field<unsigned>(node,0x38);
    if(!nf) return {};
    const auto* vertices=field<const std::uint8_t*>(node,0x64);
    const auto* faces=field<const std::uint8_t*>(node,0x68);
    const auto* registry=field<const std::uint8_t*>(driver,0x178);
    const auto count=registry?field<unsigned>(registry,0x8014):0u;
    const auto* entries=registry?field<const std::uint8_t*>(registry,0x8018):nullptr;
    const ViewInverse inverse(world_view);
    if(!vertices||!faces||!entries||!count||count>0x400u||!inverse.valid()) {
        out->reject();return {};
    }
    try {
        return out->add(nv,nf,[&](unsigned i,mesh_map::lab::Vec3& p) {
            const auto* row=vertices+static_cast<std::size_t>(i)*0x24u;
            Point view{},world{};
            if(!affine_point(model_view,field<Point>(row,0),view)||!inverse.apply(view,world)) return false;
            p=mesh_map::convert(world);return true;
        },[&](unsigned i,std::array<unsigned,3>& indices,bool& opaque) {
            const auto* row=faces+static_cast<std::size_t>(i)*0x24u;
            const auto material=field<unsigned>(row,0);
            indices={field<unsigned>(row,0x14),field<unsigned>(row,0x18),field<unsigned>(row,0x1c)};
            if(material>=count) return false;
            opaque=(field<std::uint8_t>(entries+static_cast<std::size_t>(material)*12u,0)&0x10u)==0;
            return true;
        });
    } catch(...) {out->reject();return {};}
}
template<std::size_t N>
inline bool ensure_exact_asset(const char* path,const std::array<std::uint8_t,N>& expected) {
    HANDLE h=CreateFileA(path,GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(h!=INVALID_HANDLE_VALUE) {
        DWORD written=0;
        const bool ok=WriteFile(h,expected.data(),static_cast<DWORD>(N),&written,nullptr)!=0&&
            written==static_cast<DWORD>(N);
        CloseHandle(h);
        if(!ok) {DeleteFileA(path);return false;}
    }
    h=CreateFileA(path,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
                  FILE_ATTRIBUTE_NORMAL|FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if(h==INVALID_HANDLE_VALUE) return false;
    BY_HANDLE_FILE_INFORMATION info{};
    std::array<std::uint8_t,N> actual{};
    DWORD count=0;
    const bool ok=GetFileType(h)==FILE_TYPE_DISK&&GetFileInformationByHandle(h,&info)&&
        !(info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))&&
        info.nFileSizeHigh==0&&info.nFileSizeLow==static_cast<DWORD>(N)&&
        ReadFile(h,actual.data(),static_cast<DWORD>(N),&count,nullptr)!=0&&
        count==static_cast<DWORD>(N)&&actual==expected;
    CloseHandle(h);
    return ok;
}
inline constexpr char asset_path[]="FederationWar/shadows/fw-contact-v1.ppm";
inline bool assets_ready() {
    static const bool result=[] {
        const auto parent=GetFileAttributesA("FederationWar");
        if(parent==INVALID_FILE_ATTRIBUTES||!(parent&FILE_ATTRIBUTE_DIRECTORY)||
           (parent&FILE_ATTRIBUTE_REPARSE_POINT)) return false;
        constexpr const char* dir="FederationWar\\shadows";
        if(!CreateDirectoryA(dir,nullptr)&&GetLastError()!=ERROR_ALREADY_EXISTS) return false;
        const auto attrs=GetFileAttributesA(dir);
        if(attrs==INVALID_FILE_ATTRIBUTES||!(attrs&FILE_ATTRIBUTE_DIRECTORY)||
           (attrs&FILE_ATTRIBUTE_REPARSE_POINT)) return false;
        return ensure_exact_asset(asset_path,white_high)&&
               ensure_exact_asset("FederationWar/shadows/fw-contact-v1_l.ppm",white_low);
    }();
    return result;
}
// Aggregate every 240 eligible native visibility passes instead of
// relying only on powers-of-two samples, which can miss crowded fights.
// This measures our CPU capture and submission work, not GPU completion,
// the original model draw or the later D3D7 batch flush.
class ShadowWorkWindow {
public:
    void add(const mesh_map::Budget& budget,std::uint64_t dynamic_submit,std::uint64_t structures) noexcept {
        namespace perf=fw031::frame_telemetry;
        static const auto frequency=[] {
            LARGE_INTEGER value{};
            return QueryPerformanceFrequency(&value)&&value.QuadPart>0?
                static_cast<std::uint64_t>(value.QuadPart):0ull;
        }();
        std::array<std::uint32_t,4> values{};
        if(!perf::duration_us(0,budget.capture_ticks,frequency,values[0])||
           !perf::duration_us(0,dynamic_submit,frequency,values[1])||
           !perf::duration_us(0,structures,frequency,values[2])||
           !perf::duration_us(0,budget.capture_ticks+dynamic_submit+structures,frequency,values[3])) {
            reset();return;
        }
        hits_+=budget.cache_hits;misses_+=budget.cache_misses;static_hits_+=budget.static_cache_hits;
        roots_+=budget.roots+budget.static_roots;patches_+=budget.submitted;
        max_draws_=std::max(max_draws_,budget.draws);
        std::array<perf::Summary,4> summaries{};
        bool full=false;
        for(std::size_t i=0;i<windows_.size();++i) full=windows_[i].add(values[i],summaries[i]);
        if(!full) return;
        const auto& capture=summaries[0];const auto& submit=summaries[1];
        const auto& stat=summaries[2];const auto& total=summaries[3];
        re::log("FW SHADOW PERF v3: n=240 capture_mean_us=%u capture_p95_us=%u dynamic_submit_mean_us=%u dynamic_submit_p95_us=%u static_mean_us=%u static_p95_us=%u total_mean_us=%u total_p95_us=%u total_max_us=%u roots=%llu patches=%llu cache_hits=%llu cache_misses=%llu static_hits=%llu max_draw_triangles=%u\n",
            static_cast<unsigned>(capture.mean),static_cast<unsigned>(capture.p95),
            static_cast<unsigned>(submit.mean),static_cast<unsigned>(submit.p95),
            static_cast<unsigned>(stat.mean),static_cast<unsigned>(stat.p95),
            static_cast<unsigned>(total.mean),static_cast<unsigned>(total.p95),
            static_cast<unsigned>(total.maximum),static_cast<unsigned long long>(roots_),
            static_cast<unsigned long long>(patches_),static_cast<unsigned long long>(hits_),
            static_cast<unsigned long long>(misses_),static_cast<unsigned long long>(static_hits_),max_draws_);
        reset();
    }
private:
    void reset() noexcept {
        for(auto& window:windows_) window.reset();
        hits_=misses_=static_hits_=roots_=patches_=0;max_draws_=0;
    }
    std::array<fw031::frame_telemetry::Window,4> windows_{};
    std::uint64_t hits_=0,misses_=0,static_hits_=0,roots_=0,patches_=0;
    unsigned max_draws_=0;
};
using ReceiverBridge=unsigned(__cdecl*)(const void*,const void*,unsigned,const std::uint8_t*);
inline ReceiverBridge resolve_receiver_bridge(const char* name,const char* decorated) noexcept {
    const auto module=GetModuleHandleA("D3D.dll");
    if(!module) return nullptr;
    auto proc=GetProcAddress(module,name);
    if(!proc) proc=GetProcAddress(module,decorated);
    ReceiverBridge result=nullptr;
    static_assert(sizeof(result)==sizeof(proc));
    std::memcpy(&result,&proc,sizeof(result));
    return result;
}
inline model_shadow::LightDemand& light_demand() noexcept {
    static thread_local model_shadow::LightDemand demand;
    return demand;
}
struct LightObservations {
    unsigned draws=0;
    bool matched=false;
};
class LightProbeScope {
public:
    LightProbeScope()=default;
    LightProbeScope(ReceiverBridge probe,const void* vertices,const void* faces,unsigned count,
                    LightObservations& observations) noexcept {
        if(probe(vertices,faces,count,nullptr)==1u) {
            bridge_=probe;observations_=&observations;
        } else observations.matched=true; // Unknown bridge state: keep full rendering.
    }
    ~LightProbeScope() {
        if(!bridge_) return;
        ++observations_->draws;
        if(bridge_(nullptr,nullptr,0,nullptr)) observations_->matched=true;
    }
    LightProbeScope(const LightProbeScope&)=delete;
    LightProbeScope& operator=(const LightProbeScope&)=delete;
private:
    ReceiverBridge bridge_=nullptr;
    LightObservations* observations_=nullptr;
};
class ReceiverScope {
public:
    ReceiverScope()=default;
    ReceiverScope(ReceiverBridge shadow,ReceiverBridge ambient,const void* vertices,const void* faces,
                  const std::vector<std::uint8_t>& factors,const std::vector<std::uint8_t>& ao,
                  model_shadow::Budget& budget) noexcept {
        if(shadow&&shadow(vertices,faces,static_cast<unsigned>(factors.size()),factors.data())==1u) {
            bridge_=shadow;budget_=&budget;++budget.bridge_calls;
        }
        if(ambient&&ambient(vertices,faces,static_cast<unsigned>(ao.size()),ao.data())==1u)
            ambient_=ambient;
    }
    ~ReceiverScope() {
        if(ambient_) ambient_(nullptr,nullptr,0,nullptr);
        if(bridge_) budget_->applied+=bridge_(nullptr,nullptr,0,nullptr);
    }
    ReceiverScope(const ReceiverScope&)=delete;
    ReceiverScope& operator=(const ReceiverScope&)=delete;
private:
    ReceiverBridge bridge_=nullptr,ambient_=nullptr;
    model_shadow::Budget* budget_=nullptr;
};
class ReceiverWorkWindow {
public:
    void add(const model_shadow::Budget& b,std::uint64_t ticks,std::uint64_t prefix_ticks) noexcept {
        namespace perf=fw031::frame_telemetry;
        static const auto frequency=[] {
            LARGE_INTEGER value{};
            return QueryPerformanceFrequency(&value)&&value.QuadPart>0?
                static_cast<std::uint64_t>(value.QuadPart):0ull;
        }();
        std::uint32_t us=0,prefix_us=0;
        if(!perf::duration_us(0,ticks,frequency,us)||
           !perf::duration_us(0,prefix_ticks,frequency,prefix_us)) {reset();return;}
        ao_faces_+=b.ao_faces;ao_shaded_faces_+=b.ao_shaded_faces;
        nodes_+=b.nodes;masked_+=b.masked_faces;self_+=b.self_faces;stat_+=b.static_faces;
        bridges_+=b.bridge_calls;applied_+=b.applied;cache_+=b.static_hits;
        self_hits_+=b.self_cache_hits;self_misses_+=b.self_cache_misses;rasters_+=b.self_rasters;
        visits_+=b.self_visits;warm_queued_+=b.warm_queued;warm_batches_+=b.warm_batches;
        warm_jobs_+=b.warm_jobs;warm_cached_+=b.warm_cached;warm_visits_+=b.warm_visits;
        prefix_nodes_+=b.prefix_nodes;prefix_triangles_+=b.prefix_triangles;prefix_maps_+=b.prefix_maps;
        prefix_rejected_+=b.prefix_rejected;prefix_sibling_+=b.prefix_sibling_faces;
        prefix_other_+=b.prefix_other_faces;prefix_changed_+=b.prefix_changed_faces;
        prefix_visits_+=b.prefix_visits;prefix_checks_+=b.prefix_checks;
        index_builds_+=b.prefix_index_builds;index_queries_+=b.prefix_index_queries;
        index_triangles_+=b.prefix_index_triangles;leaf_checks_+=b.prefix_leaf_checks;
        pruned_+=b.prefix_pruned;new_dark_+=b.prefix_new_dark_faces;
        perf::Summary summary,prefix_summary;
        const bool prefix_ready=prefix_window_.add(prefix_us,prefix_summary);
        if(!window_.add(us,summary)||!prefix_ready) return;
        re::log("FW MODEL SHADOW v3: n=240 mean_us=%u p95_us=%u max_us=%u nodes=%llu masked_faces=%llu self_faces=%llu static_faces=%llu bridge_calls=%llu applied=%llu static_cache_hits=%llu self_cache_hits=%llu self_cache_misses=%llu self_rasters=%llu self_visits=%llu warm_queued=%llu warm_batches=%llu warm_jobs=%llu warm_cached=%llu warm_visits=%llu ao_faces=%llu ao_shaded_faces=%llu\n",
            static_cast<unsigned>(summary.mean),static_cast<unsigned>(summary.p95),static_cast<unsigned>(summary.maximum),
            static_cast<unsigned long long>(nodes_),static_cast<unsigned long long>(masked_),
            static_cast<unsigned long long>(self_),static_cast<unsigned long long>(stat_),
            static_cast<unsigned long long>(bridges_),static_cast<unsigned long long>(applied_),
            static_cast<unsigned long long>(cache_),static_cast<unsigned long long>(self_hits_),
            static_cast<unsigned long long>(self_misses_),static_cast<unsigned long long>(rasters_),
            static_cast<unsigned long long>(visits_),static_cast<unsigned long long>(warm_queued_),
            static_cast<unsigned long long>(warm_batches_),static_cast<unsigned long long>(warm_jobs_),
            static_cast<unsigned long long>(warm_cached_),static_cast<unsigned long long>(warm_visits_),
            static_cast<unsigned long long>(ao_faces_),static_cast<unsigned long long>(ao_shaded_faces_));
        re::log("FW SHARED PREFIX v2: n=240 nodes=%llu triangles=%llu maps=%llu rejected=%llu sibling_faces=%llu other_faces=%llu changed_faces=%llu texel_visits=%llu bounds_checks=%llu new_dark_faces=%llu index_builds=%llu index_queries=%llu indexed_triangles=%llu leaf_checks=%llu pruned_triangles=%llu mean_us=%u p95_us=%u max_us=%u partial_ordered=1\n",
            static_cast<unsigned long long>(prefix_nodes_),static_cast<unsigned long long>(prefix_triangles_),
            static_cast<unsigned long long>(prefix_maps_),static_cast<unsigned long long>(prefix_rejected_),
            static_cast<unsigned long long>(prefix_sibling_),static_cast<unsigned long long>(prefix_other_),
            static_cast<unsigned long long>(prefix_changed_),static_cast<unsigned long long>(prefix_visits_),
            static_cast<unsigned long long>(prefix_checks_),static_cast<unsigned long long>(new_dark_),
            static_cast<unsigned long long>(index_builds_),static_cast<unsigned long long>(index_queries_),
            static_cast<unsigned long long>(index_triangles_),static_cast<unsigned long long>(leaf_checks_),
            static_cast<unsigned long long>(pruned_),static_cast<unsigned>(prefix_summary.mean),
            static_cast<unsigned>(prefix_summary.p95),static_cast<unsigned>(prefix_summary.maximum));
        reset();
    }
private:
    void reset() noexcept {
        ao_faces_=ao_shaded_faces_=0;
        window_.reset();nodes_=masked_=self_=stat_=bridges_=applied_=cache_=0;
        self_hits_=self_misses_=rasters_=visits_=0;
        warm_queued_=warm_batches_=warm_jobs_=warm_cached_=warm_visits_=0;
        prefix_nodes_=prefix_triangles_=prefix_maps_=prefix_rejected_=0;
        prefix_sibling_=prefix_other_=prefix_changed_=prefix_visits_=prefix_checks_=0;
        index_builds_=index_queries_=index_triangles_=leaf_checks_=pruned_=new_dark_=0;
        prefix_window_.reset();
    }
    fw031::frame_telemetry::Window window_,prefix_window_;
    std::uint64_t ao_faces_=0,ao_shaded_faces_=0;
    std::uint64_t nodes_=0,masked_=0,self_=0,stat_=0,bridges_=0,applied_=0,cache_=0;
    std::uint64_t self_hits_=0,self_misses_=0,rasters_=0,visits_=0;
    std::uint64_t warm_queued_=0,warm_batches_=0,warm_jobs_=0,warm_cached_=0,warm_visits_=0;
    std::uint64_t prefix_nodes_=0,prefix_triangles_=0,prefix_maps_=0,prefix_rejected_=0;
    std::uint64_t prefix_sibling_=0,prefix_other_=0,prefix_changed_=0,prefix_visits_=0,prefix_checks_=0;
    std::uint64_t index_builds_=0,index_queries_=0,index_triangles_=0,leaf_checks_=0,pruned_=0,new_dark_=0;
};
class TerrainGpuWorkWindow {
public:
    void add(unsigned attempts,unsigned jobs,unsigned probes,unsigned cpu_jobs,
             std::uint64_t depth_bytes,std::uint64_t buffer_bytes,bool reused,std::uint64_t ticks) noexcept {
        namespace perf=fw031::frame_telemetry;
        static const auto frequency=[] {
            LARGE_INTEGER value{};
            return QueryPerformanceFrequency(&value)&&value.QuadPart>0?
                static_cast<std::uint64_t>(value.QuadPart):0ull;
        }();
        std::uint32_t us=0;
        if(!perf::duration_us(0,ticks,frequency,us)) {reset();return;}
        attempts_+=attempts;successes_+=jobs?1u:0u;jobs_+=jobs;probes_+=probes;cpu_jobs_+=cpu_jobs;
        reused_+=reused?1u:0u;
        peak_depth_=std::max(peak_depth_,depth_bytes);peak_buffers_=std::max(peak_buffers_,buffer_bytes);
        perf::Summary summary;
        if(!window_.add(us,summary)) return;
        re::log("FW TERRAIN GPU v2: n=240 attempts=%llu success=%llu jobs=%llu probes=%llu cpu_jobs=%llu buffers_reused=%llu peak_depth_mib=%.2f peak_buffers_mib=%.2f mean_us=%u p95_us=%u max_us=%u\n",
            static_cast<unsigned long long>(attempts_),static_cast<unsigned long long>(successes_),
            static_cast<unsigned long long>(jobs_),static_cast<unsigned long long>(probes_),
            static_cast<unsigned long long>(cpu_jobs_),static_cast<unsigned long long>(reused_),
            static_cast<double>(peak_depth_)/(1024.*1024.),static_cast<double>(peak_buffers_)/(1024.*1024.),
            static_cast<unsigned>(summary.mean),static_cast<unsigned>(summary.p95),static_cast<unsigned>(summary.maximum));
        reset();
    }
private:
    void reset() noexcept {
        window_.reset();attempts_=successes_=jobs_=probes_=cpu_jobs_=reused_=peak_depth_=peak_buffers_=0;
    }
    fw031::frame_telemetry::Window window_;
    std::uint64_t attempts_=0,successes_=0,jobs_=0,probes_=0,cpu_jobs_=0,reused_=0,peak_depth_=0,peak_buffers_=0;
};
class Pass {
public:
    using LayerFn=int(__cdecl*)(void*,int,void*,int,int,std::uint32_t,int,std::uint32_t);
    Pass(std::uint8_t* world,void* display,void* driver,bool rendering):
        world_(world),display_(display),previous_receiver_(active_receiver()) {
        active_receiver()=nullptr;
        const auto& s=settings();
        if(!s.enabled||!s.strength||!rendering||!world||!display||!driver||
           world!=re::orig<std::uint8_t* __cdecl()>(0x4f0080)()) return;
        const auto* grid=field<const std::uint8_t*>(world,0xe0);
        if(!grid||!field<const void*>(grid,0x1dcc)||!field<const void*>(grid,0x1dd0)) return;
        grid_={field<unsigned>(grid,0x1d9c),field<unsigned>(grid,0x1da0),
               field<float>(grid,0x1dac),field<float>(grid,0x1da8)};
        if(!grid_.valid()) return;
        layer_=field<LayerFn>(driver,0xdc);
        strength_=s.strength;directional_=s.directional;posed_=s.posed;mesh_=s.mesh;
        structures_=s.structures;cache_=s.cache;driver_=driver;
        if(mesh_&&s.gpu&&layer_) gpu_=terrain_gpu::begin_pass();
        if(mesh_&&s.receivers&&s.receiver_strength>0&&layer_) {
            receiver_bridge_=resolve_receiver_bridge("FWShadowShadeV1","_FWShadowShadeV1");
            if(receiver_bridge_) {
                receiver_strength_=s.receiver_strength;receiver_cache_=s.receiver_cache;active_receiver()=this;
                // Keep terrain and capture independent. A missing probe
                // export, explicit diagnostic or known consumer retains
                // full production behaviour. Decisions span whole passes.
                if(s.probe_receivers&&!s.shared_scene&&!light_demand().confirmed()) {
                    probe_bridge_=resolve_receiver_bridge("FWShadowLightProbeV1","_FWShadowLightProbeV1");
                    if(probe_bridge_&&light_demand().idle()) {
                        receiver_bridge_=nullptr;
                        return;
                    }
                }
                if(s.ambient_occlusion) {
                    ambient_bridge_=resolve_receiver_bridge("FWShadowShadeV2Ambient","_FWShadowShadeV2Ambient");
                    ambient_strength_=s.ambient_occlusion;
                }
                prefix_enabled_=s.shared_prefix;prefix_index_=s.prefix_index;
                if(s.self_gpu_warm&&receiver_cache_&&gpu_&&gpu_->ready_for_warm()) {
                    static thread_local unsigned warm_cadence=0;
                    if(warm_cadence==0u) self_gpu_=gpu_;
                    warm_cadence=(warm_cadence+1u)%8u;
                }
                if(s.shared_scene) {
                    // In-memory diagnostics only, sampled rather than
                    // adding a full receiver audit to every game frame.
                    static thread_local unsigned cadence=0;
                    shared_sample_=cadence==0u;
                    cadence=(cadence+1u)%240u;
                }
            }
        }
    }
    void begin_root() noexcept {
        if((shared_sample_||prefix_enabled_)&&shared_root_!=0xffffffffu) ++shared_root_;
    }
    void finish_self_warm() noexcept {
        if(!self_gpu_||!self_gpu_->available()||self_warm_.size()<4u) return;
        WorkTimer timer(receiver_ticks_);
        try {
            model_shadow::SelfWarmQueue::Work work;
            if(!self_warm_.pack(work)||work.jobs.size()<4u||work.packed.visits<250000u) return;
            std::vector<terrain_gpu::batch::Result> results;
            std::uint64_t depth_bytes=0,buffer_bytes=0;bool reused=false;
            ++receiver_frame_.budget.warm_batches;
            if(self_gpu_->run_warm(work.packed,results,depth_bytes,buffer_bytes,reused))
                (void)self_warm_.publish(work,results,model_shadow::self_cache(),receiver_frame_.budget);
        } catch(...) {
            // Warm-up is optional. Current native draws already completed.
        }
    }
    void finish_shared_scene() noexcept {
        if(!shared_sample_||shared_finished_) return;
        shared_finished_=true;
        if(shared_scene_.nodes().empty()) return;
        namespace ss=fw031::shadow_lab::shared_scene;
        std::uint64_t ticks=0;
        try {
            ss::Plan plan;
            ss::Report report;
            ss::Masks masks;
            std::vector<ss::batch::Result> results;
            std::uint64_t visits=0;
            bool ok=false;
            {
                WorkTimer timer(ticks);
                ok=ss::make_plan(shared_scene_,mesh_map::ray,plan)&&
                    ss::evaluate_cpu(plan,results,visits)&&ss::summarize(plan,results,report)&&
                    ss::route_masks(shared_scene_,plan,results,static_cast<unsigned>(receiver_strength_),masks);
            }
            LARGE_INTEGER frequency{};
            const auto scale=QueryPerformanceFrequency(&frequency)&&frequency.QuadPart>0?
                1000.0/static_cast<double>(frequency.QuadPart):0.0;
            re::log("FW SHARED SHADOW v2: roots=%u nodes=%u triangles=%u probes=%u omitted_nodes=%u maps=%u empty_pairs=%u skipped_pairs=%u copied_triangles=%u sibling_inside=%u sibling_occluded=%u sibling_outside=%u other_inside=%u other_occluded=%u other_outside=%u dark_faces=%u complete_masks=%u texel_visits=%llu cpu_ms=%.3f valid=%u diagnostic_only=1\n",
                shared_scene_.roots(),static_cast<unsigned>(shared_scene_.nodes().size()),
                static_cast<unsigned>(shared_scene_.triangles()),static_cast<unsigned>(shared_scene_.probes()),
                shared_scene_.omitted(),static_cast<unsigned>(plan.jobs.size()),plan.empty_pairs,plan.skipped_pairs,
                static_cast<unsigned>(plan.triangle_copies),report.probes[0],report.occluded[0],report.outside[0],
                report.probes[1],report.occluded[1],report.outside[1],masks.dark_faces,masks.complete_nodes,
                static_cast<unsigned long long>(visits),static_cast<double>(ticks)*scale,static_cast<unsigned>(ok));
        } catch(...) {
            re::log("FW SHARED SHADOW v2: valid=0 diagnostic_only=1 allocation_or_validation_failure=1\n");
        }
    }
    void prepare_receiver_structures() noexcept {
        if(!receiver_bridge_) return;
        WorkTimer timer(receiver_ticks_);
        receiver_frame_.prepare_static();
    }
    static LightProbeScope probe(const void* node) noexcept {
        auto* pass=active_receiver();
        if(!pass||!pass->probe_bridge_||pass->observations_.matched||!node) return {};
        const auto count=field<unsigned>(node,0x38);
        const auto* vertices=field<const std::uint8_t*>(node,0x64);
        const auto* faces=field<const std::uint8_t*>(node,0x68);
        if(!vertices||!faces||!count||count>model_shadow::face_cap) return {};
        return LightProbeScope(pass->probe_bridge_,vertices,faces,count,pass->observations_);
    }
    static ReceiverScope receiver(const void* node,const float* model_view,const float* world_view,
                                  std::span<const mesh_map::lab::Vec3> captured) noexcept {
        auto* pass=active_receiver();
        if(!pass||!pass->receiver_bridge_||!node||!model_view||!world_view) return {};
        WorkTimer timer(pass->receiver_ticks_);
        try {return pass->shade_receiver(node,model_view,world_view,captured);}
        catch(...) {
            if(pass->shared_sample_) pass->shared_scene_.omit();
            return {};
        }
    }
    bool active() const noexcept {return layer_!=nullptr;}
    bool directional_enabled() const noexcept {
        return active()&&directional_&&budget_.attempts<maximum_attempts&&budget_.casters<maximum_casters;
    }
    bool reserve_pose() noexcept {
        if(!directional_enabled()||!posed_||pose_attempts_>=maximum_pose_casters) return false;
        ++pose_attempts_;return true;
    }
    mesh_map::Budget& mesh_budget() noexcept {return mesh_budget_;}
    bool reserve_mesh(float radius) noexcept {
        return active()&&mesh_&&budget_.attempts<maximum_attempts&&
               budget_.casters+pending_.jobs.size()<maximum_casters&&mesh_budget_.reserve(radius,grid_);
    }
    // Static features use the same verified candidate geometry as the
    // local world capture, and the same depth kernel as dynamic casters.
    // Called after the native BSP pass selected +b8, before dynamic
    // traversal, with a reserved fraction of the shared shadow budget.
    template<class NativeHeight,class NativeTransform>
    void submit_structures(const void* render_state,const void* system_state,
                           NativeHeight&& height,NativeTransform&& transform) noexcept {
        if(!active()||!mesh_||!structures_||!render_state||!system_state||!driver_) return;
        WorkTimer timer(static_ticks_);
        mesh_map::StaticPhase phase(mesh_budget_);
        try {
            namespace scene=fw031::shadow_scene;
            const auto count=field<unsigned>(render_state,0x2c);
            if(!count||count>32u) return;
            std::array<scene::Plane,32> planes{};
            for(unsigned i=0;i<count;++i) {
                const auto off=static_cast<std::size_t>(i)*12u;
                planes[i]={field<scene::Point>(system_state,0x6c+off),field<scene::Point>(system_state,0x4ec+off)};
                if(!scene::valid_plane(planes[i])) return;
            }
            const auto* root=field<const std::uint8_t*>(world_,0xec);
            const auto* registry=field<const std::uint8_t*>(driver_,0x178);
            const auto materials=registry?field<unsigned>(registry,0x8014):0u;
            const auto* entries=registry?field<const std::uint8_t*>(registry,0x8018):nullptr;
            if(!root||!entries||!materials||materials>0x400u) return;
            const auto frustum=std::span<const scene::Plane>(planes).first(count);
            std::array<const std::uint8_t*,256> stack{};
            unsigned pending=1;stack[0]=root;
            mesh_map::Caster caster;
            const auto sample=[&](float x,float y,float& z) {
                float point[3]{x,y,0};
                if(!height(world_,point)) return false;
                z=point[2];return true;
            };
            while(pending&&static_visited_<scene::static_tree_cap&&
                  mesh_budget_.static_roots<mesh_map::static_root_cap&&mesh_budget_.remaining_visits()&&
                  mesh_budget_.draw_room()) {
                const auto* node=stack[--pending];++static_visited_;
                const auto centre=field<scene::Point>(node,0xc);
                const auto radius=field<float>(node,0x18);
                if(!scene::sphere_visible(centre,radius,frustum)) continue;
                const auto* inst=field<const std::uint8_t*>(node,8);
                if(!inst) {
                    for(unsigned offset:{0x24u,0x20u}) {
                        const auto* child=field<const std::uint8_t*>(node,offset);
                        if(child) {
                            if(pending>=stack.size()) return;
                            stack[pending++]=child;
                        }
                    }
                    continue;
                }
                if(field<unsigned>(inst,0x20)&0xcu) continue;
                const auto* model=field<const std::uint8_t*>(inst,0xb4);
                if(!model) continue;
                const auto* name=reinterpret_cast<const char*>(model+0x1c);
                std::size_t length=0;while(length<20u&&name[length]) ++length;
                if(!scene::static_class({name,length})) continue;
                const auto parts_count=field<unsigned>(model,0x34),lod=field<unsigned>(inst,0xb8);
                const auto* parts=field<const std::uint8_t*>(model,0x64);
                if(!parts||!parts_count||parts_count>8u||lod>=parts_count) continue;
                const auto* part=parts+static_cast<std::size_t>(lod)*0x38u;
                const auto nv=field<unsigned>(part,4),nf=field<unsigned>(part,8);
                const auto* vertices=field<const std::uint8_t*>(part,0x28);
                const auto* faces=field<const std::uint8_t*>(part,0x2c);
                if(!nv||!nf||nv>4096u||nf>4096u||!vertices||!faces||
                   field<unsigned>(part,0xc)!=3u||field<unsigned>(part,0x10)!=1u||
                   !grid_.contains(centre.x,centre.y)||!mesh_budget_.reserve(radius,grid_)) continue;
                float ground=0;
                if(!sample(centre.x,centre.y,ground)||!std::isfinite(ground)) continue;
                Footprint footprint;
                footprint.vertices[0]={centre.x,centre.y,ground};
                footprint.alpha=static_cast<unsigned>(std::lround(static_cast<double>(strength_)*2.55));
                float matrix[16]{};std::memcpy(matrix,inst+0x2c,sizeof(matrix));
                {
                    mesh_map::Capture capture(inst,caster,mesh_budget_,true);
                    capture.add(nv,nf,[&](unsigned i,mesh_map::lab::Vec3& out) {
                        Point world{};
                        if(!affine_point(matrix,field<Point>(vertices,static_cast<std::size_t>(i)*0x14u),world)) return false;
                        out=mesh_map::convert(world);return true;
                    },[&](unsigned i,std::array<unsigned,3>& indices,bool& opaque) {
                        const auto* row=faces+static_cast<std::size_t>(i)*0x24u;
                        const auto material=field<unsigned>(row,0);
                        indices={field<unsigned>(row,0x14),field<unsigned>(row,0x18),field<unsigned>(row,0x1c)};
                        if(material>=materials) return false;
                        opaque=!(field<unsigned>(row,0x10)&0x80000000u)&&
                            !(field<std::uint8_t>(entries+static_cast<std::size_t>(material)*12u,0)&0x10u);
                        return true;
                    });
                }
                if(receiver_bridge_) receiver_frame_.append_static(caster);
                mesh_map::Patch scratch;
                const auto* patch=mesh_map::build_cached(patch_cache(),caster,footprint,
                    {centre.x,centre.y,centre.z},radius,grid_,mesh_budget_,sample,scratch);
                if(!patch) continue;
                if(!ensure_texture()) return;
                submit_mesh(*patch,transform);
            }
        } catch(...) {
            // Static shadows are optional cosmetics; no partial mesh or
            // native state changes survive a failed candidate.
        }
    }
    template<class NativeHeight,class NativeTransform>
    void submit(Point centre,float origin_z,float radius,const Lights& lights,const PosePoints& pose,
                const mesh_map::Caster& caster,NativeHeight&& height,NativeTransform&& transform) {
        if(!active()||budget_.casters+pending_.jobs.size()>=maximum_casters||
           !budget_.try_candidate()) return;
        WorkTimer submit_timer(dynamic_submit_ticks_);
        Footprint footprint;
        const auto sample=[&](float x,float y,float& z) {
            float p[3]{x,y,0};
            if(!height(world_,p)) return false;
            z=p[2];return true;
        };
        if(!build(centre,origin_z,radius,grid_,strength_,sample,footprint)||!ensure_texture()) return;
        const auto draw=[&](std::array<DrawVertex,3>& tri) {
            layer_(display_,11,tri.data(),3,1,texture_,0,0xffffffffu);
        };
        Footprint fallback=footprint;
        bool directed=false,posed=false;
        const auto prepare_fallback=[&] {
            if(!directional_||directed) return;
            Footprint candidate;
            if(posed_&&project_pose(footprint,centre,radius,grid_,lights,pose,sample,candidate)) {
                fallback=candidate;directed=true;posed=true;
            } else if(project(footprint,centre,radius,grid_,lights,sample,candidate)) {
                fallback=candidate;directed=true;
            }
        };
        // Cache hits still use the validated immediate native path.
        // Only new dynamic mesh masks are deferred, within this same
        // visibility pass. Native model draws and state are never delayed.
        if(mesh_&&caster.complete&&!caster.triangles.empty()) {
            WorkTimer timer(dynamic_ticks_);
            try {
                mesh_map::Patch scratch;
                const mesh_map::Patch* result=nullptr;
                if(gpu_&&pending_.room()) {
                    auto* cache=patch_cache();
                    if(cache&&caster.cache_tag) {
                        result=cache->find(caster,footprint,centre,radius,grid_,mesh_budget_,sample);
                        if(result) ++mesh_budget_.cache_hits;
                        else ++mesh_budget_.cache_misses;
                    }
                    if(!result) {
                        mesh_map::PreparedPatch work;
                        if(mesh_map::prepare_patch(caster,footprint,centre,radius,grid_,mesh_budget_,sample,work)) {
                            prepare_fallback();
                            if(pending_.push(caster,work,footprint,fallback,centre,radius,directed,posed)) return;
                            if(mesh_map::raster_prepared(work,caster.triangles,mesh_budget_,scratch)) {
                                if(cache) cache->store(caster,footprint,centre,radius,grid_,false,scratch);
                                result=&scratch;
                            }
                        }
                    }
                } else {
                    result=mesh_map::build_cached(patch_cache(),caster,footprint,centre,radius,
                        grid_,mesh_budget_,sample,scratch);
                }
                if(result&&submit_mesh(*result,transform)) {
                    budget_.submitted();return;
                }
            } catch(...) {
                // Allocation failure is visual only; use old footprint.
            }
        }
        prepare_fallback();
        if(emit(fallback,transform,draw)) {
            budget_.submitted();
            if(directed) ++directed_;
            if(posed) ++posed_count_;
        }
    }

    template<class NativeTransform>
    void finish_dynamic(NativeTransform&& transform) noexcept {
        if(pending_.jobs.empty()) return;
        WorkTimer total_timer(dynamic_submit_ticks_);
        WorkTimer mesh_timer(dynamic_ticks_);
        namespace batch=terrain_gpu::batch;
        std::vector<batch::Result> results;
        bool accelerated=false;
        std::uint64_t bytes=0,buffer_bytes=0;
        bool buffers_reused=false;
        try {
            batch::Prepared prepared;
            const auto available=mesh_budget_.visits<mesh_map::pass_visit_cap?
                mesh_map::pass_visit_cap-mesh_budget_.visits:0u;
            if(gpu_&&pending_.prefer_gpu()&&pending_.pack(available,prepared)) {
                ++gpu_attempts_;
                {
                    WorkTimer gpu_timer(gpu_ticks_);
                    accelerated=gpu_->run(prepared,results,bytes,buffer_bytes,buffers_reused);
                }
                if(accelerated) {
                    mesh_budget_.visits+=prepared.visits;
                    gpu_jobs_=static_cast<unsigned>(pending_.jobs.size());
                    gpu_probes_=static_cast<unsigned>(results.size());gpu_bytes_=bytes;
                    gpu_buffer_bytes_=buffer_bytes;gpu_buffers_reused_=buffers_reused;
                }
            }
        } catch(...) {accelerated=false;}
        const auto draw=[&](std::array<DrawVertex,3>& tri) {
            layer_(display_,11,tri.data(),3,1,texture_,0,0xffffffffu);
        };
        std::size_t offset=0;
        for(auto& job:pending_.jobs) {
            const auto count=job.work.patch.samples.size();
            bool submitted=false;
            try {
                mesh_map::Patch scratch;
                bool built=accelerated&&terrain_gpu::finish_gpu(job,mesh_budget_,
                    std::span<const batch::Result>(results).subspan(offset,count),scratch);
                if(!built) {
                    ++gpu_cpu_jobs_;
                    built=mesh_map::raster_prepared(job.work,job.caster.triangles,mesh_budget_,scratch);
                }
                if(built) {
                    auto* cache=patch_cache();
                    const auto& patch=cache?cache->store_completed(job.caster,job.contact,
                        job.centre,job.radius,grid_,scratch):scratch;
                    submitted=submit_mesh(patch,transform);
                }
            } catch(...) {submitted=false;}
            if(!submitted&&emit(job.fallback,transform,draw)) {
                submitted=true;
                if(job.directed) ++directed_;
                if(job.posed) ++posed_count_;
            }
            if(submitted) budget_.submitted();
            offset+=count;
        }
        pending_.clear();
    }
    ~Pass() {
        active_receiver()=previous_receiver_;
        if(probe_bridge_) {
            auto& demand=light_demand();
            const bool was_idle=demand.idle();
            demand.finish_pass(observations_.draws,observations_.matched||receiver_frame_.budget.applied!=0);
            if(!was_idle&&demand.idle())
                re::log("FW MODEL LIGHT v1: no matching native samples, masks idle, probe retained\n");
            else if(demand.confirmed())
                re::log("FW MODEL LIGHT v1: native sampling confirmed, masks active, resumed=%u\n",
                        static_cast<unsigned>(was_idle));
        }
        if(receiver_bridge_) {
            static thread_local ReceiverWorkWindow receiver_work;
            receiver_work.add(receiver_frame_.budget,receiver_ticks_,prefix_ticks_);
        }
        // Low-volume evidence of submissions, not proof of on-screen pixels.
        static unsigned passes=0;
        if(!active()||(!budget_.attempts&&!static_visited_)||passes==0xffffffffu) return;
        ++passes;
        if(mesh_) {
            static thread_local ShadowWorkWindow work;
            work.add(mesh_budget_,dynamic_submit_ticks_,static_ticks_);
            if(settings().gpu) {
                static thread_local TerrainGpuWorkWindow gpu_work;
                gpu_work.add(gpu_attempts_,gpu_jobs_,gpu_probes_,gpu_cpu_jobs_,
                    gpu_bytes_,gpu_buffer_bytes_,gpu_buffers_reused_,gpu_ticks_);
            }
        }
        // Sparse diagnostics retain the same pass numbering as v2.
        if((gpu_attempts_||gpu_cpu_jobs_)&&(passes<=4u||(passes&(passes-1u))==0)) {
            LARGE_INTEGER frequency{};
            const auto scale=QueryPerformanceFrequency(&frequency)&&frequency.QuadPart>0?
                1000.0/static_cast<double>(frequency.QuadPart):0.0;
            re::log("FW TERRAIN GPU v1: pass=%u attempts=%u jobs=%u probes=%u cpu_jobs=%u gpu_mib=%.2f gpu_wall_ms=%.3f\n",
                passes,gpu_attempts_,gpu_jobs_,gpu_probes_,gpu_cpu_jobs_,
                static_cast<double>(gpu_bytes_)/(1024.*1024.),static_cast<double>(gpu_ticks_)*scale);
        }
        if(passes<=4u||(passes&(passes-1u))==0)
            re::log("FW CONTACT SHADOW: pass=%u attempts=%u submitted=%u directional=%u posed=%u pose_attempts=%u texture_ready=%u",
                    passes,budget_.attempts,budget_.casters,directed_,posed_count_,pose_attempts_,
                    static_cast<unsigned>(texture_ready_));
        if(mesh_&&(passes<=4u||(passes&(passes-1u))==0)) {
            LARGE_INTEGER frequency{};
            const auto scale=QueryPerformanceFrequency(&frequency)&&frequency.QuadPart>0?
                1000.0/static_cast<double>(frequency.QuadPart):0.0;
            re::log("FW MESH SHADOW v2: pass=%u dynamic_roots=%u dynamic_submitted=%u static_visited=%u static_roots=%u static_submitted=%u vertices=%u faces=%u texel_visits=%llu samples=%u draw_triangles=%u dynamic_map_ms=%.3f static_ms=%.3f interior_triangles=%u\n",
                passes,mesh_budget_.roots,mesh_budget_.submitted-mesh_budget_.static_submitted,
                static_visited_,mesh_budget_.static_roots,mesh_budget_.static_submitted,
                mesh_budget_.vertices,mesh_budget_.faces,static_cast<unsigned long long>(mesh_budget_.visits),
                mesh_budget_.samples,mesh_budget_.draws,static_cast<double>(dynamic_ticks_)*scale,
                static_cast<double>(static_ticks_)*scale,mesh_budget_.interior_draws);
        }
    }
private:
    static Pass*& active_receiver() noexcept {static thread_local Pass* current=nullptr;return current;}
    ReceiverScope shade_receiver(const void* surface,const float* model_view,const float* world_view,
                                 std::span<const mesh_map::lab::Vec3> captured) {
        auto& frame=receiver_frame_;
        const auto nv=field<unsigned>(surface,0x34),nf=field<unsigned>(surface,0x38);
        const auto* vertices=field<const std::uint8_t*>(surface,0x64);
        const auto* faces=field<const std::uint8_t*>(surface,0x68);
        if(!nv||!nf) return {};
        if(!vertices||!faces||!frame.budget.reserve(nv,nf)) {
            if(shared_sample_) shared_scene_.omit();
            return {};
        }
        const auto* registry=field<const std::uint8_t*>(driver_,0x178);
        const auto count=registry?field<unsigned>(registry,0x8014):0u;
        const auto* entries=registry?field<const std::uint8_t*>(registry,0x8018):nullptr;
        const ViewInverse inverse(world_view);
        if(!entries||!count||count>0x400u||!inverse.valid()) {
            if(shared_sample_) shared_scene_.omit();
            return {};
        }
        auto& data=frame.node;
        data.faces.resize(nf);
        Point origin_view{},origin{};
        if(!affine_point(model_view,{},origin_view)||!inverse.apply(origin_view,origin)) {
            if(shared_sample_) shared_scene_.omit();
            return {};
        }
        // A successful terrain capture just validated and transformed
        // this exact node. Copy only owned positions, never game pointers.
        // Root mismatches, attachments and rejected captures use the
        // original receiver transform path.
        if(captured.size()==nv) {
            data.points.assign(captured.begin(),captured.end());
        } else {
            data.points.resize(nv);
            for(unsigned i=0;i<nv;++i) {
                const auto* row=vertices+static_cast<std::size_t>(i)*0x24u;
                Point view{},world{};
                if(!affine_point(model_view,field<Point>(row,0),view)||!inverse.apply(view,world)) {
                    if(shared_sample_) shared_scene_.omit();
                    return {};
                }
                data.points[i]=mesh_map::convert(world);
            }
        }
        for(unsigned i=0;i<nf;++i) {
            const auto* row=faces+static_cast<std::size_t>(i)*0x24u;
            const auto material=field<unsigned>(row,0);
            auto& face=data.faces[i];face={};
            face.indices={field<unsigned>(row,0x14),field<unsigned>(row,0x18),field<unsigned>(row,0x1c)};
            if(material>=count||face.indices[0]>=nv||face.indices[1]>=nv||face.indices[2]>=nv) {
                if(shared_sample_) shared_scene_.omit();
                return {};
            }
            face.opaque=(field<std::uint8_t>(entries+static_cast<std::size_t>(material)*12u,0)&0x10u)==0;
            if(!face.opaque) continue;
            Point view{},normal{};
            if(!affine_point(model_view,field<Point>(row,4),view)||!inverse.apply(view,normal)) {
                if(shared_sample_) shared_scene_.omit();
                return {};
            }
            face.normal=mesh_map::convert(normal)-mesh_map::convert(origin);
        }
        if(!model_shadow::prepare_node(data)) {
            if(shared_sample_&&std::any_of(data.faces.begin(),data.faces.end(),
                [](const model_shadow::Face& face){return face.opaque;})) shared_scene_.omit();
            return {};
        }
        if(shared_sample_) model_shadow::append_shared(shared_scene_,shared_root_,data);
        const auto* stat=frame.structures?&frame.structures->depth:nullptr;
        bool shaded=model_shadow::shade_prepared(data,stat,receiver_strength_,frame.budget,
            receiver_cache_?&model_shadow::self_cache():nullptr,
            self_gpu_&&self_gpu_->available()?&self_warm_:nullptr);
        if(prefix_enabled_&&shared_root_) {
            // Evaluate before adding this node, excluding self geometry
            // by construction. The next synchronous draw can use this
            // current-pass candidate; nothing persists into another pass.
            WorkTimer prefix_timer(prefix_ticks_);
            const auto dark_before=frame.budget.prefix_new_dark_faces;
            if(prefix_scene_.shade(shared_root_,data,receiver_strength_,frame.budget,prefix_index_)) {
                if(!shaded) ++frame.budget.masked_nodes;
                frame.budget.masked_faces+=frame.budget.prefix_new_dark_faces-dark_before;
                shaded=true;
            }
            (void)prefix_scene_.append(shared_root_,data,frame.budget);
        }
        const bool ambient=ambient_bridge_&&model_shadow::ambient_crease_mask(
            data,ambient_strength_,frame.budget,ambient_work_,ambient_factors_);
        if(!shaded&&!ambient) return {};
        return ReceiverScope(shaded?receiver_bridge_:nullptr,ambient?ambient_bridge_:nullptr,
                             vertices,faces,data.factors,ambient_factors_,frame.budget);
    }
    template<class Transform>
    bool submit_mesh(const mesh_map::Patch& patch,Transform&& transform) {
        // Query the live input-space clip planes after all model updates.
        // The driver only copies these words and draws this patch synchronously.
        using Query=int(__cdecl*)(void*);
        const auto query=field<Query>(driver_,0x8c);
        mesh_map::ClipVolume clip;
        const bool available=query&&query(clip.words.data())==1;
        return mesh_map::emit_clipped(patch,mesh_budget_,transform,
            [&](std::array<DrawVertex,3>& tri,std::uint32_t planes) {
                layer_(display_,11,tri.data(),3,1,texture_,0,planes);
            },available?&clip:nullptr,&mesh_view_);
    }
    mesh_map::PatchCache* patch_cache() noexcept {
        if(!cache_) return nullptr;
        static thread_local mesh_map::PatchCache cache;
        return &cache;
    }
    bool ensure_texture() {
        if(!texture_checked_) {
            texture_checked_=true;
            texture_ready_=assets_ready()&&fw031::hud_get_texture_ready(display_,asset_path,texture_);
        }
        return texture_ready_;
    }
    std::uint8_t* world_=nullptr;
    void* display_=nullptr;
    void* driver_=nullptr;
    Grid grid_{};
    LayerFn layer_=nullptr;
    Budget budget_{};
    mesh_map::Budget mesh_budget_{};
    std::vector<DrawVertex> mesh_view_;
    std::uint32_t texture_=0;
    int strength_=0;
    unsigned directed_=0,posed_count_=0,pose_attempts_=0;
    unsigned static_visited_=0;
    std::uint64_t dynamic_ticks_=0,dynamic_submit_ticks_=0,static_ticks_=0,receiver_ticks_=0;
    Pass* previous_receiver_=nullptr;
    ReceiverBridge receiver_bridge_=nullptr,ambient_bridge_=nullptr,probe_bridge_=nullptr;
    LightObservations observations_;
    unsigned ambient_strength_=0;
    model_shadow::AmbientCreaseWorkspace ambient_work_;
    std::vector<std::uint8_t> ambient_factors_;
    model_shadow::Frame receiver_frame_{};
    fw031::shadow_lab::shared_scene::Scene shared_scene_{true};
    model_shadow::SelfWarmQueue self_warm_{};
    model_shadow::prefix::Scene prefix_scene_{};
    bool prefix_enabled_=false,prefix_index_=true;
    std::uint64_t prefix_ticks_=0;
    terrain_gpu::Runtime* self_gpu_=nullptr;
    unsigned shared_root_=0;
    bool shared_sample_=false,shared_finished_=false;
    terrain_gpu::Runtime* gpu_=nullptr;
    terrain_gpu::Queue pending_{};
    unsigned gpu_attempts_=0,gpu_jobs_=0,gpu_probes_=0,gpu_cpu_jobs_=0;
    std::uint64_t gpu_bytes_=0,gpu_buffer_bytes_=0,gpu_ticks_=0;
    bool gpu_buffers_reused_=false;
    int receiver_strength_=0;
    bool receiver_cache_=false;
    bool directional_=false,posed_=false,mesh_=false,structures_=false,cache_=false,
         texture_checked_=false,texture_ready_=false;
};

} // namespace fw031::contact_shadows
