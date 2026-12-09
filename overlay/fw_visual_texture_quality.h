#pragma once
#include "fw_visual_texture_source.h"
#include "fw_image_reconstruction.h"

namespace fw031::texture_hd {
inline unsigned quality_factor(unsigned configured,bool quality,unsigned width,unsigned height) {
    unsigned requested=quality&&configured==2u?4u:configured;
    if(requested!=2u&&requested!=4u) return 0;
    if(!width||!height||width>1024u||height>1024u) return 0;
    if(requested==4u&&(width>512u||height>512u)) requested=2u;
    return requested;
}
inline std::uint64_t extra_texture_bytes(unsigned width,unsigned height,Format format,
                                         bool mipmapped,unsigned factor) {
    if(factor!=2u&&factor!=4u) return 0;
    const auto base=static_cast<std::uint64_t>(byte_size(width,height,format));
    return base*(mipmapped?(factor==4u?20u:4u):(factor*factor-1u));
}
inline bool pack_quality_source(const Image& rgba,const Image& native,unsigned factor,
                                bool preserve_alpha,Image& output) {
    if((factor!=2u&&factor!=4u)||!valid(native)||!valid(rgba)||rgba.format!=source_rgba8||
       rgba.width!=native.width*factor||rgba.height!=native.height*factor||
       (!native.format.alpha&&!opaque(rgba))) return false;
    Image packed{rgba.width,rgba.height,native.format,{}};
    packed.pixels.resize(byte_size(packed.width,packed.height,packed.format));
    const auto f=native.format;
    const auto channels=f.red|f.green|f.blue|f.alpha;
    const NativePacking packing(f);
    for(unsigned y=0;y<packed.height;++y) for(unsigned x=0;x<packed.width;++x) {
        const auto parent=pixel(native,x/factor,y/factor);
        auto value=packing(pixel(rgba,x,y))|(parent&~channels);
        if(preserve_alpha) value=(value&~f.alpha)|(parent&f.alpha);
        pixel(packed,x,y,value);
    }
    output=std::move(packed);
    return true;
}
inline bool reconstruct_cells(const Image& source,unsigned factor,CellGrid grid,Image& output) {
    if(!grid.columns||!grid.rows||grid.columns>32u||grid.rows>32u||
       source.width%grid.columns||source.height%grid.rows) return false;
    std::vector<image_reconstruction::Cell> cells;
    if(grid!=CellGrid{}) {
        const auto cw=source.width/grid.columns,ch=source.height/grid.rows;
        if(!cw||!ch) return false;
        cells.reserve(static_cast<std::size_t>(grid.columns)*grid.rows);
        for(unsigned row=0;row<grid.rows;++row) for(unsigned column=0;column<grid.columns;++column)
            cells.push_back({static_cast<int>(column*cw),static_cast<int>(row*ch),
                             static_cast<int>(cw),static_cast<int>(ch)});
    }
    return image_reconstruction::upscale(source,static_cast<int>(factor),output,
                                         image_reconstruction::Alpha::preserve_parent,cells);
}

// Reconstruct each added level directly from original pixels. An authored 2x
// master remains exact at its native level. Every pre-existing lower mip is
// copied byte-for-byte, and unknown animation atlases can only use that master.
inline bool upgrade_quality_chain(const std::vector<Image>& native,bool mipmapped,
                                   std::vector<Image>& output,const AssetPolicy& policy,
                                   bool allow_alpha=true,const Image* original=nullptr,
                                   const Image* master=nullptr,DetailSource* used=nullptr,
                                   unsigned requested=4u) {
    if(!policy.eligible||native.empty()||native.size()>12u||(!mipmapped&&native.size()!=1u)) return false;
    for(std::size_t level=0;level<native.size();++level) {
        if(!valid(native[level])||native[level].format!=native[0].format) return false;
        if(level&&(native[level].width!=std::max(1u,native[level-1u].width/2u)||
                   native[level].height!=std::max(1u,native[level-1u].height/2u))) return false;
    }
    const auto& base=native[0];
    const unsigned factor=quality_factor(requested,false,base.width,base.height);
    if(!factor||(!allow_alpha&&!opaque(base))) return false;
    const bool original_ok=original&&source_matches_native(base,*original);
    Image exact_master;
    const bool master_ok=original_ok&&master&&(allow_alpha||opaque(*master))&&
                         pack_source(*master,base,exact_master,false);
    if(!policy.filter&&!master_ok) return false;
    const unsigned actual=policy.filter?factor:2u;
    const auto& input=master_ok?*master:(original_ok?*original:base);
    if(!allow_alpha&&!opaque(input)) return false;
    const auto selected=master_ok?DetailSource::Master:(original_ok?DetailSource::Original:DetailSource::Native);
    const auto build=[&](unsigned level_factor,Image& packed) {
        if(master_ok&&level_factor==2u) { packed=exact_master; return true; }
        Image rgba;
        const unsigned reconstruction_factor=master_ok?level_factor/2u:level_factor;
        return reconstruct_cells(input,reconstruction_factor,policy.grid,rgba)&&
               pack_quality_source(rgba,base,level_factor,!master_ok,packed);
    };
    std::vector<Image> result;
    result.reserve(native.size()+2u);
    Image high;
    if(!build(actual,high)) return false;
    result.push_back(std::move(high));
    if(mipmapped) {
        if(actual==4u) {
            Image middle;
            if(!build(2u,middle)) return false;
            result.push_back(std::move(middle));
        }
        result.insert(result.end(),native.begin(),native.end());
    }
    output=std::move(result);
    if(used) *used=selected;
    return true;
}
} // namespace fw031::texture_hd
