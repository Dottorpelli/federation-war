#pragma once
#include "modern_client.h"
#include "fw_ui_density.h"
#include <ddraw.h>
#include <array>
#include <cstdio>
#include <bit>
#include <utility>
#include <vector>
#include <unordered_map>

namespace fw::modern::capture {
using namespace stream;
namespace hd=fw031::ui_density;
using Surface=IDirectDrawSurface7;

// Save exactly the pipeline used by the pinned TL renderer. In particular
// RS 14 is ZWRITEENABLE and 47 is ZBIAS, not blend and alpha reference.
inline constexpr U renderKeys[]{7,8,14,15,19,20,22,23,25,27,28,29,34,35,24,47};
inline constexpr U stageKeys[]{1,2,3,4,5,6,13,14,16,17,18};
using Values=std::array<U,std::size(renderKeys)+std::size(stageKeys)>;
static_assert(sizeof(Values)==sizeof(State));
inline bool read(void* d,State& state) noexcept {
    Values values{};
    const auto rs=hd::method<int __stdcall(void*,U,U*)>(d,0x54);
    const auto ts=hd::method<int __stdcall(void*,U,U,U*)>(d,0x90);
    U i=0;
    for(auto key:renderKeys) if(rs(d,key,&values[i++])<0) return false;
    for(auto key:stageKeys) if(ts(d,0,key,&values[i++])<0) return false;
    state=std::bit_cast<State>(values);
    return true;
}
inline void apply(void* d,const State& state) noexcept {
    const auto values=std::bit_cast<Values>(state);
    const auto rs=hd::method<int __stdcall(void*,U,U)>(d,0x50);
    const auto ts=hd::method<int __stdcall(void*,U,U,U)>(d,0x94);
    U i=0;
    for(auto key:renderKeys) rs(d,key,values[i++]);
    for(auto key:stageKeys) ts(d,0,key,values[i++]);
}
struct TextureRef {
    Surface* surface=nullptr;
    bool get(void* dev) noexcept {
        return hd::method<int __stdcall(void*,U,Surface**)>(dev,0x88)(dev,0,&surface)>=0;
    }
    void bind(void* dev) const noexcept {
        hd::method<int __stdcall(void*,U,Surface*)>(dev,0x8c)(dev,0,surface);
    }
    ~TextureRef() {if(surface) surface->Release();}
    TextureRef()=default;
    TextureRef(const TextureRef&)=delete;
    TextureRef& operator=(const TextureRef&)=delete;
    TextureRef(TextureRef&& src) noexcept:surface(src.surface) {src.surface=nullptr;}
};
struct Saved {
    U base,count;
    void* buffer=nullptr;
    void* feature=nullptr;
    I serial=0;
    bool matches(void* f,void* batch) const noexcept {
        return feature==f&&buffer==hd::field<void*>(batch,0x28)&&serial==hd::field<I>(batch,0x24)&&
               count==hd::field<U>(batch,0x10)&&count<=hd::field<U>(batch,0xc)&&
               hd::field<U>(batch,8)==sizeof(Vertex)&&!hd::field<void*>(batch,0x14);
    }
};
enum class Material { ok, full, unsupported, busy };
struct Materials {
    std::unordered_map<Surface*,U> cache;
    U generation=0,epoch=0,total=0,next=1;
    void reset() noexcept {
        cache.clear();total=0;next=1;
        if(!++epoch) ++epoch;
        generation=client::link().generation();
    }
    // Cache by a surface lifetime, never by a game texture slot. The two
    // release paths and both completed uploads invalidate recycled addresses.
    void forget(std::uintptr_t p) noexcept {
        if(p&&!cache.empty()) cache.erase(reinterpret_cast<Surface*>(p));
    }
    Material append(Surface* surface,Packet& p,U& id) {
        id=0;
        if(!surface) return Material::ok;
        const auto it=cache.find(surface);
        if(it!=cache.end()) {id=it->second;return Material::ok;}
        DDSURFACEDESC2 desc{};desc.dwSize=sizeof desc;
        if(FAILED(surface->GetSurfaceDesc(&desc))) return Material::busy;
        const auto& pf=desc.ddpfPixelFormat;
        const U w=desc.dwWidth,h=desc.dwHeight;
        Format fmt;
        const bool indexed=pf.dwRGBBitCount==8u&&(pf.dwFlags&DDPF_PALETTEINDEXED8);
        if(!w||!h||w>maxImage||h>maxImage||(!indexed&&
            (!(pf.dwFlags&DDPF_RGB)||!fmt.init(pf.dwRGBBitCount,pf.dwRBitMask,pf.dwGBitMask,pf.dwBBitMask,
                pf.dwFlags&DDPF_ALPHAPIXELS?pf.dwRGBAlphaBitMask:0u)))) return Material::unsupported;
        const U size=w*h*4u;
        if(size>maxBytes-total||next>maxImages) return Material::unsupported;
        if(p.left<sizeof(Image)+size) return Material::full;
        // Limit first-use uploads. One large atlas is allowed to make progress.
        if(p.h->images&&(uploaded>=8u*1024u*1024u||size>8u*1024u*1024u-uploaded))
            return Material::full;
        U palette[256];
        if(indexed) {
            IDirectDrawPalette* pal=nullptr;
            if(FAILED(surface->GetPalette(&pal))||!pal) return Material::unsupported;
            PALETTEENTRY entries[256];
            const HRESULT result=pal->GetEntries(0,0,256,entries);
            pal->Release();
            if(FAILED(result)) return Material::unsupported;
            for(U i=0;i<256;++i) {
                const auto& e=entries[i];
                palette[i]=0xff000000u|e.peRed|(U(e.peGreen)<<8)|(U(e.peBlue)<<16);
            }
        }
        DDSURFACEDESC2 lock{};lock.dwSize=sizeof lock;
        if(FAILED(surface->Lock(nullptr,&lock,DDLOCK_READONLY|DDLOCK_DONOTWAIT,nullptr))) return Material::busy;
        const U step=pf.dwRGBBitCount/8u;
        if(!lock.lpSurface||lock.lPitch<static_cast<LONG>(w*step)||lock.lPitch>65536) {
            surface->Unlock(nullptr);return Material::unsupported;
        }
        *p.take<Image>(1)={next,w,h};
        auto* dst=p.take<U>(w*h);
        for(U y=0;y<h;++y) {
            const auto* row=static_cast<const std::uint8_t*>(lock.lpSurface)+y*static_cast<U>(lock.lPitch);
            if(indexed) for(U x=0;x<w;++x) *dst++=palette[row[x]];
            else if(step==4&&pf.dwRBitMask==0xff0000u&&pf.dwGBitMask==0xff00u&&pf.dwBBitMask==255u&&
                    (!fmt.a.mask||fmt.a.mask==0xff000000u)) {
                const U opaque=fmt.a.mask?0u:0xff000000u;
                for(U x=0;x<w;++x) {
                    U v;std::memcpy(&v,row+x*4u,4);
                    *dst++=opaque|(v&0xff00ff00u)|((v&255u)<<16)|((v>>16)&255u);
                }
            } else for(U x=0;x<w;++x) {
                U v=0;std::memcpy(&v,row+x*step,step);
                *dst++=fmt.rgba(v);
            }
        }
        if(FAILED(surface->Unlock(nullptr))) return Material::busy;
        id=next++;
        cache.emplace(surface,id);
        total+=size;uploaded+=size;++p.h->images;
        return Material::ok;
    }
    U uploaded=0;
};
inline Materials& materials() noexcept {static Materials state;return state;}

struct Recorder {
    void* owner=nullptr;
    void* dev=nullptr;
    void* target=nullptr;
    void* lastFeature=nullptr;
    bool active=false,dirty=true;
    U background=0,early=0,reused=0;
    State current{};
    std::vector<Vertex> vertices;
    std::vector<I> indices;
    std::vector<Draw> commands;
    std::vector<TextureRef> sources;
    std::unordered_map<void*,Saved> batches;

    void release() noexcept {
        active=false;owner=dev=target=lastFeature=nullptr;
        vertices.clear();indices.clear();commands.clear();sources.clear();batches.clear();
    }
    void begin(void* display) noexcept {
        release();
        owner=display;
        dev=hd::field<void*>(owner,0x35c);
        target=hd::field<void*>(owner,0x368);
        active=dev&&target;dirty=true;
        background=early=reused=0;
    }
    // The full-size copy survives VB recycling, a late reply, even closure
    // of the mapping. Restore the exact previous state before resuming HUD.
    void replay(const char* why) noexcept {
        if(!active) return;
        active=false;
        if(why) notice(why);
        if(!commands.empty()&&hd::field<void*>(owner,0x35c)==dev&&
           hd::field<void*>(owner,0x368)==target&&!hd::drawing_blocked(owner)) {
            State saved{};
            TextureRef old;
            const bool restore=read(dev,saved);
            const bool texture=old.get(dev);
            const auto draw=hd::method<int __stdcall(void*,U,U,void*,U,I*,U,U)>(dev,0x68);
            for(std::size_t n=0;n<commands.size();++n) {
                const auto& d=commands[n];
                if(!n||std::memcmp(&commands[n-1].state,&d.state,sizeof(State))) apply(dev,d.state);
                if(!n||sources[n-1].surface!=sources[n].surface) sources[n].bind(dev);
                if(draw(dev,d.lines?2u:4u,0x1c4u,vertices.data()+d.base,d.vertices,
                        indices.data()+d.first,d.indices,0)<0) notice("G8 native replay failed");
            }
            if(restore) apply(dev,saved);
            if(texture) old.bind(dev);
        }
        release();
    }
    bool world(void* display,void* feature) noexcept {
        if(!active) return false;
        if(display!=owner||hd::field<void*>(owner,0x35c)!=dev||hd::field<void*>(owner,0x368)!=target||
           hd::drawing_blocked(display)||(feature&&feature==hd::field<void*>(owner,0x164))) {
            replay("G8 native | HUD or target change before boundary");
            return false;
        }
        return true;
    }
    Saved save(const void* ptr,U n) {
        if(!ptr||!n||n>hd::max_vertices||vertices.size()>maxVertices-n) return {};
        const auto base=static_cast<U>(vertices.size());
        vertices.resize(base+n);
        std::memcpy(vertices.data()+base,ptr,n*sizeof(Vertex));
        return {base,n};
    }
    // Rotation finishes a mapped VB, then the feature release callback can
    // immediately flush that very node. Never transform or unlock it twice.
    // Remaps always have a CPU pointer. Draw consumes the record and scene
    // boundaries discard it, including on failed unlock or native replay.
    bool finished(void* display,void* feature,void* batch) noexcept {
        if(!active||!batch||hd::field<void*>(batch,0x14)||!hd::field<U>(batch,0x10)) return false;
        const auto it=batches.find(batch);
        if(it==batches.end()||!it->second.matches(feature,batch)||!world(display,feature)) return false;
        ++reused;
        return true;
    }
    void mapped(void* display,void* feature,void* batch) noexcept {
        if(!active||!batch||feature==hd::field<void*>(display,0x164)) return;
        const U count=hd::field<U>(batch,0x10);
        if(!count||!world(display,feature)) return;
        const U capacity=hd::field<U>(batch,0xc),stride=hd::field<U>(batch,8);
        const auto ptr=hd::field<void*>(batch,0x14);
        const char* reason=!ptr?"missing VB mapping":count>capacity||stride!=sizeof(Vertex)?"invalid VB layout":
                           count>hd::max_vertices?"oversize batch":"scene vertex limit";
        try {
            if(ptr&&count<=capacity&&stride==sizeof(Vertex)) {
                auto v=save(ptr,count);
                if(v.count) {
                    v.buffer=hd::field<void*>(batch,0x28);
                    v.feature=feature;
                    v.serial=hd::field<I>(batch,0x24);
                    batches[batch]=v;
                    return;
                }
            }
        } catch(...) {reason="VB allocation";}
        char info[150]{};
        std::snprintf(info,sizeof info,"G8 native | %s count=%u capacity=%u stride=%u total=%u",
                      reason,count,capacity,stride,static_cast<U>(vertices.size()));
        replay(info);
    }
    bool state(void* feature) noexcept {
        if(dirty||!feature||feature!=lastFeature) {
            if(!read(dev,current)) {replay("G8 native | state query");return false;}
            if(!current.supported()) {
                char msg[210]{};
                std::snprintf(msg,sizeof msg,"G8 native | state Z=%u bias=%u blend=%u/%u stage=%u/%u filter=%u/%u/%u uv=%u/%u",
                    current.z,current.bias,current.src,current.dst,current.op,current.alpha,current.mag,
                    current.minFilter,current.mip,current.addrU,current.addrV);
                replay(msg);return false;
            }
            dirty=!feature;lastFeature=feature;
        }
        return true;
    }
    bool queue(void* feature,Saved v,const I* idx,U n,bool line) {
        if(!v.count||!n||n>maxIndices||indices.size()>maxIndices-n||
           commands.size()>=maxDraws||!state(feature)) return false;
        const U first=static_cast<U>(indices.size());
        if(idx) indices.insert(indices.end(),idx,idx+n);
        else if(line) {indices.push_back(0);indices.push_back(1);}
        else for(U i=2;i<v.count;++i) {
            indices.push_back(0);indices.push_back(static_cast<I>(i-1));indices.push_back(static_cast<I>(i));
        }
        const Draw d{v.base,v.count,first,n,0,line?1u:0u,current};
        if(!valid(d,indices.data(),static_cast<U>(vertices.size()),static_cast<U>(indices.size()))) return false;
        TextureRef texture;
        if(!texture.get(dev)) return false;
        sources.emplace_back(std::move(texture));
        commands.push_back(d);
        return true;
    }
    bool indexed(void* display,void* feature,void* batch) noexcept {
        if(!world(display,feature)||!batch) return false;
        const auto n=hd::field<U>(batch,0x20);
        if(!n) return true;
        const auto it=batches.find(batch);
        const auto* idx=hd::field<I*>(batch,0x2c);
        try {
            if(it!=batches.end()&&idx&&n<=hd::field<U>(batch,0x1c)&&
               it->second.matches(feature,batch)&&
               queue(feature,it->second,idx,n,false)) {batches.erase(it);return true;}
        } catch(...) {}
        replay("G8 native | incomplete indexed batch");
        return false;
    }
    bool primitive(void* display,void* feature,U type,const void* data,U count) noexcept {
        if(!world(display,feature)) return false;
        try {
            if(type==6&&count>=3&&count<=hd::max_vertices&&queue(feature,save(data,count),nullptr,(count-2u)*3u,false)) return true;
            if(type==3&&count==2&&queue(feature,save(data,count),nullptr,2,true)) return true;
        } catch(...) {}
        replay("G8 native | unsupported immediate draw");
        return false;
    }

    // A cold large working set may require several upload-only frames.
    // These are replayed natively. Never show an incomplete material set.
    const char* submit(Frame& f,const Camera& camera,float jx,float jy,bool bgra) noexcept {
        auto& m=materials();
        if(m.generation!=client::link().generation()||!m.epoch||m.total>maxBytes-(32u<<20)||m.next>maxImages-512)
            m.reset();
        m.uploaded=0;
        Packet p(f);
        *p.h={signature,m.epoch,background,bgra?1u:0u,0,0,0,0};
        const U nd=static_cast<U>(commands.size()),nv=static_cast<U>(vertices.size()),ni=static_cast<U>(indices.size());
        const U size=static_cast<U>(nd*sizeof(Draw)+nv*sizeof(Vertex)+ni*sizeof(I));
        if(!nd||size>p.left) return "G8 native | empty or oversized world";
        bool loading=false;
        try {
            for(U i=0;i<nd;++i) {
                const auto result=m.append(sources[i].surface,p,commands[i].texture);
                if(result==Material::ok) continue;
                if(result==Material::full&&p.h->images) {loading=true;break;}
                m.reset();
                return result==Material::busy?"G8 native | texture busy":"G8 native | unsupported material or cache limit";
            }
        } catch(...) {m.reset();return "G8 native | material allocation";}
        if(p.left<size) loading=true;
        if(!loading) {
            p.h->commands=nd;p.h->vertices=nv;p.h->indices=ni;
            p.write(commands.data(),nd);p.write(vertices.data(),nv);p.write(indices.data(),ni);
        }
        f.compact=loading?preload:draws;f.jitter_x=jx;f.jitter_y=jy;
        if(!resolve(camera,rgb(&f),depth_data(&f),output(&f))) {
            m.reset();return "G8 native | missing world response";
        }
        return loading?"G8 native | warming material cache":nullptr;
    }
};
inline Recorder& recorder() noexcept {static Recorder value;return value;}
} // namespace fw::modern::capture
