#pragma once
#include "world_packet.h"
namespace fw::modern::fixture {
// Asset-free scene shared between the renderer self-test and both IPC clients.
// Solid textured foreground, a rejected farther triangle, vertex fog,
// source-alpha overlay and untouched clear color. All coordinates in output pixels.
inline bool scene(Frame& f,bool load,bool swap=false) noexcept {
    using namespace stream;
    Packet p(f);
    f.compact=load?preload:draws;
    f.jitter_x=.125f;f.jitter_y=-.25f;
    *p.h={signature,41u,0xff123456u,swap?1u:0u,0,0,0,0};
    if(load) {
        *p.take<Image>(1)={1,2,2};
        std::fill_n(p.take<U>(4),4,0xff4090c0u);
        p.h->images=1;
        return p.check(true);
    }
    const float w=static_cast<float>(f.width),h=static_cast<float>(f.height);
    Draw commands[4]{};
    Vertex v[16]{};
    I indices[24]{};
    auto rect=[&](U i,float left,float right,float z,U color) {
        const float x0=left*w-.5f,x1=right*w-.5f,y0=h*.125f-.5f,y1=h*.875f-.5f;
        const U base=4*i;
        v[base]={x0,y0,z,.5f,color,0,0,0};v[base+1]={x1,y0,z,.5f,color,0,1,0};
        v[base+2]={x1,y1,z,.5f,color,0,1,1};v[base+3]={x0,y1,z,.5f,color,0,0,1};
        commands[i]={base,4,i*6,6,0,0,{}};
        constexpr I ix[]={0,1,2,0,2,3};
        std::copy_n(ix,6,indices+6*i);
    };
    rect(0,.125f,.875f,.505f,0xffffffffu);
    commands[0].texture=1;
    rect(1,.125f,.875f,.75f,0xff00ff00u);
    rect(2,.125f,.25f,.2f,0xff0000ffu);
    commands[2].state.fog=1;commands[2].state.fogColor=0xff112233u;
    rect(3,.75f,.875f,.3f,0x80ff0000u);
    auto& blend=commands[3].state;
    blend.src=5;blend.dst=6;blend.write=0;
    p.h->commands=4;p.h->vertices=16;p.h->indices=24;
    return p.check(false)&&p.write(commands,4)&&p.write(v,16)&&p.write(indices,24);
}
// A magnified diffuse swatch. Its center is 80 with neighbors 60 and
// 120. An unfiltered center, a cutout and a decal should stay at 80.
inline bool material(Frame& f,bool upload,unsigned variant=0u) noexcept {
    using namespace stream;
    if(!scene(f,upload)) return false;
    Packet p(f);
    p.h->epoch=42u;
    if(upload) {
        auto* img=p.take<Image>(1);
        auto* rgba=p.take<U>(16);
        if(!img||!rgba) return false;
        *img={1,4,4};
        constexpr U values[]={60u,80u,120u,180u};
        for(unsigned j=0;j<16u;++j) rgba[j]=0xff000000u|values[j%4u]*0x010101u;
    } else {
        auto* list=p.take<Draw>(4);
        auto* v=p.take<Vertex>(16);
        if(!list||!v) return false;
        for(unsigned j=0;j<4u;++j) {v[j].u=.375f;v[j].v=.375f;}
        auto& s=list[0].state;
        if(variant==1u) s.test=1u;
        if(variant==2u) s.bias=1u;
        if(variant==3u) s.mag=s.minFilter=1u;
        if(variant==4u) {s.src=5u;s.dst=6u;}
        if(variant>=5u) {
            U light=0xff666666u;
            if(variant==6u) s.test=1u;
            if(variant==7u) light=0xff000000u;
            if(variant==8u) light=0xff663319u;
            if(variant==9u) {s.fog=1u;s.fogColor=0xff123456u;}
            if(variant==10u) s.op=2u;
            for(unsigned j=0;j<4u;++j) v[j].diffuse=light;
        }
    }
    return p.check(upload);
}
inline bool verify(Frame& f,bool swap=false) noexcept {
    auto at=[&](unsigned x){
        const auto v=output(&f)[f.width*(f.height/2)+x];
        return swap?((v&255u)<<16)|(v&0xff00u)|((v>>16)&255u):v&0xffffffu;
    };
    const auto alpha=at(f.width*13u/16u);
    const auto nearByte=[](unsigned a,unsigned b){return a+1>=b&&a<=b+1;};
    return at(0)==0x563412u&&at(f.width/2)==0x4090c0u&&at(f.width*3u/16u)==0x332211u&&
        nearByte(alpha&255u,224)&&nearByte((alpha>>8)&255u,72)&&nearByte(alpha>>16,32);
}
} // namespace fw::modern::fixture
