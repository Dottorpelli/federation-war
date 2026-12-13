#pragma once
#include "world_packet.h"
#include <windows.h>
#include <objbase.h>
#include <cstdio>
#include <cstring>
#include <cwchar>
#pragma comment(lib,"ole32.lib")

namespace fw::modern {
namespace client {
inline void append_log(const char* line) noexcept {
    if(!line) return;
    HANDLE h=CreateFileW(L"FederationWar\\renderer.log",FILE_APPEND_DATA,
        FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(h==INVALID_HANDLE_VALUE) return;
    char msg[320]{};
    const int n=std::snprintf(msg,sizeof(msg),"FW renderer v3 %lu ms | %.240s\r\n",GetTickCount(),line);
    DWORD actual=0;
    if(n>0&&n<static_cast<int>(sizeof(msg))) WriteFile(h,msg,static_cast<DWORD>(n),&actual,nullptr);
    CloseHandle(h);
}
inline bool enabled() noexcept {
#if defined(FW_TRANSPORT_TEST)
    return true;
#else
    // The log spans runs. Mark the first settings check even if this session stays native.
    static const bool result=[] {
        constexpr auto path=L".\\FederationWar\\visuals.ini";
        const char* reason=nullptr;
        if(!GetPrivateProfileIntW(L"Visuals",L"Enabled",0,path))
            reason=GetFileAttributesW(path)==INVALID_FILE_ATTRIBUTES
                ? "DLSS off - visuals.ini missing or inaccessible"
                : "DLSS off - [Visuals] Enabled is zero or missing";
        else if(!GetPrivateProfileIntW(L"Renderer",L"DLSS",1,path))
            reason="DLSS off - [Renderer] DLSS=0";
        else if(GetFileAttributesW(L"FederationWar\\Renderer\\FW-Renderer.exe")==INVALID_FILE_ATTRIBUTES)
            reason="DLSS off - FW-Renderer.exe missing or inaccessible";
        SYSTEMTIME utc{};
        GetSystemTime(&utc);
        char line[180]{};
        std::snprintf(line,sizeof(line),"Session start %04u-%02u-%02u %02u:%02u:%02u UTC | %s",
            unsigned(utc.wYear),unsigned(utc.wMonth),unsigned(utc.wDay),
            unsigned(utc.wHour),unsigned(utc.wMinute),unsigned(utc.wSecond),
            reason?reason:"NVIDIA renderer requested - waiting for a mission");
        append_log(line);
        return reason==nullptr;
    }();
    return result;
#endif
}
inline bool geometry() noexcept {
    static const bool result=GetPrivateProfileIntW(L"Renderer",L"WorldD3D11",1,
        L".\\FederationWar\\visuals.ini")!=0;
    return result;
}
inline bool adaptive() noexcept {
    static const bool result=GetPrivateProfileIntW(L"Renderer",L"AdaptiveDLSS",1,
        L".\\FederationWar\\visuals.ini")!=0;
    return result;
}
inline void log(const char* line) noexcept {
    if(enabled()) append_log(line);
}
} // namespace client
inline void notice(const char* reason) noexcept {
    if(!reason||!*reason||!client::enabled()) return;
    // One render thread. A noisy menu must not suppress a new mission failure.
    // Match the visible part of each message and own its text, not the caller's buffer.
    struct Entry {char text[241];unsigned count;};
    static Entry reasons[32]{};
    static unsigned overflow=0;
    unsigned* count=&overflow;
    for(auto& entry:reasons) {
        if(!entry.count) std::snprintf(entry.text,sizeof(entry.text),"%.240s",reason);
        else if(std::strncmp(entry.text,reason,sizeof(entry.text)-1u)) continue;
        count=&entry.count;
        break;
    }
    if(*count!=0xffffffffu) ++*count;
    if((*count&(*count-1u))==0u) client::log(reason);
}
namespace client {
class Link {
    HANDLE mapping_=nullptr,request_=nullptr,done_=nullptr,host_=nullptr;
    Frame* frame_=nullptr;
    unsigned width_=0,height_=0;
    bool started_=false,pending_=false,reset_=true,failed_=false;
    bool dlaa_=false,qualityOnly_=false;
    std::uint64_t seq_=0;
    DWORD last_=0,sent_=0,start_=0;
    unsigned stalls_=0,frames_=0,generation_=0;
    static void close_handle(HANDLE& h) noexcept {
        if(h) { CloseHandle(h);h=nullptr; }
    }
    void close() noexcept {
        if(frame_&&host_&&request_&&!pending_&&started_) {
            frame_->state=Reply::stop;
            SetEvent(request_);
        }
        if(frame_) {UnmapViewOfFile(frame_);frame_=nullptr;}
        close_handle(mapping_);close_handle(request_);close_handle(done_);close_handle(host_);
        pending_=false;started_=false;reset_=true;seq_=0;last_=0;stalls_=0;frames_=0;
    }
    bool fail(const char* why) noexcept {
        log(why);close();failed_=true;return false;
    }
    bool launch(unsigned w,unsigned h) noexcept {
        wchar_t exe[MAX_PATH]{},name[128]{},cmd[2*MAX_PATH]{},guid[48]{};
        const auto size=GetFullPathNameW(L"FederationWar\\Renderer\\FW-Renderer.exe",MAX_PATH,exe,nullptr);
        GUID id{};
        if(!size||size>=MAX_PATH||FAILED(CoCreateGuid(&id))||!StringFromGUID2(id,guid,48))
            return fail("Host path or session unavailable");
        if(swprintf_s(name,L"Local\\FW-Scene-%s",guid)<0) return fail("Bad mapping name");
        const auto length=bytes(w,h);
        mapping_=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,length,name);
        if(!mapping_||GetLastError()==ERROR_ALREADY_EXISTS) return fail("Image mapping unavailable");
        if(swprintf_s(name,L"Local\\FW-Request-%s",guid)<0) return fail("Bad request name");
        request_=CreateEventW(nullptr,FALSE,FALSE,name);
        if(!request_||GetLastError()==ERROR_ALREADY_EXISTS) return fail("Request event unavailable");
        if(swprintf_s(name,L"Local\\FW-Complete-%s",guid)<0) return fail("Bad response name");
        done_=CreateEventW(nullptr,FALSE,FALSE,name);
        if(!done_||GetLastError()==ERROR_ALREADY_EXISTS) return fail("Completion event unavailable");
        frame_=static_cast<Frame*>(MapViewOfFile(mapping_,FILE_MAP_ALL_ACCESS,0,0,length));
        if(!frame_) return fail("Cannot map images");
        if(width_!=w||height_!=h) qualityOnly_=false;
        width_=w;height_=h;
        *frame_=Frame{};
        frame_->version=protocol;frame_->width=w;frame_->height=h;
#if defined(FW_TRANSPORT_TEST)
        dlaa_=!qualityOnly_;
        const wchar_t* mode=dlaa_?L"--test-link-full":L"--test-link";
#else
        const unsigned setting=GetPrivateProfileIntW(L"Renderer",L"DLAA",2,L".\\FederationWar\\visuals.ini");
        dlaa_=!qualityOnly_&&prefer_dlaa(w,h,geometry(),setting);
        const wchar_t* mode=dlaa_?L"--scene-dlaa":L"--scene";
#endif
        if(swprintf_s(cmd,L"\"%s\" %s %s %u %u %lu",exe,mode,guid,w,h,GetCurrentProcessId())<0)
            return fail("Cannot form host command");
        STARTUPINFOW si{};si.cb=sizeof(si);PROCESS_INFORMATION pi{};
        if(!CreateProcessW(exe,cmd,nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&si,&pi))
            return fail("Cannot start 64-bit D3D11 renderer");
        host_=pi.hProcess;CloseHandle(pi.hThread);
        ++generation_;start_=GetTickCount();
        log("Starting scene renderer, native path remains active until ready");
        return false;
    }
    bool valid() const noexcept {
        return frame_&&frame_->version==protocol&&frame_->width==width_&&frame_->height==height_;
    }
    bool reply(Reply expected) noexcept {
        if(!valid()||frame_->completed!=seq_) return fail("Invalid or stale image response");
        if(frame_->state!=expected) {
            frame_->detail[sizeof(frame_->detail)-1]=0;
            if(frame_->state==Reply::failed&&dlaa_) {
                log(frame_->detail);
                // The failed host is exiting. Rebuild the channel and all
                // cached GPU materials on the next scene, once per size.
                pending_=false;
                retry_quality();
                return false;
            }
            return fail(frame_->detail[0]?frame_->detail:"Host declined the scene");
        }
        return true;
    }
public:
    bool retry_quality() noexcept {
        if(!dlaa_||pending_||!host_) return false;
        close();
        dlaa_=false;qualityOnly_=true;
        log("G8.2 | retrying with DLSS Quality on next scene");
        return true;
    }
    bool dlaa() const noexcept {return dlaa_;}
    bool ready(unsigned w,unsigned h) noexcept {
        if(failed_||!enabled()||!extent(w,h)) return false;
        if(!host_) return launch(w,h);
        if(!started_||pending_) {
            const DWORD rc=WaitForSingleObject(done_,0);
            if(rc==WAIT_TIMEOUT) {
                if(WaitForSingleObject(host_,0)!=WAIT_TIMEOUT||
                    GetTickCount()-(started_?sent_:start_)>(started_?2500u:30000u))
                    return fail("Host exited or unresponsive, retaining native frames");
                reset_=true;return false;
            }
            if(rc!=WAIT_OBJECT_0) {notice("Renderer completion event poll failed");return false;}
            if(!reply(started_?Reply::resolved:Reply::ready)) return false;
            if(!started_) {
                frame_->detail[sizeof(frame_->detail)-1]=0;log(frame_->detail);
                if(!frame_->source_width || !frame_->source_height ||
                   frame_->source_width>width_ || frame_->source_height>height_) return fail("Invalid host extent");
                if(dlaa_&&(frame_->source_width!=width_||frame_->source_height!=height_)) {
                    started_=true;
                    retry_quality();
                    return false;
                }
            }
            started_=true;pending_=false;reset_=true;
            if(stalls_>=3u) {
                if(retry_quality()) return false;
                return fail("Three late frames, retaining native output");
            }
        }
        if(width_!=w||height_!=h) {close();return launch(w,h);}
        if(WaitForSingleObject(host_,0)!=WAIT_TIMEOUT) return fail("Host exited");
        return true;
    }
    unsigned generation() const noexcept {return generation_;}
    Frame* staging() noexcept { return started_&&!pending_&&valid()?frame_:nullptr; }
    void skip() noexcept {reset_=true;}
    bool resolve(const Camera& c,const std::uint32_t* color,const float* z,std::uint32_t* result) noexcept {
        if(!started_||pending_||!valid()) {
            skip();notice("Renderer slot unavailable for submission");return false;
        }
        if(!color||!z||!result) {skip();notice("Incomplete scene buffers");return false;}
        if(!valid_camera(c)) {skip();notice("Invalid camera at frame submission");return false;}
        const auto n=width_*height_*4u;
        if(frame_->compact && (rgb(frame_)!=color||depth_data(frame_)!=z||output(frame_)!=result)) {
            notice("Compact frame outside the shared slot");return false;
        }
        if(rgb(frame_)!=color) std::memcpy(rgb(frame_),color,n);
        if(depth_data(frame_)!=z) std::memcpy(depth_data(frame_),z,n);
        const auto now=GetTickCount();
        const auto elapsed=now-last_;
        frame_->request=++seq_;frame_->camera=c;
        frame_->reset=(reset_||!last_||elapsed>200u)?1u:0u;
        frame_->delta_ms=static_cast<float>(std::clamp<DWORD>(elapsed,1u,200u));
        sent_=last_=now;
        // Measure only the sampled host round trip, independent of the simulation clock.
        const bool report=frames_==0u||(frames_+1u)%240u==0u;
        LARGE_INTEGER before{},after{};
        const bool timed=report&&QueryPerformanceCounter(&before);
        if(!SetEvent(request_)) return fail("Frame submission failed");
        pending_=true;
        // A late result must never overwrite a later view or HUD.
#if defined(FW_TRANSPORT_TEST)
        constexpr DWORD deadline=5000;
#else
        // Only material uploads and the initial pipeline warmup get extra time.
        const DWORD deadline=(frame_->compact>=stream::draws&&
                              (!frames_||stream::Packet(*frame_).h->images))?120u:24u;
#endif
        const DWORD rc=WaitForSingleObject(done_,deadline);
        if(rc!=WAIT_OBJECT_0) {
            reset_=true;++stalls_;
            notice(rc==WAIT_TIMEOUT?"Frame missed deadline, skipping DLSS result":"Renderer completion wait failed");
            return false;
        }
        const bool measured=timed&&QueryPerformanceCounter(&after);
        pending_=false;
        if(!reply(Reply::resolved)) return false;
        if(result!=output(frame_)) std::memcpy(result,output(frame_),n);
        stalls_=0;
        if(frame_->compact==stream::preload) {reset_=true;return true;}
        reset_=false;
        ++frames_;
        if(report) {
            char wait[48]="unavailable";
            LARGE_INTEGER frequency{};
            if(measured&&after.QuadPart>=before.QuadPart&&QueryPerformanceFrequency(&frequency)&&frequency.QuadPart>0) {
                const auto ticks=static_cast<unsigned long long>(after.QuadPart-before.QuadPart);
                if(ticks<=UINT64_MAX/1000000ull)
                    std::snprintf(wait,sizeof(wait),"%llu us",ticks*1000000ull/static_cast<unsigned long long>(frequency.QuadPart));
            }
            char info[192]{};
            std::snprintf(info,sizeof(info),"Host returned %u frames, %u x %u -> %u x %u, last wait %s",
                frames_,frame_->source_width,frame_->source_height,width_,height_,wait);
            log(info);
        }
        return true;
    }
};
inline Link& link() noexcept {static Link state;return state;}
} // namespace client
inline bool ready(unsigned w,unsigned h) noexcept {return client::link().ready(w,h);}
inline void skip() noexcept {client::link().skip();}
inline bool resolve(const Camera& c,const std::uint32_t* color,const float* z,std::uint32_t* result) noexcept {
    return client::link().resolve(c,color,z,result);
}
} // namespace fw::modern
