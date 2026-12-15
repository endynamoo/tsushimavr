#pragma once

#include <d3d12.h>

#include <cstdint>
#include <string>

#include "game/CameraMath.h"
#include "render/FfxApi.h"
#include "render/FrameCapture.h"
#include "render/FsrFrameGen.h"

// FSR frame generation per eye (fsr_framegen.txt, render/FsrFrameGen.h, docs/UPSCALE.md "FSR
// frame generation per eye"). EXPERIMENTAL: nothing changes without the file, and it needs FSR per
// eye (upscale.txt `fsr per_eye`) under native stereo's pairs.
namespace tsv::fsrfg {

// --- The game's thread (render/UpscaleGame.cpp's FidelityFX watch, the capture) ----------------

// From upscale::Install: the game folder; reads fsr_framegen.txt (again once a second after).
void Install(const std::wstring& dir);

// The DLL's own entry points (the game's import table's originals), for the mod's FG contexts.
void SetFfx(ffx::PfnCreateContext create, ffx::PfnDestroyContext destroy, ffx::PfnConfigure configure,
            ffx::PfnQuery query, ffx::PfnDispatch dispatch);

// The game made its upscale context: its flags (depth inverted, infinite, motion vectors) and the
// largest render size of its quality mode (fix/fsr-framegen-2: the FG context is made for it, and
// made again when the game's context is).
void NoteUpscaleCreate(uint32_t flags, ffx::Dimensions2D maxRenderSize);

// FSR per eye routed a dispatch to `eye` (UpscaleGame.cpp RouteDispatch), on the game's thread:
// that eye's depth and motion vectors are copied on the game's command list, with the dispatch's
// numbers, under the eye's next ticket.
void NoteUpscaleDispatch(int eye, const ffx::DispatchDescUpscale& up);

// The present of `eye`'s image (FrameCapture.cpp Submit): the ticket of its last dispatch.
uint64_t TicketAtPresent(int eye);

// --- The headset's thread ------------------------------------------------------------------------

// Each headset frame, after capture::Acquire: reads the switch, sees whether the pair is new,
// decides whether this frame shows the made frame (render/FsrFrameGen.h Pacer). `gate`: what the
// headset shows this frame (render/FsrFrameGen.h Decide: a matched pair shown from the head, not
// the native-stereo middle-view warp, the panel, a test view; perEye and ffx are filled in here).
// `displayPeriodNs`: the runtime's frame period.
void Frame(ID3D12Device* device, const std::wstring& dir, GateIn gate, const capture::Frame frames[2],
           uint64_t displayPeriodNs);

// In the eyes' command list before the eyes are drawn: for a new pair, each eye's prepare and
// frame-generation dispatches (AMD's DLL records them into `list`).
void Record(ID3D12GraphicsCommandList* list);

// In an eye's draw: true when this frame shows the eye's made frame; then *heap and *srv are its
// image's view (one SRV, as the blit's table wants).
bool Shown(int eye, ID3D12DescriptorHeap** heap, D3D12_GPU_DESCRIPTOR_HANDLE* srv);

// Far flicker (2026-12-15): the game's made pairs since the last call, per eye: shown, and held
// back by game_fg.txt real_only= (any thread; the counts start over).
void TakeMadeCounts(uint64_t shown[2], uint64_t hidden[2]);
// Whether this headset frame shows `eye`'s made frame (fix/vr-fg-refresh: the submit sample's log).
bool ShowingMade(int eye);

// The pose an eye's image is shown with: halfway between its last two images' while the made
// frame shows, else the image's own.
cameramath::HeadSample ShownHead(int eye, const cameramath::HeadSample& image);

}  // namespace tsv::fsrfg
