#pragma once

// One short pulse when a drawn hand starts to touch something. No game code here, so it can
// be tested on its own (self_touch_selftest).

#include <cmath>

namespace tsv::touchbuzz {

inline constexpr float kStart = 0.4f;   // cm that the drawn hand is kept from the player's
inline constexpr float kEnd = 0.15f;    // cm: it does not touch any more
inline constexpr float kApart = 0.15f;  // s without a touch before the next pulse
inline constexpr float kLeast = 0.2f;   // the strength of a slow touch
inline constexpr float kFull = 150.0f;  // cm/s: as strong as it gets (1)
inline constexpr float kJump = 60.0f;   // cm in one update: not a move

class Hand {
public:
    // `real` is the player's hand, and `drawn` the one that was stopped, both in Jin's own
    // space (cm). Returns the strength of a new pulse, or 0.
    float Update(const float real[3], const float drawn[3], float dt) {
        float move = 0.0f, off = 0.0f;
        for (int k = 0; k < 3; ++k) {
            move += (real[k] - last_[k]) * (real[k] - last_[k]);
            off += (real[k] - drawn[k]) * (real[k] - drawn[k]);
        }
        move = std::sqrt(move);
        off = std::sqrt(off);
        if (!(dt > 0.0f && dt <= 0.5f) || !std::isfinite(move + off)) {
            *this = Hand();
            return 0.0f;
        }
        const bool moved = known_ && move <= kJump;
        for (int k = 0; k < 3; ++k) {
            last_[k] = real[k];
        }
        known_ = true;
        // The fastest of the last few images: the one that meets it may be a slow one.
        speed_ = moved ? std::fmax(move / dt, speed_ * std::exp(-dt / 0.05f)) : 0.0f;
        if (off < kEnd) {
            touching_ = false;
        }
        if (touching_ || off <= kStart) {
            apart_ = touching_ ? 0.0f : apart_ + dt;
            return 0.0f;
        }
        const bool again = apart_ >= kApart;
        touching_ = true;
        apart_ = 0.0f;
        if (!again || !moved) {
            return 0.0f;
        }
        return kLeast + (1.0f - kLeast) * std::fmin(1.0f, speed_ / kFull);
    }

private:
    bool known_ = false;
    bool touching_ = false;
    float apart_ = 0.0f;
    float speed_ = 0.0f;
    float last_[3] = {};
};

}  // namespace tsv::touchbuzz
