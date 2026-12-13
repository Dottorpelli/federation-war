#pragma once
#include "fw_shadow_scene_wire.h"
#include "fw_projected_shadow.h"
#include "re.h"
#include <windows.h>
#include <cstdio>
#include <cstring>

namespace fw031::shadow_scene {
template<class T> inline T field(const void* p,std::size_t offset) {
    T value{};std::memcpy(&value,static_cast<const std::uint8_t*>(p)+offset,sizeof(T));return value;
}
struct Request {
    CaptureSchedule schedule;
    bool enabled=false,terrain=true,structures=true;
};
inline Request& request() {
    static Request r=[] {
        Request result;
        char path[MAX_PATH]{};
        const auto n=GetFullPathNameA("FederationWar\\visuals.ini",MAX_PATH,path,nullptr);
        if(n&&n<MAX_PATH) {
            result.enabled=GetPrivateProfileIntA("Shadows","CaptureScene",0,path)==1u;
            result.terrain=GetPrivateProfileIntA("Shadows","CaptureSceneTerrain",1,path)!=0;
            result.structures=GetPrivateProfileIntA("Shadows","CaptureSceneStructures",1,path)!=0;
            result.schedule.target=std::clamp(GetPrivateProfileIntA("Shadows","CaptureScenePass",60,path),1u,100000u);
            result.schedule.minimum=std::clamp(GetPrivateProfileIntA("Shadows","CaptureSceneMinTriangles",
                default_min_triangles,path),1u,triangle_cap);
            if(result.enabled)
                re::log("FW SHADOW SCENE: armed target=%u min_triangles=%u attempts_max=%u retry_ms=%u\n",
                    result.schedule.target,result.schedule.minimum,capture_attempt_cap,
                    static_cast<unsigned>(capture_retry_ms));
        }
        return result;
    }();
    return r;
}
inline bool directory(const char* path,bool create) noexcept {
    if(create&&!CreateDirectoryA(path,nullptr)&&GetLastError()!=ERROR_ALREADY_EXISTS) return false;
    const auto attrs=GetFileAttributesA(path);
    return attrs!=INVALID_FILE_ATTRIBUTES&&(attrs&FILE_ATTRIBUTE_DIRECTORY)&&
           !(attrs&FILE_ATTRIBUTE_REPARSE_POINT);
}
inline bool save(const Scene& scene) {
    std::vector<std::uint8_t> bytes;
    if(!encode(scene,bytes)) {
        re::log("FW SHADOW SCENE: encode rejected\n");return false;
    }
    if(!directory("FederationWar",false)) {
        re::log("FW SHADOW SCENE: invalid FederationWar directory\n");return false;
    }
    if(!directory("FederationWar\\shadow-capture",true)) {
        re::log("FW SHADOW SCENE: capture directory unavailable error=%lu\n",
            static_cast<unsigned long>(GetLastError()));return false;
    }
    char name[MAX_PATH]{};
    const int n=std::snprintf(name,sizeof(name),"FederationWar\\shadow-capture\\scene-%lu-%llu.fwscene",
        static_cast<unsigned long>(GetCurrentProcessId()),static_cast<unsigned long long>(GetTickCount64()));
    if(n<=0||n>=static_cast<int>(sizeof(name))) return false;
    const HANDLE file=CreateFileA(name,GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file==INVALID_HANDLE_VALUE) {
        re::log("FW SHADOW SCENE: create file failed error=%lu\n",
            static_cast<unsigned long>(GetLastError()));return false;
    }
    const auto size=static_cast<DWORD>(bytes.size());
    DWORD written=0;
    const bool ok=WriteFile(file,bytes.data(),size,&written,nullptr)!=0&&written==size;
    const auto error=ok?0ul:static_cast<unsigned long>(GetLastError());
    CloseHandle(file);
    if(!ok) {
        DeleteFileA(name);
        re::log("FW SHADOW SCENE: incomplete write bytes=%lu/%lu error=%lu\n",
            static_cast<unsigned long>(written),static_cast<unsigned long>(size),error);
        return false;
    }
    re::log("FW SHADOW SCENE: local-only %s triangles=%u model_triangles=%u terrain_triangles=%u nodes=%u/%u filtered=%u flags=%u\n",
        name,static_cast<unsigned>(scene.triangles.size()),static_cast<unsigned>(scene.model_triangles()),
        scene.terrain_triangles,scene.nodes_saved,scene.nodes_seen,scene.faces_filtered,scene.flags);
    return true;
}
class Pass;
inline Pass*& active_pass() noexcept {static thread_local Pass* current=nullptr;return current;}

class Pass {
public:
    Pass(std::uint8_t* world,void* driver,const float* world_view,bool rendering,
         const void* render_state,const void* system_state) noexcept:
        previous_(active_pass()) {
        active_pass()=nullptr; // nested visibility pass never contaminates parent capture
        auto& r=request();
        if(!r.enabled||r.schedule.complete||!rendering||!world||!driver||!world_view||
           world!=re::orig<std::uint8_t* __cdecl()>(0x4f0080)()) return;
        if(!r.schedule.due(GetTickCount64())) return;
        re::log("FW SHADOW SCENE: attempt=%u eligible_pass=%llu\n",
            r.schedule.attempts,static_cast<unsigned long long>(r.schedule.passes));
        const contact_shadows::ViewInverse inverse(world_view);
        contact_shadows::Point camera{};
        if(!inverse.valid()||!inverse.apply({},camera)) {
            re::log("FW SHADOW SCENE: invalid world-to-view basis\n");
            report_exhausted(r.schedule);return;
        }
        auto& s=collector_.scene;
        s.camera={camera.x,camera.y,camera.z};
        // Camera looks along native view -Z. Recover the two unit axes
        // from the verified rigid rotation without subtracting positions.
        s.forward={-world_view[2],-world_view[6],-world_view[10]};
        s.up={world_view[1],world_view[5],world_view[9]};
        if(!valid_camera(s)) {
            re::log("FW SHADOW SCENE: invalid recovered camera axes\n");
            report_exhausted(r.schedule);return;
        }
        s.extended=true;
        if(render_state&&system_state) {
            const auto count=field<unsigned>(render_state,0x2c);
            if(count&&count<=planes_.size()) {
                bool good=true;
                for(unsigned i=0;i<count;++i) {
                    const auto off=static_cast<std::size_t>(i)*12u;
                    planes_[i]={field<Point>(system_state,0x6c+off),field<Point>(system_state,0x4ec+off)};
                    good=good&&valid_plane(planes_[i]);
                }
                if(good) plane_count_=count;
            }
            s.projection=recover_projection(s,std::span<const Plane>(planes_).first(plane_count_),
                field<float>(render_state,4),field<float>(render_state,8));
            re::log("FW SHADOW SCENE: native_projection=%u near=%.6f far=%.6f tan_v=%.6f aspect=%.6f planes=%u\n",
                static_cast<unsigned>(s.projection.valid()),static_cast<double>(s.projection.near_distance),
                static_cast<double>(s.projection.far_distance),static_cast<double>(s.projection.tan_vertical),
                static_cast<double>(s.projection.aspect),plane_count_);
        }
        world_=world;driver_=driver;inverse_=inverse;active_pass()=this;
    }
    ~Pass() noexcept {
        const bool current=active_pass()==this;
        active_pass()=previous_;
        if(!current) return;
        auto& schedule=request().schedule;
        auto& scene=collector_.scene;
        re::log("FW SHADOW SCENE: result attempt=%u nodes=%u/%u triangles=%u vertices_examined=%u faces_examined=%u filtered=%u unknown_material=%u alpha_material=%u registry_missing_nodes=%u invalid_nodes=%u flags=%u\n",
            schedule.attempts,scene.nodes_saved,scene.nodes_seen,
            static_cast<unsigned>(scene.triangles.size()),collector_.vertices_examined,
            collector_.faces_examined,scene.faces_filtered,unknown_faces_,alpha_faces_,
            registry_missing_nodes_,invalid_nodes_,scene.flags);
        if(!schedule.enough(scene.triangles.size())) {
            re::log("FW SHADOW SCENE: insufficient triangles; min=%u\n",schedule.minimum);
            report_exhausted(schedule);return;
        }
        try {
            if(!valid(scene)) {
                re::log("FW SHADOW SCENE: invalid scene; retry eligible\n");
                report_exhausted(schedule);return;
            }
            if(request().structures) {
                try {capture_structures();}
                catch(...) {scene.flags|=static_cropped;}
            }
            if(request().terrain) {
                try {capture_terrain();}
                catch(...) {
                    scene.flags|=terrain_unavailable;
                    re::log("FW SHADOW SCENE: terrain capture allocation failed; model-only fallback\n");
                }
            }
            // A valid scene reached disk I/O. Stop on either success or
            // write failure; do not hammer a broken or full destination.
            re::log("FW SHADOW SCENE: world dynamic=%u static=%u static_nodes=%u visited=%u terrain=%u lights_roots=%u lit_roots=%u selected=%u usable=%u flags=%u\n",
                static_cast<unsigned>(scene.dynamic_triangles()),scene.static_triangles,scene.static_nodes,
                scene.static_visited,scene.terrain_triangles,scene.lights.roots,scene.lights.lit_roots,
                scene.lights.selected,scene.lights.usable,scene.flags);
            schedule.finish();
            if(!save(scene)) re::log("FW SHADOW SCENE: file not saved; check destination\n");
        } catch(...) {
            schedule.finish();
            re::log("FW SHADOW SCENE: allocation or write exception; stopped\n");
        }
    }
    Pass(const Pass&)=delete;
    Pass& operator=(const Pass&)=delete;
    static void capture(const void* node,const float* model_view) noexcept {
        auto* pass=active_pass();
        if(!pass||!node||!model_view) return;
        try {pass->add(node,model_view);}
        catch(...) {
            // An allocation failure disables further capture work only.
            pass->collector_.scene.flags|=truncated;
        }
    }
    static void lights(const void* root,std::uint8_t* const* list,unsigned count) noexcept {
        auto* pass=active_pass();
        if(!pass||!root||field<int>(root,0xa4)!=0||
           field<const std::uint8_t*>(root,0xdc)!=pass->world_) return;
        auto& evidence=pass->collector_.scene.lights;
        if(evidence.roots>=node_cap) return;
        ++evidence.roots;
        if(!list||!count||count>4u) return;
        ++evidence.lit_roots;evidence.selected+=count;
        const auto pos=field<Point>(root,0x18),offset=field<Point>(root,0xc0);
        const Point centre{pos.x+offset.x,pos.y+offset.y,pos.z+offset.z};
        for(unsigned i=0;i<count;++i) {
            const auto* light=list[i];
            if(light) record_light(evidence,centre,field<Point>(light,0x28),
                field<Point>(light,0xa0),field<float>(light,0x5c));
        }
    }
private:
    static void report_exhausted(const CaptureSchedule& schedule) noexcept {
        if(schedule.exhausted())
            re::log("FW SHADOW SCENE: retry limit reached; restart to rearm\n");
    }
    void capture_structures() {
        auto& scene=collector_.scene;
        // Native feature sphere tree built by 54a750 and stored at
        // world+ec by 54a970. 54adc0 rejects hidden leaves (flags c).
        const auto* root=world_?field<const std::uint8_t*>(world_,0xec):nullptr;
        if(!root||!plane_count_) {scene.flags|=static_unavailable;return;}
        std::array<const std::uint8_t*,static_tree_cap> stack{};
        unsigned pending=1,instances=0;
        stack[0]=root;
        const auto planes=std::span<const Plane>(planes_).first(plane_count_);
        while(pending) {
            if(scene.static_visited>=static_tree_cap||instances>=static_instance_cap||
               scene.static_triangles>=static_triangle_cap||(scene.flags&truncated)) {
                scene.flags|=static_cropped;break;
            }
            const auto* node=stack[--pending];++scene.static_visited;
            if(!sphere_visible(field<Point>(node,0xc),field<float>(node,0x18),planes)) continue;
            const auto* inst=field<const std::uint8_t*>(node,8);
            if(!inst) {
                for(unsigned offset:{0x24u,0x20u}) {
                    const auto* child=field<const std::uint8_t*>(node,offset);
                    if(child) {
                        if(pending>=stack.size()) {scene.flags|=static_cropped;return;}
                        stack[pending++]=child;
                    }
                }
                continue;
            }
            ++instances;
            if(field<unsigned>(inst,0x20)&0xcu) continue;
            const auto* model=field<const std::uint8_t*>(inst,0xb4);
            if(!model) continue;
            const auto* name=reinterpret_cast<const char*>(model+0x1c);
            std::size_t length=0;while(length<20u&&name[length]) ++length;
            if(!static_class({name,length})) continue;
            // Native BSP renderer selected part +b8 in 54bc90.
            const auto count=field<unsigned>(model,0x34),lod=field<unsigned>(inst,0xb8);
            const auto* parts=field<const std::uint8_t*>(model,0x64);
            if(!parts||!count||count>8u||lod>=count) continue;
            const auto* part=parts+static_cast<std::size_t>(lod)*0x38u;
            const auto nv=field<unsigned>(part,4),nf=field<unsigned>(part,8);
            if(!nv||!nf||nv>4096u||nf>4096u||field<unsigned>(part,0xc)!=3u||
               field<unsigned>(part,0x10)!=1u) continue;
            if(nf>static_triangle_cap-scene.static_triangles||
               nf>triangle_cap-scene.triangles.size()) {
                scene.flags|=static_cropped;continue;
            }
            const auto* vertices=field<const std::uint8_t*>(part,0x28);
            const auto* faces=field<const std::uint8_t*>(part,0x2c);
            if(!vertices||!faces) continue;
            float matrix[16]{};std::memcpy(matrix,inst+0x2c,sizeof(matrix));
            const auto* registry=field<const std::uint8_t*>(driver_,0x178);
            const auto materials=registry?field<unsigned>(registry,0x8014):0u;
            const auto* entries=registry?field<const std::uint8_t*>(registry,0x8018):nullptr;
            const auto before=scene.triangles.size();
            if(collector_.add(nv,nf,[&](unsigned i,Point& point) {
                const auto row=field<Point>(vertices,static_cast<std::size_t>(i)*0x14u);
                contact_shadows::Point out{};
                if(!contact_shadows::affine_point(matrix,{row.x,row.y,row.z},out)) return false;
                point={out.x,out.y,out.z};return finite(point);
            },[&](unsigned i,Face& f) {
                const auto* row=faces+static_cast<std::size_t>(i)*0x24u;
                const auto material=field<unsigned>(row,0);
                f.indices={field<unsigned>(row,0x14),field<unsigned>(row,0x18),field<unsigned>(row,0x1c)};
                f.opaque_candidate=entries&&materials<=0x400u&&material<materials&&
                    !(field<unsigned>(row,0x10)&0x80000000u)&&
                    !(field<std::uint8_t>(entries+static_cast<std::size_t>(material)*12u,0)&0x10u);
                return true;
            })) {
                scene.static_triangles+=static_cast<unsigned>(scene.triangles.size()-before);
                ++scene.static_nodes;
            }
        }
    }
    void capture_terrain() {
        auto& scene=collector_.scene;
        // Exact mission grid layout verified by grid_tri_height_544540
        // and upstream welt-terrain.md 3.2. No native terrain mutation.
        const auto* grid=world_?field<const std::uint8_t*>(world_,0xe0):nullptr;
        if(!grid) {scene.flags|=terrain_unavailable;return;}
        const TerrainGrid g{field<unsigned>(grid,0x1d9c),field<unsigned>(grid,0x1da0),
                            field<float>(grid,0x1da8)};
        const auto* data=field<const std::uint8_t*>(grid,0x1dcc);
        if(!g.valid()||!data) {scene.flags|=terrain_unavailable;return;}
        const auto count=field<unsigned>(grid,0x1da4);
        const auto inverse=field<float>(grid,0x1dac);
        if(count!=g.width*g.height||!std::isfinite(inverse)||
           std::abs(static_cast<double>(inverse)*g.step-1.0)>.01) {
            scene.flags|=terrain_unavailable;
            re::log("FW SHADOW SCENE: terrain grid rejected width=%u height=%u points=%u step=%.6f inverse=%.6f\n",
                g.width,g.height,count,static_cast<double>(g.step),static_cast<double>(inverse));
            return;
        }
        append_terrain(scene,g,[&](unsigned x,unsigned y,float& z) {
            if(x>=g.width||y>=g.height) return false;
            z=field<float>(data,(static_cast<std::size_t>(y)*g.width+x)*16u);
            return std::isfinite(z);
        });
    }
    void add(const void* node,const float* model_view) {
        if(collector_.scene.flags&truncated) return;
        const unsigned nv=field<unsigned>(node,0x34),nf=field<unsigned>(node,0x38);
        const auto* vertices=field<const std::uint8_t*>(node,0x64);
        const auto* faces=field<const std::uint8_t*>(node,0x68);
        // Same texture registry and P7 alpha flag used by the pinned
        // native D3D node draw. IDs themselves never leave this process.
        const auto* registry=field<const std::uint8_t*>(driver_,0x178);
        const auto count=registry?field<unsigned>(registry,0x8014):0u;
        const auto* entries=registry?field<const std::uint8_t*>(registry,0x8018):nullptr;
        if(nv&&nf&&(!entries||!count||count>0x400u)) ++registry_missing_nodes_;
        const auto flags_before=collector_.scene.flags;
        const auto saved_before=collector_.scene.nodes_saved;
        const auto seen_before=collector_.scene.nodes_seen;
        bool invalid=false;
        collector_.add(nv,nf,[&](unsigned i,Point& p) {
            if(!vertices) {invalid=true;return false;}
            const auto* row=vertices+static_cast<std::size_t>(i)*0x24u;
            contact_shadows::Point view{},world{};
            if(!contact_shadows::affine_point(model_view,{field<float>(row,0),field<float>(row,4),
                    field<float>(row,8)},view)||!inverse_.apply(view,world)) {
                invalid=true;return false;
            }
            p={world.x,world.y,world.z};
            if(!finite(p)) {invalid=true;return false;}
            return true;
        },[&](unsigned i,Face& f) {
            if(!faces) {invalid=true;return false;}
            const auto* row=faces+static_cast<std::size_t>(i)*0x24u;
            const auto material=field<unsigned>(row,0);
            f.indices={field<unsigned>(row,0x14),field<unsigned>(row,0x18),field<unsigned>(row,0x1c)};
            if(f.indices[0]>=nv||f.indices[1]>=nv||f.indices[2]>=nv) {
                invalid=true;return false;
            }
            if(!entries||!count||count>0x400u||material>=count||material>=0x400u) {
                ++unknown_faces_;
            } else if(field<std::uint8_t>(entries+static_cast<std::size_t>(material)*12u,0)&0x10u) {
                ++alpha_faces_;
            } else f.opaque_candidate=true;
            return true;
        });
        if(invalid||((collector_.scene.flags&invalid_node)&&!(flags_before&invalid_node))||
           (collector_.scene.nodes_seen>seen_before&&collector_.scene.nodes_saved==saved_before&&
            ((nv==0)!=(nf==0)||nv>4096u||nf>4096u))) ++invalid_nodes_;
    }
    Pass* previous_=nullptr;
    const std::uint8_t* world_=nullptr;
    void* driver_=nullptr;
    contact_shadows::ViewInverse inverse_{nullptr};
    Collector collector_{};
    std::array<Plane,32> planes_{};
    unsigned plane_count_=0;
    unsigned unknown_faces_=0,alpha_faces_=0,registry_missing_nodes_=0,invalid_nodes_=0;
};
} // namespace fw031::shadow_scene
