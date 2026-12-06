#pragma once

// The nocked arrow (vr_bow.txt's 7th number 3, the default). The owner after bout 103:
// "Arrow needs an animation like we did for the sheathe, we lock it in and pull it through
// motion controls and a animation plays to represent the range. Tip of the arrow should sit
// between top 2 fingers on the opposite hand. Arrow straight with some pivot. Aim from arrow
// head so pivot counts as well." No game code here, so it is tested on its own
// (tests/arrow_nock_selftest.cpp).
//
//   lock in  when the arrow is nocked (BowGrips.h: the hands within 20 cm), it leaves the
//            game's grip in the right hand and swings onto its line in 0.25 s, eased at both
//            ends, as the sword lines up with the scabbard's mouth (NativeDraw.h, kLineUp).
//            The string's middle eases onto the nock in the same time
//   the line from the nock (where the right index and middle fingers hook the string,
//            ArrowHand.h; the right index knuckle with the game's fingers, as the old
//            knuckles' line had it) through the rest: between the bow hand's index and middle
//            fingers, halfway along their first bones (RestPoint). The arrow is straight on it
//   pivot    the line may turn about the rest, away from the bow's own line, by at most 12
//            degrees, the last quarter of that eased (SoftLimit). Further out, the arrow stays
//            at the limit and the nock is shown where the hand is along that line
//   anchors  however much of the arms the game's animation poses (BowAnim.h), the arrow is
//            solved from the posed hands each image, after the arms: its nock at the draw
//            hand, its front on the rest, its length on the line between (SolveArrow). It is
//            never mixed with where the game's own pose holds it (bout 198: "the front of
//            the arrow lost its anchor" while it was laid only by the player's share). A hand
//            drawn further back than the arrow reaches slides it forward, its front on the
//            rest (Reach, learned from the game's own full draw)
//   pull     the string's middle follows the nock along the line, and the bow's own skeleton
//            goes from its pose at rest to its pose at the game's full draw as far as the
//            string is pulled (BowBend, DrawShare): the game's own draw, played by the hand
//            and not by its clock. After a shot the string goes back in 40 ms, and after a
//            let-down in 150 ms, eased (Follow): it never jumps
//   aim      the arrow's line, so the pivot counts; the arrow is launched from the rest
//
// The game's draw is still RT, held past 20 cm (BowGrips.h): the game only knows drawn or
// not, so the range is shown by the bow, the string and the arrow, which follow the hand.
//
// Which way the arrow (joint 637) and the bow's line (joint 639) point in their own joints'
// frames is not known from the game's files. Both are learned from the game's own pose while
// it draws (AxisFinder): the arrow lies from the right hand to the bow then. Until the game's
// first draw of a session has taught them, the arrow is not laid and the line is not limited.
//
// Space: Jin's model space or the world, cm; joint matrices are row vectors with the place
// at 12 to 14, as everywhere in the mod.

#include <cmath>
#include <cstdint>
#include <cstring>
#include <initializer_list>

#include "game/NativeDraw.h"

namespace tsv::arrownock {

inline constexpr float kDegree = 0.0174532925f;
inline constexpr float kPivot = 12.0f;        // degrees, the default (bow_grips.txt's 9th number)
inline constexpr float kKnee = 0.25f;         // the share of the limit that is eased
inline constexpr float kShortLine = 4.0f;     // cm: a nock nearer the rest lies on the bow's line
inline constexpr float kLockTime = 0.04f;     // s to swing onto the line: at once (the owner, bout 200: "notch in its place" in the string radius)
inline constexpr float kUnlockTime = 0.2f;    // s back to the game's grip, the arrow still held
inline constexpr float kLooseTime = 0.04f;    // s for the string to go back after a shot
inline constexpr float kLetDownTime = 0.15f;  // s after a let-down

inline float Dot(const float a[3], const float b[3]) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

inline float Length(const float v[3]) { return std::sqrt(Dot(v, v)); }

inline void Cross(const float a[3], const float b[3], float out[3]) {
    const float c[3] = {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2],
                        a[0] * b[1] - a[1] * b[0]};
    std::memcpy(out, c, sizeof(c));
}

inline bool Normalize(float v[3]) {
    const float size = Length(v);
    if (!(size > 1.0e-6f) || !std::isfinite(size)) {
        return false;
    }
    for (int k = 0; k < 3; ++k) {
        v[k] /= size;
    }
    return true;
}

inline bool Finite(const float v[3]) {
    return std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]);
}

// A direction given in a joint's own frame, in the space the joint is in.
inline void FromJoint(const float joint[16], const float local[3], float out[3]) {
    for (int k = 0; k < 3; ++k) {
        out[k] = local[0] * joint[k] + local[1] * joint[4 + k] + local[2] * joint[8 + k];
    }
}

// A direction in the space a joint is in, in that joint's own frame.
inline void IntoJoint(const float joint[16], const float dir[3], float out[3]) {
    const float local[3] = {Dot(dir, joint), Dot(dir, joint + 4), Dot(dir, joint + 8)};
    std::memcpy(out, local, sizeof(local));
}

// `v` turned by `angle` (radians) about the unit vector `axis`, counter-clockwise.
inline void Rotate(const float axis[3], float angle, const float v[3], float out[3]) {
    const float c = std::cos(angle), s = std::sin(angle);
    const float along = Dot(axis, v) * (1.0f - c);
    float cross[3];
    Cross(axis, v, cross);
    for (int k = 0; k < 3; ++k) {
        out[k] = v[k] * c + cross[k] * s + axis[k] * along;
    }
}

// ---------------------------------------------------------------------------------------
// The rest.

// Where the arrow rests on the bow hand: between its index and middle fingers, halfway along
// their first bones. `index` and `middle` are each finger's base joint (the knuckle) and the
// one after it, as posed. With the fingers round the grip, that is the gap the owner wants the
// arrow in, and not the top of the index knuckle, where the old line had it. False for a
// finger that is not a finger: a bone that is not 1 to 8 cm long, fingers more than 6 cm
// apart, or anything not a number.
inline bool RestPoint(const float index[2][3], const float middle[2][3], float out[3]) {
    const float* const points[4] = {index[0], index[1], middle[0], middle[1]};
    for (const float* p : points) {
        if (!Finite(p)) {
            return false;
        }
    }
    float bone[3], apart[3];
    for (const auto* finger : {index, middle}) {
        for (int k = 0; k < 3; ++k) {
            bone[k] = finger[1][k] - finger[0][k];
        }
        const float length = Length(bone);
        if (!(length >= 1.0f && length <= 8.0f)) {
            return false;
        }
    }
    for (int k = 0; k < 3; ++k) {
        apart[k] = middle[0][k] - index[0][k];
    }
    if (!(Length(apart) <= 6.0f)) {
        return false;
    }
    for (int k = 0; k < 3; ++k) {
        out[k] = 0.25f * (index[0][k] + index[1][k] + middle[0][k] + middle[1][k]);
    }
    return true;
}

// The arrow's head a little to the right of the rest (the owner after bout 106: "the front
// of the arrow head should be a little more to the right (and opposite for left handed
// mode)"): this far, level, to the right of the bow's line. A left-handed bow (in the right
// hand; not built yet) takes it to the left: kRestSide -1.
inline constexpr float kRestRight = 5.0f;  // cm (bout 108: "3 more cm right")
inline constexpr float kRestSide = 1.0f;   // +1 the bow in the left hand, -1 in the right

// `rest` moved kRestRight to the side of the bow's line (`forward`, unit; `up` his up).
inline void ShiftRest(const float forward[3], const float up[3], float rest[3]) {
    float right[3];
    Cross(forward, up, right);  // forward x up is his right when up is up
    const float length = Length(right);
    if (!(length > 1.0e-3f)) {
        return;  // straight up or down: no side
    }
    for (int k = 0; k < 3; ++k) {
        rest[k] += kRestSide * kRestRight * right[k] / length;
    }
}

// ---------------------------------------------------------------------------------------
// The line and its pivot.

// How far off the bow's line the arrow may be when the hand's own line is `angle` off it
// (radians): the same up to 3/4 of `limit`, then eased onto `limit`, which it reaches at 5/4
// of it, and `limit` beyond. The ease is the parabola that meets both lines with their slopes,
// so the aim never has a corner that a hand could feel. A limit of 0 (or not a number) keeps
// the arrow on the bow's line.
inline float SoftLimit(float angle, float limit) {
    if (!(limit > 0.0f)) {
        return 0.0f;
    }
    if (!(angle > 0.0f)) {
        return 0.0f;
    }
    const float knee = limit * kKnee;
    if (angle <= limit - knee) {
        return angle;
    }
    if (angle >= limit + knee) {
        return limit;
    }
    const float over = angle - (limit - knee);
    return angle - over * over / (4.0f * knee);
}

struct Line {
    float dir[3] = {};     // unit, from the nock through the rest: where the arrow flies
    float nock[3] = {};    // where the nock is: the hand, or where it is along a limited line
    float depth = 0.0f;    // cm from the nock to the rest along the line: the draw, never
                           // below 0 (a hand in front of the bow: `front`, the nock on the rest)
    float off = 0.0f;      // radians the hand's own line is off the bow's (0 if not known)
    float pivot = 0.0f;    // radians the arrow is off the bow's line, after the limit
    bool limited = false;  // the hand's line is past where the limit starts to ease
    bool onBow = false;    // the bow's line was known
    bool shortLine = false;  // the nock was within kShortLine of the rest: on the bow's line
    bool front = false;    // the hand was in front of the rest along the line: drawn 0
};

// The arrow from the nock `hand` through `rest`, turned toward the bow's own line `bow` (a
// direction, or null when it is not known) so that it is at most `limit` radians off it
// (SoftLimit). Without the bow's line, the hand's own. False when there is no line: a hand on
// the rest with no bow's line, or anything not a number.
inline bool Pivot(const float rest[3], const float hand[3], const float* bow, float limit,
                  Line* out) {
    Line line;
    float forward[3] = {};
    if (bow) {
        std::memcpy(forward, bow, sizeof(forward));
        line.onBow = Normalize(forward);
    }
    if (!Finite(rest) || !Finite(hand)) {
        return false;
    }
    float raw[3] = {rest[0] - hand[0], rest[1] - hand[1], rest[2] - hand[2]};
    const float size = Length(raw);
    if (!(size >= kShortLine)) {
        if (!line.onBow) {
            return false;
        }
        line.shortLine = true;
        std::memcpy(line.dir, forward, sizeof(forward));
    } else {
        for (int k = 0; k < 3; ++k) {
            raw[k] /= size;
        }
        std::memcpy(line.dir, raw, sizeof(raw));
        if (line.onBow) {
            const float c = std::fmax(-1.0f, std::fmin(1.0f, Dot(raw, forward)));
            line.off = std::acos(c);
            line.pivot = SoftLimit(line.off, limit);
            line.limited = limit >= 0.0f && line.off > limit * (1.0f - kKnee);
            // The direction `pivot` from the bow's line toward the hand's, in their plane.
            float toward[3] = {raw[0] - forward[0] * c, raw[1] - forward[1] * c,
                               raw[2] - forward[2] * c};
            if (!Normalize(toward)) {
                // Along the bow's line, or the hand in front of the bow: the bow's line.
                line.pivot = 0.0f;
                std::memcpy(line.dir, forward, sizeof(forward));
            } else if (line.pivot < line.off) {
                const float cp = std::cos(line.pivot), sp = std::sin(line.pivot);
                for (int k = 0; k < 3; ++k) {
                    line.dir[k] = forward[k] * cp + toward[k] * sp;
                }
                Normalize(line.dir);
            }
        }
    }
    const float back[3] = {rest[0] - hand[0], rest[1] - hand[1], rest[2] - hand[2]};
    line.depth = Dot(back, line.dir);
    // A hand in front of the bow draws nothing (bout 193: "drawn -21 cm along its line", the
    // arrow shown backward through the bow): the nock stays on the rest until the hand is back
    // behind it, and the line is measured afresh from there each image.
    if (line.depth < 0.0f) {
        line.front = true;
        line.depth = 0.0f;
    }
    for (int k = 0; k < 3; ++k) {
        line.nock[k] = rest[k] - line.dir[k] * line.depth;
    }
    *out = line;
    return true;
}

// How far the hand's line is off the bow's, as a pitch (positive: the hand's line points
// higher) and a heading (positive: further left, counter-clockwise about +Z), radians. Z is up
// in Jin's model space and in the world. For the log: where the player holds the draw against
// the bow, to set the limit or see a wrong bow's line.
inline void OffParts(const float hand[3], const float bow[3], float* rise, float* side) {
    float h[3] = {hand[0], hand[1], hand[2]}, f[3] = {bow[0], bow[1], bow[2]};
    *rise = *side = 0.0f;
    if (!Normalize(h) || !Normalize(f)) {
        return;
    }
    *rise = std::asin(std::fmax(-1.0f, std::fmin(1.0f, h[2]))) -
            std::asin(std::fmax(-1.0f, std::fmin(1.0f, f[2])));
    const float turn = std::atan2(h[1], h[0]) - std::atan2(f[1], f[0]);
    *side = std::atan2(std::sin(turn), std::cos(turn));
}

// ---------------------------------------------------------------------------------------
// Learning the arrow's and the bow's lines from the game's own draw.

// A direction in a joint's own frame, learned from samples given in the space the joint is
// in. Known after kSamples. Then it is the nearest of the joint's six axes when the average
// is within kSnap of one: things are made along an axis, and each sample is a few cm off the
// line at each end (the arrow's joint is in the palm and the bow's on its grip, not on the
// arrow), which is up to about 9 degrees over the 60 cm of a draw. Otherwise the average.
class AxisFinder {
public:
    static constexpr int kSamples = 20;
    static constexpr float kSnap = 15.0f * kDegree;

    // `dir` a direction in the same space as `joint`, which must be rigid.
    bool Add(const float joint[16], const float dir[3]) {
        float d[3] = {dir[0], dir[1], dir[2]};
        if (!nativesword::Rigid(joint) || !Normalize(d)) {
            return false;
        }
        float local[3];
        IntoJoint(joint, d, local);
        for (int k = 0; k < 3; ++k) {
            sum_[k] += local[k];
        }
        ++samples_;
        return true;
    }

    bool Known() const {
        float axis[3];
        return Axis(axis, nullptr, nullptr);
    }

    // The direction (unit, in the joint's frame); `off` how far the average is from it
    // (radians), `snapped` whether it is one of the joint's axes.
    bool Axis(float out[3], float* off, bool* snapped) const {
        float mean[3] = {static_cast<float>(sum_[0]), static_cast<float>(sum_[1]),
                         static_cast<float>(sum_[2])};
        if (samples_ < kSamples || !Normalize(mean)) {
            return false;
        }
        int best = 0;
        for (int k = 1; k < 3; ++k) {
            best = std::fabs(mean[k]) > std::fabs(mean[best]) ? k : best;
        }
        const float c = std::fabs(mean[best]);
        const bool snap = c >= std::cos(kSnap);
        if (snap) {
            out[0] = out[1] = out[2] = 0.0f;
            out[best] = mean[best] > 0.0f ? 1.0f : -1.0f;
        } else {
            std::memcpy(out, mean, sizeof(mean));
        }
        if (off) {
            *off = std::acos(std::fmin(1.0f, c));
        }
        if (snapped) {
            *snapped = snap;
        }
        return true;
    }

    int samples() const { return samples_; }
    void Reset() { *this = AxisFinder(); }

private:
    double sum_[3] = {};
    int samples_ = 0;
};

// The game's own draw is far enough along to learn from: its right hand's thing (the arrow)
// at least this far from the bow (cm), and RT down this long (ms).
inline constexpr float kLearnApart = 35.0f;
inline constexpr uint64_t kLearnAfterMs = 300;

// ---------------------------------------------------------------------------------------
// The arrow laid on the line.

// The arrow's joint as the hand holds it (`held`), laid on `line`: turned the short way so
// that its length (`axis`, toward the tip, in its own frame) is along the line, and moved so
// that its point nearest the nock `hand` is on the line's nock. Its roll about its length is
// the hand's. False for a joint that is not rigid or an axis that is not one.
inline bool LayArrow(const float held[16], const float axis[3], const float hand[3],
                     const Line& line, float out[16]) {
    float a[3];
    FromJoint(held, axis, a);
    if (!nativesword::Rigid(held) || !Normalize(a) || !Finite(hand)) {
        return false;
    }
    const float from[3] = {hand[0] - held[12], hand[1] - held[13], hand[2] - held[14]};
    const float s = Dot(from, a);  // the arrow's point nearest the hand, from its joint
    float result[16];
    std::memcpy(result, held, sizeof(result));  // keeps the last column
    const float c = std::fmax(-1.0f, std::fmin(1.0f, Dot(a, line.dir)));
    float turn[3];
    Cross(a, line.dir, turn);
    float angle = std::atan2(Length(turn), c);
    if (!Normalize(turn)) {
        if (c > 0.0f) {
            angle = 0.0f;
        } else {
            // Opposite ways: half a turn about any line across the arrow.
            const float* across = std::fabs(Dot(held, a)) < 0.9f ? held : held + 4;
            const float along = Dot(across, a);
            for (int k = 0; k < 3; ++k) {
                turn[k] = across[k] - a[k] * along;
            }
            Normalize(turn);
            angle = 3.14159265f;
        }
    }
    for (int row = 0; row < 3; ++row) {
        Rotate(turn, angle, held + row * 4, result + row * 4);
    }
    for (int k = 0; k < 3; ++k) {
        result[12 + k] = line.nock[k] - line.dir[k] * s;
    }
    std::memcpy(out, result, sizeof(result));
    return true;
}

// How far the arrow's front reaches ahead of its joint (cm, along its length): learned from
// the game's own draw, where the arrow lies from the right hand over the bow, as the furthest
// the bow's grip (joint 639) has been along the arrow from the arrow's joint. At the game's
// full draw that is where its head sits on the bow, so the arrow reaches at least that far.
// Known after kSamples samples within kLearnApart to kMostReach.
class Reach {
public:
    static constexpr int kSamples = 10;
    static constexpr float kMostReach = 120.0f;  // cm: further is not the arrow over the bow

    // `arrow` the arrow's joint (rigid), `axis` its length in its own frame (toward the tip,
    // unit), `bow` where the bow's grip is: all in one space.
    bool Add(const float arrow[16], const float axis[3], const float bow[3]) {
        float a[3];
        FromJoint(arrow, axis, a);
        if (!nativesword::Rigid(arrow) || !Normalize(a) || !Finite(bow)) {
            return false;
        }
        const float to[3] = {bow[0] - arrow[12], bow[1] - arrow[13], bow[2] - arrow[14]};
        const float along = Dot(to, a);
        if (!(along >= kLearnApart && along <= kMostReach)) {
            return false;
        }
        most_ = std::fmax(most_, along);
        ++samples_;
        return true;
    }

    bool Known() const { return samples_ >= kSamples; }
    float value() const { return Known() ? most_ : 0.0f; }
    int samples() const { return samples_; }

private:
    float most_ = 0.0f;
    int samples_ = 0;
};

// Until the game's own draw has taught them (AxisFinder, Reach), what it has taught in every
// session so far (12 sessions, bouts 1xx-201): the arrow along its joint's +X (the game's
// line 5.9 to 6.1 deg off it), the bow's line along its joint's +X (4.1 deg off), and the
// front at least 72.4 to 72.8 cm ahead of the arrow's joint. Bout 201 (the owner: "one
// instance where it was late to attach the arrow head"): the first nock of a session was
// nocked before the game's first draw, so it pivoted freely and was not laid on its line.
// With these the first nock is laid at once; what is learned replaces them.
inline constexpr float kArrowAxis[3] = {1.0f, 0.0f, 0.0f};
inline constexpr float kBowAxis[3] = {1.0f, 0.0f, 0.0f};
inline constexpr float kArrowReach = 72.0f;

// The learned direction, or `fallback` (unit, in the joint's frame) until it is known.
// Returns whether it was learned.
inline bool AxisOr(const AxisFinder& finder, const float fallback[3], float out[3]) {
    if (finder.Axis(out, nullptr, nullptr)) {
        return true;
    }
    for (int k = 0; k < 3; ++k) {
        out[k] = fallback[k];
    }
    return false;
}

// The learned reach, or kArrowReach until it is known.
inline float ReachOr(const Reach& reach) {
    return reach.Known() ? reach.value() : kArrowReach;
}

// The nocked arrow solved from its two anchors, whatever posed the arms (the player's hands,
// the game's animation, or both; BowAnim.h): its nock at the draw hand (`hand`, the right index
// knuckle, on `line`'s nock), its length along `line` (from the nock through `rest`), and its
// front on the rest. LayArrow does the first two; when the hand is drawn further back than the
// arrow reaches (`reach` cm ahead of its joint, Reach; 0 or less: not known), the arrow slides
// forward along the line until its front is on the rest, so it never falls off the bow behind
// the bow hand. `slid` gets how far (cm, 0 none). Only `held`'s roll about its length and where
// it is gripped along it are kept: the arrow's place and line come from the anchors alone.
// False, `out` untouched, as LayArrow.
inline bool SolveArrow(const float held[16], const float axis[3], const float hand[3],
                       const float rest[3], const Line& line, float reach, float out[16],
                       float* slid) {
    float laid[16];
    if (!LayArrow(held, axis, hand, line, laid) || !Finite(rest)) {
        return false;
    }
    float moved = 0.0f;
    if (reach > 0.0f && std::isfinite(reach)) {
        const float to[3] = {rest[0] - laid[12], rest[1] - laid[13], rest[2] - laid[14]};
        const float behind = Dot(to, line.dir) - reach;  // how far the front is short of it
        if (behind > 0.0f) {
            moved = behind;
            for (int k = 0; k < 3; ++k) {
                laid[12 + k] += line.dir[k] * moved;
            }
        }
    }
    std::memcpy(out, laid, sizeof(laid));
    if (slid) {
        *slid = moved;
    }
    return true;
}

// ---------------------------------------------------------------------------------------
// The eases.

inline float Smooth(float t) {
    const float u = std::fmax(0.0f, std::fmin(1.0f, t));
    return u * u * (3.0f - 2.0f * u);
}

// How far the arrow is on its line: 0 in the game's grip in the right hand, 1 on the line. It
// swings on in kLockTime and off in kUnlockTime, eased at both ends, as the sword lines up with
// the scabbard. An arrow that has left the hand (shot, let down or put back in the quiver) is
// off at once: there is nothing to swing. A `dt` that is not 0 to 0.5 s changes nothing.
class Lock {
public:
    float Update(bool nocked, bool inHand, float dt) {
        if (!inHand) {
            time_ = 0.0f;
        } else if (dt >= 0.0f && dt <= 0.5f) {
            time_ = nocked ? std::fmin(1.0f, time_ + dt / kLockTime)
                           : std::fmax(0.0f, time_ - dt / kUnlockTime);
        }
        return share();
    }

    float share() const { return Smooth(time_); }
    bool on() const { return time_ >= 1.0f; }

private:
    float time_ = 0.0f;
};

// A value that follows its goal: `1 - e^(-dt/time)` of the way each update, and at once for a
// time of 0. Within 0.001 of the goal it is the goal. A `dt` that is not 0 to 0.5 s takes it
// to the goal: after a pause there is nothing to ease.
class Follow {
public:
    float Update(float goal, float dt, float time) {
        if (!std::isfinite(goal)) {
            return value_;
        }
        if (!(time > 0.0f) || !(dt >= 0.0f) || dt > 0.5f) {
            value_ = goal;
        } else {
            value_ += (goal - value_) * (1.0f - std::exp(-dt / time));
            if (std::fabs(goal - value_) < 0.001f) {
                value_ = goal;
            }
        }
        return value_;
    }

    float value() const { return value_; }

private:
    float value_ = 0.0f;
};

// ---------------------------------------------------------------------------------------
// The draw's range.

// How far the bow is drawn, 0 to 1: the string's pull (cm from where it rests) over how far the
// game's own full draw pulls it, eased at both ends so that the limbs start and settle gently.
// Rises with the pull, 0 at none, 1 at the game's full draw and past it; 0 while the game's full
// draw is not known.
inline float DrawShare(float pull, float full) {
    if (!(full > 1.0f) || !(pull > 0.0f)) {
        return 0.0f;
    }
    return Smooth(pull / full);
}

// The bow's own skeleton as the game poses it at rest and at its full draw, each taken from the
// game's pose (read before the mod writes anything). Then the bow is posed by the hand: each
// joint between the two by DrawShare, and the string's middle (and any joint that the game's
// draw moves almost as far, such as the other half of the string) where the hand pulls it.
class BowBend {
public:
    static constexpr int kMax = 64;
    static constexpr uint64_t kSettleMs = 800;  // the game's draw or its let-go has ended
    static constexpr float kFound = 5.0f;       // cm the string must move: a draw
    static constexpr float kString = 0.8f;      // of the string's move: also the string

    // Each pose of the bow: `matrices` as the game posed them, 16 floats a joint; `drawn`
    // while the game draws (RT down); `now` ms.
    void Update(const float* matrices, int count, bool drawn, uint64_t now) {
        if (count <= 0 || count > kMax) {
            return;
        }
        if (count != count_) {
            *this = BowBend();
            count_ = count;
            since_ = now;
            drawn_ = drawn;
        }
        if (drawn != drawn_) {
            drawn_ = drawn;
            since_ = now;
        }
        if (!drawn) {
            if (now - since_ >= kSettleMs) {
                std::memcpy(rest_, matrices, sizeof(float) * 16 * count);
                rested_ = true;
            }
            return;
        }
        if (!rested_) {
            return;
        }
        // The most drawn image of any draw so far.
        int best = -1;
        float most = 0.0f, moved[kMax] = {};
        for (int j = 0; j < count; ++j) {
            const float* m = matrices + j * 16;
            const float d[3] = {m[12] - rest_[j][12], m[13] - rest_[j][13], m[14] - rest_[j][14]};
            moved[j] = Length(d);
            if (!std::isfinite(moved[j])) {
                return;
            }
            if (moved[j] > most) {
                most = moved[j];
                best = j;
            }
        }
        if (best >= 0 && most >= kFound && most > most_) {
            most_ = most;
            string_ = best;
            std::memcpy(full_, matrices, sizeof(float) * 16 * count);
            std::memcpy(moved_, moved, sizeof(moved));
        }
    }

    bool Ready() const { return rested_ && string_ >= 0; }
    int count() const { return count_; }
    int string() const { return string_; }
    float Full(int string) const {
        return string >= 0 && string < count_ ? moved_[string] : 0.0f;
    }
    float Moved(int joint) const { return joint >= 0 && joint < count_ ? moved_[joint] : 0.0f; }

    // Whether `joint` moves with the string whose middle is `string`.
    bool IsString(int joint, int string) const {
        return joint >= 0 && joint < count_ && string >= 0 && string < count_ &&
               moved_[string] > 0.0f && moved_[joint] >= kString * moved_[string];
    }

    // Where a joint rests, or false.
    bool Rest(int joint, float out[3]) const {
        if (!rested_ || joint < 0 || joint >= count_) {
            return false;
        }
        std::memcpy(out, rest_[joint] + 12, 3 * sizeof(float));
        return true;
    }

    // The bow for `share` (0 at rest, 1 at the game's full draw), with the string's joints
    // moved `pull` (cm) from where they rest. `out` has 16 floats a joint; `wrote[j]` whether
    // joint j has a pose (one that cannot be blended is left as the game has it).
    bool Pose(float share, int string, const float pull[3], float* out, bool* wrote) const {
        if (!Ready() || !Finite(pull)) {
            return false;
        }
        for (int j = 0; j < count_; ++j) {
            float* m = out + j * 16;
            wrote[j] = nativedraw::Blend(rest_[j], full_[j], share, m);
            if (wrote[j] && IsString(j, string)) {
                for (int k = 0; k < 3; ++k) {
                    m[12 + k] = rest_[j][12 + k] + pull[k];
                }
            }
        }
        return true;
    }

private:
    int count_ = 0;
    bool rested_ = false;
    bool drawn_ = false;
    uint64_t since_ = 0;
    int string_ = -1;
    float most_ = 0.0f;
    float rest_[kMax][16] = {};
    float full_[kMax][16] = {};
    float moved_[kMax] = {};
};

}  // namespace tsv::arrownock
