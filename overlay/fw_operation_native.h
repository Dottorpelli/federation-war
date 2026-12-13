#pragma once

// Win32 bridge for the pinned Level table. The ordinary Classic session
// has no marker and never registers custom records or rewrites save paths.
#include "fw_operation_registry.h"
#include "re.h"
#include <windows.h>
#include <cstdio>
#include <string>

namespace fw031::operation_native {

inline operations::PilotRegistry& registry() noexcept {
    static operations::PilotRegistry bank;
    return bank;
}
inline bool read_donor(int index,std::string_view expected,operations::NativeRecord& out) noexcept {
    if(index<0||index>=operations::native_record_count) return false;
    const auto address=0x596478+index*static_cast<int>(operations::record_bytes);
    const auto* row=&re::global<std::uint8_t>(address);
    const char* name=nullptr;
    static_assert(sizeof(name)==4,"Pinned native Level ABI is x86");
    std::memcpy(&name,row+operations::name_offset,sizeof(name));
    if(!name||!platoon_campaign::same_mission(expected,name)) return false;
    std::memcpy(out.data(),row,out.size());
    return true;
}
inline std::uint32_t name_address(std::string_view id) noexcept {
    return static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(id.data()));
}
inline bool regular_nonempty(const char* path) noexcept {
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if(!GetFileAttributesExA(path,GetFileExInfoStandard,&data)) return false;
    return !(data.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))&&
        (data.nFileSizeHigh!=0||data.nFileSizeLow!=0);
}
inline bool real_directory(const char* path) noexcept {
    const auto a=GetFileAttributesA(path);
    return a!=INVALID_FILE_ATTRIBUTES&&(a&FILE_ATTRIBUTE_DIRECTORY)!=0&&
        (a&FILE_ATTRIBUTE_REPARSE_POINT)==0;
}
inline std::string full_path(const char* path) {
    if(!path||!*path) return {};
    char buffer[MAX_PATH]{};
    const DWORD n=GetFullPathNameA(path,MAX_PATH,buffer,nullptr);
    if(!n||n>=MAX_PATH) return {};
    std::string result(buffer,n);
    for(char& c:result) if(c=='/') c='\\';
    while(result.size()>3&&result.back()=='\\') result.pop_back();
    // Windows may expose the same directory through an 8.3 alias (notably
    // TEMP on hosted runners). Canonicalize existing components, including
    // the parent of a not-yet-created native save. Never resolve a junction
    // into an allowed save directory: the separate reparse checks still
    // apply to the actual pilot root and file.
    char expanded[MAX_PATH]{};
    const DWORD count=GetLongPathNameA(result.c_str(),expanded,MAX_PATH);
    if(count&&count<MAX_PATH) {
        result.assign(expanded,count);
    } else {
        const auto split=result.find_last_of('\\');
        if(split!=std::string::npos&&split>2&&split+1<result.size()) {
            const std::string parent=result.substr(0,split);
            const DWORD parent_count=GetLongPathNameA(parent.c_str(),expanded,MAX_PATH);
            if(parent_count&&parent_count<MAX_PATH) {
                std::string canonical(expanded,parent_count);
                canonical+=result.substr(split);
                if(canonical.size()>=MAX_PATH) return {};
                result=canonical;
            }
        }
    }
    while(result.size()>3&&result.back()=='\\') result.pop_back();
    return result;
}
inline bool same_path(std::string_view a,std::string_view b) noexcept {
    return !a.empty()&&!b.empty()&&platoon_campaign::same_mission(a,b);
}
inline bool within(std::string_view root,std::string_view path) noexcept {
    return path.size()>root.size()&&path[root.size()]=='\\'&&
        same_path(root,path.substr(0,root.size()));
}
inline std::string exe_root() {
    char path[MAX_PATH]{};
    const DWORD n=GetModuleFileNameA(nullptr,path,MAX_PATH);
    if(!n||n>=MAX_PATH) return {};
    std::string value(path,n);
    const auto last=value.find_last_of("\\/");
    if(last==std::string::npos) return {};
    value.resize(last);
    return full_path(value.c_str());
}
inline std::string join(const std::string& base,std::string_view tail) {
    std::string out=base+"\\";
    out.append(tail);
    return out;
}
inline bool input_files(const std::string& root,std::string_view id) {
    if(id.empty()||id.size()>7) return false;
    const auto mission=join(root,"missions");
    const auto export_dir=join(root,"Export");
    const auto terrain=join(export_dir,"Terrain");
    if(!real_directory(mission.c_str())||!real_directory(export_dir.c_str())||
       !real_directory(terrain.c_str())) return false;
    const auto mission_dir=join(mission,id),terrain_dir=join(terrain,id);
    if(!real_directory(mission_dir.c_str())||!real_directory(terrain_dir.c_str())) return false;
    for(const char* file:{"bstarnetwork.txt","placement.txt","interface.txt","missiontext.eng"})
        if(!regular_nonempty(join(mission_dir,file).c_str())) return false;
    for(const char* file:{"terrain.ter","dobjsample.dat"})
        if(!regular_nonempty(join(terrain_dir,file).c_str())) return false;
    return real_directory(join(terrain_dir,"tsource").c_str());
}
inline bool completion_files(const std::string& root) {
    const auto folder=join(join(root,"missions"),operations::pilot_complete);
    return real_directory(folder.c_str())&&
        regular_nonempty(join(folder,"missiontext.eng").c_str())&&
        regular_nonempty(join(folder,"interface.txt").c_str());
}
[[noreturn]] inline void stop_pilot(const char* reason) {
    re::log("FW OPS: %s",reason);
    MessageBoxA(nullptr,reason,"Federation War - isolated pilot",MB_OK|MB_ICONERROR);
    ExitProcess(ERROR_INVALID_DATA);
}

struct Session {
    bool active=false;
    std::string root{};
};

inline const Session& session() {
    static const Session selected=[] {
        Session result;
        const std::string root=exe_root();
        if(root.empty()) return result;
        const auto marker=join(root,"FederationWar\\operations-pilot.ini");
        const auto attributes=GetFileAttributesA(marker.c_str());
        // Absent marker = completely unchanged Classic runtime.
        if(attributes==INVALID_FILE_ATTRIBUTES) return result;
        if(!regular_nonempty(marker.c_str())||
           !real_directory(root.c_str())||
           !real_directory(join(root,"FederationWar").c_str()))
            stop_pilot("Pilot marker or game root is not a regular local path.");
        if(GetPrivateProfileIntA("Operations","Schema",0,marker.c_str())!=1||
           GetPrivateProfileIntA("Operations","Enabled",0,marker.c_str())!=1)
            stop_pilot("Unsupported pilot marker. Recreate the isolated pilot installation.");
        char declared[MAX_PATH]{},source[MAX_PATH]{};
        if(!GetPrivateProfileStringA("Operations","Root","",declared,MAX_PATH,marker.c_str())||
           !GetPrivateProfileStringA("Operations","SourceRoot","",source,MAX_PATH,marker.c_str()))
            stop_pilot("Pilot marker lacks separate source and destination roots.");
        const auto source_root=full_path(source);
        const auto engine_root=full_path(&re::global<char>(0x5bc840));
        const auto process_root=full_path(".");
        if(!same_path(full_path(declared),root)||!same_path(engine_root,root)||
           !same_path(process_root,root)||source_root.empty()||same_path(source_root,root)||
           within(source_root,root)||within(root,source_root)||
           !real_directory(join(root,"platoons").c_str()))
            stop_pilot("Pilot root is not isolated. Start the pilot executable with its own directory as the working directory.");
        if(!operations::campaign_launch_ready||!completion_files(root)||
           !registry().prepare(read_donor,name_address,[&](const operations::Operation& op) {
               return input_files(root,op.donor)&&input_files(root,op.id);
           }))
            stop_pilot("Pilot donor records or mission/terrain inputs are incomplete. Recreate the isolated pilot.");
        result.active=true;
        result.root=root;
        re::log("FW OPS: isolated pilot enabled; 3 operations, separate local saves");
        re::log("FW OPS TRACE v1: session");
        return result;
    }();
    return selected;
}
inline bool active() {return session().active;}

inline void probe_once() {
    if(active()) return;
    static const bool examined=[] {
        const auto root=exe_root();
        if(root.empty()) return false;
        const auto ini=join(root,"FederationWar\\operations-probe.ini");
        if(GetPrivateProfileIntA("Operations","ProbeNativeDonors",0,ini.c_str())==0) return false;
        if(!registry().prepare(read_donor,name_address,[&](const operations::Operation& op) {
            if(input_files(root,op.donor)) return true;
            re::log("FW OPS PROBE: missing required donor files for %s",op.donor.data());
            return false;
        })) {
            re::log("FW OPS PROBE: donor record or minimum local asset check failed");
            return false;
        }
        for(const auto& op:operations::pilot_operations) {
            const auto* record=registry().preview(op.id);
            if(!record) return false;
            re::log("FW OPS PROBE: %s donor %s class=%u deployment=%u+%u medevac=%u airstrike=%u",
                op.id.data(),op.donor.data(),operations::word(*record,0),
                operations::word(*record,operations::ordinary_offset),
                operations::word(*record,operations::specialist_offset),
                operations::word(*record,operations::medevac_offset),
                operations::word(*record,operations::airstrike_offset));
        }
        re::log("FW OPS PROBE: native donor records prepared; live registration disabled in Classic");
        return true;
    }();
    (void)examined;
}
inline bool custom_name(std::string_view id) noexcept {
    return operations::pilot_state(id)||custom_mission::parse(id).valid();
}
inline void* resolve(const char* name) {
    if(!name) return nullptr;
    probe_once();
    const auto* record=registry().resolve(name,active());
    if(record) return const_cast<std::uint8_t*>(record->data());
    if(custom_name(name)) stop_pilot("This operation belongs to an isolated pilot, or is not in the approved pilot catalogue.");
    return nullptr;
}
inline const char* display_title(const char* id) {
    if(!id||!active()) return nullptr;
    const auto text=operations::title(id);
    return text.empty()?nullptr:text.data();
}
inline void start_new(void* platoon) {
    if(!active()) return;
    if(!registry().begin(platoon,true)) stop_pilot("Could not initialize the pilot platoon.");
    re::log("FW OPS: new pilot campaign begins at %s",operations::pilot_entry.data());
    re::log("FW OPS TRACE v1: new %s",operations::pilot_entry.data());
}
inline bool advance_if_pilot(void* platoon) {
    const auto id=operations::saved_level(platoon);
    if(!custom_name(id)) return false;
    // CurrentLevel is overwritten in place. Keep the prior ID for the
    // diagnostic trace before calling the native progression adapter.
    const std::string previous(id);
    if(!active()||!registry().advance(platoon,true))
        stop_pilot("Invalid pilot campaign advance. The Classic route was not used.");
    const auto next=operations::saved_level(platoon);
    re::log("FW OPS: debrief advanced to %s",next.data());
    if(operations::pilot_id(previous))
        re::log("FW OPS TRACE v1: advance %s %s",previous.c_str(),next.data());
    return true;
}
inline bool allow_launch(const void* platoon,bool show_completion=false) {
    const auto id=operations::saved_level(platoon);
    if(!active()) return !custom_name(id);
    if(operations::completed(id)) {
        if(show_completion) {
            re::log("FW OPS TRACE v1: terminal %s",id.data());
            MessageBoxA(nullptr,"All three pilot operations are complete. Your veteran platoon is preserved.",
                        "Federation War - pilot complete",MB_OK|MB_ICONINFORMATION);
        }
        return false;
    }
    if(registry().may_launch(id,true)) return true;
    // Native training remains available in the isolated game copy. A
    // Classic combat save cannot be launched from the pilot campaign menu.
    const auto* native=platoon_campaign::find_mission(id);
    return native&&native->tutorial;
}
inline void trace_world_entry(const void* platoon) {
    if(!active()) return;
    const auto id=operations::saved_level(platoon);
    if(operations::pilot_id(id))
        re::log("FW OPS TRACE v1: world %s",id.data());
}
inline void check_loaded(const void* platoon) {
    if(!platoon) return;
    const auto id=operations::saved_level(platoon);
    if(custom_name(id)&&(!active()||!operations::pilot_state(id)))
        stop_pilot("A custom-operation save must be opened in its matching isolated pilot installation.");
    // This records a successful native save read, not a confirmed UI resume.
    if(operations::pilot_state(id)&&active())
        re::log("FW OPS TRACE v1: read %s",id.data());
}
inline bool save_path_allowed(const char* path) {
    if(!active()) return true;
    const auto& root=session().root;
    // Only the isolated copy's own direct .plt files may be written.
    // Also reject reparse points and hard-linked existing saves.
    const auto saves=join(root,"platoons");
    const auto full=full_path(path);
    if(!same_path(full_path("."),root)||
       !same_path(full_path(&re::global<char>(0x5bc840)),root)||
       !real_directory(saves.c_str())||!within(saves,full)) return false;
    const auto name=std::string_view(full).substr(saves.size()+1);
    if(name.size()<=4||name.find_first_of("\\/:")!=std::string_view::npos||
       !platoon_campaign::same_mission(name.substr(name.size()-4),".plt")) return false;
    const auto attributes=GetFileAttributesA(full.c_str());
    if(attributes==INVALID_FILE_ATTRIBUTES)
        return GetLastError()==ERROR_FILE_NOT_FOUND;
    if(attributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)) return false;
    const HANDLE file=CreateFileA(full.c_str(),FILE_READ_ATTRIBUTES,
        FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,
        FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if(file==INVALID_HANDLE_VALUE) return false;
    BY_HANDLE_FILE_INFORMATION info{};
    const bool own=GetFileInformationByHandle(file,&info)!=0&&info.nNumberOfLinks==1&&
        (info.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT)==0;
    CloseHandle(file);
    return own;
}
inline int authored_medevac(const void* current) {
    if(!active()||!current) return -1;
    operations::NativeRecord snapshot{};
    std::memcpy(snapshot.data(),current,snapshot.size());
    const auto* authored=registry().authored_record(snapshot);
    if(!authored) return -1;
    return static_cast<int>(operations::word(*authored,operations::medevac_offset));
}
} // namespace fw031::operation_native
