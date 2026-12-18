#pragma once

// The Iai Flash's own sounds (the owner, 2026-12-18: "Iai flash needs some audio and visual
// feedback to show it's different"), synthesized as the jutsu's are (JutsuSynth.h's tools): no
// recorded audio, nothing of another game or mod. Two sounds, each its own, unlike any katana
// sound of the game's:
//   the draw  as the blade leaves the scabbard: a short bright scrape (noise swept up 3 -> 8 kHz in
//             40 ms), then the steel's ring: four inharmonic partials of a thin blade (1.48 kHz up
//             to 8.3 kHz), each a pair a few Hz apart so it shimmers, ringing out over about 0.8 s,
//             and a high glint on top
//   the cut   at the hit: a fast whoosh (noise swept down 7 kHz -> 900 Hz in 90 ms), a deep thump
//             under it (a sine falling 95 -> 42 Hz with a low thud), and a second, higher "shing"
//             ring (2.35 kHz and up) from 25 ms
// Played by JutsuSound.cpp (PostIai), at iai.txt's `sound_volume`, panned to the drawing hand.
// Pure: tests/iai_fx_selftest.cpp (`--write-wavs <dir>`: iai_draw.wav, iai_cut.wav).

#include <cmath>
#include <cstdint>
#include <vector>

#include "game/JutsuSynth.h"

namespace tsv::iaisynth {

enum class Sound : int { Draw, Cut, Count };
inline constexpr int kSounds = static_cast<int>(Sound::Count);

inline const char* Name(Sound s) { return s == Sound::Draw ? "the draw's ring" : s == Sound::Cut ? "the cut's shing" : "?"; }

inline constexpr float kDrawS = 0.95f;
inline constexpr float kCutS = 0.85f;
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

inline std::vector<float> CutShing() {
    using jutsusynth::kRate;
    using jutsusynth::kTwoPi;
    std::vector<float> b(static_cast<size_t>(jutsusynth::Samples(kCutS)));
    jutsusynth::Noise noise, thudNoise;
    noise.s = 0x1A1C0DEu;
    thudNoise.s = 0x7D0D5u;
    jutsusynth::BandPass whoosh;
    jutsusynth::LowPass thudLow;
    const double decay[4] = {0.30, 0.18, 0.10, 0.06};
    double phase = 0.0;
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        // The whoosh: down 7 kHz -> 900 Hz over 90 ms, loudest at 25 ms.
        const double sweep = 7000.0 * std::pow(900.0 / 7000.0, std::fmin(1.0, t / 0.09));
        const double whooshEnv = t < 0.025 ? (t / 0.025) : std::exp(-(t - 0.025) / 0.045);
        const double w = 2.4 * whoosh.Step(noise.Next(), static_cast<float>(sweep), 0.8f) * whooshEnv;
        // The thump at 20 ms: deep, short.
        double thump = 0.0;
        if (t >= 0.02) {
            const double u = t - 0.02;
            phase += kTwoPi * (42.0 + 53.0 * std::exp(-u / 0.035)) / kRate;
            thump = 0.95 * std::sin(phase) * std::fmin(1.0, u / 0.002) * std::exp(-u / 0.12) +
                    2.4 * thudLow.Step(thudNoise.Next(), 260.0f) * std::exp(-u / 0.015);
        }
        // The shing, from 25 ms.
        const double shing = 0.45 * Ring(t - 0.025, kCutHz, decay);
        b[i] = static_cast<float>(w + thump + shing);
    }
    jutsusynth::Finish(&b, kCutPeak, 0.12f);
    return b;
}

inline std::vector<float> Render(Sound s) { return s == Sound::Draw ? DrawRing() : CutShing(); }

}  // namespace tsv::iaisynth
