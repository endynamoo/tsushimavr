#pragma once

// Drawing the sword by hand. No game or Windows code here, so it can be tested on its own.
//
// Joint 592 holds the stored sword and its scabbard. Its +Z points along the scabbard
// toward the tip, and the handle is toward -Z (cm, see "Carried objects" in RE-NOTES.md).
// Hands are measured in that joint's frame, so walking or turning is not a pull.
//
// The player's choices: the blade follows both hands exactly, and is free after 60% of
// its length, or 50% once the left stick click has pushed the hilt up. The click only raises
// the hilt (the koiguchi, kThumb), while it is held: the game is asked to draw when the right
// hand pulls. CameraProbe's RaiseKatana shows it raised (the stored katana on 637). Holding the
// scabbard makes it start sooner, and the scabbard only moves while it is held. The sword
// goes back by sliding the blade in with the right grip held, and letting go of it with
// most of the blade inside. Letting go of the right grip anywhere else drops it, and it
// has to be picked up (NativeDrop.h). Fast travel gives it back. Only the player's own draw puts it in his
// hand: a sword that the game draws is shown in the scabbard. If the game puts it away
// while it is in his hand, it is drawn again. Its own timer for that is below.
//
// The game is not asked to put it away: that plays an animation of 2.7 s, and nothing can
// be taken hold of until it ends. The game still has it drawn, and the mod shows it in the
// scabbard (Sheathed). If the game puts it away itself, that looks the same (Stored).
//
// On the hip, the scabbard turns a little toward a draw, or a blade that is put away with
// one hand, so that his hand stays nearer to the player's. Its mouth never leaves the hip unless it is held.
// A held scabbard keeps its place and angle in the left hand, and everything else is
// measured on the scabbard, so it can be at any angle. (It used to follow only where the
// hand was, with the hand pulled onto it, and seemed to float.) The pull is how far the
// right hand really moves from there. While any of the blade is inside, it never turns
// from the scabbard: the player found that any pivot there clips. Once free, the rest of it
// slides out before it turns to the hand, on from the speed that the hand gave it (see kExit).
// On its way in, it lines up outside the mouth first. (It used to turn to the hand
// and back inside the scabbard, and went through its side.) In the first headset test only the part along the scabbard counted: a 96 cm pull
// with one hand counted as 64, and nobody could reach the end.

#include <cmath>
#include <cstdint>
#include <cstring>

#include "game/Koiguchi.h"
#include "game/NativeSword.h"
#include "game/ScabbardDef.h"

namespace tsv::nativedraw {

inline constexpr uint32_t kScabbard = 592;

// Where the wrists were when the player took hold (headset, 2026-11-30). The right one was
// within 3 cm of this three times. The left one varied by 17 cm along the scabbard.
inline constexpr float kGrab[2][3] = {{8.0f, -10.0f, 10.0f}, {-3.0f, -6.0f, 1.0f}};
inline constexpr float kReach[2] = {24.2f, 19.8f};
inline constexpr float kClear = 86.0f;      // the blade's length past the mouth
inline constexpr float kFree = 0.6f * kClear;       // the pull that frees it
inline constexpr float kFreeThumb = koiguchi::kFreeShare * kClear;  // after the thumb push
inline constexpr float kStartHeld = 2.7f;   // pull that starts a draw, scabbard held
inline constexpr float kStartAlone = 9.0f;
// With Input::restOnHilt, the pull must also be moving out this fast (cm/s, over kPullRateTime)
// to start a draw: a draw by hand is 100 cm/s or more; a resting hand's bob a few cm/s.
inline constexpr float kDeliberatePull = 30.0f;
inline constexpr float kPullRateTime = 0.08f;  // s
// The thumb's koiguchi (the slide-up) is its own system: Koiguchi.h, docs/KOIGUCHI.md. These
// are its numbers, by their old names here.
inline constexpr float kThumb = koiguchi::kLift;
inline constexpr uint64_t kThumbShowMs = koiguchi::kShowMs;
inline constexpr float kPushFree = koiguchi::kPushFree;
// Let go further away than this, the scabbard falls. 25 until the alpha (the owner,
// 2026-12-03: "tweak scabbard back to holster a bit higher so new players don't drop it").
inline constexpr float kHip = 35.0f;
inline constexpr float kSwivel = 0.61f;     // rad (35 degrees) it may turn on the hip
inline constexpr float kSwivelTime = 0.06f;  // s (0.12 was too slow)
inline constexpr float kSwivelFollow = 0.04f;
inline constexpr float kAimTime = 0.12f;    // s to start turning a held scabbard
inline constexpr float kPullBack = 15.0f;   // pulled back out this far, it can come free
inline constexpr float kOutside = kClear + 2.0f;  // the whole blade is out
inline constexpr float kLineUp = 0.3f;      // s to line up before it goes in
inline constexpr float kLetGo = 0.36f;      // s for his hand to leave a handle that is let go
inline constexpr float kDeep = 0.4f * kClear;  // at most this much out: let go to sheathe

// Never stuck (the owner, 2026-12-04: "make sure we never gate ourselves out of being able to
// sheathe or unsheathe"). Bout 163 had the sword drawn for three minutes while the player
// tried to put it away: eight times at the mouth turned 91 to 161 degrees, and four blade
// wipes whose D-pad right the game ignored. So, whatever the gates (armed, angle, speed):
//   - the hand on the hilt held where the hilt of a sheathed sword is (within kReach[1] of
//     it), the right grip down, for kEscapeMs: it is put away (not in a fight, bout 208),
//     if the blade points into the scabbard (2026-12-06: not a sword held by the scabbard);
//   - the right hand on the hilt and the left on the scabbard, both held, for kEscapeMs
//     without a pull, the blade still: it is drawn (not in a standoff, where the game draws;
//     never with Input::restOnHilt, set in the game since 2026-12-07: a resting hand drew);
//   - Drawing or Sliding that has not moved for kWatchdogMs resolves to what the game has:
//     stored, or drawn (in his hand if the hand still holds it, else sheathed). The thumb's
//     koiguchi (the left grip holds the hilt up) is the player's own, and ends when let go.
inline constexpr uint64_t kEscapeMs = 1000;
inline constexpr uint64_t kWatchdogMs = 3000;
inline constexpr float kProgress = 1.0f;  // cm of travel that counts as moving

enum class Escape { None, Sheathe, Draw };

// The mod's own hold of the sword where the game will not have it drawn (RidgeDraw.h, the roof's
// ridge): why it started, and why it ended.
enum class ModHold { None, Ridge, Refused, Kept, Restored };
enum class ModHoldEnd { None, GameDrew, PutAway, Lost };
inline const char* ModHoldName(ModHold why) {
    switch (why) {
        case ModHold::Ridge: return "a hand draw on the ridge the game did not take";
        case ModHold::Refused: return "a hand draw the game refused";
        case ModHold::Kept: return "the game put it away while it was in the hand";
        case ModHold::Restored: return "lost for a moment while held (the grip still down)";
        case ModHold::None: break;
    }
    return "none";
}
inline const char* ModHoldEndName(ModHoldEnd why) {
    switch (why) {
        case ModHoldEnd::GameDrew: return "the game drew it: the sword is the game's again";
        case ModHoldEnd::PutAway: return "put back in the scabbard";
        case ModHoldEnd::Lost: return "not known (a load, a menu or the game's body)";
        case ModHoldEnd::None: break;
    }
    return "none";
}

// Once it is free, the rest of the blade (36 cm after a 60% pull) comes out by itself, on
// the scabbard's line. It used to stop dead there and then shoot out along a fixed curve in
// 0.21 s, up to 265 cm/s whatever the hand did: a 50 cm/s pull was overtaken by 26 cm, and
// a 400 cm/s one was slowed to nothing first (2026-12-03, "like butter"). Now it starts
// from the speed the hand gave it and goes at least as fast as the hand still pulls, and
// speeds up evenly only as much as it needs to leave the mouth at kExit. 270 cm/s is about
// the old top speed, which the player knows; from a standing start that takes 0.27 s, and
// from a usual 100 cm/s pull 0.20 s. A hand that was faster keeps its own speed.
inline constexpr float kExit = 270.0f;      // cm/s at the mouth, at least
// The fastest that a hand is taken to slide it. In 39 logged sessions no pull was faster than
// 280 cm/s over a tenth of a second, and one image of the hands (72 a second) moved it 7 cm
// at most. More than this in one image is a jump, such as the 11 to 29 cm when the game drew
// it (2026-12-03): that part is caught up over a few images, as it was before, and is not
// carried on once it is free.
inline constexpr float kQuickest = 500.0f;  // cm/s
inline constexpr float kHandRate = 72.0f;   // the fewest images of the hands a second
// Out of the mouth it keeps going along the line, slowing, while it turns to the hand: it
// used to stop there for an image or two first. At 270 cm/s this carries it 8 cm further,
// mostly while the turn has hardly begun. Longer would take his hand further from the
// player's, and it already leads a hand that has stopped by the rest of the blade.
inline constexpr float kCoast = 0.03f;      // s
// From the scabbard's line into his hand, eased at both ends. It was 0.15 s, which turned
// the blade through its usual 75 to 125 degrees (the logs to 2026-12-03, median 100) at up
// to 1,240 degrees a second. A little longer softens that, without keeping it from the hand.
inline constexpr float kTurn = 0.16f;       // s
// How quickly the blade's own speed is measured while the hand slides it: over a few
// images, as the hands come 72 to 90 times a second and the game runs at up to 120.
inline constexpr float kRateTime = 0.03f;   // s

// The game puts a drawn sword away by itself when it was not used for 15 s (measured: it
// starts 15.33 s after a draw, and takes 1.75 s). The check at +0x8E7AA0 is given a pair of
// times, the clock, and that limit in xmm2. This place is after the limit is loaded and
// before the call, so only this check changes. The limit that other code may share (at
// +0x11340F0) is not written. A write watch on a real put-away led here. The checks
// before this one can still put it away at once, and are left alone.
inline constexpr uintptr_t kTimerOffset = 0x9013BF;  // mov edx, ebx; call +0x8E7AA0
inline constexpr uint8_t kTimerBytes[7] = {0x8B, 0xD3, 0xE8, 0xDA, 0x66, 0xFE, 0xFF};
inline constexpr float kTimer = 15.0f;          // s
inline constexpr float kNoTimer = 86400.0f;     // a day. The check works in 1/1440 s

// Leaves a limit that is not the expected one alone. Returns whether it was changed.
inline bool HoldTimer(float& limit, bool inHand) {
    if (!inHand || limit != kTimer) {
        return false;
    }
    limit = kNoTimer;
    return true;
}

// Whether to hold that timer off. Also after the sword was put back by hand, for as long
// as it is there: the game still has it drawn, and would put it away again, with its
// sound. Giving the timer back after a while only made that later (seen in the headset:
// 1.8 s after that, or 17.1 s after the draw). The game's other checks still can.
class PutAwayHold {
public:
    // `out`: in his hand, sliding or on the ground. `sheathed`: only shown in the scabbard.
    bool Update(bool out, bool sheathed) {
        held_ = out || (held_ && sheathed);
        return held_;
    }

private:
    bool held_ = false;
};

// `point` in the joint's own frame. False, and `out` untouched, for a joint that is not
// rigid or a point that cannot be read.
inline bool ToLocal(const float point[3], const float joint[16], float out[3]) {
    if (!nativesword::Rigid(joint) || !std::isfinite(point[0]) || !std::isfinite(point[1]) ||
        !std::isfinite(point[2])) {
        return false;
    }
    const float v[3] = {point[0] - joint[12], point[1] - joint[13], point[2] - joint[14]};
    for (int axis = 0; axis < 3; ++axis) {
        out[axis] = v[0] * joint[axis * 4] + v[1] * joint[axis * 4 + 1] +
                    v[2] * joint[axis * 4 + 2];
    }
    return true;
}

inline void ToModel(const float local[3], const float joint[16], float out[3]) {
    for (int k = 0; k < 3; ++k) {
        out[k] = joint[12 + k] + local[0] * joint[k] + local[1] * joint[4 + k] +
                 local[2] * joint[8 + k];
    }
}

inline void ToQuaternion(const float m[16], float q[4]) {  // x, y, z, w
    const float d[3] = {m[0], m[5], m[10]};
    const float trace = d[0] + d[1] + d[2];
    if (trace > 0.0f) {
        const float s = std::sqrt(trace + 1.0f) * 2.0f;
        q[3] = 0.25f * s;
        q[0] = (m[6] - m[9]) / s;
        q[1] = (m[8] - m[2]) / s;
        q[2] = (m[1] - m[4]) / s;
        return;
    }
    const int i = d[0] > d[1] ? (d[0] > d[2] ? 0 : 2) : (d[1] > d[2] ? 1 : 2);
    const int j = (i + 1) % 3, k = (i + 2) % 3;
    const float s = std::sqrt(std::fmax(1.0f + d[i] - d[j] - d[k], 1.0e-6f)) * 2.0f;
    q[i] = 0.25f * s;
    q[j] = (m[i * 4 + j] + m[j * 4 + i]) / s;
    q[k] = (m[i * 4 + k] + m[k * 4 + i]) / s;
    q[3] = (m[j * 4 + k] - m[k * 4 + j]) / s;
}

// From `a` (0) to `b` (1), turning the short way. False, and `out` untouched, unless both
// are rigid. `out` may be either of them.
inline bool Blend(const float a[16], const float b[16], float amount, float out[16]) {
    if (!nativesword::Rigid(a) || !nativesword::Rigid(b) || !std::isfinite(amount)) {
        return false;
    }
    const float u = std::fmax(0.0f, std::fmin(1.0f, amount));
    float p[4], q[4];
    ToQuaternion(a, p);
    ToQuaternion(b, q);
    float dot = p[0] * q[0] + p[1] * q[1] + p[2] * q[2] + p[3] * q[3];
    const float sign = dot < 0.0f ? -1.0f : 1.0f;
    dot = std::fmin(1.0f, dot * sign);
    float from = 1.0f - u, to = u;
    if (dot < 0.9995f) {
        const float angle = std::acos(dot);
        from = std::sin((1.0f - u) * angle) / std::sin(angle);
        to = std::sin(u * angle) / std::sin(angle);
    }
    float size = 0.0f;
    for (int i = 0; i < 4; ++i) {
        p[i] = p[i] * from + q[i] * sign * to;
        size += p[i] * p[i];
    }
    size = std::sqrt(size);
    const float x = p[0] / size, y = p[1] / size, z = p[2] / size, w = p[3] / size;
    float result[16];
    std::memcpy(result, b, sizeof(result));  // keeps the last column
    for (int k = 0; k < 3; ++k) {
        result[12 + k] = a[12 + k] + (b[12 + k] - a[12 + k]) * u;
    }
    result[0] = 1 - 2 * (y * y + z * z);
    result[1] = 2 * (x * y + z * w);
    result[2] = 2 * (x * z - y * w);
    result[4] = 2 * (x * y - z * w);
    result[5] = 1 - 2 * (x * x + z * z);
    result[6] = 2 * (y * z + x * w);
    result[8] = 2 * (x * z + y * w);
    result[9] = 2 * (y * z - x * w);
    result[10] = 1 - 2 * (x * x + y * y);
    std::memcpy(out, result, sizeof(result));
    return true;
}

// out = local * joint: from the joint's frame to the joint's own space.
inline void Compose(const float local[16], const float joint[16], float out[16]) {
    float result[16];
    std::memcpy(result, joint, sizeof(result));  // keeps the last column
    for (int row = 0; row < 4; ++row) {
        for (int k = 0; k < 3; ++k) {
            result[row * 4 + k] = local[row * 4] * joint[k] + local[row * 4 + 1] * joint[4 + k] +
                                  local[row * 4 + 2] * joint[8 + k] +
                                  (row == 3 ? joint[12 + k] : 0.0f);
        }
    }
    std::memcpy(out, result, sizeof(result));
}

// Turned the short way so that its Z is the unit vector `z`, at `place`.
inline void Tilted(const float z[3], const float place[3], float out[16]) {
    const float k = 1.0f / std::fmax(1.0f + z[2], 1.0e-3f);
    const float m[16] = {1 - z[0] * z[0] * k, -z[0] * z[1] * k,    -z[0],    0,
                         -z[0] * z[1] * k,    1 - z[1] * z[1] * k, -z[1],    0,
                         z[0],                z[1],                z[2],     0,
                         place[0],            place[1],            place[2], 1};
    std::memcpy(out, m, sizeof(m));
}

inline float SmoothStep(float from, float to, float x) {
    const float t = std::fmax(0.0f, std::fmin(1.0f, (x - from) / (to - from)));
    return t * t * (3.0f - 2.0f * t);
}

// The blade and the scabbard are curved, toward +Y. Three other katanas of the game have
// the middle of the blade on a circle of 4.5 to 5.2 blade lengths, level about a fifth of
// the way along. Jin's own is flatter: the boxes of his katana and scabbard end at +5.6
// and +5.3 cm on Y, thickness and all (live, 2026-11-30). At 400 cm the middle of the tip
// alone would be at 5.7. The katana needs about 500 or more, and the scabbard suggests about
// 735. So this is an estimate, and can be changed (sword_curve.txt: the radius, and then
// where it is level). A negative radius bends the other way.
inline constexpr float kCurve = 600.0f;  // cm
inline constexpr float kLevel = 16.0f;   // cm from the guard

// The default unless it is from -50 to 100. NAN is the default too.
inline float ValidLevel(float level) { return level >= -50.0f && level <= 100.0f ? level : kLevel; }

// 0 is straight. Anything that makes no sense is the default. NAN is too.
inline float ValidCurve(float radius) {
    return radius == 0.0f || (std::fabs(radius) >= 150.0f && std::fabs(radius) <= 10000.0f)
               ? radius
               : kCurve;
}

// How far the middle of the blade is from its straight line, `z` cm from the guard.
inline float CurveY(float z, float radius, float level = kLevel) {
    if (radius == 0.0f) {
        return 0.0f;
    }
    const float r = std::fabs(radius);
    const auto depth = [r](float at) { return r - std::sqrt(std::fmax(0.0f, r * r - at * at)); };
    return (radius > 0.0f ? 1.0f : -1.0f) * (depth(z - level) - depth(level));
}

// The sword, `travel` cm out along that circle: every point of the blade follows the next.
inline void AlongCurve(float travel, float radius, float out[16], float level = kLevel) {
    const float straight[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, -travel, 1};
    std::memcpy(out, straight, sizeof(straight));
    if (radius == 0.0f) {
        return;
    }
    const float r = std::fabs(radius);
    const float side = radius > 0.0f ? 1.0f : -1.0f;
    const float depth = r - std::sqrt(std::fmax(0.0f, r * r - level * level));
    const float centre[2] = {side * (r - depth), level};  // Y and Z
    const float angle = side * travel / r;
    const float c = std::cos(angle), s = std::sin(angle);
    // Turned about X, around the middle of the circle.
    out[5] = c;
    out[6] = s;
    out[9] = -s;
    out[10] = c;
    out[13] = centre[0] - (centre[0] * c - centre[1] * s);
    out[14] = centre[1] - (centre[0] * s + centre[1] * c);
}

// How far `m` is rolled round its own Z, once its Z is turned the short way to Z.
inline float Roll(const float m[16]) {
    const float none[3] = {0.0f, 0.0f, 0.0f};
    float t[16];
    Tilted(m + 8, none, t);
    return std::atan2(m[0] * t[4] + m[1] * t[5] + m[2] * t[6],
                      m[0] * t[0] + m[1] * t[1] + m[2] * t[2]);
}

// Turns a joint half way round its own Z, in its place.
inline void TurnHalf(float m[16]) {
    for (int i = 0; i < 3; ++i) {
        m[i] = -m[i];
        m[4 + i] = -m[4 + i];
    }
}

// Where the game's left hand holds the scabbard: the weapon system's scabbard definition
// (ScabbardDef.h KatanaScabbardDef), unchanged: 113 samples with the sword put away, before any
// edit, 95% of them within 0.9 cm and 1.8 degrees (2026-12-01). It is joint 513 in the space of
// joint 592, before that is turned half way. With the sword drawn, the wrist was 2.6 cm from
// here. Its fingers hold it from Z 15.5 to 20.9.
inline constexpr const float (&kHoldWrist)[3] = weapon::kKatanaHoldWrist;
inline constexpr const float (&kHoldX)[3] = weapon::kKatanaHoldX;
inline constexpr const float (&kHoldZ)[3] = weapon::kKatanaHoldZ;
inline constexpr float kHoldTake = 0.15f;  // s for his hand to glide to it
inline constexpr float kHoldMove = 0.25f;  // s for both to glide to the player's hand
// How much deeper in the palm than that (cm): the hand is moved along its fingers (its X).
// In the headset, the scabbard was too near the fingertips. It now crosses the hand 9.0 cm
// along them, like the sword in the same hand, and no longer 11.4.
inline constexpr float kHoldDeeper = weapon::kKatanaHoldDeeper;
// The middle of its fingers (Z), which were at 18.2.
inline constexpr float kHoldMiddle = weapon::kKatanaHoldMiddle;

// That hand in the scabbard's space, turned by `turn` around it. There is only this one
// place, so that the scabbard is always in the middle of the hand (ScabbardDef.h GripHand).
inline void HoldHand(float turn, float out[16]) {
    weapon::GripHand(weapon::KatanaScabbardDef(), turn, out);
}

enum class State {
    Unknown,    // the game's sword cannot be read: nothing is changed
    Stored,
    Drawing,    // the game has been asked to draw it
    Sliding,    // drawn in the game, but the blade is in the scabbard: going out or in
    Held,
    Sheathed,   // drawn in the game, but shown in the scabbard
    Dropped,    // drawn in the game, but shown where it fell
};

// Why a blade near the mouth does not go in (added together).
enum Miss { kNoGrip = 1, kNotAway = 2, kTooFarOff = 4, kTooFarOut = 8, kTooTurned = 16, kTooFast = 32 };

// Whether to light up the scabbard: the player is trying to put the sword away. Not with
// the grip let go, or while it has not left the mouth since it was drawn. Once it starts
// to go in, until it is in line.
inline bool ShowTarget(bool nearMouth, int miss, bool inserting, float lined) {
    return (nearMouth && !(miss & (kNoGrip | kNotAway))) || (inserting && lined < 1.0f);
}

class SwordDraw {
public:
    // Places are in the scabbard joint's frame, before the mod moves that joint.
    struct Input {
        uint64_t now = 0;  // ms
        float dt = 0.0f;   // s
        int drawn = -1;    // in the game: 1 drawn, 0 stored, -1 not known
        bool valid[2] = {};
        bool grip[2] = {};
        bool thumb = false;   // left stick click
        float at[2][3] = {};  // the player's own wrists
        float leftHand[16] = {};  // the same with its angle, like joint 513
        bool bladeValid = false;
        float blade[16] = {};  // the sword in his hand, one image ago
        bool asked = false;    // the player used the game's own way to put it away
        bool canPickUp = false;  // the right hand is at the handle of the dropped sword
        // Jin died (ThrowRelease.h DeathEdge, 2026-12-10): held, it is let go at once, whichever
        // hand and whether or not that hand is known (his arms may be the game's then).
        bool death = false;
        // dual_wield.txt (DualWield.h): the hand that plays the hilt's part (`1`) is the left
        // one, and the caller found its fist on the hilt in the scabbard (LeftFistOnHilt): its
        // press takes the hilt wherever its wrist is (the left wrist is not where the right
        // one's would be, kGrab[1]).
        bool hiltInHand = false;
        // The toss (DualWield.h Catches): that hand caught the dropped sword in the air with its
        // grip already down: it takes it as a press would (with canPickUp).
        bool caught = false;
        bool canPickScabbard = false;  // the left hand can take the dropped scabbard
        bool giveBack = false;   // fast travel
        bool busy = false;       // the bow is being used: do not ask for the sword
        // The game has Jin's body (a finisher, a counter's dash strike, a pair): its animation
        // swings the blade, and that is never the player putting it away (bout 108: the dash
        // strike swept the blade past the mouth with the grip held, and it was sheathed).
        bool gameMove = false;
        // After the game's assassination asked by the lethal tanto's trigger (Backstab.h): back
        // in the hand as before it, whatever the game did with its sword in its move (live,
        // 2026-12-10 16:51:49: the game put it away and the mod's sword went to Stored). Drawn
        // in the game: held at once; put away: the game is asked to draw it, again and again
        // (never "the game refused"), and it is held as soon as it is drawn.
        bool restore = false;
        float curve = kCurve;    // the blade's radius, see ValidCurve
        float level = kLevel;    // where that is level
        bool turned = false;     // the scabbard joint is turned half way (TurnHalf)
        bool aim = false;        // a held scabbard turns toward the right hand in a draw
        float leftToHilt = 1.0e9f;  // cm from the left hand to its place on the drawn hilt
        bool leftOnHilt = false;    // it holds that: it cannot take the scabbard
        bool anchors = false;       // the left hand holds the scabbard as in the game
        // How many times the draw button is pressed, kRetryMs apart, before the game has
        // refused (HorseSword.h: after a dismount, or in the saddle). 1 is once.
        int tries = 1;
        // Start the draw as soon as the handle is taken, not after a pull: in the saddle and
        // in the air, where the game is slower to draw (HorseSword.h).
        bool early = false;
        // A standoff runs (StandoffInput.h): the game draws for its own strike, when Y goes
        // up. A pull on the hilt is the player's draw-cut, which lets Y go, and not a draw
        // by hand: no draw starts, the blade stays in the scabbard, and a sword the game puts
        // away for the face-off is not drawn again. When the game then draws for its strike
        // with the right hand on the hilt, the sword is in his hand at once.
        bool standoff = false;
        // A fight (roommove::InFight: the game's fight flag, or an enemy that attacked or was
        // hit within 8 s and 15 m): the put-away escape waits (bout 208, see HiltAtMouth).
        bool fight = false;
        // A hand may rest on the hilt as long as the player likes (the owner, 2026-12-07: "it
        // auto unsheaths the katana, which it shouldn't do. It should let me hold it for as long
        // as I want"; CameraProbe sets it unless mushin.txt says "hilt escape"): no escape draw
        // (kEscapeMs both hands on it), and a pull starts a draw only while it moves out at
        // kDeliberatePull or more, so the hands' bob or a slow creep never does.
        bool restOnHilt = false;
        // In a block or a parry, or just after (SheatheGuard.h, the weapon system): neither the
        // mouth nor the escape puts it away (Output guardRefused says so).
        bool guard = false;
        // The other hand pinches this blade to wipe it (BladeWipe.h): it stays in the hand.
        // Bout 240: in two wipes the sword left the right hand 0.1 to 0.4 s after the pinch.
        // Held still, slowly, across the body for the wipe, its tip within the mouth's reach
        // and lined up, Enters took it in ("draw: SLIDING (in)" at 88 cm out, the image of
        // "wipe: ENDED, the sword left the right hand"): neither the mouth nor the escape
        // puts it away while it is pinched (the holding hand's own let-go still drops it).
        bool wiping = false;
        // The roof's ridge (RidgeDraw.h KeepOut): the game's no-weapon key is on Jin, and the game
        // will not have its sword drawn here. A hand draw comes out anyway kModWaitMs after the
        // press (the mod holds it: Output modHold), a sword in the hand the game puts away stays
        // there, and one lost for a moment (the hop onto it) with the grip still down comes back.
        // No draw is pressed while it lasts; once it ends, the game is asked to take it over.
        bool keepOut = false;
        // A hand draw the game refused (after WaitMs) becomes the mod's hold too, instead of going
        // back into the scabbard (RidgeDraw.h HoldOnRefusal: the ridge, or any_refusal).
        bool holdOnRefusal = false;
    };
    struct Output {
        State state = State::Unknown;
        bool inReach[2] = {};     // a grip pressed now takes hold
        float reach[2] = {-1.0f, -1.0f};  // cm from the hand to where it takes hold, -1 none
        bool hold[2] = {};        // left: the scabbard, right: the handle
        // How much of `anchor` his right wrist uses. The left one is free: the scabbard
        // goes with it.
        float weight = 0.0f;
        float anchor[3] = {};
        float grab = 0.0f;  // where along the sword (its Z) the right wrist took hold
        float sword[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        float scabbard[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        float leftWrist[3] = {};  // where his drawn left one belongs, with `scabbard` there
        // How much of `leftHand`, the game's grip on the scabbard, his left hand uses.
        float leftShare = 0.0f;
        float leftHand[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        float leftGap = 0.0f;  // cm from the player's hand to it
        float thumbUp = 0.0f;  // how far his thumb holds the guard up, 0 to 1
        bool pushed = false;   // the thumb pushed the hilt up in this image (L3, or a kick)
        float lift = 0.0f;     // cm the thumb holds it up (0: it does not)
        bool moved = false;    // the scabbard is not where the game has it
        float place = 0.0f;    // 1: the sword is in the scabbard, 0: in his hand
        float travel = 0.0f;   // cm the sword is out
        float back = 0.0f;     // cm the scabbard has been moved
        float pull = 0.0f;     // cm the player has pulled the sword out of it
        bool inserting = false;
        float lined = 1.0f;    // on its way in: 1 once it is in line
        bool pressDraw = false;
        int drawTry = 0;         // which of the `tries` that press is, from 0
        bool redrawing = false;  // the game put it away by itself
        bool scabbardDropped = false;  // with the sword, if that is in it
        bool nearMouth = false;  // in his hand, with the blade pointing at the mouth
        int miss = 0;            // see Miss
        // At the mouth in line in a block or a parry (Input guard): it would have gone in.
        bool guardRefused = false;
        // It goes in held by the hand's hold, the grip not pressed (bout 227): no letting go
        // ends it, so it goes all the way in once it is deep enough (kDeep).
        bool stickyInsert = false;
        Escape escape = Escape::None;  // the escape (kEscapeMs) fired in this image
        bool watchdog = false;         // the watchdog (kWatchdogMs) fired in this image
        State stalled = State::Unknown;  // and the state that had not moved
        uint64_t stalledMs = 0;
        // The mod holds the sword itself: the game has it put away (Input keepOut,
        // holdOnRefusal). Shown in the hand all the same (the katana's thing on 637, RaiseKatana).
        bool modHold = false;
        ModHold modHoldStarted = ModHold::None;   // it started in this image, and why
        ModHoldEnd modHoldEnded = ModHoldEnd::None;  // it ended in this image, and why
        bool handBack = false;  // the game is asked to take a held sword over (this image's press)
    };

    // spirit_creator.txt `weapons` (game/DeadSamurai.h, docs/SPIRIT-CREATOR.md stage B): the katana
    // laid on the ground beside the dead samurai, from the scabbard straight to Dropped, as if it had
    // fallen there (its Fallen is set where it lies by the caller). Then as any dropped sword: the
    // game is asked to draw it (Step's redraw), it is shown where it lies, picked up or pulled. Only
    // from Stored or Sheathed, with no hand on it, the scabbard on the belt and no mod hold; false,
    // and nothing changes, otherwise.
    bool PlaceDropped() {
        if ((state_ != State::Stored && state_ != State::Sheathed) || hold_[0] || hold_[1] || scabDropped_ ||
            modHold_ || inserting_) {
            return false;
        }
        state_ = State::Dropped;
        Let();
        redrawing_ = false;
        redrawn_ = 0;
        return true;
    }

    Output Update(const Input& raw) {
        if (raw.drawn < 0 || !(raw.dt >= 0.0f && raw.dt <= 0.5f)) {
            return Restart(raw);
        }
        modStarted_ = ModHold::None;
        modEnded_ = ModHoldEnd::None;
        if (modHold_ && raw.drawn == 1) {
            EndModHold(ModHoldEnd::GameDrew);  // the game took it over: its own from here
        }
        if (!raw.grip[1]) {
            lostHeld_ = 0;  // a held sword lost from sight is wanted back only with the grip down
        }
        // The mod's hold plays the game's part: drawn, for everything below.
        Input in = raw;
        if (modHold_ && in.drawn == 0) {
            in.drawn = 1;
        }
        if (state_ == State::Unknown) {
            state_ = After(in.giveBack && before_ == State::Dropped ? State::Unknown : before_,
                           in.drawn, scabDropped_ && !in.giveBack);
            before_ = State::Unknown;
        }
        curve_ = in.curve;
        level_ = in.level;
        turned_ = in.turned;
        aimOn_ = in.aim;
        anchorsOn_ = in.anchors;
        Hands(in);
        scabDropped_ = scabDropped_ && !in.giveBack;
        // The koiguchi (Koiguchi.h): only a sword in the scabbard can be pushed up.
        const bool inside = state_ == State::Stored || state_ == State::Sheathed ||
                            state_ == State::Drawing ||
                            (state_ == State::Sliding && !inserting_);
        const bool thumbed = koi_.Edge(in.thumb, hold_[0], inside);
        const bool wasInserting = inserting_;
        const bool letGo = hold_[1] && was_[1] && !in.grip[1];
        const bool pressed0 = in.grip[0] && !was_[0];
        const bool pressed1 = in.grip[1] && !was_[1];
        const bool released0 = hold_[0] && was_[0] && !in.grip[0] && known_[0];
        const bool released1 = was_[1] && !in.grip[1];
        for (int side = 0; side < 2; ++side) {
            const bool pressed = side == 0 ? pressed0 : pressed1;
            if (pressed && inReach_[side] && CanTake(side) && !hold_[side]) {
                Take(side);
            }
            // Going in held by the hand's hold (no grip pressed, bout 227): the hand keeps it
            // while it is seen; a press makes it the grip's again.
            const bool sticky = side == 1 && stickyInsert_ && inserting_ && known_[1] && !in.grip[1];
            if (!sticky && (!in.grip[side] || !known_[side] || !CanTake(side))) {
                hold_[side] = false;
            }
            if (side == 1 && in.grip[1]) {
                stickyInsert_ = false;
            }
            was_[side] = in.grip[side];
        }
        if (released0 && FromHip() > kHip && state_ != State::Drawing &&
            state_ != State::Sliding) {
            DropScabbard();
        } else if (scabDropped_ && pressed0 && in.canPickScabbard && known_[0]) {
            TakeScabbard();
        }
        inserting_ = inserting_ && hold_[1];
        koi_.Step(thumbed, hold_[0], in.thumb, in.standoff, hold_[1],
                  state_ == State::Stored || state_ == State::Sheathed, in.now);
        const bool pushedAgain = thumbed && !inserting_ && Seated();

        const float back = std::exp(-in.dt / 0.08f);
        MoveScabbard(in.dt, back);
        float pulled[3];
        float pull = Measure(pulled);
        const bool wasSliding = state_ == State::Sliding;
        const State stateWas = state_;
        escape_ = Escape::None;
        watchdog_ = false;
        // How fast the pull grows (Input::restOnHilt): from the hand's own taking of the hilt.
        if (hold_[1] && pullKnown_ && in.dt > 0.0f && in.dt <= 0.25f && std::isfinite(pull)) {
            pullRate_ += ((pull - lastPull_) / in.dt - pullRate_) *
                         (1.0f - std::exp(-in.dt / kPullRateTime));
        } else {
            pullRate_ = 0.0f;
        }
        pullKnown_ = hold_[1] && std::isfinite(pull);
        lastPull_ = pull;
        Step(in, pull, wasInserting, letGo, pressed1, released1);
        Watch(in);
        if (inserting_ && !wasSliding) {
            pull = Measure(pulled);  // it starts from where the sword is now
        }

        const bool slides = state_ == State::Sliding;
        koi_.PushDown(anchorsOn_ && (Seated() || state_ == State::Drawing) && !inserting_,
                      hold_[1], start_[2] - right_[2]);
        const float floor = koi_.Floor();
        const bool again = pushedAgain && anchorsOn_ && state_ == stateWas && Seated();
        // The blade goes with a hand on the handle from the moment it takes hold, also while
        // the game is asked to draw it. It used to wait in the scabbard until the game had
        // drawn, and then catch up: 3 to 12 cm behind as it began to slide in the logs of
        // 2026-12-03, and 25 cm once, where the game took 190 ms to draw just after a landing.
        const bool before = state_ == State::Stored || state_ == State::Sheathed;
        const bool drives = hold_[1] && !inserting_ &&
                            (slides || state_ == State::Drawing || before);
        if (slides || state_ == State::Drawing || (before && hold_[1])) {
            // In a standoff the blade stays in (or at the thumb's koiguchi): the pull is the
            // draw-cut that lets Y go, and the game draws for its strike. Elsewhere, before the
            // draw, a hand that rests on a hilt the thumb holds up hardly moves it (Loose, from
            // the koiguchi): only its own pull past that starts the draw (Step).
            const float want = before ? (in.standoff ? floor
                                                     : std::fmax(floor, floor + Loose(pull - floor,
                                                                                      in.early)))
                                      : std::fmax(pull, floor);
            if (again || (drives && !drove_)) {  // from where it is: nothing jumps, nothing waits
                lag_ = travel_ - want;
            } else if (drives) {  // a jump is caught up, as a gap at the start is
                const float jump = want - wantWas_;
                const float most = kQuickest * std::fmax(in.dt, 1.0f / kHandRate);
                if (std::fabs(jump) > most) {
                    lag_ -= jump - std::copysign(most, jump);
                }
            }
            wantWas_ = want;
            if (slides) {
                lined_ = std::fmin(1.0f, lined_ + in.dt / kLineUp);
            }
            if (inserting_ && lined_ < 1.0f) {
                // Lines up with its tip at the mouth, and then catches up with the hand.
                lag_ = std::fmax(0.0f, kOutside - pull);
            } else {
                // Only a gap or a jump is caught up: a steady pull is followed exactly.
                lag_ *= std::exp(-in.dt / (inserting_ ? 0.09f : 0.04f));
            }
            if (hold_[1]) {
                const float was = travel_;
                travel_ = std::fmax(0.0f, want + lag_);
                if (in.dt > 1.0e-4f) {  // how fast it slides, for when it comes free
                    rate_ += ((travel_ - was) / in.dt - rate_) *
                             (1.0f - std::exp(-in.dt / kRateTime));
                }
            } else {
                lag_ = rate_ = 0.0f;
                travel_ = koi_.Settle(travel_, back);
            }
        } else if (state_ == State::Held && leave_ < 1.0f) {
            Leave(in.dt);
        } else if (before && koi_.Up()) {
            // The koiguchi: the thumb holds the hilt up out of the mouth, with no draw behind
            // it, while the left hand holds the scabbard and the click is held (in a standoff
            // until the scabbard is let go), in a standoff and since bout 208 everywhere: see Step.
            travel_ = koi_.Settle(travel_, back);
            rate_ = 0.0f;
        } else {
            travel_ = travel_ * back < 0.01f ? 0.0f : travel_ * back;
            rate_ = 0.0f;
        }
        drove_ = drives;
        koi_.Seat(slides, before, travel_);  // all the way in: it needs the thumb again
        Pose();

        if (slides) {
            place_ = 1.0f;  // on its way in, Pose() starts from where it was in his hand
        } else if (state_ == State::Sheathed) {
            place_ = 1.0f;
        } else if (state_ == State::Held) {  // once it is out, and gently
            place_ = leave_ < 1.0f ? 1.0f - SmoothStep(0.0f, 1.0f, leave_) : 0.0f;
        } else {
            // The game has it in the scabbard. Its joint in the hand is put there too: the
            // game moves the sword to that joint the moment it draws it, which would show
            // it in his hand for an image. On the ground, the caller places it.
            place_ = state_ == State::Stored || state_ == State::Drawing ? 1.0f : 0.0f;
        }
        // Until it turns to the player's hand, his own stays on the handle, which slides on
        // with the rest of the blade. It used to stay where the blade came free, and to let
        // go of it over 0.36 s, while the handle went on by up to 36 cm (without anchors.txt).
        const bool leaving = state_ == State::Held && leave_ < 1.0f;
        if (hold_[1] || leaving) {
            ToModel(offset_, sword_, anchor_);
        }
        weight_ = hold_[1]  ? std::fmin(1.0f, weight_ + in.dt / 0.12f)
                  : leaving ? std::fmin(weight_, place_)
                            : std::fmax(0.0f, weight_ - in.dt / kLetGo);

        Output out;
        out.state = state_;
        out.pull = pull;
        out.travel = travel_;
        out.back = Length(base_ + 12);
        out.inserting = inserting_;
        out.moved = !AtHome();
        out.place = place_;
        out.lined = inserting_ ? lined_ : 1.0f;
        out.weight = SmoothStep(0.0f, 1.0f, weight_);
        std::memcpy(out.anchor, anchor_, sizeof(out.anchor));
        out.grab = offset_[2];
        std::memcpy(out.sword, sword_, sizeof(out.sword));
        std::memcpy(out.scabbard, base_, sizeof(out.scabbard));
        out.leftShare = SmoothStep(0.0f, 1.0f, leftTime_);
        std::memcpy(out.leftHand, leftHand_, sizeof(out.leftHand));
        const float gap[3] = {leftHand_[12] - hand_[12], leftHand_[13] - hand_[13],
                              leftHand_[14] - hand_[14]};
        out.leftGap = out.leftShare > 0.0f ? Length(gap) : 0.0f;
        // With the guard, and not once the blade is further out than a thumb can reach.
        out.pushed = thumbed;
        out.lift = koi_.Floor();
        out.thumbUp = (slides || before || state_ == State::Drawing) && koi_.Up() && !inserting_
                          ? koiguchi::GuardUp(travel_)
                          : 0.0f;
        for (int i = 0; i < 3; ++i) {
            out.leftWrist[i] =
                hand_[12 + i] + (out.leftShare > 0.0f ? gap[i] * out.leftShare : 0.0f);
        }
        for (int side = 0; side < 2; ++side) {
            out.hold[side] = hold_[side];
            // The left grip is the game's guard except at the scabbard.
            out.inReach[side] = inReach_[side] && CanTake(side);
            out.reach[side] = CanTake(side) ? reach_[side] : -1.0f;
        }
        out.scabbardDropped = scabDropped_;
        out.inReach[0] = out.inReach[0] || (scabDropped_ && in.canPickScabbard && known_[0]);
        // It is the right grip that holds the sword, so it never reaches the game then.
        out.inReach[1] = out.inReach[1] || state_ == State::Held ||
                         (state_ == State::Dropped && in.canPickUp && known_[1]);
        out.nearMouth = state_ == State::Held && nearMouth_;
        out.miss = out.nearMouth ? miss_ : 0;
        out.guardRefused = guardRefused_ && state_ == State::Held;
        out.stickyInsert = stickyInsert_ && inserting_;
        out.escape = escape_;
        out.watchdog = watchdog_;
        out.stalled = stalled_;
        out.stalledMs = stalledMs_;
        out.redrawing = redrawing_ && Out();
        if (state_ == State::Drawing) {
            out.pressDraw = Pressing(in.now - since_, in.tries, &out.drawTry);
        } else if (out.redrawing) {
            out.pressDraw = Pressing(in.now - redrawn_, in.tries, &out.drawTry);
        }
        StepModHold(raw, &out);
        return out;
    }

private:
    static constexpr uint64_t kDrawMs = 120;  // LB: it drew within 1/60 s
    static constexpr uint64_t kDrawWaitMs = 800;
    static constexpr uint64_t kRedrawMs = 3000;  // twice within this: the game wins
    // From one press to the next (`tries`), each down for kRetryDownMs: the game takes a
    // press within 1/60 s, so a shorter gap only finds the moment it will draw sooner.
    static constexpr uint64_t kRetryMs = 150;
    static constexpr uint64_t kRetryDownMs = 90;
    static constexpr int kMostTries = 16;
    // The mod's hold (Input keepOut): on the ridge the game has this long to draw a hand draw
    // itself (it draws within 35 ms when it will: 2026-12-18 09:26:35.896 DRAWING, .931 drawn).
    static constexpr uint64_t kModWaitMs = 250;
    // A sword held when it was lost from sight comes back within this, the grip down all along
    // (the thatch climb before the ridge put it away at 09:26:44.352, the ridge came after it).
    static constexpr uint64_t kRestoreMs = 4000;
    // Off the ridge, a sword the mod holds is offered to the game (one press) this often.
    static constexpr uint64_t kHandBackMs = 3000;

    static int Tries(int tries) { return tries < 1 ? 1 : tries > kMostTries ? kMostTries : tries; }
    // How long the game has to draw it: after the last press, as long as after one.
    static uint64_t WaitMs(int tries) {
        return kDrawWaitMs + static_cast<uint64_t>(Tries(tries) - 1) * kRetryMs;
    }
    // Whether the button is down `elapsed` ms after the first press, and which press it is.
    static bool Pressing(uint64_t elapsed, int tries, int* which) {
        const uint64_t press = elapsed / kRetryMs;
        if (press >= static_cast<uint64_t>(Tries(tries))) {
            return false;
        }
        *which = static_cast<int>(press);
        return elapsed - press * kRetryMs < (Tries(tries) > 1 ? kRetryDownMs : kDrawMs);
    }
    static constexpr float kLostSeconds = 0.3f;
    static constexpr float kIdentity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    static constexpr float kPi = 3.1415927f;

    static float Length(const float v[3]) { return std::hypot(v[0], v[1], v[2]); }

    // Not known, or the pose stopped for a while (a menu or a load). The sword is only in
    // his hand or on the ground afterwards if it was before, and the scabbard too. A grip
    // let go meanwhile does not drop anything. Fast travel is often this very image.
    Output Restart(const Input& in) {
        const bool keeps = state_ == State::Held || state_ == State::Dropped;
        State before = keeps ? state_ : before_;
        if (in.giveBack && before == State::Dropped) {
            before = State::Unknown;
        }
        SwordDraw next;
        next.scabDropped_ = scabDropped_ && !in.giveBack;
        next.haveGrip_ = haveGrip_;
        std::memcpy(next.grip_, grip_, sizeof(grip_));
        next.before_ = in.drawn < 0 ? before : State::Unknown;
        // A sword in the hand lost from sight (the hop onto the ridge): when, and whether the mod
        // held it, for the restore (Step, Stored). Kept through every image it stays not known.
        // Only while the grip stays down the whole time: let go, it is no longer wanted out.
        if (state_ == State::Held && !in.giveBack && in.grip[1]) {
            next.lostHeld_ = in.now ? in.now : 1;
            next.lostHeldMod_ = modHold_;
        } else if (!in.giveBack && in.grip[1]) {
            next.lostHeld_ = lostHeld_;
            next.lostHeldMod_ = lostHeldMod_;
        }
        if (modHold_) {
            next.modEnded_ = ModHoldEnd::Lost;
        }
        for (int side = 0; side < 2; ++side) {
            next.was_[side] = in.grip[side];  // a grip already held takes nothing
        }
        next.koi_.Restart(in.thumb);
        if (in.drawn >= 0) {
            next.state_ = After(before, in.drawn, next.scabDropped_);
        }
        next.place_ =
            next.state_ == State::Sheathed || next.state_ == State::Stored ? 1.0f : 0.0f;
        *this = next;
        Output out;
        out.state = state_;
        out.place = place_;
        out.scabbardDropped = scabDropped_;
        out.modHoldEnded = modEnded_;
        modEnded_ = ModHoldEnd::None;
        return out;
    }

    // The game has to have it drawn.
    bool Out() const {
        return state_ == State::Held || state_ == State::Sliding || state_ == State::Dropped;
    }

    // A sword in his hand cannot have been put in a scabbard that is on the ground. After a
    // death, both were gone until a fast travel: the game has it put away as it loads.
    static State After(State before, int drawn, bool noScabbard) {
        return before == State::Dropped                  ? State::Dropped
               : before == State::Held && noScabbard ? State::Held
               : drawn == 0                              ? State::Stored
               : before == State::Held  ? State::Held
                                        : State::Sheathed;
    }

    // Nothing can be drawn from a scabbard on the ground. Picking it up is separate.
    bool CanTake(int side) const {
        if (scabDropped_) {
            return false;
        }
        return state_ == State::Stored || state_ == State::Drawing ||
               state_ == State::Sliding || state_ == State::Sheathed ||
               ((state_ == State::Held || state_ == State::Dropped) && side == 0);
    }

    bool AtHome() const {
        return Length(base_ + 12) <= 0.05f && base_[0] >= 0.99999f && base_[10] >= 0.99999f;
    }

    // Held, it keeps its place and angle in the hand. Let go, it goes back to the holster,
    // where it may turn around its mouth.
    void MoveScabbard(float dt, float back) {
        if (hold_[0]) {
            Approach(dt);
            Compose(grip_, hand_, base_);
            Aim(dt);
            if (anchored_) {  // he goes with it, however it is turned
                float own[16];
                HoldHand(leftTurn_, own);
                Compose(own, base_, leftHand_);
            }
            swivel_[0] = swivel_[1] = 0.0f;
            swivel_[2] = 1.0f;
        } else {
            aimed_ = aim_[0] = aim_[1] = aim_[2] = 0.0f;
            leftTime_ = std::fmax(0.0f, leftTime_ - dt / kHoldMove);
            Swivel(dt);
            const float mouth[3] = {0.0f, 0.0f, 0.0f};
            float home[16];
            Tilted(swivel_, mouth, home);
            const bool still = swivel_[2] >= 0.99999f;
            // From the hand, it goes back gently. Only turning on the hip is quick.
            const bool onHip = Length(base_ + 12) <= 0.05f;
            const float share = 1.0f - (onHip ? std::exp(-dt / kSwivelFollow) : back);
            if ((still && AtHome()) || !Blend(base_, home, share, base_)) {
                std::memcpy(base_, home, sizeof(base_));
            }
            if (inserting_) {  // where the sword came from does not turn with the scabbard
                nativesword::Carry(entryHome_, base_, kIdentity, entry_);
            }
        }
        ToLocal(at_[1], base_, right_);  // walking, turning or moving it is not a pull
    }

    // How far the player has taken the scabbard from the hip. Its own glide to the hand
    // does not count, so that only grabbing it and letting go cannot drop it.
    float FromHip() const {
        const float away = Length(base_ + 12);
        float taken[16];
        if (!anchored_) {
            return away;
        }
        Compose(gripFrom_, hand_, taken);
        return std::fmin(away, Length(taken + 12));
    }

    // The blade in the scabbard, where the thumb can hold it up: put away (or shown so), or
    // sliding out. Not on its way in.
    bool Seated() const {
        return state_ == State::Stored || state_ == State::Sheathed ||
               (state_ == State::Sliding && !inserting_);
    }

    // First his hand goes to the scabbard, and then both go to the player's hand. Not
    // while the right hand holds the handle: the pull is measured on the scabbard, and
    // with Aim() this glide alone took one from 20 cm to 49.
    void Approach(float dt) {
        if (!anchored_) {
            leftTime_ = std::fmax(0.0f, leftTime_ - dt / kHoldMove);
            return;
        }
        leftTime_ = std::fmin(1.0f, leftTime_ + dt / kHoldTake);
        if (leftTime_ >= 1.0f && !hold_[1]) {
            near_ = std::fmin(1.0f, near_ + dt / kHoldMove);
        }
        Blend(gripFrom_, gripTo_, SmoothStep(0.0f, 1.0f, near_), grip_);
    }

    // The game's grip on the scabbard, as the scabbard in the hand's space.
    bool HoldGrip() {
        float own[16];
        leftTurn_ = turned_ ? kPi : 0.0f;
        HoldHand(leftTurn_, own);
        return nativesword::Carry(kIdentity, own, kIdentity, gripTo_);
    }

    // In a draw, a held scabbard turns toward the right hand. Its line would otherwise come
    // only from the left hand's angle: 10 degrees of that moved the drawn right hand 19 cm.
    // `base_` is where the left hand has it, and is turned here. `aim_` is the axis times
    // the angle, in the space of that scabbard, around the place where it is held.
    void Aim(float dt) {
        float held[3], hand[3], rest[3], goal[3] = {0.0f, 0.0f, 0.0f};
        ToLocal(hand_ + 12, base_, held);
        const float pivot[3] = {0.0f, 0.0f, std::fmax(0.0f, std::fmin(40.0f, held[2]))};
        const bool draws = aimOn_ && state_ == State::Sliding && hold_[1] && !inserting_;
        if (draws) {
            float along[16];
            AlongCurve(travel_, curve_, along, level_);
            ToModel(offset_, along, rest);  // where the hand is on the sword now
            ToLocal(at_[1], base_, hand);
            for (int i = 0; i < 3; ++i) {
                rest[i] -= pivot[i];
                hand[i] -= pivot[i];
            }
            const float axis[3] = {rest[1] * hand[2] - rest[2] * hand[1],
                                   rest[2] * hand[0] - rest[0] * hand[2],
                                   rest[0] * hand[1] - rest[1] * hand[0]};
            const float sine = Length(axis);
            if (sine > 1.0e-3f) {
                const float angle = std::atan2(
                    sine, rest[0] * hand[0] + rest[1] * hand[1] + rest[2] * hand[2]);
                // Behind it there is no short way round, and so no turn.
                const float turn = std::fmin(kSwivel, angle) *
                                   (1.0f - SmoothStep(1.57f, 2.6f, angle)) *
                                   SmoothStep(2.0f, 15.0f, travel_);
                for (int i = 0; i < 3; ++i) {
                    goal[i] = axis[i] / sine * turn;
                }
            }
            aimed_ = std::fmin(1.0f, aimed_ + dt / kAimTime);
        } else {
            aimed_ = 0.0f;
        }
        // Once it has started, at once: a delay would let the left hand shake it again.
        // After a draw, it stays until the blade is in his hand, as on the hip: the blade
        // turns from the scabbard's line, which must not swing about meanwhile.
        const bool keeps = state_ == State::Held && leave_ < 1.0f;
        const float share = draws ? aimed_ : keeps ? 0.0f : 1.0f - std::exp(-dt / kSwivelTime);
        for (int i = 0; i < 3; ++i) {
            aim_[i] += (goal[i] - aim_[i]) * share;
        }
        const float angle = Length(aim_);
        if (!(angle > 1.0e-5f)) {
            return;
        }
        const float n[3] = {aim_[0] / angle, aim_[1] / angle, aim_[2] / angle};
        const float c = std::cos(angle), s = std::sin(angle);
        float turn[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        for (int row = 0; row < 3; ++row) {
            for (int k = 0; k < 3; ++k) {
                turn[row * 4 + k] = (row == k ? c : 0.0f) + n[row] * n[k] * (1.0f - c);
            }
        }
        turn[1] += n[2] * s;
        turn[2] -= n[1] * s;
        turn[4] -= n[2] * s;
        turn[6] += n[0] * s;
        turn[8] += n[1] * s;
        turn[9] -= n[0] * s;
        for (int k = 0; k < 3; ++k) {
            turn[12 + k] = pivot[k] - pivot[2] * turn[8 + k];
        }
        float turned[16];
        Compose(turn, base_, turned);
        std::memcpy(base_, turned, sizeof(base_));
    }

    // Which way the scabbard points on the hip: toward the hand, in the same way for a draw
    // and for putting it away. After a draw it keeps that until the blade is in his hand.
    void Swivel(float dt) {
        float goal[3] = {0.0f, 0.0f, 1.0f};
        if (state_ == State::Sliding && hold_[1]) {
            // From where the hand would be with the sword all the way in. Measured from
            // the holster, so that turning the scabbard cannot feed back.
            const float* rest = inserting_ ? offset_ : start_;
            const float away[3] = {rest[0] - at_[1][0], rest[1] - at_[1][1],
                                   rest[2] - at_[1][2]};
            const float pulled = Length(away);
            const float side = std::hypot(away[0], away[1]);
            if (pulled > 1.0e-3f && side > 1.0e-3f) {
                const float angle = std::fmin(kSwivel, std::atan2(side, away[2])) *
                                    SmoothStep(2.0f, 15.0f, pulled);
                goal[0] = std::sin(angle) * away[0] / side;
                goal[1] = std::sin(angle) * away[1] / side;
                goal[2] = std::cos(angle);
            }
        } else if (state_ == State::Held && leave_ < 1.0f) {
            std::memcpy(goal, swivel_, sizeof(goal));
        }
        const float share = 1.0f - std::exp(-dt / kSwivelTime);
        for (int i = 0; i < 3; ++i) {
            swivel_[i] += (goal[i] - swivel_[i]) * share;
        }
        const float size = Length(swivel_);
        for (float& v : swivel_) {
            v /= size;
        }
    }

    // Where to take hold, on the sword or the scabbard. The places were measured before
    // the joint was turned, and stay where they are on his hip.
    void Grab(int side, float out[3]) const {
        out[0] = turned_ ? -kGrab[side][0] : kGrab[side][0];
        out[1] = turned_ ? -kGrab[side][1] : kGrab[side][1];
        out[2] = kGrab[side][2];
    }

    // The sword, from its place in the scabbard: along their curve, and never turned from it.
    void Pose() {
        float local[16];
        AlongCurve(travel_, curve_, local, level_);
        if (inserting_ && lined_ < 1.0f) {
            // First back along its own line until its tip is outside, and then into line.
            float from[16];
            std::memcpy(from, entry_, sizeof(from));
            const float end[3] = {0.0f, CurveY(kClear, curve_, level_), kClear};  // the tip
            float tip[3];
            ToModel(end, from, tip);
            const float out =
                from[10] > 0.1f ? std::fmax(0.0f, (tip[2] + 2.0f) / from[10]) : 0.0f;
            const float share = SmoothStep(0.0f, 0.5f, lined_);
            for (int i = 0; i < 3; ++i) {
                from[12 + i] -= from[8 + i] * out * share;
            }
            // Around its tip, which stays outside. Around the handle, the tip would
            // swing past the mouth in the middle of the turn.
            const float turn = SmoothStep(0.5f, 1.0f, lined_);
            float tips[2][3], mixed[16];
            ToModel(end, from, tips[0]);
            ToModel(end, local, tips[1]);
            if (Blend(from, local, turn, mixed)) {
                for (int i = 0; i < 3; ++i) {
                    mixed[12 + i] = tips[0][i] + (tips[1][i] - tips[0][i]) * turn -
                                    mixed[4 + i] * end[1] - mixed[8 + i] * end[2];
                }
                std::memcpy(local, mixed, sizeof(local));
            }
        }
        Compose(local, base_, sword_);
    }

    // How far the right hand has pulled, and where it is from its start, both measured
    // on the scabbard: the left hand moving that away counts as well.
    float Measure(float pulled[3]) {
        for (int i = 0; i < 3; ++i) {
            pulled[i] = hold_[1] && !inserting_ ? right_[i] - start_[i] : 0.0f;
        }
        if (!hold_[1]) {
            return 0.0f;
        }
        if (inserting_) {  // only along the scabbard, so it goes in straight
            depth_ = std::fmax(0.0f, entered_ - (right_[2] - from_));
            if (depth_ <= deepest_ || lined_ < 1.0f) {
                deepest_ = depth_;
                std::memcpy(deepestAt_, right_, sizeof(deepestAt_));
            }
            return depth_;
        }
        return Outward(pulled);
    }

    // Whether a sword on its way in was pulled back out, and is now as far out as a draw
    // needs, measured in the same way. It used to need 94 cm, and only along the
    // scabbard: it was stuck after 63 cm in the headset. Not while it lines up, and not
    // by a hand that mostly moves sideways, which the swivel on the hip also looks like.
    bool PulledBack() const {
        const float back[3] = {right_[0] - deepestAt_[0], right_[1] - deepestAt_[1],
                               right_[2] - deepestAt_[2]};
        // From where the hand is with the sword all the way in, like `start_`.
        const float pulled[3] = {right_[0] - offset_[0], right_[1] - offset_[1],
                                 right_[2] - offset_[2]};
        return lined_ >= 1.0f && Outward(back) >= kPullBack &&
               -back[2] >= 0.3f * Length(back) &&
               Outward(pulled) >= (koi_.Loose() ? kFreeThumb : kFree);
    }

    static float Outward(const float pulled[3]) {
        const float size = Length(pulled);
        if (!(size > 1.0e-3f)) {
            return 0.0f;
        }
        // Pushing it further in never counts. A small move to the side does not either,
        // so that it cannot start a draw. A longer pull counts in full in any direction
        // away from the scabbard: it used not to, and in the headset the hands were
        // 82 cm further apart, 91 degrees off, while the sword did not move at all.
        const float from = -0.6f * SmoothStep(5.0f, 20.0f, size);
        return size * SmoothStep(from, from + 0.3f, -pulled[2] / size);
    }

    void Take(int side) {
        if (side == 0) {  // it does not move: its place in the hand is kept from here
            haveGrip_ = nativesword::Carry(base_, hand_, kIdentity, grip_);
            hold_[0] = haveGrip_;
            anchored_ = anchorsOn_ && haveGrip_ && HoldGrip();
            std::memcpy(gripFrom_, grip_, sizeof(gripFrom_));
            near_ = 0.0f;
            return;
        }
        hold_[1] = true;
        ToLocal(at_[1], sword_, offset_);
        ToLocal(at_[1], base_, start_);
        start_[2] += travel_;  // so that the pull is exactly how far it is out
        lag_ = 0.0f;
    }

    void DropScabbard() {
        scabDropped_ = true;
        hold_[0] = hold_[1] = false;
        std::memcpy(base_, kIdentity, sizeof(base_));
        for (int i = 0; i < 3; ++i) {
            swivel_[i] = i == 2 ? 1.0f : 0.0f;
        }
        travel_ = weight_ = 0.0f;
    }

    // It comes to the hand as it was last held. With anchors, always in the game's own
    // grip: after dying, it used to keep one from before.
    void TakeScabbard() {
        anchored_ = anchorsOn_ && HoldGrip();
        if (anchored_) {
            std::memcpy(grip_, gripTo_, sizeof(grip_));
            std::memcpy(gripFrom_, gripTo_, sizeof(gripFrom_));
            near_ = 1.0f;
            haveGrip_ = true;
        } else if (!haveGrip_) {
            float base[16], grab[3];
            std::memcpy(base, kIdentity, sizeof(base));
            Grab(0, grab);
            for (int i = 0; i < 3; ++i) {
                base[12 + i] = hand_[12 + i] - grab[i];
            }
            haveGrip_ = nativesword::Carry(base, hand_, kIdentity, grip_);
        }
        hold_[0] = haveGrip_;
        scabDropped_ = !haveGrip_;
    }

    // The last place of a hand that was lost for a moment.
    void Hands(const Input& in) {
        for (int side = 0; side < 2; ++side) {
            const float* at = in.at[side];
            const bool seen = in.valid[side] && std::isfinite(at[0]) && std::isfinite(at[1]) &&
                              std::isfinite(at[2]) &&
                              (side == 1 || nativesword::Rigid(in.leftHand));
            if (seen) {
                std::memcpy(at_[side], at, sizeof(at_[side]));
                known_[side] = true;
                lost_[side] = 0.0f;
                if (side == 0) {
                    std::memcpy(hand_, in.leftHand, sizeof(hand_));
                }
            } else {
                lost_[side] += in.dt;
                known_[side] = known_[side] && lost_[side] < kLostSeconds;
            }
            float grab[3], target[3];  // where the sword or the scabbard is now
            Grab(side, grab);
            ToModel(grab, side == 1 ? sword_ : base_, target);
            const float distance = std::hypot(at_[side][0] - target[0],
                                              at_[side][1] - target[1],
                                              at_[side][2] - target[2]);
            inReach_[side] = known_[side] && (distance <= kReach[side] || (side == 1 && in.hiltInHand));
            reach_[side] = known_[side] ? distance : -1.0f;
            if (side == 0 && state_ == State::Held &&
                (in.leftOnHilt || in.leftToHilt < distance)) {
                inReach_[0] = false;  // the grip is for the hilt
            }
        }
    }

    // Whether the blade points into the mouth, with its tip just inside, measured on the
    // scabbard. It has to be well away from there first, so that a sword that has just
    // come out is not put back.
    bool Enters(const Input& in) {
        nearMouth_ = false;
        pointsIn_ = false;
        miss_ = 0;
        if (scabDropped_ || in.gameMove || !in.bladeValid || !known_[1] ||
            !nativesword::Carry(in.blade, base_, kIdentity, blade_)) {
            return false;
        }
        const float* z = blade_ + 8;
        const float to[3] = {-blade_[12], -blade_[13], -blade_[14]};  // to the mouth
        const float along = to[0] * z[0] + to[1] * z[1] + to[2] * z[2];
        const float off = std::hypot(to[0] - z[0] * along, to[1] - z[1] * along,
                                     to[2] - z[2] * along);
        pointsIn_ = z[2] > kPointsIn;
        // In the headset, misses were up to 24 cm off (9 of 10), and half were turned by
        // 57 degrees or more.
        constexpr float kTurned = 0.25f;
        // The scabbard in the left hand takes a little more: a blade turned up to 90 degrees
        // (kPointsIn), but no further off than on the hip. Bouts 160 to 168 (the owner: "make
        // it easier to sheathe") had it take 110 degrees and 34 cm off, from 88 misses at a
        // median of 102 degrees and 25 cm. That is where a sword is held beside a held
        // scabbard (the owner, 2026-12-06: "if you hold the katana by the holster with the
        // scabbard empty, it will instantly sheath, and we gotta make sure that doesn't
        // happen"): in the logs of 2026-12-06, 13 times within 0.7 s of the left grip taking
        // the scabbard, the blade 31 to 40 cm off and turned 92 to 143 degrees the image before
        // it was taken in, and again a second after each pull back out while it was held.
        // Only a tip that goes into the mouth goes in.
        if (off > 30.0f || along > kClear + 8.0f || z[2] < kTurned - 0.15f) {
            armed_ = true;
        }
        // Or once it has been in the hand a while (2026-12-03: drawn, then put back along the
        // held scabbard 2 to 8 cm off, refused as "not away yet" for 7 s).
        if (!armed_ && state_ == State::Held) {
            if (heldAt_ == 0) {
                heldAt_ = in.now ? in.now : 1;
            } else if (in.now >= heldAt_ + kArmMs) {
                armed_ = true;
            }
        }
        // Only a blade that was moving slowly goes in (bout 125, the owner: "biggest jank
        // was the sword being too easy to put in when trying to swing": a swing past the hip,
        // lined up with the mouth, was taken in at 88 cm out). Its speed against the scabbard
        // in the image before this one: a swing is fast before it reaches the mouth, putting
        // it away is slow.
        const float* tip = blade_ + 12;
        float speed = 0.0f;
        if (tipKnown_ && in.dt > 0.0f) {
            speed = std::hypot(tip[0] - lastTip_[0], tip[1] - lastTip_[1], tip[2] - lastTip_[2]) /
                    in.dt;
        }
        std::memcpy(lastTip_, tip, sizeof(lastTip_));
        tipKnown_ = true;
        const bool slow = lastSpeed_ <= kSheatheSpeed;
        lastSpeed_ = std::isfinite(speed) ? speed : 0.0f;
        nearMouth_ = off <= 40.0f && along >= 30.0f && along <= kClear + 40.0f;
        // Wider than before (20 cm off, 50 in): the same day's misses were 16 to 25 cm off
        // and up to 56 cm in.
        // The weapon in the hand by the hand's hold state, not the grip button (bout 227: a
        // katana held with the grip let go was refused NO-GRIP at the mouth, in line). Enters
        // is asked only while it is Held, by either hand (the left plays the hilt's part).
        miss_ = (in.grip[1] || state_ == State::Held ? 0 : kNoGrip) | (armed_ ? 0 : kNotAway) |
                (off <= 24.0f ? 0 : kTooFarOff) |
                (along >= kClear - 58.0f && along <= kClear - 2.0f ? 0 : kTooFarOut) |
                // Wider only with the left hand on the scabbard (bout 171: one-handed swings near
                // the hip went in mid-fight).
                ((hold_[0] ? pointsIn_ : z[2] >= kTurned) ? 0 : kTooTurned) |
                (slow ? 0 : kTooFast);
        return miss_ == 0;
    }

    void Step(const Input& in, float pull, bool wasInserting, bool letGo, bool pressed1,
              bool released1) {
        if (in.restore && Restore(in)) {
            return;
        }
        // The ridge (keepOut): a sword out of the scabbard the game puts away stays where it is,
        // held by the mod (no press: the game would refuse it there).
        const bool keepItOut = in.keepOut && !in.asked && !in.busy && !in.standoff;
        if ((state_ == State::Dropped || (state_ == State::Held && scabDropped_)) &&
            in.drawn == 0 && keepItOut) {
            StartModHold(ModHold::Kept, in.now);
            redrawing_ = false;
        } else if ((state_ == State::Dropped || (state_ == State::Held && scabDropped_)) &&
            in.drawn == 0) {
            // The game may refuse for a while, such as with the bow out. That must not
            // give it back, so this asks again later, but not while the bow is used. It
            // is the same in his hand without a scabbard, as it has nowhere else to go.
            if (redrawing_ && in.now - redrawn_ >= WaitMs(in.tries)) {
                redrawing_ = false;
            } else if (!redrawing_ && !in.busy && !in.standoff &&
                       (redrawn_ == 0 || in.now - redrawn_ >= kRedrawMs)) {
                redrawing_ = true;
                redrawn_ = in.now;
            }
        } else if (Out() && in.drawn == 0 && keepItOut) {
            StartModHold(ModHold::Kept, in.now);
            redrawing_ = false;
        } else if (Out() && in.drawn == 0) {
            if (!redrawing_) {
                // `busy`: the bow is up (LT, or the left grip holds it). The game puts the
                // sword away for it, as it does for its own LT: that is not drawn again.
                // Nor in a standoff, where the game puts it away for the face-off.
                if (in.asked || in.busy || in.standoff ||
                    (redrawn_ != 0 && in.now - redrawn_ < kRedrawMs)) {
                    state_ = State::Stored;
                    Let();
                    return;
                }
                redrawing_ = true;
                redrawn_ = in.now;
            } else if (in.now - redrawn_ >= WaitMs(in.tries)) {
                redrawing_ = false;
                if (in.holdOnRefusal && !in.asked && !in.busy && !in.standoff) {
                    StartModHold(ModHold::Refused, in.now);  // it stays in the hand, the mod's
                } else {
                    state_ = State::Stored;  // the game refused
                    Let();
                    return;
                }
            }
        } else {
            redrawing_ = false;
        }
        // Only the right hand's own pull starts a draw: past the thumb's koiguchi, by as much as
        // without it. The thumb push alone used to start one (bout 208: each L3, Mushin's kick
        // too, refused or not, had the game draw, the hilt waiting 8 cm up for seconds with the
        // game's timer held off; a hand that came for the chest's gadgets then took it, pushed
        // it in and let go: "auto sheathes", with the game's sword left drawn).
        const float lifted = koi_.Floor();
        const bool starts =
            !in.standoff && hold_[1] &&
            (in.early || pull >= lifted + (hold_[0] ? kStartHeld : kStartAlone)) &&
            (!in.restOnHilt || in.early || pullRate_ >= kDeliberatePull);
        switch (state_) {
        case State::Stored:
            if (in.drawn == 0 && lostHeld_ != 0 && in.now >= lostHeld_ &&
                in.now - lostHeld_ <= kRestoreMs && in.grip[1] && known_[1] && !in.asked &&
                (keepItOut || (lostHeldMod_ && in.holdOnRefusal && !in.busy && !in.standoff))) {
                // Held when it was lost from sight (the hop onto the ridge), put away by the
                // game meanwhile, the grip still down: back in the hand, the mod's.
                StartModHold(ModHold::Restored, in.now);
                Hold();
                armed_ = true;  // away from the mouth: not put back by holding still
                lostHeld_ = 0;
            } else if (in.drawn == 1 && in.standoff && hold_[1]) {
                Hold();  // the game drew for its standoff strike: it is in his hand at once
            } else if (in.drawn == 1) {
                state_ = State::Sheathed;  // the game drew it, not the player
            } else if (starts) {
                state_ = State::Drawing;
                since_ = in.now;
            } else if (Waited(BothOnIt(in) && BladeStill(), in.now, &drawSince_)) {
                state_ = State::Drawing;  // the escape: drawn without a pull
                since_ = in.now;
                forced_ = true;
                escape_ = Escape::Draw;
            }
            break;
        case State::Sheathed:
            if (in.drawn == 0) {
                state_ = State::Stored;  // the game put it away as well: looks the same
            } else if (starts) {
                state_ = State::Sliding;  // it is drawn in the game already
            } else if (Waited(BothOnIt(in) && BladeStill(), in.now, &drawSince_)) {
                state_ = State::Sliding;
                forced_ = true;
                escape_ = Escape::Draw;
            }
            break;
        case State::Drawing:
            if (in.drawn == 1) {
                state_ = State::Sliding;
            } else if (in.keepOut && !in.busy && !in.standoff && in.now - since_ >= kModWaitMs) {
                StartModHold(ModHold::Ridge, in.now);  // the ridge: out by the mod's hand
                state_ = State::Sliding;
            } else if (in.now - since_ >= WaitMs(in.tries)) {
                if (in.holdOnRefusal && !in.busy && !in.standoff) {
                    StartModHold(ModHold::Refused, in.now);
                    state_ = State::Sliding;
                } else {
                    state_ = State::Stored;  // the game refused: take hold again to retry
                    Let();
                }
            }
            break;
        case State::Sliding:
            if (forced_ && hold_[1] && !inserting_) {
                Hold();  // the escape's draw: the blade comes out by itself (Leave)
            } else if (stickyInsert_ && inserting_ && hold_[1] && depth_ <= kDeep) {
                state_ = State::Sheathed;  // held in without the grip: deep enough, it is in
                Let();
            } else if (wasInserting && !hold_[1]) {
                if (letGo && depth_ <= kDeep) {
                    state_ = State::Sheathed;
                    Let();
                } else {  // not far enough in, or the hand was lost
                    Hold();
                    letGo_ = letGo;
                }
            } else if (hold_[1] && (inserting_ ? pull >= kClear + 8.0f || PulledBack()
                                               : pull >= (koi_.Loose() ? kFreeThumb : kFree))) {
                Hold();
            } else if (!hold_[1] && !koi_.Up() && travel_ < 0.5f) {
                state_ = State::Sheathed;  // let go before it was out
                Let();
            }
            break;
        case State::Held:
            // Only letting go drops it, and never a hand that was lost. It waits until
            // it is known where the sword is, unless the grip is pressed again.
            letGo_ = (letGo_ || (released1 && known_[1])) && !in.grip[1];
            if (in.death) {
                state_ = State::Dropped;  // his death lets go at once (ThrowRelease.h DeathEdge)
                Let();
                break;
            }
            // The hand has to have left the hilt's place first: just drawn by the escape, it is
            // still there, and holding still must not put it back.
            away_ = away_ || (known_[1] && !HandAtHome());
            guardRefused_ = false;
            // Pinched to wipe (in.wiping): neither the mouth nor the escape puts it away.
            if (Enters(in) && !in.guard && !in.wiping) {
                Insert();
                // Held by the hand's hold, the grip not pressed: it goes in on that (bout 227).
                stickyInsert_ = !in.grip[1];
            } else if (in.guard && miss_ == 0 && nearMouth_) {
                guardRefused_ = true;  // a block or a parry: never put away (SheatheGuard.h)
                sheatheSince_ = 0;
            } else if (Waited(!in.guard && !in.wiping && HiltAtMouth(in) && away_, in.now,
                              &sheatheSince_)) {
                state_ = State::Sheathed;  // the escape: put away whatever the gates say
                Let();
                escape_ = Escape::Sheathe;
            } else if (letGo_ && in.bladeValid) {
                state_ = State::Dropped;
                Let();
            }
            break;
        case State::Dropped:
            if (in.giveBack) {
                state_ = in.drawn == 1 ? State::Sheathed : State::Stored;
            } else if ((pressed1 || in.caught) && in.canPickUp && known_[1]) {
                Hold();
                armed_ = true;  // it is already away from the mouth
            }
            break;
        case State::Unknown:
            break;
        }
        // Each escape counts only while it stays in its state.
        sheatheSince_ = state_ == State::Held ? sheatheSince_ : 0;
        const bool rests = state_ == State::Stored || state_ == State::Sheathed;
        drawSince_ = rests ? drawSince_ : 0;
        forced_ = forced_ && (state_ == State::Drawing || state_ == State::Sliding);
    }

    // `on` for kEscapeMs in a row. `since` is when it started, or 0.
    static bool Waited(bool on, uint64_t now, uint64_t* since) {
        if (!on) {
            *since = 0;
            return false;
        }
        if (*since == 0) {
            *since = now ? now : 1;
            return false;
        }
        return now >= *since + kEscapeMs;
    }

    // The escape's put-away: the right hand holds the hilt where the hilt of a sheathed sword
    // is, whatever the blade's angle or speed, or how long it has been out. Not while the game
    // has his body, nor with the scabbard on the ground.
    bool HiltAtMouth(const Input& in) const {
        // And the left hand holds the scabbard (bout 170: a two-handed guard near the left
        // hip put it away twice; the left hand is on the hilt then, not the scabbard).
        // And not in a fight (bouts 174, 183 and 208: each fired mid-fight, the scabbard in the
        // left hand and the sword held low beside it, enemies within 3 to 6 m, and was drawn
        // again 2.8 to 4.3 s later; never in the stuck case it is for, which had no enemy).
        // In a fight the blade still goes in by the mouth (Enters), and the pad's gesture.
        // And the blade points into the scabbard (kPointsIn, as Enters saw it in this image):
        // the hilt at the mouth with the blade beside the scabbard, pushed in but not taken. A
        // hilt held there with the blade out of the mouth is the player holding the sword by
        // the scabbard, and stays in his hand (the owner, 2026-12-06: "if you hold the katana
        // by the holster with the scabbard empty, it will instantly sheath"; five times in
        // 24 s at 18:40 on 2026-12-06, no enemy near, each drawn again 1 to 4 s later).
        return !scabDropped_ && !in.gameMove && !in.fight && in.grip[1] && known_[1] &&
               hold_[0] && pointsIn_ && HandAtHome();
    }

    // The right hand is within kReach[1] of where it holds the hilt of a sheathed sword.
    bool HandAtHome() const {
        float home[3];
        Grab(1, home);
        return std::hypot(right_[0] - home[0], right_[1] - home[1], right_[2] - home[2]) <=
               kReach[1];
    }

    // The escape's draw: both hands hold it at the scabbard (they took hold, as for a draw).
    bool BothOnIt(const Input& in) const {
        return !in.restOnHilt && !in.standoff && !scabDropped_ && hold_[0] && hold_[1];
    }

    // And the blade stays within kPushFree of where it was when that wait began: a hand that
    // pushes a hilt the thumb holds up back down is doing something, not stuck (a resting hand
    // moves it less: 2 cm of the hand moves it 1.7, Loose). The wait starts again from there.
    bool BladeStill() {
        if (drawSince_ == 0) {
            drawFrom_ = travel_;
        }
        return std::fabs(travel_ - drawFrom_) < kPushFree;
    }

    // The watchdog: Drawing or Sliding that has not moved for kWatchdogMs goes to what the
    // game has. Moving is a change of state, of either hold, of the game's sword, or of
    // kProgress cm of travel.
    void Watch(const Input& in) {
        const bool between = state_ == State::Drawing || state_ == State::Sliding;
        const bool koiguchi = state_ == State::Sliding && !hold_[1] && koi_.Up() && !inserting_;
        const bool moved = state_ != markState_ || hold_[0] != markHold_[0] ||
                           hold_[1] != markHold_[1] || inserting_ != markInserting_ ||
                           in.drawn != markDrawn_ ||
                           std::fabs(travel_ - markTravel_) >= kProgress;
        if (between && !koiguchi && !moved && markAt_ != 0) {
            if (in.now < markAt_ + kWatchdogMs) {
                return;
            }
            stalled_ = state_;
            stalledMs_ = in.now - markAt_;
            if (in.drawn == 0) {
                state_ = State::Stored;
                Let();
            } else if (state_ == State::Sliding && hold_[1] && !inserting_) {
                Hold();  // drawn, and the hand holds it: in his hand
            } else {
                state_ = State::Sheathed;  // drawn: shown put away, the game's timer does it
                Let();
            }
            forced_ = false;
            watchdog_ = true;
        }
        markState_ = state_;
        markHold_[0] = hold_[0];
        markHold_[1] = hold_[1];
        markInserting_ = inserting_;
        markDrawn_ = in.drawn;
        markTravel_ = travel_;
        markAt_ = in.now ? in.now : 1;
    }

    // Starts as far out as the sword is (`blade_`), on the scabbard's line.
    void Insert() {
        state_ = State::Sliding;
        koi_.Release();  // nothing may hold it up on its way in
        inserting_ = hold_[1] = true;
        entered_ = std::fmax(0.0f, std::fmin(kClear - 1.0f, -blade_[14]));
        from_ = right_[2];
        deepest_ = entered_;
        std::memcpy(deepestAt_, right_, sizeof(deepestAt_));
        travel_ = entered_;
        lag_ = 0.0f;
        // It starts exactly where it is, and his hand stays where it is on the handle.
        std::memcpy(entry_, blade_, sizeof(entry_));
        Compose(blade_, base_, entryHome_);
        ToLocal(right_, entry_, offset_);
        lined_ = 0.0f;
    }

    void Hold() {
        // From the scabbard, it has to leave it. Picked up, it is already out.
        const bool slid = state_ == State::Sliding;
        leave_ = slid ? 0.0f : 1.0f;
        clear_ = !slid || travel_ >= kOutside;
        // It goes on at the speed it had (see kExit), and the hand that is still on it is
        // measured from where it took hold, as in the slide: on its way in, from where it
        // would be with the sword all the way in (see PulledBack).
        speed_ = slid ? std::fmax(0.0f, std::fmin(kQuickest, rate_)) : 0.0f;
        std::memcpy(pullFrom_, inserting_ ? offset_ : start_, sizeof(pullFrom_));
        handWas_ = HandOut();
        place_ = slid ? 1.0f : 0.0f;
        state_ = State::Held;
        armed_ = false;
        away_ = false;
        heldAt_ = 0;
        Let();
    }

    // How far out the right hand is, from `pullFrom_`, measured as a pull is.
    float HandOut() const {
        const float pulled[3] = {right_[0] - pullFrom_[0], right_[1] - pullFrom_[1],
                                 right_[2] - pullFrom_[2]};
        return Outward(pulled);
    }

    // Before the draw has started, the blade comes with the hand bit by bit: a hand that only
    // rests on the handle hardly moves it (2 cm moves it 2.5 mm one-handed, and 17 mm with
    // the scabbard held), and from the pull that starts the draw it follows in full, at the
    // hand's own speed, so that there is nothing left to catch up then.
    float Loose(float pull, bool early) const {
        const float start = early ? 0.0f : hold_[0] ? kStartHeld : kStartAlone;
        return start > 0.0f ? pull * SmoothStep(0.0f, start, pull) : pull;
    }

    // Free from the hand's pull, the rest of the blade comes out along the scabbard's line:
    // as fast as the hand still pulls, and at least at its own speed, which grows evenly to
    // kExit at the mouth. Then it turns to his hand while it coasts on out of the mouth.
    void Leave(float dt) {
        if (!clear_) {
            const float hand = known_[1] ? HandOut() : handWas_;
            const float pulled = std::fmax(0.0f, hand - handWas_);
            handWas_ = hand;
            // Evenly faster, so as to reach kExit at the mouth from where it is now: the
            // hand may have taken it further than its own speed would have.
            const float rest = kOutside - travel_;
            if (speed_ < kExit && rest > 0.0f) {
                const float push = (kExit * kExit - speed_ * speed_) / (2.0f * rest);
                speed_ = std::fmin(kExit, speed_ + push * dt);
            }
            travel_ += std::fmax(speed_ * dt, pulled);
            clear_ = travel_ >= kOutside;
            return;
        }
        speed_ *= std::exp(-dt / kCoast);
        travel_ += speed_ * dt;
        leave_ = std::fmin(1.0f, leave_ + dt / kTurn);
    }

    // Lets go of the handle. The left hand keeps the scabbard while its grip is held.
    // Input::restore's step; true if it decided this image (a dropped sword is the pick-up's).
    bool Restore(const Input& in) {
        if (state_ == State::Held || state_ == State::Sliding) {
            if (in.drawn == 0) {
                if (!redrawing_ || in.now - redrawn_ >= WaitMs(in.tries)) {
                    redrawing_ = true;  // asked again: never handed back to the game
                    redrawn_ = in.now;
                }
            } else {
                redrawing_ = false;
            }
            if (state_ == State::Sliding) {
                Hold();
            }
            return true;
        }
        if (state_ == State::Stored || state_ == State::Sheathed || state_ == State::Drawing) {
            if (in.drawn == 1) {
                Hold();
                armed_ = true;  // away from the mouth: not put back by holding still
                return true;
            }
            if (state_ != State::Drawing || in.now - since_ >= WaitMs(in.tries)) {
                state_ = State::Drawing;  // the game is asked to draw it (pressDraw)
                since_ = in.now;
            }
            return true;
        }
        return false;
    }

    void Let() {
        hold_[1] = inserting_ = letGo_ = stickyInsert_ = false;
        koi_.Release();
    }

    // The mod's hold (Input keepOut, holdOnRefusal).
    void StartModHold(ModHold why, uint64_t now) {
        if (modHold_) {
            return;
        }
        modHold_ = true;
        modStarted_ = why;
        handBackAt_ = now ? now : 1;  // the first offer to the game a while from now
        redrawing_ = false;
    }
    void EndModHold(ModHoldEnd why) {
        if (!modHold_) {
            return;
        }
        modHold_ = false;
        modEnded_ = why;
        handBackAt_ = 0;
    }
    // After the image's step: the end once it is back in the scabbard, the offers to the game off
    // the ridge (one press each, no more than every kHandBackMs), and the output.
    void StepModHold(const Input& raw, Output* out) {
        if (modHold_ && (state_ == State::Stored || (state_ == State::Sheathed && !inserting_))) {
            EndModHold(ModHoldEnd::PutAway);
        }
        if (modHold_) {
            if (raw.keepOut) {
                // Leaving the ridge offers it at once.
                handBackAt_ = raw.now > kHandBackMs ? raw.now - kHandBackMs : 1;
            } else if (!raw.busy && !raw.standoff && state_ != State::Sliding &&
                       raw.now >= handBackAt_ + kHandBackMs) {
                handBackAt_ = raw.now ? raw.now : 1;
                out->handBack = true;
            }
            int which = 0;
            if (!raw.keepOut && !raw.busy && !raw.standoff && handBackAt_ != 0 &&
                raw.now >= handBackAt_ && Pressing(raw.now - handBackAt_, 1, &which)) {
                out->pressDraw = true;
                out->drawTry = 0;
            }
        }
        out->modHold = modHold_;
        out->modHoldStarted = modStarted_;
        out->modHoldEnded = modEnded_;
    }

    State state_ = State::Unknown;
    State before_ = State::Unknown;  // Held or Dropped, before it was not known
    uint64_t since_ = 0;
    uint64_t redrawn_ = 0;  // when the mod last drew it again
    bool redrawing_ = false;
    // The mod's hold (Input keepOut): the game has it put away, the mod shows it held.
    bool modHold_ = false;
    ModHold modStarted_ = ModHold::None;
    ModHoldEnd modEnded_ = ModHoldEnd::None;
    uint64_t handBackAt_ = 0;   // the last offer to the game (0: none due)
    uint64_t lostHeld_ = 0;     // a held sword was lost from sight then (Restart)
    bool lostHeldMod_ = false;  // and the mod held it
    bool was_[2] = {};
    bool known_[2] = {};
    bool inReach_[2] = {};
    float reach_[2] = {-1.0f, -1.0f};
    bool hold_[2] = {};
    koiguchi::Thumb koi_;     // the thumb's koiguchi (Koiguchi.h): all of its state
    float pullRate_ = 0.0f;   // cm/s the pull grows, over kPullRateTime (Input::restOnHilt)
    float lastPull_ = 0.0f;
    bool pullKnown_ = false;
    bool inserting_ = false;  // sliding in from his hand
    bool letGo_ = false;      // the right grip was let go, and it has to fall
    bool scabDropped_ = false;
    bool haveGrip_ = false;
    bool turned_ = false;
    bool aimOn_ = false;
    bool anchorsOn_ = false;
    bool anchored_ = false;    // it is held in the game's grip, or on the way to it
    float gripFrom_[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    float gripTo_[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    float near_ = 0.0f;        // how far both have come to the player's hand
    float leftTime_ = 0.0f;    // how far his hand has come to the scabbard
    float leftTurn_ = 0.0f;
    float leftHand_[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    float aim_[3] = {};       // how a held scabbard is turned (see Aim)
    float aimed_ = 0.0f;      // how far that has started in this draw
    float deepest_ = 0.0f;    // on its way in: the least that was still out
    float deepestAt_[3] = {};  // and where the right hand was, on the scabbard
    bool nearMouth_ = false;
    // The blade points into the scabbard: turned less than 90 degrees from its line, so that
    // its tip, not its back or its hilt, is toward the mouth. Enters sets it in each image.
    bool pointsIn_ = false;
    bool stickyInsert_ = false;   // going in held by the hand's hold, no grip (bout 227)
    bool guardRefused_ = false;   // at the mouth in a block or a parry, refused
    static constexpr float kPointsIn = 0.0f;  // cos 90 degrees
    bool armed_ = false;      // the sword has been away from the mouth since it was drawn
    // The blade's place against the scabbard one image ago, and since when it has been slow.
    bool tipKnown_ = false;
    float lastTip_[3] = {};
    float lastSpeed_ = 0.0f;  // cm/s, the image before
    static constexpr float kSheatheSpeed = 300.0f;  // cm/s against the scabbard
    uint64_t heldAt_ = 0;     // when Enters first saw it held since it was drawn (ms), or 0
    static constexpr uint64_t kArmMs = 700;  // in the hand this long: it may go back
    int miss_ = 0;
    // Never stuck (kEscapeMs, kWatchdogMs).
    uint64_t sheatheSince_ = 0;  // the hilt held at its place since (ms), or 0
    uint64_t drawSince_ = 0;     // both hands on it at the scabbard since (ms), or 0
    float drawFrom_ = 0.0f;      // and how far out the blade was then (cm)
    bool away_ = false;          // the hand has left the hilt's place since it was in his hand
    bool forced_ = false;        // the escape's draw: out at once, without the pull
    Escape escape_ = Escape::None;
    bool watchdog_ = false;
    State stalled_ = State::Unknown;
    uint64_t stalledMs_ = 0;
    State markState_ = State::Unknown;  // the watchdog's last sight of it moving
    bool markHold_[2] = {};
    bool markInserting_ = false;
    int markDrawn_ = -1;
    float markTravel_ = 0.0f;
    uint64_t markAt_ = 0;
    float lost_[2] = {};
    float at_[2][3] = {};
    float hand_[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};  // the left one
    float grip_[16] = {};     // the scabbard in the left hand's frame
    float base_[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};  // the scabbard
    float sword_[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    // These are in the scabbard's own frame.
    float blade_[16] = {};                // the sword in his hand
    float right_[3] = {};                 // the right hand
    float start_[3] = {};                 // where it took hold, as if nothing had moved
    float from_ = 0.0f;       // along the scabbard: the right hand when it entered
    float entered_ = 0.0f;    // how far out the sword was then
    float depth_ = 0.0f;      // how far out the hand has it now, on its way in
    float leave_ = 1.0f;      // how far it has turned to his hand: 0 on the line, 1 there
    bool clear_ = true;       // free, and all of the blade out of the scabbard (see Leave)
    float speed_ = 0.0f;      // cm/s it comes out by itself once free
    float handWas_ = 0.0f;    // how far out the right hand was, the image before
    float pullFrom_[3] = {};  // from where that is measured
    float rate_ = 0.0f;       // cm/s the hand slides it, measured over a few images
    bool drove_ = false;      // a hand on the handle moved it the image before
    float wantWas_ = 0.0f;    // and where that hand would have had it then
    float lined_ = 1.0f;      // 0 when it enters, 1 when it is in line
    float entry_[16] = {};    // the sword in his hand when it entered
    float entryHome_[16] = {};  // the same, from the holster
    float offset_[3] = {};    // where the right hand holds the sword, on the sword
    float anchor_[3] = {};
    float weight_ = 0.0f;
    float swivel_[3] = {0.0f, 0.0f, 1.0f};  // the scabbard's line on the hip
    float curve_ = kCurve;
    float level_ = kLevel;
    float travel_ = 0.0f;
    float lag_ = 0.0f;
    float place_ = 0.0f;
};

// Whether the right hand can take the sword from the scabbard now: it is in it (put away,
// shown so, being drawn or sliding) and not in that hand, and the scabbard is not on the
// ground. The grab choice (Tanto.h Choose) weighs it against the tanto and the chest's
// gadgets. It used to count only a sword put away or shown so: a hilt left sliding (or held up
// by the thumb, which slid then) lost every grip to the sticky bomb on his chest whatever the
// hand did (bout 208: four presses on the raised hilt in a fight each took the bomb).
inline bool HiltFree(const SwordDraw::Output& out) {
    const bool inScabbard = out.state == State::Stored || out.state == State::Sheathed ||
                            out.state == State::Drawing ||
                            (out.state == State::Sliding && !out.inserting);
    return inScabbard && !out.scabbardDropped && !out.hold[1];
}

// Whose a grip's press is. A press that starts while something else takes or holds that grip
// (a gadget, the tanto or its sheath) stays that thing's until it is let go (bout 24: the gourd
// lost every press to the sword). The bow is the left grip's whenever it holds it, not only
// from the start of the press: it is decided on the controllers' thread, and one left press
// took the bow and then, 17 ms later, the scabbard too (bout 208); letting go of the bow then
// dropped the scabbard 45 cm from the hip, with the sword in it.
class GripClaim {
public:
    // `held`: the grip is down. `other`: something else takes or holds it now (it counts as
    // the press starts). `bow`: the bow holds it (it counts at any time). Returns whether the
    // sword may use the grip.
    bool Update(bool held, bool other, bool bow) {
        if (held && !was_) {
            other_ = other;
        }
        other_ = other_ && held;
        was_ = held;
        return held && !other_ && !bow;
    }

private:
    bool was_ = false;
    bool other_ = false;
};

// Keeps the scabbard in one place on his hips. The game moves it there (typically 11 cm and
// 21 degrees in a recording with the sword drawn). Its place is learned only while the
// game has the sword stored.
class Holster {
public:
    // `joint` is the game's, and `out` gets its fixed place. Returns false, and leaves
    // `out` alone, until a place is known or when a joint is not rigid.
    bool Update(bool learn, float dt, const float hips[16], const float joint[16],
                float out[16]) {
        constexpr float kIdentity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        float local[16];
        if (!nativesword::Carry(joint, hips, kIdentity, local)) {
            return false;
        }
        if (learn) {
            if (!known_) {
                std::memcpy(place_, local, sizeof(place_));
                known_ = true;
            } else if (dt > 0.0f && dt <= 0.5f) {
                Blend(place_, local, 1.0f - std::exp(-dt / 3.0f), place_);
            }
        }
        if (!known_) {
            return false;
        }
        Compose(place_, hips, out);
        return true;
    }

private:
    bool known_ = false;
    float place_[16] = {};
};

}  // namespace tsv::nativedraw
