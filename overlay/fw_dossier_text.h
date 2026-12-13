#pragma once
#include "fw_dossier.h"
#include "fw_dossier_geometry.h"
#include "fw_hud_text_rules.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string_view>
#include <type_traits>
#include <vector>

namespace fw031::dossier_text {
using dossier_geometry::Rect;
using dossier_geometry::slice;
using hud_text::Picture;
using hud_text::FontTable;
enum class Align {left,center,right};
// Match the native Trooper Profile captions, values and comparison colours.
inline constexpr std::uint32_t caption=0xffff0000u,ice=0xffcfe1ffu,positive=0xff00ff00u;
inline constexpr std::uint32_t secondary=0xffa4bad8u,dim=0xff7587a1u;
inline constexpr std::uint32_t selected=0xfff1f7ffu,accent=0xff8fc8ffu;
struct Glyph {Picture picture; float x,y; std::uint32_t color;};
using Plan=std::vector<Glyph>;

inline bool usable(const Picture& g) noexcept {
    return g.reserved[2]&&g.texture&&g.width>0&&g.width<=64&&g.height>0&&g.height<=64&&
        std::isfinite(g.u)&&std::isfinite(g.v)&&std::isfinite(g.du)&&std::isfinite(g.dv)&&
        g.du>0.f&&g.dv>0.f;
}

// Position copies of the same quad records used by the native font. Round
// cumulative advances to avoid losing a whole pixel on every narrow glyph.
inline bool text(Plan& out,const FontTable& font,std::string_view value,Rect box,
                 Align align,std::uint32_t color,float min_scale=0.78f) {
    if(!dossier_geometry::valid(box)||box.w<3||box.h<3||value.empty()||value.size()>64) return false;
    int width=0,height=0;
    for(const unsigned char c:value) {
        const auto& g=font.glyphs[c];
        if(c<32||c==127||!usable(g)) return false;
        width+=g.width;
        height=(std::max)(height,g.height);
    }
    const auto scale=(std::min)({1.f,(box.w-2)/static_cast<float>(width),
                                      (box.h-2)/static_cast<float>(height)});
    if(scale<min_scale) return false;
    const float used=std::round(static_cast<float>(width)*scale);
    float start=box.x+1;
    if(align==Align::right) start=box.x+box.w-1-used;
    if(align==Align::center) start=box.x+std::floor((box.w-used)*0.5f);
    const float y=box.y+std::floor((box.h-std::round(static_cast<float>(height)*scale))*0.5f);
    const auto original=out.size();
    float advance=0;
    int total=0;
    for(const unsigned char c:value) {
        auto sprite=font.glyphs[c];
        total+=sprite.width;
        const float end=std::round(static_cast<float>(total)*scale);
        sprite.width=static_cast<int>(end-advance);
        sprite.height=static_cast<int>(std::round(static_cast<float>(sprite.height)*scale));
        if(sprite.width<1||sprite.height<1) {
            out.resize(original);
            return false;
        }
        out.push_back({sprite,start+advance,y,color});
        advance=end;
    }
    return true;
}

inline std::uint32_t comparison(int change) noexcept {
    return change>0?positive:change<0?caption:ice;
}
// The stock FrontEnd and Text Blocks atlases share the same dash. Use
// the centre of its opaque white stroke as the tint source for thin HUD
// rules. A replacement atlas can still draw the complete text interface.
inline Picture solid_sample(const FontTable& native) noexcept {
    auto g=native.glyphs['-'];
    if(!usable(g)||g.width!=4||g.height!=7||std::abs(g.u*256.f-72.f)>.01f||
       std::abs(g.v*256.f-12.f)>.01f||std::abs(g.du*256.f-4.f)>.01f||
       std::abs(g.dv*256.f-7.f)>.01f) return {};
    g.u=74.5f/256.f;
    g.v=17.5f/256.f;
    g.du=g.dv=0.f;
    return g;
}
inline void strip(Plan& out,Picture sample,float x,float y,float w,float h,std::uint32_t color) {
    sample.width=static_cast<int>(w);
    sample.height=static_cast<int>(h);
    if(sample.width>0&&sample.height>0) out.push_back({sample,x,y,color});
}

// Only needed when a replacement font omits a title glyph or is too wide.
// Four pixels per row, top to bottom. Draw runs from the same opaque texel
// as the frame, so damaged letters cannot leave an invisible click target.
inline bool compact_title(Plan& out,std::string_view title,Rect box,
                          const Picture& sample,std::uint32_t color) {
    if(!sample.texture||box.h<9||box.w<5.f*static_cast<float>(title.size())+1.f) return false;
    constexpr auto mask=[](char c) -> unsigned {
        switch(c) {
        case 'S':case 's':return 0x788611eu;
        case 't':return 0xe444444u;
        case 'a':return 0x699f999u;
        case 'B':return 0xe99e99eu;
        case 'o':return 0x6999996u;
        case 'n':return 0x9ddbb99u;
        case 'u':return 0x9999996u;
        case 'k':return 0x99acaa9u;
        case 'i':return 0xe44444eu;
        case 'l':return 0x888888fu;
        default:return 0;
        }
    };
    for(char c:title) if(!mask(c)) return false;
    float x=box.x+std::floor((box.w-5.f*static_cast<float>(title.size())+1.f)*0.5f);
    const float y=box.y+std::floor((box.h-7.f)*0.5f);
    for(char c:title) {
        const auto bits=mask(c);
        for(int row=0;row<7;++row) {
            const auto ink=(bits>>(24-4*row))&15u;
            for(int col=0;col<4;) {
                if(!(ink&(8u>>col))) {++col;continue;}
                const int start=col;
                while(col<4&&(ink&(8u>>col))) ++col;
                strip(out,sample,x+static_cast<float>(start),y+static_cast<float>(row),
                      static_cast<float>(col-start),1,color);
            }
        }
        x+=5.f;
    }
    return true;
}
inline bool tabs(Plan& out,const FontTable& font,dossier::Page page,
                 const dossier_geometry::Layout& layout,const Picture& sample) {
    for(std::size_t i=0;i<layout.tabs.size();++i) {
        const bool current=i==static_cast<std::size_t>(page);
        auto box=layout.tabs[i];
        if(sample.texture) {
            // 0x1000a450 batches HUD quads by texture. HD lettering can flush
            // before the stock rules at the same depth. Keep the entire text
            // interior clear, including the first/last pixel of every glyph.
            const auto edge=current?0xff85a6cau:0xff415470u;
            strip(out,sample,box.x,box.y,box.w-1,1,edge);
            strip(out,sample,box.x,box.y+1,1,box.h-3,edge);
            strip(out,sample,box.x+box.w-2,box.y+1,1,box.h-4,edge);
            strip(out,sample,box.x,box.y+box.h-2,box.w-2,1,current?accent:edge);
            if(current) strip(out,sample,box.x,box.y+box.h-1,box.w-3,1,accent);
        }
        // Leave the last column for separation and the last row for selection.
        // text() adds one more pixel of padding around the glyphs.
        box.w-=1;box.h-=1;
        const auto color=current?selected:ice;
        if(!text(out,font,dossier::tabs[i],box,Align::center,color)&&
           !compact_title(out,dossier::tabs[i],box,sample,color)) return false;
    }
    return true;
}
inline bool skill(Plan& out,const FontTable& font,const dossier::Row& row,Rect box,
                  const Picture& sample) {
    if(!text(out,font,row.left,slice(box,0,18),Align::center,row.active?positive:ice)||
       !text(out,font,row.right,slice(box,42,65),Align::right,ice)) return false;
    if(sample.texture) {
        const float h=std::round(box.h*0.45f);
        const float y=box.y+std::floor((box.h-h)*0.5f);
        for(unsigned j=0;j<doctrine::tier_three_wins;++j) {
            const float x=17.f+5.f*static_cast<float>(j);
            const auto bar=slice(box,x,x+4);
            const auto ink=j<row.wins?(row.active?0xff4dd985u:accent):0xff56647cu;
            strip(out,sample,bar.x,y,bar.w,h,ink);
        }
    }
    return true;
}
inline bool arrow(Plan& out,const FontTable& font,const Picture& sample,Rect box,
                  bool left,std::uint32_t color) {
    if(!sample.texture||box.w<5||box.h<5)
        return text(out,font,left?"<":">",box,Align::center,color);
    const auto x=box.x+std::floor((box.w-5.f)*0.5f);
    const auto y=box.y+std::floor((box.h-5.f)*0.5f);
    strip(out,sample,x+(left?3.f:1.f),y,1,5,color);
    strip(out,sample,x+2,y+1,1,3,color);
    strip(out,sample,x+(left?1.f:3.f),y+2,1,1,color);
    return true;
}
inline bool detail(Plan& out,const FontTable& font,const dossier::Row& row,Rect box,
                   std::size_t i,unsigned stat,const Picture& sample) {
    if(i==0) {
        const auto title=slice(box,9,56);
        return arrow(out,font,sample,slice(box,0,9),true,accent)&&
               (text(out,font,row.right,title,Align::center,selected,0.85f)||
                text(out,font,std::string_view(dossier::stat_labels[stat]).substr(0,stat==3?2:3),
                     title,Align::center,selected))&&
               arrow(out,font,sample,slice(box,56,65),false,accent);
    }
    if(!row.left.empty()) {
        // Percentage and flat armour have different units.
        return text(out,font,row.left,slice(box,0,36),Align::right,row.left=="0%"?secondary:positive)&&
               text(out,font,row.right,slice(box,36,65),Align::right,ice);
    }
    const auto ink=i==1||i==6?ice:row.change?comparison(row.change):secondary;
    return text(out,font,row.right,box,Align::right,ink);
}
inline bool leader_detail(Plan& out,const FontTable& font,const dossier::Row& row,
                          Rect box,std::size_t i,const Picture& sample) {
    if(i==0)
        return arrow(out,font,sample,slice(box,0,9),true,accent)&&
               text(out,font,row.right,slice(box,9,65),Align::center,selected);
    if(i==1) return text(out,font,row.right,box,Align::center,ice);
    const auto ink=[i](const std::string& value) {
        return value=="-"?secondary:i==2?accent:i==6?selected:positive;
    };
    return text(out,font,row.left,slice(box,0,31),Align::right,ink(row.left))&&
           text(out,font,row.right,slice(box,33,65),Align::right,ink(row.right));
}
inline bool panel(Plan& out,const FontTable& font,const dossier_geometry::Layout& layout,
                  dossier::Selection selection,const dossier::Rows& rows,const Picture& sample) {
    out.clear();
    if(selection.stat>=rows.size()||!tabs(out,font,selection.page,layout,sample)) return false;
    for(std::size_t i=0;i<rows.size();++i) {
        const auto& item=rows[i];
        const auto& line=layout.lines[i];
        const auto box=line.value;
        if(selection.page==dossier::Page::qualifications&&i<6) {
            constexpr std::array<const char*,6> labels{{"Assault:","Heavy:","Marks:","Pioneer:","Recon:","Lead:"}};
            if(!text(out,font,labels[i],line.label,Align::right,caption,0.85f)&&
               !text(out,font,item.label,line.label,Align::right,caption)) return false;
        } else if(!text(out,font,item.label,line.label,Align::right,caption)) {
            if(selection.page!=dossier::Page::breakdown) return false;
            const char* fallback=item.label=="Leader:"?"Lead:":selection.leader_detail&&i==3?"Rank:":nullptr;
            if(!fallback||!text(out,font,fallback,line.label,Align::right,caption)) return false;
        }
        if(selection.page==dossier::Page::breakdown) {
            if(selection.leader_detail) {
                if(!leader_detail(out,font,item,box,i,sample)) return false;
            } else if(i==1) {
                if(!text(out,font,item.right,slice(box,0,56),Align::center,item.active?accent:secondary)||
                   !arrow(out,font,sample,slice(box,56,65),false,accent)) return false;
            } else if(i==6) {
                // Use the Stats page's base-to-total comparison on the same plate.
                if(!text(out,font,item.left,slice(box,0,27),Align::right,secondary)||
                   !text(out,font,item.right,slice(box,34,65),Align::right,ice)||
                   !arrow(out,font,sample,slice(box,28,36),false,item.change?comparison(item.change):dim)) return false;
            } else if(!detail(out,font,item,box,i,selection.stat,sample)) return false;
        } else if(selection.page==dossier::Page::qualifications&&i<6) {
            if(!skill(out,font,item,box,sample)) return false;
        } else {
            const bool overview=selection.page==dossier::Page::effective;
            if(!text(out,font,item.left,slice(box,0,27),Align::right,secondary)||
               !text(out,font,item.right,slice(box,34,65),Align::right,ice)) return false;
            if(overview&&!arrow(out,font,sample,slice(box,28,36),false,
                               item.change?comparison(item.change):dim)) return false;
        }
    }
    return true;
}

// Keep only the last successful page. A soldier, font or display may change
// in place, so pointer identity cannot establish that its contents are current.
// Comparing the native records also covers missing glyphs, fallback labels,
// texture IDs and UV changes. The stock dash sample can use a separate atlas.
class PageCache {
    struct Snapshot {
        dossier::Selection selection{};
        command::Preview leader{};
        std::array<std::uint8_t,equipment::allocation_size> record{};
        std::array<float,7> effective{};
        std::array<std::uint8_t,sizeof(Rules)> settings{};
        dossier_geometry::Layout layout{};
        Picture sample{};
        FontTable font{};
    };
    static_assert(std::is_trivially_copyable_v<Rules>);
    std::unique_ptr<Snapshot> last;
    bool valid=false;
public:
    dossier::Rows rows{};
    Plan plan;
    void invalidate() noexcept {valid=false;}
    bool prepare(dossier::Selection selection,const Rules& rules,const void* soldier,
                 const float* effective,const FontTable& font,
                 const dossier_geometry::Layout& layout,const Picture& sample,
                 const void* owner=nullptr) {
        if(!soldier||!effective) {
            invalidate();
            return false;
        }
        if(!last) last=std::make_unique<Snapshot>();
        auto& old=*last;
        const bool uses_rules=selection.page!=dossier::Page::effective;
        // The squad can be rearranged and its leader promoted or equipped
        // without changing a single byte of the selected soldier's record.
        const auto leader=selection.page==dossier::Page::breakdown?
            command::preview(rules,owner,soldier):command::Preview{};
        if(valid&&selection.page==old.selection.page&&selection.stat==old.selection.stat&&
           selection.leader_detail==old.selection.leader_detail&&leader==old.leader&&
           !std::memcmp(old.record.data(),soldier,old.record.size())&&
           !std::memcmp(old.effective.data(),effective,7*sizeof(float))&&
           !std::memcmp(&old.layout,&layout,sizeof(layout))&&
           (!uses_rules||!std::memcmp(old.settings.data(),&rules,sizeof(rules)))&&
           !std::memcmp(&old.sample,&sample,sizeof(sample))&&
           !std::memcmp(&old.font,&font,sizeof(font))) return true;
        // Never reuse a partially rebuilt plan after a failed layout or allocation.
        invalidate();
        rows=dossier::make(selection,rules,soldier,effective,leader);
        if(!panel(plan,font,layout,selection,rows,sample)) return false;
        old.selection=selection;
        old.leader=leader;
        std::memcpy(old.record.data(),soldier,old.record.size());
        std::memcpy(old.effective.data(),effective,7*sizeof(float));
        if(uses_rules) std::memcpy(old.settings.data(),&rules,sizeof(rules));
        old.layout=layout;
        old.sample=sample;
        old.font=font;
        valid=true;
        return true;
    }
};
} // namespace fw031::dossier_text
