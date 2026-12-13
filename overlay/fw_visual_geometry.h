#pragma once
#include "fw_visual_geometry_cache.h"
#include "fw_model_focus.h"
#include "fw_remastered_models.h"

#if defined(_WIN32)
#include "re.h"
#include "fw_model_capture.h"
#include "fw_model_replacement.h"
#include <windows.h>
#include <new>

namespace fw_visual::geometry {

struct Settings {
    bool enabled=false;
    unsigned passes=1;
    int lod_percent=100;
    Limits limits;
    ModelFocus focus;
    ModelFocus capture_selection;
    ModelFocus replacement_selection;
    bool audit=true;
    bool targeted_remaster=false;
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
        s.targeted_remaster=GetPrivateProfileIntA("Geometry","TargetedRemaster",quality_preset?1:0,path)!=0;
        s.lod_percent=lod_distance_percent(static_cast<int>(GetPrivateProfileIntA(
            "Geometry","LODDistancePercent",default_lod_distance_percent(quality_preset),path)));
        s.limits.vertices=std::clamp(GetPrivateProfileIntA("Geometry","MaxVerticesPerNode",4096,path),128u,4096u);
        s.limits.triangles=std::clamp(GetPrivateProfileIntA("Geometry","MaxTrianglesPerNode",4096,path),128u,4096u);
        char name[64]{};
        const DWORD name_length=GetPrivateProfileStringA("Geometry","FocusModel","",name,
            static_cast<DWORD>(sizeof(name)),path);
        if(name_length<sizeof(name)-1u)
            s.focus=ModelFocus({name,name_length},
                GetPrivateProfileIntA("Geometry","FocusPasses",2,path),
                GetPrivateProfileIntA("Geometry","FocusOnly",0,path)!=0);
        char capture_name[64]{};
        const DWORD capture_length=GetPrivateProfileStringA("Geometry","CaptureModel","",capture_name,
            static_cast<DWORD>(sizeof(capture_name)),path);
        if(capture_length<sizeof(capture_name)-1u)
            s.capture_selection=ModelFocus({capture_name,capture_length},1,true);
        char replacement_name[64]{};
        const DWORD replacement_length=GetPrivateProfileStringA("Geometry","ReplacementModel","",replacement_name,
            static_cast<DWORD>(sizeof(replacement_name)),path);
        if(replacement_length<sizeof(replacement_name)-1u)
            s.replacement_selection=ModelFocus({replacement_name,replacement_length},1,true);
        s.audit=GetPrivateProfileIntA("Geometry","ModelAudit",1,path)!=0;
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
inline MeshCache& cache() {static MeshCache value;return value;}
inline void invalidate_cache() {cache().clear();}
inline void invalidate_node(const void* node) {cache().erase(node);}

// One line per actual candidate build, not one per draw. Cap the diagnostic
// volume for long sessions; repeated builds are explicitly not unique assets.
inline void audit_model(const char* name,int index,std::uint32_t nv,std::uint32_t nf,
                        const Mesh& candidate,unsigned passes) {
    static unsigned records=0;
    constexpr unsigned limit=4096;
    if(records>=limit) return;
    auto model=model_name(name);
    if(!valid_model_name(model)) model="<unnamed>";
    const auto out_v=candidate.faces.empty()?nv:static_cast<unsigned>(candidate.vertices.size());
    const auto out_f=candidate.faces.empty()?nf:static_cast<unsigned>(candidate.faces.size());
    re::log("FW MODEL v1: name=\"%.*s\" node=%d passes=%u in_v=%u in_f=%u candidate_v=%u candidate_f=%u",
        static_cast<int>(model.size()),model.data(),index,passes,nv,nf,out_v,out_f);
    if(++records==limit) re::log("FW MODEL v1: capped");
}

// Native driver uses an 8-byte vertex cache indexed from 0x10039fd8 and
// 16-bit batch indices. Limit every generated node to 4096 vertices, even
// though the original cache region is larger. Original large nodes bypass us.
inline std::uint8_t* render_node(std::uint8_t* node,std::uint32_t lod,void* shadow,
                                 const char* type_name,int node_index) {
    static_assert(sizeof(void*)==4,"Legacy geometry adapter is Win32-only");
    const auto& config=settings();
    if(lod!=0||!node) return node;
    const bool capturing=config.capture_selection.active()&&
        config.capture_selection.passes_for(0,model_name(type_name))!=0;
    if(!config.enabled&&!capturing) return node;
    const unsigned passes=config.enabled?(config.focus.active()?
        config.focus.passes_for(config.passes,model_name(type_name)):config.passes):0;
    if(!passes&&!capturing) return node;
    const auto nv=read<std::uint32_t>(node,0x34),nf=read<std::uint32_t>(node,0x38);
    if(!nv||!nf||nv>4096u||nf>4096u) return node;
    const auto* vertices=read<const void*>(node,0x64);
    const auto* faces=read<const void*>(node,0x68);
    if(!vertices||!faces) return node;
    if(capturing) capture::capture_once(model_name(type_name),node_index,vertices,faces,nv,nf);
    if(!passes||nv>config.limits.vertices||nf>config.limits.triangles) return node;
    try {
        const bool replacing=config.replacement_selection.active()&&
            config.replacement_selection.passes_for(0,model_name(type_name))!=0;
        const auto family=remastered::selected(config.targeted_remaster,config.focus.active(),passes,model_name(type_name));
        const auto* detail=cache().get(node,{vertices,faces,nv,nf,passes,replacing,static_cast<unsigned>(family)},[&] {
            Mesh source;source.vertices.resize(nv);source.faces.resize(nf);
            std::memcpy(source.vertices.data(),vertices,nv*sizeof(Vertex));
            std::memcpy(source.faces.data(),faces,nf*sizeof(Face));
            if(replacing) {
                Mesh authored;
                if(replacement::load(model_name(type_name),node_index,source,config.limits,authored))
                    return authored;
            }
            for(unsigned pass=0;pass<passes;++pass) {
                auto result=refine(source,config.limits,remastered::base_curve(family));
                if(result.faces.empty()) break;
                source=std::move(result);
            }
            if(family!=remastered::Family::none) {
                const auto before=source.faces.size();
                auto upgraded=remastered::extra(source,nf,family,config.limits);
                const bool added=!upgraded.faces.empty();
                if(added) source=std::move(upgraded);
                if(config.audit) {
                    static unsigned remaster_records=0;
                    if(remaster_records<2048u) {
                        ++remaster_records;
                        const auto name=model_name(type_name);
                        re::log("FW REMASTER v1: family=%s name=\"%.*s\" node=%d native_f=%u baseline_f=%u candidate_f=%u extra=%u normals=angle",
                            remastered::label(family),static_cast<int>(name.size()),name.data(),node_index,nf,
                            static_cast<unsigned>(before),static_cast<unsigned>(source.faces.size()),static_cast<unsigned>(added));
                    }
                }
            }
            if(source.faces.size()<=nf) source=Mesh{};
            if(config.audit) audit_model(type_name,node_index,nv,nf,source,passes);
            return source;
        });
        if(!detail) return node;
        // Current native flags (including fade) are refreshed on every draw.
        shadow_header(node,shadow,static_cast<std::uint32_t>(detail->vertices.size()),
                      static_cast<std::uint32_t>(detail->faces.size()),
                      static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(detail->vertices.data())),
                      static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(detail->faces.data())));
        return static_cast<std::uint8_t*>(shadow);
    } catch(const std::bad_alloc&) {
        return node; // Memory pressure never replaces the native geometry.
    }
}

} // namespace fw_visual::geometry
#endif
