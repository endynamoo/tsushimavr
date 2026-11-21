#pragma once

namespace tsv::melee {

struct SweepHit {
    bool hit;
    float distance;
    float speed;
    float point[3];
};

// Sweeps a blade segment from prevA/prevB to curA/curB against a target capsule
// (targetA/targetB + radius). `seconds` is the frame delta in seconds.
SweepHit SweepBlade(const float prevA[3], const float prevB[3], const float curA[3],
                    const float curB[3], const float targetA[3], const float targetB[3],
                    float targetRadius, float seconds);

// Runs a deterministic blade-vs-capsule sweep test and logs the result.
// Returns true when the expected hit is detected.
bool SelfTest();

}  // namespace tsv::melee
