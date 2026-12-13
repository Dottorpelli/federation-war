// Actual production bodies are inserted by apply_medal_profile_tests.py.
#include "fw_career_rules.h"
#include "fw_platoon_layout.h"
#include "fw_career_extra.h"
#include "fw_equipment_layout.h"
#include <algorithm>
#include <array>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#ifndef _MSC_VER
#define __cdecl
#endif
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"Medal profile failure at %d: %s\n",__LINE__,#x); std::exit(1); } } while (false)

using DWORD=std::uint32_t;
using UINT=unsigned;
constexpr DWORD FILE_ATTRIBUTE_DIRECTORY=0x10;
constexpr int GetFileExInfoStandard=0;
struct WIN32_FILE_ATTRIBUTE_DATA {
    DWORD dwFileAttributes=0,nFileSizeHigh=0,nFileSizeLow=131087;
};

template<class T=int> T& at(void* value,int offset) {
    return *reinterpret_cast<T*>(static_cast<std::uint8_t*>(value)+offset);
}
bool career_enabled=true;
bool file_exists=true;
WIN32_FILE_ATTRIBUTE_DATA file_attributes{};
bool texture_succeeds=true;
std::uint32_t texture_id=17;
std::vector<std::string> registered_paths, fallback_text;
std::vector<int> native_draws;
int custom_draws=0;
std::string checked_path;
std::map<std::string,std::map<std::string,std::string>> ini_values;

int GetFileAttributesExA(const char* path,int kind,WIN32_FILE_ATTRIBUTE_DATA* out) {
    CHECK(kind==GetFileExInfoStandard);
    checked_path=path;
    *out=file_attributes;
    return file_exists?1:0;
}
DWORD GetPrivateProfileStringA(const char* section,const char* key,const char* fallback,
                              char* destination,DWORD size,const char*) {
    CHECK(size>0);
    const auto section_it=ini_values.find(section);
    std::string value=fallback;
    if(section_it!=ini_values.end()) {
        const auto key_it=section_it->second.find(key);
        if(key_it!=section_it->second.end()) value=key_it->second;
    }
    const auto count=std::min<std::size_t>(value.size(),size-1);
    std::memcpy(destination,value.data(),count);
    destination[count]='\0';
    return static_cast<DWORD>(count);
}
UINT GetPrivateProfileIntA(const char* section,const char* key,int fallback,const char* path) {
    char value[32]{};
    if(!GetPrivateProfileStringA(section,key,"",value,sizeof(value),path)) return static_cast<UINT>(fallback);
    return static_cast<UINT>(std::strtoul(value,nullptr,10));
}
int crt_fprintf(void* file,const char* format,...) {
    char text[1024]{};
    va_list args;
    va_start(args,format);
    const int written=std::vsnprintf(text,sizeof(text),format,args);
    va_end(args);
    CHECK(written>=0&&written<static_cast<int>(sizeof(text)));
    static_cast<std::string*>(file)->append(text,static_cast<std::size_t>(written));
    return written;
}

int __cdecl submit_quad(void*,void*,float,float,std::uint32_t,std::uint32_t);
namespace re {
template<class T> T* orig(std::uint32_t address) {
    CHECK(address==0x53a900);
    return reinterpret_cast<T*>(&submit_quad);
}
void log(const char*,...) {}
}
namespace fw031 {
template<class T> T& field(void* value,int offset) { return at<T>(value,offset); }
bool enabled() { return career_enabled; }
std::uint32_t word(void* soldier) { return soldier?field<std::uint32_t>(soldier,0xb8):0u; }
std::string absolute_path(const char* path) { return path?path:""; }
/* FW_NATIVE_MEDAL_AWARD_AT */
/* FW_NATIVE_MEDAL_READER */
}

/* FW_NATIVE_MEDAL_RENDER */

struct Arrow { int id=0,enabled=0; };
std::array<Arrow,2> arrows{{{0x79,0},{0x7a,0}}};
void* list_find_obj_by_10_405530(void* list,int id) {
    CHECK(list==arrows.data());
    CHECK(id==0x79||id==0x7a);
    return &arrows[static_cast<std::size_t>(id-0x79)];
}
int obj_set_flag4_4056e0(void* arrow,int enabled) {
    static_cast<Arrow*>(arrow)->enabled=enabled;
    return enabled;
}

/* FW_NATIVE_MEDAL_LIST */

std::array<fw031::MedalPicture,8> native_pictures{};
alignas(8) std::array<std::array<std::uint8_t,0x24>,3> rows{};
std::uint8_t* layout_w194(std::uint32_t address) {
    CHECK(address>=0x58b628&&address<=0x58b640&&(address-0x58b628)%12==0);
    return rows[(address-0x58b628)/12].data();
}
void* table_entry_4aeb90(void*,int index) {
    // Original atlas lookup is never asked to resolve any extension medal.
    CHECK(index>=0&&index<8);
    return &native_pictures[static_cast<std::size_t>(index)];
}
int __cdecl submit_quad(void*,void* picture,float,float,std::uint32_t scale,std::uint32_t colour) {
    CHECK(scale==0x3f800000u&&colour==0xffffffffu);
    for(std::size_t i=0;i<native_pictures.size();++i) if(picture==&native_pictures[i]) {
        native_draws.push_back(static_cast<int>(i));
        return 1;
    }
    const auto* medal=static_cast<const fw031::MedalPicture*>(picture);
    CHECK(medal->width==32&&medal->height==64);
    CHECK(medal->u==0.f&&medal->v==0.f&&medal->du==1.f&&medal->dv==1.f);
    CHECK(medal->texture==texture_id);
    ++custom_draws;
    return 1;
}
int quad_submit_53a900(void* view,void* picture,float x,float y,std::uint32_t scale,std::uint32_t colour) {
    return submit_quad(view,picture,x,y,scale,colour);
}
int string_draw_5386a0(std::uint8_t*,int,const char* text,float,float,float,std::uint32_t) {
    fallback_text.emplace_back(text);
    return 1;
}
int __cdecl get_texture(void*,const char* path,std::uint32_t* id,int cache) {
    CHECK(cache==1);
    registered_paths.emplace_back(path);
    *id=texture_id;
    return texture_succeeds?1:0;
}

// Only the surrounding native character/stat panels are omitted here.
// This loop and both of its original/custom drawing branches are production.
void draw_profile_medals(std::uint8_t* view,std::uint8_t* p) {
    const int font=42;
    std::uint8_t* row=nullptr;
    auto quad=[&](std::uint8_t* rectangle,void* picture) {
        quad_submit_53a900(view,picture,static_cast<float>(at<int>(rectangle,0xc)),
                          static_cast<float>(at<int>(rectangle,0x10)),0x3f800000u,0xffffffffu);
    };
/* FW_NATIVE_MEDAL_DRAW */
}

void write_medal_metadata(void* f,void* pl) {
/* FW_NATIVE_MEDAL_WRITER */
}

void test_list() {
    alignas(8) std::array<std::uint8_t,0x40> panel{};
    alignas(8) std::array<std::uint8_t,fw031::extra::extended_size> soldier{};
    at<void*>(panel.data(),0x18)=arrows.data();
    at<std::uint32_t>(panel.data(),0x30)=0xa1b2c3d4u;
    for(int i=0;i<8;++i) at<int>(soldier.data(),0x98+i*4)=1;
    at<std::uint32_t>(soldier.data(),0xb8)=fw031::pack(0xfffffu,7);
    at<std::uint32_t>(soldier.data(),fw031::extra::awards_offset)=fw031::extra::pack(fw031::extra::award_mask);
    const auto before=soldier;
    std::set<int> visible;
    for(int start=0;start<39;++start) {
        at<int>(panel.data(),0x20)=start;
        list_slots_update_525a40(panel.data(),soldier.data());
        CHECK(at<int>(panel.data(),0x20)==start);
        for(int i=0;i<3;++i) {
            const int index=at<int>(panel.data(),0x24+i*4);
            CHECK(index==(start+i<39?start+i:-1));
            if(index>=0) visible.insert(index);
        }
        CHECK(arrows[0].enabled==(start>0));
        CHECK(arrows[1].enabled==(start<36));
        CHECK(at<std::uint32_t>(panel.data(),0x30)==0xa1b2c3d4u);
    }
    CHECK(visible.size()==39u&&*visible.begin()==0&&*visible.rbegin()==38);
    CHECK(soldier==before);
    // Sparse awards at the final new index must remain reachable.
    for(int i=0;i<8;++i) at<int>(soldier.data(),0x98+i*4)=i==2?1:2;
    at<std::uint32_t>(soldier.data(),0xb8)=fw031::pack((1u<<5),3);
    at<std::uint32_t>(soldier.data(),fw031::extra::awards_offset)=fw031::extra::pack(1u<<10);
    at<int>(panel.data(),0x20)=-19;
    list_slots_update_525a40(panel.data(),soldier.data());
    CHECK(at<int>(panel.data(),0x20)==0);
    CHECK(at<int>(panel.data(),0x24)==2&&at<int>(panel.data(),0x28)==13&&at<int>(panel.data(),0x2c)==38);
    CHECK(arrows[1].enabled==0);
    at<int>(panel.data(),0x20)=1000000;
    list_slots_update_525a40(panel.data(),soldier.data());
    CHECK(at<int>(panel.data(),0x20)==38&&at<int>(panel.data(),0x24)==38);
    CHECK(at<int>(panel.data(),0x28)==-1&&at<int>(panel.data(),0x2c)==-1);
    // Classic mode uses only the native eight award words.
    career_enabled=false;
    at<int>(panel.data(),0x20)=0;
    list_slots_update_525a40(panel.data(),soldier.data());
    CHECK(at<int>(panel.data(),0x24)==2&&at<int>(panel.data(),0x28)==-1);
    at<int>(panel.data(),0x20)=27;
    list_slots_update_525a40(panel.data(),soldier.data());
    CHECK(at<int>(panel.data(),0x20)==7);
    career_enabled=true;
    list_slots_update_525a40(panel.data(),nullptr);
    CHECK(at<int>(panel.data(),0x24)==-1&&at<int>(panel.data(),0x28)==-1&&at<int>(panel.data(),0x2c)==-1);
    CHECK(!fw031::award_at(soldier.data(),39)&&!fw031::award_at(soldier.data(),-1)&&!fw031::award_at(nullptr,0));
    CHECK(at<std::uint32_t>(panel.data(),0x30)==0xa1b2c3d4u);
}

void test_renderer() {
    alignas(8) std::array<std::uint8_t,0x90> view{};
    alignas(8) std::array<std::uint8_t,0xa0> display{},table{};
    alignas(8) std::array<std::uint8_t,0x30> state{};
    alignas(8) std::array<std::uint8_t,0x40> panel{},owner{};
    at<void*>(view.data(),0x50)=display.data();
    at<void*>(display.data(),0x74)=state.data();
    at<void*>(state.data(),8)=table.data();
    at<decltype(&get_texture)>(table.data(),0x7c)=&get_texture;
    at<void*>(panel.data(),4)=owner.data();
    at<void*>(owner.data(),0x1c)=native_pictures.data();
    for(int i=0;i<3;++i) {
        at<int>(rows[static_cast<std::size_t>(i)].data(),0xc)=10+40*i;
        at<int>(rows[static_cast<std::size_t>(i)].data(),0x10)=20;
    }
    for(int i=0;i<20;++i) {
        at<int>(panel.data(),0x24)=8+i;
        at<int>(panel.data(),0x28)=-1;
        at<int>(panel.data(),0x2c)=-1;
        draw_profile_medals(view.data(),panel.data());
        CHECK(registered_paths.back()==std::string("FederationWar/medals/classic-v3/")+fw031::art_names[static_cast<std::size_t>(i)]+"_v3_hd.ppm");
    }
    CHECK(custom_draws==20&&registered_paths.size()==20u&&native_draws.empty());
    // Historical art must be the exact original native atlas index, not
    // merely the same decoration bit. Never request a custom texture.
    for(int i=0;i<8;++i) {
        at<int>(panel.data(),0x24)=i;
        draw_profile_medals(view.data(),panel.data());
        CHECK(native_draws.back()==i&&registered_paths.size()==20u);
    }
    CHECK(custom_draws==20&&registered_paths.size()==20u&&native_draws.size()==8u);
    // Eleven extra awards share the same 32x64 footprint without changing the
    // old 28 native/extension indices.
    for(int i=0;i<11;++i) {
        at<int>(panel.data(),0x24)=28+i;
        draw_profile_medals(view.data(),panel.data());
        CHECK(registered_paths.back()==std::string("FederationWar/medals/classic-v3/")+
            fw031::extra_art_names[static_cast<std::size_t>(i)]+"_v3_hd.ppm");
    }
    CHECK(custom_draws==31&&registered_paths.size()==31u&&native_draws.size()==8u);
    // Native artwork never depends on the presence of custom files.
    at<int>(panel.data(),0x24)=5;
    file_exists=false;
    draw_profile_medals(view.data(),panel.data());
    CHECK(native_draws.size()==9u&&native_draws.back()==5&&registered_paths.size()==31u);
    // Missing expansion art falls back to the correct final abbreviation.
    at<int>(panel.data(),0x24)=27;
    file_exists=false;
    draw_profile_medals(view.data(),panel.data());
    CHECK(fallback_text.size()==1u&&fallback_text.back()==fw031::medal_defaults[19].abbr);
    file_exists=true;
    // Invalid indices and disabled career never touch native atlas out of range.
    const auto calls=registered_paths.size();
    at<int>(panel.data(),0x24)=39;
    at<int>(panel.data(),0x28)=-99;
    at<int>(panel.data(),0x2c)=100000;
    draw_profile_medals(view.data(),panel.data());
    career_enabled=false;
    at<int>(panel.data(),0x24)=0;
    draw_profile_medals(view.data(),panel.data());
    CHECK(native_draws.size()==10u&&native_draws.back()==0); // Classic fallback.
    at<int>(panel.data(),0x24)=27;
    draw_profile_medals(view.data(),panel.data());
    career_enabled=true;
    CHECK(registered_paths.size()==calls&&native_draws.size()==10u&&fallback_text.size()==1u);
    CHECK(!fw031::draw_medal(view.data(),nullptr,-1,0,0));
    CHECK(!fw031::draw_medal(view.data(),nullptr,20,0,0));
    CHECK(!fw031::draw_medal(nullptr,nullptr,0,0,0));
    file_attributes.nFileSizeLow=131086;
    CHECK(!fw031::draw_medal(view.data(),nullptr,19,0,0));
    file_attributes.nFileSizeLow=131087;
    file_attributes.dwFileAttributes=FILE_ATTRIBUTE_DIRECTORY;
    CHECK(!fw031::draw_medal(view.data(),nullptr,19,0,0));
    file_attributes.dwFileAttributes=0;
    texture_succeeds=false;
    CHECK(!fw031::draw_medal(view.data(),nullptr,19,0,0));
    texture_succeeds=true;
    texture_id=0x400;
    CHECK(!fw031::draw_medal(view.data(),nullptr,19,0,0));
    texture_id=29;
    CHECK(fw031::draw_medal(view.data(),nullptr,19,0,0));
    CHECK(custom_draws==32); // 31 expansions + fresh renderer lookup; eight original atlas pictures.
}

#if INTPTR_MAX == INT32_MAX
void parse_ini(const std::string& data) {
    ini_values.clear();
    std::istringstream input(data);
    std::string line,section;
    while(std::getline(input,line)) {
        if(!line.empty()&&line.front()=='['&&line.back()==']') section=line.substr(1,line.size()-2);
        else if(const auto separator=line.find('=');separator!=std::string::npos)
            ini_values[section][line.substr(0,separator)]=line.substr(separator+1);
    }
}
void test_save_roundtrip() {
    using namespace fw031;
    alignas(4) std::array<std::uint8_t,platoon::allocation_size+16> roster{};
    alignas(4) std::array<std::array<std::uint8_t,fw031::extra::extended_size>,5> soldiers{};
    constexpr int slots[5]={0,1,2,3,63};
    for(int i=0;i<5;++i) {
        at<void*>(roster.data(),platoon::slot_offset(slots[i]))=soldiers[static_cast<std::size_t>(i)].data();
        soldiers[static_cast<std::size_t>(i)][0]='T';
        for(int k=0;k<8;++k) at<int>(soldiers[static_cast<std::size_t>(i)].data(),0x98+k*4)=k%3;
    }
    const std::uint32_t first=pack(0x235,4),all=pack(0xfffff,7),last=pack(1u<<19,1);
    at<std::uint32_t>(soldiers[0].data(),0xb8)=legacy_word(first);
    at<std::uint32_t>(soldiers[1].data(),0xb8)=all;
    at<std::uint32_t>(soldiers[2].data(),0xb8)=0xdeadbeefu;
    at<std::uint32_t>(soldiers[3].data(),0xb8)=all;
    at<int>(soldiers[3].data(),0x44)=4; // Removed soldier is omitted.
    at<std::uint32_t>(soldiers[4].data(),0xb8)=last;
    for(int i=platoon::allocation_size;i<platoon::allocation_size+16;++i) roster[static_cast<std::size_t>(i)]=0xc7;
    const auto before=soldiers;
    std::string serialized;
    write_medal_metadata(&serialized,roster.data());
    CHECK(soldiers==before);
    parse_ini("[FWPlatoonV1]\nVersion=1\n"+serialized);
    CHECK(ini_values["FWCareerV2"].size()==3u&&ini_values["FWCareerV1"].size()==3u);
    CHECK(ini_values["FWCareerV2"].count("Unit63")==1u);
    std::uint32_t decoded=0;
    CHECK(restore_metadata_word(0,ini_values["FWCareerV2"]["Unit1"],2,decoded)&&decoded==all);
    CHECK(restore_metadata_word(0,ini_values["FWCareerV1"]["Unit1"],1,decoded));
    CHECK(awards(decoded)==0x3ffu&&planet_wins(decoded)==7);
    for(auto& soldier:soldiers) at<std::uint32_t>(soldier.data(),0xb8)=0;
    read_metadata(roster.data(),"synthetic-save.plt");
    CHECK(word(soldiers[0].data())==first&&word(soldiers[1].data())==all&&word(soldiers[4].data())==last);
    CHECK(word(soldiers[2].data())==0&&word(soldiers[3].data())==0);
    // Actual reader is idempotent and keeps unrelated native award words.
    read_metadata(roster.data(),"synthetic-save.plt");
    for(std::size_t i=0;i<soldiers.size();++i) for(int k=0;k<8;++k)
        CHECK(at<int>(soldiers[i].data(),0x98+k*4)==at<int>(const_cast<std::uint8_t*>(before[i].data()),0x98+k*4));
    // V1-only saves load; malformed V2 cannot resurrect the legacy projection.
    ini_values.erase("FWCareerV2");
    at<std::uint32_t>(soldiers[1].data(),0xb8)=0;
    read_metadata(roster.data(),"synthetic-save.plt");
    CHECK(awards(word(soldiers[1].data()))==0x3ffu&&planet_wins(word(soldiers[1].data()))==7);
    ini_values["FWCareerV2"]["Unit1"]="broken";
    at<std::uint32_t>(soldiers[1].data(),0xb8)=0;
    read_metadata(roster.data(),"synthetic-save.plt");
    CHECK(word(soldiers[1].data())==0);
    // Unknown foreign tail data is never overwritten by either save version.
    at<std::uint32_t>(soldiers[0].data(),0xb8)=0xdeadbeefu;
    read_metadata(roster.data(),"synthetic-save.plt");
    CHECK(word(soldiers[0].data())==0xdeadbeefu);
    for(int i=platoon::allocation_size;i<platoon::allocation_size+16;++i) CHECK(roster[static_cast<std::size_t>(i)]==0xc7);
}
#endif

int main() {
    test_list();
    test_renderer();
#if INTPTR_MAX == INT32_MAX
    test_save_roundtrip();
    std::puts("Medal profile: PASS (39-award native list, 39 HD textures, V1/V2 persistence, fallback)");
#else
    std::puts("Medal profile host checks: PASS (list/render); production pointer-layout save checks run in Win32 CI");
#endif
}
