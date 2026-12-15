#include "xr/WristLayer.h"

#include <cstring>
#include <utility>
#include <vector>

#include "common/Log.h"
#include "xr/LayerStall.h"
#include "xr/Wrist.h"

namespace tsv::xr::wristlayer {
namespace {

namespace dp = tsv::debugpanel;

ID3D12Device* g_device = nullptr;
ID3D12CommandQueue* g_queue = nullptr;
XrSession g_session = XR_NULL_HANDLE;
DXGI_FORMAT g_format = DXGI_FORMAT_UNKNOWN;

bool g_failed = false;
bool g_made = false;
XrSwapchain g_swapchain = XR_NULL_HANDLE;
std::vector<XrSwapchainImageD3D12KHR> g_images;
ID3D12Resource* g_upload = nullptr;
uint8_t* g_mapped = nullptr;
D3D12_PLACED_SUBRESOURCE_FOOTPRINT g_footprint{};
ID3D12CommandAllocator* g_allocator = nullptr;
ID3D12GraphicsCommandList* g_list = nullptr;
ID3D12Fence* g_fence = nullptr;
uint64_t g_fenceValue = 0;
bool g_hasImage = false;
dp::Canvas g_canvas;
int g_drawnKey = -1;
uint64_t g_lastDrawMs = 0;

bool FourBytes(DXGI_FORMAT f) {
    return f == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB || f == DXGI_FORMAT_R8G8B8A8_UNORM ||
           f == DXGI_FORMAT_B8G8R8A8_UNORM || f == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
}

void Release() {
    if (g_fence && g_fenceValue && g_fence->GetCompletedValue() < g_fenceValue) {
        HANDLE event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (event && SUCCEEDED(g_fence->SetEventOnCompletion(g_fenceValue, event))) {
            WaitForSingleObject(event, 1000);
        }
        if (event) CloseHandle(event);
    }
    if (g_swapchain != XR_NULL_HANDLE) {
        xrDestroySwapchain(g_swapchain);
        layerstall::Chains().Destroy(layerstall::Chain::Wrist);
        g_swapchain = XR_NULL_HANDLE;
    }
    g_images.clear();
    if (g_upload) {
        g_upload->Unmap(0, nullptr);
        g_upload->Release();
        g_upload = nullptr;
        g_mapped = nullptr;
    }
    if (g_list) g_list->Release(), g_list = nullptr;
    if (g_allocator) g_allocator->Release(), g_allocator = nullptr;
    if (g_fence) g_fence->Release(), g_fence = nullptr;
    g_fenceValue = 0;
    g_hasImage = false;
    g_made = false;
    g_drawnKey = -1;
}

bool Make() {
    if (g_made) return true;
    if (g_failed) return false;
    if (!g_device || !g_queue || g_session == XR_NULL_HANDLE) return false;
    g_failed = true;  // until it is all made
    if (!FourBytes(g_format)) {
        Log("wrist: not made (the eyes' format %d is not 4 bytes a pixel)", static_cast<int>(g_format));
        return false;
    }
    XrSwapchainCreateInfo info{XR_TYPE_SWAPCHAIN_CREATE_INFO};
    info.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT;
    info.format = static_cast<int64_t>(g_format);
    info.sampleCount = 1;
    info.width = wrist::kWidth;
    info.height = wrist::kHeight;
    info.faceCount = 1;
    info.arraySize = 1;
    info.mipCount = 1;
    XrResult result = xrCreateSwapchain(g_session, &info, &g_swapchain);
    if (XR_FAILED(result)) {
        Log("wrist: swapchain failed (%d)", static_cast<int>(result));
        g_swapchain = XR_NULL_HANDLE;
        return false;
    }
    layerstall::Chains().Create(layerstall::Chain::Wrist);
    uint32_t count = 0;
    result = xrEnumerateSwapchainImages(g_swapchain, 0, &count, nullptr);
    if (XR_SUCCEEDED(result) && count) {
        g_images.assign(count, {XR_TYPE_SWAPCHAIN_IMAGE_D3D12_KHR});
        result = xrEnumerateSwapchainImages(g_swapchain, count, &count,
                                            reinterpret_cast<XrSwapchainImageBaseHeader*>(g_images.data()));
    }
    if (XR_FAILED(result) || !count) {
        Log("wrist: swapchain images failed (%d)", static_cast<int>(result));
        Release();
        return false;
    }
    D3D12_RESOURCE_DESC texture = g_images[0].texture->GetDesc();
    UINT64 total = 0;
    g_device->GetCopyableFootprints(&texture, 0, 1, 0, &g_footprint, nullptr, nullptr, &total);
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_UPLOAD;
    D3D12_RESOURCE_DESC buffer{};
    buffer.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    buffer.Width = total;
    buffer.Height = 1;
    buffer.DepthOrArraySize = 1;
    buffer.MipLevels = 1;
    buffer.SampleDesc = {1, 0};
    buffer.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    HRESULT hr = g_device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &buffer,
                                                   D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                                                   IID_PPV_ARGS(&g_upload));
    if (SUCCEEDED(hr)) hr = g_upload->Map(0, nullptr, reinterpret_cast<void**>(&g_mapped));
    if (SUCCEEDED(hr)) {
        hr = g_device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&g_allocator));
    }
    if (SUCCEEDED(hr)) {
        hr = g_device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, g_allocator, nullptr,
                                         IID_PPV_ARGS(&g_list));
    }
    if (SUCCEEDED(hr)) hr = g_list->Close();
    if (SUCCEEDED(hr)) hr = g_device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&g_fence));
    if (FAILED(hr)) {
        Log("wrist: resources failed (0x%08X)", static_cast<unsigned>(hr));
        Release();
        return false;
    }
    const bool bgra = g_format == DXGI_FORMAT_B8G8R8A8_UNORM || g_format == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
    g_canvas = dp::Canvas(wrist::kWidth, wrist::kHeight, bgra);
    g_made = true;
    g_failed = false;
    Log("wrist: layer ready %dx%d format=%d images=%u (vr_ui.txt wrist: health and Resolve on the left "
        "wrist, %.0f x %.0f cm)",
        wrist::kWidth, wrist::kHeight, static_cast<int>(g_format), count, vrui::kWristWidthM * 100.0f,
        vrui::kWristHeightM * 100.0f);
    return true;
}

// The canvas into the swapchain's next image, on the session's queue.
bool Send() {
    const size_t rowBytes = static_cast<size_t>(wrist::kWidth) * 4;
    for (int y = 0; y < wrist::kHeight; ++y) {
        std::memcpy(g_mapped + g_footprint.Offset + static_cast<size_t>(y) * g_footprint.Footprint.RowPitch,
                    &g_canvas.pixels[static_cast<size_t>(y) * wrist::kWidth], rowBytes);
    }
    uint32_t index = 0;
    XrSwapchainImageAcquireInfo acquire{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
    XrResult result = xrAcquireSwapchainImage(g_swapchain, &acquire, &index);
    if (XR_FAILED(result)) {
        static uint32_t failures = 0;
        if (++failures <= 3) Log("wrist: acquire failed (%d)", static_cast<int>(result));
        return false;
    }
    XrSwapchainImageWaitInfo wait{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
    wait.timeout = XR_INFINITE_DURATION;
    result = xrWaitSwapchainImage(g_swapchain, &wait);
    if (XR_FAILED(result)) {
        static uint32_t failures = 0;
        if (++failures <= 3) Log("wrist: wait failed (%d)", static_cast<int>(result));
        return false;
    }
    layerstall::Chains().Acquire(layerstall::Chain::Wrist);
    ID3D12Resource* image = g_images[index].texture;
    g_allocator->Reset();
    g_list->Reset(g_allocator, nullptr);
    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition.pResource = image;
    barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
    barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_DEST;
    g_list->ResourceBarrier(1, &barrier);
    D3D12_TEXTURE_COPY_LOCATION dst{};
    dst.pResource = image;
    dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    dst.SubresourceIndex = 0;
    D3D12_TEXTURE_COPY_LOCATION src{};
    src.pResource = g_upload;
    src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    src.PlacedFootprint = g_footprint;
    g_list->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
    std::swap(barrier.Transition.StateBefore, barrier.Transition.StateAfter);
    g_list->ResourceBarrier(1, &barrier);
    g_list->Close();
    ID3D12CommandList* lists[] = {g_list};
    g_queue->ExecuteCommandLists(1, lists);
    g_queue->Signal(g_fence, ++g_fenceValue);
    XrSwapchainImageReleaseInfo release{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
    xrReleaseSwapchainImage(g_swapchain, &release);
    layerstall::Chains().Release(layerstall::Chain::Wrist);
    return true;
}

}  // namespace

void Init(ID3D12Device* device, ID3D12CommandQueue* queue, XrSession session, DXGI_FORMAT format) {
    g_device = device;
    g_queue = queue;
    g_session = session;
    g_format = format;
}

void Update(bool on, const vrui::Vitals& vitals) {
    if (!on || (!vitals.healthRead && !vitals.resolveRead)) return;  // nothing to show: no picture made
    if (!Make()) return;
    const uint64_t now = GetTickCount64();
    const int key = vrui::VitalsKey(vitals);
    if (g_hasImage && key == g_drawnKey) return;
    if (g_hasImage && now - g_lastDrawMs < 200) return;  // at most 5 times a second
    // The last copy has to be done before the upload buffer is written again.
    if (g_fence->GetCompletedValue() < g_fenceValue) return;
    wrist::Draw(&g_canvas, vitals);
    if (!Send()) return;
    const bool first = !g_hasImage;
    g_hasImage = true;
    g_drawnKey = key;
    g_lastDrawMs = now;
    if (first) Log("wrist: first picture: %s", wrist::Describe(vitals).c_str());
}

bool Layer(XrSpace space, const vrui::WristPose& pose, XrCompositionLayerQuad* quad) {
    if (!quad || !g_made || !g_hasImage) return false;
    *quad = {XR_TYPE_COMPOSITION_LAYER_QUAD};
    quad->layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
    quad->space = space;
    quad->eyeVisibility = XR_EYE_VISIBILITY_BOTH;
    quad->subImage.swapchain = g_swapchain;
    quad->subImage.imageRect.offset = {0, 0};
    quad->subImage.imageRect.extent = {wrist::kWidth, wrist::kHeight};
    quad->subImage.imageArrayIndex = 0;
    quad->pose.position = {pose.position[0], pose.position[1], pose.position[2]};
    quad->pose.orientation = {pose.orientation[0], pose.orientation[1], pose.orientation[2], pose.orientation[3]};
    quad->size = {vrui::kWristWidthM, vrui::kWristHeightM};
    return true;
}

void Destroy() { Release(); }

}  // namespace tsv::xr::wristlayer
