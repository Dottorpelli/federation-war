#pragma once
#include "world_packet.h"
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <cmath>
#include <utility>

namespace fw::modern {
namespace temporal_detail {
// D3D7 supplies row-vector affine transforms, with translation at 12..14.
inline bool rigid(const Camera& c) noexcept {
    for(float x:c.view) if(!std::isfinite(x)) return false;
    const float* m=c.view;
    if(std::abs(m[3])>.001f||std::abs(m[7])>.001f||std::abs(m[11])>.001f||
       std::abs(m[15]-1.f)>.001f) return false;
    for(int i=0;i<3;++i) for(int j=i;j<3;++j) {
        float dot=0.f;
        for(int s=0;s<3;++s) dot+=m[4*s+i]*m[4*s+j];
        if(std::abs(dot-(i==j?1.f:0.f))>.003f) return false;
    }
    return std::isfinite(c.sx)&&std::isfinite(c.sy)&&std::isfinite(c.cx)&&std::isfinite(c.cy)&&
           std::isfinite(c.a)&&std::isfinite(c.b)&&std::isfinite(c.k)&&
           std::abs(c.sx)>1.e-5f&&std::abs(c.sy)>1.e-5f&&std::abs(c.k)>1.e-5f&&c.a>0.f&&c.b>0.f;
}
struct Vec4 { float x,y,z,w; };
struct Constants {
    Vec4 size,phase,proj,depth,old_proj,old_depth;
    Vec4 transform[3];
};
static_assert(sizeof(Constants)==144);
inline Vec4 projection(const Camera& c) noexcept {return {c.sx,c.sy,c.cx,c.cy};}

// Compose V_current^-1 * V_previous on CPU. The reciprocal basis handles
// roundoff in the native rotation and avoids subtracting two large world
// positions at every pixel. Last component is the translated view origin.
inline void relative(const Camera& cur,const Camera& prev,Vec4 (&out)[3]) noexcept {
    const auto* v=cur.view;
    const double a=v[0],b=v[1],c=v[2],d=v[4],e=v[5],f=v[6],g=v[8],h=v[9],i=v[10];
    const double adj[3][3]={{e*i-f*h,c*h-b*i,b*f-c*e},
                            {f*g-d*i,a*i-c*g,c*d-a*f},
                            {d*h-e*g,b*g-a*h,a*e-b*d}};
    const double det=a*adj[0][0]+b*adj[1][0]+c*adj[2][0];
    for(int j=0;j<3;++j) {
        double coeff[3]{},t=prev.view[12+j];
        for(int row=0;row<3;++row) {
            for(int col=0;col<3;++col) coeff[row]+=adj[row][col]*prev.view[4*col+j];
            coeff[row]/=det;
            t-=v[12+row]*coeff[row];
        }
        out[j]={static_cast<float>(coeff[0]),static_cast<float>(coeff[1]),
                static_cast<float>(coeff[2]),static_cast<float>(t)};
    }
}
inline constexpr char shader[]=R"hlsl(
cbuffer Setup : register(b0) {
    float4 sizePx;       // full size, input size
    float4 phase;        // current and previous sample offsets, input pixels
    float4 proj;         // sx,sy,cx,cy in the full native raster
    float4 depthEq;      // depth=a-b*(k/view.z), history enabled
    float4 oldProj;
    float4 oldDepthEq;   // xyz: previous depth equation. w: source raster already jittered.
    float4 relX,relY,relZ;
};
Texture2D<float4> sourceRGB : register(t0);
Texture2D<float> sourceZ : register(t1);
Texture2D<float4> historyRGB : register(t2);
Texture2D<float> historyZ : register(t3);
SamplerState clampLinear : register(s0);
RWTexture2D<unorm float4> inputRGB : register(u0);
RWTexture2D<float> inputZ : register(u1);
RWTexture2D<float2> inputMV : register(u2);

float errorRGB(float3 a,float3 b) {
    return dot(abs(a-b),float3(0.30,0.55,0.15));
}
float3 previousRGB(float2 p) {
    return historyRGB.SampleLevel(clampLinear,p/sizePx.zw,0).rgb;
}
float3 currentRGB(float2 p) {
    return sourceRGB.SampleLevel(clampLinear,p/sizePx.zw,0).rgb;
}

// Estimate a small residual only for local, textured changes. Native XYZRHW
// vertices contain no previous pose. Reject flat regions, competing matches,
// occlusions and large depth changes rather than following unrelated edges.
float2 refine(float2 now,float2 base,float expectedDistance,float3 center) {
    if(any(now<1.5)||any(now>sizePx.zw-1.5)||
       any(base<3.5)||any(base>sizePx.zw-3.5)) return 0;
    float initial=errorRGB(center,previousRGB(base));
    [branch] if(initial<0.09) return 0;
    float2 dx=float2(1,0),dy=float2(0,1);
    float3 l=currentRGB(now-dx),r=currentRGB(now+dx);
    float3 u=currentRGB(now-dy),d=currentRGB(now+dy);
    float contrast=errorRGB(l,center)+errorRGB(r,center)+errorRGB(u,center)+errorRGB(d,center);
    [branch] if(contrast<0.22) return 0;
    float best=10,second=10;
    float2 shift=0;
    [loop] for(int y=-2;y<=2;++y) [loop] for(int x=-2;x<=2;++x) {
        if(x==0&&y==0) continue;
        float2 delta=float2(x,y);
        float2 p=base+delta;
        float z=historyZ.Load(int3(int2(p),0));
        if(z>=1 || abs((oldDepthEq.x-z)*expectedDistance-oldDepthEq.y)>0.035*oldDepthEq.y) continue;
        float cost=errorRGB(center,previousRGB(p));
        if(cost>0.08 || cost>initial*0.5) continue;
        cost=(cost*2+errorRGB(l,previousRGB(p-dx))+errorRGB(r,previousRGB(p+dx))+
              errorRGB(u,previousRGB(p-dy))+errorRGB(d,previousRGB(p+dy)))/6;
        if(cost<best) { second=best; best=cost; shift=delta; }
        else second=min(second,cost);
    }
    if(best>0.055 || second<best*1.35+0.012) return 0;
    float reference=(initial*2+errorRGB(l,previousRGB(base-dx))+errorRGB(r,previousRGB(base+dx))+
                     errorRGB(u,previousRGB(base-dy))+errorRGB(d,previousRGB(base+dy)))/6;
    return best<reference*0.45 ? shift : float2(0,0);
}

[numthreads(8,8,1)]
void main(uint3 id : SV_DispatchThreadID) {
    if(any(id.xy>=uint2(sizePx.zw))) return;
    float2 samplePx=float2(id.xy)+0.5+phase.xy;
    float2 uv=samplePx/sizePx.zw;
    float2 full=uv*sizePx.xy;
    // The reduced D3D7 raster already samples at pixel center + jitter.
    // Keep that location for reprojection, read the exact input texel.
    bool compact=oldDepthEq.w>0;
    float4 rgb=compact?sourceRGB.Load(int3(id.xy,0)):sourceRGB.SampleLevel(clampLinear,uv,0);
    int2 texel=compact?int2(id.xy):clamp(int2(full),int2(0,0),int2(sizePx.xy)-1);
    float z=sourceZ.Load(int3(texel,0));
    if(!isfinite(z)||z<0||z>1) z=1;
    // Compact uploads already occupy this frame's pair. Only motion is writable.
    [branch] if(!compact) {
        inputRGB[id.xy]=rgb;
        inputZ[id.xy]=z;
    }
    inputMV[id.xy]=float2(0,0);
    if(depthEq.w==0 || z>=1 || depthEq.x<=z) return;

    // D3D7 projected pixel centers are integers. D3D11 samples at n + 0.5.
    float distanceNow=depthEq.y/(depthEq.x-z);
    float2 xy=(full-0.5-proj.zw)/proj.xy;
    float4 v=float4(float3(xy,depthEq.z)*distanceNow,1);
    float3 old=float3(dot(v,relX),dot(v,relY),dot(v,relZ));
    float oldDistance=old.z/oldDepthEq.z;
    if(oldDistance<=0 || !all(isfinite(old))) return;
    float oldZ=oldDepthEq.x-oldDepthEq.y/oldDistance;
    if(oldZ<0 || oldZ>=1) return;
    float2 oldFull=oldProj.xy*old.xy/oldDistance+oldProj.zw+0.5;
    float2 oldInput=oldFull*(sizePx.zw/sizePx.xy);
    // Compare the same physical point in unjittered coordinates. Previous
    // phase enters the history lookup only, never the camera displacement.
    float2 mv=oldInput-samplePx;
    if(!all(isfinite(mv))||any(abs(mv)>sizePx.zw)) return;
    float2 currentTexel=compact?float2(id.xy)+0.5:samplePx;
    mv+=refine(currentTexel,oldInput-phase.zw,oldDistance,rgb.rgb);
    inputMV[id.xy]=mv;
}
)hlsl";
} // namespace temporal_detail

inline bool cut(const Camera& prev,const Camera& cur) noexcept {
    using namespace temporal_detail;
    if(!rigid(prev)||!rigid(cur)) return true;
    const auto jump=[](float x,float y) {return x/y<.8f||x/y>1.25f;};
    if(jump(cur.sx,prev.sx)||jump(cur.sy,prev.sy)||jump(cur.k,prev.k)||
       jump(cur.b,prev.b)||jump(cur.a,prev.a)||
       std::abs(cur.cx-prev.cx)>.25f*std::abs(prev.sx)||
       std::abs(cur.cy-prev.cy)>.25f*std::abs(prev.sy)) return true;
    Vec4 transform[3];
    relative(cur,prev,transform);
    const auto& x=transform[0]; const auto& y=transform[1]; const auto& z=transform[2];
    // Trace of relative rotation = 1+2*cos(angle). Reset above ~20 degrees.
    if(x.x+y.y+z.z<2.879385f) return true;
    const float shift2=x.w*x.w+y.w*y.w+z.w*z.w;
    const float nearPlane=cur.b/cur.a;
    float limit=64.f*nearPlane;
    if(cur.a>1.f) {
        const float fraction=cur.b/(cur.a-1.f)*.2f;
        if(fraction<limit) limit=fraction;
    }
    return !std::isfinite(shift2)||shift2>limit*limit;
}

class Temporal {
    template<class T> using Ptr=Microsoft::WRL::ComPtr<T>;
    struct Target {
        Ptr<ID3D11Texture2D> texture;
        Ptr<ID3D11ShaderResourceView> srv;
        Ptr<ID3D11UnorderedAccessView> uav;
    };
    struct Pair {Target rgb,z;};
    Ptr<ID3D11Device> device_;
    Ptr<ID3D11DeviceContext> context_;
    Ptr<ID3D11ComputeShader> cs_;
    Ptr<ID3D11Buffer> constants_;
    Ptr<ID3D11SamplerState> sampler_;
    Ptr<ID3D11ShaderResourceView> sources_[2];
    Pair frames_[2];
    Target motion_;
    UINT width_=0,height_=0,iw_=0,ih_=0,slot_=0;
    Camera previous_{};
    float px_=0.f,py_=0.f;
    bool valid_=false;

    bool target(Target& out,DXGI_FORMAT format) {
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width=iw_;desc.Height=ih_;desc.Format=format;
        desc.MipLevels=1;desc.ArraySize=1;desc.SampleDesc.Count=1;
        desc.BindFlags=D3D11_BIND_UNORDERED_ACCESS|D3D11_BIND_SHADER_RESOURCE;
        if(format==DXGI_FORMAT_R8G8B8A8_UNORM) desc.BindFlags|=D3D11_BIND_RENDER_TARGET;
        return SUCCEEDED(device_->CreateTexture2D(&desc,nullptr,out.texture.GetAddressOf()))&&
               SUCCEEDED(device_->CreateShaderResourceView(out.texture.Get(),nullptr,out.srv.GetAddressOf()))&&
               SUCCEEDED(device_->CreateUnorderedAccessView(out.texture.Get(),nullptr,out.uav.GetAddressOf()));
    }
    bool source(UINT i,ID3D11Texture2D* tex,DXGI_FORMAT format) {
        if(!tex) return false;
        auto& srv=sources_[i];
        if(srv) {
            Ptr<ID3D11Resource> resource;
            srv->GetResource(resource.GetAddressOf());
            if(resource.Get()==tex) return true;
        }
        D3D11_TEXTURE2D_DESC desc{};
        tex->GetDesc(&desc);
        if(desc.Width!=width_||desc.Height!=height_||desc.ArraySize!=1||
           desc.SampleDesc.Count!=1||!(desc.BindFlags&D3D11_BIND_SHADER_RESOURCE)) return false;
        D3D11_SHADER_RESOURCE_VIEW_DESC view{};
        view.Format=format;view.ViewDimension=D3D11_SRV_DIMENSION_TEXTURE2D;
        view.Texture2D.MipLevels=1;
        return SUCCEEDED(device_->CreateShaderResourceView(tex,&view,srv.ReleaseAndGetAddressOf()));
    }
    bool allocate() {
        using namespace temporal_detail;
        Ptr<ID3DBlob> code,diagnostics;
        const HRESULT result=D3DCompile(shader,sizeof(shader)-1,"FW temporal",nullptr,nullptr,"main","cs_5_0",
            D3DCOMPILE_ENABLE_STRICTNESS|D3DCOMPILE_OPTIMIZATION_LEVEL3,0,code.GetAddressOf(),diagnostics.GetAddressOf());
        if(FAILED(result)) {
            if(diagnostics) OutputDebugStringA(static_cast<const char*>(diagnostics->GetBufferPointer()));
            return false;
        }
        if(FAILED(device_->CreateComputeShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,
                                              cs_.GetAddressOf()))) return false;
        D3D11_BUFFER_DESC cb{};
        cb.ByteWidth=static_cast<UINT>(sizeof(Constants));cb.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
        if(FAILED(device_->CreateBuffer(&cb,nullptr,constants_.GetAddressOf()))) return false;
        D3D11_SAMPLER_DESC samp{};
        samp.Filter=D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
        samp.AddressU=samp.AddressV=samp.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;
        samp.MaxAnisotropy=1;samp.ComparisonFunc=D3D11_COMPARISON_NEVER;
        if(FAILED(device_->CreateSamplerState(&samp,sampler_.GetAddressOf()))) return false;
        for(auto& frame:frames_) {
            if(!target(frame.rgb,DXGI_FORMAT_R8G8B8A8_UNORM)||!target(frame.z,DXGI_FORMAT_R32_FLOAT)) return false;
        }
        return target(motion_,DXGI_FORMAT_R32G32_FLOAT);
    }
public:
    bool initialize(ID3D11Device* device,ID3D11DeviceContext* context,unsigned outputWidth,unsigned outputHeight,
                    unsigned inputWidth,unsigned inputHeight) {
        if(!device||!context||device->GetFeatureLevel()<D3D_FEATURE_LEVEL_11_0||
           !inputWidth||!inputHeight||inputWidth>outputWidth||inputHeight>outputHeight||
           outputWidth>D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION||outputHeight>D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION)
            return false;
        Ptr<ID3D11Device> owner;
        context->GetDevice(owner.GetAddressOf());
        if(owner.Get()!=device) return false;
        Temporal next;
        next.device_=device;next.context_=context;
        next.width_=outputWidth;next.height_=outputHeight;next.iw_=inputWidth;next.ih_=inputHeight;
        if(!next.allocate()) return false;
        *this=std::move(next);
        return true;
    }
    unsigned incoming() const noexcept {return slot_^1u;}
    ID3D11Texture2D* render_color() const noexcept {return frames_[incoming()].rgb.texture.Get();}
    ID3D11Texture2D* render_z() const noexcept {return frames_[incoming()].z.texture.Get();}
    // Compact frames already contain jittered RGBA8 and normalized R32 depth.
    // Upload them to the inactive history pair, preserving the previous frame
    // for reprojection. Never bind a texture for reading and writing together.
    bool prepare(ID3D11Texture2D* fullColor,ID3D11Texture2D* fullDepth,Frame& frame,
                 float jitterX,float jitterY,bool reset) {
        using namespace temporal_detail;
        const auto& current=frame.camera;
        const bool compact=frame.compact!=0u;
        const bool useHistory=valid_&&!reset&&!cut(previous_,current);
        valid_=false;
        if(!cs_||!rigid(current)||!std::isfinite(jitterX)||!std::isfinite(jitterY)||
           std::abs(jitterX)>.5f||std::abs(jitterY)>.5f||
           frame.width!=width_||frame.height!=height_||frame.compact>stream::draws||
           frame.source_width!=iw_||frame.source_height!=ih_) return false;
        if(!compact&&(!source(0,fullColor,DXGI_FORMAT_R8G8B8A8_UNORM)||
                      !source(1,fullDepth,DXGI_FORMAT_R32_FLOAT))) return false;
        const Camera& old=useHistory?previous_:current;
        Constants cb{};
        cb.size={static_cast<float>(width_),static_cast<float>(height_),static_cast<float>(iw_),static_cast<float>(ih_)};
        cb.phase={jitterX,jitterY,px_,py_};
        cb.proj=projection(current);cb.depth={current.a,current.b,current.k,useHistory?1.f:0.f};
        cb.old_proj=projection(old);cb.old_depth={old.a,old.b,old.k,compact?1.f:0.f};
        relative(current,old,cb.transform);
        auto* ctx=context_.Get();
        const auto& last=frames_[slot_];
        auto& next=frames_[slot_^1u];
        const UINT pitch=(compact?iw_:width_)*4u;
        if(frame.compact!=stream::draws) {
            ctx->UpdateSubresource(compact?next.rgb.texture.Get():fullColor,0,nullptr,rgb(&frame),pitch,0);
            ctx->UpdateSubresource(compact?next.z.texture.Get():fullDepth,0,nullptr,depth_data(&frame),pitch,0);
        }
        ctx->UpdateSubresource(constants_.Get(),0,nullptr,&cb,0,0);
        ID3D11ShaderResourceView* read[]={
            compact?next.rgb.srv.Get():sources_[0].Get(),compact?next.z.srv.Get():sources_[1].Get(),
            useHistory?last.rgb.srv.Get():nullptr,useHistory?last.z.srv.Get():nullptr};
        ID3D11UnorderedAccessView* write[]={compact?nullptr:next.rgb.uav.Get(),
            compact?nullptr:next.z.uav.Get(),motion_.uav.Get()};
        ID3D11SamplerState* sampler=sampler_.Get();
        ID3D11Buffer* params=constants_.Get();
        ctx->CSSetShader(cs_.Get(),nullptr,0);
        ctx->CSSetConstantBuffers(0,1,&params);
        ctx->CSSetSamplers(0,1,&sampler);
        ctx->CSSetShaderResources(0,4,read);
        ctx->CSSetUnorderedAccessViews(0,3,write,nullptr);
        ctx->Dispatch((iw_+7u)/8u,(ih_+7u)/8u,1);
        ID3D11ShaderResourceView* noRead[4]{};
        ID3D11UnorderedAccessView* noWrite[3]{};
        sampler=nullptr;params=nullptr;
        ctx->CSSetUnorderedAccessViews(0,3,noWrite,nullptr);
        ctx->CSSetShaderResources(0,4,noRead);
        ctx->CSSetSamplers(0,1,&sampler);
        ctx->CSSetConstantBuffers(0,1,&params);
        ctx->CSSetShader(nullptr,nullptr,0);
        if(FAILED(device_->GetDeviceRemovedReason())) return false;
        slot_^=1u;previous_=current;px_=jitterX;py_=jitterY;valid_=true;
        return true;
    }
    ID3D11Texture2D* color() const noexcept {return valid_?frames_[slot_].rgb.texture.Get():nullptr;}
    ID3D11ShaderResourceView* depth_view() const noexcept {return valid_?frames_[slot_].z.srv.Get():nullptr;}
    ID3D11ShaderResourceView* motion_view() const noexcept {return valid_?motion_.srv.Get():nullptr;}
    ID3D11Texture2D* depth() const noexcept {return valid_?frames_[slot_].z.texture.Get():nullptr;}
    ID3D11Texture2D* motion() const noexcept {return valid_?motion_.texture.Get():nullptr;}
};
} // namespace fw::modern
