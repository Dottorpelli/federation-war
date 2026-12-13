#pragma once
#include "frame.h"
#include <cstring>

// All offsets are element indices within one counted span. No pointers,
// handles or compiler-dependent bitfields cross the Win32/x64 boundary.
namespace fw::modern::stream {
using U=std::uint32_t;
using I=std::uint16_t;
constexpr U draws=2, preload=3, signature=0x38574746u;
constexpr U maxDraws=32768, maxVertices=400000, maxIndices=1800000;
constexpr U maxImages=8192, maxImage=4096, maxBytes=512u<<20;
struct Vertex {
    float x,y,z,rhw;
    U diffuse,specular;
    float u,v;
};
struct State {
    // IDirect3DDevice7 render states, then texture stage zero.
    U z=1,fill=3,write=1,test=0,src=2,dst=1,cull=1,cmp=4,func=8,blend=1;
    U fog=0,spec=0,fogColor=0,table=0,ref=0,bias=0;
    U op=4,arg1=2,arg2=0,alpha=4,a1=2,a2=0,addrU=1,addrV=1,mag=2,minFilter=2,mip=3;
    bool supported() const noexcept {
        const auto factor=[](U x){return x>=1&&x<=11;};
        const auto operation=[](U x){return x>=1&&x<=10;};
        // CURRENT on stage zero means the interpolated vertex color.
        const auto arg=[](U x){return (x&15u)<=2u&&x<64u;};
        return bias<=16&&z<=1&&fill>=2&&fill<=3&&cull>=1&&cull<=3&&cmp>=1&&cmp<=8&&
            (!test||(func>=1&&func<=8))&&(!blend||(factor(src)&&factor(dst)))&&
            (!fog||!table)&&arg(arg1)&&arg(arg2)&&arg(a1)&&arg(a2)&&
            operation(op)&&operation(alpha)&&addrU>=1&&addrU<=3&&addrV>=1&&addrV<=3&&
            mag>=1&&mag<=2&&minFilter>=1&&minFilter<=2&&mip>=1&&mip<=3;
    }
};
static_assert(sizeof(State)==27*4);
struct Draw {
    U base,vertices,first,indices,texture,lines;
    State state;
};
struct Image {U id,w,h;};
struct Header {
    U magic,epoch,background,bgra;
    U commands,vertices,indices,images;
};
static_assert(sizeof(Vertex)==32&&sizeof(Draw)==132&&sizeof(Header)==32&&sizeof(Image)==12);
static_assert(std::is_trivially_copyable_v<Draw>);
inline bool valid(const Draw& d,const I* index,U nv,U ni) noexcept {
    if(!d.vertices||d.vertices>65535u||d.base>nv||d.vertices>nv-d.base||
       !d.indices||d.first>ni||d.indices>ni-d.first||d.lines>1||
       (d.lines?d.indices!=2u:d.indices%3u!=0)||!d.state.supported()) return false;
    for(U i=0;i<d.indices;++i) if(index[d.first+i]>=d.vertices) return false;
    return true;
}
struct Packet {
    Header* h;
    std::uint8_t* pos;
    U left;
    explicit Packet(Frame& f) noexcept:
        h(reinterpret_cast<Header*>(rgb(&f))),pos(reinterpret_cast<std::uint8_t*>(h+1)),
        left(payload(f.width,f.height)-static_cast<U>(sizeof(Header))) {}
    template<class T> T* take(U n) noexcept {
        if(n>left/sizeof(T)) return nullptr;
        auto* p=reinterpret_cast<T*>(pos);
        const auto bytes=static_cast<U>(sizeof(T))*n;
        pos+=bytes;left-=bytes;
        return p;
    }
    template<class T> bool write(const T* p,U n) noexcept {
        auto* dest=take<T>(n);
        if(!dest) return false;
        if(n) std::memcpy(dest,p,n*sizeof(T));
        return true;
    }
    bool check(bool loading) const noexcept {
        return h->magic==signature&&h->epoch&&h->bgra<=1&&h->commands<=maxDraws&&
            h->vertices<=maxVertices&&h->indices<=maxIndices&&h->images<=maxImages&&
            (loading?(!h->commands&&!h->vertices&&!h->indices&&h->images):
                     (h->commands&&h->vertices&&h->indices));
    }
};
// Expand the actual DirectDraw masks, including 4444, 1555 and 565.
struct Channel {
    U mask=0,shift=0,maximum=0;
    bool init(U m) noexcept {
        mask=m;
        if(!m) return false;
        while(!(m&1u)) {++shift;m>>=1;}
        maximum=m;
        return m<=255u&&!(m&(m+1u));
    }
    U byte(U pixel) const noexcept {
        const U v=(pixel&mask)>>shift;
        return maximum==255?v:(v*255u+maximum/2u)/maximum;
    }
};
struct Format {
    Channel r,g,b,a;
    bool init(U bits,U red,U green,U blue,U alpha) noexcept {
        return (bits==16||bits==32)&& (bits==32||(red|green|blue|alpha)<=65535u)&&
            !(red&(green|blue|alpha))&&!(green&(blue|alpha))&&!(blue&alpha)&&
            r.init(red)&&g.init(green)&&b.init(blue)&&(!alpha||a.init(alpha));
    }
    U rgba(U p) const noexcept {
        return r.byte(p)|(g.byte(p)<<8)|(b.byte(p)<<16)|((a.mask?a.byte(p):255u)<<24);
    }
};
} // namespace fw::modern::stream
