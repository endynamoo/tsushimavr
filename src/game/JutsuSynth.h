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
// The onryō's arts of wave A3 (docs/JUTSU-TREE.md; the owner, 2026-12-16: "Jutsus should always get
// sounds so it's more immersive"):
//   OnibiRoar      Onibi's cast: the fire catching in the hand, a low whump and a roar
//   OnibiCrackle   while it burns in the hand: a soft bed and crackles (a 2 s loop, seamless)
//   OnibiWhoosh    its throw: a whoosh falling in pitch
//   OnibiBurst     its end: a crack, a boom and the fire's rush dying away
//   TsukumoSummon  Tsukumo's cast: a whisper swelling up into glass
//   TsukumoHum     while the spirit kunai circle: a whispering hum, two tones beating 1 Hz apart
//                  (a 4 s loop, seamless)
//   TsukumoLaunch  a kunai sent: a metallic ping (an FM bell) and a short whisper
//   TsukumoHit     its hit: a glassy strike
// Every buffer is mono float at kRate, its peak under kMostPeak (no clipping), its end silent
// (a loop's end runs on into its start instead: IsLoop).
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
    // Wave A3's arts (Onibi, Tsukumo): after the first six, so their indices stay.
    OnibiRoar, OnibiCrackle, OnibiWhoosh, OnibiBurst, TsukumoSummon, TsukumoHum, TsukumoLaunch, TsukumoHit,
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
        case Sound::OnibiRoar: return "onibi_roar";
        case Sound::OnibiCrackle: return "onibi_crackle";
        case Sound::OnibiWhoosh: return "onibi_whoosh";
        case Sound::OnibiBurst: return "onibi_burst";
        case Sound::TsukumoSummon: return "tsukumo_summon";
        case Sound::TsukumoHum: return "tsukumo_hum";
        case Sound::TsukumoLaunch: return "tsukumo_launch";
        case Sound::TsukumoHit: return "tsukumo_hit";
        default: return "?";
    }
}

// Lengths (s).
inline constexpr float kTickS = 0.9f;
inline constexpr float kCastS = 1.0f;
inline constexpr float kFizzleS = 0.1f;
inline constexpr float kDroneS = 4.0f;  // every partial whole cycles in it: the loop is seamless
inline constexpr float kOnibiRoarS = 1.1f;
inline constexpr float kOnibiCrackleS = 2.0f;  // a loop
inline constexpr float kOnibiWhooshS = 0.6f;
inline constexpr float kOnibiBurstS = 1.4f;
inline constexpr float kTsukumoSummonS = 1.2f;
inline constexpr float kTsukumoHumS = 4.0f;  // a loop: its tones make whole cycles in it
inline constexpr float kTsukumoLaunchS = 0.4f;
inline constexpr float kTsukumoHitS = 0.5f;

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

// --- The arts of wave A3: Onibi and Tsukumo -----------------------------------------------------

// A one-pole high pass at `hz` (the noise's hiss and the glass's click).
struct HighPass {
    LowPass lp;
    float Step(float x, float hz) { return x - lp.Step(x, hz); }
};

// To `peak` with no fade (a loop runs on into its start).
inline void Normalize(std::vector<float>* b, float peak) {
    const float p = Peak(*b);
    if (p > 0.0f) {
        for (float& v : *b) v *= peak / p;
    }
}

// A loop's seam: `tail` holds what came after the loop's end (as long as the crossfade); the first
// samples are faded from it into the loop's own start (equal power: the two are uncorrelated noise),
// so the last sample runs on into the first as the render ran on.
inline void Seam(std::vector<float>* loop, const std::vector<float>& tail) {
    const size_t n = std::min(loop->size(), tail.size());
    for (size_t i = 0; i < n; ++i) {
        const double w = static_cast<double>(i) / static_cast<double>(n);
        (*loop)[i] = static_cast<float>((*loop)[i] * std::sqrt(w) + tail[i] * std::sqrt(1.0 - w));
    }
}

// Crackles: short popping sine bursts at random pitches (`fromHz` .. `toHz`), `perS` a second on
// average while `rate` (0 .. 1) says so, each dying in a few ms. Deterministic from its seed.
struct Crackles {
    static constexpr int kMost = 8;
    Noise pick;
    struct One {
        double at = -1.0, hz = 0.0, decay = 0.0, amp = 0.0, phase = 0.0;
    } one[kMost];
    float Step(double t, float perS, float rate, float fromHz, float toHz) {
        const float u = 0.5f * (pick.Next() + 1.0f);
        if (u < perS * rate / kRate) {
            int slot = 0;
            for (int i = 0; i < kMost; ++i) {
                if (one[i].at < 0.0 || t - one[i].at > 0.05) {
                    slot = i;
                    break;
                }
                if (one[i].at < one[slot].at) slot = i;
            }
            One& o = one[slot];
            o.at = t;
            o.hz = fromHz + (toHz - fromHz) * 0.5 * (pick.Next() + 1.0);
            o.decay = 0.003 + 0.007 * 0.5 * (pick.Next() + 1.0);
            o.amp = 0.35 + 0.65 * 0.5 * (pick.Next() + 1.0);
            o.phase = 3.14159 * pick.Next();
        }
        double sum = 0.0;
        for (const One& o : one) {
            if (o.at < 0.0) continue;
            const double u2 = t - o.at;
            if (u2 > 0.06) continue;
            sum += o.amp * std::exp(-u2 / o.decay) * std::sin(kTwoPi * o.hz * u2 + o.phase);
        }
        return static_cast<float>(sum);
    }
};

// Onibi's cast: the fire catching in the hand. A low whump (a sine falling 75 -> 40 Hz), a roar (noise
// through a band sweeping 180 -> 900 Hz in 0.25 s and back down to 300 Hz), its low rumble, and a few
// crackles as it settles.
inline std::vector<float> OnibiRoar() {
    std::vector<float> b(static_cast<size_t>(Samples(kOnibiRoarS)));
    Noise noise;
    noise.s = 0x0F1BEu;
    BandPass roar;
    LowPass rumble;
    Crackles crackles;
    crackles.pick.s = 0xC4AC1Eu;
    double phase = 0.0;
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        const double hz = 40.0 + 35.0 * std::exp(-t / 0.12);
        phase += kTwoPi * hz / kRate;
        const double whumpEnv = std::fmin(1.0, t / 0.01) * std::exp(-t / 0.35);
        const float whump = static_cast<float>(0.8 * std::sin(phase) * whumpEnv);
        const double sweep = t < 0.25 ? 180.0 * std::pow(900.0 / 180.0, t / 0.25)
                                      : 900.0 * std::pow(300.0 / 900.0, std::fmin(1.0, (t - 0.25) / 0.75));
        const double roarEnv = (t < 0.06 ? t / 0.06 : 1.0) * (t < 0.25 ? 1.0 : std::exp(-(t - 0.25) / 0.35));
        const float n = noise.Next();
        const float body = 2.6f * roar.Step(n, static_cast<float>(sweep), 1.4f) * static_cast<float>(roarEnv);
        const float low = 1.2f * rumble.Step(n, 150.0f) * static_cast<float>(roarEnv);
        const float pops = t > 0.2 ? 0.12f * crackles.Step(t, 25.0f, static_cast<float>(std::exp(-(t - 0.2) / 0.4)),
                                                           1800.0f, 4200.0f)
                                   : 0.0f;
        b[i] = whump + body + low + pops;
    }
    Finish(&b, 0.85f, 0.05f);
    return b;
}

// While Onibi burns in the hand: a soft low bed that flutters and crackles (a 2 s loop).
inline float OnibiCrackleAt(double t, Noise* noise, LowPass* bed, LowPass* deep, Crackles* crackles) {
    const float n = noise->Next();
    const double flutter = 0.65 + 0.35 * std::sin(kTwoPi * 1.5 * t) * std::sin(kTwoPi * 0.5 * t + 0.4);
    const float low = static_cast<float>((1.1 * bed->Step(n, 420.0f) + 1.6 * deep->Step(n, 110.0f)) * flutter);
    return low + 0.22f * crackles->Step(t, 16.0f, 1.0f, 1700.0f, 4500.0f);
}

inline std::vector<float> OnibiCrackle() {
    const size_t len = static_cast<size_t>(Samples(kOnibiCrackleS));
    const size_t fade = static_cast<size_t>(Samples(0.12f));
    std::vector<float> b(len), tail(fade);
    Noise noise;
    noise.s = 0xF14EBEDu;
    LowPass bed, deep;
    Crackles crackles;
    crackles.pick.s = 0x9A7C4u;
    for (size_t i = 0; i < len + fade; ++i) {
        const float v = OnibiCrackleAt(static_cast<double>(i) / kRate, &noise, &bed, &deep, &crackles);
        if (i < len) b[i] = v;
        else tail[i - len] = v;
    }
    Seam(&b, tail);
    Normalize(&b, 0.5f);
    return b;
}

// Onibi thrown: a whoosh, its band falling 3.2 kHz -> 500 Hz as it leaves, over a little roar.
inline std::vector<float> OnibiWhoosh() {
    std::vector<float> b(static_cast<size_t>(Samples(kOnibiWhooshS)));
    Noise noise;
    noise.s = 0x3005Bu;
    BandPass air;
    LowPass roar;
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        const double sweep = 3200.0 * std::pow(500.0 / 3200.0, std::fmin(1.0, t / 0.5));
        const double env = t < 0.06 ? (t / 0.06) * (t / 0.06) : (t < 0.12 ? 1.0 : std::exp(-(t - 0.12) / 0.15));
        const float n = noise.Next();
        b[i] = static_cast<float>(env) * (2.4f * air.Step(n, static_cast<float>(sweep), 0.9f) + 0.5f * roar.Step(n, 300.0f));
    }
    Finish(&b, 0.7f, 0.04f);
    return b;
}

// Onibi's end: a crack (bright noise, 30 ms), a boom (a sine falling 95 -> 38 Hz), and the fire's rush
// (noise through a band falling 1.2 kHz -> 250 Hz) with crackles, dying away.
inline std::vector<float> OnibiBurst() {
    std::vector<float> b(static_cast<size_t>(Samples(kOnibiBurstS)));
    Noise noise;
    noise.s = 0xB0057u;
    HighPass bright;
    BandPass rush;
    Crackles crackles;
    crackles.pick.s = 0x51A2Du;
    double phase = 0.0;
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        const float n = noise.Next();
        const double attack = std::fmin(1.0, t / 0.001);
        const float crack = static_cast<float>(1.3 * attack * std::exp(-t / 0.03)) * bright.Step(n, 1500.0f);
        const double hz = 38.0 + 57.0 * std::exp(-t / 0.09);
        phase += kTwoPi * hz / kRate;
        const float boom = static_cast<float>(1.0 * std::fmin(1.0, t / 0.003) * std::exp(-t / 0.45) * std::sin(phase));
        const double sweep = 1200.0 * std::pow(250.0 / 1200.0, std::fmin(1.0, t / 1.0));
        const double rushEnv = std::fmin(1.0, t / 0.02) * std::exp(-t / 0.5);
        const float fire = 2.2f * rush.Step(n, static_cast<float>(sweep), 1.1f) * static_cast<float>(rushEnv);
        const float pops = t > 0.08 ? 0.15f * crackles.Step(t, 30.0f, static_cast<float>(std::exp(-(t - 0.08) / 0.45)),
                                                            1500.0f, 4000.0f)
                                    : 0.0f;
        b[i] = crack + boom + fire + pops;
    }
    Finish(&b, 0.9f, 0.05f);
    return b;
}

// Tsukumo's cast: a whisper swelling (a narrow band of noise rising 900 Hz -> 3 kHz), glass partials
// coming in over it (C6: 1, 2.76 and 5.40 times), and the hum's two tones beginning.
inline std::vector<float> TsukumoSummon() {
    std::vector<float> b(static_cast<size_t>(Samples(kTsukumoSummonS)));
    Noise noise;
    noise.s = 0x5011Du;
    BandPass whisper;
    constexpr double kGlass = 1046.5;
    const double ratio[3] = {1.0, 2.76, 5.40};
    const double amp[3] = {1.0, 0.45, 0.2};
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        const double sweep = 900.0 * std::pow(3000.0 / 900.0, std::fmin(1.0, t / 1.0));
        const double rise = t < 0.8 ? (t / 0.8) * (t / 0.8) : std::exp(-(t - 0.8) / 0.15);
        const float air = 2.2f * whisper.Step(noise.Next(), static_cast<float>(sweep), 0.6f) * static_cast<float>(rise);
        double glass = 0.0;
        if (t >= 0.45) {
            const double u = t - 0.45;
            for (int k = 0; k < 3; ++k) {
                glass += amp[k] * std::fmin(1.0, u / 0.15) * std::exp(-u / (0.35 / (1.0 + k))) *
                         std::sin(kTwoPi * kGlass * ratio[k] * u);
            }
        }
        const double hum = (0.5 * std::sin(kTwoPi * 220.0 * t) + 0.5 * std::sin(kTwoPi * 221.0 * t)) * rise;
        b[i] = air + static_cast<float>(0.25 * glass + 0.3 * hum);
    }
    Finish(&b, 0.7f, 0.06f);
    return b;
}

// The spirit kunai's whispering hum: 220 and 221 Hz beating once a second, their octave and a fifth
// above it, and a breath of whisper (a band of noise at 2.4 kHz swelling at 0.5 Hz). Every tone makes
// whole cycles in kTsukumoHumS; the whisper's seam is crossfaded: a seamless loop.
inline constexpr double kHumHz[4] = {220.0, 221.0, 440.0, 660.5};
inline double HumToneAt(double t) {
    const double tone = 0.5 * std::sin(kTwoPi * kHumHz[0] * t) + 0.5 * std::sin(kTwoPi * kHumHz[1] * t) +
                        0.15 * std::sin(kTwoPi * kHumHz[2] * t) + 0.06 * std::sin(kTwoPi * kHumHz[3] * t);
    return tone * (1.0 + 0.1 * std::sin(kTwoPi * 0.25 * t));
}

inline std::vector<float> TsukumoHum() {
    const size_t len = static_cast<size_t>(Samples(kTsukumoHumS));
    const size_t fade = static_cast<size_t>(Samples(0.2f));
    std::vector<float> air(len), tail(fade);
    Noise noise;
    noise.s = 0x40Bu;
    BandPass whisper;
    for (size_t i = 0; i < len + fade; ++i) {
        const double t = static_cast<double>(i) / kRate;
        const double swell = 0.55 + 0.45 * std::sin(kTwoPi * 0.5 * t);
        const float v = 1.6f * whisper.Step(noise.Next(), 2400.0f, 0.5f) * static_cast<float>(swell);
        if (i < len) air[i] = v;
        else tail[i - len] = v;
    }
    Seam(&air, tail);
    std::vector<float> b(len);
    for (size_t i = 0; i < len; ++i) b[i] = static_cast<float>(HumToneAt(static_cast<double>(i) / kRate) * 0.6) + 0.35f * air[i];
    Normalize(&b, 0.5f);
    return b;
}

// A spirit kunai sent: a metallic ping (an FM bell: 1760 Hz, its modulator 1.4 times it, the
// brightness dying in 80 ms) and a short whisper rising 1 -> 4 kHz.
inline constexpr double kPingHz = 1760.0;
inline std::vector<float> TsukumoLaunch() {
    std::vector<float> b(static_cast<size_t>(Samples(kTsukumoLaunchS)));
    Noise noise;
    noise.s = 0x1A0C4u;
    BandPass whisper;
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        const double index = 3.0 * std::exp(-t / 0.08);
        const double bell = std::sin(kTwoPi * kPingHz * t + index * std::sin(kTwoPi * 1.4 * kPingHz * t)) *
                            std::fmin(1.0, t / 0.001) * std::exp(-t / 0.12);
        const double sweep = 1000.0 * std::pow(4.0, std::fmin(1.0, t / 0.15));
        const double airEnv = std::fmin(1.0, t / 0.02) * std::exp(-t / 0.06);
        const float air = 1.8f * whisper.Step(noise.Next(), static_cast<float>(sweep), 0.8f) * static_cast<float>(airEnv);
        b[i] = static_cast<float>(0.8 * bell) + air;
    }
    Finish(&b, 0.6f, 0.03f);
    return b;
}

// A spirit kunai's hit: glass struck (2350 Hz and 2.32, 4.25, 6.63 times it, each with a twin a few
// Hz off, dying fast), a bright click and a short shatter of high noise.
inline constexpr double kGlassHz = 2350.0;
inline std::vector<float> TsukumoHit() {
    std::vector<float> b(static_cast<size_t>(Samples(kTsukumoHitS)));
    Noise noise;
    noise.s = 0x6A55u;
    HighPass click, shatter;
    const double ratio[4] = {1.0, 2.32, 4.25, 6.63};
    const double amp[4] = {1.0, 0.6, 0.4, 0.25};
    const double decay[4] = {0.12, 0.08, 0.05, 0.03};
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        const double attack = std::fmin(1.0, t / 0.0005);
        double glass = 0.0;
        for (int k = 0; k < 4; ++k) {
            const double hz = kGlassHz * ratio[k];
            if (hz * 2.0 >= kRate * 0.9) continue;
            glass += amp[k] * std::exp(-t / decay[k]) *
                     (std::sin(kTwoPi * hz * t) + 0.4 * std::sin(kTwoPi * (hz + 3.1 + 1.7 * k) * t + 0.9)) / 1.4;
        }
        const float n = noise.Next();
        const float tick = click.Step(n, 4000.0f) * static_cast<float>(std::exp(-t / 0.004));
        const float shards = shatter.Step(n, 6000.0f) * static_cast<float>(0.3 * std::exp(-t / 0.05));
        b[i] = static_cast<float>(attack * (0.7 * glass + tick + shards));
    }
    Finish(&b, 0.65f, 0.03f);
    return b;
}

// Each sound's length (s), and whether it is a loop (its end runs on into its start).
inline float LengthS(Sound s) {
    switch (s) {
        case Sound::Tick1:
        case Sound::Tick2:
        case Sound::Tick3: return kTickS;
        case Sound::Cast: return kCastS;
        case Sound::Fizzle: return kFizzleS;
        case Sound::Drone: return kDroneS;
        case Sound::OnibiRoar: return kOnibiRoarS;
        case Sound::OnibiCrackle: return kOnibiCrackleS;
        case Sound::OnibiWhoosh: return kOnibiWhooshS;
        case Sound::OnibiBurst: return kOnibiBurstS;
        case Sound::TsukumoSummon: return kTsukumoSummonS;
        case Sound::TsukumoHum: return kTsukumoHumS;
        case Sound::TsukumoLaunch: return kTsukumoLaunchS;
        case Sound::TsukumoHit: return kTsukumoHitS;
        default: return 0.0f;
    }
}
inline bool IsLoop(Sound s) { return s == Sound::Drone || s == Sound::OnibiCrackle || s == Sound::TsukumoHum; }

inline std::vector<float> Render(Sound s) {
    switch (s) {
        case Sound::Tick1: return Tick(1);
        case Sound::Tick2: return Tick(2);
        case Sound::Tick3: return Tick(3);
        case Sound::Cast: return Cast();
        case Sound::Fizzle: return Fizzle();
        case Sound::Drone: return Drone();
        case Sound::OnibiRoar: return OnibiRoar();
        case Sound::OnibiCrackle: return OnibiCrackle();
        case Sound::OnibiWhoosh: return OnibiWhoosh();
        case Sound::OnibiBurst: return OnibiBurst();
        case Sound::TsukumoSummon: return TsukumoSummon();
        case Sound::TsukumoHum: return TsukumoHum();
        case Sound::TsukumoLaunch: return TsukumoLaunch();
        case Sound::TsukumoHit: return TsukumoHit();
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
