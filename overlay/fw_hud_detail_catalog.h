#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <locale>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace fw031::hud_detail {
struct Cell { int x=0,y=0,width=0,height=0; };
struct Item {
    std::string texture;
    std::vector<Cell> cells;
    bool font=false;
    int width=0,height=0;
};

namespace catalog_detail {
constexpr std::size_t max_text_bytes=2u*1024u*1024u;
constexpr std::size_t max_items=1024u,max_cells=32768u,max_lines=32768u;
inline std::string_view trim(std::string_view text) {
    constexpr std::string_view spaces=" \t\r\n";
    const auto first=text.find_first_not_of(spaces);
    if(first==std::string_view::npos) return {};
    return text.substr(first,text.find_last_not_of(spaces)-first+1);
}
inline bool path(std::string_view raw,std::string& out) {
    if(raw.empty()||raw.size()>260u||raw.front()=='/'||raw.front()=='\\') return false;
    std::vector<std::string> components;
    std::string part;
    const auto flush=[&]() {
        if(part.empty()||part==".") { part.clear(); return true; }
        if(part=="..") {
            part.clear();
            if(components.empty()) return false;
            components.pop_back();
            return true;
        }
        components.push_back(std::move(part));
        part.clear();
        return true;
    };
    for(unsigned char c:raw) {
        if(c=='/'||c=='\\') { if(!flush()) return false; continue; }
        if(c<32u||c==127u||c==':'||c=='"'||c=='*'||c=='?'||c=='<'||c=='>'||c=='|') return false;
        if(c>='A'&&c<='Z') c=static_cast<unsigned char>(c+('a'-'A'));
        part.push_back(static_cast<char>(c));
    }
    if(!flush()||components.empty()) return false;
    std::string normalized;
    for(const auto& component:components) {
        if(!normalized.empty()) normalized.push_back('/');
        normalized+=component;
    }
    if(normalized.size()>260u) return false;
    out=std::move(normalized);
    return true;
}
inline bool resolve(std::string_view document,std::string_view relative,std::string& out) {
    if(relative.empty()||relative.front()=='/'||relative.front()=='\\') return false;
    const auto slash=document.find_last_of('/');
    std::string joined=slash==std::string_view::npos?std::string{}:std::string(document.substr(0,slash+1u));
    joined.append(relative);
    return path(joined,out);
}
inline bool integer(std::string_view text,int& value) {
    text=trim(text);
    if(text.empty()) return false;
    std::size_t pos=0;
    const bool negative=text.front()=='-';
    if(negative||text.front()=='+') ++pos;
    if(pos==text.size()) return false;
    std::uint64_t number=0;
    for(;pos<text.size();++pos) {
        const char c=text[pos];
        if(c<'0'||c>'9') return false;
        number=number*10u+static_cast<unsigned>(c-'0');
        if(number>2147483648ull) return false;
    }
    if(!negative&&number>2147483647ull) return false;
    const auto signed_number=negative?-static_cast<std::int64_t>(number):static_cast<std::int64_t>(number);
    value=static_cast<int>(signed_number);
    return true;
}
inline bool quoted(std::string_view text,std::string_view& value,std::string_view& rest) {
    text=trim(text);
    if(text.empty()||text.front()!='"') return false;
    const auto end=text.find('"',1u);
    if(end==std::string_view::npos) return false;
    value=text.substr(1u,end-1u);
    rest=trim(text.substr(end+1u));
    return true;
}
inline bool suffix_empty(std::string_view text) {
    text=trim(text);
    return text.empty()||text.front()==';'||text.front()=='#';
}
inline bool cell_equal(const Cell& a,const Cell& b) {
    return a.x==b.x&&a.y==b.y&&a.width==b.width&&a.height==b.height;
}
inline int dimension(int start,int extent,double uv,double span) {
    // B2D writes six decimal places. At the maximum supported 1024px,
    // rounding contributes at most 0.000512px; allow a small fixed margin.
    if(!std::isfinite(uv)||!std::isfinite(span)||uv<0.0||span<=0.0||uv+span>1.000002) return 0;
    for(int size=4;size<=1024;size*=2)
        if(start+extent<=size&&std::abs(uv*size-start)<=0.002&&std::abs(span*size-extent)<=0.002)
            return size;
    return 0;
}
struct Texture { int section=-1,uid=-1; std::string name; bool has_uid=false; };
struct Pending { int uid=-1; Cell cell; int width=0,height=0; };
}

struct Catalog {
    std::vector<Item> items;

    const Item* find(std::string_view normalized_relative_path) const {
        for(const auto& item:items) if(item.texture==normalized_relative_path) return &item;
        return nullptr;
    }

    bool add_b2d(std::string_view text,std::string_view document_path) {
        // A malformed document never leaves partially registered cells. The
        // renderer can keep the original surface when this call returns false.
        try { return add_checked(text,document_path); }
        catch(...) { return false; }
    }

    bool add_grid(std::string_view texture,int width,int height,int columns,int rows,bool font=false) {
        // Native atlases have no B2D document. Validate and merge exact cell
        // boundaries transactionally, just like installed B2D descriptions.
        try {
            auto merged=items;
            if(!merge_grid(merged,texture,width,height,columns,rows,font)) return false;
            items.swap(merged);
            return true;
        } catch(...) { return false; }
    }

    bool add_native_ui() {
        try {
            auto merged=items;
            // Native cursor table 0x565e98 (31 shapes) and draw 0x479b20:
            // four 4x4 animations, one 2x2 animation, 22 single-image cursors.
            // Hotspots, frame order, animation timing and UVs remain native.
            for(const char* name:{"select2","move2","attack2","select_active"})
                if(!merge_grid(merged,std::string("sprites/cursor/")+name+".ppm",128,128,4,4,false)) return false;
            if(!merge_grid(merged,"sprites/cursor/attackground.ppm",64,64,2,2,false)) return false;
            // text_draw_quads_4813a0 derives row/column from the character's
            // nibbles: the original ROM bitmap has 256 cells of 8x8 pixels.
            // Its world/debug drawing route is distinct from the HUD route.
            if(!merge_grid(merged,"sprites/fonts/rom.ppm",128,128,16,16,true)) return false;
            struct Single { const char* texture; int side; };
            // Locally reviewed original standalone images, including 145
            // UI variants and nine legacy cursor variants. A path is eligible
            // only when loaded; this table does not make unused artwork active.
            // Large unverified legacy atlases deliberately have no descriptor.
            constexpr Single standalone[]{
                {"common/textures/battery.ppm",32},
                {"common/textures/binoc3.ppm",32},
                {"common/textures/binoc4.ppm",32},
                {"common/textures/blank.ppm",32},
                {"common/textures/boost3.ppm",32},
                {"common/textures/boost4.ppm",32},
                {"common/textures/bullets.ppm",32},
                {"common/textures/capture_ammo.ppm",32},
                {"common/textures/com1_32_a1.ppm",32},
                {"common/textures/com1_32_d1.ppm",32},
                {"common/textures/com1_32_j1.ppm",32},
                {"common/textures/com1d132.ppm",32},
                {"common/textures/com2_32_a1.ppm",32},
                {"common/textures/com2_32_d1.ppm",32},
                {"common/textures/com2_32_j1.ppm",32},
                {"common/textures/com2d132b.ppm",32},
                {"common/textures/com3_32_a1.ppm",32},
                {"common/textures/com3_32_d1.ppm",32},
                {"common/textures/com3_32_j1.ppm",32},
                {"common/textures/com3d132.ppm",32},
                {"common/textures/comm1.ppm",32},
                {"common/textures/comm2.ppm",32},
                {"common/textures/comm3.ppm",32},
                {"common/textures/comm4.ppm",32},
                {"common/textures/engd132.ppm",32},
                {"common/textures/flamecanister.ppm",32},
                {"common/textures/grenade.ppm",32},
                {"common/textures/harness2.ppm",32},
                {"common/textures/harness3.ppm",32},
                {"common/textures/harness4.ppm",32},
                {"common/textures/hngas.ppm",32},
                {"common/textures/landmine1.ppm",32},
                {"common/textures/landmine2.ppm",32},
                {"common/textures/landmine3.ppm",32},
                {"common/textures/landmine4.ppm",32},
                {"common/textures/mar1_32_a1.ppm",32},
                {"common/textures/mar1_32_d1.ppm",32},
                {"common/textures/mar1_32_j1.ppm",32},
                {"common/textures/mar1d132.ppm",32},
                {"common/textures/mar2_32_a1.ppm",32},
                {"common/textures/mar2_32_d1.ppm",32},
                {"common/textures/mar2_32_j1.ppm",32},
                {"common/textures/mar2d132.ppm",32},
                {"common/textures/mar3_32.ppm",32},
                {"common/textures/mar3_32_a1.ppm",32},
                {"common/textures/mar3_32_d1.ppm",32},
                {"common/textures/mar3_32_j1.ppm",32},
                {"common/textures/medic.ppm",32},
                {"common/textures/medpack1.ppm",32},
                {"common/textures/medpack2.ppm",32},
                {"common/textures/medpack3.ppm",32},
                {"common/textures/medpack4.ppm",32},
                {"common/textures/myst32.ppm",32},
                {"common/textures/nuke rocket.ppm",32},
                {"common/textures/plasma.ppm",32},
                {"common/textures/rocket.ppm",32},
                {"common/textures/sco1_32_a1.ppm",32},
                {"common/textures/sco1_32_d1.ppm",32},
                {"common/textures/sco1_32_j1.ppm",32},
                {"common/textures/sco1d132.ppm",32},
                {"common/textures/sco2_32_a1.ppm",32},
                {"common/textures/sco2_32_d1.ppm",32},
                {"common/textures/sco2_32_j1.ppm",32},
                {"common/textures/sco2d132.ppm",32},
                {"common/textures/sco3_32_a1.ppm",32},
                {"common/textures/sco3_32_d1.ppm",32},
                {"common/textures/sco3_32_j1.ppm",32},
                {"common/textures/sco3d132.ppm",32},
                {"common/textures/shotgun.ppm",32},
                {"common/textures/spray2.ppm",32},
                {"common/textures/spray3.ppm",32},
                {"common/textures/spray4.ppm",32},
                {"common/textures/targsys1.ppm",32},
                {"common/textures/targsys3.ppm",32},
                {"common/textures/tcapcg01.ppm",64},
                {"common/textures/tcapcg02.ppm",64},
                {"common/textures/tcapcg03.ppm",64},
                {"common/textures/tcapcg04.ppm",64},
                {"common/textures/tcappg01.ppm",64},
                {"common/textures/tcappg02.ppm",64},
                {"common/textures/tcappg03.ppm",64},
                {"common/textures/tcaprg01.ppm",64},
                {"common/textures/tcaprg02.ppm",64},
                {"common/textures/tcapsg01.ppm",64},
                {"common/textures/tcapsg02.ppm",64},
                {"common/textures/tcaptg01.ppm",64},
                {"common/textures/tcaptg02.ppm",64},
                {"common/textures/tcapwg01.ppm",64},
                {"common/textures/tcapwg02.ppm",64},
                {"common/textures/tcapwg03.ppm",64},
                {"common/textures/weapn_flame2.ppm",32},
                {"common/textures/weapn_flame4.ppm",32},
                {"common/textures/weapn_gren1.ppm",32},
                {"common/textures/weapn_shot2.ppm",32},
                {"common/textures/weapn_shot4.ppm",32},
                {"common/unittextures/capfe_32_fem.ppm",32},
                {"common/unittextures/capma_32.ppm",32},
                {"common/unittextures/com1_32_a1.ppm",32},
                {"common/unittextures/com1_32_d1.ppm",32},
                {"common/unittextures/com2_32_a1.ppm",32},
                {"common/unittextures/com2_32_d1.ppm",32},
                {"common/unittextures/com3_32_a1.ppm",32},
                {"common/unittextures/com3_32_d1.ppm",32},
                {"common/unittextures/mar1_32_a1.ppm",32},
                {"common/unittextures/mar1_32_d1.ppm",32},
                {"common/unittextures/mar2_32_a1.ppm",32},
                {"common/unittextures/mar2_32_d1.ppm",32},
                {"common/unittextures/mar3_32_a1.ppm",32},
                {"common/unittextures/mar3_32_d1.ppm",32},
                {"common/unittextures/sco1_32_a1.ppm",32},
                {"common/unittextures/sco1_32_d1.ppm",32},
                {"common/unittextures/sco2_32_a1.ppm",32},
                {"common/unittextures/sco2_32_d1.ppm",32},
                {"common/unittextures/sco3_32_a1.ppm",32},
                {"common/unittextures/sco3_32_d1.ppm",32},
                {"hud/textures/64 camerman.ppm",32},
                {"hud/textures/64 eng taser.ppm",32},
                {"hud/textures/64 turret.ppm",32},
                {"hud/textures/64_icon.ppm",64},
                {"hud/textures/64call_pickup.ppm",32},
                {"hud/textures/64f_mines.ppm",32},
                {"hud/textures/64hypno.ppm",32},
                {"hud/textures/64prone.ppm",32},
                {"hud/textures/64psi_ment_heal.ppm",32},
                {"hud/textures/64targetlaser.ppm",32},
                {"hud/textures/64truck move.ppm",32},
                {"hud/textures/64truck stop.ppm",32},
                {"hud/textures/battery.ppm",32},
                {"hud/textures/blank.ppm",32},
                {"hud/textures/blank64.ppm",64},
                {"hud/textures/bullets.ppm",32},
                {"hud/textures/greyout.ppm",32},
                {"hud/textures/tag.ppm",32},
                {"hud/textures/world_bugs.ppm",32},
                {"hud/textures/world_cameraman.ppm",32},
                {"hud/textures/world_destin.ppm",32},
                {"hud/textures/world_dogtags.ppm",32},
                {"hud/textures/world_guard.ppm",32},
                {"hud/textures/world_repair.ppm",32},
                {"hud/textures/world_rescue.ppm",32},
                {"hud/textures/world_target.ppm",32},
                {"interface/textures/backpanel_x1.ppm",32},
                {"interface/textures/backpanel_x2.ppm",32},
                {"interface/textures/backpanel_x3.ppm",32},
                {"interface/textures/bugpic10.ppm",128},
                {"sprites/cursor/airstrike.ppm",32},
                {"sprites/cursor/airstrike_cant.ppm",32},
                {"sprites/cursor/artillery.ppm",32},
                {"sprites/cursor/artillery_cant.ppm",32},
                {"sprites/cursor/assignwaypoint.ppm",32},
                {"sprites/cursor/assignwaypoint_cant.ppm",32},
                {"sprites/cursor/attack_cant.ppm",32},
                {"sprites/cursor/camera.ppm",16},
                {"sprites/cursor/cantmove.ppm",32},
                {"sprites/cursor/command.ppm",32},
                {"sprites/cursor/guard.ppm",32},
                {"sprites/cursor/guard_cant.ppm",32},
                {"sprites/cursor/hand.ppm",32},
                {"sprites/cursor/handcur.ppm",32},
                {"sprites/cursor/heal.ppm",32},
                {"sprites/cursor/healno.ppm",32},
                {"sprites/cursor/lay_mine.ppm",32},
                {"sprites/cursor/lay_mine_cant.ppm",32},
                {"sprites/cursor/medivac.ppm",32},
                {"sprites/cursor/medivac_cant.ppm",32},
                {"sprites/cursor/microrockets.ppm",32},
                {"sprites/cursor/microrockets_cant.ppm",32},
                {"sprites/cursor/mind_control.ppm",32},
                {"sprites/cursor/mind_control_cant.ppm",32},
                {"sprites/cursor/pointer.ppm",32},
                {"sprites/cursor/repair.ppm",32},
                {"sprites/cursor/repair_cant.ppm",32},
                {"sprites/cursor/retrieve.ppm",32},
                {"sprites/cursor/retrieve_cant.ppm",32},
                {"sprites/cursor/rotcur.ppm",32},
                {"sprites/cursor/zoomcur.ppm",32},
            };
            for(const auto& item:standalone)
                if(!merge_grid(merged,item.texture,item.side,item.side,1,1,false)) return false;
            items.swap(merged);
            return true;
        } catch(...) { return false; }
    }

private:
    static bool merge_grid(std::vector<Item>& merged,std::string_view texture,
                           int width,int height,int columns,int rows,bool font) {
        using namespace catalog_detail;
        constexpr std::size_t per_item_limit=8192u;
        if(width<4||height<4||width>1024||height>1024||columns<=0||rows<=0||
           columns>width||rows>height||width%columns||height%rows||
           static_cast<std::uint64_t>(columns)*static_cast<unsigned>(rows)>per_item_limit) return false;
        std::string name;
        if(!path(texture,name)) return false;
        std::size_t total_cells=0;
        for(const auto& item:merged) {
            if(item.cells.size()>max_cells-total_cells) return false;
            total_cells+=item.cells.size();
        }
        if(merged.size()>max_items) return false;
        auto it=std::find_if(merged.begin(),merged.end(),[&](const Item& item) { return item.texture==name; });
        if(it==merged.end()) {
            if(merged.size()==max_items) return false;
            merged.push_back(Item{std::move(name),{},font,width,height});
            it=merged.end()-1;
        } else if(it->width!=width||it->height!=height||it->cells.size()>per_item_limit) return false;
        const int cell_width=width/columns,cell_height=height/rows;
        for(int y=0;y<rows;++y) for(int x=0;x<columns;++x) {
            const Cell cell{x*cell_width,y*cell_height,cell_width,cell_height};
            if(std::none_of(it->cells.begin(),it->cells.end(),[&](const Cell& existing) { return cell_equal(existing,cell); })) {
                if(total_cells==max_cells||it->cells.size()==per_item_limit) return false;
                it->cells.push_back(cell);
                ++total_cells;
            }
        }
        it->font=it->font||font;
        return true;
    }

    bool add_checked(std::string_view text,std::string_view document_path) {
        using namespace catalog_detail;
        if(text.empty()||text.size()>max_text_bytes||text.find('\0')!=std::string_view::npos) return false;
        std::string document;
        if(!path(document_path,document)) return false;
        const bool font=document.compare(0,6,"fonts/")==0;
        if(text.size()>=3u&&text.substr(0,3)==std::string_view("\xef\xbb\xbf",3u)) text.remove_prefix(3u);
        std::vector<Texture> textures;
        std::vector<Pending> pending;
        int current_texture=-1;
        char section=0;
        std::size_t lines=0;
        while(!text.empty()) {
            if(++lines>max_lines) return false;
            const auto newline=text.find('\n');
            auto line=trim(text.substr(0,newline));
            text=newline==std::string_view::npos?std::string_view{}:text.substr(newline+1u);
            if(line.empty()||line.front()==';'||line.front()=='#') continue;
            if(line.size()>4096u) return false;
            if(line.front()=='[') {
                const auto closing=line.find(']');
                if(closing==std::string_view::npos||!suffix_empty(line.substr(closing+1u))) return false;
                const auto name=line.substr(1u,closing-1u);
                current_texture=-1;
                section=0;
                if(name.size()>=2u&&(name.front()=='T'||name.front()=='F')) {
                    int number=0;
                    if(!integer(name.substr(1u),number)||number<0||number>65535) return false;
                    section=name.front();
                    if(section=='T') {
                        if(textures.size()>=max_items) return false;
                        for(const auto& texture:textures) if(texture.section==number) return false;
                        textures.push_back(Texture{number,-1,{},false});
                        current_texture=static_cast<int>(textures.size()-1u);
                    }
                }
                continue;
            }
            const auto equals=line.find('=');
            if(equals==std::string_view::npos) return false;
            const auto key=trim(line.substr(0,equals));
            const auto value=trim(line.substr(equals+1u));
            if(section=='T'&&current_texture>=0) {
                auto& texture=textures[static_cast<std::size_t>(current_texture)];
                if(key=="F") {
                    std::string_view name,rest;
                    if(!texture.name.empty()||!quoted(value,name,rest)||!suffix_empty(rest)||
                       !resolve(document,name,texture.name)) return false;
                } else if(key=="UId") {
                    const auto comment=value.find_first_of(";#");
                    if(texture.has_uid||!integer(value.substr(0,comment),texture.uid)||texture.uid<0||texture.uid>65535)
                        return false;
                    texture.has_uid=true;
                }
            } else if(section=='F'&&!key.empty()&&key.front()=='B') {
                int number=0;
                if(!integer(key.substr(1u),number)||number<0||number>65535) return false;
                std::string_view name,rest;
                if(!quoted(value,name,rest)) return false;
                (void)name;
                const auto comment=rest.find_first_of(";#");
                std::istringstream stream{std::string(rest.substr(0,comment))};
                stream.imbue(std::locale::classic());
                std::array<int,8> v{};
                std::array<double,4> uv{};
                for(auto& n:v) if(!(stream>>n)) return false;
                for(auto& n:uv) if(!(stream>>n)||!std::isfinite(n)) return false;
                stream>>std::ws;
                if(!stream.eof()||v[0]<-1||v[0]>65535) return false;
                if(v[0]==-1) continue;  // Hit regions and solid native bars have no texture cell.
                if(v[4]<0||v[5]<0||v[6]<0||v[7]<0||v[4]>1024||v[5]>1024||v[6]>1024||v[7]>1024)
                    return false;
                if(v[4]==0||v[5]==0||(uv[2]==0.0&&uv[3]==0.0)) continue; // Degenerate/constant-texel placeholders.
                Pending p;
                p.uid=v[0]; p.cell={v[6],v[7],v[4],v[5]};
                p.width=dimension(v[6],v[4],uv[0],uv[2]);
                p.height=dimension(v[7],v[5],uv[1],uv[3]);
                if(!p.width||!p.height||pending.size()>=max_cells) return false;
                pending.push_back(p);
            }
        }
        if(textures.empty()) return false;
        for(std::size_t i=0;i<textures.size();++i) {
            if(!textures[i].has_uid||textures[i].name.empty()) return false;
            for(std::size_t j=0;j<i;++j)
                if(textures[i].uid==textures[j].uid&&textures[i].name!=textures[j].name) return false;
        }
        auto merged=items;
        std::size_t total_cells=0;
        for(const auto& item:merged) total_cells+=item.cells.size();
        for(const auto& p:pending) {
            const Texture* source=nullptr;
            for(const auto& texture:textures) if(texture.uid==p.uid) { source=&texture; break; }
            if(!source) return false;
            auto it=std::find_if(merged.begin(),merged.end(),[&](const Item& item) { return item.texture==source->name; });
            if(it==merged.end()) {
                if(merged.size()>=max_items) return false;
                merged.push_back(Item{source->name,{},font,p.width,p.height});
                it=merged.end()-1;
            } else if(it->width!=p.width||it->height!=p.height) return false;
            it->font=it->font||font;
            if(std::none_of(it->cells.begin(),it->cells.end(),[&](const Cell& cell) { return cell_equal(cell,p.cell); })) {
                if(total_cells>=max_cells) return false;
                it->cells.push_back(p.cell);
                ++total_cells;
            }
        }
        items.swap(merged);
        return true;
    }
};
} // namespace fw031::hud_detail
