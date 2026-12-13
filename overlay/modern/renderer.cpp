#include "frame.h"
#include "temporal.h"
#include "ngx_backend.h"
#include <d3d11.h>
#include <wrl/client.h>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <vector>
#include <string>
#include <stdexcept>
#include <memory>

using Microsoft::WRL::ComPtr;
namespace fw::modern {
namespace {
void require(bool ok,const char* why) {if(!ok) throw std::runtime_error(why);}
struct Handle {
    HANDLE value;
    ~Handle() {if(value) CloseHandle(value);}
};
struct View {
    Frame* f;
    ~View() {if(f) UnmapViewOfFile(f);}
};
void message(Frame& f,const char* s) {
    std::snprintf(f.detail,sizeof(f.detail),"%.*s",static_cast<int>(sizeof(f.detail)-1u),s);
}
using Texture=ComPtr<ID3D11Texture2D>;
class Renderer {
    ComPtr<ID3D11Device> device_;
    ComPtr<ID3D11DeviceContext> context_;
    Texture scene_,z_,target_,read_;
    Temporal temporal_;
    Ngx ngx_;
    Camera last_{};
    bool first_=true,last_compact_=false;
    unsigned input_width_=0,input_height_=0;
    unsigned phase_=0;
    bool software_=false;
    Texture make(UINT w,UINT h,DXGI_FORMAT format,UINT flags) {
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width=w;desc.Height=h;desc.Format=format;
        desc.ArraySize=1;desc.MipLevels=1;desc.SampleDesc.Count=1;
        desc.BindFlags=flags;
        desc.Usage=flags?D3D11_USAGE_DEFAULT:D3D11_USAGE_STAGING;
        desc.CPUAccessFlags=flags?0u:static_cast<UINT>(D3D11_CPU_ACCESS_READ);
        Texture texture;
        require(SUCCEEDED(device_->CreateTexture2D(&desc,nullptr,texture.GetAddressOf())),"D3D11 texture unavailable");
        return texture;
    }
    void copy_rows(ID3D11Texture2D* staging,void* out,UINT pitch,UINT height) {
        D3D11_MAPPED_SUBRESOURCE map{};
        require(SUCCEEDED(context_->Map(staging,0,D3D11_MAP_READ,0,&map)),"Renderer readback failed");
        const auto* src=static_cast<const std::uint8_t*>(map.pData);
        auto* dst=static_cast<std::uint8_t*>(out);
        if(src&&map.RowPitch==pitch)
            std::memcpy(dst,src,static_cast<std::size_t>(pitch)*height);
        else if(src&&map.RowPitch>pitch) for(UINT y=0;y<height;++y)
            std::memcpy(dst+static_cast<std::size_t>(y)*pitch,src+static_cast<std::size_t>(y)*map.RowPitch,pitch);
        context_->Unmap(staging,0);
        require(src&&map.RowPitch>=pitch,"Renderer readback stride");
    }
public:
    void start(Frame& f,bool warp) {
        software_=warp;
        const D3D_FEATURE_LEVEL levels[]{D3D_FEATURE_LEVEL_11_0};
        // On hybrid PCs the default adapter can be the integrated GPU.
        ComPtr<IDXGIAdapter1> gpu;
        if(!warp) {
            ComPtr<IDXGIFactory1> factory;
            require(SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(factory.GetAddressOf()))),"DXGI unavailable");
            for(UINT index=0;;++index) {
                ComPtr<IDXGIAdapter1> candidate;
                if(factory->EnumAdapters1(index,candidate.GetAddressOf())!=S_OK) break;
                DXGI_ADAPTER_DESC1 desc{};
                if(SUCCEEDED(candidate->GetDesc1(&desc))&&desc.VendorId==0x10de&&
                   !(desc.Flags&DXGI_ADAPTER_FLAG_SOFTWARE)) { gpu=candidate;break; }
            }
            require(gpu.Get()!=nullptr,"No NVIDIA hardware adapter found");
        }
        require(SUCCEEDED(D3D11CreateDevice(gpu.Get(),warp?D3D_DRIVER_TYPE_WARP:D3D_DRIVER_TYPE_UNKNOWN,
            nullptr,0,levels,1,D3D11_SDK_VERSION,device_.GetAddressOf(),nullptr,context_.GetAddressOf())),
            "D3D11 feature level 11_0 unavailable");
        if(warp) {
            require(!ngx_.initialize(device_.Get(),context_.Get(),f.width,f.height),"WARP accepted for NGX");
            f.source_width=f.width/2;f.source_height=f.height/2;
            message(f,"WARP temporal input validation only");
        } else {
            require(ngx_.initialize(device_.Get(),context_.Get(),f.width,f.height),ngx_.status());
            f.source_width=ngx_.input_width();f.source_height=ngx_.input_height();
            message(f,ngx_.status());
        }
        require(f.source_width&&f.source_height&&f.source_width<=f.width&&f.source_height<=f.height,
                "Invalid temporal dimensions");
        scene_=make(f.width,f.height,DXGI_FORMAT_R8G8B8A8_UNORM,D3D11_BIND_SHADER_RESOURCE);
        z_=make(f.width,f.height,DXGI_FORMAT_R32_FLOAT,D3D11_BIND_SHADER_RESOURCE);
        input_width_=f.source_width;input_height_=f.source_height;
        target_=make(f.width,f.height,DXGI_FORMAT_R8G8B8A8_UNORM,
                     D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_UNORDERED_ACCESS);
        read_=make(f.width,f.height,DXGI_FORMAT_R8G8B8A8_UNORM,0);
        require(temporal_.initialize(device_.Get(),context_.Get(),f.width,f.height,f.source_width,f.source_height),
                "Temporal input initialization failed");
        context_->ClearState();
    }
    void draw(Frame& f) {
        require(valid_camera(f.camera)&&std::isfinite(f.delta_ms)&&f.delta_ms>=1.f&&f.delta_ms<=200.f,
                "Invalid camera or frame interval");
        require(f.compact<=1u&&f.source_width==input_width_&&f.source_height==input_height_,
                "Unexpected scene input layout");
        const bool compact=f.compact==1u;
        const bool reset=first_||compact!=last_compact_||f.reset!=0||cut(last_,f.camera);
        if(reset) phase_=0;
        const float jx=compact?f.jitter_x:jitter(phase_,2),jy=compact?f.jitter_y:jitter(phase_,3);
        // The dedicated context starts clean. Temporal unbinds all compute
        // resources and we clear any NGX state immediately after evaluation.
        require(temporal_.prepare(scene_.Get(),z_.Get(),f,jx,jy,reset),"Temporal dispatch failed");
        if(software_) {
            // Software diagnostic only. Preserve the full-size transport test.
            if(compact) context_->CopySubresourceRegion(read_.Get(),0,0,0,0,temporal_.color(),0,nullptr);
            else context_->CopyResource(read_.Get(),scene_.Get());
        } else {
            require(ngx_.evaluate(temporal_.color(),temporal_.depth(),temporal_.motion(),
                target_.Get(),jx,jy,reset,f.delta_ms),ngx_.status());
            context_->ClearState();
            context_->CopyResource(read_.Get(),target_.Get());
        }
        if(software_&&compact) {
            // Expand the WARP diagnostic pattern solely to test output layout.
            auto* dst=output(&f);
            copy_rows(read_.Get(),dst,input_width_*4u,input_height_);
            for(unsigned y=f.height;y--;) for(unsigned x=f.width;x--;)
                dst[y*f.width+x]=dst[(y*input_height_/f.height)*input_width_+x*input_width_/f.width];
        } else copy_rows(read_.Get(),output(&f),f.width*4u,f.height);
        first_=false;last_compact_=compact;last_=f.camera;phase_=(phase_+1u)%32u;
    }
    void verify_inputs(const Frame& f,float expected) {
        const auto w=f.source_width,h=f.source_height;
        auto at=[&](ID3D11Texture2D* tex,DXGI_FORMAT format,UINT size){
            auto stage=make(w,h,format,0);
            context_->CopyResource(stage.Get(),tex);
            std::vector<std::uint32_t> data(static_cast<std::size_t>(w)*h*size/4u);
            copy_rows(stage.Get(),data.data(),w*size,h);
            return data;
        };
        auto mv=at(temporal_.motion(),DXGI_FORMAT_R32G32_FLOAT,8);
        auto depth=at(temporal_.depth(),DXGI_FORMAT_R32_FLOAT,4);
        auto color=at(temporal_.color(),DXGI_FORMAT_R8G8B8A8_UNORM,4);
        const auto center=h/2u*w+w/2u;
        float value[2]{},z=0.f;
        std::memcpy(value,&mv[2u*center],8);std::memcpy(&z,&depth[center],4);
        std::printf("Temporal inputs: motion %.4f,%.4f depth %.4f color %08x\n",
                    value[0],value[1],z,color[center]);
        require(std::abs(value[0]-expected)<.025f&&std::abs(value[1])<.025f&&
            std::abs(z-.505f)<.0001f&&(color[center]&0xffffffu)==0x4090c0u,"Unexpected temporal inputs");
    }
};

int smoke(bool warp) {
    constexpr unsigned w=1280,h=720;
    std::vector<std::uint64_t> memory(bytes(w,h)/8u);
    auto& frame=*new (memory.data()) Frame{};
    frame.width=w;frame.height=h;frame.version=protocol;frame.delta_ms=16.f;
    auto& c=frame.camera;
    for(unsigned i=0;i<16;i+=5) c.view[i]=1;
    c.sx=.5f*w;c.sy=-.5f*h;c.cx=c.sx-.5f;c.cy=-c.sy-.5f;c.a=c.b=1.01f;c.k=-1.f;
    std::fill_n(rgb(&frame),w*h,0xff4090c0u);
    std::fill_n(depth_data(&frame),w*h,.505f);
    Renderer renderer;renderer.start(frame,warp);
    std::puts(frame.detail);
    auto altered=c;altered.sx*=2.f;
    require(cut(c,altered),"Lens cut not detected");
    const unsigned iw=frame.source_width,ih=frame.source_height;
    for(unsigned layout=0;layout<2u;++layout) {
        frame.compact=layout;
        if(layout&&warp) {
            // A single marked texel reveals a second jitter pass, wrong
            // row pitch or accidental sampling of the unused slot tail.
            std::fill_n(rgb(&frame),w*h,0u);
            std::fill_n(depth_data(&frame),w*h,1.f);
            std::fill_n(rgb(&frame),iw*ih,0xff4080b0u);
            std::fill_n(depth_data(&frame),iw*ih,.705f);
            rgb(&frame)[ih/2u*iw+iw/2u]=0xff4090c0u;
            depth_data(&frame)[ih/2u*iw+iw/2u]=.505f;
            rgb(&frame)[iw*ih-1u]=0xffccbbaau;
        }
        for(unsigned i=0;i<(warp?4u:2u);++i) {
            frame.reset=i==3?1u:0u;
            frame.jitter_x=jitter(i+4u,2);frame.jitter_y=jitter(i+4u,3);
            c.view[12]=i>=(warp?2u:1u)?4.f/static_cast<float>(iw):0.f;
            renderer.draw(frame);
            if(warp) {
                renderer.verify_inputs(frame,i==2?-1.f:0.f);
                if(layout) require(output(&frame)[w*h-1u]==0xffccbbaau&&
                    output(&frame)[h/2*w+w/2]==0xff4090c0u,"Compact WARP readback failed");
            } else require((output(&frame)[(w*h)/2+w/2]&0xffffffu)!=0,"Empty DLSS result");
        }
        if(layout&&warp) std::puts("Reduced raster, jitter, motion, reset and readback passed on WARP.");
    }
    std::puts(warp?"WARP temporal inputs passed. No NVIDIA inference.":"Four NVIDIA DLSS evaluations passed.");
    return 0;
}
int serve(const wchar_t* id,unsigned w,unsigned h,DWORD pid,bool test) {
    require(bytes(w,h)&&pid&&std::wcslen(id)==38&&id[0]==L'{'&&id[37]==L'}',"Invalid scene arguments");
    const auto name=[&](const wchar_t* key){return std::wstring(L"Local\\FW-")+key+L"-"+id;};
    Handle mapping{OpenFileMappingW(FILE_MAP_ALL_ACCESS,FALSE,name(L"Scene").c_str())};
    Handle incoming{OpenEventW(SYNCHRONIZE,FALSE,name(L"Request").c_str())};
    Handle outgoing{OpenEventW(EVENT_MODIFY_STATE,FALSE,name(L"Complete").c_str())};
    Handle parent{OpenProcess(SYNCHRONIZE,FALSE,pid)};
    require(mapping.value&&incoming.value&&outgoing.value&&parent.value,"Scene channel unavailable");
    View view{static_cast<Frame*>(MapViewOfFile(mapping.value,FILE_MAP_ALL_ACCESS,0,0,bytes(w,h)))};
    require(view.f!=nullptr,"Scene mapping unavailable");
    auto& f=*view.f;
    auto check=[&]{require(f.version==protocol&&f.width==w&&f.height==h,"Scene header mismatch");};
    check();
    const HANDLE handles[]{parent.value,incoming.value};
    Renderer renderer;
    try {
        renderer.start(f,test);
        f.state=Reply::ready;
        require(SetEvent(outgoing.value)!=FALSE,"Cannot publish ready");
        std::uint64_t serial=0;
        for(;;) {
            const DWORD result=WaitForMultipleObjects(2,handles,FALSE,INFINITE);
            if(result==WAIT_OBJECT_0) return 0;
            require(result==WAIT_OBJECT_0+1,"Cannot wait for scene");
            check();
            if(f.state==Reply::stop) return 0;
            require(f.request==++serial,"Frame sequence mismatch");
            renderer.draw(f);
            f.completed=serial;f.state=Reply::resolved;
            require(SetEvent(outgoing.value)!=FALSE,"Frame response unavailable");
        }
    } catch(const std::exception& e) {
        message(f,e.what());f.completed=f.request;f.state=Reply::failed;
        SetEvent(outgoing.value);return 1;
    }
}
} // namespace
} // namespace fw::modern
int wmain(int argc,wchar_t** argv) {
    try {
        if(argc==2&&std::wcscmp(argv[1],L"--self-test")==0) return fw::modern::smoke(true);
        if(argc==2&&std::wcscmp(argv[1],L"--check-rtx")==0) return fw::modern::smoke(false);
        if(argc==6&&(std::wcscmp(argv[1],L"--scene")==0||std::wcscmp(argv[1],L"--test-link")==0))
            return fw::modern::serve(argv[2],std::wcstoul(argv[3],nullptr,10),std::wcstoul(argv[4],nullptr,10),
                std::wcstoul(argv[5],nullptr,10),std::wcscmp(argv[1],L"--test-link")==0);
        std::puts("Federation War | D3D11 scene renderer using NVIDIA DLSS Super Resolution.\n"
                  "Use --check-rtx to validate the GPU or start your game as usual.");
        return 2;
    } catch(const std::exception& ex) {std::fprintf(stderr,"%s\n",ex.what());return 1;}
}
