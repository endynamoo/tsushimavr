#pragma once

// A little help for an arrow shot toward an enemy (the owner, bout 108: "a bit of soft lock for
// the arrow once you shoot in the direction of the enemy. Should not be magic but an
// assistance"). At its launch the arrow's line is turned toward the enemy nearest it, if one
// is within kConeDeg of it, by at most kMostTurnDeg: a shot that was nearly right lands, and
// one aimed elsewhere is left alone.
//
// Only its heading is turned, never its pitch: over a long shot the player aims above an enemy
// for the arrow's drop, and lowering that to his chest would make it fall short.
// no_arrow_assist.txt turns it off. No game or Windows code here, so it can be tested.

#include <cmath>

namespace tsv::arrowassist {

inline constexpr float kDegree = 0.0174532925f;
inline constexpr float kConeDeg = 8.6f;      // across, from the line to his chest (6, +30% then +10%: the owner, 2026-12-06)
inline constexpr float kRiseDeg = 15.0f;     // up or down, as the player aims for the drop
inline constexpr float kMostTurnDeg = 5.7f;  // the most the line is turned (4, +30% then +10%)
inline constexpr float kNearestCm = 150.0f;  // nearer than this: point blank, no help needed
inline constexpr float kFarthestCm = 4000.0f;
inline constexpr float kChestCm = 130.0f;    // above his place (his feet)

struct Pick {
    int index = -1;       // of the place helped toward, or -1
    float offDeg = 0.0f;  // across, before
    float turnDeg = 0.0f; // the heading turned (+ to the left, counter-clockwise from above)
    float cm = 0.0f;      // to his chest
};

inline float Wrap(float a) {
    const float twoPi = 6.28318531f;
    while (a > 3.14159265f) a -= twoPi;
    while (a < -3.14159265f) a += twoPi;
    return a;
}

// `from` the arrow's start and `dir` its line (unit, Z up), the game's space; `places` the
// living enemies' places (their feet). Turns `dir` and returns what it was turned toward.
inline Pick Assist(const float from[3], float dir[3], const float (*places)[3], int count) {
    Pick pick;
    const float flat = std::sqrt(dir[0] * dir[0] + dir[1] * dir[1]);
    if (!(flat > 0.05f) || !std::isfinite(dir[2])) {
        return pick;  // straight up or down: no heading to help
    }
    const float heading = std::atan2(dir[1], dir[0]);
    const float pitch = std::atan2(dir[2], flat);
    float best = kConeDeg * kDegree;
    for (int i = 0; i < count; ++i) {
        const float d[3] = {places[i][0] - from[0], places[i][1] - from[1],
                            places[i][2] + kChestCm - from[2]};
        const float across = std::sqrt(d[0] * d[0] + d[1] * d[1]);
        const float cm = std::sqrt(across * across + d[2] * d[2]);
        if (!std::isfinite(cm) || cm < kNearestCm || cm > kFarthestCm) {
            continue;
        }
        const float off = Wrap(std::atan2(d[1], d[0]) - heading);
        const float rise = std::atan2(d[2], across) - pitch;
        if (std::fabs(off) <= best && std::fabs(rise) <= kRiseDeg * kDegree) {
            best = std::fabs(off);
            pick.index = i;
            pick.offDeg = off / kDegree;
            pick.cm = cm;
        }
    }
    if (pick.index < 0) {
        return pick;
    }
    const float most = kMostTurnDeg * kDegree;
    float turn = pick.offDeg * kDegree;
    turn = turn > most ? most : (turn < -most ? -most : turn);
    const float h = heading + turn;
    dir[0] = std::cos(pitch) * std::cos(h);
    dir[1] = std::cos(pitch) * std::sin(h);
    dir[2] = std::sin(pitch);
    pick.turnDeg = turn / kDegree;
    return pick;
}

}  // namespace tsv::arrowassist
