#pragma once

// Small pure helpers the onryō's thrown arts share (Onibi.h, Tsukumo.h): the upgrade's rank, the
// hand a cast lives in, a sound's side and loudness for a world point, the world's clock, and
// whether a flight passed through a point. No game or Windows code (tests/onibi_selftest.cpp).

#include <cmath>

namespace tsv::arthelp {

// The upgrades of docs/JUTSU-TREE.md 4.3 (the skill tree sets them; the art's file's `rank` until
// then).
inline constexpr int kMostRank = 3;
inline int ClampRank(int r) { return r < 1 ? 1 : r > kMostRank ? kMostRank : r; }
inline const char* RankName(int r) { return r >= 3 ? "III" : r == 2 ? "II" : "I"; }

// The hand an art lives in, from the cast's (0 the left, 1 the right, 2 both): both hands, the
// right, unless the right is busy and the left free.
inline int HandFor(int castHand, bool rightFree, bool leftFree) {
    if (castHand == 0 || castHand == 1) return castHand;
    if (!rightFree && leftFree) return 0;
    return 1;
}

// A sound's pan for a world point (cm) from the eye: its share along the eye's right, at most
// kMostPan (the jutsu's sounds stay round the head); its gain by distance (full within kNearCm,
// kLeastGain past kFarCm).
inline constexpr float kMostPan = 0.8f;
inline constexpr float kNearCm = 300.0f;
inline constexpr float kFarCm = 2800.0f;
inline constexpr float kLeastGain = 0.25f;

inline void PanGain(const float eye[3], const float right[3], const float at[3], float* pan, float* gain) {
    const float d[3] = {at[0] - eye[0], at[1] - eye[1], at[2] - eye[2]};
    const float len = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    float p = 0.0f, g = 1.0f;
    if (len > 1.0f && std::isfinite(len)) {
        p = (d[0] * right[0] + d[1] * right[1] + d[2] * right[2]) / len;
        p = kMostPan * (p < -1.0f ? -1.0f : p > 1.0f ? 1.0f : p);
        if (len > kNearCm) {
            const float k = (len - kNearCm) / (kFarCm - kNearCm);
            g = 1.0f - (1.0f - kLeastGain) * (k > 1.0f ? 1.0f : k);
        }
    }
    if (pan) *pan = std::isfinite(p) ? p : 0.0f;
    if (gain) *gain = g;
}

// The world's seconds in `real` seconds at the game's time scale (NAN: not known, 1): an art's
// clock and its flights go with the world (the perfect parry's slow motion, a pause), while the
// player's hands keep their own time. A step is at most kMostStepS (a hitch, a load).
inline constexpr float kMostStepS = 0.1f;
inline constexpr float kStillScale = 0.02f;  // under this the world stands still (a pause, a menu)
inline float WorldStep(float real, float scale) {
    if (!(real > 0.0f)) return 0.0f;
    if (real > kMostStepS) real = kMostStepS;
    if (!std::isfinite(scale)) return real;
    if (scale < kStillScale) return 0.0f;
    return real * (scale > 1.0f ? 1.0f : scale);
}

// How near the way from `a` to `b` came to `point` (cm).
inline float SegmentNear(const float a[3], const float b[3], const float point[3]) {
    float ab[3], ap[3], l2 = 0.0f, along = 0.0f;
    for (int k = 0; k < 3; ++k) {
        ab[k] = b[k] - a[k];
        ap[k] = point[k] - a[k];
        l2 += ab[k] * ab[k];
        along += ab[k] * ap[k];
    }
    float t = l2 > 1.0e-6f ? along / l2 : 0.0f;
    t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
    float d2 = 0.0f;
    for (int k = 0; k < 3; ++k) {
        const float d = a[k] + ab[k] * t - point[k];
        d2 += d * d;
    }
    return std::sqrt(d2);
}

// 0 at `from` and under, 1 at `to` and over, smooth between.
inline float Smooth(float v, float from, float to) {
    float t = to > from ? (v - from) / (to - from) : (v >= to ? 1.0f : 0.0f);
    t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
    return t * t * (3.0f - 2.0f * t);
}

}  // namespace tsv::arthelp
