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
// The arts' own (the owner, 2026-12-16 11:35: "Jutsus should always get sounds so it's more
// immersive"; docs/JUTSU-TREE.md 2.3):
//   UramiLight   Urami lit: a low growl opening and closing, a whine gliding up under it (1.2 s)
//   UramiHum     the lit blade's hum: a low buzz beating slowly (a 2 s loop, seamless)
//   UramiWhine   the lit blade's whine: thin and high, raised with the swing (a 2 s loop, seamless)
//   UramiMark    a cut that marks: a heavy, dry hit (a low thump, a knock, a crack)
//   UramiBurst   the grudge bursts: a reversed swell into a heavy thump and a dark ring (1 s)
//   SumiIn       Sumigakure: an ink drop and the ink swirling in (1.2 s)
//   SumiOut      the ink lifts: a soft exhale (1.1 s)
// Every buffer is mono float at kRate, its peak under kMostPeak (no clipping), its end silent
// (a loop's end runs on into its start instead: Loops).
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
    // Urami (UramiGame.h) and Sumigakure (SumigakureGame.h), wave A5 of docs/JUTSU-TREE.md 6.1.
    UramiLight, UramiHum, UramiWhine, UramiMark, UramiBurst, SumiIn, SumiOut,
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
        case Sound::UramiLight: return "urami_light";
        case Sound::UramiHum: return "urami_hum";
        case Sound::UramiWhine: return "urami_whine";
        case Sound::UramiMark: return "urami_mark";
        case Sound::UramiBurst: return "urami_burst";
        case Sound::SumiIn: return "sumi_in";
        case Sound::SumiOut: return "sumi_out";
        default: return "?";
    }
}

// Lengths (s).
inline constexpr float kTickS = 0.9f;
inline constexpr float kCastS = 1.0f;
inline constexpr float kFizzleS = 0.1f;
inline constexpr float kDroneS = 4.0f;  // every partial whole cycles in it: the loop is seamless
inline constexpr float kUramiLightS = 1.2f;
inline constexpr float kUramiLoopS = 2.0f;  // the hum's and the whine's: every partial whole cycles
inline constexpr float kUramiMarkS = 0.35f;
inline constexpr float kUramiBurstS = 1.0f;
inline constexpr float kSumiInS = 1.2f;
inline constexpr float kSumiOutS = 1.1f;

inline float LengthS(Sound s) {
    switch (s) {
        case Sound::Tick1:
        case Sound::Tick2:
        case Sound::Tick3: return kTickS;
        case Sound::Cast: return kCastS;
        case Sound::Fizzle: return kFizzleS;
        case Sound::Drone: return kDroneS;
        case Sound::UramiLight: return kUramiLightS;
        case Sound::UramiHum:
        case Sound::UramiWhine: return kUramiLoopS;
        case Sound::UramiMark: return kUramiMarkS;
        case Sound::UramiBurst: return kUramiBurstS;
        case Sound::SumiIn: return kSumiInS;
        case Sound::SumiOut: return kSumiOutS;
        default: return 0.0f;
    }
}

// Played as a loop (its level eased by JutsuSound.cpp), not once.
inline bool Loops(Sound s) { return s == Sound::Drone || s == Sound::UramiHum || s == Sound::UramiWhine; }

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

// --- Urami: the blade's grudge (UramiGame.h) ---------------------------------------------------

// A loop's buffer scaled to `peak` with no fade (its end runs on into its start).
inline void ToPeak(std::vector<float>* b, float peak) {
    const float p = Peak(*b);
    if (p > 0.0f) {
        for (float& v : *b) v *= peak / p;
    }
}

// Urami lit: a low growl (two saws a hair apart, 55 and 55.6 Hz, their partials up to 2 kHz)
// through a low pass that opens from 120 to 900 Hz over 0.3 s and closes to 200 Hz, a thin whine
// gliding up an octave under it (660 to 1320 Hz: the hum's own whine) and a soft breath at its
// front; it settles toward the hum's level.
inline constexpr double kGrowlHz[2] = {55.0, 55.6};
inline constexpr int kGrowlPartials = 36;
inline std::vector<float> UramiLight() {
    std::vector<float> b(static_cast<size_t>(Samples(kUramiLightS)));
    Noise noise;
    noise.s = 0x0DA11u;
    LowPass low1, low2;
    BandPass breath;
    double whinePhase = 0.0;
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        double saw = 0.0;
        for (double hz : kGrowlHz) {
            const double phase = std::fmod(kTwoPi * hz * t, kTwoPi);
            for (int k = 1; k <= kGrowlPartials; ++k) saw += std::sin(k * phase) / k;
        }
        const double cutoff = t < 0.3 ? 120.0 * std::pow(900.0 / 120.0, t / 0.3)
                                      : 900.0 * std::pow(200.0 / 900.0, std::fmin(1.0, (t - 0.3) / 0.6));
        const float growl = low2.Step(low1.Step(static_cast<float>(0.25 * saw), static_cast<float>(cutoff)),
                                      static_cast<float>(cutoff));
        const double env = t < 0.08 ? (t / 0.08) * (t / 0.08) : 0.25 + 0.75 * std::exp(-(t - 0.08) / 0.35);
        const double whineHz = 660.0 * std::pow(2.0, std::fmin(1.0, t / 0.8));
        whinePhase += kTwoPi * whineHz / kRate;
        const double whineEnv = std::fmin(1.0, t / 0.2) * (t < 0.9 ? 1.0 : std::exp(-(t - 0.9) / 0.15));
        const float whine = static_cast<float>(0.07 * std::sin(whinePhase) * whineEnv);
        const float air = 0.6f * breath.Step(noise.Next(), 1500.0f, 1.0f) *
                          static_cast<float>(std::fmin(1.0, t / 0.01) * std::exp(-t / 0.12));
        b[i] = static_cast<float>(env) * 2.5f * growl + whine + air;
    }
    Finish(&b, 0.8f, 0.05f);
    return b;
}

// The lit blade's hum, a seamless 2 s loop: a buzz at 82.5 Hz (a saw's first 10 partials) and a
// sine at 83 Hz beside it (a 0.5 Hz beat), swelling at 0.5 Hz. Every partial makes whole cycles in
// kUramiLoopS (all are multiples of 0.5 Hz).
inline constexpr double kHumHz = 82.5;
inline constexpr double kHumPairHz = 83.0;
inline constexpr int kHumPartials = 10;
inline double HumAt(double t) {
    double saw = 0.0;
    for (int k = 1; k <= kHumPartials; ++k) saw += std::sin(kTwoPi * kHumHz * k * t) / k;
    return (0.45 * saw + 0.6 * std::sin(kTwoPi * kHumPairHz * t)) * (1.0 + 0.15 * std::sin(kTwoPi * 0.5 * t));
}
inline std::vector<float> UramiHum() {
    std::vector<float> b(static_cast<size_t>(Samples(kUramiLoopS)));
    for (size_t i = 0; i < b.size(); ++i) b[i] = static_cast<float>(HumAt(static_cast<double>(i) / kRate));
    ToPeak(&b, 0.55f);
    return b;
}

// The lit blade's whine, a seamless 2 s loop: 1320 Hz and 1321.5 Hz beating, a fifth over them
// (1980 Hz) and the octave (2640.5 Hz) faint, swelling at 1.5 Hz. JutsuSound.cpp raises its pitch
// and its level with the swing. Whole cycles in kUramiLoopS.
inline constexpr double kWhineHz[4] = {1320.0, 1321.5, 1980.0, 2640.5};
inline constexpr double kWhineAmp[4] = {1.0, 0.7, 0.25, 0.12};
inline double WhineAt(double t) {
    double sum = 0.0;
    for (int k = 0; k < 4; ++k) sum += kWhineAmp[k] * std::sin(kTwoPi * kWhineHz[k] * t + 0.4 * k);
    return sum * (1.0 + 0.2 * std::sin(kTwoPi * 1.5 * t));
}
inline std::vector<float> UramiWhine() {
    std::vector<float> b(static_cast<size_t>(Samples(kUramiLoopS)));
    for (size_t i = 0; i < b.size(); ++i) b[i] = static_cast<float>(WhineAt(static_cast<double>(i) / kRate));
    ToPeak(&b, 0.45f);
    return b;
}

// A cut that marks: a heavy, dry hit. A low thump (a sine falling 110 to 45 Hz, 90 ms), a knock
// (noise band-passed at 1.8 kHz, gone in 10 ms) and a crack at its front (noise, 3 ms).
inline std::vector<float> UramiMark() {
    std::vector<float> b(static_cast<size_t>(Samples(kUramiMarkS)));
    Noise noise;
    noise.s = 0x4A11Du;
    BandPass knock;
    double phase = 0.0;
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        const double hz = 45.0 + 65.0 * std::exp(-t / 0.03);
        phase += kTwoPi * hz / kRate;
        const double attack = std::fmin(1.0, t / 0.0015);
        const double thump = std::sin(phase) * std::exp(-t / 0.09);
        const float n = noise.Next();
        const float knocked = 2.2f * knock.Step(n, 1800.0f, 0.6f) * static_cast<float>(std::exp(-t / 0.01));
        const float crack = t < 0.003 ? 0.5f * n * static_cast<float>(1.0 - t / 0.003) : 0.0f;
        b[i] = static_cast<float>(attack) * (static_cast<float>(thump) + knocked + crack);
    }
    Finish(&b, 0.8f, 0.03f);
    return b;
}

// The grudge bursts: a reversed swell (low-passed noise opening up and a tone rising 55 to 110 Hz,
// swelling as a cube over kBurstHitS and cut at its peak) into a heavy thump (a sine falling 90 to
// 38 Hz, 0.3 s) with a crack, and a dark ring after it (110 and 111.3 Hz beating, 0.5 s).
inline constexpr double kBurstHitS = 0.32;
inline std::vector<float> UramiBurst() {
    std::vector<float> b(static_cast<size_t>(Samples(kUramiBurstS)));
    Noise noise;
    noise.s = 0xB0057u;
    LowPass swellLow;
    double tonePhase = 0.0, thumpPhase = 0.0;
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        const float n = noise.Next();
        float out = 0.0f;
        if (t < kBurstHitS) {
            const double k = t / kBurstHitS;
            tonePhase += kTwoPi * (55.0 + 55.0 * k) / kRate;
            const float swept = swellLow.Step(n, static_cast<float>(400.0 + 2600.0 * k));
            out = static_cast<float>(k * k * k) * (1.6f * swept + 0.5f * static_cast<float>(std::sin(tonePhase)));
        } else {
            const double u = t - kBurstHitS;
            const double hz = 38.0 + 52.0 * std::exp(-u / 0.05);
            thumpPhase += kTwoPi * hz / kRate;
            const double thump = std::sin(thumpPhase) * std::fmin(1.0, u / 0.002) * std::exp(-u / 0.3);
            const double crack = n * std::exp(-u / 0.006) * 0.8;
            const double ring = 0.3 * std::fmin(1.0, u / 0.01) * std::exp(-u / 0.5) *
                                (std::sin(kTwoPi * 110.0 * u) + std::sin(kTwoPi * 111.3 * u));
            out = static_cast<float>(thump + crack + ring);
        }
        b[i] = out;
    }
    Finish(&b, 0.88f, 0.05f);
    return b;
}

// --- Sumigakure: the ink cloak (SumigakureGame.h) ----------------------------------------------

// The ink swirls in: a drop (a sine falling 900 to 300 Hz in 80 ms) and noise through a band that
// swirls (its middle swinging 3 times a second) as it sinks from 1.8 kHz to 400 Hz, swelling to
// 0.45 s and settling; a faint 70 Hz under it, the ink's weight.
inline std::vector<float> SumiIn() {
    std::vector<float> b(static_cast<size_t>(Samples(kSumiInS)));
    Noise noise;
    noise.s = 0x5E141u;
    BandPass swirl;
    double dropPhase = 0.0;
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        const double dropHz = 900.0 * std::pow(300.0 / 900.0, std::fmin(1.0, t / 0.08));
        dropPhase += kTwoPi * dropHz / kRate;
        const double drop = 0.7 * std::sin(dropPhase) * std::fmin(1.0, t / 0.002) * std::exp(-t / 0.12);
        const double center = 1800.0 * std::pow(400.0 / 1800.0, t / kSumiInS) * (1.0 + 0.35 * std::sin(kTwoPi * 3.0 * t));
        const double env = t < 0.45 ? (t / 0.45) * (t / 0.45) : std::exp(-(t - 0.45) / 0.3);
        const float swirled = 2.2f * swirl.Step(noise.Next(), static_cast<float>(center), 0.5f) * static_cast<float>(env);
        const double weight = 0.15 * std::sin(kTwoPi * 70.0 * t) * env;
        b[i] = static_cast<float>(drop + weight) + swirled;
    }
    Finish(&b, 0.7f, 0.06f);
    return b;
}

// The ink lifts: a soft exhale, noise through a low pass closing from 2.2 kHz to 250 Hz (two poles)
// with a little of a 600 Hz band (the breath's voice), in over 0.15 s and out slowly.
inline std::vector<float> SumiOut() {
    std::vector<float> b(static_cast<size_t>(Samples(kSumiOutS)));
    Noise noise;
    noise.s = 0xE7A1Eu;
    LowPass low1, low2;
    BandPass voice;
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        const float cutoff = static_cast<float>(2200.0 * std::pow(250.0 / 2200.0, t / kSumiOutS));
        const float n = noise.Next();
        const float breath = low2.Step(low1.Step(n, cutoff), cutoff) + 0.3f * voice.Step(n, 600.0f, 1.2f);
        const double env = t < 0.15 ? (t / 0.15) * (t / 0.15) : std::exp(-(t - 0.15) / 0.35);
        b[i] = breath * static_cast<float>(env);
    }
    Finish(&b, 0.45f, 0.1f);
    return b;
}

inline std::vector<float> Render(Sound s) {
    switch (s) {
        case Sound::Tick1: return Tick(1);
        case Sound::Tick2: return Tick(2);
        case Sound::Tick3: return Tick(3);
        case Sound::Cast: return Cast();
        case Sound::Fizzle: return Fizzle();
        case Sound::Drone: return Drone();
        case Sound::UramiLight: return UramiLight();
        case Sound::UramiHum: return UramiHum();
        case Sound::UramiWhine: return UramiWhine();
        case Sound::UramiMark: return UramiMark();
        case Sound::UramiBurst: return UramiBurst();
        case Sound::SumiIn: return SumiIn();
        case Sound::SumiOut: return SumiOut();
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
