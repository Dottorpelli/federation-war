#pragma once
// Versioned private synchronous colour-mask bridge. No native ABI changes,
// no ownership transfer, no geometry, depth, fog or alpha modification.
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace fw031::model_shadow {
inline constexpr unsigned face_cap=4096,face_stride=0x24,normal_offset=4;
inline std::uint32_t shade_argb(std::uint32_t color,std::uint8_t factor) noexcept {
    const auto channel=[&](unsigned shift) {
        return ((((color>>shift)&255u)*static_cast<unsigned>(factor)+127u)/255u)<<shift;
    };
    return (color&0xff000000u)|channel(16)|channel(8)|channel(0);
}
// Shared address check for the real masks and the no-colour demand
// probe. Faces and vertices are opaque identity tokens, never dereferenced.
inline unsigned face_index(const void* vertices,std::uintptr_t faces,unsigned count,
                           const void* current_vertices,const void* normal) noexcept {
    if(!count||current_vertices!=vertices||!normal) return face_cap;
    const auto address=reinterpret_cast<std::uintptr_t>(normal);
    if(address<faces) return face_cap;
    const auto offset=address-faces;
    if(offset<normal_offset||(offset-normal_offset)%face_stride!=0) return face_cap;
    const auto index=(offset-normal_offset)/face_stride;
    return index<count?static_cast<unsigned>(index):face_cap;
}
class LightProbe {
public:
    bool begin(const void* vertices,const void* faces,unsigned count) noexcept {
        if(count_||!vertices||!faces||!count||count>face_cap) return false;
        vertices_=vertices;faces_=reinterpret_cast<std::uintptr_t>(faces);count_=count;
        return true;
    }
    void observe(const void* vertices,const void* normal) noexcept {
        if(count_&&!matched_&&face_index(vertices_,faces_,count_,vertices,normal)<face_cap)
            matched_=true;
    }
    bool finish() noexcept {
        const auto result=matched_;
        vertices_=nullptr;faces_=0;count_=0;matched_=false;
        return result;
    }
private:
    const void* vertices_=nullptr;
    std::uintptr_t faces_=0;
    unsigned count_=0;
    bool matched_=false;
};

// A valid sample, even fully lit, proves the path can use a mask.
// A zero count of darkened faces alone is never evidence of disuse.
class LightDemand {
public:
    bool confirmed() const noexcept {return confirmed_;}
    bool idle() const noexcept {return !confirmed_&&passes_>=32u&&draws_>=256u;}
    void finish_pass(unsigned observed,bool matched) noexcept {
        if(matched) confirmed_=true;
        if(!observed||confirmed_||idle()) return;
        if(passes_<32u) ++passes_;
        draws_+=observed>256u-draws_?256u-draws_:observed;
    }
private:
    unsigned passes_=0,draws_=0;
    bool confirmed_=false;
};

class ColorMask {
public:
    bool begin(const void* vertices,const void* faces,unsigned count,const std::uint8_t* factors) noexcept {
        clear();
        if(!vertices||!faces||!factors||!count||count>face_cap) return false;
        vertices_=vertices;faces_=reinterpret_cast<std::uintptr_t>(faces);count_=count;
        std::memcpy(factors_.data(),factors,count);
        return true;
    }
    bool active() const noexcept {return count_!=0;}
    unsigned clear() noexcept {
        const auto applied=applied_;
        vertices_=nullptr;faces_=0;count_=0;applied_=0;
        return applied;
    }
    std::uint8_t factor(const void* current_vertices,const void* normal) const noexcept {
        const auto index=face_index(vertices_,faces_,count_,current_vertices,normal);
        return index<face_cap?factors_[index]:std::uint8_t{255};
    }
    std::uint32_t apply(const void* current_vertices,const void* normal,std::uint32_t color) noexcept {
        const auto gain=factor(current_vertices,normal);
        if(gain==255u) return color;
        if(applied_!=0xffffffffu) ++applied_;
        return shade_argb(color,gain);
    }
private:
    const void* vertices_=nullptr;
    std::uintptr_t faces_=0;
    unsigned count_=0,applied_=0;
    std::array<std::uint8_t,face_cap> factors_{};
};
} // namespace fw031::model_shadow
