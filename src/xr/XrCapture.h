#pragma once

// xr_capture.txt (a developer switch, shipped off; docs/XR-CAPTURE.md): the headset's view for
// recordings. The game's window shows the game's own frames; what the player sees in the headset
// is more: the mod's glows, gadgets, sparks, jutsu, prompts and vignette are drawn only into the
// eye images, and the HUD, the menus, the debug panel, the spinner and the VR main menu's realm
// are layers the runtime lays over them. This puts one eye (or both, side by side) together the
// way the runtime does and streams it to a named pipe for ffmpeg (tools/rec_xr.ps1):
//
//   Tap      each layer's image is copied as it is released (its module's list, the XR queue);
//            the eyes only on a recorded frame;
//   Compose  after xrEndFrame, the frame's own layers (poses, sizes, flags) drawn into the
//            recording's image (shaders/xr_capture.hlsl), copied to a readback ring;
//   writer   a thread of its own waits for the GPU, then writes the frame to \\.\pipe\<name>
//            (raw BGRA, the size in the file). The XR thread never waits for it: with no slot
//            free, the frame is not recorded (never the headset's).
//
// Words (xr/XrCaptureMath.h Parse): on|off, eye right|left|both, size W H, fps N, pipe <name>,
// fit|crop, scale <s>. Only the game's own images: never the desktop.

#ifndef XR_USE_PLATFORM_D3D12
#define XR_USE_PLATFORM_D3D12
#endif
#ifndef XR_USE_GRAPHICS_API_D3D12
#define XR_USE_GRAPHICS_API_D3D12
#endif
#include <windows.h>
#include <d3d12.h>
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>

#include <cstdint>
#include <string>

namespace tsv::xr::xrcapture {

// XR thread, once the session's device and queue are there (every list the mod records for the
// headset runs on `queue`). `eyeFormat` the eye swapchains' format, `eyeW` x `eyeH` their size.
void Init(ID3D12Device* device, ID3D12CommandQueue* queue, DXGI_FORMAT eyeFormat, uint32_t eyeW, uint32_t eyeH,
          const std::wstring& dir);

// XR thread, each frame before the eyes are drawn: looks at xr_capture.txt once a second (logged
// when it changes) and decides whether this frame is recorded.
void BeginFrame();
// The switch is on: Tap copies.
bool Active();
// This frame is recorded: a reader is on the pipe, the clock says so, and a slot is free.
bool Due();
// Whether the left eye's image is wanted this frame (eye left or both).
bool WantsLeft();

// XR thread, while `list` (run on the XR queue) is open, with `image` (the image of `chain` just
// drawn) in RENDER_TARGET, before the image is released: copies it for the recording. `format` the
// swapchain's own format (the copy is read with it). Nothing when the switch is off.
void Tap(ID3D12GraphicsCommandList* list, XrSwapchain chain, ID3D12Resource* image, DXGI_FORMAT format);

// XR thread, just after the headset's frame was waited for on the XR queue: every list run on
// it before that frame's is done (copies let go of before then are released).
void QueueIdle();

// XR thread, right after xrEndFrame: the frame's layers (as given to xrEndFrame) put together for
// the recorded eye(s). `views` located in `viewSpace` at `displayTime` (the camera when the frame
// has no projection layer).
void Compose(XrSpace viewSpace, const XrView* views, uint32_t viewCount, XrTime displayTime,
             const XrCompositionLayerBaseHeader* const* layers, uint32_t layerCount);

// XR thread, at the session's end: waits for its GPU work, stops the writer, releases everything.
void Shutdown();

}  // namespace tsv::xr::xrcapture
