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
// The composite: the tall image (2688 x 2880, native stereo) has whole bands of rows where the game
// never draws UI. The first headset run (2026-12-16 08:22 and 08:28, tsushimavr.1.log and .log) had
// UI only in v 0.36..1.00 (the top third empty), with small gaps in it; the research's model (the
// corners at the top AND bottom edges, a hollow middle) did not hold, and the first rule (a hollow
// with UI above and below it) found nothing, or a sliver (v 0.58-0.64, 08:29:40). So the composite
// is made from what the session has shown: every map row that had UI in any reading (a reading with
// UI over half its cells is a menu, a fade or a wash, and is skipped: RowsSeen), with a row of
// margin each side, is kept; runs of rows that never had UI, at least kLeastGap tall, are left out
// (at most kMostCuts of them, the tallest). The kept rows are stacked 1:1, never squeezed; the
// composite only ever grows (a row once seen stays), so nothing seen is ever cut off again, and it
// waits for kLeastReadings readings so the first seconds do not make a sliver. Until then (or with
// `hud_compose whole`), the whole image, undistorted. `hud_gaps <top> <bottom>` leaves out one run
// by hand.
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

inline constexpr int kMostCuts = 4;          // runs left out at most (shaders/hud.hlsl: one float4 each way)
inline constexpr float kLeastGap = 0.10f;    // a run under 10 % of the height stays (not worth a seam)
inline constexpr float kWashShare = 0.5f;    // a reading with UI in over half its cells: skipped
inline constexpr int kRowMargin = 1;         // map rows kept above and below a row with UI
inline constexpr int kLeastReadings = 120;   // readings (four a second: kMapEverSingleS) before the composite: 30 s

// A run of source rows (v, 0..1).
struct Run {
    float v0 = 0.0f, v1 = 0.0f;
};

// The shader's numbers (shaders/hud.hlsl `compose`, `cutAt`, `cutAdd`): a composite row s (0..height,
// in source heights) shows source row s + the sum of cutAdd[i] over the cuts with cutAt[i] <= s.
// Identity: height 1, no cuts.
struct Compose {
    bool on = false;
    float height = 1.0f;
    int cuts = 0;
    float cutAt[kMostCuts] = {2.0f, 2.0f, 2.0f, 2.0f};
    float cutAdd[kMostCuts] = {0.0f, 0.0f, 0.0f, 0.0f};
    Run left[kMostCuts];  // the runs left out, in source rows, top to bottom
};

// The composite leaving out `runs` (any order, may overlap; those under kLeastGap stay; at most
// kMostCuts, the tallest).
inline Compose MakeCompose(const Run* runs, int count) {
    Compose c;
    Run use[kMostCuts];
    int n = 0;
    for (int i = 0; runs && i < count; ++i) {
        Run r = runs[i];
        r.v0 = vrui::Clamp(r.v0, 0.0f, 1.0f);
        r.v1 = vrui::Clamp(r.v1, 0.0f, 1.0f);
        if (!(r.v1 - r.v0 >= kLeastGap - 1e-5f)) continue;
        bool overlaps = false;
        for (int j = 0; j < n; ++j) overlaps = overlaps || (r.v0 < use[j].v1 && use[j].v0 < r.v1);
        if (overlaps) continue;
        if (n < kMostCuts) {
            use[n++] = r;
            continue;
        }
        int shortest = 0;  // full: replace the shortest if this one is taller
        for (int j = 1; j < n; ++j) {
            if (use[j].v1 - use[j].v0 < use[shortest].v1 - use[shortest].v0) shortest = j;
        }
        if (r.v1 - r.v0 > use[shortest].v1 - use[shortest].v0) use[shortest] = r;
    }
    if (!n) return c;
    for (int i = 1; i < n; ++i) {  // top to bottom
        for (int j = i; j > 0 && use[j].v0 < use[j - 1].v0; --j) {
            const Run t = use[j];
            use[j] = use[j - 1];
            use[j - 1] = t;
        }
    }
    float at = 0.0f, from = 0.0f;  // the composite's row, the source's
    for (int i = 0; i < n; ++i) {
        at += use[i].v0 - from;
        c.cutAt[i] = at;
        c.cutAdd[i] = use[i].v1 - use[i].v0;
        c.left[i] = use[i];
        from = use[i].v1;
    }
    c.cuts = n;
    c.height = at + (1.0f - from);
    c.on = c.height < 1.0f;
    return c;
}

// The source row (0..1) a composite row v' (0..1) shows, as the shader does it.
inline float ComposeV(const Compose& c, float v) {
    const float s = v * c.height;
    float r = s;
    for (int i = 0; i < kMostCuts; ++i) r += s >= c.cutAt[i] ? c.cutAdd[i] : 0.0f;
    return r;
}

// The session's rows with UI, from the UI's map's readings (the same cells as hud::UiMap::Add):
// never reset in a session, so a row once seen stays kept.
struct RowsSeen {
    bool ui[hud::kMapRows] = {};
    int readings = 0;  // used
    int skipped = 0;   // a menu, a fade or a wash
    // One reading; true when it added rows with UI.
    bool Add(const float* cells, int stride) {
        if (!cells || stride < hud::kMapCols) return false;
        int lit = 0;
        bool row[hud::kMapRows] = {};
        for (int r = 0; r < hud::kMapRows; ++r) {
            for (int c = 0; c < hud::kMapCols; ++c) {
                const float v = cells[r * stride + c];
                if (v == v && v > hud::kMapLit) {
                    ++lit;
                    row[r] = true;
                }
            }
        }
        if (lit > kWashShare * hud::kMapRows * hud::kMapCols) {
            ++skipped;
            return false;
        }
        ++readings;
        bool added = false;
        for (int r = 0; r < hud::kMapRows; ++r) {
            if (row[r] && !ui[r]) {
                ui[r] = true;
                added = true;
            }
        }
        return added;
    }
    bool Any() const {
        for (bool b : ui) {
            if (b) return true;
        }
        return false;
    }
};

// The runs of rows to leave out: rows that never had UI, kRowMargin rows away from any that did,
// at least kLeastGap tall. Fills up to `most`; returns how many. None before kLeastReadings readings
// or with no UI seen.
inline int EmptyRuns(const RowsSeen& seen, Run* out, int most) {
    if (!out || most <= 0 || seen.readings < kLeastReadings || !seen.Any()) return 0;
    bool keep[hud::kMapRows] = {};
    for (int r = 0; r < hud::kMapRows; ++r) {
        if (!seen.ui[r]) continue;
        for (int k = r - kRowMargin; k <= r + kRowMargin; ++k) {
            if (k >= 0 && k < hud::kMapRows) keep[k] = true;
        }
    }
    int n = 0, start = -1;
    for (int r = 0; r <= hud::kMapRows; ++r) {
        const bool empty = r < hud::kMapRows && !keep[r];
        if (empty && start < 0) start = r;
        if (!empty && start >= 0) {
            const Run run{static_cast<float>(start) / hud::kMapRows, static_cast<float>(r) / hud::kMapRows};
            if (run.v1 - run.v0 >= kLeastGap - 1e-5f && n < most) out[n++] = run;
            start = -1;
        }
    }
    return n;
}

// --- The game's HUD coming and going (the owner, 2026-12-16 08:40: "Put the HUD in front of me ...
// Sometimes it does pop up and it looks good. It just needs to follow a little faster and for a
// little bit longer.") --------------------------------------------------------------------------
//
// The UI's map is read four times a second with the single quad (kMapEverSingleS). Each reading's
// intensity (the summed change of its cells with UI: Intensity) says whether the game's HUD is up:
//   - linger (vr_ui.txt hud_linger, 2.5 s): a reading at kFullShare of the recent peak marks its
//     image whole, and the HUD layer keeps a copy of it; when the intensity falls under kFadingShare
//     of the peak (the game fading its HUD out after its own timeout), that copy is shown under the
//     live image for hud_linger s, the last kLingerFadeS fading, and ends at once when the HUD is
//     back (kBackShare) or the HUD is not drawn at all (a menu, a cutscene);
//   - come round: when the HUD comes back after the quad showed nothing for kAbsentS, the anchor is
//     placed again in front of the head (where the player looks now, not where it was).
inline constexpr float kMapEverSingleS = 0.25f;  // s between the map's readings with the single quad
inline constexpr float kPeakHalfS = 3.0f;        // the peak's half-life
inline constexpr float kPresentLeast = 0.2f;     // intensity under this: no UI
inline constexpr float kFullShare = 0.8f;        // at least this share of the peak: a whole image
inline constexpr float kFadingShare = 0.5f;      // under this share: the game's HUD is going
inline constexpr float kBackShare = 0.7f;        // back at this share: live again
inline constexpr float kAbsentS = 1.0f;          // the quad empty this long, then UI: come round
inline constexpr float kLingerFadeS = 0.6f;      // the linger's last fade

// One reading's intensity: the summed value of its cells with UI (`lit`: how many), the cells as
// hud::UiMap::Add takes them. A reading with UI in over kWashShare of its cells is a menu, a fade or
// a wash: *wash true (no information).
inline float Intensity(const float* cells, int stride, int* lit, bool* wash) {
    float sum = 0.0f;
    int n = 0;
    if (cells && stride >= hud::kMapCols) {
        for (int r = 0; r < hud::kMapRows; ++r) {
            for (int c = 0; c < hud::kMapCols; ++c) {
                const float v = cells[r * stride + c];
                if (v == v && v > hud::kMapLit) {
                    sum += v;
                    ++n;
                }
            }
        }
    }
    if (lit) *lit = n;
    if (wash) *wash = n > kWashShare * hud::kMapRows * hud::kMapCols;
    return sum;
}

struct Presence {
    float peak = 0.0f;
    bool present = false;
    bool armed = false;      // a whole image is held: a fade can linger
    bool lingering = false;
    float lingerT = 0.0f;    // s into the linger
    float emptyT = 0.0f;     // s the quad has shown nothing (no UI, no linger)
    int lingers = 0, rounds = 0;  // for the log

    struct Step {
        bool hold = false;         // the image read is whole: keep its copy
        bool lingerStart = false;
        bool lingerBack = false;   // ended: the HUD is back
        bool comeRound = false;    // place the anchor in front of the head again
    };

    // One reading (`dt` s after the last), `lingerS` (0: no linger).
    Step Reading(float intensity, float dt, float lingerS) {
        Step st;
        if (!(dt >= 0.0f)) dt = 0.0f;
        const float before = peak;
        peak = intensity > peak * std::exp2(-dt / kPeakHalfS) ? intensity : peak * std::exp2(-dt / kPeakHalfS);
        const bool now = intensity > kPresentLeast;
        if (now && !present && emptyT >= kAbsentS) {
            st.comeRound = true;
            ++rounds;
        }
        if (now) emptyT = 0.0f;
        present = now;
        if (now && intensity >= kFullShare * peak) {
            st.hold = true;
            armed = lingerS > 0.0f;
        }
        if (lingering) {
            if (now && intensity >= kBackShare * peak) {
                lingering = false;
                st.lingerBack = true;
            }
        } else if (armed && intensity < kFadingShare * before) {
            lingering = true;
            lingerT = 0.0f;
            armed = false;
            st.lingerStart = true;
            ++lingers;
        }
        return st;
    }

    // Each frame: the linger's clock and the quad's empty time. True when the linger just ran out.
    bool Advance(float dt, float lingerS) {
        if (!(dt >= 0.0f)) dt = 0.0f;
        bool over = false;
        if (lingering) {
            lingerT += dt;
            if (lingerT >= lingerS) {
                lingering = false;
                over = true;
            }
        }
        if (!present && !lingering) emptyT += dt;
        return over;
    }

    // The held image's share while lingering: whole, then the last kLingerFadeS fading.
    float Fade(float lingerS) const {
        if (!lingering || !(lingerS > 0.0f)) return 0.0f;
        const float fadeS = lingerS < kLingerFadeS ? lingerS : kLingerFadeS;
        const float left = lingerS - lingerT;
        return left >= fadeS ? 1.0f : (left > 0.0f ? left / fadeS : 0.0f);
    }

    // The HUD was not drawn (a menu, a cutscene): no linger, nothing held; the quad was empty.
    void Away(float dt) {
        lingering = false;
        armed = false;
        present = false;
        emptyT += dt > 0.0f ? dt : 0.0f;
    }
};

// --- The head lead (the owner, 2026-12-16 09:05: "it wasn't following my head, it looked like it was
// following my body. That's good, but it can follow the head a little bit so the head always has a
// good idea of where things are.") -------------------------------------------------------------------
//
// The quad's yaw is the body-follow anchor's (hud::Anchor: dead zone, settle, held in a fight) plus
// a lead: `share` of the head's yaw off the anchor, at most `mostDeg` either way, eased over
// kLeadSmoothS. Yaw only: never the head's pitch or roll (comfort).
inline constexpr float kLeadSmoothS = 0.3f;

// The lead's target (radians) for the head `headYaw` and the anchor `anchorYaw` (radians).
inline float LeadTarget(float anchorYaw, float headYaw, float share, float mostDeg) {
    const float off = vrui::Wrap(headYaw - anchorYaw);
    const float most = vrui::Clamp(mostDeg, 0.0f, 90.0f) * kDeg;
    return vrui::Clamp(vrui::Clamp(share, 0.0f, 1.0f) * off, -most, most);
}

struct HeadLead {
    float lead = 0.0f;  // radians, added to the anchor's yaw
    // One frame (`dt` s); returns the lead.
    float Update(float anchorYaw, float headYaw, float dt, float share, float mostDeg) {
        if (!(dt >= 0.0f)) dt = 0.0f;
        if (dt > 0.5f) dt = 0.5f;
        const float target = LeadTarget(anchorYaw, headYaw, share, mostDeg);
        lead += (target - lead) * (1.0f - std::exp(-dt / kLeadSmoothS));
        return lead;
    }
};

struct Input {
    uint32_t gameWidth = 0, gameHeight = 0;  // the game's UI image
    float src[4] = {0.0f, 0.0f, 1.0f, 1.0f};  // u0 v0 u1 v1 of it
    Headset headset;
    float distance = 1.4f;   // m
    float widthDeg = 0.0f;   // 0: auto
    float heightDeg = 0.0f;  // 0: auto (the width wins)
    float tiltDeg = -3.0f;   // the quad's middle from the horizon
    bool sharp = false;      // vr_ui.txt hud_texture sharp
    // The runs of rows the composite leaves out (of the source rectangle, 0..1); none: the whole
    // source, undistorted. vr_ui.txt hud_gaps, else the session's empty rows (hud_compose auto).
    Run runs[kMostCuts];
    int runCount = 0;
    // game_hud.txt health (xr/HudHealth.h): the quad sized as for the whole source (the kept rows
    // keep their size), and with a composite its middle lowered so its bottom edge stays where the
    // whole source's was (raised only as far as the corners' limit needs): the health bar does not
    // move, the rows left out come off the top.
    bool keepBottom = false;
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
    bool keptBottom = false;       // keepBottom moved the tilt (tiltDeg is the quad's own then)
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
    const float wholeAspect = p.srcHeightPx / p.srcWidthPx;  // before the composite
    p.compose = MakeCompose(in.runs, in.runCount);
    p.srcHeightPx *= p.compose.height;  // the composite's own pixels (1:1 with the source's)
    p.aspect = p.srcHeightPx / p.srcWidthPx;
    const float sizeAspect = in.keepBottom ? wholeAspect : p.aspect;  // what the size is worked out for
    p.distance = vrui::Clamp(in.distance, 0.5f, 5.0f);
    p.tiltDeg = vrui::Clamp(in.tiltDeg, -45.0f, 20.0f);
    p.edgeLimitDeg = EdgeLimitDeg(in.headset);
    float tanHalf = 0.0f;
    if (in.widthDeg >= 1.0f) {
        p.autoSize = false;
        tanHalf = std::tan(0.5f * vrui::Clamp(in.widthDeg, kLeastWidthDeg, kMostWidthDeg) * kDeg);
    } else if (in.heightDeg >= 1.0f) {
        p.autoSize = false;
        tanHalf = std::tan(0.5f * vrui::Clamp(in.heightDeg, kLeastWidthDeg, kMostWidthDeg) * kDeg) / sizeAspect;
    } else {
        tanHalf = AutoTanHalf(sizeAspect, p.tiltDeg, p.edgeLimitDeg);
    }
    if (in.keepBottom && p.compose.on) {
        // A flat quad facing the eye: its bottom edge's middle is atan(half-height) under its middle.
        const float bottom = p.tiltDeg * kDeg - std::atan(tanHalf * wholeAspect);
        float tilt = (bottom + std::atan(tanHalf * p.aspect)) / kDeg;
        // Lowered, the quad faces further down and its bottom corners reach a little further out:
        // auto-sized, it is raised just enough to keep them within the limit (its size stays; the
        // whole source's own tilt always fits, being taller at the same width).
        if (p.autoSize && WorstEdge(tanHalf, p.aspect, tilt) > p.edgeLimitDeg) {
            float lo = tilt, hi = p.tiltDeg;
            for (int i = 0; i < 40; ++i) {
                const float mid = 0.5f * (lo + hi);
                if (WorstEdge(tanHalf, p.aspect, mid) <= p.edgeLimitDeg) hi = mid;
                else lo = mid;
            }
            tilt = hi;
        }
        p.tiltDeg = tilt;
        p.keptBottom = true;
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
        in.runs[0] = Run{v.hudGaps[0], v.hudGaps[1]};
        in.runCount = 1;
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
           a.compose.on == b.compose.on && a.compose.cuts == b.compose.cuts && alike(a.compose.height * 100.0f, b.compose.height * 100.0f);
}

}  // namespace tsv::hudsingle
