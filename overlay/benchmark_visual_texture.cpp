// Local, read-only owner-data audit. Inputs are never copied into the project.
// Usage: benchmark_visual_texture <originals-root> <path-tab-width-tab-height.tsv>
// Measures CPU preprocessing with resident source pixels, NOT gameplay/FPS or
// DirectDraw allocations. The TSV is an inventory of the owner's installed PPMs.
#include "fw_visual_texture_source.h"
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <sstream>

namespace hd=fw031::texture_hd;
namespace fs=std::filesystem;
using Clock=std::chrono::steady_clock;
struct Entry { std::string path; int width=0,height=0; };
struct Stats {
    std::uint64_t files=0,eligible=0,filter_policy=0,success=0,alpha=0,small4=0;
    std::uint64_t pairs=0,masters=0,originals=0,native_fallback=0,unclassified=0;
};
static double milliseconds(Clock::time_point from) {
    return std::chrono::duration<double,std::milli>(Clock::now()-from).count();
}
static bool read(const fs::path& path,std::string& bytes) {
    std::ifstream in(path,std::ios::binary|std::ios::ate);
    if(!in) return false;
    const auto size=in.tellg();
    if(size<=0||size>static_cast<std::streamoff>(hd::source_file_limit)) return false;
    bytes.resize(static_cast<std::size_t>(size));
    in.seekg(0);
    return static_cast<bool>(in.read(bytes.data(),static_cast<std::streamsize>(bytes.size())));
}
static hd::Image packed(const hd::Image& source,hd::Format format) {
    hd::Image result{source.width,source.height,format,{}};
    result.pixels.resize(hd::byte_size(result.width,result.height,format));
    const hd::NativePacking pack(format);
    for(std::uint32_t y=0;y<source.height;++y) for(std::uint32_t x=0;x<source.width;++x)
        hd::pixel(result,x,y,pack(hd::pixel(source,x,y)));
    return result;
}
static std::string family(std::string_view path) {
    if(path.starts_with("export/pows/")) return "models";
    if(path.starts_with("export/terrain/")) return "terrain";
    if(path.starts_with("sprites/effects/")) return "effects";
    if(path=="sprites/icons/retrieval.ppm") return "retrieval";
    return "other";
}
int main(int argc,char** argv) {
    if(argc!=3) { std::cerr<<"Usage: benchmark_visual_texture original-root dimensions.tsv\n"; return 2; }
    const fs::path root=argv[1];
    std::ifstream inventory(argv[2]);
    if(!inventory) return 2;
    std::map<std::string,Entry> entries;
    std::string line;
    while(std::getline(inventory,line)) {
        std::istringstream row(line);
        Entry entry;
        if(!std::getline(row,entry.path,'\t')||!(row>>entry.width>>entry.height)) return 3;
        entries.emplace(entry.path,std::move(entry));
    }
    std::map<std::string,Stats> groups;
    std::uint64_t decoded=0,decoded_alpha=0,baseline_files=0,changed_pixels=0,compared_pixels=0;
    std::uint64_t alpha_coverage_errors=0,master_pixel_errors=0,master_compared_pixels=0,baseline_master_error=0;
    std::uint64_t pairs_large_rgb_difference=0,pairs_large_alpha_difference=0,pair_pixels=0;
    long double pair_rgb_difference=0,pair_alpha_difference=0;
    double read_ms=0,decode_ms=0,baseline_ms=0,new_same_files_ms=0,new_all_ms=0;
    double max_pair_rgb_mae=0,max_pair_alpha_mae=0;
    std::string max_pair_rgb_path,max_pair_alpha_path;
    std::uint64_t checksum=1469598103934665603ull;
    for(const auto& [key,entry]:entries) {
        std::string bytes;
        auto began=Clock::now();
        const bool got=read(root/entry.path,bytes);
        read_ms+=milliseconds(began);
        hd::Image original;
        bool alpha=false;
        began=Clock::now();
        const bool parsed=got&&hd::source_ppm(bytes,entry.width,entry.height,original,false,&alpha);
        decode_ms+=milliseconds(began);
        if(!parsed) { std::cerr<<"Decoder failed: "<<entry.path<<'\n'; return 4; }
        ++decoded;
        if(alpha) ++decoded_alpha;
        auto& stats=groups[family(entry.path)];
        ++stats.files;
        const bool has_transparency=!hd::opaque(original);
        if(has_transparency) ++stats.alpha;
        const auto slash=entry.path.find_last_of('/');
        const auto directory=entry.path.substr(0,slash+1u),name=entry.path.substr(slash+1u);
        const auto policy=hd::asset_policy(directory,name);
        if(!policy.eligible) continue;
        ++stats.eligible;
        if(policy.filter) ++stats.filter_policy;
        if(entry.width==4&&entry.height==4) ++stats.small4;
        const hd::Format format=alpha?hd::Format{16,0xf00,0xf0,0xf,0xf000}:hd::Format{16,0xf800,0x7e0,0x1f,0};
        const auto native=packed(original,format);
        hd::Image master;
        const auto master_name=hd::master_name(name);
        if(!master_name.empty()) {
            const auto found=entries.find(directory+master_name);
            if(found!=entries.end()) {
                const auto& full=found->second;
                std::string full_bytes;
                bool full_alpha=false;
                if(full.width!=entry.width*2||full.height!=entry.height*2||!read(root/full.path,full_bytes)||
                   !hd::source_ppm(full_bytes,full.width,full.height,master,false,&full_alpha)||full_alpha!=alpha) {
                    std::cerr<<"Master identity/dimension/type failed: "<<entry.path<<'\n'; return 5;
                }
                ++stats.pairs;
                long double rgb_error=0,alpha_error=0;
                for(std::uint32_t y=0;y<original.height;++y) for(std::uint32_t x=0;x<original.width;++x) {
                    const auto low=hd::pixel(original,x,y);
                    std::array<std::uint32_t,4> high{hd::pixel(master,x*2u,y*2u),hd::pixel(master,x*2u+1u,y*2u),
                        hd::pixel(master,x*2u,y*2u+1u),hd::pixel(master,x*2u+1u,y*2u+1u)};
                    unsigned coverage=0;
                    for(auto p:high) coverage+=p>>24u;
                    const auto la=low>>24u;
                    alpha_error+=std::abs(static_cast<double>(coverage)/4.0-static_cast<double>(la));
                    for(unsigned shift:{16u,8u,0u}) {
                        unsigned sum=0;
                        for(auto p:high) sum+=((p>>shift)&255u)*(p>>24u);
                        // Compare premultiplied downsampling to avoid attributing
                        // arbitrary invisible RGB to a change in visible artwork.
                        rgb_error+=std::abs(static_cast<double>(sum)/(4.0*255.0)-
                            static_cast<double>(((low>>shift)&255u)*la)/255.0);
                    }
                }
                const auto pixels=static_cast<std::uint64_t>(original.width)*original.height;
                pair_pixels+=pixels;
                pair_rgb_difference+=rgb_error; pair_alpha_difference+=alpha_error;
                const auto rgb_mae=static_cast<double>(rgb_error)/static_cast<double>(pixels*3u);
                const auto alpha_mae=static_cast<double>(alpha_error)/static_cast<double>(pixels);
                if(rgb_mae>max_pair_rgb_mae) { max_pair_rgb_mae=rgb_mae; max_pair_rgb_path=entry.path; }
                if(alpha_mae>max_pair_alpha_mae) { max_pair_alpha_mae=alpha_mae; max_pair_alpha_path=entry.path; }
                if(rgb_mae>20.0) ++pairs_large_rgb_difference;
                if(alpha_mae>20.0) ++pairs_large_alpha_difference;
            }
        }
        hd::Image baseline;
        const bool old_policy=!policy.effect&&entry.width>=8&&entry.height>=8&&!has_transparency;
        if(old_policy) {
            began=Clock::now();
            if(!hd::expand_opaque(native,baseline)) return 6;
            baseline_ms+=milliseconds(began);
            ++baseline_files;
        }
        const std::vector<hd::Image> chain{native};
        std::vector<hd::Image> result;
        hd::DetailSource selected=hd::DetailSource::Native;
        began=Clock::now();
        const bool upgraded=hd::upgrade_chain_from_sources(chain,false,result,policy,true,&original,
            master.pixels.empty()?nullptr:&master,&selected);
        const double elapsed=milliseconds(began);
        new_all_ms+=elapsed;
        if(old_policy) new_same_files_ms+=elapsed;
        if(!upgraded) {
            if(!policy.filter&&master.pixels.empty()) { ++stats.unclassified; continue; }
            std::cerr<<"Unexpected policy failure: "<<entry.path<<'\n'; return 7;
        }
        ++stats.success;
        if(selected==hd::DetailSource::Master) ++stats.masters;
        else if(selected==hd::DetailSource::Original) ++stats.originals;
        else ++stats.native_fallback;
        const auto& high=result[0];
        const hd::NativePacking pack(format);
        for(std::uint32_t y=0;y<high.height;++y) for(std::uint32_t x=0;x<high.width;++x) {
            const auto value=hd::pixel(high,x,y);
            checksum=(checksum^value)*1099511628211ull;
            if(selected==hd::DetailSource::Master) {
                const auto expected=pack(hd::pixel(master,x,y));
                if(value!=expected) ++master_pixel_errors;
                if(old_policy) {
                    ++master_compared_pixels;
                    const auto old=hd::pixel(baseline,x,y);
                    for(auto mask:{format.red,format.green,format.blue})
                        baseline_master_error+=static_cast<unsigned>(std::abs(hd::decode(old,mask)-hd::decode(expected,mask)));
                }
            } else if((value&format.alpha)!=(hd::pixel(native,x/2u,y/2u)&format.alpha)) ++alpha_coverage_errors;
            if(old_policy) {
                ++compared_pixels;
                if(value!=hd::pixel(baseline,x,y)) ++changed_pixels;
            }
        }
    }
    std::cout<<std::fixed<<std::setprecision(4)<<"{\n  \"decoded\": "<<decoded<<", \"p7\": "<<decoded_alpha<<",\n  \"groups\": {\n";
    bool first=true;
    for(const auto& [name,s]:groups) {
        if(!first) std::cout<<",\n";
        first=false;
        std::cout<<"    \""<<name<<"\": {\"files\": "<<s.files<<", \"alpha\": "<<s.alpha
            <<", \"eligible\": "<<s.eligible<<", \"filter_policy\": "<<s.filter_policy<<", \"small4\": "<<s.small4
            <<", \"verified_pairs\": "<<s.pairs<<", \"success\": "<<s.success<<", \"masters\": "<<s.masters
            <<", \"originals\": "<<s.originals<<", \"native_fallback\": "<<s.native_fallback
            <<", \"unclassified_fallback\": "<<s.unclassified<<"}";
    }
    std::cout<<"\n  },\n  \"baseline_files\": "<<baseline_files<<", \"compared_pixels\": "<<compared_pixels
        <<", \"changed_pixels\": "<<changed_pixels<<",\n  \"alpha_coverage_errors\": "<<alpha_coverage_errors
        <<", \"master_pixel_errors\": "<<master_pixel_errors<<",\n  \"master_baseline_rgb_mae\": "
        <<(master_compared_pixels?static_cast<double>(baseline_master_error)/static_cast<double>(master_compared_pixels*3u):0.0)
        <<", \"master_baseline_compared_pixels\": "<<master_compared_pixels
        <<",\n  \"pair_downsample_rgb_mae\": "<<static_cast<double>(pair_rgb_difference/static_cast<long double>(pair_pixels*3u))
        <<", \"pair_downsample_alpha_mae\": "<<static_cast<double>(pair_alpha_difference/static_cast<long double>(pair_pixels))
        <<",\n  \"max_pair_rgb_mae\": "<<max_pair_rgb_mae<<", \"max_pair_rgb_path\": \""<<max_pair_rgb_path
        <<"\",\n  \"max_pair_alpha_mae\": "<<max_pair_alpha_mae<<", \"max_pair_alpha_path\": \""<<max_pair_alpha_path
        <<"\",\n  \"pairs_rgb_mae_above20\": "<<pairs_large_rgb_difference
        <<", \"pairs_alpha_mae_above20\": "<<pairs_large_alpha_difference
        <<",\n  \"milliseconds\": {\"read_all_sources\": "<<read_ms<<", \"decode_all_sources\": "<<decode_ms
        <<", \"old_opaque_baseline\": "<<baseline_ms<<", \"new_same_population\": "<<new_same_files_ms
        <<", \"new_all_policy\": "<<new_all_ms<<"},\n  \"checksum\": "<<checksum<<"\n}\n";
    return alpha_coverage_errors||master_pixel_errors?8:0;
}
