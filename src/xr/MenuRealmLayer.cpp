#include "xr/MenuRealmLayer.h"

#include <algorithm>
#include <cmath>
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
    if (g_rtvHeap) g_rtvHeap->Release(), g_rtvHeap = nullptr;
    if (g_list) g_list->Release(), g_list = nullptr;
    if (g_allocator) g_allocator->Release(), g_allocator = nullptr;
    if (g_fence) g_fence->Release(), g_fence = nullptr;
    if (g_event) CloseHandle(g_event), g_event = nullptr;
    g_fenceValue = 0;
    g_made = false;
}

bool MakeChains() {
    if (g_made) return true;
    if (g_failed || !g_device || !g_queue || g_session == XR_NULL_HANDLE || !g_width || !g_height) return false;
    g_failed = true;  // until it is all made
    XrSwapchainCreateInfo info{XR_TYPE_SWAPCHAIN_CREATE_INFO};
    info.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT;
    info.format = static_cast<int64_t>(g_format);
    info.sampleCount = 1;
    info.width = g_width;
    info.height = g_height;
    info.faceCount = 1;
    info.arraySize = 1;
    info.mipCount = 1;
    uint32_t total = 0;
    for (int eye = 0; eye < 2; ++eye) {
        XrResult result = xrCreateSwapchain(g_session, &info, &g_swapchain[eye]);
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
    return true;
}

}  // namespace

void Init(ID3D12Device* device, ID3D12CommandQueue* queue, XrSession session, DXGI_FORMAT format,
          uint32_t eyeWidth, uint32_t eyeHeight) {
    g_device = device;
    g_queue = queue;
    g_session = session;
    g_format = format;
    // A smooth image (haze, glow and flakes): 60% of the eye's size is plenty.
    g_width = eyeWidth ? std::max<uint32_t>(512, eyeWidth * 6 / 10) : 0;
    g_height = eyeHeight ? std::max<uint32_t>(512, eyeHeight * 6 / 10) : 0;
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

bool Draw(const XrView views[2], XrSpace space, float floorY, const menurealm::Anchor& anchor, float time,
          float glow, XrCompositionLayerProjection* layer, XrCompositionLayerProjectionView projected[2]) {
    if (!g_pso || !views || !layer || !projected || !MakeChains()) return false;
    // The last frame's list has to be done before its allocator is reset (it was a frame ago).
    if (g_fence->GetCompletedValue() < g_fenceValue) {
        if (FAILED(g_fence->SetEventOnCompletion(g_fenceValue, g_event)) ||
            WaitForSingleObject(g_event, 100) != WAIT_OBJECT_0) {
            return false;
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
        const menurealm::Constants c =
            menurealm::Pack(position, orientation, std::tan(v.fov.angleLeft), std::tan(v.fov.angleRight),
                            std::tan(v.fov.angleUp), std::tan(v.fov.angleDown), floorY, anchor, time, glow);
        g_list->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
        g_list->RSSetViewports(1, &viewport);
        g_list->RSSetScissorRects(1, &scissor);
        g_list->SetGraphicsRootSignature(g_root);
        g_list->SetPipelineState(g_pso);
        g_list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        g_list->SetGraphicsRoot32BitConstants(0, menurealm::kConstants, &c, 0);
        g_list->DrawInstanced(3, 1, 0, 0);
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
    return true;
}

void Destroy() {
    ReleaseChains();
    g_failed = false;
    g_session = XR_NULL_HANDLE;  // Init again with the next session; the pipeline is the device's
}

}  // namespace tsv::xr::menurealmlayer
