#include "ngx_backend.h"

#include <cstdio>

#if defined(FW_ENABLE_NGX) && FW_ENABLE_NGX
#include <cmath>
#include <string>
#include <d3d11.h>
#include <wrl/client.h>
#include <nvsdk_ngx_helpers.h>

namespace fw::modern {
namespace {
using Microsoft::WRL::ComPtr;

// Stable GUID for Federation War's custom renderer. This is a project ID,
// independent of the installed user's identity and the NGX application IDs.
constexpr char projectId[] = "aeb1ff26-4ece-4c29-810a-901be32c7d3f";

bool matches(ID3D11Texture2D* texture, unsigned width, unsigned height, DXGI_FORMAT format,
             UINT bind) {
    if (!texture) return false;
    D3D11_TEXTURE2D_DESC desc{};
    texture->GetDesc(&desc);
    return desc.Width == width && desc.Height == height && desc.Format == format &&
           desc.ArraySize == 1 && desc.SampleDesc.Count == 1 && (desc.BindFlags & bind) == bind;
}
} // namespace

struct Ngx::State {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    NVSDK_NGX_Parameter* params = nullptr;
    NVSDK_NGX_Handle* feature = nullptr;
    unsigned width = 0, height = 0, targetWidth = 0, targetHeight = 0;
    bool firstFrame = true;

    ~State() {
        if (feature) NVSDK_NGX_D3D11_ReleaseFeature(feature);
        if (params) NVSDK_NGX_D3D11_DestroyParameters(params);
        if (device) NVSDK_NGX_D3D11_Shutdown1(device.Get());
    }
};

bool Ngx::initialize(ID3D11Device* device, ID3D11DeviceContext* context,
                     unsigned outputWidth, unsigned outputHeight, bool dlaa) {
    active_.reset();
    if (!device || !context || !outputWidth || !outputHeight)
        return fail("invalid device, context or resolution");
    ComPtr<ID3D11Device> owner;
    context->GetDevice(owner.GetAddressOf());
    if (owner.Get() != device || context->GetType() != D3D11_DEVICE_CONTEXT_IMMEDIATE)
        return fail("the device's immediate context is required");

    // Do not invoke NGX on WARP or a different vendor's hardware.
    ComPtr<IDXGIDevice> dxgi;
    HRESULT hr = device->QueryInterface(IID_PPV_ARGS(dxgi.GetAddressOf()));
    if (FAILED(hr)) return fail("DXGI device query failed", static_cast<unsigned>(hr));
    ComPtr<IDXGIAdapter> adapter;
    hr = dxgi->GetAdapter(adapter.GetAddressOf());
    if (FAILED(hr)) return fail("DXGI adapter query failed", static_cast<unsigned>(hr));
    DXGI_ADAPTER_DESC desc{};
    hr = adapter->GetDesc(&desc);
    if (FAILED(hr)) return fail("DXGI adapter description failed", static_cast<unsigned>(hr));
    if (desc.VendorId != 0x10de) return fail("an NVIDIA RTX adapter is required");

    constexpr wchar_t local[] = L"LOCALAPPDATA";
    const DWORD capacity = GetEnvironmentVariableW(local, nullptr, 0);
    if (!capacity) return fail("LOCALAPPDATA unavailable", GetLastError());
    std::wstring cache(capacity, L'\0');
    const DWORD length = GetEnvironmentVariableW(local, cache.data(), capacity);
    if (!length || length >= capacity) return fail("invalid LOCALAPPDATA path");
    cache.resize(length);
    cache += L"\\FederationWar-NGX";
    if (!CreateDirectoryW(cache.c_str(), nullptr)) {
        const DWORD error = GetLastError();
        if (error != ERROR_ALREADY_EXISTS) return fail("NGX cache creation failed", error);
    }

    auto state = std::make_unique<State>();
    auto result = NVSDK_NGX_D3D11_Init_with_ProjectID(
        projectId, NVSDK_NGX_ENGINE_TYPE_CUSTOM, "1.0", cache.c_str(), device);
    if (NVSDK_NGX_FAILED(result)) return fail("NGX device initialization failed", result);
    state->device = device; // Shutdown1 is valid only after successful initialization.
    state->context = context;

    result = NVSDK_NGX_D3D11_GetCapabilityParameters(&state->params);
    if (NVSDK_NGX_FAILED(result) || !state->params) return fail("NGX capabilities unavailable", result);
    auto* params = state->params;
    int outdated = 0, available = 0;
    if (NVSDK_NGX_SUCCEED(params->Get(NVSDK_NGX_Parameter_SuperSampling_NeedsUpdatedDriver, &outdated))
        && outdated) return fail("update the NVIDIA display driver");
    result = params->Get(NVSDK_NGX_Parameter_SuperSampling_Available, &available);
    if (NVSDK_NGX_FAILED(result)) return fail("DLSS support query failed", result);
    if (!available) {
        int detail = 0;
        params->Get(NVSDK_NGX_Parameter_SuperSampling_FeatureInitResult, &detail);
        return fail("Super Resolution unavailable on this adapter or driver", static_cast<unsigned>(detail));
    }

    const auto quality = dlaa ? NVSDK_NGX_PerfQuality_Value_DLAA : NVSDK_NGX_PerfQuality_Value_MaxQuality;
    unsigned maxW = 0, maxH = 0, minW = 0, minH = 0;
    float sharpness = 0;
    result = NGX_DLSS_GET_OPTIMAL_SETTINGS(params, outputWidth, outputHeight, quality,
        &state->width, &state->height, &maxW, &maxH, &minW, &minH, &sharpness);
    if (NVSDK_NGX_FAILED(result)) return fail("NGX settings query failed", result);
    if (dlaa && (state->width != outputWidth || state->height != outputHeight))
        return fail("DLAA unavailable at the requested native resolution");
    if (!state->width || !state->height || state->width > outputWidth || state->height > outputHeight)
        return fail("unsupported Quality resolution");

    state->targetWidth = outputWidth;
    state->targetHeight = outputHeight;
    NVSDK_NGX_DLSS_Create_Params create{};
    create.Feature = {state->width, state->height, outputWidth, outputHeight, quality};
    // Forward depth, LDR color, no jitter in vectors and no separate exposure texture.
    create.InFeatureCreateFlags = NVSDK_NGX_DLSS_Feature_Flags_MVLowRes |
                                  NVSDK_NGX_DLSS_Feature_Flags_AutoExposure;
    result = NGX_D3D11_CREATE_DLSS_EXT(context, &state->feature, params, &create);
    if (NVSDK_NGX_FAILED(result) || !state->feature) return fail("feature creation failed", result);
    active_ = std::move(state);
    std::snprintf(status_, sizeof(status_), "NVIDIA %s %ux%u -> %ux%u",
                  dlaa ? "DLAA" : "DLSS Super Resolution Quality",
                  active_->width, active_->height, outputWidth, outputHeight);
    return true;
}

unsigned Ngx::input_width() const { return active_ ? active_->width : 0; }
unsigned Ngx::input_height() const { return active_ ? active_->height : 0; }

bool Ngx::evaluate(ID3D11Texture2D* color, ID3D11Texture2D* depth, ID3D11Texture2D* motion,
                   ID3D11Texture2D* output, float jitterX, float jitterY, bool reset, float deltaMs) {
    if (!active_) return false;
    auto& state = *active_;
    const unsigned w = state.width, h = state.height;
    if (color == output ||
        !matches(color, w, h, DXGI_FORMAT_R8G8B8A8_UNORM, D3D11_BIND_SHADER_RESOURCE) ||
        !matches(depth, w, h, DXGI_FORMAT_R32_FLOAT, D3D11_BIND_SHADER_RESOURCE) ||
        !matches(motion, w, h, DXGI_FORMAT_R32G32_FLOAT, D3D11_BIND_SHADER_RESOURCE) ||
        !matches(output, state.targetWidth, state.targetHeight, DXGI_FORMAT_R8G8B8A8_UNORM,
                 D3D11_BIND_UNORDERED_ACCESS))
        return fail("invalid input SRVs or output UAV");
    if (!std::isfinite(jitterX) || !std::isfinite(jitterY) || !std::isfinite(deltaMs) || deltaMs < 0)
        return fail("invalid jitter or frame time");

    NVSDK_NGX_D3D11_DLSS_Eval_Params frame{};
    frame.Feature.pInColor = color;
    frame.Feature.pInOutput = output;
    frame.pInDepth = depth;
    frame.pInMotionVectors = motion;
    frame.InRenderSubrectDimensions = {w, h};
    frame.InJitterOffsetX = jitterX;
    frame.InJitterOffsetY = jitterY;
    frame.InMVScaleX = frame.InMVScaleY = 1.0f;
    frame.InPreExposure = frame.InExposureScale = 1.0f;
    frame.InFrameTimeDeltaInMsec = deltaMs;
    frame.InReset = state.firstFrame || reset;
    const auto result = NGX_D3D11_EVALUATE_DLSS_EXT(state.context.Get(), state.feature, state.params, &frame);
    if (NVSDK_NGX_FAILED(result)) return fail("evaluation failed", result);
    state.firstFrame = false;
    return true;
}
#else
namespace fw::modern {
struct Ngx::State {};

bool Ngx::initialize(ID3D11Device*, ID3D11DeviceContext*, unsigned, unsigned, bool) {
    return fail("renderer built without NGX");
}
unsigned Ngx::input_width() const { return 0; }
unsigned Ngx::input_height() const { return 0; }
bool Ngx::evaluate(ID3D11Texture2D*, ID3D11Texture2D*, ID3D11Texture2D*, ID3D11Texture2D*,
                   float, float, bool, float) { return false; }
#endif

Ngx::Ngx() = default;
Ngx::~Ngx() = default;

bool Ngx::fail(const char* reason, unsigned code) {
    active_.reset();
    if (code) std::snprintf(status_, sizeof(status_), "DLSS unavailable - %s (0x%08X)", reason, code);
    else std::snprintf(status_, sizeof(status_), "DLSS unavailable - %s", reason);
    return false;
}

} // namespace fw::modern
