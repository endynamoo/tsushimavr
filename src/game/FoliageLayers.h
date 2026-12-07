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
};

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
        } else if (word == "off") {
            s.off = true;
        } else if (word == "align" || word == "centre" || word == "center") {
            size_t look = at;
            while (look < text.size() && (text[look] == ' ' || text[look] == '\t')) ++look;
            const bool no = text.compare(look, 3, "off") == 0;
            if (no || text.compare(look, 2, "on") == 0) at = look + (no ? 3 : 2);
            (word == "align" ? s.align : s.centre) = !no;
        }
    }
    return s;
}

// The scales wanted now, before the blend.
struct Targets {
    float scale[kLayerCount] = {1.0f, 1.0f, 1.0f, 1.0f, 1.0f};
    bool align = false;
    bool centre = false;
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

// The scales the hooks use, latched once per stereo pair.
struct Latched {
    float grass = 1.0f;
    float flowers = 1.0f;
    float farScale = 1.0f;
    float bushes = 1.0f;
    bool align = false;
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

// The tile hook (GrassDetail.h kTileOffset): `lanes` is xmm15 (s, in all four lanes), `limit`
// xmm13's first lane (1250^2). The far end becomes s * far / bushes, the ring s * grass /
// bushes. Values that are not the expected ones are left alone; returns whether it changed them.
inline bool TileRules(float lanes[4], float& limit, const Latched& l) {
    if (limit != grass::kTileLimit || !(lanes[0] >= 0.0f && lanes[0] <= 2.0f)) return false;
    const float grass = grass::ValidScale(l.grass);
    const float boost = InRange(l.bushes, kLeast[kBushes], kMost[kBushes]) ? l.bushes : 1.0f;
    const float farS = InRange(l.farScale, kLeast[kFar], kMost[kFar]) ? l.farScale : 1.0f;
    const float m = farS / boost;
    for (int i = 0; i < 4; ++i) lanes[i] *= m;
    limit = grass::kTileLimit * grass * grass / (farS * farS);  // ring: s * grass / boost
    return true;
}

// The draw hook: the morph ramp (1000..1250) and the second range (500..2500). `s` is xmm9's
// first lane, `tanV` the view's (+0x684), or 0 when it could not be read. Each range is left
// alone when its values are not the expected ones.
inline void DrawRanges(float& fadeStart, float& fadeEnd, float& secondStart, float& secondEnd,
                       float s, float tanV, const Latched& l) {
    const float boost = InRange(l.bushes, kLeast[kBushes], kMost[kBushes]) ? l.bushes : 1.0f;
    const float a = l.align ? AlignFactor(tanV, s, boost) : 1.0f;
    if (fadeStart == grass::kFadeStart && fadeEnd == grass::kFadeEnd) {
        const float k = grass::ValidScale(l.grass) * a;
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

inline Distances Measure(float s, float tanV, const Latched& l) {
    Distances d;
    const float sc = s < 0.0f ? 0.0f : (s > 2.0f ? 2.0f : s);
    const float shader = tanV > 0.05f ? tanV * kShaderK : 1.0f;  // the shader's distance factor
    d.gameRing = grass::kFadeEnd * sc / 100.0f;
    d.gameFar = kFarEnd * sc / 100.0f;
    d.gameMorph = grass::kFadeEnd / shader / 100.0f;
    d.gameSecond = kSecondEnd / shader / 100.0f;
    const float boost = InRange(l.bushes, kLeast[kBushes], kMost[kBushes]) ? l.bushes : 1.0f;
    const float base = sc / boost;  // s without the bushes' share
    const float a = l.align ? AlignFactor(tanV, s, boost) : 1.0f;
    const float grass = grass::ValidScale(l.grass);
    const float flowers = InRange(l.flowers, kLeast[kFlowers], kMost[kFlowers]) ? l.flowers : 1.0f;
    const float farS = InRange(l.farScale, kLeast[kFar], kMost[kFar]) ? l.farScale : 1.0f;
    d.ring = grass::kFadeEnd * grass * base / 100.0f;
    d.farEnd = kFarEnd * farS * base / 100.0f;
    d.morph = grass::kFadeEnd * grass * a / shader / 100.0f;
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
