#pragma once

// The game's HUD on ONE flat quad (vr_ui.txt `hud_layout single`, the default; the owner,
// 2026-12-16: "replace the 2 curved quads with one flat quad in front of the player, sized from
// the headset's resolution first, so the UI is never cut off, swapped or misfit").
//
// The parts (xr/HudLayout.h Parts) cut the game's UI image into rectangles measured on 16:9
// images; native stereo's UI target is the eye's shape (2688 x 2880, 0.93:1), so the cuts split
// elements, swapped halves and misfit the tall image. Here nothing is cut: the whole UI image (or
// the `hud_src` rectangle of it) is drawn onto one flat quad, transparent where the UI drew
// nothing (the HUD split's alpha), so the middle of the view stays clear.
//
// The order of the sizing:
//   1. The headset: the eye image's size and the views' field of view (xrLocateViews' fov, both
//      eyes). From them, the pixels per radian at the middle of the eye image (the most anywhere
//      on a flat projection), and the comfort limit for the quad's edges: kEdgeMostDeg (the
//      owner's ~35 deg), and never closer than kFovMarginDeg to the narrowest half of either
//      eye's view, so no edge is ever outside a lens.
//   2. The source: the game's UI image's own size and shape (whatever it is: 16:9 flat, the eye's
//      0.93:1 under native stereo), the `hud_src` rectangle of it; its pixels are square (the
//      game lays its UI out in the target's pixels), so the quad has the rectangle's pixel shape.
//   3. The quad: `hud_width_deg` (or `hud_height_deg`), or by default the widest that keeps every
//      edge and corner within the comfort limit of straight ahead, `hud_tilt` included (the quad's
//      middle is `tilt` degrees under the horizon, where the body-follow anchor holds it).
//   4. The texture: the quad's own size in the eye's pixels (a flat quad facing the eye projects
//      linearly: 2 tan(w / 2) times the pixels per radian), never more than the source's own
//      pixels (no wasted resolution) nor kMostSwap; with `hud_texture sharp` drawn at the
//      source's size with mips and filtered down to it (vrui::HudImage), so it is never
//      undersampled either.
//
// The composite (docs/VR-UI-SINGLE-QUAD.md section 4): the game lays its UI out to the image's
// WIDTH at the size it has at 16:9, so in the tall image (2688 x 2880) the HUD's corners sit at the
// top and bottom edges with a hollow middle. The whole tall image on one quad within the corner
// limit is small (43.6 deg wide); so once the UI's map (xr/HudLayer.cpp MapUi) has found the hollow
// rows, the quad shows a composite as tall as the width's 16:9 box (2688 x 1512): the rows above the
// hollow 1:1 at its top, the rows below it 1:1 at its bottom, and the spare height filled 1:1 with
// the image's middle rows around v 0.5 (pop-ups, cards), the seams in rows with no UI. Nothing is
// squeezed: each piece keeps its pixels. Until the map has found a hollow (or with `hud_compose
// whole`), the whole image, undistorted. `hud_gaps <top> <bottom>` sets the hollow by hand.
//
// Pure (no Windows, D3D, OpenXR or game code): hud_single_selftest.

#include <cmath>
#include <cstdint>

#include "xr/VrUi.h"

namespace tsv::hudsingle {

inline constexpr float kPi = 3.14159265358979f;
inline constexpr float kDeg = kPi / 180.0f;

inline constexpr float kEdgeMostDeg = 35.0f;   // the owner: every edge within ~35 deg of the middle
inline constexpr float kEdgeLeastDeg = 15.0f;  // a headset's view never shrinks it under this
inline constexpr float kFovMarginDeg = 5.0f;   // and this far inside the narrowest half-view
inline constexpr float kLeastVerticalDeg = 5.0f;  // the half-height kept when the tilt eats the limit
inline constexpr float kTextDeg = 0.6f;
        // the smallest comfortable letter (vrui::kComfortLetterDeg)
// The game's small HUD text ("Pin (760 m)", "OPEN THE MENU TO UNLOCK"): 16 to 20 px at 1440p
// (docs/UI-AUDIT.md I-8), 18 / 1440 of the image's height. On a target taller than 16:9 (native
// stereo's 2688 x 2880) the research (docs/VR-UI-SINGLE-QUAD.md) takes the UI as laid out in the
// widest 16:9 box that fits (2688 x 1512: ~19 px): TextPx. An estimate for the log and the tests
// only: nothing is sized by it, and the UI's own scale on the tall target is not measured.
inline constexpr float kSmallTextShare = 18.0f / 1440.0f;
inline float TextPx(uint32_t gameWidth, uint32_t gameHeight) {
    const float boxHeight = static_cast<float>(gameWidth) * 9.0f / 16.0f;
    const float h = static_cast<float>(gameHeight);
    return kSmallTextShare * (boxHeight < h ? boxHeight : h);
}
inline constexpr uint32_t kMostSwap = 4096;    // the runtime's image, at most, either way
inline constexpr uint32_t kLeastSwap = 256;
inline constexpr float kLeastWidthDeg = 20.0f;
inline constexpr float kMostWidthDeg = 110.0f;

// The headset as the HUD needs it: the eye image's size, and the tangents (all positive) of the
// field of view: the half-views both eyes see (each the smaller of the two eyes'), and eye 0's
// whole spans (left + right, up + down) for the pixels per radian.
struct Headset {
    uint32_t eyeWidth = 0, eyeHeight = 0;
    float tanLeft = 0.0f, tanRight = 0.0f, tanUp = 0.0f, tanDown = 0.0f;
    float spanX = 0.0f, spanY = 0.0f;
};

inline bool Known(const Headset& h) {
    return h.eyeWidth && h.eyeHeight && h.tanLeft > 0.05f && h.tanRight > 0.05f && h.tanUp > 0.05f &&
           h.tanDown > 0.05f && h.spanX > 0.1f && h.spanY > 0.1f;
}

// From the views' XrFovf angles (radians; left and down negative): fov = {left, right, up, down}
// for each eye. One eye's may be passed twice.
inline Headset FromViews(uint32_t eyeWidth, uint32_t eyeHeight, const float fov0[4], const float fov1[4]) {
    Headset h;
    h.eyeWidth = eyeWidth;
    h.eyeHeight = eyeHeight;
    const auto t = [](float a) {
        const float v = std::fabs(std::tan(a));
        return std::isfinite(v) ? v : 0.0f;
    };
    const auto least = [](float a, float b) { return a < b ? a : b; };
    h.tanLeft = least(t(fov0[0]), t(fov1[0]));
    h.tanRight = least(t(fov0[1]), t(fov1[1]));
    h.tanUp = least(t(fov0[2]), t(fov1[2]));
    h.tanDown = least(t(fov0[3]), t(fov1[3]));
    h.spanX = t(fov0[0]) + t(fov0[1]);
    h.spanY = t(fov0[2]) + t(fov0[3]);
    return h;
}

// Eye pixels per radian at the middle of the eye image (the most on a flat projection): the larger
// of across and down, so the HUD is never undersampled either way. 0 when not known.
inline float PxPerRad(const Headset& h) {
    if (!Known(h)) return 0.0f;
    const float x = static_cast<float>(h.eyeWidth) / h.spanX;
    const float y = static_cast<float>(h.eyeHeight) / h.spanY;
    return x > y ? x : y;
}

// The comfort limit for the quad's edges (degrees from straight ahead).
inline float EdgeLimitDeg(const Headset& h) {
    if (!Known(h)) return kEdgeMostDeg;
    float narrow = h.tanLeft;
    if (h.tanRight < narrow) narrow = h.tanRight;
    if (h.tanUp < narrow) narrow = h.tanUp;
    if (h.tanDown < narrow) narrow = h.tanDown;
    const float limit = std::atan(narrow) / kDeg - kFovMarginDeg;
    return vrui::Clamp(limit < kEdgeMostDeg ? limit : kEdgeMostDeg, kEdgeLeastDeg, kEdgeMostDeg);
}

// --- The composite ---------------------------------------------------------------------------

// The shader's numbers (shaders/hud.hlsl `compose`), in units of the source's height: `height` the
// composite's height; a composite row s (0..height) shows source row s below `top`, s + `bottomAdd`
// from `bottom` on, and s + `middleAdd` between. Identity: {1, 1, 1, 0, 0}.
struct Compose {
    bool on = false;
    float height = 1.0f, top = 1.0f, bottom = 1.0f, middleAdd = 0.0f;
    float gapTop = 0.0f, gapBottom = 0.0f;  // the hollow it was made for
    float bottomAdd() const { return 1.0f - height; }
};

inline constexpr float kLeastGap = 0.05f;  // a hollow under 5 % of the height is none

// For a source `srcW` x `srcH` px whose hollow rows are gapTop..gapBottom (0..1; none: whole).
inline Compose MakeCompose(float srcW, float srcH, float gapTop, float gapBottom) {
    Compose c;
    if (!(srcW > 0.0f) || !(srcH > 0.0f)) return c;
    if (!(gapTop >= 0.0f) || !(gapBottom <= 1.0f) || !(gapBottom - gapTop >= kLeastGap)) return c;
    const float box = srcW * 9.0f / 16.0f / srcH;  // the width's 16:9 box, in source heights
    if (box >= 1.0f) return c;                     // not taller than it: the image itself
    const float bands = gapTop + (1.0f - gapBottom);
    float middle = box - bands;                    // the spare height, for the middle rows
    if (middle < 0.0f) middle = 0.0f;              // the bands alone are taller: no middle, no squeeze
    if (middle >= gapBottom - gapTop) return c;    // the hollow fits whole: the image itself
    // The middle rows around v 0.5, inside the hollow.
    float m0 = 0.5f - 0.5f * middle;
    if (m0 < gapTop) m0 = gapTop;
    if (m0 + middle > gapBottom) m0 = gapBottom - middle;
    c.on = true;
    c.height = bands + middle;
    c.top = gapTop;
    c.bottom = gapTop + middle;
    c.middleAdd = m0 - gapTop;
    c.gapTop = gapTop;
    c.gapBottom = gapBottom;
    return c;
}

// The source row (0..1) a composite row v' (0..1) shows, as the shader does it.
inline float ComposeV(const Compose& c, float v) {
    const float s = v * c.height;
    if (s < c.top) return s;
    if (s >= c.bottom) return s + c.bottomAdd();
    return s + c.middleAdd;
}

// From the UI's map (hud::UiMap): the box of every cell with UI at least `least` of the time, and the
// longest run of rows with none (the hollow; -1 with none). For the log and the composite.
inline constexpr float kMapLeast = 0.02f;  // a notice seen now and then counts: never cut one off
struct MapRead {
    float u0 = -1, v0 = -1, u1 = -1, v1 = -1;  // the box
    float gapTop = -1, gapBottom = -1;         // the hollow
};
inline MapRead ReadMap(const hud::UiMap& m, float least = kMapLeast) {
    MapRead r;
    if (m.readings <= 0) return r;
    int c0 = hud::kMapCols, c1 = -1, r0 = hud::kMapRows, r1 = -1;
    int runStart = -1, bestStart = -1, bestLength = 0;
    for (int row = 0; row <= hud::kMapRows; ++row) {
        bool any = false;
        for (int col = 0; row < hud::kMapRows && col < hud::kMapCols; ++col) {
            if (m.Share(row, col) < least) continue;
            any = true;
            c0 = col < c0 ? col : c0;
            c1 = col > c1 ? col : c1;
        }
        if (any) {
            r0 = row < r0 ? row : r0;
            r1 = row > r1 ? row : r1;
        }
        if (row < hud::kMapRows && !any) {
            if (runStart < 0) runStart = row;
        } else if (runStart >= 0) {
            // A run inside the image (UI above and below it) is a hollow; one at an edge is not.
            const bool inside = runStart > 0 && row < hud::kMapRows;
            if (inside && row - runStart > bestLength) {
                bestLength = row - runStart;
                bestStart = runStart;
            }
            runStart = -1;
        }
    }
    if (c1 >= 0) {
        r.u0 = static_cast<float>(c0) / hud::kMapCols;
        r.u1 = static_cast<float>(c1 + 1) / hud::kMapCols;
        r.v0 = static_cast<float>(r0) / hud::kMapRows;
        r.v1 = static_cast<float>(r1 + 1) / hud::kMapRows;
    }
    if (bestLength > 0) {
        r.gapTop = static_cast<float>(bestStart) / hud::kMapRows;
        r.gapBottom = static_cast<float>(bestStart + bestLength) / hud::kMapRows;
    }
    return r;
}

struct Input {
    uint32_t gameWidth = 0, gameHeight = 0;  // the game's UI image
    float src[4] = {0.0f, 0.0f, 1.0f, 1.0f};  // u0 v0 u1 v1 of it
    Headset headset;
    float distance = 1.4f;   // m
    float widthDeg = 0.0f;   // 0: auto
    float heightDeg = 0.0f;  // 0: auto (the width wins)
    float tiltDeg = -3.0f;   // the quad's middle from the horizon
    bool sharp = false;      // vr_ui.txt hud_texture sharp
    // The hollow rows for the composite (of the source rectangle, 0..1): -1 for none (the whole
    // source, undistorted). vr_ui.txt hud_gaps, else the map's (hud_compose auto), else none.
    float gapTop = -1.0f, gapBottom = -1.0f;
};

struct Plan {
    bool ok = false;
    float src[4] = {0.0f, 0.0f, 1.0f, 1.0f};
    float srcWidthPx = 0.0f, srcHeightPx = 0.0f;
    float aspect = 0.0f;           // the source's height over its width (its pixels are square)
    float distance = 0.0f, tiltDeg = 0.0f;
    float widthDeg = 0.0f, heightDeg = 0.0f;  // the whole quad as seen from its middle's direction
    float widthM = 0.0f, heightM = 0.0f;
    bool autoSize = true;
    float edgeLimitDeg = 0.0f;
    float sideDeg = 0.0f, topDeg = 0.0f, bottomDeg = 0.0f;  // each edge's middle from straight ahead
    float cornerDeg = 0.0f;        // the farthest corner
    float worstEdgeDeg = 0.0f;     // the farthest of the edges and corners
    bool edgesOk = false;          // every edge and corner within the limit
    float textDeg = 0.0f;          // the game's small text (kSmallTextShare), at the middle
    bool textOk = false;
    float pxPerDeg = 0.0f;         // the headset's, at the middle of the eye
    Compose compose;               // the composite (off: the source as it is)
    vrui::HudImage image;          // the runtime's image (swapWidth x swapHeight) and where it is drawn
};

// The angle (degrees) between straight ahead (-Z, level) and the point (x, y, z).
inline float FromAhead(float x, float y, float z) {
    const float len = std::sqrt(x * x + y * y + z * z);
    if (!(len > 0.0f)) return 0.0f;
    float c = -z / len;
    c = c > 1.0f ? 1.0f : (c < -1.0f ? -1.0f : c);
    return std::acos(c) / kDeg;
}

// The edges' and corners' angles of a flat quad `tanHalf` (its half-width over its distance)
// with height over width `aspect`, its middle `tiltDeg` from the horizon, facing the eyes.
inline void EdgeAngles(float tanHalf, float aspect, float tiltDeg, float* side, float* top, float* bottom,
                       float* corner) {
    const float t = tiltDeg * kDeg;
    const float c[3] = {0.0f, std::sin(t), -std::cos(t)};  // the middle, at distance 1
    const float up[3] = {0.0f, std::cos(t), std::sin(t)};
    const float hw = tanHalf, hh = tanHalf * aspect;
    *side = FromAhead(hw, c[1], c[2]);
    *top = FromAhead(0.0f, c[1] + up[1] * hh, c[2] + up[2] * hh);
    *bottom = FromAhead(0.0f, c[1] - up[1] * hh, c[2] - up[2] * hh);
    const float a = FromAhead(hw, c[1] + up[1] * hh, c[2] + up[2] * hh);
    const float b = FromAhead(hw, c[1] - up[1] * hh, c[2] - up[2] * hh);
    *corner = a > b ? a : b;
}

// The farthest point of the quad from straight ahead: a corner (the research for the single quad,
// 2026-12-16: corners within the limit, not only the edges' middles, so no corner leaves a lens).
inline float WorstEdge(float tanHalf, float aspect, float tiltDeg) {
    float side = 0, top = 0, bottom = 0, corner = 0;
    EdgeAngles(tanHalf, aspect, tiltDeg, &side, &top, &bottom, &corner);
    float worst = side > top ? side : top;
    worst = worst > bottom ? worst : bottom;
    return worst > corner ? worst : corner;
}

// The widest quad (its tanHalf) whose edges all stay within `limitDeg` (bisection: the worst edge
// grows with the size). With a tilt past the limit, the quad keeps kLeastVerticalDeg of half-height.
inline float AutoTanHalf(float aspect, float tiltDeg, float limitDeg) {
    float lo = 0.0f, hi = std::tan(limitDeg * kDeg);
    if (WorstEdge(hi, aspect, tiltDeg) <= limitDeg) return hi;
    for (int i = 0; i < 48; ++i) {
        const float mid = 0.5f * (lo + hi);
        if (WorstEdge(mid, aspect, tiltDeg) <= limitDeg) lo = mid;
        else hi = mid;
    }
    const float least = std::tan(kLeastVerticalDeg * kDeg) / (aspect > 0.0f ? aspect : 1.0f);
    return lo > least ? lo : least;
}

// The runtime's image for a quad `tanHalf` wide (half-width over distance), shape `aspect`, from a
// source `srcW` x `srcH` px, on a headset of `pxPerRad` (0: not known: the old 1600 wide).
inline vrui::HudImage SingleImage(float tanHalf, float aspect, float srcW, float srcH, float pxPerRad,
                                  bool sharp) {
    vrui::HudImage i;
    if (!(srcW >= 16.0f) || !(srcH >= 16.0f) || !(aspect > 0.0f)) return i;
    float want = pxPerRad > 0.0f ? 2.0f * tanHalf * pxPerRad : 1600.0f;
    float most = srcW < static_cast<float>(kMostSwap) ? srcW : static_cast<float>(kMostSwap);
    // The height too within kMostSwap (and the source's own).
    const float mostByHeight = (srcH < static_cast<float>(kMostSwap) ? srcH : static_cast<float>(kMostSwap)) / aspect;
    if (mostByHeight < most) most = mostByHeight;
    const float least = static_cast<float>(kLeastSwap) < most ? static_cast<float>(kLeastSwap) : most;
    want = vrui::Clamp(std::ceil(want), least, most);
    i.swapWidth = static_cast<uint32_t>(want);
    i.swapHeight = static_cast<uint32_t>(want * aspect + 0.5f);
    if (!i.swapWidth) i.swapWidth = 1;
    if (!i.swapHeight) i.swapHeight = 1;
    if (!sharp) {
        i.width = i.swapWidth;
        i.height = i.swapHeight;
        return i;
    }
    // Drawn at the source's own pixels (at most kSharpMostWidth wide), mips down to the runtime's.
    i.width = static_cast<uint32_t>(srcW > vrui::kSharpMostWidth ? vrui::kSharpMostWidth : srcW);
    i.height = static_cast<uint32_t>(static_cast<double>(i.width) * aspect + 0.5);
    if (i.width < i.swapWidth) {  // never drawn smaller than shown
        i.width = i.swapWidth;
        i.height = i.swapHeight;
    }
    const uint32_t shortSide = i.width < i.height ? i.width : i.height;
    i.mips = 1;
    while (i.mips < vrui::kSharpMostMips && (shortSide >> i.mips) >= vrui::kSharpLeastMip) ++i.mips;
    const double rx = static_cast<double>(i.width) / i.swapWidth;
    const double ry = static_cast<double>(i.height) / i.swapHeight;
    const double ratio = rx > ry ? rx : ry;
    double lod = ratio > 1.0 ? std::log2(ratio) : 0.0;
    if (lod > static_cast<double>(i.mips - 1)) lod = static_cast<double>(i.mips - 1);
    i.lod = static_cast<float>(lod);
    return i;
}

inline Plan Make(const Input& in) {
    Plan p;
    if (in.gameWidth < 64 || in.gameHeight < 64) return p;
    float r[4] = {in.src[0], in.src[1], in.src[2], in.src[3]};
    for (float& v : r) v = vrui::Clamp(v, 0.0f, 1.0f);
    if (!(r[2] - r[0] >= 0.05f) || !(r[3] - r[1] >= 0.05f)) {
        r[0] = r[1] = 0.0f;
        r[2] = r[3] = 1.0f;
    }
    for (int i = 0; i < 4; ++i) p.src[i] = r[i];
    p.srcWidthPx = (r[2] - r[0]) * static_cast<float>(in.gameWidth);
    p.srcHeightPx = (r[3] - r[1]) * static_cast<float>(in.gameHeight);
    p.compose = MakeCompose(p.srcWidthPx, p.srcHeightPx, in.gapTop, in.gapBottom);
    p.srcHeightPx *= p.compose.height;  // the composite's own pixels (1:1 with the source's)
    p.aspect = p.srcHeightPx / p.srcWidthPx;
    p.distance = vrui::Clamp(in.distance, 0.5f, 5.0f);
    p.tiltDeg = vrui::Clamp(in.tiltDeg, -45.0f, 20.0f);
    p.edgeLimitDeg = EdgeLimitDeg(in.headset);
    float tanHalf = 0.0f;
    if (in.widthDeg >= 1.0f) {
        p.autoSize = false;
        tanHalf = std::tan(0.5f * vrui::Clamp(in.widthDeg, kLeastWidthDeg, kMostWidthDeg) * kDeg);
    } else if (in.heightDeg >= 1.0f) {
        p.autoSize = false;
        tanHalf = std::tan(0.5f * vrui::Clamp(in.heightDeg, kLeastWidthDeg, kMostWidthDeg) * kDeg) / p.aspect;
    } else {
        tanHalf = AutoTanHalf(p.aspect, p.tiltDeg, p.edgeLimitDeg);
    }
    p.widthDeg = 2.0f * std::atan(tanHalf) / kDeg;
    p.heightDeg = 2.0f * std::atan(tanHalf * p.aspect) / kDeg;
    p.widthM = 2.0f * p.distance * tanHalf;
    p.heightM = p.widthM * p.aspect;
    EdgeAngles(tanHalf, p.aspect, p.tiltDeg, &p.sideDeg, &p.topDeg, &p.bottomDeg, &p.cornerDeg);
    p.worstEdgeDeg = WorstEdge(tanHalf, p.aspect, p.tiltDeg);
    p.edgesOk = p.worstEdgeDeg <= p.edgeLimitDeg + 0.01f;  // corners included
    // The small text at the middle: its pixels times the quad's angle per source pixel.
    const float textPx = TextPx(in.gameWidth, in.gameHeight);
    p.textDeg = 2.0f * std::atan(0.5f * textPx * (2.0f * tanHalf) / p.srcWidthPx) / kDeg;
    p.textOk = p.textDeg >= kTextDeg - 0.005f;
    const float pxPerRad = PxPerRad(in.headset);
    p.pxPerDeg = pxPerRad * kDeg;
    p.image = SingleImage(tanHalf, p.aspect, p.srcWidthPx, p.srcHeightPx, pxPerRad, in.sharp);
    p.ok = p.image.swapWidth > 0;
    return p;
}

// The plan's input from vr_ui.txt's words.
inline Input FromSettings(const vrui::Settings& v, uint32_t gameWidth, uint32_t gameHeight, const Headset& h) {
    Input in;
    in.gameWidth = gameWidth;
    in.gameHeight = gameHeight;
    for (int i = 0; i < 4; ++i) in.src[i] = v.hudSrc[i];
    in.headset = h;
    in.distance = v.hudDistance;
    in.widthDeg = v.hudWidthDeg;
    in.heightDeg = v.hudHeightDeg;
    in.tiltDeg = v.hudTilt;
    in.sharp = vrui::SharpHud(v);
    if (v.hudComposeAuto && v.hudGaps[1] > v.hudGaps[0]) {  // hud_gaps by hand (hud_compose whole: none)
        in.gapTop = v.hudGaps[0];
        in.gapBottom = v.hudGaps[1];
    }
    return in;
}

// Whether two plans need a different runtime image (the swapchain is made again).
inline bool SameImage(const Plan& a, const Plan& b) {
    return a.image.width == b.image.width && a.image.height == b.image.height && a.image.mips == b.image.mips &&
           a.image.swapWidth == b.image.swapWidth && a.image.swapHeight == b.image.swapHeight;
}

// Whether the log line changes (the image, the size, the angles, the source).
inline bool SamePlan(const Plan& a, const Plan& b) {
    const auto alike = [](float x, float y) { return std::fabs(x - y) < 0.05f; };
    return a.ok == b.ok && SameImage(a, b) && alike(a.widthDeg, b.widthDeg) && alike(a.heightDeg, b.heightDeg) &&
           alike(a.distance * 10.0f, b.distance * 10.0f) && alike(a.tiltDeg, b.tiltDeg) &&
           alike(a.src[0] * 100.0f, b.src[0] * 100.0f) && alike(a.src[1] * 100.0f, b.src[1] * 100.0f) &&
           alike(a.src[2] * 100.0f, b.src[2] * 100.0f) && alike(a.src[3] * 100.0f, b.src[3] * 100.0f) &&
           a.compose.on == b.compose.on && alike(a.compose.gapTop * 100.0f, b.compose.gapTop * 100.0f) &&
           alike(a.compose.gapBottom * 100.0f, b.compose.gapBottom * 100.0f);
}

}  // namespace tsv::hudsingle
