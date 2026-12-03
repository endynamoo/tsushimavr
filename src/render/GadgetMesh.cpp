#include "render/GadgetMesh.h"
#include "render/ShaderSet.h"

#include <cstring>
#include <fstream>
#include <string>
#include <vector>

namespace tsv::gadgetmesh {
namespace {

constexpr DXGI_FORMAT kDepthFormat = DXGI_FORMAT_D32_FLOAT;

}  // namespace

// The depth buffer for targets of this size, made (again) when the size changes.
bool Painter::Depth(uint32_t width, uint32_t height) {
    if (depth_ && depthWidth_ == width && depthHeight_ == height) {
        return true;
    }
    if (depth_) {
        depth_->Release();
        depth_ = nullptr;
    }
    if (!device_ || width == 0 || height == 0) {
        return false;
    }
    if (!dsvHeap_) {
        D3D12_DESCRIPTOR_HEAP_DESC heapDesc{D3D12_DESCRIPTOR_HEAP_TYPE_DSV, 1};
        if (FAILED(device_->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&dsvHeap_)))) {
            return false;
        }
    }
    D3D12_HEAP_PROPERTIES heap{D3D12_HEAP_TYPE_DEFAULT};
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    desc.Width = width;
    desc.Height = height;
    desc.DepthOrArraySize = 1;
    desc.MipLevels = 1;
    desc.Format = kDepthFormat;
    desc.SampleDesc = {1, 0};
    desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
    D3D12_CLEAR_VALUE clear{};
    clear.Format = kDepthFormat;
    clear.DepthStencil.Depth = 1.0f;
    if (FAILED(device_->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
                                                 D3D12_RESOURCE_STATE_DEPTH_WRITE, &clear,
                                                 IID_PPV_ARGS(&depth_)))) {
        depth_ = nullptr;
        return false;
    }
    device_->CreateDepthStencilView(depth_, nullptr,
                                     dsvHeap_->GetCPUDescriptorHandleForHeapStart());
    depthWidth_ = width;
    depthHeight_ = height;
    return true;
}

// Four rows, the eye, the light and the tint.
struct Constants {
    float row[4][4];
    float eye[4];
    float light[4];
    float tint[4];
};
constexpr UINT kValues = sizeof(Constants) / sizeof(float);
static_assert(kValues == 28);

bool Painter::Fail(Error* error, const char* step, HRESULT result) {
    if (error) {
        error->step = step;
        error->result = result;
    }
    Stop();
    return false;
}

bool Painter::Initialize(ID3D12Device* device, DXGI_FORMAT format, Error* error,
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
    Compose(built, builtRanges, models, got, &vertices, ranges_);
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
                                                 IID_PPV_ARGS(&vertices_));
    if (FAILED(hr)) {
        return Fail(error, "vertex buffer", hr);
    }
    void* mapped = nullptr;
    const D3D12_RANGE none{0, 0};
    hr = vertices_->Map(0, &none, &mapped);
    if (FAILED(hr)) {
        return Fail(error, "vertex buffer map", hr);
    }
    std::memcpy(mapped, vertices.data(), static_cast<size_t>(bytes));
    vertices_->Unmap(0, nullptr);
    view_.BufferLocation = vertices_->GetGPUVirtualAddress();
    view_.SizeInBytes = static_cast<UINT>(bytes);
    view_.StrideInBytes = sizeof(Vertex);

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
                                     signature->GetBufferSize(), IID_PPV_ARGS(&root_));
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
    pso.pRootSignature = root_;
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
    // Their own depth: nearer is less (render/GadgetMeshData.h Project: z / w = 1 - near / d).
    pso.DepthStencilState.DepthEnable = TRUE;
    pso.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
    pso.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS;
    pso.DSVFormat = kDepthFormat;
    pso.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    pso.NumRenderTargets = 1;
    pso.RTVFormats[0] = format;
    pso.SampleDesc = {1, 0};
    const char* step = "pipeline";
    hr = shaders::CreatePipeline(device, pso, "gadget_mesh", &pso_, nullptr, &step);
    if (FAILED(hr)) {
        return Fail(error, step, hr);
    }
    device_ = device;
    if (error) {
        *error = Error();
    }
    return true;
}


void Painter::Draw(ID3D12GraphicsCommandList* list, const Shown& shown,
                   D3D12_CPU_DESCRIPTOR_HANDLE target, uint32_t width, uint32_t height) {
    if (!list || !pso_ || shown.count <= 0 || !Depth(width, height)) {
        return;
    }
    const D3D12_CPU_DESCRIPTOR_HANDLE dsv = dsvHeap_->GetCPUDescriptorHandleForHeapStart();
    list->ClearDepthStencilView(dsv, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, nullptr);
    list->OMSetRenderTargets(1, &target, FALSE, &dsv);
    list->SetGraphicsRootSignature(root_);
    list->SetPipelineState(pso_);
    list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    list->IASetVertexBuffers(0, 1, &view_);
    const int count = shown.count < kMostShown ? shown.count : kMostShown;
    for (int i = 0; i < count; ++i) {
        const Instance& item = shown.item[i];
        if (item.shape < 0 || item.shape >= kShapes || ranges_[item.shape].count == 0) {
            continue;
        }
        Constants constants{};
        std::memcpy(constants.row, item.row, sizeof(constants.row));
        std::memcpy(constants.eye, item.eye, sizeof(constants.eye));
        std::memcpy(constants.light, item.light, sizeof(constants.light));
        std::memcpy(constants.tint, item.tint, sizeof(constants.tint));
        list->SetGraphicsRoot32BitConstants(0, kValues, &constants, 0);
        list->DrawInstanced(ranges_[item.shape].count, 1, ranges_[item.shape].first, 0);
    }
    list->OMSetRenderTargets(1, &target, FALSE, nullptr);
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
    if (vertices_) {
        vertices_->Release();
        vertices_ = nullptr;
    }
    if (depth_) {
        depth_->Release();
        depth_ = nullptr;
    }
    if (dsvHeap_) {
        dsvHeap_->Release();
        dsvHeap_ = nullptr;
    }
    depthWidth_ = depthHeight_ = 0;
    device_ = nullptr;
    view_ = {};
}

Painter& Headset() {
    static Painter* painter = new Painter;  // never destroyed: not from DllMain
    return *painter;
}

bool Initialize(ID3D12Device* device, DXGI_FORMAT format, Error* error, const wchar_t* directory,
                int* fromGame) {
    return Headset().Initialize(device, format, error, directory, fromGame);
}

bool Ready() { return Headset().Ready(); }

void Draw(ID3D12GraphicsCommandList* list, const Shown& shown, D3D12_CPU_DESCRIPTOR_HANDLE target,
          uint32_t width, uint32_t height) {
    Headset().Draw(list, shown, target, width, height);
}

void Stop() { Headset().Stop(); }

}  // namespace tsv::gadgetmesh
