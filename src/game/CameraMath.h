#pragma once

#include <cmath>

// Pure camera math: no game, D3D or OpenXR dependency, so it runs in
// tests/camera_math_selftest.cpp.
//
// Game camera pose (View::SetPose, module+0x806E50): a row-vector 4x4 in game
// centimetres. row0 = forward, row1 = LEFT, row2 = up, row3 = position, Z up.
// Read live on build v1053.9.0623.1807: forward x left = up.
//
// OpenXR: metres, +X right, +Y up, -Z forward, quaternions are (x, y, z, w).
namespace tsv::cameramath {

struct HeadSample {
    float position[3] = {0.0f, 0.0f, 0.0f};  // metres, XR reference space
    float orientation[4] = {0.0f, 0.0f, 0.0f, 1.0f};
};

// The head position and heading that map onto the game camera.
struct Recenter {
    float position[3] = {0.0f, 0.0f, 0.0f};  // metres, XR reference space
    float yaw = 0.0f;                        // radians about game +Z
};

inline void StageToGame(const float v[3], float out[3]) {
    const float x = v[0], y = v[1], z = v[2];
    out[0] = -z;
    out[1] = -x;
    out[2] = y;
}

inline void Rotate(const float q[4], const float v[3], float out[3]) {
    const float tx = 2.0f * (q[1] * v[2] - q[2] * v[1]);
    const float ty = 2.0f * (q[2] * v[0] - q[0] * v[2]);
    const float tz = 2.0f * (q[0] * v[1] - q[1] * v[0]);
    out[0] = v[0] + q[3] * tx + (q[1] * tz - q[2] * ty);
    out[1] = v[1] + q[3] * ty + (q[2] * tx - q[0] * tz);
    out[2] = v[2] + q[3] * tz + (q[0] * ty - q[1] * tx);
}

inline void Yaw(float radians, const float v[3], float out[3]) {
    const float c = std::cos(radians), s = std::sin(radians);
    const float x = v[0], y = v[1];
    out[0] = c * x - s * y;
    out[1] = s * x + c * y;
    out[2] = v[2];
}

// Heading about game +Z of a forward/up pair. Near the poles forward has no
// usable horizontal part, so the up vector supplies it: looking straight down,
// the top of the view points along the heading; looking straight up, away.
inline float Heading(const float forward[3], const float up[3]) {
    if (forward[0] * forward[0] + forward[1] * forward[1] > 0.01f) {
        return std::atan2(forward[1], forward[0]);
    }
    return forward[2] < 0.0f ? std::atan2(up[1], up[0]) : std::atan2(-up[1], -up[0]);
}

inline void HeadAxes(const HeadSample& head, float forward[3], float left[3], float up[3]) {
    static constexpr float kForward[3] = {0.0f, 0.0f, -1.0f};
    static constexpr float kLeft[3] = {-1.0f, 0.0f, 0.0f};
    static constexpr float kUp[3] = {0.0f, 1.0f, 0.0f};
    float stage[3];
    Rotate(head.orientation, kForward, stage);
    StageToGame(stage, forward);
    Rotate(head.orientation, kLeft, stage);
    StageToGame(stage, left);
    Rotate(head.orientation, kUp, stage);
    StageToGame(stage, up);
}

inline Recenter MakeRecenter(const HeadSample& head) {
    Recenter out;
    for (int i = 0; i < 3; ++i) {
        out.position[i] = head.position[i];
    }
    float forward[3], left[3], up[3];
    HeadAxes(head, forward, left, up);
    out.yaw = Heading(forward, up);
    return out;
}

inline float WrapRadians(float angle) {
    return std::remainder(angle, 6.28318530717959f);
}

// Heading of the player's virtual forward. The game camera also turns by itself
// (follow, turn animations, lock-on); only a turn the player asked for with the
// stick may rotate the player, and on the horse ViewFollow (through Turn). Because of that, the game camera's heading drifts away
// from the player's, so after Reset() (recenter, teleport, menu) the view adopts
// `front`, the way Jin faces. Turns are still measured on the game camera.
class ViewHeading {
public:
    void Reset() { valid_ = false; }

    float Update(float gameHeading, bool playerTurning, float front) {
        if (!valid_) {
            valid_ = true;
            heading_ = front;
        } else if (playerTurning) {
            heading_ = WrapRadians(heading_ + WrapRadians(gameHeading - previous_));
        }
        previous_ = gameHeading;
        return heading_;
    }

    // Turns the view by `by` radians, as ViewFollow asks. Nothing before the first Update.
    float Turn(float by) {
        if (valid_ && std::isfinite(by)) {
            heading_ = WrapRadians(heading_ + by);
        }
        return heading_;
    }

private:
    bool valid_ = false;
    float heading_ = 0.0f;
    float previous_ = 0.0f;
};

// Auto-centre on the horse: the view turns with the horse, so its head stays in front of
// the player. Before this only the right stick or a recenter turned the view, and the
// player turned round in the room as the horse did (95 to 170 degrees before each of the
// three recenters in the 2026-12-02 logs, all three in the saddle).
//
// Only a gap that lasts is closed, so a glance, which the game also steers by, is left
// alone. The view's turn speeds up and slows down gently, never at once.
struct FollowTuning {
    float time = 0.6f;              // s: how long the gap takes to close by about 63%
    float start = 0.174532925f;     // 10 degrees: a smaller gap is left alone
    float wait = 0.3f;              // s: how long it must last first
    float done = 0.0349065850f;     // 2 degrees: close enough, until it is `start` again
    float fastest = 1.57079633f;    // 90 degrees per second at most
    float speedUp = 3.14159265f;    // 180 degrees per second, each second: how fast it eases
};

// Valid riding numbers from auto_center.txt: a time of 0 turns the follow off.
inline bool ValidFollowTime(float seconds) { return seconds >= 0.0f && seconds <= 10.0f; }
inline bool ValidFollowStart(float degrees) { return degrees >= 2.0f && degrees <= 90.0f; }
inline bool ValidFollowWait(float seconds) { return seconds >= 0.0f && seconds <= 5.0f; }

class ViewFollow {
public:
    void Reset() {
        away_ = 0.0f;
        rate_ = 0.0f;
        following_ = false;
    }
    bool following() const { return following_; }
    float rate() const { return rate_; }  // radians per second, now

    // `view` is the view's heading and `target` the horse's, in radians. `on` is false
    // while the player turns with the stick, off the horse, or when it backs up: the turn
    // then eases out. Returns how far to turn the view this update.
    float Update(float view, float target, bool on, float dt, const FollowTuning& tuning) {
        if (!(dt > 0.0f) || dt > 0.5f || !std::isfinite(view) || !std::isfinite(rate_)) {
            Reset();
            return 0.0f;
        }
        float goal = 0.0f;  // the turn speed wanted
        const float off = WrapRadians(target - view);
        if (!on || !(tuning.time > 0.0f) || !std::isfinite(off)) {
            away_ = 0.0f;
            following_ = false;
        } else {
            away_ = std::fabs(off) > tuning.start ? away_ + dt : 0.0f;
            if (away_ >= tuning.wait && away_ > 0.0f) {
                following_ = true;
            } else if (std::fabs(off) < tuning.done) {
                following_ = false;
            }
            if (following_) {
                goal = std::fmax(-tuning.fastest, std::fmin(tuning.fastest, off / tuning.time));
            }
        }
        const float change = tuning.speedUp * dt;
        rate_ += std::fmax(-change, std::fmin(change, goal - rate_));
        float step = rate_ * dt;
        if (std::isfinite(off) && following_ && step * off > 0.0f &&
            std::fabs(step) > std::fabs(off)) {
            step = off;  // never past the horse
            rate_ = off / dt;
        }
        return step;
    }

private:
    float away_ = 0.0f;
    float rate_ = 0.0f;
    bool following_ = false;
};

// The heading ViewFollow turns the view to on the horse. While the stick is pushed, the
// game steers the horse to where the player looks, so a head held a little to one side
// would make the view follow the horse, the horse follow the look, and both go round in
// circles (18 degrees a second for a head held 20 degrees off, in a simulation). So while
// steering, the part of the head's turn that lasts, up to kHeadFree, is taken off the
// horse's heading. A bigger look still turns the horse and the view with it.
class RideTarget {
public:
    static constexpr float kHeadSettle = 2.0f;           // s: how slowly "lasts" is judged
    static constexpr float kHeadFree = 0.436332313f;     // 25 degrees
    static constexpr float kSteerBlend = 0.3f;           // s: easing in and out of steering

    void Reset() { valid_ = false; }

    // `horse` is its heading, and `head` the player's head yaw from the room's straight
    // ahead (the recenter), in radians. `steering` is true while the stick is pushed.
    float Update(float horse, float head, bool steering, float dt) {
        if (!std::isfinite(head)) {
            head = valid_ ? settled_ : 0.0f;
        }
        const float wanted = steering ? 1.0f : 0.0f;
        if (!valid_ || !(dt > 0.0f) || dt > 0.5f) {
            valid_ = true;
            settled_ = head;
            weight_ = wanted;
        } else {
            settled_ = WrapRadians(settled_ + WrapRadians(head - settled_) *
                                                  (1.0f - std::exp(-dt / kHeadSettle)));
            weight_ += (wanted - weight_) * (1.0f - std::exp(-dt / kSteerBlend));
        }
        const float free = std::fmax(-kHeadFree, std::fmin(kHeadFree, settled_));
        return WrapRadians(horse - weight_ * free);
    }

private:
    bool valid_ = false;
    float settled_ = 0.0f;
    float weight_ = 0.0f;
};

// Head pose on top of the game camera's position, facing `heading`. The game's
// own pitch and roll are dropped so the VR horizon always stays level.
inline void ComposeView(const float base[16], float heading, const HeadSample& head,
                        const Recenter& recenter, float out[16]) {
    const float turn = heading - recenter.yaw;
    float axes[3][3];
    HeadAxes(head, axes[0], axes[1], axes[2]);
    for (int row = 0; row < 3; ++row) {
        Yaw(turn, axes[row], out + row * 4);
        out[row * 4 + 3] = 0.0f;
    }
    const float stage[3] = {head.position[0] - recenter.position[0],
                            head.position[1] - recenter.position[1],
                            head.position[2] - recenter.position[2]};
    float game[3], offset[3];
    StageToGame(stage, game);
    Yaw(turn, game, offset);
    for (int i = 0; i < 3; ++i) {
        out[12 + i] = base[12 + i] + offset[i] * 100.0f;
    }
    out[15] = 1.0f;
}

inline void ComposeView(const float base[16], const HeadSample& head, const Recenter& recenter,
                        float out[16]) {
    ComposeView(base, Heading(base, base + 8), head, recenter, out);
}

// One eye of a parallel stereo pair: same orientation as the head, moved sideways
// by half the eye distance. eye 0 is left, 1 is right. Never toed in.
inline HeadSample EyeSample(const HeadSample& head, int eye, float halfIpdMetres) {
    const float side[3] = {eye == 0 ? -halfIpdMetres : halfIpdMetres, 0.0f, 0.0f};
    float offset[3];
    Rotate(head.orientation, side, offset);
    HeadSample out = head;
    for (int i = 0; i < 3; ++i) {
        out.position[i] += offset[i];
    }
    return out;
}

// The same sideways move applied to a composed game view (row 1 is left, cm).
inline void EyeView(const float centre[16], int eye, float halfIpdMetres, float out[16]) {
    const float left = (eye == 0 ? halfIpdMetres : -halfIpdMetres) * 100.0f;
    for (int i = 0; i < 16; ++i) {
        out[i] = centre[i];
    }
    for (int i = 0; i < 3; ++i) {
        out[12 + i] += centre[4 + i] * left;
    }
}

// Half-angle tangents of the whole captured image. The 3D view covers a region of
// shape `aspect` inside the window; any letterbox or pillarbox bars belong to the
// image, so they widen its frustum. tanH/tanV may differ from `aspect` (non-square
// pixels): the XR layer's FOV undoes that stretch.
inline void ImageTangents(float viewTanH, float viewTanV, float aspect, float width,
                          float height, float* tanH, float* tanV) {
    *tanH = viewTanH;
    *tanV = viewTanV;
    if (width <= 0.0f || height <= 0.0f || aspect <= 0.0f) {
        return;
    }
    const float window = width / height;
    if (aspect > window) {
        *tanV = viewTanV * (aspect / window);
    } else {
        *tanH = viewTanH * (window / aspect);
    }
}

// Eye anchor on Jin: his root is followed exactly, so locomotion never lags, while
// the head's offset from it is smoothed. Crouching and climbing come through;
// most animation bob does not.
class HeadAnchor {
public:
    void Reset() { valid_ = false; }

    // root and head come from the same skeleton pose; liveRoot is the newest root.
    void Update(const float liveRoot[3], const float root[3], const float head[3], float dt,
                float out[3]) {
        const float alpha =
            valid_ ? 1.0f - std::exp(-(dt > 0.0f ? dt : 0.0f) / kTimeConstant) : 1.0f;
        valid_ = true;
        for (int i = 0; i < 3; ++i) {
            offset_[i] += ((head[i] - root[i]) - offset_[i]) * alpha;
            out[i] = liveRoot[i] + offset_[i];
        }
    }

private:
    static constexpr float kTimeConstant = 0.25f;  // seconds
    bool valid_ = false;
    float offset_[3] = {0.0f, 0.0f, 0.0f};
};

// Vertical FOV (radians) whose frustum covers the headset's at this aspect.
inline float CoverFov(float needTanH, float needTanV, float aspect) {
    float tanV = needTanV;
    if (aspect > 0.0f && needTanH / aspect > tanV) {
        tanV = needTanH / aspect;
    }
    return 2.0f * std::atan(tanV);
}

}  // namespace tsv::cameramath
