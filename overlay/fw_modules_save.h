#pragma once
#include "fw_modules.h"
#include "fw_platoon_save.h"
#include <windows.h>
#include <cstring>
#include <string>

namespace fw031::modules {
constexpr const char* section="FWModulesV1";
constexpr const char* backup_suffix=".pre-uplink-v3.bak";
struct Saved {unsigned flags=0;std::array<unsigned,platoon::total_count> rows{};};
inline int version_from_absolute_path(const char* path) {
    if(!path||!*path) return -1;
    char names[4096]{};
    const DWORD n=GetPrivateProfileSectionNamesA(names,static_cast<DWORD>(sizeof(names)),path);
    if(n>=sizeof(names)-2) return -1;
    bool present=false;
    for(const char* name=names;*name;name+=std::strlen(name)+1) {
        if(std::strlen(name)<9||CompareStringA(LOCALE_INVARIANT,NORM_IGNORECASE,name,9,"FWModules",9)!=CSTR_EQUAL) continue;
        if(present||lstrcmpiA(name,section)!=0) return -1;
        present=true;
    }
    if(!present) return 0;
    char marker[8]{};
    const DWORD length=GetPrivateProfileStringA(section,"Version","",marker,static_cast<DWORD>(sizeof(marker)),path);
    return length==1&&(marker[0]>='1'&&marker[0]<='3')?marker[0]-'0':-1;
}
inline int nibble(char c) noexcept {
    return c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:c>='A'&&c<='F'?c-'A'+10:-1;
}
inline bool parse_saved(const char* entries,std::size_t capacity,Saved& out) noexcept {
    if(!entries||capacity<2) return false;
    Saved parsed{};
    int version=0;bool seen_flags=false;
    std::array<unsigned,platoon::total_count> widths{};
    std::array<bool,platoon::total_count> seen{};
    std::size_t offset=0;
    while(offset<capacity&&entries[offset]) {
        const char* row=entries+offset;
        std::size_t len=0;
        while(offset+len<capacity&&row[len]) ++len;
        if(offset+len>=capacity) return false;
        if(len==9&&(equipment::ascii_equal(row,"Version=1")||equipment::ascii_equal(row,"Version=2")||equipment::ascii_equal(row,"Version=3"))) {
            if(version) return false;
            version=row[8]-'0';
        } else if((len==7||len==8)&&equipment::ascii_lower(row[0])=='f'&&
            equipment::ascii_lower(row[1])=='l'&&equipment::ascii_lower(row[2])=='a'&&
            equipment::ascii_lower(row[3])=='g'&&equipment::ascii_lower(row[4])=='s'&&row[5]=='=') {
            if(seen_flags||row[6]<'0'||row[6]>'9'||(len==8&&(row[6]!='1'||row[7]<'0'||row[7]>'5'))) return false;
            parsed.flags=len==7?static_cast<unsigned>(row[6]-'0'):10u+static_cast<unsigned>(row[7]-'0');
            seen_flags=true;
        } else {
            if(len<8||equipment::ascii_lower(row[0])!='u'||equipment::ascii_lower(row[1])!='n'||
               equipment::ascii_lower(row[2])!='i'||equipment::ascii_lower(row[3])!='t') return false;
            const char* pos=row+4;
            if(*pos<'0'||*pos>'9') return false;
            unsigned index=0;
            while(*pos>='0'&&*pos<='9') {
                index=index*10u+static_cast<unsigned>(*pos-'0');
                if(index>=static_cast<unsigned>(platoon::total_count)) return false;
                ++pos;
            }
            if(*pos++!='='||seen[index]) return false;
            const auto digits=row+len-pos;
            if(digits!=2&&digits!=3) return false;
            unsigned w=0;
            for(auto j=0;j<digits;++j) {
                const int v=nibble(pos[j]);if(v<0) return false;
                w=(w<<4)|static_cast<unsigned>(v);
            }
            parsed.rows[index]=w;widths[index]=static_cast<unsigned>(digits);seen[index]=true;
        }
        offset+=len+1;
    }
    if(offset>=capacity||!version||!seen_flags) return false;
    if((version==1&&parsed.flags>3u)||(version==2&&parsed.flags>7u)||parsed.flags>known_mask) return false;
    if((parsed.flags&bit(Kind::trauma))&&!(parsed.flags&bit(Kind::armour))) return false;
    if((parsed.flags&bit(Kind::uplink))&&!(parsed.flags&bit(Kind::mobility))) return false;
    std::array<int,4> counts{};
    for(std::size_t i=0;i<parsed.rows.size();++i) {
        if(!seen[i]||widths[i]!=(version==1?2u:3u)) return false;
        auto& w=parsed.rows[i];
        if(version==1) {
            if(!valid_legacy_word(w)) return false;
            w=migrate_legacy_word(w);
        }
        if(!valid_word(w)) return false;
        for(const auto k:kinds) if(has_word(w,k)) {
            if(!(parsed.flags&bit(k))) return false;
            ++counts[static_cast<unsigned>(k)-1];
        }
    }
    for(const auto k:kinds) if(counts[static_cast<unsigned>(k)-1]>limit(k)) return false;
    out=parsed;return true;
}
inline bool read_saved(const char* path,Saved& out) {
    char rows[4096]{};
    const DWORD n=GetPrivateProfileSectionA(section,rows,static_cast<DWORD>(sizeof(rows)),path);
    return n<sizeof(rows)-2&&parse_saved(rows,sizeof(rows),out);
}
inline bool finish_load(void* owner,const char* path) {
    if(!owner) return false;
    const auto absolute=platoon::save_absolute_path(path);
    if(absolute.empty()) return false;
    const int version=version_from_absolute_path(absolute.c_str());
    Saved data{};
    if(version<0||(version>0&&(!read_saved(absolute.c_str(),data)||
        platoon::version_from_absolute_path(absolute.c_str())!=platoon::save_version))||
        !valid_flags(owner,data.flags)) return false;
    for(int i=0;i<platoon::total_count;++i) {
        auto& w=data.rows[static_cast<std::size_t>(i)];
        const void* s=soldier_at(owner,i);
        if(w&&(!equipment::persisted_soldier(s)||(equipment::read_word(s,0x44)&2u)||!layout_ok(s,w)))
            return false;
        // Earlier builds wrongly classified the portrait field. Do not
        // reject an otherwise valid old campaign solely because a module
        // was equipped by that bug. Release ineligible assignments to
        // the reusable stock; keep research flags and all native devices.
        if(w&&!eligible(s)) {
            if(equipment::unit_type(s)<0) return false;
            w=0;
        }
        if(has_word(w,Kind::uplink)&&!eligible_kind(s,Kind::uplink)) return false;
    }
    arsenal::write(owner,platoon::modules_offset,data.flags);
    for(int i=0;i<platoon::total_count;++i)
        if(auto* s=soldier_at(owner,i)) equipment::write_word(s,equipment::modules_offset,data.rows[static_cast<std::size_t>(i)]);
    return true;
}
inline bool prepare_save(const void* owner,const char* path) {
    if(!validate_roster(owner)) return false;
    const auto absolute=platoon::save_absolute_path(path);
    if(absolute.empty()) return false;
    const DWORD attr=GetFileAttributesA(absolute.c_str());
    if(attr==INVALID_FILE_ATTRIBUTES) {
        const DWORD error=GetLastError();
        return error==ERROR_FILE_NOT_FOUND||error==ERROR_PATH_NOT_FOUND;
    }
    if(attr&FILE_ATTRIBUTE_DIRECTORY) return false;
    const int version=version_from_absolute_path(absolute.c_str());
    if(version<0) return false;
    if(version>0) {
        Saved old{};
        if(!read_saved(absolute.c_str(),old)||
            platoon::version_from_absolute_path(absolute.c_str())!=platoon::save_version) return false;
        if(version==3) return true;
    }
    const auto backup=absolute+backup_suffix;
    if(CopyFileA(absolute.c_str(),backup.c_str(),TRUE)) return true;
    const DWORD error=GetLastError();
    if(error!=ERROR_FILE_EXISTS&&error!=ERROR_ALREADY_EXISTS) return false;
    const DWORD backup_attr=GetFileAttributesA(backup.c_str());
    return backup_attr!=INVALID_FILE_ATTRIBUTES&&!(backup_attr&FILE_ATTRIBUTE_DIRECTORY);
}
inline unsigned saved_word(const void* soldier) noexcept {
    if(!eligible(soldier)) return 0u;
    unsigned w=word(soldier);
    if(!eligible_kind(soldier,Kind::uplink))
        for(int i=0;i<equipment::device_count;++i)
            if(at(w,i)==static_cast<unsigned>(Kind::uplink)) w&=~(7u<<(3*i));
    return w;
}
} // namespace fw031::modules
