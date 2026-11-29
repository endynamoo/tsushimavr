#pragma once

// Input and body-anchor layer for the skinned proxy body.
//
// This module answers one question per game frame: "where are the head, the
// hands and Jin's body in game space, and are those poses usable?" It is
// deliberately read-only: it never writes the game's camera, skeleton or
// animation memory. Consumers are the proxy pose/IK layer and the proxy
// renderer.
//
// Spaces (docs/PROXY-BODY-PLAN.md §5.1, docs/IK-BODY-DESIGN.md §2):
//   XR stage    right-handed, metres, +X right, +Y up, -Z forward (OpenXR).
//   Game/body   right-handed, centimetres, +X forward, +Y left, +Z up.
// The proxy body's rest space uses the game axes with its origin at the
// character's ground point, so `body -> game` is a yaw rotation plus a
// translation (no axis flip).
//
// Every XR translation is converted from metres to centimetres exactly once,
// when it is latched into RawInput. Nothing below that point is in metres.
//
// Anchor policy (docs/PROXY-BODY-PLAN.md §5.1):
//   1. CameraPose   the final eye pose from the pose-copy path (preferred):
//                   position = pose matrix row 3 (cm), orientation = the pose
//                   basis with the proper frame rebuilt from right/up;
//   2. CameraMatrix the palette camera snapshot, when the pose path is absent;
//   3. HmdOnly      the documented debug fallback: hold the last camera head
//                   position and follow HMD motion relative to the loss point.
// The head anchor is the eye position; hips/spine/chest come from the proxy's
// rest bone positions, rotated by the low-passed body yaw. In CameraPose and
// CameraMatrix modes the anchor is absolute in game space; HmdOnly is relative
// and must not be shipped as the default (docs call out the hand-swing
// artifact). Crouch is not tracked by the rest-offset model: the whole body
// follows the eye, so use this layer for standing free roam.

#include <cstdint>

namespace tsv::proxy {

inline constexpr float kMetresToCentimetres = 100.0f;

// ------------------------------------------------------------------ tuning
// Neutral eye height of the proxy rest pose (docs/PROXY-BODY-PLAN.md §1 and
// the composed GLB skin-13 head bone, z = 165.871 cm). Used as the HMD-only
// fallback's floor reference and as a sanity bound on camera positions.
inline constexpr float kEyeHeightCm = 165.871f;
// A pose older than this is stale: tracking loss holds the body where it was
// (docs/PROXY-BODY-PLAN.md §2: stale > 50 ms -> hold).
inline constexpr float kStalePoseMs = 50.0f;
// Body yaw is low-passed so a quick head turn does not drag the shoulders and
// arms. Head-anchored mode has no root to borrow yaw from, so this filter is
// the only protection against the classic hand-swing artifact.
inline constexpr float kAnchorYawTimeConstantSeconds = 0.30f;
// Reject larger yaw steps per latch (a teleport or a mis-read matrix).
inline constexpr float kMaxAnchorYawStepDegrees = 30.0f;
// The torso holds inside this head-yaw dead zone; beyond it the body turns
// toward the aim. Prevents the body from swinging with every glance.
inline constexpr float kBodyYawDeadzoneDegrees = 25.0f;
// A camera anchor step larger than this in ONE latch is a teleport (menu, save
// load, fast travel) and re-registers the stage. At 60 Hz it is 120 m/s, well
// above locomotion, riding or falling.
inline constexpr float kTeleportStepCm = 200.0f;
// Camera positions above this are treated as garbage rather than game cm.
inline constexpr float kMaxAnchorCoordinateCm = 1.0e6f;

// The extracted body mesh's intrinsic facing is 90 deg clockwise from the
// camera-forward frame. Applied ONCE to the body yaw (anchor/bodyToWorld/
// stageToBody), never per consumer. Set to 0 when the asset is authored facing
// +X; the mesh and the IK frame must always share one yaw.
inline constexpr float kBodyYawOffsetDeg = 0.0f;

// A pose in game/body centimetres. Orientation is (x, y, z, w), active,
// right-handed, q1 * q2 applies q2 first. HMD and grip orientations keep the
// OpenXR convention (local +X right, +Y up, -Z forward); the anchor pose's
// orientation is rebuilt as a proper right/up/forward camera frame.
struct Pose {
    float position[3] = {0.0f, 0.0f, 0.0f};
    float orientation[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    bool valid = false;
};

enum class AnchorSource : uint8_t {
    None = 0,
    CameraPose = 1,
    CameraMatrix = 2,
    HmdOnly = 3,
};

const char* AnchorSourceName(AnchorSource source);

struct Anchor {
    AnchorSource source = AnchorSource::None;
    bool valid = false;
    bool held = false;        // no camera this latch; last good position is held
    bool yawClamped = false;  // a yaw step above 30 deg was clamped this latch
    Pose eye;                 // head anchor: game cm, proper camera frame
    float viewSign = 0.0f;    // +1 eye third triple was forward, -1 backward
    float yawDeg = 0.0f;      // low-passed body yaw about game +Z
    float targetYawDeg = 0.0f;
    float bodyYawDeg = 0.0f;  // yawDeg + kBodyYawOffsetDeg, the one frame all
                              // body consumers (anchor, basis, feet, IK) use
    float ground[3] = {};     // proxy body origin (feet) in game cm
    float hips[3] = {};
    float spine[3] = {};
    float chest[3] = {};
    bool restFromAsset = false;  // rest offsets came from proxy_body.bin
};

// One latched frame. Positions/orientations are already centimetres and in the
// space named by the field; no further unit conversion is needed.
struct InputSnapshot {
    uint64_t tickMs = 0;       // GetTickCount64 at the latch
    uint32_t sequence = 0;     // increments once per Snapshot()/pose-path latch
    float dt = 0.0f;           // seconds since the previous latch
    bool hmdValid = false;     // HMD pose is present and fresh
    float hmdStageCm[3] = {};  // live HMD position in stage cm (for body placement)
    Pose hmdBody;              // HMD in proxy body space
    Pose hmdWorld;             // HMD in game space
    Pose gripBody[2];          // controller grips in proxy body space
    Pose gripWorld[2];         // controller grips in game space
    bool gripValid[2] = {false, false};
    Anchor anchor;
    float stageToBody[16] = {};  // row-vector cm, v' = v * M
    float bodyToWorld[16] = {};  // row-vector cm, v' = v * M
    float stageToWorld[16] = {}; // row-vector cm, v' = v * M (live HMD on the eye anchor)
    float registrationYawDeg = 0.0f;  // stage->game yaw that aligns physical and Jin forward
    bool valid = false;          // head anchor and HMD both usable
};

// Reads the live inputs once, computes the anchor and publishes the result for
// LatestSnapshot(). Call once per game frame from the pose/render path. Pure
// reads: xr::HeadPose/HandPose atomics, camera::GetEyePose/GetSnapshot seqlocks
// and the immutable proxy rest data. Returns out->valid.
bool Snapshot(InputSnapshot* out);

// Thread-safe copy of the snapshot most recently produced by Snapshot() (also
// called at the end of the game's pose-copy hook). Returns out->valid.
bool LatestSnapshot(InputSnapshot* out);

// Absolute proxy-body feet position in OpenXR stage metres (Y-up), computed
// from the game camera mapped through the frozen stage registration. Unlike a
// head-relative offset this does not follow physical room-scale movement; it
// moves only when the game camera/Jin moves. Returns false until a valid
// anchor exists.
bool BodyOriginStage(float out[3]);

// Body axes (forward/left/up) in OpenXR stage space from the camera-anchor yaw,
// so the proxy faces Jin and stays aligned as he turns. Returns false until a
// valid anchor exists.
bool BodyBasisStage(float forward[3], float left[3], float up[3]);

// Called by game/CameraProbe.cpp at the end of its pose-copy hook. This is the
// once-per-game-frame latch point: the hook already has the fresh eye pose.
void CaptureFromPosePath();

// Deterministic math/anchor self-test. Runs once; every call logs the result
// with the "proxyinput:" prefix. Returns true when all checks pass.
bool SelfTest();

// One-line status used by the 1 Hz snapshot log:
//   proxyinput: snapshot head=(..) hand0=(..) hand1=(..) anchor=.. ...
void LogSnapshot(const InputSnapshot& snapshot, bool force = false);

}  // namespace tsv::proxy
