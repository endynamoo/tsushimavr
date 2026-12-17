#pragma once

// The mod's own shield sounds, synthesized as the jutsu's are (JutsuSynth.h): for a game build whose
// own shield cues cannot be played, or shield_sounds.txt `source synth|both` (ShieldSound.h). No
// recorded audio. Two sounds, three takes of each so that repeats differ:
//   the thud  a strike stopped by a wooden shield: a drop from about 180 to 90 Hz, the boards'
//             knock (500 to 800 Hz), the leather's slap and a trace of the rim
//   the bash  the shield driven into a body: deeper (about 125 to 55 Hz), longer, less knock
// Pure: no Windows code (tests/shield_sound_selftest.cpp; `--write-wavs <dir>` writes them).

#include <cmath>
#include <cstdint>
#include <vector>

#include "game/JutsuSynth.h"

namespace tsv::shieldsynth {

inline constexpr int kTakes = 3;
inline constexpr int kSounds = 2 * kTakes;  // the thuds, then the bashes
inline constexpr float kThudS = 0.38f;      // the body about 0.15 s, the rest the room
inline constexpr float kBashS = 0.50f;

inline int Index(bool bash, uint32_t take) { return (bash ? kTakes : 0) + static_cast<int>(take % kTakes); }

// A small wooden room, as the clap's (JutsuSynth.h Clap), mixed in at `wet`.
inline void Room(std::vector<float>* b, float wet) {
    const float seconds[3] = {0.023f, 0.031f, 0.041f};
    const float back[3] = {0.50f, 0.46f, 0.42f};
    std::vector<float> sum(b->size(), 0.0f);
    for (int c = 0; c < 3; ++c) {
        std::vector<float> line(static_cast<size_t>(jutsusynth::Samples(seconds[c])), 0.0f);
        float damp = 0.0f;
        size_t at = 0;
        for (size_t i = 0; i < b->size(); ++i) {
            const float out = line[at];
            damp += 0.25f * (out - damp);
            line[at] = (*b)[i] + back[c] * damp;
            at = (at + 1) % line.size();
            sum[i] += out / 3.0f;
        }
    }
    for (size_t i = 0; i < b->size(); ++i) (*b)[i] += wet * sum[i];
}

inline std::vector<float> Render(bool bash, uint32_t take) {
    using jutsusynth::kRate;
    using jutsusynth::kTwoPi;
    take %= kTakes;
    const double pitches[kTakes] = {1.0, 0.93, 1.08};
    const double knocks[kTakes] = {620.0, 520.0, 760.0};
    const double k = pitches[take];
    const double low = (bash ? 55.0 : 90.0) * k, drop = (bash ? 70.0 : 90.0) * k, dropS = bash ? 0.045 : 0.028;
    const double bodyS = bash ? 0.095 : 0.050;
    std::vector<float> b(static_cast<size_t>(jutsusynth::Samples(bash ? kBashS : kThudS)));
    jutsusynth::Noise noise;
    noise.s = 0x5A1E1Du + 0x9E3779u * (take + 1) + (bash ? 0x77u : 0u);
    jutsusynth::BandPass knock, boards;
    jutsusynth::LowPass slap;
    double phase = 0.0;
    for (size_t i = 0; i < b.size(); ++i) {
        const double t = static_cast<double>(i) / kRate;
        const double attack = std::fmin(1.0, t / 0.0012);
        phase += kTwoPi * (low + drop * std::exp(-t / dropS)) / kRate;
        const double body = std::sin(phase) * std::exp(-t / bodyS);
        const float n = noise.Next();
        const double wood = knock.Step(n, static_cast<float>(knocks[take]), 0.35f) * std::exp(-t / 0.014);
        const double plank = boards.Step(n, static_cast<float>(knocks[take] * 0.52), 0.25f) * std::exp(-t / 0.030);
        const double leather = slap.Step(n, bash ? 320.0f : 480.0f) * std::exp(-t / (bash ? 0.030 : 0.012));
        const double rim = (std::sin(kTwoPi * 1180.0 * k * t) + 0.6 * std::sin(kTwoPi * 1790.0 * k * t)) *
                           std::exp(-t / 0.035);
        b[i] = static_cast<float>(attack * (bash ? body + 0.35 * wood + 0.45 * plank + 2.2 * leather + 0.010 * rim
                                                 : 0.9 * body + 0.9 * wood + 0.6 * plank + 1.2 * leather + 0.030 * rim));
    }
    Room(&b, bash ? 0.18f : 0.22f);
    jutsusynth::Finish(&b, bash ? 0.88f : 0.80f, 0.06f);
    return b;
}

}  // namespace tsv::shieldsynth
