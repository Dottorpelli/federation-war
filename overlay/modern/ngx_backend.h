#pragma once

#include <memory>

struct ID3D11Device;
struct ID3D11DeviceContext;
struct ID3D11Texture2D;

namespace fw::modern {

// One instance on the renderer thread. Initialization and evaluation failures
// leave no live feature. Use status() to explain the native rendering fallback.
class Ngx {
public:
    Ngx();
    ~Ngx();
    Ngx(const Ngx&) = delete;
    Ngx& operator=(const Ngx&) = delete;

    bool initialize(ID3D11Device*, ID3D11DeviceContext*, unsigned outputWidth, unsigned outputHeight,
                    bool dlaa=false);
    unsigned input_width() const;
    unsigned input_height() const;

    // Unbind scene targets first. Jitter is in render pixels. Motion vectors
    // are current-to-previous pixel displacements with jitter removed.
    // Rebind the pipeline before compositing UI at the output resolution.
    bool evaluate(ID3D11Texture2D* color, ID3D11Texture2D* depth, ID3D11Texture2D* motion,
                  ID3D11Texture2D* output, float jitterX, float jitterY, bool reset, float deltaMs);
    const char* status() const { return status_; }

private:
    struct State;
    std::unique_ptr<State> active_;
    char status_[192] = "DLSS not initialized";
    bool fail(const char* reason, unsigned code = 0);
};

} // namespace fw::modern
