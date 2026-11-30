#pragma once

// Drawing the sword by hand. No game or Windows code here, so it can be tested on its own.
//
// Joint 592 holds the stored sword and its scabbard. Its +Z points along the scabbard
// toward the tip, and the handle is toward -Z (cm, see "Carried objects" in RE-NOTES.md).
// Hands are measured in that joint's frame, so walking or turning is not a pull.
//
// The player's choices: the blade follows both hands exactly, and is free after 70% of
// its length, or 60% once the left stick click has pushed the hilt up. Holding the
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
// The pull is how far the hands really move apart, and the sword and scabbard tilt along
// it. In the first headset test only the part along the scabbard counted: a 96 cm pull
// with one hand counted as 64, and nobody could reach the end.

#include <cmath>
#include <cstdint>
#include <cstring>

#include "game/NativeSword.h"

namespace tsv::nativedraw {

inline constexpr uint32_t kScabbard = 592;

// Where the wrists were when the player took hold (headset, 2026-11-30). The right one was
// within 3 cm of this three times. The left one varied by 17 cm along the scabbard.
inline constexpr float kGrab[2][3] = {{8.0f, -10.0f, 10.0f}, {-3.0f, -6.0f, 1.0f}};
inline constexpr float kReach[2] = {22.0f, 18.0f};
inline constexpr float kClear = 86.0f;      // the blade's length past the mouth
inline constexpr float kFree = 0.7f * kClear;       // the pull that frees it
inline constexpr float kFreeThumb = 0.6f * kClear;  // after the thumb push
inline constexpr float kStartHeld = 3.0f;   // pull that starts a draw, scabbard held
inline constexpr float kStartAlone = 10.0f;
inline constexpr float kThumb = 8.0f;       // how far the thumb pushes the hilt up
inline constexpr float kPushBack = 90.0f;   // how far the scabbard can be moved
inline constexpr float kTilted = 35.0f;     // pulled this far, it has its full tilt
inline constexpr float kDeep = 0.4f * kClear;  // at most this much out: let go to sheathe

// The game puts a drawn sword away by itself when it was not used for 15 s (measured: it
// starts 15.33 s after a draw, and takes 1.75 s). The check at +0x8E7630 is given a pair of
// times, the clock, and that limit in xmm2. This place is after the limit is loaded and
// before the call, so only this check changes. The limit that other code may share (at
// +0x1122150) is not written. A write watch on a real put-away led here. The checks
// before this one can still put it away at once, and are left alone.
inline constexpr uintptr_t kTimerOffset = 0x900F4F;  // mov edx, ebx; call +0x8E7630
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
enum Miss { kNoGrip = 1, kNotAway = 2, kTooFarOff = 4, kTooFarOut = 8, kTooTurned = 16 };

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
        bool bladeValid = false;
        float blade[16] = {};  // the sword in his hand, one image ago
        bool asked = false;    // the player used the game's own way to put it away
        bool canPickUp = false;  // the right hand is at the handle of the dropped sword
        bool giveBack = false;   // fast travel
        bool busy = false;       // the bow is being used: do not ask for the sword
    };
    struct Output {
        State state = State::Unknown;
        bool inReach[2] = {};     // a grip pressed now takes hold
        bool hold[2] = {};        // left: the scabbard, right: the handle
        float weight[2] = {};     // how much of `anchor` his wrists use
        float anchor[2][3] = {};
        float sword[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        float scabbard[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        bool moved = false;    // the scabbard is not where the game has it
        float place = 0.0f;    // 1: the sword is in the scabbard, 0: in his hand
        float travel = 0.0f;   // cm the sword is out
        float back = 0.0f;     // cm the scabbard has been moved
        float pull = 0.0f;     // cm the player's hands have moved apart
        bool inserting = false;
        bool pressDraw = false;
        bool redrawing = false;  // the game put it away by itself
        bool nearMouth = false;  // in his hand, with the blade pointing at the mouth
        int miss = 0;            // see Miss
    };

    Output Update(const Input& in) {
        if (in.drawn < 0 || !(in.dt >= 0.0f && in.dt <= 0.5f)) {
            // Not known, or the pose stopped for a while (a menu). It is only in his hand
            // or on the ground afterwards if it was before. A grip let go meanwhile does
            // not drop it: only one that is let go while this can see it does.
            const bool keeps = state_ == State::Held || state_ == State::Dropped;
            State before = keeps ? state_ : before_;
            if (in.giveBack && before == State::Dropped) {
                before = State::Unknown;  // the first image after a fast travel is here
            }
            *this = SwordDraw();
            before_ = in.drawn < 0 ? before : State::Unknown;
            for (int side = 0; side < 2; ++side) {
                was_[side] = in.grip[side];  // a grip already held takes nothing
            }
            thumbWas_ = in.thumb;
            if (in.drawn >= 0) {
                state_ = After(before, in.drawn);
            }
            place_ = state_ == State::Sheathed ? 1.0f : 0.0f;
            Output out;
            out.state = state_;
            out.place = place_;
            return out;
        }
        if (state_ == State::Unknown) {
            state_ = After(in.giveBack && before_ == State::Dropped ? State::Unknown : before_,
                           in.drawn);
            before_ = State::Unknown;
        }
        Hands(in);
        const bool thumbed = in.thumb && !thumbWas_ && hold_[0];
        thumbWas_ = in.thumb;
        const bool wasInserting = inserting_;
        const bool letGo = hold_[1] && was_[1] && !in.grip[1];
        const bool pressed1 = in.grip[1] && !was_[1];
        const bool released1 = was_[1] && !in.grip[1];
        for (int side = 0; side < 2; ++side) {
            const bool pressed = in.grip[side] && !was_[side];
            if (pressed && inReach_[side] && CanTake(side) && !hold_[side]) {
                Take(side);
            }
            if (!in.grip[side] || !known_[side] || !CanTake(side)) {
                hold_[side] = false;
            }
            was_[side] = in.grip[side];
        }
        inserting_ = inserting_ && hold_[1];
        thumb_ = hold_[0] && (thumb_ || thumbed);
        loose_ = loose_ || thumbed;  // for the rest of this draw
        grasp_ = hold_[0] ? std::fmin(1.0f, grasp_ + in.dt / 0.12f)
                          : std::fmax(0.0f, grasp_ - in.dt / 0.12f);

        const float back = std::exp(-in.dt / 0.08f);
        float pulled[3];
        float pull = Measure(back, pulled);
        const bool wasSliding = state_ == State::Sliding;
        Step(in, pull, thumbed, wasInserting, letGo, pressed1, released1);
        if (inserting_ && !wasSliding) {
            pull = Measure(1.0f, pulled);  // it starts from where the sword is now
        }

        const bool slides = state_ == State::Sliding;
        const float floor = thumb_ ? kThumb : 0.0f;
        float axis[3] = {0.0f, 0.0f, 1.0f};
        if (slides) {
            if (!wasSliding && !inserting_) {  // catches up with the hands smoothly
                lag_ = -std::fmax(pull, floor);
                free_ = 0.0f;
            }
            lag_ *= std::exp(-in.dt / 0.04f);
            free_ = std::fmin(1.0f, free_ + in.dt / 0.12f);
            if (hold_[1]) {
                travel_ = std::fmax(0.0f, std::fmax(pull, floor) + lag_);
                const float size = Length(pulled);
                // Alone it turns slowly, so that it is in line with the hand when it is free.
                const float full = kFreeThumb + (kTilted - kFreeThumb) * grasp_;
                const float tilt = SmoothStep(2.0f, full, pull) * free_;
                for (int i = 0; i < 3 && !inserting_ && size > 1.0e-3f; ++i) {
                    axis[i] = axis[i] * (1.0f - tilt) - pulled[i] / size * tilt;
                }
                if (inserting_) {
                    Line(in.dt, axis);
                }
            } else {
                lag_ = 0.0f;
                travel_ = floor + (travel_ - floor) * back;
                std::memcpy(axis, axis_, sizeof(axis));
            }
            for (int i = 0; i < 3; ++i) {
                push_[i] = hold_[0] ? wanted_[i] * free_ : wanted_[i];
            }
        } else {
            travel_ *= back;
            for (int i = 0; i < 3; ++i) {  // it can be held to put the sword back
                push_[i] = state_ == State::Held && hold_[0] ? wanted_[i] * grasp_
                                                             : push_[i] * back;
            }
        }
        if (!slides || !hold_[1]) {  // turns back with the sword, or on its own
            const float straight = slides ? SmoothStep(2.0f, kTilted, travel_) : back;
            axis[0] = axis_[0] * straight;
            axis[1] = axis_[1] * straight;
            axis[2] = 1.0f + (axis_[2] - 1.0f) * straight;
        }
        const float size = Length(axis);
        for (int i = 0; i < 3; ++i) {
            axis_[i] = size > 1.0e-3f ? axis[i] / size : (i == 2 ? 1.0f : 0.0f);
        }

        Output out;
        out.state = state_;
        out.pull = pull;
        out.travel = travel_;
        out.back = Length(push_);
        out.inserting = inserting_;
        Pose();
        out.moved = out.back > 0.05f || scabbard_[10] < 0.99999f;
        std::memcpy(out.sword, sword_, sizeof(out.sword));
        std::memcpy(out.scabbard, scabbard_, sizeof(out.scabbard));

        if (slides) {
            // Out: it is there already. In: it comes from his hand.
            place_ = inserting_ ? std::fmin(1.0f, place_ + in.dt / 0.2f) : 1.0f;
        } else if (state_ == State::Sheathed) {
            place_ = 1.0f;
        } else if (state_ == State::Held) {
            place_ = std::fmax(0.0f, place_ - in.dt / 0.2f);
        } else {
            place_ = 0.0f;  // the game has it in the scabbard
        }
        out.place = place_;

        for (int side = 0; side < 2; ++side) {
            if (hold_[side]) {
                ToModel(offset_[side], side == 1 ? sword_ : scabbard_, anchor_[side]);
            }
            weight_[side] = hold_[side] ? std::fmin(1.0f, weight_[side] + in.dt / 0.12f)
                                        : std::fmax(0.0f, weight_[side] - in.dt / 0.12f);
            out.hold[side] = hold_[side];
            out.weight[side] = weight_[side];
            std::memcpy(out.anchor[side], anchor_[side], sizeof(out.anchor[side]));
            // The left grip is the game's guard except at the scabbard.
            out.inReach[side] = inReach_[side] && CanTake(side);
        }
        // It is the right grip that holds the sword, so it never reaches the game then.
        out.inReach[1] = out.inReach[1] || state_ == State::Held ||
                         (state_ == State::Dropped && in.canPickUp && known_[1]);
        out.nearMouth = state_ == State::Held && nearMouth_;
        out.miss = out.nearMouth ? miss_ : 0;
        const uint64_t waited = in.now - since_;
        out.redrawing = redrawing_ && Out();
        out.pressDraw = (state_ == State::Drawing && waited < kDrawMs) ||
                        (out.redrawing && in.now - redrawn_ < kDrawMs);
        return out;
    }

private:
    static constexpr uint64_t kDrawMs = 120;  // LB: it drew within 1/60 s
    static constexpr uint64_t kDrawWaitMs = 800;
    static constexpr uint64_t kRedrawMs = 3000;  // twice within this: the game wins
    static constexpr float kLostSeconds = 0.3f;

    static float Length(const float v[3]) { return std::hypot(v[0], v[1], v[2]); }

    // The game has to have it drawn.
    bool Out() const {
        return state_ == State::Held || state_ == State::Sliding || state_ == State::Dropped;
    }

    static State After(State before, int drawn) {
        return before == State::Dropped ? State::Dropped
               : drawn == 0             ? State::Stored
               : before == State::Held  ? State::Held
                                        : State::Sheathed;
    }

    bool CanTake(int side) const {
        return state_ == State::Stored || state_ == State::Drawing ||
               state_ == State::Sliding || state_ == State::Sheathed ||
               ((state_ == State::Held || state_ == State::Dropped) && side == 0);
    }

    // The sword and the scabbard, in the joint's frame.
    void Pose() {
        // The scabbard only turns while the left hand holds it.
        float line[3] = {axis_[0] * grasp_, axis_[1] * grasp_,
                         1.0f + (axis_[2] - 1.0f) * grasp_};
        const float size = Length(line);
        for (int i = 0; i < 3; ++i) {
            line[i] = size > 1.0e-3f ? line[i] / size : (i == 2 ? 1.0f : 0.0f);
        }
        Tilted(line, push_, scabbard_);
        const float at[3] = {push_[0] - axis_[0] * travel_, push_[1] - axis_[1] * travel_,
                             push_[2] - axis_[2] * travel_};
        Tilted(axis_, at, sword_);
    }

    // How far the scabbard should be moved (`wanted_`), and where the right hand is from
    // its start on the moved scabbard. Returns the pull.
    float Measure(float back, float pulled[3]) {
        for (int i = 0; i < 3; ++i) {
            // Let go: it goes back over a moment, so the pull does not jump.
            wanted_[i] = hold_[0] ? at_[0][i] - start_[0][i] : push_[i] * back;
            pulled[i] = 0.0f;
        }
        const float moved = Length(wanted_);
        for (float& v : wanted_) {
            v *= moved > kPushBack ? kPushBack / moved : 1.0f;
        }
        if (!hold_[1]) {
            return 0.0f;
        }
        if (inserting_) {  // only along the line, so it goes in straight
            float moved = 0.0f;
            for (int i = 0; i < 3; ++i) {
                moved += (at_[1][i] - wanted_[i] - from_[i]) * line_[i];
            }
            return std::fmax(0.0f, entered_ - moved);
        }
        for (int i = 0; i < 3; ++i) {
            pulled[i] = at_[1][i] - start_[1][i] - wanted_[i];
        }
        const float size = Length(pulled);
        // Any direction counts in full, except sideways or further in.
        return size > 1.0e-3f ? size * SmoothStep(0.0f, 0.3f, -pulled[2] / size) : 0.0f;
    }

    // The line it goes in on, chosen once, when it enters. In the holster it is the
    // scabbard's. A scabbard in the left hand turns to the blade's, over a moment.
    void Line(float dt, float axis[3]) {
        align_ = std::fmin(1.0f, align_ + dt / 0.2f);
        for (int i = 0; i < 3; ++i) {
            const float own = i == 2 ? 1.0f : 0.0f;
            axis[i] = own + (line_[i] - own) * align_ * grasp_;
        }
    }

    void Take(int side) {
        hold_[side] = true;
        ToLocal(at_[side], side == 1 ? sword_ : scabbard_, offset_[side]);
        for (int i = 0; i < 3; ++i) {  // as if nothing had moved yet
            start_[side][i] =
                at_[side][i] - (side == 1 ? wanted_[i] - axis_[i] * travel_ : push_[i]);
        }
        lag_ = side == 1 ? 0.0f : lag_;
    }

    // The last place of a hand that was lost for a moment.
    void Hands(const Input& in) {
        for (int side = 0; side < 2; ++side) {
            const float* at = in.at[side];
            if (in.valid[side] && std::isfinite(at[0]) && std::isfinite(at[1]) &&
                std::isfinite(at[2])) {
                std::memcpy(at_[side], at, sizeof(at_[side]));
                known_[side] = true;
                lost_[side] = 0.0f;
            } else {
                lost_[side] += in.dt;
                known_[side] = known_[side] && lost_[side] < kLostSeconds;
            }
            float target[3];  // where the sword or the scabbard is now
            ToModel(kGrab[side], side == 1 ? sword_ : scabbard_, target);
            inReach_[side] = known_[side] && std::hypot(at_[side][0] - target[0],
                                                        at_[side][1] - target[1],
                                                        at_[side][2] - target[2]) <=
                                                 kReach[side];
        }
    }

    // Whether the blade points into the mouth, with its tip just inside. It has to be well
    // away from there first, so that a sword that has just come out is not put back.
    bool Enters(const Input& in) {
        nearMouth_ = false;
        miss_ = 0;
        if (!in.bladeValid || !nativesword::Rigid(in.blade) || !known_[1]) {
            return false;
        }
        const float* z = in.blade + 8;
        const float to[3] = {push_[0] - in.blade[12], push_[1] - in.blade[13],
                             push_[2] - in.blade[14]};  // to the mouth
        const float along = to[0] * z[0] + to[1] * z[1] + to[2] * z[2];
        const float off = std::hypot(to[0] - z[0] * along, to[1] - z[1] * along,
                                     to[2] - z[2] * along);
        // The misses in the headset were up to 24 cm off (9 of 10), and half were turned
        // by 57 degrees or more. A held scabbard turns to the blade, so almost any angle
        // will do.
        const float turned = hold_[0] ? 0.0f : 0.25f;
        if (off > 30.0f || along > kClear + 8.0f || z[2] < turned - 0.15f) {
            armed_ = true;
        }
        nearMouth_ = off <= 35.0f && along >= 30.0f && along <= kClear + 40.0f;
        miss_ = (in.grip[1] ? 0 : kNoGrip) | (armed_ ? 0 : kNotAway) |
                (off <= 20.0f ? 0 : kTooFarOff) |
                (along >= kClear - 50.0f && along <= kClear - 2.0f ? 0 : kTooFarOut) |
                (z[2] >= turned ? 0 : kTooTurned);
        return miss_ == 0;
    }

    void Step(const Input& in, float pull, bool thumbed, bool wasInserting, bool letGo,
              bool pressed1, bool released1) {
        if (state_ == State::Dropped && in.drawn == 0) {
            // The game may refuse for a while, such as with the bow out. That must not
            // give it back, so this asks again later, but not while the bow is used.
            if (redrawing_ && in.now - redrawn_ >= kDrawWaitMs) {
                redrawing_ = false;
            } else if (!redrawing_ && !in.busy &&
                       (redrawn_ == 0 || in.now - redrawn_ >= kRedrawMs)) {
                redrawing_ = true;
                redrawn_ = in.now;
            }
        } else if (Out() && in.drawn == 0) {
            if (!redrawing_) {
                if (in.asked || (redrawn_ != 0 && in.now - redrawn_ < kRedrawMs)) {
                    state_ = State::Stored;
                    Drop();
                    return;
                }
                redrawing_ = true;
                redrawn_ = in.now;
            } else if (in.now - redrawn_ >= kDrawWaitMs) {
                redrawing_ = false;
                state_ = State::Stored;  // the game refused
                Drop();
                return;
            }
        } else {
            redrawing_ = false;
        }
        switch (state_) {
        case State::Stored:
            if (in.drawn == 1) {
                state_ = State::Sheathed;  // the game drew it, not the player
            } else if (thumbed ||
                       (hold_[1] && pull >= (hold_[0] ? kStartHeld : kStartAlone))) {
                state_ = State::Drawing;
                since_ = in.now;
            }
            break;
        case State::Sheathed:
            if (in.drawn == 0) {
                state_ = State::Stored;  // the game put it away as well: looks the same
            } else if (thumbed ||
                       (hold_[1] && pull >= (hold_[0] ? kStartHeld : kStartAlone))) {
                state_ = State::Sliding;  // it is drawn in the game already
            }
            break;
        case State::Drawing:
            if (in.drawn == 1) {
                state_ = State::Sliding;
            } else if (in.now - since_ >= kDrawWaitMs) {
                state_ = State::Stored;  // the game refused: take hold again to retry
                Drop();
            }
            break;
        case State::Sliding:
            if (wasInserting && !hold_[1]) {
                if (letGo && travel_ <= kDeep) {
                    state_ = State::Sheathed;
                    Let();
                } else {  // not far enough in, or the hand was lost
                    Hold();
                    letGo_ = letGo;
                }
            } else if (hold_[1] && pull >= (inserting_ ? kClear : loose_ ? kFreeThumb : kFree)) {
                Hold();
            } else if (!hold_[1] && !thumb_ && travel_ < 0.5f) {
                state_ = State::Sheathed;  // let go before it was out
                Let();
            }
            break;
        case State::Held:
            // Only letting go drops it, and never a hand that was lost. It waits until
            // it is known where the sword is, unless the grip is pressed again.
            letGo_ = (letGo_ || (released1 && known_[1])) && !in.grip[1];
            if (Enters(in)) {
                Insert(in);
            } else if (letGo_ && in.bladeValid) {
                state_ = State::Dropped;
                Let();
            }
            break;
        case State::Dropped:
            if (in.giveBack) {
                state_ = in.drawn == 1 ? State::Sheathed : State::Stored;
            } else if (pressed1 && in.canPickUp && known_[1]) {
                Hold();
                armed_ = true;  // it is already away from the mouth
            }
            break;
        case State::Unknown:
            break;
        }
    }

    // Starts where the sword is in his hand, turned onto the line to the mouth.
    void Insert(const Input& in) {
        state_ = State::Sliding;
        inserting_ = hold_[1] = true;
        const float* at = in.blade + 12;
        entered_ = 0.0f;
        for (int i = 0; i < 3; ++i) {
            line_[i] = hold_[0] ? in.blade[8 + i] : (i == 2 ? 1.0f : 0.0f);
            start_[0][i] = hold_[0] ? at_[0][i] - push_[i] : start_[0][i];
            from_[i] = at_[1][i] - push_[i];
            entered_ += (push_[i] - at[i]) * line_[i];
        }
        entered_ = std::fmax(0.0f, std::fmin(kClear - 1.0f, entered_));
        travel_ = entered_;
        lag_ = 0.0f;
        free_ = 1.0f;
        align_ = 0.0f;
        // His hand keeps the sword as it will be on the line.
        float there[16];
        const float end[3] = {push_[0] - line_[0] * travel_, push_[1] - line_[1] * travel_,
                              push_[2] - line_[2] * travel_};
        Tilted(line_, end, there);
        ToLocal(at_[1], there, offset_[1]);
    }

    void Hold() {
        state_ = State::Held;
        armed_ = false;
        Let();
    }

    // Lets go of the handle. The left hand keeps the scabbard while its grip is held.
    void Let() {
        hold_[1] = thumb_ = loose_ = inserting_ = letGo_ = false;
    }

    void Drop() {
        Let();
        hold_[0] = false;
    }

    State state_ = State::Unknown;
    uint64_t since_ = 0;
    bool was_[2] = {};
    bool thumbWas_ = false;
    bool known_[2] = {};
    bool inReach_[2] = {};
    bool hold_[2] = {};
    bool thumb_ = false;      // the thumb has pushed the hilt up
    bool loose_ = false;      // it has been pushed up in this draw
    bool inserting_ = false;  // sliding in from his hand
    State before_ = State::Unknown;  // Held or Dropped, before it was not known
    bool letGo_ = false;      // the right grip was let go, and it has to fall
    bool nearMouth_ = false;
    int miss_ = 0;
    bool redrawing_ = false;
    uint64_t redrawn_ = 0;  // when the mod last drew it again
    bool armed_ = false;      // the sword has been away from the mouth since it was drawn
    float lost_[2] = {};
    float at_[2][3] = {};
    float start_[2][3] = {};   // where each hand took hold, as if nothing had moved yet
    float offset_[2][3] = {};  // where it holds the scabbard, or the sword
    float anchor_[2][3] = {};
    float weight_[2] = {};
    float axis_[3] = {0.0f, 0.0f, 1.0f};  // the line of both, toward the tip
    float push_[3] = {};                  // how far the scabbard is moved
    float wanted_[3] = {};                // how far the left hand has moved it
    float sword_[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    float scabbard_[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    float travel_ = 0.0f;
    float lag_ = 0.0f;
    float free_ = 0.0f;
    float line_[3] = {0.0f, 0.0f, 1.0f};  // the line it goes in on
    float from_[3] = {};      // the right hand when it entered, from the mouth
    float entered_ = 0.0f;    // how far out the sword was then, along the line
    float align_ = 0.0f;
    float grasp_ = 0.0f;  // 1 while the left hand holds the scabbard, eased
    float place_ = 0.0f;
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
