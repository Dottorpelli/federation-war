#pragma once
#include <array>
#include <cmath>
#include <cstdint>

namespace fw031::visual_lighting {

// A small display-only contrast curve after the native lighting sum.
// Preserve endpoints; avoid clipping and new channel-dependent light colors.
inline constexpr unsigned default_strength=35u,max_strength=60u;
inline constexpr unsigned strength_or_default(unsigned value) noexcept {
    return value<=max_strength?value:default_strength;
}
inline constexpr unsigned luminance(unsigned r,unsigned g,unsigned b) noexcept {
    return (54u*r+183u*g+19u*b+128u)>>8u;
}
inline constexpr unsigned contrast_luma(unsigned y,unsigned strength) noexcept {
    // Smooth S-curve perturbation: zero at black/white and near the midpoint.
    // Symmetric integer rounding. Strength is a bounded tuning parameter,
    // not a claim of percentage contrast or linear-light exposure.
    constexpr std::int64_t denominator=255ll*255ll*100ll;
    const auto value=static_cast<std::int64_t>(y);
    const auto numerator=value*(255ll-value)*(2ll*value-255ll)*
        static_cast<std::int64_t>(strength_or_default(strength));
    const auto delta=numerator>=0?(numerator+denominator/2)/denominator:
        -((-numerator+denominator/2)/denominator);
    return static_cast<unsigned>(value+delta);
}

// Low-energy diffuse fill from the authored native ambient RGB only.
// The native direct-light sum is not rescaled. Work on its existing float
// color before packing, avoiding a second quantization or invented light hue.
inline constexpr unsigned default_fill_strength=18u,max_fill_strength=30u;
inline constexpr float max_fill_delta=16.0f;
inline constexpr unsigned fill_strength_or_default(unsigned value) noexcept {
    return value<=max_fill_strength?value:default_fill_strength;
}
// Both boundaries must be satisfied. Ordered comparisons reject infinity
// and NaN as well as finite out-of-range values. Zero of either sign is valid.
inline bool channel_valid(float x) noexcept {
    return x>=0.f&&x<=255.f;
}
inline void apply_ambient_fill(float* total,const float* authored,unsigned strength) noexcept {
    strength=fill_strength_or_default(strength);
    if(!strength||!total||!authored) return;
    float total_peak=0.0f,ambient_peak=0.0f;
    // Reject malformed native inputs transactionally, including negative
    // values and already-clipped highlights; leave their handling native.
    for(unsigned k=0;k<3u;++k) {
        const float t=total[k],a=authored[k];
        if(!channel_valid(t)||!channel_valid(a)) return;
        if(t>total_peak) total_peak=t;
        if(a>ambient_peak) ambient_peak=a;
    }
    if(ambient_peak==0.0f||total_peak>=255.0f) return;
    // Preserve authored ambient chromaticity and local light contrast:
    // increasingly bright faces receive less fill. Shared gain and a
    // conservative headroom cap avoid channel-wise highlight clipping.
    const float headroom=255.0f-total_peak;
    float gain=(static_cast<float>(strength)*0.01f)*(headroom/255.0f);
    const float cap=headroom<max_fill_delta?headroom:max_fill_delta;
    if(ambient_peak*gain>cap) gain=cap/ambient_peak;
    for(unsigned k=0;k<3u;++k) total[k]+=authored[k]*gain;
    // total[3] (native alpha) and the authored light descriptor are untouched.
}

// Called on the initial native ambient copy. Alpha and all subsequent
// directional/local light contributions retain the native arithmetic.
inline void occlude_authored_ambient(float* color,std::uint8_t factor) noexcept {
    if(!color||factor==255u) return;
    for(unsigned k=0;k<3;++k)
        if(!channel_valid(color[k])) return;
    const float gain=static_cast<float>(factor)/255.f;
    for(unsigned k=0;k<3;++k) color[k]*=gain;
}

class ToneCurve {
public:
    explicit constexpr ToneCurve(unsigned strength=0u) noexcept:
        enabled_(strength_or_default(strength)!=0u) {
        gains_[0]=one;
        for(unsigned y=1;y<256u;++y)
            gains_[y]=(contrast_luma(y,strength)*one+y/2u)/y;
    }
    constexpr bool enabled() const noexcept {return enabled_;}

    constexpr std::uint32_t apply(std::uint32_t native_argb) const noexcept {
        if(!enabled_) return native_argb;
        const unsigned r=(native_argb>>16u)&255u;
        const unsigned g=(native_argb>>8u)&255u;
        const unsigned b=native_argb&255u;
        const unsigned y=luminance(r,g,b);
        unsigned gain=gains_[y];
        if(gain==one) return native_argb;
        const unsigned rg=r>g?r:g;
        const unsigned peak=rg>b?rg:b;
        // A single gain for all three channels. If it would clip any channel,
        // cap the gain for all three rather than shifting a colored light's
        // channel ratios. Quantization alone can introduce a rounding error.
        if(gain>ceilings_[peak]) gain=ceilings_[peak];
        if(gain==one) return native_argb;
        return (native_argb&0xff000000u)|
            (((r*gain+one/2u)/one)<<16u)|
            (((g*gain+one/2u)/one)<<8u)|
            ((b*gain+one/2u)/one);
    }
private:
    static constexpr unsigned one=4096u;
    // Same exact integer quotient as the original per-color division.
    // Peak zero is black (gain already equal to one).
    static constexpr auto ceilings_=[] {
        std::array<unsigned,256> values{};
        values[0]=255u*one;
        for(unsigned i=1;i<256u;++i) values[i]=255u*one/i;
        return values;
    }();
    std::array<unsigned,256> gains_{};
    bool enabled_=false;
};

} // namespace fw031::visual_lighting
