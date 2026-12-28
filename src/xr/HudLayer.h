#pragma once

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

#include "xr/GameHud.h"
#include "xr/HudLayout.h"

// The game's HUD on quads of its own in front of the player (HudLayout.h says why and
// how). On in play with the floating UI (FloatingUi.h; no_floating_ui.txt turns it off), or
// with hud.txt; hud.txt's numbers are read again when it is saved. All of it runs on the
// headset's render thread.
namespace tsv::xr::hudlayer {

// After the session and the eye swapchains: a swapchain of its own and a pipeline. Safe to
// call once; false (and the HUD stays off) if anything fails.
bool Create(ID3D12Device* device, XrSession session, DXGI_FORMAT format, uint32_t eyeWidth,
            uint32_t eyeHeight, const std::wstring& dir);

// Whether the floating UI is on (the XR thread says so when no_floating_ui.txt changes).
void SetFloating(bool on);

// vr_ui.txt, hud.txt and game_hud.txt looked at (once a second) and read again when they change,
// whether or not the HUD is drawn: call every frame from the XR thread.
void Poll();

// Whether the HUD is shown: the floating UI is on, or hud.txt is there (looked at once a
// second; the numbers are read again when it changes).
bool Wanted();

// Draws the edges of the game's image (an SRV in the heap that is already set on the list)
// into the HUD's image. Call while recording the headset's frame; then Release() after the
// list was executed, whether or not anything was drawn.
// With haveBeforeUi, source and beforeUi are the game's UI target from after and from before
// its UI pass of one game frame (render/HudSplit.h): then only what the UI drew is kept.
// Without them, source is the game's image, and pass it again as beforeUi.
// promptShare: the prompt line's share (xr/WorldUi.h PromptShare); above 0, with the parts and
// the pair, it is drawn and Layers gives its quad too. tint: the image's hit tint guard
// (capture::Frame::tint: colour and level; null or level 0 for none). neutralUi: a see-through
// grey UI's world kept off the quads (capture::Frame::neutralUi, xr/HudLayout.h NeutralUi).
bool Record(ID3D12GraphicsCommandList* list, ID3D12DescriptorHeap* heap,
            D3D12_GPU_DESCRIPTOR_HANDLE source, D3D12_GPU_DESCRIPTOR_HANDLE beforeUi,
            bool haveBeforeUi, float promptShare, const float* tint = nullptr,
            bool neutralUi = false);
void Release();

// The headset frame sent with the images drawn before (xr/EyeRedraw.h). NewDrawing: a frame is
// drawn anew (before Record, whether or not that is called). Keep, in place of Record and Release: the
// HUD's last image, when the last drawing made one, is shown again by Layers. Lingering: the quad is
// fading by its own clock (vr_ui.txt hud_linger), so its image changes without a new game image.
void NewDrawing();
void Keep();
bool Lingering();

// hud.txt snapshot (xr/HudSnapshot.h): the runtime's image Record drew this frame (in
// RENDER_TARGET, until Release), or null when nothing was drawn; `chain` (optional) gets the
// HUD's swapchain either way. Chain: the HUD's swapchain (XR_NULL_HANDLE without one).
ID3D12Resource* DrawnImage(XrSwapchain* chain = nullptr);
XrSwapchain Chain();

// hud.txt's numbers as last read (the defaults without it).
const hud::Settings& CurrentSettings();

// The game's image size (capture::Frame width and height), before Wanted: vr_ui.txt's
// `hud_texture sharp` makes the HUD's image at that size (R6). Any thread.
void SetGameSize(uint32_t width, uint32_t height);

// The player is in a fight (worldui::FightHold, HeadTracking.cpp WorldUiShare): with vr_ui.txt's
// fight turn (hud::Settings::fightTurn) the HUD's anchor holds still then. Any thread.
void SetFight(bool fight);

// The headset for the single flat quad (xr/HudSingle.h): the runtime's recommended eye size, the
// eye image's size and each view's fov angles {left, right, up, down} (radians, XrFovf). Called each
// located frame from the XR thread; taken (and logged) once a session, the first time it is usable.
void SetHeadset(uint32_t recommendedWidth, uint32_t recommendedHeight, uint32_t eyeWidth, uint32_t eyeHeight,
                const float fov0[4], const float fov1[4]);

// game_hud.txt (xr/GameHud.h): on, minimal or off; looked at once a second and logged when it
// changes. Layers leaves out the quads the mode drops; the eyes' pass asks EyesShown.
gamehud::Mode GameHudMode();

// A card is held on the HUD now (the card detection: hud::kCrossCard in the last Record), for
// flat_ui.txt (xr/FlatUi.h). XR thread.
bool CardHeld();

// The game's UI over the eye being drawn (xr/WorldUi.h): the eye's target, viewport and scissor
// are already set on the list; `viewport` is that viewport (moved for native stereo or a made
// frame): the area's name and the pick-ups are drawn again in narrower viewports inside it
// (game_hud.txt top_band_down, top_right_in: xr/HudMoves.h), and it is set again after. `after`
// and `before` are the UI target from after and before its UI pass of the eye's own image;
// `weight` the UI's share (0 draws nothing); `mode` worldui::EyesMode. The list's root signature
// and pipeline are changed. False when nothing was drawn (its pipeline is made the first time; a
// failure leaves the eyes clean).
bool RecordEyes(ID3D12GraphicsCommandList* list, ID3D12DescriptorHeap* heap,
                D3D12_GPU_DESCRIPTOR_HANDLE after, D3D12_GPU_DESCRIPTOR_HANDLE before,
                float weight, float mode, const D3D12_VIEWPORT& viewport);

// The quads for this frame, if Record drew into the HUD's image: head is the point between
// the eyes, headOrientation the head's (x, y, z, w), both in `space`; imageTanH/V the game
// image's. Fills up to maxQuads (hud::kParts for the parts, one more for the prompt line while
// it is drawn, hud::kMostQuads in all; with fewer than kParts, the band's one) and returns how
// many; 0 when nothing was drawn.
int Layers(XrSpace space, const float head[3], const float headOrientation[4],
           float imageTanH, float imageTanV, XrCompositionLayerQuad* quads, int maxQuads);

void Destroy();

}  // namespace tsv::xr::hudlayer
