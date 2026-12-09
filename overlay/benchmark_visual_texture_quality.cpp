// Local, read-only owner-data audit. Never commit or upload the input PPMs.
// Usage: benchmark_visual_texture_quality <originals-root> <dimensions.tsv>
// Reports CPU preparation with resident pixels, separately from file IO,
// decoding and validation. These are NOT frame times or DirectDraw timings.
// Native base pixels are independently packed from actual source files. Lower
// mip levels are deterministic fixtures: their byte preservation is audited,
// without claiming that these fixtures are the installed driver's cached mips.
#include "fw_visual_texture_quality.h"
#include <bit>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <sstream>
#include <stdexcept>

namespace hd=fw031::texture_hd;
namespace fs=std::filesystem;
using Clock=std::chrono::steady_clock;
struct Entry {std::string path;int width=0,height=0;};
struct Stats {
    std::uint64_t files=0,eligible=0,filter=0,success=0,alpha=0;
    std::uint64_t master=0,original=0,native=0,retained=0,high4=0,high2=0;
    std::uint64_t native_pixels=0,legacy_pixels=0,quality_pixels=0;
    double legacy_ms=0,quality_ms=0;
};
static std::uint64_t checks=0;
static void check(bool result,const std::string& path,const char* message) {
    ++checks;
    if(!result) throw std::runtime_error(path+": "+message);
}
static double milliseconds(Clock::time_point from) {
    return std::chrono::duration<double,std::milli>(Clock::now()-from).count();
}
static bool read_file(const fs::path& path,std::string& bytes) {
    std::ifstream input(path,std::ios::binary|std::ios::ate);
    if(!input) return false;
    const auto size=input.tellg();
    if(size<=0||size>static_cast<std::streamoff>(hd::source_file_limit)) return false;
    bytes.resize(static_cast<std::size_t>(size));input.seekg(0);
    return static_cast<bool>(input.read(bytes.data(),static_cast<std::streamsize>(bytes.size())));
}
static std::uint32_t reference_channel(unsigned byte,std::uint32_t mask) {
    if(!mask) return 0;
    const auto count=static_cast<unsigned>(std::popcount(mask));
    return ((byte>>(8u-count))<<static_cast<unsigned>(std::countr_zero(mask)))&mask;
}
static std::uint32_t reference_pack(std::uint32_t rgba,hd::Format format) {
    return reference_channel((rgba>>16u)&255u,format.red)|
        reference_channel((rgba>>8u)&255u,format.green)|reference_channel(rgba&255u,format.blue)|
        reference_channel(rgba>>24u,format.alpha);
}
static std::uint32_t reserved_mask(hd::Format format) {
    return (format.bits==16u?0xffffu:0xffffffffu)&~(format.red|format.green|format.blue|format.alpha);
}
static hd::Image native_copy(const hd::Image& source,hd::Format format) {
    hd::Image result{source.width,source.height,format,{}};
    result.pixels.resize(hd::byte_size(result.width,result.height,format));
    const auto reserved=reserved_mask(format);
    for(unsigned y=0;y<source.height;++y) for(unsigned x=0;x<source.width;++x) {
        // Vary unused bits spatially, so copying a fixed padding value fails.
        const auto pattern=(x*0x3d17u+y*0x91e5u+0xa75b39d1u)*0x45d9f3bu;
        hd::pixel(result,x,y,reference_pack(hd::pixel(source,x,y),format)|(pattern&reserved));
    }
    return result;
}
static std::vector<hd::Image> fixture_mips(hd::Image base) {
    std::vector<hd::Image> result;result.push_back(std::move(base));
    while(result.back().width>1u||result.back().height>1u) {
        const auto& parent=result.back();
        hd::Image mip{std::max(1u,parent.width/2u),std::max(1u,parent.height/2u),parent.format,{}};
        mip.pixels.resize(hd::byte_size(mip.width,mip.height,mip.format));
        for(unsigned y=0;y<mip.height;++y) for(unsigned x=0;x<mip.width;++x)
            hd::pixel(mip,x,y,hd::pixel(parent,x*2u,y*2u));
        result.push_back(std::move(mip));
    }
    return result;
}
static std::string family(std::string_view path) {
    if(path.starts_with("export/pows/")) return "models";
    if(path.starts_with("export/terrain/")) return "terrain";
    if(path.starts_with("sprites/effects/")) return "effects";
    if(path=="sprites/icons/retrieval.ppm") return "retrieval";
    return "other";
}
static std::uint64_t hash_bytes(std::uint64_t value,const std::vector<std::uint8_t>& bytes) {
    for(const auto byte:bytes) value=(value^byte)*1099511628211ull;
    return value;
}
static std::uint64_t hash_chain(const std::vector<hd::Image>& images) {
    std::uint64_t value=1469598103934665603ull;
    for(const auto& image:images) value=hash_bytes(value,image.pixels);
    return value;
}
static double percentile(std::vector<double> samples,double fraction) {
    if(samples.empty()) return 0;
    std::sort(samples.begin(),samples.end());
    const auto index=static_cast<std::size_t>(static_cast<double>(samples.size()-1u)*fraction);
    return samples[index];
}
int main(int argc,char** argv) {
    if(argc!=3) {std::cerr<<"Usage: benchmark_visual_texture_quality original-root dimensions.tsv\n";return 2;}
    try {
        const fs::path root=argv[1];
        std::ifstream inventory(argv[2]);
        if(!inventory) return 2;
        std::map<std::string,Entry> entries;
        std::string line;
        while(std::getline(inventory,line)) {
            std::istringstream row(line);Entry entry;
            if(!std::getline(row,entry.path,'\t')||!(row>>entry.width>>entry.height)) return 3;
            check(entries.emplace(entry.path,entry).second,entry.path,"duplicate inventory path");
        }
        const std::array<hd::Format,6> formats{{
            {16,0xf800,0x7e0,0x1f,0},{16,0x7c00,0x3e0,0x1f,0},
            {32,0xff0000,0xff00,0xff,0},{16,0xf00,0xf0,0xf,0xf000},
            {16,0x7c00,0x3e0,0x1f,0x8000},{32,0xff0000,0xff00,0xff,0xff000000}}};
        std::array<std::uint64_t,6> format_files{};
        std::map<std::string,Stats> groups;
        std::uint64_t decoded=0,p7=0,masters=0,original_packed_pixels=0,highest_pixels_checked=0;
        std::uint64_t native_mip_bytes_checked=0,master_pixels_checked=0,reserved_pixels_checked=0;
        std::uint64_t alpha_pixels_checked=0,legacy_high_pixels_compared=0,changed_middle_pixels=0;
        std::uint64_t checksum=1469598103934665603ull;
        double read_ms=0,decode_ms=0,fixture_ms=0,validation_ms=0,legacy_ms=0,quality_ms=0;
        std::vector<double> quality_times;
        for(const auto& [key,entry]:entries) {
            (void)key;
            std::string bytes;auto began=Clock::now();
            const bool got=read_file(root/entry.path,bytes);read_ms+=milliseconds(began);
            hd::Image original;bool has_alpha=false;began=Clock::now();
            const bool parsed=got&&hd::source_ppm(bytes,entry.width,entry.height,original,false,&has_alpha);
            decode_ms+=milliseconds(began);check(parsed,entry.path,"original PPM decoding failed");
            ++decoded;if(has_alpha) ++p7;
            auto& stats=groups[family(entry.path)];++stats.files;
            if(!hd::opaque(original)) ++stats.alpha;
            const auto slash=entry.path.find_last_of('/');
            const auto directory=entry.path.substr(0,slash+1u),name=entry.path.substr(slash+1u);
            const auto policy=hd::asset_policy(directory,name);
            if(!policy.eligible) continue;
            ++stats.eligible;if(policy.filter) ++stats.filter;
            check(entry.width>=4&&entry.height>=4&&entry.width<=1024&&entry.height<=1024&&
                  (entry.width&(entry.width-1))==0&&(entry.height&(entry.height-1))==0,
                  entry.path,"eligible source is outside the runtime dimension policy");
            hd::Image master;
            const auto full_name=hd::master_name(name);
            if(!full_name.empty()) {
                const auto found=entries.find(directory+full_name);
                if(found!=entries.end()) {
                    const auto& full=found->second;std::string full_bytes;bool full_alpha=false;
                    began=Clock::now();const bool full_got=read_file(root/full.path,full_bytes);read_ms+=milliseconds(began);
                    began=Clock::now();
                    const bool full_parsed=full_got&&hd::source_ppm(full_bytes,full.width,full.height,master,false,&full_alpha);
                    decode_ms+=milliseconds(began);
                    check(full_parsed&&full.width==entry.width*2&&full.height==entry.height*2&&full_alpha==has_alpha,
                          entry.path,"authored master dimensions/type disagree with the original");
                    ++masters;
                }
            }
            began=Clock::now();
            const auto fi=static_cast<std::size_t>((stats.eligible-1u)%3u)+(has_alpha?3u:0u);
            const auto format=formats[fi];++format_files[fi];
            const auto native=fixture_mips(native_copy(original,format));
            const auto native_hash=hash_chain(native);
            original_packed_pixels+=static_cast<std::uint64_t>(original.width)*original.height;
            fixture_ms+=milliseconds(began);
            std::vector<hd::Image> legacy,result;
            hd::DetailSource old_used=hd::DetailSource::Native,used=hd::DetailSource::Native;
            const auto* master_ptr=master.pixels.empty()?nullptr:&master;
            began=Clock::now();
            const bool old_ok=hd::upgrade_chain_from_sources(native,true,legacy,policy,true,&original,master_ptr,&old_used);
            const double old_elapsed=milliseconds(began);legacy_ms+=old_elapsed;stats.legacy_ms+=old_elapsed;
            const auto requested=hd::quality_factor(2,true,original.width,original.height);
            began=Clock::now();
            const bool upgraded=hd::upgrade_quality_chain(native,true,result,policy,true,&original,master_ptr,&used,requested);
            const double elapsed=milliseconds(began);quality_ms+=elapsed;stats.quality_ms+=elapsed;
            quality_times.push_back(elapsed);began=Clock::now();
            check(old_ok==upgraded,entry.path,"quality unexpectedly changed source eligibility");
            check(hash_chain(native)==native_hash,entry.path,"processing modified the supplied native mip bytes");
            if(!upgraded) {
                check(!policy.filter&&!master_ptr&&result.empty(),entry.path,"unexpected quality reconstruction failure");
                ++stats.retained;validation_ms+=milliseconds(began);continue;
            }
            ++stats.success;
            check(used==old_used,entry.path,"quality changed the authenticated source selection");
            if(used==hd::DetailSource::Master) ++stats.master;
            else if(used==hd::DetailSource::Original) ++stats.original;
            else ++stats.native;
            const auto& base=native[0];const auto& high=result[0];
            const auto factor=high.width/base.width;
            check(factor==(policy.filter?requested:2u)&&high.height==base.height*factor,
                  entry.path,"wrong quality dimensions or unknown atlas was filtered");
            if(factor==4u) ++stats.high4;else ++stats.high2;
            stats.native_pixels+=static_cast<std::uint64_t>(base.width)*base.height;
            stats.legacy_pixels+=static_cast<std::uint64_t>(legacy[0].width)*legacy[0].height;
            stats.quality_pixels+=static_cast<std::uint64_t>(high.width)*high.height;
            const std::size_t added=factor==4u?2u:1u;
            check(result.size()==native.size()+added,entry.path,"wrong number of added mip levels");
            std::uint64_t exact_extra=0;
            for(std::size_t level=0;level<added;++level) exact_extra+=result[level].pixels.size();
            check(exact_extra==hd::extra_texture_bytes(base.width,base.height,format,true,factor),
                  entry.path,"mip-chain memory accounting disagrees with actual pixels");
            for(std::size_t level=0;level<native.size();++level) {
                const auto& kept=result[level+added];const auto& before=native[level];
                check(kept.width==before.width&&kept.height==before.height&&kept.format==before.format&&
                      kept.pixels==before.pixels,entry.path,"a supplied lower mip changed");
                native_mip_bytes_checked+=before.pixels.size();
            }
            const auto reserved=reserved_mask(format);
            for(unsigned y=0;y<high.height;++y) for(unsigned x=0;x<high.width;++x) {
                const auto value=hd::pixel(high,x,y),parent=hd::pixel(base,x/factor,y/factor);
                checksum=(checksum^value)*1099511628211ull;++highest_pixels_checked;
                if(reserved) {++reserved_pixels_checked;check((value&reserved)==(parent&reserved),entry.path,"native reserved bits changed");}
                if(format.alpha) {
                    const auto expected=used==hd::DetailSource::Master?
                        reference_pack(hd::pixel(master,x/(factor/2u),y/(factor/2u)),format):parent;
                    ++alpha_pixels_checked;check((value&format.alpha)==(expected&format.alpha),entry.path,"parent alpha coverage changed");
                }
            }
            const auto& middle=result[added-1u];
            for(unsigned y=0;y<middle.height;++y) for(unsigned x=0;x<middle.width;++x) {
                const auto value=hd::pixel(middle,x,y);++legacy_high_pixels_compared;
                if(value!=hd::pixel(legacy[0],x,y)) ++changed_middle_pixels;
                if(used==hd::DetailSource::Master) {
                    const auto expected=reference_pack(hd::pixel(master,x,y),format)|
                        (hd::pixel(base,x/2u,y/2u)&reserved);
                    ++master_pixels_checked;check(value==expected,entry.path,"authored 2x master pixels changed");
                }
            }
            validation_ms+=milliseconds(began);
            if(decoded%256u==0u)
                std::cerr<<"Audited "<<decoded<<'/'<<entries.size()<<" files; resident quality CPU "
                         <<std::fixed<<std::setprecision(1)<<quality_ms/1000.0<<" s\n";
        }
        std::cout<<std::fixed<<std::setprecision(4)<<"{\n  \"scope\": \"actual PPM pixels; assigned supported packed formats; fixture lower mips; no GPU or FPS measurement\",\n"
            <<"  \"decoded\": "<<decoded<<", \"p7\": "<<p7<<", \"authored_pairs\": "<<masters<<",\n  \"groups\": {\n";
        bool first=true;
        for(const auto& [name,s]:groups) {
            if(!first) std::cout<<",\n";
            first=false;
            std::cout<<"    \""<<name<<"\": {\"files\": "<<s.files<<", \"eligible\": "<<s.eligible
                <<", \"filter_policy\": "<<s.filter<<", \"transparent_files\": "<<s.alpha<<", \"success\": "<<s.success
                <<", \"master\": "<<s.master<<", \"original\": "<<s.original<<", \"native_source_fallback\": "<<s.native
                <<", \"retained_unknown_atlas\": "<<s.retained<<", \"highest4x\": "<<s.high4<<", \"highest2x\": "<<s.high2
                <<", \"native_top_pixels\": "<<s.native_pixels<<", \"legacy2x_top_pixels\": "<<s.legacy_pixels
                <<", \"quality_top_pixels\": "<<s.quality_pixels<<", \"resident_legacy_ms\": "<<s.legacy_ms
                <<", \"resident_quality_ms\": "<<s.quality_ms<<"}";
        }
        std::cout<<"\n  },\n  \"packed_format_files_rgb565_rgb555_xrgb8888_argb4444_argb1555_argb8888\": [";
        for(std::size_t i=0;i<format_files.size();++i) {if(i) std::cout<<", ";std::cout<<format_files[i];}
        std::cout<<"],\n  \"invariants\": {\"checks\": "<<checks<<", \"failures\": 0, \"original_packed_pixels\": "<<original_packed_pixels
            <<", \"highest_pixels_checked\": "<<highest_pixels_checked<<", \"native_mip_bytes_preserved\": "<<native_mip_bytes_checked
            <<", \"exact_master_pixels_checked\": "<<master_pixels_checked<<", \"reserved_pixels_checked\": "<<reserved_pixels_checked
            <<", \"parent_alpha_pixels_checked\": "<<alpha_pixels_checked<<", \"legacy_middle_pixels_compared\": "<<legacy_high_pixels_compared
            <<", \"changed_middle_pixels\": "<<changed_middle_pixels<<"},\n  \"milliseconds\": {\"file_read\": "<<read_ms
            <<", \"source_decode\": "<<decode_ms<<", \"fixture_preparation\": "<<fixture_ms<<", \"resident_legacy2x\": "<<legacy_ms
            <<", \"resident_quality\": "<<quality_ms<<", \"validation\": "<<validation_ms
            <<", \"quality_per_file_median\": "<<percentile(quality_times,.5)<<", \"quality_per_file_p95\": "<<percentile(quality_times,.95)
            <<", \"quality_per_file_max\": "<<percentile(quality_times,1.)<<"},\n  \"checksum_fnv64\": \""
            <<std::hex<<std::setw(16)<<std::setfill('0')<<checksum<<"\"\n}\n";
        return 0;
    } catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 4;}
}
