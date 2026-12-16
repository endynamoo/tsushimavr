#pragma once

// hud.txt snapshot: a developer's look at what the HUD shows, without the headset (2026-12-16,
// the VR UI swarm). With the word `snapshot` in hud.txt (none by default), every 10 s (or
// `snapshot <seconds>`), and once each time hud.txt is saved with `snapshot_now`, three PNGs go
// to a folder outside the game folder and outside git (xr/HudSnapMath.h has the words and the
// default folder, C:/Apps/tsushimavr-recordings/hud_snaps/<date>/ when that is there):
//   ..._ui.png    the game's UI image as captured (the HUD split's copy after the UI pass), full
//                 size with its alpha;
//   ..._swap.png  the HUD swapchain image the runtime got (what the quads sample);
//   ..._fov.png   both eyes' fields of view side by side, with every quad layer of that frame
//                 placed in them (the HUD's with its pixels, others faintly filled), each quad's
//                 outline in its colour and a red mark where an outline leaves the frame.
// One log line per snapshot names the files and each quad's place and coverage. The copies go
// into readback buffers on the headset's own command list; mapping, converting and writing are
// on a thread of their own (a snapshot is skipped while the last is still being written); the
// newest 50 PNGs are kept (`snapshot_keep`). Never the game's thread, folder or saves.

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

#include <string>

namespace tsv::xr::hudsnap {

// XR thread, while the headset's frame is recorded, after the HUD's (hudlayer::Record): looks at
// hud.txt in `exeDir` once a second, and when a snapshot is due records copies of `uiAfter`
// (capture::SlotUiAfter, or null) and `hudImage` (hudlayer::DrawnImage, or null) into readback
// buffers on `list`.
void Record(ID3D12GraphicsCommandList* list, const std::wstring& exeDir, ID3D12Resource* uiAfter,
            ID3D12Resource* hudImage);

// XR thread, just before xrEndFrame, after the list above was executed on `queue`: the views
// (located in `space`) and the frame's layers. A snapshot recorded this frame goes to the writer.
void Layers(ID3D12CommandQueue* queue, XrSpace space, const XrView* views, uint32_t viewCount,
            const XrCompositionLayerBaseHeader* const* layers, uint32_t layerCount, XrSwapchain hudChain);

}  // namespace tsv::xr::hudsnap
