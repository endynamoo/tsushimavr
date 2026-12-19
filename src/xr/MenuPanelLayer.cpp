#include "xr/MenuPanelLayer.h"

#include <cstring>
#include <vector>

#include "common/Log.h"
#include "game/VrMainMenu.h"
#include "xr/XrCapture.h"

namespace tsv::xr::menupanellayer {
namespace {

ID3D12Device* g_device = nullptr;
ID3D12CommandQueue* g_queue = nullptr;
XrSession g_session = XR_NULL_HANDLE;
DXGI_FORMAT g_format = DXGI_FORMAT_UNKNOWN;

// One quad's swapchain with its upload buffer.
struct Chain {
    int width = 0, height = 0;
    XrSwapchain swapchain = XR_NULL_HANDLE;
    std::vector<XrSwapchainImageD3D12KHR> images;
    ID3D12Resource* upload = nullptr;
    uint8_t* mapped = nullptr;
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint{};
    bool hasImage = false;
};

Chain g_panel, g_laser;
bool g_made = false, g_failed = false;
ID3D12CommandAllocator* g_allocator = nullptr;
ID3D12GraphicsCommandList* g_list = nullptr;
ID3D12Fence* g_fence = nullptr;
uint64_t g_fenceValue = 0;

constexpr int kLaserSize = 8;

bool FourBytes(DXGI_FORMAT f) {
    return f == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB || f == DXGI_FORMAT_R8G8B8A8_UNORM ||
           f == DXGI_FORMAT_B8G8R8A8_UNORM || f == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
}

void Free(Chain* c) {
    if (c->swapchain != XR_NULL_HANDLE) xrDestroySwapchain(c->swapchain);
    c->swapchain = XR_NULL_HANDLE;
    c->images.clear();
    if (c->upload) {
        c->upload->Unmap(0, nullptr);
        c->upload->Release();
    }
    c->upload = nullptr;
    c->mapped = nullptr;
    c->hasImage = false;
}

void ReleaseAll() {
    if (g_fence && g_fenceValue && g_fence->GetCompletedValue() < g_fenceValue) {
        HANDLE event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (event && SUCCEEDED(g_fence->SetEventOnCompletion(g_fenceValue, event))) WaitForSingleObject(event, 1000);
        if (event) CloseHandle(event);
    }
    Free(&g_panel);
    Free(&g_laser);
    if (g_list) g_list->Release(), g_list = nullptr;
    if (g_allocator) g_allocator->Release(), g_allocator = nullptr;
    if (g_fence) g_fence->Release(), g_fence = nullptr;
    g_fenceValue = 0;
    g_made = false;
}

bool MakeChain(Chain* c, int width, int height) {
    c->width = width;
    c->height = height;
    XrSwapchainCreateInfo info{XR_TYPE_SWAPCHAIN_CREATE_INFO};
    info.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT;
    info.format = static_cast<int64_t>(g_format);
    info.sampleCount = 1;
    info.width = static_cast<uint32_t>(width);
    info.height = static_cast<uint32_t>(height);
    info.faceCount = 1;
    info.arraySize = 1;
    info.mipCount = 1;
    if (XR_FAILED(xrCreateSwapchain(g_session, &info, &c->swapchain))) {
        c->swapchain = XR_NULL_HANDLE;
        return false;
    }
    uint32_t count = 0;
    XrResult result = xrEnumerateSwapchainImages(c->swapchain, 0, &count, nullptr);
    if (XR_SUCCEEDED(result) && count) {
        c->images.assign(count, {XR_TYPE_SWAPCHAIN_IMAGE_D3D12_KHR});
        result = xrEnumerateSwapchainImages(c->swapchain, count, &count,
                                            reinterpret_cast<XrSwapchainImageBaseHeader*>(c->images.data()));
    }
    if (XR_FAILED(result) || !count) return false;
    D3D12_RESOURCE_DESC texture = c->images[0].texture->GetDesc();
    UINT64 total = 0;
    g_device->GetCopyableFootprints(&texture, 0, 1, 0, &c->footprint, nullptr, nullptr, &total);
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
    if (FAILED(g_device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &buffer,
                                                 D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                                                 IID_PPV_ARGS(&c->upload))) ||
        FAILED(c->upload->Map(0, nullptr, reinterpret_cast<void**>(&c->mapped)))) {
        return false;
    }
    return true;
}

// Copies the pixels into the next image of `c` and releases it (waits for the last copy first).
bool Send(Chain* c, const uint32_t* pixels) {
    if (g_fence->GetCompletedValue() < g_fenceValue) return false;  // next frame
    const size_t rowBytes = static_cast<size_t>(c->width) * 4;
    for (int y = 0; y < c->height; ++y) {
        std::memcpy(c->mapped + c->footprint.Offset + static_cast<size_t>(y) * c->footprint.Footprint.RowPitch,
                    pixels + static_cast<size_t>(y) * c->width, rowBytes);
    }
    uint32_t index = 0;
    XrSwapchainImageAcquireInfo acquire{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
    if (XR_FAILED(xrAcquireSwapchainImage(c->swapchain, &acquire, &index))) return false;
    XrSwapchainImageWaitInfo wait{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
    wait.timeout = XR_INFINITE_DURATION;
    if (XR_FAILED(xrWaitSwapchainImage(c->swapchain, &wait))) return false;
    ID3D12Resource* image = c->images[index].texture;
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
    D3D12_TEXTURE_COPY_LOCATION src{};
    src.pResource = c->upload;
    src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    src.PlacedFootprint = c->footprint;
    g_list->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
    std::swap(barrier.Transition.StateBefore, barrier.Transition.StateAfter);
    g_list->ResourceBarrier(1, &barrier);
    xrcapture::Tap(g_list, c->swapchain, image, g_format);  // xr_capture.txt: the panel in the recording
    g_list->Close();
    ID3D12CommandList* lists[] = {g_list};
    g_queue->ExecuteCommandLists(1, lists);
    g_queue->Signal(g_fence, ++g_fenceValue);
    XrSwapchainImageReleaseInfo release{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
    xrReleaseSwapchainImage(c->swapchain, &release);
    c->hasImage = true;
    return true;
}

void Fill(XrSpace space, const Chain& c, const float position[3], const float orientation[4], const float size[2],
          XrCompositionLayerQuad* quad) {
    *quad = {XR_TYPE_COMPOSITION_LAYER_QUAD};
    quad->layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
    quad->space = space;
    quad->eyeVisibility = XR_EYE_VISIBILITY_BOTH;
    quad->subImage.swapchain = c.swapchain;
    quad->subImage.imageRect.offset = {0, 0};
    quad->subImage.imageRect.extent = {c.width, c.height};
    quad->subImage.imageArrayIndex = 0;
    quad->pose.position = {position[0], position[1], position[2]};
    quad->pose.orientation = {orientation[0], orientation[1], orientation[2], orientation[3]};
    quad->size = {size[0], size[1]};
}

}  // namespace

void Init(ID3D12Device* device, ID3D12CommandQueue* queue, XrSession session, DXGI_FORMAT format) {
    g_device = device;
    g_queue = queue;
    g_session = session;
    g_format = format;
}

bool Bgra() { return g_format == DXGI_FORMAT_B8G8R8A8_UNORM || g_format == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB; }

bool Make() {
    if (g_made) return true;
    if (g_failed) return false;
    if (!g_device || !g_queue || g_session == XR_NULL_HANDLE) return false;
    g_failed = true;
    const char* failed = nullptr;
    if (!FourBytes(g_format)) {
        failed = "the eyes' format is not 4 bytes a pixel";
    } else if (!MakeChain(&g_panel, vrmainmenu::kWidth, vrmainmenu::kHeight) ||
               !MakeChain(&g_laser, kLaserSize, kLaserSize)) {
        failed = "a swapchain";
    } else if (FAILED(g_device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&g_allocator))) ||
               FAILED(g_device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, g_allocator, nullptr,
                                                  IID_PPV_ARGS(&g_list))) ||
               FAILED(g_list->Close()) ||
               FAILED(g_device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&g_fence)))) {
        failed = "the copy's command list";
    }
    if (failed) {
        Log("vr main menu: the panel's layer is NOT available (%s)", failed);
        ReleaseAll();
        return false;
    }
    g_made = true;
    g_failed = false;
    // The laser: one colour, premultiplied (a warm white, slightly see-through).
    std::vector<uint32_t> laser(static_cast<size_t>(kLaserSize) * kLaserSize);
    const uint32_t a = 220, r = 255 * a / 255, g = 200 * a / 255, b = 180 * a / 255;
    const uint32_t v = Bgra() ? (b | (g << 8) | (r << 16) | (a << 24)) : (r | (g << 8) | (b << 16) | (a << 24));
    for (uint32_t& p : laser) p = v;
    Send(&g_laser, laser.data());
    Log("vr main menu: the panel's layer is ready (%dx%d, and the lasers')", vrmainmenu::kWidth, vrmainmenu::kHeight);
    return true;
}

bool Upload(const uint32_t* pixels, int width, int height) {
    if (!g_made || !pixels || width != g_panel.width || height != g_panel.height) return false;
    return Send(&g_panel, pixels);
}

bool PanelQuad(XrSpace space, const float position[3], const float orientation[4], const float size[2],
               XrCompositionLayerQuad* quad) {
    if (!g_made || !g_panel.hasImage || !quad) return false;
    Fill(space, g_panel, position, orientation, size, quad);
    return true;
}

bool LaserQuad(XrSpace space, const float position[3], const float orientation[4], const float size[2],
               XrCompositionLayerQuad* quad) {
    if (!g_made || !g_laser.hasImage || !quad) return false;
    Fill(space, g_laser, position, orientation, size, quad);
    return true;
}

void Destroy() {
    ReleaseAll();
    g_failed = false;
    g_session = XR_NULL_HANDLE;
}

}  // namespace tsv::xr::menupanellayer
