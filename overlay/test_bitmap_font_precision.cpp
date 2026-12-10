#include "fw_bitmap_font_precision.h"
#include "fw_hud_detail_rules.h"
#include <cstdlib>
#include <iostream>

namespace {
namespace fp=fw031::bitmap_font_precision;
namespace core=fp::detail;
namespace hd=fw031::hud_detail;
namespace px=fw031::texture_hd;
int checks=0;
void require(bool condition,const char* message) {
    ++checks;
    if(!condition) { std::cerr<<"Bitmap font precision invariant failed: "<<message<<'\n'; std::exit(1); }
}
core::Mask mask(int width,int height,std::uint8_t alpha=0) {
    core::Mask result;
    result.width=width; result.height=height;
    result.alpha.fill(alpha);
    return result;
}
px::Image image(unsigned width,unsigned height,std::uint32_t color) {
    px::Image result{width,height,px::source_rgba8,{}};
    result.pixels.resize(px::byte_size(width,height,result.format));
    for(unsigned y=0;y<height;++y) for(unsigned x=0;x<width;++x) px::pixel(result,x,y,color);
    return result;
}
bool unchanged(const px::Image& a,const px::Image& b) {
    return a.width==b.width&&a.height==b.height&&a.format==b.format&&a.pixels==b.pixels;
}
bool unchanged(const core::Mask& a,const core::Mask& b) {
    return a.width==b.width&&a.height==b.height&&a.alpha==b.alpha;
}
std::vector<hd::Cell> known_cells() {
    std::vector<hd::Cell> cells;
    for(std::size_t i=0;i<core::base_glyphs;++i) cells.push_back(core::glyphs[i].cell);
    return cells;
}
void coverage_tests() {
    for(int factor:{2,4}) for(std::uint8_t alpha:std::array<std::uint8_t,8>{0u,1u,32u,127u,128u,224u,254u,255u}) {
        const auto source=mask(7,9,alpha);
        core::Mask result;
        require(core::reconstruct(source,factor,result),"Uniform glyph reconstructed at both supported densities");
        require(result.width==7*factor&&result.height==9*factor,"Glyph cell dimensions remain exact");
        require(core::mass(result)==core::mass(source)*static_cast<unsigned>(factor*factor),"Uniform alpha mass preserved exactly");
        require(std::all_of(result.alpha.begin(),result.alpha.begin()+static_cast<std::ptrdiff_t>(core::count(result)),
                            [&](std::uint8_t value) { return value==alpha; }),
                "Uniform transparent, partial and opaque coverage remains uniform");
    }
    for(int factor:{2,4}) for(unsigned seed=0;seed<24u;++seed) {
        auto source=mask(1+static_cast<int>(seed%11u),1+static_cast<int>(seed%10u));
        for(int y=0;y<source.height;++y) for(int x=0;x<source.width;++x)
            source.alpha[core::index(x,y,source.width)]=static_cast<std::uint8_t>(
                (static_cast<unsigned>(x)*37u+static_cast<unsigned>(y)*67u+seed*23u)%256u);
        const auto before=source;
        core::Mask result,repeat;
        require(core::reconstruct(source,factor,result),"Nonuniform synthetic coverage can be calibrated");
        require(core::mass(result)==core::mass(source)*static_cast<unsigned>(factor*factor),
                "Whole-glyph mass remains exact across widths, heights and fractional alpha");
        require(core::reconstruct(source,factor,repeat)&&unchanged(result,repeat),"Reconstruction and rounding are deterministic");
        require(unchanged(source,before),"Source coverage is immutable");
    }
    for(int factor:{2,4}) {
        auto source=mask(7,9);
        for(int y=0;y<source.height;++y) source.alpha[core::index(3,y,source.width)]=255u;
        core::Mask result;
        require(core::reconstruct(source,factor,result),"One-texel stem reconstructed");
        bool monotone=true,isolated=true,symmetric=true;
        for(int y=0;y<result.height;++y) for(int x=0;x<result.width;++x) {
            const auto value=result.alpha[core::index(x,y,result.width)];
            if(x<2*factor||x>=5*factor) isolated=isolated&&value==0u;
            if(x<result.width/2-1)
                monotone=monotone&&value<=result.alpha[core::index(x+1,y,result.width)];
            symmetric=symmetric&&std::abs(static_cast<int>(value)-
                static_cast<int>(result.alpha[core::index(result.width-1-x,y,result.width)]))<=1;
        }
        require(monotone&&isolated,"Stem edges are monotone without distant halo pixels");
        require(symmetric,"Symmetric source stem has symmetric coverage to integer rounding precision");
        require(core::shape(result,128u).islands==1u&&core::shape(result,128u).holes==0u,
                "Stem stays a single connected stroke");
        require(core::mass(result)==255u*9u*static_cast<unsigned>(factor*factor),"Stem weight has not increased");
    }
    auto invalid=mask(12,7),output=mask(3,3,77u);
    const auto prior=output;
    require(!core::reconstruct(invalid,4,output)&&unchanged(output,prior),"Oversized native glyph fails transactionally");
    invalid=mask(7,11);
    require(!core::reconstruct(invalid,4,output)&&unchanged(output,prior),"Oversized native height rejected");
    invalid=mask(0,7);
    require(!core::reconstruct(invalid,4,output)&&unchanged(output,prior),"Empty glyph rejected");
    invalid=mask(7,7);
    require(!core::reconstruct(invalid,3,output)&&unchanged(output,prior),"Unsupported density rejected");
}
void topology_tests() {
    auto ring=mask(16,16);
    for(int y=3;y<13;++y) for(int x=3;x<13;++x)
        if(x==3||x==12||y==3||y==12) ring.alpha[core::index(x,y,16)]=255u;
    const auto measured=core::shape(ring,128u);
    require(measured.islands==1u&&measured.holes==1u,"Topology recognizes a stroke around a counter");
    require(measured.left==3&&measured.top==3&&measured.right==12&&measured.bottom==12,"Ink bounds are measured precisely");
    require(core::preserves_shape(ring,ring,4),"Unchanged contour is accepted");
    auto changed=ring;
    changed.alpha[core::index(3,7,16)]=0u;
    require(!core::preserves_shape(ring,changed,4),"Opened counter retains the previous glyph");
    changed=ring;
    for(int y=4;y<12;++y) for(int x=4;x<12;++x) changed.alpha[core::index(x,y,16)]=255u;
    require(!core::preserves_shape(ring,changed,4),"Filled counter retains the previous glyph");
    changed=ring; changed.alpha[core::index(0,0,16)]=255u;
    require(!core::preserves_shape(ring,changed,4),"New opaque island rejected");
    changed=ring; changed.alpha[core::index(0,0,16)]=1u;
    require(!core::preserves_shape(ring,changed,4),"Even a new faint disconnected fringe is rejected");
    changed=ring; changed.alpha[core::index(7,7,16)]=1u;
    require(!core::preserves_shape(ring,changed,4),"A faint interior speckle is rejected");
    auto bar=mask(16,16);
    for(int y=0;y<16;++y) for(int x=4;x<8;++x) bar.alpha[core::index(x,y,16)]=255u;
    changed=mask(16,16);
    for(int y=0;y<16;++y) for(int x=7;x<11;++x) changed.alpha[core::index(x,y,16)]=255u;
    require(!core::preserves_shape(bar,changed,4),"A moved stem beyond half a source texel is rejected");
    changed=bar; changed.width=15;
    require(!core::preserves_shape(bar,changed,4),"Cell geometry changes are rejected");
    auto diagonal=mask(8,8);
    for(int i=1;i<7;++i) diagonal.alpha[core::index(i,i,8)]=255u;
    require(core::shape(diagonal,128u).islands==1u,"Diagonal ink is eight-connected");
    auto dotted=mask(8,8);
    dotted.alpha[core::index(4,1,8)]=255u;
    for(int y=4;y<8;++y) dotted.alpha[core::index(4,y,8)]=255u;
    require(core::shape(dotted,128u).islands==2u,"An original dot and stem remain distinct components");
}
void metadata_tests() {
    auto cells=known_cells();
    require(cells.size()==66u&&core::cells_match(cells),"All 66 original BigItalic cells are required");
    std::reverse(cells.begin(),cells.end());
    require(core::cells_match(cells),"Catalog order does not change font identity");
    cells.push_back(cells.front());
    require(core::cells_match(cells),"Exact duplicate font documents are harmless");
    cells=known_cells();
    for(std::size_t i=core::base_glyphs;i<core::glyphs.size();++i) cells.push_back(core::glyphs[i].cell);
    require(core::cells_match(cells),"Seven German cells may be present without changing base metrics");
    cells.push_back({0,0,4,7});
    require(core::cells_match(cells),"Unrelated font cells outside BigItalic remain eligible for their existing route");
    cells=known_cells(); cells.pop_back();
    require(!core::cells_match(cells),"Missing original glyph metadata disables the targeted refinement");
    cells=known_cells(); cells.front().width+=1;
    require(!core::cells_match(cells),"Edited source rectangle is rejected");
    cells=known_cells(); cells.push_back({4,131,1,1});
    require(!core::cells_match(cells),"A custom cell sharing BigItalic pixels cannot be silently changed");
    cells=known_cells(); cells.push_back({256,0,1,1});
    require(!core::cells_match(cells),"Out-of-range metadata rejected");
    cells=known_cells(); cells.push_back({0,0,-1,1});
    require(!core::cells_match(cells),"Negative cell extent rejected");
    cells.assign(8193u,{0,0,1,1});
    require(!core::cells_match(cells),"Unbounded catalog rejected before processing");
}
void transaction_tests() {
    const auto cells=known_cells();
    auto source=image(256,256,0x00ffffffu);
    const auto glyph=core::glyphs[0].cell;
    constexpr std::array<std::uint8_t,7> coverage{0u,32u,220u,255u,220u,32u,0u};
    for(int y=0;y<glyph.height;++y) for(int x=0;x<glyph.width;++x)
        px::pixel(source,static_cast<unsigned>(glyph.x+x),static_cast<unsigned>(glyph.y+y),
                  (static_cast<std::uint32_t>(coverage[static_cast<std::size_t>(x)])<<24u)|0xffffffu);
    const auto original=source;
    require(!core::original_atlas(source),"Synthetic artwork does not authenticate as the original font");
    for(int factor:{2,4}) {
        px::Image baseline;
        require(hd::upscale(source,cells,factor,true,baseline),"Synthetic atlas has a real baseline bitmap result");
        px::pixel(baseline,0u,0u,0x6543210fu);
        auto result=baseline;
        require(!fp::apply("fonts/textures/font.ppm",source,cells,factor,result)&&unchanged(result,baseline),
                "Public entry point preserves custom font artwork transactionally");
        require(!fp::apply("fonts/textures/verdana.ppm",source,cells,factor,result)&&unchanged(result,baseline),
                "Already vectorized or unrelated fonts are not substituted");
        require(!fp::apply("fonts/textures/font_l.ppm",source,cells,factor,result)&&unchanged(result,baseline),
                "Low-resolution aliases have no assumed authentic shape");
        // Exercise the post-authentication pixel path using invented coverage;
        // the positive original-asset entry-point audit remains local/private.
        require(core::refine_cells(source,cells,factor,result),"Eligible synthetic stroke reaches the same transactional pixel path");
        require(result.width==baseline.width&&result.height==baseline.height&&result.format==baseline.format,
                "Atlas dimensions and pixel format are unchanged");
        bool outside=true,rgb=true;
        for(unsigned y=0;y<result.height;++y) for(unsigned x=0;x<result.width;++x) {
            const auto before=px::pixel(baseline,x,y),after=px::pixel(result,x,y);
            rgb=rgb&&(before&0xffffffu)==(after&0xffffffu);
            const bool inside=static_cast<int>(x)>=glyph.x*factor&&static_cast<int>(x)<(glyph.x+glyph.width)*factor&&
                static_cast<int>(y)>=glyph.y*factor&&static_cast<int>(y)<(glyph.y+glyph.height)*factor;
            if(!inside) outside=outside&&before==after;
        }
        require(outside&&rgb,"Only accepted glyph alpha changes; all RGB, other fonts and margins remain exact");
        require(unchanged(source,original),"Original atlas is immutable");
        const auto alpha=core::read_mask(result,glyph,factor),previous=core::read_mask(baseline,glyph,factor);
        require(core::mass(alpha)==core::mass(core::read_mask(source,glyph,1))*static_cast<unsigned>(factor*factor),
                "Committed glyph retains its original integrated coverage");
        require(core::preserves_shape(previous,alpha,factor),"Committed glyph passes topology and contour guards");
        auto invalid=cells; invalid.pop_back();
        const auto before=result;
        require(!core::refine_cells(source,invalid,factor,result)&&unchanged(result,before),"Bad metadata cannot partially modify the atlas");
        require(!core::refine_cells(source,cells,3,result)&&unchanged(result,before),"Invalid factor leaves the existing result exact");
        auto malformed=source; malformed.pixels.pop_back();
        require(!core::refine_cells(malformed,cells,factor,result)&&unchanged(result,before),"Truncated source is rejected transactionally");
        auto wrong=result; --wrong.width; const auto wrong_before=wrong;
        require(!core::refine_cells(source,cells,factor,wrong)&&unchanged(wrong,wrong_before),"Wrong output dimensions are not repaired by guesswork");
        // Make the baseline contain a disconnected dot. The new synthetic
        // stroke cannot erase it: this glyph must fall back with no changes.
        auto doubtful=baseline;
        px::pixel(doubtful,static_cast<unsigned>(glyph.x*factor),static_cast<unsigned>(glyph.y*factor),0xffffffffu);
        const auto doubtful_before=doubtful;
        require(!core::refine_cells(source,cells,factor,doubtful)&&unchanged(doubtful,doubtful_before),
                "Rejected contour retains every baseline texel rather than committing a partial glyph");
    }
}
} // namespace

int run_bitmap_font_precision_tests() {
    checks=0;
    coverage_tests(); topology_tests(); metadata_tests(); transaction_tests();
    std::cout<<"Bitmap font precision tests: "<<checks<<" checks passed (portable, synthetic assets)\n";
    return checks;
}
