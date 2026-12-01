#pragma once

// Where a swing of the blade reaches: it is longer and wider than the one that is drawn, so
// that swings are easier to land. No game code here, so it can be tested on its own
// (swing_selftest).

#include <cmath>

#include "game/Swing.h"

namespace tsv::swing {

inline constexpr float kLonger = 60.0f;  // cm past the tip
inline constexpr float kWider = 15.0f;   // cm to each side
inline constexpr int kExtra = 4;         // points past the tip
inline constexpr int kReach = kPoints + kExtra;
inline constexpr int kMostRays = 3 * kReach + 5;

struct Ray {
    float from[3];
    float to[3];
    int point;  // the one of the drawn blade that it belongs to
};

// The drawn blade's points, and the ones past its tip. False if it has no length.
inline bool Extend(const float blade[kPoints][3], float out[kReach][3]) {
    float way[3], size = 0.0f;
    for (int k = 0; k < 3; ++k) {
        way[k] = blade[kPoints - 1][k] - blade[kPoints - 2][k];
        size += way[k] * way[k];
    }
    size = std::sqrt(size);
    if (!(size > 0.1f) || !std::isfinite(size)) {
        return false;
    }
    for (int i = 0; i < kReach; ++i) {
        const float past = i < kPoints ? 0.0f
                                       : kLonger * static_cast<float>(i - kPoints + 1) / kExtra;
        for (int k = 0; k < 3; ++k) {
            out[i][k] = i < kPoints ? blade[i][k] : blade[kPoints - 1][k] + way[k] / size * past;
        }
    }
    return true;
}

// Writes the rays for a move from `last` to `now` (the drawn blade in the world), the tip
// first, and returns how many there are. They sweep what it passed, and to each side of it.
// The last ones go along where it is now.
inline int Rays(const float last[kPoints][3], const float now[kPoints][3],
                Ray out[kMostRays]) {
    float a[kReach][3], b[kReach][3];
    if (!Extend(last, a) || !Extend(now, b)) {
        return 0;
    }
    float along[3], move[3], size = 0.0f, dot = 0.0f;
    for (int k = 0; k < 3; ++k) {
        along[k] = b[kReach - 1][k] - b[0][k];
        size += along[k] * along[k];
    }
    size = std::sqrt(size);
    for (int k = 0; k < 3; ++k) {
        along[k] /= size;
        move[k] = b[kPoints - 1][k] - a[kPoints - 1][k];
        dot += move[k] * along[k];
    }
    float flat[3], flatSize = 0.0f;  // the move, without the part along the blade
    for (int k = 0; k < 3; ++k) {
        flat[k] = move[k] - along[k] * dot;
        flatSize += flat[k] * flat[k];
    }
    flatSize = std::sqrt(flatSize);
    if (!(flatSize > 0.001f)) {  // a thrust: any side will do
        const int least = std::fabs(along[0]) < std::fabs(along[1])
                              ? (std::fabs(along[0]) < std::fabs(along[2]) ? 0 : 2)
                              : (std::fabs(along[1]) < std::fabs(along[2]) ? 1 : 2);
        flatSize = 0.0f;
        for (int k = 0; k < 3; ++k) {
            flat[k] = (k == least ? 1.0f : 0.0f) - along[k] * along[least];
            flatSize += flat[k] * flat[k];
        }
        flatSize = std::sqrt(flatSize);
    }
    for (float& v : flat) {
        v /= flatSize;
    }
    // Across both: the blade is as thin as a line there, however it is swung.
    const float side[3] = {along[1] * flat[2] - along[2] * flat[1],
                           along[2] * flat[0] - along[0] * flat[2],
                           along[0] * flat[1] - along[1] * flat[0]};
    int count = 0;
    for (int i = kReach - 1; i >= 0; --i) {
        for (const float way : {0.0f, 1.0f, -1.0f}) {
            Ray& ray = out[count++];
            for (int k = 0; k < 3; ++k) {
                ray.from[k] = a[i][k] + side[k] * way * kWider;
                ray.to[k] = b[i][k] + side[k] * way * kWider;
            }
            ray.point = i < kPoints ? i : kPoints - 1;
        }
    }
    const float around[5][2] = {{0, 0}, {1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    for (const auto& at : around) {
        Ray& ray = out[count++];
        for (int k = 0; k < 3; ++k) {
            const float off = (side[k] * at[0] + flat[k] * at[1]) * kWider;
            ray.from[k] = b[0][k] + off;
            ray.to[k] = b[kReach - 1][k] + off;
        }
        ray.point = kPoints - 1;  // the caller finds the nearest one to what it hits
    }
    return count;
}

// The point of the drawn blade that is nearest to `at`.
inline int Nearest(const float blade[kPoints][3], const float at[3]) {
    int nearest = 0;
    float least = 1.0e18f;
    for (int i = 0; i < kPoints; ++i) {
        float d = 0.0f;
        for (int k = 0; k < 3; ++k) {
            d += (blade[i][k] - at[k]) * (blade[i][k] - at[k]);
        }
        if (d < least) {
            least = d;
            nearest = i;
        }
    }
    return nearest;
}

}  // namespace tsv::swing
