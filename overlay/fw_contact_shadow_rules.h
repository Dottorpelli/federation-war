#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace fw031::contact_shadows {

inline constexpr unsigned maximum_casters=640,maximum_attempts=1024;
inline constexpr unsigned triangles_per_caster=8;
inline constexpr int default_strength=28;

struct Point {float x=0,y=0,z=0;};
inline bool finite(Point p) noexcept {
    return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);
}
struct Grid {
    unsigned width=0,height=0;
    float inverse_step=0,step=0;
    bool valid() const noexcept {
        return width>=2&&height>=2&&width<=8192&&height<=8192&&
            static_cast<std::uint64_t>(width)*height<=16777216ull&&
            std::isfinite(inverse_step)&&std::isfinite(step)&&inverse_step>0&&step>0&&
            std::abs(static_cast<double>(step)*inverse_step-1.0)<=0.01;
    }
    bool contains(float x,float y) const noexcept {
        if(!valid()||!std::isfinite(x)||!std::isfinite(y)||x<0.f||y<0.f) return false;
        // The native triangle sampler accesses the next grid vertex. Guard
        // both its double X and rounded float Y cell coordinates, strictly
        // excluding the outer edge even when a float rounds onto it.
        const double gx=static_cast<double>(x)*inverse_step,gy=static_cast<double>(y)*inverse_step;
        return gx<static_cast<double>(width-1u)&&gy<static_cast<double>(height-1u)&&
            static_cast<double>(static_cast<float>(gx))<static_cast<double>(width-1u)&&
            static_cast<double>(static_cast<float>(gy))<static_cast<double>(height-1u);
    }
};
inline constexpr bool eligible(unsigned type,std::uint32_t flags,bool root,bool scene_owned) noexcept {
    // Native Camera/DLight type records are outside the ordinary range.
    return root&&scene_owned&&type<698u&&(flags&(0x40u|0x100000u))==0;
}
struct Budget {
    unsigned attempts=0,casters=0;
    bool try_candidate() noexcept {
        if(attempts>=maximum_attempts||casters>=maximum_casters) return false;
        ++attempts;
        return true;
    }
    void submitted() noexcept {if(casters<maximum_casters) ++casters;}
};
struct Footprint {
    std::array<Point,9> vertices{};
    unsigned alpha=0;
    unsigned rim_count=8;
};

// Snapshot only the at-most-four local lights already selected by the
// native model draw. Do not retain native light pointers or mutate them.
struct Light {
    Point position{};
    Point rgb{};
    float attenuation=0;
};
struct Lights {
    std::array<Light,4> values{};
    unsigned count=0;
    bool push(Light light) noexcept {
        if(count>=values.size()) return false;
        values[count++]=light;
        return true;
    }
};
// A scoped snapshot belongs to exactly one visible root. Recursive child
// draws or nested visibility passes must never replace its selected lights.
class LightCapture;
inline LightCapture*& active_capture() noexcept {
    static thread_local LightCapture* value=nullptr;
    return value;
}
class LightCapture {
public:
    LightCapture(const void* root,Lights& output,bool enabled) noexcept:
        root_(root),output_(output),previous_(active_capture()) {
        output_={};
        active_capture()=enabled?this:nullptr;
    }
    ~LightCapture() {active_capture()=previous_;}
    LightCapture(const LightCapture&)=delete;
    LightCapture& operator=(const LightCapture&)=delete;
    static Lights* begin(const void* root,unsigned count) noexcept {
        auto* current=active_capture();
        if(!current||current->root_!=root||current->captured_) return nullptr;
        current->captured_=true;
        if(count>current->output_.values.size()) return nullptr;
        return &current->output_;
    }
private:
    const void* root_;
    Lights& output_;
    LightCapture* previous_;
    bool captured_=false;
};
struct Projection {
    float x=0,y=0,shift=0;
    double score=0;
    Point light_position{};
};
// World-space positions are those used by fn_540eb0 before the native
// camera-space light transform. Only above-caster, positive local lights
// can project a footprint. The shift is deliberately bounded: this is
// an ellipsoidal approximation, not an actual mesh silhouette.
inline bool strongest_projection(const Lights& lights,Point centre,float ground,
                                 float object_radius,const Grid& grid,
                                 Projection& output) noexcept {
    if(!grid.valid()||!finite(centre)||!std::isfinite(ground)||
       !std::isfinite(object_radius)||object_radius<=0.f||
       lights.count>lights.values.size()) return false;
    const double radius=object_radius;
    const double height=std::clamp(static_cast<double>(centre.z)-ground,.25*radius,1.5*radius);
    const double caster_z=static_cast<double>(ground)+height;
    Projection best{};
    for(unsigned i=0;i<lights.count;++i) {
        const auto& light=lights.values[i];
        if(!finite(light.position)||!finite(light.rgb)||
           !std::isfinite(light.attenuation)||light.attenuation<=0.f||
           light.rgb.x<0.f||light.rgb.y<0.f||light.rgb.z<0.f) continue;
        const double score=static_cast<double>(light.attenuation)*
            (.2126*light.rgb.x+.7152*light.rgb.y+.0722*light.rgb.z);
        if(!std::isfinite(score)||score<=best.score) continue;
        const double dx=static_cast<double>(centre.x)-light.position.x;
        const double dy=static_cast<double>(centre.y)-light.position.y;
        const double horizontal=std::hypot(dx,dy);
        const double vertical=static_cast<double>(light.position.z)-caster_z;
        if(vertical<=.10*radius||horizontal<=.001*radius) continue;
        const double shift=std::min({height*horizontal/vertical,2.0*radius,1.5*grid.step});
        if(!std::isfinite(shift)||shift<.05*radius) continue;
        best={static_cast<float>(dx/horizontal),static_cast<float>(dy/horizontal),
              static_cast<float>(shift),score,light.position};
    }
    if(best.score<=0.0) return false;
    output=best;
    return true;
}

// One centre and eight rim samples, with a transparent perimeter.
// This is an approximate contact shadow, not a directional mesh silhouette.
// Reject steep discontinuities and unavailable/outside terrain; no global
// simulation state, random numbers or dynamic allocation is involved.
template<class Height>
inline bool build(Point centre,float origin_z,float object_radius,const Grid& grid,
                  int strength,Height&& height,Footprint& output) {
    if(!grid.valid()||!finite(centre)||!std::isfinite(origin_z)||
       !std::isfinite(object_radius)||object_radius<grid.step*.015f||
       object_radius>grid.step*4.f||strength<=0) return false;
    const auto sample=[&](Point& p) {
        if(!grid.contains(p.x,p.y)) return false;
        float z=0;
        if(!height(p.x,p.y,z)||!std::isfinite(z)) return false;
        p.z=z;
        return true;
    };
    Footprint next{};
    next.vertices[0]=centre;
    if(!sample(next.vertices[0])) return false;
    const float ground=next.vertices[0].z;
    const double clearance=static_cast<double>(origin_z)-ground;
    if(clearance<-.5*static_cast<double>(object_radius)||
       clearance>=1.5*static_cast<double>(object_radius)) return false;
    const double fade=1.0-std::max(0.0,clearance)/(1.5*static_cast<double>(object_radius));
    const auto alpha=std::lround(static_cast<double>(std::clamp(strength,0,45))*2.55*fade);
    if(alpha<=0) return false;
    next.alpha=static_cast<unsigned>(alpha);
    const float radius=std::min(object_radius*.75f,grid.step*1.5f);
    constexpr float diagonal=.70710678118f;
    constexpr std::array<std::array<float,2>,8> rim{{
        {{1,0}},{{diagonal,diagonal}},{{0,1}},{{-diagonal,diagonal}},
        {{-1,0}},{{-diagonal,-diagonal}},{{0,-1}},{{diagonal,-diagonal}}
    }};
    for(std::size_t i=0;i<rim.size();++i) {
        auto& p=next.vertices[i+1];
        p={centre.x+radius*rim[i][0],centre.y+radius*rim[i][1],ground};
        if(!sample(p)||std::abs(static_cast<double>(p.z)-ground)>static_cast<double>(radius))
            return false;
    }
    // Reject a perimeter that folds over a terrain break. Native layer 11
    // provides the depth bias; do not lift the actual world coordinates.
    for(std::size_t i=1;i<=8;++i) {
        const auto& a=next.vertices[i];
        const auto& b=next.vertices[i==8?1:i+1];
        if(std::abs(static_cast<double>(a.z)-b.z)>static_cast<double>(radius)) return false;
    }
    output=next;
    return true;
}

// Reuse an already accepted contact footprint as the exact fallback.
// At most nine additional terrain queries, and the same eight triangles.
template<class Height>
inline bool project(const Footprint& contact,Point centre,float object_radius,
                    const Grid& grid,const Lights& lights,Height&& height,Footprint& output) {
    if(!contact.alpha||contact.alpha>255u||!finite(contact.vertices[0])) return false;
    Projection direction{};
    const float ground=contact.vertices[0].z;
    if(!strongest_projection(lights,centre,ground,object_radius,grid,direction)) return false;
    const float radius=std::min(object_radius*.75f,grid.step*1.5f);
    const float half=direction.shift*.5f;
    const float major=radius+half;
    if(!std::isfinite(major)||radius<=0.f) return false;
    const float cx=centre.x+direction.x*half,cy=centre.y+direction.y*half;
    Footprint next{};
    next.alpha=contact.alpha;
    next.vertices[0]={cx,cy,ground};
    constexpr float diagonal=.70710678118f;
    constexpr std::array<std::array<float,2>,8> rim{{
        {{1,0}},{{diagonal,diagonal}},{{0,1}},{{-diagonal,diagonal}},
        {{-1,0}},{{-diagonal,-diagonal}},{{0,-1}},{{diagonal,-diagonal}}
    }};
    for(std::size_t i=0;i<rim.size();++i) {
        const float along=major*rim[i][0],across=radius*rim[i][1];
        next.vertices[i+1]={cx+direction.x*along-direction.y*across,
                            cy+direction.y*along+direction.x*across,ground};
    }
    for(auto& p:next.vertices) {
        if(!grid.contains(p.x,p.y)) return false;
        float z=0;
        if(!height(p.x,p.y,z)||!std::isfinite(z)||
           std::abs(static_cast<double>(z)-ground)>static_cast<double>(major)) return false;
        p.z=z;
    }
    for(std::size_t i=1;i<=8;++i) {
        const auto& a=next.vertices[i];
        const auto& b=next.vertices[i==8?1:i+1];
        const double distance=std::hypot(static_cast<double>(a.x)-b.x,static_cast<double>(a.y)-b.y);
        if(std::abs(static_cast<double>(a.z)-b.z)>distance) return false;
        const auto& c=next.vertices[0];
        const double radial=std::hypot(static_cast<double>(a.x)-c.x,static_cast<double>(a.y)-c.y);
        if(std::abs(static_cast<double>(a.z)-c.z)>radial) return false;
    }
    output=next;
    return true;
}

struct DrawVertex {
    std::uint32_t zero=0,color=0;
    float x=0,y=0,z=0,u=.5f,v=.5f;
};
static_assert(sizeof(DrawVertex)==0x1c&&offsetof(DrawVertex,color)==4&&offsetof(DrawVertex,x)==8);

template<class Transform,class Submit>
inline bool emit(const Footprint& footprint,Transform&& transform,Submit&& submit) {
    if(!footprint.alpha||footprint.alpha>255u||footprint.rim_count<3u||footprint.rim_count>8u) return false;
    std::array<DrawVertex,9> view{};
    for(std::size_t i=0;i<=footprint.rim_count;++i) {
        Point p{};
        if(!transform(footprint.vertices[i],p)||!finite(p)) return false;
        view[i].x=p.x;view[i].y=p.y;view[i].z=p.z;
    }
    view[0].color=footprint.alpha<<24u; // black, alpha from native-height fade
    for(std::size_t i=1;i<=footprint.rim_count;++i) {
        std::array<DrawVertex,3> tri{{view[0],view[i],view[i==footprint.rim_count?1:i+1]}};
        submit(tri);
    }
    return true;
}

// The native layer modulates vertex alpha by texture alpha. A tiny
// project-owned opaque white P6 pair keeps all shading in the vertices.
// Both files are generated only on explicit feature use, never replaced.
template<unsigned Side,std::size_t N>
inline constexpr auto make_white_ppm(const char (&header)[N]) {
    std::array<std::uint8_t,Side*Side*3u+N-1u> bytes{};
    bytes.fill(255u);
    for(std::size_t i=0;i<N-1u;++i) bytes[i]=static_cast<std::uint8_t>(header[i]);
    return bytes;
}
inline constexpr auto white_high=make_white_ppm<16>("P6\n16 16\n255\n");
inline constexpr auto white_low=make_white_ppm<8>("P6\n8 8\n255\n");

} // namespace fw031::contact_shadows
