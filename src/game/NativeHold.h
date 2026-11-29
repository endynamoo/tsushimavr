#pragma once

#include <cmath>
#include <cstdint>

#include "game/NativeArms.h"

// Draws Jin in the same place in both images of a stereo pair. The right image is one
// game frame newer but uses the left image's frozen camera, so without this he moves
// between the eyes. Pure math, tested in tests/native_hold_selftest.cpp.
namespace tsv::nativehold {

inline constexpr float kMaxMove = 60.0f;  // cm between two frames; more is a teleport

// A root matrix with rows forward, left, up, position. Only rigid ones can be used.
inline bool IsRigid(const float root[16]) {
    for (int row = 0; row < 3; ++row) {
        const float* axis = root + row * 4;
        if (!(std::fabs(nativearms::Dot(axis, axis) - 1.0f) < 0.02f) ||
            !(std::fabs(nativearms::Dot(axis, root + ((row + 1) % 3) * 4)) < 0.02f) ||
            !std::isfinite(root[12 + row])) {
            return false;
        }
    }
    return true;
}

// Writes the held model-space pose so that, under `root`, every joint is where it was
// in the world under `heldRoot`. Returns false, changing nothing, if it cannot be used.
inline bool Rebase(const float* held, const float heldRoot[16], const float root[16],
                   float* joints, uint32_t count) {
    if (!IsRigid(heldRoot) || !IsRigid(root)) {
        return false;
    }
    const float move[3] = {heldRoot[12] - root[12], heldRoot[13] - root[13],
                           heldRoot[14] - root[14]};
    if (!(nativearms::Dot(move, move) < kMaxMove * kMaxMove)) {
        return false;
    }
    for (uint32_t joint = 0; joint < count; ++joint) {
        const float* from = held + joint * 16;
        float* to = joints + joint * 16;
        for (int row = 0; row < 4; ++row) {
            float world[3];
            for (int i = 0; i < 3; ++i) {
                world[i] = from[row * 4] * heldRoot[i] + from[row * 4 + 1] * heldRoot[4 + i] +
                           from[row * 4 + 2] * heldRoot[8 + i] + (row == 3 ? move[i] : 0.0f);
            }
            for (int i = 0; i < 3; ++i) {
                to[row * 4 + i] = nativearms::Dot(world, root + i * 4);
            }
            to[row * 4 + 3] = from[row * 4 + 3];
        }
    }
    return true;
}

}  // namespace tsv::nativehold
