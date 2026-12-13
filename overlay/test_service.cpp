#include "fw_service_rules.h"
#include "fw_service_atlas.h"
#include "test_service_layout.h"
#include "test_dossier_reopen.h"
#include <set>
#include <vector>

namespace {
namespace s=fw031::service;
namespace a=fw031::service::atlas;
namespace e=fw031::equipment;
namespace d=fw031::doctrine;
namespace x=fw031::extra;
using Record=std::array<std::uint8_t,e::allocation_size>;
void require(bool ok,int line) {
    if(!ok) {
        std::fprintf(stderr,"Service ribbon failure at line %d\n",line);
        std::exit(1);
    }
}
#define REQUIRE_RIBBON(test) require((test),__LINE__)

void check_awards() {
    fw031::Rules rules;
    rules.enabled=true;
    Record soldier{};
    auto* p=soldier.data();
    const auto list=[&]() {return s::rack_for(rules,p);};
    REQUIRE_RIBBON(s::rack_for(rules,nullptr).count==0&&list().count==0);
    for(const auto& op:fw031::platoon_campaign::missions)
        REQUIRE_RIBBON((s::mission_index(op.name)>=0)==!op.tutorial);
    for(const auto& code:s::mission_ids) {
        soldier.fill(0);
        const int index=s::mission_index(code);
        REQUIRE_RIBBON(index>=0&&fw031::campaign(code));
        const int id=s::mission_tile(index);
        REQUIRE_RIBBON(s::mission_for_tile(id)==index);
        s::credit(p,code);s::credit(p,code);
        REQUIRE_RIBBON(list().count==1&&list().ids[0]==id);
        const auto tip=s::describe(rules,id,p,"Test mission");
        REQUIRE_RIBBON(tip.starts_with(code)&&tip.size()<96);
        REQUIRE_RIBBON(tip.find(fw031::operations::pilot_id(code)?"FW:":"Test mission")!=std::string::npos);
        REQUIRE_RIBBON(s::describe(rules,id,p,"bad\nname").find("bad")==std::string::npos);
    }
    for(std::size_t i=0;i<s::campaigns.size();++i) {
        soldier.fill(0);
        const auto& c=s::campaigns[i];
        for(int j=0;j<c.length;++j) {
            REQUIRE_RIBBON(list().count==j);
            s::credit(p,s::mission_ids[static_cast<std::size_t>(c.first+j)]);
        }
        REQUIRE_RIBBON(list().count==c.length+1&&list().ids[0]==28+static_cast<int>(i));
    }
    soldier.fill(0);
    s::credit(p,"C1M2",true);
    REQUIRE_RIBBON(list().count==2&&list().ids[0]==3&&s::describe(rules,3,p).find("25%")!=std::string::npos);
    REQUIRE_RIBBON(e::read_word(p,0xb8)==0u);
    e::write_word(p,0xb8,fw031::pack(256u,0));
    REQUIRE_RIBBON(list().count==2);
    soldier.fill(0);
    e::write_word(p,0x80,99);
    e::write_word(p,0x7c,90000);
    e::write_word(p,e::service_offset,0x55ffffffu);
    REQUIRE_RIBBON(list().count==0);
    e::write_word(p,e::service_offset,0u);
    e::write_word(p,0xb8,fw031::pack(31u<<5,3));
    REQUIRE_RIBBON(list().count==5);
    s::credit(p,"C1M2");
    REQUIRE_RIBBON(list().count==5);
    e::write_word(p,0x98,1);e::write_word(p,0x9c,2);e::write_word(p,0xa0,1);
    const auto previous=s::rack_for(rules,p,{"C1M3","C2M2","junk"});
    REQUIRE_RIBBON(previous.count==6&&s::mission_bits(p)==1u);
    for(auto code:s::mission_ids) s::credit(p,code);
    REQUIRE_RIBBON(list().count==32);
    for(int k=0;k<8;++k) {
        for(int t=1;t<=3;++t) {
            if(k<6) {
                auto word=d::word(p);
                for(int n=0;n<(t==1?1:2);++n) word=d::increment(word,static_cast<d::Role>(k));
                e::write_word(p,d::offset,word);
            } else {
                const auto bit=1u<<(5+k-6+2*(t-1));
                e::write_word(p,x::awards_offset,x::pack(x::awards(e::read_word(p,x::awards_offset))|bit));
            }
            const auto current=list();
            const int id=current.ids[static_cast<std::size_t>(4+k)];
            REQUIRE_RIBBON(current.count==33+k&&id==32+k*3+t-1);
            const auto line=s::describe(rules,id,p);
            REQUIRE_RIBBON(line.find(d::tier_names[static_cast<std::size_t>(t)])!=std::string::npos&&line.size()<192);
        }
    }
    const auto full=list();
    REQUIRE_RIBBON(full.count==40);
    profile_test::exercise(p);
    std::set<int> unique;
    for(int i=0;i<full.count;++i) {
        const int id=full.ids[static_cast<std::size_t>(i)];
        REQUIRE_RIBBON(id>=0&&id<a::ribbons&&unique.insert(id).second);
        const auto text=s::describe(rules,id,p);
        REQUIRE_RIBBON(!text.empty()&&text.size()<192);
    }
    REQUIRE_RIBBON(s::describe(rules,34,p).ends_with("Inactive"));
    e::write_word(p,0x50,92);e::write_word(p,0x88,190);
    REQUIRE_RIBBON(s::describe(rules,34,p).ends_with("Active"));
    REQUIRE_RIBBON(s::describe(rules,-1,p).empty()&&s::describe(rules,56,p).empty());
    rules.enabled=false;
    REQUIRE_RIBBON(list().count==0&&s::describe(rules,34,p).empty());
    rules.enabled=true;
    soldier.fill(0);e::write_word(p,x::progress_offset,x::base_progress(30)|10u|(20u<<8));
    REQUIRE_RIBBON(list().count==2&&list().ids[0]==51&&list().ids[1]==55);
    e::write_word(p,x::progress_offset,0xffffffffu);
    REQUIRE_RIBBON(list().count==0);
}

void check_pixels() {
    REQUIRE_RIBBON(a::scale_for_percent(0)==1&&a::scale_for_percent(100)==1);
    REQUIRE_RIBBON(a::scale_for_percent(125)==2&&a::scale_for_percent(200)==2);
    REQUIRE_RIBBON(a::scale_for_percent(225)==3&&a::scale_for_percent(300)==3);
    REQUIRE_RIBBON(a::scale_for_percent(375)==4&&a::scale_for_percent(600)==4);
    REQUIRE_RIBBON(a::build(0).empty()&&a::build(a::max_scale+1).empty());
    REQUIRE_RIBBON(a::cell(-1,1).width==0&&a::cell(a::count,1).height==0);
    REQUIRE_RIBBON(s::art::pixels(-1,30,8).empty()&&s::art::pixels(a::count,12,10).empty());
    for(const auto& bar:s::art::detail::patterns) {
        int last=0;
        for(const auto& band:bar.bands) {
            if(!band.stop) break;
            REQUIRE_RIBBON(band.stop>last&&band.stop<30);
            last=band.stop;
        }
    }
    for(int scale=1;scale<=a::max_scale;++scale) {
        const auto image=a::build(scale);
        REQUIRE_RIBBON(image.size()==4u*a::dimension*a::dimension);
        std::vector<unsigned char> used(image.size()/4);
        std::set<std::uint64_t> hashes;
        for(int id=0;id<a::count;++id) {
            const auto box=a::cell(id,scale);
            const bool arrow=id>=a::ribbons;
            REQUIRE_RIBBON(box.width==(arrow?12:30)*scale&&box.height==(arrow?10:8)*scale);
            REQUIRE_RIBBON(box.x>=1&&box.y>=1&&box.x+box.width<a::dimension&&box.y+box.height<a::dimension);
            const auto pixels=s::art::pixels(id,box.width,box.height);
            REQUIRE_RIBBON(pixels.size()==static_cast<std::size_t>(box.width*box.height)*4u);
            std::uint64_t hash=14695981039346656037ull;
            int solid=0,partial=0;
            for(int y=-1;y<=box.height;++y) for(int col=-1;col<=box.width;++col) {
                const auto pos=a::offset(box.x+col,box.y+y);
                if(col<0||y<0||col==box.width||y==box.height) {
                    REQUIRE_RIBBON(image[pos+3]==0);
                    continue;
                }
                REQUIRE_RIBBON(!used[pos/4]);
                used[pos/4]=1;
                if(image[pos+3]==255) ++solid;
                else if(image[pos+3]) ++partial;
                const auto local=static_cast<std::size_t>(y*box.width+col)*4u;
                for(std::size_t k=0;k<4;++k) {
                    const auto channel=image[pos+k];
                    REQUIRE_RIBBON(channel==pixels[local+k]);
                    hash=(hash^channel)*1099511628211ull;
                }
                if(arrow) {
                    const auto mirror=a::cell(id==56?57:56,scale);
                    REQUIRE_RIBBON(image[pos+3]==image[a::offset(mirror.x+box.width-1-col,mirror.y+y)+3]);
                }
            }
            // No empty wing silhouettes, opaque page plates or identical tiers.
            if(arrow) REQUIRE_RIBBON(partial>0&&solid+partial<box.width*box.height/2);
            else REQUIRE_RIBBON(solid==box.width*box.height-4&&partial==4);
            REQUIRE_RIBBON(hashes.insert(hash).second);
        }
    }
}
} // namespace

int main() {
    check_awards();
    test_service_layout();
    check_pixels();
    std::puts("Service ribbons: 24 missions, 4 campaigns, 8 tiered qualifications, legacy citations, pages and 232 atlas cells passed");
}
