#pragma once

// How the controllers feel when two blades meet. No game code here, so it can be tested on
// its own (block_selftest).
//
// A hard hit, and then a ring that fades and beats, as two blades do. It is made up: there is
// no sound for a physical block yet. With one, its own loudness can be used instead.

#include <cmath>

#include "game/BladeBlock.h"

namespace tsv::clash {

inline constexpr float kHit = 0.02f;   // s at full strength
inline constexpr float kBeat = 18.0f;  // Hz: several updates of the controllers for each beat
inline constexpr float kDepth = 0.7f;  // how much weaker it is between two beats
inline constexpr float kLeft = 0.7f;   // of it, for a left hand on the hilt
inline constexpr float kLeast = 0.02f;  // less than this is nothing

struct Ring {
    float strength;  // right after the hit
    float fade;      // s
    float length;    // s in all
    float hit = 1.0f;  // for the first kHit s (haptics::ImpactRing makes it by the guard)
};

// A block is dull and short. The better the parry, the longer it rings.
inline Ring RingFor(blade::Guard guard) {
    switch (guard) {
        case blade::Guard::Perfect:
            return {0.85f, 0.16f, 0.60f};
        case blade::Guard::Soft:
            return {0.70f, 0.11f, 0.42f};
        case blade::Guard::Block:
            return {0.50f, 0.07f, 0.26f};
        default:
            return {0.0f, 1.0f, 0.0f};
    }
}

// How strong a ring is `age` seconds after they met, from 0 to 1.
inline float StrengthOf(float age, const Ring& ring) {
    if (!(age >= 0.0f && age < ring.length)) {  // not a number, too
        return 0.0f;
    }
    if (age < kHit) {
        return std::fmin(1.0f, std::fmax(0.0f, ring.hit));
    }
    const float t = age - kHit;
    const float beat = 1.0f - kDepth * 0.5f * (1.0f - std::cos(6.2831853f * kBeat * t));
    const float strength = ring.strength * std::exp(-t / ring.fade) * beat;
    return strength < kLeast ? 0.0f : strength;
}

// How strong it is `age` seconds after they met, from 0 to 1 (the old ring, by the grade).
inline float Strength(float age, blade::Guard guard) { return StrengthOf(age, RingFor(guard)); }

// The same, `scale` times as strong (recoil.txt: a heavy or fast weapon is felt more, from
// 0.25 to 2), and never more than 1.
inline float Scaled(float age, blade::Guard guard, float scale) {
    scale = std::isfinite(scale) ? std::fmin(2.0f, std::fmax(0.25f, scale)) : 1.0f;
    const float strength = std::fmin(1.0f, Strength(age, guard) * scale);
    return strength < kLeast ? 0.0f : strength;
}

}  // namespace tsv::clash
