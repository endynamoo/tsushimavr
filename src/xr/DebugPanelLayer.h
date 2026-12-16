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

#include <cstdint>
#include <string>

#include "xr/BannerArt.h"

// The debug panel in the headset (debug/DebugPanel.h says what it shows; debug_panel.txt turns
// it on, read again once a second). A quad layer of its own, its pixels drawn on the CPU and
// copied into its swapchain after xrEndFrame: the text 5 times a second, the graph every frame.
// The XR thread only, besides NoteGamePresent.
namespace tsv::feature {
class Feature;
}

namespace tsv::xr::debugpanellayer {

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P6): Update after
// each xrEndFrame (XR thread).
feature::Feature& TableRow();

// After the session: keeps what it needs; the swapchain and the rest are made when the panel is
// first on. `queue` is the session's queue.
void Init(ID3D12Device* device, ID3D12CommandQueue* queue, XrSession session, DXGI_FORMAT format,
          const std::wstring& dir);

// The game's present thread, once a present: its frame time for the graph and its rate.
void NoteGamePresent(uint32_t width, uint32_t height);

// What the XR thread knows this frame.
struct Frame {
    bool rendered = false;      // a frame was given to the headset
    bool pair = false;          // a matched pair was shown (native or alternating)
    bool reprojected = false;   // both eyes made from one image and its depth
    uint64_t displayPeriodNs = 0;  // XrFrameState::predictedDisplayPeriod
    uint32_t eyeWidth = 0, eyeHeight = 0;
};

// After xrEndFrame (off the frame's critical path: the next xrWaitFrame absorbs it): reads the
// switch, draws, and copies into the panel's swapchain.
void Update(const Frame& frame);

// The quad for this frame, if the panel is on and has an image: head is the point between the
// eyes, headOrientation the head's (x, y, z, w), both in `space`.
bool Layer(XrSpace space, const float head[3], const float headOrientation[4],
           XrCompositionLayerQuad* quad);

// Both stick clicks together (xr/StickChord.h): shows or hides it, kept in debug_panel.txt
// (`hidden`), so the next run starts as it was left. XR thread.
void ToggleShown();

void Destroy();

// Any thread: a message the player must read, on this layer straight ahead and larger
// (debugpanel::DrawAlert), whether debug_panel.txt is on or not; for `ms` of it in the headset
// (0: until the game closes). A later call replaces it. Not in safe mode (no layer).
void ShowAlert(const std::string& title, const std::string& body, uint64_t ms);

// Any thread: the current alert taken down (the panel's own text again) if its title is `title`;
// any other alert is left. An alert whose time is over is never shown again either way.
void ClearAlert(const std::string& title);

// Any thread: a short line (a new item: game/ItemBanner.h) on a strip of its own at `yawDeg`
// left of the view's centre and `pitchDeg` up (negative: down), for `ms` of it in the headset,
// whether debug_panel.txt is on or not; the panel stays as it is. Not in safe mode (no layer).
// A one-shot (xr/BannerLayout.h Queue): while another one-shot or a prompt is up it waits its
// turn (the same text once); its text is fitted to up to three rows (a title, then the detail).
// With vr_ui.txt on, its place is the left band (BannerLayout.h PlaceLeft), not yawDeg/pitchDeg.
// `kind`: its seal and colours in the ink look (xr/BannerArt.h, vr_ui.txt `style ink`); Auto: from
// its words (BannerArt.h Classify).
void ShowBanner(const std::string& text, uint64_t ms, float yawDeg, float pitchDeg,
                bannerart::Kind kind = bannerart::Kind::Auto);

// Any thread: the same strip as a running readout (game/ResolveHud.h: Resolve in real time): a
// new text, its place kept while it is up (no jump), `ms` more of it from now; the old text stays
// in the headset until the new one is drawn. False (nothing done) while a ShowBanner banner (a
// new item) is in its time, a one-shot waits, or a prompt holds the strip.
// `size`: the strip's (BannerSize); TwoRows takes up to two lines split at '\n' (debug/DebugPanel.h
// kTwoRowBanner: the training yard's coach, kept at its own place). Line texts are fitted to up to
// three rows like ShowBanner's, in the left band with vr_ui.txt on.
// `use` Prompt (R11: LOW HEALTH, DOWNED): holds the strip while it is asked; a one-shot that was
// up comes back after it, the readouts (Ki, Resolve) wait (they swapped with it every 250 ms).
enum class BannerSize : uint8_t { Line, TwoRows };
enum class BannerUse : uint8_t { Readout, Prompt };
bool UpdateBanner(const std::string& text, uint64_t ms, float yawDeg, float pitchDeg,
                  BannerSize size = BannerSize::Line, BannerUse use = BannerUse::Readout,
                  bannerart::Kind kind = bannerart::Kind::Auto);

// The banner's quad for this frame, while it is in its time (as Layer). XR thread. None while the
// in-game VR menu is up (it covers the left band): a banner asked then (the war table's
// "Tracking: <tale>") starts its time when the menu closes.
bool BannerLayer(XrSpace space, const float head[3], const float headOrientation[4],
                 XrCompositionLayerQuad* quad);

// Any thread: how long the current alert has been in the headset (ms), 0 before it showed.
uint64_t AlertShownMs();

}  // namespace tsv::xr::debugpanellayer
