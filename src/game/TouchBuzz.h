#pragma once

// How strongly a controller buzzes near what its hand can touch. It starts gently, and gets
// stronger up to the touch and then with the push. No game code here, so it can be tested
// on its own (self_touch_selftest).

#include <cmath>

namespace tsv::touchbuzz {

inline constexpr float kFrom = 2.0f;    // cm away: it starts
inline constexpr float kTouch = 0.1f;   // how strong it is at the touch
inline constexpr float kMost = 0.8f;    // as strong as it gets
inline constexpr float kPress = 40.0f;  // cm that the hand is pushed in: as strong as it gets
inline constexpr float kSmooth = 0.03f;  // s
inline constexpr float kLeast = 0.005f;  // less than this is nothing

// `gap` is how far the hand is from the nearest thing (cm). Once it is stopped, it is below
// 0: how far the player's hand is pushed in.
inline float Strength(float gap) {
    if (!(gap < kFrom)) {  // not a number, too
        return 0.0f;
    }
    if (gap > 0.0f) {
        const float u = 1.0f - gap / kFrom;
        return kTouch * u * u;
    }
    return kTouch + (kMost - kTouch) * std::fmin(1.0f, -gap / kPress);
}

// Without the small steps of the tracking.
class Hand {
public:
    float Update(float strength, float dt) {
        if (!(dt > 0.0f && dt <= 0.5f) || !std::isfinite(strength)) {
            level_ = 0.0f;
            return 0.0f;
        }
        const float goal = std::fmax(0.0f, std::fmin(1.0f, strength));
        level_ += (goal - level_) * (1.0f - std::exp(-dt / kSmooth));
        return level_ < kLeast ? 0.0f : level_;
    }

private:
    float level_ = 0.0f;
};

}  // namespace tsv::touchbuzz
