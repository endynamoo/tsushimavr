#include "render/GadgetMesh.h"
#include "render/ShaderSet.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <fstream>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace tsv::gadgetmesh {
namespace {

constexpr DXGI_FORMAT kDepthFormat = DXGI_FORMAT_D32_FLOAT;
// The textures' bytes reach the shader as they are stored: sRGB-encoded, as the image they are
// drawn into and as the vertices' colours are (an _SRGB view would decode them, and the colour
// would then have to be encoded again). Their mip levels were averaged in linear light when
// they were made (tools/gadget_models.py), which is where the encoding matters most.
constexpr DXGI_FORMAT kTextureFormat = DXGI_FORMAT_R8G8B8A8_UNORM;

D3D12_RESOURCE_DESC BufferDesc(UINT64 bytes) {
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    desc.Width = bytes;
    desc.Height = 1;
    desc.DepthOrArraySize = 1;
    desc.MipLevels = 1;
    desc.SampleDesc = {1, 0};
    desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    return desc;
}

template <class T>
void Release(T*& p) {
    if (p) {
        p->Release();
        p = nullptr;
    }
}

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
    clear.DepthStencil.Depth = 0.0f;  // reverse-Z (Project): far is 0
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

// Four rows, the eye, the light and the tint (one shape), then the paint (one part of it).
struct Constants {
    float row[4][4];
    float eye[4];
    float light[4];
    float tint[4];
    float paint[4];  // x: 1 where the part's texture is drawn, 0 for its vertices' colours
    float depth[4];  // the game's depth: render/GameDepth.h Params
    float spot[4];   // xy: where its light is read (0..1); z: 1 the soft depth test; w: its fade, cm
    float sun[4];    // the game's light's colour and share (render/GadgetShade.h)
    float fist[4];   // the fist that holds it, in its space; w its radius (0 none)
    float moved[4];  // xy: the game's depth read this many target pixels back (a made frame)
    float copy[4];   // Instance::copy: to the same point of the game's shape beside it; w its share
};
constexpr UINT kValues = sizeof(Constants) / sizeof(float);
constexpr UINT kPaintAt = offsetof(Constants, paint) / sizeof(float);
constexpr UINT kDepthAt = offsetof(Constants, depth) / sizeof(float);
constexpr UINT kSpotAt = offsetof(Constants, spot) / sizeof(float);
constexpr UINT kSunAt = offsetof(Constants, sun) / sizeof(float);
constexpr UINT kMovedAt = offsetof(Constants, moved) / sizeof(float);
constexpr UINT kCopyAt = offsetof(Constants, copy) / sizeof(float);
// 56 constants and three tables: 59 of the root signature's 64 DWORDs.
static_assert(kValues == 56 && kPaintAt == 28 && kDepthAt == 32 && kSpotAt == 36 && kSunAt == 40 &&
              kMovedAt == 48 && kCopyAt == 52);

// torso_gadgets.txt kunai_model (UseOwnKunai): the mod's own kunai by default.
std::atomic<bool> g_ownKunai{true};

// The runtime shapes (SetRuntimeShape): one store for every painter, each version copied by each
// painter at its next Draw.
struct RuntimeStore {
    std::shared_ptr<const RuntimeModel> model;
    uint32_t version = 0;
};
std::mutex g_runtimeMutex;
RuntimeStore g_runtime[kShapes];
std::atomic<uint32_t> g_runtimeOnGpu[kShapes] = {};
std::atomic<uint32_t> g_runtimeTexturesOnGpu[kShapes] = {};
constexpr DXGI_FORMAT kGameDepthView = DXGI_FORMAT_R32_FLOAT;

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
    if (fromGame) {
        *fromGame = 0;
    }
    // The game's own models, where assets\gadget_models.bin has them.
    Models models;
    bool read = false;
    if (directory && *directory) {
        std::ifstream file(std::wstring(directory) + L"assets\\gadget_models.bin",
                           std::ios::binary | std::ios::ate);
        const std::streamoff size = file ? static_cast<std::streamoff>(file.tellg()) : 0;
        if (size > 0 && size < (256 << 20)) {
            std::vector<uint8_t> bytes(static_cast<size_t>(size));
            file.seekg(0);
            read = file.read(reinterpret_cast<char*>(bytes.data()), size) &&
                   ParseModels(bytes.data(), bytes.size(), &models);
        }
    }
    if (read && fromGame) {
        for (bool g : models.got) {
            *fromGame += g ? 1 : 0;
        }
    }
    return InitializeWith(device, format, read ? &models : nullptr, error);
}

bool Painter::InitializeWith(ID3D12Device* device, DXGI_FORMAT format, const Models* models,
                             Error* error) {
    Stop();
    if (!device || format == DXGI_FORMAT_UNKNOWN) {
        return Fail(error, "device or format", E_INVALIDARG);
    }
    device_ = device;
    // The meshes, once, in memory the CPU writes and the GPU reads (small, and never changed):
    // ours, and the game's own where the models have them.
    std::vector<Vertex> built;
    Range builtRanges[kShapes];
    Build(&built, builtRanges);
    static const Models kNone;
    Composed composed;
    Compose(built, builtRanges, models ? *models : kNone, &composed);
    std::memcpy(ranges_, composed.ranges, sizeof(ranges_));
    std::memcpy(partRanges_, composed.partRanges, sizeof(partRanges_));
    parts_ = composed.parts;
    const UINT64 bytes = composed.vertices.size() * sizeof(Vertex);
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_UPLOAD;
    const D3D12_RESOURCE_DESC desc = BufferDesc(bytes);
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
    std::memcpy(mapped, composed.vertices.data(), static_cast<size_t>(bytes));
    vertices_->Unmap(0, nullptr);
    view_.BufferLocation = vertices_->GetGPUVirtualAddress();
    view_.SizeInBytes = static_cast<UINT>(bytes);
    view_.StrideInBytes = sizeof(Vertex);

    // The textures' views: first a null one, which a part with no texture is drawn with (its
    // colour does not use what it samples, but the table has to point at a view).
    const std::vector<Texture> noTextures;
    const std::vector<Texture>& textures = models ? models->textures : noTextures;
    D3D12_DESCRIPTOR_HEAP_DESC heapDesc{};
    heapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    heapDesc.NumDescriptors =
        1 + static_cast<UINT>(textures.size()) + kSceneViews + 1 + kSceneViews + kMostRuntimeTextures;
    sceneBase_ = 1 + static_cast<UINT>(textures.size());
    depthBase_ = sceneBase_ + kSceneViews;
    runtimeBase_ = depthBase_ + 1 + kSceneViews;
    heapDesc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    hr = device->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&srvHeap_));
    if (FAILED(hr)) {
        return Fail(error, "texture views", hr);
    }
    srvSize_ = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    D3D12_SHADER_RESOURCE_VIEW_DESC nullView{};
    nullView.Format = kTextureFormat;
    nullView.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    nullView.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    nullView.Texture2D.MipLevels = 1;
    device->CreateShaderResourceView(nullptr, &nullView,
                                     srvHeap_->GetCPUDescriptorHandleForHeapStart());
    // The game's depth when there is none: a null view, which reads 0 (the sky: nothing in
    // front of the meshes).
    D3D12_SHADER_RESOURCE_VIEW_DESC nullDepth = nullView;
    nullDepth.Format = kGameDepthView;
    D3D12_CPU_DESCRIPTOR_HANDLE nullDepthSlot = srvHeap_->GetCPUDescriptorHandleForHeapStart();
    nullDepthSlot.ptr += static_cast<SIZE_T>(depthBase_) * srvSize_;
    device->CreateShaderResourceView(nullptr, &nullDepth, nullDepthSlot);
    // Textures that cannot be made leave their parts in their vertices' colours; the meshes
    // are still drawn.
    if (!textures.empty()) {
        const char* step = "";
        if (FAILED(MakeTextures(textures, &step))) {
            EndUpload(true);  // nothing was sent to the GPU
            for (ID3D12Resource*& texture : textures_) {
                texture->Release();
            }
            textures_.clear();
        }
    }

    // The root: the constants, and a table of one texture, sampled wrapping (the rope's UVs
    // run over many repeats) and anisotropically (the meshes are often seen at a slant).
    D3D12_DESCRIPTOR_RANGE range{};
    range.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
    range.NumDescriptors = 1;
    range.BaseShaderRegister = 0;
    range.OffsetInDescriptorsFromTableStart = 0;
    D3D12_DESCRIPTOR_RANGE sceneRange = range;
    sceneRange.BaseShaderRegister = 1;  // the scene's image (t1)
    D3D12_DESCRIPTOR_RANGE depthRange = range;
    depthRange.BaseShaderRegister = 2;  // the game's depth (t2)
    D3D12_ROOT_PARAMETER parameters[4] = {};
    parameters[3].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    parameters[3].DescriptorTable.NumDescriptorRanges = 1;
    parameters[3].DescriptorTable.pDescriptorRanges = &depthRange;
    parameters[3].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    parameters[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    parameters[2].DescriptorTable.NumDescriptorRanges = 1;
    parameters[2].DescriptorTable.pDescriptorRanges = &sceneRange;
    parameters[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    parameters[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    parameters[0].Constants.ShaderRegister = 0;
    parameters[0].Constants.Num32BitValues = kValues;
    parameters[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    parameters[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
    parameters[1].DescriptorTable.NumDescriptorRanges = 1;
    parameters[1].DescriptorTable.pDescriptorRanges = &range;
    parameters[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    D3D12_STATIC_SAMPLER_DESC sampler{};
    sampler.Filter = D3D12_FILTER_ANISOTROPIC;
    sampler.AddressU = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
    sampler.AddressV = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
    sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
    sampler.MaxAnisotropy = 16;
    sampler.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
    sampler.BorderColor = D3D12_STATIC_BORDER_COLOR_OPAQUE_BLACK;
    sampler.MinLOD = 0.0f;
    sampler.MaxLOD = D3D12_FLOAT32_MAX;
    sampler.ShaderRegister = 0;
    sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    D3D12_ROOT_SIGNATURE_DESC rootDesc{};
    rootDesc.NumParameters = 4;
    rootDesc.pParameters = parameters;
    rootDesc.NumStaticSamplers = 1;
    rootDesc.pStaticSamplers = &sampler;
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
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex, p),
         D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
        {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex, n),
         D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(Vertex, uv),
         D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
        {"COLOR", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex, c),
         D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 1, DXGI_FORMAT_R32_FLOAT, 0, offsetof(Vertex, m),
         D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 2, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof(Vertex, o),
         D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
    };
    D3D12_GRAPHICS_PIPELINE_STATE_DESC pso{};
    pso.pRootSignature = root_;
    pso.InputLayout = {kLayout, 6};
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
    // The meshes are wound counter-clockwise seen from outside (the game's: hero_body_selftest checks the
    // dead samurai's): their outside is the front. Nothing is culled; only the shader's SV_IsFrontFace
    // reads it (a baked shape's side, gadget_mesh.hlsl).
    pso.RasterizerState.FrontCounterClockwise = TRUE;
    pso.RasterizerState.DepthClipEnable = TRUE;
    // Their own depth, reverse-Z: nearer is more (render/GadgetMeshData.h Project: z / w = near / d).
    pso.DepthStencilState.DepthEnable = TRUE;
    pso.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
    pso.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_GREATER;
    pso.DSVFormat = kDepthFormat;
    pso.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    pso.NumRenderTargets = 1;
    pso.RTVFormats[0] = format;
    pso.SampleDesc = {1, 0};
    const char* step = "pipeline";
    hr = onlyOne_ ? shaders::CreatePipelineAs(device, pso, "gadget_mesh", onlyKind_, &pso_, &step)
                  : shaders::CreatePipeline(device, pso, "gadget_mesh", &pso_, nullptr, &step);
    if (FAILED(hr)) {
        return Fail(error, step, hr);
    }
    if (error) {
        *error = Error();
    }
    return true;
}

// Each texture in memory the GPU reads fast, filled by a copy from an upload buffer on a
// queue of our own. The copy is sent here and not waited for (TexturesReady): this runs on
// the headset's thread or the game's present thread, which should not stall on it. All that
// can fail does so before anything is sent, so a failure leaves nothing on the GPU.
HRESULT Painter::MakeTextures(const std::vector<Texture>& textures, const char** step) {
    ID3D12Device* device = device_;
    std::vector<D3D12_PLACED_SUBRESOURCE_FOOTPRINT> layouts;
    std::vector<UINT> rows;
    std::vector<UINT64> rowBytes;
    UINT64 total = 0;
    for (const Texture& texture : textures) {
        D3D12_HEAP_PROPERTIES heap{};
        heap.Type = D3D12_HEAP_TYPE_DEFAULT;
        D3D12_RESOURCE_DESC desc{};
        desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        desc.Width = texture.width;
        desc.Height = texture.height;
        desc.DepthOrArraySize = 1;
        desc.MipLevels = static_cast<UINT16>(texture.levels);
        desc.Format = kTextureFormat;
        desc.SampleDesc = {1, 0};
        ID3D12Resource* resource = nullptr;
        HRESULT hr = device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
                                                     D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                                     IID_PPV_ARGS(&resource));
        if (FAILED(hr)) {
            *step = "texture";
            return hr;
        }
        textures_.push_back(resource);
        const size_t base = layouts.size();
        layouts.resize(base + texture.levels);
        rows.resize(base + texture.levels);
        rowBytes.resize(base + texture.levels);
        const UINT64 align = D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT;
        UINT64 bytes = 0;
        device->GetCopyableFootprints(&desc, 0, texture.levels, (total + align - 1) / align * align,
                                      &layouts[base], &rows[base], &rowBytes[base], &bytes);
        total = layouts[base].Offset + bytes;
    }
    D3D12_HEAP_PROPERTIES uploadHeap{};
    uploadHeap.Type = D3D12_HEAP_TYPE_UPLOAD;
    const D3D12_RESOURCE_DESC bufferDesc = BufferDesc(total);
    HRESULT hr = device->CreateCommittedResource(&uploadHeap, D3D12_HEAP_FLAG_NONE, &bufferDesc,
                                                 D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                                                 IID_PPV_ARGS(&upload_.buffer));
    if (FAILED(hr)) {
        *step = "texture upload buffer";
        return hr;
    }
    uint8_t* mapped = nullptr;
    const D3D12_RANGE none{0, 0};
    hr = upload_.buffer->Map(0, &none, reinterpret_cast<void**>(&mapped));
    if (FAILED(hr)) {
        *step = "texture upload map";
        return hr;
    }
    size_t at = 0;
    for (const Texture& texture : textures) {
        for (uint32_t level = 0; level < texture.levels; ++level, ++at) {
            const uint8_t* from = texture.texels.data() + LevelOffset(texture, level);
            const size_t rowSize = static_cast<size_t>(LevelSize(texture.width, level)) * 4;
            const D3D12_PLACED_SUBRESOURCE_FOOTPRINT& layout = layouts[at];
            for (uint32_t row = 0; row < LevelSize(texture.height, level); ++row) {
                std::memcpy(mapped + layout.Offset +
                                static_cast<size_t>(row) * layout.Footprint.RowPitch,
                            from + row * rowSize, rowSize);
            }
        }
    }
    upload_.buffer->Unmap(0, nullptr);

    D3D12_COMMAND_QUEUE_DESC queueDesc{};
    queueDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    hr = device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&upload_.queue));
    if (SUCCEEDED(hr)) {
        hr = device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,
                                            IID_PPV_ARGS(&upload_.allocator));
    }
    if (SUCCEEDED(hr)) {
        hr = device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, upload_.allocator,
                                       nullptr, IID_PPV_ARGS(&upload_.list));
    }
    if (SUCCEEDED(hr)) {
        hr = device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&upload_.fence));
    }
    if (SUCCEEDED(hr)) {
        upload_.event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        hr = upload_.event ? S_OK : HRESULT_FROM_WIN32(GetLastError());
    }
    if (FAILED(hr)) {
        *step = "texture copy";
        return hr;
    }
    at = 0;
    std::vector<D3D12_RESOURCE_BARRIER> barriers;
    for (size_t t = 0; t < textures.size(); ++t) {
        for (uint32_t level = 0; level < textures[t].levels; ++level, ++at) {
            D3D12_TEXTURE_COPY_LOCATION to{}, from{};
            to.pResource = textures_[t];
            to.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
            to.SubresourceIndex = level;
            from.pResource = upload_.buffer;
            from.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
            from.PlacedFootprint = layouts[at];
            upload_.list->CopyTextureRegion(&to, 0, 0, 0, &from, nullptr);
        }
        // Left as the pixel shader reads them, for good: no other queue ever writes them.
        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Transition.pResource = textures_[t];
        barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
        barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        barriers.push_back(barrier);
    }
    upload_.list->ResourceBarrier(static_cast<UINT>(barriers.size()), barriers.data());
    hr = upload_.list->Close();
    if (FAILED(hr)) {
        *step = "texture copy";
        return hr;
    }
    for (size_t t = 0; t < textures.size(); ++t) {
        D3D12_SHADER_RESOURCE_VIEW_DESC view{};
        view.Format = kTextureFormat;
        view.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        view.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        view.Texture2D.MipLevels = textures[t].levels;
        D3D12_CPU_DESCRIPTOR_HANDLE slot = srvHeap_->GetCPUDescriptorHandleForHeapStart();
        slot.ptr += static_cast<SIZE_T>(1 + t) * srvSize_;
        device->CreateShaderResourceView(textures_[t], &view, slot);
    }
    ID3D12CommandList* lists[] = {upload_.list};
    upload_.queue->ExecuteCommandLists(1, lists);
    if (FAILED(upload_.queue->Signal(upload_.fence, 1))) {
        // Sent, but with no way to know when it is done: the textures are not used, and
        // nothing the copy touches is released.
        EndUpload(false);
        textures_.clear();
    }
    return S_OK;
}

// After the copy: its queue, list and buffer released (`done`), or only let go of (the GPU
// may still be using them).
void Painter::EndUpload(bool done) {
    if (done) {
        Release(upload_.list);
        Release(upload_.allocator);
        Release(upload_.queue);
        Release(upload_.fence);
        Release(upload_.buffer);
        if (upload_.event) {
            CloseHandle(upload_.event);
        }
    }
    upload_ = Upload();
}

bool Painter::TexturesReady(uint32_t waitMs) {
    if (upload_.fence) {
        UINT64 done = upload_.fence->GetCompletedValue();
        if (done < 1 && waitMs > 0 &&
            SUCCEEDED(upload_.fence->SetEventOnCompletion(1, upload_.event))) {
            WaitForSingleObject(upload_.event, waitMs);
            done = upload_.fence->GetCompletedValue();
        }
        if (done >= 1) {  // also a lost device's, which reads all ones
            EndUpload(true);
            texturesReady_ = !textures_.empty();
        }
    }
    return texturesReady_;
}

void Painter::Draw(ID3D12GraphicsCommandList* list, const Shown& shown,
                   D3D12_CPU_DESCRIPTOR_HANDLE target, uint32_t width, uint32_t height,
                   ID3D12Resource* scene, const GameDepthInput* gameDepth,
                   bool sceneIsLightCamera) {
    if (!list || !pso_ || !srvHeap_ || shown.count <= 0 || !Depth(width, height)) {
        return;
    }
    const bool textured = TexturesReady(0);
    UpdateRuntime();
    const D3D12_CPU_DESCRIPTOR_HANDLE dsv = dsvHeap_->GetCPUDescriptorHandleForHeapStart();
    list->ClearDepthStencilView(dsv, D3D12_CLEAR_FLAG_DEPTH, 0.0f, 0, 0, nullptr);  // reverse-Z
    list->OMSetRenderTargets(1, &target, FALSE, &dsv);
    list->SetGraphicsRootSignature(root_);
    ID3D12DescriptorHeap* heaps[] = {srvHeap_};
    list->SetDescriptorHeaps(1, heaps);
    list->SetPipelineState(pso_);
    list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    list->IASetVertexBuffers(0, 1, &view_);
    const D3D12_GPU_DESCRIPTOR_HANDLE views = srvHeap_->GetGPUDescriptorHandleForHeapStart();
    const int textureCount = static_cast<int>(textures_.size());
    // The scene's image in the next view of the ring (the null view, slot 0, without it).
    D3D12_GPU_DESCRIPTOR_HANDLE sceneTable = views;
    bool lit = false;
    if (scene && device_ && width > 0 && height > 0) {
        D3D12_RESOURCE_DESC desc = scene->GetDesc();
        DXGI_FORMAT format = desc.Format;
        if (format == DXGI_FORMAT_R8G8B8A8_TYPELESS) format = DXGI_FORMAT_R8G8B8A8_UNORM;
        if (format == DXGI_FORMAT_B8G8R8A8_TYPELESS) format = DXGI_FORMAT_B8G8R8A8_UNORM;
        if (format == DXGI_FORMAT_R10G10B10A2_TYPELESS) format = DXGI_FORMAT_R10G10B10A2_UNORM;
        if (desc.Dimension == D3D12_RESOURCE_DIMENSION_TEXTURE2D) {
            const UINT index = sceneBase_ + (sceneNext_++ % kSceneViews);
            D3D12_SHADER_RESOURCE_VIEW_DESC view{};
            view.Format = format;
            view.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
            view.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
            view.Texture2D.MipLevels = 1;
            D3D12_CPU_DESCRIPTOR_HANDLE slot = srvHeap_->GetCPUDescriptorHandleForHeapStart();
            slot.ptr += static_cast<SIZE_T>(index) * srvSize_;
            device_->CreateShaderResourceView(scene, &view, slot);
            sceneTable.ptr += static_cast<UINT64>(index) * srvSize_;
            lit = true;
        }
    }
    list->SetGraphicsRootDescriptorTable(2, sceneTable);
    // The game's depth in the next view of its ring (its null view without it).
    D3D12_GPU_DESCRIPTOR_HANDLE depthTable = views;
    depthTable.ptr += static_cast<UINT64>(depthBase_) * srvSize_;
    gamedepth::Params depthParams = gamedepth::MakeParams(false);
    bool dropOccluders = false;
    bool softEdge = false;
    float fadeCm = gamedepth::kDefaultFadeCm;
    float moved[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    if (gameDepth && gameDepth->texture && device_ &&
        gameDepth->texture->GetDesc().Dimension == D3D12_RESOURCE_DIMENSION_TEXTURE2D) {
        const UINT index = depthBase_ + 1 + (depthNext_++ % kSceneViews);
        D3D12_SHADER_RESOURCE_VIEW_DESC view{};
        view.Format = kGameDepthView;
        view.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        view.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        view.Texture2D.MipLevels = 1;
        D3D12_CPU_DESCRIPTOR_HANDLE slot = srvHeap_->GetCPUDescriptorHandleForHeapStart();
        slot.ptr += static_cast<SIZE_T>(index) * srvSize_;
        device_->CreateShaderResourceView(gameDepth->texture, &view, slot);
        depthTable = views;
        depthTable.ptr += static_cast<UINT64>(index) * srvSize_;
        depthParams = gameDepth->params;
        dropOccluders = gameDepth->dropOccluders && depthParams.w < gamedepth::kOff;
        softEdge = gameDepth->softEdge;
        fadeCm = gameDepth->fadeCm > 0.01f ? gameDepth->fadeCm : gamedepth::kDefaultFadeCm;
        if (std::isfinite(gameDepth->movedX) && std::isfinite(gameDepth->movedY)) {
            moved[0] = gameDepth->movedX;
            moved[1] = gameDepth->movedY;
        }
    }
    list->SetGraphicsRoot32BitConstants(0, 4, moved, kMovedAt);
    list->SetGraphicsRootDescriptorTable(3, depthTable);
    const float depthValues[4] = {depthParams.x, depthParams.y, depthParams.z, depthParams.w};
    list->SetGraphicsRoot32BitConstants(0, 4, depthValues, kDepthAt);
    const int count = shown.count < kMostShown ? shown.count : kMostShown;
    const bool ownKunai = g_ownKunai.load(std::memory_order_relaxed);
    bool biasSet = false;  // the depth constants hold an instance's own bias, not the file's
    for (int i = 0; i < count; ++i) {
        const Instance& item = shown.item[i];
        if (item.shape < 0 || item.shape >= kShapes ||
            (dropOccluders && IsStandIn(item.shape))) {
            continue;
        }
        const int shape = KunaiShape(item.shape, ownKunai);
        Constants constants{};
        std::memcpy(constants.row, item.row, sizeof(constants.row));
        std::memcpy(constants.eye, item.eye, sizeof(constants.eye));
        std::memcpy(constants.light, item.light, sizeof(constants.light));
        std::memcpy(constants.tint, item.tint, sizeof(constants.tint));
        list->SetGraphicsRoot32BitConstants(0, kPaintAt, &constants, 0);
        // The light's colour and share, and the fist (render/GadgetShade.h).
        std::memcpy(constants.sun, item.sun, sizeof(constants.sun));
        std::memcpy(constants.fist, item.fist, sizeof(constants.fist));
        list->SetGraphicsRoot32BitConstants(0, 8, constants.sun, kSunAt);
        std::memcpy(constants.copy, item.copy, sizeof(constants.copy));
        list->SetGraphicsRoot32BitConstants(0, 4, constants.copy, kCopyAt);
        const int from = sceneIsLightCamera ? 2 : 0;
        const float spot[4] = {item.spot[from], item.spot[from + 1], softEdge ? 1.0f : 0.0f,
                               fadeCm};
        list->SetGraphicsRoot32BitConstants(0, 4, spot, kSpotAt);
        // Its own depth bias (Placed::depthBias: the dead samurai's few cm), else game_depth.txt's.
        const bool ownBias = item.depthBias >= 0.0f && depthParams.w < gamedepth::kOff;
        const float itemDepth[4] = {depthParams.x, depthParams.y, depthParams.z,
                                    ownBias ? item.depthBias : depthParams.w};
        if (ownBias || biasSet) {
            list->SetGraphicsRoot32BitConstants(0, 4, itemDepth, kDepthAt);
            biasSet = ownBias;
        }
        // A runtime shape (the dead samurai): its own buffer, its vertices' colours, then the meshes' again.
        if (IsRuntimeShape(shape)) {
            Runtime& r = runtime_[shape];
            if (r.buffer && r.count > 0) {
                const bool ready = RuntimeTexturesReady(r);
                list->IASetVertexBuffers(0, 1, &r.view);
                for (const Part& part : r.parts) {
                    const bool own = ready && part.texture >= 0 && part.texture < static_cast<int>(r.textures.size()) &&
                                     part.texture < kMostRuntimeTextures;
                    const float paint[4] = {own ? (part.cutout ? 2.0f : 1.0f) : 0.0f, lit ? 1.0f : 0.0f,
                                            1.0f / static_cast<float>(width), 1.0f / static_cast<float>(height)};
                    list->SetGraphicsRoot32BitConstants(0, 4, paint, kPaintAt);
                    D3D12_GPU_DESCRIPTOR_HANDLE table = views;
                    table.ptr += static_cast<UINT64>(own ? runtimeBase_ + part.texture : 0) * srvSize_;
                    list->SetGraphicsRootDescriptorTable(1, table);
                    list->DrawInstanced(part.count, 1, part.first, 0);
                }
                list->IASetVertexBuffers(0, 1, &view_);
            }
            continue;
        }
        const Range drawn = partRanges_[shape];
        for (uint32_t p = drawn.first; p < drawn.first + drawn.count; ++p) {
            const Part& part = parts_[p];
            const bool own = textured && part.texture >= 0 && part.texture < textureCount;
            const float paint[4] = {own ? 1.0f : 0.0f, lit ? 1.0f : 0.0f,
                                    1.0f / static_cast<float>(width),
                                    1.0f / static_cast<float>(height)};
            list->SetGraphicsRoot32BitConstants(0, 4, paint, kPaintAt);
            D3D12_GPU_DESCRIPTOR_HANDLE table = views;
            table.ptr += static_cast<UINT64>(own ? 1 + part.texture : 0) * srvSize_;
            list->SetGraphicsRootDescriptorTable(1, table);
            list->DrawInstanced(part.count, 1, part.first, 0);
        }
    }
    list->OMSetRenderTargets(1, &target, FALSE, nullptr);
}

// The runtime textures' copy: done (its queue, list and buffer released) or not yet.
bool Painter::RuntimeTexturesReady(Runtime& r) {
    if (r.upload.fence) {
        if (r.upload.fence->GetCompletedValue() >= 1) {  // also a lost device's, which reads all ones
            Release(r.upload.list);
            Release(r.upload.allocator);
            Release(r.upload.queue);
            Release(r.upload.fence);
            Release(r.upload.buffer);
            if (r.upload.event) CloseHandle(r.upload.event);
            r.upload = Upload();
            r.texturesReady = !r.textures.empty();
            if (headset_) {
                for (int s = 0; s < kShapes; ++s) {
                    if (&runtime_[s] == &r) {
                        g_runtimeTexturesOnGpu[s].store(static_cast<uint32_t>(r.textures.size()), std::memory_order_relaxed);
                    }
                }
            }
        }
    }
    return r.texturesReady;
}

void Painter::UpdateRuntime() {
    if (!device_) return;
    for (int s = 0; s < kShapes; ++s) {
        if (!IsRuntimeShape(s)) continue;
        std::shared_ptr<const RuntimeModel> model;
        uint32_t version = 0;
        {
            std::lock_guard lock(g_runtimeMutex);
            version = g_runtime[s].version;
            if (version != runtime_[s].version) model = g_runtime[s].model;
        }
        if (version == runtime_[s].version) continue;
        // A new set: the old buffer and textures kept until Stop (an image in flight may read them); a
        // copy still going is let go of (its queue may still be running it).
        Runtime& r = runtime_[s];
        if (r.buffer) retired_.push_back(r.buffer);
        for (ID3D12Resource* t : r.textures) retired_.push_back(t);
        if (r.upload.fence) {
            if (r.upload.fence->GetCompletedValue() >= 1) {
                Release(r.upload.list);
                Release(r.upload.allocator);
                Release(r.upload.queue);
                Release(r.upload.fence);
                Release(r.upload.buffer);
                if (r.upload.event) CloseHandle(r.upload.event);
            }
        }
        r = Runtime{};
        r.version = version;  // also on a failure below: not tried again every image
        if (headset_) {
            g_runtimeOnGpu[s].store(0, std::memory_order_relaxed);
            g_runtimeTexturesOnGpu[s].store(0, std::memory_order_relaxed);
        }
        if (!model || model->vertices.empty()) continue;
        const UINT64 bytes = model->vertices.size() * sizeof(Vertex);
        D3D12_HEAP_PROPERTIES heap{};
        heap.Type = D3D12_HEAP_TYPE_UPLOAD;
        const D3D12_RESOURCE_DESC desc = BufferDesc(bytes);
        ID3D12Resource* buffer = nullptr;
        void* mapped = nullptr;
        const D3D12_RANGE none{0, 0};
        if (FAILED(device_->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_GENERIC_READ,
                                                    nullptr, IID_PPV_ARGS(&buffer))) ||
            FAILED(buffer->Map(0, &none, &mapped))) {
            Release(buffer);
            continue;
        }
        std::memcpy(mapped, model->vertices.data(), static_cast<size_t>(bytes));
        buffer->Unmap(0, nullptr);
        r.buffer = buffer;
        r.view.BufferLocation = buffer->GetGPUVirtualAddress();
        r.view.SizeInBytes = static_cast<UINT>(bytes);
        r.view.StrideInBytes = sizeof(Vertex);
        r.count = static_cast<uint32_t>(model->vertices.size());
        r.parts = model->parts;
        if (headset_) g_runtimeOnGpu[s].store(r.count, std::memory_order_relaxed);
        UploadRuntimeTextures(*model, &r);
    }
}

// The runtime shape's textures (block-compressed, their whole chains) into memory the GPU reads fast, by
// a copy on a queue of their own, not waited for; their views in the heap's runtime slots. Anything that
// fails leaves the shape untextured (its vertices' colours).
void Painter::UploadRuntimeTextures(const RuntimeModel& model, Runtime* r) {
    const size_t count = std::min<size_t>(model.textures.size(), kMostRuntimeTextures);
    if (count == 0) return;
    std::vector<D3D12_PLACED_SUBRESOURCE_FOOTPRINT> layouts;
    std::vector<UINT> rows;
    std::vector<UINT64> rowBytes;
    std::vector<ID3D12Resource*> made;
    UINT64 total = 0;
    const auto fail = [&]() {
        for (ID3D12Resource*& t : made) Release(t);
        Release(r->upload.list);
        Release(r->upload.allocator);
        Release(r->upload.queue);
        Release(r->upload.fence);
        Release(r->upload.buffer);
        if (r->upload.event) CloseHandle(r->upload.event);
        r->upload = Upload();
    };
    for (size_t t = 0; t < count; ++t) {
        const RuntimeTexture& tex = model.textures[t];
        D3D12_HEAP_PROPERTIES heap{};
        heap.Type = D3D12_HEAP_TYPE_DEFAULT;
        D3D12_RESOURCE_DESC desc{};
        desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        desc.Width = tex.width;
        desc.Height = tex.height;
        desc.DepthOrArraySize = 1;
        desc.MipLevels = static_cast<UINT16>(tex.levels);
        desc.Format = static_cast<DXGI_FORMAT>(tex.dxgi);
        desc.SampleDesc = {1, 0};
        ID3D12Resource* resource = nullptr;
        if (tex.levels == 0 || FAILED(device_->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
                                                                       D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                                                       IID_PPV_ARGS(&resource)))) {
            fail();
            return;
        }
        made.push_back(resource);
        const size_t base = layouts.size();
        layouts.resize(base + tex.levels);
        rows.resize(base + tex.levels);
        rowBytes.resize(base + tex.levels);
        const UINT64 align = D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT;
        UINT64 bytes = 0;
        device_->GetCopyableFootprints(&desc, 0, tex.levels, (total + align - 1) / align * align, &layouts[base],
                                       &rows[base], &rowBytes[base], &bytes);
        total = layouts[base].Offset + bytes;
    }
    D3D12_HEAP_PROPERTIES uploadHeap{};
    uploadHeap.Type = D3D12_HEAP_TYPE_UPLOAD;
    const D3D12_RESOURCE_DESC bufferDesc = BufferDesc(total);
    uint8_t* mapped = nullptr;
    const D3D12_RANGE none{0, 0};
    if (FAILED(device_->CreateCommittedResource(&uploadHeap, D3D12_HEAP_FLAG_NONE, &bufferDesc,
                                                D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                                                IID_PPV_ARGS(&r->upload.buffer))) ||
        FAILED(r->upload.buffer->Map(0, &none, reinterpret_cast<void**>(&mapped)))) {
        fail();
        return;
    }
    // Each level's rows of blocks, from the texture's bytes (one level after another) to its footprint.
    size_t at = 0;
    for (size_t t = 0; t < count; ++t) {
        const RuntimeTexture& tex = model.textures[t];
        size_t from = 0;
        for (uint32_t level = 0; level < tex.levels; ++level, ++at) {
            const uint32_t lw = std::max(1u, tex.width >> level), lh = std::max(1u, tex.height >> level);
            const size_t rowSize = static_cast<size_t>((lw + 3) / 4) * tex.blockBytes;
            const uint32_t blockRows = (lh + 3) / 4;
            const D3D12_PLACED_SUBRESOURCE_FOOTPRINT& layout = layouts[at];
            for (uint32_t row = 0; row < blockRows && row < rows[at]; ++row) {
                if (from + rowSize > tex.data.size()) break;
                std::memcpy(mapped + layout.Offset + static_cast<size_t>(row) * layout.Footprint.RowPitch,
                            tex.data.data() + from, std::min<size_t>(rowSize, static_cast<size_t>(rowBytes[at])));
                from += rowSize;
            }
        }
    }
    r->upload.buffer->Unmap(0, nullptr);
    D3D12_COMMAND_QUEUE_DESC queueDesc{};
    queueDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    if (FAILED(device_->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&r->upload.queue))) ||
        FAILED(device_->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&r->upload.allocator))) ||
        FAILED(device_->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, r->upload.allocator, nullptr,
                                          IID_PPV_ARGS(&r->upload.list))) ||
        FAILED(device_->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&r->upload.fence)))) {
        fail();
        return;
    }
    at = 0;
    std::vector<D3D12_RESOURCE_BARRIER> barriers;
    for (size_t t = 0; t < count; ++t) {
        for (uint32_t level = 0; level < model.textures[t].levels; ++level, ++at) {
            D3D12_TEXTURE_COPY_LOCATION to{}, from{};
            to.pResource = made[t];
            to.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
            to.SubresourceIndex = level;
            from.pResource = r->upload.buffer;
            from.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
            from.PlacedFootprint = layouts[at];
            r->upload.list->CopyTextureRegion(&to, 0, 0, 0, &from, nullptr);
        }
        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Transition.pResource = made[t];
        barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
        barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        barriers.push_back(barrier);
    }
    r->upload.list->ResourceBarrier(static_cast<UINT>(barriers.size()), barriers.data());
    if (FAILED(r->upload.list->Close())) {
        fail();
        return;
    }
    for (size_t t = 0; t < count; ++t) {
        D3D12_SHADER_RESOURCE_VIEW_DESC view{};
        view.Format = static_cast<DXGI_FORMAT>(model.textures[t].dxgi);
        view.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        view.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        view.Texture2D.MipLevels = model.textures[t].levels;
        D3D12_CPU_DESCRIPTOR_HANDLE slot = srvHeap_->GetCPUDescriptorHandleForHeapStart();
        slot.ptr += static_cast<SIZE_T>(runtimeBase_ + t) * srvSize_;
        device_->CreateShaderResourceView(made[t], &view, slot);
    }
    ID3D12CommandList* lists[] = {r->upload.list};
    r->upload.queue->ExecuteCommandLists(1, lists);
    if (FAILED(r->upload.queue->Signal(r->upload.fence, 1))) {
        // Sent, with no way to know when it is done: never sampled; nothing it touches is released.
        made.clear();
        r->upload = Upload();
        return;
    }
    r->textures = made;
}

void Painter::Stop() {
    // A copy still going (Stop right after Initialize) is waited for; one that never ends
    // leaves what it touches alone.
    if (upload_.fence) {
        TexturesReady(2000);
        if (upload_.fence) {
            EndUpload(false);
            textures_.clear();  // let go of, not released
        }
    }
    for (ID3D12Resource*& texture : textures_) {
        texture->Release();
    }
    textures_.clear();
    texturesReady_ = false;
    Release(srvHeap_);
    srvSize_ = 0;
    Release(pso_);
    Release(root_);
    Release(vertices_);
    for (Runtime& r : runtime_) {
        Release(r.buffer);
        // A copy still going: waited for a moment; one that never ends leaves what it touches alone.
        if (r.upload.fence) {
            if (r.upload.fence->GetCompletedValue() < 1 && r.upload.event &&
                SUCCEEDED(r.upload.fence->SetEventOnCompletion(1, r.upload.event))) {
                WaitForSingleObject(r.upload.event, 2000);
            }
            if (r.upload.fence->GetCompletedValue() >= 1) {
                RuntimeTexturesReady(r);
            } else {
                r.textures.clear();  // let go of, not released
            }
        }
        for (ID3D12Resource*& t : r.textures) Release(t);
        r = Runtime{};
    }
    for (ID3D12Resource*& b : retired_) Release(b);
    retired_.clear();
    if (headset_) {
        for (auto& g : g_runtimeOnGpu) g.store(0, std::memory_order_relaxed);
        for (auto& g : g_runtimeTexturesOnGpu) g.store(0, std::memory_order_relaxed);
    }
    Release(depth_);
    Release(dsvHeap_);
    depthWidth_ = depthHeight_ = 0;
    device_ = nullptr;
    view_ = {};
    parts_.clear();
    for (int s = 0; s < kShapes; ++s) {
        ranges_[s] = Range();
        partRanges_[s] = Range();
    }
}

void UseOwnKunai(bool own) { g_ownKunai.store(own, std::memory_order_relaxed); }
bool OwnKunai() { return g_ownKunai.load(std::memory_order_relaxed); }

bool SetRuntimeModel(int shape, RuntimeModel model) {
    if (shape < 0 || shape >= kShapes || !IsRuntimeShape(shape) || model.vertices.size() > kMostRuntimeVertices ||
        model.vertices.size() % 3 != 0 || model.textures.size() > static_cast<size_t>(kMostRuntimeTextures)) {
        return false;
    }
    for (const Part& p : model.parts) {
        if (p.count % 3 != 0 || p.first > model.vertices.size() || p.count > model.vertices.size() - p.first ||
            p.texture >= static_cast<int>(model.textures.size())) {
            return false;
        }
    }
    for (const RuntimeTexture& t : model.textures) {
        uint64_t bytes = 0;
        for (uint32_t l = 0; l < t.levels; ++l) {
            bytes += static_cast<uint64_t>((std::max(1u, t.width >> l) + 3) / 4) * ((std::max(1u, t.height >> l) + 3) / 4) *
                     t.blockBytes;
        }
        if (t.width == 0 || t.height == 0 || t.levels == 0 || t.levels > 16 || (t.blockBytes != 8 && t.blockBytes != 16) ||
            bytes > t.data.size()) {
            return false;
        }
    }
    auto copy = model.vertices.empty() ? nullptr : std::make_shared<const RuntimeModel>(std::move(model));
    std::lock_guard lock(g_runtimeMutex);
    g_runtime[shape].model = std::move(copy);
    ++g_runtime[shape].version;
    return true;
}

bool SetRuntimeShape(int shape, const std::vector<Vertex>& vertices) {
    RuntimeModel model;
    model.vertices = vertices;
    if (!vertices.empty()) {
        Part all;
        all.first = 0;
        all.count = static_cast<uint32_t>(vertices.size());
        model.parts.push_back(all);
    }
    return SetRuntimeModel(shape, std::move(model));
}

uint32_t RuntimeTexturesOnGpu(int shape) {
    return shape >= 0 && shape < kShapes ? g_runtimeTexturesOnGpu[shape].load(std::memory_order_relaxed) : 0;
}

uint32_t RuntimeShapeOnGpu(int shape) {
    return shape >= 0 && shape < kShapes ? g_runtimeOnGpu[shape].load(std::memory_order_relaxed) : 0;
}

Painter& Headset() {
    static Painter* painter = [] {
        Painter* p = new Painter;  // never destroyed: not from DllMain
        p->MarkHeadset();
        return p;
    }();
    return *painter;
}

bool Initialize(ID3D12Device* device, DXGI_FORMAT format, Error* error, const wchar_t* directory,
                int* fromGame) {
    return Headset().Initialize(device, format, error, directory, fromGame);
}

bool Ready() { return Headset().Ready(); }

void Draw(ID3D12GraphicsCommandList* list, const Shown& shown, D3D12_CPU_DESCRIPTOR_HANDLE target,
          uint32_t width, uint32_t height, ID3D12Resource* scene,
          const GameDepthInput* gameDepth, bool sceneIsLightCamera) {
    Headset().Draw(list, shown, target, width, height, scene, gameDepth, sceneIsLightCamera);
}

void Stop() { Headset().Stop(); }

}  // namespace tsv::gadgetmesh
