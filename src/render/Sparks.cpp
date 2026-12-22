#include "render/Sparks.h"
#include "render/ShaderSet.h"


#include <cstring>

namespace tsv::sparks {
namespace {

Painter g_headset;

// A root signature has room for 64 values, one of them the depth's table (FxDepth.h MakeRoot), so
// each draw has 3 of the sparks.
constexpr int kEach = 3;
struct Constants {
    float streak[kEach][4];
    float look[kEach][4];  // radius, brightness, heat, ember
    float ends[2][4];      // cm at the tail and head: the first's, the second's | the third's, the flash's
    float flash[4];
    float info[4];  // the aspect, the thinnest a streak can be, glow and bright (sparks.txt)
    float box[4];   // what to draw: left, bottom, right, top
    float pop[4];   // the pop's light (0 but in the first draw), tan of the half-height
    float depth[4];   // FxDepth.h Fill
    float target[4];
};
constexpr UINT kValues = sizeof(Constants) / sizeof(float);
static_assert(kValues == 56);
static_assert(kSparks % kEach == 0);

// The shaders: shaders/sparks.hlsl (render/ShaderSet.h).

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
    hr = shaders::CreatePipeline(device, pso, "sparks", &pso_, nullptr, &step);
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
    for (int first = 0; first < kSparks; first += kEach) {
        Constants constants{};
        if (!Box(shown, first, kEach, first == 0, constants.box)) {
            continue;
        }
        std::memcpy(constants.streak, shown.streak + first, sizeof(constants.streak));
        std::memcpy(constants.look, shown.look + first, sizeof(constants.look));
        const float ends[8] = {shown.ends[first][0], shown.ends[first][1], shown.ends[first + 1][0],
                               shown.ends[first + 1][1], shown.ends[first + 2][0], shown.ends[first + 2][1],
                               shown.flashCm, 0.0f};
        std::memcpy(constants.ends, ends, sizeof(ends));
        if (first == 0) {  // only once, as light is added
            std::memcpy(constants.flash, shown.flash, sizeof(constants.flash));
            constants.pop[0] = shown.style[2];
        }
        constants.pop[1] = shown.tanV;
        constants.info[0] = shown.aspect;
        constants.info[1] = kThinnest;
        constants.info[2] = shown.style[0];
        constants.info[3] = shown.style[1];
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
    return g_headset.Initialize(device, format, error);
}

void Draw(ID3D12GraphicsCommandList* list, const Shown& shown, uint32_t width, uint32_t height,
          const fxdepth::Input* depth) {
    g_headset.Draw(list, shown, width, height, depth);
}

void Stop() { g_headset.Stop(); }

}  // namespace tsv::sparks
