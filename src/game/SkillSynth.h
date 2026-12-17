#pragma once

// The skill tree's one sound (the owner, 2026-12-16: "Jutsus should always get sounds so it's more
// immersive"): a rank learned. A soul comes to the onryo: a soft breath in, then three bells rising
// (D5, A5, D6: a fifth and a fourth, the sound of a small shrine's bells) over a low bowl that rings
// on, 1.6 s in all. Made here from sines and noise (JutsuSynth.h's tools): no recorded audio.
// JutsuSound.cpp plays it (Learned).
//
// Its own file, not one of JutsuSynth.h's Sound: those are the spells' (each school's cast, the
// signs), this is the menu's and plays while the game is paused.
//
// Pure: tests/skill_tree_selftest.cpp (--write-wav <file>: docs/jutsu-sounds/jutsu_learned.wav).

#include <cmath>
#include <vector>

#include "game/JutsuSynth.h"

namespace tsv::skillsynth {

inline constexpr float kLearnedS = 1.6f;

inline std::vector<float> Learned() {
    using jutsusynth::kRate;
    using jutsusynth::kTwoPi;
    std::vector<float> b(static_cast<size_t>(jutsusynth::Samples(kLearnedS)));
    jutsusynth::Noise noise;
    noise.s = 0x7A3A5u;
    jutsusynth::BandPass breath;
    const double bellAt[3] = {0.16, 0.30, 0.46};
    const double bellHz[3] = {587.33, 880.0, 1174.66};  // D5, A5, D6
    const double ratio[3] = {1.0, 2.76, 5.40};          // a small bell's partials
    const double amp[3] = {1.0, 0.32, 0.12};
    const double decay[3] = {0.42, 0.20, 0.09};
    constexpr double kBowlHz = 146.83;  // D3
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        const double in = t < 0.2 ? (t / 0.2) * (t / 0.2) : std::exp(-(t - 0.2) / 0.06);
        double v = 1.1 * in * breath.Step(noise.Next(), static_cast<float>(500.0 + 5000.0 * std::fmin(t, 0.3)), 0.9f);
        for (int k = 0; k < 3; ++k) {
            const double u = t - bellAt[k];
            if (u < 0.0) continue;
            double bell = 0.0;
            for (int p = 0; p < 3; ++p) {
                const double hz = bellHz[k] * ratio[p];
                // Each partial a pair a little apart: it shimmers.
                bell += amp[p] * std::exp(-u / decay[p]) * 0.5 *
                        (std::sin(kTwoPi * hz * u) + std::sin(kTwoPi * (hz + 1.2 + 0.6 * p) * u));
            }
            v += 0.5 * std::fmin(1.0, u / 0.003) * bell;
        }
        const double w = t - bellAt[0];
        if (w > 0.0) {
            v += 0.45 * std::fmin(1.0, w / 0.05) * std::exp(-w / 0.6) *
                 (std::sin(kTwoPi * kBowlHz * w) + 0.4 * std::sin(kTwoPi * (2.0 * kBowlHz + 0.8) * w));
        }
        b[i] = static_cast<float>(v);
    }
    jutsusynth::Finish(&b, 0.6f, 0.12f);
    return b;
}

}  // namespace tsv::skillsynth
