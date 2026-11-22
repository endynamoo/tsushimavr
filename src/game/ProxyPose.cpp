// CPU pose/skinning/IK core for the skinned proxy body.
//
// Reference: tools/ik_prototype/two_bone_ik.py and skinned_proxy.py, and
// docs/PROXY-BODY-PLAN.md §4-§5, docs/IK-BODY-DESIGN.md §6-§7. The math is
// deliberately a line-by-line port so the Python self-test numbers can be
// reproduced (rest skin 0.000161 cm, neutral wrist error ~1e-6 cm).

#include "game/ProxyPose.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>

#include "common/Log.h"

namespace tsv::proxypose {
namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kDegToRad = kPi / 180.0f;
constexpr float kRadToDeg = 180.0f / kPi;
constexpr float kEpsilon = 1e-8f;

// ---------------------------------------------------------------- vector

Vec3 operator+(const Vec3& a, const Vec3& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 operator-(const Vec3& a, const Vec3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3 operator*(const Vec3& a, float s) { return {a.x * s, a.y * s, a.z * s}; }
Vec3 operator-(const Vec3& a) { return {-a.x, -a.y, -a.z}; }

float Dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec3 Cross(const Vec3& a, const Vec3& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
float Length(const Vec3& a) { return std::sqrt(Dot(a, a)); }
bool IsFinite(const Vec3& a) {
    return std::isfinite(a.x) && std::isfinite(a.y) && std::isfinite(a.z);
}
Vec3 Normalize(const Vec3& a) {
    const float n = Length(a);
    if (!(n > kEpsilon)) {
        return {0.0f, 0.0f, 1.0f};
    }
    return a * (1.0f / n);
}
float AngleBetweenDeg(const Vec3& a, const Vec3& b) {
    const float d = std::clamp(Dot(Normalize(a), Normalize(b)), -1.0f, 1.0f);
    return std::acos(d) * kRadToDeg;
}
Vec3 FallbackPerp(const Vec3& d) {
    Vec3 up{0.0f, 0.0f, 1.0f};
    Vec3 p = up - d * Dot(up, d);
    if (Length(p) < 1e-6f) {
        up = {0.0f, 1.0f, 0.0f};
        p = up - d * Dot(up, d);
    }
    return Normalize(p);
}

// ---------------------------------------------------------------- quaternion

Quat operator*(const Quat& a, const Quat& b) {
    return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
            a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
            a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w,
            a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}
Quat Conj(const Quat& q) { return {-q.x, -q.y, -q.z, q.w}; }
bool IsFinite(const Quat& q) {
    return std::isfinite(q.x) && std::isfinite(q.y) && std::isfinite(q.z) &&
           std::isfinite(q.w);
}
Quat Normalize(const Quat& q) {
    const float n = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    if (!(n > kEpsilon)) {
        return {};
    }
    return {q.x / n, q.y / n, q.z / n, q.w / n};
}
Quat AxisAngle(const Vec3& axis, float radians) {
    const Vec3 n = Normalize(axis);
    const float half = radians * 0.5f;
    const float s = std::sin(half);
    return {n.x * s, n.y * s, n.z * s, std::cos(half)};
}
Quat YawZ(float radians) { return AxisAngle({0.0f, 0.0f, 1.0f}, radians); }
Quat PitchY(float radians) { return AxisAngle({0.0f, 1.0f, 0.0f}, radians); }
Quat RollX(float radians) { return AxisAngle({1.0f, 0.0f, 0.0f}, radians); }

Vec3 Rotate(const Quat& q, const Vec3& v) {
    const Vec3 qv{q.x, q.y, q.z};
    const Vec3 t = Cross(qv, v) + v * q.w;
    return v + Cross(qv, t) * 2.0f;
}

float AngleOf(const Quat& q) {
    return 2.0f * std::acos(std::clamp(std::fabs(q.w), 0.0f, 1.0f));
}

Quat Slerp(const Quat& a, const Quat& b, float t) {
    Quat end = b;
    float d = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
    if (d < 0.0f) {
        end = {-b.x, -b.y, -b.z, -b.w};
        d = -d;
    }
    if (d > 0.9995f) {
        const Quat r{a.x + (end.x - a.x) * t, a.y + (end.y - a.y) * t,
                     a.z + (end.z - a.z) * t, a.w + (end.w - a.w) * t};
        return Normalize(r);
    }
    const float theta = std::acos(std::clamp(d, -1.0f, 1.0f));
    const float s = std::sin(theta);
    const float wa = std::sin((1.0f - t) * theta) / s;
    const float wb = std::sin(t * theta) / s;
    return Normalize({a.x * wa + end.x * wb, a.y * wa + end.y * wb,
                      a.z * wa + end.z * wb, a.w * wa + end.w * wb});
}

// Axis-angle scaled toward identity, as Python qscaled(): used for the neck
// ladder so each bone takes a fraction of the HMD rotation.
Quat ScaleRotation(const Quat& q, float factor) {
    const float angle = AngleOf(q);
    const float axisLength = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z);
    if (angle < 1e-6f || axisLength < 1e-6f) {
        return {};
    }
    return AxisAngle({q.x / axisLength, q.y / axisLength, q.z / axisLength}, angle * factor);
}

Quat FromTwoVectors(const Vec3& a, const Vec3& b) {
    const Vec3 an = Normalize(a);
    const Vec3 bn = Normalize(b);
    const float d = std::clamp(Dot(an, bn), -1.0f, 1.0f);
    if (d > 1.0f - 1e-9f) {
        return {};
    }
    if (d < -1.0f + 1e-9f) {
        Vec3 axis = Cross(an, {0.0f, 0.0f, 1.0f});
        if (Length(axis) < 1e-6f) {
            axis = Cross(an, {0.0f, 1.0f, 0.0f});
        }
        return AxisAngle(axis, kPi);
    }
    return AxisAngle(Cross(an, bn), std::acos(d));
}

// Row-major 3x3 helpers use the standard (column-vector) orientation so the
// trace formula matches the Python reference.
void Mat3Cols(const Vec3& x, const Vec3& y, const Vec3& z, float m[9]) {
    m[0] = x.x; m[1] = y.x; m[2] = z.x;
    m[3] = x.y; m[4] = y.y; m[5] = z.y;
    m[6] = x.z; m[7] = y.z; m[8] = z.z;
}
void Mat3Mul(const float a[9], const float b[9], float out[9]) {
    for (int r = 0; r < 3; ++r) {
        for (int c = 0; c < 3; ++c) {
            float sum = 0.0f;
            for (int k = 0; k < 3; ++k) {
                sum += a[r * 3 + k] * b[k * 3 + c];
            }
            out[r * 3 + c] = sum;
        }
    }
}
void Mat3Transpose(const float a[9], float out[9]) {
    for (int r = 0; r < 3; ++r) {
        for (int c = 0; c < 3; ++c) {
            out[r * 3 + c] = a[c * 3 + r];
        }
    }
}
Quat FromMat3(const float m[9]) {
    const float tr = m[0] + m[4] + m[8];
    Quat q;
    if (tr > 0.0f) {
        const float s = std::sqrt(tr + 1.0f) * 2.0f;
        q = {(m[7] - m[5]) / s, (m[2] - m[6]) / s, (m[3] - m[1]) / s, 0.25f * s};
    } else if (m[0] > m[4] && m[0] > m[8]) {
        const float s = std::sqrt(1.0f + m[0] - m[4] - m[8]) * 2.0f;
        q = {0.25f * s, (m[1] + m[3]) / s, (m[2] + m[6]) / s, (m[7] - m[5]) / s};
    } else if (m[4] > m[8]) {
        const float s = std::sqrt(1.0f + m[4] - m[0] - m[8]) * 2.0f;
        q = {(m[1] + m[3]) / s, 0.25f * s, (m[5] + m[7]) / s, (m[2] - m[6]) / s};
    } else {
        const float s = std::sqrt(1.0f + m[8] - m[0] - m[4]) * 2.0f;
        q = {(m[2] + m[6]) / s, (m[5] + m[7]) / s, 0.25f * s, (m[3] - m[1]) / s};
    }
    return Normalize(q);
}

// docs/IK-BODY-DESIGN.md §6.4. Maps the current bone direction and elbow plane
// to the solved direction/plane so the twist follows the elbow.
Quat MatchArmBone(const Quat& qCurrent, const Vec3& yCurrent, const Vec3& yDesired,
                  const Vec3& nCurrent, const Vec3& nDesired) {
    const Vec3 yc = Normalize(yCurrent);
    const Vec3 yd = Normalize(yDesired);
    Vec3 nd = nDesired;
    if (Dot(nCurrent, nd) < 0.0f) {
        nd = -nd;
    }
    Vec3 zc = nCurrent - yc * Dot(nCurrent, yc);
    Vec3 zd = nd - yd * Dot(nd, yd);
    if (Length(zc) < 1e-3f || Length(zd) < 1e-3f) {
        return Normalize(FromTwoVectors(yc, yd) * qCurrent);
    }
    zc = Normalize(zc);
    zd = Normalize(zd);
    const Vec3 xc = Cross(yc, zc);
    const Vec3 xd = Cross(yd, zd);
    float rc[9], rd[9], rct[9], delta[9];
    Mat3Cols(xc, yc, zc, rc);
    Mat3Cols(xd, yd, zd, rd);
    Mat3Transpose(rc, rct);
    Mat3Mul(rd, rct, delta);
    return Normalize(FromMat3(delta) * qCurrent);
}

// ---------------------------------------------------------------- matrix

Mat4 Identity() { return {}; }

Mat4 Multiply(const Mat4& a, const Mat4& b) {
    Mat4 out{};
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            float sum = 0.0f;
            for (int k = 0; k < 4; ++k) {
                sum += a.m[r * 4 + k] * b.m[k * 4 + c];
            }
            out.m[r * 4 + c] = sum;
        }
    }
    return out;
}

// Row-vector TRS: v' = ((v * scale) * rotation) + translation.
Mat4 FromTRS(const Vec3& t, const Quat& q, const Vec3& s) {
    const float x = q.x, y = q.y, z = q.z, w = q.w;
    Mat4 out{};
    // Row-vector rotation = transpose of the column-vector rotation matrix.
    out.m[0] = 1.0f - 2.0f * (y * y + z * z);
    out.m[1] = 2.0f * (x * y + z * w);
    out.m[2] = 2.0f * (x * z - y * w);
    out.m[4] = 2.0f * (x * y - z * w);
    out.m[5] = 1.0f - 2.0f * (x * x + z * z);
    out.m[6] = 2.0f * (y * z + x * w);
    out.m[8] = 2.0f * (x * z + y * w);
    out.m[9] = 2.0f * (y * z - x * w);
    out.m[10] = 1.0f - 2.0f * (x * x + y * y);
    for (int c = 0; c < 3; ++c) {
        out.m[c] *= s.x;
        out.m[4 + c] *= s.y;
        out.m[8 + c] *= s.z;
    }
    out.m[12] = t.x;
    out.m[13] = t.y;
    out.m[14] = t.z;
    return out;
}

Vec3 TransformPoint(const Vec3& v, const Mat4& m) {
    return {v.x * m.m[0] + v.y * m.m[4] + v.z * m.m[8] + m.m[12],
            v.x * m.m[1] + v.y * m.m[5] + v.z * m.m[9] + m.m[13],
            v.x * m.m[2] + v.y * m.m[6] + v.z * m.m[10] + m.m[14]};
}

Vec3 TransformNormal(const Vec3& v, const Mat4& inverseBasis) {
    return {v.x * inverseBasis.m[0] + v.y * inverseBasis.m[4] + v.z * inverseBasis.m[8],
            v.x * inverseBasis.m[1] + v.y * inverseBasis.m[5] + v.z * inverseBasis.m[9],
            v.x * inverseBasis.m[2] + v.y * inverseBasis.m[6] + v.z * inverseBasis.m[10]};
}

// Inverse of the upper-left 3x3, stored back in a Mat4 with no translation.
// Returns false on a singular basis (keeps identity).
bool Invert3x3(const Mat4& src, Mat4* out) {
    const float a00 = src.m[0], a01 = src.m[1], a02 = src.m[2];
    const float a10 = src.m[4], a11 = src.m[5], a12 = src.m[6];
    const float a20 = src.m[8], a21 = src.m[9], a22 = src.m[10];
    const float det = a00 * (a11 * a22 - a12 * a21) - a01 * (a10 * a22 - a12 * a20) +
                      a02 * (a10 * a21 - a11 * a20);
    if (!(std::fabs(det) > 1e-12f)) {
        *out = Identity();
        return false;
    }
    const float inv = 1.0f / det;
    Mat4 r{};
    r.m[0] = (a11 * a22 - a12 * a21) * inv;
    r.m[1] = (a02 * a21 - a01 * a22) * inv;
    r.m[2] = (a01 * a12 - a02 * a11) * inv;
    r.m[4] = (a12 * a20 - a10 * a22) * inv;
    r.m[5] = (a00 * a22 - a02 * a20) * inv;
    r.m[6] = (a02 * a10 - a00 * a12) * inv;
    r.m[8] = (a10 * a21 - a11 * a20) * inv;
    r.m[9] = (a01 * a20 - a00 * a21) * inv;
    r.m[10] = (a00 * a11 - a01 * a10) * inv;
    *out = r;
    return true;
}

bool IsFinite(const Mat4& m) {
    for (float v : m.m) {
        if (!std::isfinite(v)) {
            return false;
        }
    }
    return true;
}

// ---------------------------------------------------------------- skeleton

const uint32_t kSpineChain[4] = {kSpine1, kSpine2, kSpine3, kChest};
const float kSpineFractions[4] = {0.25f, 0.50f, 0.75f, 1.00f};
const uint32_t kNeckChain[7] = {kNeckFirst, 13, 14, 15, 16, kNeckTop, kHead};
// Validated against the Python prototype (skinned_proxy.apply_head).
const float kNeckFractions[7] = {0.12f, 0.24f, 0.38f, 0.52f, 0.68f, 0.84f, 1.00f};

float DAtBeta(float l1, float l2, float betaDeg) {
    const float c = std::cos(betaDeg * kDegToRad);
    return std::sqrt(std::max(0.0f, l1 * l1 + l2 * l2 - 2.0f * l1 * l2 * c));
}

void SetWorldRotation(const Skeleton& skeleton, Pose& pose, uint32_t joint,
                      const Quat& worldRotation) {
    Quat parent{};
    const int32_t parentIndex = skeleton.bones[joint].parent;
    if (parentIndex >= 0) {
        parent = pose.worldQ[static_cast<uint32_t>(parentIndex)];
    }
    pose.localQ[joint] = Normalize(Conj(parent) * worldRotation);
}

void SetChildLocalFromWorld(Pose& pose, uint32_t joint, const Quat& parentWorld,
                            const Quat& worldRotation) {
    pose.localQ[joint] = Normalize(Conj(parentWorld) * worldRotation);
}

// ---------------------------------------------------------------- synthetic rig

struct SyntheticBone {
    uint32_t joint;
    int32_t parent;
    float x, y, z;
};

// Measured bind-world positions (cm) from docs/IK-BODY-DESIGN.md §3. The arm
// chain uses the higher-precision values of two_bone_ik.py so the rest lengths
// resolve to 29.1802 / 24.0805 cm. All rest rotations are identity here; local
// translations are derived as child - parent, which reproduces these world
// positions exactly and gives inverse bind = translate(-world).
const SyntheticBone kSyntheticBones[] = {
    {kRoot, -1, 0.0f, 0.0f, 0.0f},
    {kHips, 0, 4.12f, 0.01f, 100.65f},
    {kSpine1, 3, 4.12f, 0.01f, 101.93f},
    {kSpine2, 4, 4.02f, 0.01f, 107.47f},
    {kSpine3, 5, 2.73f, 0.01f, 118.62f},
    {kChest, 7, -0.25f, 0.01f, 131.08f},
    {kNeckFirst, 10, 0.25f, 0.01f, 152.85f},
    {13, 12, 0.81f, 0.01f, 155.37f},
    {14, 13, 1.78f, 0.01f, 157.57f},
    {15, 14, 2.55f, 0.01f, 159.94f},
    {16, 15, 3.08f, 0.01f, 162.40f},
    {kNeckTop, 16, 3.34f, 0.01f, 164.83f},
    {kHead, 17, 7.20f, -0.03f, 165.87f},
    {kLeftClavicle, 10, 2.30f, 5.39f, 148.19f},
    {kLeftUpperArm, 498, -1.572f, 18.195f, 147.017f},
    {kLeftForearm, 499, -4.118f, 47.264f, 147.016f},
    {kLeftHand, 505, -1.922f, 71.244f, 147.085f},
    {kRightClavicle, 10, 2.30f, -5.39f, 148.19f},
    {kRightUpperArm, 545, -1.572f, -18.195f, 147.017f},
    {kRightForearm, 546, -4.118f, -47.264f, 147.016f},
    {kRightHand, 553, -1.922f, -71.244f, 147.085f},
    {kLeftThigh, 3, 2.50f, 9.94f, 89.58f},
    {kLeftShin, 595, 2.94f, 12.43f, 49.54f},
    {kLeftFoot, 596, -2.95f, 15.12f, 9.03f},
    {kRightThigh, 3, 2.50f, -9.93f, 89.58f},
    {kRightShin, 616, 2.94f, -12.42f, 49.54f},
    {kRightFoot, 617, -2.94f, -15.11f, 9.03f},
};

bool BuildSyntheticSkeleton(Skeleton& skeleton, std::string* error) {
    constexpr uint32_t kCount = 656;
    std::vector<Vec3> world(kCount, Vec3{});
    std::vector<int32_t> parent(kCount, 0);
    parent[kRoot] = -1;
    for (const SyntheticBone& b : kSyntheticBones) {
        parent[b.joint] = b.parent;
        world[b.joint] = {b.x, b.y, b.z};
    }
    std::vector<BoneInput> bones(kCount);
    for (uint32_t i = 0; i < kCount; ++i) {
        bones[i].parent = parent[i];
    }
    for (const SyntheticBone& b : kSyntheticBones) {
        if (b.parent >= 0) {
            bones[b.joint].restT = world[b.joint] - world[static_cast<uint32_t>(b.parent)];
        }
    }
    for (uint32_t i = 0; i < kCount; ++i) {
        Mat4 ibm{};
        ibm.m[12] = -world[i].x;
        ibm.m[13] = -world[i].y;
        ibm.m[14] = -world[i].z;
        bones[i].inverseBind = ibm;
    }
    return skeleton.Build(bones.data(), kCount, error);
}

// Vertex order is relied on by the self-test: 0/1 are the wrists.
void BuildSyntheticMesh(std::vector<VertexInput>& mesh) {
    auto add = [](std::vector<VertexInput>& out, Vec3 p, uint16_t j0, float w0,
                  uint16_t j1 = 0, float w1 = 0.0f, uint16_t j2 = 0, float w2 = 0.0f,
                  uint16_t j3 = 0, float w3 = 0.0f) {
        VertexInput v;
        v.position = p;
        v.normal = {0.0f, 0.0f, 1.0f};
        v.joints[0] = j0;
        v.joints[1] = j1;
        v.joints[2] = j2;
        v.joints[3] = j3;
        v.weights[0] = w0;
        v.weights[1] = w1;
        v.weights[2] = w2;
        v.weights[3] = w3;
        out.push_back(v);
    };
    mesh.clear();
    mesh.reserve(7);
    add(mesh, {-1.922f, 71.244f, 147.085f}, kLeftHand, 1.0f);
    add(mesh, {-1.922f, -71.244f, 147.085f}, kRightHand, 1.0f);
    add(mesh, {-4.118f, 47.264f, 147.016f}, kLeftUpperArm, 0.5f, kLeftForearm, 0.5f);
    add(mesh, {2.94f, 12.43f, 49.54f}, kLeftShin, 1.0f);
    add(mesh, {0.0f, 0.0f, 0.0f}, kRoot, 1.0f);
    add(mesh, {0.0f, 0.0f, 140.0f}, kChest, 0.75f, kSpine2, 0.25f);
    add(mesh, {-4.118f, -47.264f, 147.016f}, kRightUpperArm, 0.5f, kRightForearm, 0.5f);
}

bool IsLowerBodyJoint(uint16_t joint) {
    return joint <= 3 || (joint >= 595 && joint <= 634);
}

// Max displacement of vertices influenced only by the untouched lower body.
// Returns the number of qualifying vertices through count (may be null).
float LowerBodyMaxDisplacement(const VertexInput* vertices, uint32_t vertexCount,
                               const Vec3* posed, uint32_t* count) {
    float best = 0.0f;
    uint32_t used = 0;
    for (uint32_t i = 0; i < vertexCount; ++i) {
        bool any = false;
        bool lowerOnly = true;
        for (int c = 0; c < 4; ++c) {
            if (vertices[i].weights[c] <= 1e-6f) {
                continue;
            }
            any = true;
            if (!IsLowerBodyJoint(vertices[i].joints[c])) {
                lowerOnly = false;
                break;
            }
        }
        if (!any || !lowerOnly) {
            continue;
        }
        ++used;
        best = std::max(best, Length(posed[i] - vertices[i].position));
    }
    if (count) {
        *count = used;
    }
    return best;
}

bool PoseIsFinite(const Pose& pose) {
    for (const Quat& q : pose.localQ) {
        if (!IsFinite(q)) {
            return false;
        }
    }
    for (const Mat4& m : pose.world) {
        if (!IsFinite(m)) {
            return false;
        }
    }
    for (const Mat4& m : pose.skin) {
        if (!IsFinite(m)) {
            return false;
        }
    }
    for (const Mat4& m : pose.normalSkin) {
        if (!IsFinite(m)) {
            return false;
        }
    }
    for (const Quat& q : pose.worldQ) {
        if (!IsFinite(q)) {
            return false;
        }
    }
    return true;
}

struct Checker {
    uint32_t checks = 0;
    std::vector<std::string> failures;
    void Check(bool ok, const char* what) {
        ++checks;
        if (!ok) {
            failures.emplace_back(what);
        }
    }
};

// Neutral synthetic target and pole, matching skinned_proxy.py's test cases.
Vec3 NeutralTarget(const Pose& pose, int side, float spineYawDeg) {
    const float sign = side == 0 ? 1.0f : -1.0f;
    const Vec3 offset{30.0f, -12.0f * sign, side == 0 ? 2.0f : 0.0f};
    const Vec3 shoulder = pose.Position(side == 0 ? kLeftUpperArm : kRightUpperArm);
    return shoulder + Rotate(YawZ(spineYawDeg * kDegToRad), offset);
}

Vec3 NeutralPole(float spineYawDeg, int side) {
    const float sign = side == 0 ? 1.0f : -1.0f;
    const Vec3 pole{0.10f * sign, 0.55f * sign, -1.0f};
    return Normalize(Rotate(YawZ(spineYawDeg * kDegToRad), pole));
}

float ExpectedHeadForwardError(const Pose& pose, float headYaw, float headPitch, float headRoll,
                               float spineYaw) {
    const Quat qHmd = YawZ(headYaw * kDegToRad) * PitchY(headPitch * kDegToRad) *
                      RollX(headRoll * kDegToRad);
    const Quat qSpine = YawZ(spineYaw * kDegToRad);
    const Vec3 expected = Rotate(qHmd, Rotate(qSpine, {1.0f, 0.0f, 0.0f}));
    const Vec3 actual = Rotate(pose.worldQ[kHead], {1.0f, 0.0f, 0.0f});
    return AngleBetweenDeg(actual, expected);
}

float RestLength(const Skeleton& skeleton, uint32_t a, uint32_t b) {
    return Length(skeleton.RestPosition(b) - skeleton.RestPosition(a));
}

std::string Format(const char* fmt, ...) {
    char buffer[768];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(buffer, sizeof(buffer), fmt, args);
    va_end(args);
    return buffer;
}

void AppendLine(SelfTestReport& report, const std::string& line) {
    report.lines.push_back(line);
    Log("proxypose: selftest %s", line.c_str());
}

}  // namespace

// ---------------------------------------------------------------- skeleton

bool Skeleton::Build(const BoneInput* input, uint32_t count, std::string* error) {
    armLength[0][0] = armLength[0][1] = 0.0f;
    armLength[1][0] = armLength[1][1] = 0.0f;
    restBindTranslationCm = 0.0f;
    restBindRotation = 0.0f;
    auto fail = [this, error](const char* text) {
        if (error) {
            *error = text;
        }
        bones.clear();
        order.clear();
        restWorld.clear();
        restWorldQ.clear();
        return false;
    };
    if (!input || count == 0 || count > 4096) {
        return fail("implausible joint count");
    }
    bones.assign(input, input + count);
    for (uint32_t i = 0; i < count; ++i) {
        const BoneInput& b = bones[i];
        if (b.parent < -1 || b.parent >= static_cast<int32_t>(count)) {
            return fail("parent index out of range");
        }
        if (!IsFinite(b.restT) || !IsFinite(b.restQ) || !IsFinite(b.restS) ||
            !IsFinite(b.inverseBind)) {
            return fail("non-finite rest TRS or inverse bind");
        }
        const float scale = std::sqrt(b.restQ.x * b.restQ.x + b.restQ.y * b.restQ.y +
                                      b.restQ.z * b.restQ.z + b.restQ.w * b.restQ.w);
        if (!(scale > 1e-6f)) {
            return fail("zero rest quaternion");
        }
        bones[i].restQ = Normalize(b.restQ);
    }

    // Children lists in ascending joint order, then a deterministic BFS from
    // the roots. This gives a parent-before-child order without recursion.
    std::vector<std::vector<uint32_t>> children(count);
    for (uint32_t i = 0; i < count; ++i) {
        if (bones[i].parent >= 0) {
            children[static_cast<uint32_t>(bones[i].parent)].push_back(i);
        }
    }
    order.clear();
    order.reserve(count);
    for (uint32_t i = 0; i < count; ++i) {
        if (bones[i].parent < 0) {
            order.push_back(i);
        }
    }
    if (order.empty()) {
        return fail("skeleton has no root");
    }
    for (size_t cursor = 0; cursor < order.size(); ++cursor) {
        for (uint32_t child : children[order[cursor]]) {
            order.push_back(child);
        }
    }
    if (order.size() != count) {
        return fail("skeleton hierarchy is disconnected or cyclic");
    }

    restWorld.assign(count, Mat4{});
    restWorldQ.assign(count, Quat{});
    for (uint32_t joint : order) {
        const BoneInput& b = bones[joint];
        const Mat4 local = FromTRS(b.restT, b.restQ, b.restS);
        if (b.parent < 0) {
            restWorld[joint] = local;
            restWorldQ[joint] = b.restQ;
        } else {
            const uint32_t parent = static_cast<uint32_t>(b.parent);
            restWorld[joint] = Multiply(local, restWorld[parent]);
            restWorldQ[joint] = Normalize(restWorldQ[parent] * b.restQ);
        }
    }

    restBindTranslationCm = 0.0f;
    restBindRotation = 0.0f;
    for (uint32_t joint = 0; joint < count; ++joint) {
        const Mat4 skin = Multiply(bones[joint].inverseBind, restWorld[joint]);
        restBindTranslationCm =
            std::max(restBindTranslationCm,
                     std::sqrt(skin.m[12] * skin.m[12] + skin.m[13] * skin.m[13] +
                               skin.m[14] * skin.m[14]));
        const float identity[16] = {1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f,
                                    0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f};
        for (int i = 0; i < 16; ++i) {
            restBindRotation = std::max(restBindRotation, std::fabs(skin.m[i] - identity[i]));
        }
    }
    if (!(restBindTranslationCm < 0.05f) || !(restBindRotation < 1e-3f)) {
        return fail("rest pose does not match inverse bind matrices");
    }

    armLength[0][0] = armLength[0][1] = 0.0f;
    armLength[1][0] = armLength[1][1] = 0.0f;
    if (count > kRightHand) {
        armLength[0][0] = RestLength(*this, kLeftUpperArm, kLeftForearm);
        armLength[0][1] = RestLength(*this, kLeftForearm, kLeftHand);
        armLength[1][0] = RestLength(*this, kRightUpperArm, kRightForearm);
        armLength[1][1] = RestLength(*this, kRightForearm, kRightHand);
    }
    if (error) {
        error->clear();
    }
    return true;
}

Vec3 Skeleton::RestPosition(uint32_t joint) const {
    if (joint >= restWorld.size()) {
        return {};
    }
    const Mat4& m = restWorld[joint];
    return {m.m[12], m.m[13], m.m[14]};
}

// ---------------------------------------------------------------- pose

void Pose::ResetToRest(const Skeleton& skeleton) {
    const size_t count = skeleton.bones.size();
    localQ.resize(count);
    for (size_t i = 0; i < count; ++i) {
        localQ[i] = skeleton.bones[i].restQ;
    }
    world.resize(count);
    worldQ.resize(count);
    skin.resize(count);
    normalSkin.resize(count);
    Compose(skeleton);
    BuildSkin(skeleton);
}

void Pose::Compose(const Skeleton& skeleton) {
    const size_t count = skeleton.bones.size();
    if (world.size() != count) {
        world.resize(count);
        worldQ.resize(count);
    }
    if (localQ.size() != count) {
        localQ.resize(count);
        for (size_t i = 0; i < count; ++i) {
            localQ[i] = skeleton.bones[i].restQ;
        }
    }
    for (uint32_t joint : skeleton.order) {
        const BoneInput& b = skeleton.bones[joint];
        const Mat4 local = FromTRS(b.restT, localQ[joint], b.restS);
        if (b.parent < 0) {
            world[joint] = local;
            worldQ[joint] = localQ[joint];
        } else {
            const uint32_t parent = static_cast<uint32_t>(b.parent);
            world[joint] = Multiply(local, world[parent]);
            worldQ[joint] = Normalize(worldQ[parent] * localQ[joint]);
        }
    }
}

void Pose::BuildSkin(const Skeleton& skeleton) {
    const size_t count = skeleton.bones.size();
    if (skin.size() != count) {
        skin.resize(count);
        normalSkin.resize(count);
    }
    for (size_t i = 0; i < count; ++i) {
        skin[i] = Multiply(skeleton.bones[i].inverseBind, world[i]);
        Mat4 inverse{};
        Invert3x3(skin[i], &inverse);
        normalSkin[i] = inverse;
    }
}

Vec3 Pose::Position(uint32_t joint) const {
    if (joint >= world.size()) {
        return {};
    }
    const Mat4& m = world[joint];
    return {m.m[12], m.m[13], m.m[14]};
}

Quat Pose::Rotation(uint32_t joint) const {
    if (joint >= worldQ.size()) {
        return {};
    }
    return worldQ[joint];
}

// ---------------------------------------------------------------- skinning

SkinStats SkinMesh(const Skeleton& skeleton, const Pose& pose, const VertexInput* vertices,
                   uint32_t vertexCount, Vec3* positions, Vec3* normals) {
    SkinStats stats{};
    if (!vertices || !positions || pose.skin.size() != skeleton.bones.size()) {
        return stats;
    }
    const uint32_t jointCount = skeleton.Count();
    for (uint32_t i = 0; i < vertexCount; ++i) {
        const VertexInput& v = vertices[i];
        Vec3 p{};
        Vec3 n{};
        for (int c = 0; c < 4; ++c) {
            const float w = v.weights[c];
            if (w <= 0.0f) {
                continue;
            }
            const uint32_t joint = v.joints[c];
            if (joint >= jointCount || joint >= pose.skin.size()) {
                ++stats.badJointCount;
                continue;
            }
            p = p + TransformPoint(v.position, pose.skin[joint]) * w;
            if (normals) {
                n = n + TransformNormal(v.normal, pose.normalSkin[joint]) * w;
            }
        }
        const float nlen = Length(n);
        if (normals && nlen > 1e-12f) {
            stats.maxNormalBlendDeviation =
                std::max(stats.maxNormalBlendDeviation, std::fabs(nlen - 1.0f));
            n = n * (1.0f / nlen);
            stats.maxNormalLengthError =
                std::max(stats.maxNormalLengthError, std::fabs(Length(n) - 1.0f));
        }
        if (!IsFinite(p) || (normals && !IsFinite(n))) {
            ++stats.nanCount;
        }
        positions[i] = p;
        if (normals) {
            normals[i] = n;
        }
        stats.maxDisplacementCm =
            std::max(stats.maxDisplacementCm, Length(p - v.position));
    }
    return stats;
}

// ---------------------------------------------------------------- two-bone IK

TwoBoneSolve SolveTwoBone(const Vec3& shoulder, const Vec3& target, float l1, float l2,
                          const Vec3& pole) {
    TwoBoneSolve out{};
    if (!(l1 > 0.0f) || !(l2 > 0.0f) || !IsFinite(shoulder) || !IsFinite(target) ||
        !IsFinite(pole)) {
        return out;
    }
    const Vec3 delta = target - shoulder;
    const float d0 = Length(delta);
    Vec3 direction{0.0f, 0.0f, -1.0f};
    if (d0 > 1e-6f) {
        direction = delta * (1.0f / d0);
    }

    float dMax = kMaxReachFrac * (l1 + l2);
    float dMin = std::max(kMinReachFrac * (l1 + l2), std::fabs(l1 - l2) + 0.5f);
    dMin = std::max(dMin, DAtBeta(l1, l2, kElbowMinDeg));
    dMax = std::min(dMax, DAtBeta(l1, l2, kElbowMaxDeg));
    if (dMin > dMax) {
        const float mid = 0.5f * (dMin + dMax);
        dMin = mid;
        dMax = mid;
    }
    const float d = std::clamp(d0, dMin, dMax);
    if (!(d > 1e-6f)) {
        return out;
    }

    out.clampedTarget = shoulder + direction * d;
    Vec3 p = pole - direction * Dot(pole, direction);
    float pLength = Length(p);
    if (pLength < 1e-3f) {
        p = FallbackPerp(direction);
        pLength = Length(p);
    }
    p = p * (1.0f / pLength);

    const float along = (l1 * l1 - l2 * l2 + d * d) / (2.0f * d);
    const float h = std::sqrt(std::max(0.0f, l1 * l1 - along * along));
    out.elbow = shoulder + direction * along + p * h;
    const float cosBeta = (l1 * l1 + l2 * l2 - d * d) / (2.0f * l1 * l2);
    out.betaDeg = std::acos(std::clamp(cosBeta, -1.0f, 1.0f)) * kRadToDeg;
    out.distance = d;
    out.clampCm = std::fabs(d0 - d);
    // A target exactly at the shoulder has no direction; the design rejects the
    // frame rather than guessing an elbow plane.
    out.valid = d0 > 1e-6f;
    return out;
}

ArmResult SolveArm(const Skeleton& skeleton, Pose& pose, int side, const Vec3& wristTarget,
                   const Vec3& pole, const Quat* handWorld, float wristLimitDeg) {
    ArmResult result{};
    result.side = side;
    result.target = wristTarget;
    if (side != 0 && side != 1) {
        return result;
    }
    if (skeleton.Count() <= kRightHand || pose.world.size() != skeleton.Count() ||
        pose.localQ.size() != skeleton.Count()) {
        return result;
    }
    const uint32_t upper = side == 0 ? kLeftUpperArm : kRightUpperArm;
    const uint32_t fore = side == 0 ? kLeftForearm : kRightForearm;
    const uint32_t hand = side == 0 ? kLeftHand : kRightHand;

    const Vec3 shoulder = pose.Position(upper);
    const Vec3 elbowCurrent = pose.Position(fore);
    const Vec3 wristCurrent = pose.Position(hand);
    const float l1 = Length(elbowCurrent - shoulder);
    const float l2 = Length(wristCurrent - elbowCurrent);
    const float restL1 = skeleton.armLength[side][0] > 0.0f ? skeleton.armLength[side][0]
                                                            : kRestUpperArmCm;
    const float restL2 = skeleton.armLength[side][1] > 0.0f ? skeleton.armLength[side][1]
                                                            : kRestForearmCm;
    result.shoulder = shoulder;
    result.l1 = l1;
    result.l2 = l2;
    // Read the lengths from the live pose; a 2% mismatch means the bone map or
    // scale is wrong, so refuse to stretch (§6.1).
    if (!(l1 > 0.0f) || !(l2 > 0.0f) ||
        std::fabs(l1 - restL1) / restL1 > kBoneLengthDriftLimit ||
        std::fabs(l2 - restL2) / restL2 > kBoneLengthDriftLimit) {
        return result;
    }

    const TwoBoneSolve solve = SolveTwoBone(shoulder, wristTarget, l1, l2, pole);
    result.clampedTarget = solve.clampedTarget;
    result.elbow = solve.elbow;
    result.d = solve.distance;
    result.betaDeg = solve.betaDeg;
    result.clampCm = solve.clampCm;
    result.clamped = solve.clampCm > 0.01f;
    if (!solve.valid) {
        return result;
    }

    const Vec3 yUpperCurrent = Normalize(elbowCurrent - shoulder);
    const Vec3 yForeCurrent = Normalize(wristCurrent - elbowCurrent);
    const Vec3 yUpperDesired = Normalize(solve.elbow - shoulder);
    const Vec3 yForeDesired = Normalize(solve.clampedTarget - solve.elbow);
    if (!IsFinite(yUpperDesired) || !IsFinite(yForeDesired)) {
        return result;
    }

    const Quat qUpperCurrent = pose.Rotation(upper);
    const Quat qForeCurrent = pose.Rotation(fore);
    // The export's bone local +Y is the stable elbow-hinge hint.
    const Vec3 nUpperCurrent = Normalize(Rotate(qUpperCurrent, {0.0f, 1.0f, 0.0f}));
    const Vec3 nForeCurrent = Normalize(Rotate(qForeCurrent, {0.0f, 1.0f, 0.0f}));
    Vec3 plane = Cross(yUpperDesired, yForeDesired);
    if (Length(plane) < 1e-6f) {
        plane = nUpperCurrent;
    }
    const Vec3 nDesired = Normalize(plane);

    const Quat qUpperDesired =
        MatchArmBone(qUpperCurrent, yUpperCurrent, yUpperDesired, nUpperCurrent, nDesired);
    if (!IsFinite(qUpperDesired)) {
        return result;
    }
    // Write top-down. The forearm's parent world is the new upper-arm rotation,
    // not the composed old one.
    SetWorldRotation(skeleton, pose, upper, qUpperDesired);
    const Quat qForeDesired =
        MatchArmBone(qForeCurrent, yForeCurrent, yForeDesired, nForeCurrent, nDesired);
    if (!IsFinite(qForeDesired)) {
        return result;
    }
    SetChildLocalFromWorld(pose, fore, qUpperDesired, qForeDesired);

    const Quat restHandLocal = skeleton.bones[hand].restQ;
    if (handWorld) {
        const Quat localDesired = Normalize(Conj(qForeDesired) * *handWorld);
        const float angle = AngleOf(Conj(restHandLocal) * localDesired) * kRadToDeg;
        const float limit = std::clamp(wristLimitDeg, 0.0f, 180.0f);
        if (angle > limit && angle > 1e-6f) {
            pose.localQ[hand] = Slerp(restHandLocal, localDesired, limit / angle);
        } else {
            pose.localQ[hand] = localDesired;
        }
    } else {
        // Prototype behaviour: the hand follows the forearm as a rigid unit.
        pose.localQ[hand] = restHandLocal;
    }

    pose.Compose(skeleton);

    const Vec3 shoulderAfter = pose.Position(upper);
    const Vec3 elbowAfter = pose.Position(fore);
    const Vec3 wristAfter = pose.Position(hand);
    const float l1After = Length(elbowAfter - shoulderAfter);
    const float l2After = Length(wristAfter - elbowAfter);
    result.shoulder = shoulderAfter;
    result.elbow = elbowAfter;
    result.hand = wristAfter;
    result.handErrorCm = Length(wristAfter - wristTarget);
    result.reachErrorCm = Length(wristAfter - solve.clampedTarget);
    result.upperAxisErrorDeg =
        AngleBetweenDeg(elbowAfter - shoulderAfter, solve.elbow - shoulder);
    result.forearmAxisErrorDeg =
        AngleBetweenDeg(wristAfter - elbowAfter, solve.clampedTarget - solve.elbow);
    result.lengthDriftPct =
        100.0f * std::max(std::fabs(l1After - l1) / l1, std::fabs(l2After - l2) / l2);
    result.valid = IsFinite(shoulderAfter) && IsFinite(elbowAfter) && IsFinite(wristAfter) &&
                   IsFinite(qUpperDesired) && IsFinite(qForeDesired) &&
                   std::isfinite(result.handErrorCm);
    return result;
}

// ---------------------------------------------------------------- torso/head

float ApplySpineYaw(const Skeleton& skeleton, Pose& pose, float yawDeg) {
    if (skeleton.Count() <= kChest || pose.worldQ.size() != skeleton.Count()) {
        return 0.0f;
    }
    const float yaw = std::clamp(yawDeg, -kSpineYawLimitDeg, kSpineYawLimitDeg);
    Quat parent = pose.worldQ[kHips];
    for (int i = 0; i < 4; ++i) {
        const uint32_t bone = kSpineChain[i];
        const Quat desired =
            YawZ(yaw * kSpineFractions[i] * kDegToRad) * skeleton.restWorldQ[bone];
        pose.localQ[bone] = Normalize(Conj(parent) * desired);
        parent = desired;
    }
    pose.Compose(skeleton);
    return yaw;
}

HeadResult ApplyHeadRotation(const Skeleton& skeleton, Pose& pose, const Quat& hmdBody) {
    HeadResult result{};
    if (skeleton.Count() <= kHead || pose.worldQ.size() != skeleton.Count()) {
        return result;
    }
    const Quat q = Normalize(hmdBody);
    if (!IsFinite(q)) {
        return result;
    }

    // Swing-twist about body up (+Z): q = swing * twist.
    Quat twist{0.0f, 0.0f, q.z, q.w};
    const float twistLength = std::sqrt(twist.z * twist.z + twist.w * twist.w);
    twist = twistLength > 1e-6f
                ? Quat{0.0f, 0.0f, twist.z / twistLength, twist.w / twistLength}
                : Quat{};
    float yaw = 2.0f * std::atan2(twist.z, twist.w);
    while (yaw > kPi) {
        yaw -= 2.0f * kPi;
    }
    while (yaw < -kPi) {
        yaw += 2.0f * kPi;
    }
    const float yawRequested = yaw * kRadToDeg;
    const float yawLimit = kHeadYawLimitDeg * kDegToRad;
    const float yawClamped = std::clamp(yaw, -yawLimit, yawLimit);
    result.requestedYawDeg = yawRequested;
    result.yawDeg = yawClamped * kRadToDeg;
    const Quat qYaw = YawZ(yawClamped);

    Quat swing = Normalize(q * Conj(twist));
    const float swingRequested = AngleOf(swing);
    const float swingLimit = kHeadSwingLimitDeg * kDegToRad;
    float swingAngle = swingRequested;
    if (swingAngle > swingLimit) {
        swing = ScaleRotation(swing, swingLimit / swingAngle);
        swingAngle = swingLimit;
    }
    result.swingDeg = swingAngle * kRadToDeg;
    result.clamped = std::fabs(yawRequested - result.yawDeg) > 1e-3f ||
                     swingRequested > swingLimit + 1e-4f;
    const Quat qClamped = Normalize(swing * qYaw);
    if (!IsFinite(qClamped)) {
        return result;
    }

    Quat base[7];
    for (int i = 0; i < 7; ++i) {
        base[i] = pose.worldQ[kNeckChain[i]];
    }
    Quat parent = pose.worldQ[kChest];
    for (int i = 0; i < 7; ++i) {
        const Quat partial = ScaleRotation(qClamped, kNeckFractions[i]);
        const Quat desired = Normalize(partial * base[i]);
        pose.localQ[kNeckChain[i]] = Normalize(Conj(parent) * desired);
        parent = desired;
    }
    pose.Compose(skeleton);
    result.forward = Normalize(Rotate(pose.worldQ[kHead], {1.0f, 0.0f, 0.0f}));
    result.valid = IsFinite(result.forward) && IsFinite(pose.worldQ[kHead]);
    return result;
}

HeadResult ApplyHead(const Skeleton& skeleton, Pose& pose, float yawDeg, float pitchDeg,
                     float rollDeg) {
    const Quat qHmd = YawZ(yawDeg * kDegToRad) * PitchY(pitchDeg * kDegToRad) *
                      RollX(rollDeg * kDegToRad);
    HeadResult result = ApplyHeadRotation(skeleton, pose, qHmd);
    result.requestedYawDeg = yawDeg;
    return result;
}

// ---------------------------------------------------------------- self-test

void LogLine(const char* fmt, ...) {
    char buffer[768];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(buffer, sizeof(buffer), fmt, args);
    va_end(args);
    Log("proxypose: selftest %s", buffer);
}

SelfTestReport RunSelfTest(const SelfTestAsset* asset) {
    SelfTestReport report{};
    Checker check;
    std::vector<VertexInput> syntheticMesh;
    BuildSyntheticMesh(syntheticMesh);

    // ---------------------------------------------------------- synthetic
    Skeleton synthetic;
    std::string error;
    size_t suiteStart = check.failures.size();
    if (!BuildSyntheticSkeleton(synthetic, &error)) {
        check.Check(false, "synthetic skeleton build");
        AppendLine(report, Format("synthetic build=FAIL error=%s", error.c_str()));
    } else {
        Pose restPose;
        restPose.ResetToRest(synthetic);
        restPose.BuildSkin(synthetic);
        std::vector<Vec3> restPositions(syntheticMesh.size());
        std::vector<Vec3> restNormals(syntheticMesh.size());
        const SkinStats restStats = SkinMesh(synthetic, restPose, syntheticMesh.data(),
                                             static_cast<uint32_t>(syntheticMesh.size()),
                                             restPositions.data(), restNormals.data());
        report.syntheticRestSkinCm =
            std::max(restStats.maxDisplacementCm, synthetic.restBindTranslationCm);
        check.Check(restStats.maxDisplacementCm < 1e-4f, "synthetic rest skin positions");
        check.Check(synthetic.restBindTranslationCm < 1e-4f, "synthetic rest skin matrices");
        check.Check(restStats.nanCount == 0, "synthetic rest nan");
        check.Check(restStats.maxNormalLengthError < 1e-3f, "synthetic rest normals");

        for (int side = 0; side < 2; ++side) {
            report.syntheticArmLength[side][0] = synthetic.armLength[side][0];
            report.syntheticArmLength[side][1] = synthetic.armLength[side][1];
            check.Check(std::fabs(synthetic.armLength[side][0] - kRestUpperArmCm) < 0.005f,
                        side == 0 ? "synthetic left upper arm length"
                                  : "synthetic right upper arm length");
            check.Check(std::fabs(synthetic.armLength[side][1] - kRestForearmCm) < 0.005f,
                        side == 0 ? "synthetic left forearm length"
                                  : "synthetic right forearm length");
        }

        Pose pose;
        pose.ResetToRest(synthetic);
        ApplySpineYaw(synthetic, pose, 20.0f);
        const HeadResult head = ApplyHead(synthetic, pose, 25.0f, 8.0f, 3.0f);
        check.Check(head.valid, "synthetic head valid");
        report.syntheticHeadForwardErrorDeg =
            ExpectedHeadForwardError(pose, 25.0f, 8.0f, 3.0f, 20.0f);
        check.Check(report.syntheticHeadForwardErrorDeg < 0.5f,
                    "synthetic head forward error");

        Vec3 targets[2];
        for (int side = 0; side < 2; ++side) {
            targets[side] = NeutralTarget(pose, side, 20.0f);
        }
        ArmResult arms[2];
        for (int side = 0; side < 2; ++side) {
            arms[side] = SolveArm(synthetic, pose, side, targets[side],
                                  NeutralPole(20.0f, side));
            check.Check(arms[side].valid, side == 0 ? "synthetic left arm valid"
                                                    : "synthetic right arm valid");
            check.Check(arms[side].handErrorCm < 0.01f,
                        side == 0 ? "synthetic left wrist error"
                                  : "synthetic right wrist error");
            check.Check(arms[side].lengthDriftPct < 0.1f,
                        side == 0 ? "synthetic left length drift"
                                  : "synthetic right length drift");
        }
        report.syntheticWristErrorCm =
            std::max(arms[0].handErrorCm, arms[1].handErrorCm);
        report.syntheticLengthDriftPct =
            std::max(arms[0].lengthDriftPct, arms[1].lengthDriftPct);

        std::vector<Vec3> posedPositions(syntheticMesh.size());
        std::vector<Vec3> posedNormals(syntheticMesh.size());
        pose.BuildSkin(synthetic);
        const SkinStats posedStats = SkinMesh(synthetic, pose, syntheticMesh.data(),
                                              static_cast<uint32_t>(syntheticMesh.size()),
                                              posedPositions.data(), posedNormals.data());
        report.nanCount += restStats.nanCount + posedStats.nanCount;
        check.Check(posedStats.nanCount == 0, "synthetic posed nan");
        check.Check(PoseIsFinite(pose), "synthetic pose finite");
        check.Check(posedStats.maxNormalLengthError < 1e-3f, "synthetic posed normals");
        // The wrist vertices sit on the hand bone head, so skinning must land
        // them on the IK target.
        check.Check(Length(posedPositions[0] - targets[0]) < 0.01f,
                    "synthetic left wrist skin");
        check.Check(Length(posedPositions[1] - targets[1]) < 0.01f,
                    "synthetic right wrist skin");
        uint32_t lowerVertices = 0;
        report.syntheticLowerBodyMaxCm =
            LowerBodyMaxDisplacement(syntheticMesh.data(),
                                     static_cast<uint32_t>(syntheticMesh.size()),
                                     posedPositions.data(), &lowerVertices);
        check.Check(lowerVertices >= 2, "synthetic lower body sample");
        check.Check(report.syntheticLowerBodyMaxCm < 1e-3f, "synthetic lower body untouched");

        AppendLine(report,
                   Format("synthetic rest_skin=%.7fcm bind=%.7fcm bonesL=%.5f/%.5f "
                          "bonesR=%.5f/%.5f wristL=%.7fcm wristR=%.7fcm drift=%.6f%% "
                          "head=%.4fdeg lower=%.7fcm nan=%u result=%s",
                          report.syntheticRestSkinCm, synthetic.restBindTranslationCm,
                          report.syntheticArmLength[0][0], report.syntheticArmLength[0][1],
                          report.syntheticArmLength[1][0], report.syntheticArmLength[1][1],
                          arms[0].handErrorCm, arms[1].handErrorCm,
                          report.syntheticLengthDriftPct,
                          report.syntheticHeadForwardErrorDeg,
                          report.syntheticLowerBodyMaxCm, report.nanCount,
                          check.failures.size() == suiteStart ? "PASS" : "FAIL"));
    }

    // ---------------------------------------------------------- clamps
    suiteStart = check.failures.size();
    {
        const Vec3 shoulder{0.0f, 0.0f, 0.0f};
        const TwoBoneSolve reach =
            SolveTwoBone(shoulder, {0.0f, 80.0f, 0.0f}, kRestUpperArmCm, kRestForearmCm,
                         {0.0f, 0.0f, -1.0f});
        report.reachClampCm = reach.clampCm;
        const float maxReach = kMaxReachFrac * (kRestUpperArmCm + kRestForearmCm);
        check.Check(reach.valid, "reach solve valid");
        check.Check(std::fabs(reach.distance - maxReach) < 0.02f, "reach distance clamp");
        check.Check(std::fabs(Length(reach.elbow - shoulder) - kRestUpperArmCm) < 1e-3f,
                    "reach upper length");
        check.Check(std::fabs(Length(reach.clampedTarget - reach.elbow) - kRestForearmCm) <
                        1e-3f,
                    "reach forearm length");
        check.Check(reach.clampCm > 20.0f, "reach clamp distance");
        check.Check(reach.betaDeg > 165.0f, "reach elbow near straight");

        const TwoBoneSolve crush =
            SolveTwoBone(shoulder, {0.0f, 3.7f, 0.0f}, kRestUpperArmCm, kRestForearmCm,
                         {0.0f, 0.0f, -1.0f});
        report.crushClampCm = crush.clampCm;
        report.crushElbowDeg = crush.betaDeg;
        const float minReach = std::max(kMinReachFrac * (kRestUpperArmCm + kRestForearmCm),
                                        std::fabs(kRestUpperArmCm - kRestForearmCm) + 0.5f);
        check.Check(crush.valid, "crush solve valid");
        check.Check(crush.clampCm > 0.0f, "crush clamp distance");
        check.Check(crush.distance >= minReach - 1e-3f, "crush minimum reach");
        check.Check(crush.betaDeg >= kElbowMinDeg - 0.01f, "crush elbow interior limit");
        check.Check(IsFinite(crush.elbow), "crush elbow finite");

        // Pole parallel to the shoulder-wrist axis must fall back, not NaN.
        const TwoBoneSolve degenerate =
            SolveTwoBone(shoulder, {0.0f, 40.0f, 0.0f}, kRestUpperArmCm, kRestForearmCm,
                         {0.0f, 1.0f, 0.0f});
        report.poleDegenerateErrorCm =
            std::fabs(Length(degenerate.elbow - shoulder) - kRestUpperArmCm);
        check.Check(degenerate.valid && IsFinite(degenerate.elbow), "pole degenerate finite");
        check.Check(report.poleDegenerateErrorCm < 1e-3f, "pole degenerate length");

        const Quat qCurrent{};
        const Quat matched = MatchArmBone(qCurrent, {0.0f, 1.0f, 0.0f}, {1.0f, 0.0f, 0.0f},
                                          {0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 1.0f});
        const Vec3 mapped = Rotate(matched, {0.0f, 1.0f, 0.0f});
        report.frameMatchError = Length(mapped - Vec3{1.0f, 0.0f, 0.0f});
        check.Check(report.frameMatchError < 1e-5f, "frame match direction");
        check.Check(std::fabs(std::sqrt(matched.x * matched.x + matched.y * matched.y +
                                        matched.z * matched.z + matched.w * matched.w) -
                              1.0f) < 1e-5f,
                    "frame match unit");

        // Optional grip orientation: a 120-degree wrist request must clamp to
        // the 60-degree limit without moving the wrist target.
        Pose wristPose;
        wristPose.ResetToRest(synthetic);
        const Vec3 wristTarget = NeutralTarget(wristPose, 0, 0.0f);
        const ArmResult wristBase =
            SolveArm(synthetic, wristPose, 0, wristTarget, NeutralPole(0.0f, 0));
        const Quat handWorld =
            Normalize(wristPose.worldQ[kLeftForearm] * RollX(120.0f * kDegToRad));
        const ArmResult wristClamped = SolveArm(synthetic, wristPose, 0, wristTarget,
                                                NeutralPole(0.0f, 0), &handWorld, 60.0f);
        const float wristLocalDeg = AngleOf(wristPose.localQ[kLeftHand]) * kRadToDeg;
        check.Check(wristBase.valid && wristClamped.valid, "wrist orientation valid");
        check.Check(wristClamped.handErrorCm < 0.01f, "wrist orientation target");
        check.Check(wristLocalDeg < 60.1f, "wrist limit clamp");
        check.Check(wristLocalDeg > 59.0f, "wrist limit engaged");

        AppendLine(report,
                   Format("two_bone reach_clamp=%.4fcm crush_clamp=%.4fcm elbow=%.2fdeg "
                          "pole_err=%.2ecm frame_err=%.2e wrist=%.2f/%.1f result=%s",
                          report.reachClampCm, report.crushClampCm, report.crushElbowDeg,
                          report.poleDegenerateErrorCm, report.frameMatchError,
                          wristLocalDeg, 60.0f,
                          check.failures.size() == suiteStart ? "PASS" : "FAIL"));
    }

    // ---------------------------------------------------------- head/spine clamps
    suiteStart = check.failures.size();
    if (synthetic.Count() > kHead) {
        Pose clampPose;
        clampPose.ResetToRest(synthetic);
        const HeadResult yawClamp = ApplyHead(synthetic, clampPose, 100.0f, 0.0f, 0.0f);
        report.syntheticHeadYawClampDeg = yawClamp.yawDeg;
        check.Check(yawClamp.valid, "head yaw clamp valid");
        check.Check(std::fabs(yawClamp.yawDeg - kHeadYawLimitDeg) < 0.01f,
                    "head yaw clamp");
        check.Check(yawClamp.clamped, "head yaw clamp flag");
        const Vec3 expectedForward =
            Rotate(YawZ(kHeadYawLimitDeg * kDegToRad), {1.0f, 0.0f, 0.0f});
        check.Check(AngleBetweenDeg(yawClamp.forward, expectedForward) < 0.02f,
                    "head clamped forward");

        Pose swingPose;
        swingPose.ResetToRest(synthetic);
        const HeadResult swingClamp = ApplyHead(synthetic, swingPose, 0.0f, 80.0f, 0.0f);
        check.Check(swingClamp.valid &&
                        std::fabs(swingClamp.swingDeg - kHeadSwingLimitDeg) < 0.01f,
                    "head swing clamp");

        Pose spinePose;
        spinePose.ResetToRest(synthetic);
        const float applied = ApplySpineYaw(synthetic, spinePose, 80.0f);
        report.syntheticSpineYawClampDeg = applied;
        check.Check(std::fabs(applied - kSpineYawLimitDeg) < 0.01f, "spine yaw clamp");
        const Vec3 chestForward = Rotate(spinePose.worldQ[kChest], {1.0f, 0.0f, 0.0f});
        const Vec3 chestExpected =
            Rotate(YawZ(kSpineYawLimitDeg * kDegToRad), {1.0f, 0.0f, 0.0f});
        check.Check(AngleBetweenDeg(chestForward, chestExpected) < 0.02f,
                    "spine yaw direction");
        check.Check(PoseIsFinite(spinePose), "spine clamp finite");

        AppendLine(report,
                   Format("clamps spine=%.2f/%.1f head_yaw=%.2f/%.1f head_swing=%.2f/%.1f "
                          "result=%s",
                          applied, kSpineYawLimitDeg, yawClamp.yawDeg, kHeadYawLimitDeg,
                          swingClamp.swingDeg, kHeadSwingLimitDeg,
                          check.failures.size() == suiteStart ? "PASS" : "FAIL"));
    } else {
        check.Check(false, "head clamp synthetic skeleton");
    }

    // ---------------------------------------------------------- asset
    suiteStart = check.failures.size();
    if (!asset || !asset->bones || asset->boneCount == 0 || !asset->vertices ||
        asset->vertexCount == 0) {
        AppendLine(report, "asset missing (synthetic suite only)");
    } else {
        Skeleton skeleton;
        if (!skeleton.Build(asset->bones, asset->boneCount, &error)) {
            check.Check(false, "asset skeleton build");
            AppendLine(report, Format("asset build=FAIL joints=%u error=%s",
                                      asset->boneCount, error.c_str()));
        } else {
            report.assetTested = true;
            report.assetVertices = asset->vertexCount;
            Pose restPose;
            restPose.ResetToRest(skeleton);
            restPose.BuildSkin(skeleton);
            std::vector<Vec3> restPositions(asset->vertexCount);
            std::vector<Vec3> restNormals(asset->vertexCount);
            const SkinStats restStats =
                SkinMesh(skeleton, restPose, asset->vertices, asset->vertexCount,
                         restPositions.data(), restNormals.data());
            report.assetRestSkinCm = restStats.maxDisplacementCm;
            report.nanCount += restStats.nanCount;
            check.Check(restStats.maxDisplacementCm < 0.01f, "asset rest skin");
            check.Check(restStats.maxNormalLengthError < 1e-3f, "asset rest normals");
            check.Check(restStats.badJointCount == 0, "asset joint indices");

            for (int side = 0; side < 2; ++side) {
                report.assetArmLength[side][0] = skeleton.armLength[side][0];
                report.assetArmLength[side][1] = skeleton.armLength[side][1];
                check.Check(std::fabs(skeleton.armLength[side][0] - kRestUpperArmCm) < 0.05f,
                            side == 0 ? "asset left upper arm length"
                                      : "asset right upper arm length");
                check.Check(std::fabs(skeleton.armLength[side][1] - kRestForearmCm) < 0.05f,
                            side == 0 ? "asset left forearm length"
                                      : "asset right forearm length");
            }

            Pose pose;
            pose.ResetToRest(skeleton);
            ApplySpineYaw(skeleton, pose, 20.0f);
            const HeadResult head = ApplyHead(skeleton, pose, 25.0f, 8.0f, 3.0f);
            report.assetHeadForwardErrorDeg =
                ExpectedHeadForwardError(pose, 25.0f, 8.0f, 3.0f, 20.0f);
            check.Check(head.valid, "asset head valid");
            check.Check(report.assetHeadForwardErrorDeg < 0.5f,
                        "asset head forward error");

            Vec3 targets[2];
            for (int side = 0; side < 2; ++side) {
                targets[side] = NeutralTarget(pose, side, 20.0f);
            }
            ArmResult arms[2];
            for (int side = 0; side < 2; ++side) {
                arms[side] = SolveArm(skeleton, pose, side, targets[side],
                                      NeutralPole(20.0f, side));
                check.Check(arms[side].valid, side == 0 ? "asset left arm valid"
                                                        : "asset right arm valid");
                check.Check(arms[side].handErrorCm < 0.01f,
                            side == 0 ? "asset left wrist error"
                                      : "asset right wrist error");
                check.Check(arms[side].lengthDriftPct < 0.1f,
                            side == 0 ? "asset left length drift"
                                      : "asset right length drift");
            }
            report.assetWristErrorCm = std::max(arms[0].handErrorCm, arms[1].handErrorCm);

            std::vector<Vec3> posedPositions(asset->vertexCount);
            std::vector<Vec3> posedNormals(asset->vertexCount);
            pose.BuildSkin(skeleton);
            const SkinStats posedStats =
                SkinMesh(skeleton, pose, asset->vertices, asset->vertexCount,
                         posedPositions.data(), posedNormals.data());
            report.nanCount += posedStats.nanCount;
            check.Check(posedStats.nanCount == 0, "asset posed nan");
            check.Check(PoseIsFinite(pose), "asset pose finite");
            check.Check(posedStats.maxNormalLengthError < 1e-3f, "asset posed normals");
            uint32_t lowerVertices = 0;
            report.assetLowerBodyMaxCm =
                LowerBodyMaxDisplacement(asset->vertices, asset->vertexCount,
                                         posedPositions.data(), &lowerVertices);
            check.Check(lowerVertices >= 10, "asset lower body sample");
            check.Check(report.assetLowerBodyMaxCm < 1e-3f, "asset lower body untouched");

            // CPU skin timing: BuildSkin + full position/normal skin, median of
            // 20 runs. Informational only; the gate is on correctness.
            std::vector<float> samples;
            samples.reserve(20);
            std::vector<Vec3> timedPositions(asset->vertexCount);
            std::vector<Vec3> timedNormals(asset->vertexCount);
            for (int i = 0; i < 20; ++i) {
                const auto start = std::chrono::steady_clock::now();
                pose.BuildSkin(skeleton);
                SkinMesh(skeleton, pose, asset->vertices, asset->vertexCount,
                         timedPositions.data(), timedNormals.data());
                const auto stop = std::chrono::steady_clock::now();
                samples.push_back(
                    std::chrono::duration<float, std::milli>(stop - start).count());
            }
            std::sort(samples.begin(), samples.end());
            report.assetSkinMs = samples[samples.size() / 2];

            // Full frame cost: rest reset, 20 deg spine yaw, 25/8/3 head, both
            // arm IK solves, skin matrix build and the full mesh skin.
            std::vector<float> frameSamples;
            frameSamples.reserve(20);
            for (int i = 0; i < 20; ++i) {
                const auto start = std::chrono::steady_clock::now();
                pose.ResetToRest(skeleton);
                ApplySpineYaw(skeleton, pose, 20.0f);
                ApplyHead(skeleton, pose, 25.0f, 8.0f, 3.0f);
                Vec3 frameTargets[2];
                for (int side = 0; side < 2; ++side) {
                    frameTargets[side] = NeutralTarget(pose, side, 20.0f);
                }
                for (int side = 0; side < 2; ++side) {
                    SolveArm(skeleton, pose, side, frameTargets[side],
                             NeutralPole(20.0f, side));
                }
                pose.BuildSkin(skeleton);
                SkinMesh(skeleton, pose, asset->vertices, asset->vertexCount,
                         timedPositions.data(), timedNormals.data());
                const auto stop = std::chrono::steady_clock::now();
                frameSamples.push_back(
                    std::chrono::duration<float, std::milli>(stop - start).count());
            }
            std::sort(frameSamples.begin(), frameSamples.end());
            report.assetFrameMs = frameSamples[frameSamples.size() / 2];

            AppendLine(report,
                       Format("asset lod=%u joints=%u verts=%u rest_skin=%.6fcm "
                              "bind=%.6fcm bonesL=%.5f/%.5f bonesR=%.5f/%.5f "
                              "wristL=%.6fcm wristR=%.6fcm lower=%.6fcm head=%.4fdeg "
                              "norm=%.2e nan=%u result=%s",
                              asset->lod, skeleton.Count(), asset->vertexCount,
                              report.assetRestSkinCm, skeleton.restBindTranslationCm,
                              report.assetArmLength[0][0], report.assetArmLength[0][1],
                              report.assetArmLength[1][0], report.assetArmLength[1][1],
                              arms[0].handErrorCm, arms[1].handErrorCm,
                              report.assetLowerBodyMaxCm,
                              report.assetHeadForwardErrorDeg,
                              posedStats.maxNormalBlendDeviation, report.nanCount,
                              check.failures.size() == suiteStart ? "PASS" : "FAIL"));
            // Informational only: wall-clock timings vary between runs, so they
            // are logged separately from the deterministic correctness lines.
            AppendLine(report,
                       Format("asset timing skin=%.3fms frame=%.3fms (informational)",
                              report.assetSkinMs, report.assetFrameMs));
        }
    }

    report.checks = check.checks;
    report.failures = static_cast<uint32_t>(check.failures.size());
    report.passed = check.failures.empty();
    if (!report.passed) {
        std::string failure = "failed:";
        for (size_t i = 0; i < check.failures.size() && i < 12; ++i) {
            failure += " ";
            failure += check.failures[i];
            if (i + 1 < check.failures.size() && i < 11) {
                failure += ";";
            }
        }
        AppendLine(report, failure);
    }
    AppendLine(report, Format("overall=%s checks=%u failures=%u",
                              report.passed ? "PASS" : "FAIL", report.checks,
                              report.failures));
    return report;
}
}  // namespace tsv::proxypose
