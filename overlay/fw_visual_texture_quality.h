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
inline bool reconstruct_cells(const Image& source,unsigned factor,CellGrid grid,Image& output,
                              image_reconstruction::Alpha alpha=image_reconstruction::Alpha::preserve_parent) {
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
                                         alpha,cells);
}


// Verified nonoverlapping rectangular effect atlas. Reconstruct each
// frame with the same cubic kernel used for a standalone texture.
// Replicate the closest texel at the frame's own edge, rather than
// replacing every blocked sample with the footprint's center.
inline bool reconstruct_effect_frames(const Image& source,unsigned factor,CellGrid grid,Image& output) {
    if(!valid(source)||(factor!=2u&&factor!=4u)||
       source.width>1024u||source.height>1024u||
       source.width>2048u/factor||source.height>2048u/factor||
       (grid!=CellGrid{2,2}&&grid!=CellGrid{4,4})||
       source.width%grid.columns||source.height%grid.rows) return false;
    const auto cw=source.width/grid.columns,ch=source.height/grid.rows;
    Image result{source.width*factor,source.height*factor,source_rgba8,{}};
    result.pixels.resize(byte_size(result.width,result.height,result.format));
    Image frame{cw,ch,source.format,{}};
    frame.pixels.resize(byte_size(cw,ch,source.format));
    const auto input_row=byte_size(cw,1,source.format);
    const auto output_row=byte_size(cw*factor,1,source_rgba8);
    const auto input_stride=byte_size(source.width,1,source.format);
    const auto output_stride=byte_size(result.width,1,source_rgba8);
    for(unsigned row=0;row<grid.rows;++row) for(unsigned column=0;column<grid.columns;++column) {
        for(unsigned y=0;y<ch;++y)
            std::memcpy(frame.pixels.data()+y*input_row,
                source.pixels.data()+(row*ch+y)*input_stride+column*input_row,input_row);
        Image high;
        if(!image_reconstruction::upscale(frame,static_cast<int>(factor),high,
                image_reconstruction::Alpha::preserve_parent)) return false;
        for(unsigned y=0;y<ch*factor;++y)
            std::memcpy(result.pixels.data()+(row*ch*factor+y)*output_stride+column*output_row,
                high.pixels.data()+y*output_row,output_row);
    }
    output=std::move(result);
    return true;
}

// Smoke-only alpha reconstruction. The packed parent has an eight-bit
// alpha channel, so each 2x/4x block can preserve its exact native alpha
// sum, with no opacity added to fully transparent parent texels.
// The cubic result already obeys the verified atlas cell boundaries.
// RGB and native reserved bits are not modified by this adjustment.
inline bool has_full_alpha(Format f) {
    return f.alpha!=0u&&(f.alpha>>shift(f.alpha))==255u;
}
inline constexpr unsigned smoke_alpha_delta=24u;
inline bool constrain_smoke_alpha(Image& rgba,const Image& parent,unsigned factor) {
    if((factor!=2u&&factor!=4u)||!valid(rgba)||!valid(parent)||
       rgba.format!=source_rgba8||!has_full_alpha(parent.format)||
       rgba.width!=parent.width*factor||rgba.height!=parent.height*factor) return false;
    const unsigned count=factor*factor;
    for(unsigned y=0;y<parent.height;++y) for(unsigned x=0;x<parent.width;++x) {
        const unsigned alpha=(pixel(parent,x,y)&parent.format.alpha)>>shift(parent.format.alpha);
        const unsigned low=alpha==255u?255u:alpha>smoke_alpha_delta?alpha-smoke_alpha_delta:0u;
        const unsigned high=alpha==0u?0u:std::min(255u,alpha+smoke_alpha_delta);
        std::array<unsigned,16> values{};
        unsigned sum=0;
        for(unsigned i=0;i<count;++i) {
            const unsigned v=pixel(rgba,x*factor+i%factor,y*factor+i/factor)>>24u;
            values[i]=std::clamp(v,low,high);
            sum+=values[i];
        }
        const unsigned target=alpha*count;
        if(sum!=target) {
            const bool add=sum<target;
            unsigned remain=add?target-sum:sum-target;
            unsigned capacity=add?high*count-sum:sum-low*count;
            // Allocate the residual proportionally to remaining headroom.
            // At the last available sample the entire remainder fits.
            for(unsigned i=0;i<count&&remain;++i) {
                const unsigned room=add?high-values[i]:values[i]-low;
                if(!room) continue;
                const unsigned share=remain*room/capacity;
                values[i]=add?values[i]+share:values[i]-share;
                remain-=share;
                capacity-=room;
            }
        }
        for(unsigned i=0;i<count;++i) {
            const unsigned xx=x*factor+i%factor,yy=y*factor+i/factor;
            pixel(rgba,xx,yy,(pixel(rgba,xx,yy)&0x00ffffffu)|(values[i]<<24u));
        }
    }
    return true;
}

// Reconstruct each added level directly from original pixels. An authored 2x
// master remains exact at its native level. Every pre-existing lower mip is
// copied byte-for-byte, and unknown animation atlases can only use that master.
inline bool upgrade_quality_chain(const std::vector<Image>& native,bool mipmapped,
                                   std::vector<Image>& output,const AssetPolicy& policy,
                                   bool allow_alpha=true,const Image* original=nullptr,
                                   const Image* master=nullptr,DetailSource* used=nullptr,
                                   unsigned requested=4u,bool smooth_smoke=false,
                                   bool independent_effect_frames=false) {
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
        const auto& parent=master_ok?exact_master:base;
        const bool soften=smooth_smoke&&policy.smooth_smoke&&policy.filter&&
            policy.grid==CellGrid{4,4}&&allow_alpha&&has_full_alpha(parent.format)&&!opaque(parent);
        const auto alpha=soften?image_reconstruction::Alpha::reconstruct:
            image_reconstruction::Alpha::preserve_parent;
        const bool isolate=independent_effect_frames&&policy.effect&&policy.filter&&
            policy.independent_effect_frames&&!soften&&
            (policy.grid==CellGrid{2,2}||policy.grid==CellGrid{4,4});
        if(isolate) {
            if(!reconstruct_effect_frames(input,reconstruction_factor,policy.grid,rgba)) return false;
        } else if(!reconstruct_cells(input,reconstruction_factor,policy.grid,rgba,alpha)) return false;
        if(soften&&!constrain_smoke_alpha(rgba,parent,reconstruction_factor)) return false;
        return pack_quality_source(rgba,base,level_factor,!master_ok&&!soften,packed);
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
