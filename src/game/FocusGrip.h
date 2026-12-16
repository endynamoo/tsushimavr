#pragma once

// The focus grip (map_scroll.txt `focus_grip`, on with no file or no word; the owner, 2026-12-16
// 14:40 in the headset: "The map scroll on the right arm is actually focus mode, which we should
// make a grip at either side of the headset"). A free hand that closes its grip beside the head,
// at an ear (as a hand cupped to listen), starts the game's focused hearing; letting go ends it.
//
// The game's focus [static: MapScroll.h "The game's map"]: btnk 21 `Focus` is the pad's raw bit
// 18 in every pad column, the PlayStation touch pad's press and the Xbox View, which the mod
// presses with input::PressBack (120 ms). The touch pad's press starts the focused hearing, and
// it ends by itself after an assassination [public: the game's control lists; Fextralife's
// "Focused Hearing"]: a toggle. So the start taps BACK once, and the end taps it again
// (`focus_end tap`, the default), or leaves the game's focus to end on its own (`focus_end
// release`). BACK is never held down: on an Xbox pad a held View is the game's touch-pad
// emulation, where the right stick swipes the gestures (docs/VR-MENU.md).
//
// The zone, in the head's own frame (the headset's pose; OpenXR view space: +X right, +Y up, +Z
// back; cm): an ear kEarSideCm to each side of the middle, kEarDownCm under the eyes and
// kEarBackCm behind them. A grip is at an ear when it is within kReachCm of the nearer one, out to
// the side at least kMinSideCm (not on the middle line: the face, the back of the head), no more
// than kMaxBehindCm behind the ear, no lower than kMaxDownCm under it (the shoulder) and no higher
// than kMaxUpCm over it (the top of the head). The things reached over the shoulders are reached BEHIND the head: the back
// slot (BackSlot.h kSpot: 12 cm behind the chest joint, behind the right shoulder, and only a hand
// behind the chest's middle) and the bow's spot (BowGrips.h kBowSpot: 5 behind the chest joint,
// 15 to the left, 48 over it). The bow's spot is at the left side of the head, so it overlaps the
// left ear's zone: the bow decides first (it reads the grips before this does), and a left grip
// the bow took is the bow's. The right ear has no rival.
//
// No game or OpenXR code here, so it is tested on its own (tests/map_scroll_selftest.cpp).

#include <cmath>
#include <cstdint>

#include "game/MapScroll.h"

namespace tsv::focusgrip {

// The owner, 2026-12-16 ~15:45: "let's make it so you have to use the R ear for now" (the left ear
// shares its place with the bow over the left shoulder): only the right ear starts the focus.
inline constexpr bool kRightEarOnly = true;
inline constexpr float kEarSideCm = 7.5f;    // from the head's middle line to each ear
inline constexpr float kEarDownCm = 4.0f;    // the ears under the eyes
inline constexpr float kEarBackCm = 9.0f;    // and behind them
inline constexpr float kReachCm = 13.0f;     // the grip to the nearer ear
inline constexpr float kMinSideCm = 6.0f;    // the grip out from the middle line (not the face)
inline constexpr float kMaxBehindCm = 4.0f;  // the grip behind the ear (behind: over the shoulder)
inline constexpr float kMaxDownCm = 10.0f;   // the grip under the ear (lower: the shoulder)
inline constexpr float kMaxUpCm = 9.0f;      // the grip over the ear (higher: over the head)

enum class Where : uint8_t { In, Unknown, Far, Middle, Behind, Low, High };

inline const char* WhereName(Where w) {
    switch (w) {
        case Where::In: return "at the ear";
        case Where::Unknown: return "not known";
        case Where::Far: return "too far from the ear";
        case Where::Middle: return "on the head's middle line (before the face or behind the head)";
        case Where::Behind: return "behind the ear (over the shoulder)";
        case Where::Low: return "under the ear (the shoulder)";
        case Where::High: return "over the head";
    }
    return "?";
}

// A grip measured against the ears.
struct Zone {
    Where where = Where::Unknown;
    int ear = -1;        // 0 the left ear, 1 the right one
    float cm = -1.0f;    // from the grip to that ear
    float out = 0.0f;    // the grip from the ear: out to the side, up, back (cm)
    float up = 0.0f;
    float back = 0.0f;
    bool in() const { return where == Where::In; }
};

// `v` turned by the inverse of the unit quaternion `q` (x, y, z, w): a stage-space direction
// into the head's own frame.
inline void RotateInverse(const float q[4], const float v[3], float out[3]) {
    const float n = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    const float x = -q[0] / n, y = -q[1] / n, z = -q[2] / n, w = q[3] / n;
    const float t[3] = {2.0f * (y * v[2] - z * v[1]), 2.0f * (z * v[0] - x * v[2]),
                        2.0f * (x * v[1] - y * v[0])};
    out[0] = v[0] + w * t[0] + (y * t[2] - z * t[1]);
    out[1] = v[1] + w * t[1] + (z * t[0] - x * t[2]);
    out[2] = v[2] + w * t[2] + (x * t[1] - y * t[0]);
}

// The grip at `grip` against the ears of a head at `head` turned by `q` (all in the same stage
// space, metres; the head is the point between the eyes).
inline Zone Measure(const float head[3], const float q[4], const float grip[3]) {
    Zone z;
    const float n = q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3];
    if (!std::isfinite(head[0] + head[1] + head[2] + grip[0] + grip[1] + grip[2] + n) || n < 0.5f) {
        return z;
    }
    const float d[3] = {(grip[0] - head[0]) * 100.0f, (grip[1] - head[1]) * 100.0f,
                        (grip[2] - head[2]) * 100.0f};
    float local[3];
    RotateInverse(q, d, local);
    z.ear = local[0] < 0.0f ? 0 : 1;
    const float sign = z.ear == 0 ? -1.0f : 1.0f;
    const float rel[3] = {local[0] - sign * kEarSideCm, local[1] + kEarDownCm, local[2] - kEarBackCm};
    z.out = sign * rel[0];
    z.up = rel[1];
    z.back = rel[2];
    z.cm = std::sqrt(rel[0] * rel[0] + rel[1] * rel[1] + rel[2] * rel[2]);
    if (!std::isfinite(z.cm)) {
        z = Zone{};
        return z;
    }
    if (z.cm > kReachCm) {
        z.where = Where::Far;
    } else if (std::fabs(local[0]) < kMinSideCm) {
        z.where = Where::Middle;
    } else if (z.back > kMaxBehindCm) {
        z.where = Where::Behind;
    } else if (z.up < -kMaxDownCm) {
        z.where = Where::Low;
    } else if (z.up > kMaxUpCm) {
        z.where = Where::High;
    } else {
        z.where = Where::In;
    }
    return z;
}

// Why a grip closed at an ear did not start the focus.
enum class Refusal : uint8_t { None, NotInPlay, Busy, LeftEar };

struct Input {
    uint64_t now = 0;
    bool on = true;            // map_scroll.txt focus_grip
    bool inPlay = false;       // play: no menu, VR menu or scene, and the hands' contents known
    bool grip[2] = {};         // the player's grips (0 left, 1 right)
    Zone zone[2];
    bool busy[2] = {};         // the hand holds something (or the left is the sword's guard)
};

struct Output {
    int start = -1;            // the hand that started the focus now: tap the game's focus
    int end = -1;              // the hand whose let-go ended it now
    uint64_t heldMs = 0;       // with `end`: how long it was held
    int refused = -1;          // a hand that closed at an ear now but was refused
    Refusal why = Refusal::None;
    int hand = -1;             // the hand that holds the focus after this update (-1 none)
    bool keep[2] = {};         // that grip is the focus's: kept from the game and the mod's grabs
};

// One focus at a time, held by the hand that started it until that hand lets go. Only a grip that
// CLOSES at an ear starts it: a grip closed elsewhere and brought to the ear starts nothing.
class Grip {
public:
    Output Update(const Input& in) {
        Output out;
        bool closed[2];
        for (int side = 0; side < 2; ++side) closed[side] = in.grip[side] && !was_[side];
        if (hand_ >= 0) {
            if (!in.grip[hand_] || !in.on) {
                out.end = hand_;
                out.heldMs = in.now >= since_ ? in.now - since_ : 0;
                hand_ = -1;
            } else {
                out.hand = hand_;
                out.keep[hand_] = true;
            }
        }
        if (hand_ < 0 && out.end < 0 && in.on) {
            for (int side = 0; side < 2; ++side) {
                if (!closed[side] || !in.zone[side].in()) continue;
                if (kRightEarOnly && in.zone[side].ear == 0) {  // the right ear only, for now
                    out.refused = side;
                    out.why = Refusal::LeftEar;
                    continue;
                }
                if (!in.inPlay) {
                    out.refused = side;
                    out.why = Refusal::NotInPlay;
                    continue;
                }
                if (in.busy[side]) {
                    out.refused = side;
                    out.why = Refusal::Busy;
                    continue;
                }
                hand_ = side;
                since_ = in.now;
                out.start = side;
                out.hand = side;
                out.keep[side] = true;
                break;
            }
        }
        was_[0] = in.grip[0];
        was_[1] = in.grip[1];
        return out;
    }
    int hand() const { return hand_; }
    void Reset() {
        hand_ = -1;
        was_[0] = was_[1] = false;
    }

private:
    int hand_ = -1;
    uint64_t since_ = 0;
    bool was_[2] = {};
};

// The hand let go: tap the game's focus again to end it (focus_end tap), unless a game menu is up
// now (there BACK is the menus' own touch-pad press: nothing to end). Screens not read: tap.
inline bool TapsAtEnd(mapscroll::FocusEnd end, int screensUp) {
    return end == mapscroll::FocusEnd::Tap && screensUp <= 0;
}

}  // namespace tsv::focusgrip
