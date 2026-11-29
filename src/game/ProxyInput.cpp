#include "game/ProxyInput.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "common/Log.h"
#include "game/CameraProbe.h"
#include "game/ProxyBody.h"
#include "xr/HeadTracking.h"

namespace tsv::proxy {
namespace {

constexpr float kPi = 3.14159265358979f;
constexpr float kDegToRad = kPi / 180.0f;
constexpr float kRadToDeg = 180.0f / kPi;
constexpr float kEpsilon = 1.0e-5f;

// ------------------------------------------------------------------- math

float Clamp(float value, float low, float high) {
    return value < low ? low : (value > high ? high : value);
}

bool Finite3(const float v[3]) {
    return std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]);
}

bool Finite4(const float v[4]) {
    return std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]) &&
           std::isfinite(v[3]);
}

float Length3(const float v[3]) {
    return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
}

// Directory of the game exe, for the live tuning files.
const std::wstring& ExeDir() {
    static std::wstring dir;
    if (dir.empty()) {
        wchar_t buffer[32768]{};
        const DWORD length = GetModuleFileNameW(nullptr, buffer, ARRAYSIZE(buffer));
        if (length > 0 && length < ARRAYSIZE(buffer)) {
            dir.assign(buffer, length);
            const size_t slash = dir.find_last_of(L"\\/");
            if (slash != std::wstring::npos) {
                dir.resize(slash + 1);
            }
        }
    }
    return dir;
}

// Live asset-facing correction from body_yaw.txt (degrees, CCW about game +Z).
// This is the mesh's rest facing only; stage registration is separate. Cached
// once a second so tuning is smooth without per-latch file I/O.
float BodyYawFileDegrees() {
    static uint64_t lastCheck = 0;
    static float degrees = 0.0f;
    const uint64_t now = GetTickCount64();
    if (now - lastCheck < 1000) {
        return degrees;
    }
    lastCheck = now;

    const std::wstring path = ExeDir() + L"body_yaw.txt";
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                              nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        if (degrees != 0.0f) {
            degrees = 0.0f;
            Log("proxyinput: body_yaw.txt removed, offset 0");
        }
        return degrees;
    }
    char buffer[128]{};
    DWORD read = 0;
    ReadFile(file, buffer, sizeof(buffer) - 1, &read, nullptr);
    CloseHandle(file);

    char* end = nullptr;
    const float parsed = std::strtof(buffer, &end);
    if (end == buffer || !std::isfinite(parsed)) {
        return degrees;
    }
    float wrapped = parsed;
    while (wrapped > 180.0f) wrapped -= 360.0f;
    while (wrapped < -180.0f) wrapped += 360.0f;
    if (std::fabs(wrapped - degrees) > 0.01f) {
        degrees = wrapped;
        Log("proxyinput: body_yaw.txt = %.1f deg", degrees);
    }
    return degrees;
}

float Dot3(const float a[3], const float b[3]) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

void Cross3(const float a[3], const float b[3], float out[3]) {
    out[0] = a[1] * b[2] - a[2] * b[1];
    out[1] = a[2] * b[0] - a[0] * b[2];
    out[2] = a[0] * b[1] - a[1] * b[0];
}

// Returns the length of `in`; `out` is zero when the vector is degenerate.
float Normalize3(const float in[3], float out[3]) {
    const float length = Length3(in);
    if (length < kEpsilon || !std::isfinite(length)) {
        out[0] = out[1] = out[2] = 0.0f;
        return 0.0f;
    }
    out[0] = in[0] / length;
    out[1] = in[1] / length;
    out[2] = in[2] / length;
    return length;
}

// Quaternions are (x, y, z, w), active, right-handed; q1 * q2 applies q2 first.
void QuatNormalize(const float in[4], float out[4]) {
    const float length = std::sqrt(in[0] * in[0] + in[1] * in[1] + in[2] * in[2] +
                                   in[3] * in[3]);
    if (length < kEpsilon || !std::isfinite(length)) {
        out[0] = out[1] = out[2] = 0.0f;
        out[3] = 1.0f;
        return;
    }
    out[0] = in[0] / length;
    out[1] = in[1] / length;
    out[2] = in[2] / length;
    out[3] = in[3] / length;
}

void QuatMultiply(const float a[4], const float b[4], float out[4]) {
    const float x = a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1];
    const float y = a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0];
    const float z = a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3];
    const float w = a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2];
    out[0] = x;
    out[1] = y;
    out[2] = z;
    out[3] = w;
}

void QuatConjugate(const float q[4], float out[4]) {
    out[0] = -q[0];
    out[1] = -q[1];
    out[2] = -q[2];
    out[3] = q[3];
}

void QuatRotate(const float q[4], const float v[3], float out[3]) {
    const float tx = 2.0f * (q[1] * v[2] - q[2] * v[1]);
    const float ty = 2.0f * (q[2] * v[0] - q[0] * v[2]);
    const float tz = 2.0f * (q[0] * v[1] - q[1] * v[0]);
    out[0] = v[0] + q[3] * tx + (q[1] * tz - q[2] * ty);
    out[1] = v[1] + q[3] * ty + (q[2] * tx - q[0] * tz);
    out[2] = v[2] + q[3] * tz + (q[0] * ty - q[1] * tx);
}

void QuatFromAxisAngle(const float axis[3], float radians, float out[4]) {
    const float half = 0.5f * radians;
    const float s = std::sin(half);
    out[0] = axis[0] * s;
    out[1] = axis[1] * s;
    out[2] = axis[2] * s;
    out[3] = std::cos(half);
}

// Quaternion rotating local +X to `right`, +Y to `up`, +Z to `backward`.
// The three vectors are the columns of the active rotation matrix, so they
// must form a proper right-handed frame (right x up = backward); passing a
// view-forward third vector would build a reflection, not a rotation.
void QuatFromBasis(const float right[3], const float up[3], const float backward[3],
                   float out[4]) {
    const float m00 = right[0];
    const float m01 = up[0];
    const float m02 = backward[0];
    const float m10 = right[1];
    const float m11 = up[1];
    const float m12 = backward[1];
    const float m20 = right[2];
    const float m21 = up[2];
    const float m22 = backward[2];
    const float trace = m00 + m11 + m22;
    if (trace > 0.0f) {
        const float s = std::sqrt(trace + 1.0f) * 2.0f;
        out[3] = 0.25f * s;
        out[0] = (m21 - m12) / s;
        out[1] = (m02 - m20) / s;
        out[2] = (m10 - m01) / s;
    } else if (m00 > m11 && m00 > m22) {
        const float s = std::sqrt(1.0f + m00 - m11 - m22) * 2.0f;
        out[3] = (m21 - m12) / s;
        out[0] = 0.25f * s;
        out[1] = (m01 + m10) / s;
        out[2] = (m02 + m20) / s;
    } else if (m11 > m22) {
        const float s = std::sqrt(1.0f + m11 - m00 - m22) * 2.0f;
        out[3] = (m02 - m20) / s;
        out[0] = (m01 + m10) / s;
        out[1] = 0.25f * s;
        out[2] = (m12 + m21) / s;
    } else {
        const float s = std::sqrt(1.0f + m22 - m00 - m11) * 2.0f;
        out[3] = (m10 - m01) / s;
        out[0] = (m02 + m20) / s;
        out[1] = (m12 + m21) / s;
        out[2] = 0.25f * s;
    }
    QuatNormalize(out, out);
}

// Row-vector 4x4, row-major storage: v' = v * M, translation in row 3.
void MatIdentity(float m[16]) {
    std::memset(m, 0, sizeof(float) * 16);
    m[0] = m[5] = m[10] = m[15] = 1.0f;
}

void MatMultiply(const float a[16], const float b[16], float out[16]) {
    float result[16]{};
    for (int row = 0; row < 4; ++row) {
        for (int column = 0; column < 4; ++column) {
            float sum = 0.0f;
            for (int k = 0; k < 4; ++k) {
                sum += a[row * 4 + k] * b[k * 4 + column];
            }
            result[row * 4 + column] = sum;
        }
    }
    std::memcpy(out, result, sizeof(result));
}

void MatFromQuatTranslation(const float q[4], const float translation[3], float m[16]) {
    const float x = q[0];
    const float y = q[1];
    const float z = q[2];
    const float w = q[3];
    const float xx = x * x;
    const float yy = y * y;
    const float zz = z * z;
    const float xy = x * y;
    const float xz = x * z;
    const float yz = y * z;
    const float wx = w * x;
    const float wy = w * y;
    const float wz = w * z;
    m[0] = 1.0f - 2.0f * (yy + zz);
    m[1] = 2.0f * (xy + wz);
    m[2] = 2.0f * (xz - wy);
    m[3] = 0.0f;
    m[4] = 2.0f * (xy - wz);
    m[5] = 1.0f - 2.0f * (xx + zz);
    m[6] = 2.0f * (yz + wx);
    m[7] = 0.0f;
    m[8] = 2.0f * (xz + wy);
    m[9] = 2.0f * (yz - wx);
    m[10] = 1.0f - 2.0f * (xx + yy);
    m[11] = 0.0f;
    m[12] = translation[0];
    m[13] = translation[1];
    m[14] = translation[2];
    m[15] = 1.0f;
}

void TransformVector(const float m[16], const float v[3], float out[3]) {
    out[0] = v[0] * m[0] + v[1] * m[4] + v[2] * m[8];
    out[1] = v[0] * m[1] + v[1] * m[5] + v[2] * m[9];
    out[2] = v[0] * m[2] + v[1] * m[6] + v[2] * m[10];
}

void TransformPoint(const float m[16], const float v[3], float out[3]) {
    out[0] = v[0] * m[0] + v[1] * m[4] + v[2] * m[8] + m[12];
    out[1] = v[0] * m[1] + v[1] * m[5] + v[2] * m[9] + m[13];
    out[2] = v[0] * m[2] + v[1] * m[6] + v[2] * m[10] + m[14];
}

void MatRigidInverse(const float m[16], float out[16]) {
    float result[16]{};
    result[0] = m[0];
    result[1] = m[4];
    result[2] = m[8];
    result[4] = m[1];
    result[5] = m[5];
    result[6] = m[9];
    result[8] = m[2];
    result[9] = m[6];
    result[10] = m[10];
    result[15] = 1.0f;
    const float t[3] = {m[12], m[13], m[14]};
    float rotated[3]{};
    TransformVector(result, t, rotated);
    result[12] = -rotated[0];
    result[13] = -rotated[1];
    result[14] = -rotated[2];
    std::memcpy(out, result, sizeof(result));
}

// OpenXR stage metres (+X right, +Y up, -Z forward) to game cm axes
// (+X forward, +Y left, +Z up). A pure rotation, determinant +1.
void StageDirectionToGame(const float in[3], float out[3]) {
    out[0] = -in[2];
    out[1] = -in[0];
    out[2] = in[1];
}

float WrapDegrees(float degrees) {
    while (degrees > 180.0f) {
        degrees -= 360.0f;
    }
    while (degrees < -180.0f) {
        degrees += 360.0f;
    }
    return degrees;
}

bool YawFromForward(const float forward[3], float* degrees) {
    const float horizontal = std::sqrt(forward[0] * forward[0] + forward[1] * forward[1]);
    if (horizontal < 0.02f) {
        return false;
    }
    *degrees = std::atan2(forward[1], forward[0]) * kRadToDeg;
    return true;
}

// Rebuilds a proper right-handed camera frame. `forward` is up x right, so it
// points where the camera looks when the third triple is view-forward.
// viewSign reports which triple was supplied (+1 forward, -1 backward).
bool ProperBasis(const float rightIn[3], const float upIn[3], const float viewIn[3],
                 float right[3], float up[3], float forward[3], float* viewSign) {
    if (!Finite3(rightIn) || !Finite3(upIn) || !Finite3(viewIn)) {
        return false;
    }
    if (Normalize3(rightIn, right) < kEpsilon) {
        return false;
    }
    const float projection = Dot3(right, upIn);
    const float orthogonalUp[3] = {upIn[0] - right[0] * projection,
                                   upIn[1] - right[1] * projection,
                                   upIn[2] - right[2] * projection};
    if (Normalize3(orthogonalUp, up) < kEpsilon) {
        return false;
    }
    Cross3(up, right, forward);
    float view[3]{};
    const bool haveView = Normalize3(viewIn, view) > kEpsilon;
    if (viewSign) {
        *viewSign = haveView ? Dot3(forward, view) : 0.0f;
    }
    return true;
}

// Rotation from OpenXR stage axes to game axes, built from basis images.
void StageToGameQuat(float out[4]) {
    const float right[3] = {0.0f, -1.0f, 0.0f};    // stage +X -> game -Y
    const float up[3] = {0.0f, 0.0f, 1.0f};        // stage +Y -> game +Z
    const float backward[3] = {-1.0f, 0.0f, 0.0f}; // stage +Z -> game -X
    QuatFromBasis(right, up, backward, out);
}

struct RawInput {
    uint64_t tickMs = 0;
    bool eyeValid = false;
    float eyeRight[3] = {};
    float eyeUp[3] = {};
    float eyeView[3] = {};
    float eyePosition[3] = {};
    uint64_t eyeTickMs = 0;
    bool paletteValid = false;
    float paletteRight[3] = {};
    float paletteUp[3] = {};
    float paletteView[3] = {};
    float palettePosition[3] = {};
    uint64_t paletteTickMs = 0;
    bool hmdValid = false;
    float hmdStageCm[3] = {};
    float hmdOrientation[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    uint64_t hmdTickMs = 0;
    bool gripValid[2] = {false, false};
    float gripStageCm[2][3] = {};
    float gripOrientation[2][4] = {{0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}};
    uint64_t gripTickMs[2] = {0, 0};
};

struct LatchState {
    bool haveYaw = false;
    float yawDeg = 0.0f;
    bool haveCameraAnchor = false;
    float cameraEye[3] = {};
    bool haveHmdAtLoss = false;
    float hmdAtLoss[3] = {};
    // Stage position of the HMD at the moment the stage registration was taken.
    // The stage->game translation uses THIS, not the live HMD, so physical
    // room-scale movement does not drag the world/body with it.
    bool haveHmdOrigin = false;
    float hmdOrigin[3] = {};
    // Stage registration: the yaw that makes the player's physical forward map
    // to Jin's camera forward. Without it stage +X is assumed to be Jin forward.
    bool haveRegistration = false;
    float registrationYawDeg = 0.0f;
    // Camera anchor of the previous latch. Teleports are detected from the
    // per-latch step, never from the distance walked since registration.
    float lastEye[3] = {};
    uint64_t lastRegistrationLogMs = 0;
    AnchorSource lastSource = AnchorSource::None;
    uint64_t lastTickMs = 0;
    uint64_t lastEpoch = 0;
    uint32_t sequence = 0;
};

LatchState g_state;

bool Fresh(uint64_t now, uint64_t then) {
    if (then == 0 || now < then) {
        return false;
    }
    return static_cast<float>(now - then) <= kStalePoseMs;
}

bool PlausiblePosition(const float position[3]) {
    if (!Finite3(position)) {
        return false;
    }
    for (int i = 0; i < 3; ++i) {
        if (std::fabs(position[i]) > kMaxAnchorCoordinateCm) {
            return false;
        }
    }
    return true;
}

// The whole per-frame computation. Reads only `raw` and `state`; writes `out`
// and the low-pass/anchor history in `state`.
bool Latch(const RawInput& raw, float dt, LatchState& state, InputSnapshot* out) {
    // A focus regain (desktop/headset round-trip, recenter) invalidates the XR
    // tracking origin. Drop the cached stage origin and HMD-at-loss point so the
    // placement re-registers without snapping the body: yaw and camera body
    // position are deliberately kept. Fresh() rejects stale poses until the
    // session publishes new ones.
    const uint64_t epoch = xr::SessionEpoch();
    if (state.lastEpoch != epoch) {
        state.haveHmdOrigin = false;
        state.haveHmdAtLoss = false;
        state.haveRegistration = false;
        Log("proxyinput: xr epoch -> %llu (re-anchor)",
            static_cast<unsigned long long>(epoch));
    }
    state.lastEpoch = epoch;

    *out = InputSnapshot{};
    MatIdentity(out->bodyToWorld);
    MatIdentity(out->stageToBody);
    out->tickMs = raw.tickMs;
    out->sequence = ++state.sequence;
    out->dt = dt;

    float qA[4]{};
    StageToGameQuat(qA);

    // 1. HMD: present, fresh and with a usable quaternion.
    bool hmdTracked = raw.hmdValid && Fresh(raw.tickMs, raw.hmdTickMs) &&
                      Finite3(raw.hmdStageCm) && Finite4(raw.hmdOrientation);
    float qHmd[4]{};
    if (hmdTracked) {
        const float qLength = std::sqrt(raw.hmdOrientation[0] * raw.hmdOrientation[0] +
                                        raw.hmdOrientation[1] * raw.hmdOrientation[1] +
                                        raw.hmdOrientation[2] * raw.hmdOrientation[2] +
                                        raw.hmdOrientation[3] * raw.hmdOrientation[3]);
        hmdTracked = qLength > kEpsilon && std::isfinite(qLength);
        if (hmdTracked) {
            QuatNormalize(raw.hmdOrientation, qHmd);
        }
    }
    out->hmdValid = hmdTracked;
    if (hmdTracked) {
        std::memcpy(out->hmdStageCm, raw.hmdStageCm, sizeof(out->hmdStageCm));
    }

    // HMD orientation in game space, then in body space (XR convention).
    float qHmdGame[4]{};
    if (hmdTracked) {
        float conjugateA[4]{};
        QuatConjugate(qA, conjugateA);
        float temporary[4]{};
        QuatMultiply(qA, qHmd, temporary);
        QuatMultiply(temporary, conjugateA, qHmdGame);
    }

    // 2. Head anchor source, in priority order.
    float right[3] = {0.0f, 0.0f, 0.0f};
    float up[3] = {0.0f, 0.0f, 0.0f};
    float forward[3] = {0.0f, 0.0f, 0.0f};
    float eyePosition[3] = {0.0f, 0.0f, 0.0f};
    AnchorSource source = AnchorSource::None;
    float viewSign = 0.0f;

    if (raw.eyeValid && Fresh(raw.tickMs, raw.eyeTickMs) &&
        PlausiblePosition(raw.eyePosition) &&
        ProperBasis(raw.eyeRight, raw.eyeUp, raw.eyeView, right, up, forward, &viewSign)) {
        source = AnchorSource::CameraPose;
        std::memcpy(eyePosition, raw.eyePosition, sizeof(eyePosition));
        state.haveCameraAnchor = true;
        std::memcpy(state.cameraEye, eyePosition, sizeof(eyePosition));
        state.haveHmdAtLoss = false;
    } else if (raw.paletteValid && Fresh(raw.tickMs, raw.paletteTickMs) &&
               PlausiblePosition(raw.palettePosition) &&
               ProperBasis(raw.paletteRight, raw.paletteUp, raw.paletteView, right, up,
                           forward, &viewSign)) {
        source = AnchorSource::CameraMatrix;
        std::memcpy(eyePosition, raw.palettePosition, sizeof(eyePosition));
        state.haveCameraAnchor = true;
        std::memcpy(state.cameraEye, eyePosition, sizeof(eyePosition));
        state.haveHmdAtLoss = false;
    } else if (hmdTracked) {
        source = AnchorSource::HmdOnly;
        const float localRight[3] = {1.0f, 0.0f, 0.0f};
        const float localUp[3] = {0.0f, 1.0f, 0.0f};
        const float localForward[3] = {0.0f, 0.0f, -1.0f};
        float gameRight[3]{};
        float gameUp[3]{};
        float gameForward[3]{};
        QuatRotate(qHmdGame, localRight, gameRight);
        QuatRotate(qHmdGame, localUp, gameUp);
        QuatRotate(qHmdGame, localForward, gameForward);
        ProperBasis(gameRight, gameUp, gameForward, right, up, forward, &viewSign);

        float hmdGamePosition[3]{};
        StageDirectionToGame(raw.hmdStageCm, hmdGamePosition);
        if (state.haveCameraAnchor) {
            if (!state.haveHmdAtLoss) {
                std::memcpy(state.hmdAtLoss, hmdGamePosition, sizeof(hmdGamePosition));
                state.haveHmdAtLoss = true;
            }
            for (int i = 0; i < 3; ++i) {
                eyePosition[i] =
                    state.cameraEye[i] + (hmdGamePosition[i] - state.hmdAtLoss[i]);
            }
        } else {
            // No camera has ever been seen: stand the body on the stage floor at
            // the calibrated eye height. Debug only (docs/PROXY-BODY-PLAN.md §5.1).
            eyePosition[0] = hmdGamePosition[0];
            eyePosition[1] = hmdGamePosition[1];
            eyePosition[2] = kEyeHeightCm;
        }
    }

    const bool anchorUsable = source != AnchorSource::None && Finite3(eyePosition);
    if (anchorUsable) {
        out->anchor.source = source;
        out->anchor.valid = true;
        out->anchor.held = source == AnchorSource::HmdOnly && state.haveCameraAnchor;
        out->anchor.viewSign = viewSign;
        out->anchor.eye.valid = true;
        std::memcpy(out->anchor.eye.position, eyePosition, sizeof(eyePosition));
        const float backward[3] = {-forward[0], -forward[1], -forward[2]};
        QuatFromBasis(right, up, backward, out->anchor.eye.orientation);

        // 2b. Stage registration and stage->game rotation. It must be known
        // before the body yaw because the torso follows the physical HMD heading
        // mapped through the registration, not the game camera's base yaw.
        const float zAxis[3] = {0.0f, 0.0f, 1.0f};
        const float localForward[3] = {0.0f, 0.0f, -1.0f};
        float hmdForwardStage[3]{};
        if (hmdTracked) {
            QuatRotate(qHmd, localForward, hmdForwardStage);
        }
        const bool cameraSource = source != AnchorSource::HmdOnly;
        // Compare only within one source: the pose path and the palette camera
        // sit at different positions, so a source switch is not a teleport.
        bool teleported = false;
        if (state.haveRegistration && cameraSource && state.lastSource == source) {
            const float dx = eyePosition[0] - state.lastEye[0];
            const float dy = eyePosition[1] - state.lastEye[1];
            const float dz = eyePosition[2] - state.lastEye[2];
            teleported = dx * dx + dy * dy + dz * dz > kTeleportStepCm * kTeleportStepCm;
        }
        if (cameraSource) {
            std::memcpy(state.lastEye, eyePosition, sizeof(state.lastEye));
        }
        if ((!state.haveRegistration || teleported) && hmdTracked && cameraSource) {
            float hmdForwardGame[3]{};
            StageDirectionToGame(hmdForwardStage, hmdForwardGame);
            const float beta = std::atan2(hmdForwardGame[1], hmdForwardGame[0]) * kRadToDeg;
            const float theta = std::atan2(forward[1], forward[0]) * kRadToDeg;
            const float registration = WrapDegrees(theta - beta);
            if (teleported && state.haveYaw) {
                // Carry the body yaw with the registration so the heading drawn
                // in stage space (yaw - registration) does not snap.
                state.yawDeg = WrapDegrees(
                    state.yawDeg + WrapDegrees(registration - state.registrationYawDeg));
            }
            state.registrationYawDeg = registration;
            state.haveRegistration = true;
            if (state.lastRegistrationLogMs == 0 ||
                raw.tickMs - state.lastRegistrationLogMs >= 1000) {
                state.lastRegistrationLogMs = raw.tickMs;
                Log("proxyinput: stage registration yaw=%.1f deg (camera=%.1f hmd=%.1f "
                    "teleport=%d)",
                    state.registrationYawDeg, theta, beta, teleported ? 1 : 0);
            }
        }
        float qStage[4]{};
        if (state.haveRegistration) {
            float qRegistration[4]{};
            QuatFromAxisAngle(zAxis, state.registrationYawDeg * kDegToRad, qRegistration);
            QuatMultiply(qRegistration, qA, qStage);  // apply qA, then the yaw
            out->registrationYawDeg = state.registrationYawDeg;
        } else {
            std::memcpy(qStage, qA, sizeof(qStage));
        }

        // 3. Body yaw: the torso does not follow every head turn. It holds inside
        // a dead zone and turns toward the aim only when the head moves beyond it
        // (shortest arc, bounded step, low-passed).
        float targetYaw = state.yawDeg;
        bool haveTarget = false;
        if (hmdTracked && state.haveRegistration) {
            // The torso follows the PHYSICAL heading, mapped into game axes by the
            // stage registration. The game camera's base yaw is not the player's
            // heading (HMD yaw is injected downstream), which is why using it made
            // the body ignore in-place turns.
            float hmdForwardGame[3]{};
            QuatRotate(qStage, hmdForwardStage, hmdForwardGame);
            targetYaw = std::atan2(hmdForwardGame[1], hmdForwardGame[0]) * kRadToDeg;
            haveTarget = true;
        } else if (YawFromForward(forward, &targetYaw)) {
            haveTarget = true;
        }
        float yaw = state.yawDeg;
        bool yawClamped = false;
        if (!state.haveYaw) {
            if (haveTarget) {
                yaw = targetYaw;
                state.haveYaw = true;
            }
        } else if (haveTarget) {
            const float delta = WrapDegrees(targetYaw - state.yawDeg);
            if (std::fabs(delta) > kBodyYawDeadzoneDegrees) {
                // Move toward the aim, stopping at the dead-zone edge.
                const float goal = WrapDegrees(
                    targetYaw - (delta > 0.0f ? kBodyYawDeadzoneDegrees : -kBodyYawDeadzoneDegrees));
                float step = WrapDegrees(goal - state.yawDeg);
                if (std::fabs(step) > kMaxAnchorYawStepDegrees) {
                    step = step > 0.0f ? kMaxAnchorYawStepDegrees : -kMaxAnchorYawStepDegrees;
                    yawClamped = true;
                }
                float alpha = 0.0f;
                if (dt > 0.0f) {
                    alpha = 1.0f - std::exp(-dt / kAnchorYawTimeConstantSeconds);
                    alpha = Clamp(alpha, 0.0f, 1.0f);
                }
                yaw = WrapDegrees(state.yawDeg + step * alpha);
            }
        }
        state.yawDeg = yaw;
        out->anchor.yawDeg = yaw;
        out->anchor.targetYawDeg = targetYaw;
        out->anchor.bodyYawDeg =
            WrapDegrees(yaw + kBodyYawOffsetDeg + BodyYawFileDegrees());
        out->anchor.yawClamped = yawClamped;

        // 4. Rest offsets: hips/spine/chest relative to the head anchor.
        const RestPose rest = RestPoseSnapshot();
        out->anchor.restFromAsset = rest.valid;
        const float yawRadians = out->anchor.bodyYawDeg * kDegToRad;
        float qBody[4]{};
        QuatFromAxisAngle(zAxis, yawRadians, qBody);
        float rotatedHead[3]{};
        QuatRotate(qBody, rest.head, rotatedHead);
        const float origin[3] = {eyePosition[0] - rotatedHead[0],
                                 eyePosition[1] - rotatedHead[1],
                                 eyePosition[2] - rotatedHead[2]};
        std::memcpy(out->anchor.ground, origin, sizeof(origin));
        MatFromQuatTranslation(qBody, origin, out->bodyToWorld);
        TransformPoint(out->bodyToWorld, rest.hips, out->anchor.hips);
        TransformPoint(out->bodyToWorld, rest.spine, out->anchor.spine);
        TransformPoint(out->bodyToWorld, rest.chest, out->anchor.chest);

        // 5. Stage placement: the current HMD maps to the eye anchor (translation
        // only placement, so grips do not inherit head pitch/roll). The
        // registration translation is taken from the HMD pose captured when the
        // camera anchor was established, NOT the live HMD: physical room-scale
        // movement must move the head inside the body, not the whole world.
        if (!state.haveHmdOrigin || state.lastSource != source ||
            source == AnchorSource::HmdOnly) {
            std::memcpy(state.hmdOrigin, raw.hmdStageCm, sizeof(state.hmdOrigin));
            state.haveHmdOrigin = true;
        }
        state.lastSource = source;
        // Live-HMD policy: the LIVE HMD stage pose maps exactly onto the current
        // eye anchor through the registered rotation qStage. Using the frozen
        // H0 here (or only the axis permutation) omits the registration pivot and
        // splits the IK frame from the render frame (docs/REVIEW-VRIK-2.md §1.2).
        float hmdGamePosition[3]{};
        QuatRotate(qStage, raw.hmdStageCm, hmdGamePosition);
        const float stageTranslation[3] = {eyePosition[0] - hmdGamePosition[0],
                                           eyePosition[1] - hmdGamePosition[1],
                                           eyePosition[2] - hmdGamePosition[2]};
        float stageToWorld[16]{};
        MatFromQuatTranslation(qStage, stageTranslation, stageToWorld);
        float worldToBody[16]{};
        MatRigidInverse(out->bodyToWorld, worldToBody);
        MatMultiply(stageToWorld, worldToBody, out->stageToBody);
        std::memcpy(out->stageToWorld, stageToWorld, sizeof(stageToWorld));

        if (hmdTracked) {
            TransformPoint(stageToWorld, raw.hmdStageCm, out->hmdWorld.position);
            TransformPoint(out->stageToBody, raw.hmdStageCm, out->hmdBody.position);
            QuatConjugate(qBody, out->hmdBody.orientation);
            float temporary[4]{};
            QuatMultiply(out->hmdBody.orientation, qHmdGame, temporary);
            std::memcpy(out->hmdBody.orientation, temporary, sizeof(temporary));
            std::memcpy(out->hmdWorld.orientation, qHmdGame, sizeof(qHmdGame));
            out->hmdBody.valid = true;
            out->hmdWorld.valid = true;
        }

        // 6. Controller grips (already centimetres from RawInput).
        for (int hand = 0; hand < 2; ++hand) {
            const bool gripTracked = raw.gripValid[hand] &&
                                     Fresh(raw.tickMs, raw.gripTickMs[hand]) &&
                                     Finite3(raw.gripStageCm[hand]) &&
                                     Finite4(raw.gripOrientation[hand]);
            out->gripValid[hand] = gripTracked;
            if (!gripTracked) {
                continue;
            }
            float qGrip[4]{};
            QuatNormalize(raw.gripOrientation[hand], qGrip);
            float qGripGame[4]{};
            float conjugateStage[4]{};
            QuatConjugate(qStage, conjugateStage);
            float temporary[4]{};
            QuatMultiply(qStage, qGrip, temporary);
            QuatMultiply(temporary, conjugateStage, qGripGame);
            QuatConjugate(qBody, out->gripBody[hand].orientation);
            QuatMultiply(out->gripBody[hand].orientation, qGripGame, temporary);
            std::memcpy(out->gripBody[hand].orientation, temporary, sizeof(temporary));
            std::memcpy(out->gripWorld[hand].orientation, qGripGame, sizeof(qGripGame));
            // Body-space grip: stageToBody already carries the anchor, the
            // filtered body yaw and the asset offset, so the hand target shares
            // the skeleton/torso frame instead of being added in game axes.
            TransformPoint(out->stageToBody, raw.gripStageCm[hand],
                           out->gripBody[hand].position);
            TransformPoint(stageToWorld, raw.gripStageCm[hand],
                           out->gripWorld[hand].position);
            out->gripBody[hand].valid = true;
            out->gripWorld[hand].valid = true;
        }
    }

    out->valid = out->anchor.valid && out->hmdValid;
    return out->valid;
}

// --------------------------------------------------------------- publishing

std::atomic<uint32_t> g_latestSeq{0};
InputSnapshot g_latest;
std::atomic<bool> g_selfTestRun{false};
std::atomic<bool> g_selfTestPassed{false};

void PublishLatest(const InputSnapshot& snapshot) {
    g_latestSeq.fetch_add(1, std::memory_order_acq_rel);
    g_latest = snapshot;
    g_latestSeq.fetch_add(1, std::memory_order_acq_rel);
}

// ------------------------------------------------------------------- tests

struct TestContext {
    int checks = 0;
    int failures = 0;
    float worstCm = 0.0f;
};

void Check(TestContext* context, bool condition, const char* name) {
    ++context->checks;
    if (!condition) {
        ++context->failures;
        Log("proxyinput: selftest FAIL %s", name);
    }
}

void CheckNear(TestContext* context, const char* name, float actual, float expected,
               float tolerance) {
    const float error = std::fabs(actual - expected);
    if (error > context->worstCm) {
        context->worstCm = error;
    }
    ++context->checks;
    if (!(error <= tolerance)) {
        ++context->failures;
        Log("proxyinput: selftest FAIL %s actual=%.6f expected=%.6f err=%.6f", name,
            actual, expected, error);
    }
}

void MakeEyePose(float yawDegrees, const float position[3], RawInput* raw) {
    const float yaw = yawDegrees * kDegToRad;
    const float c = std::cos(yaw);
    const float s = std::sin(yaw);
    // Proper frame for a yaw about +Z: forward = (cos, sin, 0), up = +Z and
    // right = forward x up.
    raw->eyeRight[0] = s;
    raw->eyeRight[1] = -c;
    raw->eyeRight[2] = 0.0f;
    raw->eyeUp[0] = 0.0f;
    raw->eyeUp[1] = 0.0f;
    raw->eyeUp[2] = 1.0f;
    raw->eyeView[0] = c;
    raw->eyeView[1] = s;
    raw->eyeView[2] = 0.0f;
    std::memcpy(raw->eyePosition, position, sizeof(raw->eyePosition));
    raw->eyeValid = true;
    raw->eyeTickMs = raw->tickMs;
}

}  // namespace

const char* AnchorSourceName(AnchorSource source) {
    switch (source) {
        case AnchorSource::CameraPose:
            return "camera-pose";
        case AnchorSource::CameraMatrix:
            return "camera-matrix";
        case AnchorSource::HmdOnly:
            return "hmd";
        case AnchorSource::None:
        default:
            return "none";
    }
}

bool Snapshot(InputSnapshot* out) {
    if (!out) {
        return false;
    }
    SelfTest();

    RawInput raw;
    raw.tickMs = GetTickCount64();

    float position[3]{};
    float orientation[4]{};
    raw.hmdValid = xr::HeadPose(position, orientation);
    raw.hmdTickMs = xr::HeadPoseTickMs();
    for (int i = 0; i < 3; ++i) {
        raw.hmdStageCm[i] = position[i] * kMetresToCentimetres;
    }
    std::memcpy(raw.hmdOrientation, orientation, sizeof(orientation));

    for (int hand = 0; hand < 2; ++hand) {
        float handPosition[3]{};
        float handOrientation[4]{};
        raw.gripValid[hand] = xr::HandPose(hand, handPosition, handOrientation);
        raw.gripTickMs[hand] = xr::HandPoseTickMs(hand);
        for (int i = 0; i < 3; ++i) {
            raw.gripStageCm[hand][i] = handPosition[i] * kMetresToCentimetres;
        }
        std::memcpy(raw.gripOrientation[hand], handOrientation, sizeof(handOrientation));
    }

    camera::EyePose eye{};
    raw.eyeValid = camera::GetEyePose(&eye);
    if (raw.eyeValid) {
        std::memcpy(raw.eyeRight, eye.right, sizeof(eye.right));
        std::memcpy(raw.eyeUp, eye.up, sizeof(eye.up));
        std::memcpy(raw.eyeView, eye.view, sizeof(eye.view));
        std::memcpy(raw.eyePosition, eye.position, sizeof(eye.position));
        raw.eyeTickMs = eye.tickMs;
    }

    camera::Snapshot palette{};
    raw.paletteValid = camera::GetSnapshot(&palette);
    if (raw.paletteValid) {
        std::memcpy(raw.paletteRight, palette.right, sizeof(palette.right));
        std::memcpy(raw.paletteUp, palette.up, sizeof(palette.up));
        std::memcpy(raw.paletteView, palette.forward, sizeof(palette.forward));
        std::memcpy(raw.palettePosition, palette.position, sizeof(palette.position));
        raw.paletteTickMs = palette.tickMs;
    }

    float dt = 0.0f;
    if (g_state.lastTickMs != 0 && raw.tickMs > g_state.lastTickMs) {
        dt = static_cast<float>(raw.tickMs - g_state.lastTickMs) / 1000.0f;
        dt = Clamp(dt, 0.0f, 0.1f);
    }
    g_state.lastTickMs = raw.tickMs;

    Latch(raw, dt, g_state, out);
    PublishLatest(*out);
    LogSnapshot(*out);
    return out->valid;
}

bool LatestSnapshot(InputSnapshot* out) {
    if (!out) {
        return false;
    }
    for (int attempt = 0; attempt < 3; ++attempt) {
        const uint32_t first = g_latestSeq.load(std::memory_order_acquire);
        if (first & 1u) {
            continue;
        }
        *out = g_latest;
        const uint32_t second = g_latestSeq.load(std::memory_order_acquire);
        if (first == second) {
            return out->valid;
        }
    }
    *out = InputSnapshot{};
    return false;
}

bool BodyOriginStage(float out[3]) {
    if (!out) {
        return false;
    }
    InputSnapshot snapshot{};
    if (!LatestSnapshot(&snapshot) || !snapshot.anchor.valid) {
        return false;
    }
    // Exact render transform: the body origin is the image of body (0,0,0) under
    // inverse(stageToBody), so the drawn body and the IK targets share one frame
    // (docs/REVIEW-VRIK-2.md §3, Patch 2).
    float bodyToStage[16]{};
    MatRigidInverse(snapshot.stageToBody, bodyToStage);
    for (int i = 0; i < 3; ++i) {
        out[i] = bodyToStage[12 + i] / kMetresToCentimetres;
    }
    return true;
}

bool BodyBasisStage(float forward[3], float left[3], float up[3]) {
    if (!forward || !left || !up) {
        return false;
    }
    InputSnapshot snapshot{};
    if (!LatestSnapshot(&snapshot) || !snapshot.anchor.valid) {
        return false;
    }
    // Derive the render basis from the same inverse(stageToBody) the origin uses.
    // Row 0/1/2 are the images of body +X/+Y/+Z in stage space.
    float bodyToStage[16]{};
    MatRigidInverse(snapshot.stageToBody, bodyToStage);
    forward[0] = bodyToStage[0];
    forward[1] = bodyToStage[1];
    forward[2] = bodyToStage[2];
    left[0] = bodyToStage[4];
    left[1] = bodyToStage[5];
    left[2] = bodyToStage[6];
    up[0] = bodyToStage[8];
    up[1] = bodyToStage[9];
    up[2] = bodyToStage[10];
    return true;
}

void CaptureFromPosePath() {
    InputSnapshot snapshot{};
    Snapshot(&snapshot);
}

void LogSnapshot(const InputSnapshot& snapshot, bool force) {
    static uint64_t lastLog = 0;
    const uint64_t now = snapshot.tickMs != 0 ? snapshot.tickMs : GetTickCount64();
    if (!force && lastLog != 0 && now >= lastLog && now - lastLog < 1000) {
        return;
    }
    lastLog = now;

    char hand0[64] = "none";
    char hand1[64] = "none";
    if (snapshot.gripValid[0]) {
        std::snprintf(hand0, sizeof(hand0), "%.1f,%.1f,%.1f",
                      snapshot.gripWorld[0].position[0], snapshot.gripWorld[0].position[1],
                      snapshot.gripWorld[0].position[2]);
    }
    if (snapshot.gripValid[1]) {
        std::snprintf(hand1, sizeof(hand1), "%.1f,%.1f,%.1f",
                      snapshot.gripWorld[1].position[0], snapshot.gripWorld[1].position[1],
                      snapshot.gripWorld[1].position[2]);
    }
    Log("proxyinput: snapshot head=(%.1f,%.1f,%.1f)cm hand0=(%s) hand1=(%s) anchor=%s "
        "hips=(%.1f,%.1f,%.1f) yaw=%.1f/%.1f hmd=%d grips=%d%d held=%d clamped=%d "
        "rest=%s viewsign=%.0f dt=%.1fms valid=%d",
        snapshot.anchor.eye.position[0], snapshot.anchor.eye.position[1],
        snapshot.anchor.eye.position[2], hand0, hand1,
        AnchorSourceName(snapshot.anchor.source), snapshot.anchor.hips[0],
        snapshot.anchor.hips[1], snapshot.anchor.hips[2], snapshot.anchor.yawDeg,
        snapshot.anchor.targetYawDeg, snapshot.hmdValid ? 1 : 0,
        snapshot.gripValid[0] ? 1 : 0, snapshot.gripValid[1] ? 1 : 0,
        snapshot.anchor.held ? 1 : 0, snapshot.anchor.yawClamped ? 1 : 0,
        snapshot.anchor.restFromAsset ? "asset" : "fallback", snapshot.anchor.viewSign,
        snapshot.dt * 1000.0f, snapshot.valid ? 1 : 0);
}

bool SelfTest() {
    if (g_selfTestRun.load(std::memory_order_relaxed)) {
        return g_selfTestPassed.load(std::memory_order_relaxed);
    }
    TestContext context;

    // Axis map: stage forward/right/up to game axes.
    const float stageForward[3] = {0.0f, 0.0f, -1.0f};
    const float stageRight[3] = {1.0f, 0.0f, 0.0f};
    const float stageUp[3] = {0.0f, 1.0f, 0.0f};
    float mapped[3]{};
    StageDirectionToGame(stageForward, mapped);
    CheckNear(&context, "stage forward -> game +X", mapped[0], 1.0f, 1.0e-5f);
    StageDirectionToGame(stageRight, mapped);
    CheckNear(&context, "stage right -> game -Y", mapped[1], -1.0f, 1.0e-5f);
    StageDirectionToGame(stageUp, mapped);
    CheckNear(&context, "stage up -> game +Z", mapped[2], 1.0f, 1.0e-5f);

    // qA must reproduce the same mapping.
    float qA[4]{};
    StageToGameQuat(qA);
    const float localForward[3] = {0.0f, 0.0f, -1.0f};
    float rotated[3]{};
    QuatRotate(qA, localForward, rotated);
    CheckNear(&context, "qA stage forward -> game X", rotated[0], 1.0f, 1.0e-5f);

    // Proper frame from a yaw-90 camera: right +X, up +Z, view +Y.
    const float eyeRight[3] = {1.0f, 0.0f, 0.0f};
    const float eyeUp[3] = {0.0f, 0.0f, 1.0f};
    const float eyeView[3] = {0.0f, 1.0f, 0.0f};
    float right[3]{};
    float up[3]{};
    float forward[3]{};
    float viewSign = 0.0f;
    Check(&context, ProperBasis(eyeRight, eyeUp, eyeView, right, up, forward, &viewSign),
          "proper basis");
    CheckNear(&context, "forward y", forward[1], 1.0f, 1.0e-5f);
    CheckNear(&context, "viewSign +1", viewSign, 1.0f, 1.0e-5f);

    float yaw = 0.0f;
    Check(&context, YawFromForward(forward, &yaw), "yaw extraction");
    CheckNear(&context, "yaw 90", yaw, 90.0f, 1.0e-4f);

    // A synthetic camera frame at a known position, yaw 90.
    RawInput raw;
    raw.tickMs = 100000;
    const float eyePosition[3] = {100.0f, 50.0f, 160.0f};
    MakeEyePose(90.0f, eyePosition, &raw);
    raw.hmdValid = true;
    raw.hmdTickMs = raw.tickMs;
    raw.hmdStageCm[1] = 160.0f;

    LatchState state;
    InputSnapshot snapshot{};
    Check(&context, Latch(raw, 1.0f / 90.0f, state, &snapshot), "camera latch valid");
    Check(&context, snapshot.anchor.source == AnchorSource::CameraPose, "anchor camera-pose");
    CheckNear(&context, "anchor yaw 90", snapshot.anchor.yawDeg, 90.0f, 1.0e-3f);

    const RestPose rest = RestPoseSnapshot();
    const float c = std::cos(90.0f * kDegToRad);
    const float s = std::sin(90.0f * kDegToRad);
    const float dx = rest.hips[0] - rest.head[0];
    const float dy = rest.hips[1] - rest.head[1];
    const float dz = rest.hips[2] - rest.head[2];
    const float expectedHips[3] = {eyePosition[0] + c * dx - s * dy,
                                   eyePosition[1] + s * dx + c * dy,
                                   eyePosition[2] + dz};
    for (int i = 0; i < 3; ++i) {
        CheckNear(&context, "anchor hips offset", snapshot.anchor.hips[i],
                  expectedHips[i], 1.0e-3f);
    }

    // bodyToWorld maps the rest head onto the eye anchor.
    float mappedHead[3]{};
    TransformPoint(snapshot.bodyToWorld, rest.head, mappedHead);
    for (int i = 0; i < 3; ++i) {
        CheckNear(&context, "bodyToWorld head", mappedHead[i], eyePosition[i], 1.0e-3f);
    }

    // The HMD maps to the rest head in body space.
    for (int i = 0; i < 3; ++i) {
        CheckNear(&context, "stageToBody hmd", snapshot.hmdBody.position[i], rest.head[i],
                  1.0e-3f);
    }

    // A controller 30 cm to stage-right is 30 cm from the head in body space.
    raw.gripValid[0] = true;
    raw.gripTickMs[0] = raw.tickMs;
    raw.gripStageCm[0][0] = 30.0f;
    raw.gripStageCm[0][1] = 160.0f;
    Latch(raw, 1.0f / 90.0f, state, &snapshot);
    const float offsetX = snapshot.gripBody[0].position[0] - snapshot.hmdBody.position[0];
    const float offsetY = snapshot.gripBody[0].position[1] - snapshot.hmdBody.position[1];
    const float offsetZ = snapshot.gripBody[0].position[2] - snapshot.hmdBody.position[2];
    CheckNear(&context, "grip distance",
              std::sqrt(offsetX * offsetX + offsetY * offsetY + offsetZ * offsetZ), 30.0f,
              1.0e-3f);

    // Stale tracking is rejected.
    RawInput stale = raw;
    stale.hmdTickMs = stale.tickMs - 100;
    LatchState staleState;
    InputSnapshot staleSnapshot{};
    Check(&context, !Latch(stale, 0.0f, staleState, &staleSnapshot), "stale hmd rejected");
    Check(&context, staleSnapshot.hmdValid == false, "stale hmd flag");

    // HMD-only fallback with no camera history stands on the floor.
    RawInput hmdOnly;
    hmdOnly.tickMs = 200000;
    hmdOnly.hmdValid = true;
    hmdOnly.hmdTickMs = hmdOnly.tickMs;
    hmdOnly.hmdStageCm[1] = 160.0f;
    LatchState hmdState;
    InputSnapshot hmdSnapshot{};
    Check(&context, Latch(hmdOnly, 1.0f / 90.0f, hmdState, &hmdSnapshot), "hmd-only valid");
    Check(&context, hmdSnapshot.anchor.source == AnchorSource::HmdOnly, "anchor hmd");
    CheckNear(&context, "hmd-only eye height", hmdSnapshot.anchor.eye.position[2],
              kEyeHeightCm, 1.0e-3f);

    // Camera loss after a good frame holds the last position and follows the
    // HMD delta relative to the loss point.
    LatchState holdState;
    InputSnapshot holdSnapshot{};
    Latch(raw, 1.0f / 90.0f, holdState, &holdSnapshot);
    RawInput lost = hmdOnly;
    lost.tickMs = raw.tickMs + 100;
    lost.hmdTickMs = lost.tickMs;
    lost.hmdStageCm[0] = 0.0f;
    lost.hmdStageCm[1] = 160.0f;
    Latch(lost, 1.0f / 90.0f, holdState, &holdSnapshot);
    Check(&context, holdSnapshot.anchor.source == AnchorSource::HmdOnly, "anchor held");
    Check(&context, holdSnapshot.anchor.held, "held flag");
    lost.tickMs += 11;
    lost.hmdTickMs = lost.tickMs;
    lost.hmdStageCm[0] = 10.0f;
    Latch(lost, 1.0f / 90.0f, holdState, &holdSnapshot);
    CheckNear(&context, "held follows stage delta", holdSnapshot.anchor.eye.position[1],
              eyePosition[1] - 10.0f, 1.0e-3f);

    // Yaw clamp: a 180-degree flip moves at most the clamped step per latch.
    LatchState clampState;
    InputSnapshot clampSnapshot{};
    RawInput clampRaw;
    clampRaw.tickMs = 300000;
    MakeEyePose(0.0f, eyePosition, &clampRaw);
    clampRaw.hmdValid = true;
    clampRaw.hmdTickMs = clampRaw.tickMs;
    clampRaw.hmdStageCm[1] = 160.0f;
    Latch(clampRaw, 1.0f / 90.0f, clampState, &clampSnapshot);
    RawInput flipped = clampRaw;
    flipped.tickMs += 11;
    MakeEyePose(180.0f, eyePosition, &flipped);
    flipped.eyeTickMs = flipped.tickMs;
    flipped.hmdTickMs = flipped.tickMs;
    // Body yaw now follows the physical HMD heading, so the test must turn the
    // HMD too: 180 degrees about stage +Y maps to 180 degrees of game yaw.
    flipped.hmdOrientation[0] = 0.0f;
    flipped.hmdOrientation[1] = 1.0f;
    flipped.hmdOrientation[2] = 0.0f;
    flipped.hmdOrientation[3] = 0.0f;
    Latch(flipped, 1.0f / 90.0f, clampState, &clampSnapshot);
    Check(&context, clampSnapshot.anchor.yawClamped, "yaw clamp flag");
    Check(&context,
          std::fabs(clampSnapshot.anchor.yawDeg) <= kMaxAnchorYawStepDegrees + 1.0e-3f,
          "yaw clamp bound");

    // Registration/body-yaw grid (docs/REVIEW-VRIK-2.md 5.1): nonzero
    // registration yaw, horizontal HMD offsets and asymmetric grips. Each grip
    // must round-trip through inverse(stageToBody), the transform that is drawn.
    for (const float psi : {75.0f, -135.0f}) {
        for (const float theta : {-180.0f, -110.0f, -40.0f, 0.0f, 40.0f, 110.0f, 180.0f}) {
            for (const float room : {0.0f, 1.0f}) {
                LatchState gridState;
                InputSnapshot grid{};
                RawInput g;
                g.tickMs = 500000;
                MakeEyePose(psi, eyePosition, &g);
                g.hmdValid = true;
                g.hmdTickMs = g.tickMs;
                g.hmdStageCm[0] = 20.0f;
                g.hmdStageCm[1] = 165.871f;
                g.hmdStageCm[2] = -30.0f;
                Latch(g, 0.0f, gridState, &grid);  // registers: psi = camera heading
                CheckNear(&context, "grid registration",
                          WrapDegrees(grid.registrationYawDeg - psi), 0.0f, 1.0e-2f);
                gridState.yawDeg = theta;  // dt = 0 below holds or clamps from here
                g.hmdStageCm[0] += 10.0f * room;
                g.hmdStageCm[2] += 5.0f * room;
                const float grips[2][3] = {{-25.0f, 110.0f, -45.0f}, {35.0f, 130.0f, -5.0f}};
                for (int hand = 0; hand < 2; ++hand) {
                    g.gripValid[hand] = true;
                    g.gripTickMs[hand] = g.tickMs;
                    std::memcpy(g.gripStageCm[hand], grips[hand], sizeof(grips[hand]));
                }
                Latch(g, 0.0f, gridState, &grid);
                CheckNear(&context, "grid theta held", WrapDegrees(grid.anchor.yawDeg - theta),
                          0.0f, 1.0e-2f);
                float bodyToStage[16]{};
                MatRigidInverse(grid.stageToBody, bodyToStage);
                for (int hand = 0; hand < 2; ++hand) {
                    float back[3]{};
                    TransformPoint(bodyToStage, grid.gripBody[hand].position, back);
                    for (int i = 0; i < 3; ++i) {
                        CheckNear(&context, "grid grip round trip", back[i], grips[hand][i],
                                  1.0e-2f);
                    }
                }
                for (int i = 0; i < 3; ++i) {
                    CheckNear(&context, "grid hmd on rest head", grid.hmdBody.position[i],
                              rest.head[i], 1.0e-2f);
                }
            }
        }
    }

    // Locomotion must not touch the registration. Register looking straight
    // ahead, turn the head 60 degrees, let the torso settle, then walk 4 m in
    // 5 cm steps: the body heading in stage space (what is drawn) must not move.
    {
        LatchState walkState;
        InputSnapshot walk{};
        RawInput w;
        w.tickMs = 600000;
        float walkEye[3] = {100.0f, 50.0f, 160.0f};
        MakeEyePose(75.0f, walkEye, &w);
        w.hmdValid = true;
        w.hmdTickMs = w.tickMs;
        w.hmdStageCm[1] = 160.0f;
        Latch(w, 1.0f / 90.0f, walkState, &walk);
        const float registered = walk.registrationYawDeg;
        w.hmdOrientation[1] = std::sin(30.0f * kDegToRad);
        w.hmdOrientation[3] = std::cos(30.0f * kDegToRad);
        for (int i = 0; i < 400; ++i) {
            Latch(w, 1.0f / 90.0f, walkState, &walk);
        }
        float previous = WrapDegrees(walk.anchor.yawDeg - walk.registrationYawDeg);
        float worstStep = 0.0f;
        float worstRegistration = 0.0f;
        for (int i = 0; i < 80; ++i) {
            walkEye[0] += 5.0f;
            MakeEyePose(75.0f, walkEye, &w);
            Latch(w, 1.0f / 90.0f, walkState, &walk);
            const float heading = WrapDegrees(walk.anchor.yawDeg - walk.registrationYawDeg);
            worstStep = (std::max)(worstStep, std::fabs(WrapDegrees(heading - previous)));
            worstRegistration =
                (std::max)(worstRegistration,
                           std::fabs(WrapDegrees(walk.registrationYawDeg - registered)));
            previous = heading;
        }
        CheckNear(&context, "walk keeps registration", worstRegistration, 0.0f, 1.0e-2f);
        CheckNear(&context, "walk keeps stage heading", worstStep, 0.0f, 0.1f);

        // A real teleport (10 m in one latch, camera turned 90 degrees) must
        // re-register in that same latch without snapping the drawn body.
        walkEye[0] += 1000.0f;
        MakeEyePose(165.0f, walkEye, &w);
        Latch(w, 1.0f / 90.0f, walkState, &walk);
        CheckNear(&context, "teleport re-registers",
                  WrapDegrees(walk.registrationYawDeg - (165.0f - 60.0f)), 0.0f, 1.0e-2f);
        CheckNear(&context, "teleport keeps stage heading",
                  WrapDegrees(WrapDegrees(walk.anchor.yawDeg - walk.registrationYawDeg) -
                              previous),
                  0.0f, 0.1f);
    }

    // A zero quaternion must not produce NaN or count as tracked.
    RawInput broken;
    broken.tickMs = 400000;
    broken.hmdValid = true;
    broken.hmdTickMs = broken.tickMs;
    broken.hmdStageCm[1] = 160.0f;
    broken.hmdOrientation[0] = 0.0f;
    broken.hmdOrientation[1] = 0.0f;
    broken.hmdOrientation[2] = 0.0f;
    broken.hmdOrientation[3] = 0.0f;
    LatchState brokenState;
    InputSnapshot brokenSnapshot{};
    Check(&context, !Latch(broken, 0.0f, brokenState, &brokenSnapshot),
          "zero quaternion rejected");
    Check(&context, std::isfinite(brokenSnapshot.anchor.ground[0]) &&
                        std::isfinite(brokenSnapshot.stageToBody[0]),
          "no NaN on degenerate input");

    const bool passed = context.failures == 0;
    Log("proxyinput: self-test %s checks=%d failures=%d maxPos=%.6fcm",
        passed ? "PASSED" : "FAILED", context.checks, context.failures, context.worstCm);
    g_selfTestPassed.store(passed, std::memory_order_relaxed);
    g_selfTestRun.store(true, std::memory_order_relaxed);
    return passed;
}

}  // namespace tsv::proxy
