#pragma once
#include "fw_visual_texture_rules.h"
#include <charconv>

namespace fw031::texture_hd {
inline constexpr Format source_rgba8{32,0xff0000u,0xff00u,0xffu,0xff000000u};
inline constexpr std::size_t source_header_limit=4096u;
inline constexpr std::size_t source_file_limit=16u*1024u*1024u+source_header_limit;

// The installed game's P7 is the legacy four-token RGBA PNM, not PAM. Match
// the HUD reader's bounded comments, binary separator and exact payload rules.
inline bool source_ppm(std::string_view bytes,int expected_width,int expected_height,
                       Image& output,bool alpha_required=false,bool* has_alpha=nullptr) {
    if(bytes.empty()||bytes.size()>source_file_limit||expected_width<=0||expected_height<=0||
       expected_width>2048||expected_height>2048) return false;
    const auto space=[](char c) { return c==' '||c=='\t'||c=='\r'||c=='\n'||c=='\f'||c=='\v'; };
    std::array<std::string_view,4> tokens{};
    std::size_t at=0;
    for(auto& token:tokens) {
        for(;;) {
            while(at<bytes.size()&&at<source_header_limit&&space(bytes[at])) ++at;
            if(at>=bytes.size()||at>=source_header_limit) return false;
            if(bytes[at]!='#') break;
            while(at<bytes.size()&&at<source_header_limit&&bytes[at]!='\n'&&bytes[at]!='\r') ++at;
        }
        const auto begin=at;
        while(at<bytes.size()&&at<source_header_limit&&!space(bytes[at])&&bytes[at]!='#') ++at;
        if(at==begin||at-begin>32u) return false;
        token=bytes.substr(begin,at-begin);
    }
    const auto integer=[](std::string_view token,int& out) {
        if(!token.empty()&&token.front()=='+') token.remove_prefix(1u);
        if(token.empty()) return false;
        const auto result=std::from_chars(token.data(),token.data()+token.size(),out);
        return result.ec==std::errc{}&&result.ptr==token.data()+token.size();
    };
    const bool alpha=tokens[0]=="P7";
    int width=0,height=0,maximum=0;
    if((tokens[0]!="P6"&&!alpha)||(alpha_required&&!alpha)||
       !integer(tokens[1],width)||!integer(tokens[2],height)||!integer(tokens[3],maximum)||
       width!=expected_width||height!=expected_height||maximum!=255) return false;
    // Exactly one separator (or CRLF). Arbitrary whitespace skipping would
    // consume perfectly valid first channel values 10, 13 or 32.
    if(at>=bytes.size()||!space(bytes[at])) return false;
    if(bytes[at]=='\r'&&at+1u<bytes.size()&&bytes[at+1u]=='\n') at+=2u;
    else ++at;
    const auto count=static_cast<std::size_t>(width)*static_cast<std::size_t>(height);
    const std::size_t channels=alpha?4u:3u;
    if(bytes.size()-at!=count*channels) return false;
    Image result{static_cast<std::uint32_t>(width),static_cast<std::uint32_t>(height),source_rgba8,{}};
    result.pixels.resize(count*4u);
    for(std::size_t i=0;i<count;++i) {
        const auto source=at+i*channels,target=i*4u;
        result.pixels[target]=static_cast<std::uint8_t>(bytes[source+2u]);
        result.pixels[target+1u]=static_cast<std::uint8_t>(bytes[source+1u]);
        result.pixels[target+2u]=static_cast<std::uint8_t>(bytes[source]);
        result.pixels[target+3u]=alpha?static_cast<std::uint8_t>(bytes[source+3u]):255u;
    }
    output=std::move(result);
    if(has_alpha) *has_alpha=alpha;
    return true;
}

// 0x1000f270/0x1000f410 drop the low channel bits. Use the same conversion
// for source/cache identity and for the final HD upload, not a second filter
// on already quantized pixels. Shared decode()/encode() remain unchanged.
struct NativeChannel {
    unsigned position=0,drop=8;
    explicit NativeChannel(std::uint32_t mask):position(shift(mask)) {
        for(mask>>=position;mask;mask>>=1u) --drop;
    }
    std::uint32_t operator()(std::uint32_t value) const { return (value>>drop)<<position; }
};
struct NativePacking {
    NativeChannel red,green,blue,alpha;
    explicit NativePacking(Format f):red(f.red),green(f.green),blue(f.blue),alpha(f.alpha) {}
    std::uint32_t operator()(std::uint32_t rgba) const {
        return red((rgba>>16u)&255u)|green((rgba>>8u)&255u)|blue(rgba&255u)|alpha(rgba>>24u);
    }
};
inline bool source_matches_native(const Image& native,const Image& source) {
    if(!valid(native)||!valid(source)||source.format!=source_rgba8||
       native.width!=source.width||native.height!=source.height||
       (!native.format.alpha&&!opaque(source))) return false;
    const auto f=native.format;
    const auto channels=f.red|f.green|f.blue|f.alpha;
    const NativePacking pack(f);
    for(std::uint32_t y=0;y<native.height;++y) for(std::uint32_t x=0;x<native.width;++x)
        if((pixel(native,x,y)&channels)!=pack(pixel(source,x,y))) return false;
    return true;
}
inline bool pack_source(const Image& source,const Image& native,Image& output,bool preserve_alpha) {
    if(!valid(source)||!valid(native)||source.format!=source_rgba8||
       source.width!=native.width*2u||source.height!=native.height*2u||
       (!native.format.alpha&&!opaque(source))) return false;
    Image result{source.width,source.height,native.format,{}};
    result.pixels.resize(byte_size(result.width,result.height,result.format));
    const auto f=native.format;
    const auto channels=f.red|f.green|f.blue|f.alpha;
    const NativePacking pack(f);
    for(std::uint32_t y=0;y<result.height;++y) for(std::uint32_t x=0;x<result.width;++x) {
        const auto original=pixel(native,x/2u,y/2u);
        auto value=pack(pixel(source,x,y))|(original&~channels);
        if(preserve_alpha) value=(value&~f.alpha)|(original&f.alpha);
        pixel(result,x,y,value);
    }
    output=std::move(result);
    return true;
}

struct CellGrid {
    std::uint32_t columns=1,rows=1;
    bool operator==(const CellGrid&) const = default;
};
struct AssetPolicy {
    bool eligible=false,filter=false,effect=false,crisp=false;
    CellGrid grid{};
    // Only the specifically reviewed smoke sprite may use softened alpha.
    bool smooth_smoke=false;
    // The verified multi-frame effect grids may reconstruct each tile
    // as an independent image with its own clamped edge.
    bool independent_effect_frames=false;
};
inline std::string normalized_asset_path(std::string_view directory,std::string_view name) {
    if(directory.empty()||directory.size()>=260u||name.empty()||name.size()>=40u) return {};
    for(char c:name) if(c=='/'||c=='\\'||c==':'||static_cast<unsigned char>(c)<32u) return {};
    if(name=="."||name=="..") return {};
    std::string path="/";
    path.append(directory);
    if(path.back()!='/'&&path.back()!='\\') path.push_back('/');
    path.append(name);
    for(char& c:path) {
        if(c=='\\') c='/';
        if(c>='A'&&c<='Z') c=static_cast<char>(c-'A'+'a');
    }
    return path;
}
inline AssetPolicy asset_policy(std::string_view directory,std::string_view name) {
    const auto path=normalized_asset_path(directory,name);
    if(path.empty()||!path.ends_with(".ppm")) return {};
    if(world_texture(directory,name)) return {true,true,false,false,{1,1}};
    const auto slash=path.find_last_of('/');
    if(slash==std::string::npos) return {};
    const auto folder=std::string_view(path).substr(0,slash+1u);
    auto file=std::string_view(path).substr(slash+1u);
    // 0x4f2360 draws the retrieval mission marker using the complete texture.
    if(folder.ends_with("/sprites/icons/")&&file=="retrieval.ppm")
        return {true,true,true,false,{1,1}};
    if(!folder.ends_with("/sprites/effects/")) return {};
    if(file.ends_with("_l.ppm")) file.remove_suffix(6u);
    else file.remove_suffix(4u);
    // An unknown effect atlas is eligible ONLY for its authored 2x master.
    // No neighborhood filter is allowed without demonstrated frame bounds.
    AssetPolicy policy{true,false,true,false,{1,1}};
    // Native sprite registrations: 0x407910, 0x4fb970. UVs, animation frame
    // count and timing stay entirely upstream. Integer cells isolate colors.
    if(file=="alphasmoke2") { policy.filter=true; policy.grid={4,4}; policy.smooth_smoke=true; }
    else if(file=="effects") { policy.filter=true; policy.grid={4,4}; policy.independent_effect_frames=true; }
    else if(file=="fx_01") { policy.filter=true; policy.grid={2,2}; policy.independent_effect_frames=true; }
    // 0x4fbaf0 registers one whole-image frame for each lightning sprite.
    else if(file=="lighting1"||file=="lighting2"||file=="lighting3") policy.filter=true;
    // 0x4948e0: eight whole-image world markers, separate from the HUD B2Ds.
    else for(const auto marker:{"world_destin","world_bugs","world_dogtags","world_guard",
                                "world_repair","world_rescue","world_target","world_cameraman"})
        if(file==marker) { policy.filter=true; break; }
    return policy;
}
inline std::string master_name(std::string_view filename) {
    if(filename.size()<7u||filename.size()>=40u) return {};
    std::string lower(filename);
    for(char& c:lower) if(c>='A'&&c<='Z') c=static_cast<char>(c-'A'+'a');
    if(!lower.ends_with("_l.ppm")) return {};
    std::string result(filename.substr(0,filename.size()-6u));
    result.append(filename.substr(filename.size()-4u));
    return result;
}

// RGB interpolation is alpha weighted; alpha and reserved bits are copied
// exactly from the source texel into its four children. This retains cutout
// coverage at EVERY alpha-test threshold and retains translucent gradients.
// Invisible RGB never contributes to a visible child's color.
inline bool expand_alpha_preserving(const Image& source,Image& output) {
    if(!valid(source)||!source.format.alpha||source.width>1024u||source.height>1024u) return false;
    Image high{source.width*2u,source.height*2u,source.format,{}};
    high.pixels.resize(byte_size(high.width,high.height,high.format));
    const std::array<std::uint32_t,3> masks{source.format.red,source.format.green,source.format.blue};
    const auto rgb=masks[0]|masks[1]|masks[2];
    constexpr std::array<int,4> weights{9,3,3,1};
    for(std::uint32_t y=0;y<source.height;++y) {
        const std::array<std::uint32_t,2> ys{y?y-1u:y,std::min(y+1u,source.height-1u)};
        for(std::uint32_t x=0;x<source.width;++x) {
            const std::array<std::uint32_t,2> xs{x?x-1u:x,std::min(x+1u,source.width-1u)};
            const auto center=pixel(source,x,y);
            for(unsigned dy=0;dy<2u;++dy) for(unsigned dx=0;dx<2u;++dx) {
                const std::array<std::uint32_t,4> p{center,pixel(source,xs[dx],y),
                    pixel(source,x,ys[dy]),pixel(source,xs[dx],ys[dy])};
                std::array<int,4> coverage{};
                int total=0;
                for(std::size_t i=0;i<p.size();++i) {
                    coverage[i]=weights[i]*decode(p[i],source.format.alpha);
                    total+=coverage[i];
                }
                auto result=center&~rgb;
                if(!total) result|=center&rgb;
                else for(const auto mask:masks) {
                    int sum=0;
                    for(std::size_t i=0;i<p.size();++i) sum+=coverage[i]*decode(p[i],mask);
                    result|=encode((sum+total/2)/total,mask);
                }
                pixel(high,x*2u+dx,y*2u+dy,result);
            }
        }
    }
    output=std::move(high);
    return true;
}
inline bool expand_cells(const Image& source,CellGrid grid,Image& output) {
    if(!valid(source)||source.width>1024u||source.height>1024u||!grid.columns||!grid.rows||
       grid.columns>32u||grid.rows>32u||source.width%grid.columns||source.height%grid.rows) return false;
    const auto expand=[](const Image& image,Image& high) {
        return opaque(image)?expand_opaque(image,high):expand_alpha_preserving(image,high);
    };
    if(grid==CellGrid{}) return expand(source,output);
    const auto cw=source.width/grid.columns,ch=source.height/grid.rows;
    if(!cw||!ch) return false;
    Image result{source.width*2u,source.height*2u,source.format,{}};
    result.pixels.resize(byte_size(result.width,result.height,result.format));
    Image cell{cw,ch,source.format,{}};
    cell.pixels.resize(byte_size(cw,ch,source.format));
    for(std::uint32_t y=0;y<source.height;y+=ch) for(std::uint32_t x=0;x<source.width;x+=cw) {
        for(std::uint32_t iy=0;iy<ch;++iy) for(std::uint32_t ix=0;ix<cw;++ix)
            pixel(cell,ix,iy,pixel(source,x+ix,y+iy));
        Image high;
        if(!expand(cell,high)) return false;
        for(std::uint32_t iy=0;iy<ch*2u;++iy) for(std::uint32_t ix=0;ix<cw*2u;++ix)
            pixel(result,x*2u+ix,y*2u+iy,pixel(high,ix,iy));
    }
    output=std::move(result);
    return true;
}

enum class DetailSource { Native,Original,Master };
inline bool upgrade_chain_from_sources(const std::vector<Image>& native,bool mipmapped,
                                        std::vector<Image>& output,const AssetPolicy& policy,
                                        bool allow_alpha=true,const Image* original=nullptr,
                                        const Image* master=nullptr,DetailSource* used=nullptr) {
    if(!policy.eligible||native.empty()||native.size()>12u||(!mipmapped&&native.size()!=1u)) return false;
    for(std::size_t i=0;i<native.size();++i) {
        if(!valid(native[i])||native[i].format!=native[0].format) return false;
        if(i&&(native[i].width!=std::max(1u,native[i-1u].width/2u)||
               native[i].height!=std::max(1u,native[i-1u].height/2u))) return false;
    }
    const auto& base=native[0];
    if(base.width>1024u||base.height>1024u||(!allow_alpha&&!opaque(base))) return false;
    const bool original_ok=original&&source_matches_native(base,*original);
    Image high;
    DetailSource selected=DetailSource::Native;
    if(original_ok&&master&&(allow_alpha||opaque(*master))&&pack_source(*master,base,high,false))
        selected=DetailSource::Master;
    else {
        if(!policy.filter) return false;
        const auto& input=original_ok?*original:base;
        if(!allow_alpha&&!opaque(input)) return false;
        Image filtered;
        if(!expand_cells(input,policy.grid,filtered)) return false;
        if(original_ok) {
            if(!pack_source(filtered,base,high,true)) return false;
            selected=DetailSource::Original;
        } else high=std::move(filtered);
    }
    std::vector<Image> result;
    result.reserve(native.size()+1u);
    result.push_back(std::move(high));
    // Exact packed bytes and native distance LODs, even when the new highest
    // level came from an authored full-size source or an unquantized P6/P7.
    if(mipmapped) result.insert(result.end(),native.begin(),native.end());
    output=std::move(result);
    if(used) *used=selected;
    return true;
}
} // namespace fw031::texture_hd
