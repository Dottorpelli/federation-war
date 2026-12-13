// Rank source density and geometry contracts. These portable rules exercise
// the same selectors used by load_rank_picture; they are not a gameplay test.
#include "fw_rank_layout.h"
#include <array>
#include <climits>
#include <cmath>
#include <cstdio>

namespace {
int checks=0,failures=0;
void check(bool value,int line) {
    ++checks;
    if(!value) {
        ++failures;
        std::fprintf(stderr,"HD rank density check failed at line %d\n",line);
    }
}
#define CHECK(value) check((value),__LINE__)
using fw031::RankTile;

bool overlap_with_gutters(const RankTile& a,const RankTile& b) {
    return a.x-8<b.x+b.size+8&&b.x-8<a.x+a.size+8&&
           a.y-8<b.y+b.size+8&&b.y-8<a.y+a.size+8;
}

void atlas_bounds_and_gutters() {
    std::array<RankTile,43> tiles{};
    std::size_t next=0;
    for(int pixels=10;pixels<=48;++pixels) tiles[next++]=fw031::rank_physical_tile(pixels);
    for(const auto& tile:fw031::rank_large_tiles) tiles[next++]=tile;
    CHECK(next==tiles.size());
    CHECK(fw031::rank_atlas_size==512); // New density keeps the native allocation size.
    for(std::size_t i=0;i<tiles.size();++i) {
        const auto& a=tiles[i];
        CHECK(a.size>=10&&a.x>=8&&a.y>=8);
        CHECK(a.x+a.size+8<=fw031::rank_atlas_size&&a.y+a.size+8<=fw031::rank_atlas_size);
        for(std::size_t j=i+1;j<tiles.size();++j) CHECK(!overlap_with_gutters(a,tiles[j]));
    }
    for(int pixels:{-1,0,9,49,63,65,95,97,127,129,159,161,INT_MAX})
        CHECK(fw031::rank_physical_tile(pixels).size==0);
}

void physical_source_selection() {
    CHECK(fw031::rank_sample_tile(10,150).size==15);
    CHECK(fw031::rank_sample_tile(12,200).size==24);
    // A 4K 16:9 screen fits the classic 4:3 menu at 2880x2160: 450%.
    CHECK(fw031::rank_sample_tile(12,450).size==64);
    CHECK(fw031::rank_sample_tile(16,450).size==96);
    CHECK(fw031::rank_sample_tile(24,450).size==128);
    CHECK(fw031::rank_sample_tile(24,600).size==160);
    CHECK(fw031::rank_sample_tile(12,INT_MIN).size==12);
    CHECK(fw031::rank_sample_tile(24,INT_MAX).size==160);
    for(int size:{-1,0,9,11,13,15,23,25,48,64,INT_MAX})
        CHECK(fw031::rank_sample_tile(size,450).size==0);

    for(const auto& logical:fw031::rank_tiles) for(int percent=100;percent<=600;++percent) {
        const auto source=fw031::rank_sample_tile(logical.size,percent);
        const double physical=static_cast<double>(logical.size)*percent/100.0;
        const int covered=static_cast<int>(std::ceil(physical));
        CHECK(source.size>=covered);
        CHECK(source.size<=160);
        if(covered<=48) CHECK(source.size==covered);
        else {
            // Choose the least dense sufficient large cell, rather than a
            // smaller cell that would need another enlargement at presentation.
            for(const auto& candidate:fw031::rank_large_tiles)
                if(candidate.size<source.size) CHECK(candidate.size<covered);
        }
        // D3D's minus-half-pixel alignment samples these source intervals at
        // output pixel centres. LINEAR's first/last two-texel footprint stays in
        // this selected cell because its source density is never undersized.
        const double first=static_cast<double>(source.size)/(2.0*covered)-0.5;
        const double last=static_cast<double>(source.size)*(covered-0.5)/covered-0.5;
        CHECK(first>=0.0&&last<=static_cast<double>(source.size-1));
        CHECK(source.x+first>=source.x&&source.x+last<=source.x+source.size-1);
        CHECK(source.y+first>=source.y&&source.y+last<=source.y+source.size-1);
    }
}

void logical_geometry_stays_fixed() {
    struct Portrait {int width,height,preferred;};
    constexpr std::array<Portrait,9> cases{{
        {32,32,10},{32,32,12},{28,32,12},{32,28,12},{48,64,16},
        {64,48,16},{96,96,24},{26,32,12},{32,13,12}
    }};
    for(const auto& portrait:cases) {
        const int logical=fw031::rank_size_for_portrait(portrait.preferred,portrait.width,portrait.height);
        if(!logical) {
            CHECK(portrait.width<27||portrait.height<27);
            continue;
        }
        const auto before=fw031::rank_top_right(7.25f,11.5f,portrait.width,logical);
        const auto logical_width=static_cast<float>(logical);
        const auto portrait_width=static_cast<float>(portrait.width);
        for(int percent:{100,125,150,175,200,300,400,450,500,600}) {
            const auto tile=fw031::rank_sample_tile(logical,percent);
            CHECK(tile.size>=logical);
            const auto after=fw031::rank_top_right(7.25f,11.5f,portrait.width,logical);
            CHECK(after.x==before.x&&after.y==before.y);
            CHECK(after.x+logical_width==7.25f+portrait_width-2.f&&after.y==13.5f);
            CHECK(logical<=portrait.preferred&&logical*100<=38*portrait.width&&logical*100<=38*portrait.height);
            // Source pixels are intentionally absent from geometry/inset
            // calculations: all scales retain the accepted portrait ratio.
            const double scale=static_cast<double>(percent)/100.0;
            CHECK(std::abs((7.25+portrait.width-after.x-logical)*scale-2.0*scale)<0.00001);
        }
    }
}
void rank_strip_lifetime() {
    fw031::RankStrip batch;
    int a=1,b=2,calls=0;
    bool lost=false;
    const auto ready=[&](void*,std::uint32_t){return !lost;};
    const auto resolve=[&](std::uint32_t& value){value=static_cast<std::uint32_t>(calls++);return !lost;};
    std::uint32_t id=999;
    for(unsigned i=0;i<28;++i) {
        CHECK(batch.texture(&a,i%4,id,ready,resolve));
        CHECK(id==i%4);
    }
    CHECK(calls==4);
    lost=true;
    CHECK(!batch.texture(&a,0,id,ready,resolve));
    lost=false;
    CHECK(batch.texture(&a,0,id,ready,resolve)&&id==5);
    CHECK(batch.texture(&b,0,id,ready,resolve)&&id==6);
    CHECK(!batch.texture(&b,15,id,ready,resolve));
    fw031::RankStrip next;
    CHECK(next.texture(&b,0,id,ready,resolve)&&id==7);
}
} // namespace

int main() {
    atlas_bounds_and_gutters();
    physical_source_selection();
    logical_geometry_stays_fixed();
    rank_strip_lifetime();
    std::printf("FW HD rank density: %d checks, %d failures (source cells and unchanged logical geometry).\n",checks,failures);
    return failures?1:0;
}
