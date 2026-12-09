#pragma once
#include "fw_hud_detail_rules.h"
#include "fw_hud_scale_rules.h"
#include "fw_visual_texture.h"
#include <fstream>
#include <iterator>

namespace fw031::hud_detail {
namespace native=fw031::texture_hd;
struct Record {
    native::Surface source=0,enhanced=0;
    std::uint64_t bytes=0;
    int width=0,height=0,factor=1;
    bool generated_font=false,linear=true,failed=false;
    std::vector<Cell> cells;
};
struct State {
    bool configured=false,enabled=true,catalog_ready=false;
    int requested_scale=0,factor=2;
    std::uint64_t limit=64ull*1024ull*1024ull,used=0;
    std::uint32_t uploaded=0,fallback=0,sampler_failures=0;
    std::string root;
    Catalog catalog;
    std::array<Record,512> records{};
};
inline State& state() { static State s; return s; }
inline void log(const char* event) noexcept {
    const auto& s=state();
    char text[256];
    const int count=std::snprintf(text,sizeof(text),"%s: uploaded=%u fallback=%u sampler_failures=%u bytes=%llu\r\n",
        event,static_cast<unsigned>(s.uploaded),static_cast<unsigned>(s.fallback),static_cast<unsigned>(s.sampler_failures),
        static_cast<unsigned long long>(s.used));
    if(count<=0||count>=static_cast<int>(sizeof(text))) return;
    HANDLE f=CreateFileA("FederationWar\\hud-detail.log",FILE_APPEND_DATA,FILE_SHARE_READ|FILE_SHARE_WRITE,
                        nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(f==INVALID_HANDLE_VALUE) return;
    DWORD written=0; WriteFile(f,text,static_cast<DWORD>(count),&written,nullptr); CloseHandle(f);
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
        const auto factor=GetPrivateProfileIntA("HUD","DetailScale",2,path);
        s.factor=factor==4?4:factor==2?2:1;
        s.limit=static_cast<std::uint64_t>(std::min(GetPrivateProfileIntA("HUD","DetailMaxExtraMiB",64,path),128u))*1024ull*1024ull;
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
    return owner&&configured()&&fw031::hud::effective_percent(state().requested_scale,
        native::field<int>(owner,0x1c4),native::field<int>(owner,0x1c8))>100;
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
    constexpr std::array<std::string_view,8> roots{
        "/hud/","/common/profileicons/","/common/textures/","/common/unittextures/",
        "/game/textures/","/fonts/textures/","/interface/","/federationwar/cache/hud-fonts/"};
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
    for(auto& record:state().records) if(record.source==source) return &record;
    return nullptr;
}
inline bool parse_generated_rgba(std::string_view bytes,int expected_width,int expected_height,pixels::Image& out) {
    if(bytes.size()>16u*1024u*1024u+1024u) return false;
    std::array<std::string_view,4> tokens{};
    std::size_t at=0;
    for(auto& token:tokens) {
        while(at<bytes.size()&&(bytes[at]==' '||bytes[at]=='\t'||bytes[at]=='\r'||bytes[at]=='\n')) ++at;
        if(at>=bytes.size()) return false;
        const auto begin=at;
        while(at<bytes.size()&&bytes[at]!=' '&&bytes[at]!='\t'&&bytes[at]!='\r'&&bytes[at]!='\n') ++at;
        if(at-begin>32) return false;
        token=bytes.substr(begin,at-begin);
    }
    int w=0,h=0,max=0;
    if(tokens[0]!="P7"||!catalog_detail::integer(tokens[1],w)||!catalog_detail::integer(tokens[2],h)||
       !catalog_detail::integer(tokens[3],max)||max!=255||w!=expected_width||h!=expected_height||w<=0||h<=0||w>2048||h>2048)
        return false;
    if(at>=bytes.size()) return false;
    if(bytes[at]=='\r'&&at+1<bytes.size()&&bytes[at+1]=='\n') at+=2;
    else ++at;
    if(bytes.size()-at!=static_cast<std::size_t>(w)*static_cast<std::size_t>(h)*4u) return false;
    pixels::Image image{static_cast<std::uint32_t>(w),static_cast<std::uint32_t>(h),rgba8,{}};
    image.pixels.resize(static_cast<std::size_t>(w)*static_cast<std::size_t>(h)*4u);
    for(std::size_t i=0;i<image.pixels.size();i+=4) {
        // Generated P7 uses RGBA channel order; the D3D surface is A8R8G8B8.
        image.pixels[i]=static_cast<std::uint8_t>(bytes[at+i+2]);
        image.pixels[i+1]=static_cast<std::uint8_t>(bytes[at+i+1]);
        image.pixels[i+2]=static_cast<std::uint8_t>(bytes[at+i]);
        image.pixels[i+3]=static_cast<std::uint8_t>(bytes[at+i+3]);
    }
    out=std::move(image); return true;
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
inline bool prepare_record(void* owner,void* entry,Record& record,const std::string& name) {
    native::Desc source_desc{};
    if(!native::describe(record.source,source_desc)) return false;
    const auto w=source_desc[3],h=source_desc[2];
    if(w==0||h==0||w>2048||h>2048) return false;
    record.width=static_cast<int>(w); record.height=static_cast<int>(h);
    record.generated_font=generated_font(name);
    pixels::Image result;
    if(record.generated_font) {
        std::string bytes;
        if(!read_local(name,16u*1024u*1024u+1024u,bytes)||
           !parse_generated_rgba(bytes,record.width,record.height,result)) return false;
        record.factor=1;
    } else {
        if(w>1024||h>1024||!native::native_rgb(source_desc)||(source_desc[1]&0x1e000u)) return false;
        load_catalog();
        const Item* item=state().catalog.find(name);
        if(!item&&name.ends_with("_l.ppm")) {
            std::string full=name; full.erase(full.size()-6,2);
            item=state().catalog.find(full);
        }
        bool crisp=false;
        if(item) {
            if(!scaled_cells(*item,record.width,record.height,record.cells)) return false;
            crisp=item->font;
        } else if(name.starts_with("common/profileicons/")) record.cells.push_back({0,0,record.width,record.height});
        else return false;
        pixels::Image original{w,h,native::format(source_desc),{}};
        original.pixels.resize(pixels::byte_size(w,h,original.format));
        if(!native::transfer(record.source,original,false)) return false;
        record.factor=state().factor;
        if(!upscale(original,record.cells,record.factor,crisp,result)) return false;
    }
    record.bytes=result.pixels.size();
    if(record.bytes>state().limit||state().used>state().limit-record.bytes) return false;
    if(!make_surface(owner,result,record.enhanced)) return false;
    state().used+=record.bytes; ++state().uploaded;
    if(state().uploaded==1||state().uploaded%16u==0) log("Prepared independent HUD surface");
    (void)entry;
    return true;
}
inline Record* ready(void* owner,void* entry) noexcept {
    try {
        if(!entry||!active(owner)) return nullptr;
        const auto source=native::field<native::Surface>(entry,8);
        if(!source) return nullptr;
        if(auto* record=find(source)) {
            if(record->failed||!record->enhanced) return nullptr;
            const auto lost=native::method<HRESULT __stdcall(void*)>(record->enhanced,0x60)(reinterpret_cast<void*>(record->enhanced));
            if(lost>=0) return record;
            // Recreate only the optional surface; the native cache entry never
            // changes and remains the recovery path while the device is lost.
            native::release_surface(record->enhanced); state().used-=record->bytes;
            record->enhanced=0; record->bytes=0;
            const std::string name=entry_name(entry);
            if(prepare_record(owner,entry,*record,name)) return record;
            record->failed=true; ++state().fallback; return nullptr;
        }
        const std::string name=entry_name(entry);
        if(name.empty()) return nullptr;
        Record* target=nullptr;
        for(auto& record:state().records) if(!record.source) { target=&record; break; }
        if(!target) return nullptr;
        target->source=source;
        if(prepare_record(owner,entry,*target,name)) return target;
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
    bool saved_=false;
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
        saved_=true;
        constexpr std::array<DWORD,3> enhanced{2,2,1}; // LINEAR min/mag; no UI mipmaps.
        for(unsigned i=0;i<3;++i)
            if(native::method<HRESULT __stdcall(void*,DWORD,DWORD,DWORD)>(device_,0x94)(device,0,16u+i,enhanced[i])<0) {
                restore(); return false;
            }
        return true;
    }
    void restore() noexcept {
        if(!saved_) return;
        for(unsigned i=0;i<3;++i)
            native::method<HRESULT __stdcall(void*,DWORD,DWORD,DWORD)>(device_,0x94)(reinterpret_cast<void*>(device_),0,16u+i,previous_[i]);
        saved_=false;
    }
    ~SamplerScope() { restore(); }
};
class DrawScope {
    native::Surface device_=0,original_=0;
    bool bound_=false;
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
        bound_=true;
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
inline UvClamp prepare_polygon(void* owner,std::uint32_t id,const void* vertices,std::uint32_t count,std::uint32_t textures) noexcept {
    try {
        if(!active(owner)||!vertices||textures!=1||count<3||count>64) return {};
        void* entry=texture_entry(owner,id);
        if(!entry) return {};
        auto* record=ready(owner,entry);
        if(!record||record->generated_font) return {};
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
        auto clamp=cell_uv_clamp(record->cells,record->width,record->height,record->factor,
            min_u,min_v,max_u,max_v,std::abs(std::trunc(max_x)-std::trunc(min_x)),std::abs(std::trunc(max_y)-std::trunc(min_y)));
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
