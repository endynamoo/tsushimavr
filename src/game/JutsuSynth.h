#pragma once

// The jutsu's sounds, synthesized (the owner, 2026-12-16: "Synthesize a jutsu noise so there is
// audio feedback for the player"). No recorded audio and nothing of another game or mod: each sound
// is made at start from sines, noise, filters and envelopes into a buffer (game/JutsuSound.cpp plays
// them through XAudio2 inside the game's process, so the game-only recording has them).
//   Tick1..3  a sign of the chain made: an air slice, the swish a fast hand makes (the owner,
//             2026-12-16 11:45: "they should just sound like AIR SLICES"; a woodblock, then a chime)
//   Cast      the release: a breath's whoosh, a low taiko thump and a shimmering bell tail (1 s)
//   Fizzle    a broken or wrong chain: a dull, muted click
//   Drone     Kanashibari's realm: a sub-bass hum beating slowly (a 4 s loop, seamless)
// Each school's cast (2026-12-16, the owner: "Jutsus should always get sounds so it's more
// immersive"; docs/JUTSU-TREE.md 2.3, the arts' sound lines), each about a second:
//   CastCombat    Urami's grudge: a low growl (two detuned saws through a low pass) under a taiko
//                 thump, fading to a near-silent bed
//   CastElements  Onibi and Ikazuchi: a crack (a short burst of white noise), a crackle of fire
//                 (gated band-passed noise) and a rumble (low-passed brown noise)
//   CastSpirit    Gofu, Hitodama, Tsukumo, Ghost Host, Genjutsu: a breath in (band-passed noise
//                 sweeping up) under a rising glide, into a high temple bell's tail
//   CastStealth   Sumigakure and the stealth arts: an ink drop (a sine falling 900 -> 300 Hz in
//                 80 ms) and a slow exhale of filtered noise; quiet, no thump
// Each art names its cast sound in Jutsu.h's kSpellTable (`sound`); an art's own file may name
// another (JutsuArts.h Art::sound). Every spell has one (tests/jutsu_selftest.cpp).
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
    Tick1, Tick2, Tick3, Cast, Fizzle, Drone, Clap, Bamboo, CastCombat, CastElements, CastSpirit, CastStealth, Count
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
        case Sound::Clap: return "clap";
        case Sound::Bamboo: return "bamboo";
        case Sound::CastCombat: return "cast_combat";
        case Sound::CastElements: return "cast_elements";
        case Sound::CastSpirit: return "cast_spirit";
        case Sound::CastStealth: return "cast_stealth";
        default: return "?";
    }
}

// A sound a cast may play (a spell's cast sound): not the realm's loop, not the fizzle.
inline bool CastLike(Sound s) {
    return s != Sound::Drone && s != Sound::Fizzle && s != Sound::Count && static_cast<int>(s) >= 0 &&
           static_cast<int>(s) < static_cast<int>(Sound::Count);
}

// Lengths (s).
inline constexpr float kCastS = 1.0f;
inline constexpr float kFizzleS = 0.1f;
inline constexpr float kDroneS = 4.0f;  // every partial whole cycles in it: the loop is seamless
inline constexpr float kClapS = 0.45f;  // the seal's clap (owner 2026-12-16: "synthesize a jutsu clap noise")
inline constexpr float kSchoolCastS = 1.0f;

inline constexpr float kBambooS = 0.4f;  // a stalk cut through (Walkup.h: the stand cut in normal play)

// The air slices: each sign its own length, its own sweep's top and its own noise, so a chain of
// them sounds like quick hand motions, each a little higher and longer than the last.
inline float SliceS(int sign) {
    sign = sign < 1 ? 1 : sign > 3 ? 3 : sign;
    return 0.13f + 0.025f * static_cast<float>(sign - 1);  // 0.13, 0.155, 0.18 s
}
inline float SliceTopHz(int sign) {
    sign = sign < 1 ? 1 : sign > 3 ? 3 : sign;
    return 2600.0f + 600.0f * static_cast<float>(sign - 1);  // 2.6, 3.2, 3.8 kHz
}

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

// A sign made: an air slice. Noise through a band pass that sweeps up from 500 Hz to the slice's
// top and back as the hand passes (its loudest 40% of the way), with a softer, wider layer under
// it for the air's rush.
inline std::vector<float> Tick(int sign) {
    std::vector<float> b(static_cast<size_t>(Samples(SliceS(sign))));
    Noise noise;
    noise.s = 0xA1Bu * static_cast<uint32_t>(sign < 1 ? 1 : sign) + 0x9E37u;
    BandPass narrow, wide;
    const double length = SliceS(sign);
    const double top = SliceTopHz(sign);
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        const double x = t / length;  // 0 .. 1 along the slice
        const double peakAt = 0.4;
        // The sweep: up to the top at the peak, then down a little more slowly.
        const double rise = x < peakAt ? x / peakAt : 1.0 - (x - peakAt) / (1.0 - peakAt);
        const double hz = 500.0 * std::pow(top / 500.0, rise);
        // The swell: in and out, the out longer.
        const double env = x < peakAt ? std::pow(x / peakAt, 2.0) : std::pow(1.0 - (x - peakAt) / (1.0 - peakAt), 1.6);
        const float n = noise.Next();
        const float swish = narrow.Step(n, static_cast<float>(hz), 0.7f);
        const float rush = 0.35f * wide.Step(n, static_cast<float>(hz * 0.6), 1.6f);
        b[i] = static_cast<float>(env) * (swish + rush);
    }
    Finish(&b, 0.5f, 0.01f);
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

// The seal's clap, the palms meeting as the seal stance forms (owner 2026-12-16: "We need to
// synthesize a jutsu clap noise"; then "more like a clap and less like a snare drum"): no tonal
// body and no rattle tail (those made it a snare). A hand clap is the air trapped between cupped
// palms bursting out: three or four very short noise bursts a few ms apart, each through a
// resonant band around 1.1 kHz (the cupped hands' pocket) with a little air above it, gone within
// about 60 ms. No asset: made here, the same on every machine.
inline std::vector<float> Clap() {
    std::vector<float> b(static_cast<size_t>(Samples(kClapS)));
    Noise noise;
    noise.s = 0xC1A9u;
    BandPass pocket, air;
    const double bursts[4] = {0.0, 0.0045, 0.0105, 0.0175};
    const double weights[4] = {0.85, 1.0, 0.6, 0.35};
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        const float n = noise.Next();
        const float body = pocket.Step(n, 1100.0f, 0.55f);  // the palms' pocket: the clap's colour
        const float hiss = air.Step(n, 2600.0f, 1.2f);      // the air rushing out, a little above
        double env = 0.0;
        for (int k = 0; k < 4; ++k) {
            const double d = t - bursts[k];
            if (d >= 0.0) env += weights[k] * std::exp(-d / 0.0045);  // each burst ~5 ms
        }
        env += 0.12 * std::exp(-t / 0.018);  // the short smear after them
        const float attack = static_cast<float>(std::fmin(1.0, t / 0.0004));  // no click at the start
        b[i] = attack * static_cast<float>(env) * (body * 1.0f + hiss * 0.35f);
    }
    // A little reverb (the owner: "add a little bit of reverb to it"): three damped feedback
    // combs (a small wooden room's 23, 31 and 41 ms) and an all-pass to smear them, mixed in at
    // a quarter, so the clap rings briefly in the space around the onryō.
    const int dl[3] = {Samples(0.023f), Samples(0.031f), Samples(0.041f)};
    const float fb[3] = {0.52f, 0.48f, 0.44f};
    std::vector<float> comb[3];
    for (int c = 0; c < 3; ++c) comb[c].assign(static_cast<size_t>(dl[c]), 0.0f);
    float damp[3] = {0.0f, 0.0f, 0.0f};
    const int ap = Samples(0.0067f);
    std::vector<float> apBuf(static_cast<size_t>(ap), 0.0f);
    size_t pos[3] = {0, 0, 0}, apPos = 0;
    for (size_t i = 0; i < b.size(); ++i) {
        float wet = 0.0f;
        for (int c = 0; c < 3; ++c) {
            const float out = comb[c][pos[c]];
            damp[c] += 0.35f * (out - damp[c]);  // the walls soak up the highs
            comb[c][pos[c]] = b[i] + fb[c] * damp[c];
            pos[c] = (pos[c] + 1) % comb[c].size();
            wet += out;
        }
        wet /= 3.0f;
        const float delayed = apBuf[apPos];
        const float apOut = -0.5f * wet + delayed;
        apBuf[apPos] = wet + 0.5f * apOut;
        apPos = (apPos + 1) % apBuf.size();
        b[i] += 0.25f * apOut;
    }
    Finish(&b, 0.6f, 0.06f);
    return b;
}

// A bamboo stalk cut through: the edge's short hiss, a crack, and the hollow tube's knock (three
// damped tones, as a struck tube open at one end: odd partials) with the cut piece's second,
// higher knock a moment later. No asset: made here.
inline std::vector<float> Bamboo() {
    std::vector<float> b(static_cast<size_t>(Samples(kBambooS)));
    Noise noise;
    noise.s = 0xBA3B00u;
    BandPass hiss, crack;
    const auto knock = [](double t, double hz, double decay) {
        if (t < 0.0) return 0.0;
        return (std::sin(kTwoPi * hz * t) * std::exp(-t / decay) +
                0.45 * std::sin(kTwoPi * hz * 2.94 * t) * std::exp(-t / (decay * 0.5)) +
                0.2 * std::sin(kTwoPi * hz * 4.8 * t) * std::exp(-t / (decay * 0.3)));
    };
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        const float n = noise.Next();
        const double air = hiss.Step(n, 4200.0f, 1.0f) * std::exp(-t / 0.02);
        const double snap = crack.Step(n, 1900.0f, 0.9f) * (t >= 0.012 ? std::exp(-(t - 0.012) / 0.006) : 0.0);
        const double attack = std::fmin(1.0, t / 0.0008);
        b[i] = static_cast<float>(attack * (0.5 * air + 1.2 * snap + 0.8 * knock(t - 0.012, 430.0, 0.045) +
                                            0.35 * knock(t - 0.11, 610.0, 0.03)));
    }
    Finish(&b, 0.6f, 0.08f);
    return b;
}

// Urami's grudge: two saws at 80 and 80.6 Hz (a slow beat) through a low pass, swelling in
// 0.15 s, a taiko thump (a sine falling 110 -> 45 Hz) at 0.12 s, then the growl fading to a
// near-silent bed.
inline std::vector<float> CastCombat() {
    std::vector<float> b(static_cast<size_t>(Samples(kSchoolCastS)));
    LowPass growlLow, growlLow2;
    double phaseA = 0.0, phaseB = 0.0, thumpPhase = 0.0;
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        phaseA += 80.0 / kRate;
        phaseB += 80.6 / kRate;
        phaseA -= std::floor(phaseA);
        phaseB -= std::floor(phaseB);
        const float saws = static_cast<float>((2.0 * phaseA - 1.0) + (2.0 * phaseB - 1.0));
        const float growl = growlLow2.Step(growlLow.Step(saws, 320.0f), 320.0f);
        const double env = t < 0.15 ? t / 0.15 : 0.12 + 0.88 * std::exp(-(t - 0.15) / 0.18);
        float thump = 0.0f;
        if (t >= 0.12) {
            const double u = t - 0.12;
            thumpPhase += kTwoPi * (45.0 + 65.0 * std::exp(-u / 0.05)) / kRate;
            thump = static_cast<float>(std::sin(thumpPhase) * std::fmin(1.0, u / 0.003) * std::exp(-u / 0.2));
        }
        b[i] = static_cast<float>(1.6 * growl * env * std::exp(-t / 0.7)) + 0.8f * thump;
    }
    Finish(&b, 0.8f, 0.05f);
    return b;
}

// Onibi's and Ikazuchi's: a crack (white noise, 1 ms attack, gone in about 25 ms), a crackle of
// fire (noise band-passed round 3 kHz, gated at random 6 ms grains) and a rumble (brown noise
// through a 120 Hz low pass, a 0.45 s decay).
inline std::vector<float> CastElements() {
    std::vector<float> b(static_cast<size_t>(Samples(kSchoolCastS)));
    Noise crackNoise, crackleNoise, gateNoise, rumbleNoise;
    crackNoise.s = 0xC4AC4u;
    crackleNoise.s = 0xF14E5u;
    gateNoise.s = 0x6A7E5u;
    rumbleNoise.s = 0xB2093u;
    BandPass crackle;
    LowPass rumbleLow, brown;
    float gate = 0.0f;
    const int grain = Samples(0.006f);
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        const float crack = crackNoise.Next() * static_cast<float>(std::fmin(1.0, t / 0.001) * std::exp(-t / 0.008));
        if (i % static_cast<size_t>(grain) == 0) gate = gateNoise.Next() > 0.35f ? 1.0f : 0.0f;
        const float fire = crackle.Step(crackleNoise.Next(), 3000.0f, 0.6f) * gate *
                           static_cast<float>(std::fmin(1.0, t / 0.03) * std::exp(-t / 0.35));
        const float rumble = rumbleLow.Step(brown.Step(rumbleNoise.Next(), 40.0f), 120.0f) *
                             static_cast<float>(std::fmin(1.0, t / 0.02) * std::exp(-t / 0.45));
        b[i] = 1.2f * crack + 1.4f * fire + 60.0f * rumble;
    }
    Finish(&b, 0.85f, 0.05f);
    return b;
}

// A temple bell's partials (inharmonic, each a detuned pair that beats), for CastSpirit's tail.
// (The sign ticks' crystal chime had the same ones until the ticks became air slices, 2026-12-16.)
inline constexpr double kTempleBellRatio[4] = {1.0, 2.76, 5.40, 8.93};
inline constexpr double kTempleBellAmp[4] = {1.0, 0.45, 0.25, 0.12};
inline constexpr double kTempleBellDecay[4] = {0.3, 0.14, 0.07, 0.035};  // s: e^-1 (CastSpirit: twice as long)
inline constexpr double kTempleBellBeat[4] = {2.1, 3.3, 4.7, 6.1};       // Hz between each pair

// Gofu's, Hitodama's, Tsukumo's: a breath in (noise band-passed from 400 Hz up to 2 kHz over
// 0.3 s) under a glide from E4 up to E5 (330 -> 659 Hz), into a temple bell's tail at E5 (the
// partials above, slower) from 0.28 s.
inline std::vector<float> CastSpirit() {
    std::vector<float> b(static_cast<size_t>(Samples(kSchoolCastS)));
    Noise noise;
    noise.s = 0x5B1217u;
    BandPass breathBand;
    double glidePhase = 0.0;
    constexpr double kBellHz = 659.26;  // E5
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        const double sweep = 400.0 * std::pow(5.0, std::fmin(1.0, t / 0.3));
        const double breathEnv = t < 0.28 ? (t / 0.28) * (t / 0.28) : std::exp(-(t - 0.28) / 0.08);
        const float breath = 2.2f * breathBand.Step(noise.Next(), static_cast<float>(sweep), 1.0f) *
                             static_cast<float>(breathEnv);
        const double glideHz = 330.0 * std::pow(2.0, std::fmin(1.0, t / 0.28));
        glidePhase += kTwoPi * glideHz / kRate;
        const double glideEnv = t < 0.28 ? 0.5 * t / 0.28 : 0.5 * std::exp(-(t - 0.28) / 0.05);
        float bell = 0.0f;
        if (t >= 0.28) {
            const double u = t - 0.28;
            double sum = 0.0;
            for (int k = 0; k < 4; ++k) {
                const double hz = kBellHz * kTempleBellRatio[k];
                sum += kTempleBellAmp[k] * std::exp(-u / (2.0 * kTempleBellDecay[k])) *
                       0.5 * (std::sin(kTwoPi * hz * u) + std::sin(kTwoPi * (hz + kTempleBellBeat[k]) * u));
            }
            bell = static_cast<float>(std::fmin(1.0, u / 0.004) * sum);
        }
        b[i] = breath + static_cast<float>(glideEnv * std::sin(glidePhase)) + 0.9f * bell;
    }
    Finish(&b, 0.75f, 0.05f);
    return b;
}

// The stealth arts': an ink drop (a sine falling 900 -> 300 Hz in 80 ms) and a slow exhale
// (noise through a 1.5 kHz low pass, swelling to 0.3 s and fading by 1 s). Quiet: no thump.
inline std::vector<float> CastStealth() {
    std::vector<float> b(static_cast<size_t>(Samples(kSchoolCastS)));
    Noise noise;
    noise.s = 0x1A4D20u;
    LowPass breathLow, breathLow2;
    double dropPhase = 0.0;
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        const double dropHz = 300.0 + 600.0 * std::exp(-t / 0.03);
        dropPhase += kTwoPi * dropHz / kRate;
        const double dropEnv = std::fmin(1.0, t / 0.002) * std::exp(-t / 0.07);
        const double exhaleEnv = t < 0.3 ? t / 0.3 : std::exp(-(t - 0.3) / 0.22);
        const float exhale = breathLow2.Step(breathLow.Step(noise.Next(), 1500.0f), 1500.0f) *
                             static_cast<float>(exhaleEnv);
        b[i] = static_cast<float>(dropEnv * std::sin(dropPhase)) + 2.0f * exhale;
    }
    Finish(&b, 0.5f, 0.05f);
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
        case Sound::Clap: return Clap();
        case Sound::Bamboo: return Bamboo();
        case Sound::CastCombat: return CastCombat();
        case Sound::CastElements: return CastElements();
        case Sound::CastSpirit: return CastSpirit();
        case Sound::CastStealth: return CastStealth();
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
