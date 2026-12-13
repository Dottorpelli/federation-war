#pragma once
#include <cstdint>
#include <cstring>
#if defined(__SSE2__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 2)
#include <emmintrin.h>
#define FW_SCENE_SIMD2 1
#endif

// Surface pointers may be unaligned and scanlines may contain padding. Each
// function returns the number of pixels converted, leaving tails to the
// scalar reference. No feature beyond the Win32 build's SSE2 baseline.
namespace fw::modern::pixels {
#ifdef FW_SCENE_SIMD2
inline __m128i swizzle(__m128i value) noexcept {
    const auto rb=_mm_and_si128(value,_mm_set1_epi32(0x00ff00ff));
    const auto green=_mm_and_si128(value,_mm_set1_epi32(0x0000ff00));
    return _mm_or_si128(green,_mm_or_si128(_mm_slli_epi32(rb,16),_mm_srli_epi32(rb,16)));
}
template<bool Write, bool Swap>
inline unsigned wide(std::uint8_t* row, std::uint32_t* data, unsigned width) noexcept {
    const auto alpha=_mm_set1_epi32(-16777216);
    unsigned x=0;
    for (;x+4u<=width;x+=4) {
        auto* const surface=reinterpret_cast<__m128i*>(row+x*4u);
        auto* const frame=reinterpret_cast<__m128i*>(data+x);
        auto rgb=_mm_loadu_si128(Write?frame:surface);
        if constexpr(Swap) rgb=swizzle(rgb);
        if constexpr(Write) {
            const auto upper=_mm_and_si128(_mm_loadu_si128(surface),alpha);
            _mm_storeu_si128(surface,_mm_or_si128(upper,_mm_andnot_si128(alpha,rgb)));
        } else _mm_storeu_si128(frame,_mm_or_si128(alpha,rgb));
    }
    return x;
}
template<bool Six>
inline __m128i unpack(__m128i x) noexcept {
    const auto five=_mm_set1_epi32(31);
    const auto r=_mm_srli_epi32(x,Six?11:10);
    const auto g=_mm_and_si128(_mm_srli_epi32(x,5),_mm_set1_epi32(Six?63:31));
    const auto b=_mm_and_si128(x,five);
    auto red=_mm_and_si128(r,five);
    red=_mm_or_si128(_mm_slli_epi32(red,3),_mm_srli_epi32(red,2));
    const auto green=_mm_slli_epi32(_mm_or_si128(_mm_slli_epi32(g,Six?2:3),_mm_srli_epi32(g,Six?4:2)),8);
    const auto blue=_mm_slli_epi32(_mm_or_si128(_mm_slli_epi32(b,3),_mm_srli_epi32(b,2)),16);
    return _mm_or_si128(_mm_or_si128(_mm_set1_epi32(-16777216),red),_mm_or_si128(green,blue));
}
template<bool Six>
inline __m128i pack(__m128i x) noexcept {
    const auto red=_mm_slli_epi32(_mm_and_si128(_mm_srli_epi32(x,3),_mm_set1_epi32(31)),Six?11:10);
    const auto green=_mm_and_si128(_mm_srli_epi32(x,Six?5:6),_mm_set1_epi32(Six?0x07e0:0x03e0));
    const auto blue=_mm_and_si128(_mm_srli_epi32(x,19),_mm_set1_epi32(31));
    const auto p=_mm_or_si128(_mm_or_si128(red,green),blue);
    return _mm_srai_epi32(_mm_slli_epi32(p,16),16);
}
template<bool Write, bool Six>
inline unsigned narrow(std::uint8_t* row,std::uint32_t* data,unsigned width) noexcept {
    unsigned x=0;
    for (;x+8u<=width;x+=8) {
        auto* const color=reinterpret_cast<__m128i*>(row+x*2u);
        auto* const frame=reinterpret_cast<__m128i*>(data+x);
        if constexpr(Write) {
            auto out=_mm_packs_epi32(pack<Six>(_mm_loadu_si128(frame)),pack<Six>(_mm_loadu_si128(frame+1)));
            if constexpr(!Six) out=_mm_or_si128(out,_mm_and_si128(_mm_loadu_si128(color),_mm_set1_epi16(-32768)));
            _mm_storeu_si128(color,out);
        } else {
            const auto p=_mm_loadu_si128(color);
            _mm_storeu_si128(frame,unpack<Six>(_mm_unpacklo_epi16(p,_mm_setzero_si128())));
            _mm_storeu_si128(frame+1,unpack<Six>(_mm_unpackhi_epi16(p,_mm_setzero_si128())));
        }
    }
    return x;
}
// Track equality and non-extreme depth in parallel with normalization. The
// previous scalar path used min < max plus the same interior-sample test.
template<unsigned Bytes, unsigned Shift>
inline bool depth(const std::uint8_t* base, std::size_t pitch, unsigned width,
                  unsigned height, float scale, float* dst) noexcept {
    constexpr unsigned maxZ=Bytes==2?65535u:16777215u;
    std::uint32_t first=0;
    std::memcpy(&first,base,Bytes);
    first=(first>>Shift)&maxZ;
    const auto reference=_mm_set1_epi32(static_cast<int>(first));
    const auto mask=_mm_set1_epi32(static_cast<int>(maxZ));
    const auto factor=_mm_set1_ps(scale);
    auto same=_mm_set1_epi32(-1),extreme=_mm_set1_epi32(-1);
    bool different=false,interior=false;
    for (unsigned y=0;y<height;++y) {
        const auto* src=base+y*pitch;
        unsigned x=0;
        for (;x+4u<=width;x+=4,src+=Bytes*4u) {
            __m128i v;
            if constexpr(Bytes==2) v=_mm_unpacklo_epi16(_mm_loadl_epi64(reinterpret_cast<const __m128i*>(src)),_mm_setzero_si128());
            else v=_mm_and_si128(_mm_srli_epi32(_mm_loadu_si128(reinterpret_cast<const __m128i*>(src)),Shift),mask);
            same=_mm_and_si128(same,_mm_cmpeq_epi32(v,reference));
            extreme=_mm_and_si128(extreme,_mm_or_si128(_mm_cmpeq_epi32(v,mask),_mm_cmpeq_epi32(v,_mm_setzero_si128())));
            _mm_storeu_ps(dst,_mm_mul_ps(_mm_cvtepi32_ps(v),factor));
            dst+=4;
        }
        for (;x<width;++x,src+=Bytes) {
            unsigned v=0;
            std::memcpy(&v,src,Bytes);
            v=(v>>Shift)&maxZ;
            different|=v!=first;
            interior|=v!=0u&&v!=maxZ;
            *dst++=static_cast<float>(v)*scale;
        }
    }
    return (different||_mm_movemask_epi8(same)!=65535)&&(interior||_mm_movemask_epi8(extreme)!=65535);
}
#endif
} // namespace fw::modern::pixels
