#include "fw_visual_terrain_rules.h"
#include <bit>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>

namespace hd=fw031::terrain_hd;
static void check(bool result,const char* message) {
    if(!result) { std::cerr<<message<<'\n'; std::exit(1); }
}
static bool same(float a,float b) {
    return std::bit_cast<std::uint32_t>(a)==std::bit_cast<std::uint32_t>(b);
}
// Equivalent mathematical predicate derived from the native x87 routine at
// 0x10013b80: distance^4 * factor^2 < roughness^2 * horizontal_distance^2.
// Test coverage compares the selected point sets, not just a scaling result.
static bool native_detail(float x,float y,float z,float roughness,float factor) {
    const double horizontal=static_cast<double>(x)*x+static_cast<double>(y)*y;
    const double distance=horizontal+static_cast<double>(z)*z;
    return distance*distance*factor*factor < static_cast<double>(roughness)*roughness*horizontal;
}
int main() {
    check(hd::effective_detail_percent(150,true)==225,"Quality preset did not upgrade the preserved terrain default");
    check(hd::effective_detail_percent(150,false)==150,"Quality opt-out changed the preserved terrain default");
    for(int percent=100;percent<=250;++percent) {
        check(hd::effective_detail_percent(percent,false)==percent,"Quality opt-out changed an explicit terrain setting");
        if(percent!=150)
            check(hd::effective_detail_percent(percent,true)==percent,"Quality preset changed a custom terrain setting");
    }
    for(const float value:{0.f,-0.f,-1.f,1.f,0.83f,std::numeric_limits<float>::max(),
            std::numeric_limits<float>::infinity(),-std::numeric_limits<float>::infinity(),
            std::bit_cast<float>(std::uint32_t{0x7fc12345})}) {
        check(same(hd::render_factor(value,false,150),value),"Disabled terrain changed native bits");
        check(same(hd::render_factor(value,true,100),value),"Classic terrain changed native bits");
        if(!(value>0.f)||!std::isfinite(value))
            check(same(hd::render_factor(value,true,150),value),"Invalid native factor changed");
    }
    check(hd::detail_percent(-10)==100 && hd::detail_percent(999)==250,"Terrain policy escaped safe limits");
    for(float native:{0.001f,0.1f,0.83f,1.f,20.f,std::numeric_limits<float>::max()}) {
        const float high=hd::render_factor(native,true,225),maximum=hd::render_factor(native,true,250);
        check(high>0.f && high<native && maximum>0.f && maximum<=high,"Detail factor not monotonic");
        check(std::isfinite(high)&&std::isfinite(maximum),"Detail factor overflowed");
        for(int frame=0;frame<100;++frame)
            check(same(hd::render_factor(native,true,225),high),"Repeated native setup drifted");
    }
    unsigned original_points=0,previous_points=0,enhanced_points=0,maximum_points=0;
    for(int x=1;x<=48;++x) for(int y=0;y<=24;y+=2) for(int z=0;z<=16;z+=4)
        for(int roughness=1;roughness<=16;roughness+=3) {
            const float dx=static_cast<float>(x),dy=static_cast<float>(y),dz=static_cast<float>(z);
            const float r=static_cast<float>(roughness),native=0.83f;
            const bool original=native_detail(dx,dy,dz,r,native);
            const bool previous=native_detail(dx,dy,dz,r,hd::render_factor(native,true,150));
            const bool enhanced=native_detail(dx,dy,dz,r,hd::render_factor(native,true,225));
            const bool maximum=native_detail(dx,dy,dz,r,hd::render_factor(native,true,250));
            check(!original||previous,"Previous policy dropped a native detail point");
            check(!previous||enhanced,"Enhanced terrain dropped a previous detail point");
            check(!enhanced||maximum,"Maximum policy dropped an enhanced detail point");
            original_points+=original?1u:0u;
            previous_points+=previous?1u:0u;
            enhanced_points+=enhanced?1u:0u;
            maximum_points+=maximum?1u:0u;
        }
    check(original_points>0 && previous_points>original_points && enhanced_points>previous_points &&
          maximum_points>enhanced_points,"Terrain detail set did not expand at each quality step");
    std::cout<<"Native terrain detail: Classic bits, finite bounds, stable setup and monotonic grid selection passed ("
        <<original_points<<" -> "<<previous_points<<" -> "<<enhanced_points<<" -> "<<maximum_points
        <<" synthetic detail selections at 100/150/225/250 percent)\n";
}
