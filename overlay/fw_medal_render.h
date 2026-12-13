#pragma once
#include "fw_career_runtime.h"
#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace fw031 {
// Same layout consumed by the original 0x53a900 quad submission.
// Register textures via the live renderer table (not cached across renderer resets).
struct MedalPicture {
    int reserved[5]{};
    int width=32, height=64, reserved1=0;
    float u=0.f,v=0.f,du=1.f,dv=1.f;
    uint32_t texture=0;
};
static_assert(offsetof(MedalPicture,width)==0x14 && offsetof(MedalPicture,height)==0x18);
static_assert(offsetof(MedalPicture,u)==0x20 && offsetof(MedalPicture,texture)==0x30);
static_assert(sizeof(MedalPicture)==0x34);
// Only Federation War additions have mod-owned art. Native award IDs
// are rendered directly from the original atlas by the profile.
inline constexpr std::array<const char*,20> art_names{{
    "00_SealOfReturn","01_FlintNeedle","02_WatchOrbit","03_CopperBreach",
    "04_BlackMeridian","05_BughouseI","06_KlendathuService","07_AssaultQualified",
    "08_FieldEndurance","09_SectionLeader","10_ArachnidReaper","11_ExterminationCross",
    "12_VeteranStar","13_MasterOfArms","14_LivingLegend","15_IronVanguard",
    "16_CampaignLaureate","17_Stormbreaker","18_SteelGuardian","19_FederationParagon"
}};
static_assert(art_names.size()==medal_defaults.size(),"Every expansion medal requires artwork");
inline bool draw_medal_by_name(void* view,void* native_picture,const char* stem,float x,float y) {
    if(!view||!stem||!*stem) return false;
    char path[128]{};
    std::snprintf(path,sizeof(path),"FederationWar/medals/classic-v3/%s_v3_hd.ppm",stem);
    WIN32_FILE_ATTRIBUTE_DATA attrs{};
    if(!GetFileAttributesExA(path,GetFileExInfoStandard,&attrs) ||
       (attrs.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY) ||
       attrs.nFileSizeHigh!=0 || attrs.nFileSizeLow!=131087u) return false;
    void* display=field<void*>(view,0x50);
    if(!display) return false;
    void* state=field<void*>(display,0x74);
    if(!state) return false;
    void* table=field<void*>(state,8);
    if(!table) return false;
    using GetTexture=int(__cdecl*)(void*,const char*,uint32_t*,int);
    auto get=field<GetTexture>(table,0x7c);
    if(!get) return false;
    MedalPicture pic;
    if(native_picture) {
        const int w=field<int>(native_picture,0x14), h=field<int>(native_picture,0x18);
        if(w>=8&&w<=128&&h>=8&&h<=128) {
            // Draw the normalized 128x256 opaque art in the exact native
            // rectangular footprint; texture resolution is independent of geometry.
            pic.width=w;
            pic.height=h;
        }
    }
    if(get(display,path,&pic.texture,1)!=1||pic.texture>=0x400u) return false;
    const auto submit=re::orig<int __cdecl(void*,void*,float,float,uint32_t,uint32_t)>(0x53a900);
    submit(view,&pic,x,y,0x3f800000u,0xffffffffu);
    return true;
}
inline constexpr std::array<const char*,11> extra_art_names{{
    "20_ScourgeOfHive","21_EternalWatch","22_BastionTerra",
    "23_Spearhead","24_KlendathuCross","25_FieldEngineer","26_CombatMedic",
    "27_FieldEngineerII","28_CombatMedicII","29_FieldEngineerIII","30_CombatMedicIII"
}};
static_assert(extra_art_names.size()==extra::defaults.size(),"Extra awards require art");
inline bool draw_marshal_medal(void* view,void* native_picture,float x,float y) {
    return draw_medal_by_name(view,native_picture,"31_SkyMarshalCommendation",x,y);
}
inline bool draw_medal(void* view,void* native_picture,int index,float x,float y) {
    return index>=0&&index<static_cast<int>(art_names.size())&&
        draw_medal_by_name(view,native_picture,art_names[static_cast<std::size_t>(index)],x,y);
}
inline bool draw_extra_medal(void* view,void* native_picture,int index,float x,float y) {
    return index>=0&&index<static_cast<int>(extra_art_names.size())&&
        draw_medal_by_name(view,native_picture,extra_art_names[static_cast<std::size_t>(index)],x,y);
}
}
