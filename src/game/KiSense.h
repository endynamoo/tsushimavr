#pragma once

// Ki sense's marks (ki_levels.txt `sense`, KiLevel.h, docs/KI-LEVELS.md): over each enemy near
// the onryō, an up chevron (his Ki more than 10 above yours), a down chevron (more than 10 below)
// or a dash (within 10). Drawn by the highlight's own pipeline (render/Highlight.h), as the
// dropped-weapon finder's markers are (WeaponFinder.h ProjectMarker): a filled glowing stroke of
// glow::kPoints points, nearly constant in angular size, with no depth (it shows through grass),
// projected in each eye with that eye's camera. The colour is the highlight shader's hue: up the
// highlight's orange (0), down the Uncommon green (2), even the Common grey (1); the shapes differ
// too, so it reads without colour.
//
// No game or Windows code (tests/ki_level_selftest.cpp).

#include <cmath>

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

// One mark, in the world: his feet (cm, Z up), what it says, how strong (0 to 1).
struct Mark {
    float feet[3] = {};
    kilevel::Sense sense = kilevel::Sense::Even;
    float strength = 0.0f;
};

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

// The mark in one image (as finder::ProjectMarker): `camera` rows forward, left, up and position.
// False when there is nothing to show (off, behind the eye, nonsense).
inline bool Project(const Mark& m, const float camera[16], float tanH, float tanV, glow::Glow* out) {
    *out = glow::Glow();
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
    const float cx = -along[1] * scale;
    const float cy = along[2] * scale;
    const float radius = distance * std::tan(angle) * scale;
    for (int i = 0; i < glow::kPoints; ++i) {
        float x = 0.0f, y = 0.0f;
        Shape(m.sense, i, &x, &y);
        out->point[i][0] = cx + x * radius;
        out->point[i][1] = cy + y * radius;
        out->point[i][2] = kStroke * radius;
        out->point[i][3] = 1.0f;
    }
    out->aspect = tanH / tanV;
    out->fill = 1.0f;
    out->hue = HueOf(m.sense);
    out->strength = m.strength > 1.0f ? 1.0f : m.strength;
    return true;
}

}  // namespace tsv::kisense
