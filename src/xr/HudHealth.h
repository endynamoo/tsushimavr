#pragma once

// game_hud.txt `health` (the default; xr/GameHud.h): the single HUD quad with only the health bar,
// the game's prompt lines and the subtitles (docs/HUD-PERIPHERAL-CUES.md 4; the owner, 2026-12-16:
// "get rid of the Resolve icons and the style symbol in the bottom-right corner of the HUD, and
// just leave the health and our banners and stuff").
//
// Three kinds of UI pixel:
//   keep   on the quad: the rectangles kKeep (the health bar; the subtitles and the bottom
//          prompts such as STANDOFF; the centred prompt line, "LOW HEALTH! PRESS (+) TO HEAL.");
//   drop   nowhere, not the quad and not the eyes: kDrop (the Resolve pips over the bar; the stance
//          symbol, its arc and the tool icon at the bottom right). shaders/hud.hlsl multiplies
//          every pass by (1 - drop), so a dropped pip never comes back in the eyes at the rim;
//   world  the rest: the eyes out of a fight (xr/WorldUi.h), as before the single quad: the meters
//          over heads, interact prompts, markers. Nothing of it in a fight.
//
// The rectangles [snap: the HUD snapshots of 2026-12-16 09:05 to 09:07, 2688 x 2880, native
// stereo]: the game lays its bottom HUD out by the image's WIDTH at the bottom edge (the corners
// keep their 16:9 pixel size), so the bottom ones are measured in widths up from the bottom edge
// and hold for any eye shape and for 16:9; the centred prompt line is in shares of the height.
// Measured: the pips 0.041-0.062 widths up (u 0.097-0.206), the bar 0.025-0.030 (u 0.095-0.249),
// 28 rows apart; the stance symbol u 0.913-0.965, 0.029-0.080 up; LOW HEALTH v 0.56-0.62; STANDOFF
// v 0.855-0.884 (0.124-0.155 widths up). The margins: the bar gets longer with upgrades (to u
// 0.45), up to 7 pips (to u 0.29). The subtitles were never in a snapshot: their rectangle is the
// 16:9 layout's bottom band (UI-AUDIT.md), centred; the logged map with the rectangles drawn in
// (MapRectsText) shows the first headset run whether each element falls inside its own.
//
// The keep rectangles fade out over kKeepFeather outside their edges (the bar is only 0.02 of the
// height: a fade inside it would dim it); the drop rectangles are hard.
//
// Tight cutouts (fix/hud-cutouts; the owner, 2026-12-18: "The elements on the UI need tight cutouts
// because there is artifacts bleeding through"). [snap: hud_092402_686_0199_swap.png, 2026-12-18
// 09:24:02, the linger's held image] the quad showed "LOW HEALTH! PRESS (+) TO HEAL." with the grass
// behind it from u 0.44 to 0.72, and the whole bar's rectangle (u 0.03-0.39 of it lit) red with the
// world: the low-health look (a red, darker, greyer image) is drawn by the UI pass, so everything in a
// keep rectangle changed, and the mask (any change past its threshold) kept the world there.
//   - The rectangles fit their elements: the bar [snap: hud_092312_688_0194_ui.png: red at u
//     0.095-0.251, 0.024-0.031 widths up] u 0.08-0.45 (it grows to 0.45 with upgrades), 0.020 to 0.035
//     up (was u 0.03, 0.015 to 0.036); the prompt line [the snapshot above: its text u 0.34-0.69] u
//     0.27-0.73, v 0.55-0.63 (was 0.25-0.75, 0.54-0.64). The subtitles' place is still a guess: as it was.
//   - Inside them, only the element's own pixels (Gate): the text's rectangles keep a pixel only where
//     the UI's own colour (the least alpha that explains the change, and the colour drawn at it:
//     shaders/hud.hlsl own3) is light in EVERY channel (white and grey text, its anti-aliased edges
//     included); a darker, redder or greyer world moves at least one channel down, so its own colour
//     has a channel near 0 and it goes (game_hud.txt cut_ink, 0.6). The bar is red, so the colour test
//     cannot hold it: its rectangle keeps a pixel only where the UI covers it enough (the least alpha:
//     about 0.7 to 0.9 for the bar's opaque red, 0.25 to 0.4 for the red, darker look; cut_bar, 0.4).
//     Only the single quad: the eyes take the rest as before.
//
// The composite (xr/HudSingle.h Compose): the quad keeps only the keep rectangles' rows (Runs),
// from the first frame, so the quad shrinks to what remains and never grows back (no 30 s of the
// session's map, no jump when a prompt first shows). HudSingle.h Make (keepBottom) keeps the
// whole image's scale and its bottom edge where it was: the health bar stays where it has been,
// the kept rows above it.
//
// Pure (no Windows, D3D or game code): hud_health_selftest, which also checks that
// shaders/hud.hlsl has the same numbers.

#include <cmath>
#include <cstddef>
#include <cstdio>

#include "xr/HudLayout.h"
#include "xr/HudSingle.h"

namespace tsv::hudhealth {

// u0..u1 across; the rows a..b: widths up from the bottom edge (`bottom`), else v of the height.
// What a keep rectangle lets through on the quad (Gate): the UI's cover, or its light ink.
enum class Gate { None = 0, Cover, Ink };

struct Rect {
    float u0, a, u1, b;
    bool bottom;
    const char* name;
    Gate gate = Gate::None;
};

inline constexpr Rect kKeep[] = {
    {0.08f, 0.020f, 0.45f, 0.035f, true, "the health bar", Gate::Cover},
    {0.30f, 0.030f, 0.70f, 0.190f, true, "the subtitles and the bottom prompts", Gate::Ink},
    {0.27f, 0.55f, 0.73f, 0.63f, false, "the prompt line", Gate::Ink},
};
inline constexpr int kKeeps = static_cast<int>(sizeof(kKeep) / sizeof(kKeep[0]));
inline constexpr Rect kDrop[] = {
    {0.03f, 0.036f, 0.30f, 0.075f, true, "the Resolve pips"},
    {0.85f, 0.010f, 1.00f, 0.100f, true, "the stance and tools' corner"},
};
inline constexpr int kDrops = static_cast<int>(sizeof(kDrop) / sizeof(kDrop[0]));
inline constexpr float kKeepFeather = 0.006f;  // uv, outward
inline constexpr float kCutInk = 0.6f;   // game_hud.txt cut_ink: the ink's least channel
inline constexpr float kCutBar = 0.4f;   // cut_bar: the bar's least cover
inline constexpr float kCutSoft = 0.2f;  // each gate rises over this much past its level
inline constexpr float kMostCut = 0.95f;

// A cut_ink or cut_bar number as used: 0 (or under) is no gate, held under kMostCut; not a number: `def`.
inline float CutLevel(float v, float def) {
    if (!std::isfinite(v)) return def;
    return v <= 0.0f ? 0.0f : (v > kMostCut ? kMostCut : v);
}

// The image's width over its height (16:9 when not known).
inline float WidthOverHeight(unsigned width, unsigned height) {
    return width && height ? static_cast<float>(width) / static_cast<float>(height) : 16.0f / 9.0f;
}

// A rectangle's rows as v (0 top .. 1 bottom) on an image `wh` wide over high.
inline void Rows(const Rect& r, float wh, float* v0, float* v1) {
    if (r.bottom) {
        *v0 = 1.0f - r.b * wh;
        *v1 = 1.0f - r.a * wh;
    } else {
        *v0 = r.a;
        *v1 = r.b;
    }
}

// How far (uv) a point is outside a rectangle; negative inside (shaders/hud.hlsl Outside).
inline float Outside(float u, float v, const Rect& r, float wh) {
    float v0 = 0.0f, v1 = 0.0f;
    Rows(r, wh, &v0, &v1);
    const float du = std::fmax(r.u0 - u, u - r.u1);
    const float dv = std::fmax(v0 - v, v - v1);
    return std::fmax(du, dv);
}

inline float SmoothStep(float e0, float e1, float x) {
    float t = (x - e0) / (e1 - e0);
    t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
    return t * t * (3.0f - 2.0f * t);
}

// shaders/hud.hlsl KeepIn and DropIn over the lists.
inline float Keep(float u, float v, float wh) {
    float k = 0.0f;
    for (const Rect& r : kKeep) k = std::fmax(k, 1.0f - SmoothStep(0.0f, kKeepFeather, Outside(u, v, r, wh)));
    return k;
}
inline float Drop(float u, float v, float wh) {
    for (const Rect& r : kDrop) {
        if (Outside(u, v, r, wh) < 0.0f) return 1.0f;
    }
    return 0.0f;
}
// The quad's share of a pixel, and the eyes' (with the quad shown: the rest; without: all), drops
// out of both.
inline float QuadWhere(float u, float v, float wh) { return Keep(u, v, wh) * (1.0f - Drop(u, v, wh)); }
inline float EyesWhere(float u, float v, float wh, bool quadShown) {
    const float rest = quadShown ? 1.0f - QuadWhere(u, v, wh) : 1.0f;
    return rest * (1.0f - Drop(u, v, wh));
}

// --- The gates (shaders/hud.hlsl, the single quad's pass with `health`) -----------------------------

struct Rgb {
    float r, g, b;
};

inline float Max3(float a, float b, float c) { return std::fmax(a, std::fmax(b, c)); }
inline float Min3(float a, float b, float c) { return std::fmin(a, std::fmin(b, c)); }

// The least alpha that explains `post` as a colour drawn over `pre` (each channel: up over the room to
// white, or down over the room to black; the largest), and the colour drawn at it (its least channel):
// shaders/hud.hlsl least and own3.
struct Explained {
    float least = 0.0f;
    float ownMin = 0.0f;
    float ownMax = 0.0f;
};
inline Explained Explain(const Rgb& pre, const Rgb& post) {
    const float pc[3] = {pre.r, pre.g, pre.b}, qc[3] = {post.r, post.g, post.b};
    float need = 0.0f;
    for (int i = 0; i < 3; ++i) {
        const float up = (qc[i] - pc[i]) / std::fmax(1.0f - pc[i], 0.0001f);
        const float down = (pc[i] - qc[i]) / std::fmax(pc[i], 0.0001f);
        need = std::fmax(need, std::fmax(up, down));
    }
    Explained e;
    e.least = need < 0.0f ? 0.0f : (need > 1.0f ? 1.0f : need);
    float own[3];
    for (int i = 0; i < 3; ++i) own[i] = (qc[i] - (1.0f - e.least) * pc[i]) / std::fmax(e.least, 0.0001f);
    e.ownMin = Min3(own[0], own[1], own[2]);
    e.ownMax = Max3(own[0], own[1], own[2]);
    return e;
}

// A gate's share: 1 with no level (0), else rising from `level` over kCutSoft.
inline float GateAt(float value, float level) { return level > 0.0f ? SmoothStep(level, level + kCutSoft, value) : 1.0f; }
inline float InkGate(const Rgb& pre, const Rgb& post, float level) { return GateAt(Explain(pre, post).ownMin, level); }
inline float CoverGate(const Rgb& pre, const Rgb& post, float level) { return GateAt(Explain(pre, post).least, level); }

// The keep rectangles' shares at (u, v) by their gate: the bar's (cover) and the text's (ink).
inline void KeepByGate(float u, float v, float wh, float* cover, float* ink) {
    *cover = *ink = 0.0f;
    for (const Rect& r : kKeep) {
        const float k = 1.0f - SmoothStep(0.0f, kKeepFeather, Outside(u, v, r, wh));
        if (r.gate == Gate::Cover) *cover = std::fmax(*cover, k);
        if (r.gate == Gate::Ink) *ink = std::fmax(*ink, k);
    }
}

// The share of a quad pixel kept once gated (shaders/hud.hlsl `gated`): each rectangle by its own
// gate, over the keep as it was; 1 outside the keep rectangles (nothing to cut there).
inline float GateShare(float u, float v, float wh, const Rgb& pre, const Rgb& post, float cutInk, float cutBar) {
    float cover = 0.0f, ink = 0.0f;
    KeepByGate(u, v, wh, &cover, &ink);
    const float keep = std::fmax(cover, ink);
    if (keep <= 0.0001f) return 1.0f;
    const Explained e = Explain(pre, post);
    const float g = std::fmax(cover * GateAt(e.least, cutBar), ink * GateAt(e.ownMin, cutInk)) / keep;
    return g > 1.0f ? 1.0f : g;
}

// The composite's runs (HudSingle.h): the rows of no keep rectangle (with one map row's margin
// each side), at least hudsingle::kLeastGap tall, top to bottom; at most `most`. Returns how many.
inline int Runs(float wh, hudsingle::Run* out, int most) {
    if (!out || most <= 0) return 0;
    constexpr int kSteps = 720;  // v in steps of 1/720 (a 2880-row image: 4 rows a step)
    const float margin = 1.0f / static_cast<float>(hud::kMapRows);
    bool keep[kSteps] = {};
    for (const Rect& r : kKeep) {
        float v0 = 0.0f, v1 = 0.0f;
        Rows(r, wh, &v0, &v1);
        v0 -= margin;
        v1 += margin;
        for (int i = 0; i < kSteps; ++i) {
            const float a = static_cast<float>(i) / kSteps, b = static_cast<float>(i + 1) / kSteps;
            if (b > v0 && a < v1) keep[i] = true;
        }
    }
    int n = 0, start = -1;
    for (int i = 0; i <= kSteps; ++i) {
        const bool empty = i < kSteps && !keep[i];
        if (empty && start < 0) start = i;
        if (!empty && start >= 0) {
            const hudsingle::Run run{static_cast<float>(start) / kSteps, static_cast<float>(i) / kSteps};
            if (run.v1 - run.v0 >= hudsingle::kLeastGap - 1e-5f && n < most) out[n++] = run;
            start = -1;
        }
    }
    return n;
}

// A map cell's kept share: the mean of QuadWhere at hud::kMapSub x kMapSub points in it, as the
// shader's map samples it. For the map's readings (the composite's rows, the HUD's presence).
inline float CellKeep(int row, int col, float wh) {
    float sum = 0.0f;
    for (int y = 0; y < hud::kMapSub; ++y) {
        for (int x = 0; x < hud::kMapSub; ++x) {
            const float u = (static_cast<float>(col) + (x + 0.5f) / hud::kMapSub) / hud::kMapCols;
            const float v = (static_cast<float>(row) + (y + 0.5f) / hud::kMapSub) / hud::kMapRows;
            sum += QuadWhere(u, v, wh);
        }
    }
    return sum / static_cast<float>(hud::kMapSub * hud::kMapSub);
}

// A map cell's kind: 2 drop (its middle in a drop rectangle), 1 keep (a quarter of it kept), 0 the
// world.
inline int CellKind(int row, int col, float wh) {
    const float u = (static_cast<float>(col) + 0.5f) / hud::kMapCols;
    const float v = (static_cast<float>(row) + 0.5f) / hud::kMapRows;
    if (Drop(u, v, wh) > 0.5f) return 2;
    return CellKeep(row, col, wh) >= 0.25f ? 1 : 0;
}

// The map's rows that meet any rectangle, with the rectangles drawn in, one character a cell, rows
// split by '|': kept '#' (UI a quarter of the time or more), '+' (less), 'k' (none); dropped 'X'
// (UI) or 'd'; the world ':' (UI) or '.'. `first`, `last`: the rows written. Returns the length.
inline int MapRectsText(const hud::UiMap& m, float wh, char* out, size_t size, int* first, int* last) {
    if (!out || size == 0) return 0;
    size_t n = 0;
    *first = *last = -1;
    for (int r = 0; r < hud::kMapRows; ++r) {
        bool meets = false;
        for (int c = 0; c < hud::kMapCols && !meets; ++c) meets = CellKind(r, c, wh) != 0;
        if (!meets) continue;
        if (*first < 0) *first = r;
        if (*last >= 0 && n + 1 < size) out[n++] = '|';
        *last = r;
        for (int c = 0; c < hud::kMapCols; ++c) {
            const float s = m.Share(r, c);
            const int kind = CellKind(r, c, wh);
            const char ch = kind == 1   ? (s >= 0.25f ? '#' : s > 0.0f ? '+' : 'k')
                            : kind == 2 ? (s > 0.0f ? 'X' : 'd')
                                        : (s > 0.0f ? ':' : '.');
            if (n + 1 < size) out[n++] = ch;
        }
    }
    out[n] = '\0';
    return static_cast<int>(n);
}

}  // namespace tsv::hudhealth
