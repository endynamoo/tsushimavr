#pragma once

// The Iai Flash's own look (the owner, 2026-12-18: "Iai flash needs some audio and visual feedback
// to show it's different"). Drawn with Ikazuchi's painter (render/BoltMath.h, shaders/bolt.hlsl) in
// its own colour (kSteel: a white core in a cold silver glow), added to the bolt's scene: one scene a
// stereo pair, each eye projecting the same world points with its own camera, held in frame
// generation by its keys (FgOverlayHold.h HoldBolt). Three pieces, each a fraction of a second:
//   the arc     the blade tip's own path as it leaves the scabbard and swings on (from kBeforeMs
//               before the flash to kSweepMs after it), a bright thin trail that fades from its
//               tail (each piece kPieceLifeS after the blade passed), with a fainter inner line
//               nearer the hilt
//   the dash    a straight line from where the onryō stood to the one dashed to, drawn out in
//               kDashDrawS and fading by kDashLifeS (only for a dash)
//   the cut     at the hit: a slash kCutLength long through where the blade met him, along the
//               draw's motion, cut in over kCutDrawS and fading by kCutLifeS, and a four-armed glint
//               that faces the eye, swelling and shrinking in kGlintLifeS
// And a pale edge pulse (EdgeAmount: the comfort vignette's sting ring, xr/Comfort.h WithSting)
// at the flash: up in kEdgeRiseS, gone by kEdgeLifeS. Nothing fills the view.
//
// Pure: no game or Windows code (tests/iai_fx_selftest.cpp).

#include <cmath>
#include <cstdint>
#include <cstring>

#include "render/BoltMath.h"

namespace tsv::iaifx {

inline constexpr const char* kName = "Iai fx";

// The painter's colour (shaders/bolt.hlsl `look.z`): 0 the bolt, 1 the aim's line, 2 the steel.
inline constexpr float kSteel = 2.0f;

// The arc.
inline constexpr uint64_t kBeforeMs = 60;    // the blade's path this long before the flash
inline constexpr uint64_t kSweepMs = 200;    // and on after it
inline constexpr float kPieceLifeS = 0.30f;  // each piece of the trail, after the blade passed
inline constexpr int kMostArc = 14;          // points of the tip's trail (13 pieces)
inline constexpr float kArcStepCm = 2.0f;    // a new point only this far from the last
inline constexpr float kArcJumpCm = 120.0f;  // a step longer than this ends the trail (a jump)
inline constexpr float kTipAlong = 0.92f;    // the trail's place on the blade (0 the base, 1 the tip)
inline constexpr float kInnerAlong = 0.55f;  // the fainter inner line's
inline constexpr float kArcRadius = 1.1f;    // cm, the core's
inline constexpr float kInnerRadius = 0.6f;
inline constexpr float kInnerLight = 0.5f;
// The dash.
inline constexpr int kDashPieces = 4;
inline constexpr float kDashDrawS = 0.06f;
inline constexpr float kDashLifeS = 0.45f;
inline constexpr float kDashHeight = 100.0f;  // cm above the feet
inline constexpr float kDashRadius = 0.8f;
// The cut.
inline constexpr int kCutPieces = 5;
inline constexpr float kCutLength = 160.0f;  // cm
inline constexpr float kCutDrawS = 0.04f;
inline constexpr float kCutLifeS = 0.45f;
inline constexpr float kCutRadius = 1.6f;  // the middle's; the ends taper to a third
inline constexpr float kGlintArm = 40.0f;  // cm at its largest
inline constexpr float kGlintLifeS = 0.25f;
inline constexpr float kGlintRadius = 0.7f;
// The edge pulse.
inline constexpr float kEdgeRiseS = 0.03f;
inline constexpr float kEdgeLifeS = 0.25f;
inline constexpr float kEdgeMost = 0.30f;  // the ring's alpha at fx_strength 1
inline constexpr float kEdgeInnerDeg = 30.0f;
inline constexpr float kEdgeOuterDeg = 60.0f;
inline constexpr float kEdgeTint[3] = {0.86f, 0.92f, 1.0f};
// The core's white flash: the first kFlashS of each piece.
inline constexpr float kFlashS = 0.05f;

// The segments of one effect at most (the bolt scene has bolt::kSegments in all).
inline constexpr int kMostSegments = (kMostArc - 1) + (kMostArc - 1) / 2 + kDashPieces + kCutPieces + 4;
static_assert(kMostSegments <= bolt::kSegments, "the Iai's own fit in the bolt's scene");

inline bool Finite3(const float v[3]) { return std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]); }
inline float Dist3(const float a[3], const float b[3]) {
    const float d[3] = {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
    return std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
}

// --- Light over time ----------------------------------------------------------------------------

// A piece's light `age` s after it was made, `life` s in all: full for the first 40 ms, then
// falling as (1 - u)^2. 0 before it and after.
inline float Fade(float age, float life) {
    if (!(age >= 0.0f) || !std::isfinite(age) || !(life > 0.04f) || age >= life) return 0.0f;
    if (age < 0.04f) return 1.0f;
    const float u = (age - 0.04f) / (life - 0.04f);
    return (1.0f - u) * (1.0f - u);
}

// The white core's share (the shader's `flash`): 1 for kFlashS, then gone by 3 kFlashS.
inline float CoreFlash(float age) {
    if (!(age >= 0.0f) || age >= 3.0f * kFlashS) return 0.0f;
    if (age < kFlashS) return 1.0f;
    return 1.0f - (age - kFlashS) / (2.0f * kFlashS);
}

// The edge pulse's ring alpha `age` s after the flash, at fx_strength `strength` (0 .. 2).
inline float EdgeAmount(float age, float strength) {
    if (!(age >= 0.0f) || !std::isfinite(age) || age >= kEdgeLifeS || !(strength > 0.0f)) return 0.0f;
    const float s = strength > 2.0f ? 2.0f : strength;
    const float a = kEdgeMost * s;
    if (age < kEdgeRiseS) return a * age / kEdgeRiseS;
    const float u = (age - kEdgeRiseS) / (kEdgeLifeS - kEdgeRiseS);
    const float v = a * (1.0f - u) * (1.0f - u);
    return v > 0.6f ? 0.6f : v;  // never more than this much of the edge: it is a cue, not a flash
}

// --- The impact frame (2026-12-18 second round) ---------------------------------------------------
// The owner: "Iai flash should do an impact frame". At the cut (and, weaker, an empty flash's draw):
// a white flash over the whole view for kImpactWhiteS, then an ink frame (near black) for
// kImpactInkS, then the pale edge pulse: the comfort vignette's sting ring stretched over the whole
// view (its inner edge kImpactInnerDeg, negative: the middle covered too). Time, not frames: about
// two images each at 90 Hz. Nothing of the headset's image is held or repeated.
inline constexpr float kImpactWhiteS = 0.022f;
inline constexpr float kImpactInkS = 0.022f;
inline constexpr float kImpactWhite = 0.55f;   // alpha at fx_strength 1 (the cut's)
inline constexpr float kImpactInk = 0.5f;
inline constexpr float kImpactEmpty = 0.5f;    // an empty flash's share (and no ink)
inline constexpr float kImpactMost = 0.85f;
inline constexpr float kImpactInnerDeg = -60.0f;
inline constexpr float kImpactOuterDeg = 5.0f;
inline constexpr float kInkTint[3] = {0.02f, 0.02f, 0.05f};
inline constexpr float kWhiteTint[3] = {1.0f, 1.0f, 1.0f};

// The view's ring now: its alpha (0 none), colour and edges.
struct Ring {
    float amount = 0.0f;
    float tint[3] = {};
    float innerDeg = 0.0f;
    float outerDeg = 0.0f;
};

// `age` s after the impact (below 0: none), `strong` the cut's (else an empty flash's), at
// fx_strength `strength`; then the edge pulse (EdgeAmount, from the same moment).
inline Ring ImpactRing(float age, bool strong, float strength, bool impact) {
    Ring r;
    if (!(age >= 0.0f) || !std::isfinite(age) || !(strength > 0.0f)) return r;
    const float k = strength > 2.0f ? 2.0f : strength;
    if (impact && age < kImpactWhiteS) {
        r.amount = std::fmin(kImpactMost, kImpactWhite * k * (strong ? 1.0f : kImpactEmpty));
        std::memcpy(r.tint, kWhiteTint, sizeof(r.tint));
        r.innerDeg = kImpactInnerDeg;
        r.outerDeg = kImpactOuterDeg;
        return r;
    }
    if (impact && strong && age < kImpactWhiteS + kImpactInkS) {
        r.amount = std::fmin(kImpactMost, kImpactInk * k);
        std::memcpy(r.tint, kInkTint, sizeof(r.tint));
        r.innerDeg = kImpactInnerDeg;
        r.outerDeg = kImpactOuterDeg;
        return r;
    }
    r.amount = EdgeAmount(age, k);
    std::memcpy(r.tint, kEdgeTint, sizeof(r.tint));
    r.innerDeg = kEdgeInnerDeg;
    r.outerDeg = kEdgeOuterDeg;
    return r;
}

// How much of a line drawn out over `drawS` shows `age` s in (0 .. 1).
inline float DrawnOut(float age, float drawS) {
    if (!(age >= 0.0f)) return 0.0f;
    if (!(drawS > 0.0f) || age >= drawS) return 1.0f;
    return age / drawS;
}

// The glint's arm (cm) `age` s after the cut: up to kGlintArm at a fifth of its life, then down.
inline float GlintArm(float age) {
    if (!(age >= 0.0f) || age >= kGlintLifeS) return 0.0f;
    const float peak = 0.2f * kGlintLifeS;
    if (age < peak) return kGlintArm * age / peak;
    const float u = (age - peak) / (kGlintLifeS - peak);
    return kGlintArm * (1.0f - u);
}

// --- The pieces ---------------------------------------------------------------------------------

// One reading of the katana in the world (cm): its first and last blade points.
struct Sample {
    uint64_t at = 0;
    float base[3] = {};
    float tip[3] = {};
};

inline void Along(const Sample& s, float along, float out[3]) {
    for (int k = 0; k < 3; ++k) out[k] = s.base[k] + (s.tip[k] - s.base[k]) * along;
}

// The last few readings, whatever the sword does (the pose job's, each image).
class Trail {
public:
    static constexpr int kKeep = 32;
    void Add(const Sample& s) {
        if (!Finite3(s.base) || !Finite3(s.tip)) return;
        if (n_ == kKeep) {
            for (int i = 1; i < kKeep; ++i) s_[i - 1] = s_[i];
            --n_;
        }
        s_[n_++] = s;
    }
    // Those from `since` on, oldest first, at most `most`. Returns the count.
    int Since(uint64_t since, Sample* out, int most) const {
        int count = 0;
        for (int i = 0; i < n_ && count < most; ++i) {
            if (s_[i].at >= since) out[count++] = s_[i];
        }
        return count;
    }
    void Clear() { n_ = 0; }
    int size() const { return n_; }

private:
    Sample s_[kKeep];
    int n_ = 0;
};

// The arc: the tip's points as the blade went (each with its time), built from the trail at the
// flash and grown by each reading until kSweepMs after it.
struct Arc {
    uint64_t flashAt = 0;
    int n = 0;
    uint64_t at[kMostArc] = {};
    float tip[kMostArc][3] = {};
    float inner[kMostArc][3] = {};
    bool closed = false;  // full, past kSweepMs, or a jump: no more points
    // Whether a reading at `s.at` may still join it.
    bool Open(uint64_t now) const { return n > 0 && !closed && now <= flashAt + kSweepMs; }
    // A reading: kept if it moved kArcStepCm from the last point; a jump closes it. Returns
    // whether it was kept.
    bool Add(const Sample& s) {
        if (closed || s.at + kBeforeMs < flashAt || s.at > flashAt + kSweepMs) return false;
        if (!Finite3(s.base) || !Finite3(s.tip)) return false;
        float t[3], m[3];
        Along(s, kTipAlong, t);
        Along(s, kInnerAlong, m);
        if (n > 0) {
            if (s.at <= at[n - 1]) return false;
            const float step = Dist3(t, tip[n - 1]);
            if (step > kArcJumpCm) {
                closed = true;
                return false;
            }
            if (step < kArcStepCm) return false;
        }
        if (n == kMostArc) {
            closed = true;
            return false;
        }
        at[n] = s.at;
        std::memcpy(tip[n], t, sizeof(t));
        std::memcpy(inner[n], m, sizeof(m));
        ++n;
        if (n == kMostArc) closed = true;
        return true;
    }
};

// The dash: from where the onryō stood to the one dashed to (feet, cm).
struct Dash {
    bool on = false;
    uint64_t at = 0;
    float from[3] = {};
    float to[3] = {};
};

// The cut: where the blade met him, and the draw's motion there (any length; none: across).
struct Cut {
    bool on = false;
    uint64_t at = 0;
    float centre[3] = {};
    float way[3] = {};  // unit, the slash's line
};

// The slash's line from the draw's motion `move` (any length), else across the line from `from`
// (the onryō) to `centre` (him), tilted down 25 degrees: unit, into `way`. False if nothing can
// be made of either.
inline bool CutWay(const float move[3], const float from[3], const float centre[3], float way[3]) {
    const float speed = move && Finite3(move) ? std::sqrt(move[0] * move[0] + move[1] * move[1] + move[2] * move[2]) : 0.0f;
    if (speed > 1.0f) {
        for (int k = 0; k < 3; ++k) way[k] = move[k] / speed;
        return true;
    }
    if (!from || !centre || !Finite3(from) || !Finite3(centre)) return false;
    const float dx = centre[0] - from[0], dy = centre[1] - from[1];
    const float flat = std::sqrt(dx * dx + dy * dy);
    if (!(flat > 1.0f)) {
        way[0] = 1.0f, way[1] = 0.0f, way[2] = 0.0f;
    } else {
        way[0] = -dy / flat, way[1] = dx / flat, way[2] = 0.0f;  // across, level
    }
    const float c = 0.9063f, s = -0.4226f;  // 25 degrees down
    way[0] *= c, way[1] *= c, way[2] = s;
    return true;
}

// Everything of the last flash.
struct Effect {
    float strength = 1.0f;  // fx_strength
    uint32_t seed = 1;      // this flash's, for the keys
    Arc arc;
    Dash dash;
    Cut cut;
    // Whether anything still shows `now`.
    bool Showing(uint64_t now) const {
        const auto live = [now](uint64_t at, float life) {
            return at && now >= at && static_cast<float>(now - at) / 1000.0f < life;
        };
        const uint64_t lastPiece = arc.n > 1 && arc.at[arc.n - 1] > arc.flashAt ? arc.at[arc.n - 1] : arc.flashAt;
        // Still growing (open), or its newest piece not faded yet.
        const bool arcLive = (arc.n > 0 && !arc.closed && now <= arc.flashAt + kSweepMs) ||
                             (arc.n > 1 && now < lastPiece + static_cast<uint64_t>(kPieceLifeS * 1000.0f));
        return arcLive || (dash.on && live(dash.at, kDashLifeS)) ||
               (cut.on && (live(cut.at, kCutLifeS) || live(cut.at, kGlintLifeS)));
    }
};

// A piece's key (FgOverlayHold.h HoldBolt): the flash's seed, the part and the piece; never 0 (the
// top bit set). HoldBolt matches a piece by its place in the scene and its key, so one of these
// equal to one of Ikazuchi's (bolt::KeyOf) at the same place would only be held as the same light.
inline uint32_t KeyOf(uint32_t seed, int part, int piece) {
    uint32_t k = (seed * 2654435761u) ^ (static_cast<uint32_t>(part) << 24) ^ (static_cast<uint32_t>(piece) * 40503u);
    k = (k ^ (k >> 15)) * 0x2C1B3C6Du;
    k ^= k >> 12;
    return k | 0x80000000u;
}

// The counts of what one Build put in the scene.
struct Made {
    int arc = 0;
    int inner = 0;
    int dash = 0;
    int cut = 0;
    int glint = 0;
    int dropped = 0;  // no room left in the scene (Ikazuchi's bolts took it)
    int total() const { return arc + inner + dash + cut + glint; }
};

namespace detail {

inline bool Put(bolt::Scene* out, const float a[3], const float b[3], float radius, float light, float flash,
                uint32_t key, Made* made) {
    if (!(light > 0.001f) || !(radius > 0.0f) || !Finite3(a) || !Finite3(b)) return false;
    if (out->count >= bolt::kSegments) {
        ++made->dropped;
        return false;
    }
    const int at = out->count++;
    std::memcpy(out->seg[at][0], a, sizeof(float) * 3);
    std::memcpy(out->seg[at][1], b, sizeof(float) * 3);
    out->look[at][0] = radius;
    out->look[at][1] = light;
    out->look[at][2] = kSteel;
    out->look[at][3] = flash;
    out->key[at] = key;
    return true;
}

}  // namespace detail

// The effect at `now` added to `out` (after what is in it, while there is room). `camera` (rows
// forward, left, up, then the position, as SparkMath.h's): the glint faces it; null: the world's
// axes. Returns what was put in.
inline Made Build(const Effect& e, uint64_t now, const float* camera, bolt::Scene* out) {
    Made made;
    if (!out) return made;
    const float k = e.strength > 2.0f ? 2.0f : e.strength;
    if (!(k > 0.0f)) return made;
    const auto ageOf = [now](uint64_t at) { return now >= at ? static_cast<float>(now - at) / 1000.0f : -1.0f; };
    // The arc: piece i from point i to i + 1, its age the newer end's (where the blade had got).
    const Arc& a = e.arc;
    for (int i = 0; i + 1 < a.n; ++i) {
        // Only the pieces the blade has passed after the flash shows (the ones before it at once).
        const uint64_t madeAt = a.at[i + 1] > a.flashAt ? a.at[i + 1] : a.flashAt;
        const float age = ageOf(madeAt);
        const float light = Fade(age, kPieceLifeS);
        if (!(light > 0.0f)) continue;
        const float fresh = light;  // thinner as it fades
        const float flash = CoreFlash(age);
        if (detail::Put(out, a.tip[i], a.tip[i + 1], kArcRadius * (0.45f + 0.55f * fresh), k * light, flash,
                        KeyOf(e.seed, 1, i), &made)) {
            ++made.arc;
        }
        if (i % 2 == 0 && i + 2 < a.n) {
            // The inner line, every other piece (two points along).
            if (detail::Put(out, a.inner[i], a.inner[i + 2], kInnerRadius * (0.5f + 0.5f * fresh),
                            k * kInnerLight * light, 0.0f, KeyOf(e.seed, 2, i), &made)) {
                ++made.inner;
            }
        }
    }
    // The dash: drawn out from where the onryō stood, then fading as one.
    if (e.dash.on) {
        const float age = ageOf(e.dash.at);
        const float light = Fade(age, kDashLifeS);
        const float shown = DrawnOut(age, kDashDrawS);
        if (light > 0.0f && shown > 0.0f) {
            float from[3], to[3];
            for (int c = 0; c < 3; ++c) {
                from[c] = e.dash.from[c] + (c == 2 ? kDashHeight : 0.0f);
                to[c] = e.dash.to[c] + (c == 2 ? kDashHeight : 0.0f);
            }
            for (int p = 0; p < kDashPieces; ++p) {
                const float t0 = static_cast<float>(p) / kDashPieces;
                if (t0 >= shown) break;
                const float t1 = std::fmin(static_cast<float>(p + 1) / kDashPieces, shown);
                float p0[3], p1[3];
                for (int c = 0; c < 3; ++c) {
                    p0[c] = from[c] + (to[c] - from[c]) * t0;
                    p1[c] = from[c] + (to[c] - from[c]) * t1;
                }
                // Brighter toward him.
                const float toward = 0.55f + 0.45f * t1;
                if (detail::Put(out, p0, p1, kDashRadius, k * light * toward, CoreFlash(age), KeyOf(e.seed, 3, p),
                                &made)) {
                    ++made.dash;
                }
            }
        }
    }
    // The cut: the slash through him, cut in from one end, the middle thickest; and the glint.
    if (e.cut.on) {
        const float age = ageOf(e.cut.at);
        const float light = Fade(age, kCutLifeS);
        const float shown = DrawnOut(age, kCutDrawS);
        if (light > 0.0f && shown > 0.0f) {
            for (int p = 0; p < kCutPieces; ++p) {
                const float t0 = static_cast<float>(p) / kCutPieces;
                if (t0 >= shown) break;
                const float t1 = std::fmin(static_cast<float>(p + 1) / kCutPieces, shown);
                float p0[3], p1[3];
                for (int c = 0; c < 3; ++c) {
                    p0[c] = e.cut.centre[c] + e.cut.way[c] * kCutLength * (t0 - 0.5f);
                    p1[c] = e.cut.centre[c] + e.cut.way[c] * kCutLength * (t1 - 0.5f);
                }
                const float mid = 0.5f * (t0 + t1);
                const float taper = 1.0f - 2.0f * std::fabs(mid - 0.5f);  // 1 in the middle, 0 at the ends
                const float radius = kCutRadius * (0.33f + 0.67f * taper) * (0.6f + 0.4f * light);
                if (detail::Put(out, p0, p1, radius, k * light * 1.2f, CoreFlash(age), KeyOf(e.seed, 4, p), &made)) {
                    ++made.cut;
                }
            }
        }
        const float arm = GlintArm(age);
        if (arm > 0.5f) {
            float left[3] = {0.0f, 1.0f, 0.0f}, up[3] = {0.0f, 0.0f, 1.0f};
            if (camera && std::isfinite(camera[4] + camera[5] + camera[6] + camera[8] + camera[9] + camera[10])) {
                for (int c = 0; c < 3; ++c) {
                    left[c] = camera[4 + c];
                    up[c] = camera[8 + c];
                }
            }
            const float* axes[2] = {left, up};
            for (int g = 0; g < 4; ++g) {
                const float* ax = axes[g % 2];
                const float sign = g < 2 ? 1.0f : -1.0f;
                // The upright arms a little longer: a star, not a cross.
                const float len = arm * (g % 2 ? 1.0f : 0.7f);
                float tip[3];
                for (int c = 0; c < 3; ++c) tip[c] = e.cut.centre[c] + sign * ax[c] * len;
                if (detail::Put(out, e.cut.centre, tip, kGlintRadius, k * 1.4f, 1.0f, KeyOf(e.seed, 5, g), &made)) {
                    ++made.glint;
                }
            }
        }
    }
    return made;
}

}  // namespace tsv::iaifx
