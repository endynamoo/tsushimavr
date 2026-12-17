#pragma once

// The hand on the kunai (kunai_pose.txt; the owner, 2026-12-17, bout 368: "the kunai are correct
// but we need poses for grabbing the kunai and holding the kunai"). Until now the hand that held
// kunai was simply OPEN (open_hand.txt), one or three of them. The kunai themselves do not move
// here: their places stay MultiHold.h KunaiPose's and CameraProbe.cpp HeldPlace's. No game code, so
// it is tested on its own (tests/kunai_hand_selftest.cpp, which also checks the defaults against
// the kunai's handles and rings on a hand of the game's proportions).
//
//   reach    the empty hand within `reach_cm` of the forearm's kunai, its grip about to take them
//            (not the sword's hilt beside them: the grab system's hover): the fingers open and shaped
//            to pinch, the thumb across from the index and middle
//   close    the grip pressed there: the fingers close as on one kunai, for at most `close_hold_ms`
//            until the take says so (then hold1) or not (then the player's own fist)
//   hold1    one kunai, in the fist: the fingers round its handle, the thumb along it
//   hold2    two, in the index-middle and middle-ring gaps: those fingers nearly straight and
//            spread, their sides on the handles, the little finger curled, the thumb across
//   hold3    three, one a gap: the four fingers so
//   release  let go (thrown or dropped): the fingers thrown open for `release_ms`, then the
//            player's own again
//
// Each change takes `ease_ms` (`grab_ms` to close, `open_ms` to let go), eased at both ends, from
// wherever the fingers are (Blend). With no kunai held or near the weight goes to 0 and the hand is
// the player's own again: the pose is laid over PoseHand's, and adds nothing at weight 0.
//
// Space. The hand's own frame (f, p, t): f along the fingers, p out of the palm, t toward the
// thumb's side, from the hand's joint (right: -X, -Y, +Z; left: +X, +Y, -Z), so one set of numbers
// serves both hands (only the right takes kunai today, TorsoGadgets.h HandTakes: hold1 fits its place
// for the handle; the left's, on the hilt's left place, is another). A finger: its three joints' bends (degrees from straight, + closes, as
// FingerPose.h's), and its spread (degrees toward the thumb's side from where the hand at rest has
// it, kRestSpread). The thumb: where its first bone points, `out` (degrees from f toward t) and
// `down` (toward the palm), `twist` about it, and its two outer bends.

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "game/FingerPose.h"
#include "game/MultiHold.h"

namespace tsv::kunaihand {

inline constexpr float kDegree = fingers::kDegree;
// The hand at rest (the skeleton's bind pose, rounded): each finger's way off f toward t, and the
// thumb's first bone (out, down) with its hinge (f, p, t).
inline constexpr float kRestSpread[4] = {14.0f, 6.0f, -3.0f, -10.0f};
inline constexpr float kRestOut = 40.0f;
inline constexpr float kRestDown = 25.0f;
inline constexpr float kRestHinge[3] = {-0.46f, 0.88f, -0.07f};

// index, middle, ring, little: bend 1, 2, 3, spread. The thumb: out, down, twist, bend 2, bend 3.
inline constexpr int kNumbers = 5;
struct Shape {
    float v[fingers::kFingers][kNumbers];
};
inline constexpr int Numbers(int finger) { return finger == fingers::kThumb ? 5 : 4; }

enum class Pose { None = -1, Reach = 0, Hold1, Hold2, Hold3, Release, Count };
inline constexpr int kPoses = static_cast<int>(Pose::Count);
inline const char* PoseName(Pose pose) {
    switch (pose) {
        case Pose::Reach: return "reach";
        case Pose::Hold1: return "hold1";
        case Pose::Hold2: return "hold2";
        case Pose::Hold3: return "hold3";
        case Pose::Release: return "release";
        default: return "none";
    }
}
inline const char* FingerName(int finger) {
    static const char* const kNames[fingers::kFingers] = {"index", "middle", "ring", "little", "thumb"};
    return finger >= 0 && finger < fingers::kFingers ? kNames[finger] : "?";
}

// The shipped shapes, fitted to the kunai's places on the hand at rest (its bones' lengths, a finger
// 0.8 cm thick, the mod's own kunai: its handle 0.85 and 9 cm long, its blade after it); the selftest
// keeps them so. Each on the right hand, 0.0 to 0.3 cm of air left where a finger holds:
//   reach    the tips of the index and middle 3 cm off the thumb's, the other two curled
//   hold1    the kunai lies across the palm as the katana's hilt does, its blade out past the
//            index: the middle, ring and little fingers go over it, round and under (they slant
//            toward the little finger's side, square to it), the index lies along the flat of the
//            blade's root, the thumb along the handle from under it
//   hold2,3  the handles run out 1.5 cm under the gaps between the knuckles, 12 degrees apart: the
//            fingers spread as they do and sink beside them, each touching the handle on either
//            side; the thumb across under the index's kunai, toward the next
inline constexpr Shape kDefaults[kPoses] = {
    {{{28, 36, 16, -2}, {32, 40, 18, 0}, {42, 48, 22, 0}, {50, 52, 24, 0}, {27, 32, 0, 13, 13}}},
    {{{20, 28, 10, 0}, {13, 51, 49, -19}, {20, 71, 65, -13}, {36, 61, 45, -3}, {-8, 20, 0, 10, -5}}},
    {{{1, 12, 7, 7}, {6, 13, 8, 2}, {3, 12, 8, -3}, {55, 65, 36, 0}, {15, 17, -2, 26, 25}}},
    {{{-1, 10, 6, 13}, {5, 12, 8, 8}, {2, 12, 7, 4}, {3, 13, 8, -6}, {15, 17, -2, 26, 25}}},
    {{{2, 6, 3, 5}, {2, 6, 3, 1}, {4, 8, 4, -3}, {6, 10, 5, -7}, {48, 15, 0, 2, 2}}},
};

struct Config {
    bool on = false;
    Shape shape[kPoses] = {};
    float reachCm = 16.0f;       // reach_cm 4..40: the palm this near the forearm's kunai (their handles
                                 // to their points): the reach; 1.25 times that ends it
    float easeMs = 100.0f;       // ease_ms 0..600: into the reach, between two holds, and back to the
                                 // player's own
    float grabMs = 80.0f;        // grab_ms 0..600: closing on the kunai
    float openMs = 50.0f;        // open_ms 0..600: the fingers opening at the release
    float releaseMs = 140.0f;    // release_ms 0..1000: how long the release pose lasts, its opening in it
    float closeHoldMs = 400.0f;  // close_hold_ms 0..2000: the grip's closing waits this long for the take
};

inline bool SameShape(const Shape& a, const Shape& b) { return std::memcmp(&a, &b, sizeof(Shape)) == 0; }
inline bool operator==(const Config& a, const Config& b) {
    for (int p = 0; p < kPoses; ++p) {
        if (!SameShape(a.shape[p], b.shape[p])) return false;
    }
    return a.on == b.on && a.reachCm == b.reachCm && a.easeMs == b.easeMs && a.grabMs == b.grabMs &&
           a.openMs == b.openMs && a.releaseMs == b.releaseMs && a.closeHoldMs == b.closeHoldMs;
}
inline bool operator!=(const Config& a, const Config& b) { return !(a == b); }

// kunai_pose.txt: there, the poses (the word `off`: none, the open hand as before); read live.
//   <pose>_<finger> <bend1> <bend2> <bend3> <spread>     pose reach hold1 hold2 hold3 release,
//                                                       finger index middle ring little
//   <pose>_thumb <out> <down> <twist> <bend2> <bend3>
// A line may stop early: the rest keep their defaults. A number out of -90..120 is left out too.
inline Config Parse(bool exists, const char* text) {
    Config c;
    c.on = exists && !multihold::HasWord(text, "off");
    for (int p = 0; p < kPoses; ++p) {
        c.shape[p] = kDefaults[p];
        for (int f = 0; f < fingers::kFingers; ++f) {
            char word[32] = {};
            std::snprintf(word, sizeof(word), "%s_%s", PoseName(static_cast<Pose>(p)), FingerName(f));
            float n[kNumbers] = {};
            const int got = multihold::WordNumbers(text, word, n, Numbers(f));
            for (int k = 0; k < got; ++k) {
                if (n[k] >= -90.0f && n[k] <= 120.0f) c.shape[p].v[f][k] = n[k];
            }
        }
    }
    const auto number = [&](const char* word, float least, float most, float* out) {
        float v = 0.0f;
        if (kunai::WordValue(text, word, &v) && v >= least && v <= most) *out = v;
    };
    number("reach_cm", 4.0f, 40.0f, &c.reachCm);
    number("ease_ms", 0.0f, 600.0f, &c.easeMs);
    number("grab_ms", 0.0f, 600.0f, &c.grabMs);
    number("open_ms", 0.0f, 600.0f, &c.openMs);
    number("release_ms", 0.0f, 1000.0f, &c.releaseMs);
    number("close_hold_ms", 0.0f, 2000.0f, &c.closeHoldMs);
    return c;
}

// ---------------------------------------------------------------------------------------
// Which pose, and how far it is in.

struct Input {
    bool empty = false;    // the hand holds nothing (no weapon, rein, bow or gadget)
    float cm = -1.0f;      // from its palm to the forearm's kunai (-1: none there, or not its to take)
    bool grip = false;     // its grip is held
    int hover = 1;         // what a grip would take now (the grab system's hover): 1 the kunai (or the
                           // grab system does not say), 0 nothing, -1 another thing
    int held = 0;          // kunai in it
};

struct Output {
    Pose pose = Pose::None;  // the one it goes to (None: the player's own)
    bool changed = false;    // `pose` is new this time
    bool closing = false;    // Hold1 before the take (the grip pressed at the kunai)
    float weight = 0.0f;     // 0 the player's own hand, 1 ours
    Shape shape = {};
};

inline constexpr float kLeaveShare = 1.25f;  // the reach ends this many times reach_cm away

class Hand {
public:
    // A `dt` (s) that is not 0 to 0.5 moves nothing on.
    Output Update(const Config& c, const Input& in, float dt) {
        const bool sane = dt >= 0.0f && dt <= 0.5f;
        const float ms = sane ? dt * 1000.0f : 0.0f;
        since_ += ms;
        const bool wasClosing = closing_;
        const Pose next = Next(c, in);
        Output out;
        out.changed = next != goal_ || closing_ != wasClosing;
        if (next != goal_) {
            since_ = 0.0f;
            if (next != Pose::None) {
                from_ = now_;
                to_ = next;
                step_ = 0.0f;
                over_ = next == Pose::Release                              ? c.openMs
                        : next == Pose::Hold1 && goal_ != Pose::Hold2 &&
                                  goal_ != Pose::Hold3                     ? c.grabMs
                                                                           : c.easeMs;
            } else {
                over_ = c.easeMs;
            }
            goal_ = next;
        }
        const float by = over_ > 0.5f ? ms / over_ : (sane ? 1.0f : 0.0f);
        if (to_ != Pose::None) {
            if (!(in_ > 0.0f)) step_ = 1.0f;  // nothing of ours to come from
            step_ = std::fmin(1.0f, step_ + by);
            const Shape& to = c.shape[static_cast<int>(to_)];  // live: a changed word shows at once
            const float u = multihold::Ease(step_);
            for (int f = 0; f < fingers::kFingers; ++f) {
                for (int k = 0; k < kNumbers; ++k) {
                    now_.v[f][k] = from_.v[f][k] + (to.v[f][k] - from_.v[f][k]) * u;
                }
            }
        }
        in_ = goal_ != Pose::None ? std::fmin(1.0f, in_ + by) : std::fmax(0.0f, in_ - by);
        out.pose = goal_;
        out.closing = closing_;
        out.weight = multihold::Ease(in_);
        out.shape = now_;
        return out;
    }

private:
    Pose Next(const Config& c, const Input& in) {
        closing_ = closing_ && in.held == 0;
        if (!c.on) {
            closing_ = false;
            return Pose::None;
        }
        if (in.held > 0) {
            return in.held == 1 ? Pose::Hold1 : in.held == 2 ? Pose::Hold2 : Pose::Hold3;
        }
        const bool held = !closing_ && (goal_ == Pose::Hold1 || goal_ == Pose::Hold2 || goal_ == Pose::Hold3);
        if (held) return Pose::Release;
        if (goal_ == Pose::Release && since_ < c.releaseMs && !in.grip) return Pose::Release;
        if (closing_) {
            // The grip's closing: the take takes over, or it was none.
            if (in.empty && in.grip && since_ < c.closeHoldMs) return Pose::Hold1;
            closing_ = false;
            return Pose::None;
        }
        const bool was = goal_ == Pose::Reach;
        const bool near_ = in.empty && in.cm >= 0.0f && in.cm <= c.reachCm * (was ? kLeaveShare : 1.0f) &&
                           in.hover >= (was ? 0 : 1);
        if (!near_) return Pose::None;
        if (in.grip) {
            if (!was) return Pose::None;  // a fist that comes to the forearm stays a fist
            closing_ = true;
            return Pose::Hold1;
        }
        return Pose::Reach;
    }

    Pose goal_ = Pose::None;  // where it goes
    Pose to_ = Pose::None;    // the last pose of ours (kept while the weight goes out)
    bool closing_ = false;
    float since_ = 0.0f;      // ms in `goal_`
    float over_ = 100.0f;     // ms this change takes
    float step_ = 1.0f;       // from_ to to_
    float in_ = 0.0f;
    Shape from_ = {}, now_ = {};
};

// ---------------------------------------------------------------------------------------
// The joints.

// The hand's f, p and t (model space) from its joint's matrix.
inline void HandFrame(const float* hand, int side, float f[3], float p[3], float t[3]) {
    const float s = side == 0 ? 1.0f : -1.0f;
    for (int k = 0; k < 3; ++k) {
        f[k] = s * hand[k];
        p[k] = s * hand[4 + k];
        t[k] = -s * hand[8 + k];
    }
}

// The thumb's first bone and its hinge (f, p, t; the right hand's hinge) for `out`, `down`, `twist`.
inline void ThumbBase(float out, float down, float twist, float along[3], float hinge[3]) {
    const auto way = [](float o, float d, float v[3]) {
        v[0] = std::cos(d * kDegree) * std::cos(o * kDegree);
        v[1] = std::sin(d * kDegree);
        v[2] = std::cos(d * kDegree) * std::sin(o * kDegree);
    };
    float rest[3], axis[3], swung[3];
    way(kRestOut, kRestDown, rest);
    way(out, down, along);
    nativearms::Cross(rest, along, axis);
    const float s = std::sqrt(nativearms::Dot(axis, axis));
    std::memcpy(swung, kRestHinge, sizeof(swung));
    if (nativearms::Normalize(axis)) {
        nativespine::RotateAround(axis, std::atan2(s, nativearms::Dot(rest, along)), kRestHinge, swung);
    }
    nativespine::RotateAround(along, twist * kDegree, swung, hinge);
}

// The hand's fingers moved `weight` (0 to 1) of the way from where they are (the game's, or what
// PoseHand made of them) to `shape`. `joints`: his joints from the first (row-vector matrices).
// Returns whether it moved any.
inline bool Apply(float* joints, int side, const Shape& shape, float weight) {
    const float w = weight > 0.0f ? std::fmin(1.0f, weight) : 0.0f;  // not NAN
    if (!(w > 0.0f)) return false;
    const uint32_t hand = fingers::kHands[side];
    float f[3], p[3], t[3], up[3];
    HandFrame(joints + hand * 16, side, f, p, t);
    nativearms::Cross(f, t, up);
    if (!nativearms::Normalize(up)) return false;
    const float mirror = side == 0 ? -1.0f : 1.0f;  // a hinge (an axial vector) in the left hand
    bool changed = false;
    for (int i = 0; i < fingers::kFingers; ++i) {
        fingers::Finger finger;
        if (!fingers::Read(joints, side, i, &finger)) continue;
        const float* v = shape.v[i];
        float bend[3];
        if (i == fingers::kThumb) {
            // Its base, as PoseHand's: from one frame of its first bone and hinge to the other.
            float along[3], hinge[3], to[3], axis[3];
            ThumbBase(v[0], v[1], v[2], along, hinge);
            for (int k = 0; k < 3; ++k) {
                const float now = finger.joint[2][k] - finger.joint[1][k];
                to[k] = now;
                axis[k] = finger.axis[0][k];
            }
            float from[3] = {to[0], to[1], to[2]};
            if (!nativearms::Normalize(from)) continue;
            for (int k = 0; k < 3; ++k) {
                to[k] = from[k] * (1.0f - w) + (along[0] * f[k] + along[1] * p[k] + along[2] * t[k]) * w;
                axis[k] = axis[k] * (1.0f - w) +
                          mirror * (hinge[0] * f[k] + hinge[1] * p[k] + hinge[2] * t[k]) * w;
            }
            nativearms::Basis a, b;
            if (nativearms::MakeBasis(from, finger.axis[0], &a) && nativearms::MakeBasis(to, axis, &b)) {
                for (int j = 1; j < 4; ++j) {
                    float* m = joints + (hand + fingers::kChain[i][j]) * 16;
                    const float off[3] = {m[12] - finger.joint[1][0], m[13] - finger.joint[1][1],
                                          m[14] - finger.joint[1][2]};
                    float r[4][3];
                    for (int row = 0; row < 3; ++row) nativearms::Turn(a, b, m + row * 4, r[row]);
                    nativearms::Turn(a, b, off, r[3]);
                    for (int k = 0; k < 3; ++k) {
                        for (int row = 0; row < 3; ++row) m[row * 4 + k] = r[row][k];
                        m[12 + k] = finger.joint[1][k] + r[3][k];
                    }
                }
                changed = true;
            }
            if (!fingers::Read(joints, side, i, &finger)) continue;
            bend[0] = finger.bend[0];  // its base has its whole direction
            bend[1] = v[3] * kDegree;
            bend[2] = v[4] * kDegree;
        } else {
            // Its spread, by its hinge (square to the finger however far it is bent).
            const float hf = mirror * nativearms::Dot(finger.axis[0], f);
            const float ht = mirror * nativearms::Dot(finger.axis[0], t);
            if (hf * hf + ht * ht > 0.04f) {
                const float now = std::atan2(-hf, ht);
                const float turn = ((kRestSpread[i] + v[3]) * kDegree - now) * w;
                for (int j = 1; j < 4; ++j) {
                    nativelegs::Swing(joints + (hand + fingers::kChain[i][j]) * 16, up, turn,
                                      finger.joint[1], finger.joint[1]);
                }
                if (!fingers::Read(joints, side, i, &finger)) continue;
            }
            for (int k = 0; k < 3; ++k) bend[k] = v[k] * kDegree;
        }
        float turn[3];
        for (int k = 0; k < 3; ++k) turn[k] = (bend[k] - finger.bend[k]) * w;
        fingers::ApplyTurns(joints, side, i, finger, turn);
        changed = true;
    }
    return changed;
}

}  // namespace tsv::kunaihand
