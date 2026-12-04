#pragma once

// The reins follow the hands (the owner, bout 131, 2026-12-04: "the hands anchor to the
// saddle, and what we need is that the reins anchor to the hands").
//
// Before, a grip that held the reins glided Jin's hand onto the rein's end on the horse
// (ReinAnchor.h) and kept it there, wherever the player's hand went. Now his hand stays with
// the player's (only kept within a sane reach of where it would hold the rein at rest, so his
// arm never stretches far), and the horse's rein ends, joints 10 and 11 (ReinAnchor.h), are
// moved to the middle of his fist. The rest of the rein runs from the bit to them as the
// game's skin draws it. Each end follows only its own hand: bout 136 (the owner: "that auto
// double hand grab ... we got to stop that"), one hand no longer takes both.
//
// On by default; no_reins_follow_hands.txt brings back the hands on the saddle. No game code
// here: tested in tests/rein_hands_selftest.cpp. CameraProbe.cpp poses his arms with Follow
// (PoseJinArms) and pins the ends on the horse's pose with PinEnds (OnHorsePoseDone).

#include <cmath>
#include <cstdint>

#include "game/NativeArms.h"
#include "game/ReinAnchor.h"

namespace tsv::reinfollow {

// How far his wrist may go from where it would hold the rein at rest (cm): free within
// `free`, then it slows to a stop at `most`.
struct Reach {
    float free = 28.0f;
    float most = 42.0f;
};

// `at` kept within reach of `rest`: unchanged within `free`, then its distance is squeezed
// smoothly (tanh) so that it never passes `most`. False (out = at) when anything is not
// finite.
inline bool SoftClamp(const float rest[3], const float at[3], const Reach& r, float out[3]) {
    const float d[3] = {at[0] - rest[0], at[1] - rest[1], at[2] - rest[2]};
    const float size = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    for (int k = 0; k < 3; ++k) {
        out[k] = at[k];
    }
    if (!std::isfinite(size) || !std::isfinite(rest[0]) || !std::isfinite(rest[1]) ||
        !std::isfinite(rest[2])) {
        return false;
    }
    const float span = r.most - r.free;
    if (size <= r.free || !(span > 0.0f)) {
        if (!(span > 0.0f) && size > r.free) {
            for (int k = 0; k < 3; ++k) {
                out[k] = rest[k] + d[k] * (r.free / size);
            }
        }
        return true;
    }
    const float kept = r.free + span * std::tanh((size - r.free) / span);
    for (int k = 0; k < 3; ++k) {
        out[k] = rest[k] + d[k] * (kept / size);
    }
    return true;
}

// His hand while it holds the reins: the player's (`player`, its place and its turn), kept
// within reach of `rest`, his hand holding the rein at rest (ReinAnchor.h OnRein).
inline nativearms::HandTarget Follow(const nativearms::HandTarget& player,
                                     const nativearms::HandTarget& rest, const Reach& r) {
    nativearms::HandTarget out = player;
    SoftClamp(rest.wrist, player.wrist, r, out.wrist);
    return out;
}

// cm between the two rein ends when one hand holds both, across his model (y).
inline constexpr float kOneHandApart = 5.0f;

// Where each rein end goes (his model space) and how far (0 to 1), from the fists of the
// hands that hold them (`fist`, `weight` > 0 for a hand on the reins). An end with no hand
// stays where the game has it (weight 0). Returns false when no hand holds them.
inline bool EndTargets(const float fist[2][3], const float weight[2], float out[2][3],
                       float outWeight[2]) {
    const bool on[2] = {weight[0] > 0.0f && std::isfinite(fist[0][0]),
                        weight[1] > 0.0f && std::isfinite(fist[1][0])};
    outWeight[0] = outWeight[1] = 0.0f;
    if (!on[0] && !on[1]) {
        return false;
    }
    for (int side = 0; side < 2; ++side) {
        for (int k = 0; k < 3; ++k) {
            out[side][k] = on[side] ? fist[side][k] : NAN;
        }
        outWeight[side] = on[side] ? std::fmin(1.0f, weight[side]) : 0.0f;
    }
    return true;
}

// `p` (his model space) in the horse's model space, by its joint 8 (his root is on it;
// ReinAnchor.h). False for a matrix that is not rigid.
inline bool FromRider(const float rider[16], const float p[3], float out[3]) {
    if (!nativesword::Rigid(rider) || !std::isfinite(p[0]) || !std::isfinite(p[1]) ||
        !std::isfinite(p[2])) {
        return false;
    }
    for (int k = 0; k < 3; ++k) {
        out[k] = rider[12 + k] + p[0] * rider[k] + p[1] * rider[4 + k] + p[2] * rider[8 + k];
    }
    return true;
}

// Moves the horse's rein ends (joints 10 and 11, row-vector matrices in its model space)
// toward `ends` (his model space), each by its weight. Only their places move. Nothing for
// another skeleton, a bad pose, or an end further than `kFar` cm from his root (not a hand on
// the reins). Returns how many ends moved. Bout 134: at 120 cm, hands held up at the chest
// (125 to 135 cm above his root) were often too far ("0 moved" in the log), so 180.
inline constexpr float kFar = 180.0f;

inline int PinEnds(float* joints, uint32_t count, const float ends[2][3], const float weight[2]) {
    if (!joints || count != reinanchor::kHorseJoints) {
        return 0;
    }
    const float* rider = joints + reinanchor::kRider * 16;
    int moved = 0;
    for (int side = 0; side < 2; ++side) {
        const float w = weight[side];
        if (!(w > 0.0f)) {
            continue;
        }
        const float size = std::sqrt(ends[side][0] * ends[side][0] +
                                     ends[side][1] * ends[side][1] +
                                     ends[side][2] * ends[side][2]);
        float at[3];
        if (!(size < kFar) || !FromRider(rider, ends[side], at)) {
            continue;
        }
        float* m = joints + reinanchor::kEnds[side] * 16;
        const float share = std::fmin(1.0f, w);
        for (int k = 0; k < 3; ++k) {
            m[12 + k] += (at[k] - m[12 + k]) * share;
        }
        ++moved;
    }
    return moved;
}

// The reins let go (bout 138, the owner: "when I let go I expect it to drop ... when I load in,
// this should already be let go"): an end no hand holds lies on the neck, kRestShare of the
// way from where the game has it (by the game's riding fists) toward the bit (joints 46 and
// 56, ReinAnchor.h), and kRestDrop lower, by `weight` (0 to 1). Only the places move. Returns
// how many moved.
inline constexpr uint32_t kBits[2] = {46, 56};
inline constexpr float kRestShare = 0.35f;
inline constexpr float kRestDrop = 6.0f;  // cm

inline int RestEnds(float* joints, uint32_t count, const float weight[2]) {
    if (!joints || count != reinanchor::kHorseJoints) {
        return 0;
    }
    int moved = 0;
    for (int side = 0; side < 2; ++side) {
        const float w = std::fmin(1.0f, weight[side]);
        if (!(w > 0.0f)) {
            continue;
        }
        float* end = joints + reinanchor::kEnds[side] * 16 + 12;
        const float* bit = joints + kBits[side] * 16 + 12;
        float to[3];
        bool ok = true;
        for (int k = 0; k < 3; ++k) {
            to[k] = end[k] + (bit[k] - end[k]) * kRestShare - (k == 2 ? kRestDrop : 0.0f);
            ok = ok && std::isfinite(to[k]);
        }
        const float gap = std::sqrt((bit[0] - end[0]) * (bit[0] - end[0]) +
                                    (bit[1] - end[1]) * (bit[1] - end[1]) +
                                    (bit[2] - end[2]) * (bit[2] - end[2]));
        if (!ok || !(gap > 40.0f && gap < 200.0f)) {
            continue;  // not the bit of the recorded horse (107 cm ahead)
        }
        for (int k = 0; k < 3; ++k) {
            end[k] += (to[k] - end[k]) * w;
        }
        ++moved;
    }
    return moved;
}

}  // namespace tsv::reinfollow
