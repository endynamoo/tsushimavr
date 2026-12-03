#pragma once

// CPU pose, skinning and IK core for the skinned proxy body.
//
// This module is standalone: it owns the 656-joint proxy palette and never
// reads or writes the game's animation state. Data comes from a JINPROXY asset
// parsed by game/ProxyBody (rest TRS + row-vector inverse bind) and the math
// follows docs/PROXY-BODY-PLAN.md §4.3 and docs/IK-BODY-DESIGN.md §6-§7.
//
// Conventions (must not be mixed):
//   * centimetres, right-handed, +X forward, +Y left, +Z up;
//   * matrices are row-vector 4x4 in row-major storage: v' = v * M,
//     translation in row 3;
//   * world[j] = local[j] * world[parent];
//   * skin[j]  = inverseBind[j] * world[j];
//   * quaternions are (x, y, z, w), active, right-handed, q1 * q2 applies q2
//     first.
//
// Only the controlled bones (spine, neck/head, clavicle/upper/forearm/hand)
// are written. Everything else, including fingers and face bones, stays at its
// rest local rotation.

#include <cstdint>
#include <string>
#include <vector>

namespace tsv::proxypose {

// Canonical palette indices (docs/PROXY-BODY-PLAN.md appendix B). The proxy
// owns this palette; these are not game palette offsets.
inline constexpr uint32_t kRoot = 0;
inline constexpr uint32_t kHips = 3;
inline constexpr uint32_t kSpine1 = 4;
inline constexpr uint32_t kSpine2 = 5;
inline constexpr uint32_t kSpine3 = 7;
inline constexpr uint32_t kChest = 10;
inline constexpr uint32_t kNeckFirst = 12;
inline constexpr uint32_t kNeckTop = 17;
inline constexpr uint32_t kHead = 18;

inline constexpr uint32_t kLeftClavicle = 498;
inline constexpr uint32_t kLeftUpperArm = 499;
inline constexpr uint32_t kLeftForearm = 505;
inline constexpr uint32_t kLeftHand = 513;

inline constexpr uint32_t kRightClavicle = 545;
inline constexpr uint32_t kRightUpperArm = 546;
inline constexpr uint32_t kRightForearm = 553;
inline constexpr uint32_t kRightHand = 561;

inline constexpr uint32_t kLeftThigh = 595;
inline constexpr uint32_t kLeftShin = 596;
inline constexpr uint32_t kLeftFoot = 597;
inline constexpr uint32_t kRightThigh = 616;
inline constexpr uint32_t kRightShin = 617;
inline constexpr uint32_t kRightFoot = 618;

// Measured rest lengths from the extracted GLB (docs/PROXY-BODY-PLAN.md §1).
// The solver reads the live lengths from the pose; these are validation gates.
inline constexpr float kRestUpperArmCm = 29.18f;
inline constexpr float kRestForearmCm = 24.08f;

// Measured clamps (docs/IK-BODY-DESIGN.md §9).
inline constexpr float kMaxReachFrac = 0.995f;
inline constexpr float kMinReachFrac = 0.12f;
inline constexpr float kElbowMinDeg = 8.0f;
inline constexpr float kElbowMaxDeg = 172.0f;
inline constexpr float kWristLimitDeg = 60.0f;
inline constexpr float kSpineYawLimitDeg = 30.0f;
inline constexpr float kHeadYawLimitDeg = 70.0f;
inline constexpr float kHeadSwingLimitDeg = 50.0f;
inline constexpr float kBoneLengthDriftLimit = 0.02f;  // fraction, per §6.1

struct Vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

struct Quat {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float w = 1.0f;
};

// Row-vector 4x4, row-major. Translation is row 3: m[12..14].
struct Mat4 {
    float m[16] = {1.0f, 0.0f, 0.0f, 0.0f,
                   0.0f, 1.0f, 0.0f, 0.0f,
                   0.0f, 0.0f, 1.0f, 0.0f,
                   0.0f, 0.0f, 0.0f, 1.0f};
};

// One bone exactly as it arrives from ProxyBody: parent-local rest TRS and the
// row-vector inverse bind matrix.
struct BoneInput {
    int32_t parent = -1;
    Vec3 restT{};
    Quat restQ{};
    Vec3 restS{1.0f, 1.0f, 1.0f};
    Mat4 inverseBind{};
};

// One vertex: bind-world position/normal in body cm and four influences.
struct VertexInput {
    Vec3 position{};
    Vec3 normal{0.0f, 0.0f, 1.0f};
    uint16_t joints[4] = {0, 0, 0, 0};
    float weights[4] = {0.0f, 0.0f, 0.0f, 0.0f};
};

// Immutable rest skeleton plus a deterministic parent-before-child order.
struct Skeleton {
    std::vector<BoneInput> bones;
    std::vector<uint32_t> order;  // topological, roots first
    std::vector<Mat4> restWorld;
    std::vector<Quat> restWorldQ;
    // [side][0 = upper arm, 1 = forearm]; side 0 = left (+Y), 1 = right (-Y).
    float armLength[2][2] = {{0.0f, 0.0f}, {0.0f, 0.0f}};
    float restBindTranslationCm = 0.0f;
    float restBindRotation = 0.0f;

    bool Build(const BoneInput* input, uint32_t count, std::string* error = nullptr);
    uint32_t Count() const { return static_cast<uint32_t>(bones.size()); }
    Vec3 RestPosition(uint32_t joint) const;
    const Mat4& RestInverseBind(uint32_t joint) const { return bones[joint].inverseBind; }
};

// Mutable pose: local rotations (rest T/S kept from the skeleton), world and
// skin matrices. ResetToRest() sets the rest locals, composes and builds the
// skin matrices. The IK/head helpers compose internally; call BuildSkin() once
// after the final Compose() of a frame.
struct Pose {
    std::vector<Quat> localQ;
    std::vector<Mat4> world;
    std::vector<Quat> worldQ;
    std::vector<Mat4> skin;
    // inverse(skin 3x3), row-vector normal matrix: n' = n * normalSkin[j].
    std::vector<Mat4> normalSkin;

    void ResetToRest(const Skeleton& skeleton);
    void Compose(const Skeleton& skeleton);
    void BuildSkin(const Skeleton& skeleton);
    Vec3 Position(uint32_t joint) const;
    Quat Rotation(uint32_t joint) const;
};

// ---------------------------------------------------------------- skinning

struct SkinStats {
    float maxDisplacementCm = 0.0f;  // vs the input (rest) positions
    float maxNormalLengthError = 0.0f;   // after normalization
    float maxNormalBlendDeviation = 0.0f;  // |length - 1| before normalization
    uint32_t nanCount = 0;
    uint32_t badJointCount = 0;
};

// CPU linear-blend skin with four influences. positions is required; normals
// may be null. Matches the Python prototype's skin_positions/skin_normals.
SkinStats SkinMesh(const Skeleton& skeleton, const Pose& pose, const VertexInput* vertices,
                   uint32_t vertexCount, Vec3* positions, Vec3* normals);

// ---------------------------------------------------------------- two-bone IK

struct TwoBoneSolve {
    bool valid = false;
    Vec3 elbow{};
    Vec3 clampedTarget{};
    float distance = 0.0f;    // d after clamps
    float betaDeg = 0.0f;     // interior elbow angle, 180 = straight
    float clampCm = 0.0f;     // |d0 - d|
};

// Reference two-bone solve from tools/ik_prototype/two_bone_ik.py:
// target clamped to [max(0.12(L1+L2), |L1-L2|+0.5), 0.995(L1+L2)] and to the
// interior elbow range [8deg, 172deg]; elbow placed on the pole plane.
TwoBoneSolve SolveTwoBone(const Vec3& shoulder, const Vec3& target, float l1, float l2,
                          const Vec3& pole);

struct ArmResult {
    bool valid = false;
    bool clamped = false;
    int side = 0;
    Vec3 shoulder{};
    Vec3 target{};
    Vec3 clampedTarget{};
    Vec3 elbow{};
    Vec3 hand{};
    float l1 = 0.0f;
    float l2 = 0.0f;
    float d = 0.0f;
    float betaDeg = 0.0f;
    float clampCm = 0.0f;
    float handErrorCm = 0.0f;    // |hand - unclamped target|
    float reachErrorCm = 0.0f;   // |hand - clamped target|
    float upperAxisErrorDeg = 0.0f;
    float forearmAxisErrorDeg = 0.0f;
    float lengthDriftPct = 0.0f;
};

// Solves and applies one arm in body/world centimetres. side 0 = left, 1 =
// right. handWorld is optional: when non-null the hand bone is oriented to it,
// clamped to wristLimitDeg relative to the rest wrist; when null the hand stays
// at its rest local rotation and follows the forearm rigidly (the validated
// prototype behaviour). The pose is composed before the result is measured.
ArmResult SolveArm(const Skeleton& skeleton, Pose& pose, int side, const Vec3& wristTarget,
                   const Vec3& pole, const Quat* handWorld = nullptr,
                   float wristLimitDeg = kWristLimitDeg);

// ---------------------------------------------------------------- torso/head

// Yaw only, hard-clamped to +-30 deg, distributed over spine bones 4/5/7/10.
// Returns the yaw actually applied (degrees).
float ApplySpineYaw(const Skeleton& skeleton, Pose& pose, float yawDeg);

struct HeadResult {
    bool valid = false;
    bool clamped = false;
    float requestedYawDeg = 0.0f;
    float yawDeg = 0.0f;    // clamped yaw about body +Z
    float swingDeg = 0.0f;  // clamped swing away from the yaw axis
    Vec3 forward{};         // head bone forward after the pose (+X, body space)
};

// HMD head rotation applied to the neck ladder 12..18 and the head, clamped to
// +-70 deg yaw and +-50 deg swing relative to the chest.
HeadResult ApplyHead(const Skeleton& skeleton, Pose& pose, float yawDeg, float pitchDeg,
                     float rollDeg);
HeadResult ApplyHeadRotation(const Skeleton& skeleton, Pose& pose, const Quat& hmdBody);

// ---------------------------------------------------------------- self-test

struct SelfTestAsset {
    uint32_t lod = 0;
    const BoneInput* bones = nullptr;
    uint32_t boneCount = 0;
    const VertexInput* vertices = nullptr;
    uint32_t vertexCount = 0;
};

struct SelfTestReport {
    bool passed = false;
    bool assetTested = false;
    uint32_t checks = 0;
    uint32_t failures = 0;

    // Synthetic (built-in, deterministic) suite metrics.
    float syntheticRestSkinCm = 0.0f;
    float syntheticArmLength[2][2] = {{0.0f, 0.0f}, {0.0f, 0.0f}};
    float syntheticWristErrorCm = 0.0f;
    float syntheticLengthDriftPct = 0.0f;
    float syntheticHeadForwardErrorDeg = 0.0f;
    float syntheticHeadYawClampDeg = 0.0f;
    float syntheticSpineYawClampDeg = 0.0f;
    float reachClampCm = 0.0f;
    float crushClampCm = 0.0f;
    float crushElbowDeg = 0.0f;
    float poleDegenerateErrorCm = 0.0f;
    float frameMatchError = 0.0f;
    float syntheticLowerBodyMaxCm = 0.0f;

    // Asset-backed suite metrics (zero when no asset was supplied).
    float assetRestSkinCm = 0.0f;
    float assetArmLength[2][2] = {{0.0f, 0.0f}, {0.0f, 0.0f}};
    float assetWristErrorCm = 0.0f;
    float assetLowerBodyMaxCm = 0.0f;
    float assetHeadForwardErrorDeg = 0.0f;
    float assetSkinMs = 0.0f;
    float assetFrameMs = 0.0f;
    uint32_t assetVertices = 0;

    uint32_t nanCount = 0;
    std::vector<std::string> lines;  // exact text logged, minus the prefix
};

// Runs the deterministic self-test shown at Probe startup. The synthetic suite
// always runs and needs no asset. When asset is non-null the real 656-joint
// skeleton and mesh are validated too (rest identity, measured lengths, wrist
// error, untouched lower body, NaN). Every line is logged as
// "proxypose: selftest <line>".
SelfTestReport RunSelfTest(const SelfTestAsset* asset = nullptr);

// Logs one report line with the shared prefix. Safe before LogInit (no-op).
void LogLine(_Printf_format_string_ const char* fmt, ...);

}  // namespace tsv::proxypose
