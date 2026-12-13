#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <vector>

// Original Federation War service bars. No bitmaps or game resources.
// Paint the cloth, cut metal and page controls directly at the requested
// pixel density. The atlas never magnifies a small, pre-rasterised icon.
namespace fw031::service::art {
using Pixels=std::vector<std::uint8_t>;
namespace detail {
struct Color { double r,g,b; };
constexpr Color operator*(Color a,double k) noexcept {return {a.r*k,a.g*k,a.b*k};}
constexpr Color operator+(Color a,Color b) noexcept {return {a.r+b.r,a.g+b.g,a.b+b.b};}
constexpr Color blend(Color a,Color b,double t) noexcept {return a*(1.-t)+b*t;}
inline void put(std::uint8_t* dst,Color c,double alpha=255.) noexcept {
    const auto byte=[](double v) {return static_cast<std::uint8_t>(std::clamp(v+.5,0.,255.));};
    dst[0]=byte(c.r);dst[1]=byte(c.g);dst[2]=byte(c.b);dst[3]=byte(alpha);
}

// Widths are cumulative stops in sixtieths of the full length, mirrored
// about the centre. Half-unit pinstripes stay visible even at 30 by 8.
struct Band {int stop; Color dye;};
struct Pattern {Color field; Band bands[6];};
constexpr Color scarlet{204,31,43},wine{139,20,47},gold{250,184,39},ivory{245,239,210},
    navy{21,40,78},azure{33,87,166},sky{92,176,213},black{22,26,34},
    pine{23,97,67},olive{100,115,55},teal{15,114,124},sand{207,168,103},
    purple{91,43,122},rust{213,82,29},pearl{197,210,220};
inline constexpr Pattern patterns[]={
    // Bughouse I and the remaining four original FW citations, in save order.
    {ivory,  {{3,navy},{5,ivory},{10,teal},{13,ivory},{15,gold},{28,teal}}},
    {navy,   {{2,gold},{12,wine},{14,gold},{17,ivory}}},
    {scarlet,{{3,black},{5,gold},{7,scarlet},{9,gold},{14,black}}},
    {purple, {{3,ivory},{6,navy},{8,ivory},{25,purple},{27,pearl}}},
    {navy,   {{2,scarlet},{5,gold},{9,navy},{11,ivory},{14,scarlet}}},
    // Campaign I, C1M3 through C1M7
    {gold,   {{4,pine},{6,ivory},{15,scarlet},{17,navy},{21,ivory}}},
    {olive,  {{2,black},{8,sand},{10,black},{24,olive},{26,ivory},{28,scarlet}}},
    {azure,  {{3,azure},{6,gold},{16,azure},{18,gold},{26,ivory}}},
    {scarlet,{{3,ivory},{8,navy},{10,ivory},{12,navy},{14,ivory}}},
    {black,  {{2,gold},{8,rust},{11,black},{14,rust},{22,navy},{24,gold}}},
    // Campaign II
    {sky,    {{3,navy},{5,ivory},{8,navy},{21,sky},{23,ivory},{27,navy}}},
    {sand,   {{5,wine},{7,gold},{9,wine},{11,gold},{16,pine}}},
    {azure,  {{3,ivory},{9,scarlet},{11,ivory},{25,azure},{27,sky}}},
    {pine,   {{2,black},{6,gold},{9,black},{24,pine},{26,gold}}},
    {scarlet,{{5,navy},{7,ivory},{14,teal},{16,ivory},{18,navy}}},
    {navy,   {{5,sand},{8,scarlet},{11,navy},{14,scarlet},{17,sand}}},
    {wine,   {{3,ivory},{6,purple},{9,ivory},{11,gold},{21,wine},{24,gold}}},
    // Campaign III
    {olive,  {{3,ivory},{5,olive},{7,ivory},{10,scarlet},{13,gold}}},
    {gold,   {{3,navy},{11,sky},{14,navy},{17,ivory},{25,gold},{28,navy}}},
    {wine,   {{6,black},{9,scarlet},{11,ivory},{21,wine},{24,scarlet}}},
    {pearl,  {{3,teal},{6,navy},{15,teal},{17,black},{19,ivory}}},
    {pine,   {{2,gold},{7,navy},{9,gold},{14,scarlet},{16,ivory}}},
    {rust,   {{4,olive},{7,sand},{14,black},{18,sand},{24,rust},{26,black}}},
    {azure,  {{2,ivory},{6,azure},{10,gold},{12,scarlet},{16,gold},{23,navy}}},
    // Pilot operations and ENDGAME
    {teal,   {{4,navy},{7,sky},{9,navy},{12,gold},{23,teal},{26,ivory}}},
    {scarlet,{{4,teal},{8,ivory},{10,teal},{20,scarlet},{23,black},{26,ivory}}},
    {purple, {{3,gold},{5,black},{9,teal},{13,ivory},{22,purple},{24,gold}}},
    {gold,   {{4,black},{6,gold},{13,wine},{16,scarlet},{20,ivory},{25,navy}}},
    // Completed campaigns carry a single large gilt star.
    {scarlet,{{2,gold},{7,navy},{9,ivory},{12,gold},{15,navy}}},
    {azure,  {{3,ivory},{7,sky},{9,navy},{13,scarlet},{15,ivory}}},
    {pine,   {{2,black},{6,gold},{10,scarlet},{12,gold},{14,black}}},
    {navy,   {{3,teal},{6,ivory},{9,teal},{12,gold},{15,sky}}},
    // Assault, Heavy, Marksman, Pioneer, Recon, Leader, Engineer and Medic.
    {wine,   {{3,navy},{6,scarlet},{8,ivory},{10,scarlet},{13,gold}}},
    {black,  {{4,scarlet},{6,gold},{9,black},{13,scarlet}}},
    {pine,   {{2,ivory},{5,black},{8,olive},{10,ivory},{13,black}}},
    {olive,  {{3,black},{7,rust},{10,sand},{13,black}}},
    {teal,   {{3,sky},{6,navy},{8,ivory},{12,navy}}},
    {purple, {{3,gold},{5,navy},{8,gold},{12,navy},{14,ivory}}},
    {navy,   {{2,black},{7,rust},{9,ivory},{12,rust},{14,black}}},
    {wine,   {{3,ivory},{6,scarlet},{10,ivory},{13,scarlet}}}
};
static_assert(std::size(patterns)==32+8);

inline Color dye(const Pattern& bar,int x) noexcept {
    for(const auto& band:bar.bands) if(x<band.stop) return band.dye;
    return bar.field;
}

inline void cloth(Pixels& image,const Pattern& bar,int width,int height) noexcept {
    // Integrate the stripes over each pixel, then light a slightly convex
    // surface. Only resolved threads are drawn, to avoid aliasing at 1x.
    const double scale=height/8.;
    for(int x=0;x<width;++x) {
        const int edge=(std::min)(x,width-1-x);
        const Color base=blend(dye(bar,60*(4*edge+1)/(4*width)),
                             dye(bar,60*(4*edge+3)/(4*width)),.5);
        const double thread=scale<2. ? 0. : (.052*std::cos(2.40*x)+.024*std::cos(2.87*x));
        for(int y=0;y<height;++y) {
            const double v=(y+.5)/height;
            const double roll=1.09-.13*v-.16*(2.*v-1.)*(2.*v-1.);
            const double glint=std::exp(-310.*(v-.11)*(v-.11));
            const double grain=scale<2. ? 0. : .024*std::cos(2.7*y+.45*x);
            const double seam=edge==0 ? .79:1.;
            const double shade=(y==height-1 ? .52 : y==0 ? .76:1.)*seam;
            const Color lit=base*(roll+thread+grain)+Color{31,29,26}*glint;
            auto* dst=image.data()+4*(y*width+x);
            const bool corner=edge==0&&(y==0||y==height-1);
            put(dst,lit*shade,corner?150.:255.);
        }
    }
}

struct Point {double x,y;};
constexpr double cross(Point a,Point b) noexcept {return a.x*b.y-a.y*b.x;}
// The right half of the five-point pin. Adjacent triangular facets have
// different light levels; the left half mirrors the shape, not the light.
constexpr Point outline[]={{0.,-1.},{.238,-.327},{.951,-.309},{.385,.125},{.588,.809},{0.,.405}};
constexpr double facets[2][5]={{1.,.55,.14,.67,.22},{.34,.9,.28,.8,.44}};
constexpr Color metals[][3]={
    {{97,43,16},{213,127,59},{255,224,164}},
    {{72,84,100},{183,199,217},{255,255,255}},
    {{128,68,10},{248,184,50},{255,248,184}}
};
inline Color pin_sample(Color cloth_colour,double dx,double dy,int metal) noexcept {
    const Point p{std::abs(dx),dy};
    for(int i=0;i<5;++i) {
        const Point a=outline[i],b=outline[i+1];
        const double u=cross(p,b),v=cross(a,p);
        if(u<0.||v<0.) continue;
        const double depth=(u+v)/cross(a,b);
        if(depth>1.3) break;
        if(depth>1.) return cloth_colour*(.34+2.2*(depth-1.));
        const double f=facets[dx>0. ? 1 : 0][i];
        const auto& ramp=metals[metal];
        const Color finish=f<.5?blend(ramp[0],ramp[1],2.*f):blend(ramp[1],ramp[2],2.*f-1.);
        if(depth>.89) return dy<0.?ramp[2]:ramp[0];
        return blend(finish,ramp[2],.42*(1.-depth));
    }
    return cloth_colour;
}

// Integrate only the small device footprint, not the entire atlas.
inline void pin(Pixels& image,int width,int height,double cx,double radius,int metal) noexcept {
    const double cy=height*.5+radius*.0955;
    const int first=(std::max)(0,static_cast<int>(cx-1.3*radius));
    for(int y=0;y<height;++y) for(int x=first;x<width&&x<cx+1.3*radius;++x) {
        auto* pixel=image.data()+4*(y*width+x);
        const Color base{double(pixel[0]),double(pixel[1]),double(pixel[2])};
        Color sum{};
        for(int j=0;j<4;++j) for(int k=0;k<4;++k)
            sum=sum+pin_sample(base,(x+(k+.5)/4.-cx)/radius,(y+(j+.5)/4.-cy)/radius,metal);
        put(pixel,sum*(1./16.));
    }
}

inline void chevron(Pixels& image,bool next,int width,int height) noexcept {
    // One mirrored, round-ended stroke. No frame or opaque button plate.
    for(int y=0;y<height;++y) for(int x=0;x<width;++x) {
        const double dx=(next?x+.5:width-x-.5)/height-.48;
        const double dy=std::abs((y+.5)/height-.5)-.26;
        const double t=std::clamp((dx*.24-dy*.26)/(.24*.24+.26*.26),0.,1.);
        const double u=dx-.24*t,v=dy+.26*t;
        const double dist=std::sqrt(u*u+v*v);
        const double coverage=std::clamp((.078-dist)*height+.5,0.,1.);
        const Color ink=blend(Color{247,240,201},Color{161,182,202},(y+.5)/height);
        if(coverage>0.) put(image.data()+4*(y*width+x),ink,coverage*255.);
    }
}
} // namespace detail

inline Pixels pixels(int id,int width,int height) {
    if(id<0||id>=58||width<1||width>120||height<1||height>40) return {};
    Pixels image(static_cast<std::size_t>(width*height)*4u,0);
    if(id>=56) {
        detail::chevron(image,id==57,width,height);
        return image;
    }
    const int pattern=id<32?id:32+(id-32)/3;
    detail::cloth(image,detail::patterns[pattern],width,height);
    if(id>=28&&id<32) detail::pin(image,width,height,.5*width,.43*height,2);
    if(id>=32) {
        const int tier=1+(id-32)%3;
        for(int i=0;i<tier;++i) {
            const double x=width*.5+(i-.5*(tier-1))*.79*height;
            detail::pin(image,width,height,x,.338*height,tier-1);
        }
    }
    return image;
}
} // namespace fw031::service::art
