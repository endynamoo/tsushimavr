#pragma once

// Draws the sun's shadows further away. No game or Windows code here, so the logic can
// be tested on its own.

#include <cmath>
#include <cstdint>

namespace tsv::shadows {

// CSM2_SHADOW_DISTANCE: how far the sun's shadows reach, in cm. The renderer uses it as
// the end of a range from 0, and two of the places that read it work out 90% of it,
// which fits a fade at the end. It is 25000 in the file and was 20000 in the game, so
// the game sets it too. The other two distances are left alone: CSM1 (3000) is probably
// where the detailed near range ends, and CSM3 (10000) is used to build a box for some
// shadow passes.
inline constexpr uintptr_t kDistanceOffset = 0x14AD844;

inline constexpr float kDefaultScale = 2.0f;  // without shadow_distance.txt
inline constexpr float kLeastScale = 0.5f;
inline constexpr float kMostScale = 4.0f;
inline constexpr float kLeast = 1000.0f;   // cm. A value outside these is not a distance
inline constexpr float kMost = 100000.0f;  // cm. Also the most it is ever set to

// Multiplies the game's own distance. The game can change it at any time, so a value
// that this did not write is the game's, and is multiplied only once.
class Distance {
public:
    float base() const { return base_; }  // the game's own, cm

    // `now` is the current value. Returns what it should be, which is `now` when there is
    // nothing to change. A `scale` that is out of range or 1 gives the game's value back.
    float Update(float now, float scale) {
        if (!(now >= kLeast && now <= kMost)) {  // also false for NAN
            active_ = false;
            return now;
        }
        if (!active_ || now != written_) {
            base_ = now;
        }
        active_ = scale >= kLeastScale && scale <= kMostScale && scale != 1.0f;
        written_ = active_ ? std::fmax(kLeast, std::fmin(kMost, base_ * scale)) : base_;
        return written_;
    }

private:
    bool active_ = false;
    float base_ = 0.0f;
    float written_ = 0.0f;
};

}  // namespace tsv::shadows
