#pragma once

// The Iai Flash's own sounds (the owner, 2026-12-18: "Iai flash needs some audio and visual
// feedback to show it's different"), synthesized as the jutsu's are (JutsuSynth.h's tools): no
// recorded audio, nothing of another game or mod. Two sounds, each its own, unlike any katana
// sound of the game's:
//   the draw  as the blade leaves the scabbard: a short bright scrape (noise swept up 3 -> 8 kHz in
//             40 ms), then the steel's ring: four inharmonic partials of a thin blade (1.48 kHz up
//             to 8.3 kHz), each a pair a few Hz apart so it shimmers, ringing out over about 0.8 s,
//             and a high glint on top
//   the cut   at the hit (2026-12-18 second round, the owner: "a synthesized close lightning sound,
//             like an electromagnetic zap hitting mixed with unsheathing sound"): a close ZAP, a
//             broadband snap (white noise and a click, most of it in 4 ms), then the arc's buzz (a
//             110 Hz sawtooth and its band of noise, flickering: its level jumps every 5 to 14 ms)
//             with sparse crackles, and a sizzle (high-passed noise, fluttering) dying over 0.6 s;
//             under it the deep thump (a sine falling 95 -> 42 Hz) and, mixed in, the steel's
//             "shing" (the draw's ring, higher: 2.35 kHz and up)
// Played by JutsuSound.cpp (PostIai), at iai.txt's `sound_volume`, panned to the drawing hand.
// Pure: tests/iai_fx_selftest.cpp (`--write-wavs <dir>`: iai_draw.wav, iai_cut.wav).

#include <cmath>
#include <cstdint>
#include <vector>

#include "game/JutsuSynth.h"

namespace tsv::iaisynth {

enum class Sound : int { Draw, Cut, Count };
inline constexpr int kSounds = static_cast<int>(Sound::Count);

inline const char* Name(Sound s) { return s == Sound::Draw ? "the draw's ring" : s == Sound::Cut ? "the cut's zap" : "?"; }

inline constexpr float kDrawS = 0.95f;
inline constexpr float kCutS = 0.95f;
inline constexpr float kDrawPeak = 0.85f;
inline constexpr float kCutPeak = 0.88f;

inline float LengthS(Sound s) { return s == Sound::Draw ? kDrawS : kCutS; }

// The blade's ring: partials at `hz` times kRingRatio, each a pair `kRingBeat` apart.
inline constexpr double kRingRatio[4] = {1.0, 2.32, 3.86, 5.61};
inline constexpr double kRingAmp[4] = {1.0, 0.55, 0.32, 0.18};
inline constexpr double kRingBeat[4] = {2.3, 3.1, 4.4, 5.9};
inline double Ring(double u, double hz, const double decay[4]) {
    if (u < 0.0) return 0.0;
    double sum = 0.0;
    for (int k = 0; k < 4; ++k) {
        const double f = hz * kRingRatio[k];
        sum += kRingAmp[k] * std::exp(-u / decay[k]) * 0.5 *
               (std::sin(jutsusynth::kTwoPi * f * u) + std::sin(jutsusynth::kTwoPi * (f + kRingBeat[k]) * u));
    }
    return std::fmin(1.0, u / 0.002) * sum;
}

inline constexpr double kDrawHz = 1480.0;
inline constexpr double kCutHz = 2350.0;

inline std::vector<float> DrawRing() {
    using jutsusynth::kRate;
    using jutsusynth::kTwoPi;
    std::vector<float> b(static_cast<size_t>(jutsusynth::Samples(kDrawS)));
    jutsusynth::Noise noise;
    noise.s = 0x1A1D4A3u;
    jutsusynth::BandPass scrape;
    const double decay[4] = {0.42, 0.26, 0.15, 0.08};
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        // The scrape: up 3 -> 8 kHz over 40 ms, in at once and out by about 60 ms.
        const double sweep = 3000.0 * std::pow(8000.0 / 3000.0, std::fmin(1.0, t / 0.04));
        const double scrapeEnv = std::fmin(1.0, t / 0.002) * std::exp(-t / 0.022);
        const double s = 2.2 * scrape.Step(noise.Next(), static_cast<float>(sweep), 0.5f) * scrapeEnv;
        // The ring, from 18 ms (the blade clear of the mouth), and a glint on top.
        const double u = t - 0.018;
        const double ring = 0.55 * Ring(u, kDrawHz, decay);
        const double glint = u > 0.0 ? 0.18 * std::sin(kTwoPi * 6200.0 * u) * std::exp(-u / 0.05) : 0.0;
        b[i] = static_cast<float>(s + ring + glint);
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
    jutsusynth::BandPass buzzBand, crackBand;
    jutsusynth::HighPass sizzle;
    jutsusynth::LowPass thudLow;
    const double decay[4] = {0.30, 0.18, 0.10, 0.06};
    double phase = 0.0, sawPhase = 0.0, crackAt = -1.0;
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        const float n = noise.Next();
        // The snap: everything at once, gone in a few ms, and a click.
        const double snap = (t < kZapS ? 3.2 * n * std::exp(-t / 0.0015) : 0.0) + (i < 24 ? 0.9 * (i % 2 ? -1.0 : 1.0) : 0.0);
        // The arc's buzz: a sawtooth and its band of noise, flickering, from 3 ms.
        double buzz = 0.0;
        if (t >= 0.003) {
            const double u = t - 0.003;
            sawPhase += kZapHz / kRate;
            sawPhase -= std::floor(sawPhase);
            const double saw = 2.0 * sawPhase - 1.0;
            const double env = std::fmin(1.0, u / 0.002) * std::exp(-u / 0.14);
            buzz = env * flicker.At(u) * (0.55 * saw + 1.6 * buzzBand.Step(n, 1900.0f, 0.6f));
        }
        // Crackles: short band-passed pops, about 60 a second, thinning out.
        if (t > 0.01 && t < 0.5 && crackAt < t) {
            const double r = 0.5 + 0.5 * crackNoise.Next();
            if (r < 60.0 / kRate * std::exp(-t / 0.25)) crackAt = t + 0.003;
        }
        const double crack = crackAt >= t ? 2.0 * crackBand.Step(n, 3200.0f, 0.4f) : 0.0;
        // The sizzle: high-passed noise, fluttering, from 20 ms over 0.6 s.
        double hiss = 0.0;
        if (t >= 0.02) {
            const double u = t - 0.02;
            hiss = 0.55 * sizzle.Step(n, 5000.0f) * std::exp(-u / 0.22) * (0.7 + 0.3 * std::sin(kTwoPi * 37.0 * u));
        }
        // The thump at 10 ms: deep, short.
        double thump = 0.0;
        if (t >= 0.01) {
            const double u = t - 0.01;
            phase += kTwoPi * (42.0 + 53.0 * std::exp(-u / 0.035)) / kRate;
            thump = 0.85 * std::sin(phase) * std::fmin(1.0, u / 0.002) * std::exp(-u / 0.12) +
                    1.8 * thudLow.Step(thudNoise.Next(), 260.0f) * std::exp(-u / 0.015);
        }
        // The steel's shing, mixed in from 25 ms.
        const double shing = 0.35 * Ring(t - 0.025, kCutHz, decay);
        b[i] = static_cast<float>(snap + buzz + crack + hiss + thump + shing);
    }
    jutsusynth::Finish(&b, kCutPeak, 0.12f);
    return b;
}

inline std::vector<float> Render(Sound s) { return s == Sound::Draw ? DrawRing() : CutShing(); }

}  // namespace tsv::iaisynth
