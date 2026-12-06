#include "render/TitleGrade.h"

#include "render/ShaderSet.h"

namespace tsv::titlegrade {
namespace {

ID3D12RootSignature* g_root = nullptr;
ID3D12PipelineState* g_pso = nullptr;

constexpr UINT kValues = sizeof(titlebg::GradeConstants) / sizeof(float);
static_assert(kValues == 20);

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
    // b0: the grade's constants; t0: the game's image (one SRV); s0: a linear clamped sampler,
    // as the blit's.
    D3D12_DESCRIPTOR_RANGE range{};
    range.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
    range.NumDescriptors = 1;
    range.BaseShaderRegister = 0;
    range.OffsetInDescriptorsFromTableStart = 0;
    D3D12_ROOT_PARAMETER parameters[2]{};
    parameters[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    parameters[0].Constants.ShaderRegister = 0;
    parameters[0].Constants.Num32BitValues = kValues;
    parameters[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    parameters[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    parameters[1].DescriptorTable.NumDescriptorRanges = 1;
    parameters[1].DescriptorTable.pDescriptorRanges = &range;
    parameters[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    D3D12_STATIC_SAMPLER_DESC sampler{};
    sampler.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
    sampler.AddressU = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    sampler.AddressV = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    sampler.ShaderRegister = 0;
    sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    sampler.MaxLOD = D3D12_FLOAT32_MAX;
    D3D12_ROOT_SIGNATURE_DESC rootDesc{};
    rootDesc.NumParameters = 2;
    rootDesc.pParameters = parameters;
    rootDesc.NumStaticSamplers = 1;
    rootDesc.pStaticSamplers = &sampler;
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

    // The graded image replaces the eye's pixels, as the blit's do: no blending.
    D3D12_GRAPHICS_PIPELINE_STATE_DESC pso{};
    pso.pRootSignature = g_root;
    pso.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    pso.SampleMask = UINT_MAX;
    pso.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    pso.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    pso.RasterizerState.DepthClipEnable = TRUE;
    pso.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    pso.NumRenderTargets = 1;
    pso.RTVFormats[0] = format;
    pso.SampleDesc = {1, 0};
    const char* step = "pipeline";
    hr = shaders::CreatePipeline(device, pso, "title_grade", &g_pso, nullptr, &step);
    if (FAILED(hr)) {
        return Fail(error, step, hr);
    }
    if (error) {
        *error = Error();
    }
    return true;
}

bool Ready() { return g_pso != nullptr; }

void Draw(ID3D12GraphicsCommandList* list, D3D12_GPU_DESCRIPTOR_HANDLE image,
          const titlebg::GradeConstants& constants) {
    if (!list || !g_pso || image.ptr == 0) {
        return;
    }
    list->SetGraphicsRootSignature(g_root);
    list->SetPipelineState(g_pso);
    list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    list->SetGraphicsRoot32BitConstants(0, kValues, &constants, 0);
    list->SetGraphicsRootDescriptorTable(1, image);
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

}  // namespace tsv::titlegrade
