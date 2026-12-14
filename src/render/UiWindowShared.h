#pragma once

// vr-ui-capture: what the UI capture (render/UiCapture.cpp) gives the VR window
// (feat/vr-ui-layer). The contract between the two; the capture's rules are in
// render/UiCaptureRules.h, why it is exact there too.
//
// The game's UI alone, every UI pass it draws (the HUD, prompts, full-screen menus, the map,
// subtitles, loading screens), as TWO textures of the mod's own:
//   black: the UI drawn over transparent black: its rgb is the UI's premultiplied colour;
//   white: the UI drawn over white: 1 - mean(white.rgb - black.rgb) is its alpha.
// Both are the game's UI target's format (R8G8B8A8_UNORM in the traces; read `format`), its size
// times `scale`. The window's pixel shader samples both at the same uv and unmattes:
//
//     float4 UiPremultiplied(Texture2D black, Texture2D white, SamplerState s, float2 uv) {
//         float3 b = black.Sample(s, uv).rgb;
//         float3 w = white.Sample(s, uv).rgb;
//         float a = saturate(1.0 - dot(saturate(w - b), float3(1.0, 1.0, 1.0) / 3.0));
//         return float4(min(saturate(b), a), a);   // premultiplied: blend ONE, INV_SRC_ALPHA
//     }
//
// (uicapture::Unmatte in UiCaptureRules.h is the same on the CPU, and is tested.)
//
// Threads and the GPU: Acquire is for one thread (the XR thread). It returns the newest image the
// GPU has finished, and holds it until the next call; the caller's GPU work reading the previous
// one must be complete by then (as capture::Acquire). The textures rest in COMMON: move them to
// PIXEL_SHADER_RESOURCE in your list and back to COMMON before it closes (or rely on the implicit
// promotion and decay of a read). They are on the game's device; make your own SRVs.
//
// The world without the UI: with ui_window.txt there, the eye images (capture::Frame's slot) are the
// world from before the UI pass in the head's view (as today, HudSplitRules.h CleanWorld) and, with
// `menus=window`, in a menu's image too (Frame::clean says so for each image). So the UI is in the
// window only, never twice. When an image had no capture, it keeps its UI (Frame::clean false):
// the window should then hide its UI (Image::number stops changing; `stale` says so).

#include <cstdint>

struct ID3D12Resource;

namespace tsv::uiwindow {

struct Image {
    ID3D12Resource* black = nullptr;  // null for an empty pass: the game drew no UI
    ID3D12Resource* white = nullptr;
    uint32_t width = 0;   // the textures' size (the game's UI target times scale)
    uint32_t height = 0;
    uint32_t format = 0;  // DXGI_FORMAT of both
    uint32_t scale = 1;
    uint64_t number = 0;  // a new number for each new image
    uint64_t frame = 0;   // probe::FrameIndex() of the game frame that drew it
    // A full-screen menu, the map or a loading screen is up: the image this UI belongs to was not
    // rendered from the head (capture::RenderedView::vr false; floatui::Why says which). The window
    // shows it as a big screen. False: the HUD over the world (`hudOnly`).
    bool menu = false;
    bool hudOnly = false;
    bool empty = false;   // the game's UI pass drew nothing (the HUD faded out): show nothing
    // No new image for over 250 ms while the game presents (a pass missed, the capture stopped): the
    // eyes then have the UI in them again (Frame::clean false), so the window should hide this.
    bool stale = false;
    uint32_t draws = 0;       // the pass's draws
    uint32_t fullscreen = 0;  // of them, full-screen triangles (a wash, a backdrop)
    explicit operator bool() const { return number != 0; }
};

// ui_window.txt was in the game folder at start and the capture has not been turned off by a
// fault. Any thread.
bool Enabled();

// XR thread: the newest finished image (see above), or false when there has never been one.
bool Acquire(Image* out);

}  // namespace tsv::uiwindow
