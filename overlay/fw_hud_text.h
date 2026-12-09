#pragma once
#include "fw_hud_scale.h"
#include "fw_hud_text_gdi.h"
#include <cstdio>
#include <map>
#include <new>
#include <set>

namespace fw031::hud_text {

inline std::uint64_t hash_bytes(std::uint64_t hash,const void* bytes,std::size_t count) {
    const auto* data=static_cast<const std::uint8_t*>(bytes);
    for(std::size_t i=0;i<count;++i) {hash^=data[i];hash*=1099511628211ull;}
    return hash;
}
inline Mask original_atlas() {
    char path[4096]{};
    const DWORD length=GetFullPathNameA("Fonts\\Textures\\font.ppm",static_cast<DWORD>(sizeof(path)),path,nullptr);
    if(!length||length>=sizeof(path)) return {};
    std::FILE* file=std::fopen(path,"rb");if(!file) return {};
    if(std::fseek(file,0,SEEK_END)!=0) {std::fclose(file);return {};}
    const long size=std::ftell(file);
    if(size<1||size>4*1024*1024||std::fseek(file,0,SEEK_SET)!=0) {std::fclose(file);return {};}
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
    const auto read=std::fread(bytes.data(),1,bytes.size(),file);std::fclose(file);
    if(read!=bytes.size()) return {};
    auto alpha=parse_alpha(bytes);
    // This is the inspected native atlas carrying the Arial family labels.
    // Different local art or language font replacements keep bitmap rendering.
    if(alpha.width!=256||alpha.height!=256||
       hash_bytes(14695981039346656037ull,alpha.alpha.data(),alpha.alpha.size())!=0xbe4ae1fca7145a33ull)
        return {};
    return alpha;
}

struct Variant {
    std::array<Cell,256> cells{};
    std::string path;
    FontTable draw;
    int dimension=512;
    bool available=false;
};
struct FontState {
    Profile profile=Profile::unknown;
    FontTable original;
    Mask source;
    std::uint64_t fingerprint=0;
    std::map<int,Variant> variants;
};
inline auto& fonts() {static std::map<void*,FontState> value;return value;}
inline void unregister_main_fonts(void* owner) noexcept {
    if(!owner) return;
    for(int offset=0x1c;offset<=0x28;offset+=4)
        fonts().erase(hud_field<void*>(owner,offset));
}

inline void register_font(void* table,const char* file,const char* frame) noexcept {
    if(!table||!file||!frame) return;
    try {
        auto& store=fonts();store.erase(table);
        const auto profile=identify(file,frame);
        if(profile==Profile::unknown||store.size()>=32) return;
        FontState state;state.profile=profile;state.source=original_atlas();
        if(!valid(state.source)) return;
        std::memcpy(&state.original,table,sizeof(FontTable));
        if(state.original.width<=0||state.original.width>32||state.original.height<=0||state.original.height>32)
            return;
        std::uint64_t signature=14695981039346656037ull;
        for(const auto& glyph:state.original.glyphs) {
            signature=hash_bytes(signature,&glyph.reserved[2],sizeof(std::uint32_t));
            signature=hash_bytes(signature,&glyph.width,sizeof(int)*2);
            signature=hash_bytes(signature,&glyph.u,sizeof(float)*4);
        }
        state.fingerprint=signature;
        store.emplace(table,std::move(state));
    } catch(const std::bad_alloc&) {
        // Metadata and local font rendering are optional; the native table is
        // complete before this hook, and is never owned or changed here.
    }
}

inline bool ensure_cache_directory() {
    for(const char* directory:{"FederationWar","FederationWar\\cache","FederationWar\\cache\\hud-fonts"})
        if(!CreateDirectoryA(directory,nullptr)) {
            const DWORD attributes=GetFileAttributesA(directory);
            if(attributes==INVALID_FILE_ATTRIBUTES||(attributes&FILE_ATTRIBUTE_DIRECTORY)==0) return false;
        }
    return true;
}
inline bool write_atlas(const std::string& path,const std::vector<std::uint8_t>& rgba,int dimension) {
    const auto temporary=path+".tmp";
    std::FILE* file=std::fopen(temporary.c_str(),"wb");if(!file) return false;
    const bool header=std::fprintf(file,"P7\n%d %d\n255\n",dimension,dimension)>0;
    const bool pixels=header&&std::fwrite(rgba.data(),1,rgba.size(),file)==rgba.size();
    const bool closed=std::fclose(file)==0;
    if(!pixels||!closed) {DeleteFileA(temporary.c_str());return false;}
    if(!MoveFileExA(temporary.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)) {
        DeleteFileA(temporary.c_str());return false;
    }
    return true;
}

struct GeneratedCache {std::set<std::string> paths;std::size_t bytes=0;};
inline GeneratedCache& generated_cache() {static GeneratedCache value;return value;}

inline Variant build(const FontState& state,int percent) {
    Variant result;
    int maximum_width=0,maximum_height=0;
    for(unsigned code=32;code<256;++code) {
        const auto& glyph=state.original.glyphs[code];
        if(glyph.reserved[2]!=code||!glyph.texture||!valid(glyph_mask(state.source,glyph))) continue;
        maximum_width=std::max(maximum_width,glyph.width);
        maximum_height=std::max(maximum_height,glyph.height);
    }
    result.dimension=atlas_dimension(percent,maximum_width,maximum_height);
    if(!result.dimension) return result;
    char relative[256]{};
    // Basename is 37 characters, or 39 for _l: the native name table is bounded.
    std::snprintf(relative,sizeof(relative),"FederationWar\\cache\\hud-fonts\\fw_font_v1_%u_%d_%016llx.ppm",
                  static_cast<unsigned>(state.profile),percent,static_cast<unsigned long long>(state.fingerprint));
    char absolute[4096]{};
    const DWORD length=GetFullPathNameA(relative,static_cast<DWORD>(sizeof(absolute)),absolute,nullptr);
    // The pinned native texture path buffers are MAX_PATH, unlike our larger
    // WinAPI query buffer; include room for its optional low-detail suffix.
    if(!length||length>=sizeof(absolute)||length+2>=MAX_PATH) return result;
    result.path=absolute;
    auto& generated=generated_cache();
    const auto image_bytes=static_cast<std::size_t>(result.dimension)*static_cast<std::size_t>(result.dimension)*4;
    const bool known=generated.paths.contains(result.path);
    constexpr std::size_t byte_limit=48u*1024u*1024u;
    if(!known&&(generated.paths.size()>=24||image_bytes>byte_limit-generated.bytes)) return result;
    ArialRasterizer rasterizer(state.profile);
    if(!rasterizer.ready()) return result;
    std::vector<std::uint8_t> rgba(image_bytes,255);
    for(std::size_t i=3;i<rgba.size();i+=4) rgba[i]=0;
    unsigned replaced=0;
    for(unsigned code=32;code<256;++code) {
        const auto& original=state.original.glyphs[code];
        if(original.reserved[2]!=code||!original.texture) continue;
        const auto mask=glyph_mask(state.source,original);
        const auto bounds=ink(mask);
        if(!valid(bounds)) continue; // blank/unsupported glyph keeps its native record
        const auto outline=rasterizer.glyph(static_cast<std::uint8_t>(code));
        const auto fitted=fit_ink(outline,bounds,original.width,original.height,percent);
        const auto destination=cell(static_cast<std::uint8_t>(code),fitted,result.dimension);
        if(!destination.replaced) continue;
        result.cells[code]=destination;++replaced;
        for(int y=0;y<fitted.height;++y) for(int x=0;x<fitted.width;++x) {
            const auto target=static_cast<std::size_t>((y+destination.y)*result.dimension+x+destination.x)*4+3;
            rgba[target]=fitted.alpha[static_cast<std::size_t>(y*fitted.width+x)];
        }
    }
    if(!replaced||!ensure_cache_directory()) return result;
    const auto low=result.path.substr(0,result.path.size()-4)+"_l.ppm";
    if(!write_atlas(result.path,rgba,result.dimension)||!write_atlas(low,rgba,result.dimension)) return result;
    if(!known) {generated.paths.insert(result.path);generated.bytes+=image_bytes;}
    result.available=true;
    return result;
}

inline std::uint8_t* draw_font(void* view,std::uint8_t* font,float scale=1.f) noexcept {
    if(!view||!font||!hud_detail_enabled()) return font;
    // Tooltip draw scopes can use a temporary copied view outside the registry.
    // The active physical draw scale is the authority for that scoped path.
    const int percent=density(hud_raster_percent_for_view(view),scale);
    if(!percent) return font;
    try {
        const auto entry=fonts().find(font);if(entry==fonts().end()) return font;
        auto& state=entry->second;
        auto variant=state.variants.find(percent);
        if(variant==state.variants.end())
            variant=state.variants.emplace(percent,build(state,percent)).first;
        auto& ready=variant->second;
        if(!ready.available) return font;
        void* const display=hud_field<void*>(view,0x50);if(!display) return font;
        std::uint32_t texture=0;
        // Ask the current display each time, so Options/display recreation
        // cannot reuse a stale texture ID from an earlier renderer instance.
        if(!hud_get_texture_ready(display,ready.path.c_str(),texture)) return font;
        FontTable current;std::memcpy(&current,font,sizeof(current));
        patch(ready.draw,current,ready.cells,texture,ready.dimension);
        return reinterpret_cast<std::uint8_t*>(&ready.draw);
    } catch(const std::bad_alloc&) {return font;}
}

} // namespace fw031::hud_text
