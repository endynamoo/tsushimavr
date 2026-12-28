#pragma once

// The four hand commands to the followers (docs/FOLLOWERS.md, docs/GESTURES.md, docs/MACRO-LOOP.md 7.3):
//
//   Follow   beckon: the grip closed with the palm up or toward you, the hand drawn 12 cm toward the chest
//   Hold     the palm held out, facing away from you, the grip closed, still for 0.3 s
//   Attack   point (an enemy, or a place), the grip closed, still for 0.3 s; a line shows where it points
//   Hide     the palm down, the grip closed, the hand pressed 10 cm toward the ground
//
// All with a free hand, the trigger NOT pulled, the arm out in front. The way the palm faces as the grip
// closes says which of the four it can become (ShapeOf: the four never overlap), and the rest of the
// gesture only finishes it. Whoever owns the grip has it from the close to the opening: a grip taken for a
// command takes nothing else, and one that began as something else never becomes a command.
//
// What else a hand does, and what keeps it apart (each has its case in tests/followers_selftest.cpp):
//   the jutsu clap, the seals, the fist seal   grips WITH triggers: a pulled trigger ends a command, and the
//                                    gesture guard (GestureGuard.h) holds a command off while they last and
//                                    0.5 s after. The clap also has the hands together: a command needs them
//                                    kHandsApartCm apart
//   Ibuki, Raiken, Mushin's stance   fists at the ribs: not kOutCm in front, and the guard's Fists and Blade
//   the horse call                   no grip and the hand at the mouth: a command needs a grip, and a hand
//                                    kFromHeadCm from the head. The guard holds each off for the other
//   the war horn                     the same; its hand is never gripping
//   the focus grip, the map scroll,  at the ear, the hip and the belt: not in front, or in reach of the thing
//   the belt gadgets, bow, back slot (`inReach`): the grip is that thing's
//   the guard                        is the blade across the attack (CONTROLS.md "Guard"): that hand holds a
//                                    weapon. The free hand beside it may command, but not within kFoeNearCm of
//                                    an enemy, where a free hand grabs, blocks and strikes
//   a second hand on a handle        the hands together, and the hand is not free
//   the force pull                   a grip that would pull a loose weapon is the pull's (`inReach`: the pull
//                                    has a claim for this hand); a hand with a weapon is not free
//   an enemy's weapon, a prompt,     `inReach`, the enemy's distance, `prompt`, and only on foot and not
//   the reins, a climb               climbing (`on`)
//
// The poses are the room's (OpenXR stage: metres, Y up). A grip pose has its +X out of the left palm and
// into the right one, the fingers along -Y, the thumb along -Z (PrayerPose.h, NativeArms.h).
//
// Pure: no game or OpenXR code. FollowersGame.cpp feeds it on the XR thread, each input frame.

#include <cmath>
#include <cstdint>

namespace tsv::followers {

enum class Command : uint8_t { None, Follow, Hold, Attack, Hide };
inline const char* CommandName(Command c) {
    switch (c) {
        case Command::Follow: return "Follow";
        case Command::Hold: return "Hold";
        case Command::Attack: return "Attack";
        case Command::Hide: return "Hide";
        default: return "";
    }
}

// What a hand's grip can become, by the palm as it closes.
enum class Shape : uint8_t { None, Beckon, PalmOut, Point, PalmDown };
inline const char* ShapeName(Shape s) {
    switch (s) {
        case Shape::Beckon: return "beckon";
        case Shape::PalmOut: return "palm out";
        case Shape::Point: return "point";
        case Shape::PalmDown: return "palm down";
        default: return "none";
    }
}

// Why a closing grip is no command, or a begun one ended.
enum class Not : uint8_t {
    None, Nobody, NotTracked, Trigger, HandFull, InReach, HeldOff, FoeNear, AtHead, NotOut, HandsTogether, BothGrip,
    NoShape, TooSoon, Opened, Moved, TooLong, Count
};
inline const char* NotName(Not n) {
    switch (n) {
        case Not::None: return "nothing";
        case Not::Nobody: return "nobody to command now";
        case Not::NotTracked: return "the head or the hand not tracked";
        case Not::Trigger: return "the trigger pulled (a fist, a clap or a seal)";
        case Not::HandFull: return "the hand holds something";
        case Not::InReach: return "something to take is in its reach (a gadget, a hilt, a loose weapon, a prompt, the reins)";
        case Not::HeldOff: return "the gesture guard: another gesture has the hands";
        case Not::FoeNear: return "an enemy at arm's length";
        case Not::AtHead: return "the hand at the head";
        case Not::NotOut: return "the arm not out in front";
        case Not::HandsTogether: return "the hands together";
        case Not::BothGrip: return "both free hands grip";
        case Not::NoShape: return "none of the four shapes";
        case Not::TooSoon: return "just after the last";
        case Not::Opened: return "the grip opened first";
        case Not::Moved: return "the hand moved away";
        case Not::TooLong: return "not finished in time";
        default: return "?";
    }
}

inline constexpr uint64_t kGripMs = 300;       // the grip held at least this long
inline constexpr uint64_t kMostMs = 1500;      // and finished by then
inline constexpr uint64_t kBetweenMs = 500;    // between two commands
inline constexpr float kOutCm = 20.0f;         // in front of the head
inline constexpr float kReachCm = 30.0f;       // and this far out from the body's middle
inline constexpr float kFromHeadCm = 25.0f;
inline constexpr float kHandsApartCm = 30.0f;
inline constexpr float kFoeNearCm = 200.0f;    // from the player
inline constexpr float kTriggerOpen = 0.3f;    // under it: not pulled
inline constexpr float kDrawCm = 12.0f;        // the beckon's way to the chest
inline constexpr float kPressCm = 10.0f;       // the press toward the ground
inline constexpr float kStillCm = 8.0f;        // the palm out and the point: held within this
inline constexpr float kStillDeg = 12.0f;      // and the point's line within this
inline constexpr float kShoveCm = 14.0f;       // the palm out moved this far forward: a push, not a command
// The palm's ways (cosines). Down within 37 deg, out within 45, up or toward you within 60; the point is
// none of those, with the line ahead of the player.
inline constexpr float kPalmDown = -0.80f;
inline constexpr float kPalmOut = 0.70f;
inline constexpr float kPalmBack = 0.50f;
inline constexpr float kPalmOutLeastUpCm = -45.0f;  // from the eyes: not a hanging hand

struct HandIn {
    bool known = false;
    float at[3] = {};                       // metres
    float q[4] = {0.0f, 0.0f, 0.0f, 1.0f};  // the grip pose
    float aim[3] = {0.0f, 0.0f, -1.0f};     // the pointing ray in the grip's axes (xr::AimInGrip)
    bool grip = false;                      // the player's own, as no stance keeps it (HeadTracking.cpp ownGrip)
    float trigger = 0.0f;
    bool free = false;                      // holds nothing (CameraProbe.h HandFree)
    bool inReach = false;                   // a grip there takes something
    bool heldOff = false;                   // the gesture guard says no
};
struct In {
    uint64_t now = 0;
    bool on = false;          // somebody to command, in play, on foot, no menu
    bool headKnown = false;
    float head[3] = {};
    float headQ[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    HandIn hand[2];
    float foeCm = -1.0f;      // the nearest enemy to the player (-1: none near)
    bool prompt = false;      // the game shows a prompt
};

enum class Event : uint8_t { None, Began, Given, Ended, Refused };

struct Out {
    Event event = Event::None;
    Command command = Command::None;  // Given
    int side = -1;                    // the event's hand
    Shape shape = Shape::None;
    Not why = Not::None;              // Ended, Refused
    uint64_t heldMs = 0;
    bool takes[2] = {};               // the grip is this gesture's: it takes nothing else
    int pointing = -1;                // the hand whose line shows
};

namespace command_math {
inline void Rotate(const float q[4], const float v[3], float out[3]) {
    const float x = q[0], y = q[1], z = q[2], w = q[3];
    const float t[3] = {2.0f * (y * v[2] - z * v[1]), 2.0f * (z * v[0] - x * v[2]), 2.0f * (x * v[1] - y * v[0])};
    out[0] = v[0] + w * t[0] + (y * t[2] - z * t[1]);
    out[1] = v[1] + w * t[1] + (z * t[0] - x * t[2]);
    out[2] = v[2] + w * t[2] + (x * t[1] - y * t[0]);
}
inline float Dot(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
inline float ApartCm(const float a[3], const float b[3]) {
    const float d[3] = {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
    return std::sqrt(Dot(d, d)) * 100.0f;
}
}  // namespace command_math

// A hand in the player's own frame: level ahead from the head's right ear axis, so looking up or down
// changes nothing.
struct Pose {
    float ahead = 0.0f, up = 0.0f, out = 0.0f;  // cm from the eyes (out: along the floor)
    float palm[3] = {};                          // the way it faces: ahead, up, to the right
    float aim[3] = {};                           // the pointing line, the same axes
};
inline Pose PoseOf(const In& in, int side) {
    using namespace command_math;
    Pose p;
    const float ex[3] = {1.0f, 0.0f, 0.0f};
    float right[3];
    Rotate(in.headQ, ex, right);
    float n = std::hypot(right[0], right[2]);
    if (!(n > 0.05f)) n = 1.0f;
    const float r[3] = {right[0] / n, 0.0f, right[2] / n};
    const float f[3] = {r[2], 0.0f, -r[0]};  // up x right
    const HandIn& h = in.hand[side];
    const float d[3] = {(h.at[0] - in.head[0]) * 100.0f, (h.at[1] - in.head[1]) * 100.0f, (h.at[2] - in.head[2]) * 100.0f};
    p.ahead = Dot(d, f);
    p.up = d[1];
    p.out = std::hypot(d[0], d[2]);
    const float px[3] = {side == 0 ? 1.0f : -1.0f, 0.0f, 0.0f};
    float palm[3], aim[3];
    Rotate(h.q, px, palm);
    Rotate(h.q, h.aim, aim);
    p.palm[0] = Dot(palm, f);
    p.palm[1] = palm[1];
    p.palm[2] = Dot(palm, r);
    p.aim[0] = Dot(aim, f);
    p.aim[1] = aim[1];
    p.aim[2] = Dot(aim, r);
    return p;
}

inline Shape ShapeOf(const Pose& p) {
    if (p.palm[1] <= kPalmDown) return Shape::PalmDown;
    if (p.palm[0] >= kPalmOut) return p.up >= kPalmOutLeastUpCm ? Shape::PalmOut : Shape::None;
    if (p.palm[0] <= -kPalmBack || p.palm[1] >= kPalmBack) return Shape::Beckon;
    // The line ahead (within 75 deg of it), not at the sky or the feet.
    if (p.aim[0] >= 0.25f && p.aim[1] >= -0.80f && p.aim[1] <= 0.60f) return Shape::Point;
    return Shape::None;
}

class Reader {
public:
    Out Update(const In& in) {
        Out out;
        for (int side = 0; side < 2; ++side) Step(in, side, &out);
        for (int side = 0; side < 2; ++side) {
            out.takes[side] = hand_[side].state == State::Begun || hand_[side].state == State::Spent;
            if (hand_[side].state == State::Begun && hand_[side].shape == Shape::Point) out.pointing = side;
        }
        return out;
    }
    // The hands a command is being made with now (GestureGuard.h's masks: 1 left, 2 right).
    uint8_t Hands() const {
        return static_cast<uint8_t>((hand_[0].state == State::Begun ? 1 : 0) | (hand_[1].state == State::Begun ? 2 : 0));
    }
    void Reset() { *this = Reader(); }

private:
    // Open: the grip is open. Others: it closed as something else's and is left alone until it opens.
    // Begun: it is a command's, not finished. Spent: finished or ended, kept until it opens (no late grab).
    enum class State : uint8_t { Open, Others, Begun, Spent };
    struct Hand {
        State state = State::Open;
        Shape shape = Shape::None;
        uint64_t since = 0;
        uint64_t stillSince = 0;
        float from[3] = {};      // where the grip closed
        float still[3] = {};     // where it has been still since
        float stillAim[3] = {};
    };

    Not Refuses(const In& in, int side, const Pose& p) const {
        using namespace command_math;
        const HandIn& h = in.hand[side];
        const HandIn& o = in.hand[1 - side];
        if (!in.on) return Not::Nobody;
        if (!in.headKnown || !h.known) return Not::NotTracked;
        if (h.trigger >= kTriggerOpen) return Not::Trigger;
        if (!h.free) return Not::HandFull;
        if (h.heldOff) return Not::HeldOff;
        if (h.inReach || in.prompt) return Not::InReach;
        if (in.foeCm >= 0.0f && in.foeCm < kFoeNearCm) return Not::FoeNear;
        if (ApartCm(h.at, in.head) < kFromHeadCm) return Not::AtHead;
        if (p.ahead < kOutCm || p.out < kReachCm) return Not::NotOut;
        if (o.known && ApartCm(h.at, o.at) < kHandsApartCm) return Not::HandsTogether;
        if (o.grip && o.free) return Not::BothGrip;
        if (hand_[1 - side].state == State::Begun) return Not::BothGrip;
        return Not::None;
    }

    void End(Hand& a, const In& in, int side, Not why, Out* out) {
        out->event = Event::Ended;
        out->side = side;
        out->shape = a.shape;
        out->why = why;
        out->heldMs = in.now - a.since;
        a.state = why == Not::Opened ? State::Open : State::Spent;
    }
    void Give(Hand& a, const In& in, int side, Command c, Out* out) {
        out->event = Event::Given;
        out->command = c;
        out->side = side;
        out->shape = a.shape;
        out->heldMs = in.now - a.since;
        a.state = State::Spent;
        lastAt_ = in.now;
        given_ = true;
    }

    void Step(const In& in, int side, Out* out) {
        using namespace command_math;
        Hand& a = hand_[side];
        const HandIn& h = in.hand[side];
        if (!h.grip) {
            if (a.state == State::Begun) End(a, in, side, Not::Opened, out);
            a.state = State::Open;
            return;
        }
        if (a.state == State::Others || a.state == State::Spent) return;
        const Pose p = PoseOf(in, side);
        if (a.state == State::Open) {
            Not why = Refuses(in, side, p);
            const Shape shape = why == Not::NotTracked || why == Not::Nobody ? Shape::None : ShapeOf(p);
            if (why == Not::None && shape == Shape::None) why = Not::NoShape;
            if (why == Not::None && given_ && in.now - lastAt_ < kBetweenMs) why = Not::TooSoon;
            if (why != Not::None) {
                a.state = State::Others;
                // Told only for a hand that made one of the shapes: every other grip is everyday.
                if (shape != Shape::None && out->event == Event::None) {
                    out->event = Event::Refused;
                    out->side = side;
                    out->shape = shape;
                    out->why = why;
                }
                return;
            }
            a.state = State::Begun;
            a.shape = shape;
            a.since = a.stillSince = in.now;
            for (int k = 0; k < 3; ++k) {
                a.from[k] = a.still[k] = h.at[k];
                a.stillAim[k] = p.aim[k];
            }
            out->event = Event::Began;
            out->side = side;
            out->shape = shape;
            return;
        }
        // Begun: what takes the hand away ends it. Its own things in reach no longer do (whoever began first).
        const HandIn& o = in.hand[1 - side];
        Not why = Not::None;
        if (!in.on) why = Not::Nobody;
        else if (!in.headKnown || !h.known) why = Not::NotTracked;
        else if (h.trigger >= kTriggerOpen) why = Not::Trigger;
        else if (!h.free) why = Not::HandFull;
        else if (h.heldOff) why = Not::HeldOff;
        else if (o.grip && o.free) why = Not::BothGrip;
        if (why != Not::None) return End(a, in, side, why, out);
        const uint64_t held = in.now - a.since;
        const bool long_enough = held >= kGripMs;
        switch (a.shape) {
            case Shape::Beckon: {
                const float chest[3] = {in.head[0], in.head[1] - 0.35f, in.head[2]};
                if (long_enough && ApartCm(a.from, chest) - ApartCm(h.at, chest) >= kDrawCm) {
                    return Give(a, in, side, Command::Follow, out);
                }
                break;
            }
            case Shape::PalmDown:
                if (p.palm[1] > kPalmDown + 0.3f) return End(a, in, side, Not::Moved, out);
                if (long_enough && (a.from[1] - h.at[1]) * 100.0f >= kPressCm) {
                    return Give(a, in, side, Command::Hide, out);
                }
                break;
            case Shape::PalmOut:
                if (p.palm[0] < kPalmOut - 0.2f || ApartCm(a.from, h.at) > kShoveCm) {
                    return End(a, in, side, Not::Moved, out);
                }
                if (Still(a, in, h, p, false) >= kGripMs) return Give(a, in, side, Command::Hold, out);
                break;
            case Shape::Point:
                if (Still(a, in, h, p, true) >= kGripMs) return Give(a, in, side, Command::Attack, out);
                break;
            default:
                break;
        }
        if (held >= kMostMs) End(a, in, side, Not::TooLong, out);
    }

    // How long the hand (and its line) has been still; moved, the count begins again.
    static uint64_t Still(Hand& a, const In& in, const HandIn& h, const Pose& p, bool aim) {
        using namespace command_math;
        const bool turned = aim && Dot(a.stillAim, p.aim) < std::cos(kStillDeg * 0.0174532925f);
        if (turned || ApartCm(a.still, h.at) > kStillCm) {
            a.stillSince = in.now;
            for (int k = 0; k < 3; ++k) {
                a.still[k] = h.at[k];
                a.stillAim[k] = p.aim[k];
            }
        }
        return in.now - a.stillSince;
    }

    Hand hand_[2];
    uint64_t lastAt_ = 0;
    bool given_ = false;
};

}  // namespace tsv::followers
