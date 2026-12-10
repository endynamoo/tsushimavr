#pragma once

// Jin's head on the camera (head_view.txt `follow`, 2026-12-09; docs/HEAD-SHADOW-PLAN.md 7).
// The owner: "Make the camera Jin's head, basically ... detach the anchors of the hair and
// helmet and attach them to the camera anchors." His skull joint (17) and everything under it
// (the face, hair, mask, helmet and hat joints, 17 to 493) are turned rigidly, in the pose hook's
// model-space buffer, about the skull joint so that his head faces the way the headset faces.
// The hair and helmet are skinned to that subtree, so they go with it: in his shadow the head
// nods and turns with the player's. The main view still leaves all of it out (head_view.txt's
// draw skip), so nothing comes into the view.
//
// Matrices here are the game's: row vectors, rows 0-2 the joint's axes in model space (Jin's root
// frame: forward, left, up), row 3 its place. A 3x3 is 9 floats, row major; a turn `d` takes a
// row vector v to v * d.
//
// The head's facing in its own axes: his head joint (18) has local z forward, local x up and
// local y to his right (the cutscene logs of 2026-12-03 to 12-08, "head joint 18 axes (model
// space) x=(0.08,-0.02,1.00) y=(-0.02,-1.00,-0.02) z=(1.00,-0.02,-0.09)" on a body facing ahead).
// Pure maths; tests/head_follow_selftest.cpp.

#include <cmath>
#include <cstdint>

namespace tsv::headfollow {

inline constexpr float kPi = 3.14159265358979f;
inline constexpr float kDegree = kPi / 180.0f;
// Past this between the game's head and the headset, the axis is not to be trusted (and nothing
// human looks like it): the game's head is kept.
inline constexpr float kMostAngle = 170.0f * kDegree;
// The head comes onto the camera (and back) over this long, so a start never snaps.
inline constexpr float kFadeMs = 250.0f;

inline float Dot(const float a[3], const float b[3]) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

inline void Cross(const float a[3], const float b[3], float out[3]) {
    const float x = a[1] * b[2] - a[2] * b[1];
    const float y = a[2] * b[0] - a[0] * b[2];
    const float z = a[0] * b[1] - a[1] * b[0];
    out[0] = x;
    out[1] = y;
    out[2] = z;
}

inline bool Normalize(float v[3]) {
    const float length = std::sqrt(Dot(v, v));
    if (!(length > 1.0e-6f) || !std::isfinite(length)) return false;
    for (int i = 0; i < 3; ++i) v[i] /= length;
    return true;
}

// A frame (rows forward, left, up) from a forward and an up: forward kept, up made square to it.
// False when they are (near) parallel or not finite.
inline bool FrameFromForwardUp(const float forward[3], const float up[3], float out[9]) {
    float f[3] = {forward[0], forward[1], forward[2]};
    if (!Normalize(f)) return false;
    float left[3];
    Cross(up, f, left);  // up x forward = left (forward x left = up)
    if (!(Dot(left, left) > 1.0e-4f) || !Normalize(left)) return false;
    float u[3];
    Cross(f, left, u);
    for (int i = 0; i < 3; ++i) {
        out[i] = f[i];
        out[3 + i] = left[i];
        out[6 + i] = u[i];
    }
    return true;
}

// The way his head faces (rows forward, left, up in model space) from his head joint's matrix
// (joint 18): its local z forward, local x up.
inline bool HeadFrameFromJoint(const float joint[16], float out[9]) {
    return FrameFromForwardUp(joint + 8, joint + 0, out);
}

// A world vector in Jin's root frame (the job's world matrix: rows forward, left, up, place).
inline void ToModel(const float root[16], const float v[3], float out[3]) {
    for (int row = 0; row < 3; ++row) out[row] = Dot(v, root + row * 4);
}

// The headset's frame in his model space, from the view's forward and up (world).
inline bool ViewFrameInModel(const float root[16], const float forward[3], const float up[3],
                             float out[9]) {
    float f[3], u[3];
    ToModel(root, forward, f);
    ToModel(root, up, u);
    return FrameFromForwardUp(f, u, out);
}

// out = a * b.
inline void Multiply(const float a[9], const float b[9], float out[9]) {
    float r[9];
    for (int i = 0; i < 3; ++i) {
        for (int k = 0; k < 3; ++k) {
            r[i * 3 + k] = a[i * 3] * b[k] + a[i * 3 + 1] * b[3 + k] + a[i * 3 + 2] * b[6 + k];
        }
    }
    for (int i = 0; i < 9; ++i) out[i] = r[i];
}

// out = transpose(a) * b.
inline void TransposeMultiply(const float a[9], const float b[9], float out[9]) {
    float r[9];
    for (int i = 0; i < 3; ++i) {
        for (int k = 0; k < 3; ++k) {
            r[i * 3 + k] = a[i] * b[k] + a[3 + i] * b[3 + k] + a[6 + i] * b[6 + k];
        }
    }
    for (int i = 0; i < 9; ++i) out[i] = r[i];
}

// The angle of a turn, radians (0 to pi).
inline float Angle(const float r[9]) {
    const float c = (r[0] + r[4] + r[8] - 1.0f) * 0.5f;
    return std::acos(std::fmax(-1.0f, std::fmin(1.0f, c)));
}

// The turn by `angle` about the unit `axis` (right hand), as a row-vector matrix: each row is
// the turned unit vector.
inline void FromAxisAngle(const float axis[3], float angle, float out[9]) {
    const float c = std::cos(angle), s = std::sin(angle);
    for (int row = 0; row < 3; ++row) {
        float e[3] = {0.0f, 0.0f, 0.0f};
        e[row] = 1.0f;
        float cross[3];
        Cross(axis, e, cross);
        const float along = Dot(axis, e) * (1.0f - c);
        for (int i = 0; i < 3; ++i) out[row * 3 + i] = e[i] * c + cross[i] * s + axis[i] * along;
    }
}

// The axis of a turn (row-vector matrix); false when the angle is too small or near pi to say.
inline bool AxisOf(const float r[9], float axis[3]) {
    axis[0] = r[5] - r[7];
    axis[1] = r[6] - r[2];
    axis[2] = r[1] - r[3];
    return Dot(axis, axis) > 1.0e-10f && Normalize(axis);
}

struct Turn {
    float delta[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    float wanted = 0.0f;  // the whole angle from the head to the headset, radians
    float used = 0.0f;    // the angle turned (after the neck limit and the fade)
    bool clamped = false;
    bool kept = false;    // too far (kMostAngle) or not finite: the game's head kept
};

// The turn that takes the head frame `head` onto `view` (head * delta = view), its angle cut to
// `limit` and then scaled by `weight` (0 to 1).
inline Turn TurnHead(const float head[9], const float view[9], float limit, float weight) {
    Turn t;
    float full[9];
    TransposeMultiply(head, view, full);  // head is orthonormal: head^-1 = head^T
    t.wanted = Angle(full);
    weight = std::fmax(0.0f, std::fmin(1.0f, weight));
    if (!std::isfinite(t.wanted) || t.wanted > kMostAngle) {
        t.kept = true;
        return t;
    }
    float axis[3];
    if (t.wanted < 1.0e-4f || !AxisOf(full, axis)) {
        return t;  // already there
    }
    float angle = t.wanted;
    if (limit >= 0.0f && angle > limit) {
        angle = limit;
        t.clamped = true;
    }
    angle *= weight;
    t.used = angle;
    FromAxisAngle(axis, angle, t.delta);
    return t;
}

// Turns joints first..last (each < count) rigidly by `delta` about `pivot`: their axes and
// their places. The joints' lengths (scale) are kept.
inline void TurnJoints(float* joints, uint32_t count, uint32_t first, uint32_t last,
                       const float pivot[3], const float delta[9]) {
    for (uint32_t joint = first; joint <= last && joint < count; ++joint) {
        float* m = joints + static_cast<size_t>(joint) * 16;
        for (int row = 0; row < 3; ++row) {
            float* r = m + row * 4;
            const float v[3] = {r[0], r[1], r[2]};
            for (int k = 0; k < 3; ++k) r[k] = v[0] * delta[k] + v[1] * delta[3 + k] + v[2] * delta[6 + k];
        }
        const float p[3] = {m[12] - pivot[0], m[13] - pivot[1], m[14] - pivot[2]};
        for (int k = 0; k < 3; ++k) {
            m[12 + k] = pivot[k] + p[0] * delta[k] + p[1] * delta[3 + k] + p[2] * delta[6 + k];
        }
    }
}

// The fade onto the camera: 0 at `since`, 1 kFadeMs later.
inline float FadeIn(uint64_t since, uint64_t now) {
    if (!since || now < since) return 0.0f;
    return std::fmin(1.0f, static_cast<float>(now - since) / kFadeMs);
}

}  // namespace tsv::headfollow
