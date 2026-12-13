#pragma once
#include "fw_visual_texture_quality.h"
#include <windows.h>
#include <cstdio>
#include <fstream>
#include <limits>

namespace fw031::texture_hd {
// IDirectDrawSurface7 and DirectDraw7 vtable offsets match the pinned legacy
// implementation. Keep DDSURFACEDESC2 as DWORDs, as upstream does, without a new
// DirectX SDK dependency. None of these methods enters the game simulation.
using Surface=std::uintptr_t;
using Desc=std::array<std::uint32_t,31>;
template<class T> inline T& field(void* p,int offset) {
    return *reinterpret_cast<T*>(static_cast<std::uint8_t*>(p)+offset);
}
template<class Fn> inline Fn* method(Surface p,std::size_t offset) {
    return *reinterpret_cast<Fn**>(*reinterpret_cast<std::uintptr_t*>(p)+offset);
}
inline void release_surface(Surface p) {
    if(p) method<ULONG __stdcall(void*)>(p,8)(reinterpret_cast<void*>(p));
}
struct SurfaceRef {
    Surface value=0;
    SurfaceRef()=default;
    explicit SurfaceRef(Surface p):value(p) {}
    SurfaceRef(const SurfaceRef&)=delete;
    SurfaceRef& operator=(const SurfaceRef&)=delete;
    ~SurfaceRef() { release_surface(value); }
    Surface take() { const auto p=value; value=0; return p; }
    void replace(Surface p) { release_surface(value); value=p; }
};
struct SurfaceLock {
    Surface value=0;
    bool finish() {
        if(!value) return true;
        const auto hr=method<HRESULT __stdcall(void*,void*)>(value,0x80)(reinterpret_cast<void*>(value),nullptr);
        value=0;
        return hr>=0;
    }
    ~SurfaceLock() {
        finish();
    }
};
struct State {
    bool configured=false,enabled=false;
    bool alpha=true,source_files=true,source_masters=true,effects=true;
    bool smooth_smoke=true,independent_effect_frames=true;
    bool quality=true;
    std::uint32_t scale=2;
    std::uint32_t max_source=1024;
    std::uint64_t limit=256ull*1024ull*1024ull;
    std::uint32_t considered=0,upgraded=0,alpha_skipped=0,format_skipped=0,failed=0,budget_skipped=0;
    std::uint32_t local_sources=0,masters=0,alpha_upgraded=0,effect_upgraded=0,source_mismatch=0,atlas_skipped=0;
    std::uint32_t upgraded4=0,quality_fallbacks=0;
    Budget budget;
};
inline State& state() { static State s; return s; }
inline void log_stats(const char* event) {
    const auto& s=state();
    char text[1024];
    const int count=std::snprintf(text,sizeof(text),
        "%s: considered=%u upgraded=%u alpha_skipped=%u format_skipped=%u fallback=%u budget_skipped=%u local_sources=%u masters=%u alpha_upgraded=%u effect_upgraded=%u source_mismatch=%u atlas_skipped=%u upgraded4=%u quality_fallbacks=%u extra_pixels_bytes=%llu\r\n",
        event,static_cast<unsigned>(s.considered),static_cast<unsigned>(s.upgraded),static_cast<unsigned>(s.alpha_skipped),
        static_cast<unsigned>(s.format_skipped),static_cast<unsigned>(s.failed),
        static_cast<unsigned>(s.budget_skipped),static_cast<unsigned>(s.local_sources),
        static_cast<unsigned>(s.masters),static_cast<unsigned>(s.alpha_upgraded),
        static_cast<unsigned>(s.effect_upgraded),static_cast<unsigned>(s.source_mismatch),
        static_cast<unsigned>(s.atlas_skipped),static_cast<unsigned>(s.upgraded4),
        static_cast<unsigned>(s.quality_fallbacks),
        static_cast<unsigned long long>(s.budget.used));
    if(count<=0||count>=static_cast<int>(sizeof(text))) return;
    HANDLE f=CreateFileA("FederationWar\\texture-hd.log",FILE_APPEND_DATA,FILE_SHARE_READ|FILE_SHARE_WRITE,
                        nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(f==INVALID_HANDLE_VALUE) return;
    DWORD written=0;
    WriteFile(f,text,static_cast<DWORD>(count),&written,nullptr);
    CloseHandle(f);
}
inline bool enabled() {
    auto& s=state();
    if(!s.configured) {
        s.configured=true;
        char path[MAX_PATH]{};
        const DWORD length=GetFullPathNameA("FederationWar\\visuals.ini",MAX_PATH,path,nullptr);
        if(length&&length<MAX_PATH) {
            s.scale=GetPrivateProfileIntA("Textures","Scale",2,path);
            s.quality=GetPrivateProfileIntA("Visuals","QualityPreset",1,path)!=0;
            s.enabled=GetPrivateProfileIntA("Visuals","Enabled",0,path)!=0 &&
                (s.scale==2u||s.scale==4u);
            s.alpha=GetPrivateProfileIntA("Textures","Alpha",1,path)!=0;
            s.source_files=GetPrivateProfileIntA("Textures","SourceFiles",1,path)!=0;
            s.source_masters=GetPrivateProfileIntA("Textures","SourceMasters",1,path)!=0;
            s.effects=GetPrivateProfileIntA("Textures","Effects",1,path)!=0;
            s.smooth_smoke=GetPrivateProfileIntA("Textures","SmoothSmokeAlpha",1,path)!=0;
            s.independent_effect_frames=GetPrivateProfileIntA("Textures","IndependentEffectFrames",1,path)!=0;
            s.max_source=std::clamp(static_cast<std::uint32_t>(GetPrivateProfileIntA(
                "Textures","MaxSourceSize",1024,path)),64u,1024u);
            const auto mib=std::clamp(static_cast<std::uint32_t>(GetPrivateProfileIntA(
                "Textures","MaxExtraMiB",256,path)),0u,512u);
            s.limit=static_cast<std::uint64_t>(mib)*1024ull*1024ull;
        }
        if(s.enabled) log_stats(s.quality||s.scale==4u?
            "HD texture session started (direct 4x reconstruction; bounded 2x fallback)":
            "HD texture session started (legacy 2x source filter)");
    }
    return s.enabled && s.limit;
}
inline Format format(const Desc& d) { return {d[21],d[22],d[23],d[24],d[25]}; }
inline bool native_rgb(const Desc& d) {
    // DDPIXELFORMAT flags must be RGB, optionally with an alpha channel only.
    return d[18]==32 && (d[19]&0x40u) && !(d[19]&~0x41u) && d[20]==0 && supported(format(d));
}
inline bool describe(Surface surface,Desc& d) {
    d={}; d[0]=0x7c;
    return method<HRESULT __stdcall(void*,void*)>(surface,0x58)(reinterpret_cast<void*>(surface),d.data())>=0;
}
inline Surface next_mip(Surface p) {
    std::array<std::uint32_t,4> caps{0x401000u,0,0,0};
    void* out=nullptr;
    const auto hr=method<HRESULT __stdcall(void*,void*,void**)>(p,0x30)(
        reinterpret_cast<void*>(p),caps.data(),&out);
    return hr>=0?reinterpret_cast<Surface>(out):0;
}
inline bool transfer(Surface surface,Image& image,bool writing) {
    if(!valid(image)) return false;
    Desc locked{}; locked[0]=0x7c;
    // DDLOCK_WAIT plus READONLY/WRITEONLY. Surface release and unlocking always
    // happen on failure, including allocation exceptions in the caller.
    const HRESULT hr=method<HRESULT __stdcall(void*,void*,void*,DWORD,void*)>(surface,0x64)(
        reinterpret_cast<void*>(surface),nullptr,locked.data(),writing?0x21u:0x11u,nullptr);
    if(hr<0) return false;
    SurfaceLock guard{surface};
    if(locked[3]!=image.width||locked[2]!=image.height||!native_rgb(locked)||format(locked)!=image.format||
       !locked[9]) return false;
    const auto pitch=static_cast<std::int32_t>(locked[4]);
    const auto abs_pitch=pitch<0?-static_cast<std::int64_t>(pitch):static_cast<std::int64_t>(pitch);
    const std::size_t row=static_cast<std::size_t>(image.width)*(image.format.bits/8u);
    if(abs_pitch<static_cast<std::int64_t>(row)||abs_pitch*image.height>64ll*1024ll*1024ll) return false;
    auto* data=reinterpret_cast<std::uint8_t*>(static_cast<std::uintptr_t>(locked[9]));
    for(std::uint32_t y=0;y<image.height;++y) {
        auto* surface_row=data+static_cast<std::ptrdiff_t>(y)*pitch;
        auto* image_row=image.pixels.data()+static_cast<std::size_t>(y)*row;
        if(writing) std::memcpy(surface_row,image_row,row);
        else std::memcpy(image_row,surface_row,row);
    }
    return guard.finish();
}
struct EntrySource {
    std::string directory,filename;
    AssetPolicy policy{};
};
inline EntrySource entry_source(void* entry) {
    if(!entry) return {};
    auto* name=field<std::uint8_t*>(entry,4);
    if(!name) return {};
    auto* directory=field<std::uint8_t*>(name,0x30);
    if(!directory) return {};
    const char* dir=reinterpret_cast<const char*>(directory+8);
    const char* file=reinterpret_cast<const char*>(name+8);
    std::size_t dir_size=0,file_size=0;
    while(dir_size<260 && dir[dir_size]) ++dir_size;
    while(file_size<40 && file[file_size]) ++file_size;
    if(dir_size==260||file_size==40) return {};
    EntrySource result{std::string(dir,dir_size),std::string(file,file_size),{}};
    result.policy=asset_policy(result.directory,result.filename);
    return result;
}
inline bool eligible_entry(void* entry) { return entry_source(entry).policy.eligible; }
struct LocalSourceReader {
    bool operator()(const std::string& path,std::string& bytes) const {
        std::ifstream in(path,std::ios::binary|std::ios::ate);
        if(!in) return false;
        const auto end=in.tellg();
        if(end<=0||end>static_cast<std::streamoff>(source_file_limit)) return false;
        std::string result(static_cast<std::size_t>(end),'\0');
        in.seekg(0);
        if(!in.read(result.data(),static_cast<std::streamsize>(result.size()))) return false;
        bytes=std::move(result);
        return true;
    }
};
inline bool upload_enhanced(void* owner,void* entry,Surface original,const Desc& native,
                            std::vector<Image>& enhanced,bool mipped,std::uint64_t extra) {
    Desc spec{};
    spec[0]=0x7c; spec[1]=0x1007; spec[2]=enhanced[0].height; spec[3]=enhanced[0].width;
    spec[26]=0x1000; spec[27]=0x10;
    std::copy_n(native.data()+18,8,spec.data()+18);
    if(mipped) {
        spec[1]|=0x20000u; spec[6]=static_cast<std::uint32_t>(enhanced.size()); spec[26]|=0x400008u;
    }
    void* created=nullptr;
    const Surface dd=field<Surface>(owner,0x354);
    if(!dd) return false;
    const auto hr=method<HRESULT __stdcall(void*,void*,void**,void*)>(dd,0x18)(
        reinterpret_cast<void*>(dd),spec.data(),&created,nullptr);
    SurfaceRef replacement(reinterpret_cast<Surface>(created));
    if(hr<0||!replacement.value) return false;
    method<ULONG __stdcall(void*)>(replacement.value,4)(created);
    SurfaceRef target_level(replacement.value);
    for(std::size_t level=0;level<enhanced.size();++level) {
        if(!transfer(target_level.value,enhanced[level],true)) return false;
        if(level+1<enhanced.size()) {
            const Surface next=next_mip(target_level.value);
            if(!next) return false;
            target_level.replace(next);
        }
    }
    if(!state().budget.add(replacement.value,extra,state().limit)) return false;
    field<Surface>(entry,8)=replacement.take();
    release_surface(original);
    return true;
}
template<class Reader> inline bool read_entry_image(const EntrySource& source,std::string_view filename,
                                                   std::uint32_t width,std::uint32_t height,
                                                   Image& image,bool& alpha,Reader& reader) {
    if(!source.policy.eligible||source.directory.empty()||filename.empty()) return false;
    std::string path=source.directory;
    if(path.back()!='/'&&path.back()!='\\') path.push_back('/');
    path.append(filename);
    std::string bytes;
    return reader(path,bytes)&&source_ppm(bytes,static_cast<int>(width),static_cast<int>(height),image,false,&alpha);
}
template<class Reader=LocalSourceReader>
inline bool promote(void* owner,void* entry,
                    const AssetPolicy& policy={true,true,false,false,{1,1}},Reader reader={}) {
    if(!owner||!entry||!policy.eligible||(policy.effect&&!state().effects)) return false;
    const auto original=field<Surface>(entry,8);
    Desc native{};
    if(!original||!describe(original,native)||!native_rgb(native)) { ++state().format_skipped; return false; }
    const std::uint32_t w=native[3],h=native[2];
    if(w<4||h<4||w>state().max_source||h>state().max_source||
       (w&(w-1u))||(h&(h-1u))||(native[1]&0x1e000u)) return false;
    const bool mipped=(native[1]&0x20000u) && native[6]>1;
    // Some wrappers omit the chain count from GetSurfaceDesc. Retain the
    // native surface rather than silently discarding an existing mip chain.
    if((native[26]&0x400000u)&&!mipped) return false;
    const std::uint32_t count=mipped?native[6]:1u;
    if(count>12 || (mipped&&!(native[26]&0x400000u))) return false;
    const auto minimum_extra=extra_texture_bytes(w,h,format(native),mipped,2u);
    if(!state().budget.available(minimum_extra,state().limit)) { ++state().budget_skipped; return false; }
    std::vector<Image> source;
    source.reserve(count);
    method<ULONG __stdcall(void*)>(original,4)(reinterpret_cast<void*>(original));
    SurfaceRef source_level(original);
    std::uint32_t lw=w,lh=h;
    for(std::uint32_t level=0;level<count;++level) {
        Image image{lw,lh,format(native),{}};
        image.pixels.resize(byte_size(lw,lh,image.format));
        if(!transfer(source_level.value,image,false)) return false;
        if(level==0&&!state().alpha&&!opaque(image)) { ++state().alpha_skipped; return false; }
        source.push_back(std::move(image));
        if(level+1<count) {
            const Surface next=next_mip(source_level.value);
            if(!next) return false;
            source_level.replace(next);
            lw=std::max(1u,lw/2u); lh=std::max(1u,lh/2u);
        }
    }
    Image original_source,master_source;
    bool source_alpha=false,master_alpha=false;
    if(state().source_files) {
        const auto names=entry_source(entry);
        if(read_entry_image(names,names.filename,w,h,original_source,source_alpha,reader)) {
            if(!source_matches_native(source[0],original_source)) {
                original_source={};
                ++state().source_mismatch;
            } else if(state().source_masters) {
                const auto full=master_name(names.filename);
                if(read_entry_image(names,full,w*2u,h*2u,master_source,master_alpha,reader)&&
                   master_alpha!=source_alpha) master_source={};
            }
        }
    }
    const bool quality=state().quality||state().scale==4u;
    unsigned requested=quality_factor(state().scale,state().quality,w,h);
    if(!policy.filter) requested=2u;
    const auto* original_pixels=original_source.pixels.empty()?nullptr:&original_source;
    const auto* master_pixels=master_source.pixels.empty()?nullptr:&master_source;
    std::vector<Image> enhanced;
    DetailSource selected=DetailSource::Native;
    for(unsigned attempt=requested;attempt>=2u;attempt/=2u) {
        const auto extra=extra_texture_bytes(w,h,format(native),mipped,attempt);
        if(!state().budget.available(extra,state().limit)) {
            if(attempt==4u) { ++state().quality_fallbacks; continue; }
            ++state().budget_skipped; return false;
        }
        // A failed 4x mipmapped upload can leave an already prepared 2x
        // chain. The driver transfer never mutates its source image bytes.
        const bool built=!enhanced.empty()||(quality?
            upgrade_quality_chain(source,mipped,enhanced,policy,state().alpha,
                                  original_pixels,master_pixels,&selected,attempt,state().smooth_smoke,
                                  state().independent_effect_frames):
            upgrade_chain_from_sources(source,mipped,enhanced,policy,state().alpha,
                                       original_pixels,master_pixels,&selected));
        if(!built) {
            if(!policy.filter) ++state().atlas_skipped;
            return false;
        }
        const auto actual=enhanced[0].width/w;
        const auto allocated=extra_texture_bytes(w,h,format(native),mipped,actual);
        if(!upload_enhanced(owner,entry,original,native,enhanced,mipped,allocated)) {
            if(attempt==4u) {
                ++state().quality_fallbacks;
                if(quality&&mipped&&actual==4u&&enhanced.size()==source.size()+2u)
                    enhanced.erase(enhanced.begin());
                else enhanced.clear();
                continue;
            }
            return false;
        }
        ++state().upgraded;
        if(actual==4u) ++state().upgraded4;
        if(selected!=DetailSource::Native) ++state().local_sources;
        if(selected==DetailSource::Master) ++state().masters;
        if(!opaque(enhanced[0])) ++state().alpha_upgraded;
        if(policy.effect) ++state().effect_upgraded;
        if(state().upgraded==1 || state().upgraded%32u==0) log_stats("Uploaded");
        return true;
    }
    return false;
}
inline void after_upload(void* owner,void* entry) noexcept {
    if(!owner||!entry||!enabled()) return;
    try {
        const auto policy=entry_source(entry).policy;
        if(policy.eligible&&(!policy.effect||state().effects)) {
            ++state().considered;
            const auto alpha=state().alpha_skipped,formats=state().format_skipped,budget=state().budget_skipped,
                       atlas=state().atlas_skipped;
            const bool enhanced=promote(owner,entry,policy);
            if(!enhanced) {
                if(alpha==state().alpha_skipped&&formats==state().format_skipped&&
                   budget==state().budget_skipped&&atlas==state().atlas_skipped) ++state().failed;
                if(state().considered==1||state().considered%64u==0) log_stats("Kept native surface");
            }
        }
    } catch(...) {
        // Keep the successful native surface when memory or driver operations
        // cannot provide the optional cosmetic upgrade.
        ++state().failed;
    }
}
inline void before_release(Surface surface) noexcept {
    const auto before=state().budget.used;
    state().budget.release(surface);
    if(before&&!state().budget.used) log_stats("Native texture purge completed");
}
} // namespace fw031::texture_hd
