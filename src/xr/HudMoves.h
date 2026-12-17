#pragma once

// The game's UI that the eyes show too high or too far out, drawn again lower and further in
// (game_hud.txt `top_band_down`, `top_right_in`; docs/HUD-PERIPHERAL-CUES.md 13).
//
// The owner, 2026-12-16 ~13:00, in the headset: "The UI that shows when you enter enemy territory,
// that says 'Mongol Territory' for example, needs to move down a third of the draw screen - it's too
// high and cut off." And ~14:45: "The top-right UI is too top-right: it needs to be lowered and moved
// to the left by a factor of three - just that element."
//
// Why it is cut: out of a fight the eyes get the game's UI pixels where the game drew them
// (xr/WorldUi.h): the UI image is the eye's own image, 1:1. On Quest 3 that image reaches 44 deg up
// (tan 0.966 of 2.394: the view's middle row is v 0.40), and the lenses round its corners off.
//
// Where the two are in the 2688 x 2880 image (native stereo):
//   the top band: the area's name ("KOMODA PREFECTURE", "MONGOL TERRITORY"), its rule, the
//     discovery and quest titles at the top in the middle. Measured on 16:9 at u 0.39-0.61, v
//     0.22-0.27 (bout 257, xr/HudLayout.h PopupPart). The game lays its HUD out by the image's
//     width from its edges (docs/VR-UI-SINGLE-QUAD.md 3), so at 0.93:1 it is about v 0.12-0.15
//     [calc; not yet in a snapshot]: 31 to 34 deg up, at the lenses' top rim. The rectangle takes
//     the middle 0.46 of the width (the quest tracker at the top left ends at u 0.26, UI-AUDIT.md
//     I-13) from the top edge down to v 0.20, with room for a second line;
//   the pick-ups at the right: "26x Supplies" and its ring [snap: hud_snaps 2026-12-16
//     14:36:20 to 14:37:10, six snapshots in a row: the text u 0.74-0.85, the ring u 0.87-0.97, v
//     0.30-0.40]; the UI's map at 14:31:16 has it at u 0.69-1.00, v 0.28-0.39. In the eyes that is
//     up to 53 deg right (the right eye) and 0 to 14 deg up. Nothing else of the game's HUD was at the
//     top right in the snapshots kept (14:34 to 15:10, 180 of them); "Saving..." (u 0.93-0.99, v
//     0.03, UI-AUDIT.md I-13) stays.
//
// How each is moved: the eyes' pass (hudlayer::RecordEyes) leaves the rectangle out where it is
// (shaders/hud.hlsl moveOut) and draws it once more with the eyes' viewport narrowed to its new
// place and `src` set to the rectangle: the same pixels, the same mask, only placed elsewhere. Whole
// pixels, so it stays sharp. Anything else in a rectangle (a marker in the world that passes
// through it) moves with it; the rectangles are kept to where the game's own text is.
//   top_band_down <share>  the band drawn that share of the image's height lower (0.33 by default:
//                          "a third"; the name comes to about 6 to 9 deg under the eye line);
//                          0 leaves it where the game drew it.
//   top_right_in <factor>  the pick-ups' rectangle's middle that many times nearer the view's
//                          middle (the image's middle column, the eye line's row: v 0.40 on Quest 3,
//                          from the headset's tangents), so it comes down and in together, a third
//                          as far up and a third as far right (3 by default: "a factor of three";
//                          the ring from 46 deg right to 30, "26x Supplies" from 6 to 9 deg over the
//                          eye line to 0 to 3). 1 leaves it where the game drew it. Three
//                          times its distance from the corner was not taken: the pick-ups are 0.15
//                          widths in from the right edge but 0.35 heights down from the top, so three
//                          times that from the corner is past the image's bottom. Nor the image's
//                          middle (v 0.5): it brings "26x Supplies" onto the moved area's name's rows
//                          (v 0.45-0.47), and both can be up at once.
//   region_to <u> <v>      the name of a place entered again ("KOMODA TOWN"), while it is up
//                          (game/HudNotices.h RegionKind): its rectangle's middle goes there. The game
//                          draws it at the bottom right, across the edge of the health quad's own
//                          rectangle, so half of it was on the quad and half in the eyes. 0 0 leaves it.
//   top_band_rect u0 v0 u1 v1, top_right_rect u0 v0 u1 v1   the rectangles themselves (shares of the
//                          image), for a headset run that shows an element outside its rectangle.
//
// Pure (no Windows, D3D or game code): hud_moves_selftest, which also checks shaders/hud.hlsl.

#include <cmath>
#include <cstddef>
#include <cstdio>

#include "xr/HudLayout.h"

namespace tsv::hudmoves {

// u0..u1 across, v0..v1 down, shares of the game's image.
struct Rect {
    float u0, v0, u1, v1;
};

// Measured 2026-12-17 (bout 368, the snapshot of 08:22:00, "KASHINE BAMBOO STRIKE"): the title at v
// 0.223-0.247, its diamonds at u 0.24 and 0.76, its rule from u 0.055 to 0.945. The first rectangle (v
// 0.00-0.20) ended just above it, so the title never moved (the owner: "location UI renders too high").
inline constexpr Rect kTopBand = {0.04f, 0.155f, 0.96f, 0.25f};
inline constexpr Rect kTopRight = {0.62f, 0.25f, 1.00f, 0.43f};
// A place's name, right-aligned [bout 369's recording, 08:30 to 08:44, four names]: it ends at u 0.843,
// its longest from u 0.445, v 0.926-0.956; the pips end at u 0.206, the health bar starts at v 0.972.
inline constexpr Rect kRegion = {0.39f, 0.915f, 0.849f, 0.966f};
inline constexpr float kRegionU = 0.45f, kRegionV = 0.455f;  // the moved title's rows, its short names in the middle
inline constexpr float kBandDown = 0.22f;  // shares of the image's height: the title 7 deg under the eye line
inline constexpr float kRightIn = 3.0f;
inline constexpr float kMostDown = 0.6f;
inline constexpr float kMostIn = 8.0f;
// The view's middle, where top_right_in brings the pick-ups towards: the image's middle column and
// the eye line's row (tan up over up and down: Quest 3's 0.966 and 1.428, the log of 2026-12-16).
inline constexpr float kMiddleU = 0.5f;
inline constexpr float kEyeLineV = 0.966f / (0.966f + 1.428f);

// The eye line's row from the headset's tangents (up and down, both positive); Quest 3's otherwise.
inline float EyeLineV(float tanUp, float tanDown) {
    if (!(tanUp > 0.05f) || !(tanDown > 0.05f) || !std::isfinite(tanUp) || !std::isfinite(tanDown)) return kEyeLineV;
    return tanUp / (tanUp + tanDown);
}

inline float Clamp(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

// A rectangle inside the image with some size (an even rect: 0.005 each way at least).
inline bool Valid(const Rect& r) {
    return std::isfinite(r.u0) && std::isfinite(r.v0) && std::isfinite(r.u1) && std::isfinite(r.v1) && r.u0 >= 0.0f &&
           r.v0 >= 0.0f && r.u1 <= 1.0f && r.v1 <= 1.0f && r.u1 - r.u0 >= 0.005f && r.v1 - r.v0 >= 0.005f;
}

// The words' numbers as used: a share past the most, or not a number, is held to the range; 0 (or
// under) is "not moved". top_right_in: 1 or under is "not moved".
inline float BandDown(float share) { return std::isfinite(share) ? Clamp(share, 0.0f, kMostDown) : kBandDown; }
inline float RightIn(float factor) { return std::isfinite(factor) ? Clamp(factor, 1.0f, kMostIn) : kRightIn; }

struct Move {
    bool on = false;
    Rect src{};  // where the game drew it
    Rect dst{};  // where the eyes show it (the same size)
    float du = 0.0f, dv = 0.0f;  // dst minus src
};

// `r` moved by (du, dv), held inside the image.
inline Move Shifted(const Rect& r, float du, float dv) {
    Move m;
    if (!Valid(r)) return m;
    du = Clamp(du, -r.u0, 1.0f - r.u1);
    dv = Clamp(dv, -r.v0, 1.0f - r.v1);
    m.src = r;
    m.dst = {r.u0 + du, r.v0 + dv, r.u1 + du, r.v1 + dv};
    m.du = du;
    m.dv = dv;
    m.on = std::fabs(du) > 1e-4f || std::fabs(dv) > 1e-4f;
    return m;
}

// The top band `share` of the image's height lower.
inline Move Down(const Rect& r, float share) { return Shifted(r, 0.0f, BandDown(share)); }

// The rectangle's middle `factor` times nearer the view's middle (u kMiddleU, v `eyeLineV`).
inline Move TowardMiddle(const Rect& r, float factor, float eyeLineV = kEyeLineV) {
    const float f = RightIn(factor);
    const float mv = std::isfinite(eyeLineV) ? Clamp(eyeLineV, 0.1f, 0.9f) : kEyeLineV;
    const float cu = 0.5f * (r.u0 + r.u1), cv = 0.5f * (r.v0 + r.v1);
    const float nu = kMiddleU + (cu - kMiddleU) / f, nv = mv + (cv - mv) / f;
    return Shifted(r, nu - cu, nv - cv);
}

// A place's name to (u, v); not both over 0: where the game drew it.
inline Move RegionMove(float u, float v) {
    if (!(u > 0.0f) || !(v > 0.0f) || !std::isfinite(u) || !std::isfinite(v)) return Move{};
    return Shifted(kRegion, u - 0.5f * (kRegion.u0 + kRegion.u1), v - 0.5f * (kRegion.v0 + kRegion.v1));
}

inline constexpr int kMoves = 2;  // the band, the pick-ups (shaders/hud.hlsl moveA, moveB)

struct Settings {
    float topBandDown = kBandDown;
    float topRightIn = kRightIn;
    Rect topBand = kTopBand;
    Rect topRight = kTopRight;
    float regionU = kRegionU, regionV = kRegionV;
    float eyeLineV = kEyeLineV;  // not a word: from the headset (EyeLineV)
};

struct Moves {
    Move m[kMoves];
    bool Any() const { return m[0].on || m[1].on; }
};

inline Moves Make(const Settings& s) {
    Moves out;
    out.m[0] = Down(s.topBand, s.topBandDown);
    out.m[1] = TowardMiddle(s.topRight, s.topRightIn, s.eyeLineV);
    return out;
}

inline const char* MoveName(int i) { return i == 0 ? "the top band" : "the pick-ups at the right"; }

// Strictly inside (shaders/hud.hlsl DropIn): a point on the edge is not.
inline bool Inside(const Rect& r, float u, float v) { return u > r.u0 && u < r.u1 && v > r.v0 && v < r.v1; }

// The eyes' viewport, in pixels.
struct Viewport {
    float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
};

// The viewport that draws `m.src` at its new place inside the eyes' viewport `eye` (shaders/hud.hlsl
// maps the viewport's 0..1 to `src`). Moved by whole pixels, so each pixel of the rectangle lands on
// a pixel (no blur); its size is the source's, so nothing is scaled.
inline Viewport Place(const Move& m, const Viewport& eye) {
    Viewport v;
    v.x = eye.x + m.src.u0 * eye.w + std::round(m.du * eye.w);
    v.y = eye.y + m.src.v0 * eye.h + std::round(m.dv * eye.h);
    v.w = (m.src.u1 - m.src.u0) * eye.w;
    v.h = (m.src.v1 - m.src.v0) * eye.h;
    return v;
}

// What the eyes show at the image's point (u, v) once moved, as the draws make it (for the test):
// the game's own point (u, v) unless it is in a moved rectangle's source (left out: `*shown` false),
// and over it each moved rectangle whose new place holds (u, v), showing its source point. Returns
// how many moved rectangles cover (u, v); `src` gets the last one's source point.
inline int ShownAt(const Moves& ms, float u, float v, bool* shown, float* srcU, float* srcV) {
    bool own = true;
    int over = 0;
    for (const Move& m : ms.m) {
        if (!m.on) continue;
        if (Inside(m.src, u, v)) own = false;
        if (u >= m.dst.u0 && u < m.dst.u1 && v >= m.dst.v0 && v < m.dst.v1) {
            ++over;
            if (srcU) *srcU = u - m.du;
            if (srcV) *srcV = v - m.dv;
        }
    }
    if (shown) *shown = own;
    return over;
}

// The UI's map over a rectangle: its cells (their middles inside it) with UI at any time, and the
// cells in the ring just outside it with UI (an element the rectangle cuts). For the log every 30 s.
struct MapFit {
    int cells = 0;  // map cells inside
    int lit = 0;    // ... with UI
    int ring = 0;   // cells just outside
    int spill = 0;  // ... with UI
    float u0 = -1.0f, v0 = -1.0f, u1 = -1.0f, v1 = -1.0f;  // the lit cells' box (-1: none)
};

inline MapFit MapOver(const hud::UiMap& map, const Rect& r) {
    MapFit f;
    const float cw = 1.0f / hud::kMapCols, ch = 1.0f / hud::kMapRows;
    const Rect grown = {r.u0 - cw, r.v0 - ch, r.u1 + cw, r.v1 + ch};
    for (int row = 0; row < hud::kMapRows; ++row) {
        for (int col = 0; col < hud::kMapCols; ++col) {
            const float u = (col + 0.5f) * cw, v = (row + 0.5f) * ch;
            const bool lit = map.Share(row, col) > 0.0f;
            if (Inside(r, u, v)) {
                ++f.cells;
                if (!lit) continue;
                ++f.lit;
                const float a = col * cw, b = row * ch;
                if (f.u0 < 0.0f || a < f.u0) f.u0 = a;
                if (f.v0 < 0.0f || b < f.v0) f.v0 = b;
                if (a + cw > f.u1) f.u1 = a + cw;
                if (b + ch > f.v1) f.v1 = b + ch;
            } else if (Inside(grown, u, v)) {
                ++f.ring;
                if (lit) ++f.spill;
            }
        }
    }
    return f;
}

// One line for the log: the moves as set.
inline int Describe(const Moves& ms, const Settings& s, char* out, size_t size) {
    if (!out || size == 0) return 0;
    const Move& a = ms.m[0];
    const Move& b = ms.m[1];
    char band[160], right[200];
    if (a.on) {
        std::snprintf(band, sizeof(band), "the top band (u %.2f-%.2f v %.2f-%.2f) %.2f of the view lower, to v %.2f-%.2f",
                      a.src.u0, a.src.u1, a.src.v0, a.src.v1, a.dv, a.dst.v0, a.dst.v1);
    } else {
        std::snprintf(band, sizeof(band), "the top band (u %.2f-%.2f v %.2f-%.2f) where the game drew it", s.topBand.u0,
                      s.topBand.u1, s.topBand.v0, s.topBand.v1);
    }
    if (b.on) {
        std::snprintf(right, sizeof(right),
                      "the pick-ups at the right (u %.2f-%.2f v %.2f-%.2f) %.1f times nearer the view's middle (u "
                      "%.2f v %.3f), to u %.2f-%.2f v %.2f-%.2f",
                      b.src.u0, b.src.u1, b.src.v0, b.src.v1, RightIn(s.topRightIn), kMiddleU, s.eyeLineV, b.dst.u0,
                      b.dst.u1, b.dst.v0, b.dst.v1);
    } else {
        std::snprintf(right, sizeof(right), "the pick-ups at the right (u %.2f-%.2f v %.2f-%.2f) where the game drew them",
                      s.topRight.u0, s.topRight.u1, s.topRight.v0, s.topRight.v1);
    }
    const int n = std::snprintf(out, size, "%s; %s", band, right);
    return n < 0 ? 0 : n;
}

}  // namespace tsv::hudmoves
