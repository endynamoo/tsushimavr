#pragma once

#include <cmath>

// Pure camera math: no game, D3D or OpenXR dependency, so it runs in
// tests/camera_math_selftest.cpp.
//
// Game camera pose (View::SetPose, module+0x8072C0): a row-vector 4x4 in game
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
// stick may rotate the player. Because of that, the game camera's heading drifts away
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

    // The game camera's turn since the last Update (0 before the first one, or after Reset).
    float GameTurn(float gameHeading) const {
        return valid_ ? WrapRadians(gameHeading - previous_) : 0.0f;
    }

    // A turn the player asked for without the game camera (snap turn, turn_mode.txt): added at
    // once. Nothing before the first Update, or after Reset (the view adopts `front` then).
    float Turn(float radians) {
        if (valid_) {
            heading_ = WrapRadians(heading_ + radians);
        }
        return heading_;
    }

private:
    bool valid_ = false;
    float heading_ = 0.0f;
    float previous_ = 0.0f;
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

    // Goes on from this offset of the head from the root (cm), as if it had always been
    // there: no jump where the anchor was placed some other way (MoveView.h).
    void Seed(const float offset[3]) {
        valid_ = true;
        for (int i = 0; i < 3; ++i) {
            offset_[i] = offset[i];
        }
    }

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

// The eye's height on the horse. The horse's own root follows the ground, so hills and
// steep slopes come through it at once, with no lag. What the gait adds on top (the
// saddle and Jin bouncing on it) is smoothed by a critically damped spring: it follows a
// real change within about `time` seconds, never overshoots, and takes most of a stride's
// bounce out. Used with HeadAnchor, which still places the eye; this only refines its
// height while riding.
class RideHeight {
public:
    static constexpr float kTime = 0.2f;  // seconds; ride_camera.txt changes it

    void Reset() { valid_ = false; }

    // `eye` and `horse` are heights (cm, game z). Returns the eye's smoothed height.
    float Update(float eye, float horse, float dt, float time = kTime) {
        if (!std::isfinite(eye) || !std::isfinite(horse)) {
            valid_ = false;
            return eye;
        }
        const float offset = eye - horse;
        if (!valid_ || !(dt > 0.0f) || dt > 0.25f || !(time > 0.0f)) {
            valid_ = true;
            offset_ = offset;
            speed_ = 0.0f;
            return eye;
        }
        // Critically damped spring, solved for the step (Game Programming Gems 4, 1.10).
        const float omega = 2.0f / time;
        const float x = omega * dt;
        const float decay = 1.0f / (1.0f + x + 0.48f * x * x + 0.235f * x * x * x);
        const float change = offset_ - offset;
        const float push = (speed_ + omega * change) * dt;
        speed_ = (speed_ - omega * push) * decay;
        offset_ = offset + (change + push) * decay;
        return horse + offset_;
    }

private:
    bool valid_ = false;
    float offset_ = 0.0f;  // eye above the horse's root, cm
    float speed_ = 0.0f;   // of that offset, cm/s
};

inline bool ValidRideTime(float seconds) { return seconds >= 0.0f && seconds <= 1.0f; }

// Vertical FOV (radians) whose frustum covers the headset's at this aspect.
inline float CoverFov(float needTanH, float needTanV, float aspect) {
    float tanV = needTanV;
    if (aspect > 0.0f && needTanH / aspect > tanV) {
        tanV = needTanH / aspect;
    }
    return 2.0f * std::atan(tanV);
}

}  // namespace tsv::cameramath
