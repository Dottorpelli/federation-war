#pragma once
#include "fw_shadow_gpu_batch.h"
#include "fw_terrain_gpu_queue.h"
#include "re.h"
#include <windows.h>
#include <memory>
#include <new>
#include <string>

namespace fw031::contact_shadows::terrain_gpu {
// System libraries are resolved lazily; Classic and unsupported systems
// do not need D3D11 or D3DCompiler imports at DLL load time.
template<class Fn>
Fn resolve_system(const wchar_t* name,const char* symbol) {
    wchar_t directory[MAX_PATH]{};
    const UINT n=GetSystemDirectoryW(directory,MAX_PATH);
    if(!n||n>=MAX_PATH) return nullptr;
    std::wstring path(directory,n);path+=L'\\';path+=name;
    // Keep at most two system modules loaded for the process lifetime.
    const auto module=LoadLibraryW(path.c_str());
    const auto proc=module?GetProcAddress(module,symbol):nullptr;
    Fn fn=nullptr;static_assert(sizeof(fn)==sizeof(proc));
    std::memcpy(&fn,&proc,sizeof(fn));return fn;
}
class Runtime {
public:
    bool begin_pass() noexcept {return policy_.begin_pass();}
    bool available() const noexcept {return policy_.available();}
    bool ready_for_warm() const noexcept {return !warm_failed_&&policy_.ready_for_warm();}
    bool run_warm(const batch::Prepared& prepared,std::vector<batch::Result>& results,
                  std::uint64_t& bytes,std::uint64_t& buffer_bytes,bool& buffers_reused) noexcept {
        if(!ready_for_warm()) return false;
        if(run(prepared,results,bytes,buffer_bytes,buffers_reused)) return true;
        // A successful terrain batch must not repeatedly re-arm a broken
        // optional prefetch. Only the terrain worker may recover.
        warm_failed_=true;
        re::log("FW GPU SHADOW: optional model prefetch stopped for this process\n");
        return false;
    }
    bool run(const batch::Prepared& prepared,std::vector<batch::Result>& results,
             std::uint64_t& bytes,std::uint64_t& buffer_bytes,bool& buffers_reused) noexcept {
        if(!available()) return false;
        try {
            if(!gpu_) initialize();
            auto actual=gpu_->run(prepared,1u,8u);
            if(!valid_results(actual.results,prepared.probes.size()))
                throw std::runtime_error("Invalid GPU receiver readback");
            bytes=actual.bytes;buffer_bytes=actual.buffer_bytes;buffers_reused=actual.buffers_reused;
            results=std::move(actual.results);
            if(policy_.success()) re::log("FW GPU SHADOW: terrain GPU readback recovered\n");
            return true;
        } catch(const batch::ReadbackTimeout& e) {
            // Map(DO_NOT_WAIT) never acquired a resource. The context is
            // cleared by GpuBatch, and a later batch issues a fresh copy.
            policy_.timeout();
            if(policy_.disabled()) disable(e.what());
            else re::log("FW GPU SHADOW: %s (%u/%u), CPU for %u terrain passes\n",
                e.what(),policy_.timeouts(),ReadbackPolicy::timeout_limit,ReadbackPolicy::cooldown_passes);
            return false;
        } catch(const std::exception& e) {
            disable(e.what());return false;
        } catch(...) {
            disable("unknown exception");return false;
        }
    }
private:
    void initialize() {
        const auto create=resolve_system<decltype(&D3D11CreateDevice)>(L"d3d11.dll","D3D11CreateDevice");
        const auto compiler=resolve_system<batch::Compiler>(L"d3dcompiler_47.dll","D3DCompile");
        if(!create||!compiler) throw std::runtime_error("D3D11 or compiler unavailable");
        Microsoft::WRL::ComPtr<ID3D11Device> device;
        Microsoft::WRL::ComPtr<ID3D11DeviceContext> context;
        constexpr D3D_FEATURE_LEVEL levels[]{D3D_FEATURE_LEVEL_11_0};
        D3D_FEATURE_LEVEL actual{};
        // Hardware only. WARP is for the independent CI laboratory.
        const auto hr=create(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,0,levels,1,D3D11_SDK_VERSION,
            device.GetAddressOf(),&actual,context.GetAddressOf());
        if(FAILED(hr)||actual!=D3D_FEATURE_LEVEL_11_0||!device||!context)
            throw std::runtime_error("Hardware feature level 11_0 unavailable");
        Microsoft::WRL::ComPtr<IDXGIDevice> dxgi;
        Microsoft::WRL::ComPtr<IDXGIAdapter> adapter;
        DXGI_ADAPTER_DESC desc{};
        if(SUCCEEDED(device.As(&dxgi))&&SUCCEEDED(dxgi->GetAdapter(adapter.GetAddressOf()))&&
           SUCCEEDED(adapter->GetDesc(&desc))) {
            re::log("FW GPU SHADOW: hardware adapter=%ls dedicated_mib=%llu\n",desc.Description,
                static_cast<unsigned long long>(desc.DedicatedVideoMemory/(1024u*1024u)));
        }
        gpu_=std::make_unique<batch::GpuBatch>(device.Get(),context.Get(),compiler);
    }
    void disable(const char* reason) noexcept {
        policy_.disable();gpu_.reset();
        re::log("FW GPU SHADOW: CPU fallback for this process: %s\n",reason);
    }
    std::unique_ptr<batch::GpuBatch> gpu_;
    ReadbackPolicy policy_;
    bool warm_failed_=false;
};
// Single native render thread, process-owned worker. Do not tear down
// driver COM objects under the legacy DLL's process-detach loader lock.
inline Runtime* worker_storage() noexcept {
    static Runtime* worker=new(std::nothrow) Runtime;
    return worker;
}
inline Runtime* begin_pass() noexcept {
    auto* worker=worker_storage();
    return worker&&worker->begin_pass()?worker:nullptr;
}
inline Runtime* instance() noexcept {
    auto* worker=worker_storage();
    return worker&&worker->available()?worker:nullptr;
}
} // namespace fw031::contact_shadows::terrain_gpu
