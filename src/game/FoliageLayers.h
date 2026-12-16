#pragma once

// Foliage layers (foliage.txt, docs/FOLIAGE-LOD.md): one scale for each of the grass system's
// distances, kept in line with each other in the headset, and changed gradually. No game or
// Windows code here, so the logic can be tested on its own.
//
// The game's grass has four distances [static, build v1053.9.1110.1020]:
// - the ring where a tile changes from 15-point to 7-point blades: 1250 cm (GrassDetail.h);
// - the shader's ramp that morphs the near blades into the simple shape: 1000 to 1250;
// - a second shader range, 500 to 2500, that the mod did not scale before (which part of the
//   blade it fades is not known: the shader is not read; flower heads are the suspect);
// - the far end, where tiles are no longer drawn: 21000 cm.
// The CPU's two (the ring and the far end) are times the view's LOD scale `s` (View+0x688,
// clamped to 0..2). The shader's two are times tanV * 2.0702 instead (a 51.6 degree vertical
// FOV's 1/tan): in flat play both are about 1, but with the headset's tanV of about 1.43 the
// shader's ranges end at about a third of their distance while `s` follows another rule. Each
// tile switches whole, so where the ranges do not meet the field shows bands, and their edges
// pop as Jin runs. `align` multiplies the shader's ranges by tanV * 2.0702 * s, so each ends at
// the same true distance as the CPU rule it goes with.
//
// s itself is the quality setting times a FOV term times LOD_ADJUST (id 4 of the environment
// set, SteadyRender.h), which world volumes blend as Jin moves. `bushes` multiplies LOD_ADJUST,
// so every mesh's LOD (bushes, trees, rocks); the grass hooks take it back out of their rules.

#include "game/GrassDetail.h"

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>

namespace tsv::foliage {

// The shader's factor, 1/tan(25.8 deg), at +0x1155CAC; read by +0x806C00. Checked at start.
inline constexpr uintptr_t kShaderKOffset = 0x1155CAC;
inline constexpr float kShaderK = 2.0701570510864258f;

// The draw pass's second range, in xmm12 and xmm11 at the draw hook (GrassDetail.h kDrawOffset).
inline constexpr float kSecondStart = 500.0f;  // cm
inline constexpr float kSecondEnd = 2500.0f;
// The far end (+0x798A06, 21000^2 at +0x114CBF8). Not moved by a register; the tile hook moves
// it through s (xmm15), and takes that back out of the ring (xmm13).
inline constexpr float kFarEnd = 21000.0f;  // cm

// Environment set ids (SteadyRender.h layout). TERRAIN_GRASS_SPEC_FADE_*: "scaled by LODAdjust
// so that it can match the distance at which grass is drawn".
inline constexpr int kLodAdjustId = 4;
inline constexpr int kSpecFadeStartId = 132;
inline constexpr int kSpecFadeEndId = 133;

enum Layer : int { kGrass = 0, kFlowers, kFar, kBushes, kShadows, kLayerCount };

inline const char* LayerName(int layer) {
    switch (layer) {
        case kGrass: return "grass";
        case kFlowers: return "flowers";
        case kFar: return "far";
        case kBushes: return "bushes";
        case kShadows: return "shadows";
        default: return "?";
    }
}

// Valid ranges; anything else (NAN too) is "not given".
inline constexpr float kLeast[kLayerCount] = {1.0f, 1.0f, 0.5f, 0.5f, 0.5f};
inline constexpr float kMost[kLayerCount] = {4.0f, 8.0f, 3.0f, 3.0f, 4.0f};
inline constexpr float kDefaultBlend = 3.0f;  // s
inline constexpr float kMostBlend = 30.0f;
inline constexpr float kBattleHold = 5.0f;  // s without a big battle before the cap is lifted

// The view's pace (MaskClock below). Every change's `blend` runs at full speed only while the
// head turns fast or at a cut; while the view holds still it takes `still` seconds instead.
// Bout 229: the battle cap's 3 s ramp drew the ring in by 17.6 m and the flower range by 35 m in
// plain sight, and the owner marked it five times.
inline constexpr float kDefaultStill = 20.0f;  // s
inline constexpr float kMostStill = 120.0f;
inline constexpr float kTurnSlow = 30.0f;      // deg/s: at or under it, the still pace
inline constexpr float kTurnFast = 120.0f;     // deg/s: at or over it, the full pace
inline constexpr float kCutCm = 300.0f;        // the view jumped this far in one pair: a cut
inline constexpr float kCutDegrees = 45.0f;    // or turned this far
inline constexpr double kNoViewSeconds = 0.25; // no view for this long: the full pace (menus)
inline constexpr float kTurnSmoothing = 0.1f;  // s, the turn rate's low-pass

// The morph's share of the ring (`edge`): 1 ends the morph where the tiles switch. If the shader
// measures view depth (not read: [guess]), a blade at the side of the 109 degree view is nearer
// in depth than in distance, so it is not yet morphed when its tile switches; an edge of
// cos(the half FOV), about 0.6, would hide that switch too, at the cost of detail near the ring.
inline constexpr float kLeastEdge = 0.4f;

inline bool InRange(float v, float least, float most) { return v >= least && v <= most; }

// foliage.txt. Words, one or more on a line, any order; unknown words are ignored.
struct Settings {
    bool file = false;   // foliage.txt is there
    bool off = false;    // "off": the game's own distances, no align, no centring
    float scale[kLayerCount] = {NAN, NAN, NAN, NAN, NAN};  // NAN: not given (shadows: unused)
    float blend = kDefaultBlend;
    float battle = NAN;  // the foliage layers' cap in a big battle; NAN: steady_render.txt's
    bool align = true;
    bool centre = true;
    float still = kDefaultStill;  // s, a change's length while the view holds still
    float edge = 1.0f;            // the morph's end, as a share of the ring
    // Riding (RideFoliage.h, docs/RIDE-POPIN.md): above `rideSpeed` on a horse the far end,
    // the meshes' LOD and the shadows reach further, by these factors on top of the above.
    bool ride = true;             // `ride on|off`
    float rideFar = 1.33f;        // `ride_far <1..2>`
    float rideBushes = 1.5f;      // `ride_bushes <1..2>`
    float rideShadows = 1.0f;     // `ride_shadows <1..2>`
    float rideSpeed = 4.0f;       // `ride_speed <2..30>`, m/s
    bool probe = true;            // `probe on|off`: the ride line once a second in the saddle
};

inline constexpr float kRideLeast = 1.0f;
inline constexpr float kRideMost = 2.0f;
inline constexpr float kRideSpeedLeast = 2.0f;
inline constexpr float kRideSpeedMost = 30.0f;

inline bool ReadNumber(const std::string& text, size_t& at, float& out) {
    while (at < text.size() && (text[at] == ' ' || text[at] == '\t')) ++at;
    const char* begin = text.c_str() + at;
    char* end = nullptr;
    const float v = std::strtof(begin, &end);
    if (end == begin) return false;
    at += static_cast<size_t>(end - begin);
    out = v;
    return true;
}

inline Settings Parse(const std::string& text, bool file = true) {
    Settings s;
    s.file = file;
    size_t at = 0;
    while (at < text.size()) {
        while (at < text.size() && !std::isalpha(static_cast<unsigned char>(text[at]))) {
            if (text[at] == '#') {  // a comment runs to the end of its line
                while (at < text.size() && text[at] != '\n') ++at;
            } else {
                ++at;
            }
        }
        std::string word;
        while (at < text.size() && (std::isalpha(static_cast<unsigned char>(text[at])) ||
                                    text[at] == '_')) {
            word += static_cast<char>(std::tolower(static_cast<unsigned char>(text[at])));
            ++at;
        }
        if (word.empty()) break;
        float v = NAN;
        int layer = -1;
        if (word == "grass") layer = kGrass;
        else if (word == "flowers" || word == "flower") layer = kFlowers;
        else if (word == "far") layer = kFar;
        else if (word == "bushes" || word == "bush") layer = kBushes;
        if (layer >= 0) {
            if (ReadNumber(text, at, v) && InRange(v, kLeast[layer], kMost[layer])) {
                s.scale[layer] = v;
            }
        } else if (word == "blend") {
            if (ReadNumber(text, at, v) && InRange(v, 0.0f, kMostBlend)) s.blend = v;
        } else if (word == "battle") {
            if (ReadNumber(text, at, v) && InRange(v, 1.0f, 4.0f)) s.battle = v;
        } else if (word == "still") {
            if (ReadNumber(text, at, v) && InRange(v, 0.0f, kMostStill)) s.still = v;
        } else if (word == "edge") {
            if (ReadNumber(text, at, v) && InRange(v, kLeastEdge, 1.0f)) s.edge = v;
        } else if (word == "ride_far" || word == "ride_bushes" || word == "ride_shadows") {
            if (ReadNumber(text, at, v) && InRange(v, kRideLeast, kRideMost)) {
                (word == "ride_far" ? s.rideFar : word == "ride_bushes" ? s.rideBushes
                                                                        : s.rideShadows) = v;
            }
        } else if (word == "ride_speed") {
            if (ReadNumber(text, at, v) && InRange(v, kRideSpeedLeast, kRideSpeedMost)) {
                s.rideSpeed = v;
            }
        } else if (word == "off") {
            s.off = true;
        } else if (word == "align" || word == "centre" || word == "center" || word == "ride" ||
                   word == "probe") {
            size_t look = at;
            while (look < text.size() && (text[look] == ' ' || text[look] == '\t')) ++look;
            const bool no = text.compare(look, 3, "off") == 0;
            if (no || text.compare(look, 2, "on") == 0) at = look + (no ? 3 : 2);
            (word == "align" ? s.align : word == "ride" ? s.ride : word == "probe" ? s.probe
                                                                            : s.centre) = !no;
        }
    }
    return s;
}

// The scales wanted now, before the blend.
struct Targets {
    float scale[kLayerCount] = {1.0f, 1.0f, 1.0f, 1.0f, 1.0f};
    bool align = false;
    bool centre = false;
    float edge = 1.0f;
};

// `grassDetail`: grass_detail.txt's number, NAN without one. `shadow`: shadow_distance.txt's.
// Without foliage.txt the grass is grass_detail.txt's (else 4, as before), the flowers follow
// the grass, the far end and the bushes are the game's, and the ranges are aligned.
inline Targets Resolve(const Settings& s, float grassDetail, float shadow) {
    Targets t;
    t.scale[kShadows] = shadow;
    if (s.off) return t;
    float grass = s.scale[kGrass];
    if (std::isnan(grass)) {
        grass = std::isnan(grassDetail) ? grass::kDefaultScale : grass::ValidScale(grassDetail);
    }
    t.scale[kGrass] = grass;
    t.scale[kFlowers] = std::isnan(s.scale[kFlowers]) ? grass : s.scale[kFlowers];
    t.scale[kFar] = std::isnan(s.scale[kFar]) ? 1.0f : s.scale[kFar];
    t.scale[kBushes] = std::isnan(s.scale[kBushes]) ? 1.0f : s.scale[kBushes];
    t.align = s.align;
    t.centre = s.centre;
    t.edge = s.edge;
    return t;
}

// A big battle: the foliage layers above `cap` come down to it, shadows to `shadowCap`. A scale
// under its cap is never raised.
inline Targets Cap(Targets t, bool big, float cap, float shadowCap) {
    if (!big) return t;
    for (int l = kGrass; l <= kBushes; ++l) {
        if (t.scale[l] > cap) t.scale[l] = cap;
    }
    if (t.scale[kShadows] > shadowCap) t.scale[kShadows] = shadowCap;
    return t;
}

// The battle state with a hold: on at once (the cap saves frames when the horde arrives), off
// only after `hold` seconds without a big battle, so a battle that flickers does not ramp the
// distances up and down.
class BattleHold {
public:
    bool Update(bool big, double now, float hold = kBattleHold) {
        if (big) {
            on_ = true;
            lastBig_ = now;
        } else if (on_ && now - lastBig_ >= hold) {
            on_ = false;
        }
        return on_;
    }
    bool on() const { return on_; }

private:
    bool on_ = false;
    double lastBig_ = 0.0;
};

// One layer's scale, moved to a new target over `seconds` (smoothstep), from wherever it is.
class Ramp {
public:
    // Returns true when a change starts (for the log). The first target is taken at once.
    bool Retarget(float target, double now, float seconds) {
        if (!(target == target)) return false;  // NAN
        if (!init_) {
            init_ = true;
            from_ = to_ = target;
            dur_ = 0.0f;
            return false;
        }
        if (target == to_) return false;
        from_ = Value(now);
        to_ = target;
        t0_ = now;
        dur_ = seconds > 0.0f ? seconds : 0.0f;
        return true;
    }

    float Value(double now) const {
        if (!init_) return 1.0f;
        if (dur_ <= 0.0f || now >= t0_ + dur_) return to_;
        if (now <= t0_) return from_;
        const float u = static_cast<float>((now - t0_) / dur_);
        const float k = u * u * (3.0f - 2.0f * u);
        return from_ + (to_ - from_) * k;
    }

    bool Moving(double now) const { return init_ && dur_ > 0.0f && now < t0_ + dur_; }
    float from() const { return from_; }
    float to() const { return to_; }
    float seconds() const { return dur_; }

private:
    bool init_ = false;
    float from_ = 1.0f;
    float to_ = 1.0f;
    double t0_ = 0.0;
    float dur_ = 0.0f;
};

// How fast the ramps' clock runs against real time, from the view's turn rate (deg/s):
// blend / still while the view holds still, 1 while it turns fast, linear between. 1 when `still`
// is not longer than `blend` (no masking), or `blend` is 0 (a step).
inline float PaceFactor(float turn, float blend, float still) {
    if (!(blend > 0.0f) || !(still > blend)) return 1.0f;
    const float slow = blend / still;
    if (!(turn > kTurnSlow)) return slow;  // NAN too
    if (turn >= kTurnFast) return 1.0f;
    const float u = (turn - kTurnSlow) / (kTurnFast - kTurnSlow);
    return slow + (1.0f - slow) * u;
}

// The ramps' clock: real seconds, slowed while the view holds still, so a change of distance
// happens mostly while the head turns, and at once at a cut (the view jumped). Updated once per
// stereo pair with the pair's view (forward, a unit vector, and position in cm); Free() when
// there is no view (menus, the map), at the full pace.
class MaskClock {
public:
    double Update(double now, const float forward[3], const float pos[3], float blend,
                  float still) {
        const double dt = now - last_;
        if (started_ && !(dt > 0.0)) return clock_;
        if (!started_ || lostView_ || dt > kNoViewSeconds) {
            // The first view, or the first after none for a while: the gap at the full pace.
            if (last_ > 0.0 && dt > 0.0) clock_ += dt;
            Start(now, forward, pos);
            return clock_;
        }
        float dot = forward[0] * fwd_[0] + forward[1] * fwd_[1] + forward[2] * fwd_[2];
        dot = dot > 1.0f ? 1.0f : (dot < -1.0f ? -1.0f : dot);
        const float degrees = std::acos(dot) * 57.29578f;
        const float dx = pos[0] - pos_[0], dy = pos[1] - pos_[1], dz = pos[2] - pos_[2];
        const float cm = std::sqrt(dx * dx + dy * dy + dz * dz);
        last_ = now;
        for (int i = 0; i < 3; ++i) {
            fwd_[i] = forward[i];
            pos_[i] = pos[i];
        }
        if (!(degrees == degrees) || !(cm == cm)) return clock_;  // a bad view: hold
        if (degrees >= kCutDegrees || cm >= kCutCm) {
            ++cuts_;
            clock_ += dt + (blend > 0.0f ? blend : 0.0f);  // finishes any change under way
            return clock_;
        }
        const float rate = degrees / static_cast<float>(dt);
        const float k = static_cast<float>(dt) / kTurnSmoothing;
        turn_ += (rate - turn_) * (k > 1.0f ? 1.0f : k);
        const float pace = PaceFactor(turn_, blend, still);
        clock_ += dt * pace;
        real_ += dt;
        paced_ += dt * pace;
        return clock_;
    }

    // No view (menus, the map): the clock runs at the full pace.
    double Free(double now) {
        if (last_ > 0.0 && now > last_) clock_ += now - last_;
        if (now > last_) last_ = now;
        lostView_ = true;
        return clock_;
    }

    double value() const { return clock_; }
    float turn() const { return turn_; }
    uint64_t cuts() const { return cuts_; }
    // How fast the clock ran against real time with a view (1: no masking), since the last call.
    float TakePace() {
        const float p = real_ > 0.0 ? static_cast<float>(paced_ / real_) : 1.0f;
        real_ = paced_ = 0.0;
        return p;
    }

private:
    void Start(double now, const float forward[3], const float pos[3]) {
        started_ = true;
        lostView_ = false;
        last_ = now;
        turn_ = 0.0f;
        for (int i = 0; i < 3; ++i) {
            fwd_[i] = forward[i];
            pos_[i] = pos[i];
        }
    }

    bool started_ = false;
    bool lostView_ = false;
    double clock_ = 0.0;
    double last_ = 0.0;
    double real_ = 0.0, paced_ = 0.0;
    float fwd_[3] = {1.0f, 0.0f, 0.0f};
    float pos_[3] = {};
    float turn_ = 0.0f;
    uint64_t cuts_ = 0;
};

// The scales the hooks use, latched once per stereo pair.
struct Latched {
    float grass = 1.0f;
    float flowers = 1.0f;
    float farScale = 1.0f;
    float bushes = 1.0f;
    bool align = false;
    float edge = 1.0f;  // the morph's end, as a share of the ring
};

// The shader's factor that makes its ranges end where the CPU's rules do: tanV * k * s / boost
// (boost: the bushes layer's share of s, which the grass layers do not take). 1 when anything
// is out of reach (a bad view, the shadow pass's own projection).
inline float AlignFactor(float tanV, float s, float boost) {
    if (!(tanV > 0.05f && tanV < 10.0f) || !(s > 0.01f && s <= 4.0f) ||
        !(boost >= kLeast[kBushes] && boost <= kMost[kBushes])) {
        return 1.0f;
    }
    const float a = tanV * kShaderK * s / boost;
    return a < 0.25f ? 0.25f : (a > 8.0f ? 8.0f : a);
}

// The game clamps the view's LOD scale to 0..2 for the grass (min/max at +0x79882C in the tile
// pass and +0x79A09C in the draw pass [static]). Under native stereo our lod_scale= makes the
// view's +0x688 4..9, so the grass sees 2 whatever the bushes layer is: the bushes' share is
// already gone. Taking it out of the clamped 2 again (as the rules did before 2026-12-16) drew
// the grass in whenever bushes rose: riding (bushes 1.5 -> 2.25) pulled the detail ring from
// 66.7 to 44.4 m, the flower range with it and the far end from 420 to 372 m, rows of tiles
// going at once (the owner's "distinct patches of grass not rendering", 2026-12-16 10:16).
//
// GrassBase: the scale the grass's rules use, without the bushes' share: min(raw / boost, 2),
// `raw` the view's unclamped +0x688 when it agrees with `clamped` (the register the game
// clamped); otherwise (raw not read, NAN, or another view) clamped / boost as before.
inline constexpr float kGrassClamp = 2.0f;

inline float ValidBoost(float bushes) {
    return InRange(bushes, kLeast[kBushes], kMost[kBushes]) ? bushes : 1.0f;
}

inline float GrassBase(float clamped, float raw, float boost) {
    const float b = ValidBoost(boost);
    if (raw > 0.0f && raw < 1.0e6f) {
        const float c = raw > kGrassClamp ? kGrassClamp : raw;
        if (std::fabs(c - clamped) <= 1.0e-3f * (clamped > 1.0f ? clamped : 1.0f)) {
            const float base = raw / b;
            return base > kGrassClamp ? kGrassClamp : base;
        }
    }
    return clamped / b;
}

// The tile hook (GrassDetail.h kTileOffset): `lanes` is xmm15 (s, clamped by the game to 0..2,
// in all four lanes), `limit` xmm13's first lane (1250^2), `raw` the view's unclamped +0x688 (NAN
// if not read). The far end becomes base * far, the ring base * grass (base: GrassBase). Values
// that are not the expected ones are left alone; returns whether it changed them.
inline bool TileRules(float lanes[4], float& limit, const Latched& l, float raw = NAN) {
    if (limit != grass::kTileLimit || !(lanes[0] >= 0.0f && lanes[0] <= 2.0f)) return false;
    const float grass = grass::ValidScale(l.grass);
    const float farS = InRange(l.farScale, kLeast[kFar], kMost[kFar]) ? l.farScale : 1.0f;
    const float base = GrassBase(lanes[0], raw, l.bushes);
    for (int i = 0; i < 4; ++i) lanes[i] = base * farS;
    limit = grass::kTileLimit * grass * grass / (farS * farS);  // ring: base * grass
    return true;
}

inline float ValidEdge(float edge) { return InRange(edge, kLeastEdge, 1.0f) ? edge : 1.0f; }

// The draw hook: the morph ramp (1000..1250) and the second range (500..2500). `s` is xmm9's
// first lane (clamped by the game to 0..2), `tanV` the view's (+0x684), or 0 when it could not be
// read, `raw` the view's unclamped +0x688 (NAN if not read). Each range is left alone when its
// values are not the expected ones.
inline void DrawRanges(float& fadeStart, float& fadeEnd, float& secondStart, float& secondEnd,
                       float s, float tanV, const Latched& l, float raw = NAN) {
    const float base = GrassBase(s, raw, l.bushes);
    const float a = l.align ? AlignFactor(tanV, base, 1.0f) : 1.0f;
    if (fadeStart == grass::kFadeStart && fadeEnd == grass::kFadeEnd) {
        const float k = grass::ValidScale(l.grass) * a * ValidEdge(l.edge);
        fadeStart *= k;
        fadeEnd *= k;
    }
    if (secondStart == kSecondStart && secondEnd == kSecondEnd) {
        const float flowers =
            InRange(l.flowers, kLeast[kFlowers], kMost[kFlowers]) ? l.flowers : 1.0f;
        const float k = flowers * a;
        secondStart *= k;
        secondEnd *= k;
    }
}

// For the log: where each range ends, in metres, from the view's s and tanV. `game` is without
// the mod; the rest are what the hooks make of them.
struct Distances {
    float ring = 0, morph = 0, second = 0, farEnd = 0;                  // with the layers
    float gameRing = 0, gameMorph = 0, gameSecond = 0, gameFar = 0;  // the game's own
};

// `s` is the view's unclamped +0x688 (the game clamps it to 0..2 for the grass).
inline Distances Measure(float s, float tanV, const Latched& l) {
    Distances d;
    const float sc = s < 0.0f ? 0.0f : (s > 2.0f ? 2.0f : s);
    const float shader = tanV > 0.05f ? tanV * kShaderK : 1.0f;  // the shader's distance factor
    d.gameRing = grass::kFadeEnd * sc / 100.0f;
    d.gameFar = kFarEnd * sc / 100.0f;
    d.gameMorph = grass::kFadeEnd / shader / 100.0f;
    d.gameSecond = kSecondEnd / shader / 100.0f;
    const float base = GrassBase(sc, s, l.bushes);  // s without the bushes' share, clamped
    const float a = l.align ? AlignFactor(tanV, base, 1.0f) : 1.0f;
    const float grass = grass::ValidScale(l.grass);
    const float flowers = InRange(l.flowers, kLeast[kFlowers], kMost[kFlowers]) ? l.flowers : 1.0f;
    const float farS = InRange(l.farScale, kLeast[kFar], kMost[kFar]) ? l.farScale : 1.0f;
    d.ring = grass::kFadeEnd * grass * base / 100.0f;
    d.farEnd = kFarEnd * farS * base / 100.0f;
    d.morph = grass::kFadeEnd * grass * a * ValidEdge(l.edge) / shader / 100.0f;
    d.second = kSecondEnd * flowers * a / shader / 100.0f;
    return d;
}

// --- Both eyes from one place ------------------------------------------------------------
//
// The tile pass measures from the camera it reads (xmm11 at the hook, also kept at [rsp+0x40]),
// so each eye of a pair (3.1 cm either side) decides the ring on its own. The pose hook records
// each eye it poses and the pair's centre; a camera that is one of those eyes (within
// kEyeMatch) is measured from the centre instead. Anything else is left alone.
inline constexpr float kEyeMatch = 0.5f;  // cm
inline constexpr int kEyeRecords = 4;

struct EyeRecord {
    uint64_t pair = 0;  // 0: empty
    float eye[3] = {};
    float centre[3] = {};
};

inline bool CentreFor(const float camera[3], const EyeRecord* records, int count, float out[3]) {
    for (int i = 0; i < count; ++i) {
        const EyeRecord& r = records[i];
        if (!r.pair) continue;
        const float dx = camera[0] - r.eye[0], dy = camera[1] - r.eye[1], dz = camera[2] - r.eye[2];
        if (dx * dx + dy * dy + dz * dz <= kEyeMatch * kEyeMatch) {
            out[0] = r.centre[0];
            out[1] = r.centre[1];
            out[2] = r.centre[2];
            return true;
        }
    }
    return false;
}

}  // namespace tsv::foliage
