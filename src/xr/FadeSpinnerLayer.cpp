#include "xr/FadeSpinnerLayer.h"

#include <cstring>
#include <vector>

#include "common/Log.h"
#include "core/SwitchFiles.h"
#include "xr/FadeSpinner.h"
#include "xr/XrCapture.h"

namespace tsv::xr::fadespinnerlayer {
namespace fs = tsv::fadespinner;
namespace {

XrSwapchain g_swapchain = XR_NULL_HANDLE;
XrSpace g_viewSpace = XR_NULL_HANDLE;
bool g_tried = false;
bool g_made = false;
fs::Spinner g_spinner;
bool g_enabled = true;
uint64_t g_lastCheck = 0;
bool g_checked = false;

bool FourBytes(DXGI_FORMAT f, bool* srgb, bool* bgra) {
    *srgb = f == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB || f == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
    *bgra = f == DXGI_FORMAT_B8G8R8A8_UNORM || f == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
    return *srgb || *bgra || f == DXGI_FORMAT_R8G8B8A8_UNORM;
}

template <typename T>
void SafeRelease(T*& p) {
    if (p) p->Release();
    p = nullptr;
}

// The atlas into every image of the swapchain, waited for (once). Returns the failed step or
// nullptr.
const char* WriteAtlas(ID3D12Device* device, ID3D12CommandQueue* queue, DXGI_FORMAT format) {
    uint32_t count = 0;
    if (XR_FAILED(xrEnumerateSwapchainImages(g_swapchain, 0, &count, nullptr)) || count == 0) {
        return "the swapchain's images";
    }
    std::vector<XrSwapchainImageD3D12KHR> images(count, {XR_TYPE_SWAPCHAIN_IMAGE_D3D12_KHR});
    if (XR_FAILED(xrEnumerateSwapchainImages(g_swapchain, count, &count,
                                             reinterpret_cast<XrSwapchainImageBaseHeader*>(images.data())))) {
        return "the swapchain's images (2)";
    }
    bool srgb = false, bgra = false;
    FourBytes(format, &srgb, &bgra);
    D3D12_RESOURCE_DESC texture = images[0].texture->GetDesc();
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint{};
    UINT64 total = 0;
    device->GetCopyableFootprints(&texture, 0, 1, 0, &footprint, nullptr, nullptr, &total);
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
    ID3D12Resource* upload = nullptr;
    ID3D12CommandAllocator* allocator = nullptr;
    ID3D12GraphicsCommandList* list = nullptr;
    ID3D12Fence* fence = nullptr;
    HANDLE event = nullptr;
    const char* failed = nullptr;
    uint8_t* mapped = nullptr;
    if (FAILED(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &buffer,
                                               D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                                               IID_PPV_ARGS(&upload))) ||
        FAILED(upload->Map(0, nullptr, reinterpret_cast<void**>(&mapped)))) {
        failed = "the upload buffer";
    } else if (FAILED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&allocator))) ||
               FAILED(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator, nullptr,
                                                IID_PPV_ARGS(&list))) ||
               FAILED(list->Close()) ||
               FAILED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence))) ||
               !(event = CreateEventW(nullptr, FALSE, FALSE, nullptr))) {
        failed = "the command list";
    }
    bool gpuMayHoldUpload = false;
    if (!failed) {
        fs::PaintAtlas(mapped + footprint.Offset, footprint.Footprint.RowPitch, srgb, bgra);
        // Every image once: acquired in turn, copied into, released (XR_KHR_D3D12_enable: a
        // colour attachment is acquired and released in RENDER_TARGET).
        for (uint32_t i = 0; i < count && !failed; ++i) {
            uint32_t index = 0;
            XrSwapchainImageAcquireInfo acquire{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
            XrSwapchainImageWaitInfo wait{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
            wait.timeout = XR_INFINITE_DURATION;
            if (XR_FAILED(xrAcquireSwapchainImage(g_swapchain, &acquire, &index))) {
                failed = "acquiring an image";
                break;
            }
            if (XR_FAILED(xrWaitSwapchainImage(g_swapchain, &wait))) {
                failed = "waiting for an image";  // an image whose wait failed is not released
                break;
            }
            ID3D12Resource* image = images[index].texture;
            allocator->Reset();
            list->Reset(allocator, nullptr);
            D3D12_RESOURCE_BARRIER barrier{};
            barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            barrier.Transition.pResource = image;
            barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
            barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
            barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_DEST;
            list->ResourceBarrier(1, &barrier);
            D3D12_TEXTURE_COPY_LOCATION dst{};
            dst.pResource = image;
            dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
            dst.SubresourceIndex = 0;
            D3D12_TEXTURE_COPY_LOCATION src{};
            src.pResource = upload;
            src.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
            src.PlacedFootprint = footprint;
            list->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
            barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
            barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
            list->ResourceBarrier(1, &barrier);
            xrcapture::Tap(list, g_swapchain, image, format);  // xr_capture.txt: the atlas, for the recording
            list->Close();
            ID3D12CommandList* lists[] = {list};
            queue->ExecuteCommandLists(1, lists);
            queue->Signal(fence, i + 1);
            fence->SetEventOnCompletion(i + 1, event);
            if (WaitForSingleObject(event, 2000) != WAIT_OBJECT_0) {
                failed = "the copy (not done in 2 s)";
                gpuMayHoldUpload = true;
            }
            XrSwapchainImageReleaseInfo release{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
            xrReleaseSwapchainImage(g_swapchain, &release);
        }
    }
    if (event) CloseHandle(event);
    if (!gpuMayHoldUpload) {  // else kept: the GPU may still read it
        SafeRelease(list);
        SafeRelease(allocator);
        SafeRelease(upload);
        SafeRelease(fence);
    }
    return failed;
}

bool Make(XrSession session, ID3D12Device* device, ID3D12CommandQueue* queue, DXGI_FORMAT format) {
    if (g_tried) return g_made;
    if (session == XR_NULL_HANDLE || !device || !queue || format == DXGI_FORMAT_UNKNOWN) return false;
    g_tried = true;
    const uint64_t start = GetTickCount64();
    bool srgb = false, bgra = false;
    const char* failed = nullptr;
    XrReferenceSpaceCreateInfo space{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
    space.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_VIEW;
    space.poseInReferenceSpace = {{0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f}};
    XrSwapchainCreateInfo chain{XR_TYPE_SWAPCHAIN_CREATE_INFO};
    chain.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT;
    chain.format = static_cast<int64_t>(format);
    chain.sampleCount = 1;
    chain.width = fs::kAtlas;
    chain.height = fs::kAtlas;
    chain.faceCount = 1;
    chain.arraySize = 1;
    chain.mipCount = 1;
    if (!FourBytes(format, &srgb, &bgra)) {
        failed = "the eyes' format is not 4 bytes a pixel";
    } else if (XR_FAILED(xrCreateReferenceSpace(session, &space, &g_viewSpace))) {
        g_viewSpace = XR_NULL_HANDLE;
        failed = "the VIEW space";
    } else if (XR_FAILED(xrCreateSwapchain(session, &chain, &g_swapchain))) {
        g_swapchain = XR_NULL_HANDLE;
        failed = "the swapchain";
    } else {
        failed = WriteAtlas(device, queue, format);
    }
    if (failed) {
        Log("fade spinner: NOT available (%s): the black stays plain", failed);
        Destroy();
        g_tried = true;
        return false;
    }
    g_made = true;
    Log("fade spinner: ready (%d x %d atlas of %d strengths, drawn in code, %llu ms; no_fade_spinner.txt "
        "leaves it out)",
        fs::kAtlas, fs::kAtlas, fs::kLevels, static_cast<unsigned long long>(GetTickCount64() - start));
    return true;
}

void CheckSwitch(const std::wstring& dir, uint64_t now) {
    if (g_checked && now - g_lastCheck < 1000) return;
    g_lastCheck = now;
    const bool enabled = !switches::SwitchOn(dir, L"no_fade_spinner.txt");
    if (!g_checked || enabled != g_enabled) {
        Log("fade spinner: %s", enabled ? "shown over the mod's loading black (no_fade_spinner.txt leaves it out)"
                                        : "left out (no_fade_spinner.txt): the black stays plain");
    }
    g_checked = true;
    g_enabled = enabled;
}

}  // namespace

const XrCompositionLayerBaseHeader* Frame(XrSession session, ID3D12Device* device, ID3D12CommandQueue* queue,
                                          DXGI_FORMAT format, const std::wstring& dir, float black,
                                          XrCompositionLayerQuad* quad) {
    const uint64_t now = GetTickCount64();
    CheckSwitch(dir, now);
    // Made at the first frame it can be (the boot's black is the first wait it covers), so
    // never while a later black has already begun.
    if (g_enabled) Make(session, device, queue, format);
    const fs::Frame f = g_spinner.Step(now, black, g_enabled && g_made);
    if (f.started) Log("fade spinner: SHOWN (the mod's black at %.2f, held %llu ms)", black,
                       static_cast<unsigned long long>(fs::kDelayMs));
    if (f.ended) Log("fade spinner: hidden (the picture comes back; up %.1f s)", f.shownMs / 1000.0);
    const int level = fs::LevelFor(f.alpha);
    if (!f.shown || !level || !g_made || !quad) return nullptr;
    int x = 0, y = 0;
    fs::TileAt(level, &x, &y);
    float position[3], orientation[4];
    fs::Pose(f.angle, position, orientation);
    *quad = {XR_TYPE_COMPOSITION_LAYER_QUAD};
    quad->layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;  // premultiplied
    quad->space = g_viewSpace;
    quad->eyeVisibility = XR_EYE_VISIBILITY_BOTH;
    quad->subImage.swapchain = g_swapchain;
    quad->subImage.imageRect = {{x, y}, {fs::kTile, fs::kTile}};
    quad->subImage.imageArrayIndex = 0;
    quad->pose = {{orientation[0], orientation[1], orientation[2], orientation[3]},
                  {position[0], position[1], position[2]}};
    const float side = fs::kQuadMetres * f.scale;
    quad->size = {side, side};
    return reinterpret_cast<const XrCompositionLayerBaseHeader*>(quad);
}

void Destroy() {
    if (g_swapchain != XR_NULL_HANDLE) {
        xrDestroySwapchain(g_swapchain);
        g_swapchain = XR_NULL_HANDLE;
    }
    if (g_viewSpace != XR_NULL_HANDLE) {
        xrDestroySpace(g_viewSpace);
        g_viewSpace = XR_NULL_HANDLE;
    }
    g_made = false;
    g_tried = false;
    g_spinner = fs::Spinner{};
}

}  // namespace tsv::xr::fadespinnerlayer
