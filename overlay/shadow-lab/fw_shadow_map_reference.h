#pragma once

// Bounded deterministic depth-map/receiver reference shared by the
// standalone GPU comparison and the first native terrain-overlay pilot.
// Pure math: no device API or replacement game renderer.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <new>
#include <span>
#include <utility>
#include <vector>

namespace fw031::shadow_lab {

inline constexpr unsigned min_side=16,max_side=2048;
inline constexpr std::size_t max_triangles=65536;
inline constexpr std::uint64_t max_texel_visits=32ull*1024ull*1024ull;

struct Vec3 {double x=0,y=0,z=0;};
inline Vec3 operator+(Vec3 a,Vec3 b) noexcept {return {a.x+b.x,a.y+b.y,a.z+b.z};}
inline Vec3 operator-(Vec3 a,Vec3 b) noexcept {return {a.x-b.x,a.y-b.y,a.z-b.z};}
inline Vec3 operator*(Vec3 a,double k) noexcept {return {a.x*k,a.y*k,a.z*k};}
inline double dot(Vec3 a,Vec3 b) noexcept {return a.x*b.x+a.y*b.y+a.z*b.z;}
inline Vec3 cross(Vec3 a,Vec3 b) noexcept {
    return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
}
inline bool bounded(Vec3 a) noexcept {
    constexpr double limit=1.0e6;
    return std::isfinite(a.x)&&std::isfinite(a.y)&&std::isfinite(a.z)&&
           std::abs(a.x)<=limit&&std::abs(a.y)<=limit&&std::abs(a.z)<=limit;
}
inline Vec3 unit(Vec3 a) noexcept {
    const double n=std::hypot(a.x,a.y,a.z);
    return n>1.0e-12&&std::isfinite(n)?a*(1.0/n):Vec3{};
}

using Triangle=std::array<Vec3,3>;
struct Volume {
    Vec3 origin{};
    Vec3 ray{0,0,-1}; // explicit direction FROM the light TOWARD the scene
    double half_width=1,half_height=1,near_depth=0,far_depth=1;
};
struct Sample {double x=0,y=0,depth=0;};

class LightFrame {
public:
    bool configure(const Volume& v) noexcept {
        if(!bounded(v.origin)||!bounded(v.ray)||
           !std::isfinite(v.half_width)||!std::isfinite(v.half_height)||
           !std::isfinite(v.near_depth)||!std::isfinite(v.far_depth)||
           v.half_width<.001||v.half_width>1.0e6||
           v.half_height<.001||v.half_height>1.0e6||
           std::abs(v.near_depth)>1.0e6||std::abs(v.far_depth)>1.0e6||
           v.far_depth-v.near_depth<.001) return false;
        const Vec3 forward=unit(v.ray);
        if(dot(forward,forward)<.99) return false;
        const Vec3 axis=std::abs(forward.z)<.95?Vec3{0,0,1}:Vec3{0,1,0};
        const Vec3 right=unit(cross(forward,axis));
        const Vec3 up=unit(cross(right,forward));
        if(dot(right,right)<.99||dot(up,up)<.99) return false;
        origin_=v.origin;forward_=forward;right_=right;up_=up;
        half_width_=v.half_width;half_height_=v.half_height;
        near_=v.near_depth;span_=v.far_depth-v.near_depth;
        ready_=true;
        return true;
    }
    bool ready() const noexcept {return ready_;}
    double depth_span() const noexcept {return span_;}
    // Receiver-plane depth slopes in normalized depth per texel. Correct
    // PCF tap comparisons on a sloped triangle instead of applying an
    // excessive constant bias or darkening the receiver's own plane.
    bool plane_slopes(Vec3 normal,unsigned side,double& sx,double& sy) const noexcept {
        if(!ready_||side<min_side||side>max_side||!bounded(normal)) return false;
        const auto n=unit(normal);
        const auto denom=dot(n,forward_);
        if(dot(n,n)<.99||std::abs(denom)<.25) return false;
        sx=-dot(n,right_)*(2.0*half_width_/side)/(denom*span_);
        sy=-dot(n,up_)*(2.0*half_height_/side)/(denom*span_);
        return std::isfinite(sx)&&std::isfinite(sy);
    }
    bool project(Vec3 p,unsigned side,Sample& out) const noexcept {
        if(!ready_||!bounded(p)||side<min_side||side>max_side) return false;
        const Vec3 delta=p-origin_;
        const Sample q{(.5+.5*dot(delta,right_)/half_width_)*side,
                       (.5+.5*dot(delta,up_)/half_height_)*side,
                       (dot(delta,forward_)-near_)/span_};
        if(!std::isfinite(q.x)||!std::isfinite(q.y)||!std::isfinite(q.depth)) return false;
        out=q;return true;
    }
private:
    Vec3 origin_{},forward_{},right_{},up_{};
    double half_width_=0,half_height_=0,near_=0,span_=0;
    bool ready_=false;
};

enum class Status {ok,invalid,work_limit,allocation_failure};
struct Stats {
    std::size_t triangles=0,degenerate=0,outside=0,rasterized=0;
    std::uint64_t texel_visits=0,depth_writes=0;
};
struct BuildResult {Status status=Status::invalid;Stats stats{};};
struct Visibility {bool inside=false;double lit_fraction=1.0;};
struct Settings {
    unsigned side=512;
    std::uint64_t visit_limit=max_texel_visits;
};
struct Filter {
    unsigned radius=1; // 0,1,2 => 1x1,3x3,5x5 PCF
    double bias_world=.02;
};

inline double edge(Sample a,Sample b,double x,double y) noexcept {
    return (b.x-a.x)*(y-a.y)-(b.y-a.y)*(x-a.x);
}
class DepthMap {
public:
    bool ready() const noexcept {return side_!=0&&!depth_.empty();}
    unsigned side() const noexcept {return side_;}
    std::span<const float> depths() const noexcept {return depth_;}
    const Stats& stats() const noexcept {return stats_;}

    // Rebuild transactionally: a failed input, resource cap or allocation
    // must not expose a partially filled map or discard the previous one.
    BuildResult rebuild(const Volume& volume,std::span<const Triangle> casters,
                        Settings settings={}) {
        DepthMap next;
        const auto side=settings.side;
        if(side<min_side||side>max_side||(side&(side-1u))!=0||
           casters.size()>max_triangles||!settings.visit_limit||
           settings.visit_limit>max_texel_visits||!next.frame_.configure(volume))
            return {};
        try {
            next.side_=side;
            next.depth_.assign(static_cast<std::size_t>(side)*side,1.f);
            for(const auto& tri:casters) {
                ++next.stats_.triangles;
                std::array<Sample,3> projected{};
                for(unsigned i=0;i<3u;++i)
                    if(!next.frame_.project(tri[i],side,projected[i]))
                        return {Status::invalid,next.stats_};
                const auto status=next.raster(projected,settings.visit_limit);
                if(status!=Status::ok) return {status,next.stats_};
            }
        } catch(const std::bad_alloc&) {
            return {Status::allocation_failure,next.stats_};
        }
        const auto result=BuildResult{Status::ok,next.stats_};
        *this=std::move(next);
        return result;
    }

    // Orthographic texel-center rasterization has a matching receiver
    // lookup. Out-of-volume samples or filter taps are treated as lit.
    // The returned value is a visibility fraction, never a color or alpha.
    Visibility visibility(Vec3 receiver,Filter filter={}) const noexcept {
        if(!ready()||filter.radius>2u||!std::isfinite(filter.bias_world)||
           filter.bias_world<0||filter.bias_world>frame_.depth_span()) return {};
        Sample p{};
        if(!frame_.project(receiver,side_,p)||p.x<0||p.y<0||p.x>=side_||
           p.y>=side_||p.depth<0||p.depth>1) return {};
        const int x=static_cast<int>(p.x),y=static_cast<int>(p.y);
        const int radius=static_cast<int>(filter.radius);
        const double bias=filter.bias_world/frame_.depth_span()+
                          2.0*std::numeric_limits<float>::epsilon();
        // A complete interior kernel needs one bounds check in total.
        // Leave the border and its outside-is-lit rule on the scalar path.
        if(x>=radius&&y>=radius&&x+radius<static_cast<int>(side_)&&y+radius<static_cast<int>(side_)) {
            const double threshold=p.depth-bias;
            const auto* row=depth_.data()+static_cast<std::size_t>(y-radius)*side_+
                            static_cast<unsigned>(x-radius);
            if(radius==0) return {true,threshold<=row[0]?1.:0.};
            unsigned visible=0;
            const unsigned width=2u*filter.radius+1u;
            for(unsigned dy=0;dy<width;++dy) {
                const auto* tap=row+dy*side_;
                visible+=static_cast<unsigned>(threshold<=tap[0])+static_cast<unsigned>(threshold<=tap[1])+
                         static_cast<unsigned>(threshold<=tap[2]);
                if(width==5u) visible+=static_cast<unsigned>(threshold<=tap[3])+static_cast<unsigned>(threshold<=tap[4]);
            }
            return {true,static_cast<double>(visible)/(width*width)};
        }
        unsigned lit=0,total=0;
        for(int dy=-radius;dy<=radius;++dy) for(int dx=-radius;dx<=radius;++dx) {
            ++total;
            const int xx=x+dx,yy=y+dy;
            if(xx<0||yy<0||xx>=static_cast<int>(side_)||yy>=static_cast<int>(side_)||
               p.depth-bias<=depth_[static_cast<std::size_t>(yy)*side_+static_cast<unsigned>(xx)])
                ++lit;
        }
        return {true,static_cast<double>(lit)/total};
    }
    Visibility visibility_on_plane(Vec3 receiver,Vec3 normal,Filter filter={}) const noexcept {
        if(!ready()||filter.radius>2u||!std::isfinite(filter.bias_world)||
           filter.bias_world<0||filter.bias_world>frame_.depth_span()) return {};
        Sample p{};double sx=0,sy=0;
        if(!frame_.project(receiver,side_,p)||p.x<0||p.y<0||p.x>=side_||
           p.y>=side_||p.depth<0||p.depth>1||
           !frame_.plane_slopes(normal,side_,sx,sy)) return {};
        const int x=static_cast<int>(p.x),y=static_cast<int>(p.y);
        const int radius=static_cast<int>(filter.radius);
        const double bias=filter.bias_world/frame_.depth_span()+2.0*std::numeric_limits<float>::epsilon();
        // Interior 3x3 is the common receiver mask. Reuse the identical
        // horizontal part of each tap, preserving the original sum order.
        if(radius==1&&x>0&&y>0&&x+1<static_cast<int>(side_)&&y+1<static_cast<int>(side_)) {
            const auto term=[&](int xx) {return p.depth+sx*(static_cast<double>(xx)+.5-p.x);};
            const double left=term(x-1),middle=term(x),right=term(x+1);
            const auto tap=[&](double z,float stored) {
                return static_cast<unsigned>(z<0||z>1||z-bias<=stored);
            };
            unsigned visible=0;
            for(int yy=y-1;yy<=y+1;++yy) {
                const auto* row=depth_.data()+static_cast<std::size_t>(yy)*side_+static_cast<unsigned>(x-1);
                const double delta=sy*(static_cast<double>(yy)+.5-p.y);
                visible+=tap(left+delta,row[0])+tap(middle+delta,row[1])+tap(right+delta,row[2]);
            }
            return {true,static_cast<double>(visible)/9.};
        }
        unsigned lit=0,total=0;
        for(int dy=-radius;dy<=radius;++dy) for(int dx=-radius;dx<=radius;++dx) {
            ++total;
            const int xx=x+dx,yy=y+dy;
            const double depth=p.depth+sx*(static_cast<double>(xx)+.5-p.x)+
                sy*(static_cast<double>(yy)+.5-p.y);
            if(xx<0||yy<0||xx>=static_cast<int>(side_)||yy>=static_cast<int>(side_)||
               depth<0||depth>1||depth-bias<=depth_[static_cast<std::size_t>(yy)*side_+static_cast<unsigned>(xx)])
                ++lit;
        }
        return {true,static_cast<double>(lit)/total};
    }
private:
    Status raster(std::array<Sample,3> v,std::uint64_t limit) {
        const double far_edge=static_cast<double>(side_)-1.0;
        const double min_depth=std::min({v[0].depth,v[1].depth,v[2].depth});
        const double max_depth=std::max({v[0].depth,v[1].depth,v[2].depth});
        if(max_depth<0||min_depth>1) {++stats_.outside;return Status::ok;}
        double area=edge(v[0],v[1],v[2].x,v[2].y);
        if(!std::isfinite(area)) return Status::invalid;
        if(std::abs(area)<=1.0e-10) {++stats_.degenerate;return Status::ok;}
        if(area<0) {std::swap(v[1],v[2]);area=-area;}
        // Clamp in floating point BEFORE any integral conversion. The
        // projected triangle may be partly or completely outside the map.
        const double l=std::max(0.0,std::ceil(std::min({v[0].x,v[1].x,v[2].x})-.5));
        const double r=std::min(far_edge,std::floor(std::max({v[0].x,v[1].x,v[2].x})-.5));
        const double t=std::max(0.0,std::ceil(std::min({v[0].y,v[1].y,v[2].y})-.5));
        const double b=std::min(far_edge,std::floor(std::max({v[0].y,v[1].y,v[2].y})-.5));
        if(l>r||t>b) {++stats_.outside;return Status::ok;}
        const auto x0=static_cast<unsigned>(l),x1=static_cast<unsigned>(r);
        const auto y0=static_cast<unsigned>(t),y1=static_cast<unsigned>(b);
        const auto visits=static_cast<std::uint64_t>(x1-x0+1u)*(y1-y0+1u);
        if(visits>limit-stats_.texel_visits) return Status::work_limit;
        stats_.texel_visits+=visits;++stats_.rasterized;
        // Two-sided opaque triangle caster reference. The small tolerance
        // covers shared edges; minimum depth makes their overlap harmless.
        const double epsilon=area*1.0e-12;
        // Clip wide rows conservatively. Edge is monotone in X. Only
        // discard a span if its innermost sample fails the exact original
        // test. A rounded intersection can therefore only cost extra work.
        // Narrow boxes use the original loop. Charge both paths in full.
        const auto row=[&](unsigned y,unsigned first,unsigned end) {
            for(unsigned x=first;x<end;++x) {
                const double px=static_cast<double>(x)+.5,py=static_cast<double>(y)+.5;
                const double a=edge(v[1],v[2],px,py),bary_b=edge(v[2],v[0],px,py),
                             c=edge(v[0],v[1],px,py);
                if(a<-epsilon||bary_b<-epsilon||c<-epsilon) continue;
                const double depth=(a*v[0].depth+bary_b*v[1].depth+c*v[2].depth)/area;
                // Equivalent to near/far clipping at each orthographic sample.
                if(!(depth>=0.0&&depth<=1.0)) continue;
                auto& target=depth_[static_cast<std::size_t>(y)*side_+x];
                const auto stored=static_cast<float>(depth);
                if(stored<target) {target=stored;++stats_.depth_writes;}
            }
        };
        if(x1-x0<31u) {
            for(unsigned y=y0;y<=y1;++y) row(y,x0,x1+1u);
        } else {
            for(unsigned y=y0;y<=y1;++y) {
                unsigned first=x0,end=x1+1u;
                const double py=static_cast<double>(y)+.5;
                const auto clip=[&](Sample from,Sample to) {
                    const double dy=to.y-from.y;
                    if(dy==0.||first>=end) return;
                    const double crossing=from.x-.5+((to.x-from.x)*(py-from.y)+epsilon)/dy;
                    if(dy>0.&&crossing<static_cast<double>(end-1u)) {
                        const auto cut=crossing<first?first:static_cast<unsigned>(crossing)+1u;
                        if(edge(from,to,cut+.5,py)<-epsilon) end=cut;
                    } else if(dy<0.&&crossing>first) {
                        const auto cut=crossing>=end?end:static_cast<unsigned>(std::ceil(crossing));
                        if(edge(from,to,cut-.5,py)<-epsilon) first=cut;
                    }
                };
                clip(v[0],v[1]);clip(v[1],v[2]);clip(v[2],v[0]);
                row(y,first,end);
            }
        }
        return Status::ok;
    }
    LightFrame frame_;
    unsigned side_=0;
    std::vector<float> depth_;
    Stats stats_{};
};

} // namespace fw031::shadow_lab
