#include "fw_career_rules.h"
#include "fw_rank_layout.h"
#include "fw_reach.h"
#include <limits>
#include "test_medal_progression.h"
#include <cstdio>
using namespace fw031;
int main() {
    if(!test_extended_medals()) return 36;
    // Catalog from the pinned 0.3.2 release, including both Chaincannon
    // variants and all verified ranged equipment of the player roster.
    constexpr int catalog[]={156,157,158,159,160,161,165,166,167,168,170,171,172,173,
                             176,177,178,179,185,188,189,190,191,192,197,198,199,200};
    for(int id=-1;id<=220;++id) {
        bool expected=false;
        for(int item:catalog) if(id==item) expected=true;
        const float reach100=reach::extend(100.f,id,true);
        if(reach::ranged(id)!=expected||reach100!=(expected?(id==156||id==157?130.f:125.f):100.f)) return 60;
        if(reach::extend(100.f,id,false)!=100.f||reach::extend(-1.f,id,true)!=-1.f||
           reach::extend(0.f,id,true)!=0.f) return 61;
        float sight=105.f;
        {
            reach::QueryRadius query(sight,reach100);
            if(sight!=(expected?reach100:105.f)) return 62;
            { reach::QueryRadius inner(sight,250.f); if(sight!=250.f) return 63; }
            if(sight!=(expected?reach100:105.f)) return 64;
        }
        if(sight!=105.f) return 65;
    }
    // Exercise the runtime conversion with the same memory load used for
    // an equipment record. MSVC otherwise folds even the out-of-range cast
    // on the guarded branch while compiling the constant boundary case.
    const volatile float extreme_input=(std::numeric_limits<float>::max)();
    const float max_float=extreme_input;
    if(reach::extend(max_float,156,true)!=max_float||reach::extend(max_float,190,true)!=max_float||
       reach::extend(max_float*0.5f,190,true)<=max_float*0.5f||reach::contact(0.f,140.f)!=0.f||
       reach::contact(25.f,std::numeric_limits<float>::infinity())!=25.f) return 66;
    std::puts("FW reach: 28 catalog entries, noncombat exclusions, overflow and nested grid restoration passed");
    Rules r;
    r.enabled=true;
    if(!r.valid()) return 1;
    if(grade(r,0,150)!=1||grade(r,3,5500)!=9||grade(r,8,20000)!=14||grade(r,0,99999)!=1) return 2;
    std::array<Level,50> original{};
    for(std::size_t i=0;i<50;++i) original[i]={static_cast<int>(i)+1,static_cast<int>(i)*100,12,0};
    auto t=levels(r,original);
    if(!monotonic(t)||t[6].xp!=450||t[44].xp!=20000) return 3;
    auto w=settle(r,0,{"C1M2",8,1,8,true});
    if(awards(w)!=(1u|32u|128u|512u)||planet_wins(w)!=1) return 4;
    w=settle(r,w,{"C1M3",25,2,4,false});
    w=settle(r,w,{"C3M4",50,3,25,false});
    if(!(awards(w)&64u)||!(awards(w)&8u)||(awards(w)&256u)) return 5;
    if(settle(r,w,{"C1M1A",1000,20,1000,true})!=w||settle(r,123,{"C1M2",0,1,0,false})!=123) return 6;
    auto b=bonus(r,0,0,pack(1023,7));
    if(b[3]!=40||b[1]!=30||b[2]!=30) return 7;
    if(r.mission_xp!=1000) return 9;
    const unsigned mask=native_mask({1,1,1,1,1,1,1,1});
    if(mask!=255u || native_mask({0,2,1,0,0,0,0,0})!=4u) return 10;
    const auto all=bonus(r,0,0,pack(1023,7),mask);
    if(all!=Stats{15,40,40,60,10,10,0} || armour_points(r,mask)!=10) return 11;
    const auto one=bonus(r,0,0,0,1u<<3);
    if(one!=Stats{5,5,0,0,0,0,0} || armour_points(r,1u<<3)!=0) return 12;
    if(bonus(r,0,0,0,1u<<3)!=one) return 13;
    for(unsigned bits=0;bits<256u;++bits) {
        const unsigned padded=bits|0xffffff00u;
        if(bonus(r,0,0,0,padded)!=bonus(r,0,0,0,bits)||
           armour_points(r,padded)!=armour_points(r,bits)) return 37;
    }
    for(std::size_t i=1;i<r.rank_bonus.size();++i) {
        const auto& g=grade_defaults[i];
        if(grade(r,g.family,g.xp)!=static_cast<int>(i)) return 15;
        const auto current=bonus(r,g.family,g.xp,0);
        for(std::size_t k=0;k<current.size();++k) {
            if(current[k]<=r.rank_bonus[i-1][k]) return 16;
        }
        if(armour_points(r,0,g.family,g.xp)!=static_cast<int>(i)*2) return 17;
    }
    if(bonus(r,8,20000,0)!=Stats{70,70,56,98,42,70,56}) return 18;
    if(bonus(r,0,0,0)!=Stats{}||armour_points(r,0,0,0)!=0) return 19;
    if(armour_points(r,255u,8,20000)!=38) return 20;
    for(std::size_t i=0;i<r.fire_range.size();++i) {
        const auto& g=grade_defaults[i];
        if(r.fire_range[i]!=3*static_cast<int>(i)) return 21;
        const float d=engagement_range(r,g.family,g.xp,60.f,true);
        const float expected=60.f*(1.f+0.03f*static_cast<float>(i));
        if(d<expected-0.001f||d>expected+0.001f) return 22;
        if(engagement_range(r,g.family,g.xp,60.f,false)!=60.f) return 23;
    }
    if(engagement_range(r,8,20000,-1.f,true)!=-1.f||engagement_range(r,8,20000,0.f,true)!=0.f) return 24;
    if(engagement_range(r,0,999999,60.f,true)>61.81f) return 25;
    if(infantry_weapon_type(26)||infantry_weapon_type(80)||infantry_weapon_type(195)||!infantry_weapon_type(167)) return 26;
    r.enabled=false;
    if(engagement_range(r,8,20000,60.f,true)!=60.f) return 27;
    if(bonus(r,0,0,0,255u)!=Stats{}||armour_points(r,255u)!=0) return 14;
    if(bonus(r,8,20000,w)!=Stats{}||settle(r,w,{"C1M2",100,10,100,true})!=w) return 8;
    // Keep every supported badge fully inside small and large portrait slots,
    // while source density follows physical scale independently of the layout.
    if(rank_size_for_portrait(10,32,32)!=10 || rank_size_for_portrait(12,32,32)!=12 ||
       rank_size_for_portrait(12,28,28)!=10 || rank_size_for_portrait(12,26,32)!=0 ||
       rank_tile(15).size!=0) return 28;
    for(int width=1;width<=96;++width) for(int height=1;height<=96;++height) {
        const int size=rank_size_for_portrait(12,width,height);
        if(!size) continue;
        const auto corner=rank_top_right(7.f,11.f,width,size);
        const float side=static_cast<float>(size);
        if(corner.x<9.f || corner.y<13.f || corner.x+side>5.f+static_cast<float>(width) ||
           corner.y+side>9.f+static_cast<float>(height) || rank_tile(size).size!=size ||
           size*100>38*(width<height?width:height)) return 29;
    }
    for(std::size_t i=0;i<rank_tiles.size();++i) {
        const auto& a=rank_tiles[i];
        if(a.x<0||a.y<0||a.x+a.size>rank_atlas_size||a.y+a.size>rank_atlas_size) return 30;
        for(std::size_t j=i+1;j<rank_tiles.size();++j) {
            const auto& other=rank_tiles[j];
            if(a.x<other.x+other.size && other.x<a.x+a.size &&
               a.y<other.y+other.size && other.y<a.y+a.size) return 31;
        }
    }
    if(rank_sample_tile(10,150).size!=15||rank_sample_tile(10,200).size!=20||
       rank_sample_tile(12,150).size!=18||rank_sample_tile(24,200).size!=48||
       rank_sample_tile(15,150).size!=0) return 32;
    for(int percent=100;percent<=200;++percent) for(const auto& logical:rank_tiles) {
        const auto tile=rank_sample_tile(logical.size,percent);
        if(tile.size*100<logical.size*percent||tile.size*100>=logical.size*percent+100)
            return 33;
        if(tile.x<8||tile.y<8||tile.x+tile.size+8>rank_atlas_size||
           tile.y+tile.size+8>rank_atlas_size) return 34;
    }
    for(int size=10;size<=48;++size) {
        const auto tile=rank_physical_tile(size);
        for(int other=size+1;other<=48;++other) {
            const auto next=rank_physical_tile(other);
            if(tile.x-4<next.x+next.size+4&&next.x-4<tile.x+tile.size+4&&
               tile.y-4<next.y+next.size+4&&next.y-4<tile.y+tile.size+4) return 35;
        }
    }
    std::puts("FW career rules: PASS");
    return 0;
}

