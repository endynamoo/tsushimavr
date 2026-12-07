#pragma once

// Mushin's wind (mushin_wind.txt, docs/MUSHIN.md "The wind"): as the focus begins, a gust
// blows from Jin along his gaze and the world's wind follows it, the grass, the trees and the
// leaves, then eases back to the game's own wind. And a breath out of his mouth, the game's own
// particle effect, when its ID is known. No game or Windows code here, so the timing and the
// easing can be tested on their own (mushin_wind_selftest).
//
// [static, build v1053.9.1110.1020] The world's wind is three of the environment's blended
// parameters (SteadyRender.h: +0x61B5A0 blends 353 of them, 0x20 bytes each, and copies the
// set to its owner +0x33A85B0 at +0x110, so the set is at +0x33A86C0):
//   108 WIND_DIRECTION  a Vector, the wind's way in the world (xy, Z up). Read by +0x65A5C0
//                       (the world's wind state +0x14AD970, each frame: +0x210, its previous
//                       at +0x290 for the motion), by +0x5678B0 (the vegetation's wind
//                       constants, normalised) and by the guiding wind's sound (+0x968FA0).
//   109 WIND_SPEED      a Float, the exe's default 1. +0x65A5C0 copies it to +0x200, and
//                       +0x56D320 gives it to the materials.
//   111 GUST_AMPLITUDE  a Float, default 1: "the maximum strength of the wind when gusting, as
//                       a multiplier on WindSpeed". +0x56D320 reads it from the set.
// The blend copies the whole set again each time, so a value written right after the copy (the
// steady hook, CameraProbe.cpp OnSteadyBlend) is what every reader sees until the next blend,
// and the game's own value is read back fresh each time: nothing has to be restored.
//
// The breath: +0x5B5C70 TriggerAt(owner, const Tag* const* tag, uint64 effect, const float4*
// worldPos) is the game's one-shot particle spawn (water.cpp, bullet.cpp call it the same way):
// it looks the effect's 64-bit ID up in the loaded library (+0x20B6818) and plays it once at the
// place. `tag` points to a pointer to {int32 0, "text"} (a static source line; refcount 0 is
// never freed). The game's thread only (its pools have no locks). Which ID is a breath is not
// known yet, so the breath is off until mushin_wind.txt names one ("breath <hex>").

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>

namespace tsv::mushinwind {

// --- The game's side (checked before use) ---------------------------------------------------

inline constexpr int kWindDirection = 108;  // steady::Vector
inline constexpr int kWindSpeed = 109;      // steady::Float
inline constexpr int kGustAmplitude = 111;  // steady::Float
inline constexpr uintptr_t kEnvSet = 0x33A86C0;  // the global set (the blend's owner + 0x110)

inline constexpr uintptr_t kTriggerAt = 0x5B5C70;
inline constexpr uint8_t kTriggerAtBytes[16] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83,
                                                0xEC, 0x50, 0x4C, 0x89, 0x4C, 0x24, 0x30, 0xBF};

// --- Settings (mushin_wind.txt) -------------------------------------------------------------

inline constexpr float kSpeedDefault = 3.5f;  // the game's speed times this at the peak (4 until 2026-12-07)
inline constexpr float kSpeedMost = 20.0f;
inline constexpr float kLeastDefault = 6.0f;  // and at least this (the exe's default is 1)
inline constexpr float kLeastMost = 100.0f;
inline constexpr float kGustDefault = 1.6f;  // the gusts' amplitude times this (2 until 2026-12-07)
inline constexpr float kGustMost = 10.0f;
inline constexpr uint32_t kRiseDefaultMs = 500;   // up to full in this long
inline constexpr uint32_t kHoldDefaultMs = 4000;  // full this long
inline constexpr uint32_t kEaseDefaultMs = 3000;  // back to the game's wind in this long
inline constexpr uint32_t kTimeMostMs = 30000;    // for each of the three
inline constexpr float kMouthForwardDefault = 12.0f;  // cm in front of the eyes
inline constexpr float kMouthDownDefault = 9.0f;      // cm below them
inline constexpr float kMouthMost = 50.0f;
// The swirl (the owner, bout 207: "more magic, maybe spin leaves and the environment around us
// like a tornado"): the world's one wind direction turns around Jin, one turn in this long.
inline constexpr uint32_t kSwirlDefaultMs = 1500;
inline constexpr uint32_t kSwirlLeastMs = 200;
inline constexpr uint32_t kSwirlMostMs = 30000;
// The leaves' ring: the game's effects spawned around Jin, orbiting with the swirl.
inline constexpr int kMostLeaves = 4;             // effect IDs
inline constexpr float kRadiusDefault = 300.0f;   // cm from Jin
inline constexpr float kRadiusLeast = 50.0f;
inline constexpr float kRadiusMost = 2000.0f;
inline constexpr float kRingDownDefault = 100.0f;  // cm below the eyes
inline constexpr float kRingDownMost = 300.0f;
inline constexpr uint32_t kLeavesEveryDefaultMs = 150;
inline constexpr uint32_t kLeavesEveryLeastMs = 30;
inline constexpr int kRingPoints = 3;  // spawned together, evenly round the ring

struct Settings {
    bool on = true;  // on without the file; "off" turns the game's wind and the breath off
    float speed = kSpeedDefault;
    float least = kLeastDefault;
    float gust = kGustDefault;
    uint32_t riseMs = kRiseDefaultMs;
    uint32_t holdMs = kHoldDefaultMs;
    uint32_t easeMs = kEaseDefaultMs;
    uint64_t breath = 0;  // the effect's ID; 0: no breath (none is known yet)
    float mouthForward = kMouthForwardDefault;
    float mouthDown = kMouthDownDefault;
    uint32_t swirlMs = kSwirlDefaultMs;  // one turn of the wind in this long; 0: no swirl
    bool holdWhileOn = true;  // the hold lasts while the focus is on ("hold fixed": `hold` only)
    uint64_t leaves[kMostLeaves] = {};  // the ring's effects; none known by default
    int leafCount = 0;
    float radius = kRadiusDefault;      // cm
    float ringDown = kRingDownDefault;  // cm below the eyes
    uint32_t leavesEveryMs = kLeavesEveryDefaultMs;
};

inline bool Same(const Settings& a, const Settings& b) {
    bool same = a.on == b.on && a.speed == b.speed && a.least == b.least && a.gust == b.gust &&
                a.riseMs == b.riseMs && a.holdMs == b.holdMs && a.easeMs == b.easeMs &&
                a.breath == b.breath && a.mouthForward == b.mouthForward &&
                a.mouthDown == b.mouthDown && a.swirlMs == b.swirlMs &&
                a.holdWhileOn == b.holdWhileOn && a.leafCount == b.leafCount &&
                a.radius == b.radius && a.ringDown == b.ringDown &&
                a.leavesEveryMs == b.leavesEveryMs;
    for (int i = 0; same && i < kMostLeaves; ++i) same = a.leaves[i] == b.leaves[i];
    return same;
}

inline bool Spacing(char ch) {
    return ch == ' ' || ch == ',' || ch == '\t' || ch == '\n' || ch == '\r';
}

inline bool Number(const std::string& w, double* out) {
    if (w.empty() || !((w[0] >= '0' && w[0] <= '9') || w[0] == '.')) return false;
    char* end = nullptr;
    const double v = std::strtod(w.c_str(), &end);
    if (!end || *end != 0 || !std::isfinite(v)) return false;
    *out = v;
    return true;
}

inline bool Hex(const std::string& w, uint64_t* out) {
    const char* s = w.c_str();
    if (w.size() > 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s += 2;
    if (!*s) return false;
    char* end = nullptr;
    const unsigned long long v = std::strtoull(s, &end, 16);
    if (!end || *end != 0) return false;
    *out = v;
    return true;
}

inline bool Seconds(const std::string& w, uint32_t* ms) {
    double v = 0.0;
    if (!Number(w, &v) || v * 1000.0 > kTimeMostMs) return false;
    *ms = static_cast<uint32_t>(v * 1000.0 + 0.5);
    return true;
}

// Words on any line: "off", "speed 4", "least 6", "gust 2", "rise 0.5", "hold 4", "ease 3"
// (seconds), "hold fixed" (the hold does not wait for the focus's end), "breath <hex>" (the
// effect's 64-bit ID), "mouth 12 9" (cm forward and down from the eyes), "swirl 1.5" (seconds a
// turn; "swirl 0" or "swirl off": none), "leaves <hex>" (up to 4 effect IDs for the ring),
// "leaves every 0.15" (s), "radius 3" (m), "ring 1" (m below the eyes). A number out of range
// leaves the default. No file: on, the defaults.
inline Settings Parse(bool exists, const std::string& text) {
    Settings s;
    if (!exists) return s;
    constexpr int kMostWords = 32;
    std::string words[kMostWords];
    int count = 0;
    std::string word;
    for (size_t i = 0; i <= text.size() && count < kMostWords; ++i) {
        const char ch = i < text.size() ? text[i] : ' ';
        if (!Spacing(ch)) {
            word += ch;
        } else if (!word.empty()) {
            words[count++] = word;
            word.clear();
        }
    }
    for (int i = 0; i < count; ++i) {
        const std::string& w = words[i];
        const bool next = i + 1 < count;
        double v = 0.0;
        uint32_t ms = 0;
        if (w == "off") {
            s.on = false;
        } else if (w == "speed" && next && Number(words[i + 1], &v)) {
            ++i;
            if (v >= 1.0 && v <= kSpeedMost) s.speed = static_cast<float>(v);
        } else if (w == "least" && next && Number(words[i + 1], &v)) {
            ++i;
            if (v <= kLeastMost) s.least = static_cast<float>(v);
        } else if (w == "gust" && next && Number(words[i + 1], &v)) {
            ++i;
            if (v >= 1.0 && v <= kGustMost) s.gust = static_cast<float>(v);
        } else if (w == "rise" && next && Seconds(words[i + 1], &ms)) {
            ++i;
            s.riseMs = ms;
        } else if (w == "hold" && next && words[i + 1] == "fixed") {
            ++i;
            s.holdWhileOn = false;
        } else if (w == "hold" && next && Seconds(words[i + 1], &ms)) {
            ++i;
            s.holdMs = ms;
        } else if (w == "ease" && next && Seconds(words[i + 1], &ms)) {
            ++i;
            s.easeMs = ms;
        } else if (w == "breath" && next) {
            uint64_t id = 0;
            if (Hex(words[i + 1], &id) && id != ~0ull) s.breath = id;
            ++i;
        } else if (w == "swirl" && next && (words[i + 1] == "off" || words[i + 1] == "0")) {
            ++i;
            s.swirlMs = 0;
        } else if (w == "swirl" && next && Seconds(words[i + 1], &ms)) {
            ++i;
            if (ms >= kSwirlLeastMs && ms <= kSwirlMostMs) s.swirlMs = ms;
        } else if (w == "leaves" && next && words[i + 1] == "every") {
            ++i;
            if (i + 1 < count && Seconds(words[i + 1], &ms)) {
                ++i;
                if (ms >= kLeavesEveryLeastMs) s.leavesEveryMs = ms;
            }
        } else if (w == "leaves" && next) {
            uint64_t id = 0;
            if (Hex(words[i + 1], &id) && id != 0 && id != ~0ull && s.leafCount < kMostLeaves) {
                s.leaves[s.leafCount++] = id;
            }
            ++i;
        } else if (w == "radius" && next && Number(words[i + 1], &v)) {
            ++i;
            const double cm = v * 100.0;
            if (cm >= kRadiusLeast && cm <= kRadiusMost) s.radius = static_cast<float>(cm);
        } else if (w == "ring" && next && Number(words[i + 1], &v)) {
            ++i;
            if (v * 100.0 <= kRingDownMost) s.ringDown = static_cast<float>(v * 100.0);
        } else if (w == "mouth" && i + 2 < count) {
            double f = 0.0, d = 0.0;
            if (Number(words[i + 1], &f) && Number(words[i + 2], &d) && f <= kMouthMost &&
                d <= kMouthMost) {
                s.mouthForward = static_cast<float>(f);
                s.mouthDown = static_cast<float>(d);
            }
            i += 2;
        }
    }
    return s;
}

// --- The gust's time --------------------------------------------------------------------------

inline float Smooth(float t) {
    if (!(t > 0.0f)) return 0.0f;
    if (t >= 1.0f) return 1.0f;
    return t * t * (3.0f - 2.0f * t);
}

inline uint64_t LengthMs(const Settings& s) {
    return static_cast<uint64_t>(s.riseMs) + s.holdMs + s.easeMs;
}

// The hold: `hold`, or longer while the focus stays on (a toggled Mushin has no timer): until
// `focusMs` after the gust began, the last moment the focus was seen on (0: never seen).
inline uint64_t HoldMs(const Settings& s, uint64_t focusMs) {
    const uint64_t held = s.holdWhileOn && focusMs > s.riseMs ? focusMs - s.riseMs : 0;
    return held > s.holdMs ? held : s.holdMs;
}

// How much of the gust there is `sinceMs` after it began: up smoothly over `rise`, full for the
// hold (HoldMs), down smoothly over `ease`, then 0. Continuous: no jump in the wind at any edge.
// All in real milliseconds (GetTickCount64): the gust's own timing is never slowed.
inline float Envelope(uint64_t sinceMs, const Settings& s, uint64_t focusMs) {
    if (sinceMs < s.riseMs) {
        return Smooth(static_cast<float>(sinceMs) / static_cast<float>(s.riseMs));
    }
    sinceMs -= s.riseMs;
    const uint64_t hold = HoldMs(s, focusMs);
    if (sinceMs < hold) return 1.0f;
    sinceMs -= hold;
    if (sinceMs < s.easeMs) {
        return 1.0f - Smooth(static_cast<float>(sinceMs) / static_cast<float>(s.easeMs));
    }
    return 0.0f;
}
inline float Envelope(uint64_t sinceMs, const Settings& s) { return Envelope(sinceMs, s, 0); }

inline bool Over(uint64_t sinceMs, const Settings& s, uint64_t focusMs) {
    return sinceMs >= s.riseMs + HoldMs(s, focusMs) + s.easeMs;
}
inline bool Over(uint64_t sinceMs, const Settings& s) { return Over(sinceMs, s, 0); }

// The swirl's turn `sinceMs` into the gust (radians, counterclockwise seen from above, Z up), in
// [0, 2 pi); 0 without a swirl. Added to the gaze's heading, the world's wind goes round Jin.
inline float SwirlAngle(uint64_t sinceMs, const Settings& s) {
    if (!s.swirlMs) return 0.0f;
    const uint64_t in = sinceMs % s.swirlMs;
    return 2.0f * 3.14159265358979f * static_cast<float>(in) / static_cast<float>(s.swirlMs);
}

// --- The wind --------------------------------------------------------------------------------

inline constexpr float kPi = 3.14159265358979f;

// From a to b along the shorter way round, t of the way (radians).
inline float LerpAngle(float a, float b, float t) {
    float d = std::fmod(b - a, 2.0f * kPi);
    if (d > kPi) d -= 2.0f * kPi;
    if (d < -kPi) d += 2.0f * kPi;
    return a + d * t;
}

struct Wind {
    float dir[3] = {0.0f, 0.0f, 0.0f};  // WIND_DIRECTION's xyz
    float speed = 0.0f;                 // WIND_SPEED
    float gust = 0.0f;                  // GUST_AMPLITUDE
};

inline bool Sane(const Wind& w) {
    return std::isfinite(w.dir[0]) && std::isfinite(w.dir[1]) && std::isfinite(w.dir[2]) &&
           std::isfinite(w.speed) && std::isfinite(w.gust) && w.speed >= 0.0f &&
           w.speed < 1.0e5f && w.gust >= 0.0f && w.gust < 1.0e5f;
}

// The game's wind `game` at `weight` (0..1, the envelope) toward the gust: its way turns to
// `heading` (radians, the world's xy), its length (the game's own, 1 if it has none) kept and z
// left alone; its speed goes to `speed` times (and at least `least`), its gusts `gust` times.
// `strength` (mushin.txt "wind", 0..1) scales the whole push. Weight 0 is the game's wind.
inline Wind Push(const Wind& game, float heading, float weight, float strength, const Settings& s) {
    Wind out = game;
    float w = weight * strength;
    if (!(w > 0.0f) || !std::isfinite(heading)) return out;
    if (w > 1.0f) w = 1.0f;
    const float len = std::sqrt(game.dir[0] * game.dir[0] + game.dir[1] * game.dir[1]);
    const bool has = len > 1.0e-4f && std::isfinite(len);
    // A wind with no way of its own turns from wherever it is pointed at once.
    const float from = has ? std::atan2(game.dir[1], game.dir[0]) : heading;
    const float way = LerpAngle(from, heading, w);
    const float keep = has ? len : 1.0f;
    out.dir[0] = std::cos(way) * keep;
    out.dir[1] = std::sin(way) * keep;
    float peak = game.speed * s.speed;
    if (peak < s.least) peak = s.least;
    if (peak < game.speed) peak = game.speed;  // never calmer than the game's
    out.speed = game.speed + (peak - game.speed) * w;
    out.gust = game.gust * (1.0f + (s.gust - 1.0f) * w);
    return out;
}

// The swirl's wind: Push's speed and gusts, but the way is `way` itself at any weight over 0
// (the game's length kept). Turning toward a way that goes round would flip at the far side (the
// shorter arc changes sides), so while the swirl runs the way is not blended: it takes the gaze
// at the gust's first frame and leaves it at its last, both when the speed is the game's own.
inline Wind PushSwirl(const Wind& game, float way, float weight, float strength,
                      const Settings& s) {
    Wind out = Push(game, way, weight, strength, s);
    if (!(weight * strength > 0.0f) || !std::isfinite(way)) return out;
    const float len = std::sqrt(game.dir[0] * game.dir[0] + game.dir[1] * game.dir[1]);
    const float keep = len > 1.0e-4f && std::isfinite(len) ? len : 1.0f;
    out.dir[0] = std::cos(way) * keep;
    out.dir[1] = std::sin(way) * keep;
    return out;
}

// --- The wake (mushin.txt "wind trail", docs/MUSHIN.md "The wind") ---------------------------
// The owner, 2026-12-06: "For Mushin, wind should also trail behind him." The game's wind is one
// direction for the whole world (no local sources: the guiding wind's own vector is read by
// nothing the vegetation draws), so the wake is a blend: as Jin moves in the focus, the gust's
// way (the gaze, swirling) eases toward behind his travel, fully above kTrailFullSpeed, and the
// wind grows by up to kTrailBoost of the gust's own rise. Standing, the gaze's gust and swirl.

inline constexpr float kTrailDefault = 1.0f;
inline constexpr float kTrailStartSpeed = 50.0f;  // cm/s: slower is standing (a lean, a sway)
inline constexpr float kTrailFullSpeed = 400.0f;  // cm/s: all trailing from here up
inline constexpr float kTrailBoost = 0.5f;        // the rise above the game's speed, x1.5 at full
inline constexpr float kTrailSmoothMs = 250.0f;   // the travel's smoothing (real time)

// How much of the way trails behind Jin at `speed` cm/s: 0 standing, smoothly up to `trail`
// (mushin.txt "wind trail", 0..1) at kTrailFullSpeed.
inline float TrailBlend(float speed, float trail) {
    if (!(trail > 0.0f) || !std::isfinite(speed)) return 0.0f;
    if (trail > 1.0f) trail = 1.0f;
    return trail * Smooth((speed - kTrailStartSpeed) / (kTrailFullSpeed - kTrailStartSpeed));
}

// Behind the travel: the way opposite the velocity's xy (radians); false if he is not moving.
inline bool TrailHeading(const float vel[2], float* heading) {
    const float len = std::sqrt(vel[0] * vel[0] + vel[1] * vel[1]);
    if (!(len > 1.0f) || !std::isfinite(len)) return false;
    *heading = std::atan2(-vel[1], -vel[0]);
    return true;
}

// The way `blend` of the way from `way` (the gaze, swirling) to `trail`: the two unit vectors
// mixed, so a swirl passing the far side of the trail never flips (a shorter-arc blend would).
// Exactly opposite at an even mix there is no way: the larger share's.
inline float BlendWay(float way, float trail, float blend) {
    if (!(blend > 0.0f) || !std::isfinite(trail)) return way;
    if (blend >= 1.0f) return trail;
    const float x = (1.0f - blend) * std::cos(way) + blend * std::cos(trail);
    const float y = (1.0f - blend) * std::sin(way) + blend * std::sin(trail);
    if (x * x + y * y < 1.0e-8f) return blend >= 0.5f ? trail : way;
    return std::atan2(y, x);
}

// The pushed wind `pushed` (Push/PushSwirl of `game`) stronger by the wake: its rise above the
// game's speed times 1 + kTrailBoost * blend. No push (the game's wind), no boost.
inline Wind Trailed(const Wind& game, const Wind& pushed, float blend) {
    Wind out = pushed;
    if (!(blend > 0.0f)) return out;
    if (blend > 1.0f) blend = 1.0f;
    out.speed = game.speed + (pushed.speed - game.speed) * (1.0f + kTrailBoost * blend);
    return out;
}

// The leaves' ring: point `k` of kRingPoints, `radius` cm round the eyes' xy at `angle` (the
// swirl's) plus k thirds of a turn, `ringDown` cm below the eyes.
inline void RingPoint(const float eye[3], float angle, int k, const Settings& s, float out[3]) {
    const float a = angle + 2.0f * kPi * static_cast<float>(k) / static_cast<float>(kRingPoints);
    out[0] = eye[0] + std::cos(a) * s.radius;
    out[1] = eye[1] + std::sin(a) * s.radius;
    out[2] = eye[2] - s.ringDown;
}

// The breath's place: the eyes' position, `forward` cm along the level gaze and `down` cm lower
// (Z up).
inline void Mouth(const float eye[3], float heading, const Settings& s, float out[3]) {
    out[0] = eye[0] + std::cos(heading) * s.mouthForward;
    out[1] = eye[1] + std::sin(heading) * s.mouthForward;
    out[2] = eye[2] - s.mouthDown;
}

}  // namespace tsv::mushinwind
