#pragma once

#include <cmath>
#include <cstdint>

#include "game/NativeArms.h"
#include "game/NativeLegs.h"
#include "game/NativeSpine.h"

// Turns Jin's whole drawn body toward the player's view when he stands still. The
// game faces him the way he walks, and the view does not turn with him, so after a
// sidestep his body was left up to 100 degrees away. Only the drawn pose turns; the
// game's own root does not. Pure math, tested in tests/native_turn_selftest.cpp.
namespace tsv::nativeturn {

// Joints 3-636 are the body. 641-654 are sockets near the feet and hips (live,
// 2026-11-29), so they turn too. 0-2 and 637-640 sit on the root and stay there.
inline bool TurnsWithBody(uint32_t joint) {
    return (joint >= 3 && joint <= 636) || (joint >= 641 && joint <= 654);
}
inline constexpr uint32_t kLastJoint = 654;

// Hides Jin by moving his whole skeleton straight down, out of sight. Every joint
// moves alike, even the ones on the root, so no skin is stretched. Shrinking the joints
// onto the hips was tried first: in the headset, something stayed visible there, curled
// up in a ball.
inline constexpr float kHideDepth = 2000.0f;  // cm

inline bool SinkBody(float* joints, uint32_t count, const float up[3]) {
    if (count <= kLastJoint || !(std::fabs(nativearms::Dot(up, up) - 1.0f) < 0.02f)) {
        return false;
    }
    for (uint32_t joint = 0; joint < count; ++joint) {
        for (int i = 0; i < 3; ++i) {
            joints[joint * 16 + 12 + i] -= up[i] * kHideDepth;
        }
    }
    return true;
}

// Where a point of the unturned pose, such as the head, is after TurnBody (z is up).
// The camera needs this: using the unturned head put it off to one side whenever the
// body was turned, most of all running backward, when he leans the way he moves.
inline void TurnedPoint(const float hips[3], const float point[3], float angle,
                        float out[3]) {
    const float c = std::cos(angle), s = std::sin(angle);
    const float x = point[0] - hips[0], y = point[1] - hips[1];
    out[0] = hips[0] + c * x - s * y;
    out[1] = hips[1] + s * x + c * y;
    out[2] = point[2];
}

// Turns the body by `angle` around `up`, through the hips. They stay where the game put
// them, over his feet, and he leans the way the body faces.
inline bool TurnBody(float* joints, uint32_t count, float angle, const float up[3]) {
    if (count <= kLastJoint || !std::isfinite(angle) ||
        !(std::fabs(nativearms::Dot(up, up) - 1.0f) < 0.02f)) {
        return false;
    }
    if (std::fabs(angle) < 1.0e-5f) {
        return true;
    }
    const float* hips = joints + nativelegs::kHips * 16 + 12;
    const float pivot[3] = {hips[0], hips[1], hips[2]};
    if (!std::isfinite(pivot[0]) || !std::isfinite(pivot[1]) || !std::isfinite(pivot[2])) {
        return false;
    }
    for (uint32_t joint = 0; joint <= kLastJoint; ++joint) {
        if (!TurnsWithBody(joint)) {
            continue;
        }
        float* m = joints + joint * 16;
        float turned[3];
        for (int row = 0; row < 3; ++row) {
            nativespine::RotateAround(up, angle, m + row * 4, turned);
            for (int i = 0; i < 3; ++i) {
                m[row * 4 + i] = turned[i];
            }
        }
        const float offset[3] = {m[12] - pivot[0], m[13] - pivot[1], m[14] - pivot[2]};
        nativespine::RotateAround(up, angle, offset, turned);
        for (int i = 0; i < 3; ++i) {
            m[12 + i] = pivot[i] + turned[i];
        }
    }
    return true;
}

// TurnBody for a walking Jin. Each foot keeps its place along `travel` (the way he
// moves, radians from his root's +X), so a planted foot does not slide. Its sideways
// offset turns with the body, so the legs do not cross when he walks backward.
//
// The game only runs forward. With the body turned around, its high heel kick would
// come in front of him and look like pedalling. So the more the body is turned, the
// lower and flatter the lifted foot is. In a sidestep it also passes in front of the
// other. The lower foot is never lowered, flattened or moved forward.
//
// `stride` blends from a plain turn (0) to this (1). `feet` is set to false if the
// legs were left as a plain turn because they could not be used.
inline bool TurnBodyWalking(float* joints, uint32_t count, float angle, float stride,
                            float travel, const float up[3], bool* feet) {
    *feet = true;
    if (count <= kLastJoint || !std::isfinite(angle) || !std::isfinite(travel)) {
        return false;
    }
    if (!(stride > 0.001f) || std::fabs(angle) < 1.0e-5f) {
        return TurnBody(joints, count, angle, up);
    }
    const auto at = [joints](uint32_t joint) { return joints + joint * 16 + 12; };
    const auto middle = [&](float out[2]) {
        for (int i = 0; i < 2; ++i) {
            out[i] = 0.5f * (at(nativelegs::kLegs[0].hip)[i] + at(nativelegs::kLegs[1].hip)[i]);
        }
    };
    const float way[2] = {std::cos(travel), std::sin(travel)};
    float centre[2], along[2], side[2], height[2];
    middle(centre);
    for (int leg = 0; leg < 2; ++leg) {
        const float* ankle = at(nativelegs::kLegs[leg].ankle);
        const float x = ankle[0] - centre[0], y = ankle[1] - centre[1];
        along[leg] = x * way[0] + y * way[1];
        side[leg] = -x * way[1] + y * way[0];
        height[leg] = ankle[2];
    }
    if (!TurnBody(joints, count, angle, up)) {
        return false;
    }
    middle(centre);
    const float amount = std::fmin(stride, 1.0f);
    const float ground = std::fmin(height[0], height[1]);
    const float lower = 0.3f * (1.0f - std::cos(angle));  // 0 forward, 0.6 backward
    const float across[2] = {-std::sin(travel + angle), std::cos(travel + angle)};
    const float ahead[3] = {std::cos(angle), std::sin(angle), 0.0f};
    float target[2][3], flatten[2];
    for (int leg = 0; leg < 2; ++leg) {
        const float* ankle = at(nativelegs::kLegs[leg].ankle);
        const float lift = height[leg] - ground;
        const float front = std::fmin(0.35f * lift, 10.0f) * std::fabs(std::sin(angle));
        const float walked[3] = {
            centre[0] + along[leg] * way[0] + side[leg] * across[0] + ahead[0] * front,
            centre[1] + along[leg] * way[1] + side[leg] * across[1] + ahead[1] * front,
            ground + lift * (1.0f - lower)};
        for (int i = 0; i < 3; ++i) {
            target[leg][i] = ankle[i] + (walked[i] - ankle[i]) * amount;
        }
        flatten[leg] = amount * (lower / 0.6f) * std::fmin(lift / 10.0f, 1.0f);
    }
    *feet = nativelegs::MoveFeet(joints, count, target, ahead, flatten, up);
    return true;
}

// How far the chest should turn from the drawn hips. Standing, small looks are free
// (TwistGoal). Walking, the chest faces the view.
inline float ChestGoal(float gaze, float stride) {
    const float angle = std::remainder(gaze, 2.0f * nativespine::kPi);
    const float facing = std::fmax(-nativespine::kMaxTwist,
                                   std::fmin(nativespine::kMaxTwist, angle));
    const float standing = nativespine::TwistGoal(gaze);
    return std::isfinite(angle) ? standing + (facing - standing) * stride : 0.0f;
}

// Decides when the player is moving Jin on foot, by walking or dodging, and keeps on
// until he has stopped. Without that, the body swung to the way the game faces him
// while he slowed down, and back again once he stood still.
class WalkGate {
public:
    bool following() const { return hold_ > 0.0f; }  // the body faces the view
    float stride() const { return stride_; }         // the feet are placed too
    float travel() const { return travel_; }         // the way he moves, world heading
    float speed() const { return std::hypot(velocity_[0], velocity_[1]); }
    float fall() const { return -velocity_[2]; }  // downward speed

    // `input` is a recent stick push or dodge. `standing` means still, with his feet
    // under him. `upright` is false in a roll: the body still follows, but the game
    // keeps the legs. `released` is riding, or anything else that is the game's alone.
    void Update(const float root[3], bool input, bool standing, bool upright, bool released,
                float dt) {
        const bool finite = std::isfinite(root[0]) && std::isfinite(root[1]) &&
                            std::isfinite(root[2]);
        if (!valid_ || !finite || !(dt > 0.0f) || dt > 0.5f) {
            if (!valid_ || !finite || dt > 0.5f) {
                velocity_[0] = velocity_[1] = velocity_[2] = 0.0f;
                hold_ = stride_ = 0.0f;
            }
            valid_ = finite;
            for (int i = 0; i < 3 && finite; ++i) {
                last_[i] = root[i];
            }
            return;
        }
        for (int i = 0; i < 3; ++i) {
            const float now = (root[i] - last_[i]) / dt;
            velocity_[i] += (now - velocity_[i]) * (1.0f - std::exp(-dt / 0.08f));
            last_[i] = root[i];
        }
        hold_ = std::fmax(0.0f, hold_ - dt);
        if (speed() > kMoving) {
            travel_ = std::atan2(velocity_[1], velocity_[0]);
        }
        if (released || speed() > kTeleport || (standing && speed() < kStopped)) {
            hold_ = 0.0f;
        } else if (speed() > kMoving && std::fabs(velocity_[2]) < speed() &&
                   (input || following())) {
            // Going mostly up or down, like climbing, does not extend it. Coasting does.
            hold_ = kHold;
        }
        if (released) {
            stride_ = 0.0f;
        } else {
            const float goal = following() && upright ? 1.0f : 0.0f;
            stride_ += (goal - stride_) * (1.0f - std::exp(-dt / 0.12f));
            if (stride_ < 0.001f) {
                stride_ = 0.0f;
            }
        }
    }

private:
    static constexpr float kMoving = 60.0f;  // cm per second
    static constexpr float kStopped = 20.0f;
    static constexpr float kTeleport = 3000.0f;
    static constexpr float kHold = 1.0f;  // seconds: covers the stop, up to standing

    bool valid_ = false;
    float last_[3] = {};
    float velocity_[3] = {};
    float travel_ = 0.0f;
    float hold_ = 0.0f;
    float stride_ = 0.0f;
};

enum class BodyMode { Game, Standing, Walking };

// Standing, the body turns to the view once the player has looked this far away for
// this long. Was 50 degrees; 40 brings it round before the player reaches for a recenter
// (auto_center.txt changes both, live).
inline constexpr float kStandStart = 0.698131701f;  // 40 degrees
inline constexpr float kStandWait = 0.5f;           // seconds
inline bool ValidStandStart(float degrees) { return degrees >= 10.0f && degrees <= 120.0f; }
inline bool ValidStandWait(float seconds) { return seconds >= 0.0f && seconds <= 5.0f; }

// Where the drawn body faces. Standing: turns to the view after Jin stops, or when
// the player has looked more than kStandStart away for kStandWait. Moving: the whole body
// faces the view, so toes, hips and shoulders line up. Otherwise it returns to the way
// the game faces him. It is kept as a world heading, so the game turning Jin does not
// snap the drawn body.
class BodyHeading {
public:
    // How far (radians) and how long (seconds) a look must be to turn him standing.
    void SetStanding(float start, float wait) {
        if (std::isfinite(start) && start > 0.0f && std::isfinite(wait) && wait >= 0.0f) {
            start_ = start;
            wait_ = wait;
        }
    }

    // Returns the turn to add to the game's heading, in radians.
    float Update(float root, float gaze, BodyMode mode, bool riding, float dt) {
        if (!std::isfinite(root) || !std::isfinite(gaze) || riding) {
            turn_ = 0.0f;
            away_ = 0.0f;
            aligning_ = false;
            heading_ = std::isfinite(root) ? root : heading_;
            valid_ = std::isfinite(root);
            return turn_;
        }
        if (!valid_ || !(dt > 0.0f) || dt > 0.5f) {
            // After a gap (menu, load) keep the turn itself: the game may have moved
            // him, and recentering uses this same turn.
            if (!valid_ || dt > 0.5f) {
                heading_ = root + turn_;
                away_ = 0.0f;
            }
            valid_ = true;
            return turn_;
        }
        float goal = root;
        float time = 0.12f;
        hold_ = mode == BodyMode::Game ? std::fmax(0.0f, hold_ - dt) : 0.0f;
        if (mode == BodyMode::Standing) {
            const float off = Wrap(gaze - heading_);
            away_ = std::fabs(off) > start_ ? away_ + dt : 0.0f;
            if (away_ >= wait_ && away_ > 0.0f) {
                aligning_ = true;
            } else if (std::fabs(off) < kDone) {
                aligning_ = false;
            }
            goal = aligning_ ? gaze : heading_;
            time = 0.25f;
        } else {
            away_ = 0.0f;
            aligning_ = true;  // line up with the view once he stops
            if (mode == BodyMode::Walking) {
                goal = gaze;
            } else if (hold_ > 0.0f) {
                goal = heading_;  // FaceNow: the end of the kill plays out under the view
            }
        }
        float step = Wrap(goal - heading_) * (1.0f - std::exp(-dt / time));
        const float limit = kFastest * dt;
        step = std::fmax(-limit, std::fmin(limit, step));
        heading_ = Wrap(heading_ + step);
        turn_ = Wrap(heading_ - root);
        return turn_;
    }

    // Turns him to the view at once, with no ease: a kill's hand-back, in the black of its blink
    // (KillReturn.h). It stays there until he stands or walks (kFaceHold at most): the end of the
    // game's animation is neither, and he would swing back to the way it left his root.
    float FaceNow(float root, float gaze) {
        if (std::isfinite(root) && std::isfinite(gaze)) {
            heading_ = Wrap(gaze);
            turn_ = Wrap(heading_ - root);
            away_ = 0.0f;
            aligning_ = true;
            hold_ = kFaceHold;
            valid_ = true;
        }
        return turn_;
    }
    // A climb or a fall right after it: the game's, as ever.
    void EndHold() { hold_ = 0.0f; }

private:
    static float Wrap(float angle) { return std::remainder(angle, 2.0f * nativespine::kPi); }

    static constexpr float kDone = 0.0523598776f;  // 3 degrees
    static constexpr float kFastest = 12.5663706f;  // 720 degrees per second
    static constexpr float kFaceHold = 1.3f;        // s, as NativeFinisher.h kTakeBackTime

    float start_ = kStandStart;
    float wait_ = kStandWait;
    bool valid_ = false;
    bool aligning_ = false;
    float heading_ = 0.0f;
    float turn_ = 0.0f;
    float away_ = 0.0f;
    float hold_ = 0.0f;  // FaceNow's, seconds left
};

}  // namespace tsv::nativeturn
