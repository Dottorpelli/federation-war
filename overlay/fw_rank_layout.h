#pragma once
#include <array>
#include <cstdint>

namespace fw031 {
// Stack-owned by one mission portrait strip, never retained across frames.
// Grades can share the path lookup, but every draw checks surface readiness.
struct RankStrip {
    void* display=nullptr;
    std::array<std::uint32_t,15> ids{};
    std::array<bool,15> resolved{};
    template<class Ready,class Resolve>
    bool texture(void* current,std::size_t grade_index,std::uint32_t& id,Ready ready,Resolve resolve) {
        if(!current||grade_index>=ids.size()) return false;
        if(display!=current) {display=current;resolved.fill(false);}
        if(resolved[grade_index]&&ready(current,ids[grade_index])) {id=ids[grade_index];return true;}
        resolved[grade_index]=resolve(id);
        if(resolved[grade_index]) ids[grade_index]=id;
        return resolved[grade_index];
    }
};
// Match build-rank-art.py. Logical badge dimensions preserve the accepted
// portrait proportions; its source cell follows the physical HUD pixel size.
constexpr int rank_atlas_size=512;
constexpr int rank_max_density_percent=600;
struct RankTile { int size,x,y; };
// Reuse the empty lower atlas region for larger prefiltered source cells.
// Keep the accepted 10..48px cells and all logical badge dimensions intact.
inline constexpr std::array<RankTile,4> rank_large_tiles{{
    {64,440,328},{96,328,328},{128,184,328},{160,8,328}
}};
constexpr RankTile rank_physical_tile(int pixels) {
    for(const auto& tile:rank_large_tiles) if(tile.size==pixels) return tile;
    if(pixels<10||pixels>48) return {0,0,0};
    const int index=pixels-10;
    // At least eight empty pixels isolate every cell from its neighbours.
    return {pixels,(index%8)*64+(64-pixels)/2,(index/8)*64+(64-pixels)/2};
}
inline constexpr std::array<RankTile,6> rank_tiles{{
    rank_physical_tile(10),rank_physical_tile(12),rank_physical_tile(16),
    rank_physical_tile(18),rank_physical_tile(20),rank_physical_tile(24)
}};
constexpr RankTile rank_tile(int size) {
    for(const auto& t:rank_tiles) if(t.size==size) return t;
    return {0,0,0};
}
constexpr RankTile rank_sample_tile(int logical_size,int scale_percent) {
    if(rank_tile(logical_size).size==0) return {0,0,0};
    const int percent=scale_percent<100?100:
        scale_percent>rank_max_density_percent?rank_max_density_percent:scale_percent;
    const int pixels=(logical_size*percent+99)/100;
    if(pixels<=48) return rank_physical_tile(pixels);
    for(const auto& tile:rank_large_tiles) if(tile.size>=pixels) return tile;
    return {0,0,0};
}
constexpr int rank_size_for_portrait(int preferred,int width,int height) {
    if(preferred<=0 || width<14 || height<14) return 0;
    const int shorter=width<height?width:height;
    const int room=shorter-4;
    // Measure both axes in the same native UI coordinates. Scaling the whole
    // HUD therefore preserves the badge/portrait proportion and two-pixel inset.
    const int fraction=static_cast<int>(static_cast<long long>(shorter)*38/100);
    int size=0;
    for(const auto& t:rank_tiles)
        if(t.size<=preferred && t.size<=room && t.size<=fraction) size=t.size;
    // An unusually small portrait uses the existing native-picture fallback;
    // the caller still draws its rank when no custom tile fits these limits.
    return size;
}
struct RankPosition { float x,y; };
constexpr RankPosition rank_top_right(float left,float top,int width,int size) {
    return {left+static_cast<float>(width-size-2),top+2.f};
}
}
