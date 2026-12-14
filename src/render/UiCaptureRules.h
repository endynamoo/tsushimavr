#pragma once

// vr-ui-capture: the rules of the UI capture (render/UiCapture.h), with no D3D12 calls, so that
// they can be tested on their own (tests/ui_capture_selftest.cpp).
//
// The owner, 2026-12-14: "We need a swarm done on the UI to properly render it in a VR window."
// The window (feat/vr-ui-layer) needs the game's UI ALONE, with its alpha, not the image with
// the UI on it. The HUD split (render/HudSplit.h) gives the UI target from before and after the
// UI pass; from one background alone a pixel's colour and its coverage cannot both be told
// (after = ui + (1 - a) * before: two unknowns, one image), which is why the HUD's quads guess
// with a mask (xr/HudLayout.h MaskPixel) and drop dark UI.
//
// How it is exact instead: each draw of the UI pass (all ~140 of them, the trace of 2026-12-10:
// `blend 1 5 6 1 / 5 6 1` (SRC_ALPHA, INV_SRC_ALPHA) and `blend 1 2 6 1 / 2 6 1` (ONE,
// INV_SRC_ALPHA), both channels and alpha written) is drawn twice more, right after the game's
// own, into two targets of the mod's own: one cleared to transparent black, one to white, each
// with a depth-stencil of its own that gets the same clears and draws as the game's UI depth.
// For any blend whose result is linear in what is under it (out = f(src) + g(src) * dst: both of
// the game's, an opaque draw, a multiply), the black target holds the UI's premultiplied colour
// and white - black is how much of the background shows through:
//     black = U,  white = U + T  ->  colour = U,  alpha = 1 - T
// The game's own image is not changed: its draws go where they went; the mod's draws only change
// which targets are bound between them, and bind the game's back (from the mod's own copy of its
// views, made at the game's bind: the game reuses view slots).

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>

namespace tsv::uicapture {

// ---------------------------------------------------------------- ui_window.txt
//
// Nothing without the file (not shipped until seen in the headset); read once at start. Words,
// one a line:
//   scale=1|2     the mod's targets at the game's size or twice it (sharper edges and text where
//                 the game's glyphs are finer than the screen; 4x the memory: about 0.7 GB at
//                 2560x1440). Default 1.
//   menus=window  (default) a menu, the map or a loading screen: the floating screen gets the
//                 world without the UI as well, the UI only in the window;
//   menus=screen  the floating screen keeps the whole image (today's), the window the UI too.
struct Config {
    bool on = false;
    int scale = 1;
    bool menusInWindow = true;
};

inline std::string Trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
    return s.substr(a, b - a);
}

// `there`: the file was in the game folder at start. Unknown words are ignored (logged by the
// caller from `unknown`).
inline Config ParseConfig(bool there, const std::string& text, int* unknown = nullptr) {
    Config c;
    c.on = there;
    int bad = 0;
    size_t at = 0;
    while (at <= text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        std::string line = Trim(text.substr(at, end - at));
        at = end + 1;
        if (line.empty() || line[0] == '#') continue;
        if (line == "scale=1") {
            c.scale = 1;
        } else if (line == "scale=2") {
            c.scale = 2;
        } else if (line == "menus=window") {
            c.menusInWindow = true;
        } else if (line == "menus=screen") {
            c.menusInWindow = false;
        } else if (line == "on") {
            // the file alone is on; the word is allowed
        } else {
            ++bad;
        }
        if (end == text.size()) break;
    }
    if (unknown) *unknown = bad;
    return c;
}

// ---------------------------------------------------------------- the matte

inline float Clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }

// One pixel of the two targets to the UI's premultiplied colour and alpha (out[0..3]). The
// shader of the window (shaders/ui_unmatte, in UiWindowShared.h) does the same. The colour is
// held to the alpha: a premultiplied colour brighter than its alpha would add light.
inline void Unmatte(const float black[3], const float white[3], float out[4]) {
    const float t = (Clamp01(white[0] - black[0]) + Clamp01(white[1] - black[1]) +
                     Clamp01(white[2] - black[2])) / 3.0f;
    const float a = Clamp01(1.0f - t);
    for (int i = 0; i < 3; ++i) out[i] = std::min(Clamp01(black[i]), a);
    out[3] = a;
}

// What a draw with one of the game's UI blends leaves over a background `dst` (one channel),
// with source colour c and alpha a: SRC_ALPHA/INV_SRC_ALPHA (straight) or ONE/INV_SRC_ALPHA
// (premultiplied). For the self-test: the matte must give back what the game drew.
inline float BlendStraight(float c, float a, float dst) { return c * a + dst * (1.0f - a); }
inline float BlendPremultiplied(float c, float a, float dst) { return c + dst * (1.0f - a); }

// ---------------------------------------------------------------- the ring

// The mod's targets, a ring: one entry is written by a UI pass, others wait to be shown or are
// held by the window (UiWindowShared.h Acquire) while its GPU reads them.
inline constexpr int kRing = 4;

struct Entry {
    uint64_t number = 0;     // 0: never written
    uint64_t frame = 0;      // probe::FrameIndex() when its pass started
    bool recording = false;  // a game list is drawing into it (its pass has not ended)
    bool done = false;       // its pass ended (recorded; the GPU may not have run it yet)
    bool empty = false;      // a pass that drew nothing: nothing to show (no textures read)
    bool held = false;       // the window holds it (Acquire), its GPU may be reading it
    uint64_t fence = 0;      // published at a present with this fence value; 0: not published
    bool published = false;
    uint32_t draws = 0;      // the pass's draws, each drawn twice more
    uint32_t fullscreen = 0; // of them, full-screen triangles (a wash, a menu's backdrop)
    uint32_t skipped = 0;    // draws not doubled (more than one target bound, a viewport unknown)
};

// The entry a new UI pass draws into: never one held by the window, nor one being drawn; of the
// rest the oldest. -1 when none is free (that pass is not captured; the window keeps its image).
inline int ChooseRecord(const Entry* ring, int count) {
    int best = -1;
    for (int i = 0; i < count; ++i) {
        const Entry& e = ring[i];
        if (e.held || e.recording) continue;
        if (best < 0 || e.number < ring[best].number) best = i;
    }
    return best;
}

// The entry for the image presented as presentFrame (probe::FrameIndex() at that present): the
// newest finished one recorded before it, as the HUD split's pairs (HudSplitRules.h Pick).
inline int PickForPresent(const Entry* ring, int count, uint64_t presentFrame) {
    int best = -1;
    for (int i = 0; i < count; ++i) {
        const Entry& e = ring[i];
        if (!e.number || !e.done || e.frame >= presentFrame ||
            presentFrame - e.frame >= static_cast<uint64_t>(kRing)) {
            continue;
        }
        if (best < 0 || e.number > ring[best].number) best = i;
    }
    return best;
}

// Native stereo (native_stereo.txt `on` with eyes=1, game/SyncStereoGame.h PairsPerTick): each
// tick renders, and draws its UI, twice; the window takes the UI once a tick, from the left
// eye's image (the right one's is the same UI a moment later). Alternate eyes (AER) and mono:
// each image is a tick of its own, so each is published.
inline bool PublishThisImage(bool pairsPerTick, uint64_t pair, int eye) {
    return !(pairsPerTick && pair != 0 && eye == 1);
}

// The window's pick (XR thread): the newest published entry the GPU has finished (its fence
// passed). `held` is the entry the window holds now (-1: none); it is returned again when nothing
// newer is ready, so the window always has something once anything was shown.
inline int ChooseAcquire(const Entry* ring, int count, int held, uint64_t completedFence) {
    int best = -1;
    for (int i = 0; i < count; ++i) {
        const Entry& e = ring[i];
        if (!e.published || !e.done || e.recording || !e.fence || e.fence > completedFence) continue;
        if (best < 0 || e.number > ring[best].number) best = i;
    }
    if (held >= 0 && held < count && (best < 0 || ring[best].number <= ring[held].number)) return held;
    return best;
}

// Whether the eyes and the floating screen get the world without the UI for this image
// (HudSplitRules.h CleanWorld's `headView`): the head's view as today, and with the window in use,
// a menu's image too when the window shows its UI (menus=window) and this image has a capture.
inline bool CleanView(bool headView, bool windowOn, bool menusInWindow, bool haveCapture) {
    return headView || (windowOn && menusInWindow && haveCapture);
}

// ---------------------------------------------------------------- scale

struct Viewport {
    float x = 0, y = 0, w = 0, h = 0, minDepth = 0, maxDepth = 1;
};
struct Rect {
    int32_t left = 0, top = 0, right = 0, bottom = 0;
};

inline Viewport ScaleViewport(const Viewport& v, int scale) {
    const float s = static_cast<float>(scale);
    return Viewport{v.x * s, v.y * s, v.w * s, v.h * s, v.minDepth, v.maxDepth};
}

inline Rect ScaleRect(const Rect& r, int scale) {
    return Rect{r.left * scale, r.top * scale, r.right * scale, r.bottom * scale};
}

// A draw is doubled into the mod's targets only with one render target bound (the game's UI
// binds one; the mod's targets stand in for that one), and at scale 2 only with its list's
// viewport and scissor known (the mod sets them doubled and puts the game's back).
inline bool MayDouble(uint32_t targets, int scale, bool viewportKnown, bool scissorKnown) {
    return targets == 1 && (scale == 1 || (viewportKnown && scissorKnown));
}

// ---------------------------------------------------------------- the 10 s line

inline constexpr uint64_t kLogMs = 10000;

}  // namespace tsv::uicapture
