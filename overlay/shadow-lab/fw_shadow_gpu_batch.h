#pragma once
// Owned auxiliary D3D11 batch compute worker. No game/device sharing,
// no swap chain, no native addresses, no direct D3D import requirement.
// The original D3D7 renderer remains the only game renderer.
#include "fw_shadow_batch.h"
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <cstdio>
#include <cstring>
#include <stdexcept>

namespace fw031::shadow_lab::batch {
namespace lab=fw031::shadow_lab;
using Microsoft::WRL::ComPtr;
using Compiler=decltype(&D3DCompile);
class ReadbackTimeout final : public std::runtime_error {
public:
    ReadbackTimeout():std::runtime_error("GPU batch readback timeout") {}
};
class GpuBatch {
public:
    GpuBatch(ID3D11Device* device,ID3D11DeviceContext* context,Compiler compiler):
        device_(device),context_(context),compiler_(compiler) {
        require(device&&context&&compiler,"Missing batch device or compiler");
        UINT support=0;
        check(device_->CheckFormatSupport(DXGI_FORMAT_D32_FLOAT,&support),"Check batch depth format");
        require((support&D3D11_FORMAT_SUPPORT_DEPTH_STENCIL)!=0,"Batch depth unsupported");
        check(device_->CheckFormatSupport(DXGI_FORMAT_R32_FLOAT,&support),"Check batch sample format");
        require((support&D3D11_FORMAT_SUPPORT_SHADER_LOAD)!=0,"Batch sample unsupported");
        D3D11_RASTERIZER_DESC raster{};
        raster.FillMode=D3D11_FILL_SOLID;raster.CullMode=D3D11_CULL_NONE;
        raster.DepthClipEnable=TRUE;
        check(device_->CreateRasterizerState(&raster,raster_.GetAddressOf()),"Create batch raster state");
        D3D11_DEPTH_STENCIL_DESC depth{};
        depth.DepthEnable=TRUE;depth.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ALL;
        depth.DepthFunc=D3D11_COMPARISON_LESS_EQUAL;
        check(device_->CreateDepthStencilState(&depth,depth_state_.GetAddressOf()),"Create batch depth state");
    }
    GpuBatch(const GpuBatch&)=delete;
    GpuBatch& operator=(const GpuBatch&)=delete;
    struct BatchRun {
        std::vector<lab::batch::Result> results;
        std::uint64_t visits=0,bytes=0,buffer_bytes=0;
        bool reused=false,buffers_reused=false;
    };
    BatchRun run(const Prepared& prepared,unsigned radius,unsigned wait_ms=0) {
        namespace batch=fw031::shadow_lab::batch;
        const auto side=prepared.side;
        require(prepared.layers>0&&prepared.layers<=layer_cap&&side>=min_batch_side&&
                side<=max_batch_side&&(side&(side-1u))==0&&radius<=2u&&
                prepared.vertices.size()<=max_triangles*3u&&prepared.vertices.size()%3u==0&&
                !prepared.probes.empty()&&prepared.probes.size()<=probe_cap&&
                prepared.bytes==static_cast<std::uint64_t>(side)*side*prepared.layers*sizeof(float)&&
                prepared.bytes<=byte_cap&&prepared.visits<=max_texel_visits,"Invalid prepared GPU batch");
        struct ResetContext {
            ID3D11DeviceContext* context;
            ~ResetContext(){context->ClearState();}
        } reset{context_.Get()};
        if(!batch_vs_) {
            auto vs=compile(batch::vertex_shader,"vs_5_0");
            auto gs=compile(batch::geometry_shader,"gs_5_0");
            auto cs=compile(batch::compute_shader,"cs_5_0");
            check(device_->CreateVertexShader(vs->GetBufferPointer(),vs->GetBufferSize(),nullptr,
                batch_vs_.GetAddressOf()),"Create batch vertex shader");
            check(device_->CreateGeometryShader(gs->GetBufferPointer(),gs->GetBufferSize(),nullptr,
                batch_gs_.GetAddressOf()),"Create batch layer shader");
            check(device_->CreateComputeShader(cs->GetBufferPointer(),cs->GetBufferSize(),nullptr,
                batch_cs_.GetAddressOf()),"Create batch receiver shader");
            const D3D11_INPUT_ELEMENT_DESC elements[]={
                {"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0},
                {"LAYER",0,DXGI_FORMAT_R32_UINT,0,12,D3D11_INPUT_PER_VERTEX_DATA,0}};
            check(device_->CreateInputLayout(elements,2,vs->GetBufferPointer(),vs->GetBufferSize(),
                batch_layout_.GetAddressOf()),"Create batch input layout");
        }
        // Persist the depth array and transfer/compute buffers. Only
        // active prefixes are uploaded and returned; count guards the shader.
        context_->ClearState();
        const bool reused=batch_depth_&&batch_side_==side&&batch_layers_>=prepared.layers;
        if(!reused) {
            unsigned capacity=1;
            while(capacity<prepared.layers) capacity*=2u;
            capacity=std::min(capacity,layer_cap);
            require(static_cast<std::uint64_t>(side)*side*capacity*sizeof(float)<=byte_cap,
                    "Layered allocation exceeds byte cap");
            D3D11_TEXTURE2D_DESC td{};
            td.Width=side;td.Height=side;td.MipLevels=1;td.ArraySize=capacity;
            td.Format=DXGI_FORMAT_R32_TYPELESS;td.SampleDesc.Count=1;
            td.Usage=D3D11_USAGE_DEFAULT;td.BindFlags=D3D11_BIND_DEPTH_STENCIL|D3D11_BIND_SHADER_RESOURCE;
            ComPtr<ID3D11Texture2D> texture;
            check(device_->CreateTexture2D(&td,nullptr,texture.GetAddressOf()),"Create layered depth array");
            D3D11_DEPTH_STENCIL_VIEW_DESC dd{};
            dd.Format=DXGI_FORMAT_D32_FLOAT;dd.ViewDimension=D3D11_DSV_DIMENSION_TEXTURE2DARRAY;
            dd.Texture2DArray.ArraySize=capacity;
            ComPtr<ID3D11DepthStencilView> dsv;
            check(device_->CreateDepthStencilView(texture.Get(),&dd,dsv.GetAddressOf()),"Create layered DSV");
            D3D11_SHADER_RESOURCE_VIEW_DESC sd{};
            sd.Format=DXGI_FORMAT_R32_FLOAT;sd.ViewDimension=D3D11_SRV_DIMENSION_TEXTURE2DARRAY;
            sd.Texture2DArray.MipLevels=1;sd.Texture2DArray.ArraySize=capacity;
            ComPtr<ID3D11ShaderResourceView> srv;
            check(device_->CreateShaderResourceView(texture.Get(),&sd,srv.GetAddressOf()),"Create layered SRV");
            batch_depth_=std::move(texture);batch_dsv_=std::move(dsv);batch_srv_=std::move(srv);
            batch_side_=side;batch_layers_=capacity;
        }
        context_->OMSetRenderTargets(0,nullptr,batch_dsv_.Get());
        context_->OMSetDepthStencilState(depth_state_.Get(),0);
        // All slices are cleared even when a caster disappears.
        context_->ClearDepthStencilView(batch_dsv_.Get(),D3D11_CLEAR_DEPTH,1.f,0);
        D3D11_VIEWPORT viewport{};
        viewport.Width=static_cast<float>(side);viewport.Height=static_cast<float>(side);viewport.MaxDepth=1.f;
        context_->RSSetViewports(1,&viewport);context_->RSSetState(raster_.Get());
        context_->IASetInputLayout(batch_layout_.Get());
        context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context_->VSSetShader(batch_vs_.Get(),nullptr,0);
        context_->GSSetShader(batch_gs_.Get(),nullptr,0);
        context_->PSSetShader(nullptr,nullptr,0);
        const auto vertex_count=static_cast<UINT>(prepared.vertices.size());
        const auto probe_count=static_cast<UINT>(prepared.probes.size());
        const bool buffers_reused=vertex_count<=vertex_capacity_&&
            probe_count<=probe_capacity_&&constants_;
        ensure_buffers(vertex_count,probe_count);
        if(vertex_count) {
            upload(vertices_.Get(),prepared.vertices.data(),vertex_count*static_cast<UINT>(sizeof(batch::Vertex)));
            ID3D11Buffer* ptr=vertices_.Get();
            constexpr UINT stride=sizeof(batch::Vertex),offset=0;
            context_->IASetVertexBuffers(0,1,&ptr,&stride,&offset);
            context_->Draw(vertex_count,0);
        }
        context_->GSSetShader(nullptr,nullptr,0);
        context_->OMSetRenderTargets(0,nullptr,nullptr);
        const batch::Parameters params{static_cast<UINT>(prepared.probes.size()),side,radius,prepared.layers};
        BatchRun result;
        result.visits=prepared.visits;
        result.bytes=static_cast<std::uint64_t>(side)*side*batch_layers_*sizeof(float);result.reused=reused;
        result.buffers_reused=buffers_reused;
        result.buffer_bytes=static_cast<std::uint64_t>(vertex_capacity_)*sizeof(batch::Vertex)+
            static_cast<std::uint64_t>(probe_capacity_)*(sizeof(batch::Projected)+2u*sizeof(batch::Result))+
            sizeof(batch::Parameters);
        result.results=dispatch(prepared.probes,params,wait_ms);
        return result;
    }

private:
    static void require(bool ok,const char* message) {
        if(!ok) throw std::runtime_error(message);
    }
    static void check(HRESULT hr,const char* operation) {
        if(SUCCEEDED(hr)) return;
        char error[128]{};
        std::snprintf(error,sizeof(error),"%s failed: 0x%08lx",operation,static_cast<unsigned long>(hr));
        throw std::runtime_error(error);
    }
    ComPtr<ID3DBlob> compile(const char* source,const char* profile) {
        ComPtr<ID3DBlob> code,diagnostics;
        check(compiler_(source,std::strlen(source),nullptr,nullptr,nullptr,"main",profile,
            D3DCOMPILE_ENABLE_STRICTNESS|D3DCOMPILE_OPTIMIZATION_LEVEL3,0,
            code.GetAddressOf(),diagnostics.GetAddressOf()),"Compile batch shader");
        return code;
    }
    static UINT capacity_for(UINT needed,UINT cap) {
        require(needed<=cap,"GPU buffer capacity exceeded");
        UINT capacity=1;
        while(capacity<needed&&capacity<cap) capacity=std::min(cap,capacity*2u);
        return capacity;
    }
    ComPtr<ID3D11Buffer> buffer(UINT bytes,UINT bind,UINT stride=0,bool staging=false) {
        D3D11_BUFFER_DESC bd{};
        bd.ByteWidth=bytes;bd.BindFlags=bind;
        bd.Usage=staging?D3D11_USAGE_STAGING:D3D11_USAGE_DEFAULT;
        bd.CPUAccessFlags=staging?D3D11_CPU_ACCESS_READ:0u;
        if(stride) {
            bd.MiscFlags=D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
            bd.StructureByteStride=stride;
        }
        ComPtr<ID3D11Buffer> result;
        check(device_->CreateBuffer(&bd,nullptr,result.GetAddressOf()),"Create persistent batch buffer");
        return result;
    }
    void ensure_buffers(UINT vertex_count,UINT probe_count) {
        if(vertex_count>vertex_capacity_) {
            const auto capacity=capacity_for(vertex_count,static_cast<UINT>(max_triangles*3u));
            auto next=buffer(capacity*static_cast<UINT>(sizeof(Vertex)),D3D11_BIND_VERTEX_BUFFER);
            vertices_=std::move(next);vertex_capacity_=capacity;
        }
        if(probe_count>probe_capacity_) {
            const auto capacity=capacity_for(probe_count,static_cast<UINT>(probe_cap));
            const auto output_bytes=capacity*static_cast<UINT>(sizeof(Result));
            auto input=buffer(capacity*static_cast<UINT>(sizeof(Projected)),D3D11_BIND_SHADER_RESOURCE,
                              static_cast<UINT>(sizeof(Projected)));
            auto output=buffer(output_bytes,D3D11_BIND_UNORDERED_ACCESS,static_cast<UINT>(sizeof(Result)));
            auto staging=buffer(output_bytes,0,0,true);
            D3D11_SHADER_RESOURCE_VIEW_DESC rd{};
            rd.Format=DXGI_FORMAT_UNKNOWN;rd.ViewDimension=D3D11_SRV_DIMENSION_BUFFER;
            rd.Buffer.NumElements=capacity;
            ComPtr<ID3D11ShaderResourceView> input_srv;
            check(device_->CreateShaderResourceView(input.Get(),&rd,input_srv.GetAddressOf()),"Create persistent receiver SRV");
            D3D11_UNORDERED_ACCESS_VIEW_DESC ud{};
            ud.Format=DXGI_FORMAT_UNKNOWN;ud.ViewDimension=D3D11_UAV_DIMENSION_BUFFER;
            ud.Buffer.NumElements=capacity;
            ComPtr<ID3D11UnorderedAccessView> output_uav;
            check(device_->CreateUnorderedAccessView(output.Get(),&ud,output_uav.GetAddressOf()),"Create persistent results UAV");
            // Publish the receiver resource set only when all allocations and
            // views succeeded. Old resources stay valid on partial failure.
            input_=std::move(input);output_=std::move(output);staging_=std::move(staging);
            input_srv_=std::move(input_srv);output_uav_=std::move(output_uav);probe_capacity_=capacity;
        }
        if(!constants_) constants_=buffer(static_cast<UINT>(sizeof(Parameters)),D3D11_BIND_CONSTANT_BUFFER);
    }
    void upload(ID3D11Buffer* target,const void* source,UINT bytes) {
        const D3D11_BOX box{0,0,0,bytes,1,1};
        context_->UpdateSubresource(target,0,&box,source,0,0);
    }
    std::vector<Result> dispatch(const std::vector<Projected>& points,const Parameters& params,
                                 unsigned wait_ms) {
        const auto count=static_cast<UINT>(points.size());
        upload(input_.Get(),points.data(),count*static_cast<UINT>(sizeof(Projected)));
        // Constant buffers require whole-resource updates.
        context_->UpdateSubresource(constants_.Get(),0,nullptr,&params,0,0);
        ID3D11Buffer* cb_ptr=constants_.Get();
        ID3D11ShaderResourceView* srvs[]{batch_srv_.Get(),input_srv_.Get()};
        ID3D11UnorderedAccessView* uavs[]{output_uav_.Get()};
        context_->CSSetShader(batch_cs_.Get(),nullptr,0);
        context_->CSSetConstantBuffers(0,1,&cb_ptr);
        context_->CSSetShaderResources(0,2,srvs);
        context_->CSSetUnorderedAccessViews(0,1,uavs,nullptr);
        context_->Dispatch((count+63u)/64u,1,1);
        ID3D11ShaderResourceView* null_srvs[]{nullptr,nullptr};
        ID3D11UnorderedAccessView* null_uav=nullptr;
        context_->CSSetShaderResources(0,2,null_srvs);
        context_->CSSetUnorderedAccessViews(0,1,&null_uav,nullptr);

        // Copy only the active result prefix. Capacity and the unused
        // tail do not affect returned data or shader indexing.
        std::vector<Result> result(count);
        const D3D11_BOX copy{0,0,0,count*static_cast<UINT>(sizeof(Result)),1,1};
        context_->CopySubresourceRegion(staging_.Get(),0,0,0,0,output_.Get(),0,&copy);
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if(!wait_ms) {
            check(context_->Map(staging_.Get(),0,D3D11_MAP_READ,0,&mapped),"Read shader results");
        } else {
            // Precise wall-clock polling budget. Driver calls themselves
            // are not guaranteed to return within this deadline.
            LARGE_INTEGER start{},frequency{};
            const bool precise=QueryPerformanceCounter(&start)&&QueryPerformanceFrequency(&frequency)&&frequency.QuadPart>0;
            const DWORD coarse_start=GetTickCount();
            context_->Flush();
            for(;;) {
                const auto hr=context_->Map(staging_.Get(),0,D3D11_MAP_READ,D3D11_MAP_FLAG_DO_NOT_WAIT,&mapped);
                if(hr!=DXGI_ERROR_WAS_STILL_DRAWING) {check(hr,"Read batch results");break;}
                LARGE_INTEGER now{};
                const bool timed_out=precise&&QueryPerformanceCounter(&now)&&now.QuadPart>=start.QuadPart?
                    1000.*static_cast<double>(now.QuadPart-start.QuadPart)/
                        static_cast<double>(frequency.QuadPart)>=wait_ms:
                    GetTickCount()-coarse_start>=wait_ms;
                if(timed_out) throw ReadbackTimeout{};
                Sleep(0);
            }
        }
        std::memcpy(result.data(),mapped.pData,result.size()*sizeof(Result));
        context_->Unmap(staging_.Get(),0);
        check(device_->GetDeviceRemovedReason(),"Device status");
        return result;
    }
    ComPtr<ID3D11Device> device_;
    ComPtr<ID3D11DeviceContext> context_;
    Compiler compiler_=nullptr;
    ComPtr<ID3D11RasterizerState> raster_;
    ComPtr<ID3D11DepthStencilState> depth_state_;
    ComPtr<ID3D11VertexShader> batch_vs_;
    ComPtr<ID3D11GeometryShader> batch_gs_;
    ComPtr<ID3D11ComputeShader> batch_cs_;
    ComPtr<ID3D11InputLayout> batch_layout_;
    ComPtr<ID3D11Texture2D> batch_depth_;
    ComPtr<ID3D11DepthStencilView> batch_dsv_;
    ComPtr<ID3D11ShaderResourceView> batch_srv_;
    unsigned batch_side_=0,batch_layers_=0;
    UINT vertex_capacity_=0,probe_capacity_=0;
    ComPtr<ID3D11Buffer> vertices_,input_,output_,staging_,constants_;
    ComPtr<ID3D11ShaderResourceView> input_srv_;
    ComPtr<ID3D11UnorderedAccessView> output_uav_;
};
} // namespace fw031::shadow_lab::batch
