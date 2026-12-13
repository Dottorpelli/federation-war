#pragma once
#include "fw_hud_detail_rules.h"
#include "fw_bitmap_font_precision.h"
#include "fw_briefing_emblem.h"
#include "fw_hud_scale_rules.h"
#include "fw_visual_texture.h"
#include <fstream>
#include <iterator>
#include <optional>

namespace fw031::hud_detail {
namespace native=fw031::texture_hd;
struct Record {
    native::Surface source=0,enhanced=0;
    std::uint64_t bytes=0;
    int width=0,height=0,factor=1,attempted_factor=0;
    bool generated_font=false,authored_rank=false,service_atlas=false,local_source=false,linear=true,failed=false;
    bool preserve_density() const noexcept {return generated_font||authored_rank||service_atlas;}
    std::vector<Cell> cells;
    CellClampCache clamps;
};
struct State {
    bool configured=false,enabled=true,catalog_ready=false,adaptive=true,reconstruct=true,briefing_precision=true;
    int requested_scale=0,factor=2;
    std::uint64_t limit=128ull*1024ull*1024ull,used=0;
    std::uint32_t uploaded=0,fallback=0,sampler_failures=0,local_sources=0,density_upgrades=0,budget_fallbacks=0;
    std::uint32_t font_precision=0,icon_precision=0;
    std::string root;
    Catalog catalog;
    std::array<Record,512> records{};
    std::array<std::size_t,256> hints{};
};
inline State& state() { static State s; return s; }
inline void log(const char* event) noexcept {
    const auto& s=state();
    char text[512];
    const int count=std::snprintf(text,sizeof(text),"%s: uploaded=%u fallback=%u sampler_failures=%u local_sources=%u density_upgrades=%u budget_fallbacks=%u font_precision=%u icon_precision=%u bytes=%llu limit=%llu\r\n",
        event,static_cast<unsigned>(s.uploaded),static_cast<unsigned>(s.fallback),static_cast<unsigned>(s.sampler_failures),
        static_cast<unsigned>(s.local_sources),static_cast<unsigned>(s.density_upgrades),
        static_cast<unsigned>(s.budget_fallbacks),static_cast<unsigned>(s.font_precision),static_cast<unsigned>(s.icon_precision),
        static_cast<unsigned long long>(s.used),static_cast<unsigned long long>(s.limit));
    if(count<=0||count>=static_cast<int>(sizeof(text))) return;
    HANDLE f=CreateFileA("FederationWar\\hud-detail.log",FILE_APPEND_DATA,FILE_SHARE_READ|FILE_SHARE_WRITE,
                        nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(f==INVALID_HANDLE_VALUE) return;
    DWORD written=0; WriteFile(f,text,static_cast<DWORD>(count),&written,nullptr); CloseHandle(f);
}
inline void budget_fallback() noexcept {
    ++state().budget_fallbacks;
    log("HUD detail density limited by budget");
}
inline bool configured() {
    auto& s=state();
    if(!s.configured) {
        s.configured=true;
        char path[MAX_PATH]{};
        const DWORD length=GetFullPathNameA("FederationWar\\ui.ini",MAX_PATH,path,nullptr);
        if(!length||length>=MAX_PATH) { s.enabled=false; return false; }
        s.requested_scale=static_cast<int>(GetPrivateProfileIntA("HUD","ScalePercent",0,path));
        s.enabled=GetPrivateProfileIntA("HUD","Detail",1,path)!=0;
        s.adaptive=GetPrivateProfileIntA("HUD","DetailAutoScale",1,path)!=0;
        s.reconstruct=GetPrivateProfileIntA("HUD","DetailQuality",1,path)!=0;
        s.briefing_precision=GetPrivateProfileIntA("HUD","BriefingPrecision",1,path)!=0;
        const auto factor=GetPrivateProfileIntA("HUD","DetailScale",2,path);
        s.factor=factor==4?4:factor==2?2:1;
        s.limit=static_cast<std::uint64_t>(detail_budget_mib(
            GetPrivateProfileIntA("HUD","DetailMaxExtraMiB",64,path),s.reconstruct))*1024ull*1024ull;
        std::string full=path;
        const auto slash=full.find_last_of("/\\");
        if(slash==std::string::npos) { s.enabled=false; return false; }
        full.resize(slash);
        const auto parent=full.find_last_of("/\\");
        if(parent==std::string::npos) { s.enabled=false; return false; }
        s.root=full.substr(0,parent+1);
        if(s.enabled) log("HUD detail session started");
    }
    return s.enabled&&s.factor>1&&s.limit;
}
inline bool active(void* owner) {
    // The front end restores saved mode fields after allocating its surface.
    // Only the live raster dimensions describe the pixels available to this draw.
    return owner&&configured()&&native::field<int>(owner,0x3ac)>640&&native::field<int>(owner,0x3b0)>480;
}
inline bool is_hud_feature(void* owner,void* feature) {
    return owner&&feature&&native::field<void*>(owner,0x164)==feature;
}
inline bool read_local(std::string_view relative,std::size_t limit,std::string& bytes) {
    const std::string path=state().root+std::string(relative);
    std::ifstream in(path,std::ios::binary|std::ios::ate);
    if(!in) return false;
    const auto end=in.tellg();
    if(end<=0||end>static_cast<std::streamoff>(limit)) return false;
    std::string result(static_cast<std::size_t>(end),'\0');
    in.seekg(0);
    if(!in.read(result.data(),static_cast<std::streamsize>(result.size()))) return false;
    bytes=std::move(result); return true;
}
inline void load_catalog() {
    if(state().catalog_ready) return;
    state().catalog_ready=true;
    constexpr std::array<const char*,14> files{
        "hud/hud.b2d","hud/uniticon.b2d","hud/small_tactmap.b2d","hud/big_tactmap.b2d",
        "common/common.b2d","common/talkinghead.b2d","game/game.b2d",
        "interface/interface.b2d","interface/frontendtacmaps.b2d","interface/planets.b2d",
        "fonts/font.b2d","fonts/fonts.b2d","fonts/fonts_eng.b2d","fonts/fonts_ger.b2d"};
    for(const char* file:files) {
        std::string text;
        if(read_local(file,2u*1024u*1024u,text)) state().catalog.add_b2d(text,file);
    }
    state().catalog.add_native_ui();
}
inline std::string entry_name(void* entry) {
    if(!entry) return {};
    auto* name=native::field<std::uint8_t*>(entry,4);
    if(!name) return {};
    auto* dir=native::field<std::uint8_t*>(name,0x30);
    if(!dir) return {};
    const auto* path=reinterpret_cast<const char*>(dir+8);
    const auto* file=reinterpret_cast<const char*>(name+8);
    std::size_t p=0,n=0;
    while(p<260&&path[p]) ++p;
    while(n<40&&file[n]) ++n;
    if(p==260||n==40) return {};
    std::string full(path,p);
    if(full.empty()||(full.back()!='/'&&full.back()!='\\')) full.push_back('/');
    full.append(file,n);
    for(char& c:full) { if(c=='\\') c='/'; if(c>='A'&&c<='Z') c=static_cast<char>(c-'A'+'a'); }
    constexpr std::array<std::string_view,11> roots{
        "/hud/","/common/profileicons/","/common/textures/","/common/unittextures/",
        "/game/textures/","/fonts/textures/","/interface/","/sprites/cursor/","/sprites/fonts/",
        "/federationwar/cache/hud-fonts/","/federationwar/ranks/"};
    full.insert(full.begin(),'/');
    for(const auto root:roots) {
        const auto at=full.find(root);
        if(at!=std::string::npos) {
            std::string relative;
            if(catalog_detail::path(std::string_view(full).substr(at+1),relative)) return relative;
        }
    }
    return {};
}
inline bool generated_font(std::string_view path) {
    constexpr std::string_view prefix="federationwar/cache/hud-fonts/fw_font_v1_";
    if(!path.starts_with(prefix)||!path.ends_with(".ppm")) return false;
    for(char c:path.substr(prefix.size(),path.size()-prefix.size()-4u))
        if(!(c>='0'&&c<='9')&&!(c>='a'&&c<='f')&&c!='_'&&c!='l') return false;
    return true;
}
inline Record* find(native::Surface source) {
    if(!source) return nullptr;
    auto& s=state();
    // The slot owns the lifetime. Collisions and released or recycled slots
    // are harmless because every hint is checked against its live source.
    auto& hint=s.hints[((source>>4)^(source>>12))&255u];
    if(s.records[hint].source==source) return &s.records[hint];
    for(std::size_t i=0;i<s.records.size();++i)
        if(s.records[i].source==source) {hint=i;return &s.records[i];}
    return nullptr;
}
inline bool parse_generated_rgba(std::string_view bytes,int expected_width,int expected_height,pixels::Image& out) {
    return hud_detail::source_ppm(bytes,expected_width,expected_height,out,true);
}
inline bool make_surface(void* owner,pixels::Image& image,native::Surface& output) {
    if(!pixels::valid(image)||image.format!=rgba8) return false;
    native::Desc spec{};
    spec[0]=0x7c; spec[1]=0x1007; spec[2]=image.height; spec[3]=image.width;
    spec[18]=32; spec[19]=0x41; spec[21]=32;
    spec[22]=rgba8.red; spec[23]=rgba8.green; spec[24]=rgba8.blue; spec[25]=rgba8.alpha;
    spec[26]=0x1000; spec[27]=0x10;
    const auto dd=native::field<native::Surface>(owner,0x354);
    if(!dd) return false;
    void* surface=nullptr;
    const auto hr=native::method<HRESULT __stdcall(void*,void*,void**,void*)>(dd,0x18)(
        reinterpret_cast<void*>(dd),spec.data(),&surface,nullptr);
    native::SurfaceRef created(reinterpret_cast<native::Surface>(surface));
    if(hr<0||!created.value||!native::transfer(created.value,image,true)) return false;
    output=created.take(); return true;
}
inline bool prepare_record(void* owner,void* entry,Record& record,const std::string& name,int requested_factor=0) {
    native::Desc source_desc{};
    if(!native::describe(record.source,source_desc)) return false;
    const auto w=source_desc[3],h=source_desc[2];
    if(w==0||h==0||w>2048||h>2048) return false;
    record.width=static_cast<int>(w); record.height=static_cast<int>(h);
    record.generated_font=generated_font(name);
    record.authored_rank=authored_rank_v6(name);
    record.service_atlas=service_atlas_v1(name);
    const auto available=state().used<=state().limit?state().limit-state().used:0;
    pixels::Image original,result;
    bool crisp=false;
    bool font_refined=false,icon_refined=false;
    const auto reconstruct_source=[&](int factor) {
        if(!upscale(original,record.cells,factor,crisp,result,state().reconstruct)) return false;
        font_refined=false;icon_refined=false;
        if(record.local_source&&state().reconstruct&&state().briefing_precision) {
            // Both optional passes publish only a completed working copy.
            // Missing/modified sources and allocation failures retain the
            // already working reconstruction without changing native assets.
            try { font_refined=bitmap_font_precision::apply(name,original,record.cells,factor,result); }
            catch(...) {}
            try { icon_refined=briefing_precision::apply(name,original,record.cells,factor,result); }
            catch(...) {}
        }
        return true;
    };
    if(record.preserve_density()) {
        if((record.authored_rank||record.service_atlas)&&(w!=512u||h!=512u)) return false;
        const auto bytes=surface_bytes(record.width,record.height,1);
        if(!bytes) return false;
        if(bytes>available) { budget_fallback();return false; }
        std::string source;
        if(!read_local(name,record.service_atlas?service_file_size:source_file_limit,source)||
           (record.service_atlas&&!service_source_matches(name,source))||
           !parse_generated_rgba(source,record.width,record.height,result)) return false;
        record.factor=1;
        record.local_source=true;
    } else {
        if(w>1024||h>1024||!native::native_rgb(source_desc)||(source_desc[1]&0x1e000u)) return false;
        load_catalog();
        const Item* item=state().catalog.find(name);
        if(!item&&name.ends_with("_l.ppm")) {
            std::string full=name; full.erase(full.size()-6,2);
            item=state().catalog.find(full);
        }
        if(item) {
            if(!scaled_cells(*item,record.width,record.height,record.cells)) return false;
            crisp=item->font;
        } else if(name.starts_with("common/profileicons/")) record.cells.push_back({0,0,record.width,record.height});
        else return false;
        const int wanted=requested_factor?requested_factor:state().factor;
        record.attempted_factor=wanted;
        record.factor=affordable_factor(record.width,record.height,wanted,available);
        if(!record.factor) { budget_fallback();return false; }
        if(record.factor<wanted&&surface_bytes(record.width,record.height,wanted)>available) budget_fallback();
        // Known installed artwork may retain colors/alpha absent from a native
        // 565/1555/4444 cache. Exact dimensions preserve all catalog UVs.
        std::string source;
        if(read_local(name,source_file_limit,source)&&hud_detail::source_ppm(source,record.width,record.height,original))
            record.local_source=true;
        else {
            original={w,h,native::format(source_desc),{}};
            original.pixels.resize(pixels::byte_size(w,h,original.format));
            if(!native::transfer(record.source,original,false)) return false;
        }
        if(!reconstruct_source(record.factor)) return false;
    }
    record.bytes=result.pixels.size();
    if(record.bytes>available) { budget_fallback();return false; }
    if(!make_surface(owner,result,record.enhanced)) {
        // A driver can reject a larger optional surface despite the byte
        // budget. Keep a smaller faithful copy when that allocation works.
        if(record.preserve_density()||record.factor!=4||
           !reconstruct_source(2)||!make_surface(owner,result,record.enhanced)) return false;
        record.factor=2;record.bytes=result.pixels.size();
    }
    record.clamps.prepare(record.cells.size());
    state().used+=record.bytes; ++state().uploaded;
    if(record.local_source) ++state().local_sources;
    if(font_refined) ++state().font_precision;
    if(icon_refined) ++state().icon_precision;
    if(state().uploaded==1||state().uploaded%16u==0) log("Prepared independent HUD surface");
    (void)entry;
    return true;
}
inline Record* ready(void* owner,void* entry,int requested_factor=0) noexcept {
    try {
        if(!entry||!active(owner)) return nullptr;
        const auto source=native::field<native::Surface>(entry,8);
        if(!source) return nullptr;
        if(auto* record=find(source)) {
            if(record->failed||!record->enhanced) return nullptr;
            const auto lost=native::method<HRESULT __stdcall(void*)>(record->enhanced,0x60)(reinterpret_cast<void*>(record->enhanced));
            if(lost>=0) {
                // A larger physical cell can appear after the texture's first
                // use. Upgrade once; failed allocation keeps the working copy.
                if(!record->preserve_density()&&requested_factor>record->factor&&
                   requested_factor>record->attempted_factor) {
                    record->attempted_factor=requested_factor;
                    Record candidate; candidate.source=source;
                    const std::string name=entry_name(entry);
                    if(prepare_record(owner,entry,candidate,name,requested_factor)) {
                        if(candidate.factor>record->factor) {
                            native::release_surface(record->enhanced); state().used-=record->bytes;
                            candidate.linear=record->linear;
                            *record=std::move(candidate); ++state().density_upgrades;
                        } else {
                            native::release_surface(candidate.enhanced); state().used-=candidate.bytes;
                        }
                    }
                }
                return record;
            }
            // Recreate only the optional surface; the native cache entry never
            // changes and remains the recovery path while the device is lost.
            const int wanted=std::max(record->factor,requested_factor);
            native::release_surface(record->enhanced); state().used-=record->bytes;
            *record=Record{}; record->source=source;
            const std::string name=entry_name(entry);
            if(prepare_record(owner,entry,*record,name,wanted)) return record;
            record->failed=true; ++state().fallback; return nullptr;
        }
        const std::string name=entry_name(entry);
        if(name.empty()) return nullptr;
        Record* target=nullptr;
        for(auto& record:state().records) if(!record.source) { target=&record; break; }
        if(!target) return nullptr;
        target->source=source;
        if(prepare_record(owner,entry,*target,name,requested_factor)) return target;
        target->failed=true; ++state().fallback;
        if(state().fallback==1||state().fallback%32u==0) log("Retained native HUD surface");
    } catch(...) { ++state().fallback; }
    return nullptr;
}
inline void before_release(native::Surface source) noexcept {
    if(auto* record=find(source)) {
        if(record->enhanced) { native::release_surface(record->enhanced); state().used-=record->bytes; }
        *record=Record{};
    }
}
inline void* texture_entry(void* owner,std::uint32_t id) {
    if(!owner) return nullptr;
    auto* textures=native::field<std::uint8_t*>(owner,0x178);
    if(!textures||id>=native::field<std::uint32_t>(textures,0x8014)) return nullptr;
    auto* table=native::field<std::uint8_t*>(textures,0x8018);
    return table?table+static_cast<std::size_t>(id)*12u:nullptr;
}
class SamplerScope {
    native::Surface device_=0;
    std::array<DWORD,3> previous_{};
    unsigned changed_=0;
public:
    SamplerScope()=default;
    SamplerScope(const SamplerScope&)=delete;
    SamplerScope& operator=(const SamplerScope&)=delete;
    bool start(void* device) {
        device_=reinterpret_cast<native::Surface>(device);
        if(!device_) return false;
        for(unsigned i=0;i<3;++i)
            if(native::method<HRESULT __stdcall(void*,DWORD,DWORD,DWORD*)>(device_,0x90)(device,0,16u+i,&previous_[i])<0)
                return false;
        constexpr std::array<DWORD,3> enhanced{2,2,1}; // LINEAR min/mag; no UI mipmaps.
        for(unsigned i=0;i<3;++i) {
            if(previous_[i]==enhanced[i]) continue;
            changed_|=1u<<i;
            if(native::method<HRESULT __stdcall(void*,DWORD,DWORD,DWORD)>(device_,0x94)(device,0,16u+i,enhanced[i])<0) {
                restore(); return false;
            }
        }
        return true;
    }
    void restore() noexcept {
        if(!changed_) return;
        for(unsigned i=0;i<3;++i) if(changed_&(1u<<i))
            native::method<HRESULT __stdcall(void*,DWORD,DWORD,DWORD)>(device_,0x94)(reinterpret_cast<void*>(device_),0,16u+i,previous_[i]);
        changed_=0;
    }
    ~SamplerScope() { restore(); }
};
class DrawScope {
    native::Surface device_=0,original_=0;
    native::Surface bound_=0;
    SamplerScope sampler_;
public:
    DrawScope(void* owner,void* feature,void* entry,bool permitted=true) noexcept {
        if(!permitted||!is_hud_feature(owner,feature)) return;
        auto* record=ready(owner,entry);
        if(!record) return;
        void* device=native::field<void*>(owner,0x35c);
        original_=native::field<native::Surface>(entry,8);
        device_=reinterpret_cast<native::Surface>(device);
        if(!device_||!original_) return;
        if(record->linear&&!sampler_.start(device)) { ++state().sampler_failures; return; }
        const auto hr=native::method<HRESULT __stdcall(void*,DWORD,void*)>(device_,0x8c)(
            device,0,reinterpret_cast<void*>(record->enhanced));
        if(hr<0) {
            native::method<HRESULT __stdcall(void*,DWORD,void*)>(device_,0x8c)(device,0,reinterpret_cast<void*>(original_));
            sampler_.restore(); ++state().sampler_failures; return;
        }
        bound_=record->enhanced;
    }
    bool reusable() const noexcept {
        return bound_&&native::method<HRESULT __stdcall(void*)>(bound_,0x60)(reinterpret_cast<void*>(bound_))>=0;
    }
    DrawScope(const DrawScope&)=delete;
    DrawScope& operator=(const DrawScope&)=delete;
    ~DrawScope() {
        // Restore this texture ID's native surface, not an earlier unrelated
        // binding. The renderer's t/tex cache can then skip SetTexture safely.
        if(bound_) native::method<HRESULT __stdcall(void*,DWORD,void*)>(device_,0x8c)(
            reinterpret_cast<void*>(device_),0,reinterpret_cast<void*>(original_));
    }
};
// In 0x10009c80 adjacent fans often use the same atlas. Only DrawPrimitive
// and list iteration occur between them. Keep one binding for the run, then
// restore BEFORE the native texture switch, or on leaving the bucket.
class FanRun {
    std::optional<DrawScope> scope_;
public:
    void finish() noexcept {scope_.reset();}
    void bind(void* owner,void* feature,void* entry) noexcept {
        if(scope_&&scope_->reusable()) return;
        scope_.emplace(owner,feature,entry);
    }
};
inline UvClamp prepare_polygon(void* owner,std::uint32_t id,const void* vertices,std::uint32_t count,std::uint32_t textures,
                               float raster_scale_x=1.f,float raster_scale_y=1.f) noexcept {
    try {
        if(!active(owner)||!vertices||textures!=1||count<3||count>64||
           !std::isfinite(raster_scale_x)||!std::isfinite(raster_scale_y)||
           raster_scale_x<=0.f||raster_scale_y<=0.f||raster_scale_x>8.f||raster_scale_y>8.f) return {};
        void* entry=texture_entry(owner,id);
        if(!entry) return {};
        float min_u=1.f,min_v=1.f,max_u=0.f,max_v=0.f;
        float min_x=32768.f,min_y=32768.f,max_x=-32768.f,max_y=-32768.f;
        const auto* data=static_cast<const std::uint8_t*>(vertices);
        for(std::uint32_t i=0;i<count;++i) {
            float xy[2],uv[2];
            std::memcpy(xy,data+28u*i+8,8); std::memcpy(uv,data+28u*i+20,8);
            if(!std::isfinite(xy[0])||!std::isfinite(xy[1])||!std::isfinite(uv[0])||!std::isfinite(uv[1])) return {};
            min_x=std::min(min_x,xy[0]);max_x=std::max(max_x,xy[0]);min_y=std::min(min_y,xy[1]);max_y=std::max(max_y,xy[1]);
            min_u=std::min(min_u,uv[0]);max_u=std::max(max_u,uv[0]);min_v=std::min(min_v,uv[1]);max_v=std::max(max_v,uv[1]);
        }
        const float drawn_width=std::abs(std::trunc(max_x)-std::trunc(min_x))*raster_scale_x;
        const float drawn_height=std::abs(std::trunc(max_y)-std::trunc(min_y))*raster_scale_y;
        const auto source=native::field<native::Surface>(entry,8);
        if(!source) return {};
        auto* record=find(source);
        int width=record?record->width:0,height=record?record->height:0;
        if(!width||!height) {
            native::Desc desc{};
            if(!native::describe(source,desc)||!desc[3]||!desc[2]||desc[3]>2048u||desc[2]>2048u) return {};
            width=static_cast<int>(desc[3]);height=static_cast<int>(desc[2]);
        }
        const int wanted=density_factor(state().factor,state().adaptive,width,height,
            max_u-min_u,max_v-min_v,drawn_width,drawn_height);
        record=ready(owner,entry,wanted);
        if(!record||record->preserve_density()) return {};
        auto clamp=record->clamps.get(record->cells,record->width,record->height,record->factor,
            min_u,min_v,max_u,max_v,drawn_width,drawn_height);
        if(!clamp.active) record->linear=false; // Unknown subrect retains POINT rather than crossing another cell.
        return clamp;
    } catch(...) { return {}; }
}
inline bool needs_native_upload(void* owner,std::uint32_t id) noexcept {
    try {
        if(!active(owner)) return false;
        void* entry=texture_entry(owner,id);
        return entry&&!native::field<native::Surface>(entry,8);
    } catch(...) { return false; }
}
} // namespace fw031::hud_detail
