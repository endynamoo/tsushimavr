#include "render/Vignette.h"

#include <cstring>

#include "render/ShaderSet.h"

namespace tsv::vignette {
namespace {

ID3D12RootSignature* g_root = nullptr;
ID3D12PipelineState* g_pso = nullptr;

struct Constants {
    float frustum[4];
    float shape[4];
    float sting[4];
    float tint[4];
    float cueRing[4];
    float lowRing[4];
    float lobes[4][8];
    float inset[4];
};
constexpr UINT kValues = sizeof(Constants) / sizeof(float);
static_assert(kValues == kConstants);

bool Fail(Error* error, const char* step, HRESULT result) {
    if (error) {
        error->step = step;
        error->result = result;
    }
    Stop();
    return false;
}

}  // namespace

bool Initialize(ID3D12Device* device, DXGI_FORMAT format, Error* error) {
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
    HRESULT hr = D3D12SerializeRootSignature(&rootDesc, D3D_ROOT_SIGNATURE_VERSION_1, &signature,
                                             nullptr);
    if (FAILED(hr)) {
        return Fail(error, "root signature description", hr);
    }
    hr = device->CreateRootSignature(0, signature->GetBufferPointer(), signature->GetBufferSize(),
                                     IID_PPV_ARGS(&g_root));
    signature->Release();
    if (FAILED(hr)) {
        return Fail(error, "root signature", hr);
    }

    D3D12_GRAPHICS_PIPELINE_STATE_DESC pso{};
    pso.pRootSignature = g_root;
    // Black over the image by its alpha. The image's own alpha stays.
    D3D12_RENDER_TARGET_BLEND_DESC& blend = pso.BlendState.RenderTarget[0];
    blend.BlendEnable = TRUE;
    blend.SrcBlend = D3D12_BLEND_SRC_ALPHA;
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
    hr = shaders::CreatePipeline(device, pso, "vignette", &g_pso, nullptr, &step);
    if (FAILED(hr)) {
        return Fail(error, step, hr);
    }
    if (error) {
        *error = Error();
    }
    return true;
}

bool Ready() { return g_pso != nullptr; }

void Draw(ID3D12GraphicsCommandList* list, const Frustum& frustum, const comfort::Shape& shape) {
    if (!list || !g_pso || !shape.draw) {
        return;
    }
    Constants constants{{frustum.left, frustum.right, frustum.up, frustum.down},
                        {shape.innerTan, shape.outerTan, shape.fade, 0.0f},
                        {shape.stingInnerTan, shape.stingOuterTan, shape.sting, 0.0f},
                        {shape.tint[0], shape.tint[1], shape.tint[2], 0.0f},
                        {shape.cueInnerTan, shape.cueOuterTan, shape.low, 0.0f},
                        {shape.lowInnerTan, shape.lowOuterTan, 0.0f, 0.0f},
                        {},
                        {shape.cueInset[0], shape.cueInset[1], shape.cueInset[2], shape.cueInset[3]}};
    // The peripheral cues' lobes (xr/PeripheralCues.h Apply), as the shader's lobeA/lobeB pairs.
    std::memcpy(constants.lobes, shape.cue, sizeof(constants.lobes));
    list->SetGraphicsRootSignature(g_root);
    list->SetPipelineState(g_pso);
    list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    list->SetGraphicsRoot32BitConstants(0, kValues, &constants, 0);
    list->DrawInstanced(3, 1, 0, 0);
}

void Stop() {
    if (g_pso) {
        g_pso->Release();
        g_pso = nullptr;
    }
    if (g_root) {
        g_root->Release();
        g_root = nullptr;
    }
}

}  // namespace tsv::vignette
