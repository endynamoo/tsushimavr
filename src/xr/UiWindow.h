#pragma once

// The VR UI window (ui_window.txt; docs/VR-UI-WINDOW.md; the owner, 2026-12-14: "We need a
// swarm done on the UI to properly render it in a VR window"): the game's UI, captured alone
// (render/UiWindowShared.h, feat/vr-ui-capture; render/UiTexture.h is what this reads), on an
// OpenXR layer of its own with its own swapchain, placed for comfort:
//
//   - a full-screen menu, the map, a loading screen, a cutscene's subtitles (out of play): on
//     the floating screen's own cylinder (xr/FloatingUi.h: world-locked where the head looked
//     when it opened, curved, floating_screen.txt's numbers), layered just over it. The capture
//     (`menus=window`, its default) gives the screen the world without the UI, so the UI is on
//     the window only, at the screen's very place: never twice, never beside its backdrop. The
//     recenter (the right stick's hold) places the screen, and so the window, in front again;
//   - the HUD in play: a band low in view that follows the body lazily (hud.txt's distance,
//     tilt, threshold, reanchor, smooth and follow_pitch, xr/HudLayout.h Anchor), with the whole
//     UI on it: the HUD's quads and the eyes' world UI (xr/WorldUi.h) are left out meanwhile
//     (`hud_hole` leaves the band's middle to the eyes instead);
//   - the subtitles' strip, when the source finds the band: low and in the middle, readable,
//     following the head's turn a little sooner than the HUD.
//
// In play the band takes the HUD quads' place (xr/HudLayer.h), so the HUD is not shown twice.
// `stub` (no capture yet) shows a test card instead, to check the placement in the headset.
//
// ui_window.txt is EXPERIMENTAL and opt-in until seen in the headset: without the file the
// headset is as before. The capture reads its words at start (`scale=1|2`, `menus=window|screen`);
// the window reads these too, once a second: `stub`, `menus=screen` (no menu window: the screen
// keeps its whole image), and "name = number" lines (Parse). '#' or ';' starts a comment.
//
// No game, D3D12 or OpenXR code here: tests/ui_window_selftest.cpp. OpenXR axes: -Z ahead, +Y
// up, metres.

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include "render/UiTexture.h"
#include "xr/FloatingUi.h"
#include "xr/HudLayout.h"

namespace tsv::uiwindow {

inline constexpr float kPi = 3.14159265f;
inline constexpr float kDeg = kPi / 180.0f;

struct Settings {
    bool stub = false;          // a test card instead of the capture (placement checks)
    bool menus = true;          // a menu's UI on the window (`menus=screen`: the screen keeps it)
    bool hud = true;            // the HUD band in play (0: the HUD's quads as before)
    bool subtitles = true;      // the subtitles' strip, when the band is found
    // The HUD band (its distance and following are hud.txt's).
    float hudWidth = 64.0f;     // degrees across
    float hudDrop = 8.0f;       // degrees below hud.txt's tilt
    // The band's middle left to the eyes' world UI (xr/WorldUi.h: the prompts where the game puts
    // them, out of a fight): the share of each side the band keeps. 0 (the default): the band has
    // the whole UI and the eyes draw none of it (EyesLeaveUi), so nothing is shown twice.
    float hudHole = 0.0f;
    // The subtitles' strip.
    float subtitleDistance = 1.6f;  // m
    float subtitleSize = 64.0f;     // degrees the whole image would be at the strip's scale
    float subtitleDrop = 20.0f;     // degrees below the horizon
    float subtitleFollow = 12.0f;   // degrees turned before it comes back in front
    float opacity = 1.0f;           // 0.2 to 1
};

inline float Clamp(float v, float lo, float hi) { return v >= lo ? (v <= hi ? v : hi) : lo; }

inline Settings Valid(Settings s) {
    s.hudWidth = Clamp(s.hudWidth, 20.0f, 110.0f);
    s.hudDrop = Clamp(s.hudDrop, -30.0f, 40.0f);
    s.hudHole = Clamp(s.hudHole, 0.0f, 0.5f);
    s.subtitleDistance = Clamp(s.subtitleDistance, 0.6f, 4.0f);
    s.subtitleSize = Clamp(s.subtitleSize, 20.0f, 110.0f);
    s.subtitleDrop = Clamp(s.subtitleDrop, 0.0f, 50.0f);
    s.subtitleFollow = Clamp(s.subtitleFollow, 3.0f, 90.0f);
    s.opacity = Clamp(s.opacity, 0.2f, 1.0f);
    return s;
}

inline Settings Parse(const std::string& text) {
    Settings s;
    size_t start = 0;
    while (start <= text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(start, end - start);
        start = end + 1;
        const size_t comment = line.find_first_of("#;");
        if (comment != std::string::npos) line.resize(comment);
        for (char& c : line) {
            if (c == '=' || c == ':' || c == '\t' || c == '\r') c = ' ';
            if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        }
        char name[32] = {};
        char word[32] = {};
        if (std::sscanf(line.c_str(), "%31s %31s", name, word) < 1) continue;
        // The capture's words and the bare ones.
        if (!std::strcmp(name, "stub") && !word[0]) s.stub = true;
        if (!std::strcmp(name, "menus") && !std::strcmp(word, "screen")) s.menus = false;
        if (!std::strcmp(name, "menus") && !std::strcmp(word, "window")) s.menus = true;
        float value = 0.0f;
        if (std::sscanf(line.c_str(), "%31s %f", name, &value) != 2) continue;
        if (!std::strcmp(name, "stub")) s.stub = value != 0.0f;
        else if (!std::strcmp(name, "menus")) s.menus = value != 0.0f;
        else if (!std::strcmp(name, "hud")) s.hud = value != 0.0f;
        else if (!std::strcmp(name, "subtitles")) s.subtitles = value != 0.0f;
        else if (!std::strcmp(name, "hud_width")) s.hudWidth = value;
        else if (!std::strcmp(name, "hud_drop")) s.hudDrop = value;
        else if (!std::strcmp(name, "hud_hole")) s.hudHole = value;
        else if (!std::strcmp(name, "subtitle_distance")) s.subtitleDistance = value;
        else if (!std::strcmp(name, "subtitle_size")) s.subtitleSize = value;
        else if (!std::strcmp(name, "subtitle_drop")) s.subtitleDrop = value;
        else if (!std::strcmp(name, "subtitle_follow")) s.subtitleFollow = value;
        else if (!std::strcmp(name, "opacity")) s.opacity = value;
    }
    return Valid(s);
}

// --- Which window this frame --------------------------------------------------------------

enum class Mode : uint8_t { Hidden = 0, Menu, Hud };

inline const char* ModeName(Mode m) {
    switch (m) {
        case Mode::Hidden: return "hidden";
        case Mode::Menu: return "menu (on the floating screen's cylinder)";
        case Mode::Hud: return "hud (a band low in view, lazy follow)";
    }
    return "?";
}

struct Inputs {
    bool enabled = false;     // ui_window.txt is there
    bool play = false;        // the eyes show the game from the head (not the floating screen)
    bool screenFromHead = false;  // the screen shows an image from the head, its UI and all
                                  // (flat_ui.txt, a game menu screen in play)
    bool cover = false;       // the mod's black (the boot, a fade to black)
    bool inGameMenu = false;  // the mod's own VR menu has the hands (the HUD gives way)
    uitex::Meta meta;         // the capture's, this frame
};

// The kind the window shows: the capture's when it says, else by where the eyes are.
inline uitex::Kind KindFor(const Inputs& in, bool stub) {
    if (!stub && in.meta.valid && in.meta.kind != uitex::Kind::Unknown) return in.meta.kind;
    return in.play ? uitex::Kind::Hud : uitex::Kind::Menu;
}

// The mode, with the reason for the log.
inline Mode ChooseMode(const Settings& s, const Inputs& in, const char** reason) {
    const char* dummy = nullptr;
    if (!reason) reason = &dummy;
    if (!in.enabled) {
        *reason = "ui_window.txt is not there";
        return Mode::Hidden;
    }
    if (in.cover) {
        *reason = "the mod's black is up";
        return Mode::Hidden;
    }
    if (!s.stub && !in.meta.valid) {
        *reason = "no UI image from the capture";
        return Mode::Hidden;
    }
    const uitex::Kind kind = KindFor(in, s.stub);
    if (kind == uitex::Kind::Empty) {
        *reason = "the game drew no UI (or the capture is stale)";
        return Mode::Hidden;
    }
    if (!in.play) {
        // The screen shows an image from the head with its UI in it: nothing to add.
        if (in.screenFromHead) {
            *reason = "the screen shows the game's image with its UI (the game waits)";
            return Mode::Hidden;
        }
        if (!s.menus) {
            *reason = "menus=screen (the screen keeps its whole image)";
            return Mode::Hidden;
        }
        *reason = kind == uitex::Kind::Menu ? "a menu, the map, a load or a cutscene"
                                            : "out of play";
        return Mode::Menu;
    }
    // In play everything the UI drew goes on the band (a menu flag in play is a frame's lag).
    if (!s.hud) {
        *reason = "hud = 0 (the HUD's quads as before)";
        return Mode::Hidden;
    }
    if (in.inGameMenu) {
        *reason = "the mod's VR menu is up (the HUD gives way)";
        return Mode::Hidden;
    }
    *reason = "play";
    return Mode::Hud;
}

// The HUD's quads are left out under the HUD band.
inline bool ReplacesHudQuads(Mode m) { return m == Mode::Hud; }
// The eyes' world UI (xr/WorldUi.h) is left out under a band that has the whole UI (no hole).
inline bool EyesLeaveUi(Mode m, const Settings& s) { return m == Mode::Hud && !(s.hudHole > 0.0f); }

// The test card's subtitles band, where the game puts its own.
inline constexpr uitex::Rect kStubSubtitles{0.2f, 0.84f, 0.8f, 0.95f};

// The subtitles' band this frame, or kNoRect: in the HUD band only (on the screen they stay with
// the rest of the UI, at the screen's place).
inline uitex::Rect SubtitleRect(const Settings& s, Mode m, const uitex::Meta& meta) {
    if (m != Mode::Hud || !s.subtitles) return uitex::kNoRect;
    if (s.stub) return kStubSubtitles;
    if (!meta.valid || !meta.hasSubtitles) return uitex::kNoRect;
    return uitex::Clamped(meta.subtitles);
}

// The HUD band's hole: the middle, which the eyes show out of a fight (xr/WorldUi.h).
inline uitex::Rect HudHole(const Settings& s, Mode m) {
    if (m != Mode::Hud || !(s.hudHole > 0.0f)) return uitex::kNoRect;
    return uitex::Clamped({s.hudHole, s.hudHole, 1.0f - s.hudHole, 1.0f - s.hudHole});
}

// --- Where -------------------------------------------------------------------------------

// The recenter's count, watched: true once for each recenter after the first look.
struct RecenterWatch {
    uint64_t last = 0;
    bool seen = false;
    bool Changed(uint64_t count) {
        const bool changed = seen && count != last;
        last = count;
        seen = true;
        return changed;
    }
};

// The HUD band: hud.txt's anchor (lazy follow), the band `hudDrop` below its tilt, hudWidth
// degrees across. aspect: the image's height over its width.
inline hud::Quad HudQuad(const Settings& s, const hud::Settings& h, const hud::Anchor& a,
                         const float head[3], float aspect) {
    hud::Quad q = hud::PlaceAt(h.distance, a.yaw, a.pitch + (h.tilt - s.hudDrop) * kDeg, head);
    q.width = 2.0f * h.distance * std::tan(0.5f * s.hudWidth * kDeg);
    q.height = q.width * aspect;
    return q;
}

// The subtitles' anchor's numbers: its own follow, on the yaw only (it stays low whatever the
// head's pitch), a little quicker than the HUD's.
inline hud::Settings SubtitleFollow(const Settings& s) {
    hud::Settings f;
    f.threshold = s.subtitleFollow;
    f.reanchor = 1.5f;
    f.smooth = 0.3f;
    f.followPitch = false;
    return f;
}

// The subtitles' strip: the band `r` of the image at subtitleSize degrees for the whole image,
// subtitleDrop below the horizon, subtitleDistance away. aspect: the image's height over width.
inline hud::Quad SubtitleQuad(const Settings& s, const hud::Anchor& a, const float head[3],
                              float aspect, const uitex::Rect& r) {
    hud::Quad q = hud::PlaceAt(s.subtitleDistance, a.yaw, -s.subtitleDrop * kDeg, head);
    const float du = r.u1 - r.u0, dv = r.v1 - r.v0;
    const float whole = 2.0f * s.subtitleDistance * std::tan(0.5f * s.subtitleSize * kDeg);
    q.width = whole * (du > 0.0f ? du : 0.0f);
    q.height = whole * aspect * (dv > 0.0f ? dv : 0.0f);
    return q;
}

// --- The window's image ------------------------------------------------------------------

// The swapchain: the image on top, at the UI's own shape (docs/VR-UI-WINDOW.md 3.3: never assume
// 16:9; the owner's UI is 2688 x 2880), the subtitles' strip below it (kStripHeight), so one
// swapchain serves both layers. At most kMaxWidth wide (about 33 pixels a degree on a 62 degree
// screen, past a headset's ~21) and kMaxHeight tall.
inline constexpr uint32_t kMaxWidth = 2048;
inline constexpr uint32_t kMaxHeight = 2560;
inline constexpr uint32_t kMinSide = 64;
inline constexpr uint32_t kStripHeight = 256;

struct Extent {
    uint32_t width = 0;
    uint32_t height = 0;  // the image's; the swapchain is height + kStripHeight
};

// The image's part of the swapchain for a UI of w x h pixels (16:9 when unknown).
inline Extent ImageExtent(uint32_t w, uint32_t h) {
    if (!w || !h) {
        w = 1920;
        h = 1080;
    }
    const double aspect = static_cast<double>(h) / static_cast<double>(w);
    double width = w < kMaxWidth ? w : kMaxWidth;
    double height = width * aspect;
    if (height > kMaxHeight) {
        height = kMaxHeight;
        width = height / aspect;
    }
    Extent e;
    e.width = width < kMinSide ? kMinSide : static_cast<uint32_t>(width + 0.5);
    e.height = height < kMinSide ? kMinSide : static_cast<uint32_t>(height + 0.5);
    return e;
}

// Whether a swapchain made for `have` serves an image needing `want` (made again when not: the
// UI's size changed, as resolution.txt or scale=2 do at a restart). Within 2% and 8 pixels.
inline bool Serves(const Extent& have, const Extent& want) {
    auto within = [](uint32_t a, uint32_t b) {
        const uint32_t d = a > b ? a - b : b - a;
        return d <= 8 || static_cast<double>(d) <= 0.02 * static_cast<double>(a > b ? a : b);
    };
    return have.width && have.height && within(have.width, want.width) && within(have.height, want.height);
}

// The strip's pixels for a band of the image: as wide as the strip lets it be at the band's own
// shape (aspect: the image's height over width), centred in `width`; fills w and h.
inline void StripExtent(const uitex::Rect& r, float aspect, uint32_t width, uint32_t* w, uint32_t* h) {
    const float du = r.u1 - r.u0, dv = r.v1 - r.v0;
    *w = 0;
    *h = 0;
    if (uitex::Empty(r) || !(du > 0.0f) || !(dv > 0.0f) || !(aspect > 0.0f) || !width) return;
    const float shape = du / (dv * aspect);  // the band's width over its height, in pixels
    float fw = static_cast<float>(width), fh = fw / shape;
    if (fh > static_cast<float>(kStripHeight)) {
        fh = static_cast<float>(kStripHeight);
        fw = fh * shape;
    }
    *w = fw < 1.0f ? 1u : static_cast<uint32_t>(fw);
    *h = fh < 1.0f ? 1u : static_cast<uint32_t>(fh);
}

// The image's pixels per degree on the window, for the log (a headset shows ~20).
inline float PixelsPerDegree(uint32_t pixels, float degrees) {
    return degrees > 0.0f ? static_cast<float>(pixels) / degrees : 0.0f;
}

// Whether the shader decodes the UI's colours (docs/VR-UI-WINDOW.md 3.3): the capture's textures
// are display-coded UNORM; written into an sRGB swapchain (the compositor blends in linear) they
// are unpremultiplied, decoded and premultiplied again, else antialiased edges get dark fringes.
inline bool DecodeFor(bool swapchainSrgb, bool sourceSrgbView) { return swapchainSrgb && !sourceSrgbView; }

}  // namespace tsv::uiwindow
