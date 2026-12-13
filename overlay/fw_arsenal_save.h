#pragma once
#include "fw_arsenal_upgrade.h"
#include "fw_platoon_save.h"
#include <windows.h>
#include <cstring>
#include <string>

namespace fw031::arsenal {
constexpr const char* section="FWArsenalV1";
constexpr const char* backup_suffix=".pre-ammo-v3.bak";
inline int version_from_absolute_path(const char* absolute) {
    if(!absolute||!*absolute) return -1;
    char sections[4096]{};
    const DWORD n=GetPrivateProfileSectionNamesA(sections,static_cast<DWORD>(sizeof(sections)),absolute);
    if(n>=sizeof(sections)-2) return -1;
    bool present=false;
    for(const char* name=sections;*name;name+=std::strlen(name)+1) {
        if(std::strlen(name)<9||CompareStringA(LOCALE_INVARIANT,NORM_IGNORECASE,name,9,"FWArsenal",9)!=CSTR_EQUAL) continue;
        if(present||lstrcmpiA(name,section)!=0) return -1;
        present=true;
    }
    if(!present) return 0;
    char marker[8]{};
    const DWORD length=GetPrivateProfileStringA(section,"Version","",marker,static_cast<DWORD>(sizeof(marker)),absolute);
    return length==1&&(marker[0]>='1'&&marker[0]<='3')?marker[0]-'0':-1;
}
inline bool read_flags(const char* absolute,std::uint32_t& result) {
    char rows[256]{};
    const DWORD n=GetPrivateProfileSectionA(section,rows,static_cast<DWORD>(sizeof(rows)),absolute);
    if(n>=sizeof(rows)-2) return false;
    int version=0;bool seen=false;
    std::uint32_t value=0;
    for(const char* row=rows;*row;row+=std::strlen(row)+1) {
        if(lstrcmpiA(row,"Version=1")==0||lstrcmpiA(row,"Version=2")==0||lstrcmpiA(row,"Version=3")==0) {
            if(version) return false;
            version=row[8]-'0';
        } else if((std::strlen(row)==7||std::strlen(row)==8)&&
                  CompareStringA(LOCALE_INVARIANT,NORM_IGNORECASE,row,6,"Flags=",6)==CSTR_EQUAL) {
            const auto length=std::strlen(row);
            if(seen||row[6]<'0'||row[6]>'9'||(length==8&&(row[6]<'1'||row[6]>'3'||row[7]<'0'||row[7]>'9'))) return false;
            value=length==7?static_cast<std::uint32_t>(row[6]-'0'):10u*static_cast<std::uint32_t>(row[6]-'0')+static_cast<std::uint32_t>(row[7]-'0');
            seen=true;
        } else return false;
    }
    if(!version||!seen||(version==1&&value>3u)||(version==2&&value>15u)||value>known_mask||
       ((value&bit(Upgrade::stabilization))&&!(value&bit(Upgrade::targeting)))||
       ((value&bit(Upgrade::ammunition))&&!(value&bit(Upgrade::stabilization)))) return false;
    result=value;return true;
}
inline bool finish_load(void* owner,const char* path) {
    if(!owner) return false;
    const auto absolute=platoon::save_absolute_path(path);
    if(absolute.empty()) return false;
    const int version=version_from_absolute_path(absolute.c_str());
    std::uint32_t value=0;
    if(version<0||(version>0&&(!read_flags(absolute.c_str(),value)||
       platoon::version_from_absolute_path(absolute.c_str())!=platoon::save_version))||
       !valid_flags(owner,value)) return false;
    write(owner,platoon::arsenal_offset,value);
    return true;
}
inline bool prepare_save(const void* owner,const char* path) {
    if(!cross_section_valid(owner,flags(owner))) return false;
    const auto absolute=platoon::save_absolute_path(path);
    if(absolute.empty()) return false;
    const DWORD attributes=GetFileAttributesA(absolute.c_str());
    if(attributes==INVALID_FILE_ATTRIBUTES) {
        const DWORD error=GetLastError();
        return error==ERROR_FILE_NOT_FOUND||error==ERROR_PATH_NOT_FOUND;
    }
    if(attributes&FILE_ATTRIBUTE_DIRECTORY) return false;
    const int version=version_from_absolute_path(absolute.c_str());
    if(version<0) return false;
    if(version>0) {
        std::uint32_t previous=0;
        if(!read_flags(absolute.c_str(),previous)||
            platoon::version_from_absolute_path(absolute.c_str())!=platoon::save_version) return false;
        if(version==3) return true;
    }
    const auto backup=absolute+backup_suffix;
    if(CopyFileA(absolute.c_str(),backup.c_str(),TRUE)) return true;
    const DWORD error=GetLastError();
    if(error!=ERROR_FILE_EXISTS&&error!=ERROR_ALREADY_EXISTS) return false;
    const DWORD backup_attributes=GetFileAttributesA(backup.c_str());
    return backup_attributes!=INVALID_FILE_ATTRIBUTES&&!(backup_attributes&FILE_ATTRIBUTE_DIRECTORY);
}
} // namespace fw031::arsenal
