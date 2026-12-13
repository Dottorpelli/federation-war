#include "fw_visual_lighting_rules.h"
#include <cstdio>
#include <cstdlib>
#include <limits>

namespace light=fw031::visual_lighting;
namespace {
unsigned checks=0;
void verify(bool ok,int line) {
    ++checks;
    if(!ok) {
        std::fprintf(stderr,"Visual lighting failure at %d\n",line);
        std::exit(1);
    }
}
unsigned channel(std::uint32_t color,unsigned shift) {
    return (color>>shift)&255u;
}
unsigned diff(unsigned a,unsigned b) {return a>b?a-b:b-a;}
}
#define CHECK(x) verify((x),__LINE__)

int main() {
    constexpr light::ToneCurve classic{};
    constexpr light::ToneCurve hd{light::default_strength};
    static_assert(!classic.enabled()&&hd.enabled());
    static_assert(hd.apply(0x37000000u)==0x37000000u);
    static_assert(hd.apply(0x37ffffffu)==0x37ffffffu);
    CHECK(light::strength_or_default(61u)==light::default_strength);
    CHECK(light::strength_or_default(0xffffffffu)==light::default_strength);

    // Every supported curve is monotone, preserves endpoints and keeps
    // black/white/neutral colors neutral, including all alpha values.
    for(unsigned strength=0;strength<=light::max_strength;++strength) {
        const light::ToneCurve curve{strength};
        unsigned previous=0;
        for(unsigned y=0;y<256u;++y) {
            const unsigned graded=light::contrast_luma(y,strength);
            CHECK(graded<=255u&&graded>=previous);
            if(y==0u||y==255u) CHECK(graded==y);
            CHECK(diff(graded,y)<=15u);
            const auto argb=(y<<24u)|(y<<16u)|(y<<8u)|y;
            const auto result=curve.apply(argb);
            CHECK(channel(result,24u)==y);
            CHECK(channel(result,16u)==graded&&channel(result,8u)==graded&&channel(result,0u)==graded);
            if(strength==0u) CHECK(result==argb);
            previous=graded;
        }
    }
    CHECK(light::contrast_luma(64u,light::default_strength)<64u);
    CHECK(light::contrast_luma(192u,light::default_strength)>192u);

    // Saturated bright light colors cannot gain past the fullest channel.
    CHECK(hd.apply(0x99ffff00u)==0x99ffff00u);
    CHECK(hd.apply(0x99ffffffu)==0x99ffffffu);

    // Mixed native ARGB, including translucent and zero-alpha vertices:
    // exact Classic identity, untouched alpha, bounded per-channel gain.
    // Scaling preserves channel ordering and pairwise channel ratios to
    // integer rounding precision rather than clipping individual channels.
    std::uint32_t rng=0x5a17cd03u;
    unsigned changed=0;
    for(unsigned i=0;i<100000u;++i) {
        rng=rng*1664525u+1013904223u;
        const auto src=rng;
        const auto out=hd.apply(src);
        CHECK(classic.apply(src)==src);
        CHECK(channel(src,24u)==channel(out,24u));
        // Compare the lookup against the previous peak division,
        // including bright, mixed colors that would otherwise clip.
        const auto red=channel(src,16u),green=channel(src,8u),blue=channel(src,0u);
        const auto y=light::luminance(red,green,blue);
        constexpr unsigned one=4096u;
        auto gain=y?(light::contrast_luma(y,light::default_strength)*one+y/2u)/y:one;
        const auto rg=red>green?red:green;
        const auto peak=rg>blue?rg:blue;
        if(peak*gain>255u*one) gain=255u*one/peak;
        for(unsigned shift:{0u,8u,16u})
            CHECK(channel(out,shift)==(channel(src,shift)*gain+one/2u)/one);
        if(out!=src) ++changed;
        for(unsigned a:{0u,8u,16u}) for(unsigned b:{0u,8u,16u}) {
            const auto sa=channel(src,a),sb=channel(src,b);
            const auto da=channel(out,a),db=channel(out,b);
            if(sa<=sb) CHECK(da<=db);
            if(sa==0u) CHECK(da==0u);
            const auto cross_a=da*sb,cross_b=db*sa;
            CHECK(diff(cross_a,cross_b)<=255u);
        }
    }
    CHECK(changed>10000u);
    // Ambient fill operates on float RGB before native packing. It preserves
    // alpha, the authored descriptor, disabled settings, direct-light hue
    // differences and the existing tone/receiver composition boundaries.
    CHECK(light::channel_valid(-0.f)&&light::channel_valid(255.f));
    CHECK(!light::channel_valid((std::numeric_limits<float>::quiet_NaN)()));
    CHECK(!light::channel_valid((std::numeric_limits<float>::infinity)()));
    CHECK(!light::channel_valid(-(std::numeric_limits<float>::infinity)()));
    CHECK(light::fill_strength_or_default(31u)==light::default_fill_strength);
    CHECK(light::fill_strength_or_default(0xffffffffu)==light::default_fill_strength);
    // Native processing order: apply the crease factor only to initial
    // ambient RGB, then add exactly the original directional/local term.
    float crease[4]={100.f,50.f,25.f,77.f};
    light::occlude_authored_ambient(crease,255u);
    CHECK(crease[0]==100.f&&crease[1]==50.f&&crease[2]==25.f&&crease[3]==77.f);
    light::occlude_authored_ambient(crease,204u);
    CHECK(crease[0]==80.f&&crease[1]==40.f&&crease[2]==20.f&&crease[3]==77.f);
    const float lit=crease[0]+90.f;
    CHECK(lit==170.f);
    float malformed[4]={60.f,-1.f,20.f,255.f};
    light::occlude_authored_ambient(malformed,204u);
    CHECK(malformed[0]==60.f&&malformed[1]==-1.f&&malformed[2]==20.f);
    const float ambient[4]={80.0f,40.0f,20.0f,19.0f};
    float dim[4]={80.0f,40.0f,20.0f,77.0f};
    float bright[4]={200.0f,160.0f,100.0f,77.0f};
    light::apply_ambient_fill(dim,ambient,0u);
    CHECK(dim[0]==80.0f&&dim[1]==40.0f&&dim[2]==20.0f&&dim[3]==77.0f);
    light::apply_ambient_fill(dim,ambient,light::default_fill_strength);
    light::apply_ambient_fill(bright,ambient,light::default_fill_strength);
    CHECK(dim[0]>80.0f&&dim[1]>40.0f&&dim[2]>20.0f);
    CHECK(dim[0]-80.0f>bright[0]-200.0f&&bright[0]>200.0f);
    CHECK(std::fabs((dim[0]-80.0f)-2.0f*(dim[1]-40.0f))<0.0001f);
    CHECK(std::fabs((dim[1]-40.0f)-2.0f*(dim[2]-20.0f))<0.0001f);
    CHECK(dim[3]==77.0f&&bright[3]==77.0f&&ambient[3]==19.0f);
    const float none[4]={0.0f,0.0f,0.0f,255.0f};
    float direct[4]={90.0f,45.0f,5.0f,101.0f};
    light::apply_ambient_fill(direct,none,30u);
    CHECK(direct[0]==90.0f&&direct[1]==45.0f&&direct[2]==5.0f&&direct[3]==101.0f);
    const float full[4]={255.0f,255.0f,255.0f,0.0f};
    float capped[4]={0.0f,0.0f,0.0f,42.0f};
    light::apply_ambient_fill(capped,full,30u);
    CHECK(capped[0]==16.0f&&capped[1]==16.0f&&capped[2]==16.0f&&capped[3]==42.0f);
    float saturated[4]={255.0f,70.0f,25.0f,12.0f};
    light::apply_ambient_fill(saturated,ambient,30u);
    CHECK(saturated[0]==255.0f&&saturated[1]==70.0f&&saturated[2]==25.0f&&saturated[3]==12.0f);
    for(float invalid:{-1.0f,256.0f,std::numeric_limits<float>::infinity(),
                       std::numeric_limits<float>::quiet_NaN()}) {
        const float bad[4]={80.0f,invalid,20.0f,1.0f};
        float untouched[4]={10.0f,20.0f,30.0f,40.0f};
        light::apply_ambient_fill(untouched,bad,30u);
        CHECK(untouched[0]==10.0f&&untouched[1]==20.0f&&untouched[2]==30.0f&&untouched[3]==40.0f);
        float bad_total[4]={20.0f,invalid,40.0f,60.0f};
        light::apply_ambient_fill(bad_total,ambient,30u);
        CHECK(bad_total[0]==20.0f&&bad_total[2]==40.0f&&bad_total[3]==60.0f);
    }
    // Randomized bounded RGB and independently colored ambient/direct
    // mixtures: no clipping, no darkening, constant authored fill ratio.
    for(unsigned i=0;i<20000u;++i) {
        float total[4]{},source[4]{};
        for(unsigned k=0;k<4u;++k) {
            rng=rng*1664525u+1013904223u;
            total[k]=static_cast<float>((rng>>8u)&255u);
            rng=rng*1664525u+1013904223u;
            source[k]=static_cast<float>((rng>>8u)&255u);
        }
        const float original[4]={total[0],total[1],total[2],total[3]};
        const unsigned strength=i%(light::max_fill_strength+1u);
        light::apply_ambient_fill(total,source,strength);
        CHECK(total[3]==original[3]);
        for(unsigned k=0;k<3u;++k) {
            CHECK(total[k]>=original[k]&&total[k]<=255.0001f);
            CHECK(total[k]-original[k]<=light::max_fill_delta+0.0001f);
            if(!strength||source[k]==0.0f) CHECK(total[k]==original[k]);
            for(unsigned j=0;j<3u;++j) {
                const float cross=(total[k]-original[k])*source[j]-
                    (total[j]-original[j])*source[k];
                CHECK(std::fabs(cross)<0.01f);
            }
        }
    }
    std::printf("Visual lighting: %u checks, %u changed synthetic ARGB samples; ambient fill and native alpha verified\n",
                checks,changed);
    return 0;
}
