#include "render/Sparks.h"
#include "render/ShaderSet.h"


#include <cstring>

namespace tsv::sparks {
namespace {

Painter g_headset;

// A root signature has room for 64 values, so each draw has 6 of the sparks (each with 8).
constexpr int kEach = 6;
struct Constants {
    float streak[kEach][4];
    float look[kEach][4];  // radius, brightness, heat, ember
    float flash[4];
    float info[4];  // the aspect, the thinnest a streak can be, glow and bright (sparks.txt)
    float box[4];   // what to draw: left, bottom, right, top
    float pop[4];   // the pop's light (0 but in the first draw), and nothing
};
constexpr UINT kValues = sizeof(Constants) / sizeof(float);
static_assert(kValues == 64);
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
    // Light is added. The image's own alpha stays.
    D3D12_RENDER_TARGET_BLEND_DESC& blend = pso.BlendState.RenderTarget[0];
    blend.BlendEnable = TRUE;
    blend.SrcBlend = D3D12_BLEND_ONE;
    blend.DestBlend = D3D12_BLEND_ONE;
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
    hr = shaders::CreatePipeline(device, pso, "sparks", &pso_, nullptr, &step);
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
    for (int first = 0; first < kSparks; first += kEach) {
        Constants constants{};
        std::memcpy(constants.streak, shown.streak + first, sizeof(constants.streak));
        std::memcpy(constants.look, shown.look + first, sizeof(constants.look));
        if (first == 0) {  // only once, as light is added
            std::memcpy(constants.flash, shown.flash, sizeof(constants.flash));
            constants.pop[0] = shown.style[2];
        }
        constants.info[0] = shown.aspect;
        constants.info[1] = kThinnest;
        constants.info[2] = shown.style[0];
        constants.info[3] = shown.style[1];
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
    return g_headset.Initialize(device, format, error);
}

void Draw(ID3D12GraphicsCommandList* list, const Shown& shown) { g_headset.Draw(list, shown); }

void Stop() { g_headset.Stop(); }

}  // namespace tsv::sparks
