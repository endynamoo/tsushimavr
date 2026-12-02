#pragma once

#include <cmath>
#include <cstdint>

// Hides the parts of Jin's upper body that come close to the eye in the saddle: armour
// on the collar and shoulders, and anything else the horse's pitch and bounce bring up
// into the view. Their names are not known, so it goes by distance: a joint of the upper
// body within `radius` of the eye is shrunk to a point where it is, so what hangs on it
// has no size. The head is already hidden; the hands, and the arm bones that carry them,
// never are. Pure math, tested in tests/near_cull_selftest.cpp.
namespace tsv::nearcull {

inline constexpr uint32_t kFirst = 10;   // the chest, and everything below it
inline constexpr uint32_t kLast = 590;
inline constexpr uint32_t kHeadFirst = 17;  // the skull block, hidden on its own
inline constexpr uint32_t kHeadLast = 493;
inline constexpr float kRadius = 18.0f;  // cm; ride_camera.txt changes it
inline constexpr float kShowMore = 3.0f;  // cm further before it shows again
inline constexpr float kShrink = 1.0e-4f;

inline bool ValidRadius(float cm) { return cm >= 0.0f && cm <= 40.0f; }

// The arms (shoulder, upper arm, forearm) and hands, left then right. Each hand's block
// is contiguous (RE-NOTES.md). `arms` false: the arms may be hidden too, only the hands
// are kept (in the game's own moves, where his sleeves filled the view: bout 26).
inline bool Kept(uint32_t joint, bool arms = true) {
    if (joint == 10 || (joint >= kHeadFirst && joint <= kHeadLast)) {
        return true;  // the chest carries the whole torso; the head is done elsewhere
    }
    if ((joint >= 513 && joint <= 537) || (joint >= 561 && joint <= 585)) {
        return true;  // the hands
    }
    return arms && (joint == 498 || joint == 499 || joint == 505 || joint == 545 ||
                    joint == 546 || joint == 553);
}

// The radius in the game's moves (cm): the arms swing through the view, so more than in
// the saddle.
inline constexpr float kMoveRadius = 28.0f;

class Cull {
public:
    void Clear() {
        for (auto& word : hidden_) {
            word = 0;
        }
        count_ = 0;
    }
    uint32_t count() const { return count_; }  // hidden in the last Apply
    bool hidden(uint32_t joint) const {
        return joint <= kLast && (hidden_[joint / 32] >> (joint % 32)) & 1u;
    }

    // `joints` are model-space matrices (16 floats, position in 12-14) and `eye` is in
    // the same space. A radius of 0 hides nothing.
    bool Apply(float* joints, uint32_t count, const float eye[3], float radius,
               bool keepArms = true) {
        count_ = 0;
        if (count <= kLast || !std::isfinite(eye[0]) || !std::isfinite(eye[1]) ||
            !std::isfinite(eye[2]) || !(radius > 0.0f)) {
            Clear();
            return false;
        }
        for (uint32_t joint = kFirst; joint <= kLast; ++joint) {
            if (Kept(joint, keepArms)) {
                continue;
            }
            float* m = joints + joint * 16;
            const float d = std::sqrt((m[12] - eye[0]) * (m[12] - eye[0]) +
                                      (m[13] - eye[1]) * (m[13] - eye[1]) +
                                      (m[14] - eye[2]) * (m[14] - eye[2]));
            const uint32_t bit = 1u << (joint % 32);
            uint32_t& word = hidden_[joint / 32];
            if (d < radius) {
                word |= bit;
            } else if (!(d <= radius + kShowMore)) {
                word &= ~bit;  // further, or not a number
            }
            if (word & bit) {
                for (int row = 0; row < 3; ++row) {
                    for (int i = 0; i < 3; ++i) {
                        m[row * 4 + i] *= kShrink;
                    }
                }
                ++count_;
            }
        }
        return true;
    }

private:
    uint32_t hidden_[kLast / 32 + 1] = {};
    uint32_t count_ = 0;
};

}  // namespace tsv::nearcull
