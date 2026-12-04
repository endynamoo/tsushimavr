#pragma once

#include <d3d12.h>

#include <cmath>
#include <cstdint>

#include "render/ControllerOverlay.h"

// Draws the controller overlay's shapes (render/ControllerOverlay.h) over the game's window
// image, for recordings (controller_overlay.txt, render/FrameCapture.cpp). Its own pipeline
// (shaders/controller_overlay.hlsl), alpha blended, no depth; no_controller_overlay_pipeline.txt
// keeps it from being made.
namespace tsv::controlleroverlay {

// The last step that failed, and its result. Empty when all is well.
struct Error {
    const char* step = "";
    HRESULT result = S_OK;
};

// For one device, format and thread.
class Painter {
public:
    Painter() = default;
    Painter(const Painter&) = delete;
    Painter& operator=(const Painter&) = delete;

    // Creates the pipeline for render targets of `format`.
    bool Initialize(ID3D12Device* device, DXGI_FORMAT format, Error* error);
    bool Ready() const { return pso_ != nullptr; }

    // The render target has to be set already; the viewport and scissor are set here to the
    // whole target of `width` x `height`. Changes the root signature, the pipeline and the
    // topology. One draw of four vertices per shape that shows anything.
    void Draw(ID3D12GraphicsCommandList* list, const Shape* shapes, int count, uint32_t width,
              uint32_t height) const;

    // The GPU must not be using it. Not called on its own: it must not run from DllMain.
    void Stop();

private:
    bool Fail(Error* error, const char* step, HRESULT result);

    ID3D12RootSignature* root_ = nullptr;
    ID3D12PipelineState* pso_ = nullptr;
};

// The shader's constants for one shape in a target of `width` x `height`.
struct Constants {
    float geo[4];
    float geo2[4];
    float fill[4];
    float stroke[4];
    float extra[4];
};
inline constexpr UINT kConstantValues = sizeof(Constants) / sizeof(float);
static_assert(kConstantValues == 20, "five float4, as the shader's cbuffer");

inline Constants ConstantsFor(const Shape& s, uint32_t width, uint32_t height) {
    Constants c{};
    c.geo[0] = s.cx;
    c.geo[1] = s.cy;
    c.geo[2] = s.hx;
    c.geo[3] = s.hy;
    c.geo2[0] = s.radius;
    c.geo2[1] = std::cos(s.angle);
    c.geo2[2] = std::sin(s.angle);
    c.geo2[3] = s.stroke;
    for (int i = 0; i < 4; ++i) {
        c.fill[i] = s.fill[i];
        c.stroke[i] = s.line[i];
    }
    c.extra[0] = s.level;
    c.extra[1] = width ? 2.0f / static_cast<float>(width) : 0.0f;
    c.extra[2] = height ? 2.0f / static_cast<float>(height) : 0.0f;
    return c;
}

}  // namespace tsv::controlleroverlay
