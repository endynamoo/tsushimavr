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

inline constexpr float kSpeedDefault = 4.0f;  // the game's speed times this at the peak
inline constexpr float kSpeedMost = 20.0f;
inline constexpr float kLeastDefault = 6.0f;  // and at least this (the exe's default is 1)
inline constexpr float kLeastMost = 100.0f;
inline constexpr float kGustDefault = 2.0f;  // the gusts' amplitude times this
inline constexpr float kGustMost = 10.0f;
inline constexpr uint32_t kRiseDefaultMs = 500;   // up to full in this long
inline constexpr uint32_t kHoldDefaultMs = 4000;  // full this long
inline constexpr uint32_t kEaseDefaultMs = 3000;  // back to the game's wind in this long
inline constexpr uint32_t kTimeMostMs = 30000;    // for each of the three
inline constexpr float kMouthForwardDefault = 12.0f;  // cm in front of the eyes
inline constexpr float kMouthDownDefault = 9.0f;      // cm below them
inline constexpr float kMouthMost = 50.0f;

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
};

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
// (seconds), "breath <hex>" (the effect's 64-bit ID), "mouth 12 9" (cm forward and
// down from the eyes). A number out of range leaves the default. No file: on, the defaults.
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

// How much of the gust there is `sinceMs` after it began: up smoothly over `rise`, full for
// `hold`, down smoothly over `ease`, then 0. Continuous: no jump in the wind at any edge.
inline float Envelope(uint64_t sinceMs, const Settings& s) {
    if (sinceMs < s.riseMs) {
        return Smooth(static_cast<float>(sinceMs) / static_cast<float>(s.riseMs));
    }
    sinceMs -= s.riseMs;
    if (sinceMs < s.holdMs) return 1.0f;
    sinceMs -= s.holdMs;
    if (sinceMs < s.easeMs) {
        return 1.0f - Smooth(static_cast<float>(sinceMs) / static_cast<float>(s.easeMs));
    }
    return 0.0f;
}

inline bool Over(uint64_t sinceMs, const Settings& s) { return sinceMs >= LengthMs(s); }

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

// The breath's place: the eyes' position, `forward` cm along the level gaze and `down` cm lower
// (Z up).
inline void Mouth(const float eye[3], float heading, const Settings& s, float out[3]) {
    out[0] = eye[0] + std::cos(heading) * s.mouthForward;
    out[1] = eye[1] + std::sin(heading) * s.mouthForward;
    out[2] = eye[2] - s.mouthDown;
}

}  // namespace tsv::mushinwind
