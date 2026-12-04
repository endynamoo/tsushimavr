#pragma once

// Jin's hands on the reins: a grip that holds the reins (reins.txt, Reins.h) glides his hand
// onto them, as the hilt's anchor does for the sword (HiltAnchor.h), and it stays there,
// riding with the horse, until the grip lets go. On by default; no_rein_anchors.txt turns it
// off. Since bout 131 (2026-12-04) that is only with no_reins_follow_hands.txt: by default his
// hand stays with the player's and the reins follow it (ReinFollow.h); the hold made here is
// then the rest place his hand is kept within reach of, and Hold's weight is how far the rein
// ends go to his fists. No game code here, so it is tested on its own (rein_anchor_selftest); CameraProbe.cpp
// reads the horse and the game's own hands and poses the arms.
//
// Where the reins are. The horse's skeleton has their ends. Mapped on 2026-12-03 from the
// riding recording of 2026-11-29 (captures/2026-11-29/horse, 560 poses of one horse, 552 of
// them different):
// - Joints 10 (left) and 11 (right) are always 25.1 cm apart (to 0.1 cm), on joint 9 above
//   the saddle, at the height of Jin's hips and about 25 cm ahead of them. The bit is at
//   joints 46 and 56, 107 cm further ahead and level with them. They are the reins' ends,
//   where the hands hold them.
// - Joint 8 is Jin's root: his root was on it in every sample, to 0.01 cm and 0.1 degrees. So
//   the rein ends in joint 8's frame are in his model space, whichever way the horse goes.
// - From there they move with the gait, by up to 15 cm (95%) from their middle place, which
//   was kRecorded. That is the place when the horse cannot be read.
//
// How the hand holds them. The game animates the ride with his hands on the reins, so the
// game's own hand (his pose before the mod's edits) is the grip, where its fist is within
// kGameNear of the rein's end: then it is the game's place, its turn, and its bob. Otherwise
// (a hand the game has elsewhere, or no pose) the hold is made here: the fist's middle on the
// rein's end, the thumb on top, the fingers forward and a little down and in, as a rider
// holds them. Not measured; the log says which one is used, and how far the game's fist was
// from the rein's end, to measure it as the hilt's grip was.
//
// The fist's middle, where the rein goes through it, is where the middle of the fingers is in
// the game's grips on the hilt (HiltAnchor.h): from the wrist, 8.1 cm along the fingers, 3.0
// toward the palm and 2.3 toward the little finger for the right hand, and 7.1, 2.2 and 1.9
// for the left.
//
// Steering is not changed: Reins.h steers by how far each controller moves from where it
// took the reins, and the hand on the rein does not move with it. A controller that goes far
// past what steering can use (kTravel) is doing something else, so the hand lets go of the
// rein there and follows the controller (still holding the reins for the steering, as the
// grip is held), and it takes the rein again when the controller comes back.

#include <cmath>
#include <cstdint>

#include "game/HiltAnchor.h"
#include "game/NativeArms.h"
#include "game/NativeDraw.h"
#include "game/NativeSword.h"

namespace tsv::reinanchor {

inline constexpr uint32_t kHorseJoints = 122;
inline constexpr uint32_t kRider = 8;              // Jin's root is on it
inline constexpr uint32_t kEnds[2] = {10, 11};     // left, right
inline constexpr float kApart = 25.1f;             // cm between the ends
inline constexpr float kRecorded[2][3] = {{19.6f, 11.8f, 93.6f}, {19.7f, -13.3f, 94.2f}};

// From the wrist to the fist's middle: along the fingers, toward the palm, toward the little
// finger (cm), for the left and the right hand.
inline constexpr float kFist[2][3] = {{7.13f, 2.24f, 1.91f}, {8.07f, 3.03f, 2.31f}};

inline constexpr float kGameNear = 12.0f;  // cm from the game's fist to the rein's end
inline constexpr float kGameKeep = 4.0f;   // and further, once it is used: no flicker

// The hold made here (radians): the fingers down from level and in toward the other hand,
// and the thumb rolled in from straight up, so that the palms face a little down.
inline constexpr float kDown = 0.34906585f;  // 20 degrees
inline constexpr float kIn = 0.26179939f;    // 15
inline constexpr float kRoll = 0.43633231f;  // 25

// The rein ends in Jin's model space, from the horse's joints (its model space, row-vector
// matrices, cm): joints 10 and 11 in the frame of joint 8. False, changing nothing, for
// another skeleton or a pose that is not one of these.
inline bool Ends(const float* joints, uint32_t count, float out[2][3]) {
    if (!joints || count != kHorseJoints) {
        return false;
    }
    const float* rider = joints + kRider * 16;
    if (!nativesword::Rigid(rider)) {
        return false;
    }
    float ends[2][3];
    for (int side = 0; side < 2; ++side) {
        if (!nativedraw::ToLocal(joints + kEnds[side] * 16 + 12, rider, ends[side])) {
            return false;
        }
        // About 97 cm from the rider's root in the recording, which moved 15 cm at most.
        const float from = std::hypot(ends[side][0], ends[side][1], ends[side][2]);
        if (!(from > 60.0f && from < 140.0f)) {
            return false;
        }
    }
    const float apart = std::hypot(ends[0][0] - ends[1][0], ends[0][1] - ends[1][1],
                                   ends[0][2] - ends[1][2]);
    if (!(std::fabs(apart - kApart) < 2.0f) || !(ends[0][1] > ends[1][1])) {
        return false;  // the left one is to the left
    }
    for (int side = 0; side < 2; ++side) {
        for (int k = 0; k < 3; ++k) {
            out[side][k] = ends[side][k];
        }
    }
    return true;
}

// The palm's direction for a hand with these fingers and thumb (left palm +Y, right -Y of
// its joint; NativeArms.h).
inline void Palm(int side, const nativearms::HandTarget& hand, float out[3]) {
    if (side == 0) {
        nativearms::Cross(hand.fingers, hand.thumb, out);
    } else {
        nativearms::Cross(hand.thumb, hand.fingers, out);
    }
}

// The middle of the hand's fist, where the rein goes through it.
inline void Fist(int side, const nativearms::HandTarget& hand, float out[3]) {
    const int s = side == 0 ? 0 : 1;
    float palm[3];
    Palm(s, hand, palm);
    for (int k = 0; k < 3; ++k) {
        out[k] = hand.wrist[k] + kFist[s][0] * hand.fingers[k] + kFist[s][1] * palm[k] -
                 kFist[s][2] * hand.thumb[k];
    }
}

// A hand joint of the game (left fingers +X and thumb -Z, right fingers -X and thumb +Z) as
// a target. False for a matrix that is not rigid.
inline bool FromJoint(int side, const float joint[16], nativearms::HandTarget* out) {
    if (!nativesword::Rigid(joint)) {
        return false;
    }
    const float sign = side == 0 ? 1.0f : -1.0f;
    for (int k = 0; k < 3; ++k) {
        out->wrist[k] = joint[12 + k];
        out->fingers[k] = sign * joint[k];
        out->thumb[k] = -sign * joint[8 + k];
    }
    return nativearms::Normalize(out->fingers) && nativearms::Normalize(out->thumb);
}

// The hold made here, with the fist's middle on `end` (model space: x forward, y left, z up).
inline bool Made(int side, const float end[3], nativearms::HandTarget* out) {
    if (!std::isfinite(end[0]) || !std::isfinite(end[1]) || !std::isfinite(end[2])) {
        return false;
    }
    const float in = side == 0 ? -1.0f : 1.0f;  // toward the other hand
    nativearms::HandTarget hand{};
    hand.fingers[0] = std::cos(kDown) * std::cos(kIn);
    hand.fingers[1] = in * std::cos(kDown) * std::sin(kIn);
    hand.fingers[2] = -std::sin(kDown);
    // Straight up, square to the fingers, then rolled about them toward the other hand.
    const float up[3] = {0.0f, 0.0f, 1.0f};
    const float along = nativearms::Dot(up, hand.fingers);
    float square[3], inward[3];
    for (int k = 0; k < 3; ++k) {
        square[k] = up[k] - hand.fingers[k] * along;
    }
    if (!nativearms::Normalize(square)) {
        return false;
    }
    nativearms::Cross(square, hand.fingers, inward);  // a left turn about the fingers
    if (inward[1] * in < 0.0f) {
        for (float& v : inward) {
            v = -v;
        }
    }
    for (int k = 0; k < 3; ++k) {
        hand.thumb[k] = std::cos(kRoll) * square[k] + std::sin(kRoll) * inward[k];
    }
    if (!nativearms::Normalize(hand.thumb)) {
        return false;
    }
    float fist[3];
    Fist(side, hand, fist);  // from a wrist at 0
    for (int k = 0; k < 3; ++k) {
        hand.wrist[k] = end[k] - fist[k];
    }
    *out = hand;
    return true;
}

enum class Source { None, Game, Made };

inline const char* SourceName(Source s) {
    switch (s) {
        case Source::Game: return "the game's own grip";
        case Source::Made: return "the made grip";
        case Source::None: break;
    }
    return "no grip";
}

// The hand on the rein whose end is `end`: the game's own hand (`game`, its joint in model
// space, or null) when its fist is on it, else the made one. `gap` is how far the game's fist
// was from the end, or -1. `was` is what the last one used: the game's hand is kept a little
// further out, so that a fist near the limit does not switch between the two.
inline Source OnRein(int side, const float end[3], const float* game,
                     nativearms::HandTarget* out, float* gap, Source was = Source::None) {
    *gap = -1.0f;
    nativearms::HandTarget own{};
    if (game && FromJoint(side, game, &own)) {
        float fist[3];
        Fist(side, own, fist);
        *gap = std::hypot(fist[0] - end[0], fist[1] - end[1], fist[2] - end[2]);
        if (*gap <= kGameNear + (was == Source::Game ? kGameKeep : 0.0f)) {
            *out = own;
            return Source::Game;
        }
    }
    return Made(side, end, out) ? Source::Made : Source::None;
}

// How far a controller is past what the steering can use, from where it took the reins
// (cm, model space). Reins.h's defaults turn fully at 25 cm of pull and 30 to a side, and
// stop at 22 back; it does not use height, which bobs with the ride.
struct Travel {
    float back = 30.0f, forward = 25.0f, side = 30.0f, up = 10.0f, down = 10.0f;
};

inline float Beyond(const Travel& t, const float moved[3]) {
    const float x = std::fmax(-t.back, std::fmin(t.forward, moved[0]));
    const float y = std::fmax(-t.side, std::fmin(t.side, moved[1]));
    const float z = std::fmax(-t.down, std::fmin(t.up, moved[2]));
    const float d = std::hypot(moved[0] - x, moved[1] - y, moved[2] - z);
    return std::isfinite(d) ? d : 1.0e9f;
}

enum class Event { None, Took, Away, Back, LetGo };

// One hand's hold on the rein.
class Hold {
public:
    static constexpr float kTake = 0.15f;   // s to glide there (the hilt's)
    static constexpr float kLeave = 0.25f;  // and back
    static constexpr float kLetGo = 25.0f;  // cm past the travel: the hand lets go of it
    static constexpr float kRetake = 15.0f;  // and takes it again within this

    // `held`: the grip holds the reins. `hand`: the controller's grip, in model space (not
    // read while it is not finite: the hand keeps what it had).
    Event Update(bool held, const float hand[3], float dt, const Travel& travel = Travel()) {
        Event event = Event::None;
        const bool known = std::isfinite(hand[0]) && std::isfinite(hand[1]) &&
                           std::isfinite(hand[2]);
        if (!held) {
            if (grabbed_) {
                event = Event::LetGo;
            }
            grabbed_ = on_ = false;
            beyond_ = 0.0f;
        } else if (!grabbed_) {
            if (known) {
                grabbed_ = on_ = true;
                for (int k = 0; k < 3; ++k) {
                    grab_[k] = hand[k];
                }
                beyond_ = 0.0f;
                event = Event::Took;
            }
        } else if (known) {
            const float moved[3] = {hand[0] - grab_[0], hand[1] - grab_[1], hand[2] - grab_[2]};
            beyond_ = Beyond(travel, moved);
            if (on_ && beyond_ > kLetGo) {
                on_ = false;
                event = Event::Away;
            } else if (!on_ && beyond_ < kRetake) {
                on_ = true;
                event = Event::Back;
            }
        }
        if (dt >= 0.0f) {  // not NAN
            time_ = on_ ? std::fmin(1.0f, time_ + dt / kTake)
                        : std::fmax(0.0f, time_ - dt / kLeave);
        }
        return event;
    }

    bool held() const { return grabbed_; }  // the grip holds the reins
    bool on() const { return on_; }         // and the hand is on them
    float beyond() const { return beyond_; }
    float weight() const { return nativedraw::SmoothStep(0.0f, 1.0f, time_); }

private:
    bool grabbed_ = false;
    bool on_ = false;
    float grab_[3] = {};
    float beyond_ = 0.0f;
    float time_ = 0.0f;
};

}  // namespace tsv::reinanchor
