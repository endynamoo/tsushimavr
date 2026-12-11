#include "render/Flame.h"
#include "render/ShaderSet.h"


#include <atomic>
#include <cstring>

namespace tsv::flame {
namespace {

Painter g_headset;

std::atomic<bool> g_ready{false};

// A root signature has room for 64 values, so each draw has 4 of the tongues.
struct Constants {
    float tongue[kEach][4];
    float look[kEach][4];
    float core[4];
    float coreLook[4];  // only in the first draw, as light is added
    float info[4];      // the aspect, the thinnest, the time, the intensity
    float box[4];       // what to draw: left, bottom, right, top
    float color[3][4];  // the ramp: the heart, the middle, the edge (FlameMath.h Ramp)
};
constexpr UINT kValues = sizeof(Constants) / sizeof(float);
static_assert(kValues == 60);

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
    D3D12_ROOT_PARAMETER parameter{};
    parameter.ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    parameter.Constants.ShaderRegister = 0;
    parameter.Constants.Num32BitValues = kValues;
    parameter.ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    D3D12_ROOT_SIGNATURE_DESC rootDesc{};
    rootDesc.NumParameters = 1;
    rootDesc.pParameters = &parameter;
    ID3DBlob* signature = nullptr;
    HRESULT hr = D3D12SerializeRootSignature(&rootDesc, D3D_ROOT_SIGNATURE_VERSION_1,
                                             &signature, nullptr);
    if (FAILED(hr)) {
        return Fail(error, "root signature description", hr);
    }
    hr = device->CreateRootSignature(0, signature->GetBufferPointer(),
                                     signature->GetBufferSize(), IID_PPV_ARGS(&root_));
    signature->Release();
    if (FAILED(hr)) {
        return Fail(error, "root signature", hr);
    }


    D3D12_GRAPHICS_PIPELINE_STATE_DESC pso{};
    pso.pRootSignature = root_;
    // Light is added, and the world behind dimmed by the shader's alpha (0 for all but a dark
    // core: black-red). The image's own alpha stays.
    D3D12_RENDER_TARGET_BLEND_DESC& blend = pso.BlendState.RenderTarget[0];
    blend.BlendEnable = TRUE;
    blend.SrcBlend = D3D12_BLEND_ONE;
    blend.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
    blend.BlendOp = D3D12_BLEND_OP_ADD;
    blend.SrcBlendAlpha = D3D12_BLEND_ZERO;
    blend.DestBlendAlpha = D3D12_BLEND_ONE;
    blend.BlendOpAlpha = D3D12_BLEND_OP_ADD;
    blend.LogicOp = D3D12_LOGIC_OP_NOOP;
    blend.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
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

void Painter::Draw(ID3D12GraphicsCommandList* list, const Shown& shown) const {
    if (!list || !pso_ || !(shown.strength > 0.0f)) {
        return;
    }
    list->SetGraphicsRootSignature(root_);
    list->SetPipelineState(pso_);
    list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    for (int first = 0; first < kTongues; first += kEach) {
        Constants constants{};
        std::memcpy(constants.tongue, shown.tongue + first, sizeof(constants.tongue));
        std::memcpy(constants.look, shown.look + first, sizeof(constants.look));
        std::memcpy(constants.core, shown.core, sizeof(constants.core));
        if (first == 0) {
            std::memcpy(constants.coreLook, shown.coreLook, sizeof(constants.coreLook));
        }
        constants.info[0] = shown.aspect;
        constants.info[1] = kThinnest;
        constants.info[2] = shown.time;
        constants.info[3] = shown.intensity;
        for (int c = 0; c < 3; ++c) {
            for (int k = 0; k < 3; ++k) constants.color[c][k] = shown.color[c][k];
        }
        constants.color[0][3] = shown.dark;
        constants.color[2][3] = shown.rim;
        if (shown.aspect > 0.01f && Box(shown, first, kEach, first == 0, constants.box)) {
            list->SetGraphicsRoot32BitConstants(0, kValues, &constants, 0);
            list->DrawInstanced(4, 1, 0, 0);
        }
    }
}

void Painter::Stop() {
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

void Draw(ID3D12GraphicsCommandList* list, const Shown& shown) { g_headset.Draw(list, shown); }

void Stop() {
    g_ready.store(false, std::memory_order_relaxed);
    g_headset.Stop();
}

bool Ready() { return g_ready.load(std::memory_order_relaxed); }

}  // namespace tsv::flame
