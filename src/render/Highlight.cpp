#include "render/Highlight.h"
#include "render/ShaderSet.h"

#include <windows.h>

#include "common/Log.h"


#include <cstring>

namespace tsv::highlight {
namespace {

ID3D12RootSignature* g_root = nullptr;
ID3D12PipelineState* g_pso = nullptr;

// 9 points, then the strength, the aspect, the fill and the hue.
struct Constants {
    float point[glow::kPoints][4];
    float info[4];
};
constexpr UINT kValues = sizeof(Constants) / sizeof(float);
static_assert(kValues == 40);
static_assert(glow::kPoints == 9, "the shader has 9 points");

// One triangle over the whole image. Each pixel finds its nearest place on the line.
// The shaders: shaders/highlight.hlsl (render/ShaderSet.h).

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
    parameter.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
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
                                     signature->GetBufferSize(), IID_PPV_ARGS(&g_root));
    signature->Release();
    if (FAILED(hr)) {
        return Fail(error, "root signature", hr);
    }


    D3D12_GRAPHICS_PIPELINE_STATE_DESC pso{};
    pso.pRootSignature = g_root;
    // See-through. Every field is needed when blending is on. The image's own alpha stays.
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
    hr = shaders::CreatePipeline(device, pso, "highlight", &g_pso, nullptr, &step);
    if (FAILED(hr)) {
        return Fail(error, step, hr);
    }
    if (error) {
        *error = Error();
    }
    return true;
}

void Draw(ID3D12GraphicsCommandList* list, const glow::Glow& glow) {
    if (!list || !g_pso || !(glow.strength > 0.0f)) {
        return;
    }
    Constants constants{};
    std::memcpy(constants.point, glow.point, sizeof(constants.point));
    constants.info[0] = glow.strength;
    constants.info[1] = glow.aspect;
    constants.info[2] = glow.fill;
    constants.info[3] = glow.hue;
    list->SetGraphicsRootSignature(g_root);
    list->SetPipelineState(g_pso);
    list->SetGraphicsRoot32BitConstants(0, kValues, &constants, 0);
    list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    list->DrawInstanced(3, 1, 0, 0);
}

void DrawBoxed(ID3D12GraphicsCommandList* list, const glow::Glow& glow, uint32_t width, uint32_t height) {
    if (!list || !g_pso || !(glow.strength > 0.0f)) {
        return;
    }
    // What the boxes saved, once a minute (fix/ki-marks): before, each glow was a pass over the whole eye.
    static uint64_t since = 0, drawn = 0, skipped = 0, pixels = 0;
    const uint64_t now = GetTickCount64();
    if (!since) since = now;
    if (now - since >= 60000) {
        if (drawn + skipped > 0) {
            const double whole = static_cast<double>(width) * static_cast<double>(height);
            const double each = drawn ? static_cast<double>(pixels) / static_cast<double>(drawn) : 0.0;
            Log("highlight: the last 60 s: %llu glows drawn in their own boxes (%.0f px each on average, %.2f%% of "
                "the %ux%u eye a full pass would cover), %llu not drawn (nothing of them in the image)",
                static_cast<unsigned long long>(drawn), each, whole > 0.0 ? 100.0 * each / whole : 0.0, width, height,
                static_cast<unsigned long long>(skipped));
        }
        since = now;
        drawn = skipped = pixels = 0;
    }
    glow::PixelBox box;
    if (!glow::BoxOf(glow, static_cast<float>(width), static_cast<float>(height), &box)) {
        ++skipped;
        return;
    }
    ++drawn;
    pixels += box.Pixels();
    const D3D12_RECT cut{box.left, box.top, box.right, box.bottom};
    list->RSSetScissorRects(1, &cut);
    Draw(list, glow);
    const D3D12_RECT whole{0, 0, static_cast<LONG>(width), static_cast<LONG>(height)};
    list->RSSetScissorRects(1, &whole);
}

bool Ready() { return g_pso != nullptr; }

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

}  // namespace tsv::highlight
