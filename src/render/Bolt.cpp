#include "render/Bolt.h"
#include "render/ShaderSet.h"

#include <atomic>
#include <cstring>

namespace tsv::bolt {
namespace {

Painter g_headset;

std::atomic<bool> g_ready{false};

// A root signature has room for 64 values, one of them the depth's table (FxDepth.h MakeRoot): each
// draw has kPerDraw of the segments.
constexpr int kPerDraw = 3;
static_assert(kSegments % kPerDraw == 0, "whole draws");
struct Constants {
    float seg[kPerDraw][4];
    float look[kPerDraw][4];
    float ends[kPerDraw][4];  // cm at from, at to, the crackle's seed, the core's radius (cm)
    float info[4];            // the aspect, the thinnest a segment can be, tan of the half-height, nothing
    float box[4];             // what to draw: left, bottom, right, top
    float depth[4];           // FxDepth.h Fill
    float target[4];
};
constexpr UINT kValues = sizeof(Constants) / sizeof(float);
static_assert(kValues == 52);

// The shaders: shaders/bolt.hlsl (render/ShaderSet.h).

}  // namespace

bool Painter::Fail(Error* error, const char* step, HRESULT result) {
    if (error) {
        error->step = step;
        error->result = result;
    }
    Stop();
    return false;
}

bool Painter::Initialize(ID3D12Device* device, DXGI_FORMAT format, Error* error) {
    Stop();
    if (!device || format == DXGI_FORMAT_UNKNOWN) {
        return Fail(error, "device or format", E_INVALIDARG);
    }
    HRESULT hr = fxdepth::MakeRoot(device, kValues, &root_);
    if (FAILED(hr)) {
        return Fail(error, "root signature", hr);
    }
    hr = views_.Create(device);
    if (FAILED(hr)) {
        return Fail(error, "depth views", hr);
    }

    D3D12_GRAPHICS_PIPELINE_STATE_DESC pso{};
    pso.pRootSignature = root_;
    // Light is added (its alpha is 0). The image's own alpha stays.
    fxdepth::LightBlend(&pso.BlendState.RenderTarget[0]);
    pso.SampleMask = UINT_MAX;
    pso.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    pso.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    pso.RasterizerState.DepthClipEnable = TRUE;
    pso.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    pso.NumRenderTargets = 1;
    pso.RTVFormats[0] = format;
    pso.SampleDesc = {1, 0};
    const char* step = "pipeline";
    hr = shaders::CreatePipeline(device, pso, "bolt", &pso_, nullptr, &step);
    if (FAILED(hr)) {
        return Fail(error, step, hr);
    }
    if (error) {
        *error = Error();
    }
    return true;
}

int Painter::Draw(ID3D12GraphicsCommandList* list, const Shown& shown, uint32_t width, uint32_t height,
                  const fxdepth::Input* depth) {
    if (!list || !pso_ || !(shown.strength > 0.0f) || !(shown.aspect > 0.01f)) {
        return 0;
    }
    int draws = 0;
    bool used = false;
    for (int first = 0; first < kSegments; first += kPerDraw) {
        Constants constants{};
        if (!Box(shown, first, kPerDraw, constants.box)) {
            continue;
        }
        std::memcpy(constants.seg, shown.seg + first, sizeof(constants.seg));
        std::memcpy(constants.look, shown.look + first, sizeof(constants.look));
        std::memcpy(constants.ends, shown.ends + first, sizeof(constants.ends));
        constants.info[0] = shown.aspect;
        constants.info[1] = kThinnest;
        constants.info[2] = shown.tanV;
        if (draws == 0) {
            list->SetGraphicsRootSignature(root_);
            list->SetPipelineState(pso_);
            list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
            used = views_.Bind(list, 1, width > 0 && height > 0 ? depth : nullptr);
        }
        fxdepth::Fill(depth, used, width, height, constants.depth, constants.target);
        list->SetGraphicsRoot32BitConstants(0, kValues, &constants, 0);
        list->DrawInstanced(4, 1, 0, 0);
        ++draws;
    }
    return draws;
}

void Painter::Stop() {
    views_.Stop();
    if (pso_) {
        pso_->Release();
        pso_ = nullptr;
    }
    if (root_) {
        root_->Release();
        root_ = nullptr;
    }
}

bool Initialize(ID3D12Device* device, DXGI_FORMAT format, Error* error) {
    const bool made = g_headset.Initialize(device, format, error);
    g_ready.store(made, std::memory_order_relaxed);
    return made;
}

int Draw(ID3D12GraphicsCommandList* list, const Shown& shown, uint32_t width, uint32_t height,
         const fxdepth::Input* depth) {
    return g_headset.Draw(list, shown, width, height, depth);
}

void Stop() {
    g_ready.store(false, std::memory_order_relaxed);
    g_headset.Stop();
}

bool Ready() { return g_ready.load(std::memory_order_relaxed); }

}  // namespace tsv::bolt
