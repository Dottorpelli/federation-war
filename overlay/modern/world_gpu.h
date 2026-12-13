#pragma once
#include "world_packet.h"
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <unordered_map>
#include <stdexcept>
#include <cstdio>

namespace fw::modern::stream {
// A dedicated x64 device. No D3D7 calls and no screen-sized input uploads.
// The vertex shader receives native TL coordinates and applies the input
// transform once, including batches produced before the camera callback.
inline constexpr char worldShader[]=R"hlsl(
cbuffer View : register(b0) {
    float2 inverseOutput;
    float2 jitterNdc;
    uint4 colorOp;
    uint4 alphaOp;
    uint4 effects;
};
struct In { float4 tl:POSITION; float4 light:COLOR0; float4 secondary:COLOR1; float2 uv:TEXCOORD0; };
struct Out {
    float4 clipPos:SV_POSITION;
    noperspective float4 light:COLOR0;
    noperspective float4 secondary:COLOR1;
    float2 uv:TEXCOORD0;
};
Out vertex(In v) {
    Out o;
    float2 ndc=(v.tl.xy+0.5)*inverseOutput+float2(-1,1)-jitterNdc;
    float w=(v.tl.w>0 && isfinite(v.tl.w))?rcp(v.tl.w):1;
    o.clipPos=float4(ndc,v.tl.z,1)*w;
    o.light=v.light.bgra;
    o.secondary=v.secondary.bgra;
    o.uv=v.uv;
    return o;
}
Texture2D<float4> image : register(t0);
SamplerState filtering : register(s0);
float4 argValue(uint id,float4 diffuse,float4 tex) {
    float4 v=((id&15)==2)?tex:diffuse;
    if(id&16) v=1-v;
    if(id&32) v=v.aaaa;
    return v;
}
float4 stage(uint4 op,float4 diffuse,float4 tex) {
    float4 a=argValue(op.y,diffuse,tex), b=argValue(op.z,diffuse,tex);
    if(op.x==1) return diffuse;
    if(op.x==2) return a;
    if(op.x==3) return b;
    if(op.x==4) return a*b;
    if(op.x==5) return 2*a*b;
    if(op.x==6) return 4*a*b;
    if(op.x==7) return a+b;
    if(op.x==8) return a+b-0.5;
    if(op.x==9) return 2*(a+b-0.5);
    return a-b;
}
bool acceptAlpha(uint func,uint a,uint b) {
    return func==0||func==8||(func==2&&a<b)||(func==3&&a==b)||
        (func==4&&a<=b)||(func==5&&a>b)||(func==6&&a!=b)||(func==7&&a>=b);
}
float4 pixel(Out i):SV_TARGET {
    float4 c=i.light;
    if(colorOp.w!=0) {
        float4 tex=image.Sample(filtering,i.uv);
        // Work in material space before fog, lighting and reconstruction.
        // The extra taps fade out for minification. The center and neighbors
        // use the same addressing rules, including tiled terrain at UV seams.
        [branch] if(colorOp.w>=2) {
            uint w,h;
            image.GetDimensions(w,h);
            float2 sz=float2(w,h);
            float2 dx=ddx(i.uv)*sz,dy=ddy(i.uv)*sz;
            float footprint=max(dot(dx,dx),dot(dy,dy));
            [branch] if(footprint<2.25) {
                float2 stepUV=rcp(sz);
                float3 l=image.SampleLevel(filtering,i.uv-float2(stepUV.x,0),0).rgb;
                float3 r=image.SampleLevel(filtering,i.uv+float2(stepUV.x,0),0).rgb;
                float3 t=image.SampleLevel(filtering,i.uv-float2(0,stepUV.y),0).rgb;
                float3 b=image.SampleLevel(filtering,i.uv+float2(0,stepUV.y),0).rgb;
                float3 lo=min(tex.rgb,min(min(l,r),min(t,b)));
                float3 hi=max(tex.rgb,max(max(l,r),max(t,b)));
                const float3 lum=float3(.2126,.7152,.0722);
                float span=dot(hi-lo,lum);
                float band=smoothstep(.015,.08,span)*(1-smoothstep(.32,.68,span));
                float gain=.70*band*(1-smoothstep(.25,2.25,footprint));
                float boost=dot(tex.rgb-.25*(l+r+t+b),lum)*gain;
                tex.rgb=clamp(tex.rgb+clamp(boost,-6.0/255.0,6.0/255.0),lo,hi);
            }
        }
        c=saturate(float4(stage(colorOp,i.light,tex).rgb,stage(alphaOp,i.light,tex).a));
        // Only a diffuse-modulated opaque surface can request this curve.
        // A shared multiplier keeps the chromaticity and leaves emissive
        // specular and fog outside this correction. Preserve black and white.
        [branch] if(colorOp.w==3) {
            float peak=max(c.r,max(c.g,c.b));
            float lightPeak=max(i.light.r,max(i.light.g,i.light.b));
            float shadow=(1-smoothstep(.45,.90,lightPeak))*smoothstep(.015,.07,peak);
            float lift=.22*shadow*(1-smoothstep(.16,.42,peak));
            c.rgb*=1+min(lift,(9.0/255.0)/max(.01,peak));
        }
    }
    if(!acceptAlpha(effects.x,(uint)round(c.a*255),effects.y)) discard;
    if(effects.z) c.rgb=saturate(c.rgb+i.secondary.rgb);
    if(alphaOp.w) {
        float3 fog=float3((effects.w>>16)&255,(effects.w>>8)&255,effects.w&255)/255.0;
        c.rgb=lerp(fog,c.rgb,i.secondary.a);
    }
    return c;
}
)hlsl";
class World {
    template<class T> using Ptr=Microsoft::WRL::ComPtr<T>;
    ID3D11Device* dev_=nullptr;
    ID3D11DeviceContext* ctx_=nullptr;
    Ptr<ID3D11VertexShader> vs_;
    Ptr<ID3D11PixelShader> ps_;
    Ptr<ID3D11InputLayout> layout_;
    Ptr<ID3D11Buffer> vb_,ib_,constants_;
    Ptr<ID3D11Texture2D> depth_;
    Ptr<ID3D11DepthStencilView> dsv_;
    Ptr<ID3D11RenderTargetView> rt_[2];
    std::unordered_map<U,Ptr<ID3D11ShaderResourceView>> textures_;
    std::unordered_map<U,Ptr<ID3D11RasterizerState>> raster_;
    std::unordered_map<U,Ptr<ID3D11DepthStencilState>> depths_;
    std::unordered_map<U,Ptr<ID3D11BlendState>> blends_;
    std::unordered_map<U,Ptr<ID3D11SamplerState>> samplers_;
    U epoch_=0,bytes_=0,vsize_=0,isize_=0,w_=0,h_=0;
    struct Params {float x,y,jx,jy;U color[4],alpha[4],effects[4];};
    static void ensure(bool b,const char* why) {
        if(!b) throw std::runtime_error(why);
    }
    static Ptr<ID3DBlob> compile(const char* entry,const char* profile) {
        Ptr<ID3DBlob> code,msg;
        const HRESULT hr=D3DCompile(worldShader,sizeof(worldShader)-1,"FW world",nullptr,nullptr,
            entry,profile,D3DCOMPILE_ENABLE_STRICTNESS|D3DCOMPILE_OPTIMIZATION_LEVEL3,0,
            code.GetAddressOf(),msg.GetAddressOf());
        if(FAILED(hr)&&msg) std::fprintf(stderr,"%s\n",static_cast<const char*>(msg->GetBufferPointer()));
        ensure(SUCCEEDED(hr),"World shader compilation failed");
        return code;
    }
    void upload(Ptr<ID3D11Buffer>& b,U& capacity,const void* src,U n,U flags) {
        if(n>capacity) {
            D3D11_BUFFER_DESC desc{};
            desc.ByteWidth=(n+65535u)&~65535u;
            desc.BindFlags=flags;desc.Usage=D3D11_USAGE_DYNAMIC;
            desc.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
            ensure(SUCCEEDED(dev_->CreateBuffer(&desc,nullptr,b.ReleaseAndGetAddressOf())),"World stream allocation");
            capacity=desc.ByteWidth;
        }
        D3D11_MAPPED_SUBRESOURCE map{};
        ensure(SUCCEEDED(ctx_->Map(b.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&map)),"World stream mapping");
        std::memcpy(map.pData,src,n);
        ctx_->Unmap(b.Get(),0);
    }
    void load(Packet& p) {
        const Header h=*p.h;
        if(h.epoch!=epoch_) {textures_.clear();epoch_=h.epoch;bytes_=0;}
        for(U i=0;i<h.images;++i) {
            const auto* entry=p.take<Image>(1);
            ensure(entry!=nullptr,"Missing world material");
            const auto [id,w,hgt]=*entry;
            ensure(w&&hgt&&w<=maxImage&&hgt<=maxImage&&id&&id<=maxImages&&
                   w*hgt*4u<=maxBytes-bytes_&&!textures_.count(id),"Invalid world material");
            const auto* pixels=p.take<U>(w*hgt);
            ensure(pixels!=nullptr,"Truncated world material");
            D3D11_TEXTURE2D_DESC d{};
            d.Width=w;d.Height=hgt;d.ArraySize=1;d.SampleDesc.Count=1;
            d.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
            d.MiscFlags=D3D11_RESOURCE_MISC_GENERATE_MIPS;
            d.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
            Ptr<ID3D11Texture2D> tex;
            ensure(SUCCEEDED(dev_->CreateTexture2D(&d,nullptr,tex.GetAddressOf())),"World material allocation");
            auto& view=textures_[id];
            ensure(SUCCEEDED(dev_->CreateShaderResourceView(tex.Get(),nullptr,view.GetAddressOf())),"World material view");
            ctx_->UpdateSubresource(tex.Get(),0,nullptr,pixels,w*4u,0);
            ctx_->GenerateMips(view.Get());
            bytes_+=w*hgt*4u;
        }
    }
    static D3D11_BLEND factor(U value,bool alpha) {
        if(alpha) {
            if(value==3||value==4) value+=2;
            if(value==9||value==10) value-=2;
            if(value==11) value=2;
        }
        return static_cast<D3D11_BLEND>(value);
    }
    void bind(const State& s,bool textured,const Frame& f,bool clarity) {
        auto& rs=raster_[s.cull+s.fill*4+s.bias*16];
        if(!rs) {
            D3D11_RASTERIZER_DESC d{};
            d.CullMode=static_cast<D3D11_CULL_MODE>(s.cull);
            d.FillMode=static_cast<D3D11_FILL_MODE>(s.fill);
            d.DepthClipEnable=TRUE;
            // D3D7 positive ZBIAS pulls coplanar overlays toward the eye.
            d.DepthBias=-static_cast<int>(s.bias);
            ensure(SUCCEEDED(dev_->CreateRasterizerState(&d,rs.GetAddressOf())),"World raster state");
        }
        ctx_->RSSetState(rs.Get());
        auto& zs=depths_[s.z+2u*(s.write!=0)+4u*s.cmp];
        if(!zs) {
            D3D11_DEPTH_STENCIL_DESC d{};
            d.DepthEnable=s.z!=0;d.DepthFunc=static_cast<D3D11_COMPARISON_FUNC>(s.cmp);
            d.DepthWriteMask=s.write?D3D11_DEPTH_WRITE_MASK_ALL:D3D11_DEPTH_WRITE_MASK_ZERO;
            ensure(SUCCEEDED(dev_->CreateDepthStencilState(&d,zs.GetAddressOf())),"World Z state");
        }
        ctx_->OMSetDepthStencilState(zs.Get(),0);
        auto& bs=blends_[s.blend?s.src*16u+s.dst:0];
        if(!bs) {
            D3D11_BLEND_DESC d{};
            auto& t=d.RenderTarget[0];
            t.BlendEnable=s.blend!=0;
            t.SrcBlend=factor(s.blend?s.src:2,false);t.DestBlend=factor(s.blend?s.dst:1,false);
            t.SrcBlendAlpha=factor(s.blend?s.src:2,true);t.DestBlendAlpha=factor(s.blend?s.dst:1,true);
            t.BlendOp=t.BlendOpAlpha=D3D11_BLEND_OP_ADD;
            t.RenderTargetWriteMask=D3D11_COLOR_WRITE_ENABLE_ALL;
            ensure(SUCCEEDED(dev_->CreateBlendState(&d,bs.GetAddressOf())),"World blend state");
        }
        ctx_->OMSetBlendState(bs.Get(),nullptr,0xffffffffu);
        // Preserve point sampling, decals and translucent particles. Keep
        // linear, mipmapped opaque surfaces legible at grazing angles.
        const bool solid=s.mag==2&&s.minFilter==2&&s.write&&s.z&&
                         (!s.blend||(s.src==2&&s.dst==1));
        const bool anisotropic=solid&&s.mip!=1;
        const bool detail=solid&&!s.test&&!s.bias&&s.fill==3;
        auto& sampler=samplers_[(detail?2048u:0u)+(anisotropic?1024u:0u)+s.addrU+4*s.addrV+16*s.mag+64*s.minFilter+256*s.mip];
        if(!sampler) {
            D3D11_SAMPLER_DESC d{};
            d.AddressU=static_cast<D3D11_TEXTURE_ADDRESS_MODE>(s.addrU);
            d.AddressV=static_cast<D3D11_TEXTURE_ADDRESS_MODE>(s.addrV);
            d.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;
            d.Filter=static_cast<D3D11_FILTER>((s.mag==2?4:0)|(s.minFilter==2?16:0)|(s.mip==3?1:0));
            d.ComparisonFunc=D3D11_COMPARISON_NEVER;d.MaxAnisotropy=1;
            if(anisotropic) {d.Filter=D3D11_FILTER_ANISOTROPIC;d.MaxAnisotropy=16;}
            d.MaxLOD=s.mip==1?0.f:D3D11_FLOAT32_MAX;
            // Preserve the full output texel footprint at the smaller DLSS raster.
            d.MipLODBias=std::log2(static_cast<float>(w_)/static_cast<float>(f.width));
            if(detail&&anisotropic) d.MipLODBias-=.25f;
            ensure(SUCCEEDED(dev_->CreateSamplerState(&d,sampler.GetAddressOf())),"World sampler");
        }
        ctx_->PSSetSamplers(0,1,sampler.GetAddressOf());
        const bool diffuse=s.op==4&&((s.arg1==2&&s.arg2<=1)||(s.arg2==2&&s.arg1<=1));
        const U mode=!textured?0u:!detail?1u:(clarity&&diffuse?3u:2u);
        Params p{2.f/static_cast<float>(f.width),-2.f/static_cast<float>(f.height),
                 2.f*f.jitter_x/static_cast<float>(w_),-2.f*f.jitter_y/static_cast<float>(h_),
                 {s.op,s.arg1,s.arg2,mode},{s.alpha,s.a1,s.a2,s.fog},
                 {s.test?s.func:0u,s.ref,s.spec,s.fogColor}};
        ctx_->UpdateSubresource(constants_.Get(),0,nullptr,&p,0,0);
    }
public:
    void initialize(ID3D11Device* dev,ID3D11DeviceContext* ctx,U w,U h) {
        dev_=dev;ctx_=ctx;w_=w;h_=h;
        auto vs=compile("vertex","vs_5_0"),ps=compile("pixel","ps_5_0");
        ensure(SUCCEEDED(dev->CreateVertexShader(vs->GetBufferPointer(),vs->GetBufferSize(),nullptr,vs_.GetAddressOf()))&&
               SUCCEEDED(dev->CreatePixelShader(ps->GetBufferPointer(),ps->GetBufferSize(),nullptr,ps_.GetAddressOf())),
               "World pipeline creation");
        const D3D11_INPUT_ELEMENT_DESC format[]={
            {"POSITION",0,DXGI_FORMAT_R32G32B32A32_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"COLOR",0,DXGI_FORMAT_R8G8B8A8_UNORM,0,16,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"COLOR",1,DXGI_FORMAT_R8G8B8A8_UNORM,0,20,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"TEXCOORD",0,DXGI_FORMAT_R32G32_FLOAT,0,24,D3D11_INPUT_PER_VERTEX_DATA,0}};
        ensure(SUCCEEDED(dev->CreateInputLayout(format,4,vs->GetBufferPointer(),vs->GetBufferSize(),
                                                layout_.GetAddressOf())),"World layout");
        D3D11_BUFFER_DESC cb{};cb.ByteWidth=sizeof(Params);cb.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
        ensure(SUCCEEDED(dev->CreateBuffer(&cb,nullptr,constants_.GetAddressOf())),"World constants");
        D3D11_TEXTURE2D_DESC d{};d.Width=w;d.Height=h;d.MipLevels=1;d.ArraySize=1;d.SampleDesc.Count=1;
        d.Format=DXGI_FORMAT_R32_TYPELESS;d.BindFlags=D3D11_BIND_DEPTH_STENCIL;
        D3D11_DEPTH_STENCIL_VIEW_DESC ds{};
        ds.Format=DXGI_FORMAT_D32_FLOAT;ds.ViewDimension=D3D11_DSV_DIMENSION_TEXTURE2D;
        ensure(SUCCEEDED(dev->CreateTexture2D(&d,nullptr,depth_.GetAddressOf()))&&
               SUCCEEDED(dev->CreateDepthStencilView(depth_.Get(),&ds,dsv_.GetAddressOf())),"World depth");
    }
    void process(Frame& f,ID3D11Texture2D* color,ID3D11Texture2D* z,U slot,bool clarity) {
        Packet p(f);
        const bool loading=f.compact==preload;
        ensure(p.check(loading)&&slot<2&&f.source_width==w_&&f.source_height==h_&&
               std::abs(f.jitter_x)<=.5f&&std::abs(f.jitter_y)<=.5f,"Invalid world packet");
        const auto h=*p.h;
        load(p);
        if(loading) return;
        const auto* list=p.take<Draw>(h.commands);
        const auto* vertices=p.take<Vertex>(h.vertices);
        const auto* indices=p.take<I>(h.indices);
        ensure(list&&vertices&&indices,"Incomplete world draw");
        upload(vb_,vsize_,vertices,h.vertices*static_cast<U>(sizeof(Vertex)),D3D11_BIND_VERTEX_BUFFER);
        upload(ib_,isize_,indices,h.indices*static_cast<U>(sizeof(I)),D3D11_BIND_INDEX_BUFFER);
        auto& rt=rt_[slot];
        if(!rt) ensure(SUCCEEDED(dev_->CreateRenderTargetView(color,nullptr,rt.GetAddressOf())),"World target");
        auto* ctx=ctx_;
        ctx->OMSetRenderTargets(1,rt.GetAddressOf(),dsv_.Get());
        const float bg[]={float((h.background>>16)&255u)/255.f,float((h.background>>8)&255u)/255.f,
                          float(h.background&255u)/255.f,1.f};
        ctx->ClearRenderTargetView(rt.Get(),bg);
        ctx->ClearDepthStencilView(dsv_.Get(),D3D11_CLEAR_DEPTH,1.f,0);
        const D3D11_VIEWPORT vp{0,0,static_cast<float>(w_),static_cast<float>(h_),0,1};
        ctx->RSSetViewports(1,&vp);
        ctx->IASetInputLayout(layout_.Get());
        const UINT stride=sizeof(Vertex),offset=0;
        ctx->IASetVertexBuffers(0,1,vb_.GetAddressOf(),&stride,&offset);
        ctx->IASetIndexBuffer(ib_.Get(),DXGI_FORMAT_R16_UINT,0);
        ctx->VSSetShader(vs_.Get(),nullptr,0);
        ctx->PSSetShader(ps_.Get(),nullptr,0);
        ctx->VSSetConstantBuffers(0,1,constants_.GetAddressOf());
        ctx->PSSetConstantBuffers(0,1,constants_.GetAddressOf());
        const Draw* prev=nullptr;
        for(U i=0;i<h.commands;++i) {
            const auto& d=list[i];
            ensure(valid(d,indices,h.vertices,h.indices),"Invalid world indices or state");
            if(!prev||prev->lines!=d.lines)
                ctx->IASetPrimitiveTopology(d.lines?D3D11_PRIMITIVE_TOPOLOGY_LINELIST:D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            if(!prev||prev->texture!=d.texture) {
                auto it=textures_.find(d.texture);
                ensure(!d.texture||it!=textures_.end(),"Missing world texture");
                auto* srv=d.texture?it->second.Get():nullptr;
                ctx->PSSetShaderResources(0,1,&srv);
            }
            if(!prev||prev->lines!=d.lines||(!prev->texture)!=(!d.texture)||std::memcmp(&prev->state,&d.state,sizeof(State)))
                bind(d.state,d.texture!=0,f,clarity&&!d.lines);
            ctx->DrawIndexed(d.indices,d.first,static_cast<INT>(d.base));
            prev=&d;
        }
        ctx->ClearState();
        // D32 typeless depth -> next R32_FLOAT history. Never mapped on the CPU.
        ctx->CopyResource(z,depth_.Get());
    }
};
} // namespace fw::modern::stream
