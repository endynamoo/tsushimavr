#pragma once

// Mushin's storm (mushin.txt's "storm" and "bolts" words, docs/MUSHIN.md "The storm"). The
// owner, 2026-12-06: "When mushin activates make it cloudy and stormy, and make lightning
// strikes hit very close to where all the action is. And then once the sword gets put back in,
// or it gets disabled, everything goes back to normal."
//
// As the focus begins, the sky closes over about a second: the game's own clouds thicken and
// race, the light dims, the world turns wet; while it lasts, lightning strikes near Jin and the
// enemies round him every 1 to 3 real seconds, never on Jin. As it ends, the game's weather
// comes back over 2.5 s (at once, in 0.4 s, for a cutscene, a menu or Jin's death). No game or
// Windows code here, so the timing, the look, the strikes' places and the restore can be tested
// on their own (mushin_storm_selftest).
//
// [static, build v1053.9.1110.1020] The weather the player sees is the environment's blended
// parameters, the same set as the wind's (MushinWind.h, SteadyRender.h: 353 of them, names at
// +0x181E2D0, the exe's defaults and notes beside them). The storm is written right after the
// blend copies the set (the steady hook), as the wind is: the blend copies the whole set again
// each time, so a weight of 0 writes nothing and the game's weather is exactly its own again;
// nothing has to be saved or restored. The exe's notes on the ones used:
//   244 CLOUD_DENSITY    "full coverage happens around 0.62, and zero coverage around -0.35"
//                        (the default 0.067).
//   256 CLOUD_OPACITY    "the cloud extinction coefficient" (8).
//   251 CLOUD_BREAK_DENSITY_BIAS  added in the cloud break (the gap the sun comes through).
//   243 CLOUD_SPEED      cm/s (0).
//   157 CLOUD_BRIGHTNESS, 8 SKY_BRIGHTNESS, 7 AMBIENT_LIGHT_BRIGHTNESS,
//     6 SCALE_DIRECTIONAL_LIGHT_BRIGHTNESS  scales (1).
//   9 VOLFOG_SCATTERING  haze "in log units: 0 very light, 10 relatively heavy" (0).
//   37 DESATURATION (0); 47 to 51 WETNESS, _WALL, _PUDDLE, _STREAK, _RIPPLES and 156
//     WETNESS_CHARACTER (0: dry), the rain's wet look and the puddles' ripples.
// There is no rain or lightning among them: the rain's particles and the storm's own bolts
// belong to the weather maker (CWeatherMaker, its kinds Clear ... Precipitation_Heavy, Thunder),
// which has no native call (SET_WEATHER is script only, docs/MAIN-MENU.md). So the lightning
// is the game's light: a strike is a double flash of the sky, the clouds and the ambient light
// (the same parameters, for a quarter of a second), a rumble in both hands, and the game's own
// particle effect at the strike's place when mushin.txt names one ("bolts effect <hex>", played
// with MushinWind.h's TriggerAt; none is known yet).

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>

namespace tsv::mushinstorm {

// --- Settings (mushin.txt) -------------------------------------------------------------------

inline constexpr uint32_t kRiseDefaultMs = 1000;   // the sky closes in this long
inline constexpr uint32_t kEaseDefaultMs = 2500;   // and opens again in this long
inline constexpr uint32_t kQuickEaseMs = 400;      // a cutscene, a menu, death: at once
inline constexpr uint32_t kTimeMostMs = 10000;     // for the rise and the ease
inline constexpr uint32_t kEveryLeastDefaultMs = 1000;  // a strike every 1 to 3 s
inline constexpr uint32_t kEveryMostDefaultMs = 3000;
inline constexpr uint32_t kEveryFloorMs = 300;
inline constexpr uint32_t kEveryCeilMs = 30000;
inline constexpr float kNearDefault = 1500.0f;  // cm: the action within 15 m of Jin
inline constexpr float kNearLeast = 500.0f;
inline constexpr float kNearMost = 5000.0f;
inline constexpr float kClearDefault = 400.0f;  // cm: never closer to Jin than 4 m
inline constexpr float kClearLeast = 200.0f;
inline constexpr float kClearMost = 2000.0f;
inline constexpr float kDarkDefault = 1.0f;     // "storm 0.5": half as dark, half as wet
// A strike lands this far from the enemy it is called on (cm): beside him, not on him.
inline constexpr float kBesideLeast = 150.0f;
inline constexpr float kBesideMost = 450.0f;
// The storm's weight under which no strike comes (the sky not closed yet, or opening).
inline constexpr float kStrikeWeight = 0.6f;

struct Settings {
    bool on = true;        // "storm off": no storm (the focus's other effects stay)
    float dark = kDarkDefault;  // "storm <0..1>": how far toward the storm's look
    uint32_t riseMs = kRiseDefaultMs;   // "storm rise <s>"
    uint32_t easeMs = kEaseDefaultMs;   // "storm ease <s>"
    bool bolts = true;     // "bolts off": the sky only, no strikes
    uint32_t everyLeastMs = kEveryLeastDefaultMs;  // "bolts every <least> <most>" (s)
    uint32_t everyMostMs = kEveryMostDefaultMs;
    float nearCm = kNearDefault;    // "bolts near <m>": the enemies within this of Jin count
    float clearCm = kClearDefault;  // "bolts clear <m>": never closer to Jin than this
    uint64_t effect = 0;   // "bolts effect <hex>": the game's particle effect at each strike
};

inline bool Same(const Settings& a, const Settings& b) {
    return a.on == b.on && a.dark == b.dark && a.riseMs == b.riseMs && a.easeMs == b.easeMs &&
           a.bolts == b.bolts && a.everyLeastMs == b.everyLeastMs &&
           a.everyMostMs == b.everyMostMs && a.nearCm == b.nearCm && a.clearCm == b.clearCm &&
           a.effect == b.effect;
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

inline bool Seconds(const std::string& w, uint32_t most, uint32_t* ms) {
    double v = 0.0;
    if (!Number(w, &v) || v * 1000.0 > most) return false;
    *ms = static_cast<uint32_t>(v * 1000.0 + 0.5);
    return true;
}

// mushin.txt's words for the storm, read from the same text as Mushin.h's Parse (which skips
// them: none of its words starts with "storm" or "bolts"). "storm off" / "storm on", "storm
// 0.5" (how dark, 0 to 1), "storm rise 1" and "storm ease 2.5" (s), "bolts off" / "bolts on",
// "bolts every 1 3" (s, the least and the most between strikes), "bolts near 15" (m), "bolts
// clear 4" (m), "bolts effect <hex>". A number out of range leaves the default. No file: the
// defaults (Mushin itself is off without mushin.txt).
inline Settings Parse(bool exists, const std::string& text) {
    Settings s;
    if (!exists) return s;
    constexpr int kMostWords = 64;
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
    for (int i = 0; i + 1 < count; ++i) {
        const std::string& w = words[i];
        const std::string& a = words[i + 1];
        const bool more = i + 2 < count;
        double v = 0.0;
        uint32_t ms = 0;
        if (w == "storm") {
            if (a == "off") {
                s.on = false;
                ++i;
            } else if (a == "on") {
                s.on = true;
                ++i;
            } else if (a == "rise" && more) {
                if (Seconds(words[i + 2], kTimeMostMs, &ms)) s.riseMs = ms;
                i += 2;
            } else if (a == "ease" && more) {
                if (Seconds(words[i + 2], kTimeMostMs, &ms)) s.easeMs = ms;
                i += 2;
            } else if (Number(a, &v)) {
                if (v <= 1.0) s.dark = static_cast<float>(v);
                ++i;
            }
        } else if (w == "bolts") {
            if (a == "off") {
                s.bolts = false;
                ++i;
            } else if (a == "on") {
                s.bolts = true;
                ++i;
            } else if (a == "every" && i + 3 < count) {
                uint32_t least = 0, most = 0;
                if (Seconds(words[i + 2], kEveryCeilMs, &least) &&
                    Seconds(words[i + 3], kEveryCeilMs, &most) && least >= kEveryFloorMs &&
                    most >= least) {
                    s.everyLeastMs = least;
                    s.everyMostMs = most;
                }
                i += 3;
            } else if (a == "near" && more) {
                if (Number(words[i + 2], &v) && v * 100.0 >= kNearLeast &&
                    v * 100.0 <= kNearMost) {
                    s.nearCm = static_cast<float>(v * 100.0);
                }
                i += 2;
            } else if (a == "clear" && more) {
                if (Number(words[i + 2], &v) && v * 100.0 >= kClearLeast &&
                    v * 100.0 <= kClearMost) {
                    s.clearCm = static_cast<float>(v * 100.0);
                }
                i += 2;
            } else if (a == "effect" && more) {
                uint64_t id = 0;
                if (Hex(words[i + 2], &id) && id != 0 && id != ~0ull) s.effect = id;
                i += 2;
            }
        }
    }
    // The strikes land beyond `clear` and within `near`: a clear wider than the near leaves
    // no room, so it is cut to half of it.
    if (s.clearCm > s.nearCm * 0.5f) s.clearCm = s.nearCm * 0.5f;
    return s;
}

// --- The storm's weight: up as the focus begins, down as it ends -----------------------------

inline float Smooth(float t) {
    if (!(t > 0.0f)) return 0.0f;
    if (t >= 1.0f) return 1.0f;
    return t * t * (3.0f - 2.0f * t);
}

// The storm's weight over real time (GetTickCount64 ms; never the game's slowed clock): 0 is
// the game's weather, 1 the full storm. Begin and End may come at any moment, also in the
// middle of a ramp: each ramp starts from the weight there was, so the sky never jumps.
class Envelope {
public:
    void Begin(uint64_t now, const Settings& s) {
        from_ = Weight(now);
        at_ = now;
        lengthMs_ = s.riseMs;
        rising_ = true;
        on_ = true;
    }
    // `quick`: a cutscene, a menu, death (kQuickEaseMs), else the settings' ease.
    void End(uint64_t now, const Settings& s, bool quick) {
        if (!on_ || !rising_) return;
        from_ = Weight(now);
        at_ = now;
        lengthMs_ = quick ? (s.easeMs < kQuickEaseMs ? s.easeMs : kQuickEaseMs) : s.easeMs;
        rising_ = false;
    }
    float Weight(uint64_t now) const {
        if (!on_) return 0.0f;
        const uint64_t since = now >= at_ ? now - at_ : 0;
        const float t =
            lengthMs_ ? static_cast<float>(since) / static_cast<float>(lengthMs_) : 1.0f;
        if (rising_) return from_ + (1.0f - from_) * Smooth(t);
        return from_ * (1.0f - Smooth(t));
    }
    // The ease is done: the game's weather is its own again (and the envelope is off).
    bool Over(uint64_t now) {
        if (on_ && !rising_ && Weight(now) <= 0.0f) on_ = false;
        return !on_;
    }
    bool Rising() const { return on_ && rising_; }
    bool On() const { return on_; }

private:
    bool on_ = false;
    bool rising_ = false;
    float from_ = 0.0f;
    uint64_t at_ = 0;
    uint32_t lengthMs_ = 0;
};

// --- The look: the game's own parameters, toward a storm --------------------------------------

enum Id : int {
    kScaleDirectional = 6,  // SCALE_DIRECTIONAL_LIGHT_BRIGHTNESS
    kAmbient = 7,           // AMBIENT_LIGHT_BRIGHTNESS
    kSky = 8,               // SKY_BRIGHTNESS
    kVolfogScattering = 9,  // VOLFOG_SCATTERING
    kDesaturation = 37,
    kWetness = 47,
    kWetnessWall = 48,
    kWetnessPuddle = 49,
    kWetnessStreak = 50,
    kWetnessRipples = 51,
    kWetnessCharacter = 156,
    kCloudBrightness = 157,
    kCloudSpeed = 243,
    kCloudDensity = 244,
    kCloudBreakDensityBias = 251,
    kCloudOpacity = 256,
};

enum class Op : uint8_t { AtLeast, Times, Add };

struct Look {
    int id;
    const char* name;  // the exe's own name (its table at +0x181E2D0), checked at the start
    Op op;
    float value;       // the storm's: at least it, the game's times it, or plus it
    float flash;       // a strike's flash at its peak: the storm's value times 1 + this
};

inline constexpr Look kLook[] = {
    {kCloudDensity, "CLOUD_DENSITY", Op::AtLeast, 0.8f, 0.0f},  // full cover past 0.62
    {kCloudBreakDensityBias, "CLOUD_BREAK_DENSITY_BIAS", Op::AtLeast, 0.5f, 0.0f},
    {kCloudOpacity, "CLOUD_OPACITY", Op::Times, 2.0f, 0.0f},
    {kCloudSpeed, "CLOUD_SPEED", Op::AtLeast, 2500.0f, 0.0f},  // 25 m/s
    {kCloudBrightness, "CLOUD_BRIGHTNESS", Op::Times, 0.35f, 9.0f},
    {kSky, "SKY_BRIGHTNESS", Op::Times, 0.5f, 5.0f},
    {kScaleDirectional, "SCALE_DIRECTIONAL_LIGHT_BRIGHTNESS", Op::Times, 0.3f, 0.0f},
    {kAmbient, "AMBIENT_LIGHT_BRIGHTNESS", Op::Times, 0.7f, 2.5f},
    {kVolfogScattering, "VOLFOG_SCATTERING", Op::Add, 2.0f, 0.0f},
    {kDesaturation, "DESATURATION", Op::AtLeast, 0.25f, 0.0f},
    {kWetness, "WETNESS", Op::AtLeast, 1.0f, 0.0f},
    {kWetnessWall, "WETNESS_WALL", Op::AtLeast, 1.0f, 0.0f},
    {kWetnessPuddle, "WETNESS_PUDDLE", Op::AtLeast, 0.7f, 0.0f},
    {kWetnessStreak, "WETNESS_STREAK", Op::AtLeast, 1.0f, 0.0f},
    {kWetnessRipples, "WETNESS_RIPPLES", Op::AtLeast, 1.0f, 0.0f},
    {kWetnessCharacter, "WETNESS_CHARACTER", Op::AtLeast, 0.8f, 0.0f},
};
inline constexpr int kLookCount = static_cast<int>(sizeof(kLook) / sizeof(kLook[0]));

// A value the game could have: finite and not huge (a stale or wrong entry is left alone).
inline bool Sane(float v) { return std::isfinite(v) && std::fabs(v) < 1.0e7f; }

// The storm's value for the game's `game`, at `weight` (0..1) and `dark` (mushin.txt "storm
// <x>"), with a strike's `flash` (0..1) on top. Weight 0 and no flash is the game's own value,
// bit for bit. A storm only ever darkens: a Times under 1 never brightens a darker sky, and an
// AtLeast never lowers the game's own (its rain stays its rain).
inline float Apply(const Look& l, float game, float weight, float dark, float flash) {
    if (!Sane(game)) return game;
    float w = weight * dark;
    if (!(w > 0.0f)) w = 0.0f;
    if (w > 1.0f) w = 1.0f;
    float target = game;
    switch (l.op) {
        case Op::AtLeast: target = game > l.value ? game : l.value; break;
        case Op::Times: target = game * l.value; break;
        case Op::Add: target = game + l.value; break;
    }
    float out = w > 0.0f ? game + (target - game) * w : game;
    if (flash > 0.0f && l.flash > 0.0f) {
        const float f = flash > 1.0f ? 1.0f : flash;
        out *= 1.0f + l.flash * f;
    }
    return out;
}

// --- A strike's flash -------------------------------------------------------------------------

inline constexpr uint32_t kFlashMs = 420;  // a strike lights the world this long

// How bright a strike's flash is `sinceMs` after it (0..1): a first flash, a flicker and a
// second, brighter one, then out, as a near bolt does.
inline float Flash(uint64_t sinceMs) {
    struct Pulse {
        uint32_t at, rise, fall;
        float peak;
    };
    constexpr Pulse kPulses[] = {
        {0, 20, 70, 0.7f},
        {120, 15, 50, 0.35f},
        {200, 20, 200, 1.0f},
    };
    float f = 0.0f;
    for (const Pulse& p : kPulses) {
        if (sinceMs < p.at) continue;
        const uint64_t in = sinceMs - p.at;
        float v = 0.0f;
        if (in < p.rise) {
            v = p.peak * static_cast<float>(in) / static_cast<float>(p.rise);
        } else if (in < static_cast<uint64_t>(p.rise) + p.fall) {
            const float t = static_cast<float>(in - p.rise) / static_cast<float>(p.fall);
            v = p.peak * (1.0f - t) * (1.0f - t);
        }
        if (v > f) f = v;
    }
    return sinceMs >= kFlashMs ? 0.0f : f;
}

// --- The strikes: when, and where --------------------------------------------------------------

// The wait before the next strike (ms): from `least` to `most` by `roll` (0..1).
inline uint32_t NextWait(const Settings& s, float roll) {
    if (!(roll >= 0.0f)) roll = 0.0f;
    if (roll > 1.0f) roll = 1.0f;
    const float span = static_cast<float>(s.everyMostMs - s.everyLeastMs);
    return s.everyLeastMs + static_cast<uint32_t>(span * roll + 0.5f);
}

// An enemy, from Jin on the flat (cm), and his feet above Jin's (cm).
struct Foe {
    float dx = 0.0f, dy = 0.0f, dz = 0.0f;
};

struct Strike {
    float dx = 0.0f, dy = 0.0f, dz = 0.0f;  // from Jin's feet (cm)
    int foe = -1;                           // the enemy it was called beside, or -1: the ring
};

inline constexpr float kPi = 3.14159265358979f;

// Where the next strike lands, from Jin: beside one of the enemies within `near` (`rollFoe`
// picks him), `kBesideLeast` to `kBesideMost` from him at `rollAngle`'s angle and `rollFar`'s
// distance; with no enemy near, on a ring round Jin between `clear` and `near`. Never within
// `clear` of Jin: a place too close is pushed out along its way from him. Rolls are 0..1.
inline Strike PickStrike(const Foe* foes, int count, const Settings& s, float rollFoe,
                         float rollAngle, float rollFar) {
    auto clamp01 = [](float r) { return r >= 0.0f ? (r < 1.0f ? r : 0.999f) : 0.0f; };
    rollFoe = clamp01(rollFoe);
    rollAngle = clamp01(rollAngle);
    rollFar = clamp01(rollFar);
    int close[64];
    int n = 0;
    for (int i = 0; i < count && n < 64; ++i) {
        const float d = std::sqrt(foes[i].dx * foes[i].dx + foes[i].dy * foes[i].dy);
        if (std::isfinite(d) && d <= s.nearCm) close[n++] = i;
    }
    Strike out;
    const float angle = 2.0f * kPi * rollAngle;
    if (n > 0) {
        const int pick = close[static_cast<int>(rollFoe * static_cast<float>(n))];
        const Foe& f = foes[pick];
        const float beside = kBesideLeast + (kBesideMost - kBesideLeast) * rollFar;
        out.dx = f.dx + std::cos(angle) * beside;
        out.dy = f.dy + std::sin(angle) * beside;
        out.dz = f.dz;
        out.foe = pick;
    } else {
        const float away = s.clearCm + (s.nearCm - s.clearCm) * rollFar;
        out.dx = std::cos(angle) * away;
        out.dy = std::sin(angle) * away;
    }
    const float d = std::sqrt(out.dx * out.dx + out.dy * out.dy);
    if (!(d >= s.clearCm)) {
        // Pushed out to `clear` along its way from Jin (the angle's way if it is on him).
        const bool has = d > 1.0f && std::isfinite(d);
        const float ux = has ? out.dx / d : std::cos(angle);
        const float uy = has ? out.dy / d : std::sin(angle);
        out.dx = ux * s.clearCm;
        out.dy = uy * s.clearCm;
    }
    return out;
}

// A strike's rumble in both hands (0..1): stronger the nearer it lands, 0.6 at `clear`, 0.2 at
// `near` and beyond.
inline float Rumble(float distance, const Settings& s) {
    if (!(distance > s.clearCm)) return 0.6f;
    if (distance >= s.nearCm) return 0.2f;
    const float t = (distance - s.clearCm) / (s.nearCm - s.clearCm);
    return 0.6f - 0.4f * t;
}

// A small random number generator for the rolls (xorshift; the game's thread only).
class Rolls {
public:
    explicit Rolls(uint64_t seed) : x_(seed ? seed : 0x9E3779B97F4A7C15ull) {}
    float Next() {
        x_ ^= x_ << 13;
        x_ ^= x_ >> 7;
        x_ ^= x_ << 17;
        return static_cast<float>((x_ >> 40) & 0xFFFFFF) / 16777216.0f;
    }

private:
    uint64_t x_;
};

}  // namespace tsv::mushinstorm
