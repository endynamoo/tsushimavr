#pragma once

#include <d3d12.h>

#include <cstdint>
#include <string>

#include "render/FfxApi.h"
#include "render/FrameGenPolicy.h"
#include "render/GameFrameGen.h"

// game-fg: the game's own frame generation per eye in VR (render/GameFrameGen.h for the design,
// docs/UPSCALE.md "The game's frame generation per eye"). Called from the FidelityFX watch
// (render/UpscaleGame.cpp), the capture (render/FrameCapture.cpp Submit) and the XR loop
// (render/FsrFrameGenGame.cpp, which paces and shows the made frames).
namespace tsv::gamefg {

// --- The game's thread (the watch) -----------------------------------------------------------

// From upscale::Install: the game folder (game_fg.txt read now, again once a second), and native
// stereo `on` and FSR per eye at start (the routing needs both).
void Install(const std::wstring& dir, bool native, bool perEye);

// The DLL's own entry points (the game's import table's originals).
void SetFfx(ffx::PfnCreateContext create, ffx::PfnDestroyContext destroy, ffx::PfnConfigure configure,
            ffx::PfnQuery query, ffx::PfnDispatch dispatch);

// The game made its frame-generation context (ffxCreateContext 0x20001, `desc` its own with its
// chain): the right eye's twin is made at once from the same description.
void NoteGameCreate(ffx::Context game, ffx::Header* desc, const void* memCb);

// The game ends a context: the twin ends with the game's FG context.
void NoteGameDestroy(ffx::Context context, const void* memCb);

// The game's frame-generation configure, already read as AMD's layout (FrameGenPolicy.h Decide):
// in Route, the game's context gets GameCopy and the twin TwinCopy. True when handled (*out the
// game's context's result); false: the caller sends its own (the hold-off).
bool Configure(ffx::Context* context, const framegen::ConfigureDescFrameGen& d, ffx::ReturnCode* out);

// The game's prepare (0x20004) and present-time generation (0x20003) on its FG context. True when
// handled (*out the result); false: the game's call goes on as it is.
bool Prepare(ffx::Context* context, const ffx::Header* desc, ffx::ReturnCode* out);
bool Generate(ffx::Context* context, const ffx::Header* desc, ffx::ReturnCode* out);

// The mode now and whether the game's FG runs per eye (the debug panel, the XR loop).
Mode CurrentMode();
// Route, the game asked for frame generation ON in its last configure, and a made frame was
// recorded in the last second.
bool Active();
// game_fg.txt's real_only= as last read (GameFrameGen.h kRealOnly*; 0: the made frames shown).
int RealOnly();
// Each present (FrameCapture's Submit): game_fg.txt again at most once a second, and the probes'
// 10 s lines (mask_probe=1: game/ShadowMaskProbeGame.h), whatever the game's frame generation does.
void Poll();
// game_fg.txt's overlay_hold= as last read (render/FgOverlayHold.h; true without the file).
bool OverlayHold();

// --- The capture (the present's thread) --------------------------------------------------------

// In Submit, after the eye's image is in the slot texture (in *slotState), before the slot's end
// barriers: the eye's newest recorded generation takes this image (copied on `list` into its own
// presentColor). Moves the slot texture to COPY_SOURCE (*slotState updated). Returns its ticket
// (0: none). `eye` -1 for an image that is not a pair's.
// `image`: its camera and his shadow's caster (game_fg.txt shadow_hold=, render/FgShadowHold.h).
uint64_t AtCapture(ID3D12Device* device, ID3D12GraphicsCommandList* list, ID3D12Resource* slotTexture,
                   D3D12_RESOURCE_STATES* slotState, int eye, const Image& image);

// In Submit, right after the slot's list went to `queue` (before its fence): runs the generation
// AtCapture took, so the slot's fence covers it, and after it the shadow hold's patch on its made
// frame (shadow_hold=).
void AfterCapture(ID3D12CommandQueue* queue);

// --- The headset's thread ----------------------------------------------------------------------

// The made frame of `eye`'s image with this ticket (capture::Frame::fgGame): its view (one SRV).
bool Made(int eye, uint64_t ticket, ID3D12DescriptorHeap** heap, D3D12_GPU_DESCRIPTOR_HANDLE* srv);

}  // namespace tsv::gamefg
