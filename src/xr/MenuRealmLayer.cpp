#include "xr/MenuRealmLayer.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

#include "common/Log.h"
#include "render/ShaderSet.h"

namespace tsv::xr::menurealmlayer {
namespace {

ID3D12Device* g_device = nullptr;
ID3D12CommandQueue* g_queue = nullptr;
XrSession g_session = XR_NULL_HANDLE;
DXGI_FORMAT g_format = DXGI_FORMAT_UNKNOWN;
uint32_t g_width = 0, g_height = 0;

ID3D12RootSignature* g_root = nullptr;
ID3D12PipelineState* g_pso = nullptr;

bool g_made = false;
bool g_failed = false;  // the swapchains could not be made: not tried again this session
XrSwapchain g_swapchain[2] = {XR_NULL_HANDLE, XR_NULL_HANDLE};
std::vector<XrSwapchainImageD3D12KHR> g_images[2];
ID3D12DescriptorHeap* g_rtvHeap = nullptr;
UINT g_rtvStep = 0;
ID3D12CommandAllocator* g_allocator = nullptr;
ID3D12GraphicsCommandList* g_list = nullptr;
ID3D12Fence* g_fence = nullptr;
HANDLE g_event = nullptr;
uint64_t g_fenceValue = 0;

// --- The 3D lobby (render/MenuLobby.h, shaders/menu_lobby.hlsl) ---
constexpr DXGI_FORMAT kDepthFormat = DXGI_FORMAT_D32_FLOAT;
menulobby::Settings g_lobby;
ID3D12RootSignature* g_lobbyRoot = nullptr;
ID3D12PipelineState* g_lobbyBack = nullptr;   // the realm's backdrop, into the lobby's targets
ID3D12PipelineState* g_lobbySolid = nullptr;  // the lit meshes (depth written)
ID3D12PipelineState* g_lobbyGlow = nullptr;   // the pillar and the embers (added, depth tested)
UINT g_samples = 1;
ID3D12Resource* g_vertices = nullptr;
D3D12_VERTEX_BUFFER_VIEW g_vertexView{};
menulobby::Range g_parts[menulobby::kParts];
uint32_t g_flakes = 0, g_embers = 0;
std::string g_meshLine;
bool g_resolvable = true;    // the swapchains take a resolve (TRANSFER_DST)
bool g_lobbyBroken = false;  // its targets could not be made: flat for the session
ID3D12Resource* g_colourMs = nullptr;
ID3D12Resource* g_depth = nullptr;
ID3D12DescriptorHeap* g_msRtvHeap = nullptr;
ID3D12DescriptorHeap* g_dsvHeap = nullptr;
bool g_targets = false;
// The GPU time, measured once (240 frames in): both eyes, and the left eye's backdrop and 3D.
ID3D12QueryHeap* g_queries = nullptr;
ID3D12Resource* g_readback = nullptr;
int g_timing = 0;  // 0 waiting, 1 written (read at the next draw), 2 done
uint64_t g_drawn = 0;
// The 10 s line.
uint64_t g_periodStart = 0;
uint32_t g_periodFrames = 0, g_periodPanel = 0, g_periodHits = 0;
bool g_firstLobby = true;

bool LobbyOn() { return g_lobby.on && g_lobbySolid && g_targets && !g_lobbyBroken; }

void ReleaseTargets() {
    if (g_colourMs) g_colourMs->Release(), g_colourMs = nullptr;
    if (g_depth) g_depth->Release(), g_depth = nullptr;
    if (g_msRtvHeap) g_msRtvHeap->Release(), g_msRtvHeap = nullptr;
    if (g_dsvHeap) g_dsvHeap->Release(), g_dsvHeap = nullptr;
    if (g_queries) g_queries->Release(), g_queries = nullptr;
    if (g_readback) g_readback->Release(), g_readback = nullptr;
    g_targets = false;
    g_timing = 0;
    g_drawn = 0;
}

void ReleaseChains() {
    if (g_fence && g_fenceValue && g_fence->GetCompletedValue() < g_fenceValue && g_event &&
        SUCCEEDED(g_fence->SetEventOnCompletion(g_fenceValue, g_event))) {
        WaitForSingleObject(g_event, 1000);
    }
    for (int eye = 0; eye < 2; ++eye) {
        if (g_swapchain[eye] != XR_NULL_HANDLE) xrDestroySwapchain(g_swapchain[eye]);
        g_swapchain[eye] = XR_NULL_HANDLE;
        g_images[eye].clear();
    }
    ReleaseTargets();
    if (g_rtvHeap) g_rtvHeap->Release(), g_rtvHeap = nullptr;
    if (g_list) g_list->Release(), g_list = nullptr;
    if (g_allocator) g_allocator->Release(), g_allocator = nullptr;
    if (g_fence) g_fence->Release(), g_fence = nullptr;
    if (g_event) CloseHandle(g_event), g_event = nullptr;
    g_fenceValue = 0;
    g_made = false;
}

// The lobby's depth (and, with MSAA, its colour) at the layer's size, and the timing queries.
// False: the lobby is not drawn this session (the realm flat).
bool MakeTargets() {
    if (g_targets) return true;
    if (!g_lobbySolid || g_lobbyBroken) return false;
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    desc.Width = g_width;
    desc.Height = g_height;
    desc.DepthOrArraySize = 1;
    desc.MipLevels = 1;
    desc.SampleDesc = {g_samples, 0};
    desc.Format = kDepthFormat;
    desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
    D3D12_CLEAR_VALUE clear{};
    clear.Format = kDepthFormat;
    clear.DepthStencil.Depth = 1.0f;
    HRESULT hr = g_device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_DEPTH_WRITE,
                                                   &clear, IID_PPV_ARGS(&g_depth));
    D3D12_DESCRIPTOR_HEAP_DESC dsv{D3D12_DESCRIPTOR_HEAP_TYPE_DSV, 1};
    if (SUCCEEDED(hr)) hr = g_device->CreateDescriptorHeap(&dsv, IID_PPV_ARGS(&g_dsvHeap));
    if (SUCCEEDED(hr)) g_device->CreateDepthStencilView(g_depth, nullptr, g_dsvHeap->GetCPUDescriptorHandleForHeapStart());
    if (SUCCEEDED(hr) && g_samples > 1) {
        desc.Format = g_format;
        desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
        D3D12_CLEAR_VALUE colour{};
        colour.Format = g_format;
        hr = g_device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_RENDER_TARGET,
                                               &colour, IID_PPV_ARGS(&g_colourMs));
        D3D12_DESCRIPTOR_HEAP_DESC rtv{D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 1};
        if (SUCCEEDED(hr)) hr = g_device->CreateDescriptorHeap(&rtv, IID_PPV_ARGS(&g_msRtvHeap));
        if (SUCCEEDED(hr)) {
            g_device->CreateRenderTargetView(g_colourMs, nullptr, g_msRtvHeap->GetCPUDescriptorHandleForHeapStart());
        }
    }
    if (FAILED(hr)) {
        Log("menu lobby: its targets failed (0x%08X, %ux%u, MSAA %ux): the realm flat this session",
            static_cast<unsigned>(hr), g_width, g_height, g_samples);
        ReleaseTargets();
        g_lobbyBroken = true;
        return false;
    }
    // The timing: four timestamps and their readback (not needed to draw: a failure only logs).
    D3D12_QUERY_HEAP_DESC queries{};
    queries.Type = D3D12_QUERY_HEAP_TYPE_TIMESTAMP;
    queries.Count = 4;
    D3D12_HEAP_PROPERTIES readHeap{};
    readHeap.Type = D3D12_HEAP_TYPE_READBACK;
    D3D12_RESOURCE_DESC buffer{};
    buffer.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    buffer.Width = 4 * sizeof(uint64_t);
    buffer.Height = 1;
    buffer.DepthOrArraySize = 1;
    buffer.MipLevels = 1;
    buffer.SampleDesc = {1, 0};
    buffer.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    if (FAILED(g_device->CreateQueryHeap(&queries, IID_PPV_ARGS(&g_queries))) ||
        FAILED(g_device->CreateCommittedResource(&readHeap, D3D12_HEAP_FLAG_NONE, &buffer, D3D12_RESOURCE_STATE_COPY_DEST,
                                                 nullptr, IID_PPV_ARGS(&g_readback)))) {
        Log("menu lobby: no timestamps (the GPU time is not measured)");
        if (g_queries) g_queries->Release(), g_queries = nullptr;
        if (g_readback) g_readback->Release(), g_readback = nullptr;
    }
    g_targets = true;
    return true;
}

bool MakeChains() {
    if (g_made) return true;
    if (g_failed || !g_device || !g_queue || g_session == XR_NULL_HANDLE || !g_width || !g_height) return false;
    g_failed = true;  // until it is all made
    XrSwapchainCreateInfo info{XR_TYPE_SWAPCHAIN_CREATE_INFO};
    info.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT;
    // The lobby's MSAA image is resolved into them.
    const bool resolve = g_lobby.on && g_lobbySolid && g_samples > 1;
    if (resolve) info.usageFlags |= XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT;
    info.format = static_cast<int64_t>(g_format);
    info.sampleCount = 1;
    info.width = g_width;
    info.height = g_height;
    info.faceCount = 1;
    info.arraySize = 1;
    info.mipCount = 1;
    g_resolvable = resolve;
    uint32_t total = 0;
    for (int eye = 0; eye < 2; ++eye) {
        XrResult result = xrCreateSwapchain(g_session, &info, &g_swapchain[eye]);
        if (XR_FAILED(result) && resolve && eye == 0) {
            // A runtime that refuses the resolve: the plain swapchain, and the realm flat.
            Log("menu lobby: the runtime refused a swapchain for the resolve (%d): the realm flat this session",
                static_cast<int>(result));
            info.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT;
            g_resolvable = false;
            g_lobbyBroken = true;
            result = xrCreateSwapchain(g_session, &info, &g_swapchain[eye]);
        }
        if (XR_FAILED(result)) g_swapchain[eye] = XR_NULL_HANDLE;
        uint32_t count = 0;
        if (XR_SUCCEEDED(result)) result = xrEnumerateSwapchainImages(g_swapchain[eye], 0, &count, nullptr);
        if (XR_SUCCEEDED(result) && count) {
            g_images[eye].assign(count, {XR_TYPE_SWAPCHAIN_IMAGE_D3D12_KHR});
            result = xrEnumerateSwapchainImages(g_swapchain[eye], count, &count,
                                                reinterpret_cast<XrSwapchainImageBaseHeader*>(g_images[eye].data()));
        }
        if (XR_FAILED(result) || !count) {
            Log("menu realm: the swapchains failed (%d): the black instead", static_cast<int>(result));
            ReleaseChains();
            return false;
        }
        total += count;
    }
    D3D12_DESCRIPTOR_HEAP_DESC heap{};
    heap.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    heap.NumDescriptors = total;
    HRESULT hr = g_device->CreateDescriptorHeap(&heap, IID_PPV_ARGS(&g_rtvHeap));
    if (SUCCEEDED(hr)) {
        hr = g_device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&g_allocator));
    }
    if (SUCCEEDED(hr)) {
        hr = g_device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, g_allocator, nullptr,
                                         IID_PPV_ARGS(&g_list));
    }
    if (SUCCEEDED(hr)) hr = g_list->Close();
    if (SUCCEEDED(hr)) hr = g_device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&g_fence));
    if (SUCCEEDED(hr)) {
        g_event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (!g_event) hr = E_FAIL;
    }
    if (FAILED(hr)) {
        Log("menu realm: its resources failed (0x%08X): the black instead", static_cast<unsigned>(hr));
        ReleaseChains();
        return false;
    }
    g_rtvStep = g_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    D3D12_CPU_DESCRIPTOR_HANDLE at = g_rtvHeap->GetCPUDescriptorHandleForHeapStart();
    D3D12_RENDER_TARGET_VIEW_DESC desc{};
    desc.Format = g_format;
    desc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;
    for (int eye = 0; eye < 2; ++eye) {
        for (const XrSwapchainImageD3D12KHR& image : g_images[eye]) {
            g_device->CreateRenderTargetView(image.texture, &desc, at);
            at.ptr += g_rtvStep;
        }
    }
    g_made = true;
    g_failed = false;
    Log("menu realm: layer ready (%ux%u an eye, %u images)", g_width, g_height, total);
    if (g_lobby.on && g_lobbySolid && !g_lobbyBroken) MakeTargets();
    return true;
}

D3D12_RESOURCE_BARRIER Transition(ID3D12Resource* resource, D3D12_RESOURCE_STATES from, D3D12_RESOURCE_STATES to) {
    D3D12_RESOURCE_BARRIER b{};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition.pResource = resource;
    b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    b.Transition.StateBefore = from;
    b.Transition.StateAfter = to;
    return b;
}

// The lobby's six draws for one eye (the targets and the backdrop already set).
void DrawLobby(const XrView& v, float floorY, const menurealm::Anchor& anchor, float time, float glow,
               const LobbyFrame& frame) {
    const float position[3] = {v.pose.position.x, v.pose.position.y, v.pose.position.z};
    const float orientation[4] = {v.pose.orientation.x, v.pose.orientation.y, v.pose.orientation.z,
                                  v.pose.orientation.w};
    menulobby::Constants k = menulobby::EyeConstants(position, orientation, std::tan(v.fov.angleLeft),
                                                     std::tan(v.fov.angleRight), std::tan(v.fov.angleUp),
                                                     std::tan(v.fov.angleDown), floorY, anchor, time, glow);
    if (frame.panel) menulobby::SetPanel(&k, frame.panelPosition, frame.panelOrientation, frame.panelSize);
    for (int i = 0; i < 3; ++i) {
        k.hit0[i] = frame.hit[0][i];
        k.hit1[i] = frame.hit[1][i];
    }
    k.hit0On = frame.hits > 0 ? 1.0f : 0.0f;
    k.hit1On = frame.hits > 1 ? 1.0f : 0.0f;
    g_list->SetGraphicsRootSignature(g_lobbyRoot);
    g_list->SetPipelineState(g_lobbySolid);
    g_list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    g_list->IASetVertexBuffers(0, 1, &g_vertexView);
    auto draw = [&](int part, uint32_t instances) {
        const menulobby::Range& r = g_parts[part];
        if (!r.count || !instances) return;
        g_list->SetGraphicsRoot32BitConstants(0, menulobby::kConstants, &k, 0);
        g_list->DrawInstanced(r.count, instances, r.first, 0);
    };
    draw(menulobby::kGround, 1);
    // The mask: far up in the sky, lit harder (the pillar is 65 m from it), little haze.
    k.light = 6.0f;
    k.fog = 1.0f / 400.0f;
    draw(menulobby::kMask, 1);
    k.light = 1.0f;
    k.fog = 1.0f / menurealm::kHorizon;
    if (frame.panel) {
        k.frame = 1.0f;
        draw(menulobby::kFrame, 1);
        k.frame = 0.0f;
    }
    k.flake = 1.0f;
    k.translucent = 1.0f;
    draw(menulobby::kFlake, g_flakes);
    k.flake = 0.0f;
    k.translucent = 0.0f;
    g_list->SetPipelineState(g_lobbyGlow);
    k.additive = 1.0f;
    k.bands = 1.0f;
    draw(menulobby::kPillar, 1);
    k.bands = 0.0f;
    k.ember = 1.0f;
    draw(menulobby::kEmber, g_embers);
}

}  // namespace

void Configure(const menulobby::Settings& settings) { g_lobby = settings; }

void Init(ID3D12Device* device, ID3D12CommandQueue* queue, XrSession session, DXGI_FORMAT format,
          uint32_t eyeWidth, uint32_t eyeHeight) {
    g_device = device;
    g_queue = queue;
    g_session = session;
    g_format = format;
    // A smooth image (haze, glow and flakes): 60% of the eye's size is plenty when flat; the
    // lobby's edges want 80% (with its MSAA).
    const uint32_t tenths = g_lobby.on ? 8 : 6;
    g_width = eyeWidth ? std::max<uint32_t>(512, eyeWidth * tenths / 10) : 0;
    g_height = eyeHeight ? std::max<uint32_t>(512, eyeHeight * tenths / 10) : 0;
}

bool MakePipeline() {
    if (g_pso) return true;
    if (!g_device || g_format == DXGI_FORMAT_UNKNOWN) return false;
    D3D12_ROOT_PARAMETER parameter{};
    parameter.ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    parameter.Constants.ShaderRegister = 0;
    parameter.Constants.Num32BitValues = menurealm::kConstants;
    parameter.ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    D3D12_ROOT_SIGNATURE_DESC rootDesc{};
    rootDesc.NumParameters = 1;
    rootDesc.pParameters = &parameter;
    ID3DBlob* signature = nullptr;
    HRESULT hr = D3D12SerializeRootSignature(&rootDesc, D3D_ROOT_SIGNATURE_VERSION_1, &signature, nullptr);
    if (SUCCEEDED(hr)) {
        hr = g_device->CreateRootSignature(0, signature->GetBufferPointer(), signature->GetBufferSize(),
                                           IID_PPV_ARGS(&g_root));
        signature->Release();
    }
    const char* step = "root signature";
    if (SUCCEEDED(hr)) {
        D3D12_GRAPHICS_PIPELINE_STATE_DESC pso{};
        pso.pRootSignature = g_root;
        D3D12_RENDER_TARGET_BLEND_DESC& blend = pso.BlendState.RenderTarget[0];
        blend.BlendEnable = FALSE;
        blend.LogicOp = D3D12_LOGIC_OP_NOOP;
        blend.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
        pso.SampleMask = UINT_MAX;
        pso.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
        pso.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
        pso.RasterizerState.DepthClipEnable = TRUE;
        pso.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        pso.NumRenderTargets = 1;
        pso.RTVFormats[0] = g_format;
        pso.SampleDesc = {1, 0};
        step = "pipeline";
        hr = shaders::CreatePipeline(g_device, pso, "menu_realm", &g_pso, nullptr, &step);
    }
    if (FAILED(hr)) {
        Log("menu realm: the pipeline is NOT available, %s failed (0x%08X): the black stays", step,
            static_cast<unsigned>(hr));
        if (g_root) g_root->Release(), g_root = nullptr;
        return false;
    }
    Log("menu realm: the pipeline is ready");
    return true;
}

bool Ready() { return g_pso != nullptr; }

bool LobbyWanted() { return g_lobby.on; }

bool MakeLobbyPipeline() {
    if (g_lobbySolid) return true;
    if (!g_lobby.on) {
        Log("menu lobby: flat (main_menu.txt: lobby flat): the realm as before");
        return false;
    }
    if (!g_device || g_format == DXGI_FORMAT_UNKNOWN) return false;
    // The MSAA the words ask for, or the most below it the colour and the depth both take (and
    // the colour resolves).
    g_samples = static_cast<UINT>(g_lobby.msaa);
    D3D12_FEATURE_DATA_FORMAT_SUPPORT support{g_format};
    const bool resolves = SUCCEEDED(g_device->CheckFeatureSupport(D3D12_FEATURE_FORMAT_SUPPORT, &support, sizeof(support))) &&
                          (support.Support1 & D3D12_FORMAT_SUPPORT1_MULTISAMPLE_RESOLVE);
    if (!resolves) g_samples = 1;
    while (g_samples > 1) {
        D3D12_FEATURE_DATA_MULTISAMPLE_QUALITY_LEVELS colour{g_format, g_samples};
        D3D12_FEATURE_DATA_MULTISAMPLE_QUALITY_LEVELS depth{kDepthFormat, g_samples};
        if (SUCCEEDED(g_device->CheckFeatureSupport(D3D12_FEATURE_MULTISAMPLE_QUALITY_LEVELS, &colour, sizeof(colour))) &&
            colour.NumQualityLevels > 0 &&
            SUCCEEDED(g_device->CheckFeatureSupport(D3D12_FEATURE_MULTISAMPLE_QUALITY_LEVELS, &depth, sizeof(depth))) &&
            depth.NumQualityLevels > 0) {
            break;
        }
        g_samples /= 2;
    }
    if (g_samples != static_cast<UINT>(g_lobby.msaa)) {
        Log("menu lobby: MSAA %dx is not offered for format %d: %ux", g_lobby.msaa, static_cast<int>(g_format), g_samples);
    }
    // One root signature for its three pipelines: its 60 constants (the backdrop reads its 24).
    D3D12_ROOT_PARAMETER parameter{};
    parameter.ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    parameter.Constants.ShaderRegister = 0;
    parameter.Constants.Num32BitValues = menulobby::kConstants;
    parameter.ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    D3D12_ROOT_SIGNATURE_DESC rootDesc{};
    rootDesc.NumParameters = 1;
    rootDesc.pParameters = &parameter;
    rootDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;
    ID3DBlob* signature = nullptr;
    HRESULT hr = D3D12SerializeRootSignature(&rootDesc, D3D_ROOT_SIGNATURE_VERSION_1, &signature, nullptr);
    if (SUCCEEDED(hr)) {
        hr = g_device->CreateRootSignature(0, signature->GetBufferPointer(), signature->GetBufferSize(),
                                           IID_PPV_ARGS(&g_lobbyRoot));
        signature->Release();
    }
    const char* step = "root signature";
    D3D12_GRAPHICS_PIPELINE_STATE_DESC pso{};
    pso.pRootSignature = g_lobbyRoot;
    D3D12_RENDER_TARGET_BLEND_DESC& blend = pso.BlendState.RenderTarget[0];
    blend.BlendEnable = FALSE;
    blend.LogicOp = D3D12_LOGIC_OP_NOOP;
    blend.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    pso.SampleMask = UINT_MAX;
    pso.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    pso.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    pso.RasterizerState.DepthClipEnable = TRUE;
    pso.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    pso.NumRenderTargets = 1;
    pso.RTVFormats[0] = g_format;
    pso.DSVFormat = kDepthFormat;
    pso.SampleDesc = {g_samples, 0};
    if (SUCCEEDED(hr)) {
        step = "backdrop pipeline";
        hr = shaders::CreatePipeline(g_device, pso, "menu_realm", &g_lobbyBack, nullptr, &step);
    }
    static const D3D12_INPUT_ELEMENT_DESC kLayout[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
        {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
        {"COLOR", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 24, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 36, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
    };
    pso.InputLayout = {kLayout, 4};
    pso.DepthStencilState.DepthEnable = TRUE;
    pso.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
    pso.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS;
    if (SUCCEEDED(hr)) {
        step = "solid pipeline";
        hr = shaders::CreatePipeline(g_device, pso, "menu_lobby", &g_lobbySolid, nullptr, &step);
    }
    pso.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
    blend.BlendEnable = TRUE;
    blend.SrcBlend = D3D12_BLEND_ONE;
    blend.DestBlend = D3D12_BLEND_ONE;
    blend.BlendOp = D3D12_BLEND_OP_ADD;
    blend.SrcBlendAlpha = D3D12_BLEND_ZERO;
    blend.DestBlendAlpha = D3D12_BLEND_ONE;
    blend.BlendOpAlpha = D3D12_BLEND_OP_ADD;
    if (SUCCEEDED(hr)) {
        step = "glow pipeline";
        hr = shaders::CreatePipeline(g_device, pso, "menu_lobby", &g_lobbyGlow, nullptr, &step);
    }
    // The meshes, into an upload buffer once (small, read by the GPU from there).
    const menulobby::Mesh mesh = menulobby::Build();
    if (SUCCEEDED(hr)) {
        step = "vertex buffer";
        D3D12_HEAP_PROPERTIES heap{};
        heap.Type = D3D12_HEAP_TYPE_UPLOAD;
        D3D12_RESOURCE_DESC desc{};
        desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        desc.Width = mesh.v.size() * sizeof(menulobby::Vertex);
        desc.Height = 1;
        desc.DepthOrArraySize = 1;
        desc.MipLevels = 1;
        desc.SampleDesc = {1, 0};
        desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        hr = g_device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_GENERIC_READ,
                                               nullptr, IID_PPV_ARGS(&g_vertices));
        void* mapped = nullptr;
        const D3D12_RANGE none{0, 0};
        if (SUCCEEDED(hr)) hr = g_vertices->Map(0, &none, &mapped);
        if (SUCCEEDED(hr)) {
            std::memcpy(mapped, mesh.v.data(), static_cast<size_t>(desc.Width));
            g_vertices->Unmap(0, nullptr);
            g_vertexView.BufferLocation = g_vertices->GetGPUVirtualAddress();
            g_vertexView.SizeInBytes = static_cast<UINT>(desc.Width);
            g_vertexView.StrideInBytes = sizeof(menulobby::Vertex);
        }
    }
    if (FAILED(hr)) {
        Log("menu lobby: NOT available, its %s failed (0x%08X): the realm flat", step, static_cast<unsigned>(hr));
        if (g_lobbyGlow) g_lobbyGlow->Release(), g_lobbyGlow = nullptr;
        if (g_lobbySolid) g_lobbySolid->Release(), g_lobbySolid = nullptr;
        if (g_lobbyBack) g_lobbyBack->Release(), g_lobbyBack = nullptr;
        if (g_lobbyRoot) g_lobbyRoot->Release(), g_lobbyRoot = nullptr;
        if (g_vertices) g_vertices->Release(), g_vertices = nullptr;
        return false;
    }
    for (int p = 0; p < menulobby::kParts; ++p) g_parts[p] = mesh.part[p];
    g_flakes = menulobby::Flakes(g_lobby.density);
    g_embers = menulobby::Embers(g_lobby.density);
    g_meshLine = menulobby::Describe(mesh, g_flakes, g_embers, static_cast<int>(g_samples), g_width, g_height);
    Log("menu lobby: ready (lobby 3d, density %.2f): %s", g_lobby.density, g_meshLine.c_str());
    return true;
}

bool Draw(const XrView views[2], XrSpace space, float floorY, const menurealm::Anchor& anchor, float time,
          float glow, const LobbyFrame& frame, XrCompositionLayerProjection* layer,
          XrCompositionLayerProjectionView projected[2]) {
    if (!g_pso || !views || !layer || !projected || !MakeChains()) return false;
    // The last frame's list has to be done before its allocator is reset (it was a frame ago).
    if (g_fence->GetCompletedValue() < g_fenceValue) {
        if (FAILED(g_fence->SetEventOnCompletion(g_fenceValue, g_event)) ||
            WaitForSingleObject(g_event, 100) != WAIT_OBJECT_0) {
            return false;
        }
    }
    const bool lobby = LobbyOn();
    // The GPU time, written last frame: read now (its list is done).
    if (g_timing == 1 && g_readback) {
        g_timing = 2;
        uint64_t* stamps = nullptr;
        const D3D12_RANGE all{0, 4 * sizeof(uint64_t)};
        uint64_t frequency = 0;
        if (SUCCEEDED(g_queue->GetTimestampFrequency(&frequency)) && frequency &&
            SUCCEEDED(g_readback->Map(0, &all, reinterpret_cast<void**>(&stamps)))) {
            const double ms = 1000.0 / static_cast<double>(frequency);
            Log("menu lobby: GPU time %.3f ms for both eyes (%s; the left eye: backdrop %.3f ms, the 3D and its resolve "
                "%.3f ms)",
                static_cast<double>(stamps[3] - stamps[0]) * ms, lobby ? g_meshLine.c_str() : "flat",
                static_cast<double>(stamps[1] - stamps[0]) * ms, static_cast<double>(stamps[2] - stamps[1]) * ms);
            const D3D12_RANGE nothing{0, 0};
            g_readback->Unmap(0, &nothing);
        }
    }
    uint32_t index[2] = {};
    for (int eye = 0; eye < 2; ++eye) {
        XrSwapchainImageAcquireInfo acquire{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
        XrSwapchainImageWaitInfo wait{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
        wait.timeout = XR_INFINITE_DURATION;
        if (XR_FAILED(xrAcquireSwapchainImage(g_swapchain[eye], &acquire, &index[eye])) ||
            XR_FAILED(xrWaitSwapchainImage(g_swapchain[eye], &wait))) {
            static int failures = 0;
            if (++failures <= 3) Log("menu realm: an eye's image could not be acquired: the black this frame");
            if (eye == 1) {  // the left one was acquired and waited: give it back
                XrSwapchainImageReleaseInfo release{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
                xrReleaseSwapchainImage(g_swapchain[0], &release);
            }
            return false;
        }
    }
    g_allocator->Reset();
    g_list->Reset(g_allocator, nullptr);
    // Timed once, 240 frames in (the first frames carry the pipelines' warm-up).
    const bool timed = g_queries && g_readback && g_timing == 0 && ++g_drawn >= 240;
    if (timed) g_list->EndQuery(g_queries, D3D12_QUERY_TYPE_TIMESTAMP, 0);
    D3D12_VIEWPORT viewport{0.0f, 0.0f, static_cast<float>(g_width), static_cast<float>(g_height), 0.0f, 1.0f};
    D3D12_RECT scissor{0, 0, static_cast<LONG>(g_width), static_cast<LONG>(g_height)};
    D3D12_CPU_DESCRIPTOR_HANDLE base = g_rtvHeap->GetCPUDescriptorHandleForHeapStart();
    for (int eye = 0; eye < 2; ++eye) {
        D3D12_CPU_DESCRIPTOR_HANDLE rtv = base;
        rtv.ptr += static_cast<SIZE_T>(g_rtvStep) *
                   ((eye == 1 ? g_images[0].size() : 0) + static_cast<SIZE_T>(index[eye]));
        const XrView& v = views[eye];
        const float position[3] = {v.pose.position.x, v.pose.position.y, v.pose.position.z};
        const float orientation[4] = {v.pose.orientation.x, v.pose.orientation.y, v.pose.orientation.z,
                                      v.pose.orientation.w};
        menurealm::Constants c =
            menurealm::Pack(position, orientation, std::tan(v.fov.angleLeft), std::tan(v.fov.angleRight),
                            std::tan(v.fov.angleUp), std::tan(v.fov.angleDown), floorY, anchor, time, glow);
        g_list->RSSetViewports(1, &viewport);
        g_list->RSSetScissorRects(1, &scissor);
        g_list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        if (!lobby) {
            g_list->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
            g_list->SetGraphicsRootSignature(g_root);
            g_list->SetPipelineState(g_pso);
            g_list->SetGraphicsRoot32BitConstants(0, menurealm::kConstants, &c, 0);
            g_list->DrawInstanced(3, 1, 0, 0);
            if (timed && eye == 0) {
                g_list->EndQuery(g_queries, D3D12_QUERY_TYPE_TIMESTAMP, 1);
                g_list->EndQuery(g_queries, D3D12_QUERY_TYPE_TIMESTAMP, 2);
            }
            continue;
        }
        // The lobby: the backdrop (ground lowered, its flat flakes left out), then the meshes,
        // into the MSAA image (or the eye's own) with the depth; then resolved into the eye's.
        c.lobby = 1.0f;
        const D3D12_CPU_DESCRIPTOR_HANDLE target = g_samples > 1 ? g_msRtvHeap->GetCPUDescriptorHandleForHeapStart() : rtv;
        const D3D12_CPU_DESCRIPTOR_HANDLE dsv = g_dsvHeap->GetCPUDescriptorHandleForHeapStart();
        g_list->OMSetRenderTargets(1, &target, FALSE, &dsv);
        g_list->ClearDepthStencilView(dsv, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, nullptr);
        g_list->SetGraphicsRootSignature(g_lobbyRoot);
        g_list->SetPipelineState(g_lobbyBack);
        g_list->SetGraphicsRoot32BitConstants(0, menurealm::kConstants, &c, 0);
        g_list->DrawInstanced(3, 1, 0, 0);
        if (timed && eye == 0) g_list->EndQuery(g_queries, D3D12_QUERY_TYPE_TIMESTAMP, 1);
        DrawLobby(v, floorY, anchor, time, glow, frame);
        if (g_samples > 1) {
            ID3D12Resource* image = g_images[eye][index[eye]].texture;
            D3D12_RESOURCE_BARRIER to[2] = {
                Transition(g_colourMs, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_RESOLVE_SOURCE),
                Transition(image, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_RESOLVE_DEST)};
            g_list->ResourceBarrier(2, to);
            g_list->ResolveSubresource(image, 0, g_colourMs, 0, g_format);
            D3D12_RESOURCE_BARRIER back[2] = {
                Transition(g_colourMs, D3D12_RESOURCE_STATE_RESOLVE_SOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET),
                Transition(image, D3D12_RESOURCE_STATE_RESOLVE_DEST, D3D12_RESOURCE_STATE_RENDER_TARGET)};
            g_list->ResourceBarrier(2, back);
        }
        if (timed && eye == 0) g_list->EndQuery(g_queries, D3D12_QUERY_TYPE_TIMESTAMP, 2);
    }
    if (timed) {
        g_list->EndQuery(g_queries, D3D12_QUERY_TYPE_TIMESTAMP, 3);
        g_list->ResolveQueryData(g_queries, D3D12_QUERY_TYPE_TIMESTAMP, 0, 4, g_readback, 0);
        g_timing = 1;
    }
    g_list->Close();
    ID3D12CommandList* lists[] = {g_list};
    g_queue->ExecuteCommandLists(1, lists);
    g_queue->Signal(g_fence, ++g_fenceValue);
    for (int eye = 0; eye < 2; ++eye) {
        XrSwapchainImageReleaseInfo release{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
        xrReleaseSwapchainImage(g_swapchain[eye], &release);
        projected[eye] = {XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW};
        projected[eye].pose = views[eye].pose;
        projected[eye].fov = views[eye].fov;
        projected[eye].subImage.swapchain = g_swapchain[eye];
        projected[eye].subImage.imageRect.offset = {0, 0};
        projected[eye].subImage.imageRect.extent = {static_cast<int32_t>(g_width), static_cast<int32_t>(g_height)};
        projected[eye].subImage.imageArrayIndex = 0;
    }
    *layer = {XR_TYPE_COMPOSITION_LAYER_PROJECTION};
    layer->space = space;
    layer->viewCount = 2;
    layer->views = projected;
    static bool first = true;
    if (first) {
        first = false;
        Log("menu realm: first image in the headset");
    }
    if (lobby && g_firstLobby) {
        g_firstLobby = false;
        Log("menu lobby: first 3D image (%s)", g_meshLine.c_str());
    }
    // The 10 s line.
    const uint64_t now = GetTickCount64();
    if (!g_periodStart) g_periodStart = now;
    ++g_periodFrames;
    g_periodPanel += frame.panel ? 1 : 0;
    g_periodHits += frame.hits > 0 ? 1 : 0;
    if (now - g_periodStart >= 10000) {
        Log("menu lobby: 10 s: %u frames, %s, the torii round the panel in %u, a laser's light on it in %u", g_periodFrames,
            lobby ? "3D" : (g_lobby.on ? "flat (the 3D not made)" : "flat (lobby flat)"), g_periodPanel, g_periodHits);
        g_periodStart = now;
        g_periodFrames = g_periodPanel = g_periodHits = 0;
    }
    return true;
}

void Destroy() {
    ReleaseChains();
    g_failed = false;
    g_lobbyBroken = false;
    g_firstLobby = true;
    g_periodStart = 0;
    g_session = XR_NULL_HANDLE;  // Init again with the next session; the pipeline is the device's
}

}  // namespace tsv::xr::menurealmlayer
