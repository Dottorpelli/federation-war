#include "frame.h"
#include "temporal.h"
#include "world_gpu.h"
#include "world_fixture.h"
#include "mission_photo.h"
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
    ComPtr<ID3D11ComputeShader> detail_;
    ComPtr<ID3D11ShaderResourceView> reconstructed_;
    ComPtr<ID3D11UnorderedAccessView> detailed_;
    stream::World world_;
    ComPtr<ID3D11Buffer> outputMode_;
    Temporal temporal_;
    Ngx ngx_;
    Camera last_{};
    bool first_=true;
    unsigned last_layout_=0;
    unsigned input_width_=0,input_height_=0;
    unsigned phase_=0;
    bool software_=false;
    bool clarity_=true;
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
    // Reuse the otherwise idle full-size scene during a compact draw.
    // No additional CPU readback. Clamp each correction to the neighborhood
    // and eight code values so flat colors and hard silhouettes stay intact.
    bool init_detail() {
        static constexpr char shader[]=R"hlsl(
cbuffer Layout : register(b0) { uint flags; float projectionA; uint2 raster; };
Texture2D<float> sceneZ : register(t1);
Texture2D<float2> velocity : register(t2);
float4 encode(float4 c) { return (flags&1u)?c.bgra:c; }
Texture2D<float4> image : register(t0);
RWTexture2D<unorm float4> dest : register(u0);
[numthreads(8,8,1)]
void main(uint3 id : SV_DispatchThreadID) {
    uint w,h;
    image.GetDimensions(w,h);
    if(id.x>=w || id.y>=h) return;
    int2 p=int2(id.xy);
    float4 c=image.Load(int3(p,0));
    if(id.x==0||id.y==0||id.x+1>=w||id.y+1>=h) {dest[p]=encode(c);return;}
    float3 l=image.Load(int3(p+int2(-1,0),0)).rgb;
    float3 r=image.Load(int3(p+int2(1,0),0)).rgb;
    float3 u=image.Load(int3(p+int2(0,-1),0)).rgb;
    float3 d=image.Load(int3(p+int2(0,1),0)).rgb;
    float3 lo=min(c.rgb,min(min(l,r),min(u,d)));
    float3 hi=max(c.rgb,max(max(l,r),max(u,d)));
    // A single luminance residual avoids boosting false chroma. Protect
    // silhouettes using relative view depth (distance = B / (A - z)).
    [branch] if(projectionA>0) {
        const float3 luma=float3(.2126,.7152,.0722);
        float contrast=dot(hi-lo,luma);
        if(contrast<=3.0/255.0) {dest[p]=encode(c);return;}
        int2 q=int2((float2(p)+0.5)*float2(raster)/float2(w,h));
        if(any(q<1)||any(q>=int2(raster)-1)) {dest[p]=encode(c);return;}
        float z=sceneZ.Load(int3(q,0));
        if(z>=1 || z>=projectionA) {dest[p]=encode(c);return;}
        float2 mv=velocity.Load(int3(q,0));
        float moving=smoothstep(1.0,36.0,dot(mv,mv));
        float2 dzX=abs(float2(sceneZ.Load(int3(q+int2(-1,0),0)),sceneZ.Load(int3(q+int2(1,0),0)))-z);
        float2 dzY=abs(float2(sceneZ.Load(int3(q+int2(0,-1),0)),sceneZ.Load(int3(q+int2(0,1),0)))-z);
        float2 depthJump=float2(max(dzX.x,dzX.y),max(dzY.x,dzY.y))/max(projectionA-z,1e-6);
        float edge=smoothstep(.03,.16,max(depthJump.x,depthJump.y));
        // Recover soft shoulders that have almost no one-pixel curvature.
        // Admit the wider residual only inside the same depth layer. Keep
        // the immediate 4-neighbor envelope for both scales to avoid halos.
        float fine=dot(c.rgb-.25*(l+r+u+d),luma);
        float broad=0;
        [branch] if(edge<1 && moving<1 && contrast<.40 &&
                    all(p>=2) && all(p<int2(w,h)-2) && all(q>=2) && all(q<int2(raster)-2)) {
            float2 outerX=abs(float2(sceneZ.Load(int3(q+int2(-2,0),0)),sceneZ.Load(int3(q+int2(2,0),0)))-z);
            float2 outerY=abs(float2(sceneZ.Load(int3(q+int2(0,-2),0)),sceneZ.Load(int3(q+int2(0,2),0)))-z);
            float2 outer=max(outerX,outerY);
            float same=1-smoothstep(.04,.18,max(outer.x,outer.y)/max(projectionA-z,1e-6));
            float3 ring=image.Load(int3(p+int2(-2,0),0)).rgb+image.Load(int3(p+int2(2,0),0)).rgb
                       +image.Load(int3(p+int2(0,-2),0)).rgb+image.Load(int3(p+int2(0,2),0)).rgb;
            float residual=dot(c.rgb-.25*ring,luma);
            // Avoid pulling a small detail toward the opposite edge.
            if(fine*residual>=-1e-7)
                broad=clamp(residual,-10.0/255.0,10.0/255.0)*same*(1-smoothstep(.18,.40,contrast));
        }
        bool contours=(flags&2u)!=0;
        float gate=smoothstep(3.0/255.0,14.0/255.0,contrast)*(contours?1.0:1-edge)*(1-moving);
        float detail=gate*(.75*fine+.36*broad);
        float3 enhanced=clamp(c.rgb+clamp(detail,-8.0/255.0,8.0/255.0),lo,hi);
        // Across a depth boundary, resolve detail only along a continuous
        // pair of opposite taps. Never borrow contrast from the background.
        // Reuse the four taps above. Corners have no supported axis.
        [branch] if(contours && edge>0 && moving<1) {
            float support=1-smoothstep(.015,.03,min(depthJump.x,depthJump.y));
            bool alongX=depthJump.x<depthJump.y;
            float3 a=alongX?l:u, b=alongX?r:d;
            float3 low=min(c.rgb,min(a,b)), high=max(c.rgb,max(a,b));
            float span=dot(high-low,luma);
            float weight=smoothstep(.016,.065,span)*(1-smoothstep(.30,.50,span));
            float residual=dot(c.rgb-.5*(a+b),luma);
            float amount=clamp(.50*weight*residual,-4.0/255.0,4.0/255.0);
            float3 tangent=clamp(c.rgb+amount,low,high);
            enhanced=lerp(enhanced,lerp(c.rgb,tangent,support*(1-moving)),edge);
        }
        dest[p]=encode(float4(enhanced,c.a));
        return;
    }
    float3 gain=saturate(((hi-lo)*255.0-3.0)/12.0);
    float3 correction=0.5*gain*(c.rgb-0.25*(l+r+u+d));
    float3 result=clamp(c.rgb+clamp(correction,-8.0/255.0,8.0/255.0),lo,hi);
    dest[p]=encode(float4(result,c.a));
}
)hlsl";
        D3D11_BUFFER_DESC cb{};cb.ByteWidth=16;cb.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
        if(FAILED(device_->CreateBuffer(&cb,nullptr,outputMode_.GetAddressOf()))) return false;
        ComPtr<ID3DBlob> code;
        if(FAILED(D3DCompile(shader,sizeof(shader)-1,"FW detail",nullptr,nullptr,"main","cs_5_0",
            D3DCOMPILE_ENABLE_STRICTNESS|D3DCOMPILE_OPTIMIZATION_LEVEL3,0,code.GetAddressOf(),nullptr))) return false;
        return SUCCEEDED(device_->CreateShaderResourceView(target_.Get(),nullptr,reconstructed_.GetAddressOf())) &&
            SUCCEEDED(device_->CreateUnorderedAccessView(scene_.Get(),nullptr,detailed_.GetAddressOf())) &&
            SUCCEEDED(device_->CreateComputeShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,
                                                   detail_.GetAddressOf()));
    }
    void apply_detail(unsigned width,unsigned height,bool swap=false,float plane=0.f) {
        auto* ctx=context_.Get();
        struct Layout {UINT flags;float projectionA;UINT w,h;};
        static_assert(sizeof(Layout)==16);
        const Layout mode{(swap?1u:0u)|(clarity_?2u:0u),plane,input_width_,input_height_};
        ctx->UpdateSubresource(outputMode_.Get(),0,nullptr,&mode,0,0);
        ctx->CSSetConstantBuffers(0,1,outputMode_.GetAddressOf());
        ID3D11ShaderResourceView* src[]{reconstructed_.Get(),plane>0?temporal_.depth_view():nullptr,
                                        plane>0?temporal_.motion_view():nullptr};
        auto* dst=detailed_.Get();
        ctx->CSSetShader(detail_.Get(),nullptr,0);
        ctx->CSSetShaderResources(0,3,src);
        ctx->CSSetUnorderedAccessViews(0,1,&dst,nullptr);
        ctx->Dispatch((width+7u)/8u,(height+7u)/8u,1);
        src[0]=src[1]=src[2]=nullptr;dst=nullptr;
        ctx->CSSetShaderResources(0,3,src);
        ctx->CSSetUnorderedAccessViews(0,1,&dst,nullptr);
        ctx->CSSetShader(nullptr,nullptr,0);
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
    void start(Frame& f,bool warp,bool dlaa=false) {
        software_=warp;
        clarity_=warp||GetPrivateProfileIntW(L"Renderer",L"SurfaceClarity",1,
                                             L".\\FederationWar\\visuals.ini")!=0;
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
            f.source_width=dlaa?f.width:f.width/2;
            f.source_height=dlaa?f.height:f.height/2;
            message(f,"WARP temporal input validation only");
        } else {
            require(ngx_.initialize(device_.Get(),context_.Get(),f.width,f.height,dlaa),ngx_.status());
            f.source_width=ngx_.input_width();f.source_height=ngx_.input_height();
            message(f,ngx_.status());
        }
        require(f.source_width&&f.source_height&&f.source_width<=f.width&&f.source_height<=f.height,
                "Invalid temporal dimensions");
        scene_=make(f.width,f.height,DXGI_FORMAT_R8G8B8A8_UNORM,
                    D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_UNORDERED_ACCESS);
        z_=make(f.width,f.height,DXGI_FORMAT_R32_FLOAT,D3D11_BIND_SHADER_RESOURCE);
        input_width_=f.source_width;input_height_=f.source_height;
        target_=make(f.width,f.height,DXGI_FORMAT_R8G8B8A8_UNORM,
                     D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_UNORDERED_ACCESS);
        const bool detailReady=init_detail();
        require(detailReady,"Detail pass unavailable");
        world_.initialize(device_.Get(),context_.Get(),input_width_,input_height_);
        if(!warp) {
            const auto used=std::strlen(f.detail);
            std::snprintf(f.detail+used,sizeof(f.detail)-used," | world=G8.10 AF16 detail=dual clarity=%u",clarity_?1u:0u);
        }
        read_=make(f.width,f.height,DXGI_FORMAT_R8G8B8A8_UNORM,0);
        require(temporal_.initialize(device_.Get(),context_.Get(),f.width,f.height,f.source_width,f.source_height),
                "Temporal input initialization failed");
        context_->ClearState();
    }
    void draw(Frame& f) {
        require(valid_camera(f.camera)&&std::isfinite(f.delta_ms)&&f.delta_ms>=1.f&&f.delta_ms<=200.f,
                "Invalid camera or frame interval");
        require(f.compact<=stream::preload&&f.source_width==input_width_&&f.source_height==input_height_,
                "Unexpected scene input layout");
        bool swap=false;
        if(f.compact>=stream::draws) {
            world_.process(f,temporal_.render_color(),temporal_.render_z(),temporal_.incoming(),clarity_);
            if(f.compact==stream::preload) {first_=true;return;}
            swap=stream::Packet(f).h->bgra!=0;
        }
        const bool compact=f.compact!=0;
        const bool reset=first_||f.compact!=last_layout_||f.reset!=0||cut(last_,f.camera);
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
            if(compact && detail_) {
                apply_detail(f.width,f.height,swap,f.compact==stream::draws?f.camera.a:0.f);
                context_->CopyResource(read_.Get(),scene_.Get());
            } else context_->CopyResource(read_.Get(),target_.Get());
        }
        if(software_&&compact) {
            // Expand the WARP diagnostic pattern solely to test output layout.
            auto* dst=output(&f);
            copy_rows(read_.Get(),dst,input_width_*4u,input_height_);
            for(unsigned y=f.height;y--;) for(unsigned x=f.width;x--;) {
                const auto v=dst[(y*input_height_/f.height)*input_width_+x*input_width_/f.width];
                dst[y*f.width+x]=swap?((v&0xff00ff00u)|((v&255u)<<16)|((v>>16)&255u)):v;
            }
        } else copy_rows(read_.Get(),output(&f),f.width*4u,f.height);
        first_=false;last_layout_=f.compact;last_=f.camera;phase_=(phase_+1u)%32u;
    }
    void verify_detail(Frame& f) {
        // A flat field, soft transition, hard edge and alpha sentinel.
        auto* data=rgb(&f);
        const auto n=f.width*f.height;
        for(unsigned i=0;i<n;++i) {
            const auto x=i%f.width;
            const auto v=x<40?20u:x==40?70u:x==41?170u:x<100?220u:0u;
            data[i]=0x97000000u|v*0x010101u;
        }
        context_->UpdateSubresource(target_.Get(),0,nullptr,data,f.width*4u,0);
        apply_detail(f.width,f.height);
        context_->CopyResource(read_.Get(),scene_.Get());
        copy_rows(read_.Get(),output(&f),f.width*4u,f.height);
        for(unsigned i=0;i<n;++i) {
            const auto x=i%f.width;
            const auto out=output(&f)[i];
            if(i>=f.width && i<n-f.width && (x==40||x==41)) {
                const auto v=out&255u;
                require(out==(0x97000000u|v*0x010101u) &&
                        (x==40?(v>=62u&&v<70u):(v>170u&&v<=178u)),"Incorrect detail gain");
            } else require(out==data[i],"Detail altered a flat field, border or hard edge");
        }
        // Exercise the same post-NGX dispatch with real R32 and RG32
        // textures, using a known soft edge instead of the NGX output.
        const auto count=input_width_*input_height_;
        std::vector<float> z(count,.5f),motion(2u*count,0.f);
        auto probe=[&](bool enhance) {
            context_->UpdateSubresource(temporal_.depth(),0,nullptr,z.data(),input_width_*4u,0);
            context_->UpdateSubresource(temporal_.motion(),0,nullptr,motion.data(),input_width_*8u,0);
            apply_detail(f.width,f.height,false,1.01f);
            context_->CopyResource(read_.Get(),scene_.Get());
            copy_rows(read_.Get(),output(&f),f.width*4u,f.height);
            const auto pixel=output(&f)[f.width*(f.height/2u)+40u];
            const auto v=pixel&255u;
            require(pixel==(0x97000000u|v*0x010101u)&&(enhance?(v>=62u&&v<70u):v==70u),
                    "Adaptive detail depth or motion protection failed");
        };
        probe(true);
        const auto boundary=40u*input_width_/f.width;
        for(unsigned i=0;i<count;++i) if(i%input_width_>boundary) z[i]=.95f;
        probe(false);
        std::fill(z.begin(),z.end(),.5f);
        std::fill(motion.begin(),motion.end(),8.f);
        probe(false);
        std::fill(motion.begin(),motion.end(),0.f);
        std::fill(z.begin(),z.end(),1.f);
        probe(false);
        // A center with zero short-range curvature should still respond
        // to the second ring. Reject it across a two-texel depth break.
        for(unsigned i=0;i<n;++i) {
            const auto x=i%f.width;
            const auto v=x<39?68u:x==39?70u:x==40?76u:x==41?82u:100u;
            data[i]=0x97000000u|v*0x010101u;
        }
        context_->UpdateSubresource(target_.Get(),0,nullptr,data,f.width*4u,0);
        for(unsigned pass=0;pass<2u;++pass) {
            for(unsigned i=0;i<count;++i) z[i]=(pass&&i%input_width_==boundary+2u)?.95f:.5f;
            context_->UpdateSubresource(temporal_.depth(),0,nullptr,z.data(),input_width_*4u,0);
            apply_detail(f.width,f.height,true,1.01f);
            context_->CopyResource(read_.Get(),scene_.Get());
            copy_rows(read_.Get(),output(&f),f.width*4u,f.height);
            const auto pixel=output(&f)[f.width*(f.height/2u)+40u];
            const auto v=pixel&255u;
            require(pixel==(0x97000000u|v*0x010101u)&&(pass?v==76u:(v<76u&&v>=73u)),
                    "Two-scale contrast or depth gate failed");
        }
        std::puts("G8.2 WARP adaptive detail passed: two scales, far depth break, silhouette, motion and sky.");
        std::puts("WARP detail check passed: soft edge, flat field, bounds, alpha and hard edge.");
        // The middle texel lies on a surface boundary. Cover both axes,
        // two different background colors, a corner, motion and a flat edge.
        std::fill_n(data,n,0x974a4a4au);
        std::fill(z.begin(),z.end(),.5f);
        std::fill(motion.begin(),motion.end(),0.f);
        for(unsigned j=0;j<6u;++j) {
            const unsigned x=16u+16u*j,y=40u;
            const auto idx=y*f.width+x;
            const auto q=(y*input_height_/f.height)*input_width_+x*input_width_/f.width;
            const bool alongX=j==1u;
            const unsigned step=alongX?1u:f.width;
            if(j!=5u) {data[idx-step]=0x97404040u;data[idx+step]=0x976c6c6cu;}
            data[idx+(alongX?f.width:1u)]=j==2u?0x97ffffffu:0x97000000u;
            z[q+(alongX?input_width_:1u)]=.95f;
            if(j==3u) z[q+input_width_]=.95f;
            if(j==4u) motion[2u*q]=8.f;
        }
        context_->UpdateSubresource(target_.Get(),0,nullptr,data,f.width*4u,0);
        context_->UpdateSubresource(temporal_.depth(),0,nullptr,z.data(),input_width_*4u,0);
        context_->UpdateSubresource(temporal_.motion(),0,nullptr,motion.data(),input_width_*8u,0);
        for(bool on:{false,true}) {
            clarity_=on;
            apply_detail(f.width,f.height,false,1.01f);
            context_->CopyResource(read_.Get(),scene_.Get());
            copy_rows(read_.Get(),output(&f),f.width*4u,f.height);
            for(unsigned j=0;j<6u;++j) {
                const auto actual=output(&f)[40u*f.width+16u+16u*j];
                const auto expected=on&&j<3u?0x97464646u:0x974a4a4au;
                require(actual==expected,"Contour contrast, coverage or background isolation failed");
            }
        }
        std::puts("G8.4 WARP contour detail passed: both axes, background isolation, corner, motion, flat edge, bypass.");
    }
    void verify_shadows(Frame& f) {
        const auto center=f.height/2u*f.width+f.width/2u;
        const auto nearByte=[](unsigned value,unsigned expected) {
            return value<=expected+1u&&value+1u>=expected;
        };
        for(bool on:{false,true}) {
            clarity_=on;
            for(unsigned mode=5u;mode<=10u;++mode) {
                require(fixture::material(f,false,mode),"Shadow fixture");draw(f);
                const auto c=output(&f)[center];
                const auto r=c&255u,g=(c>>8)&255u,b=(c>>16)&255u;
                std::printf("G8.4 clarity %u mode %u center %08x\n",on?1u:0u,mode,static_cast<unsigned>(c));
                const auto value=on?37u:31u;
                if(mode==8u) {
                    require(nearByte(r,value)&&nearByte(g,on?19u:15u)&&nearByte(b,on?9u:8u),"Shadow hue drift");
                } else if(mode==9u) {
                    require((c&0xffffffu)==0x563412u,"Fog changed by shadow detail");
                } else {
                    const auto expected=mode==5u?value:mode==6u?32u:mode==7u?0u:76u;
                    require(r==g&&r==b&&nearByte(r,expected),"Shadow response or bypass failed");
                }
                require((c>>24)==255u,"Shadow alpha changed");
            }
        }
        std::puts("G8.4 WARP shadow detail passed: diffuse, cutout, black, hue, fog, unlit, alpha, bypass.");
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

int smoke(bool warp,bool dlaa=false) {
    constexpr unsigned w=1280,h=720;
    std::vector<std::uint64_t> memory(bytes(w,h)/8u);
    auto& frame=*new (memory.data()) Frame{};
    frame.width=w;frame.height=h;frame.version=protocol;frame.delta_ms=16.f;
    auto& c=frame.camera;
    for(unsigned i=0;i<16;i+=5) c.view[i]=1;
    c.sx=.5f*w;c.sy=-.5f*h;c.cx=c.sx-.5f;c.cy=-c.sy-.5f;c.a=c.b=1.01f;c.k=-1.f;
    std::fill_n(rgb(&frame),w*h,0xff4090c0u);
    std::fill_n(depth_data(&frame),w*h,.505f);
    Renderer renderer;renderer.start(frame,warp,dlaa);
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
    if(warp) renderer.verify_detail(frame);
    for(unsigned i=0;i<5u;++i) {
        c.view[12]=i>=3u?4.f/static_cast<float>(iw):0.f;
        frame.reset=i==4u;
        require(fixture::scene(frame,!i),"World packet construction");
        renderer.draw(frame);
        if(!i) continue;
        if(warp) {
            require(fixture::verify(frame),"World color, clear, fog, blend or depth mismatch");
            renderer.verify_inputs(frame,i==3u?-1.f:0.f);
        } else require((output(&frame)[(w*h)/2+w/2]&0xffffffu)!=0,"Empty world DLSS result");
    }
    if(warp) {
        std::puts("G8 world passed on WARP: depth, reprojection, reset, material, fog, blending.");
        // Full-size geometry and temporal inputs at QHD. A marked
        // one-pixel feature must survive in the input before inference.
        {
            constexpr unsigned qw=2560,qh=1440;
            std::vector<std::uint64_t> nativeMemory(bytes(qw,qh)/8u);
            auto& native=*new (nativeMemory.data()) Frame{};
            native.version=protocol;native.width=qw;native.height=qh;native.delta_ms=16;
            native.camera=c;native.camera.sx=1280;native.camera.sy=-720;
            native.camera.cx=1279.5f;native.camera.cy=719.5f;
            Renderer full;full.start(native,true,true);
            require(native.source_width==qw&&native.source_height==qh,"Full raster mismatch");
            require(fixture::scene(native,true),"QHD materials");full.draw(native);
            require(fixture::scene(native,false,true),"QHD scene");full.draw(native);
            require(fixture::verify(native,true),"QHD layout mismatch");
            full.verify_inputs(native,0.f);
            require(photo::round_trip(native),"BGRA mission PNG round trip");
            require(fixture::scene(native,false,false),"QHD RGB photo fixture");full.draw(native);
            require(fixture::verify(native,false)&&photo::round_trip(native),"RGBA mission PNG round trip");
            std::puts("G8.4 WARP mission photos passed: QHD PNG, RGB/BGR, orientation, held key, focus and alpha.");
            native.compact=1;native.reset=1;
            std::fill_n(rgb(&native),qw*qh,0xff121212u);
            std::fill_n(depth_data(&native),qw*qh,.505f);
            rgb(&native)[qh/2u*qw+qw/2u]=0xff4090c0u;
            full.draw(native);
            full.verify_inputs(native,0.f);
            require(std::equal(rgb(&native),rgb(&native)+qw*qh,output(&native)),"QHD resampling detected");
            full.verify_detail(native);
            require(fixture::material(native,true),"Material upload fixture");full.draw(native);
            for(unsigned mode=0;mode<5u;++mode) {
                require(fixture::material(native,false,mode),"Material draw fixture");full.draw(native);
                const auto color=output(&native)[qh/2u*qw+qw/2u];
                const auto value=color&255u;
                std::printf("G8.3 material mode %u center %08x\n",mode,static_cast<unsigned>(color));
                require((color&0xffffffu)==value*0x010101u&&
                        (mode==0u?(value>=75u&&value<=78u):value==80u),"Incorrect material filtering");
            }
            std::puts("G8.3 WARP material detail passed: opaque, cutout, decal, point and transparency.");
            full.verify_shadows(native);
            std::puts("G8.2 WARP 2560x1440 native raster, BGRA, exact texels and full-resolution detail passed.");
        }
        // Repeat at UHD with real render targets, row strides and a cut.
        constexpr unsigned uw=3840,uh=2160;
        std::vector<std::uint64_t> large(bytes(uw,uh)/8u);
        auto& four=*new (large.data()) Frame{};
        four.version=protocol;four.width=uw;four.height=uh;four.delta_ms=16;
        four.camera=c;four.camera.sx=1920;four.camera.sy=-1080;
        four.camera.cx=1919.5f;four.camera.cy=1079.5f;
        Renderer uhd;uhd.start(four,true);
        require(fixture::scene(four,true),"UHD materials");uhd.draw(four);
        require(fixture::scene(four,false,true),"UHD scene");uhd.draw(four);
        require(fixture::verify(four,true),"UHD layout mismatch");
        uhd.verify_inputs(four,0);
        std::puts("G8 world 3840x2160 verified on WARP.");
    } else std::puts("Four additional NVIDIA evaluations from D3D11 geometry passed.");
    std::puts(warp?"WARP temporal inputs passed. No NVIDIA inference.":"Four NVIDIA DLSS evaluations passed.");
    return 0;
}
int serve(const wchar_t* id,unsigned w,unsigned h,DWORD pid,bool test,bool dlaa) {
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
    photo::CameraRoll photos;
    try {
        renderer.start(f,test,dlaa);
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
            if(!test) photos.after_world(f,pid);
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
        if(argc==2&&std::wcscmp(argv[1],L"--check-dlaa")==0) return fw::modern::smoke(false,true);
        if(argc==6) {
            const bool fullTest=std::wcscmp(argv[1],L"--test-link-full")==0;
            const bool test=fullTest||std::wcscmp(argv[1],L"--test-link")==0;
            const bool dlaa=fullTest||std::wcscmp(argv[1],L"--scene-dlaa")==0;
            if(test||dlaa||std::wcscmp(argv[1],L"--scene")==0)
                return fw::modern::serve(argv[2],std::wcstoul(argv[3],nullptr,10),std::wcstoul(argv[4],nullptr,10),
                    std::wcstoul(argv[5],nullptr,10),test,dlaa);
        }
        std::puts("Federation War | D3D11 scene renderer using NVIDIA DLSS Super Resolution.\n"
                  "Use --check-rtx for Quality or --check-dlaa for native resolution.");
        return 2;
    } catch(const std::exception& ex) {std::fprintf(stderr,"%s\n",ex.what());return 1;}
}
