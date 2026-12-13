#pragma once
#include "fw_model_capture_wire.h"
#include "re.h"
#include <windows.h>
#include <cstdio>
#include <string>

namespace fw_visual::geometry::capture {

struct Session {
    bool initialized=false,ready=false;
    unsigned attempted=0;
    std::array<bool,max_nodes> seen{};
    std::string folder;
};
inline Session& session() {static Session value;return value;}

inline bool prepare(Session& state) {
    if(state.initialized) return state.ready;
    state.initialized=true;
    constexpr const char* root="FederationWar\\model-capture";
    if(!CreateDirectoryA(root,nullptr)&&GetLastError()!=ERROR_ALREADY_EXISTS) return false;
    const auto attributes=GetFileAttributesA(root);
    if(attributes==INVALID_FILE_ATTRIBUTES||!(attributes&FILE_ATTRIBUTE_DIRECTORY)||
       (attributes&FILE_ATTRIBUTE_REPARSE_POINT)) return false;
    char folder[MAX_PATH]{};
    const int n=std::snprintf(folder,sizeof(folder),"%s\\session-%lu-%llu",root,
        static_cast<unsigned long>(GetCurrentProcessId()),
        static_cast<unsigned long long>(GetTickCount64()));
    if(n<=0||n>=static_cast<int>(sizeof(folder))||!CreateDirectoryA(folder,nullptr)) return false;
    state.folder=folder;state.ready=true;
    re::log("FW MODEL CAPTURE: local-only native surfaces in %s",folder);
    return true;
}

inline void capture_once(std::string_view name,int index,const void* vertices,const void* faces,
                         std::uint32_t nv,std::uint32_t nf) noexcept {
    if(index<0||static_cast<unsigned>(index)>=max_nodes||
       !vertices||!faces||!nv||!nf||nv>4096u||nf>4096u) return;
    auto& state=session();
    const auto node=static_cast<unsigned>(index);
    if(state.seen[node]||state.attempted>=max_records) return;
    state.seen[node]=true;
    ++state.attempted;
    try {
        if(!prepare(state)) return;
        Mesh mesh;
        mesh.vertices.resize(nv);mesh.faces.resize(nf);
        std::memcpy(mesh.vertices.data(),vertices,nv*sizeof(Vertex));
        std::memcpy(mesh.faces.data(),faces,nf*sizeof(Face));
        std::vector<std::uint8_t> bytes;
        if(!encode(name,node,mesh,bytes)) {
            re::log("FW MODEL CAPTURE: rejected invalid native surface node=%u",node);
            return;
        }
        char filename[32]{};
        const int n=std::snprintf(filename,sizeof(filename),"node-%04u.fwmesh",node);
        if(n<=0||n>=static_cast<int>(sizeof(filename))) return;
        const auto path=state.folder+"\\"+filename;
        const HANDLE file=CreateFileA(path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,
                                      FILE_ATTRIBUTE_NORMAL,nullptr);
        if(file==INVALID_HANDLE_VALUE) return;
        DWORD written=0;
        const auto size=static_cast<DWORD>(bytes.size());
        const bool ok=WriteFile(file,bytes.data(),size,&written,nullptr)!=0&&written==size;
        CloseHandle(file);
        if(!ok) {
            DeleteFileA(path.c_str());
            re::log("FW MODEL CAPTURE: write failed node=%u",node);
            return;
        }
        re::log("FW MODEL CAPTURE: node=%u vertices=%u faces=%u",node,nv,nf);
    } catch(...) {
        // Optional authoring capture must not interrupt a native draw.
        re::log("FW MODEL CAPTURE: skipped node=%u",node);
    }
}

} // namespace fw_visual::geometry::capture
