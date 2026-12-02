#include "render/Sparks.h"

#include <d3dcompiler.h>

#include <cstring>

namespace tsv::sparks {
namespace {

Painter g_headset;

// A root signature has room for 64 values, so each draw has 8 of the sparks.
constexpr int kEach = 8;
struct Constants {
    float streak[kEach][4];
    float look[kEach][2];
    float flash[4];
    float info[4];  // the aspect, and the thinnest a streak can be
    float box[4];   // what to draw: left, bottom, right, top
};
constexpr UINT kValues = sizeof(Constants) / sizeof(float);
static_assert(kValues == 60);
static_assert(kSparks % kEach == 0);

constexpr char kShader[] = R"(
cbuffer Constants : register(b0) {
    float4 streak[8];
    float4 look[4];
    float4 flash;
    float4 info;
    float4 box;
};
struct VSOut {
    float4 position : SV_POSITION;
    float2 place : TEXCOORD0;
};
VSOut VSMain(uint id : SV_VertexID) {
    VSOut o;
    o.place = float2((id & 1) ? box.z : box.x, (id & 2) ? box.w : box.y);
    o.position = float4(o.place.x / info.x, o.place.y, 0.0, 1.0);
    return o;
}
// 70% steel (a cool grey) and 30% white.
static const float3 kGlow = float3(0.88, 0.91, 0.96);  // almost white, a hint of steel

float4 PSMain(VSOut i) : SV_TARGET {
    float2 p = i.place;
    float3 light = 0.0;
    for (int k = 0; k < 8; ++k) {
        float2 size = (k & 1) ? look[k / 2].zw : look[k / 2].xy;
        if (size.y > 0.0) {
            float2 ab = streak[k].zw - streak[k].xy;
            float t = saturate(dot(p - streak[k].xy, ab) / max(dot(ab, ab), 1e-8));
            float2 off = p - (streak[k].xy + ab * t);
            float radius = max(size.x, info.y);
            float d = dot(off, off) / (radius * radius);
            // A wide white-hot middle, an almost white glow round it, and weaker at the
            // tail.
            float3 color = float3(1.0, 1.0, 1.0) * exp(-0.6 * d) +
                           kGlow * (0.45 * exp(-d / 9.0));
            light += color * (size.y * lerp(0.2, 1.0, t));
        }
    }
    if (flash.w > 0.0) {
        float2 off = (p - flash.xy) / max(flash.z, 1e-5);
        float d = dot(off, off);
        light += flash.w * (float3(1.0, 1.0, 1.0) * exp(-12.0 * d) +
                            kGlow * (0.5 * exp(-3.0 * d)));
    }
    // Blinding, but not more than full white: what is over it fades to white, not past it.
    light = 1.0 - exp(-1.6 * light);
    return float4(light, 0.0);
}
)";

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

    ID3DBlob* vs = nullptr;
    ID3DBlob* ps = nullptr;
    hr = D3DCompile(kShader, std::strlen(kShader), "sparks", nullptr, nullptr, "VSMain",
                    "vs_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &vs, nullptr);
    if (FAILED(hr)) {
        return Fail(error, "vertex shader", hr);
    }
    hr = D3DCompile(kShader, std::strlen(kShader), "sparks", nullptr, nullptr, "PSMain",
                    "ps_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &ps, nullptr);
    if (FAILED(hr)) {
        vs->Release();
        return Fail(error, "pixel shader", hr);
    }

    D3D12_GRAPHICS_PIPELINE_STATE_DESC pso{};
    pso.pRootSignature = root_;
    pso.VS = {vs->GetBufferPointer(), vs->GetBufferSize()};
    pso.PS = {ps->GetBufferPointer(), ps->GetBufferSize()};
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
    hr = device->CreateGraphicsPipelineState(&pso, IID_PPV_ARGS(&pso_));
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
        }
        constants.info[0] = shown.aspect;
        constants.info[1] = kThinnest;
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
