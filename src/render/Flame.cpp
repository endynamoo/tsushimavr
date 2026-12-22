#include "render/Flame.h"
#include "render/ShaderSet.h"


#include <atomic>
#include <cstring>

namespace tsv::flame {
namespace {

Painter g_headset;

std::atomic<bool> g_ready{false};

// A root signature has room for 64 values, one of them the depth's table (FxDepth.h MakeRoot), so
// each draw has kPerDraw of the tongues.
constexpr int kPerDraw = 2;
static_assert(kTongues % kPerDraw == 0, "whole draws");
struct Constants {
    float tongue[kPerDraw][4];
    float look[kPerDraw][4];
    float ends[4];      // cm ahead: the first's foot and top, the second's foot and top
    float core[4];
    float coreLook[4];  // radius, brightness (only in the first draw, as light is added), cm at its ends
    float info[4];      // the aspect, the thinnest, the time, the intensity
    float box[4];       // what to draw: left, bottom, right, top
    float color[3][4];  // the ramp: the heart, the middle, the edge (FlameMath.h Ramp); middle's w tanV
    float depth[4];     // FxDepth.h Fill
    float target[4];
};
constexpr UINT kValues = sizeof(Constants) / sizeof(float);
static_assert(kValues == 56);

// The shaders: shaders/flame.hlsl (render/ShaderSet.h).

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
    // Light is added, and the world behind dimmed by the shader's alpha (0 for all but a dark
    // core: black-red). The image's own alpha stays.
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
    hr = shaders::CreatePipeline(device, pso, "flame", &pso_, nullptr, &step);
    if (FAILED(hr)) {
        return Fail(error, step, hr);
    }
    if (error) {
        *error = Error();
    }
    return true;
}

void Painter::Draw(ID3D12GraphicsCommandList* list, const Shown& shown, uint32_t width, uint32_t height,
                   const fxdepth::Input* depth) {
    if (!list || !pso_ || !(shown.strength > 0.0f) || !(shown.aspect > 0.01f)) {
        return;
    }
    bool set = false, used = false;
    for (int first = 0; first < kTongues; first += kPerDraw) {
        Constants constants{};
        if (!Box(shown, first, kPerDraw, first == 0, constants.box)) {
            continue;
        }
        std::memcpy(constants.tongue, shown.tongue + first, sizeof(constants.tongue));
        std::memcpy(constants.look, shown.look + first, sizeof(constants.look));
        for (int k = 0; k < kPerDraw; ++k) {
            constants.ends[2 * k] = shown.ends[first + k][0];
            constants.ends[2 * k + 1] = shown.ends[first + k][1];
        }
        std::memcpy(constants.core, shown.core, sizeof(constants.core));
        if (first == 0) {
            constants.coreLook[0] = shown.coreLook[0];
            constants.coreLook[1] = shown.coreLook[1];
        }
        constants.coreLook[2] = shown.coreCm[0];
        constants.coreLook[3] = shown.coreCm[1];
        constants.info[0] = shown.aspect;
        constants.info[1] = kThinnest;
        constants.info[2] = shown.time;
        constants.info[3] = shown.intensity;
        for (int c = 0; c < 3; ++c) {
            for (int k = 0; k < 3; ++k) constants.color[c][k] = shown.color[c][k];
        }
        constants.color[0][3] = shown.dark;
        constants.color[1][3] = shown.tanV;
        constants.color[2][3] = shown.rim;
        if (!set) {
            list->SetGraphicsRootSignature(root_);
            list->SetPipelineState(pso_);
            list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
            used = views_.Bind(list, 1, width > 0 && height > 0 ? depth : nullptr);
            set = true;
        }
        fxdepth::Fill(depth, used, width, height, constants.depth, constants.target);
        list->SetGraphicsRoot32BitConstants(0, kValues, &constants, 0);
        list->DrawInstanced(4, 1, 0, 0);
    }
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

void Draw(ID3D12GraphicsCommandList* list, const Shown& shown, uint32_t width, uint32_t height,
          const fxdepth::Input* depth) {
    g_headset.Draw(list, shown, width, height, depth);
}

void Stop() {
    g_ready.store(false, std::memory_order_relaxed);
    g_headset.Stop();
}

bool Ready() { return g_ready.load(std::memory_order_relaxed); }

}  // namespace tsv::flame
