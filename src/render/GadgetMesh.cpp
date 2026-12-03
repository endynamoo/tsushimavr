#include "render/GadgetMesh.h"
#include "render/ShaderSet.h"

#include <cstring>
#include <fstream>
#include <string>
#include <vector>

namespace tsv::gadgetmesh {
namespace {

ID3D12RootSignature* g_root = nullptr;
ID3D12PipelineState* g_pso = nullptr;
ID3D12Resource* g_vertices = nullptr;
D3D12_VERTEX_BUFFER_VIEW g_view{};
Range g_ranges[kShapes];

// Four rows, the eye, the light and the tint.
struct Constants {
    float row[4][4];
    float eye[4];
    float light[4];
    float tint[4];
};
constexpr UINT kValues = sizeof(Constants) / sizeof(float);
static_assert(kValues == 28);

bool Fail(Error* error, const char* step, HRESULT result) {
    if (error) {
        error->step = step;
        error->result = result;
    }
    Stop();
    return false;
}

}  // namespace

bool Initialize(ID3D12Device* device, DXGI_FORMAT format, Error* error,
                const wchar_t* directory, int* fromGame) {
    Stop();
    if (fromGame) {
        *fromGame = 0;
    }
    if (!device || format == DXGI_FORMAT_UNKNOWN) {
        return Fail(error, "device or format", E_INVALIDARG);
    }
    // The meshes, once, in memory the CPU writes and the GPU reads (small, and never changed):
    // ours, and the game's own where assets\gadget_models.bin has them.
    std::vector<Vertex> built;
    Range builtRanges[kShapes];
    Build(&built, builtRanges);
    std::vector<Vertex> models[kShapes];
    bool got[kShapes] = {};
    if (directory && *directory) {
        std::ifstream file(std::wstring(directory) + L"assets\\gadget_models.bin",
                           std::ios::binary);
        if (file) {
            const std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(file)),
                                             std::istreambuf_iterator<char>());
            if (ParseModels(bytes.data(), bytes.size(), models, got) && fromGame) {
                for (bool g : got) {
                    *fromGame += g ? 1 : 0;
                }
            }
        }
    }
    std::vector<Vertex> vertices;
    Compose(built, builtRanges, models, got, &vertices, g_ranges);
    const UINT64 bytes = vertices.size() * sizeof(Vertex);
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_UPLOAD;
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    desc.Width = bytes;
    desc.Height = 1;
    desc.DepthOrArraySize = 1;
    desc.MipLevels = 1;
    desc.SampleDesc = {1, 0};
    desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    HRESULT hr = device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
                                                 D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                                                 IID_PPV_ARGS(&g_vertices));
    if (FAILED(hr)) {
        return Fail(error, "vertex buffer", hr);
    }
    void* mapped = nullptr;
    const D3D12_RANGE none{0, 0};
    hr = g_vertices->Map(0, &none, &mapped);
    if (FAILED(hr)) {
        return Fail(error, "vertex buffer map", hr);
    }
    std::memcpy(mapped, vertices.data(), static_cast<size_t>(bytes));
    g_vertices->Unmap(0, nullptr);
    g_view.BufferLocation = g_vertices->GetGPUVirtualAddress();
    g_view.SizeInBytes = static_cast<UINT>(bytes);
    g_view.StrideInBytes = sizeof(Vertex);

    D3D12_ROOT_PARAMETER parameter{};
    parameter.ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    parameter.Constants.ShaderRegister = 0;
    parameter.Constants.Num32BitValues = kValues;
    parameter.ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    D3D12_ROOT_SIGNATURE_DESC rootDesc{};
    rootDesc.NumParameters = 1;
    rootDesc.pParameters = &parameter;
    rootDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;
    ID3DBlob* signature = nullptr;
    hr = D3D12SerializeRootSignature(&rootDesc, D3D_ROOT_SIGNATURE_VERSION_1, &signature,
                                     nullptr);
    if (FAILED(hr)) {
        return Fail(error, "root signature description", hr);
    }
    hr = device->CreateRootSignature(0, signature->GetBufferPointer(),
                                     signature->GetBufferSize(), IID_PPV_ARGS(&g_root));
    signature->Release();
    if (FAILED(hr)) {
        return Fail(error, "root signature", hr);
    }

    static const D3D12_INPUT_ELEMENT_DESC kLayout[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0,
         D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
        {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12,
         D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
        {"COLOR", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 24,
         D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
    };
    D3D12_GRAPHICS_PIPELINE_STATE_DESC pso{};
    pso.pRootSignature = g_root;
    pso.InputLayout = {kLayout, 3};
    // A face turned away from the eye has alpha 0 and leaves what is under it.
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
    hr = shaders::CreatePipeline(device, pso, "gadget_mesh", &g_pso, nullptr, &step);
    if (FAILED(hr)) {
        return Fail(error, step, hr);
    }
    if (error) {
        *error = Error();
    }
    return true;
}

bool Ready() { return g_pso != nullptr; }

void Draw(ID3D12GraphicsCommandList* list, const Shown& shown) {
    if (!list || !g_pso || shown.count <= 0) {
        return;
    }
    list->SetGraphicsRootSignature(g_root);
    list->SetPipelineState(g_pso);
    list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    list->IASetVertexBuffers(0, 1, &g_view);
    const int count = shown.count < kMostShown ? shown.count : kMostShown;
    for (int i = 0; i < count; ++i) {
        const Instance& item = shown.item[i];
        if (item.shape < 0 || item.shape >= kShapes || g_ranges[item.shape].count == 0) {
            continue;
        }
        Constants constants{};
        std::memcpy(constants.row, item.row, sizeof(constants.row));
        std::memcpy(constants.eye, item.eye, sizeof(constants.eye));
        std::memcpy(constants.light, item.light, sizeof(constants.light));
        std::memcpy(constants.tint, item.tint, sizeof(constants.tint));
        list->SetGraphicsRoot32BitConstants(0, kValues, &constants, 0);
        list->DrawInstanced(g_ranges[item.shape].count, 1, g_ranges[item.shape].first, 0);
    }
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
    if (g_vertices) {
        g_vertices->Release();
        g_vertices = nullptr;
    }
    g_view = {};
}

}  // namespace tsv::gadgetmesh
