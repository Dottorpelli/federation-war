#include "fw_hud_text_rules.h"
#include <cstdio>
#include <cstdlib>
#include <limits>

using namespace fw031::hud_text;
namespace {
int checks=0;
void require(bool condition,const char* text) {
    ++checks;if(!condition) {std::fprintf(stderr,"FAIL: %s\n",text);std::exit(1);}
}
void policies() {
    require(identify("Fonts/Fonts_eng.b2d","FrontEnd")==Profile::arial_bold_9,"identified native bold family");
    require(identify("C:\\Game\\Fonts\\Fonts_ger.b2d","text blocks")==Profile::arial_9,"identified native regular family");
    require(identify(".\\Fonts\\font.b2d","ToolTips")==Profile::arial_7,"identified native tooltip family");
    require(identify("Fonts/Fonts_eng.b2d","BigItalicFont")==Profile::unknown,"decorative font remains native");
    require(identify("Mods/Fonts_eng.b2d","FrontEnd")==Profile::unknown,"unrecognized source remains native");
    require(identify("Fonts/Other.b2d","FrontEnd")==Profile::unknown,"custom font document remains native");
    require(unicode(65)==65&&unicode(0xfc)==0xfc&&unicode(0x80)==0x20ac,"explicit Windows-1252 mapping");
    require(unicode(0x81)==0&&unicode(0x9d)==0&&unicode(31)==0,"undefined characters remain native");
    require(density(100,2.f)==0&&density(150,0.5f)==0,"unscaled or smaller text remains native");
    require(density(150,1.f)==150&&density(200,2.f)==400,"density follows real physical text size");
    require(density(137,1.f)==150&&density(200,1.1f)==250,"bounded density buckets cover fractional sizes");
    require(density(450,1.f)==450&&density(500,1.f)==500&&density(600,1.f)==600,"4K frontend follows actual raster density");
    require(density(451,1.f)==500&&density(700,1.f)==600,"higher-density variants are bounded");
    require(atlas_dimension(450,10,9)==1024&&atlas_dimension(500,10,9)==1024,"known frontend glyphs fit compact4K atlas");
    require(atlas_dimension(600,10,9)==2048&&atlas_dimension(600,8,6)==1024,"font atlas size follows actual eligible glyph bounds");
    require(atlas_dimension(150,10,9)==512&&atlas_dimension(250,8,6)==1024,"existing density variants keep their cache geometry");
    require(atlas_dimension(601,10,9)==0&&atlas_dimension(450,0,9)==0,"unsupported font size falls back before allocation");
    require(density(200,std::numeric_limits<float>::quiet_NaN())==0,"invalid text scale remains native");
    for(int percent=101;percent<=200;++percent) {
        const auto d=density(percent,1.f);
        require(d>=percent&&d-percent<25,"no undersampling while resizing the HUD");
    }
}
void source_masks() {
    const std::string header="P7\n# original custom format\n2 2\n255\n";
    std::vector<std::uint8_t> bytes(header.begin(),header.end());
    for(const int alpha:{0,64,128,255}) {
        bytes.push_back(255);bytes.push_back(255);bytes.push_back(255);bytes.push_back(static_cast<std::uint8_t>(alpha));
    }
    const auto source=parse_alpha(bytes);
    require(valid(source)&&source.width==2&&source.alpha[1]==64,"native P7 alpha decoder preserves coverage");
    bytes.back()=254;require(parse_alpha(bytes).alpha.back()==254,"8-bit alpha is not reduced to binary");
    bytes[header.size()]=10;require(!valid(parse_alpha(bytes)),"colored source is not treated as an Arial mask");
    bytes[header.size()]=255;bytes.pop_back();require(!valid(parse_alpha(bytes)),"truncated source rejected");

    Mask atlas{16,16,std::vector<std::uint8_t>(256,0)};
    for(int y=4;y<8;++y) for(int x=5;x<8;++x) atlas.alpha[static_cast<std::size_t>(y*16+x)]=255;
    Picture glyph;glyph.width=3;glyph.height=4;glyph.u=5.f/16;glyph.v=4.f/16;glyph.du=3.f/16;glyph.dv=4.f/16;
    auto extracted=glyph_mask(atlas,glyph);
    require(valid(extracted)&&ink(extracted).right==3&&ink(extracted).bottom==4,"glyph is isolated from original atlas");
    glyph.u=1.0e30f;require(!valid(glyph_mask(atlas,glyph)),"huge UV rejected before integer conversion");
    glyph.u=-1.f;require(!valid(glyph_mask(atlas,glyph)),"negative UV rejected");
    glyph.u=0.99f;require(!valid(glyph_mask(atlas,glyph)),"out-of-atlas UV rejected");
    glyph.u=5.f/16;glyph.width=4;require(!valid(glyph_mask(atlas,glyph)),"unknown logical/UV scale remains native");
}
void baseline_and_packing() {
    Mask outline{40,56,std::vector<std::uint8_t>(40*56,255)};
    const Bounds original{1,2,6,9}; // native lowercase descender, including its original padding
    for(const int percent:{125,150,175,200,250,300,350,400,450,500,600}) {
        const auto fitted=fit_ink(outline,original,6,9,percent);
        require(valid(fitted),"high-density contour fits native ink bounds");
        require(fitted.width==(6*percent+99)/100&&fitted.height==(9*percent+99)/100,"physical glyph size follows density");
        const auto bounds=ink(fitted);
        require(bounds.left==static_cast<int>(std::floor(static_cast<double>(fitted.width)/6)),"original left padding retained");
        require(bounds.top==static_cast<int>(std::floor(2.0*fitted.height/9)),"original baseline offset retained");
        require(bounds.right==fitted.width&&bounds.bottom==fitted.height,"descender is not cropped or raised");
        const int dimension=atlas_dimension(percent);
        for(unsigned code=32;code<256;++code) {
            const auto target=cell(static_cast<std::uint8_t>(code),fitted,dimension);
            require(target.replaced,"supported glyph fits bounded cell");
            require(target.x>=gutter&&target.y>=gutter&&target.x+target.width+gutter<=dimension&&
                    target.y+target.height+gutter<=dimension,"glyph has transparent atlas gutters");
        }
    }
    require(!valid(fit_ink(outline,{1,2,7,9},6,9,150)),"invalid source ink box falls back");
    require(!valid(fit_ink({},original,6,9,150)),"missing GDI contour falls back");
    require(!valid(fit_ink(outline,original,6,9,601)),"density beyond bounded4K range falls back");
    const auto largest=fit_ink(outline,{0,0,14,14},14,14,600);
    require(valid(largest)&&largest.width==84&&largest.height==84,"maximum eligible glyph can retain6x contour coverage");
    require(cell(255,largest,atlas_dimension(600,14,14)).replaced,"maximum high-density glyph retains cell gutters");
    const auto fitted=fit_ink(outline,original,6,9,150);
    require(std::any_of(fitted.alpha.begin(),fitted.alpha.end(),[](auto a){return a>0&&a<255;}),
            "fractional padding uses grayscale coverage rather than hard pixel steps");
}
void table_invariants() {
    FontTable native;native.height=9;native.width=10;
    for(std::size_t i=0;i<native.glyphs.size();++i) {
        auto& glyph=native.glyphs[i];glyph.reserved={13,29,static_cast<std::uint32_t>(i)};
        glyph.x=18;glyph.y=3;glyph.width=6;glyph.height=9;glyph.flags=17;
        glyph.u=0.1f;glyph.v=0.2f;glyph.du=0.3f;glyph.dv=0.4f;glyph.texture=31;
    }
    const auto before=native;
    std::array<Cell,256> cells{};cells[65]={36,132,9,14,true};
    FontTable copied;patch(copied,native,cells,123,512);
    require(std::memcmp(&before,&native,sizeof(native))==0,"original font table is never modified");
    require(copied.width==native.width&&copied.height==native.height,"line height and maximum advance unchanged");
    for(std::size_t i=0;i<native.glyphs.size();++i) {
        const auto& original=native.glyphs[i];const auto& changed=copied.glyphs[i];
        require(std::memcmp(&original,&changed,0x20)==0,"ID, position, width, height, flags and advance unchanged");
        if(i!=65) require(std::memcmp(&original,&changed,sizeof(Picture))==0,"unsupported glyph retains full native record");
    }
    require(copied.glyphs[65].texture==123&&copied.glyphs[65].du==9.f/512&&copied.glyphs[65].dv==14.f/512,
            "only generated glyph texture and UV change");
    DrawTable cache;
    require(cache.update(&native,before,cells,123,512)&&!cache.update(&native,before,cells,123,512),
            "identical consecutive strings share the patched font");
    require(std::memcmp(&copied,&cache.draw,sizeof(copied))==0,"cached font matches reference");
    require(cache.update(&native,before,cells,0,512)&&cache.draw.glyphs[65].texture==0,
            "renderer texture ID changes are applied even for zero");
    native.glyphs[255].texture=99;
    require(cache.update(&native,before,cells,0,512)&&cache.draw.glyphs[255].texture==99,
            "changed native fallback glyph invalidates the draw copy");
    native=before;
    require(cache.update(&native,before,cells,0,512)&&cache.draw.glyphs[255].texture==31,
            "restoring original font cannot reuse a modified draw copy");
}
}
int main() {
    policies();source_masks();baseline_and_packing();table_invariants();
    std::printf("HUD text: %d invariant checks passed.\n",checks);return 0;
}
