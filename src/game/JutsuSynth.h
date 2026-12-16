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
//   Crackle   Ikazuchi's build-up while the hand aims: sparse electric clicks that come faster and
//             faster over a rising buzz and hiss (1.6 s)
//   Crack     Ikazuchi's strike: a sharp white-noise crack (a 0.5 ms attack, most of it in 20 ms)
//             with a bright snap and a low punch under it
//   Thunder   after the crack: brown noise through a low pass (120 Hz), a first swell and three
//             rolls, dying over about 3 s (owner, 2026-12-16: "Jutsus should always get sounds")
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

enum class Sound : int { Tick1, Tick2, Tick3, Cast, Fizzle, Drone, Crackle, Crack, Thunder, Count };
inline constexpr int kSounds = static_cast<int>(Sound::Count);

inline const char* Name(Sound s) {
    switch (s) {
        case Sound::Tick1: return "tick1";
        case Sound::Tick2: return "tick2";
        case Sound::Tick3: return "tick3";
        case Sound::Cast: return "cast";
        case Sound::Fizzle: return "fizzle";
        case Sound::Drone: return "drone";
        case Sound::Crackle: return "ikazuchi_crackle";
        case Sound::Crack: return "ikazuchi_crack";
        case Sound::Thunder: return "ikazuchi_thunder";
        default: return "?";
    }
}

// Lengths (s).
inline constexpr float kTickS = 0.9f;
inline constexpr float kCastS = 1.0f;
inline constexpr float kFizzleS = 0.1f;
inline constexpr float kDroneS = 4.0f;  // every partial whole cycles in it: the loop is seamless
inline constexpr float kCrackleS = 1.6f;
inline constexpr float kCrackS = 0.5f;
inline constexpr float kThunderS = 3.5f;

// Each sound's length (s).
inline float LengthS(Sound s) {
    switch (s) {
        case Sound::Tick1:
        case Sound::Tick2:
        case Sound::Tick3: return kTickS;
        case Sound::Cast: return kCastS;
        case Sound::Fizzle: return kFizzleS;
        case Sound::Drone: return kDroneS;
        case Sound::Crackle: return kCrackleS;
        case Sound::Crack: return kCrackS;
        case Sound::Thunder: return kThunderS;
        default: return 0.0f;
    }
}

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

// --- Ikazuchi (game/Ikazuchi.h) ------------------------------------------------------------------

// The clicks' rate (a second) at `u` (0 the start .. 1 the end of the build-up): from kCrackleFirst
// to kCrackleLast, faster and faster.
inline constexpr double kCrackleFirst = 12.0, kCrackleLast = 140.0;
inline double CrackleRate(double u) {
    u = u < 0.0 ? 0.0 : u > 1.0 ? 1.0 : u;
    return kCrackleFirst + (kCrackleLast - kCrackleFirst) * u * u;
}
// The buzz under it glides up an octave (kBuzzFrom to 2 x).
inline constexpr double kBuzzFrom = 70.0;

// The build-up: each click a 1 to 3 ms burst of noise through a high band (4.5 kHz), at a rising
// rate; under them a buzz (a square-ish wave's first odd partials, gliding up an octave, low-passed)
// and a hiss (band-passed noise at 7 kHz), both rising. The last 0.12 s fade out.
inline std::vector<float> Crackle() {
    std::vector<float> b(static_cast<size_t>(Samples(kCrackleS)));
    Noise noise;
    noise.s = 0x1CA2C41u;
    Noise pick;
    pick.s = 0x5EED5u;
    BandPass clickBand, hissBand;
    LowPass buzzLow;
    double phase = 0.0;
    float click = 0.0f;       // the click's envelope now
    float clickDecay = 0.0f;  // a sample's multiplier
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        const double u = t / kCrackleS;
        const double swell = std::fmin(1.0, t / 0.04) * (0.25 + 0.75 * u * u);
        // A new click: its chance this sample is the rate's share of a second.
        const float r = 0.5f * (pick.Next() + 1.0f);
        if (r < static_cast<float>(CrackleRate(u) / kRate)) {
            click = 0.35f + 0.65f * 0.5f * (pick.Next() + 1.0f);
            const float ms = 1.0f + 2.0f * 0.5f * (pick.Next() + 1.0f);
            clickDecay = static_cast<float>(std::exp(-1.0 / (ms * 0.001 * kRate / 3.0)));
        }
        const float n = noise.Next();
        const float clicks = 4.0f * clickBand.Step(n, 4500.0f, 0.9f) * click;
        click *= clickDecay;
        // The buzz: 1st, 3rd and 5th partials of a square, gliding up.
        const double hz = kBuzzFrom * std::pow(2.0, u);
        phase += kTwoPi * hz / kRate;
        const double square = std::sin(phase) + std::sin(3.0 * phase) / 3.0 + std::sin(5.0 * phase) / 5.0;
        const float buzz = buzzLow.Step(static_cast<float>(square), 900.0f) * 0.25f *
                           static_cast<float>(0.6 + 0.4 * std::sin(kTwoPi * 9.0 * t));
        const float hiss = 0.8f * hissBand.Step(n, 7000.0f, 1.4f);
        b[i] = static_cast<float>(swell) * (clicks + buzz + static_cast<float>(0.5 + 0.5 * u) * hiss);
    }
    Finish(&b, 0.55f, 0.12f);
    return b;
}

// The strike: a crack of white noise (a 0.5 ms attack; most of it gone in 20 ms, a faint tail of
// 60 ms), a bright snap (noise band-passed at 2.5 kHz) and a low punch (a 90 Hz sine falling to 55 Hz).
inline std::vector<float> Crack() {
    std::vector<float> b(static_cast<size_t>(Samples(kCrackS)));
    Noise noise;
    noise.s = 0xC2AC4u;
    BandPass snap;
    double phase = 0.0;
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        const double attack = std::fmin(1.0, t / 0.0005);
        const float n = noise.Next();
        const double burst = std::exp(-t / 0.006) + 0.12 * std::exp(-t / 0.06);
        const float bright = 2.5f * snap.Step(n, 2500.0f, 1.0f) * static_cast<float>(std::exp(-t / 0.025));
        const double hz = 55.0 + 35.0 * std::exp(-t / 0.05);
        phase += kTwoPi * hz / kRate;
        const double punch = 0.7 * std::sin(phase) * std::exp(-t / 0.04);
        b[i] = static_cast<float>(attack * (n * burst + punch)) + static_cast<float>(attack) * bright;
    }
    Finish(&b, 0.85f, 0.05f);
    return b;
}

// The rolls after the first swell: when (s), how big, how long they take to die (s).
inline constexpr double kRollAt[3] = {0.75, 1.35, 2.1};
inline constexpr double kRollSize[3] = {0.75, 0.55, 0.35};
inline constexpr double kRollDie[3] = {0.35, 0.45, 0.55};

// A swell: up over `rise` s from `at`, then dying with `die` (0 before `at`).
inline double Swell(double t, double at, double rise, double die) {
    if (t < at) return 0.0;
    const double u = t - at;
    return u < rise ? (u / rise) * (u / rise) : std::exp(-(u - rise) / die);
}

// The thunder: brown noise (white noise summed with a slow leak) through two low passes at 120 Hz,
// a first swell (up by 0.2 s, dying over about 0.6 s) and three rolls; some low-passed noise at
// 400 Hz in the first swell for its rasp. The last 0.4 s fade out.
inline std::vector<float> Thunder() {
    std::vector<float> b(static_cast<size_t>(Samples(kThunderS)));
    Noise noise;
    noise.s = 0x7B0DDu;
    LowPass low1, low2, rasp;
    float brown = 0.0f;
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        const float n = noise.Next();
        brown = 0.997f * brown + 0.05f * n;
        const float deep = low2.Step(low1.Step(brown, 120.0f), 120.0f);
        double env = Swell(t, 0.0, 0.2, 0.6);
        for (int k = 0; k < 3; ++k) env += kRollSize[k] * Swell(t, kRollAt[k], 0.15, kRollDie[k]);
        const float grit = rasp.Step(n, 400.0f) * static_cast<float>(0.25 * Swell(t, 0.0, 0.1, 0.35));
        b[i] = static_cast<float>(env) * (18.0f * deep) + grit;
    }
    Finish(&b, 0.8f, 0.4f);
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
        case Sound::Crackle: return Crackle();
        case Sound::Crack: return Crack();
        case Sound::Thunder: return Thunder();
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
