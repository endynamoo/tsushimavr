#include "render/Highlight.h"

#include <d3dcompiler.h>

#include <cstring>

namespace tsv::highlight {
namespace {

ID3D12RootSignature* g_root = nullptr;
ID3D12PipelineState* g_pso = nullptr;

// 9 points, then the strength and the aspect.
struct Constants {
    float point[glow::kPoints][4];
    float info[4];
};
constexpr UINT kValues = sizeof(Constants) / sizeof(float);
static_assert(kValues == 40);
static_assert(glow::kPoints == 9, "the shader has 9 points");

// One triangle over the whole image. Each pixel finds its nearest place on the line.
constexpr char kShader[] = R"(
cbuffer Constants : register(b0) {
    float4 points[9];
    float4 info;
};
struct VSOut {
    float4 position : SV_POSITION;
    float2 ndc : TEXCOORD0;
};
VSOut VSMain(uint id : SV_VertexID) {
    VSOut o;
    float2 uv = float2((id << 1) & 2, id & 2);
    o.ndc = uv * 2.0 - 1.0;
    o.position = float4(o.ndc, 0.0, 1.0);
    return o;
}
float4 PSMain(VSOut i) : SV_TARGET {
    float2 p = float2(i.ndc.x * info.y, i.ndc.y);
    float best = 1000.0;  // in radiuses: below 1 is on the scabbard
    float bright = 0.0;
    for (int k = 0; k < 8; ++k) {
        float4 a = points[k];
        float4 b = points[k + 1];
        if (a.w > 0.0 && b.w > 0.0) {
            float2 ab = b.xy - a.xy;
            float t = saturate(dot(p - a.xy, ab) / max(dot(ab, ab), 1e-8));
            float radius = max(lerp(a.z, b.z, t), 1e-5);
            float d = length(p - (a.xy + ab * t)) / radius;
            if (d < best) {
                best = d;
                bright = lerp(a.w, b.w, t);
            }
        }
    }
    // Like light on something round: faint in the middle and stronger toward its sides,
    // with a soft edge that is gone at 1.5 radiuses.
    float side = saturate(best);
    float round = 0.14 + 0.30 * side * side * side;
    float soft = 1.0 - smoothstep(0.85, 1.5, best);
    float alpha = round * soft * bright * info.x;
    if (alpha <= 0.002) {
        discard;
    }
    return float4(1.0, 0.42, 0.04, alpha);
}
)";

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

    ID3DBlob* vs = nullptr;
    ID3DBlob* ps = nullptr;
    hr = D3DCompile(kShader, std::strlen(kShader), "highlight", nullptr, nullptr, "VSMain",
                    "vs_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &vs, nullptr);
    if (FAILED(hr)) {
        return Fail(error, "vertex shader", hr);
    }
    hr = D3DCompile(kShader, std::strlen(kShader), "highlight", nullptr, nullptr, "PSMain",
                    "ps_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &ps, nullptr);
    if (FAILED(hr)) {
        vs->Release();
        return Fail(error, "pixel shader", hr);
    }

    D3D12_GRAPHICS_PIPELINE_STATE_DESC pso{};
    pso.pRootSignature = g_root;
    pso.VS = {vs->GetBufferPointer(), vs->GetBufferSize()};
    pso.PS = {ps->GetBufferPointer(), ps->GetBufferSize()};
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
    hr = device->CreateGraphicsPipelineState(&pso, IID_PPV_ARGS(&g_pso));
    vs->Release();
    ps->Release();
    if (FAILED(hr)) {
        return Fail(error, "pipeline", hr);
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
    list->SetGraphicsRootSignature(g_root);
    list->SetPipelineState(g_pso);
    list->SetGraphicsRoot32BitConstants(0, kValues, &constants, 0);
    list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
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

}  // namespace tsv::highlight
