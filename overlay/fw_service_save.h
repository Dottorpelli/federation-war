#pragma once

#include "fw_service_record.h"
#include "fw_equipment_save.h"
#include <windows.h>
#include <cstring>

namespace fw031::service {

inline constexpr char save_section[]="FWServiceV1";
inline constexpr char backup_suffix[]=".pre-service-v1.bak";

// 0 is an old save without personal history. Never interpret a damaged or
// newer extension as a legacy campaign, especially before opening for write.
inline int read_saved(const char* absolute,Saved& records) {
    char names[4096]{};
    const DWORD n=GetPrivateProfileSectionNamesA(names,static_cast<DWORD>(sizeof(names)),absolute);
    if(n>=sizeof(names)-2) return -1;
    bool present=false;
    for(const char* name=names;*name;name+=std::strlen(name)+1) {
        const std::string_view id(name);
        if(!same_id(id.substr(0,9),"FWService")) continue;
        if(present||!same_id(id,save_section)) return -1;
        present=true;
    }
    if(!present) {
        records={};
        return 0;
    }
    if(platoon::version_from_absolute_path(absolute)!=platoon::save_version) return -1;
    char entries[4096]{};
    const DWORD size=GetPrivateProfileSectionA(save_section,entries,static_cast<DWORD>(sizeof(entries)),absolute);
    if(size>=sizeof(entries)-2||!parse_saved({entries,sizeof(entries)},records)) return -1;
    return 1;
}

// The native importer has already relocated legacy specialists 54..56.
// Old saves have no record to move or reconstruct and start at zero.
inline bool finish_load(void* owner,const char* path) {
    const auto absolute=platoon::save_absolute_path(path);
    if(!owner||absolute.empty()) return false;
    Saved records{};
    if(read_saved(absolute.c_str(),records)<0) return false;
    return restore(records,[&](int i) {return equipment::soldier_at(owner,i);});
}

inline bool prepare_save(const void* owner,const char* path) {
    const auto absolute=platoon::save_absolute_path(path);
    if(!owner||absolute.empty()) return false;
    for(int i=0;i<platoon::total_count;++i) {
        const void* soldier=equipment::soldier_at(owner,i);
        if(!matches_soldier(soldier,saved_word(soldier))) return false;
    }
    const DWORD attr=GetFileAttributesA(absolute.c_str());
    if(attr==INVALID_FILE_ATTRIBUTES) {
        const DWORD error=GetLastError();
        return error==ERROR_FILE_NOT_FOUND||error==ERROR_PATH_NOT_FOUND;
    }
    if(attr&FILE_ATTRIBUTE_DIRECTORY) return false;
    Saved previous{};
    const int version=read_saved(absolute.c_str(),previous);
    if(version!=0) return version==1;
    const auto backup=absolute+backup_suffix;
    if(CopyFileA(absolute.c_str(),backup.c_str(),TRUE)) return true;
    const DWORD error=GetLastError();
    if(error!=ERROR_FILE_EXISTS&&error!=ERROR_ALREADY_EXISTS) return false;
    const DWORD checkpoint=GetFileAttributesA(backup.c_str());
    return checkpoint!=INVALID_FILE_ATTRIBUTES&&!(checkpoint&FILE_ATTRIBUTE_DIRECTORY);
}

} // namespace fw031::service
