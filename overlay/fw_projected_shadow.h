#pragma once
#include "fw_contact_shadow_rules.h"

namespace fw031::contact_shadows {

inline constexpr unsigned maximum_pose_casters=256,maximum_pose_points=128,points_per_node=8;
struct PosePoints {
    std::array<Point,maximum_pose_points> values{};
    unsigned count=0;
    bool push(Point p) noexcept {
        if(count>=values.size()||!finite(p)) return false;
        values[count++]=p;return true;
    }
};
class PoseCapture;
inline PoseCapture*& active_pose() noexcept {
    static thread_local PoseCapture* value=nullptr;
    return value;
}
class PoseCapture {
public:
    PoseCapture(const void* root,PosePoints& output,const Lights& lights,bool enabled) noexcept:
        root_(root),output_(output),lights_(lights),previous_(active_pose()) {
        output_={};active_pose()=enabled?this:nullptr;
    }
    ~PoseCapture() {active_pose()=previous_;}
    PoseCapture(const PoseCapture&)=delete;
    PoseCapture& operator=(const PoseCapture&)=delete;
    static PosePoints* get(const void* root) noexcept {
        auto* current=active_pose();
        if(!current||current->root_!=root||!current->lights_.count||
           current->output_.count>=maximum_pose_points) return nullptr;
        return &current->output_;
    }
private:
    const void* root_;
    PosePoints& output_;
    const Lights& lights_;
    PoseCapture* previous_;
};

// Native row-vector affine convention: translation is m[12..14].
// A checked orthonormal world->view basis permits the inverse using its
// transpose. Reject non-rigid matrices instead of guessing their meaning.
inline bool affine_point(const float* m,Point p,Point& output) noexcept {
    if(!m||!finite(p)) return false;
    const Point q{
        static_cast<float>(static_cast<double>(p.x)*m[0]+static_cast<double>(p.y)*m[4]+static_cast<double>(p.z)*m[8]+m[12]),
        static_cast<float>(static_cast<double>(p.x)*m[1]+static_cast<double>(p.y)*m[5]+static_cast<double>(p.z)*m[9]+m[13]),
        static_cast<float>(static_cast<double>(p.x)*m[2]+static_cast<double>(p.y)*m[6]+static_cast<double>(p.z)*m[10]+m[14])};
    if(!finite(q)) return false;
    output=q;return true;
}
class ViewInverse {
public:
    explicit ViewInverse(const float* m) noexcept {
        if(!m) return;
        for(unsigned i=0;i<16;++i) if(!std::isfinite(m[i])) return;
        if(std::abs(m[3])>.001f||std::abs(m[7])>.001f||
           std::abs(m[11])>.001f||std::abs(m[15]-1.f)>.001f) return;
        for(unsigned i=0;i<3;++i) for(unsigned j=0;j<3;++j) {
            double dot=0;
            for(unsigned k=0;k<3;++k) dot+=static_cast<double>(m[i*4u+k])*m[j*4u+k];
            if(std::abs(dot-(i==j?1.0:0.0))>.001) return;
        }
        for(unsigned i=0;i<3;++i) for(unsigned j=0;j<3;++j) rows_[i][j]=m[i*4u+j];
        translation_={m[12],m[13],m[14]};valid_=true;
    }
    bool valid() const noexcept {return valid_;}
    bool apply(Point view,Point& output) const noexcept {
        if(!valid_||!finite(view)) return false;
        const double x=static_cast<double>(view.x)-translation_.x;
        const double y=static_cast<double>(view.y)-translation_.y;
        const double z=static_cast<double>(view.z)-translation_.z;
        const Point world{static_cast<float>(x*rows_[0][0]+y*rows_[0][1]+z*rows_[0][2]),
                          static_cast<float>(x*rows_[1][0]+y*rows_[1][1]+z*rows_[1][2]),
                          static_cast<float>(x*rows_[2][0]+y*rows_[2][1]+z*rows_[2][2])};
        if(!finite(world)) return false;
        output=world;return true;
    }
private:
    std::array<std::array<float,3>,3> rows_{};
    Point translation_{};
    bool valid_=false;
};

// A bounded, deterministic support sample of each posed draw node.
// No new native traversal or retained pointers. An incomplete/invalid
// node sample contributes nothing; the contact/directional fallback stays.
template<class ReadPoint>
inline bool sample_pose(PosePoints& output,unsigned count,const float* model_view,
                        const ViewInverse& inverse,ReadPoint&& read) {
    if(!count||count>4096u||!inverse.valid()||output.count>=maximum_pose_points) return false;
    const unsigned samples=std::min({count,points_per_node,maximum_pose_points-output.count});
    std::array<Point,points_per_node> staged{};
    for(unsigned i=0;i<samples;++i) {
        const unsigned index=samples==1u?0u:i*(count-1u)/(samples-1u);
        Point view{};
        if(!affine_point(model_view,read(index),view)||!inverse.apply(view,staged[i])) return false;
    }
    for(unsigned i=0;i<samples;++i) output.push(staged[i]);
    return true;
}

struct XY {double x=0,y=0;};
inline double cross2(XY a,XY b,XY c) noexcept {
    return (b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x);
}
inline bool same_xy(XY a,XY b) noexcept {return a.x==b.x&&a.y==b.y;}

// Convex hull of at most eight sampled support vertices. The exact
// concave silhouette is not reconstructed; support points bound the
// number of native polygon submissions even in a dense swarm.
inline unsigned hull(std::array<XY,8> points,std::array<XY,8>& output,double epsilon) {
    std::sort(points.begin(),points.end(),[](XY a,XY b){return a.x<b.x||(a.x==b.x&&a.y<b.y);});
    const auto end=std::unique(points.begin(),points.end(),same_xy);
    const auto count=static_cast<unsigned>(end-points.begin());
    if(count<3u) return 0;
    std::array<XY,16> work{};
    unsigned k=0;
    for(unsigned i=0;i<count;++i) {
        while(k>=2u&&cross2(work[k-2u],work[k-1u],points[i])<=epsilon) --k;
        work[k++]=points[i];
    }
    const unsigned lower=k+1u;
    for(unsigned i=count-1u;i>0u;--i) {
        const auto p=points[i-1u];
        while(k>=lower&&cross2(work[k-2u],work[k-1u],p)<=epsilon) --k;
        work[k++]=p;
    }
    if(k<4u||k-1u>output.size()) return 0;
    --k;
    std::copy_n(work.begin(),k,output.begin());
    return k;
}

template<class Height>
inline bool project_pose(const Footprint& contact,Point centre,float object_radius,
                         const Grid& grid,const Lights& lights,const PosePoints& pose,
                         Height&& height,Footprint& output) {
    if(!contact.alpha||contact.alpha>255u||pose.count<3u||pose.count>pose.values.size()) return false;
    const float ground=contact.vertices[0].z;
    Projection projection{};
    if(!strongest_projection(lights,centre,ground,object_radius,grid,projection)) return false;
    const auto light=projection.light_position;
    const double radius=object_radius,limit=std::min(4.0*radius,3.0*grid.step);
    constexpr std::array<XY,8> directions{{{1,0},{1,1},{0,1},{-1,1},{-1,0},{-1,-1},{0,-1},{1,-1}}};
    std::array<XY,8> support{};
    std::array<double,8> best{};
    bool initialized=false;
    for(unsigned i=0;i<pose.count;++i) {
        const auto p=pose.values[i];
        if(!finite(p)||std::abs(static_cast<double>(p.z)-ground)>4.0*radius||
           std::hypot(static_cast<double>(p.x)-centre.x,static_cast<double>(p.y)-centre.y)>2.0*radius)
            return false;
        const double z=std::max(static_cast<double>(p.z),static_cast<double>(ground));
        const double vertical=static_cast<double>(light.z)-z;
        if(vertical<=.10*radius) return false;
        const double scale=(static_cast<double>(light.z)-ground)/vertical;
        const XY q{static_cast<double>(light.x)+(static_cast<double>(p.x)-light.x)*scale,
                   static_cast<double>(light.y)+(static_cast<double>(p.y)-light.y)*scale};
        if(!std::isfinite(q.x)||!std::isfinite(q.y)||
           std::hypot(q.x-centre.x,q.y-centre.y)>limit) return false;
        for(unsigned j=0;j<8u;++j) {
            const double score=q.x*directions[j].x+q.y*directions[j].y;
            if(!initialized||score>best[j]) {support[j]=q;best[j]=score;}
        }
        initialized=true;
    }
    std::array<XY,8> boundary{};
    const unsigned n=hull(support,boundary,radius*radius*1e-8);
    if(n<3u) return false;
    XY midpoint{};
    double twice_area=0;
    for(unsigned i=0;i<n;++i) {
        midpoint.x+=boundary[i].x;midpoint.y+=boundary[i].y;
        twice_area+=cross2(boundary[0],boundary[i],boundary[(i+1u)%n]);
    }
    if(twice_area<.05*radius*radius) return false;
    midpoint.x/=n;midpoint.y/=n;
    Footprint next{};
    next.alpha=contact.alpha;next.rim_count=n;
    next.vertices[0]={static_cast<float>(midpoint.x),static_cast<float>(midpoint.y),ground};
    for(unsigned i=0;i<n;++i)
        next.vertices[i+1u]={static_cast<float>(boundary[i].x),static_cast<float>(boundary[i].y),ground};
    for(unsigned i=0;i<=n;++i) {
        auto& p=next.vertices[i];float z=0;
        if(!grid.contains(p.x,p.y)||!height(p.x,p.y,z)||!std::isfinite(z)||
           std::abs(static_cast<double>(z)-ground)>limit) return false;
        p.z=z;
    }
    const auto slope_ok=[](Point a,Point b) {
        const double span=std::hypot(static_cast<double>(a.x)-b.x,static_cast<double>(a.y)-b.y);
        return span>0.0&&std::abs(static_cast<double>(a.z)-b.z)<=span;
    };
    for(unsigned i=1;i<=n;++i) {
        if(!slope_ok(next.vertices[0],next.vertices[i])||
           !slope_ok(next.vertices[i],next.vertices[i==n?1:i+1u])) return false;
    }
    output=next;return true;
}

} // namespace fw031::contact_shadows
