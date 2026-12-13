#include "modern_client.h"
#include "world_fixture.h"
#include <vector>
int main() {
    constexpr unsigned w=640,h=360;
    using namespace fw::modern;
    static_assert(prefer_dlaa(2560,1440,true,2)&&prefer_dlaa(2560,1600,true,2));
    static_assert(!prefer_dlaa(3840,2160,true,2)&&prefer_dlaa(3840,2160,true,1));
    static_assert(!prefer_dlaa(2560,1440,false,1)&&!prefer_dlaa(2560,1440,true,0));
    BridgeBudget budget;
    budget.select(2560,1440);
    for(unsigned i=0;i<24u;++i)
        if(budget.record(i<17u?40000:12000)) return 10;
    for(unsigned i=0;i<23u;++i)
        if(budget.record(i<17u?15000:8000)) return 11;
    if(!budget.record(15000)||!budget.native) return 12;
    budget.select(2560,1440);
    if(!budget.native||budget.record(1000)) return 13;
    budget.select(1440,1080);
    if(budget.native||budget.slow||budget.samples) return 14;
    std::puts("Adaptive DLSS: sustained cost, transient spikes and resolution reset passed.");
    bool ok=false;
    for(unsigned i=0;i<1000u&&!ok;++i) {
        ok=ready(w,h);
        if(!ok) Sleep(20);
    }
    if(!ok) {std::puts("Scene transport failed to start");return 1;}
    Camera c{};
    for(unsigned i=0;i<16;i+=5) c.view[i]=1;
    c.sx=.5f*w;c.sy=-.5f*h;c.cx=c.sx-.5f;c.cy=-c.sy-.5f;c.a=c.b=1.01f;c.k=-1.f;
    // Use real IPC and geometry to cover a full-size scene, then switch
    // the same output to a fresh reduced host, just like the cost guard.
    auto& link=client::link();
    const unsigned generation=link.generation();
    for(unsigned i=0;i<3u;++i) {
        auto* full=link.staging();
        if(!link.dlaa()||!full||full->source_width!=w||full->source_height!=h||
           !fixture::scene(*full,i==0,i==2)||
           !resolve(c,rgb(full),depth_data(full),output(full))) return 18;
        if(i&&!fixture::verify(*full,i==2)) return 19;
    }
    if(!link.retry_quality()||link.staging()||link.retry_quality()) return 20;
    ok=false;
    for(unsigned i=0;i<1000u&&!ok;++i) {
        ok=ready(w,h);
        if(!ok) Sleep(20);
    }
    if(!ok||link.dlaa()||link.generation()!=generation+1u||link.retry_quality()) return 21;
    std::puts("G8.2 full-size scene and one-way fallback to reduced raster passed on WARP.");
    std::vector<std::uint32_t> v(w*h,0xff113377u),out(w*h);
    std::vector<float> z(w*h,.505f);
    if(resolve(c,nullptr,z.data(),out.data())) return 2;
    for(unsigned i=0;i<6u;++i) {
        if(i==2u) skip();
        v[i]=0x1234fedcu+i;
        if(!ready(w,h)) return 3;
        if(i%2u) {
            auto* slot=client::link().staging();
            if(!slot) return 4;
            std::copy(v.begin(),v.end(),rgb(slot));
            std::copy(z.begin(),z.end(),depth_data(slot));
            if(!resolve(c,rgb(slot),depth_data(slot),output(slot))||
               !std::equal(v.begin(),v.end(),output(slot))) return 5;
        } else if(!resolve(c,v.data(),z.data(),out.data())||v!=out) return 6;
    }
    std::puts("Six scene transfers and skipped-frame reset passed on WARP");
    auto* slot=client::link().staging();
    if(!slot || slot->source_width!=w/2u || slot->source_height!=h/2u) return 7;
    slot->compact=1;slot->jitter_x=.25f;slot->jitter_y=-.125f;
    for(unsigned i=0;i<w*h/4u;++i) rgb(slot)[i]=0xff555500u+i;
    if(!resolve(c,rgb(slot),depth_data(slot),output(slot))) return 8;
    for(unsigned y=0;y<h;++y) for(unsigned x=0;x<w;++x)
        if(output(slot)[y*w+x]!=rgb(slot)[(y/2u)*(w/2u)+x/2u]) return 9;
    std::printf("Reduced frame verified: %u-bit client to 64-bit D3D11 renderer.\n",
                static_cast<unsigned>(sizeof(void*)*8u));
    for(unsigned i=0;i<5;++i) {
        if(i==3) skip();
        if(!ready(w,h)) return 15;
        slot=client::link().staging();
        const bool swap=(i&1u)!=0;
        if(!slot||!fixture::scene(*slot,i==0,swap)||
           !resolve(c,rgb(slot),depth_data(slot),output(slot))) return 16;
        if(i&&!fixture::verify(*slot,swap)) return 17;
    }
    std::printf("G8 world verified: %u-bit client, upload once, cached material, fog, blend, depth, BGRA and reset.\n",
                static_cast<unsigned>(sizeof(void*)*8u));
    return 0;
}
