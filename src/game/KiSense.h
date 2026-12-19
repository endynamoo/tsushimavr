#pragma once

// Ki sense's marks (ki_levels.txt `sense`, KiLevel.h, docs/KI-LEVELS.md): over each enemy near
// the onryō, an up chevron (his Ki more than 10 above yours), a down chevron (more than 10 below)
// or a dash (within 10). Drawn by the highlight's own pipeline (render/Highlight.h), as the
// dropped-weapon finder's markers are (WeaponFinder.h ProjectMarker): a filled glowing stroke of
// glow::kPoints points, nearly constant in angular size, with no depth (it shows through grass),
// projected in each eye with that eye's camera. The colour is the highlight shader's hue: up the
// highlight's orange (0), down the Uncommon green (2), even the Common grey (1); the shapes differ
// too, so it reads without colour. Over a close one (`sense_close`), its Ki in digits of the same
// stroke. Each glow is drawn in its own box (render/Highlight.h DrawBoxed), and held across frame
// generation's made frames as the finder's markers are (render/FgOverlayHold.h).
//
// No game or Windows code (tests/ki_level_selftest.cpp).

#include <cmath>
#include <cstdint>
#include <initializer_list>

#include "game/KiLevel.h"
#include "game/WeaponFinder.h"
#include "render/GlowMath.h"

namespace tsv::kisense {

inline constexpr int kMostMarks = 8;
inline constexpr float kHeadCm = 185.0f;   // the mark's base over his feet (a person's head)
inline constexpr float kSize = 1.6f;       // of the finder's marker (finder::MarkerAngle)
inline constexpr float kHalfWide = 1.5f;   // the chevron's half width, in its radii
inline constexpr float kHalfTall = 0.6f;   // its half height
inline constexpr float kStroke = 0.32f;    // the stroke's radius, in its radii

inline float HueOf(kilevel::Sense s) {
    return s == kilevel::Sense::Up ? 0.0f : s == kilevel::Sense::Down ? 2.0f : 1.0f;
}

// The enemy's Ki over a close one's mark (ki_levels.txt `sense_close`, fix/ki-marks 2026-12-18): its
// digits drawn by the same pipeline, each digit one more glow, a seven-segment figure traced as one
// stroke of glow::kPoints points (a part drawn twice where the pen would lift). It replaces the close
// banner ("Ki 35: even (yours 28)"), which drew and sent a new strip on the XR thread every 2 s in a fight.
inline constexpr int kDigitsPerMark = 3;      // Ki up to 999 (the cap is 120)
inline constexpr float kDigitTall = 2.0f;     // a digit's height, in the mark's radii
inline constexpr float kDigitWide = 1.1f;     // its width
inline constexpr float kDigitGap = 0.55f;     // between two digits
inline constexpr float kDigitLift = 1.25f;    // its foot over the mark's middle (the chevron's top + its stroke)
inline constexpr float kDigitStroke = 0.17f;  // its stroke's radius, in the mark's radii

// One mark, in the world: the enemy's feet (cm, Z up), what it says, how strong (0 to 1), and the
// Ki written over it (-1: none, beyond `sense_close`).
struct Mark {
    float feet[3] = {};
    kilevel::Sense sense = kilevel::Sense::Even;
    float strength = 0.0f;
    int ki = -1;
};

// A digit's stroke: up to glow::kPoints corners of its cell (x 0 left to 1 right, y 0 foot to 1 top);
// `count` of them are used.
struct DigitPath {
    int count = 0;
    float p[glow::kPoints][2] = {};
};

inline DigitPath DigitOf(int d) {
    // The cell's corners: top left, top right, middle left, middle right, foot left, foot right.
    constexpr float TL[2] = {0, 1}, TR[2] = {1, 1}, ML[2] = {0, 0.5f}, MR[2] = {1, 0.5f}, BL[2] = {0, 0}, BR[2] = {1, 0};
    const float* path[glow::kPoints] = {};
    int n = 0;
    auto put = [&](std::initializer_list<const float*> corners) {
        for (const float* c : corners) path[n++] = c;
    };
    static constexpr float kFlag[2] = {0.2f, 0.8f}, kOneTop[2] = {0.55f, 1}, kOneFoot[2] = {0.55f, 0};
    switch (d) {
        case 0: put({TL, TR, BR, BL, TL}); break;
        case 1: put({kFlag, kOneTop, kOneFoot}); break;
        case 2: put({TL, TR, MR, ML, BL, BR}); break;
        case 3: put({TL, TR, MR, ML, MR, BR, BL}); break;
        case 4: put({TL, ML, MR, TR, BR}); break;
        case 5: put({TR, TL, ML, MR, BR, BL}); break;
        case 6: put({TR, TL, BL, BR, MR, ML}); break;
        case 7: put({TL, TR, BR}); break;
        case 8: put({TL, TR, MR, ML, BL, BR, MR, ML, TL}); break;
        case 9: put({MR, ML, TL, TR, BR, BL}); break;
        default: break;
    }
    DigitPath out;
    out.count = n;
    for (int i = 0; i < n; ++i) {
        out.p[i][0] = path[i][0];
        out.p[i][1] = path[i][1];
    }
    return out;
}

// The digits of `ki` (0 to 999), most significant first; their count (0 for none).
inline int DigitsOf(int ki, int out[kDigitsPerMark]) {
    if (ki < 0 || ki > 999) return 0;
    const int n = ki >= 100 ? 3 : ki >= 10 ? 2 : 1;
    for (int i = n - 1; i >= 0; --i) {
        out[i] = ki % 10;
        ki /= 10;
    }
    return n;
}

// Stable places in the image's list (FrameCapture.h kiMarks): an enemy keeps the place it had while it
// stays marked, so a made frame of frame generation (render/FgOverlayHold.h) mixes each mark with its
// own earlier self, never with a neighbour's; a new one takes the place free the longest. `held` (the
// enemies by place, 0 free) and `freed` (when each place last held one) live across images; `who` are
// this image's picks (at most kMostMarks, none 0); `place` gets each one's. Returns the places used
// (the highest place + 1).
inline int Places(uint64_t held[kMostMarks], uint64_t freed[kMostMarks], const uint64_t* who, int n, uint64_t now,
                  int* place) {
    n = n < 0 ? 0 : n > kMostMarks ? kMostMarks : n;
    for (int s = 0; s < kMostMarks; ++s) {
        if (!held[s]) continue;
        bool still = false;
        for (int i = 0; i < n && !still; ++i) still = who[i] == held[s];
        if (!still) {
            held[s] = 0;
            freed[s] = now;
        }
    }
    for (int i = 0; i < n; ++i) {
        place[i] = -1;
        for (int s = 0; s < kMostMarks; ++s) {
            if (held[s] == who[i]) place[i] = s;
        }
    }
    for (int i = 0; i < n; ++i) {
        if (place[i] >= 0) continue;
        int best = -1;
        for (int s = 0; s < kMostMarks; ++s) {
            if (!held[s] && (best < 0 || freed[s] < freed[best])) best = s;
        }
        if (best < 0) break;  // not reached: n <= kMostMarks
        held[best] = who[i];
        place[i] = best;
    }
    int used = 0;
    for (int s = 0; s < kMostMarks; ++s) {
        if (held[s]) used = s + 1;
    }
    return used;
}

// The stroke's points in the mark's own frame (x right, y up, radii): up "^", down "v", even "-".
inline void Shape(kilevel::Sense s, int i, float* x, float* y) {
    const float t = static_cast<float>(i) / static_cast<float>(glow::kPoints - 1);
    *x = (2.0f * t - 1.0f) * kHalfWide;
    const float peak = 1.0f - std::fabs(2.0f * t - 1.0f);  // 0 at the ends, 1 in the middle
    switch (s) {
        case kilevel::Sense::Up: *y = kHalfTall * (2.0f * peak - 1.0f); break;
        case kilevel::Sense::Down: *y = -kHalfTall * (2.0f * peak - 1.0f); break;
        default: *y = 0.0f; *x *= 0.8f; break;
    }
}

// Where the mark is in one image (Y's units, 1 the top edge): its middle and its radius.
struct Placed {
    float cx = 0.0f, cy = 0.0f, radius = 0.0f;
};

// The mark in one image (as finder::ProjectMarker): `camera` rows forward, left, up and position.
// False when there is nothing to show (off, behind the eye, nonsense).
inline bool Place(const Mark& m, const float camera[16], float tanH, float tanV, Placed* at) {
    *at = Placed();
    if (!(m.strength > 0.0f) || !(tanH > 0.01f) || !(tanV > 0.01f)) return false;
    float d[3];
    for (int k = 0; k < 3; ++k) d[k] = m.feet[k] - camera[12 + k];
    d[2] += kHeadCm;
    const float first = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    const float angle = finder::MarkerAngle(first, kSize);
    d[2] += finder::LiftCm(first, angle);
    const float distance = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    float along[3] = {};
    for (int row = 0; row < 3; ++row) {
        for (int k = 0; k < 3; ++k) along[row] += d[k] * camera[row * 4 + k];
    }
    if (!(along[0] >= glow::kNearest) || !std::isfinite(along[0]) || !std::isfinite(along[1]) ||
        !std::isfinite(along[2]) || !std::isfinite(distance)) {
        return false;
    }
    const float scale = 1.0f / (along[0] * tanV);
    at->cx = -along[1] * scale;
    at->cy = along[2] * scale;
    at->radius = distance * std::tan(angle) * scale;
    return std::isfinite(at->cx) && std::isfinite(at->cy) && std::isfinite(at->radius) && at->radius > 0.0f;
}

inline bool Project(const Mark& m, const float camera[16], float tanH, float tanV, glow::Glow* out) {
    *out = glow::Glow();
    Placed at;
    if (!Place(m, camera, tanH, tanV, &at)) return false;
    for (int i = 0; i < glow::kPoints; ++i) {
        float x = 0.0f, y = 0.0f;
        Shape(m.sense, i, &x, &y);
        out->point[i][0] = at.cx + x * at.radius;
        out->point[i][1] = at.cy + y * at.radius;
        out->point[i][2] = kStroke * at.radius;
        out->point[i][3] = 1.0f;
    }
    out->aspect = tanH / tanV;
    out->fill = 1.0f;
    out->hue = HueOf(m.sense);
    out->strength = m.strength > 1.0f ? 1.0f : m.strength;
    return true;
}

// The Ki over the mark in one image: a glow a digit, centred over the chevron, in its colour. Every
// one of `out` is set (the unused ones off); returns the digits shown (0: no Ki, or no mark).
inline int ProjectDigits(const Mark& m, const float camera[16], float tanH, float tanV,
                         glow::Glow out[kDigitsPerMark]) {
    for (int j = 0; j < kDigitsPerMark; ++j) out[j] = glow::Glow();
    int digits[kDigitsPerMark] = {};
    const int n = DigitsOf(m.ki, digits);
    Placed at;
    if (n == 0 || !Place(m, camera, tanH, tanV, &at)) return 0;
    const float wide = static_cast<float>(n) * kDigitWide + static_cast<float>(n - 1) * kDigitGap;
    for (int j = 0; j < n; ++j) {
        const DigitPath path = DigitOf(digits[j]);
        const float left = -0.5f * wide + static_cast<float>(j) * (kDigitWide + kDigitGap);
        glow::Glow& g = out[j];
        for (int i = 0; i < path.count; ++i) {
            g.point[i][0] = at.cx + (left + path.p[i][0] * kDigitWide) * at.radius;
            g.point[i][1] = at.cy + (kDigitLift + path.p[i][1] * kDigitTall) * at.radius;
            g.point[i][2] = kDigitStroke * at.radius;
            g.point[i][3] = 1.0f;
        }
        g.aspect = tanH / tanV;
        g.fill = 1.0f;
        g.hue = HueOf(m.sense);
        g.strength = m.strength > 1.0f ? 1.0f : m.strength;
    }
    return n;
}

}  // namespace tsv::kisense
