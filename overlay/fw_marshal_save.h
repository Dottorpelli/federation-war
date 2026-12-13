#pragma once
#include "fw_marshal.h"
#include "fw_equipment_save.h"
#include "fw_career_extra.h"
#include "fw_service_record.h"
#include <windows.h>
#include <string_view>

namespace fw031::marshal {
inline constexpr char save_section[]="FWSkyMarshalV1";
inline constexpr char backup_suffix[]=".pre-sky-marshal-v1.bak";

// The optional section is self-contained. No changes to FWCareerV3,
// FWServiceV1, native stats, or the ordinal numbering of existing medals.
// Slot is one-based, so (0,0) explicitly records a roster without a player.
inline int read_saved(const char* path,Saved& saved) {
    char sections[4096]{};
    const DWORD n=GetPrivateProfileSectionNamesA(sections,static_cast<DWORD>(sizeof(sections)),path);
    if(n>=sizeof(sections)-2) return -1;
    bool present=false;
    for(const char* name=sections;*name;name+=std::strlen(name)+1) {
        const std::string_view id(name);
        if(!service::same_id(id.substr(0,12),"FWSkyMarshal")) continue;
        if(present||!service::same_id(id,save_section)) return -1;
        present=true;
    }
    if(!present) return 0;
    char entries[128]{};
    const DWORD size=GetPrivateProfileSectionA(save_section,entries,static_cast<DWORD>(sizeof(entries)),path);
    if(size>=sizeof(entries)-2) return -1;
    bool version=false,record=false;
    std::uint32_t slot=0,value=0;
    for(const char* entry=entries;*entry;entry+=std::strlen(entry)+1) {
        const std::string_view row(entry);
        if(!version&&service::same_id(row,"Version=1")) {
            version=true;
        } else if(!record&&row.size()==24&&service::same_id(row.substr(0,7),"Record=")&&
                  row[15]==','&&extra::decode_hex(row.substr(7,8),slot)&&
                  extra::decode_hex(row.substr(16,8),value)) {
            record=true;
        } else return -1;
    }
    if(!version||!record||slot>static_cast<unsigned>(platoon::total_count)) return -1;
    const Saved parsed{static_cast<int>(slot)-1,value};
    if(!parsed.well_formed()) return -1;
    saved=parsed;
    return 1;
}

inline void start(void* owner) noexcept {
    auto* player=equipment::soldier_at(owner,platoon::reserve_count);
    if(identity(owner,player)) equipment::write_word(player,equipment::marshal_offset,pack(0,0));
}
inline bool finish_load(void* owner,const char* path) {
    const auto full=platoon::save_absolute_path(path);
    if(!owner||full.empty()) return false;
    Saved saved;
    const int version=read_saved(full.c_str(),saved);
    if(version<0) return false;
    const auto lookup=[&](int i){return equipment::soldier_at(owner,i);};
    if(!version) saved=legacy(owner,lookup);
    return restore(owner,lookup,saved);
}

inline bool prepare_save(const void* owner,const char* path,Saved& saved) {
    const auto full=platoon::save_absolute_path(path);
    if(!owner||full.empty()||
       !snapshot(owner,[&](int i){return equipment::soldier_at(owner,i);},saved)) return false;
    const DWORD attr=GetFileAttributesA(full.c_str());
    if(attr==INVALID_FILE_ATTRIBUTES) {
        const DWORD error=GetLastError();
        return error==ERROR_FILE_NOT_FOUND||error==ERROR_PATH_NOT_FOUND;
    }
    if(attr&FILE_ATTRIBUTE_DIRECTORY) return false;
    Saved old;
    const int version=read_saved(full.c_str(),old);
    if(version!=0) return version>0;
    const auto backup=full+backup_suffix;
    if(CopyFileA(full.c_str(),backup.c_str(),TRUE)) return true;
    const DWORD error=GetLastError();
    if(error!=ERROR_FILE_EXISTS&&error!=ERROR_ALREADY_EXISTS) return false;
    const DWORD existing=GetFileAttributesA(backup.c_str());
    return existing!=INVALID_FILE_ATTRIBUTES&&!(existing&FILE_ATTRIBUTE_DIRECTORY);
}
} // namespace fw031::marshal
