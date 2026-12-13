#pragma once
#include "world_packet.h"
#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <future>
#include <utility>
#include <vector>

// The only image source is the just-resolved mission buffer. No desktop,
// window, display, menu or external overlay is sampled.
namespace fw::modern::photo {
using Microsoft::WRL::ComPtr;
inline constexpr wchar_t folder[]=L"FederationWar\\Screenshots";
struct Apartment {
    HRESULT result=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    ~Apartment() {if(SUCCEEDED(result)) CoUninitialize();}
};
struct Temporary {
    wchar_t path[MAX_PATH]{};
    bool create(const wchar_t* directory) noexcept {
        return GetTempFileNameW(directory,L"FWP",0,path)!=0;
    }
    ~Temporary() {if(*path) DeleteFileW(path);}
};
struct Picture {
    UINT w,h;
    bool bgra;
    std::vector<std::uint32_t> pixels;
    explicit Picture(Frame& f):w(f.width),h(f.height),bgra(stream::Packet(f).h->bgra!=0),
        pixels(output(&f),output(&f)+static_cast<std::size_t>(w)*h) {}
    // Drop the transport alpha. The first 3*N bytes fit inside the owned
    // 4*N buffer. Read each complete source pixel before packing it.
    BYTE* pack() noexcept {
        auto* const dst=reinterpret_cast<BYTE*>(pixels.data());
        for(std::size_t i=0;i<pixels.size();++i) {
            const auto v=pixels[i];
            dst[3*i]=static_cast<BYTE>(v>>(bgra?0:16));
            dst[3*i+1]=static_cast<BYTE>(v>>8);
            dst[3*i+2]=static_cast<BYTE>(v>>(bgra?16:0));
        }
        return dst;
    }
};
inline bool encode(IWICImagingFactory* factory,const wchar_t* path,Picture& shot) noexcept {
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> frame;
    WICPixelFormatGUID format=GUID_WICPixelFormat24bppBGR;
    return SUCCEEDED(factory->CreateStream(stream.GetAddressOf()))&&
        SUCCEEDED(stream->InitializeFromFilename(path,GENERIC_WRITE))&&
        SUCCEEDED(factory->CreateEncoder(GUID_ContainerFormatPng,nullptr,encoder.GetAddressOf()))&&
        SUCCEEDED(encoder->Initialize(stream.Get(),WICBitmapEncoderNoCache))&&
        SUCCEEDED(encoder->CreateNewFrame(frame.GetAddressOf(),nullptr))&&
        SUCCEEDED(frame->Initialize(nullptr))&&SUCCEEDED(frame->SetSize(shot.w,shot.h))&&
        SUCCEEDED(frame->SetPixelFormat(&format))&&IsEqualGUID(format,GUID_WICPixelFormat24bppBGR)&&
        SUCCEEDED(frame->WritePixels(shot.h,shot.w*3u,shot.w*shot.h*3u,shot.pack()))&&
        SUCCEEDED(frame->Commit())&&SUCCEEDED(encoder->Commit());
}
inline bool save(Picture shot,SYSTEMTIME now) noexcept {
    Apartment com;
    ComPtr<IWICImagingFactory> factory;
    if(FAILED(com.result)||FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,
        CLSCTX_INPROC_SERVER,IID_PPV_ARGS(factory.GetAddressOf())))) return false;
    if(!CreateDirectoryW(folder,nullptr)&&GetLastError()!=ERROR_ALREADY_EXISTS) return false;
    Temporary temp;
    if(!temp.create(folder)||!encode(factory.Get(),temp.path,shot)) return false;
    wchar_t path[MAX_PATH]{};
    if(swprintf_s(path,L"%ls\\FW-%04u%02u%02u-%02u%02u%02u-%03u.png",folder,
        unsigned(now.wYear),unsigned(now.wMonth),unsigned(now.wDay),unsigned(now.wHour),
        unsigned(now.wMinute),unsigned(now.wSecond),unsigned(now.wMilliseconds))<=0) return false;
    // Keep an existing screenshot intact even if the clock repeats.
    if(!MoveFileW(temp.path,path)) return false;
    temp.path[0]=0;
    return true;
}
struct Trigger {
    bool armed=false;
    bool pressed(bool focused,bool control,bool f11) noexcept {
        if(!focused) {armed=false;return false;}
        if(!f11) {armed=true;return false;}
        const bool fire=armed&&control;
        armed=false;
        return fire;
    }
};
class CameraRoll {
    Trigger key_;
    std::future<bool> pending_;
    static void report(bool ok) noexcept {
        const char* line=ok?"Mission photo saved in FederationWar/Screenshots\r\n"
                           :"Mission photo unavailable (busy or write failed)\r\n";
        HANDLE log=CreateFileW(L"FederationWar\\renderer.log",FILE_APPEND_DATA,
            FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(log!=INVALID_HANDLE_VALUE) {
            DWORD written=0;
            WriteFile(log,line,static_cast<DWORD>(std::strlen(line)),&written,nullptr);
            CloseHandle(log);
        }
    }
public:
    void after_world(Frame& f,DWORD parent) noexcept {
        if(f.compact!=stream::draws) return;
        try {
            if(pending_.valid()&&pending_.wait_for(std::chrono::seconds(0))==std::future_status::ready)
                report(pending_.get());
            DWORD foreground=0;
            GetWindowThreadProcessId(GetForegroundWindow(),&foreground);
            if(foreground!=parent) {key_.pressed(false,false,false);return;}
            if(!key_.pressed(true,(GetAsyncKeyState(VK_CONTROL)&0x8000)!=0,
                                  (GetAsyncKeyState(VK_F11)&0x8000)!=0)) return;
            if(pending_.valid()) {report(false);return;}
            SYSTEMTIME now{};
            GetLocalTime(&now);
            // Copy before releasing the slot. The worker never sees IPC
            // pointers, and an encoder error cannot abort the renderer.
            pending_=std::async(std::launch::async,save,Picture(f),now);
        } catch(...) {report(false);}
    }
};

// WARP only. Round-trip a marked native-size world in both channel orders.
// The temporary file is private to the test and never enters the game folder.
inline bool round_trip(Frame& f) {
    Trigger key;
    if(key.pressed(false,true,true)||key.pressed(true,true,true)||key.pressed(true,true,false)||
       !key.pressed(true,true,true)||key.pressed(true,true,true)||key.pressed(true,false,false)||
       key.pressed(true,false,true)||key.pressed(true,true,true)) return false;
    Apartment com;
    ComPtr<IWICImagingFactory> factory;
    if(FAILED(com.result)||FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,
        CLSCTX_INPROC_SERVER,IID_PPV_ARGS(factory.GetAddressOf())))) return false;
    wchar_t dir[MAX_PATH]{};
    const auto length=GetTempPathW(MAX_PATH,dir);
    if(!length||length>=MAX_PATH) return false;
    Picture shot(f);
    const auto pixelCount=shot.pixels.size();
    shot.pixels.front()=0x00123456u;
    shot.pixels.back()=0x9733aacdu;
    const auto expected=shot.pixels;
    Temporary file;
    if(!file.create(dir)||!encode(factory.Get(),file.path,shot)) return false;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> decoded;
    ComPtr<IWICBitmapSource> rgb24;
    GUID format{};
    UINT w=0,h=0;
    if(FAILED(factory->CreateDecoderFromFilename(file.path,nullptr,GENERIC_READ,
            WICDecodeMetadataCacheOnLoad,decoder.GetAddressOf()))||
       FAILED(decoder->GetContainerFormat(&format))||!IsEqualGUID(format,GUID_ContainerFormatPng)||
       FAILED(decoder->GetFrame(0,decoded.GetAddressOf()))||FAILED(decoded->GetSize(&w,&h))||
       w!=f.width||h!=f.height||FAILED(WICConvertBitmapSource(GUID_WICPixelFormat24bppRGB,
            decoded.Get(),rgb24.GetAddressOf()))) return false;
    std::vector<BYTE> bytesRGB(pixelCount*3u);
    if(FAILED(rgb24->CopyPixels(nullptr,w*3u,w*h*3u,bytesRGB.data()))) return false;
    for(std::size_t i=0;i<pixelCount;++i) {
        const auto v=expected[i];
        if(bytesRGB[3*i]!=BYTE(v>>(shot.bgra?16:0))||bytesRGB[3*i+1]!=BYTE(v>>8)||
           bytesRGB[3*i+2]!=BYTE(v>>(shot.bgra?0:16))) return false;
    }
    return true;
}
} // namespace fw::modern::photo
