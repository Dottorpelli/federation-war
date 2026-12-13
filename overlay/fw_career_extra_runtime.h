#pragma once
#include "fw_career_runtime.h"
#include <array>
#include <cstdio>
#include <cstring>

namespace fw031::extra {
struct Saved { std::uint32_t awards=0,progress=0; };
inline bool load_soldier(void* u,const Saved& e) noexcept {
    if(!u||!valid_award_word(e.awards)||!valid_progress(e.progress)) return false;
    const int native_missions=field<int>(u,0x80);
    if(native_missions<0||native_missions>65535||
       last_missions(e.progress)>static_cast<unsigned>(native_missions)) return false;
    return equipment::write_word(u,awards_offset,e.awards) &&
           equipment::write_word(u,progress_offset,e.progress);
}
inline bool read_metadata(void* owner,const char* path) {
    if(!owner||!path) return false;
    const auto full=absolute_path(path);
    if(full.empty()) return false;
    std::array<Saved,platoon::total_count> rows{};
    const int version=GetPrivateProfileIntA("FWCareerV3","Version",0,full.c_str());
    if(version!=1) {
        // Old save: do not backdate the number of medic/engineer victories.
        for(int i=0;i<platoon::total_count;++i) {
            void* u=field<void*>(owner,platoon::slot_offset(i));
            if(!u) continue;
            const int missions=field<int>(u,0x80);
            if(missions>=0&&missions<=65535) {
                equipment::write_word(u,awards_offset,0);
                equipment::write_word(u,progress_offset,base_progress(missions));
            }
        }
        return version==0;
    }
    for(int i=0;i<platoon::total_count;++i) {
        char key[24]{},value[48]{};
        std::snprintf(key,sizeof(key),"Unit%d",i);
        const DWORD n=GetPrivateProfileStringA("FWCareerV3",key,"",
            value,static_cast<DWORD>(sizeof(value)),full.c_str());
        if(n!=17 || !decode_pair(std::string_view(value,n),rows[i].awards,rows[i].progress))
            return false;
        void* u=field<void*>(owner,platoon::slot_offset(i));
        if(!u) {
            if(rows[i].awards||rows[i].progress) return false;
            continue;
        }
        const int native_missions=field<int>(u,0x80);
        if(native_missions<0||native_missions>65535||
           last_missions(rows[i].progress)>static_cast<unsigned>(native_missions)) return false;
    }
    // Transactional restore after validating *every* record.
    for(int i=0;i<platoon::total_count;++i) {
        void* u=field<void*>(owner,platoon::slot_offset(i));
        if(u&&!load_soldier(u,rows[i])) return false;
    }
    return true;
}
inline bool save_record(const void* u,Saved& value) noexcept {
    if(!u) {value={};return true;}
    const auto w=equipment::read_word(u,awards_offset);
    const auto p=equipment::read_word(u,progress_offset);
    if(!valid_award_word(w)||!valid_progress(p)) return false;
    value={w,p};return true;
}
// Separate optional fixed-width qualification data, validated before restore.
inline bool validate_doctrine_roster(const void* owner) noexcept {
    if(!owner) return false;
    for(int i=0;i<platoon::total_count;++i) {
        void* u=field<void*>(const_cast<void*>(owner),platoon::slot_offset(i));
        if(u && !(field<std::uint8_t>(u,0x44)&4) && !doctrine::valid(doctrine::word(u)))
            return false;
    }
    return true;
}
inline bool read_doctrine_metadata(void* owner,const char* path,bool valid_v3) {
    if(!owner||!path) return false;
    const auto full=absolute_path(path);
    if(full.empty()) return false;
    char version[8]{};
    const DWORD n=GetPrivateProfileStringA("FWDoctrineV1","Version","\x01",version,
        static_cast<DWORD>(sizeof(version)),full.c_str());
    if(n==1&&version[0]=='\x01') return true;
    if(n!=1||version[0]!='1'||!valid_v3) return false;
    std::array<std::uint32_t,platoon::total_count> rows{};
    for(int i=0;i<platoon::total_count;++i) {
        char key[24]{},value[16]{};
        std::snprintf(key,sizeof(key),"Unit%d",i);
        const DWORD length=GetPrivateProfileStringA("FWDoctrineV1",key,"",value,
            static_cast<DWORD>(sizeof(value)),full.c_str());
        auto& w=rows[static_cast<std::size_t>(i)];
        if(length!=8||!decode_hex(std::string_view(value,length),w)||!doctrine::valid(w))
            return false;
        void* u=field<void*>(owner,platoon::slot_offset(i));
        if((!u||(field<std::uint8_t>(u,0x44)&4))&&w!=0) return false;
    }
    for(int i=0;i<platoon::total_count;++i) {
        void* u=field<void*>(owner,platoon::slot_offset(i));
        if(u&&!equipment::write_word(u,doctrine::offset,rows[static_cast<std::size_t>(i)])) return false;
    }
    return true;
}
} // namespace fw031::extra
