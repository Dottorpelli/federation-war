#pragma once
#include "fw_model_replacement_wire.h"
#include "re.h"
#include <windows.h>
#include <cstdio>

namespace fw_visual::geometry::replacement {

struct File {
    HANDLE value=INVALID_HANDLE_VALUE;
    ~File() {if(value!=INVALID_HANDLE_VALUE) CloseHandle(value);}
    File()=default;
    File(const File&)=delete;
    File& operator=(const File&)=delete;
};
inline bool load(std::string_view model,int node,const Mesh& live,Limits limits,Mesh& output) {
    if(node<0||static_cast<unsigned>(node)>=capture::max_nodes||!valid_model_name(model)) return false;
    // One explicitly selected model per launch. No model-supplied path,
    // texture or DLL is loaded. These files are local authoring artifacts.
    char path[MAX_PATH]{};
    const int count=std::snprintf(path,sizeof(path),"FederationWar\\model-replacements\\node-%04u.fwrpl",
        static_cast<unsigned>(node));
    if(count<=0||count>=static_cast<int>(sizeof(path))) return false;
    File file;
    file.value=CreateFileA(path,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
                          FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file.value==INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size{};
    if(GetFileType(file.value)!=FILE_TYPE_DISK||!GetFileSizeEx(file.value,&size)||
       size.QuadPart<static_cast<LONGLONG>(header_bytes)||
       size.QuadPart>static_cast<LONGLONG>(max_file_bytes)) return false;
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size.QuadPart));
    DWORD read=0;
    if(!ReadFile(file.value,bytes.data(),static_cast<DWORD>(bytes.size()),&read,nullptr)||
       read!=static_cast<DWORD>(bytes.size())) return false;
    const bool accepted=decode_and_bind(bytes,model,static_cast<unsigned>(node),live,limits,output);
    // Acceptance here means structurally validated, not necessarily
    // admitted by the shared mesh cache or subsequently drawn.
    static unsigned records=0;
    if(records<256u) {
        ++records;
        re::log("FW MODEL REPLACEMENT: node=%d candidate=%s",node,accepted?"validated":"rejected");
    }
    return accepted;
}

} // namespace fw_visual::geometry::replacement
