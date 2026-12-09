#pragma once
#include "fw_hud_text_rules.h"
#if defined(_WIN32)
#include <windows.h>
#include <cwchar>

namespace fw031::hud_text {

// No font file is shipped. Use the user's installed Arial TrueType outline,
// check the selected family, and ask GDI for grayscale coverage (never RGB
// ClearType). GGO_GRAY8_BITMAP is documented as DWORD-pitched bytes 0..64.
class ArialRasterizer {
    HDC dc_=nullptr;
    HFONT font_=nullptr;
    HGDIOBJ previous_=nullptr;
    bool ready_=false;
public:
    explicit ArialRasterizer(Profile profile) {
        if(profile==Profile::unknown) return;
        dc_=CreateCompatibleDC(nullptr);if(!dc_) return;
        // Eight source samples per original logical pixel leave enough shape
        // information for all supported final densities (125 through 400%).
        font_=CreateFontW(-nominal_pixels(profile)*8,0,0,0,bold(profile)?FW_BOLD:FW_NORMAL,
                          FALSE,FALSE,FALSE,ANSI_CHARSET,OUT_TT_ONLY_PRECIS,CLIP_DEFAULT_PRECIS,
                          ANTIALIASED_QUALITY,DEFAULT_PITCH|FF_SWISS,L"Arial");
        if(!font_) return;
        previous_=SelectObject(dc_,font_);
        if(!previous_||previous_==HGDI_ERROR) {previous_=nullptr;return;}
        wchar_t selected[128]{};
        if(GetTextFaceW(dc_,static_cast<int>(std::size(selected)),selected)<=0) return;
        if(_wcsicmp(selected,L"Arial")!=0) return;
        TEXTMETRICW metrics{};
        if(!GetTextMetricsW(dc_,&metrics)||(metrics.tmPitchAndFamily&TMPF_TRUETYPE)==0) return;
        ready_=true;
    }
    ArialRasterizer(const ArialRasterizer&)=delete;
    ArialRasterizer& operator=(const ArialRasterizer&)=delete;
    ~ArialRasterizer() {
        if(previous_) SelectObject(dc_,previous_);
        if(font_) DeleteObject(font_);
        if(dc_) DeleteDC(dc_);
    }
    bool ready() const {return ready_;}
    Mask glyph(std::uint8_t code) const {
        if(!ready_) return {};
        const auto cp=unicode(code);if(!cp||cp>0xffff) return {};
        const wchar_t character=static_cast<wchar_t>(cp);WORD index=0xffff;
        if(GetGlyphIndicesW(dc_,&character,1,&index,GGI_MARK_NONEXISTING_GLYPHS)==GDI_ERROR||index==0xffff)
            return {};
        MAT2 identity{};identity.eM11.value=1;identity.eM22.value=1;
        GLYPHMETRICS metrics{};
        constexpr UINT format=GGO_GRAY8_BITMAP|GGO_GLYPH_INDEX;
        const DWORD bytes=GetGlyphOutlineW(dc_,index,format,&metrics,0,nullptr,&identity);
        if(bytes==GDI_ERROR||bytes==0||bytes>1024u*1024u||metrics.gmBlackBoxX==0||metrics.gmBlackBoxY==0||
           metrics.gmBlackBoxX>256||metrics.gmBlackBoxY>256) return {};
        std::vector<std::uint8_t> bitmap(bytes);
        if(GetGlyphOutlineW(dc_,index,format,&metrics,bytes,bitmap.data(),&identity)==GDI_ERROR) return {};
        const std::size_t pitch=(static_cast<std::size_t>(metrics.gmBlackBoxX)+3u)&~std::size_t{3};
        if(pitch*metrics.gmBlackBoxY>bitmap.size()) return {};
        Mask out;out.width=static_cast<int>(metrics.gmBlackBoxX);out.height=static_cast<int>(metrics.gmBlackBoxY);
        out.alpha.resize(static_cast<std::size_t>(out.width*out.height));
        for(int y=0;y<out.height;++y) for(int x=0;x<out.width;++x) {
            const auto alpha=std::min<unsigned>(64u,bitmap[static_cast<std::size_t>(y)*pitch+static_cast<std::size_t>(x)]);
            out.alpha[static_cast<std::size_t>(y*out.width+x)]=static_cast<std::uint8_t>((alpha*255u+32u)/64u);
        }
        return out;
    }
};

} // namespace fw031::hud_text
#endif
