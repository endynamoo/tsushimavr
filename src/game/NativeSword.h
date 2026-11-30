#pragma once

// Keeps what Jin holds in his hands when the mod moves his arms. No game or Windows code
// here, so it can be tested on its own.
//
// Joints are 4x4 row-vector matrices in model space (rows forward, left, up, place, cm).
// His carried objects are separate, and follow joints of the finished pose. In a
// recording on 2026-11-29, one that was probably the sword moved from joint 592 to 637,
// and one that was probably its scabbard went to 639 for two seconds. The mod moves his
// arms but not those joints, so whatever is on them stays behind.

#include <cmath>
#include <cstdint>
#include <cstring>

namespace tsv::nativesword {

inline constexpr uint32_t kHands[2] = {513, 561};  // left, right
inline constexpr uint32_t kProps[2] = {637, 639};  // probably the sword, and the scabbard
inline constexpr float kTake = 30.0f;              // cm from a hand in the game's pose
inline constexpr float kLetGo = 45.0f;

inline float Distance(const float* a, const float* b) {
    return std::hypot(a[12] - b[12], a[13] - b[13], a[14] - b[14]);
}

// Right angles and no scale, so its transpose is its inverse. False for NAN.
inline bool Rigid(const float* m) {
    for (int i = 0; i < 3; ++i) {
        for (int j = i; j < 3; ++j) {
            float dot = 0.0f;
            for (int k = 0; k < 3; ++k) {
                dot += m[i * 4 + k] * m[j * 4 + k];
            }
            if (!(std::fabs(dot - (i == j ? 1.0f : 0.0f)) < 0.02f)) {
                return false;
            }
        }
    }
    return std::isfinite(m[12]) && std::isfinite(m[13]) && std::isfinite(m[14]);
}

// Puts `prop` where it was in the hand: out = prop * inverse(from) * to.
inline bool Carry(const float prop[16], const float from[16], const float to[16],
                  float out[16]) {
    if (!Rigid(prop) || !Rigid(from) || !Rigid(to)) {
        return false;
    }
    float result[16];
    std::memcpy(result, prop, sizeof(result));  // keeps the last column
    for (int row = 0; row < 4; ++row) {
        float v[3], local[3];
        for (int k = 0; k < 3; ++k) {
            v[k] = prop[row * 4 + k] - (row == 3 ? from[12 + k] : 0.0f);
        }
        for (int axis = 0; axis < 3; ++axis) {
            local[axis] = v[0] * from[axis * 4] + v[1] * from[axis * 4 + 1] +
                          v[2] * from[axis * 4 + 2];
        }
        for (int k = 0; k < 3; ++k) {
            result[row * 4 + k] = local[0] * to[k] + local[1] * to[4 + k] +
                                  local[2] * to[8 + k] + (row == 3 ? to[12 + k] : 0.0f);
        }
    }
    std::memcpy(out, result, sizeof(result));
    return true;
}

// The game's own pose, taken before any edit.
struct Before {
    bool valid = false;
    float hands[2][16];
    float props[2][16];
};

inline Before Remember(const float* joints) {
    Before before;
    for (int i = 0; i < 2; ++i) {
        std::memcpy(before.hands[i], joints + kHands[i] * 16, sizeof(before.hands[i]));
        std::memcpy(before.props[i], joints + kProps[i] * 16, sizeof(before.props[i]));
    }
    before.valid = true;
    return before;
}

// Which hand each object is in, from the game's own pose: 0 left, 1 right, -1 neither.
// It takes the nearer hand, then keeps that one until it is further away.
class HoldGate {
public:
    int hand(int prop) const { return hand_[prop]; }

    void Update(const Before& before) {
        for (int prop = 0; prop < 2; ++prop) {
            if (!before.valid || !Rigid(before.props[prop])) {
                hand_[prop] = -1;
                continue;
            }
            const float left = Distance(before.props[prop], before.hands[0]);
            const float right = Distance(before.props[prop], before.hands[1]);
            const int nearer = right < left ? 1 : 0;
            // Written so that a distance that cannot be read lets go.
            if (hand_[prop] >= 0 && !((hand_[prop] ? right : left) <= kLetGo)) {
                hand_[prop] = -1;
            }
            if (hand_[prop] < 0 && (nearer ? right : left) <= kTake) {
                hand_[prop] = nearer;
            }
        }
    }

private:
    int hand_[2] = {-1, -1};
};

}  // namespace tsv::nativesword
