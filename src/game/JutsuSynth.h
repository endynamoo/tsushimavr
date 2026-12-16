#pragma once

// The jutsu's sounds, synthesized (the owner, 2026-12-16: "Synthesize a jutsu noise so there is
// audio feedback for the player"). No recorded audio and nothing of another game or mod: each sound
// is made at start from sines, noise, filters and envelopes into a buffer (game/JutsuSound.cpp plays
// them through XAudio2 inside the game's process, so the game-only recording has them).
//   Tick1..3  a sign of the chain made: a crystal chime, a major third higher each sign (1 < 2 < 3;
//             the owner, 2026-12-16 11:35: "more of a crystal chime", was a woodblock)
//   Cast      the release: a breath's whoosh, a low taiko thump and a shimmering bell tail (1 s)
//   Fizzle    a broken or wrong chain: a dull, muted click
//   Drone     Kanashibari's realm: a sub-bass hum beating slowly (a 4 s loop, seamless)
// Each art's own (docs/JUTSU-TREE.md 2.3; the owner, 2026-12-16: "Jutsus should always get sounds so
// it's more immersive"), played with its cast or its effect, over the signs' chime and release:
//   GofuCast       the ward raised: paper fluttering (short high bursts of noise) and a faint chime
//   GofuAbsorb     a blow the ward took: a short struck bell (the chime's partials an octave down)
//                  and a paper tear
//   GofuBreak      the ward's last talisman burned (and, softer, its time run out): a lower bell
//                  bending down, a long tear and a falling rush
//   HitodamaSwell  the souls drawn in: a breath in (noise, its band sweeping up) under a sine
//                  gliding 220 to 660 Hz with a slow vibrato, the heal's soft swell
// Every buffer is mono float at kRate, its peak under kMostPeak (no clipping), its end silent.
//
// Pure: no Windows code (tests/jutsu_synth_selftest.cpp; it also writes each as a WAV:
// docs/jutsu-sounds/).

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace tsv::jutsusynth {

inline constexpr int kRate = 48000;
inline constexpr float kMostPeak = 0.9f;
inline constexpr double kTwoPi = 6.283185307179586;

enum class Sound : int {
    Tick1, Tick2, Tick3, Cast, Fizzle, Drone,
    // The arts' own (wave A2: Gofu, Hitodama).
    GofuCast, GofuAbsorb, GofuBreak, HitodamaSwell,
    Count
};
inline constexpr int kSounds = static_cast<int>(Sound::Count);

inline const char* Name(Sound s) {
    switch (s) {
        case Sound::Tick1: return "tick1";
        case Sound::Tick2: return "tick2";
        case Sound::Tick3: return "tick3";
        case Sound::Cast: return "cast";
        case Sound::Fizzle: return "fizzle";
        case Sound::Drone: return "drone";
        case Sound::GofuCast: return "gofu_cast";
        case Sound::GofuAbsorb: return "gofu_absorb";
        case Sound::GofuBreak: return "gofu_break";
        case Sound::HitodamaSwell: return "hitodama_swell";
        default: return "?";
    }
}

// Lengths (s).
inline constexpr float kTickS = 0.9f;
inline constexpr float kCastS = 1.0f;
inline constexpr float kFizzleS = 0.1f;
inline constexpr float kDroneS = 4.0f;  // every partial whole cycles in it: the loop is seamless
inline constexpr float kGofuCastS = 0.8f;
inline constexpr float kGofuAbsorbS = 0.6f;
inline constexpr float kGofuBreakS = 1.1f;
inline constexpr float kHitodamaS = 1.7f;

// The chimes' pitch: E6 for the first sign, then a major third up each sign (E6, G#6, C7: the
// cast's bell is C5, so the last chime is in its key).
inline constexpr float kChimeHz = 1318.51f;
inline float TickHz(int sign) {
    if (sign < 1) sign = 1;
    return kChimeHz * static_cast<float>(std::pow(2.0, (sign - 1) * 4.0 / 12.0));
}

// A struck crystal's partials (a free bar's, as a glass bowl's): the fundamental and 2.76, 5.40 and
// 8.93 times it, the higher ones softer and dying first, each with a softer twin a few Hz apart
// that beats against it (the shimmer).
inline constexpr double kChimeRatio[4] = {1.0, 2.76, 5.40, 8.93};
inline constexpr double kChimeAmp[4] = {1.0, 0.45, 0.25, 0.12};
inline constexpr double kChimeDecay[4] = {0.3, 0.14, 0.07, 0.035};  // s: e^-1; the whole about 0.8 s
inline constexpr double kChimeBeat[4] = {2.1, 3.3, 4.7, 6.1};       // Hz between each pair

// A small noise, the same on every machine.
struct Noise {
    uint32_t s = 0x1234567u;
    float Next() {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return static_cast<float>(s) / 2147483648.0f - 1.0f;  // -1 .. 1
    }
};

// A one-pole low pass at `hz`.
struct LowPass {
    float y = 0.0f;
    float Step(float x, float hz) {
        const float a = 1.0f - static_cast<float>(std::exp(-kTwoPi * hz / kRate));
        y += a * (x - y);
        return y;
    }
};

// A state-variable filter's band pass at `hz`, damping `q` (lower: narrower).
struct BandPass {
    float low = 0.0f, band = 0.0f;
    float Step(float x, float hz, float damping) {
        const float f = 2.0f * static_cast<float>(std::sin(kTwoPi * 0.5 * hz / kRate));
        const float high = x - low - damping * band;
        band += f * high;
        low += f * band;
        return band;
    }
};

inline int Samples(float seconds) { return static_cast<int>(std::lround(seconds * kRate)); }

inline float Peak(const std::vector<float>& b) {
    float p = 0.0f;
    for (float v : b) p = std::fmax(p, std::fabs(v));
    return p;
}

// To `peak`, then the last `fadeS` faded to silence (the end is 0).
inline void Finish(std::vector<float>* b, float peak, float fadeS) {
    const float p = Peak(*b);
    if (p > 0.0f) {
        for (float& v : *b) v *= peak / p;
    }
    const int n = static_cast<int>(b->size());
    const int fade = std::min(n, Samples(fadeS));
    for (int i = 0; i < fade; ++i) {
        const float k = static_cast<float>(i) / static_cast<float>(fade > 1 ? fade - 1 : 1);
        (*b)[static_cast<size_t>(n - 1 - i)] *= k;
    }
}

// A sign made: a crystal chime at TickHz(sign), struck (a 1 ms attack) and ringing out.
inline std::vector<float> Tick(int sign) {
    std::vector<float> b(static_cast<size_t>(Samples(kTickS)));
    const double f = TickHz(sign);
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        const double attack = std::fmin(1.0, t / 0.001);
        double sum = 0.0;
        for (int k = 0; k < 4; ++k) {
            const double hz = f * kChimeRatio[k];
            if (hz * 2.0 >= kRate * 0.9) continue;  // never near the top of the band
            // The pair a third as loud: a gentle swell (the shimmer), never a tremolo's full dip.
            sum += kChimeAmp[k] * std::exp(-t / kChimeDecay[k]) *
                   (std::sin(kTwoPi * hz * t) + 0.3 * std::sin(kTwoPi * (hz + kChimeBeat[k]) * t + 0.7 * k)) / 1.3;
        }
        b[i] = static_cast<float>(attack * sum);
    }
    Finish(&b, 0.5f, 0.05f);
    return b;
}

// A broken chain: low-passed noise and a low knock, short and soft.
inline std::vector<float> Fizzle() {
    std::vector<float> b(static_cast<size_t>(Samples(kFizzleS)));
    Noise noise;
    noise.s = 0xBADC0DEu;
    LowPass lp;
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        const float attack = static_cast<float>(std::fmin(1.0, t / 0.002));
        const float thud = lp.Step(noise.Next(), 600.0f) * static_cast<float>(std::exp(-t / 0.012)) * 2.5f;
        const float knock = 0.6f * static_cast<float>(std::sin(kTwoPi * 170.0 * t) * std::exp(-t / 0.03));
        b[i] = attack * (thud + knock);
    }
    Finish(&b, 0.35f, 0.02f);
    return b;
}

// The release: a breath's whoosh (band-passed noise sweeping up and back), a taiko's thump (a
// sine falling 120 -> 50 Hz with a low thud) at 0.17 s as the breath peaks, and a bell's tail
// (inharmonic partials, each a detuned pair that beats: the shimmer) from 0.19 s.
inline std::vector<float> Cast() {
    std::vector<float> b(static_cast<size_t>(Samples(kCastS)));
    Noise noise;
    noise.s = 0xC0FFEEu;
    Noise thudNoise;
    thudNoise.s = 0x51DE5u;
    BandPass whoosh;
    LowPass thudLow;
    double thumpPhase = 0.0;
    constexpr double kBell = 523.25;  // C5
    const double ratio[4] = {1.0, 2.0, 2.76, 5.40};
    const double amp[4] = {1.0, 0.5, 0.45, 0.25};
    const double decay[4] = {0.9, 0.6, 0.45, 0.25};
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        // The whoosh: its band up to 2.2 kHz by 0.35 s, down to 800 Hz by 0.7 s.
        const double sweep = t < 0.35 ? 300.0 * std::pow(2200.0 / 300.0, t / 0.35)
                                      : 2200.0 * std::pow(800.0 / 2200.0, std::fmin(1.0, (t - 0.35) / 0.35));
        const double breathEnv = t < 0.16 ? (t / 0.16) * (t / 0.16) : std::exp(-(t - 0.16) / 0.2);
        const float breath = 3.0f * whoosh.Step(noise.Next(), static_cast<float>(sweep), 1.2f) *
                             static_cast<float>(breathEnv);
        // The thump.
        float thump = 0.0f;
        if (t >= 0.17) {
            const double u = t - 0.17;
            const double hz = 50.0 + 70.0 * std::exp(-u / 0.04);
            thumpPhase += kTwoPi * hz / kRate;
            const double env = std::fmin(1.0, u / 0.003) * std::exp(-u / 0.22);
            const float thud = thudLow.Step(thudNoise.Next(), 200.0f) * static_cast<float>(std::exp(-u / 0.02)) * 3.0f;
            thump = static_cast<float>(0.9 * std::sin(thumpPhase) * env) + thud;
        }
        // The bell.
        float bell = 0.0f;
        if (t >= 0.19) {
            const double u = t - 0.19;
            const double attack = std::fmin(1.0, u / 0.005);
            double sum = 0.0;
            for (int k = 0; k < 4; ++k) {
                const double hz = kBell * ratio[k];
                sum += amp[k] * std::exp(-u / decay[k]) *
                       0.5 * (std::sin(kTwoPi * hz * u) + std::sin(kTwoPi * (hz + 1.5 + 0.7 * k) * u));
            }
            bell = static_cast<float>(0.35 * attack * sum);
        }
        b[i] = breath + thump + bell;
    }
    Finish(&b, 0.85f, 0.03f);
    return b;
}

// The realm's drone: 55 Hz and 55.75 Hz beating (0.75 Hz), their octave and fifth above, swelling
// at 0.25 Hz. Every frequency makes whole cycles in kDroneS: played as a loop it never clicks.
inline constexpr double kDroneHz[4] = {55.0, 55.75, 110.5, 165.25};
inline double DroneAt(double t) {
    const double tone = 0.5 * std::sin(kTwoPi * kDroneHz[0] * t) + 0.5 * std::sin(kTwoPi * kDroneHz[1] * t) +
                        0.25 * std::sin(kTwoPi * kDroneHz[2] * t) + 0.08 * std::sin(kTwoPi * kDroneHz[3] * t);
    return tone * (1.0 + 0.15 * std::sin(kTwoPi * 0.25 * t));
}
inline constexpr double kDroneScale = 0.6 / 1.53;  // its peak (1.33 * 1.15) to about 0.6

inline std::vector<float> Drone() {
    std::vector<float> b(static_cast<size_t>(Samples(kDroneS)));
    for (size_t i = 0; i < b.size(); ++i) b[i] = static_cast<float>(DroneAt(static_cast<double>(i) / kRate) * kDroneScale);
    return b;
}

// --- The arts' own (wave A2) ---------------------------------------------------------------------

// A paper's crackle: noise let through in short random runs (a tear, not a hiss).
struct Crackle {
    Noise gate;
    int left = 0;
    float level = 0.0f;
    float Step() {
        if (left <= 0) {
            const float r = 0.5f + 0.5f * gate.Next();  // 0 .. 1
            level = r > 0.55f ? 1.0f : 0.2f;
            left = 40 + static_cast<int>(r * 220.0f);  // 1 to 5 ms
        }
        --left;
        return level;
    }
};

// The ward raised: seven flutters of a paper strip (high band-passed noise, each a few ms) slowing
// and softening, a soft low whump as the strips lift, and a faint chime (B6) under them.
inline std::vector<float> GofuCast() {
    std::vector<float> b(static_cast<size_t>(Samples(kGofuCastS)));
    Noise noise;
    noise.s = 0x6F7FA11u;
    Noise low;
    low.s = 0x10F7u;
    BandPass hi, mid;
    LowPass whump;
    constexpr double kFlutter[7] = {0.0, 0.045, 0.087, 0.14, 0.195, 0.262, 0.345};
    constexpr double kFlutterAmp[7] = {1.0, 0.9, 0.8, 0.7, 0.55, 0.45, 0.35};
    constexpr double kWard = 1975.53;  // B6
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        double env = 0.0;
        for (int k = 0; k < 7; ++k) {
            const double u = t - kFlutter[k];
            if (u < 0.0 || u > 0.05) continue;
            env += kFlutterAmp[k] * std::fmin(1.0, u / 0.0012) * std::exp(-u / 0.007);
        }
        const float n = noise.Next();
        const float paper = static_cast<float>(env) * (1.6f * hi.Step(n, 4500.0f, 0.9f) + 0.9f * mid.Step(n, 2200.0f, 1.1f));
        const float lift = whump.Step(low.Next(), 300.0f) * static_cast<float>(std::fmin(1.0, t / 0.004) * std::exp(-t / 0.035)) * 2.2f;
        double chime = 0.0;
        if (t >= 0.03) {
            const double u = t - 0.03;
            for (int k = 0; k < 3; ++k) {
                const double hz = kWard * kChimeRatio[k];
                if (hz * 2.0 >= kRate * 0.9) continue;
                chime += kChimeAmp[k] * std::exp(-u / (kChimeDecay[k] * 1.2)) * std::sin(kTwoPi * hz * u);
            }
            chime *= std::fmin(1.0, u / 0.002) * 0.22;
        }
        b[i] = paper + lift + static_cast<float>(chime);
    }
    Finish(&b, 0.6f, 0.04f);
    return b;
}

// A blow the ward took: a short struck bell (the chimes' partials an octave below the first sign's,
// E5) and a paper tear over its first 90 ms.
inline std::vector<float> GofuAbsorb() {
    std::vector<float> b(static_cast<size_t>(Samples(kGofuAbsorbS)));
    Noise noise;
    noise.s = 0xAB50Bu;
    Crackle crackle;
    crackle.gate.s = 0x7EA7u;
    BandPass tear;
    const double f = kChimeHz * 0.5;
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        double bell = 0.0;
        for (int k = 0; k < 4; ++k) {
            const double hz = f * kChimeRatio[k];
            bell += kChimeAmp[k] * std::exp(-t / (kChimeDecay[k] * 0.8)) *
                    (std::sin(kTwoPi * hz * t) + 0.3 * std::sin(kTwoPi * (hz + kChimeBeat[k]) * t + 0.4 * k)) / 1.3;
        }
        bell *= std::fmin(1.0, t / 0.001);
        float rip = 0.0f;
        if (t < 0.09) {
            const float env = static_cast<float>(std::fmin(1.0, t / 0.003) * (1.0 - t / 0.09));
            rip = 1.4f * env * crackle.Step() * tear.Step(noise.Next(), 3800.0f, 0.7f);
        }
        b[i] = static_cast<float>(bell) + rip;
    }
    Finish(&b, 0.75f, 0.05f);
    return b;
}

// The ward broken: a lower bell (E4) bending down 3 %, a long tear over 0.28 s and a rush falling from
// 3 kHz to 400 Hz.
inline std::vector<float> GofuBreak() {
    std::vector<float> b(static_cast<size_t>(Samples(kGofuBreakS)));
    Noise noise;
    noise.s = 0xB4EA4u;
    Noise rushNoise;
    rushNoise.s = 0x4C5Bu;
    Crackle crackle;
    crackle.gate.s = 0x3A11u;
    BandPass tear, rush;
    double phase[4] = {};
    const double f = kChimeHz * 0.25;
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        const double bend = 1.0 - 0.03 * std::fmin(1.0, t / 1.0);
        double bell = 0.0;
        for (int k = 0; k < 4; ++k) {
            phase[k] += kTwoPi * f * kChimeRatio[k] * bend / kRate;
            bell += kChimeAmp[k] * std::exp(-t / (kChimeDecay[k] * 1.6)) * std::sin(phase[k]);
        }
        bell *= std::fmin(1.0, t / 0.001);
        float rip = 0.0f;
        if (t < 0.28) {
            const float env = static_cast<float>(std::fmin(1.0, t / 0.004) * (1.0 - t / 0.28));
            rip = 1.3f * env * crackle.Step() * tear.Step(noise.Next(), 3000.0f, 0.7f);
        }
        const double sweep = 3000.0 * std::pow(400.0 / 3000.0, std::fmin(1.0, t / 0.7));
        const double rushEnv = std::fmin(1.0, t / 0.02) * std::exp(-t / 0.3);
        const float whoosh = 1.4f * rush.Step(rushNoise.Next(), static_cast<float>(sweep), 1.0f) * static_cast<float>(rushEnv);
        b[i] = static_cast<float>(0.8 * bell) + rip + whoosh;
    }
    Finish(&b, 0.8f, 0.06f);
    return b;
}

// The souls drawn in, the heal's swell: a breath in (noise, its band sweeping 300 to 2500 Hz, growing
// over 1.2 s) under a sine gliding 220 to 660 Hz over 1.2 s with a slow vibrato (5 Hz, 0.6 %), its
// octave softer, swelling in and easing out by 1.65 s.
inline std::vector<float> HitodamaSwell() {
    std::vector<float> b(static_cast<size_t>(Samples(kHitodamaS)));
    Noise noise;
    noise.s = 0x50717u;
    BandPass breath;
    double phase = 0.0;
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        const double g = std::fmin(t, 1.2) / 1.2;
        const double hz = 220.0 * std::pow(3.0, g) * (1.0 + 0.006 * std::sin(kTwoPi * 5.0 * t));
        phase += kTwoPi * hz / kRate;
        double rise = std::fmin(1.0, t / 0.35);
        rise = rise * rise * (3.0 - 2.0 * rise);
        const double fall = t < 1.25 ? 1.0 : t > 1.65 ? 0.0 : 0.5 + 0.5 * std::cos(3.141592653589793 * (t - 1.25) / 0.4);
        const double tone = (std::sin(phase) + 0.3 * std::sin(2.0 * phase)) * rise * fall;
        const double sweep = 300.0 * std::pow(2500.0 / 300.0, g);
        const double breathEnv = t < 1.2 ? g * g : std::exp(-(t - 1.2) / 0.15);
        const float air = 1.3f * breath.Step(noise.Next(), static_cast<float>(sweep), 1.0f) * static_cast<float>(breathEnv);
        b[i] = static_cast<float>(0.55 * tone) + air;
    }
    Finish(&b, 0.65f, 0.08f);
    return b;
}

// Each sound's length (s).
inline float LengthOf(Sound s) {
    switch (s) {
        case Sound::Tick1:
        case Sound::Tick2:
        case Sound::Tick3: return kTickS;
        case Sound::Cast: return kCastS;
        case Sound::Fizzle: return kFizzleS;
        case Sound::Drone: return kDroneS;
        case Sound::GofuCast: return kGofuCastS;
        case Sound::GofuAbsorb: return kGofuAbsorbS;
        case Sound::GofuBreak: return kGofuBreakS;
        case Sound::HitodamaSwell: return kHitodamaS;
        default: return 0.0f;
    }
}

inline std::vector<float> Render(Sound s) {
    switch (s) {
        case Sound::Tick1: return Tick(1);
        case Sound::Tick2: return Tick(2);
        case Sound::Tick3: return Tick(3);
        case Sound::Cast: return Cast();
        case Sound::Fizzle: return Fizzle();
        case Sound::Drone: return Drone();
        case Sound::GofuCast: return GofuCast();
        case Sound::GofuAbsorb: return GofuAbsorb();
        case Sound::GofuBreak: return GofuBreak();
        case Sound::HitodamaSwell: return HitodamaSwell();
        default: return {};
    }
}

// The sign's tick: 1, 2, 3 and on (the fourth and later sound as the third).
inline Sound TickFor(int sign) { return sign <= 1 ? Sound::Tick1 : sign == 2 ? Sound::Tick2 : Sound::Tick3; }

// Equal-power gains for `pan` (-1 the left, 0 the middle, +1 the right).
inline void PanGains(float pan, float* left, float* right) {
    pan = pan < -1.0f ? -1.0f : pan > 1.0f ? 1.0f : pan;
    const double a = (pan + 1.0) * 0.25 * 3.141592653589793;
    *left = static_cast<float>(std::cos(a));
    *right = static_cast<float>(std::sin(a));
}

// The pan toward the hand that made it: 0 the left hand, 1 the right, else the middle. Light: the
// sound stays round the head.
inline constexpr float kHandPan = 0.3f;
inline float PanFor(int hand) { return hand == 0 ? -kHandPan : hand == 1 ? kHandPan : 0.0f; }

// The drone's level, eased toward `target` (rising over `riseS`, falling over `fallS`).
inline float Slew(float level, float target, float dtS, float riseS, float fallS) {
    if (!(dtS > 0.0f)) return level;
    if (target > level) return std::fmin(target, level + dtS / (riseS > 0.0f ? riseS : 1e-3f));
    return std::fmax(target, level - dtS / (fallS > 0.0f ? fallS : 1e-3f));
}

// A 16-bit PCM WAV of `b` (mono, kRate).
inline std::string Wav(const std::vector<float>& b) {
    std::string w;
    const auto u32 = [&w](uint32_t v) {
        for (int i = 0; i < 4; ++i) w.push_back(static_cast<char>((v >> (8 * i)) & 0xFF));
    };
    const auto u16 = [&w](uint16_t v) {
        w.push_back(static_cast<char>(v & 0xFF));
        w.push_back(static_cast<char>(v >> 8));
    };
    const uint32_t data = static_cast<uint32_t>(b.size() * 2);
    w += "RIFF";
    u32(36 + data);
    w += "WAVEfmt ";
    u32(16);
    u16(1);  // PCM
    u16(1);  // mono
    u32(kRate);
    u32(kRate * 2);
    u16(2);
    u16(16);
    w += "data";
    u32(data);
    for (float v : b) {
        const float c = v < -1.0f ? -1.0f : v > 1.0f ? 1.0f : v;
        u16(static_cast<uint16_t>(static_cast<int16_t>(std::lround(c * 32767.0f))));
    }
    return w;
}

}  // namespace tsv::jutsusynth
