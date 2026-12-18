#pragma once

// The Iai Flash's own sounds (the owner, 2026-12-18: "Iai flash needs some audio and visual
// feedback to show it's different"), synthesized as the jutsu's are (JutsuSynth.h's tools): no
// recorded audio, nothing of another game or mod. Second voice (the owner, 2026-12-18 bout 389:
// "Iai Flash needs a smoother sound not a ting noise"): no metal ring or glint any more, only
// air and weight:
//   the draw  a soft breath of air as the blade leaves: band-passed noise rising 1.2 -> 6 kHz
//             with a rounded swell, and the "ching" (third voice, bout 392: "a high pitched
//             `ching` ... it's close just low pitched"): three high voices (3.4, 4.1, 5.3 kHz),
//             each a shimmering pair, faded in over 6 ms (no click), ringing out over 0.4 s
//   the cut   the zap, rounded off: a soft snap (low-passed noise, no click), the arc's 110 Hz
//             hum (sine and a little 2nd and 3rd harmonic, gently flickering) through a 1.2 kHz
//             band, few soft crackles, a sizzle kept between 2.5 and 6 kHz and quieter; under it
//             the deep thump (95 -> 40 Hz), a breathy swish falling 3 kHz -> 1.2 kHz and the ching over it
// Played by JutsuSound.cpp (PostIai), at iai.txt's `sound_volume`, panned to the drawing hand.
// Pure: tests/iai_fx_selftest.cpp (`--write-wavs <dir>`: iai_draw.wav, iai_cut.wav).

#include <cmath>
#include <cstdint>
#include <vector>

#include "game/JutsuSynth.h"

namespace tsv::iaisynth {

enum class Sound : int { Draw, Cut, Count };
inline constexpr int kSounds = static_cast<int>(Sound::Count);

inline const char* Name(Sound s) { return s == Sound::Draw ? "the draw's breath" : s == Sound::Cut ? "the cut's zap" : "?"; }

inline constexpr float kDrawS = 0.95f;
inline constexpr float kCutS = 0.95f;
inline constexpr float kDrawPeak = 0.85f;
inline constexpr float kCutPeak = 0.88f;

inline float LengthS(Sound s) { return s == Sound::Draw ? kDrawS : kCutS; }

inline constexpr double kDrawHz = 3400.0;  // the ching's lowest voice (third voice, 2026-12-18)
inline constexpr double kCutHz = 2000.0;   // the cut's swish, about its middle

// The "ching" (the owner, bout 392: "a high pitched `ching` noise it's close just low pitched"):
// three high voices (3.4, 4.1, 5.3 kHz), each a pair a few Hz apart so it shimmers, faded in
// over 6 ms (no click: not the old steel ring's "ting"), ringing out over about 0.4 s, the higher
// ones sooner. `u` s since it began.
inline double Ching(double u) {
    if (u < 0.0) return 0.0;
    static constexpr double kHz[3] = {3400.0, 4100.0, 5300.0};
    static constexpr double kAmp[3] = {1.0, 0.6, 0.35};
    static constexpr double kDecay[3] = {0.40, 0.28, 0.18};
    static constexpr double kBeat[3] = {3.0, 4.5, 6.0};
    const double in = std::sin(1.5707963 * std::fmin(1.0, u / 0.006));
    double sum = 0.0;
    for (int k = 0; k < 3; ++k) {
        sum += kAmp[k] * std::exp(-u / kDecay[k]) * 0.5 *
               (std::sin(jutsusynth::kTwoPi * kHz[k] * u) + std::sin(jutsusynth::kTwoPi * (kHz[k] + kBeat[k]) * u));
    }
    return in * sum;
}

inline std::vector<float> DrawRing() {
    using jutsusynth::kRate;
    using jutsusynth::kTwoPi;
    std::vector<float> b(static_cast<size_t>(jutsusynth::Samples(kDrawS)));
    jutsusynth::Noise noise;
    noise.s = 0x1A1D4A3u;
    jutsusynth::BandPass air, air2;
    jutsusynth::LowPass soften;
    double phase = 0.0;
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        // The breath of air: noise through two band-passes rising 1.2 -> 6 kHz over 0.25 s.
        const double rise = std::fmin(1.0, t / 0.25);
        const double hz = 1200.0 * std::pow(6000.0 / 1200.0, rise * (2.0 - rise));
        const double swell = std::sin(1.5707963 * std::fmin(1.0, t / 0.035)) * std::exp(-std::fmax(0.0, t - 0.035) / 0.35);
        const float n = noise.Next();
        const double breath = swell * (1.3 * air.Step(n, static_cast<float>(hz), 0.9f) +
                                       0.6 * air2.Step(n, static_cast<float>(hz * 1.6), 1.1f));
        // The ching as the blade clears (from 20 ms), and a faint low body under the breath.
        phase += kTwoPi * 180.0 / kRate;
        const double body = 0.12 * std::sin(phase) * std::exp(-t / 0.2) * std::fmin(1.0, t / 0.03);
        const double ching = 0.55 * Ching(t - 0.02);
        b[i] = soften.Step(static_cast<float>(0.8 * breath + ching + body), 12000.0f);
    }
    jutsusynth::Finish(&b, kDrawPeak, 0.12f);
    return b;
}

// The zap's buzz flicker: a new level (0.15 .. 1) every 5 to 14 ms, from the seed.
struct Flicker {
    jutsusynth::Noise pick;
    double nextAt = 0.0, level = 1.0;
    double At(double t) {
        if (t >= nextAt) {
            level = 0.15 + 0.85 * (0.5 + 0.5 * pick.Next());
            nextAt = t + 0.005 + 0.009 * (0.5 + 0.5 * pick.Next());
        }
        return level;
    }
};

inline constexpr double kZapHz = 110.0;   // the arc's buzz
inline constexpr double kZapS = 0.012;    // the snap's whole (most of it in 4 ms)

inline std::vector<float> CutShing() {
    using jutsusynth::kRate;
    using jutsusynth::kTwoPi;
    std::vector<float> b(static_cast<size_t>(jutsusynth::Samples(kCutS)));
    jutsusynth::Noise noise, thudNoise, crackNoise;
    noise.s = 0x1A1C0DEu;
    thudNoise.s = 0x7D0D5u;
    crackNoise.s = 0x2A9C3u;
    Flicker flicker;
    flicker.pick.s = 0x5EEDu;
    jutsusynth::BandPass humBand, crackBand, sizzleBand, swishBand;
    jutsusynth::LowPass snapLow, thudLow, soften;
    double phase = 0.0, humPhase = 0.0, crackAt = -1.0, level = 1.0;
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        const float n = noise.Next();
        // The snap: low-passed noise, in over 1 ms, gone in about 10 ms: weight, no click.
        const double snap = 2.6 * snapLow.Step(n, 2500.0f) * std::fmin(1.0, t / 0.001) * std::exp(-t / 0.004);
        // The arc's hum: 110 Hz, rounded (a sine, a little 2nd and 3rd), its flicker eased.
        double hum = 0.0;
        if (t >= 0.003) {
            const double u = t - 0.003;
            humPhase += kTwoPi * kZapHz / kRate;
            level += (flicker.At(u) - level) * 0.004;  // the flicker's jumps smoothed
            const double env = std::sin(1.5707963 * std::fmin(1.0, u / 0.006)) * std::exp(-u / 0.16);
            const double tone = std::sin(humPhase) + 0.35 * std::sin(2.0 * humPhase) + 0.12 * std::sin(3.0 * humPhase);
            hum = env * (0.35 + 0.65 * level) * (0.55 * tone + 0.9 * humBand.Step(n, 1200.0f, 0.8f));
        }
        // A few soft crackles, about 20 a second, thinning out.
        if (t > 0.01 && t < 0.4 && crackAt < t) {
            const double r = 0.5 + 0.5 * crackNoise.Next();
            if (r < 20.0 / kRate * std::exp(-t / 0.2)) crackAt = t + 0.004;
        }
        const double crack = crackAt >= t ? 0.8 * crackBand.Step(n, 2400.0f, 0.7f) : 0.0;
        // The sizzle: a band between 2.5 and 6 kHz, quiet, from 20 ms over about 0.5 s.
        double hiss = 0.0;
        if (t >= 0.02) {
            const double u = t - 0.02;
            hiss = 0.3 * sizzleBand.Step(n, 3900.0f, 1.2f) * std::exp(-u / 0.18) * (0.8 + 0.2 * std::sin(kTwoPi * 23.0 * u));
        }
        // The thump at 8 ms: deep, round.
        double thump = 0.0;
        if (t >= 0.008) {
            const double u = t - 0.008;
            phase += kTwoPi * (40.0 + 55.0 * std::exp(-u / 0.04)) / kRate;
            thump = 0.95 * std::sin(phase) * std::sin(1.5707963 * std::fmin(1.0, u / 0.004)) * std::exp(-u / 0.14) +
                    1.2 * thudLow.Step(thudNoise.Next(), 220.0f) * std::exp(-u / 0.02);
        }
        // The swish: a breath through a band falling 1.6 kHz -> 600 Hz, from 15 ms.
        double swish = 0.0;
        if (t >= 0.015) {
            const double u = t - 0.015;
            const double hz = 1200.0 + 1800.0 * std::exp(-u / 0.12);  // 3 kHz -> 1.2 kHz
            const double env = std::sin(1.5707963 * std::fmin(1.0, u / 0.03)) * std::exp(-u / 0.22);
            swish = 1.1 * env * swishBand.Step(n, static_cast<float>(hz), 0.9f);
        }
        const double ching = 0.4 * Ching(t - 0.012);  // the steel's high voice over the zap
        b[i] = soften.Step(static_cast<float>(snap + hum + crack + hiss + thump + swish + ching), 12000.0f);
    }
    jutsusynth::Finish(&b, kCutPeak, 0.12f);
    return b;
}

inline std::vector<float> Render(Sound s) { return s == Sound::Draw ? DrawRing() : CutShing(); }

}  // namespace tsv::iaisynth
