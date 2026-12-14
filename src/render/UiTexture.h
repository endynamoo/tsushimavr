#pragma once

// The game's UI texture as the VR UI window takes it (xr/UiWindowLayer.h; docs/VR-UI-WINDOW.md;
// the UI swarm of 2026-12-14, the owner: "We need a swarm done on the UI to properly render it
// in a VR window").
//
// The capture (feat/vr-ui-capture, render/UiWindowShared.h, its contract) gives the newest UI
// pass as two textures, the UI drawn over transparent black and over white; the window's shader
// takes its premultiplied colour and exact alpha from the two (shaders/ui_window.hlsl, the
// capture's UiPremultiplied). HeadTracking.cpp (UiCaptureNow) turns the capture's Image into this
// Meta, which is all the window's logic reads, so that logic is tested without the capture.
//
// Header only, no Windows, D3D12 or game code: tests/ui_window_selftest.cpp.

#include <cstdint>

namespace tsv::uitex {

// What the UI texture shows this frame.
enum class Kind : uint8_t {
    Unknown = 0,  // the source does not say; the window decides (xr/UiWindow.h ChooseMode)
    Hud,          // play: the HUD over the world (the capture's hudOnly)
    Menu,         // a full-screen menu, the map, a loading screen (the capture's menu)
    Empty,        // the UI pass drew nothing (or the capture is stale): show nothing
};

inline const char* KindName(Kind k) {
    switch (k) {
        case Kind::Unknown: return "unknown";
        case Kind::Hud: return "hud";
        case Kind::Menu: return "menu";
        case Kind::Empty: return "empty";
    }
    return "?";
}

// A part of the texture, 0 to 1, u to the right, v down.
struct Rect {
    float u0 = 0.0f, v0 = 0.0f, u1 = 1.0f, v1 = 1.0f;
};

// No rect: outside the texture, so it covers nothing (the window's shader tests p >= r.xy).
inline constexpr Rect kNoRect{2.0f, 2.0f, 2.0f, 2.0f};

inline bool Empty(const Rect& r) {
    return !(r.u1 > r.u0) || !(r.v1 > r.v0) || r.u0 >= 1.0f || r.v0 >= 1.0f || r.u1 <= 0.0f ||
           r.v1 <= 0.0f;
}

// Clamped into the texture; an empty or bad rect (NaN) ends as kNoRect.
inline Rect Clamped(Rect r) {
    auto c = [](float v) { return v >= 0.0f ? (v <= 1.0f ? v : 1.0f) : 0.0f; };  // NaN: 0
    r.u0 = c(r.u0);
    r.v0 = c(r.v0);
    r.u1 = c(r.u1);
    r.v1 = c(r.v1);
    return Empty(r) ? kNoRect : r;
}

struct Meta {
    bool valid = false;         // there is a UI texture this frame
    Kind kind = Kind::Unknown;
    uint32_t width = 0;         // the texture's size in pixels
    uint32_t height = 0;
    bool matte = false;         // two textures, over black and over white (the capture's)
    bool premultiplied = true;  // one texture: its colour is already multiplied by alpha
    bool hasSubtitles = false;  // the source found the subtitles' band
    Rect subtitles = kNoRect;   // the band, when it did
    uint64_t number = 0;        // the capture's image number (a new one each pass)
    uint64_t gameFrame = 0;     // the game frame it came from (for the log)
};

}  // namespace tsv::uitex
