// Camera probe: intercept the transform-batch builder that writes the camera
// palette. The builder entry is module+0xEF1D90 and its destination base is
// rcx+0x80; the camera entry is at base+0x240. A return hook at
// module+0xB2E6AC applies a live yaw offset to a chosen base.
//
// The same post-process hook also runs a read-only skeleton probe once a second:
// it scans the transform job's TRS source array ([rbx+0x168], stride 0x30,
// count at [rbx+0xF8]) and logs the records whose position is within 250 cm of
// the last camera pose position (module+0x8072C0), i.e. the bones around the
// first-person head. Nothing is written.
//
// Live controls (polled every 500 ms, next to the DLL):
//   camera_target.txt  one hex base address (the palette base to modify)
//   camera_yaw.txt     one float, degrees (0 disables the write)
// With no target, the hook only logs unique camera-like palette bases so the
// right one can be chosen without guessing.

#include "game/CameraProbe.h"
#include "game/AnchorBubble.h"
#include "game/ArrowDeflect.h"
#include "game/BlockHit.h"
#include "game/BladeWipe.h"
#include "game/GameMove.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <iterator>
#include <string>
#include <mutex>
#include <thread>
#include <vector>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "platform/Probe.h"
#include "render/GadgetMeshData.h"
#include "render/MainDepth.h"
#include "render/PoseTrace.h"
#include "game/GrassDetail.h"
#include "debug/DebugTools.h"
#include "game/ArrowAssist.h"
#include "game/AutoCalibrate.h"
#include "game/AutoCalibration.h"
#include "game/ArrowHand.h"
#include "game/ArrowNock.h"
#include "game/CutscenePov.h"
#include "game/CutsceneSkipGame.h"
#include "game/GameSound.h"
#include "game/MainMenuGame.h"
#include "game/OccupationGame.h"
#include "game/SystemicDumpGame.h"
#include "game/JinBuffsGame.h"
#include "game/SkipProbeGame.h"
#include "game/SkipSeekProbe.h"
#include "game/FingerPose.h"
#include "game/GroundRay.h"
#include "game/BladeLayers.h"
#include "game/PropKind.h"
#include "game/BladeTouch.h"
#include "game/BowAnim.h"
#include "game/BowGrips.h"
#include "game/ContactSparks.h"
#include "game/DamagePowerGame.h"
#include "game/BloodGame.h"
#include "game/DeathProbeGame.h"
#include "game/DismemberGame.h"
#include "game/GashGame.h"
#include "game/HeadwearGame.h"
#include "game/TorsoGadgets.h"
#include "game/HandTouch.h"
#include "game/HeroRig.h"
#include "game/HiltAnchor.h"
#include "game/NativeArms.h"
#include "game/NativeSpine.h"
#include "game/NativeClimb.h"
#include "game/NativeFinisher.h"
#include "game/NativeHold.h"
#include "game/NativeHorse.h"
#include "game/NativeLegs.h"
#include "game/NativePosture.h"
#include "game/NativeDraw.h"
#include "game/NativeDrop.h"
#include "game/NativeSword.h"
#include "game/NativeWeight.h"
#include "game/NativeTurn.h"
#include "game/NativeStep.h"
#include "game/NearCull.h"
#include "game/CollarCap.h"
#include "game/BodyCull.h"
#include "game/ViewNear.h"
#include "game/HitLog.h"
#include "game/KageKubi.h"
#include "game/KageKubiGame.h"
#include "game/ChiHomuraGame.h"
#include "game/SmokeAtPoint.h"
#include "game/SmokeAtPointGame.h"
#include "game/HorseSword.h"
#include "game/IaiGame.h"
#include "game/GadgetCounts.h"
#include "game/InfiniteArrows.h"
#include "game/QuiverMesh.h"
#include "game/InfiniteResolveGame.h"
#include "game/MoreAttackers.h"
#include "game/MoreEnemies.h"
#include "game/MoveView.h"
#include "game/EyeAnchor.h"
#include "game/LeanBody.h"
#include "game/EnemyDefendGame.h"
#include "game/EnemyReactionGame.h"
#include "game/EnemyDodge.h"
#include "game/RealHit.h"
#include "game/CombatArbiter.h"
#include "game/FakeAttack.h"
#include "game/MoveSolveGame.h"
#include "game/MushinGame.h"
#include "game/Standoff.h"
#include "game/StandoffProbe.h"
#include "game/Recoil.h"
#include "game/ReinAnchor.h"
#include "game/ReinAttachProbe.h"
#include "game/ReinFollow.h"
#include "game/ReinMount.h"
#include "game/RoomFollow.h"
#include "game/MushinLayers.h"
#include "game/MushinStormGame.h"
#include "game/RoomMove.h"
#include "game/Sneak.h"
#include "game/SneakNotice.h"
#include "game/SelfTouch.h"
#include "game/SwingGate.h"
#include "game/Scabbard.h"
#include "game/SwordBody.h"
#include "game/Grab.h"
#include "game/GrabChoice.h"
#include "game/Tanto.h"
#include "game/HeldBlade.h"
#include "game/TouchBuzz.h"
#include "game/VrBow.h"
#include "game/WeaponPhysics.h"
#include "game/ShadowDistance.h"
#include "game/SteadyRender.h"
#include "game/ProxyBody.h"
#include "game/ProxyInput.h"
#include "game/SyncStereoGame.h"
#include "platform/CallSiteState.h"
#include "platform/PatternScan.h"
#include "xr/HeadTracking.h"
#include "xr/RideSteer.h"
#include "xr/ViGEmGamepad.h"

namespace tsv::camera {
namespace {

constexpr uintptr_t kBuilderEntry = 0xEF1D90;   // rcx = destination - 0x80
constexpr uintptr_t kBuilderReturn = 0xB2E6AC;  // after the builder call
constexpr uintptr_t kCameraOffset = 0x240;

SafetyHookMid g_entryHook;
SafetyHookMid g_returnHook;
SafetyHookMid g_renderHook;
SafetyHookMid g_postHook;
SafetyHookMid g_viewHook;    // View::SetPose
SafetyHookMid g_fovSetHook;  // View::SetFov
SafetyHookMid g_projectionHook;  // View projection rebuild
SafetyHookMid g_modelPoseHook;   // model-space skeletons, before world conversion
SafetyHookMid g_grassTileHook;   // see GrassDetail.h
SafetyHookMid g_swordTimerHook;  // see HoldTimer in NativeDraw.h
SafetyHookMid g_grassDrawHook;
SafetyHookMid g_steadyHook;       // see SteadyRender.h: after the game blends its volumes
SafetyHookMid g_nearHook;         // View::SetNear (ViewNear.h)
void ApplyPitchNear(uintptr_t view);  // view_near.txt down_cull, each update of the view
std::atomic<bool> g_steadyOn{false};  // steady_render.txt, not no_steady_render.txt
// cutscene_dof.txt: keep the game's depth of field in Jin's eyes (SteadyRender.h kEyePins).
std::atomic<bool> g_cutsceneDof{false};
std::atomic<uint64_t> g_eyePinBlends{0}, g_eyePinWrites{0};
bool g_cutsceneDofLogged = false;  // the control thread's
std::atomic<uint64_t> g_steadyBlends{0};   // blends seen
std::atomic<uint64_t> g_steadyForced{0};   // blends with the gameplay values forced
std::atomic<uint64_t> g_steadyWrites{0};   // values written
std::atomic<uint64_t> g_steadySkips{0};    // entries or sets not as expected
std::atomic<uint32_t> g_steadyMask{0};     // which pins were written (kPins order)
SafetyHookMid g_arrowTurnHook;    // the arrow's launch turns it (vr_bow.txt)
SafetyHookMid g_arrowLaunchHook;  // the arrow's launch velocity (vr_bow.txt)
std::atomic<bool> g_arrowAssist{true};  // no_arrow_assist.txt turns it off
SafetyHookMid g_ammoLaunchHook;   // any ammo's launch: thrown gadgets (torso_gadgets.txt)
std::atomic<bool> g_gadgetProbe{false};  // gadget_probe.txt: logs only
SafetyHookMid g_arrowCountHook;    // Jin's arrow counts are set (infinite_arrows.txt)
SafetyHookMid g_arrowSpilledHook;  // the horse's, on Iki (infinite_arrows.txt)
std::atomic<int> g_infiniteArrows{0};  // infinitearrows::Mode, as an int
std::atomic<float> g_grassScale{1.0f};  // grass_detail.txt
std::atomic<uint64_t> g_grassTileCalls{0};  // since it last changed
std::atomic<uint64_t> g_grassDrawCalls{0};

// Main module image range (set in Start).
uintptr_t g_mainImageBase = 0;
uintptr_t g_mainImageEnd = 0;
std::atomic<bool> g_installed{false};

thread_local uintptr_t t_base = 0;
thread_local uintptr_t t_source = 0;
thread_local uint32_t t_count = 0;

std::atomic<uintptr_t> g_targets[8]{};
std::atomic<int> g_targetCount{0};
std::atomic<float> g_yaw{0.0f};
std::atomic<float> g_pitch{0.0f};
std::atomic<float> g_up{0.0f};
std::atomic<float> g_upHeight{0.0f};
std::atomic<bool> g_controlRunning{false};
std::thread g_controlThread;
std::wstring g_dir;
// sneak.txt (game/Sneak.h): read with the other settings, used in PublishHeadOffset.
std::mutex g_sneakMutex;
sneak::Settings g_sneak;
bool g_sneakSaid = false;
std::atomic<uint64_t> g_scriptedTick{0};  // the last scripted shot of the main view

std::atomic<uint64_t> g_calls{0};
std::atomic<uint64_t> g_lastWriteLog{0};
std::atomic<uint64_t> g_lastStereoLog{0};
std::atomic<bool> g_cutsceneHold{false};
std::atomic<uint64_t> g_lastCutsceneLog{0};
std::atomic<float> g_headAnchorBoom{0.0f};
std::atomic<bool> g_firstPerson{false};
std::atomic<float> g_eyeHeight{0.0f};
std::atomic<uint64_t> g_lastStatusLog{0};
std::atomic<uint32_t> g_snapshotSeq{0};
Snapshot g_snapshot{};

// Seqlock-protected final eye pose from the pose-copy hook.
std::atomic<uint32_t> g_eyeSeq{0};
EyePose g_eyePose{};

// Last camera pose position seen at the pose-copy hook (module+0x8072C0).
// In first person this is Jin's head, which is the anchor for the skeleton
// bone probe below.
std::atomic<float> g_poseX{0.0f};
std::atomic<float> g_poseY{0.0f};
std::atomic<float> g_poseZ{0.0f};
std::atomic<bool> g_poseValid{false};
std::atomic<uintptr_t> g_lastView{0};  // View object from the pose-copy hook

void PublishSnapshot(const float matrix[16]) {
    g_snapshotSeq.fetch_add(1, std::memory_order_acq_rel);
    for (int i = 0; i < 3; ++i) {
        g_snapshot.right[i] = matrix[i];
        g_snapshot.up[i] = matrix[4 + i];
        g_snapshot.forward[i] = matrix[8 + i];
        g_snapshot.position[i] = matrix[12 + i];
    }
    g_snapshot.valid = true;
    g_snapshot.tickMs = GetTickCount64();
    g_snapshotSeq.fetch_add(1, std::memory_order_acq_rel);
    static bool logged = false;
    if (!logged) {
        logged = true;
        Log("camera: snapshot pos=(%.2f,%.2f,%.2f)", matrix[12], matrix[13], matrix[14]);
    }
}

// Seqlock publish of the level eye frame for the body anchor. The raw matrix rows
// are forward/left/up, so they must never be published as right/up/view.
void PublishEyePose(float heading, const float position[3], uint64_t tickMs) {
    const float c = std::cos(heading);
    const float s = std::sin(heading);
    g_eyeSeq.fetch_add(1, std::memory_order_acq_rel);
    g_eyePose.right[0] = s;
    g_eyePose.right[1] = -c;
    g_eyePose.right[2] = 0.0f;
    g_eyePose.up[0] = 0.0f;
    g_eyePose.up[1] = 0.0f;
    g_eyePose.up[2] = 1.0f;
    g_eyePose.view[0] = c;
    g_eyePose.view[1] = s;
    g_eyePose.view[2] = 0.0f;
    for (int i = 0; i < 3; ++i) {
        g_eyePose.position[i] = position[i];
    }
    g_eyePose.viewSign = 1.0f;
    g_eyePose.tickMs = tickMs;
    g_eyePose.valid = true;
    g_eyeSeq.fetch_add(1, std::memory_order_acq_rel);
}


// Unique camera-like bases logged for choosing a target.
constexpr int kMaxLogged = 128;
uintptr_t g_logged[kMaxLogged]{};
std::atomic<int> g_loggedCount{0};

bool ReadMatrix(uintptr_t address, float out[16]) {
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), 64);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool ReadBytes(uintptr_t address, void* out, size_t size) {
    if (!address || !out || !size) {
        return false;
    }
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool WriteMatrix(uintptr_t address, const float values[16]) {
    __try {
        std::memcpy(reinterpret_cast<void*>(address), values, 64);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool ReadQword(uintptr_t address, uint64_t* out) {
    if (!address || !out) {
        return false;
    }
    __try {
        *out = *reinterpret_cast<const uint64_t*>(address);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Number of bytes starting at address that are committed, readable and free of
// guard pages, capped at limit. VirtualQuery never faults, so this is safe on a
// stale or session-specific pointer.
size_t ReadableExtent(uintptr_t address, size_t limit) {
    if (!address || !limit) {
        return 0;
    }
    size_t extent = 0;
    uintptr_t cursor = address;
    while (extent < limit) {
        MEMORY_BASIC_INFORMATION info{};
        if (VirtualQuery(reinterpret_cast<void*>(cursor), &info, sizeof(info)) !=
            sizeof(info)) {
            break;
        }
        if (info.State != MEM_COMMIT ||
            (info.Protect & (PAGE_NOACCESS | PAGE_GUARD)) != 0) {
            break;
        }
        const uintptr_t regionEnd =
            reinterpret_cast<uintptr_t>(info.BaseAddress) + info.RegionSize;
        if (regionEnd <= cursor) {
            break;
        }
        const size_t room = static_cast<size_t>(regionEnd - cursor);
        const size_t want = limit - extent;
        extent += room < want ? room : want;
        cursor = regionEnd;
    }
    return extent;
}

// One TRS source record: quat at +0x00, position at +0x10, scale at +0x20.
bool ReadBoneRecord(uintptr_t address, float quat[4], float position[4],
                    float scale[4]) {
    __try {
        std::memcpy(quat, reinterpret_cast<const void*>(address), 16);
        std::memcpy(position, reinterpret_cast<const void*>(address + 0x10), 16);
        std::memcpy(scale, reinterpret_cast<const void*>(address + 0x20), 16);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool CameraLike(const float m[16]) {
    for (int i = 0; i < 16; ++i) {
        if (!std::isfinite(m[i]) || std::fabs(m[i]) > 1.0e7f) {
            return false;
        }
    }
    // Affine: bottom row 0,0,0,1 (row-major) or bottom column 0,0,0,1.
    const bool rowAffine = std::fabs(m[12]) < 0.01f && std::fabs(m[13]) < 0.01f &&
                           std::fabs(m[14]) < 0.01f && std::fabs(m[15] - 1.0f) < 0.01f;
    const bool colAffine = std::fabs(m[3]) < 0.01f && std::fabs(m[7]) < 0.01f &&
                           std::fabs(m[11]) < 0.01f && std::fabs(m[15] - 1.0f) < 0.01f;
    if (!rowAffine && !colAffine) {
        return false;
    }
    const auto len = [](float x, float y, float z) {
        return std::sqrt(x * x + y * y + z * z);
    };
    const float n0 = len(m[0], m[1], m[2]);
    const float n1 = len(m[4], m[5], m[6]);
    const float n2 = len(m[8], m[9], m[10]);
    if (std::fabs(n0 - 1.0f) > 0.1f || std::fabs(n1 - 1.0f) > 0.1f ||
        std::fabs(n2 - 1.0f) > 0.1f) {
        return false;
    }
    const auto dot = [](float ax, float ay, float az, float bx, float by, float bz) {
        return ax * bx + ay * by + az * bz;
    };
    if (std::fabs(dot(m[0], m[1], m[2], m[4], m[5], m[6])) > 0.1f ||
        std::fabs(dot(m[0], m[1], m[2], m[8], m[9], m[10])) > 0.1f ||
        std::fabs(dot(m[4], m[5], m[6], m[8], m[9], m[10])) > 0.1f) {
        return false;
    }
    const float sum = std::fabs(m[0]) + std::fabs(m[1]) + std::fabs(m[2]) +
                      std::fabs(m[4]) + std::fabs(m[5]) + std::fabs(m[6]);
    return sum > 0.05f;
}

void ApplyYaw(float m[16], float degrees) {
    const float angle = degrees * 3.14159265358979f / 180.0f;
    const float c = std::cos(angle);
    const float s = std::sin(angle);
    for (int i = 0; i < 3; ++i) {
        const float x = m[i * 4];
        const float y = m[i * 4 + 1];
        m[i * 4] = c * x - s * y;
        m[i * 4 + 1] = s * x + c * y;
    }
}

void ApplyPitch(float m[16], float degrees) {
    const float angle = degrees * 3.14159265358979f / 180.0f;
    const float c = std::cos(angle);
    const float s = std::sin(angle);
    for (int i = 0; i < 3; ++i) {
        const float up = m[4 + i];
        const float forward = m[8 + i];
        m[4 + i] = up * c + forward * s;
        m[8 + i] = forward * c - up * s;
    }
}

bool AlreadyLogged(uintptr_t base) {
    const int count = g_loggedCount.load(std::memory_order_relaxed);
    for (int i = 0; i < count; ++i) {
        if (g_logged[i] == base) {
            return true;
        }
    }
    return false;
}

void LogCameraBase(uintptr_t base, const float m[16]) {
    if (AlreadyLogged(base)) {
        return;
    }
    const int slot = g_loggedCount.fetch_add(1);
    if (slot >= kMaxLogged) {
        g_loggedCount.store(kMaxLogged);
        return;
    }
    g_logged[slot] = base;
    Log("camera: candidate base=%p camera=%p t=(%.2f,%.2f,%.2f)", reinterpret_cast<void*>(base),
        reinterpret_cast<void*>(base + kCameraOffset), m[12], m[13], m[14]);
}

// rig_scan.txt next to the exe enables the skeleton diagnostics: the 1 Hz heap
// scan, the bone probe and the per-bone rig dump. They only write log lines, and
// two of them run on the game's camera path. RigScanThread refreshes the flag.
std::atomic<bool> g_rigDiagnostics{false};

// ------------------------------------------------------------- camera lock
//
// View object (build v1053.9.0623.1807): +0x100 pose, +0x670 vertical FOV (rad),
// +0x67C aspect, +0x680 tanH, +0x684 tanV. View::SetPose(view, matrix) is
// module+0x8072C0 and View::SetFov(view, radians) is module+0x8073C0.
//
// The main view is the object at module+0x1EF09D0 (read by the spawn/warp code at
// +0x9170AF). Whoever sets its pose owns the camera, and the return address names
// the owner: the gameplay camera, a spawn/warp, or a scripted camera (the
// +0xA3xxxx family: main menu, cutscenes, staged screens). This is the
// menu/cutscene/gameplay signal; no map coordinates are involved.
constexpr uint32_t kSetPose = 0x8072C0;
constexpr uint32_t kSetFov = 0x8073C0;
constexpr uint32_t kRebuildProjection = 0x8083A0;  // builds +0x200 from tanH/tanV
constexpr uint32_t kMainView = 0x1EF09D0;
// view+0x808 is Jin's pawn. Verified live 2026-11-29: vtable +0x1214EF0 (type 15),
// 200/200 health, and skeleton bone lengths within 0.05 cm of the GLB.
constexpr uint32_t kViewPawn = 0x808;
constexpr uint32_t kHeroVtable = 0x1214EF0;
// Row 0 of the root matrix is forward. Read live on 2026-11-29: it equalled palette
// entry 0, at 175.4 degrees, and the last logged pose gave 175.3.
constexpr uint32_t kPawnRoot = 0x150;
constexpr uint32_t kPawnPosition = 0x180;  // row 3 of the root matrix
// What Jin rides, or null on foot. Compared live on 2026-11-29: the same object in
// 24 copies of his data from two rides, null in 12 copies on foot. While riding,
// +0x140 was that object + 0x130.
constexpr uint32_t kPawnMount = 0xAE8;
// 3 best fits "feet off the ground" (climbing, but also any jump), and 2 the rest, so
// this alone cannot tell climbing: see NativeClimb.h. Compared live on 2026-11-29.
constexpr uint32_t kPawnAirborne = 0xA80;
// 1 on a thatched roof, 0 elsewhere. Compared live on 2026-11-29 (see NativeClimb.h).
constexpr uint32_t kPawnThatch = 0x6C0;
// The horse is laid out like Jin: root at +0x150, palette at +0x278 (recorded live on
// 2026-11-29, one horse, 123 matrices near him). Any other mount is left alone.
constexpr uint32_t kHorseVtable = 0x1270860;
constexpr uint32_t kPawnPalette = 0x278;   // world matrices; joint i is entry i + 1
constexpr uint32_t kHeadJoint = 18;
// The skull and hair follow joint 17, not joint 18. Checked on screen on 2026-11-29
// with pose_test.txt mode 3, raising joints by 1 m: 17 lifts the hair and the back
// of the head; 18 alone moves nothing visible; 19-483 stretch the face; 484-493
// show nothing; 12 pulls up the neck and collar; 13, 15 and 16 show nothing and 14
// barely moves. Joint 17 and everything below it must collapse together: leaving 17
// in place stretched the face and hair between the two. Joint 18 is still the
// camera's head position. The arms branch off joint 10.
constexpr uint32_t kSkullJoint = 17;
// The last of the head's joints: the skull's subtree is 17 to 493 (477 joints).
constexpr uint32_t kLastHeadJoint = 493;
constexpr uint32_t kNeckBaseJoint = 12;
// Skeleton job (rbx): local TRS at +0x168 -> model-space matrices in a temporary
// buffer (rsi), complete at +0xB2E6AC -> world matrices in [rbx+0x98] (count at
// +0xF8), complete at +0xB2E7F9. Model space is Jin's root frame; the job's world
// matrix is [rbx]..[rbx+0x30].
//
// Edit the MODEL-SPACE buffer. Checked on screen on 2026-11-29 in third person, by
// raising every joint 1 m: at +0xB2E6AC Jin floats (466 edits), while at +0xB2E7F9
// nothing changes on screen (427 edits). The world matrices are a gameplay copy
// made from the edited ones. Edits last one pose; pose_test.txt repeats the check.
constexpr uint32_t kModelPoseDone = 0xB2E6AC;
constexpr uint32_t kJobOutput = 0x98;
constexpr uint32_t kJobCount = 0xF8;
constexpr uint32_t kGameplayReturn = 0x6740C1;
constexpr uint32_t kWarpReturn = 0x9170CC;

enum class CameraKind { Other, Player, Scripted };

const char* KindName(CameraKind kind) {
    return kind == CameraKind::Player ? "player"
                                      : (kind == CameraKind::Scripted ? "scripted" : "other");
}

// Camera owners (return addresses of View::SetPose) that stay in Jin's head as the
// gameplay one does: a finisher in 3D, not the game's flat shot of it.
// first_person_cameras.txt, one hex offset a line. None by default.
std::atomic<uint32_t> g_firstPersonSites[8]{};

bool HeroInFinisher();

// Unknown owners of the main view count as scripted: the virtual screen is always
// safe, while driving an unknown camera from the head is not.
CameraKind KindOf(uintptr_t view, uintptr_t mainView, uint32_t returnRva) {
    // A warp is a one-off placement (spawn, load, even behind the main menu). It
    // says nothing about who owns the camera, so it never changes the mode.
    if (!mainView || view != mainView || returnRva == kWarpReturn) {
        return CameraKind::Other;
    }
    if (returnRva == kGameplayReturn) {
        return CameraKind::Player;
    }
    // first_person_cameras.txt: other owners kept in Jin's head, such as a finisher's.
    for (const std::atomic<uint32_t>& site : g_firstPersonSites) {
        if (returnRva != 0 && site.load(std::memory_order_relaxed) == returnRva) {
            return CameraKind::Player;
        }
    }
    // standoffs.txt: the standoff's own cameras (its approach, face-off and strike) are kept
    // in Jin's head too, so it plays in VR, and the floating UI's screen (which opens for a
    // scripted camera) does not take over (Standoff.h KeepView).
    if (returnRva != 0 && standoff::KeepView()) {
        return CameraKind::Player;
    }
    return CameraKind::Scripted;
}

std::atomic<uintptr_t> g_lockedView{0};
std::atomic<uint64_t> g_lockTick{0};
std::atomic<float> g_nativeFov{0.0f};
// Extra frames between a camera update and the Present that shows it. Measured 0
// on 2026-11-29 (tools/analyze_pose_trace.py, 2560x1440 at ~140 fps): image motion
// matches the newest update to 0.005 deg; one frame off is 37 times worse and looks
// like shaking. Re-measure after changing anything that affects render-ahead.
std::atomic<int> g_poseLatency{0};
std::atomic<float> g_gazeMinusCamera{0.0f};
std::atomic<float> g_eyeForward{0.0f};  // head joint to eyes, cm (eye_offset.txt)
std::atomic<float> g_eyeUp{8.0f};
std::atomic<bool> g_fillView{true};
std::atomic<bool> g_hideHead{true};
std::atomic<bool> g_pairStereo{false};  // stereo_on.txt
std::atomic<bool> g_jinArms{true};      // no_jin_arms.txt turns them off
std::atomic<bool> g_bodyFollow{true};   // no_body_follow.txt turns it off
std::atomic<float> g_neckBack{nativespine::kNeckBack};  // neck_offset.txt, cm
std::atomic<float> g_neckDown{nativespine::kNeckDown};
std::atomic<bool> g_bodyTest{false};    // body_test.txt: fixed lean and twist
std::atomic<float> g_bodyTestForward{0.0f};
std::atomic<float> g_bodyTestLeft{0.0f};
std::atomic<float> g_bodyTestTwist{0.0f};
std::atomic<float> g_bodyTestDrop{0.0f};
std::atomic<bool> g_legFollow{true};    // no_leg_follow.txt turns it off
std::atomic<bool> g_bodyTurnOn{true};   // no_body_turn.txt turns it off
std::atomic<bool> g_pairHold{true};     // no_pair_hold.txt turns it off
std::atomic<bool> g_horseHold{true};    // no_horse_hold.txt turns it off
std::atomic<bool> g_walkTurn{true};     // no_walk_turn.txt turns it off
// How far the drawn body is turned from Jin's root, radians. The camera adds it so
// that recentering faces the way the drawn body does.
std::atomic<float> g_bodyTurn{0.0f};
// The world heading of the drawn body. Only used while g_bodyTurn is not zero. Unlike
// the turn, it does not jump when the game turns his root.
std::atomic<float> g_drawnHeading{0.0f};
std::atomic<bool> g_uprightOn{true};    // no_upright.txt turns it off
std::atomic<bool> g_seatOn{true};       // no_riding_upright.txt turns it off
std::atomic<bool> g_squareOn{true};     // no_square.txt turns it off
std::atomic<bool> g_reachBuffer{true};  // no_reach_buffer.txt turns it off
std::atomic<bool> g_climbRelease{true};  // no_climb_release.txt turns it off
std::atomic<bool> g_rollRelease{true};   // no_roll_release.txt turns it off
// In the game's own moves the view is on Jin's head, unsmoothed (MoveView.h).
std::atomic<bool> g_moveView{true};      // no_move_view.txt turns it off
std::atomic<bool> g_thatchHop{true};     // no_thatch_hop.txt turns it off
std::atomic<bool> g_thatchHide{true};    // no_thatch_hide.txt turns it off
// Off: it takes his shadow too, which the player wants kept. riding_hide.txt turns it
// on for tests only, until he can be hidden in the view alone.
std::atomic<bool> g_saddleHide{false};
std::atomic<bool> g_horseBack{true};     // no_horse_back.txt turns it off
std::atomic<bool> g_horseTurn{true};     // no_horse_turn.txt turns it off
std::atomic<bool> g_horseStraight{true};  // no_horse_straight.txt turns it off
// The world heading of the horse as it is drawn (the game's plus the drawn turn while it
// backs up), and GetTickCount64 when it was set. The left stick steers from it.
std::atomic<float> g_horseHeading{0.0f};
std::atomic<uint64_t> g_horseHeadingTick{0};
// horse_gaze_steer.txt lets the view steer the horse, as the game does.
std::atomic<bool> g_horseByStick{xr::kHorseByStickOnly};
// auto_center.txt: <foot start deg> <foot wait s>, for turning Jin's body standing.
std::atomic<float> g_standStart{nativeturn::kStandStart};
std::atomic<float> g_standWait{nativeturn::kStandWait};
// ride_camera.txt: <height time s> <cull radius cm>. A time of 0 leaves the eye's height
// as the head puts it; a radius of 0 hides nothing near the eye.
std::atomic<float> g_rideTime{cameramath::RideHeight::kTime};
std::atomic<float> g_cullRadius{nearcull::kRadius};
// view_near.txt (ViewNear.h, docs/CUTSCENE-FLICKER.md): the near plane of the mod's views.
std::mutex g_viewNearMutex;
viewnear::Settings g_viewNear;
std::atomic<float> g_nearAsked{-1.0f};  // what the game asked for last, cm (the log)
std::atomic<float> g_nearGiven{-1.0f};  // what the view got, cm
std::atomic<bool> g_nearInCutscene{false};  // the last call was for Jin's eyes in a cutscene
std::atomic<uint64_t> g_nearCalls{0}, g_nearChanged{0};
std::atomic<uint32_t> g_culled{0};       // joints hidden near the eye in the last pose
std::atomic<float> g_seatLift{0.0f};     // cm the upper body was lifted in the last pose
std::atomic<float> g_rideSmoothed{0.0f};  // most cm the eye's height was moved, for the log
std::atomic<bool> g_swordHold{true};      // no_sword_hold.txt turns it off
std::atomic<bool> g_swordDraw{true};      // no_sword_draw.txt turns it off
std::atomic<float> g_swordCurve{nativedraw::kCurve};  // sword_curve.txt, cm
std::atomic<float> g_swordLevel{nativedraw::kLevel};  // its second number, cm
std::atomic<bool> g_swordTurn{true};       // no_sword_turn.txt turns it off
std::atomic<bool> g_holsterTurned{false};  // it is turned in this pose
std::atomic<bool> g_highlight{true};       // no_highlight.txt turns it off
// The tanto (tanto.txt, Tanto.h, docs/TANTO.md).
std::mutex g_tantoMutex;
tanto::Config g_tantoConfig;              // tanto.txt (g_tantoMutex)
// Either blade in either hand, either way (dual_wield.txt, DualWield.h, docs/DUAL-WIELD.md).
// The owner, 2026-12-06: "Make sure both weapons can be held both ways, so reverse grip and
// forward grip. [...] you should be able to block and attack with either one."
std::mutex g_dualMutex;
dualwield::Config g_dualConfig;           // dual_wield.txt (g_dualMutex)
// dual_wield.txt as read last.
dualwield::Config DualConfig() {
    std::lock_guard lock(g_dualMutex);
    return g_dualConfig;
}
// Which hand holds each blade (1 the right, 0 the left) and which way (dualwield::Grip). The
// katana's hand is the one that plays the hilt's part in NativeDraw (its `1`), the tanto's the
// one that took it; both go back to the right hand when the blade is put away.
std::atomic<int> g_katanaSide{1};
std::atomic<int> g_katanaWay{0};   // Forward
std::atomic<int> g_tantoSide{1};
std::atomic<int> g_tantoWay{1};    // Reverse (bout 155)
// The player's hands as PoseJinArms last found them (model space): each one's joint frame
// (DualWield.h HandJoint) and where a blade held forward in it would point, for the grip at a
// take and the pass.
std::mutex g_handsMutex;
float g_handJoint[2][16] = {};
bool g_handJointKnown[2] = {};
uint64_t g_handJointTick = 0;
std::atomic<bool> g_tantoProbe{false};    // tanto_probe.txt: Jin's carried things every 2 s
std::atomic<bool> g_tantoGrip{false};     // the right hand holds the tanto: its fingers close
std::atomic<bool> g_tantoClaim{false};    // a right grip pressed now is the tanto's, not the katana's
std::atomic<bool> g_tantoOut{false};      // the tanto is out of its sheath (the right hand is its)
// dual_wield.txt: the same for the left hand (the tanto drawn or taken over by it).
std::atomic<bool> g_tantoOutLeft{false};   // out of its sheath, in the left hand's care
std::atomic<bool> g_tantoClaimLeft{false};  // a left grip pressed now is the tanto's
// The tanto's sheath in the left hand (Scabbard.h, bout 169): a left grip pressed now is the
// sheath's (not the katana's scabbard's), and the sheath is held.
std::atomic<bool> g_sheathClaim{false};
std::atomic<bool> g_sheathHeld{false};
// The owner, 2026-12-06: "Tanto needs force pull and tanto scabbard should also be grippable
// and droppable" (Tanto.h ChoosePull, Scabbard.h SheathHold). The sheath in the RIGHT hand
// (g_sheathHeld is the left's); and each hand's grip that goes to the tanto's loose thing (the
// tanto or its sheath on the ground) in the next image, so the katana's own pull of the same
// hand (DriveDraw: canPickUp, canPickScabbard) leaves that press alone.
std::atomic<bool> g_sheathHeldRight{false};
std::atomic<bool> g_tantoYield[2] = {};
// scabbard.txt (Scabbard.h): a held scabbard or sheath blocks and hits (g_scabbardMutex).
std::mutex g_scabbardMutex;
scabbard::Config g_scabbardConfig;
std::atomic<uint32_t> g_giveBacks{0};     // the katana given back (a load, fast travel, alive again)
std::atomic<float> g_crouchDrop{0.0f};    // the legs' drop (cm): the player crouches
// Grabs by the palm's way (GrabChoice.h, bout 155): each hand's palm (out of it, Jin's model
// space) from the last pose, grab_prefer.txt's weights, the nearest gadget each hand may take
// (from the gadgets' last measure), and what the right grip would take now.
std::mutex g_grabMutex;
float g_palm[2][3] = {};
uint64_t g_palmTick[2] = {};
float g_fingersWay[2][3] = {};  // each hand's fingers' way (Jin's model space): the force pull's aim
grab::Weights g_grabWeights;
float g_gadgetNear[2] = {-1.0f, -1.0f};
float g_gadgetReach[2] = {};
std::atomic<int> g_rightPick{0};        // tanto::Pick, by the palm's way
std::atomic<uint64_t> g_rightPickTick{0};  // when it was decided by the palm's way, 0 never
// The grab system (Grab.h, docs/GRAB-SYSTEM.md). grab_system.txt: the shadow (phase 2, on unless
// `noshadow`) and the selection (phase 3, on while the file is there). GrabShadow, at the end of
// each image's pose, writes what each hand hovers (grabsys::ItemId, -1 none) and which items the
// core models now (a bit per id: not Absent); the old paths' picks read them in the next image.
std::mutex g_grabSysMutex;
grabsys::Config g_grabSysConfig;  // under g_grabSysMutex
std::atomic<bool> g_grabSelect{false};
std::atomic<int> g_grabHover[2] = {-1, -1};
std::atomic<uint32_t> g_grabModelled{0};
std::atomic<uint64_t> g_grabHoverTick{0};  // 0: never
// What DriveTanto saw of the tanto and its sheath this image, and MeasureGadgets and
// MeasureBowReach of the gadgets, the bow and the quiver, for GrabShadow (under
// g_grabSysMutex).
struct GrabTantoSeen {
    bool known = false;
    float sheath[16] = {};  // model space, where it is shown (on the belt or in a hand)
    float handle = -4.7f, length = 26.0f;
    int tantoSide = -1;     // in that hand; -1 in its sheath or lying
    bool tantoStored = false;
    int sheathSide = -1;    // in that hand; -1 not held
    bool sheathOnBody = false;
    bool crouched = false;
};
GrabTantoSeen g_grabTanto;
struct GrabPlacesSeen {
    uint64_t gadgetTick = 0, bowTick = 0;
    bool gadget[torsogadgets::kItems] = {};
    float from[torsogadgets::kItems][3] = {}, to[torsogadgets::kItems][3] = {};
    bool bow = false, quiver = false;
    float bowAt[3] = {}, quiverAt[3] = {};
};
GrabPlacesSeen g_grabPlaces;

// Phase 3 (grab_system.txt there): the selection goes through the core while its hover is fresh
// (GrabShadow wrote it within 200 ms); else the old choosers decide, as before.
bool GrabSelects() {
    if (!g_grabSelect.load(std::memory_order_relaxed)) {
        return false;
    }
    const uint64_t tick = g_grabHoverTick.load(std::memory_order_relaxed);
    return tick != 0 && GetTickCount64() - tick <= 200;
}

int GrabHover(int side) {
    return side == 0 || side == 1 ? g_grabHover[side].load(std::memory_order_relaxed) : -1;
}

// Whether the old path for thing `id` (grabsys::ItemId) may take a press of hand `side` now:
// the press takes only the hovered handle; with nothing hovered, only a thing the core does not
// model now (lying on the ground or flying: the old pick-ups, catches and pulls, phase 7).
// Always with the selection off.
bool GrabAllows(int side, int id) {
    if (!GrabSelects()) {
        return true;
    }
    const int hover = GrabHover(side);
    if (hover >= 0) {
        return hover == id;
    }
    return id < 0 || id >= 32 ||
           ((g_grabModelled.load(std::memory_order_relaxed) >> id) & 1u) == 0;
}

// The gadget of a TorsoGadgets.h place as the core's item (-1 one it does not model).
int GrabGadgetId(torsogadgets::Item item) {
    switch (item) {
        case torsogadgets::Item::Gourd: return grabsys::kGourd;
        case torsogadgets::Item::Kunai: return grabsys::kKunai;
        case torsogadgets::Item::Sticky: return grabsys::kSticky;
        case torsogadgets::Item::Smoke: return grabsys::kSmoke;
        default: return -1;
    }
}
std::atomic<bool> g_gadgetMeshes{true};    // no_gadget_meshes.txt turns them off
std::atomic<bool> g_bowBend{false};        // bow_bend.txt: the hand's pull poses the bow
// bow_nock.txt's anim: the game's share of Jin's arms with the bow now (BowAnimArms), for the
// arrow's log (NockArrow; the arrow is solved from the posed hands whatever it is).
std::atomic<float> g_bowAnimShare{0.0f};
// The right hand with an arrow (ArrowHand.h), from the last pose of his fingers (PoseFingers):
// how far its free hold and its hook on the string are in, 0 to 1. The hook straightens the
// player's share of the draw hand (PoseJinArms) and is where the nock is (DrawNock).
std::atomic<float> g_arrowFree{0.0f};
std::atomic<float> g_arrowHooked{0.0f};
std::atomic<bool> g_blockEffects{true};    // no_block_effects.txt turns them off
// The push on the hand that holds the drawn blade (recoil.txt, Recoil.h), in the world (cm):
// KickBlade sets it, and the next image's right arm goes with it (PoseJinArms).
std::mutex g_recoilMutex;
float g_recoilShift[3] = {};
uint64_t g_recoilTick = 0;  // 0: none
constexpr float kBothHandsCm = 12.0f;  // the real left hand this near the hilt: both hands
std::atomic<float> g_swordWeight{1.0f};    // sword_weight.txt, 0 (off) to 2
std::atomic<bool> g_realisticGrab{false};  // realistic_grab.txt: no force pull
// The sword around the horse (HorseSword.h).
std::atomic<bool> g_dismountDraw{false};  // dismount_draw.txt turns it on
std::atomic<bool> g_horseSword{false};    // horse_sword.txt turns it on, with its buttons
std::mutex g_horsePlanMutex;
horsesword::Plan g_horsePlan = horsesword::DefaultHorse();  // under g_horsePlanMutex
horsesword::Plan g_airPlan = horsesword::DefaultAir();      // the same
// cm from each hand to where its grip takes the scabbard (left) or the hilt (right), -1 none,
// for the reins (Reins.h Pose::other). Written by DriveDraw.
std::atomic<float> g_swordReach[2] = {-1.0f, -1.0f};
// His hands on the reins (ReinAnchor.h): on unless no_rein_anchors.txt. The horse's pose
// (NoteReinEnds) gives where the reins' ends are in his model space, and where its joint 8,
// his seat, is in the world, to compare with his root.
std::atomic<bool> g_reinAnchors{false};
std::mutex g_reinEndsMutex;
float g_reinEnds[2][3] = {};  // under g_reinEndsMutex, as the rest
float g_reinSeat[3] = {};
uint64_t g_reinEndsTick = 0;  // 0: never
bool g_reinBitsKnown = false;  // the bits, as the ends (bout 139: the reins as seen)
float g_reinBits[2][3] = {};
// The reins follow his hands (ReinFollow.h): on unless no_reins_follow_hands.txt, which puts
// his hands back on the saddle. PoseJinArms writes where his fists are (his model space) and
// how far they are on the reins; the horse's pose (PinReinsToHands) moves the rein ends there.
std::atomic<bool> g_reinsFollow{false};  // set from the files at once, and logged
std::mutex g_reinFistMutex;
float g_reinFist[2][3] = {};       // under g_reinFistMutex, as the rest
float g_reinFistWeight[2] = {};
uint64_t g_reinFistTick = 0;  // 0: never
// The horse Jin rode last (a known horse, kHorseVtable), for getting on it by its reins
// (ReinMount.h). Checked again before each read: it may be gone.
std::atomic<uintptr_t> g_lastHorse{0};

// Reads a switch file that may name the buttons that draw the sword (HorseSword.h).
void PollSwordButtons(const wchar_t* name, const char* where, const horsesword::Plan& fallback,
                      std::atomic<bool>* on, horsesword::Plan* plan);
std::atomic<bool> g_roomScale{false};      // room_scale.txt turns it on
// room_scale.txt's mode (RoomFollow.h): strict (his neck kept under the player's) unless it
// says `legacy`; and the strict wall lead, cm.
std::atomic<bool> g_roomStrict{true};
std::atomic<float> g_roomLead{10.0f};
// The bubble's eye over his drawn neck base (cm, world up) in the last image, for the room
// scale's log line.
std::atomic<float> g_eyeOverNeck{NAN};
std::atomic<uint64_t> g_eyeOverNeckTick{0};
std::atomic<bool> g_anchors{false};        // anchors.txt turns it on
std::atomic<float> g_hiltSlide{0.0f};      // cm along the hilt (see HiltAnchor.h)
std::atomic<float> g_leftToHilt{hilt::LeftHold::kNone};  // cm, one image ago
std::atomic<bool> g_leftOnHilt{false};
std::atomic<float> g_leftSlide{0.0f};  // where along the hilt it holds (hilt::LeftHold slide)
// How much of the left arm the player has (NativeArms.h LeftArmKeep): g_control, or more in
// a pair while one hand holds the sword.
std::atomic<float> g_leftControl{1.0f};
std::atomic<float> g_leftShare{0.0f};  // how far it is on the hilt: 0 to 1
// blade_wipe.txt (BladeWipe.h): its settings, and what the last image's wipe did. The game's
// share of each arm (0 left, 1 right) is used by PoseOneArm in the next image; the pinch is
// the left fingers' grip on the blade.
std::mutex g_wipeMutex;
bladewipe::Config g_wipeConfig;  // under g_wipeMutex
std::atomic<float> g_wipeShare[2] = {0.0f, 0.0f};
std::atomic<float> g_wipePinch{0.0f};
std::atomic<bool> g_wipeHolds{false};
// GetTickCount64 of the last wipe DONE: the left trigger that pinched the blade is the
// wipe's, not the bow's, while the game puts the sword away for its clean (NativeDraw redraws).
std::atomic<uint64_t> g_wipeDoneTick{0};
std::atomic<bool> g_fingers{false};        // fingers.txt turns it on
std::atomic<bool> g_openHand{false};       // open_hand.txt turns it on
std::atomic<bool> g_handTouch{false};      // hand_touch.txt turns it on
std::atomic<bool> g_selfTouch{false};      // self_touch.txt turns it on
std::atomic<bool> g_touchHaptics{true};    // no_touch_haptics.txt turns it off
std::atomic<bool> g_physicalSword{false};  // physical_sword.txt turns it on
// Its numbers: how readily the sword turns round the hand (cm, see BladeTouch.h), and the
// flags of what stops it (groundray::CastSolid).
std::atomic<float> g_swordTurnLength{bladetouch::kTurnLength};
std::atomic<uint32_t> g_swordMask{groundray::kSolidFlag};
// blade_layers.txt (BladeLayers.h, docs/BLADE-TREES.md): what the second ray stops at, and the
// bladeprobe: log lines. Without the file, the defaults.
std::atomic<uint32_t> g_bladeExtra{bladelayers::kExtra};
std::atomic<uint32_t> g_bladeSkip{bladelayers::kSkip};
std::atomic<uint32_t> g_bladeSoft{bladelayers::kSoft};
std::atomic<bool> g_bladeProbe{true};
std::atomic<bool> g_swordTouching{false};  // it is held out of something now
std::atomic<bool> g_swordBody{true};       // no_sword_body.txt turns it off (SwordBody.h)
std::atomic<float> g_handEmpty[2] = {0.0f, 0.0f};  // how far each hand holds nothing, 0 to 1
std::atomic<bool> g_roomSteps{true};       // no_room_steps.txt
std::atomic<uint64_t> g_roomOkTick{0};     // when Jin was last on foot, not in a climb or roll
std::atomic<bool> g_groundRays{true};      // no_ground_rays.txt
std::atomic<bool> g_bladeStick{true};      // no_blade_stick.txt
// weapon_physics.txt: a dropped or thrown katana, tanto or scabbard is a rigid body
// (WeaponPhysics.h). No file is on; `off` is the old drop.
std::mutex g_weaponPhysicsMutex;
weaponphysics::Config g_weaponPhysics;
weaponphysics::Config WeaponPhysicsConfig() {
    std::lock_guard lock(g_weaponPhysicsMutex);
    return g_weaponPhysics;
}
std::atomic<float> g_pullSpeed{nativedrop::kPullSpeed};  // force_pull_speed.txt, cm/s
// How much of Jin's arms and lean the player has, 0 (climbing or rolling) to 1.
std::atomic<float> g_control{1.0f};
// The player's share of his hands' turn (NativeFinisher.h): at least the control.
std::atomic<float> g_turnShare{1.0f};
// How upright he is kept, 0 to 1. The camera and the pose use the same value.
std::atomic<float> g_upright{0.0f};
std::atomic<float> g_palmLength{2.0f};  // grip to wrist along the hand, cm
std::atomic<float> g_liftStart{25.0f};  // wrist bend in degrees (elbow_lift.txt)
std::atomic<float> g_liftFull{80.0f};
std::atomic<float> g_palmDepth{3.0f};   // grip to wrist toward the back of the hand, cm

// What the skeleton hook needs to put Jin's hands on the controllers. Positions are
// kept relative to Jin's root, like the model-space pose the hook edits,
// so the hands do not trail a frame behind while he moves (the game adds the root). Updated by every
// camera update. The controllers are sampled in the skeleton hook instead (see
// SampleHands).
struct HandFrame {
    uint64_t tick = 0;
    float eyeFromRoot[3] = {};
    float viewFromRoot[3] = {};  // the view itself, with the player's head, from his root
    float viewForward[3] = {1.0f, 0.0f, 0.0f};  // the view's forward, game space (unit)
    float turn = 0.0f;     // XR space to game space, radians about +Z
    float lean[3] = {};    // movement of the player's neck, game space, cm
    float gaze = 0.0f;     // heading of the player's head
    float facing = 0.0f;   // heading of the player's straight ahead
    float root[3] = {};    // Jin's root as the camera saw it (only logged)
    float recenter[3] = {};
    bool valid[2] = {false, false};
    float position[2][3] = {};
    float orientation[2][4] = {};
};
std::mutex g_handMutex;
HandFrame g_handFrame;
std::atomic<int64_t> g_cameraQpc{0};
std::atomic<int> g_cameraEye{-1};  // eye of the last camera update, -1 = mono
// Jin's recent palettes (the game may alternate buffers). Written by OnSetPose,
// read by the animation worker threads.
std::atomic<uintptr_t> g_heroPalettes[4]{};
std::atomic<uint32_t> g_heroPaletteNext{0};
// The palettes of the horse he is riding. Cleared when he is not riding one.
std::atomic<uintptr_t> g_horsePalettes[4]{};
std::atomic<uint32_t> g_horsePaletteNext{0};
std::atomic<uintptr_t> g_heroPawn{0};  // set only after its vtable was checked
// The skull joint and everything below it. Immutable once g_headJointsReady is set.
std::vector<uint32_t> g_headJoints;
std::atomic<bool> g_headJointsReady{false};
std::atomic<uint64_t> g_headHidden{0};

// Jin's head relative to his root (game axes, cm), read from each pose BEFORE the
// head joints are edited. The camera anchor must use this: the skeleton the game
// publishes afterwards has the edited head joint.
struct HeadOffset {
    uint64_t tick = 0;
    float value[3] = {};
    // The eye anchor's (EyeAnchor.h): the same head, but in the game's crouch it follows him
    // down (CrouchHeight) where `value` keeps the old hold (StandingHead).
    float follow[3] = {};
    bool crouch = false;  // the game's crouch (its button), on foot
};
std::mutex g_headOffsetMutex;
HeadOffset g_headOffset;
// When the head above came last from another rig than the grown Jin's (HeroRig.h), or 0.
std::atomic<uint64_t> g_foreignHeadTick{0};

// The eye anchor (EyeAnchor.h, docs/EYE-ANCHOR.md). camera_legacy.txt gives back the old
// camera, untouched; eye_anchor.txt tunes it; eye_sphere_hide.txt hides only what of the head
// reaches into the anchor's sphere, instead of the whole head.
std::atomic<bool> g_cameraLegacy{eyeanchor::kDefaultPath == eyeanchor::Path::Legacy};
std::atomic<bool> g_sphereHide{false};
std::mutex g_anchorSettingsMutex;
eyeanchor::Settings g_anchorSettings;  // under g_anchorSettingsMutex
std::atomic<bool> g_climbing{false};      // TurnJin: the game climbs with him
std::atomic<bool> g_anchorCentre{true};   // the resolver lets the auto-centre run
std::atomic<uint64_t> g_anchorCutscene{0};  // GetTickCount64 of the last cutscene image in his eyes

// POV cutscenes (CutscenePov.h, docs/CUTSCENE-POV.md). The same head as g_headOffset, but
// as the game animated it: no body turn or upright of ours, which are stale in a cutscene.
// Also the head joint's own axes (model space), logged once a cutscene to find its forward.
struct RawHead {
    uint64_t tick = 0;
    float offset[3] = {};   // head joint from his root, world axes, cm
    float axes[9] = {};     // the head joint's rows 0-2, model space
};
RawHead g_rawHead;  // under g_headOffsetMutex
std::atomic<bool> g_cutscenePov{true};  // no_cutscene_pov.txt turns it off
std::mutex g_povSettingsMutex;
cutscenepov::Settings g_povSettings;    // cutscene_pov.txt
// The view in Jin's eyes during a cutscene, and when it was last posed. OnSetFov widens it
// as it does the gameplay view; Jin's pose job then hides his head, and gives the player a
// share of his calm arms (PoseCutsceneArms).
std::atomic<uintptr_t> g_povView{0};
std::atomic<uint64_t> g_povTick{0};
// cutscene_arms.txt (CutscenePov.h, ArmSettings): the player's arms in a cutscene from his
// eyes. And where the view is, for the controllers: the eye (world cm), the XR-to-game turn
// and the recenter's position, as HandFrame has them in play.
std::mutex g_povArmsMutex;
cutscenepov::ArmSettings g_povArms;  // under g_povArmsMutex
struct PovHands {
    uint64_t tick = 0;
    float eye[3] = {};
    float turn = 0.0f;
    float recenter[3] = {};
};
PovHands g_povHands;  // under g_povArmsMutex

bool CutscenePovActive() {
    return g_povView.load(std::memory_order_relaxed) &&
           GetTickCount64() - g_povTick.load(std::memory_order_relaxed) <= 100;
}
std::atomic<uint64_t> g_cameraCount{0};

// Recent camera states keyed by the number of frames presented when they were
// set. The game renders ahead, so Present looks up an older entry.
struct ViewRecord {
    uint64_t frame = 0;
    capture::RenderedView view;
};
std::mutex g_viewMutex;
ViewRecord g_viewHistory[32];
uint64_t g_viewCount = 0;

// Native stereo's right eye for this tick's pair (eyes=1, game/SyncStereo.h): made with the
// left one in the camera hook, recorded by the second render.
std::mutex g_secondEyeMutex;
capture::RenderedView g_secondEye;  // under g_secondEyeMutex
uint64_t g_secondEyeFrame = 0;
bool g_secondEyeReady = false;

void RecordView(uint64_t frame, const capture::RenderedView& view) {
    std::lock_guard lock(g_viewMutex);
    if (g_viewCount) {
        ViewRecord& last = g_viewHistory[(g_viewCount - 1) % 32];
        if (last.frame == frame) {
            last.view = view;
            return;
        }
    }
    g_viewHistory[g_viewCount % 32] = ViewRecord{frame, view};
    ++g_viewCount;
}

bool ReadFloats(uintptr_t address, float* out, size_t count) {
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), count * sizeof(float));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool ReadPointer(uintptr_t address, uintptr_t* out) {
    __try {
        *out = *reinterpret_cast<const uintptr_t*>(address);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void RememberHeroPalette(uintptr_t palette) {
    for (const auto& known : g_heroPalettes) {
        if (known.load(std::memory_order_relaxed) == palette) {
            return;
        }
    }
    const uint32_t slot = g_heroPaletteNext.fetch_add(1, std::memory_order_relaxed) % 4;
    g_heroPalettes[slot].store(palette, std::memory_order_release);
    Log("camlock: jin palette %p (slot %u)", reinterpret_cast<void*>(palette), slot);
}

// Jin's head: the skull (17) and every joint under it, 17 to 493 in his skeleton (found from
// the skeleton's parents on 2026-12-03). Built in, so that every install hides the same head:
// it read proxy_body.bin before, a file made from the game's own files that a player never has,
// and without it the head and helmet were not hidden (the owner's new-player test: "if we
// can't ship it take it out").
void PrepareHeadJoints() {
    static bool tried = false;
    if (tried) {
        return;
    }
    tried = true;
    for (uint32_t joint = kSkullJoint; joint <= kLastHeadJoint; ++joint) {
        g_headJoints.push_back(joint);
    }
    Log("camlock: %zu head joints, %u to %u (built in)", g_headJoints.size(), kSkullJoint,
        kLastHeadJoint);
    g_headJointsReady.store(true, std::memory_order_release);
}

// Collapses the whole head (the skull joint and everything below it) onto one point
// at the base of the neck, so head triangles have no area and the neck skin closes
// over a short distance.
bool CollapseHead(uintptr_t joints, uint32_t count) {
    __try {
        const float* neck = reinterpret_cast<const float*>(joints + kNeckBaseJoint * 0x40);
        const float position[3] = {neck[12], neck[13], neck[14]};
        for (const uint32_t joint : g_headJoints) {
            if (joint >= count) {
                continue;
            }
            float* m = reinterpret_cast<float*>(joints + joint * 0x40);
            for (int row = 0; row < 3; ++row) {
                for (int i = 0; i < 3; ++i) {
                    m[row * 4 + i] *= 1.0e-4f;
                }
            }
            for (int i = 0; i < 3; ++i) {
                m[12 + i] = position[i];
            }
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}


// On-screen checks (pose_test.txt). 1 raises every joint of Jin's skeleton by 1 m,
// with any camera. 2 does it only for poses that SampleHands assigns to the right
// eye: in stereo, Jin must move in the right image only. "3 <first> <last>" raises
// only those joints, to find out which ones a visible part follows. The counters prove that the edit ran;
// only a picture proves that it is drawn.
constexpr float kPoseTestRaiseCm = 100.0f;
std::atomic<int> g_poseTest{0};
std::atomic<uint32_t> g_poseTestFirst{0};
std::atomic<uint32_t> g_poseTestLast{0};
std::atomic<uint64_t> g_poseTestEdits{0};
std::atomic<uint64_t> g_poseTestFailures{0};

constexpr uint32_t kHeroJoints = 655;

// True for the world-matrix buffer of Jin's own skeleton job.
bool IsHorseOutput(uintptr_t output) {
    for (const auto& known : g_horsePalettes) {
        const uintptr_t palette = known.load(std::memory_order_acquire);
        if (palette && output == palette + 0x40) {
            return true;
        }
    }
    return false;
}

bool IsHeroOutput(uintptr_t output) {
    for (const auto& known : g_heroPalettes) {
        const uintptr_t palette = known.load(std::memory_order_acquire);
        if (palette && output == palette + 0x40) {
            return true;
        }
    }
    return false;
}

bool RaiseJoints(uintptr_t matrices, uint32_t first, uint32_t end) {
    __try {
        float* m = reinterpret_cast<float*>(matrices);
        const float before = m[first * 16 + 14];
        for (uint32_t joint = first; joint < end; ++joint) {
            m[joint * 16 + 14] += kPoseTestRaiseCm;
        }
        return std::fabs(m[first * 16 + 14] - before - kPoseTestRaiseCm) < 0.5f;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}


// The left elbow where the arm was last posed (model space), for the forearm's anchor
// (torsogadgets::Body elbow). Bout 111: the game's joint 505, read before the arm is posed,
// is its animation's elbow, 56 cm from the player's wrist: no forearm.
std::mutex g_leftElbowMutex;
float g_leftElbow[3] = {};
uint64_t g_leftElbowTick = 0;

void KeepLeftElbow(const float elbow[3]) {
    std::lock_guard lock(g_leftElbowMutex);
    std::memcpy(g_leftElbow, elbow, sizeof(g_leftElbow));
    g_leftElbowTick = GetTickCount64();
}

// Both arms as last posed (model space): the shoulder, elbow and wrist, and the fingers' way,
// for the occluders that hide a gadget mesh behind his arm (gadgetmesh::kOccluderTube).
struct PosedArm {
    float shoulder[3] = {}, elbow[3] = {}, wrist[3] = {}, fingers[3] = {1.0f, 0.0f, 0.0f};
    uint64_t tick = 0;
};
PosedArm g_posedArm[2];  // under g_leftElbowMutex

// The game's chase camera from Jin's head, in its own axes, each image he is read (for auto
// calibration's head anchor fallback, AutoCalibrate.h ChaseOffset).
std::mutex g_chaseMutex;
autocal::Chase g_chase;
uint64_t g_chaseTick = 0;

void KeepArm(int side, const float shoulder[3], const float elbow[3], const float wrist[3],
             const float fingers[3]) {
    std::lock_guard lock(g_leftElbowMutex);
    PosedArm& a = g_posedArm[side];
    std::memcpy(a.shoulder, shoulder, sizeof(a.shoulder));
    std::memcpy(a.elbow, elbow, sizeof(a.elbow));
    std::memcpy(a.wrist, wrist, sizeof(a.wrist));
    std::memcpy(a.fingers, fingers, sizeof(a.fingers));
    a.tick = GetTickCount64();
}

bool PoseArmSafely(float* joints, uint32_t count, int side,
                   const nativearms::HandTarget& target,
                   const nativearms::ElbowGuide& guide, float wrist[3], float* lift) {
    float elbow[3], shoulder[3];
    __try {
        if (!nativearms::PoseArm(joints, count, side, target, guide, lift)) {
            return false;
        }
        const float* hand = joints + nativearms::kArms[side].hand * 16;
        const float* fore = joints + nativearms::kArms[side].forearm * 16;
        const float* upper = joints + nativearms::kArms[side].upper * 16;
        for (int i = 0; i < 3; ++i) {
            wrist[i] = hand[12 + i];
            elbow[i] = fore[12 + i];
            shoulder[i] = upper[12 + i];
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    if (side == 0) {
        KeepLeftElbow(elbow);
    }
    KeepArm(side, shoulder, elbow, wrist, target.fingers);
    return true;
}

// The game builds Jin's skeleton just BEFORE the camera update of the same frame
// (measured 2026-11-29: about one frame after the previous camera update). So when
// the last update was the left eye, this skeleton belongs to the right eye's image
// must reuse the left one's sample; otherwise it starts a new image or pair.
bool NextImageIsRightEye() {
    return g_cameraEye.load(std::memory_order_relaxed) == 0;
}

HandFrame SampleHands() {
    static HandFrame held;  // guarded by g_handMutex
    std::lock_guard lock(g_handMutex);
    const uint64_t now = GetTickCount64();
    const bool rightEye = NextImageIsRightEye();
    if (rightEye && held.tick && now - held.tick <= 50) {
        return held;
    }
    held = g_handFrame;
    for (int side = 0; side < 2; ++side) {
        const uint64_t tick = xr::HandPoseTickMs(side);
        held.valid[side] = tick != 0 && now - tick <= 100 &&
                           xr::HandPose(side, held.position[side], held.orientation[side]);
    }
    return held;
}

// lean_body.txt (LeanBody.h, docs/LEAN-AND-BODY.md): the spine lean's limit, its fade with
// Jin's speed and its ease, and the eye's guard against the inside of his body.
std::mutex g_leanBodyMutex;
leanbody::Settings g_leanBody;
std::atomic<float> g_leanWanted[2]{};   // the player's lean before the limit (logged)
std::atomic<float> g_leanShare{1.0f};   // the share kept at his speed (logged)

// collar.txt (CollarCap.h): the cap over his neck opening while his head is hidden.
std::mutex g_collarMutex;
collarcap::Settings g_collar;
std::atomic<bool> g_jinHiddenNow{false};
// body_cull.txt (BodyCull.h, docs/BODY-CULL-PLAN.md): the view cone instead of the whole head.
std::mutex g_bodyCullMutex;
bodycull::Settings g_bodyCull;  // off until the file is read  // the whole body hidden (thatch, the saddle's hide)

leanbody::Settings LeanBodySettings() {
    std::lock_guard lock(g_leanBodyMutex);
    return g_leanBody;
}

// anchor_bubble.txt (AnchorBubble.h, docs/CAMERA-ANCHOR.md): the view rigidly on Jin's neck base,
// the player's neck free in a bubble round it. On with no file.
std::mutex g_bubbleMutex;
anchorbubble::Settings g_bubble;
// The anchor joint from his root (world axes, cm), from each of his poses: `body` before the
// player's lean and drop (after the body turn, the upright and the squared chest), `drawn` after
// the spine and the legs.
struct BubbleNeck {
    uint64_t tick = 0;
    int joint = 12;
    float body[3] = {};
    float drawn[3] = {};
};
std::mutex g_bubbleNeckMutex;
BubbleNeck g_bubbleNeck;
// 0: today's camera, 1: the bubble (a blend only while it comes or goes). The auto-centre, the
// near plane and the near hide read it.
std::atomic<float> g_bubbleWeight{0.0f};

anchorbubble::Settings BubbleSettings() {
    std::lock_guard lock(g_bubbleMutex);
    return g_bubble;
}

// The bubble owns the view on foot (and the near plane's pitch is its own).
bool BubbleOwnsView() { return g_bubbleWeight.load(std::memory_order_relaxed) >= 0.5f; }

// The anchor joint of the pose being edited, from his root in world axes. `job` starts with
// the root matrix (rows forward, left, up, position).
bool BubbleJointFromRoot(uintptr_t job, uintptr_t joints, uint32_t count, int joint,
                         float out[3]) {
    float world[16]{};
    float at[3]{};
    if (joint < 0 || static_cast<uint32_t>(joint) >= count || !ReadFloats(job, world, 16) ||
        !ReadFloats(joints + static_cast<uintptr_t>(joint) * 0x40 + 0x30, at, 3)) {
        return false;
    }
    for (int i = 0; i < 3; ++i) {
        out[i] = at[0] * world[i] + at[1] * world[4 + i] + at[2] * world[8 + i];
        if (!std::isfinite(out[i]) || std::fabs(out[i]) > 500.0f) {
            return false;
        }
    }
    return true;
}

void PublishBubbleNeck(int joint, const float body[3], const float drawn[3]) {
    BubbleNeck neck;
    neck.tick = GetTickCount64();
    neck.joint = joint;
    for (int i = 0; i < 3; ++i) {
        neck.body[i] = body[i];
        neck.drawn[i] = drawn[i];
    }
    std::lock_guard lock(g_bubbleNeckMutex);
    g_bubbleNeck = neck;
}

// Limits, fades and eases the lean (Jin's root frame, cm). The ease advances before a
// left-eye (or mono) image only: both eyes of a pair share one lean.
void LimitLean(float lean[3], float speed) {
    g_leanWanted[0].store(lean[0], std::memory_order_relaxed);
    g_leanWanted[1].store(lean[1], std::memory_order_relaxed);
    const leanbody::Settings settings = LeanBodySettings();
    if (!settings.on) {
        g_leanShare.store(1.0f, std::memory_order_relaxed);
        return;
    }
    static std::mutex mutex;
    static leanbody::Ease3 ease;
    static LARGE_INTEGER last{};
    std::lock_guard lock(mutex);
    LARGE_INTEGER time{}, frequency{};
    QueryPerformanceCounter(&time);
    QueryPerformanceFrequency(&frequency);
    float dt = static_cast<float>(static_cast<double>(time.QuadPart - last.QuadPart) /
                                  static_cast<double>(frequency.QuadPart));
    if (NextImageIsRightEye() && dt <= 0.5f) {
        dt = 0.0f;
    } else {
        last = time;
    }
    const float share = leanbody::SpeedShare(speed, settings);
    g_leanShare.store(share, std::memory_order_relaxed);
    float goal[3];
    leanbody::LimitLean(lean, settings.maxLean, share, goal);
    const float* eased = ease.Update(goal, dt, settings.ease);
    lean[0] = eased[0];
    lean[1] = eased[1];  // the height is the legs': as it was
}

// Jin's drawn neck base (joint 12) after the spine, from his root in world axes: the eye's
// guard measures the player's neck against it (LeanBody.h GuardPush), and the eye's floor the
// final eye, up his chest (joint 10's up axis, world; +Z when it cannot be read).
struct DrawnNeck {
    uint64_t tick = 0;
    float fromRoot[3] = {};
    float up[3] = {0.0f, 0.0f, 1.0f};
};
std::mutex g_drawnNeckMutex;
DrawnNeck g_drawnNeck;

void PublishDrawnNeck(uintptr_t joints, uint32_t count, const float world[16], bool posed) {
    float neck[3]{};
    if (!posed || count <= nativespine::kNeckBase ||
        !ReadFloats(joints + nativespine::kNeckBase * 0x40 + 0x30, neck, 3)) {
        return;
    }
    DrawnNeck drawn;
    drawn.tick = GetTickCount64();
    for (int i = 0; i < 3; ++i) {
        drawn.fromRoot[i] = neck[0] * world[i] + neck[1] * world[4 + i] + neck[2] * world[8 + i];
        if (!std::isfinite(drawn.fromRoot[i])) {
            return;
        }
    }
    float chest[3]{};
    if (count > nativespine::kChest &&
        ReadFloats(joints + nativespine::kChest * 0x40, chest, 3)) {  // row 0: his chest's up
        float up[3];
        for (int i = 0; i < 3; ++i) {
            up[i] = chest[0] * world[i] + chest[1] * world[4 + i] + chest[2] * world[8 + i];
        }
        const float size = std::sqrt(up[0] * up[0] + up[1] * up[1] + up[2] * up[2]);
        // Upright to hunched (up to about 70 degrees forward); anything else is not trusted.
        if (std::isfinite(size) && size > 0.5f && up[2] / size > 0.3f) {
            for (int i = 0; i < 3; ++i) drawn.up[i] = up[i] / size;
        }
    }
    std::lock_guard lock(g_drawnNeckMutex);
    g_drawnNeck = drawn;
}

bool PoseSpineSafely(float* joints, uint32_t count, const float lean[3], float twist,
                     const float up[3], float moved[3]) {
    __try {
        const float* neck = joints + nativespine::kNeckBase * 16 + 12;
        const float before[3] = {neck[0], neck[1], neck[2]};
        if (!nativespine::PoseSpine(joints, count, lean, twist, up)) {
            return false;
        }
        for (int i = 0; i < 3; ++i) {
            moved[i] = neck[i] - before[i];
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Eases the chest toward its twist, so a quick turn by Jin does not snap it. Only
// advances before a left-eye (or mono) image: both eyes of a pair share one twist.
float SmoothTwist(float goal) {
    static std::mutex mutex;
    static float twist = 0.0f;
    static LARGE_INTEGER last{};
    std::lock_guard lock(mutex);
    LARGE_INTEGER time{};
    LARGE_INTEGER frequency{};
    QueryPerformanceCounter(&time);
    QueryPerformanceFrequency(&frequency);
    const float dt = static_cast<float>(static_cast<double>(time.QuadPart - last.QuadPart) /
                                        static_cast<double>(frequency.QuadPart));
    if (dt > 0.5f) {
        twist = goal;
    } else if (NextImageIsRightEye()) {
        return twist;
    } else {
        twist += (goal - twist) * (1.0f - std::exp(-dt / 0.15f));
    }
    last = time;
    return twist;
}

// Jin's chest and spine follow the player. Runs before the arms, which then reach
// the controllers from the moved shoulders. The camera is not affected: its head
// position was saved before any edit.
// `turn` is how far the body was already turned from his root, and is part of the
// pose by now. With `stride` 1 (walking) the chest faces the view. `drop` is the height left for the legs, `up` world up in Jin's root frame and
// `root` his position. Returns false if the spine was not posed.
bool PoseJinSpine(uintptr_t job, uintptr_t joints, uint32_t count, const HandFrame& frame,
                  float turn, float stride, float control, float speed, float* drop, float up[3],
                  float root[3]) {
    float world[16]{};  // Jin's root: rows forward, left, up, position
    if (!frame.tick || GetTickCount64() - frame.tick > 100 || !ReadFloats(job, world, 16)) {
        return false;
    }
    float lean[3];
    for (int row = 0; row < 3; ++row) {
        const float* axis = world + row * 4;
        if (!(std::fabs(nativearms::Dot(axis, axis) - 1.0f) < 0.02f)) {
            return false;
        }
        lean[row] = nativearms::Dot(frame.lean, axis);
        up[row] = axis[2];
        root[row] = world[12 + row];
    }
    const float gaze = frame.gaze - std::atan2(world[1], world[0]) - turn;
    float twist = 0.0f;
    const bool test = g_bodyTest.load(std::memory_order_relaxed);
    if (test) {
        lean[0] = g_bodyTestForward.load(std::memory_order_relaxed);
        lean[1] = g_bodyTestLeft.load(std::memory_order_relaxed);
        lean[2] = 0.0f;
        twist = g_bodyTestTwist.load(std::memory_order_relaxed) * 0.0174532925f;
    } else {
        twist = SmoothTwist(nativeturn::ChestGoal(gaze, stride)) * control;
        for (float& value : lean) {
            value *= control;
        }
        LimitLean(lean, speed);  // lean_body.txt (LeanBody.h)
    }
    float moved[3]{};
    const bool posed = PoseSpineSafely(reinterpret_cast<float*>(joints), count, lean, twist, up,
                                       moved);
    PublishDrawnNeck(joints, count, world, posed);  // for the eye's guard
    *drop = test ? g_bodyTestDrop.load(std::memory_order_relaxed)
                 : nativelegs::DropGoal(-frame.lean[2], -nativearms::Dot(moved, up)) *
                       control;
    g_crouchDrop.store(*drop, std::memory_order_relaxed);  // the tanto's "crouched"
    realhit::SetCrouched(tanto::Crouched(*drop, 20.0f, false));

    static std::atomic<uint64_t> lastLog{0};
    const uint64_t now = GetTickCount64();
    uint64_t last = lastLog.load(std::memory_order_relaxed);
    if (now - last >= 1000 && lastLog.compare_exchange_strong(last, now)) {
        Log("spine: posed=%d lean=(%.1f,%.1f) neck moved=(%.1f,%.1f,%.1f) cm gaze=%.0f "
            "twist=%.0f deg; the player's (%.1f,%.1f), kept %.2f at %.0f cm/s",
            posed ? 1 : 0, lean[0], lean[1], moved[0], moved[1], moved[2],
            std::remainder(gaze, 2.0f * nativespine::kPi) * 57.2957795f, twist * 57.2957795f,
            g_leanWanted[0].load(std::memory_order_relaxed),
            g_leanWanted[1].load(std::memory_order_relaxed),
            g_leanShare.load(std::memory_order_relaxed), speed);
    }
    return posed;
}

bool PoseLegsSafely(float* joints, uint32_t count, float drop, const float up[3],
                    float* used) {
    __try {
        return nativelegs::PoseLegs(joints, count, drop, up, used);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool FeetUnderBodySafely(const float* joints, uint32_t count, const float up[3]) {
    __try {
        return nativelegs::FeetUnderBody(joints, count, up);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Thigh, shin and hip-to-ankle length of each leg, for the log.
bool LegLengthsSafely(const float* joints, uint32_t count, float out[6]) {
    if (count <= nativelegs::kBodyLast) {
        return false;
    }
    __try {
        for (int side = 0; side < 2; ++side) {
            const nativelegs::LegJoints& leg = nativelegs::kLegs[side];
            const float* hip = joints + leg.hip * 16 + 12;
            const float* knee = joints + leg.knee * 16 + 12;
            const float* ankle = joints + leg.ankle * 16 + 12;
            out[side * 3] = std::hypot(knee[0] - hip[0], knee[1] - hip[1], knee[2] - hip[2]);
            out[side * 3 + 1] =
                std::hypot(ankle[0] - knee[0], ankle[1] - knee[1], ankle[2] - knee[2]);
            out[side * 3 + 2] =
                std::hypot(ankle[0] - hip[0], ankle[1] - hip[1], ankle[2] - hip[2]);
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// 0 on foot, 1 riding, -1 unknown. Only 0 lets the legs follow.
int HeroRiding() {
    const uintptr_t pawn = g_heroPawn.load(std::memory_order_acquire);
    uintptr_t vtable = 0, mount = 0;
    if (!pawn || !ReadPointer(pawn, &vtable) || vtable != g_mainImageBase + kHeroVtable ||
        !ReadPointer(pawn + kPawnMount, &mount)) {
        return -1;
    }
    return mount ? 1 : 0;
}

// The root of the horse Jin rides (game cm). Only the recorded horse: its root is laid
// out like his (see kHorseVtable).
bool ReadMountPosition(float out[3]) {
    const uintptr_t pawn = g_heroPawn.load(std::memory_order_acquire);
    uintptr_t mount = 0, vtable = 0;
    return pawn && ReadPointer(pawn + kPawnMount, &mount) && mount &&
           ReadPointer(mount, &vtable) && vtable == g_mainImageBase + kHorseVtable &&
           ReadFloats(mount + kPawnPosition, out, 3) && std::isfinite(out[0]) &&
           std::isfinite(out[1]) && std::isfinite(out[2]);
}

bool TurnBodySafely(float* joints, uint32_t count, float angle, float stride,
                    float travel, const float up[3], bool* feet) {
    __try {
        return nativeturn::TurnBodyWalking(joints, count, angle, stride, travel, up,
                                           feet);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

struct Stance {
    int riding = -1;
    bool feet = false;
    float weight = 0.0f;  // 1 standing still, 0 moving
    float turn = 0.0f;    // the drawn body's turn from his root, radians
    float stride = 0.0f;  // 1 while the player walks him
    float upright = 0.0f;  // how upright he is kept
    float control = 1.0f;  // how much of his arms and lean the player has
    bool hidden = false;   // the player would look back through him
    bool walking = false;  // the player walks him, or he has not stopped yet
    float speed = 0.0f;    // his speed, cm/s (the turn's walk)
    float world[16] = {};  // his root, only valid if worldKnown
    bool worldKnown = false;
};

// Hips near standing height. A roll brings them much lower.
bool HipsHighSafely(const float* joints, const float up[3]) {
    __try {
        return nativearms::Dot(joints + nativelegs::kHips * 16 + 12, up) > 70.0f &&
               up[2] > 0.95f;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// His hips' height over his root (cm), NAN if it cannot be read.
float HipsHeightSafely(const float* joints, const float up[3]) {
    __try {
        return nativearms::Dot(joints + nativelegs::kHips * 16 + 12, up);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return NAN;
    }
}

bool StraightenSafely(float* joints, uint32_t count, float turn, float amount,
                      const float up[3]) {
    __try {
        return nativeposture::Straighten(joints, count, turn, amount, up);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool SquareChestSafely(float* joints, uint32_t count, float turn, float amount,
                       const float up[3], float* found) {
    __try {
        return nativeposture::SquareChest(joints, count, turn, amount, up, found);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool HeroOnThatch() {
    const uintptr_t pawn = g_heroPawn.load(std::memory_order_acquire);
    uintptr_t vtable = 0, value = 0;
    return pawn && ReadPointer(pawn, &vtable) && vtable == g_mainImageBase + kHeroVtable &&
           ReadPointer(pawn + kPawnThatch, &value) && static_cast<uint32_t>(value) == 1;
}

bool HeroAirborne() {
    const uintptr_t pawn = g_heroPawn.load(std::memory_order_acquire);
    uintptr_t vtable = 0, value = 0;
    return pawn && ReadPointer(pawn, &vtable) && vtable == g_mainImageBase + kHeroVtable &&
           ReadPointer(pawn + kPawnAirborne, &value) && static_cast<uint32_t>(value) == 3;
}

// The height of his hips above his root. Very high if it cannot be read: not a roll.
float HipsHeight(const float* joints, uint32_t count) {
    float hips[3]{};
    return count == kHeroJoints &&
                   ReadFloats(reinterpret_cast<uintptr_t>(joints) +
                                  nativelegs::kHips * 0x40 + 0x30,
                              hips, 3)
               ? hips[2]
               : 1000.0f;
}

// How far the higher hand is above the head, in the game's own pose (before any edit).
float HandAboveHead(const float* joints, uint32_t count) {
    const auto base = reinterpret_cast<uintptr_t>(joints);
    float left[3]{}, right[3]{}, head[3]{};
    if (count != kHeroJoints ||
        !ReadFloats(base + nativearms::kArms[0].hand * 0x40 + 0x30, left, 3) ||
        !ReadFloats(base + nativearms::kArms[1].hand * 0x40 + 0x30, right, 3) ||
        !ReadFloats(base + kHeadJoint * 0x40 + 0x30, head, 3)) {
        return -1000.0f;
    }
    return std::fmax(left[2], right[2]) - head[2];
}

// Where the game puts his hands, before any edit, while his feet are off the ground.
// The climbing signal came from these lines, and they can check it.
void LogAirborne(const float* joints, uint32_t count, const float world[16]) {
    static std::atomic<uint64_t> lastLog{0};
    const uint64_t now = GetTickCount64();
    uint64_t logged = lastLog.load(std::memory_order_relaxed);
    if (count != kHeroJoints || now - logged < 100 || !HeroAirborne() ||
        !lastLog.compare_exchange_strong(logged, now)) {
        return;
    }
    const auto base = reinterpret_cast<uintptr_t>(joints);
    float left[3]{}, right[3]{}, head[3]{}, hips[3]{};
    if (!ReadFloats(base + nativearms::kArms[0].hand * 0x40 + 0x30, left, 3) ||
        !ReadFloats(base + nativearms::kArms[1].hand * 0x40 + 0x30, right, 3) ||
        !ReadFloats(base + kHeadJoint * 0x40 + 0x30, head, 3) ||
        !ReadFloats(base + nativelegs::kHips * 0x40 + 0x30, hips, 3)) {
        return;
    }
    Log("air: game hands left=(%.0f,%.0f,%.0f) right=(%.0f,%.0f,%.0f) head z=%.0f hips z=%.0f "
        "root z=%.0f",
        left[0], left[1], left[2], right[0], right[1], right[2], head[2], hips[2], world[14]);
}

// Reads the drawn head and closes its gap to the eye: with the spine in the saddle, and
// with the whole body on foot. Returns how far it was moved, or -1 if it could not be
// read. `left` is the gap measured afterwards, not worked out.
float CentreSafely(float* joints, uint32_t count, const float eye[3],
                   const float world[16], float amount, float planted, float turn,
                   bool saddle, const float up[3], float gap[3], float* left) {
    __try {
        const float* head = joints + nativeposture::kHead * 16 + 12;
        float moved[3] = {head[0], head[1], head[2]};
        nativeposture::HeadGap(eye, world, head, gap);
        const float shift[3] = {gap[0] * amount, gap[1] * amount, gap[2] * amount};
        if (saddle) {
            nativeposture::SeatCentre(joints, count, shift, up);
        } else {
            nativeposture::Centre(joints, count, shift, planted, turn, up);
        }
        float after[3];
        nativeposture::HeadGap(eye, world, head, after);
        *left = std::sqrt(nativearms::Dot(after, after));
        for (int i = 0; i < 3; ++i) {
            moved[i] = head[i] - moved[i];
        }
        nativeposture::Level(moved, up);
        return std::sqrt(nativearms::Dot(moved, moved));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1.0f;
    }
}

// In the saddle, lifts or lowers his upper body to the eye's smoothed height (see
// nativeposture::SeatLift). `eye` is from his root, in the world frame, and includes the
// eye's height above the head joint, `eyeUp`. Returns the move in cm, or NaN.
float LiftSeatSafely(float* joints, uint32_t count, const float eye[3], const float world[16],
                     float eyeUp, const float up[3]) {
    __try {
        const float* head = joints + nativeposture::kHead * 16 + 12;
        float gap[3];
        for (int row = 0; row < 3; ++row) {
            gap[row] = nativearms::Dot(eye, world + row * 4) - head[row];
        }
        return nativeposture::SeatLift(joints, count, nativearms::Dot(gap, up) - eyeUp, up);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return NAN;
    }
}

// Auto-centre: puts the drawn head under the camera. The camera is smoothed and the
// body is not, so a gap opens whenever he changes speed. That moved his shoulders away
// from the player and left his hands short. Runs before the player's own lean.
void CentreJin(float* joints, uint32_t count, const float world[16], const HandFrame& frame,
               const Stance& stance, const float up[3]) {
    if (!(stance.upright > 0.001f)) {
        return;
    }
    // The resting eye, without the player's lean, in his root frame. The eye offset
    // from the head joint (eye_offset.txt) is taken off again.
    const float forward = g_eyeForward.load(std::memory_order_relaxed);
    const float eye[3] = {frame.eyeFromRoot[0] - std::cos(frame.facing) * forward,
                          frame.eyeFromRoot[1] - std::sin(frame.facing) * forward,
                          frame.eyeFromRoot[2]};
    float gap[3]{};
    float left = 0.0f;
    const bool saddle = stance.riding == 1;
    // anchor_bubble.txt: on foot the view is placed from his body, so his body is not put
    // under the view (that would chase itself: docs/CAMERA-ANCHOR.md). Faded with the handover.
    const float share =
        saddle ? 1.0f : 1.0f - g_bubbleWeight.load(std::memory_order_relaxed);
    if (!(share > 0.001f)) {
        return;
    }
    const float moved = CentreSafely(joints, count, eye, world, stance.upright * share,
                                     stance.weight, stance.turn, saddle, up, gap, &left);
    const float lift =
        saddle ? LiftSeatSafely(joints, count, eye, world,
                                g_eyeUp.load(std::memory_order_relaxed), up)
               : 0.0f;
    g_seatLift.store(std::isfinite(lift) ? lift : 0.0f, std::memory_order_relaxed);
    static std::atomic<uint64_t> lastLog{0};
    const uint64_t now = GetTickCount64();
    uint64_t logged = lastLog.load(std::memory_order_relaxed);
    if (now - logged >= 1000 && lastLog.compare_exchange_strong(logged, now)) {
        const float tilt = std::acos(std::fmax(-1.0f, std::fmin(1.0f, world[10])));
        // How far his root is from where the camera last saw it. The camera update was
        // for the image before this one, so some of this is just his movement.
        const float lag[3] = {world[12] - frame.root[0], world[13] - frame.root[1],
                              world[14] - frame.root[2]};
        Log("centre: %s upright=%.2f gap=%.1f cm (%.1f,%.1f) moved=%.1f left=%.1f "
            "tilt=%.1f deg root since camera=%.1f cm lift=%.1f cm",
            saddle ? "saddle" : "foot", stance.upright,
            std::sqrt(nativearms::Dot(gap, gap)), gap[0], gap[1], moved, left,
            tilt * 57.2957795f, std::sqrt(nativearms::Dot(lag, lag)), lift);
    }
}

// Works out whether Jin stands still, and turns his whole drawn body toward the
// player's view if so. Runs before the spine, legs and arms, on the unedited pose.
Stance TurnJin(uintptr_t job, uintptr_t joints, uint32_t count, const HandFrame& frame) {
    Stance stance;
    float world[16]{};  // Jin's root: rows forward, left, up, position
    if (!frame.tick || GetTickCount64() - frame.tick > 100 || !ReadFloats(job, world, 16)) {
        g_bodyTurn.store(0.0f, std::memory_order_relaxed);
        g_upright.store(0.0f, std::memory_order_relaxed);
        return stance;
    }
    float up[3];
    for (int row = 0; row < 3; ++row) {
        const float* axis = world + row * 4;
        if (!(std::fabs(nativearms::Dot(axis, axis) - 1.0f) < 0.02f)) {
            g_bodyTurn.store(0.0f, std::memory_order_relaxed);
            g_upright.store(0.0f, std::memory_order_relaxed);
            return stance;
        }
        up[row] = axis[2];
    }
    const float* root = world + 12;
    std::memcpy(stance.world, world, sizeof(world));
    stance.worldKnown = true;
    // Room scale moves him as well. To the checks below, he stands still then.
    const roommove::State room = roommove::Read();
    const float walked[3] = {static_cast<float>(root[0] - room.total[0]),
                             static_cast<float>(root[1] - room.total[1]), root[2]};
    float* matrices = reinterpret_cast<float*>(joints);
    LogAirborne(matrices, count, world);
    stance.riding = HeroRiding();
    stance.feet = FeetUnderBodySafely(matrices, count, up);
    const float rootHeading = std::atan2(world[1], world[0]);
    const int riding = stance.riding;
    const bool feet = stance.feet;
    float& weight = stance.weight;
    float speed = 0.0f;
    float travel = 0.0f;  // radians from his root
    bool follow = false;
    {
        // Advances before a left-eye (or mono) image only, so both eyes of a pair
        // share one weight.
        static std::mutex mutex;
        static nativelegs::StillWeight still;
        static nativeturn::BodyHeading body;
        static nativeturn::WalkGate walk;
        static nativeposture::UprightWeight posture;
        static nativeposture::UprightWeight seat;
        static nativeclimb::ClimbGate climb;
        static nativeclimb::RollGate roll;
        static nativefinisher::FinisherGate finisher;
        static float heldControl = 1.0f;
        static float heldOwn = 1.0f;  // the player's share of his turn and posture
        static nativeclimb::HideGate hide;
        static bool heldHidden = false;
        static float heldUpright = 0.0f;
        static float heldStride = 0.0f;
        static bool heldFollow = false;
        static float heldSpeed = 0.0f;
        static float heldTravel = 0.0f;
        static LARGE_INTEGER last{};
        static float held = 0.0f;
        static float heldTurn = 0.0f;
        std::lock_guard lock(mutex);
        LARGE_INTEGER time{};
        LARGE_INTEGER frequency{};
        QueryPerformanceCounter(&time);
        QueryPerformanceFrequency(&frequency);
        const float dt = static_cast<float>(static_cast<double>(time.QuadPart - last.QuadPart) /
                                            static_cast<double>(frequency.QuadPart));
        if (!NextImageIsRightEye() || dt > 0.5f) {
            held = still.Update(walked, feet && riding == 0, dt);
            const bool wasClimbing = climb.climbing();
            const float above = HandAboveHead(matrices, count);
            const bool airborne = HeroAirborne();
            const bool thatch = HeroOnThatch();
            const bool release = g_climbRelease.load(std::memory_order_relaxed);
            climb.Update(airborne && release, above, thatch && release, riding != 0, dt);
            if (climb.climbing() != wasClimbing) {
                Log("climb: %s (%shand %.0f cm above the head)",
                    climb.climbing() ? "START, the game has his body" : "END",
                    thatch ? "thatch, " : "", above);
            }
            const bool standing =
                feet && riding == 0 && held > 0.5f && !climb.climbing();
            walk.Update(walked, xr::PlayerMoving(), standing, HipsHighSafely(matrices, up),
                        riding != 0 || climb.climbing() ||
                            !g_walkTurn.load(std::memory_order_relaxed),
                        dt);
            body.SetStanding(g_standStart.load(std::memory_order_relaxed),
                             g_standWait.load(std::memory_order_relaxed));
            heldTurn = body.Update(rootHeading, frame.gaze,
                                   walk.following() ? nativeturn::BodyMode::Walking
                                   : standing       ? nativeturn::BodyMode::Standing
                                                    : nativeturn::BodyMode::Game,
                                   riding != 0, dt);
            // Thatch: the last ordinary ground decides whether a hop is safe.
            static float ground[3] = {};
            static bool haveGround = false;
            if (riding != 0 || dt > 0.5f) {
                haveGround = false;
            } else if (!airborne && !thatch && feet) {
                for (int i = 0; i < 3; ++i) {
                    ground[i] = root[i];
                }
                haveGround = true;
            }
            const float height = haveGround ? root[2] - ground[2] : -1.0f;
            const float away =
                haveGround ? std::hypot(root[0] - ground[0], root[1] - ground[1]) : -1.0f;
            static nativeclimb::HopGate hop;
            if (hop.Update(thatch && riding == 0 &&
                               g_thatchHop.load(std::memory_order_relaxed),
                           xr::PlayerPushing(), walk.fall(), height, away, dt)) {
                const bool small = height <= nativeclimb::kSmallDrop;
                if (small) {
                    input::PressB();
                } else {
                    input::PressA();
                }
                Log("thatch: HOP, pressed %s (%.0f cm above the last ground, %.0f cm away, "
                    "going down at %.0f cm/s)",
                    small ? "B" : "A", height, away, walk.fall());
            }
            const float awayFromBody = cameramath::WrapRadians(frame.gaze - rootHeading);
            const bool wasHidden = heldHidden;
            const nativeclimb::HideLimits* limits = nullptr;
            if (riding == 1) {
                limits = g_saddleHide.load(std::memory_order_relaxed)
                             ? &nativeclimb::kSaddleLimits
                             : nullptr;
            } else if (riding == 0 && thatch) {
                limits = g_thatchHide.load(std::memory_order_relaxed)
                             ? &nativeclimb::kThatchLimits
                             : nullptr;
            }
            heldHidden = hide.Update(limits, awayFromBody);
            if (heldHidden != wasHidden) {
                Log("%s: body %s (view %.0f deg from the way he faces)",
                    riding == 1 ? "saddle" : "thatch", heldHidden ? "HIDDEN" : "shown",
                    awayFromBody * 57.2957795f);
            }
            static bool wasThatch = false;
            if (thatch != wasThatch) {
                wasThatch = thatch;
                Log("thatch: %s (%.0f cm above the last ground, %.0f cm away)",
                    thatch ? "ON" : "OFF", height, away);
            }
            heldStride = walk.stride();
            const bool wasRolling = roll.rolling();
            const float hipsHeight = HipsHeight(matrices, count);
            roll.Update(xr::PlayerDodged() && g_rollRelease.load(std::memory_order_relaxed),
                        hipsHeight, walk.speed(), riding != 0, dt);
            if (roll.rolling() != wasRolling) {
                Log("roll: %s (hips %.0f cm, %.0f cm/s)",
                    roll.rolling() ? "START, the game has his arms" : "END", hipsHeight,
                    walk.speed());
            }
            const bool wasFinishing = finisher.finishing();
            const bool movesFree = realhit::MovesFree();
            finisher.SetSmooth(movesFree);
            // A pair of ours lets go faster than a finisher (the combat arbiter).
            const bool pairHolds = arbiter::CurrentOwner() == arbiter::Owner::Pair;
            // Mushin's strike too (the dive or X): the game's animation takes his arms and body
            // at once, dash included (the owner, bouts 210 and 212: "more animation control").
            finisher.SetQuickLetGo(pairHolds || realhit::MushinStrikeHolds());
            // And after the player's new swing broke out of it, his arms come back at once.
            finisher.SetQuickTakeBack(arbiter::BrokeOutLately());
            finisher.Update(HeroInFinisher(), riding != 0, dt);
            // The game's moves play freely (finisher_old_feel.txt off): no turn of his body
            // toward the view, no straightening or squaring, and no centring under the view
            // over its animation either (bout 65: the finisher was turned 41 deg off).
            heldOwn = movesFree ? finisher.control() : 1.0f;
            if (finisher.finishing() != wasFinishing) {
                // In a standoff under its own rules (`strike own`, 2026-12-06) nothing of the
                // game's should take his body: tagged, to find where it came from.
                Log("finisher: %s%s", !finisher.finishing() ? "END"
                                    : pairHolds && arbiter::PairIsOurs()
                                        ? "START, the game has his body (a pair of ours)"
                                    : pairHolds ? "START, the game has his body (the game's own "
                                                  "block or parry of an enemy's attack: its "
                                                  "pair, not ours; its cause in 'combat: body:')"
                                                : "START, the game has his body",
                    finisher.finishing() && standoff::OwnRules()
                        ? " [IN A STANDOFF (strike own), where no game animation should take his "
                          "body]"
                        : "");
            }
            heldControl =
                std::fmin(std::fmin(climb.control(), roll.control()), finisher.control());
            g_turnShare.store(std::fmin(std::fmin(climb.control(), roll.control()),
                                        finisher.turn()),
                              std::memory_order_relaxed);
            roommove::SetScene(riding == 0 && !climb.climbing() && !roll.rolling() &&
                                   !finisher.finishing(),
                               finisher.finishing() ? realhit::FinishTarget() : 0);
            roommove::SetOnFoot(riding == 0 && !climb.climbing());
            // Nor while the game's move plays freely: room scale moved him in it (bout 65,
            // "room: STARTED" in a finisher); it catches up after.
            if (riding == 0 && !climb.climbing() && !roll.rolling() && !airborne &&
                !(movesFree && (finisher.finishing() || finisher.control() < 1.0f))) {
                g_roomOkTick.store(GetTickCount64(), std::memory_order_relaxed);
            }
            const bool uprightOn = g_uprightOn.load(std::memory_order_relaxed) &&
                                   !g_bodyTest.load(std::memory_order_relaxed);
            g_climbing.store(climb.climbing(), std::memory_order_relaxed);  // the eye anchor's
            // Also in the game's crouch (its button): upright, and with it the auto-centre,
            // used to need standing hips (NativePosture.h UprightAllowed). The eye anchor's
            // resolver also decides (EyeAnchor.h CentreAllowed: not in a climb or the game's
            // moves); the crouch never turns it off. camera_legacy.txt: as before.
            const bool legacyCamera = g_cameraLegacy.load(std::memory_order_relaxed);
            const bool centreGate =
                legacyCamera ? nativeposture::UprightAllowed(HipsHeightSafely(matrices, up),
                                                             up[2], roll.rolling())
                             : eyeanchor::CentreGate(HipsHeightSafely(matrices, up), up[2],
                                                     roll.rolling()) &&
                                   g_anchorCentre.load(std::memory_order_relaxed);
            const float onFoot = posture.Update(
                (walk.following() || standing) && centreGate && uprightOn, riding != 0, dt);
            const float inSaddle =
                seat.Update(uprightOn && g_seatOn.load(std::memory_order_relaxed),
                            riding != 1, dt);
            heldUpright = riding == 1 ? inSaddle : onFoot;
            heldSpeed = walk.speed();
            if (riding != 1) {
                xr::SetRide(false, 0.0f);  // FaceHorse sets it while he rides
            }
            heldTravel = walk.travel();
            heldFollow = walk.following();
            last = time;
        }
        weight = held;
        stance.turn = heldTurn * heldOwn;
        stance.stride = heldStride * heldOwn;
        stance.upright = heldUpright * heldOwn;
        stance.control = heldControl;
        stance.hidden = heldHidden;
        speed = heldSpeed;
        stance.speed = heldSpeed;
        travel = heldTravel - rootHeading;
        follow = heldFollow;
        stance.walking = heldFollow;
    }
    if (realhit::JinIsDowned()) {  // the game's downed and revive animation has his body (bout 207)
        stance.turn = 0.0f;
        stance.stride = 0.0f;
        stance.upright = 0.0f;
        stance.control = 0.0f;
    }
    bool feetMoved = true;
    if (riding != 0 || !g_bodyTurnOn.load(std::memory_order_relaxed) ||
        g_bodyTest.load(std::memory_order_relaxed) ||
        !TurnBodySafely(matrices, count, stance.turn, stance.stride, travel, up,
                        &feetMoved)) {
        stance.turn = 0.0f;
        stance.stride = 0.0f;
    }
    if (!StraightenSafely(matrices, count, stance.turn, stance.upright, up)) {
        stance.upright = 0.0f;
    }
    g_upright.store(stance.upright, std::memory_order_relaxed);
    g_control.store(stance.control, std::memory_order_relaxed);
    float stanceTurn = 0.0f;
    const bool squared =
        g_squareOn.load(std::memory_order_relaxed) && riding == 0 &&
        stance.upright > 0.001f &&
        SquareChestSafely(matrices, count, stance.turn, stance.upright, up, &stanceTurn);
    CentreJin(matrices, count, world, frame, stance, up);
    static std::atomic<uint32_t> footRefusals{0};
    if (!feetMoved) {
        footRefusals.fetch_add(1);
        static std::atomic<uint64_t> lastFootLog{0};
        const uint64_t refusedAt = GetTickCount64();
        uint64_t previous = lastFootLog.load(std::memory_order_relaxed);
        if (refusedAt - previous >= 250 &&
            lastFootLog.compare_exchange_strong(previous, refusedAt)) {
            float length[6]{};
            LegLengthsSafely(matrices, count, length);
            Log("turn: FEET REFUSED thigh/shin/hip-ankle left=%.2f/%.2f/%.2f "
                "right=%.2f/%.2f/%.2f cm",
                length[0], length[1], length[2], length[3], length[4], length[5]);
        }
    }
    g_drawnHeading.store(cameramath::WrapRadians(rootHeading + stance.turn),
                         std::memory_order_relaxed);
    g_bodyTurn.store(stance.turn, std::memory_order_relaxed);

    static std::atomic<uint64_t> lastLog{0};
    const uint64_t now = GetTickCount64();
    uint64_t logged = lastLog.load(std::memory_order_relaxed);
    if (now - logged >= 1000 && lastLog.compare_exchange_strong(logged, now)) {
        Log("turn: body=%.0f deg from root, view-body=%.0f view-root=%.0f still=%.2f "
            "follow=%d stride=%.2f travel-root=%.0f speed=%.0f cm/s foot refusals=%u "
            "chest was=%.0f squared=%d",
            stance.turn * 57.2957795f,
            cameramath::WrapRadians(frame.gaze - rootHeading - stance.turn) * 57.2957795f,
            cameramath::WrapRadians(frame.gaze - rootHeading) * 57.2957795f, weight,
            follow ? 1 : 0, stance.stride,
            cameramath::WrapRadians(travel) * 57.2957795f, speed, footRefusals.load(),
            stanceTurn * 57.2957795f, squared ? 1 : 0);
    }
    return stance;
}

bool MoveFeetSafely(float* joints, uint32_t count, const float target[2][3],
                    const float ahead[3], const float up[3]) {
    const float flatten[2] = {0.0f, 0.0f};
    __try {
        return nativelegs::MoveFeet(joints, count, target, ahead, flatten, up);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Room scale: his feet stay on the ground when he is moved under the player or turns,
// and step after him. Runs last of all that moves his legs.
void StepJinFeet(uintptr_t joints, uint32_t count, const float up[3], const Stance& stance) {
    static std::mutex mutex;
    static nativestep::Stepper stepper;
    static LARGE_INTEGER last{};
    static uint32_t refused = 0;
    static unsigned loggedSteps = 0;
    static float furthest = 0.0f;
    static uint64_t logTick = 0;
    std::lock_guard lock(mutex);
    LARGE_INTEGER time{}, frequency{};
    QueryPerformanceCounter(&time);
    QueryPerformanceFrequency(&frequency);
    const float dt = static_cast<float>(static_cast<double>(time.QuadPart - last.QuadPart) /
                                        static_cast<double>(frequency.QuadPart));
    last = time;
    float home[2][3], target[2][3], model[2][3];
    for (int side = 0; side < 2; ++side) {
        float ankle[3];
        if (!stance.worldKnown ||
            !ReadFloats(joints + nativelegs::kLegs[side].ankle * 0x40 + 0x30, ankle, 3)) {
            return;
        }
        nativedraw::ToModel(ankle, stance.world, home[side]);
    }
    const uint64_t now = GetTickCount64();
    const uint64_t ok = g_roomOkTick.load(std::memory_order_relaxed);
    const bool active = g_roomScale.load(std::memory_order_relaxed) &&
                        g_roomSteps.load(std::memory_order_relaxed) && roommove::Ready() &&
                        stance.riding == 0 && stance.feet && !stance.walking &&
                        !xr::PlayerMoving() && stance.control > 0.99f && ok != 0 &&
                        now - ok <= 100 && !g_bodyTest.load(std::memory_order_relaxed);
    if (!stepper.Update(home, active, dt, target)) {
        return;
    }
    float off = 0.0f;
    for (int side = 0; side < 2; ++side) {
        off = std::fmax(off, std::hypot(target[side][0] - home[side][0],
                                        target[side][1] - home[side][1],
                                        target[side][2] - home[side][2]));
        if (!nativedraw::ToLocal(target[side], stance.world, model[side])) {
            return;
        }
    }
    furthest = std::fmax(furthest, off);
    if (off > 0.05f) {
        const float ahead[3] = {std::cos(stance.turn), std::sin(stance.turn), 0.0f};
        if (!MoveFeetSafely(reinterpret_cast<float*>(joints), count, model, ahead, up)) {
            ++refused;
        }
    }
    if (now - logTick >= 1000 && (stepper.steps() != loggedSteps || refused != 0)) {
        Log("step: %u steps, feet %.1f cm from home at most, weight=%.2f still=%.2f, "
            "refused %u times", stepper.steps() - loggedSteps, furthest, stepper.weight(),
            stance.weight, refused);
        loggedSteps = stepper.steps();
        refused = 0;
        furthest = 0.0f;
        logTick = now;
    }
}

// Lowers Jin's body over his feet when the player crouches, only while he stands
// still. Runs after the spine and before the arms.
void PoseJinLegs(uintptr_t joints, uint32_t count, float drop, const float up[3],
                 const Stance& stance) {
    float* matrices = reinterpret_cast<float*>(joints);
    const int riding = stance.riding;
    const bool feet = stance.feet;
    const float weight = stance.weight;
    if (riding != 0) {
        drop = 0.0f;  // at once: the weight still fades
    }
    float used = 0.0f;
    const bool posed = PoseLegsSafely(matrices, count, drop * weight, up, &used);

    // A refusal drops the whole crouch in one frame. Seen once, on 2026-11-29, for an
    // unknown reason. Counted on its own, because the line below samples once a second.
    if (!posed) {
        static std::atomic<uint32_t> refusals{0};
        static std::atomic<uint64_t> lastRefusalLog{0};
        const uint32_t total = refusals.fetch_add(1) + 1;
        const uint64_t refusedAt = GetTickCount64();
        uint64_t logged = lastRefusalLog.load(std::memory_order_relaxed);
        if (refusedAt - logged >= 250 &&
            lastRefusalLog.compare_exchange_strong(logged, refusedAt)) {
            // A refused pose is unchanged, so these are the game's own lengths.
            float length[6]{};
            const bool read = LegLengthsSafely(matrices, count, length);
            Log("legs: REFUSED total=%u drop=%.2f read=%d thigh/shin/hip-ankle "
                "left=%.2f/%.2f/%.2f right=%.2f/%.2f/%.2f cm (expected %.1f/%.1f)",
                total, drop * weight, read ? 1 : 0, length[0], length[1], length[2], length[3],
                length[4], length[5], nativelegs::kThighCm, nativelegs::kShinCm);
        }
    }

    static std::atomic<uint64_t> lastLog{0};
    const uint64_t now = GetTickCount64();
    uint64_t logged = lastLog.load(std::memory_order_relaxed);
    if (now - logged >= 1000 && lastLog.compare_exchange_strong(logged, now)) {
        Log("legs: posed=%d riding=%d feet=%d weight=%.2f drop wanted=%.1f used=%.1f cm",
            posed ? 1 : 0, riding, feet ? 1 : 0, weight, drop, used);
    }
}

bool BlendHandSafely(const float* joints, uint32_t count, int side, float amount,
                     nativearms::HandTarget* target, float turnShare) {
    __try {
        return nativearms::BlendFromHand(joints, count, side, amount, target, turnShare);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// 1 drawn, 0 stored, -1 not known. The drawn sword must be one of his carried objects
// and be attached to joint 637: that joint being near his hand does not mean drawn.
int SwordDrawn() {
    constexpr uint32_t kCarried = 0x9C8, kDrawnSword = 0x2B8, kAttachedTo = 0xF0;
    constexpr uint32_t kCarriedVtable = 0x1208CB0;
    const uintptr_t pawn = g_heroPawn.load(std::memory_order_acquire);
    uintptr_t vtable = 0, block = 0, sword = 0, joint = 0;
    if (!pawn || !ReadPointer(pawn, &vtable) || vtable != g_mainImageBase + kHeroVtable ||
        !ReadPointer(pawn + kCarried, &block) || !block ||
        !ReadPointer(block + kDrawnSword, &sword)) {
        return -1;
    }
    if (!sword) {
        return 0;
    }
    if (!ReadPointer(sword, &vtable) || vtable != g_mainImageBase + kCarriedVtable ||
        !ReadPointer(sword + kAttachedTo, &joint)) {
        return -1;
    }
    return static_cast<uint32_t>(joint) == nativesword::kProps[0] ? 1 : 0;
}

// The sword in his hand, in joint 592's frame, from the last image it was there.
struct HeldBlade {
    uint64_t tick = 0;
    float matrix[16] = {};
};
std::mutex g_bladeMutex;
HeldBlade g_blade;
bool g_fallen = false;         // the sword is on the ground, or falling (g_bladeMutex)
float g_fallenPlace[16] = {};  // in the world
nativedrop::ForcePull g_forcePull;  // also in the world, and g_bladeMutex
// The same for the scabbard, with the sword if that is in it.
bool g_fallenScabbard = false;
glow::Line g_glowLine;  // the scabbard to light up, in the world (g_bladeMutex)
uint64_t g_glowTick = 0;
float g_fallenScabbardPlace[16] = {};
nativedrop::ForcePull g_scabbardPull;
// The tanto (0) and its sheath (1) lying on the ground, in the world, to be lit (LightDropped),
// and the Z on each along which the glow goes (DriveTanto).
bool g_tantoLoose[2] = {};
float g_tantoLoosePlace[2][16] = {};
float g_tantoLooseZ[2][2] = {};
// Hands that stop at solid things. The pose says where the player's hands are, the camera
// update finds what they touch, and the pose uses it.
std::mutex g_touchMutex;
float g_touchPoints[2][handtouch::kPoints][3] = {};  // in the world
bool g_touchActive[2] = {};
uint64_t g_touchTick[2] = {};
handtouch::Contact g_touchContact[2];
uint64_t g_contactTick = 0;
// The drawn katana stops at solid things too (BladeTouch.h, physical_sword.txt). The pose
// says where the player's sword is, the camera update finds what it meets, and the pose
// moves and turns the right hand that holds it.
std::mutex g_swordTouchMutex;
float g_swordTouchPose[16] = {};  // the player's sword, in the world
bladetouch::Shape g_swordTouchShape;
bool g_swordTouchActive = false;
uint64_t g_swordTouchTick = 0;
bladetouch::Contact g_swordContact;
uint64_t g_swordContactTick = 0;
const char* g_swordTouchWhy = "";  // why it is off now, for the log
heldblade::Kind g_swordTouchKind = heldblade::Kind::Katana;  // the blade it is for
// The same for each finger: two points along it, and what is on the palm's side of them.
constexpr int kFingerRays = 3;  // out of the palm at two joints, and along the finger
std::atomic<float> g_fingerFree[2] = {0.0f, 0.0f};  // how far each hand is open and empty
struct FingerSurface {
    bool known = false;
    float at[3] = {};
    float out[3] = {};
};
float g_fingerPoints[2][fingers::kFingers][kFingerRays][3] = {};  // in the world
float g_fingerPalm[2][3] = {};
uint64_t g_fingerTick[2] = {};
FingerSurface g_fingerSurface[2][fingers::kFingers][kFingerRays];
uint64_t g_fingerSurfaceTick = 0;
std::atomic<bool> g_swordOut{false};  // in his hand, because the player drew it
std::atomic<bool> g_swordInUse{false};  // or being slid out or in

// weapon_physics.txt: what a falling item met since the last image, and how it ended, for the
// log ("physics: the katana BOUNCED off Stone ...", "... came to rest 1.80 s after the hand").
// `rested` is whether it was resting before this image's update.
void LogPhysics(nativedrop::Fallen& item, const char* name, bool rested) {
    if (!item.physics()) {
        return;
    }
    char text[256];
    weaponphysics::Bounce bounce;
    while (item.TakeBounce(&bounce)) {
        weaponphysics::DescribeBounce(text, sizeof(text), name, item.rigid().shape(), bounce);
        Log("physics: %s", text);
    }
    if (item.resting() && !rested) {
        weaponphysics::DescribeEnd(text, sizeof(text), name, item.rigid().stats());
        Log("physics: %s", text);
    }
}

// The first rays of a drop asked at once (weapon_physics.txt): answered before its first
// step, so that its first image of flight is looked along too.
void AskFirst(int item, uint32_t id, const nativedrop::Fallen& fallen) {
    nativedrop::GroundAsk ask;
    if (fallen.physics() && g_groundRays.load(std::memory_order_relaxed) && fallen.Ask(&ask)) {
        groundray::Post(item, id, &ask);
    }
}

void LogPhysicsStart(const nativedrop::Fallen& item, const char* name, float above) {
    if (!item.physics()) {
        return;
    }
    char text[160];
    weaponphysics::DescribeStart(text, sizeof(text), name, item.rigid().stats());
    Log("physics: %s, %.0f cm above his feet", text, above);
}

// Shows the fallen sword where it is in the world. `root` is Jin's, in the world, and
// `scabbard` is joint 592 in his space. False when there is none.
bool ShowFallen(const float root[16], const float scabbard[16],
                nativedraw::SwordDraw::Output* draw) {
    constexpr float kIdentity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    float place[16], model[16], local[16];
    {
        std::lock_guard lock(g_bladeMutex);
        if (!g_fallen) {
            return false;
        }
        std::memcpy(place, g_fallenPlace, sizeof(place));
    }
    if (!nativesword::Carry(place, root, kIdentity, model) ||
        !nativesword::Carry(model, scabbard, kIdentity, local)) {
        return false;
    }
    std::memcpy(draw->sword, local, sizeof(local));
    draw->state = nativedraw::State::Dropped;
    draw->place = 1.0f;
    return true;
}

// The same for a fallen scabbard. A sword that is in it goes with it.
bool ShowFallenScabbard(const float root[16], const float scabbard[16],
                        nativedraw::SwordDraw::Output* draw) {
    constexpr float kIdentity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    float place[16], model[16], local[16];
    {
        std::lock_guard lock(g_bladeMutex);
        if (!g_fallenScabbard) {
            return false;
        }
        std::memcpy(place, g_fallenScabbardPlace, sizeof(place));
    }
    if (!nativesword::Carry(place, root, kIdentity, model) ||
        !nativesword::Carry(model, scabbard, kIdentity, local)) {
        return false;
    }
    std::memcpy(draw->scabbard, local, sizeof(local));
    draw->moved = true;
    if (draw->state == nativedraw::State::Sheathed ||
        draw->state == nativedraw::State::Stored) {
        std::memcpy(draw->sword, local, sizeof(local));
    }
    return true;
}

// Drawing the sword by hand (see NativeDraw.h). `wrists` are the player's own, in the
// joints' space, before any limit of Jin's arms. `root` is Jin's, in the world.
// `leftHand` is the left one with its angle. `scabbard` gets joint 592.
dualwield::Grip GripAtTake(heldblade::Kind kind, int side, const float* blade, float slide,
                           const char* how);  // below

nativedraw::SwordDraw::Output DriveDraw(uintptr_t joints, const float root[16],
                                        const float wrists[2][3],
                                        const float leftHand[16], const bool valid[2],
                                        float scabbard[16]) {
    using nativedraw::State;
    static std::mutex mutex;
    static nativedraw::SwordDraw sword;
    static nativedraw::SwordDraw::Output last;
    static LARGE_INTEGER lastTime{};
    static uint64_t logged = 0;
    std::lock_guard lock(mutex);
    LARGE_INTEGER time{}, frequency{};
    QueryPerformanceCounter(&time);
    QueryPerformanceFrequency(&frequency);
    nativedraw::SwordDraw::Input in;
    in.now = GetTickCount64();
    in.dt = static_cast<float>(static_cast<double>(time.QuadPart - lastTime.QuadPart) /
                               static_cast<double>(frequency.QuadPart));
    lastTime = time;
    const bool read = ReadFloats(joints + nativedraw::kScabbard * 0x40, scabbard, 16) &&
                      nativesword::Rigid(scabbard);
    in.drawn = read && g_swordDraw.load(std::memory_order_relaxed) ? SwordDrawn() : -1;
    for (int side = 0; side < 2; ++side) {
        in.valid[side] =
            read && valid[side] && nativedraw::ToLocal(wrists[side], scabbard, in.at[side]);
        // A press that starts within a gadget's reach (or on a taken gadget) is the gadget's
        // until it is let go (bout 24: the gourd lost every press to the sword), and the left
        // grip is never the scabbard's while the bow holds it (bout 208: both took one press).
        // The tanto's press too (Tanto.h Choose: crouched, or clearly away from the hilt), and
        // any right press while the tanto is out of its sheath and not lying where it fell: the
        // hands are exclusive (Tanto.h KatanaMayBeTaken, bout 164).
        static nativedraw::GripClaim claims[2];
        const bool held = xr::GripHeld(side);
        bool other = xr::GadgetHasGrip(side) ||
                     (side == 1 && (g_tantoClaim.load(std::memory_order_relaxed) ||
                                    g_tantoOut.load(std::memory_order_relaxed) ||
                                    g_sheathHeldRight.load(std::memory_order_relaxed))) ||
                     (side == 0 && (g_sheathClaim.load(std::memory_order_relaxed) ||
                                    g_sheathHeld.load(std::memory_order_relaxed) ||
                                    g_tantoClaimLeft.load(std::memory_order_relaxed) ||
                                    g_tantoOutLeft.load(std::memory_order_relaxed)));
        if (GrabSelects()) {
            // grab_system.txt (phase 3): the sword's press only when the core hovers its hilt
            // (either hand) or its scabbard (the left; not the hilt of the katana in the right
            // hand: that is LeftHold's second hand). A hand that holds something else hovers
            // nothing. With nothing hovered, the old pick-ups of a dropped sword stay.
            const bool katanaInRight = g_katanaSide.load(std::memory_order_relaxed) == 1 &&
                                       last.state == State::Held;
            const bool mine = (GrabAllows(side, grabsys::kKatana) &&
                               !(side == 0 && katanaInRight)) ||
                              (side == 0 && GrabAllows(0, grabsys::kScabbard));
            const bool busy = (side == 1 && (g_tantoOut.load(std::memory_order_relaxed) ||
                                             g_sheathHeldRight.load(std::memory_order_relaxed))) ||
                              (side == 0 && (g_sheathHeld.load(std::memory_order_relaxed) ||
                                             g_tantoOutLeft.load(std::memory_order_relaxed))) ||
                              xr::GadgetHeld(side) != torsogadgets::Item::None;
            other = !mine || busy;
        }
        const bool sword = claims[side].Update(held, other, side == 0 && xr::BowGripHeld());
        in.grip[side] = sword && !(side == 1 && realhit::JinIsDead());
    }
    constexpr float kIdentity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    in.valid[0] =
        in.valid[0] && nativesword::Carry(leftHand, scabbard, kIdentity, in.leftHand);
    in.thumb = xr::LeftStickHeld();
    in.asked = xr::StowAsked();
    in.gameMove = HeroInFinisher();  // the game's animation has the blade: no sheathing
    in.fight = roommove::InFight();  // no put-away escape in a fight (bout 208)
    in.curve = g_swordCurve.load(std::memory_order_relaxed);
    in.aim = g_anchors.load(std::memory_order_relaxed);
    in.anchors = g_anchors.load(std::memory_order_relaxed);
    in.leftOnHilt = g_leftOnHilt.load(std::memory_order_relaxed);
    const float toHilt = g_leftToHilt.load(std::memory_order_relaxed);
    in.leftToHilt = toHilt <= hilt::LeftHold::kReach ? toHilt : hilt::LeftHold::kNone;
    in.level = g_swordLevel.load(std::memory_order_relaxed);
    in.turned = g_holsterTurned.load(std::memory_order_relaxed);
    // Which buttons draw it, and how often (HorseSword.h).
    static horsesword::DrawPlan drawPlan;
    const int riding = HeroRiding();
    horsesword::Plan horsePlan, airPlan;
    {
        std::lock_guard plan(g_horsePlanMutex);
        horsePlan = g_horsePlan;
        airPlan = g_airPlan;
    }
    const bool horseOn = g_horseSword.load(std::memory_order_relaxed);
    const horsesword::Plan plan =
        drawPlan.Update(riding, HeroAirborne(), in.now,
                        g_dismountDraw.load(std::memory_order_relaxed), horseOn, horsePlan,
                        airPlan);
    in.tries = plan.count;
    in.early = plan.early;
    {
        std::lock_guard blade(g_bladeMutex);
        // Not on its way to the hand: let go of then, it falls when it gets there.
        in.bladeValid = g_blade.tick != 0 && in.now - g_blade.tick <= 100 &&
                        !g_forcePull.active();
        std::memcpy(in.blade, g_blade.matrix, sizeof(in.blade));
    }
    static nativedrop::Fallen fallen;
    static nativedrop::HandSpeed speed;
    static nativedrop::TravelWatch travel;
    static nativedrop::Fallen fallenScabbard;
    static nativedrop::HandSpeed leftSpeed;
    float hand[3]{}, leftAt[3]{};
    nativedraw::ToModel(wrists[1], root, hand);  // in the world
    nativedraw::ToModel(wrists[0], root, leftAt);
    speed.Add(hand, valid[1] ? in.dt : 0.0f);
    leftSpeed.Add(leftAt, valid[0] ? in.dt : 0.0f);
    // How fast the katana and the scabbard turn in the hands (weapon_physics.txt): their
    // places in the world as last shown, for the spin they leave the hand with.
    static weaponphysics::HandSpin bladeSpin, scabbardSpin;
    {
        float model[16], world[16];
        const bool blade = read && in.bladeValid && last.state == State::Held;
        if (blade) {
            nativedraw::Compose(in.blade, scabbard, model);
            nativedraw::Compose(model, root, world);
        }
        bladeSpin.Add(blade ? world : nullptr, in.dt);
        const bool sheath = read && last.hold[0];
        if (sheath) {
            nativedraw::Compose(last.scabbard, scabbard, model);
            nativedraw::Compose(model, root, world);
        }
        scabbardSpin.Add(sheath ? world : nullptr, in.dt);
    }
    uintptr_t clock = 0;
    if (ReadPointer(g_mainImageBase + nativedrop::kClockOffset, &clock)) {
        const uint64_t start = xr::StartPressTick(), y = xr::YPressTick();
        const nativedrop::Moved moved =
            travel.Update(static_cast<int32_t>(clock), in.now, start, y);
        if (moved != nativedrop::Moved::No) {
            Log("drop: %s (clock %d, START %.1f s ago, Y %.1f s ago, 0 is never)%s",
                moved == nativedrop::Moved::Travelled ? "FAST TRAVEL"
                                                      : "a death or a LOAD, not fast travel",
                static_cast<int32_t>(clock),
                start ? static_cast<double>(in.now - start) / 1000.0 : 0.0,
                y ? static_cast<double>(in.now - y) / 1000.0 : 0.0,
                fallen.active() ? ", with the sword dropped" : "");
            in.giveBack = true;  // for now. Later, harder difficulties may not (the player)
            g_giveBacks.fetch_add(1, std::memory_order_relaxed);  // and the tanto (DriveTanto)
        }
    }
    // Brought back to life where he fell (bout 88: dead, his sword dropped, revived without a
    // reload, and the sword could not be taken again: the clock never restarted). As for a
    // death that reloads, he has it back.
    {
        static bool wasDead = false;
        const bool dead = realhit::JinIsDead();
        if (wasDead && !dead) {
            Log("drop: Jin is alive again%s: the sword is given back",
                fallen.active() ? ", with the sword dropped" : "");
            in.giveBack = true;
            g_giveBacks.fetch_add(1, std::memory_order_relaxed);
        }
        wasDead = dead;
    }
    // The camera update casts the rays, so an answer comes about one image later.
    static uint32_t drops[2] = {};
    const auto fall = [&in](int item, nativedrop::Fallen& object, const char* name) {
        nativedrop::GroundAsk ask;
        nativedrop::GroundAnswer answer;
        const bool rested = object.resting();  // before Answer: that can plant it
        if (groundray::Take(item, drops[item], &ask, &answer) &&
            g_groundRays.load(std::memory_order_relaxed)) {
            object.Answer(ask, answer);
        }
        const bool want = g_groundRays.load(std::memory_order_relaxed) && object.Ask(&ask);
        groundray::Post(item, drops[item], want ? &ask : nullptr);
        object.Update(in.dt);
        LogPhysics(object, item == 0 ? "katana" : name, rested);
        if (object.resting() && !rested && object.stuck()) {
            const float* p = object.place();
            Log("drop: the %s is STUCK %.1f cm in, its handle %.0f deg from straight up, "
                "surface %d (%s)", name, object.depth(),
                std::acos(std::fmax(-1.0f, std::fmin(1.0f, -p[10]))) * 57.29578f,
                object.surface(), nativedrop::SurfaceName(object.surface()));
        } else if (object.resting() && !rested) {
            Log("drop: the %s LANDED %s, sloping %.1f deg, surface %d (%s)", name,
                object.answered() ? "on the ground (rays)" : "at foot height (no rays)",
                std::atan(object.line().rise) * 57.29578f, object.surface(),
                nativedrop::SurfaceName(object.surface()));
        }
    };
    fall(0, fallen, "sword");
    {
        // The bow is up: not the left trigger that pinches the blade to wipe it (blade_wipe.txt),
        // which must not keep the sword from being drawn again after the game's clean.
        const uint64_t done = g_wipeDoneTick.load(std::memory_order_relaxed);
        const bool wipes = g_wipeHolds.load(std::memory_order_relaxed) ||
                           (done != 0 && GetTickCount64() - done <= 4000);
        in.busy = xr::BowGripHeld() || (xr::LeftTriggerHeld() && !wipes);
    }
    const bool realistic = g_realisticGrab.load(std::memory_order_relaxed);
    float distance = 0.0f;
    if (fallen.active() && valid[1]) {
        distance = fallen.Distance(hand, nativedrop::kHandle);
        // Not the press that pulls the tanto or its sheath instead (Tanto.h ChoosePull: the
        // one the hand points at, 2026-12-06).
        in.canPickUp = distance <= nativedrop::PickUpReach(realistic) &&
                       !g_tantoYield[1].load(std::memory_order_relaxed);
    }
    fall(1, fallenScabbard, "scabbard");
    float leftDistance = 0.0f;
    if (fallenScabbard.active() && valid[0]) {
        leftDistance = fallenScabbard.Distance(leftAt, nativedrop::kScabbardBody);
        in.canPickScabbard = leftDistance <= nativedrop::PickUpReach(realistic) &&
                             !in.leftOnHilt && !(in.leftToHilt < leftDistance) &&
                             !g_tantoYield[0].load(std::memory_order_relaxed);
    }
    // standoffs.txt: in a standoff a pull on the hilt is the draw-cut that lets Y go, and the
    // game draws for its strike (Standoff.h). From the last image's step. The left thumb
    // resting on the thumb rest for a beat with the scabbard held, facing enemies who allow it,
    // starts the game's standoff (ThumbRest); the left stick click (L3) never does, and stays
    // the draw's thumb push as before. The start does NOT push the hilt up (the owner,
    // 2026-12-04: "The blade should NOT kick up automatically"): in the standoff's wait the
    // kick does (L3 or the left stick pushed up, StandoffKick.h), shown as the thumb's push
    // (NativeDraw's koiguchi) with no draw behind it.
    const bool click = in.thumb && !xr::RightStickHeld();  // both sticks: the jank mark
    const bool standoffStart = standoff::ThumbRest(
        last.hold[0], last.state == State::Stored || last.state == State::Sheathed, click);
    // mushin.txt: Mushin's kick outside standoffs pushes the hilt up the same way (MushinGame.h).
    in.thumb = in.thumb || standoff::TakeKickPush() || mushin::TakeKickPush();
    in.standoff = standoff::FreezeDraw() || standoffStart;
    // dual_wield.txt (DualWield.h, docs/DUAL-WIELD.md): the katana in the left hand. The hand
    // that holds it plays the hilt's part in NativeDraw (its 1); then the right hand is no
    // scabbard hand (the scabbard stays on the belt). The left hand takes it three ways:
    //   - from its scabbard, by its hilt (the owner, 2026-12-06: "Left hand pulls it out in
    //     reverse grip by default"): the left grip goes down with its fist along the hilt, not
    //     on the scabbard's mouth past the guard (DualWield.h LeftFistOnHilt), and the right
    //     hand is not on it;
    //   - by the PASS: on the hilt with the right (the two-hand grip), the right lets go and it
    //     stays in the left (and back: the right grip goes down near its hilt);
    //   - by the TOSS: let go by one hand, caught in the air by the other (DualWield.h Catches;
    //     the owner: "then you can toss it to your other hand").
    // Its grip is decided as it is taken, by how that hand meets its handle (GripAtTake), and
    // never while it is held. Put away (no hand on its hilt in the scabbard), dropped or unknown,
    // it is the right hand's again.
    int katanaSide = g_katanaSide.load(std::memory_order_relaxed);
    float rightNearHilt = -1.0f;
    // The toss: which hand let it go last (-1 none since), when, and whether it was thrown
    // toward the other hand (for the "missed" line).
    static int tossFrom = -1;
    static uint64_t tossAt = 0;
    static bool tossed = false;
    int caughtBy = -1;
    {
        const dualwield::Config dual = DualConfig();
        static bool rightWas = false, leftWas = false;
        const bool rightDown = xr::GripHeld(1), leftDown = xr::GripHeld(0);
        const bool rightPressed = rightDown && !rightWas;
        rightWas = rightDown;
        // The left grip as the sword's (its claims above: not a gadget's, the tanto's, its
        // sheath's or the bow's).
        const bool leftPressed = in.grip[0] && !leftWas;
        leftWas = in.grip[0];
        const bool heldWas = last.state == State::Held && !(last.place > 0.0f);
        const bool inScabbard = last.state == State::Stored || last.state == State::Sheathed;
        // Back to the right hand once it is out of the left: put away, dropped or not known
        // (never while the left hand slides it into the scabbard, or draws it).
        const bool gone = (inScabbard && !last.hold[1]) || last.state == State::Dropped ||
                          last.state == State::Unknown;
        if (katanaSide != 1 && (gone || !dual.on || !dual.left)) {
            katanaSide = 1;
            Log("dual: the katana is the right hand's again (%s)",
                !dual.on || !dual.left ? "dual_wield.txt" : "out of the hand");
        }
        // The left hand draws it from its scabbard: its press with its fist on the hilt.
        if (dual.on && dual.left && katanaSide == 1 && inScabbard && !last.hold[1] &&
            !last.hold[0] && leftPressed && !rightDown && in.valid[0] && !realhit::JinIsDead()) {
            float frame[16], fist[3], local[3];
            float along = NAN, off = NAN;
            const float middle[3] = {0.0f, 0.0f, hilt::Middle(0.0f)};
            if (dualwield::GripFrame(0, in.leftHand, 0.0f, frame)) {
                nativedraw::ToModel(middle, frame, fist);
                const bool onLine = nativedraw::ToLocal(fist, last.sword, local) &&
                                    dualwield::LeftFistOnHilt(local, &along, &off);
                // grab_system.txt (phase 3): the hilt when the core hovers it, the scabbard when
                // it hovers that (the nearest handle to the palm tells them apart).
                if (GrabSelects() ? GrabHover(0) == grabsys::kKatana : onLine) {
                    katanaSide = 0;
                    in.hiltInHand = true;
                    const float slide = dualwield::LeftSlideOnHilt(along);
                    g_hiltSlide.store(slide, std::memory_order_relaxed);
                    Log("dual: the LEFT hand takes the katana's hilt in its scabbard (its fist %.1f "
                        "cm along the sword, %.1f off its line; the scabbard's mouth is past %.0f), "
                        "%.1f cm along the hilt",
                        along, off, dualwield::kHiltGuard, slide);
                } else {
                    Log("dual: the left grip at the katana: its fist %.1f cm along the sword, %.1f "
                        "off its line: the scabbard's, not the hilt", along, off);
                }
            }
        }
        float hiltAt[3] = {NAN, NAN, NAN};
        if (in.bladeValid) {
            const float middle[3] = {0.0f, 0.0f, hilt::Middle(g_hiltSlide.load(std::memory_order_relaxed))};
            nativedraw::ToModel(middle, in.blade, hiltAt);
        }
        float bladeModel[16]{};
        const bool bladeKnown = in.bladeValid && read;
        if (bladeKnown) {
            nativedraw::Compose(in.blade, scabbard, bladeModel);
        }
        const float* rightAt = in.at[1];  // as the player's right hand is, before any swap
        if (katanaSide == 0 && valid[1] && std::isfinite(hiltAt[0])) {
            rightNearHilt = std::hypot(rightAt[0] - hiltAt[0], rightAt[1] - hiltAt[1],
                                       rightAt[2] - hiltAt[2]);
        }
        const bool rightEmpty = xr::GadgetHeld(1) == torsogadgets::Item::None &&
                                !g_tantoOut.load(std::memory_order_relaxed) &&
                                !g_tantoClaim.load(std::memory_order_relaxed) &&
                                !g_sheathHeldRight.load(std::memory_order_relaxed);
        if (dual.on && dual.left && heldWas && !realhit::JinIsDead()) {
            if (katanaSide == 1 && !in.grip[1] && g_leftOnHilt.load(std::memory_order_relaxed) &&
                leftDown) {
                // The left hand stays where it was on the hilt: alone, its fingers' middle
                // where the two-hand grip had it (DualWield.h LeftAloneSlide).
                const float slide = std::fmax(
                    hilt::kLowest, std::fmin(0.0f, dualwield::kLeftMiddle +
                                                       g_leftSlide.load(std::memory_order_relaxed) -
                                                       hilt::Middle(0.0f)));
                g_hiltSlide.store(slide, std::memory_order_relaxed);
                katanaSide = 0;
                Log("dual: the katana PASSED to the left hand (the right let go with the left on its "
                    "hilt, %.1f cm along it)", slide);
                g_katanaWay.store(static_cast<int>(GripAtTake(heldblade::Kind::Katana, 0,
                                                              bladeKnown ? bladeModel : nullptr,
                                                              slide, "passed from the right hand")),
                                  std::memory_order_relaxed);
            } else if (katanaSide == 0 && rightPressed && rightEmpty &&
                       dualwield::PassTo(rightPressed, rightNearHilt, dual.pass, rightEmpty)) {
                katanaSide = 1;
                g_hiltSlide.store(0.0f, std::memory_order_relaxed);
                Log("dual: the katana PASSED to the right hand (its grip %.0f cm from the hilt; the "
                    "left lets go)", rightNearHilt);
                g_katanaWay.store(static_cast<int>(GripAtTake(heldblade::Kind::Katana, 1,
                                                              bladeKnown ? bladeModel : nullptr,
                                                              0.0f, "passed from the left hand")),
                                  std::memory_order_relaxed);
            }
        }
        // The toss: in the air, a free hand whose grip (as the sword's) is down catches it when
        // its handle comes within `catch` of that wrist; the other hand is asked first.
        const bool flying = last.state == State::Dropped && fallen.active() && !fallen.resting();
        if (dual.on && dual.toss && flying && tossFrom >= 0 && !realhit::JinIsDead() &&
            HeroRiding() == 0) {
            const float age = static_cast<float>(in.now - tossAt) / 1000.0f;
            for (int k = 0; k < 2 && caughtBy < 0; ++k) {
                const int side = k == 0 ? 1 - tossFrom : tossFrom;
                if (side == 0 && !dual.left) {
                    continue;
                }
                // The left hand holding the scabbard is not free; nor a hand with the tanto
                // (its grip is then not the sword's: in.grip).
                const bool free = valid[side] && (side == 1 || !last.hold[0]);
                const float d = fallen.Distance(side == 0 ? leftAt : hand, nativedrop::kHandle);
                if (dualwield::Catches(true, age, dual.catchTime, in.grip[side], free, d,
                                       dual.catchReach)) {
                    caughtBy = side;
                    katanaSide = side;
                    in.caught = true;
                    in.canPickUp = true;
                    distance = d;
                }
            }
        }
        if (tossFrom >= 0 && caughtBy < 0 &&
            (!fallen.active() || fallen.resting() ||
             static_cast<float>(in.now - tossAt) / 1000.0f > dual.catchTime)) {
            if (tossed && fallen.active()) {
                Log("toss: the katana from the %s to the %s hand: missed (%s): it falls on",
                    dualwield::SideName(tossFrom), dualwield::SideName(1 - tossFrom),
                    fallen.resting() ? "it landed" : "too late to catch");
            }
            tossFrom = -1;
            tossed = false;
        }
        if (katanaSide == 0) {
            // The left hand plays the hilt's part; the right is no scabbard hand.
            std::memcpy(in.at[1], in.at[0], sizeof(in.at[1]));
            in.valid[1] = read && valid[0];
            in.grip[1] = in.grip[0] && !realhit::JinIsDead();
            in.grip[0] = false;
            in.valid[0] = false;
            in.leftOnHilt = false;
            in.leftToHilt = hilt::LeftHold::kNone;
        }
        g_katanaSide.store(katanaSide, std::memory_order_relaxed);
    }
    nativedraw::SwordDraw::Output out = sword.Update(in);
    {
        standoff::Hands hands;
        hands.known = out.state != State::Unknown;
        hands.tracked = valid[1];
        std::memcpy(hands.at, hand, sizeof(hands.at));
        hands.stored = out.state == State::Stored || out.state == State::Sheathed;
        hands.handle = out.hold[1];
        hands.held = out.state == State::Held;
        hands.pull = out.pull;
        const float* v = speed.velocity();
        // An untracked hand is never still, so it can never be taken as ready.
        hands.handSpeed = valid[1] ? std::hypot(v[0], v[1], v[2]) : 1.0e9f;
        hands.scabbard = out.hold[0];
        hands.click = click;
        hands.stickUp = xr::LeftStickUp();
        hands.reach = out.reach[1];
        standoff::Drive(g_mainImageBase, hands);
        // Mushin (MushinGame.h): the same kick outside a standoff, the focus, the strike.
        mushin::Hands mh;
        mh.known = hands.known;
        mh.stored = hands.stored;
        mh.held = hands.held;
        mh.scabbard = hands.scabbard;
        mh.click = hands.click;
        mh.stickUp = hands.stickUp;
        mh.handSpeed = hands.handSpeed;
        mushin::Drive(g_mainImageBase, mh);
        // Kage-Kubi (KageKubiGame.h): a right stick click with the tanto in the hand.
        kagekubi::Drive(g_mainImageBase, HeroRiding() != 0);
        // The Iai Flash (IaiGame.h): a draw whose hand leaves the scabbard fast and across the
        // draw line is a cut. Either hand: the one that holds the katana (DualWield.h).
        iai::DrawFeed f;
        f.known = hands.known;
        f.freed = last.state == State::Sliding && !last.inserting && out.state == State::Held;
        f.held = out.state == State::Held;
        f.side = g_katanaSide.load(std::memory_order_relaxed) == 0 ? 0 : 1;
        f.reverse = g_katanaWay.load(std::memory_order_relaxed) ==
                    static_cast<int>(dualwield::Grip::Reverse);
        f.wristValid = valid[f.side];
        std::memcpy(f.wrist, wrists[f.side], sizeof(f.wrist));
        float line[16];
        nativedraw::Compose(out.scabbard, scabbard, line);  // the scabbard as shown, his model
        f.axisValid = read;
        std::memcpy(f.axis, line + 8, sizeof(f.axis));
        f.dt = in.dt;
        f.riding = HeroRiding() != 0;
        iai::Drive(g_mainImageBase, f);
        // Chi-Homura (ChiHomuraGame.h): the left grip on the scabbard, the right on the hilt,
        // then a right stick click: the blade's life-stealing fire.
        chihomura::Hands ch;
        ch.known = hands.known;
        ch.scabbard = out.hold[0];
        ch.hilt = out.hold[1];
        ch.held = hands.held;
        ch.stored = hands.stored;
        ch.katanaRight = g_katanaSide.load(std::memory_order_relaxed) == 1;
        chihomura::Drive(g_mainImageBase, ch, HeroRiding() != 0);
    }
    if (out.scabbardDropped && !fallenScabbard.active()) {
        float model[16], place[16];
        nativedraw::Compose(last.scabbard, scabbard, model);  // where it was shown last
        nativedraw::Compose(model, root, place);
        const float* v = leftSpeed.velocity();
        const bool ok = fallenScabbard.Drop(place, v, scabbardSpin.spin(), root[14],
                                            nativedrop::kScabbard, WeaponPhysicsConfig());
        drops[1] += ok;
        Log("drop: the scabbard %s at %.0f cm/s, %.0f cm above his feet, %s",
            ok ? "FELL" : "could not fall", std::hypot(v[0], v[1], v[2]),
            place[14] - root[14],
            out.state == State::Held || out.state == State::Dropped ? "empty"
                                                                    : "with the sword");
        if (ok) {
            LogPhysicsStart(fallenScabbard, "scabbard", place[14] - root[14]);
            AskFirst(1, drops[1], fallenScabbard);
        }
    }
    if (!out.scabbardDropped && fallenScabbard.active()) {
        Log("drop: the scabbard is back (%s, %.0f cm from the hand)",
            in.giveBack ? "given back" : "PICKED UP", leftDistance);
        if (!in.giveBack) {
            std::lock_guard blade(g_bladeMutex);
            g_scabbardPull.Start(fallenScabbard.place(), leftDistance,
                                 realistic ? nativedrop::kRealisticSpeed
                                           : g_pullSpeed.load(std::memory_order_relaxed));
        }
        fallenScabbard.Clear();
    }
    if (out.state == State::Dropped && last.state != State::Dropped && !fallen.active()) {
        float model[16], place[16];
        nativedraw::Compose(in.blade, scabbard, model);
        nativedraw::Compose(model, root, place);
        const float* v = katanaSide == 0 ? leftSpeed.velocity() : speed.velocity();
        // On his death the sword flies out of his hand (the owner, bout 203: "I still held my
        // katana when I died, it should fly out"): flung away from his body, up and out, on
        // top of the hand's own speed; then the dice roll below decides if it sticks.
        float flung[3] = {v[0], v[1], v[2]};
        float spin[3] = {bladeSpin.spin()[0], bladeSpin.spin()[1], bladeSpin.spin()[2]};
        if (realhit::JinIsDead()) {
            static uint32_t tossSeed = static_cast<uint32_t>(GetTickCount64()) | 1u;
            tossSeed = tossSeed * 1664525u + 1013904223u;
            const float r1 = static_cast<float>((tossSeed >> 8) & 0xFFFF) / 65535.0f;
            const float r2 = static_cast<float>((tossSeed >> 20) & 0xFFF) / 4095.0f;
            float away[2] = {place[12] - root[12], place[13] - root[13]};
            float len = std::hypot(away[0], away[1]);
            if (len < 5.0f) {  // the hand over his middle: along the blade instead
                away[0] = place[0];
                away[1] = place[1];
                len = std::hypot(away[0], away[1]);
            }
            if (len > 1e-3f) {
                const float turn = (r1 - 0.5f) * 1.2f;  // up to about 35 degrees either way
                const float c = std::cos(turn), s = std::sin(turn);
                const float x = away[0] / len, y = away[1] / len;
                const float across = 220.0f + 180.0f * r2;  // cm/s
                flung[0] += (x * c - y * s) * across;
                flung[1] += (x * s + y * c) * across;
            }
            flung[2] += 260.0f + 120.0f * r1;
            // And it tumbles end over end, 4 to 8 rad/s, about the level line across it
            // (weapon_physics.txt; the point-down roll below stops the tumble if it comes).
            float across[3] = {place[9], -place[8], 0.0f};
            const float size = std::hypot(across[0], across[1]);
            if (size > 0.1f) {
                for (int i = 0; i < 2; ++i) {
                    spin[i] += across[i] / size * (4.0f + 4.0f * r2);
                }
            }
            Log("drop: on his death the sword flies out of his hand at %.0f cm/s",
                std::hypot(flung[0], flung[1], flung[2]));
            v = flung;
        }
        nativedrop::Body katana = nativedrop::kKatana;
        katana.point = g_bladeStick.load(std::memory_order_relaxed);
        const bool ok = fallen.Drop(place, v, spin, root[14], katana, WeaponPhysicsConfig());
        drops[0] += ok;
        Log("drop: the sword %s at %.0f cm/s, %.0f cm above his feet", ok ? "FELL" : "could not fall",
            std::hypot(v[0], v[1], v[2]), place[14] - root[14]);
        if (ok) {
            LogPhysicsStart(fallen, "katana", place[14] - root[14]);
        }
        // The toss (dual_wield.txt): which hand let it go, and whether toward the other one.
        tossFrom = ok && !realhit::JinIsDead() ? katanaSide : -1;
        tossAt = in.now;
        tossed = false;
        if (tossFrom >= 0) {
            const dualwield::Config dual = DualConfig();
            const float middle[3] = {0.0f, 0.0f, 0.5f * (nativedrop::kHandle.from + nativedrop::kHandle.to)};
            float handleAt[3];
            nativedraw::ToModel(middle, place, handleAt);
            const int other = 1 - tossFrom;
            tossed = dual.on && dual.toss && valid[other] &&
                     dualwield::IsToss(v, handleAt, other == 0 ? leftAt : hand,
                                       xr::GripHeld(other), dual.catchReach);
            if (tossed) {
                Log("toss: the katana from the %s hand toward the %s at %.0f cm/s",
                    dualwield::SideName(tossFrom), dualwield::SideName(other),
                    std::hypot(v[0], v[1], v[2]));
            }
        }
        // On his death, now and then it turns point-down as it falls, so that it stands in
        // the ground where it can, easier to find (the owner, 2026-12-03: 1 in 3).
        if (ok && katana.point && realhit::JinIsDead()) {
            static uint32_t seed = static_cast<uint32_t>(GetTickCount64()) | 1u;
            seed = seed * 1664525u + 1013904223u;
            const float roll = static_cast<float>(seed >> 8) / 16777216.0f;
            if (roll < nativedrop::kDeathPointDownChance) {
                const float leanX = (static_cast<float>((seed >> 4) & 0xFF) / 255.0f - 0.5f) * 0.3f;
                const float leanY = (static_cast<float>((seed >> 12) & 0xFF) / 255.0f - 0.5f) * 0.3f;
                fallen.PointDown(0.25f, leanX, leanY);
                Log("drop: on his death the sword turns point-down as it falls (%.2f < %.2f; "
                    "leaning %.2f %.2f): it stands in the ground where it can",
                    roll, nativedrop::kDeathPointDownChance, leanX, leanY);
            } else {
                Log("drop: on his death it falls as it is (%.2f, point-down below %.2f)", roll,
                    nativedrop::kDeathPointDownChance);
            }
        }
        if (ok) {
            AskFirst(0, drops[0], fallen);  // after PointDown: its rays as it will turn
        }
        blockhit::NoteSwordLeft("the sword left his hand (dropped)");
    }
    if (out.state != State::Dropped && out.state != State::Unknown && fallen.active()) {
        Log("drop: the sword is back (%s, %.0f cm from the hand%s)",
            out.state == State::Held ? "PICKED UP" : in.giveBack ? "given back" : "by the game",
            distance, realistic ? ", realistic grab" : "");
        if (out.state == State::Held) {
            float local[3]{};
            // Caught by the left hand: its default place on the hilt (its wrist is not where
            // the right one's would be).
            const float slide = katanaSide == 1 && distance <= nativedrop::kReach &&
                                        nativedraw::ToLocal(hand, fallen.place(), local)
                                    ? hilt::SlideFor(local[2])
                                    : 0.0f;
            g_hiltSlide.store(slide, std::memory_order_relaxed);
            // The classic rule (the owner, 2026-12-06): the way the hand met its handle. From
            // afar (a force pull) the hand never met it: that hand's own grip.
            float model[16];
            const bool close = distance <= nativedrop::kReach &&
                               nativesword::Carry(fallen.place(), root, kIdentity, model);
            g_katanaWay.store(static_cast<int>(GripAtTake(heldblade::Kind::Katana, katanaSide,
                                                          close ? model : nullptr, slide,
                                                          caughtBy >= 0 ? "caught in the air"
                                                                        : "picked up")),
                              std::memory_order_relaxed);
            if (caughtBy >= 0) {
                Log("toss: the katana from the %s to the %s hand: CAUGHT (its handle %.0f cm from "
                    "the wrist, %.2f s after it was let go)",
                    dualwield::SideName(tossFrom >= 0 ? tossFrom : 1 - caughtBy),
                    dualwield::SideName(caughtBy), distance,
                    static_cast<double>(in.now - tossAt) / 1000.0);
                xr::TickPulse(0.5f);
            }
            tossFrom = -1;
            tossed = false;
            if (g_anchors.load(std::memory_order_relaxed)) {
                Log("anchor: picked up, %.1f cm along the hilt", slide);
            }
            std::lock_guard blade(g_bladeMutex);
            g_forcePull.Start(fallen.place(), distance,
                              realistic ? nativedrop::kRealisticSpeed
                                        : g_pullSpeed.load(std::memory_order_relaxed));
        }
        fallen.Clear();
    }
    {
        std::lock_guard blade(g_bladeMutex);
        g_fallen = fallen.active();
        std::memcpy(g_fallenPlace, fallen.place(), sizeof(g_fallenPlace));
        g_fallenScabbard = fallenScabbard.active();
        std::memcpy(g_fallenScabbardPlace, fallenScabbard.place(),
                    sizeof(g_fallenScabbardPlace));
    }
    if (out.hold[1] && out.state != State::Held && katanaSide == 0) {
        // The left hand on the hilt (dual_wield.txt): its place was found from its fist as it
        // took hold, and stays (its wrist is not where the right one's would be).
    } else if (out.hold[1] && out.state != State::Held) {
        const float slide = hilt::SlideFor(out.grab);
        const float before = g_hiltSlide.exchange(slide, std::memory_order_relaxed);
        if (g_anchors.load(std::memory_order_relaxed) &&
            (!last.hold[1] || std::fabs(slide - before) > 0.5f)) {
            Log("anchor: right hand takes the hilt, its wrist at Z %.1f, %.1f cm along it",
                out.grab, slide);
        }
    } else if (out.state == State::Stored || out.state == State::Sheathed) {
        g_hiltSlide.store(0.0f, std::memory_order_relaxed);
    }
    if (out.state == State::Dropped && read) {
        ShowFallen(root, scabbard, &out);
    }
    if (out.state != State::Unknown && read) {
        ShowFallenScabbard(root, scabbard, &out);
    }

    xr::SwordState buttons;
    buttons.known = out.state != State::Unknown;
    buttons.moving = out.state == State::Drawing || out.state == State::Sliding;
    buttons.stored = out.state == State::Stored || out.state == State::Sheathed ||
                     out.state == State::Dropped;
    buttons.scabbard = out.hold[0];
    buttons.handle = out.hold[1];
    // The left grip is never the game's LB while the sword is known (SwordButtons.h): the
    // guard is only the blade's pose (the owner, 2026-12-04), and with game_parry.txt only
    // the blade presses LB (BlockHit.cpp Press). What is "in reach" here only says which
    // grip the sword takes for itself (a hand on the hilt).
    const bool physicalBlocks = blockhit::On();
    buttons.inReach[0] = out.inReach[0] ||
                         (physicalBlocks && out.state == State::Held &&
                          (in.leftOnHilt || in.leftToHilt <= hilt::LeftHold::kReach ||
                           blockhit::GameParry()));
    // A right grip that takes the tanto (or holds it) is no RB for the game either.
    buttons.inReach[1] = out.inReach[1] || g_tantoClaim.load(std::memory_order_relaxed) ||
                         g_tantoOut.load(std::memory_order_relaxed) ||
                         g_sheathHeldRight.load(std::memory_order_relaxed);
    // The katana in the left hand (dual_wield.txt): the left grip is its, and a right grip
    // near its hilt is the pass (also in the image it passes back), never the game's RB.
    if (katanaSide == 0) {
        buttons.inReach[0] = true;
        buttons.inReach[1] = g_tantoClaim.load(std::memory_order_relaxed) ||
                             g_tantoOut.load(std::memory_order_relaxed) ||
                             g_sheathHeldRight.load(std::memory_order_relaxed);
    }
    if (rightNearHilt >= 0.0f && rightNearHilt <= DualConfig().pass) {
        buttons.inReach[1] = true;
    }
    buttons.draw = out.pressDraw;
    const int press = out.drawTry >= 0 && out.drawTry < plan.count ? out.drawTry : 0;
    buttons.drawWith = plan.button[press];
    buttons.tanto = g_tantoOut.load(std::memory_order_relaxed) ||  // LT kept (SwordButtons.h)
                    g_tantoOutLeft.load(std::memory_order_relaxed);
    xr::SetSword(buttons);
    // For the reins: how near each hand is to what its grip would take here.
    {
        float left = out.reach[0];
        if (out.state == State::Held && in.leftToHilt <= hilt::LeftHold::kReach &&
            (left < 0.0f || in.leftToHilt < left)) {
            left = in.leftToHilt;
        }
        g_swordReach[0].store(left, std::memory_order_relaxed);
        g_swordReach[1].store(out.state == State::Held ? -1.0f : out.reach[1],
                              std::memory_order_relaxed);
    }
    {
        // Each press of the draw button, and when the game drew it (HorseSword.h).
        static bool pressing = false;
        static int lastPress = -1;
        static uint64_t firstPress = 0;
        const char* where = riding == 1         ? "in the saddle"
                            : drawPlan.inAir()    ? "in the air"
                            : drawPlan.settling() ? "just off the horse or landed"
                                                  : "on foot";
        if (out.pressDraw && (!pressing || press != lastPress)) {
            if (!pressing && press == 0) {
                firstPress = in.now;
            }
            if (plan.count > 1 || riding == 1) {
                Log("draw: pressing %s for the game's draw (%d of %d, %s%s)",
                    horsesword::Name(buttons.drawWith), press + 1, plan.count, where,
                    riding == 1 && !horseOn ? ", horse_sword.txt is off" : "");
            }
            lastPress = press;
        }
        pressing = out.pressDraw;
        if ((last.state == State::Drawing || last.redrawing) && in.drawn == 1 &&
            firstPress != 0 && (plan.count > 1 || riding == 1)) {
            Log("draw: the game drew it %llu ms after the first press, on press %d (%s), %s",
                static_cast<unsigned long long>(in.now - firstPress), lastPress + 1,
                lastPress >= 0 && lastPress < plan.count
                    ? horsesword::Name(plan.button[lastPress])
                    : "?",
                where);
            firstPress = 0;
        }
        if (last.state == State::Drawing && out.state == State::Stored && firstPress != 0) {
            Log("draw: the game did NOT draw it after %d press(es) in %llu ms (%s): take hold "
                "again",
                lastPress + 1, static_cast<unsigned long long>(in.now - firstPress), where);
            firstPress = 0;
        }
    }
    if (out.state != State::Unknown) {
        g_swordOut.store(out.state == State::Held, std::memory_order_relaxed);
        static nativedraw::PutAwayHold hold;
        const bool inUse = hold.Update(out.state == State::Held || out.state == State::Sliding ||
                                           out.state == State::Dropped,
                                       out.state == State::Sheathed);
        if (g_swordInUse.exchange(inUse, std::memory_order_relaxed) != inUse) {
            Log("draw: the put-away timer is %s", inUse ? "held off" : "the game's again");
        }
    }

    static const char* const kNames[] = {"not known", "STORED",  "DRAWING",
                                         "SLIDING",   "HELD",    "SHEATHED",
                                         "DROPPED"};
    const bool changed = out.state != last.state || out.hold[0] != last.hold[0] ||
                         out.hold[1] != last.hold[1];
    const bool holding = out.hold[0] || out.hold[1];
    static uint64_t leftLogged = 0;
    if (in.anchors && (out.hold[0] != last.hold[0] ||
                       (out.hold[0] && in.now - leftLogged >= 1000))) {
        leftLogged = in.now;
        Log("anchor: the left hand %s the scabbard, the player's %.1f cm away, %.0f cm off "
            "the hip (%s)",
            !out.hold[0] ? "LETS GO of" : last.hold[0] ? "holds" : "TAKES", out.leftGap,
            out.back, kNames[static_cast<int>(out.state)]);
    }
    if (out.escape == nativedraw::Escape::Sheathe) {
        Log("draw: ESCAPE: the hilt held at the scabbard for %llu ms with the right grip: put "
            "away whatever the angle (the game's timer puts it away)",
            static_cast<unsigned long long>(nativedraw::kEscapeMs));
    } else if (out.escape == nativedraw::Escape::Draw) {
        Log("draw: ESCAPE: both hands held it at the scabbard for %llu ms: drawn without the "
            "pull (game=%d)",
            static_cast<unsigned long long>(nativedraw::kEscapeMs), in.drawn);
    }
    if (out.watchdog) {
        Log("draw: WATCHDOG %s had not moved for %llu ms (hold=%d/%d): the game has it %s, "
            "now %s",
            kNames[static_cast<int>(out.stalled)],
            static_cast<unsigned long long>(out.stalledMs), last.hold[0] ? 1 : 0,
            last.hold[1] ? 1 : 0, in.drawn == 1 ? "DRAWN" : "STORED",
            kNames[static_cast<int>(out.state)]);
    }
    if (out.redrawing != last.redrawing) {
        Log("draw: the game put the sword away by itself: %s",
            out.redrawing ? "drawing it again" : in.drawn == 1 ? "drawn again" : "gave up");
    }
    // L3 with the left grip on the scabbard (Mushin's and the standoff's kick too): the koiguchi,
    // held while the stick is clicked (NativeDraw.h kThumb), shown by RaiseKatana. Never a draw
    // of the game's (bout 208).
    static bool liftWas = false;
    if (out.pushed) {
        Log("draw: L3 pushes the hilt up %.0f cm (%s, %.1f cm out now%s; the game is not asked to "
            "draw)",
            out.lift, kNames[static_cast<int>(out.state)], out.travel,
            in.standoff ? ", a standoff: it stays up" : ", while the click is held");
    } else if (liftWas && !(out.lift > 0.0f)) {
        Log("draw: the thumb's push ends (%s, %.1f cm out): %s", kNames[static_cast<int>(out.state)],
            out.travel,
            out.hold[1]          ? "the right hand has the hilt"
            : !out.hold[0]       ? "the scabbard was let go"
                                 : "the click was let go, it slides back down");
    }
    liftWas = out.lift > 0.0f;
    if (changed || out.inserting != last.inserting || (holding && in.now - logged >= 100)) {
        logged = in.now;
        Log("draw: %s%s hold=%d/%d pull=%.0f (was %.0f) out=%.0f back=%.0f cm, axis "
            "(%.2f %.2f %.2f), game=%d, grips=%d/%d L at (%.0f %.0f %.0f) R at (%.0f %.0f %.0f)",
            kNames[static_cast<int>(out.state)], out.inserting ? " (in)" : "",
            out.hold[0] ? 1 : 0, out.hold[1] ? 1 : 0, out.pull, last.pull, out.travel, out.back,
            out.scabbard[8], out.scabbard[9], out.scabbard[10], in.drawn, in.grip[0] ? 1 : 0,
            in.grip[1] ? 1 : 0, in.at[0][0], in.at[0][1], in.at[0][2], in.at[1][0],
            in.at[1][1], in.at[1][2]);
    }
    // How far the sword is rolled from the scabbard, once it is in his hand: near 0 means
    // that it does not have to roll over between them.
    static bool wasInHand = false;
    const bool inHand = out.state == State::Held && in.bladeValid;
    float onScabbard[16]{};
    if (inHand && !wasInHand &&
        nativesword::Carry(in.blade, out.scabbard, kIdentity, onScabbard)) {
        Log("draw: in the hand, rolled %.0f deg from the scabbard, and %.0f deg off its line "
            "(scabbard %s, joint turned=%d, curve %.0f cm)",
            nativedraw::Roll(onScabbard) * 57.2957795f,
            std::acos(std::fmax(-1.0f, std::fmin(1.0f, onScabbard[10]))) * 57.2957795f,
            out.hold[0] ? "held" : "in the holster", in.turned ? 1 : 0, in.curve);
    }
    wasInHand = inHand;
    // The hand-off from the scabbard to the hand (NativeDraw.h, Leave): how fast it came free,
    // and how long the rest of the blade and the turn to the hand took.
    {
        static uint64_t freeAt = 0, clearAt = 0;
        static float freeOut = 0.0f, freeSpeed = 0.0f;
        if (last.state == State::Sliding && !last.inserting && out.state == State::Held) {
            freeAt = in.now;
            clearAt = 0;
            freeOut = last.travel;
            freeSpeed = in.dt > 0.0f ? (out.travel - last.travel) / in.dt : 0.0f;
        } else if (out.state != State::Held) {
            freeAt = 0;
        }
        if (freeAt != 0 && clearAt == 0 && out.travel >= nativedraw::kOutside) {
            clearAt = in.now;
        }
        if (freeAt != 0 && out.place == 0.0f) {
            Log("draw: free at %.0f cm going %.0f cm/s; all out %llu ms later, in the hand %llu "
                "ms after that",
                freeOut, freeSpeed,
                static_cast<unsigned long long>(clearAt ? clearAt - freeAt : 0),
                static_cast<unsigned long long>(clearAt ? in.now - clearAt : 0));
            freeAt = 0;
        }
    }
    // Where the held sword is when it comes near the mouth, to see why it did not go in.
    static uint64_t bladeLogged = 0;
    if (out.nearMouth && in.now - bladeLogged >= 250) {
        bladeLogged = in.now;
        float m[16]{};  // on the scabbard
        nativesword::Carry(in.blade, out.scabbard, kIdentity, m);
        const float to[3] = {-m[12], -m[13], -m[14]};
        const float along = to[0] * m[8] + to[1] * m[9] + to[2] * m[10];
        Log("draw: near the mouth, not in:%s%s%s%s%s (%.0f cm along, %.0f cm off, angle %.0f, "
            "scabbard %s)",
            out.miss & nativedraw::kNoGrip ? " NO-GRIP" : "",
            out.miss & nativedraw::kNotAway ? " NOT-AWAY-YET" : "",
            out.miss & nativedraw::kTooFarOff ? " OFF" : "",
            out.miss & nativedraw::kTooFarOut ? " ALONG" : "",
            out.miss & nativedraw::kTooTurned ? " ANGLE" : "", along,
            std::hypot(to[0] - m[8] * along, to[1] - m[9] * along, to[2] - m[10] * along),
            std::acos(std::fmax(-1.0f, std::fmin(1.0f, m[10]))) * 57.2957795f,
            out.hold[0] ? "held" : "in the holster");
    }
    // A grip that took nothing, to see how far off it was.
    static bool wasGrip[2] = {};
    for (int side = 0; side < 2; ++side) {
        if (in.grip[side] && !wasGrip[side] && !out.hold[side]) {
            Log("draw: %s grip took nothing (%s, hand %s) at (%.0f %.0f %.0f)",
                side ? "right" : "left", kNames[static_cast<int>(out.state)],
                in.valid[side] ? "seen" : "lost", in.at[side][0], in.at[side][1],
                in.at[side][2]);
        }
        wasGrip[side] = in.grip[side];
    }
    last = out;
    return out;
}

// What an empty hand stops at, apart from Jin's own body: his other arm and palm, the hilt
// and the scabbard, as they were drawn one image ago. They are known only after his arms.
constexpr int kMostOthers = 10;
constexpr int kMostThings = kMostOthers + 8;
struct OtherThings {
    uint64_t tick = 0;
    int count = 0;
    selftouch::Capsule things[kMostOthers];
};
std::mutex g_othersMutex;
OtherThings g_others[2];  // for the left hand, and for the right one

bool ReadPlace(uintptr_t joints, uint32_t joint, float out[3]) {
    return ReadFloats(joints + joint * 0x40 + 0x30, out, 3) &&
           std::isfinite(out[0] + out[1] + out[2]);
}

void AddThing(const float a[3], const float b[3], float radius, selftouch::Capsule* out,
              int* count) {
    std::memcpy(out[*count].a, a, sizeof(out->a));
    std::memcpy(out[*count].b, b, sizeof(out->b));
    out[*count].radius = radius;
    ++*count;
}

// Jin's torso, head and legs, in his own space. They are posed before his arms. The sizes
// are estimates, with some armour. Returns how many there are: 7, or 0 if any is not known.
int AddBody(uintptr_t joints, selftouch::Capsule* out) {
    float hips[3], neck[3], head[3], leg[2][3][3];
    if (!ReadPlace(joints, nativelegs::kHips, hips) ||
        !ReadPlace(joints, nativespine::kNeckBase, neck) ||
        !ReadPlace(joints, nativeposture::kHead, head)) {
        return 0;
    }
    for (int side = 0; side < 2; ++side) {
        const nativelegs::LegJoints& joint = nativelegs::kLegs[side];
        if (!ReadPlace(joints, joint.hip, leg[side][0]) ||
            !ReadPlace(joints, joint.knee, leg[side][1]) ||
            !ReadPlace(joints, joint.ankle, leg[side][2])) {
            return 0;
        }
    }
    float across[3], up[3];
    for (int k = 0; k < 3; ++k) {
        across[k] = leg[0][0][k] - leg[1][0][k];
        up[k] = neck[k] - hips[k];
    }
    if (!nativearms::Normalize(across) || !nativearms::Normalize(up)) {
        return 0;
    }
    int count = 0;
    for (const float way : {6.5f, -6.5f}) {  // wider than it is deep
        float a[3], b[3];
        for (int k = 0; k < 3; ++k) {
            a[k] = hips[k] + across[k] * way;
            b[k] = neck[k] + across[k] * way - up[k] * 9.0f;
        }
        AddThing(a, b, 10.0f, out, &count);
    }
    AddThing(neck, head, 8.0f, out, &count);
    for (const auto& one : leg) {
        AddThing(one[0], one[1], 8.0f, out, &count);
        AddThing(one[1], one[2], 5.5f, out, &count);
    }
    return count;
}

// After everything else: keeps what the next image's hands stop at.
void KeepOthers(uintptr_t joints, uint32_t count, const nativedraw::SwordDraw::Output& draw) {
    if (!g_selfTouch.load(std::memory_order_relaxed) || count <= fingers::kHands[1] + 25) {
        return;
    }
    OtherThings next[2];
    const uint64_t now = GetTickCount64();
    selftouch::Capsule held[kMostOthers];
    int heldCount = 0;
    float joint[16]{};
    if (draw.state != nativedraw::State::Unknown &&
        ReadFloats(joints + nativesword::kProps[0] * 0x40, joint, 16) &&
        nativesword::Rigid(joint)) {
        const float ends[2][3] = {{0.0f, 0.0f, hilt::kBottom}, {0.0f, 0.0f, hilt::kRightHigh}};
        float a[3], b[3];
        nativedraw::ToModel(ends[0], joint, a);
        nativedraw::ToModel(ends[1], joint, b);
        AddThing(a, b, 1.2f, held, &heldCount);
    }
    if (draw.state != nativedraw::State::Unknown &&
        ReadFloats(joints + nativesword::kProps[1] * 0x40, joint, 16) &&
        nativesword::Rigid(joint)) {
        constexpr int kParts = 3;
        float before[3] = {};
        for (int i = 0; i <= kParts; ++i) {
            const float z = nativedrop::kScabbardBody.to * static_cast<float>(i) / kParts;
            const float at[3] = {0.0f,
                                 nativedraw::CurveY(z, g_swordCurve.load(std::memory_order_relaxed),
                                                    g_swordLevel.load(std::memory_order_relaxed)),
                                 z};
            float place[3];
            nativedraw::ToModel(at, joint, place);
            if (i > 0) {
                AddThing(before, place, 2.3f, held, &heldCount);
            }
            std::memcpy(before, place, sizeof(before));
        }
    }
    for (int side = 0; side < 2; ++side) {
        OtherThings& out = next[side];
        const int other = 1 - side;
        const nativearms::ArmJoints& arm = nativearms::kArms[other];
        float upper[3], elbow[3], wrist[3], index[3], little[3];
        if (ReadPlace(joints, arm.upper, upper) && ReadPlace(joints, arm.forearm, elbow) &&
            ReadPlace(joints, arm.hand, wrist) &&
            ReadPlace(joints, fingers::kHands[other] + fingers::kChain[0][1], index) &&
            ReadPlace(joints, fingers::kHands[other] + fingers::kChain[3][1], little)) {
            AddThing(upper, elbow, 5.0f, out.things, &out.count);
            AddThing(elbow, wrist, 4.0f, out.things, &out.count);
            AddThing(wrist, index, 1.3f, out.things, &out.count);
            AddThing(wrist, little, 1.3f, out.things, &out.count);
        }
        for (int i = 0; i < heldCount && out.count < kMostOthers; ++i) {
            out.things[out.count++] = held[i];
        }
        out.tick = now;
    }
    std::lock_guard lock(g_othersMutex);
    g_others[0] = next[0];
    g_others[1] = next[1];
}

// Keeps an empty, drawn hand out of Jin himself, his other hand, the hilt and the
// scabbard. `anchored` is how far it is on an anchor, which must not be stopped. Returns
// how strongly its controller should buzz.
float StopAtSelf(int side, uintptr_t joints, float control, float anchored,
                nativearms::HandTarget* target) {
    static std::mutex mutex;
    static selftouch::Hand hands[2];
    static LARGE_INTEGER last[2] = {};
    static uint64_t logged = 0;
    static float most[2] = {};
    static unsigned released[2] = {};
    static double slowest = 0.0;
    std::lock_guard lock(mutex);
    LARGE_INTEGER time{}, frequency{}, done{};
    QueryPerformanceCounter(&time);
    QueryPerformanceFrequency(&frequency);
    const float dt =
        static_cast<float>(static_cast<double>(time.QuadPart - last[side].QuadPart) /
                           static_cast<double>(frequency.QuadPart));
    last[side] = time;
    if (!g_selfTouch.load(std::memory_order_relaxed)) {
        hands[side] = selftouch::Hand();
        return 0.0f;
    }
    const float share = g_handEmpty[side].load(std::memory_order_relaxed) *
                        std::fmax(0.0f, std::fmin(1.0f, control)) *
                        (1.0f - std::fmax(0.0f, std::fmin(1.0f, anchored)));
    selftouch::Capsule things[kMostThings];
    int count = AddBody(joints, things);
    {
        std::lock_guard others(g_othersMutex);
        const OtherThings& other = g_others[side];
        if (other.tick != 0 && GetTickCount64() - other.tick <= 100) {
            for (int i = 0; i < other.count && count < kMostThings; ++i) {
                things[count++] = other.things[i];
            }
        }
    }
    float balls[selftouch::kBalls][3], off[3];
    selftouch::Balls(target->wrist, target->fingers, target->thumb, balls);
    hands[side].Update(balls, things, count, share, dt, off);
    float gap = 1.0e9f;
    for (int n = 0; n < count; ++n) {
        for (int i = 0; i < selftouch::kBalls; ++i) {
            float way[3];
            gap = std::fmin(gap, selftouch::Apart(balls[i], selftouch::kRadius[i], things[n],
                                                  way));
        }
    }
    const float pushed = std::sqrt(nativearms::Dot(off, off));
    const float buzz = share * touchbuzz::Strength(pushed > 0.1f ? -pushed
                                                                : std::fmax(0.0f, gap));
    for (int k = 0; k < 3; ++k) {
        target->wrist[k] += off[k];
    }
    QueryPerformanceCounter(&done);
    slowest = std::fmax(slowest, 1.0e6 * static_cast<double>(done.QuadPart - time.QuadPart) /
                                     static_cast<double>(frequency.QuadPart));
    most[side] = std::fmax(most[side], std::sqrt(nativearms::Dot(off, off)));
    const uint64_t now = GetTickCount64();
    if (now - logged >= 1000) {
        const unsigned let[2] = {hands[0].released(), hands[1].released()};
        if (most[0] > 0.1f || most[1] > 0.1f) {
            Log("self: left up to %.1f cm, right up to %.1f cm from the player's hands, let go "
                "%u/%u times, %d things, %.0f us at most", most[0], most[1],
                let[0] - released[0], let[1] - released[1], count, slowest);
        }
        released[0] = let[0];
        released[1] = let[1];
        most[0] = most[1] = 0.0f;
        slowest = 0.0;
        logged = now;
    }
    return buzz;
}

// Where the drawn blade is, for real hits and blocks. `sword` is after everything that
// moves it but KickBlade, or null.
void ShowBlade(uintptr_t job, const float* sword) {
    float root[16]{};
    float model[swing::kPoints][3], world[swing::kPoints][3];
    const bool rootRead = sword && ReadFloats(job, root, 16);
    const swinggate::Drop drop =
        swinggate::WhyDropped(sword != nullptr, rootRead, rootRead && nativesword::Rigid(sword));
    {
        // Once a second while it drops the blade for a reason other than an empty hand, and
        // once as the hand empties: so a lost feed (bout 163) shows in the log.
        static std::mutex mutex;
        static swinggate::Drop was = swinggate::Drop::NotHeld;
        static uint64_t logged = 0;
        static unsigned drops = 0;
        std::lock_guard lock(mutex);
        const uint64_t now = GetTickCount64();
        drops += drop != swinggate::Drop::None;
        const bool emptied = drop == swinggate::Drop::NotHeld && was != swinggate::Drop::NotHeld;
        if (drop != swinggate::Drop::None && (emptied || drop != swinggate::Drop::NotHeld) &&
            now - logged >= 1000) {
            if (drop == swinggate::Drop::NotRigid) {
                Log("blade feed: dropped for real hits: %s (off by %.3f, 0.02 allowed), %u "
                    "image(s) since the last line", swinggate::Name(drop),
                    swinggate::RigidError(sword), drops);
            } else {
                Log("blade feed: dropped for real hits: %s, %u image(s) since the last line",
                    swinggate::Name(drop), drops);
            }
            logged = now;
            drops = 0;
        }
        if (drop == swinggate::Drop::NotHeld || drop == swinggate::Drop::None) {
            was = drop;
        }
    }
    if (drop != swinggate::Drop::None) {
        realhit::SetBlade(nullptr, nullptr);
        return;
    }
    const float radius = g_swordCurve.load(std::memory_order_relaxed);
    const float level = g_swordLevel.load(std::memory_order_relaxed);
    const heldblade::Spec katana = heldblade::Katana(0.0f);
    for (int i = 0; i < swing::kPoints; ++i) {
        const float z = heldblade::SwingZ(katana, i);  // 5 to 85: the tip is at 85.6
        const float at[3] = {0.0f, nativedraw::CurveY(z, radius, level), z};
        nativedraw::ToModel(at, sword, model[i]);
        nativedraw::ToModel(model[i], root, world[i]);
    }
    realhit::SetBlade(model, world);
}

// Moves a drawn hand out of what it touches, and says where the player's is. Returns how
// strongly its controller should buzz.
float TouchHand(int side, const float world[16], bool active, nativearms::HandTarget* target) {
    if (!g_handTouch.load(std::memory_order_relaxed)) {
        return 0.0f;
    }
    float points[handtouch::kPoints][3];
    for (int i = 0; i < handtouch::kPoints; ++i) {
        float model[3];
        for (int k = 0; k < 3; ++k) {
            model[k] = target->wrist[k] + target->fingers[k] * handtouch::kAlong[i] +
                       target->thumb[k] * handtouch::kAcross[i];
        }
        nativedraw::ToModel(model, world, points[i]);
    }
    const uint64_t now = GetTickCount64();
    handtouch::Contact contact;
    {
        std::lock_guard lock(g_touchMutex);
        std::memcpy(g_touchPoints[side], points, sizeof(points));
        g_touchActive[side] = active;
        g_touchTick[side] = now;
        if (g_contactTick == 0 || now - g_contactTick > 100) {
            return 0.0f;
        }
        contact = g_touchContact[side];
    }
    float off[3];
    handtouch::Apply(contact, points, off);
    // Planes have no end, and what they were found on does: only near that.
    constexpr float kBeside = 6.0f;
    float gap = 1.0e9f;
    for (int i = 0; i < contact.count; ++i) {
        const handtouch::Plane& plane = contact.planes[i];
        float to[3];
        for (int k = 0; k < 3; ++k) {
            to[k] = points[plane.point][k] - plane.at[k];
        }
        const float out = nativearms::Dot(to, plane.out);
        if (nativearms::Dot(to, to) - out * out < kBeside * kBeside) {
            gap = std::fmin(gap, out - handtouch::kRadius[plane.point]);
        }
    }
    const float pushed = std::sqrt(nativearms::Dot(off, off));
    const float buzz =
        active ? touchbuzz::Strength(pushed > 0.1f ? -pushed : std::fmax(0.0f, gap)) : 0.0f;
    for (int row = 0; row < 3; ++row) {
        target->wrist[row] += nativearms::Dot(off, world + row * 4);
    }
    return buzz;
}

// The katana in the right hand, as HeldBlade.h has it: where the hand slid on its hilt.
heldblade::Spec KatanaSpec() {
    const heldblade::Spec katana = heldblade::Katana(g_anchors.load(std::memory_order_relaxed)
                                                         ? g_hiltSlide.load(std::memory_order_relaxed)
                                                         : 0.0f);
    // dual_wield.txt: in the hand that holds it, its way (DualWield.h).
    return heldblade::InHand(katana, g_katanaSide.load(std::memory_order_relaxed),
                             static_cast<dualwield::Grip>(g_katanaWay.load(std::memory_order_relaxed)));
}

// Keeps the drawn blade (the katana, or the tanto in its reverse grip: `blade`, HeldBlade.h)
// out of solid things (BladeTouch.h): turns and moves the right hand that holds it, before
// the arm is posed, so that the blade, which is placed from the drawn hand, goes with it.
// `world` is Jin's root. `held`: the blade is in his hand, out of its scabbard or sheath.
// `why` is null when it may stop, or why not. Returns how strongly the right controller
// should buzz.
float TouchSword(const float world[16], bool held, const char* why, const heldblade::Spec& blade,
                 nativearms::HandTarget* target) {
    g_swordTouching.store(false, std::memory_order_relaxed);
    if (!g_physicalSword.load(std::memory_order_relaxed)) {
        return 0.0f;
    }
    const uint64_t now = GetTickCount64();
    float hand[16], model[16], sword[16];
    const bool known = held && dualwield::HandJoint(blade.side, *target, hand) &&
                       heldblade::FromHand(blade, hand, model);
    bladetouch::Shape shape = heldblade::TouchShape(blade);
    if (blade.curved) {
        const float radius = g_swordCurve.load(std::memory_order_relaxed);
        const float level = g_swordLevel.load(std::memory_order_relaxed);
        for (int i = 0; i < bladetouch::kPoints; ++i) {
            shape.local[i][1] = nativedraw::CurveY(shape.local[i][2], radius, level);
        }
    }
    bladetouch::Contact contact;
    bool fresh = false;
    {
        std::lock_guard lock(g_swordTouchMutex);
        const char* reason = !held ? "not in his hand" : !known ? "no grip" : why ? why : "";
        static heldblade::Kind saidKind = heldblade::Kind::Katana;
        if (std::strcmp(reason, g_swordTouchWhy) != 0 || (known && blade.kind != saidKind)) {
            Log("swordtouch: %s%s (%s)", *reason ? "off, " : "ON", reason,
                heldblade::KindName(blade.kind));
            g_swordTouchWhy = reason;
            saidKind = known ? blade.kind : saidKind;
        }
        // Another blade in the hand: what the last one met says nothing about this one.
        if (known && blade.kind != g_swordTouchKind) {
            g_swordTouchKind = blade.kind;
            g_swordContactTick = 0;
        }
        g_swordTouchActive = known && !why;
        g_swordTouchTick = now;
        if (!known) {
            return 0.0f;
        }
        nativedraw::Compose(model, world, sword);  // in the world
        std::memcpy(g_swordTouchPose, sword, sizeof(sword));
        g_swordTouchShape = shape;
        fresh = g_swordContactTick != 0 && now - g_swordContactTick <= 100;
        if (fresh) {
            contact = g_swordContact;
        }
    }
    if (!fresh) {
        return 0.0f;
    }
    const bladetouch::Correction fix = bladetouch::Apply(
        contact, sword, shape, g_swordTurnLength.load(std::memory_order_relaxed));
    float pivot[3], wrist[3], moved[3], tip[3], drawnTip[3];
    bladetouch::ToWorld(shape.local[bladetouch::kHand], sword, pivot);
    bladetouch::ToWorld(shape.local[bladetouch::kTip], sword, tip);
    bladetouch::Place(fix, pivot, tip, drawnTip);
    nativedraw::ToModel(target->wrist, world, wrist);
    bladetouch::Place(fix, pivot, wrist, moved);
    if (!nativedraw::ToLocal(moved, world, target->wrist)) {
        return 0.0f;
    }
    for (float* way : {target->fingers, target->thumb}) {
        float inWorld[3] = {}, turned[3];
        for (int row = 0; row < 3; ++row) {
            for (int k = 0; k < 3; ++k) {
                inWorld[k] += way[row] * world[row * 4 + k];
            }
        }
        bladetouch::PlaceDirection(fix, inWorld, turned);
        for (int row = 0; row < 3; ++row) {
            way[row] = nativearms::Dot(turned, world + row * 4);
        }
    }
    const float pushed = std::fmax(bladetouch::Distance(wrist, moved),
                                   bladetouch::Distance(tip, drawnTip));
    const bool touching = held && !why && pushed > 0.1f;
    g_swordTouching.store(touching, std::memory_order_relaxed);
    return touching ? touchbuzz::Strength(-pushed) : 0.0f;
}

// Keeps the drawn katana's blade out of Jin himself (SwordBody.h; on unless
// no_sword_body.txt): his torso, legs, upper arms and the forearm and palm of the left hand
// when it is not on the hilt. It turns and moves the right hand that holds it, as TouchSword
// does for solid things, and before it, so that the world's stop starts from here. All in
// his model space, so that his walking and turning do not move what it stops at, only his
// limbs. `chest` is joints 0 to 10 as posed, `scabbard` joint 592; the arms are as the mod
// posed them one image ago (g_posedArm). `why` is null when it may stop, or why not;
// `glide`: the hand may still glide back from where it was held (not in the game's own
// moves). Returns how strongly the right controller should buzz.
// `blade` is which blade (HeldBlade.h): the katana, or the tanto in its reverse grip, whose
// sheath (`sheath`, his model space, its blade along +Z from 0 to its tip) is left out instead
// of the scabbard's path, so that it still goes in at his waist.
// `sheaths` (Scabbard.h, bout 169): the katana's scabbard as shown, the tanto's sheath and the
// other blade where it lies stop it too, by the same solve; a blade at its OWN sheath's mouth,
// in line, goes in (scabbard::MouthOpen). Its first touch of one is a small Impact tick.
struct SheathColliders {
    bool katana = false;
    float katanaPose[16] = {};  // joint 592 as shown (draw.scabbard on it)
    bool tanto = false;
    float tantoPose[16] = {};   // where the tanto rests, or the held sheath
    float tantoLength = tanto::kTipEnd;
    bool other = false;         // the other blade, lying where it fell
    swordbody::Capsule otherBlade;
};

float StopSwordAtBody(uintptr_t joints, const float* chest, const nativespine::Torso& torso,
                      const float scabbard[16], bool held, const char* why, bool glide,
                      const heldblade::Spec& blade, const float* sheath,
                      const SheathColliders& sheaths, nativearms::HandTarget* target) {
    static std::mutex mutex;
    static swordbody::Stopper stopper;
    static LARGE_INTEGER last{};
    static const char* lastWhy = "";
    static uint64_t logTick = 0;
    static unsigned images = 0, touched = 0, through = 0, started = 0;
    static float most = 0.0f;
    static double slowest = 0.0;
    std::lock_guard lock(mutex);
    LARGE_INTEGER time{}, frequency{}, done{};
    QueryPerformanceCounter(&time);
    QueryPerformanceFrequency(&frequency);
    const float dt = static_cast<float>(static_cast<double>(time.QuadPart - last.QuadPart) /
                                        static_cast<double>(frequency.QuadPart));
    last = time;
    if (!g_swordBody.load(std::memory_order_relaxed)) {
        stopper.Reset();
        lastWhy = "";
        return 0.0f;
    }
    float hand[16], model[16];
    const bool known = held && dualwield::HandJoint(blade.side, *target, hand) &&
                       heldblade::FromHand(blade, hand, model);
    const char* reason = !held ? "not in his hand" : !known ? "no grip" : why ? why : "";
    static heldblade::Kind lastKind = heldblade::Kind::Katana;
    if (std::strcmp(reason, lastWhy) != 0 || (known && blade.kind != lastKind)) {
        Log("swordbody: the blade stops at Jin himself: %s%s (%s)", *reason ? "off, " : "ON",
            reason, heldblade::KindName(blade.kind));
        lastWhy = reason;
    }
    if (!known) {
        stopper.Reset();
        return 0.0f;
    }
    if (blade.kind != lastKind) {
        stopper.Reset();  // another blade: where the last one was drawn says nothing
        lastKind = blade.kind;
    }
    const float radius = g_swordCurve.load(std::memory_order_relaxed);
    const float level = g_swordLevel.load(std::memory_order_relaxed);
    swordbody::Shape shape = heldblade::BodyShape(blade);
    if (blade.curved) {
        for (int i = 0; i < swordbody::kSamples; ++i) {
            shape.local[i][1] = nativedraw::CurveY(shape.local[i][2], radius, level);
        }
        shape.hand[1] = nativedraw::CurveY(shape.hand[2], radius, level);
    }
    // His body, in his model space.
    swordbody::Joints body;
    for (int k = 0; k < 3; ++k) {
        body.hips[k] = chest[nativelegs::kHips * 16 + 12 + k];
        body.chest[k] = chest[nativespine::kChest * 16 + 12 + k];
        body.forward[k] = torso.forward[k];
        body.left[k] = torso.left[k];
    }
    body.torso = std::isfinite(body.hips[0] + body.hips[1] + body.hips[2] + body.chest[0] +
                               body.chest[1] + body.chest[2]);
    body.legs = true;
    for (int side = 0; side < 2 && body.legs; ++side) {
        const nativelegs::LegJoints& leg = nativelegs::kLegs[side];
        body.legs = ReadPlace(joints, leg.hip, body.leg[side][0]) &&
                    ReadPlace(joints, leg.knee, body.leg[side][1]) &&
                    ReadPlace(joints, leg.ankle, body.leg[side][2]);
    }
    {
        PosedArm arms[2];
        {
            std::lock_guard arm(g_leftElbowMutex);
            arms[0] = g_posedArm[0];
            arms[1] = g_posedArm[1];
        }
        const uint64_t now = GetTickCount64();
        // The left forearm and palm, unless that hand is on the hilt too, or pinches the blade
        // to wipe it (blade_wipe.txt). Not the right's, which holds it. With the blade in the
        // left hand (dual_wield.txt), the other way round: the right forearm and palm.
        const bool leftOnHilt = g_leftOnHilt.load(std::memory_order_relaxed) ||
                                g_leftShare.load(std::memory_order_relaxed) > 0.0f ||
                                g_wipePinch.load(std::memory_order_relaxed) > 0.0f;
        // A blade held in REVERSE lies along the forearm of the hand that holds it, out of the
        // little finger's side, and the katana's runs on past that elbow: that arm's upper arm
        // (from its elbow) is no stop for it, or every reverse guard is pushed off the player's
        // own blade (and the block follows where it is shown, not where he holds it).
        const bool reverse = blade.way == dualwield::Grip::Reverse;
        for (int side = 0; side < 2; ++side) {
            const PosedArm& a = arms[side];
            const bool fresh = a.tick != 0 && now - a.tick <= 200;
            body.upperArm[side] = fresh && !(reverse && side == blade.side);
            body.forearm[side] = fresh && side == 1 - blade.side && !(side == 0 && leftOnHilt);
            std::memcpy(body.shoulder[side], a.shoulder, sizeof(a.shoulder));
            std::memcpy(body.elbow[side], a.elbow, sizeof(a.elbow));
            std::memcpy(body.wrist[side], a.wrist, sizeof(a.wrist));
            std::memcpy(body.fingers[side], a.fingers, sizeof(a.fingers));
        }
    }
    swordbody::Capsule capsules[swordbody::kMostCapsules];
    swordbody::Build(body, capsules);
    // The scabbard, the sheath and the other blade (Scabbard.h): never its own at the mouth.
    const bool isTanto = blade.kind == heldblade::Kind::Tanto;
    const float tipAt[3] = {0.0f, blade.curved ? nativedraw::CurveY(blade.tip, radius, level) : 0.0f,
                            blade.tip};
    static bool openWas = false;
    bool open = false;
    if (sheaths.katana && nativesword::Rigid(sheaths.katanaPose)) {
        const bool own = !isTanto && scabbard::MouthOpen(model, tipAt, sheaths.katanaPose,
                                                         scabbard::kKatanaTo,
                                                         scabbard::kKatanaRadius, radius, level);
        open = open || own;
        if (!own) {
            scabbard::KatanaCapsules(sheaths.katanaPose, radius, level,
                                     &capsules[swordbody::kScabbardNear]);
        }
    }
    if (sheaths.tanto && nativesword::Rigid(sheaths.tantoPose)) {
        const bool own = isTanto && scabbard::MouthOpen(model, tipAt, sheaths.tantoPose,
                                                        sheaths.tantoLength + scabbard::kTantoMore,
                                                        scabbard::kTantoRadius);
        open = open || own;
        if (!own) {
            scabbard::TantoCapsule(sheaths.tantoPose, sheaths.tantoLength,
                                   &capsules[swordbody::kSheath]);
        }
    }
    if (sheaths.other) {
        capsules[swordbody::kOtherBlade] = sheaths.otherBlade;
    }
    if (open != openWas) {
        Log("swordbody: %s at its own %s's mouth, in line: %s", heldblade::KindName(blade.kind),
            isTanto ? "sheath" : "scabbard", open ? "it may go in" : "it stops there again");
        openWas = open;
    }
    // Never near the scabbard's path, so that the blade goes in at his hip; for the tanto,
    // its sheath's at his waist (straight, from its pommel to past its tip).
    constexpr int kSkipParts = 4;
    swordbody::Capsule skip[kSkipParts];
    int skipCount = 0;
    const bool tanto = blade.kind == heldblade::Kind::Tanto;
    const float* path = tanto ? sheath : scabbard;
    const float from = tanto ? blade.pommel : nativedrop::kScabbardBody.from;
    const float to = tanto ? blade.tip + 4.0f : nativedrop::kScabbardBody.to;
    if (path && nativesword::Rigid(path)) {
        float before[3] = {};
        for (int i = 0; i <= kSkipParts; ++i) {
            const float z = from + (to - from) * static_cast<float>(i) / kSkipParts;
            const float at[3] = {0.0f, tanto ? 0.0f : nativedraw::CurveY(z, radius, level), z};
            float place[3];
            nativedraw::ToModel(at, path, place);
            if (i > 0) {
                swordbody::Set(before, place, swordbody::kScabbardRoom, &skip[skipCount++]);
            }
            std::memcpy(before, place, sizeof(before));
        }
    }
    const swordbody::Correction fix =
        stopper.Update(model, shape, capsules, swordbody::kMostCapsules, skip, skipCount,
                       why == nullptr, dt, g_swordTurnLength.load(std::memory_order_relaxed));
    float pivot[3];
    bladetouch::ToWorld(shape.hand, model, pivot);
    if (!why || glide) {
        swordbody::MoveHand(fix, pivot, target->wrist, target->fingers, target->thumb);
    }
    {
        // Its first touch of a scabbard, a sheath or the other blade: a small Impact tick
        // (Haptics.h), and a line.
        constexpr uint32_t kThings = (1u << swordbody::kScabbardNear) |
                                     (1u << swordbody::kScabbardFar) |
                                     (1u << swordbody::kSheath) | (1u << swordbody::kOtherBlade);
        static uint32_t metWas = 0;
        const uint32_t met = stopper.met() & kThings;
        const uint32_t fresh = met & ~metWas;
        if (fresh) {
            xr::TickPulse(fresh & (1u << swordbody::kOtherBlade) ? 0.45f : 0.3f,
                          haptics::Category::Impact);
            Log("swordbody: %s met %s", heldblade::KindName(blade.kind),
                fresh & (1u << swordbody::kOtherBlade) ? "the other blade"
                : fresh & (1u << swordbody::kSheath)   ? "the tanto's sheath"
                                                       : "the katana's scabbard");
        }
        metWas = met;
    }
    QueryPerformanceCounter(&done);
    slowest = std::fmax(slowest, 1.0e6 * static_cast<double>(done.QuadPart - time.QuadPart) /
                                     static_cast<double>(frequency.QuadPart));
    ++images;
    touched += stopper.touching() ? 1 : 0;
    most = std::fmax(most, stopper.pushed());
    const uint64_t now = GetTickCount64();
    if (now - logTick >= 1000) {
        if (touched > 0 || stopper.through() != through || stopper.started() != started) {
            Log("swordbody: touching Jin in %u of %u images, up to %.1f cm from the player's "
                "sword, %d planes now; let through %u, began in him %u; %.0f us at most",
                touched, images, most, stopper.planes(), stopper.through() - through,
                stopper.started() - started, slowest);
        }
        through = stopper.through();
        started = stopper.started();
        images = touched = 0;
        most = 0.0f;
        slowest = 0.0;
        logTick = now;
    }
    return stopper.touching() ? touchbuzz::Strength(-stopper.pushed()) : 0.0f;
}

// The stronger of the two, without small steps.
void FeelTouch(int side, float self, float surface) {
    static std::mutex mutex;
    static touchbuzz::Hand hands[2];
    static LARGE_INTEGER last[2] = {};
    std::lock_guard lock(mutex);
    LARGE_INTEGER time{}, frequency{};
    QueryPerformanceCounter(&time);
    QueryPerformanceFrequency(&frequency);
    const float dt =
        static_cast<float>(static_cast<double>(time.QuadPart - last[side].QuadPart) /
                           static_cast<double>(frequency.QuadPart));
    last[side] = time;
    const float strength = hands[side].Update(std::fmax(self, surface), dt);
    const bool on = g_touchHaptics.load(std::memory_order_relaxed);
    xr::TouchBuzz(side, on ? strength : 0.0f);
    static float most[2] = {};
    static uint64_t logged = 0;
    most[side] = std::fmax(most[side], on ? strength : 0.0f);
    const uint64_t now = GetTickCount64();
    if (now - logged >= 1000) {
        if (most[0] > 0.0f || most[1] > 0.0f) {
            Log("touch: buzz up to %.2f (left) and %.2f (right)", most[0], most[1]);
        }
        most[0] = most[1] = 0.0f;
        logged = now;
    }
}

// The hand's push now (recoil.txt), in the world (cm). False if there is none.
bool RecoilShift(float out[3]) {
    std::lock_guard lock(g_recoilMutex);
    std::memcpy(out, g_recoilShift, sizeof(g_recoilShift));
    return g_recoilTick != 0 && GetTickCount64() - g_recoilTick <= 100;
}

void SetRecoilShift(const float* shift) {
    std::lock_guard lock(g_recoilMutex);
    for (int k = 0; k < 3; ++k) {
        g_recoilShift[k] = shift ? shift[k] : 0.0f;
    }
    g_recoilTick = shift ? GetTickCount64() : 0;
}

// Poses one arm. False if it could not be.
bool PoseOneArm(uintptr_t joints, uint32_t count, int side, float control,
                const nativespine::Torso& torso, nativearms::HandTarget target, float* error,
                float* lift) {
    // blade_wipe.txt: the game's wipe has some of this arm, the turn of the hand too (the
    // flick turns the blade). Only the arms: the legs and the walk stay the player's.
    const float wipe = g_wipeShare[side].load(std::memory_order_relaxed);
    float turn = g_turnShare.load(std::memory_order_relaxed);
    if (side == 0 && control > g_control.load(std::memory_order_relaxed)) {
        turn = std::fmax(turn, control);  // kept in a pair (LeftArmKeep): the hand's turn too
    }
    if (wipe > 0.0f) {
        control = bladewipe::ArmControl(control, wipe);
        turn = std::fmin(turn, control);
    }
    if (!BlendHandSafely(reinterpret_cast<const float*>(joints), count, side, control,
                         &target, turn)) {
        return false;
    }
    nativearms::ElbowGuide guide;
    nativespine::TorsoElbows(torso, side, &guide);
    guide.start = g_liftStart.load(std::memory_order_relaxed) * 0.0174532925f;
    guide.full = g_liftFull.load(std::memory_order_relaxed) * 0.0174532925f;
    guide.stretch = g_reachBuffer.load(std::memory_order_relaxed) ? nativearms::kReachBuffer
                                                                  : 0.0f;
    float wrist[3]{};
    if (!PoseArmSafely(reinterpret_cast<float*>(joints), count, side, target, guide, wrist,
                       lift)) {
        return false;
    }
    const float d[3] = {wrist[0] - target.wrist[0], wrist[1] - target.wrist[1],
                        wrist[2] - target.wrist[2]};
    *error = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    return true;
}

// The left arm, when it waits for the sword's last place (see PoseLateArm).
struct LateArm {
    bool waits = false;
    bool seen = false;  // the rest is only known then
    float control = 0.0f;
    float world[16] = {};  // Jin's root
    nativespine::Torso torso;
    nativearms::HandTarget real{};    // the player's
    nativearms::HandTarget target{};  // and where the drawn one starts from
    float recoil[3] = {};  // how far the right hand was pushed (recoil.txt), in Jin's space
    float rein = 0.0f;     // how far the hand is on the reins (ReinAnchor.h), 0 to 1
};

torsogadgets::Body BodyAnchors(const float* joints, const nativespine::Torso& torso,
                               const float* leftHand, bool leftTracked,
                               const float* elbow = nullptr);
void MeasureBowReach(const float root[16], const float wrists[2][3],
                     const float gripsAt[2][3], const bool valid[2],
                     const torsogadgets::Body& body, const float eye[3],
                     const nativedraw::SwordDraw::Output& draw);
void MeasureGadgets(const float* joints, const nativespine::Torso& torso,
                    const float grips[2][3], const bool valid[2], const float leftHand[16],
                    bool leftTracked, const float eye[3],
                    const nativedraw::SwordDraw::Output& draw, const float world[16],
                    const nativearms::HandTarget hands[2], const bool handsTracked[2],
                    const float* elbow, const float* neck);

// Where the controllers' grips are on the horse, for the reins (reins.txt, Reins.h): in the
// horse's frame (Jin's model space turned by his heading minus the horse's), from his root,
// with his hips (joint 3). `world` is his root, `joints` joints 0 to 10 as posed.
// The reins' ends of the horse Jin rode last, in the world (its palette: joints 10 and 11,
// ReinAnchor.h), while he is on foot. False when it is gone or not the known horse.
bool LastHorseReins(float out[2][3]) {
    const uintptr_t horse = g_lastHorse.load(std::memory_order_relaxed);
    uintptr_t vtable = 0, palette = 0;
    if (!horse || !ReadPointer(horse, &vtable) || vtable != g_mainImageBase + kHorseVtable ||
        !ReadPointer(horse + kPawnPalette, &palette) || !palette) {
        return false;
    }
    for (int side = 0; side < 2; ++side) {
        if (!ReadFloats(palette + (reinanchor::kEnds[side] + 1) * 0x40 + 0x30, out[side], 3) ||
            !std::isfinite(out[side][0]) || !std::isfinite(out[side][1]) ||
            !std::isfinite(out[side][2])) {
            return false;
        }
    }
    return true;
}

// The highlight on his horse's reins at the saddle while he is on foot (bout 134: "a highlight
// to show where to grab"): the bar between the rein ends, bright within the grab's reach and
// faint nearer than 1.5 m (ReinMount.h MountGlow). no_highlight.txt turns it off with the rest.
std::mutex g_mountGlowMutex;
glow::Line g_mountGlow;
uint64_t g_mountGlowTick = 0;

void LightMount(const float ends[2][3], float nearest) {
    static glow::Fade fade;
    static uint64_t last = 0;
    static float wanted = 0.0f;
    static float keep[2][3] = {};
    const uint64_t now = GetTickCount64();
    const float dt = last ? static_cast<float>(now - last) / 1000.0f : 0.0f;
    last = now;
    const float strength = g_highlight.load(std::memory_order_relaxed) && ends
                               ? reinmount::MountGlow(nearest, reinmount::Config().reach)
                               : 0.0f;
    if ((strength >= 1.0f) != (wanted >= 1.0f) && strength > 0.0f) {
        Log("highlight: his horse's reins at the saddle lit %s (the nearest hand %.0f cm)",
            strength >= 1.0f ? "BRIGHT: a grip there gets on" : "faint", nearest);
    }
    if (strength > 0.0f) {
        wanted = strength;
        std::memcpy(keep, ends, sizeof(keep));
    }
    glow::Line line;
    line.strength = fade.Update(strength > 0.0f, dt) * wanted;
    if (line.strength > 0.0f) {
        // Along the bar from the left end to the right one (the shader joins the points).
        for (int i = 0; i < glow::kPoints; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(glow::kPoints - 1);
            for (int k = 0; k < 3; ++k) {
                line.point[i][k] = keep[0][k] + (keep[1][k] - keep[0][k]) * t;
            }
        }
    }
    std::lock_guard lock(g_mountGlowMutex);
    g_mountGlow = line;
    g_mountGlowTick = now;
}

void MeasureReins(const float world[16], const float* joints, const float grips[2][3],
                  const bool valid[2]) {
    reins::Pose pose;
    const int ride = HeroRiding();
    pose.known = ride != -1;
    pose.riding = ride == 1;
    // On foot: how far each hand is from his horse's reins, to get on by them (ReinMount.h).
    float ends[2][3];
    const bool footEnds = ride == 0 && LastHorseReins(ends);
    if (!footEnds) {
        LightMount(nullptr, -1.0f);
    }
    if (footEnds) {
        for (int side = 0; side < 2; ++side) {
            if (valid[side]) {
                pose.foot[side] = reinmount::FootDistance(ends, world, grips[side]);
            }
        }
        static uint64_t lastFootLog = 0;
        const uint64_t now = GetTickCount64();
        const float nearest = pose.foot[0] < 0.0f   ? pose.foot[1]
                              : pose.foot[1] < 0.0f ? pose.foot[0]
                                                    : std::fmin(pose.foot[0], pose.foot[1]);
        if (nearest >= 0.0f && nearest <= 80.0f && now - lastFootLog >= 1000) {
            lastFootLog = now;
            Log("reins: on foot by his horse; LG %.0f cm and RG %.0f cm from its reins",
                pose.foot[0], pose.foot[1]);
        }
        LightMount(ends, nearest);
    }
    const uint64_t horseTick = g_horseHeadingTick.load(std::memory_order_acquire);
    const float jin = std::atan2(world[1], world[0]);
    const float horse = horseTick != 0 && GetTickCount64() - horseTick <= 200
                            ? g_horseHeading.load(std::memory_order_relaxed)
                            : jin;
    const float turn = std::isfinite(horse) && std::isfinite(jin)
                           ? cameramath::WrapRadians(jin - horse)
                           : 0.0f;
    reins::ToHorse(joints + 3 * 16 + 12, turn, pose.hips);
    if (ride == 1) {  // the reins as seen, from the drawn horse (bout 139)
        std::lock_guard lock(g_reinEndsMutex);
        if (g_reinBitsKnown && g_reinEndsTick != 0 && GetTickCount64() - g_reinEndsTick <= 200) {
            for (int side = 0; side < 2; ++side) {
                reins::ToHorse(g_reinEnds[side], turn, pose.reinEnd[side]);
                reins::ToHorse(g_reinBits[side], turn, pose.reinBit[side]);
            }
            pose.rein = true;
        }
    }
    for (int side = 0; side < 2; ++side) {
        pose.other[side] = g_swordReach[side].load(std::memory_order_relaxed);
        pose.valid[side] = valid[side];
        if (valid[side]) {
            reins::ToHorse(grips[side], turn, pose.hand[side]);
        }
    }
    xr::SetReinPose(pose);
}

// His hands on the reins (ReinAnchor.h): each one's grip on them, and how far the hand is
// there, 0 to 1.
struct ReinHands {
    nativearms::HandTarget grip[2]{};
    float weight[2] = {0.0f, 0.0f};
};

const char* HandName(int side) {
    return side == 0 ? "left" : "right";
}

// For each grip that holds the reins (reins.txt, xr::ReinHeld): where its hand holds them,
// from the reins' ends on the drawn horse (NoteReinEnds) and the game's own hands (`game`,
// before any edit), and how far it is there. `world` is his root, and `grips` are the
// controllers' grips in his model space.
ReinHands HoldReins(const float world[16], const nativesword::Before& game,
                    const float grips[2][3], const bool valid[2]) {
    static std::mutex mutex;
    static reinanchor::Hold holds[2];
    static reinanchor::Source used[2] = {reinanchor::Source::None, reinanchor::Source::None};
    static LARGE_INTEGER last{};
    static uint64_t logged[2] = {0, 0};
    static uint64_t measured = 0;
    std::lock_guard lock(mutex);
    LARGE_INTEGER time{}, frequency{};
    QueryPerformanceCounter(&time);
    QueryPerformanceFrequency(&frequency);
    const float dt = last.QuadPart != 0
                         ? static_cast<float>(static_cast<double>(time.QuadPart - last.QuadPart) /
                                              static_cast<double>(frequency.QuadPart))
                         : 0.0f;
    last = time;
    const uint64_t now = GetTickCount64();
    const bool riding = HeroRiding() == 1;
    const bool on = g_reinAnchors.load(std::memory_order_relaxed) && riding;
    // From the horse while it is read, or where they were in the recording.
    float ends[2][3]{};
    float seat[3] = {NAN, NAN, NAN};
    bool fromHorse = false;
    {
        std::lock_guard horse(g_reinEndsMutex);
        fromHorse = g_reinEndsTick != 0 && now - g_reinEndsTick <= 200;
        std::memcpy(ends, fromHorse ? g_reinEnds : reinanchor::kRecorded, sizeof(ends));
        if (fromHorse) {
            std::memcpy(seat, g_reinSeat, sizeof(seat));
        }
    }
    const char* where = fromHorse ? "on the horse" : "as recorded (the horse is not read)";
    // With the reins following his hand, the hand never lets go of them by going far (bout
    // 136: it let go and took them again every second, which looked janky).
    reinanchor::Travel loose;
    if (g_reinsFollow.load(std::memory_order_relaxed)) {
        loose = {500.0f, 500.0f, 500.0f, 500.0f, 500.0f};
    }
    ReinHands out;
    float gaps[2] = {-1.0f, -1.0f};
    for (int side = 0; side < 2; ++side) {
        const float unknown[3] = {NAN, NAN, NAN};
        reinanchor::Hold& hold = holds[side];
        const reinanchor::Event event =
            hold.Update(on && xr::ReinHeld(side), valid[side] ? grips[side] : unknown, dt,
                        loose);
        const float* own = game.valid ? game.hands[side] : nullptr;
        reinanchor::Source source = reinanchor::Source::None;
        if (hold.held() || hold.weight() > 0.0f) {
            source = reinanchor::OnRein(side, ends[side], own, &out.grip[side], &gaps[side],
                                        used[side]);
            out.weight[side] = source != reinanchor::Source::None ? hold.weight() : 0.0f;
        } else if (own && on) {
            nativearms::HandTarget hand{};
            reinanchor::OnRein(side, ends[side], own, &hand, &gaps[side]);  // for the log
        }
        used[side] = source;
        const float* end = ends[side];
        switch (event) {
            case reinanchor::Event::Took:
                Log("reins: the %s hand TAKES the rein (%s; the game's fist %.1f cm from the "
                    "rein's end, which is at %.0f %.0f %.0f from his root, %s)",
                    HandName(side), reinanchor::SourceName(source), gaps[side], end[0], end[1],
                    end[2], where);
                logged[side] = now;
                break;
            case reinanchor::Event::Away:
                Log("reins: the %s hand LETS GO of the rein: the controller is %.0f cm past what "
                    "the steering uses (the grip still holds the reins)",
                    HandName(side), hold.beyond());
                break;
            case reinanchor::Event::Back:
                Log("reins: the %s hand takes the rein AGAIN (the controller %.0f cm past the "
                    "steering's travel)",
                    HandName(side), hold.beyond());
                break;
            case reinanchor::Event::LetGo:
                Log("reins: the %s hand lets go of the rein (the grip let go%s)", HandName(side),
                    riding ? "" : ", or he is off the horse");
                break;
            case reinanchor::Event::None:
                if (hold.held() && now - logged[side] >= 1000) {
                    logged[side] = now;
                    Log("reins: the %s hand %s the rein (%s, %.0f%% there; the game's fist %.1f "
                        "cm from its end %s; the controller %.0f cm past the steering's travel)",
                        HandName(side), hold.on() ? "holds" : "is off",
                        reinanchor::SourceName(source), out.weight[side] * 100.0f, gaps[side],
                        where, hold.beyond());
                }
                break;
        }
    }
    // Every 2 s on the horse: the game's own hands against the reins' ends, to measure its
    // grip as the hilt's was (HiltAnchor.h), and his root against the horse's joint 8, which
    // he sat on in the recording.
    if (on && game.valid && now - measured >= 2000) {
        measured = now;
        float wrist[2][3]{}, fingers[2][3]{}, thumb[2][3]{};
        for (int side = 0; side < 2; ++side) {
            nativearms::HandTarget hand{};
            if (reinanchor::FromJoint(side, game.hands[side], &hand)) {
                for (int k = 0; k < 3; ++k) {
                    wrist[side][k] = hand.wrist[k] - ends[side][k];
                    fingers[side][k] = hand.fingers[k];
                    thumb[side][k] = hand.thumb[k];
                }
            }
        }
        const float seatGap = std::hypot(world[12] - seat[0], world[13] - seat[1],
                                         world[14] - seat[2]);
        Log("reins: riding; the ends %s at %.1f %.1f %.1f and %.1f %.1f %.1f from his root (%.1f "
            "cm from the horse's seat); the game's fists %.1f and %.1f cm from them, its wrists "
            "%.1f %.1f %.1f and %.1f %.1f %.1f from them, fingers %.2f %.2f %.2f and %.2f %.2f "
            "%.2f, thumbs %.2f %.2f %.2f and %.2f %.2f %.2f",
            where, ends[0][0], ends[0][1], ends[0][2], ends[1][0], ends[1][1], ends[1][2],
            fromHorse ? seatGap : -1.0f, gaps[0], gaps[1], wrist[0][0], wrist[0][1],
            wrist[0][2], wrist[1][0], wrist[1][1], wrist[1][2], fingers[0][0], fingers[0][1],
            fingers[0][2], fingers[1][0], fingers[1][1], fingers[1][2], thumb[0][0],
            thumb[0][1], thumb[0][2], thumb[1][0], thumb[1][1], thumb[1][2]);
    }
    return out;
}

// The rein probe on Jin's side (bout 139: the rein seen runs into his open palm, so its hand
// end follows his posed hand, not the horse's joints 10 and 11). Every 3 s in the saddle:
// before his arms are posed, the joints of his that are within 25 cm of the game's hands
// (not the hands' own fingers, 513 to 608); after, how far those are from his posed right hand
// (561), to tell which ones the posing carries.
std::mutex g_reinProbeMutex;
int g_reinProbe[32] = {};
int g_reinProbeCount = 0;
bool g_reinProbeArmed = false;

void ProbeReinJoints(uintptr_t joints, uint32_t count, bool after) {
    static uint64_t last = 0;
    static std::vector<float> m;
    std::lock_guard lock(g_reinProbeMutex);
    const uint64_t now = GetTickCount64();
    if (HeroRiding() != 1 || count < 609 || count > kHeroJoints) {
        g_reinProbeArmed = false;
        return;
    }
    if (!after && now - last < 3000) {
        return;
    }
    if (after && !g_reinProbeArmed) {
        return;
    }
    m.resize(static_cast<size_t>(count) * 16);
    if (!ReadFloats(joints, m.data(), count * 16)) {
        return;
    }
    const float* hand[2] = {m.data() + 513 * 16 + 12, m.data() + 561 * 16 + 12};
    char text[700] = {};
    int at = 0;
    if (!after) {
        last = now;
        g_reinProbeCount = 0;
        for (uint32_t j = 0; j < count && g_reinProbeCount < 32; ++j) {
            if (j >= 513 && j < 609) {
                continue;
            }
            const float* p = m.data() + j * 16 + 12;
            const float l = std::hypot(p[0] - hand[0][0], p[1] - hand[0][1], p[2] - hand[0][2]);
            const float r = std::hypot(p[0] - hand[1][0], p[1] - hand[1][1], p[2] - hand[1][2]);
            if (l <= 25.0f || r <= 25.0f) {
                g_reinProbe[g_reinProbeCount++] = static_cast<int>(j);
                if (at < 660) {
                    at += std::snprintf(text + at, sizeof(text) - at, " %u(L%.0f R%.0f)", j, l, r);
                }
            }
        }
        g_reinProbeArmed = true;
        Log("rein probe: his joints near the game's hands before posing (joint, cm to the left "
            "and right hand):%s",
            text);
        return;
    }
    g_reinProbeArmed = false;
    for (int i = 0; i < g_reinProbeCount && at < 660; ++i) {
        const float* p = m.data() + g_reinProbe[i] * 16 + 12;
        at += std::snprintf(text + at, sizeof(text) - at, " %d(R%.0f)", g_reinProbe[i],
                            std::hypot(p[0] - hand[1][0], p[1] - hand[1][1], p[2] - hand[1][2]));
    }
    Log("rein probe: the same joints after posing, cm to his posed right hand:%s", text);
}
// The rein bisect (rein_bisect.txt, 2026-12-04, bouts 139-140): which joints carry the rein
// that is seen, by eye. In the saddle it lifts one group of candidate joints 25 cm at a time,
// 4 s each with 2 s of nothing between, and logs which; the owner says when the rein jumps.
struct BisectGroup {
    bool horse;
    int first, last;
    const char* name;
};
constexpr BisectGroup kBisect[] = {
    // Round 3 (bout 142: 75-90 is "the centre line of the rein, the one we need", 59-74 "the
    // middle of the reins, both sides"; 46-47 were the horse's eye and eyelid).
    {true, 75, 75, "horse 75"},
    {true, 76, 76, "horse 76"},
    {true, 77, 77, "horse 77"},
    {true, 78, 78, "horse 78"},
    {true, 79, 79, "horse 79"},
    {true, 80, 80, "horse 80"},
    {true, 81, 81, "horse 81"},
    {true, 82, 82, "horse 82"},
    {true, 83, 83, "horse 83"},
    {true, 84, 84, "horse 84"},
    {true, 85, 85, "horse 85"},
    {true, 86, 86, "horse 86"},
    {true, 87, 87, "horse 87"},
    {true, 88, 88, "horse 88"},
    {true, 89, 89, "horse 89"},
    {true, 90, 90, "horse 90"},
    {true, 59, 62, "horse 59-62"},
    {true, 63, 66, "horse 63-66"},
    {true, 67, 70, "horse 67-70"},
    {true, 71, 74, "horse 71-74"},
};
std::atomic<bool> g_reinBisect{false};
bool WriteJoint(uintptr_t joints, uint32_t joint, const float matrix[16]);
void ReinBisect(uintptr_t joints, uint32_t count, bool horse) {
    if (!g_reinBisect.load(std::memory_order_relaxed) || HeroRiding() != 1) {
        return;
    }
    static const uint64_t start = GetTickCount64();
    const uint64_t t = (GetTickCount64() - start) / 1000;
    const size_t n = sizeof(kBisect) / sizeof(kBisect[0]);
    const size_t group = static_cast<size_t>(t / 6) % n;
    const bool lifted = t % 6 < 4;
    static std::atomic<int> logged{-1};
    const int key = lifted ? static_cast<int>(group) : -1;
    if (logged.exchange(key) != key) {
        if (lifted) {
            Log("rein bisect: LIFTED %s", kBisect[group].name);
        } else {
            Log("rein bisect: nothing lifted");
        }
    }
    const BisectGroup& g = kBisect[group];
    if (!lifted || g.horse != horse) {
        return;
    }
    for (int j = g.first; j <= g.last && j < static_cast<int>(count); ++j) {
        float m[16];
        if (ReadFloats(joints + static_cast<uintptr_t>(j) * 64, m, 16)) {
            m[14] += 25.0f;
            WriteJoint(joints, static_cast<uint32_t>(j), m);
        }
    }
}
// The rein attach probe (rein_attach_probe.txt, ReinAttachProbe.h): what holds the rein's hand
// end in his palm, and what the game changes when he gets off (the reins then rest on the neck).
// Every second, while riding or on foot by his last horse, it logs: the things Jin and the horse
// carry (each one's joint, parent and distance to his posed hands), the skeleton jobs near the
// horse that are neither the horse's nor his (and their joints nearest his posed hands), and,
// at each mount and dismount, the fields of the horse (and the blocks it points to) and of Jin
// that keep one value riding and another on foot. A "try" in the file writes one candidate, 4 s
// on and 4 s off.
std::atomic<bool> g_reinAttach{false};
std::mutex g_reinAttachMutex;
reinattach::Plan g_reinAttachPlan;  // under g_reinAttachMutex, as the rest
uint64_t g_reinAttachStart = 0;
float g_attachHands[2][3] = {};  // his posed hands (joints 513 and 561), world cm
float g_attachHorse[3] = {};     // the horse's root, world cm
uint64_t g_attachTick = 0;       // 0: none yet
struct AttachJob {
    uintptr_t job = 0;
    uint32_t count = 0;
    float apart = 0.0f;  // its root from the horse's root, cm
    int nearest[2] = {-1, -1};
    float nearestCm[2] = {0.0f, 0.0f};
    uint64_t tick = 0;
};
AttachJob g_attachJobs[16];
// A Field try's write, to put back.
uintptr_t g_attachWritten = 0;
uint8_t g_attachOriginal[4] = {};
uint8_t g_attachValue[4] = {};
size_t g_attachSize = 0;

bool WriteBytesSafe(uintptr_t address, const void* bytes, size_t size) {
    __try {
        std::memcpy(reinterpret_cast<void*>(address), bytes, size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool InMainImage(uintptr_t v) {
    return g_mainImageBase && v >= g_mainImageBase && v < g_mainImageBase + 0x4000000;
}

bool HeapLike(uint64_t v) {
    return v >= 0x10000 && v < 0x7FFFFFFFFFFFull && (v & 7) == 0 && !InMainImage(v);
}

// The validated pawns: his last horse and Jin.
uintptr_t AttachHorse() {
    const uintptr_t horse = g_lastHorse.load(std::memory_order_relaxed);
    uintptr_t vtable = 0;
    return horse && ReadPointer(horse, &vtable) && vtable == g_mainImageBase + kHorseVtable
               ? horse
               : 0;
}
uintptr_t AttachJin() {
    const uintptr_t pawn = g_heroPawn.load(std::memory_order_acquire);
    uintptr_t vtable = 0;
    return pawn && ReadPointer(pawn, &vtable) && vtable == g_mainImageBase + kHeroVtable ? pawn
                                                                                          : 0;
}

// The `index`th thing a pawn carries (its +0x9C8 holder, as LogCarried), with a vtable in the
// game's image; 0 if none.
uintptr_t AttachThing(uintptr_t pawn, int index, int32_t* count = nullptr) {
    constexpr uintptr_t kHolder = 0x9C8, kItems = 0x40, kItemCount = 0x48;
    uintptr_t holder = 0, items = 0, item = 0, vtable = 0;
    int32_t n = 0;
    if (!pawn || !ReadPointer(pawn + kHolder, &holder) || !HeapLike(holder) ||
        !ReadPointer(holder + kItems, &items) || !HeapLike(items) ||
        !ReadBytes(holder + kItemCount, &n, 4) || n <= 0 || n > 64) {
        return 0;
    }
    if (count) {
        *count = n;
    }
    if (index < 0 || index >= n || !ReadPointer(items + index * sizeof(uintptr_t), &item) ||
        !HeapLike(item) || !ReadPointer(item, &vtable) || !InMainImage(vtable)) {
        return 0;
    }
    return item;
}

// Where a Field plan writes, or 0.
uintptr_t AttachAddress(const reinattach::Plan& plan) {
    uintptr_t at = 0;
    switch (plan.base) {
        case reinattach::Base::Horse: at = AttachHorse(); break;
        case reinattach::Base::Jin: at = AttachJin(); break;
        case reinattach::Base::JinThing: at = AttachThing(AttachJin(), plan.thing); break;
        case reinattach::Base::HorseThing: at = AttachThing(AttachHorse(), plan.thing); break;
    }
    for (int i = 0; at && i + 1 < plan.steps; ++i) {
        uintptr_t next = 0;
        at = ReadPointer(at + plan.path[i], &next) && HeapLike(next) ? next : 0;
    }
    return at && plan.steps > 0 ? at + plan.path[plan.steps - 1] : 0;
}

// Puts back what a Field try wrote, if it is still what was written. Under the mutex.
void AttachPutBack(const char* why) {
    if (!g_attachWritten) {
        return;
    }
    uint8_t now[4] = {};
    const bool same = ReadBytes(g_attachWritten, now, g_attachSize) &&
                      std::memcmp(now, g_attachValue, g_attachSize) == 0;
    const bool back = same && WriteBytesSafe(g_attachWritten, g_attachOriginal, g_attachSize);
    uint32_t original = 0;
    std::memcpy(&original, g_attachOriginal, g_attachSize);
    Log("rein attach probe: OFF (%s): %llX back to 0x%X%s", why,
        static_cast<unsigned long long>(g_attachWritten), original,
        back ? "" : same ? " (NOT WRITTEN)" : " (the game changed it: left alone)");
    g_attachWritten = 0;
}

void PollReinAttachProbe() {
    std::string text;
    bool on = false;
    {
        std::ifstream file(g_dir + L"rein_attach_probe.txt");
        if (file) {
            on = true;
            text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
        }
    }
    std::lock_guard lock(g_reinAttachMutex);
    static std::string lastText;
    static bool wasOn = false;
    if (on == wasOn && text == lastText) {
        return;
    }
    wasOn = on;
    lastText = text;
    AttachPutBack("the file changed");
    reinattach::Plan plan;
    const bool understood = reinattach::Parse(text, &plan);
    g_reinAttachPlan = plan;
    g_reinAttachStart = GetTickCount64();
    g_reinAttach.store(on, std::memory_order_relaxed);
    if (!on) {
        Log("rein attach probe: off");
    } else {
        Log("rein attach probe: ON, %s%s", plan.what.c_str(),
            understood ? "" : " (the file was not understood: log only)");
    }
}

void ModelToWorld(const float world[16], const float p[3], float out[3]) {
    for (int i = 0; i < 3; ++i) {
        out[i] = p[0] * world[i] + p[1] * world[4 + i] + p[2] * world[8 + i] + world[12 + i];
    }
}

float Apart3(const float a[3], const float b[3]) {
    return std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]);
}

// Every skeleton job but Jin's and a known horse's (OnModelPoseDone).
void ReinAttachJob(uintptr_t job, uintptr_t joints) {
    if (!g_reinAttach.load(std::memory_order_relaxed)) {
        return;
    }
    uintptr_t countField = 0;
    float world[16]{};
    if (!ReadPointer(job + kJobCount, &countField) || !ReadFloats(job, world, 16)) {
        return;
    }
    const uint32_t count = static_cast<uint32_t>(countField);
    if (count < 1 || count > 512) {
        return;
    }
    const uint64_t now = GetTickCount64();
    std::lock_guard lock(g_reinAttachMutex);
    if (!g_attachTick || now - g_attachTick > 500) {
        return;
    }
    const float apart = Apart3(world + 12, g_attachHorse);
    if (!(apart < 400.0f)) {
        return;
    }
    static std::vector<float> m;
    m.resize(static_cast<size_t>(count) * 16);
    if (!ReadFloats(joints, m.data(), m.size())) {
        return;
    }
    AttachJob seen;
    seen.job = job;
    seen.count = count;
    seen.apart = apart;
    seen.tick = now;
    for (uint32_t j = 0; j < count; ++j) {
        float p[3];
        ModelToWorld(world, m.data() + j * 16 + 12, p);
        for (int side = 0; side < 2; ++side) {
            const float d = Apart3(p, g_attachHands[side]);
            if (seen.nearest[side] < 0 || d < seen.nearestCm[side]) {
                seen.nearest[side] = static_cast<int>(j);
                seen.nearestCm[side] = d;
            }
        }
    }
    AttachJob* slot = &g_attachJobs[0];
    for (AttachJob& known : g_attachJobs) {
        if (known.job == job) {
            slot = &known;
            break;
        }
        if (known.tick < slot->tick) {
            slot = &known;
        }
    }
    *slot = seen;
    const reinattach::Plan& plan = g_reinAttachPlan;
    if (plan.mode == reinattach::Mode::LiftJob && count == plan.jobJoints &&
        reinattach::TryOn(now - g_reinAttachStart)) {
        static uint64_t logged = 0;
        for (uint32_t j = 0; j < count; ++j) {
            float* p = m.data() + j * 16;
            p[14] += reinattach::kLiftCm;
            WriteJoint(joints, j, p);
        }
        if (now - logged >= reinattach::kCycleMs - 1000) {
            logged = now;
            Log("rein attach probe: TRY %s: job %llX, %.0f cm from the horse",
                plan.what.c_str(), static_cast<unsigned long long>(job), apart);
        }
    }
}

// The things a pawn carries, on one line: index, vtable, type, joint, parent, attached, and cm
// to his posed hands.
void LogAttachThings(uintptr_t pawn, const char* who, uintptr_t jin, uintptr_t horse) {
    int32_t count = 0;
    AttachThing(pawn, -1, &count);
    char text[1600] = {};
    int at = 0;
    for (int32_t i = 0; i < count && at < 1450; ++i) {
        const uintptr_t item = AttachThing(pawn, i);
        if (!item) {
            continue;
        }
        uintptr_t vtable = 0, data = 0, parent = 0;
        int32_t type = -1;
        uint32_t joint = 0;
        uint8_t attached = 0;
        float place[3] = {};
        ReadPointer(item, &vtable);
        if (ReadPointer(item + 0x28, &data) && HeapLike(data)) {
            ReadBytes(data + 0x330, &type, 4);
        }
        ReadBytes(item + 0xF0, &joint, 4);
        ReadPointer(item + 0x38, &parent);
        ReadBytes(item + 0xF4, &attached, 1);
        ReadFloats(item + 0x150 + 0x30, place, 3);
        at += std::snprintf(text + at, sizeof(text) - at,
                            " [%d vt+%llX type %d joint %u on %s%s L%.0f R%.0f]", i,
                            static_cast<unsigned long long>(vtable - g_mainImageBase), type,
                            joint,
                            parent == jin     ? "jin"
                            : parent == horse ? "horse"
                            : parent          ? "other"
                                              : "none",
                            attached ? "" : " loose", Apart3(place, g_attachHands[0]),
                            Apart3(place, g_attachHands[1]));
    }
    Log("rein attach probe: %s carries %d:%s", who, count, text);
}

// The fields that keep one value riding and another on foot, for one block.
struct AttachDiff {
    uintptr_t base = 0;
    reinattach::FieldDiff diff;
};

void LogAttachDiff(const char* who, uint32_t parent, const AttachDiff& d, uintptr_t jin,
                   int* budget) {
    const std::vector<reinattach::FieldDiff::Entry> entries = d.diff.Report();
    for (const auto& e : entries) {
        if (--*budget < 0) {
            return;
        }
        char where[48];
        if (parent != 0xFFFFFFFF) {
            std::snprintf(where, sizeof(where), "+0x%X>+0x%X", parent, e.offset);
        } else {
            std::snprintf(where, sizeof(where), "+0x%X", e.offset);
        }
        const bool rider = e.riding == jin || e.foot == jin;
        Log("rein attach probe: diff %s %s riding=%016llX on foot=%016llX%s%s", who, where,
            static_cast<unsigned long long>(e.riding), static_cast<unsigned long long>(e.foot),
            rider ? " (Jin's pawn)" : "",
            reinattach::TackLike(e.riding) || reinattach::TackLike(e.foot) ? " (tack-like)"
                                                                            : "");
    }
}

// Reads `size` bytes in 0x200-byte pieces; past the first piece that cannot be read, zeros
// (a block may end before `size`). False if not even the first piece can be read.
bool ReadPrefix(uintptr_t address, void* out, size_t size) {
    uint8_t* bytes = static_cast<uint8_t*>(out);
    for (size_t at = 0; at < size; at += 0x200) {
        const size_t piece = size - at < 0x200 ? size - at : 0x200;
        if (!ReadBytes(address + at, bytes + at, piece)) {
            std::memset(bytes + at, 0, size - at);
            return at > 0;
        }
    }
    return true;
}

// The 1 s part: diffs, things and jobs. Under the mutex.
void ReinAttachSecond(uintptr_t jin, uintptr_t horse, int riding, uint64_t now) {
    constexpr size_t kPawnBytes = 0x1800, kChildBytes = 0x400;
    constexpr int kChildren = 48;
    static uintptr_t diffHorse = 0;
    static AttachDiff horseDiff, jinDiff;
    static uint32_t childAt[kChildren];
    static AttachDiff children[kChildren];
    static int childCount = 0;
    static int lastRiding = -1;
    if (horse != diffHorse) {
        diffHorse = horse;
        horseDiff.diff.Resize(kPawnBytes / 8);
        jinDiff.diff.Resize(kPawnBytes / 8);
        childCount = 0;
        lastRiding = -1;
    }
    static std::vector<uint64_t> words(kPawnBytes / 8);
    const bool ride = riding == 1;
    if (ReadPrefix(horse, words.data(), kPawnBytes)) {
        horseDiff.diff.Sample(words.data(), words.size(), ride);
        if (childCount == 0) {
            for (size_t i = 1; i < words.size() && childCount < kChildren; ++i) {
                if (HeapLike(words[i]) && words[i] != jin && words[i] != horse) {
                    childAt[childCount] = static_cast<uint32_t>(i * 8);
                    children[childCount].base = 0;
                    ++childCount;
                }
            }
        }
        uint64_t child[kChildBytes / 8];
        for (int c = 0; c < childCount; ++c) {
            const uintptr_t base = words[childAt[c] / 8];
            if (base != children[c].base) {
                children[c].base = base;
                children[c].diff.Resize(kChildBytes / 8);
            }
            if (HeapLike(base) && ReadPrefix(base, child, kChildBytes)) {
                children[c].diff.Sample(child, kChildBytes / 8, ride);
            }
        }
    }
    if (jin && ReadPrefix(jin, words.data(), kPawnBytes)) {
        jinDiff.diff.Sample(words.data(), words.size(), ride);
    }
    if (lastRiding != riding) {
        if (lastRiding != -1 && horseDiff.diff.Ready()) {
            int budget = 160;
            Log("rein attach probe: %s; fields that kept one value riding and another on foot "
                "(horse %llX, Jin %llX):",
                ride ? "he got on" : "he got off", static_cast<unsigned long long>(horse),
                static_cast<unsigned long long>(jin));
            LogAttachDiff("horse", 0xFFFFFFFF, horseDiff, jin, &budget);
            for (int c = 0; c < childCount; ++c) {
                if (children[c].diff.Ready()) {
                    LogAttachDiff("horse", childAt[c], children[c], jin, &budget);
                }
            }
            int jinBudget = 60;
            LogAttachDiff("jin", 0xFFFFFFFF, jinDiff, jin, &jinBudget);
            if (budget < 0 || jinBudget < 0) {
                Log("rein attach probe: (more fields than the log takes)");
            }
        }
        lastRiding = riding;
    }
    static uint64_t thingsLog = 0;
    if (now - thingsLog >= 2000) {
        thingsLog = now;
        Log("rein attach probe: riding=%d, his posed hands L(%.0f %.0f %.0f) R(%.0f %.0f %.0f), "
            "the horse at (%.0f %.0f %.0f)",
            riding, g_attachHands[0][0], g_attachHands[0][1], g_attachHands[0][2],
            g_attachHands[1][0], g_attachHands[1][1], g_attachHands[1][2], g_attachHorse[0],
            g_attachHorse[1], g_attachHorse[2]);
        LogAttachThings(jin, "Jin", jin, horse);
        LogAttachThings(horse, "the horse", jin, horse);
        char text[1200] = {};
        int at = 0;
        int n = 0;
        for (const AttachJob& j : g_attachJobs) {
            if (j.job && now - j.tick <= 1000 && at < 1100) {
                ++n;
                at += std::snprintf(text + at, sizeof(text) - at,
                                    " [%llX %u joints %.0f cm: L j%d %.1f cm, R j%d %.1f cm]",
                                    static_cast<unsigned long long>(j.job), j.count, j.apart,
                                    j.nearest[0], j.nearestCm[0], j.nearest[1], j.nearestCm[1]);
            }
        }
        Log("rein attach probe: %d other skeleton jobs within 4 m of the horse:%s", n, text);
    }
}

// Jin's pose, after his arms are posed (PoseJinArms).
void ReinAttachJin(uintptr_t job, uintptr_t joints, uint32_t count) {
    if (!g_reinAttach.load(std::memory_order_relaxed)) {
        if (g_attachWritten) {
            std::lock_guard lock(g_reinAttachMutex);
            AttachPutBack("the probe is off");
        }
        return;
    }
    if (count != kHeroJoints) {
        return;
    }
    const uintptr_t jin = AttachJin();
    const uintptr_t horse = AttachHorse();
    const int riding = HeroRiding();
    float world[16]{}, hand[2][16]{}, horseAt[3]{};
    if (!jin || !horse || riding < 0 || !ReadFloats(job, world, 16) ||
        !ReadFloats(joints + 513 * 64, hand[0], 16) ||
        !ReadFloats(joints + 561 * 64, hand[1], 16) ||
        !ReadFloats(horse + kPawnPosition, horseAt, 3)) {
        return;
    }
    const uint64_t now = GetTickCount64();
    std::lock_guard lock(g_reinAttachMutex);
    for (int side = 0; side < 2; ++side) {
        ModelToWorld(world, hand[side] + 12, g_attachHands[side]);
    }
    std::memcpy(g_attachHorse, horseAt, sizeof(horseAt));
    g_attachTick = now;
    // Only while riding, or on foot within 5 m of the horse.
    if (riding != 1 && !(Apart3(world + 12, horseAt) < 500.0f)) {
        AttachPutBack("away from the horse");
        return;
    }
    const reinattach::Plan& plan = g_reinAttachPlan;
    const bool on = reinattach::TryOn(now - g_reinAttachStart);
    static bool wasOn = false;
    if (plan.mode == reinattach::Mode::LiftJin && on) {
        for (int i = 0; i < plan.jointCount; ++i) {
            float m[16];
            const uint32_t j = static_cast<uint32_t>(plan.joints[i]);
            if (ReadFloats(joints + j * 64, m, 16)) {
                m[14] += reinattach::kLiftCm;
                WriteJoint(joints, j, m);
            }
        }
    }
    if (plan.mode == reinattach::Mode::Field) {
        if (on) {
            const uintptr_t at = AttachAddress(plan);
            if (at != g_attachWritten) {
                AttachPutBack("its place moved");
            }
            uint8_t value[4];
            const size_t size = reinattach::Encode(plan, value);
            if (at && !g_attachWritten && ReadBytes(at, g_attachOriginal, size)) {
                g_attachWritten = at;
                g_attachSize = size;
                std::memcpy(g_attachValue, value, size);
                uint32_t original = 0;
                std::memcpy(&original, g_attachOriginal, size);
                Log("rein attach probe: TRY %s: at %llX, it was 0x%X", plan.what.c_str(),
                    static_cast<unsigned long long>(at), original);
            } else if (!at && !wasOn) {
                Log("rein attach probe: TRY %s: its place cannot be read", plan.what.c_str());
            }
            if (g_attachWritten) {
                WriteBytesSafe(g_attachWritten, g_attachValue, g_attachSize);
            }
        } else {
            AttachPutBack("4 s off");
        }
    }
    if (plan.mode == reinattach::Mode::LiftJin && on != wasOn) {
        Log("rein attach probe: %s %s", on ? "TRY" : "OFF:", plan.what.c_str());
    }
    wasOn = on;
    static uint64_t second = 0;
    if (now - second >= 1000) {
        second = now;
        ReinAttachSecond(jin, horse, riding, now);
    }
}

// Returns what the sword does, and joint 592 in `scabbard`. Nothing if it stops early.
// `before` is his own pose, before any edit (for his hands on the reins).
// ---------------------------------------------------------------------------------------
// The tanto (tanto.txt, Tanto.h, docs/TANTO.md): taken by hand like the katana, its hits, and
// the start of the game's assassination (realhit::SetTanto).

constexpr uintptr_t kCarriedThingVtable = 0x1208CB0;  // Jin's carried things (RE-NOTES.md)

// One of Jin's carried things, as the list at [Jin + 0x9C8] + 0x40 has it. Every read is
// guarded (ReadBytes), so a thing that went away reads as not placed.
struct CarriedThing {
    uintptr_t item = 0;
    uintptr_t vtable = 0;   // from the image's base
    int32_t type = -1;
    uint32_t joint = 0;
    bool placed = false;
    float world[16] = {};   // its +0x150, in the world
    bool boxed = false;
    float box[8] = {};      // [+0x28] + 0x290: low x y z 1, high x y z 1 (its own frame)
};

int ListThings(CarriedThing* out, int most) {
    constexpr uintptr_t kHolder = 0x9C8, kItems = 0x40, kItemCount = 0x48;
    const uintptr_t pawn = g_heroPawn.load(std::memory_order_acquire);
    uintptr_t vtable = 0, holder = 0, items = 0;
    int32_t count = 0;
    if (!pawn || !ReadPointer(pawn, &vtable) || vtable != g_mainImageBase + kHeroVtable ||
        !ReadPointer(pawn + kHolder, &holder) || !holder ||
        !ReadPointer(holder + kItems, &items) || !ReadBytes(holder + kItemCount, &count, 4) ||
        count <= 0 || count > 64) {
        return 0;
    }
    int n = 0;
    for (int32_t i = 0; i < count && n < most; ++i) {
        CarriedThing t;
        uintptr_t data = 0, own = 0;
        if (!ReadPointer(items + i * sizeof(uintptr_t), &t.item) || !t.item ||
            !ReadPointer(t.item, &own)) {
            continue;
        }
        t.vtable = own - g_mainImageBase;
        if (ReadPointer(t.item + 0x28, &data) && data) {
            ReadBytes(data + 0x330, &t.type, 4);
            t.boxed = ReadFloats(data + 0x290, t.box, 8) && std::isfinite(t.box[2]) &&
                      std::isfinite(t.box[6]) && t.box[2] < t.box[6];
        }
        ReadBytes(t.item + 0xF0, &t.joint, 4);
        // Only a carried thing (its vtable) is placed: anything else is logged, never moved.
        t.placed = t.vtable == kCarriedThingVtable && ReadFloats(t.item + 0x150, t.world, 16) &&
                   nativesword::Rigid(t.world);
        out[n++] = t;
    }
    return n;
}

// The katana's thing is on 637 for the thumb's koiguchi (RaiseKatana), not the game's draw.
std::atomic<bool> g_katanaRaised{false};

// L3 with the left grip on the scabbard pushes the hilt up a few cm (NativeDraw.h kThumb, the
// koiguchi) with no draw of the game's (bout 208). The model raised it, but nothing showed (the
// owner, 2026-12-06: "katana still not kicking up"): PlaceSword puts the raised sword on 637,
// and a STORED katana hangs on 592 with its scabbard (its thing's +0xF0, RE-NOTES.md "Sword:
// joint 592 when stored, 637 when drawn"). Before bout 208 every L3 had the game draw, which
// moved it onto 637 itself. So while it is raised in the scabbard (stored, or asked to draw
// before the game has), its thing goes on 637, as the tanto's does for its own draw (tanto.txt
// `attach`), and back on its own joint once it is all the way in. Never with the bow out (637 is
// its arrow then) or the tanto out of its sheath (which may hang on 637). The game's own draw
// puts it on 637 by itself, and then it is the game's.
void RaiseKatana(const nativedraw::SwordDraw::Output& draw, bool bowOut) {
    constexpr int32_t kKatanaType = 7;  // docs/TORSO-GADGETS.md "What Jin carries"
    constexpr float kRaised = 0.05f;    // cm out: below this it is all the way in
    static uintptr_t item = 0;          // the katana's thing while the mod has it on 637
    static uint32_t own = 0;            // and the joint it came from (592)
    static uint32_t rewrites = 0;
    static uint64_t rewriteLog = 0;
    const bool raised =
        (draw.state == nativedraw::State::Stored || draw.state == nativedraw::State::Drawing) &&
        draw.travel > kRaised;
    if (!raised && !item) {  // the usual case: nothing to read
        g_katanaRaised.store(false, std::memory_order_relaxed);
        return;
    }
    const int drawn = g_swordDraw.load(std::memory_order_relaxed) ? SwordDrawn() : -1;
    const bool tantoOut = g_tantoOut.load(std::memory_order_relaxed) ||
                          g_tantoOutLeft.load(std::memory_order_relaxed);
    const bool want = drawn == 0 && raised && !bowOut && !tantoOut;
    if (!want && !item) {
        g_katanaRaised.store(false, std::memory_order_relaxed);
        return;
    }
    if (item && drawn == 1) {  // the game drew it: on 637 by its own hand now
        Log("draw: the game drew the raised katana: its thing is the game's on 637");
        item = 0;
        g_katanaRaised.store(false, std::memory_order_relaxed);
        return;
    }
    CarriedThing things[32];
    const int n = ListThings(things, 32);
    const CarriedThing* katana = nullptr;
    for (int i = 0; i < n; ++i) {
        const CarriedThing& t = things[i];
        if (t.vtable != kCarriedThingVtable) {
            continue;
        }
        if (item ? t.item == item
                 : t.type == kKatanaType && t.joint == nativedraw::kScabbard &&
                       // The blade's box reaches further toward the handle than the
                       // scabbard's (-23.7 cm against -15.4, RE-NOTES.md).
                       (!katana || (t.boxed && katana->boxed && t.box[2] < katana->box[2]))) {
            katana = &t;
            if (item) {
                break;
            }
        }
    }
    if (!katana) {  // gone (a load): nothing to put back
        if (item) {
            Log("draw: the raised katana's thing is no longer his: left alone");
        }
        item = 0;
        g_katanaRaised.store(false, std::memory_order_relaxed);
        return;
    }
    const uint32_t target = nativesword::kProps[0];
    if (!want) {
        WriteBytesSafe(item + 0xF0, &own, 4);
        Log("draw: the hilt is back in: the katana's thing is on its own joint %u again (%s%s)",
            own, bowOut ? "the bow is out" : tantoOut ? "the tanto is out" : "all the way in",
            drawn < 0 ? ", the game's sword not read" : "");
        item = 0;
        g_katanaRaised.store(false, std::memory_order_relaxed);
        return;
    }
    if (!item) {
        item = katana->item;
        own = katana->joint;
        rewrites = 0;
        Log("draw: the raised hilt is shown: the katana's thing goes on joint %u while it is up "
            "(from its own %u, with the scabbard; %.1f cm out)",
            target, own, draw.travel);
    } else if (katana->joint != target) {
        ++rewrites;
    }
    if (katana->joint != target) {
        WriteBytesSafe(item + 0xF0, &target, 4);
    }
    g_katanaRaised.store(true, std::memory_order_relaxed);
    const uint64_t tick = GetTickCount64();
    if (rewrites && tick - rewriteLog >= 1000) {
        rewriteLog = tick;
        Log("draw: the game put the raised katana back on joint %u: written again %u times",
            katana->joint, rewrites);
        rewrites = 0;
    }
}

// What DriveTanto decided for this image, for PoseTanto after the arms are posed.
struct TantoPose {
    uint64_t tick = 0;
    tanto::State state = tanto::State::Stored;
    float travel = 0.0f;
    float turn = 0.0f;
    uint32_t joint = 0;     // the joint it is moved by
    bool attach = false;    // tanto.txt `attach`: the thing is on that joint, as it is
    bool safe = false;      // that joint may be moved
    float sheath[16] = {};  // where it rests (its thing's place), Jin's model space
    float offset[16] = {};  // its thing = offset * its own joint
    float length = tanto::kTipEnd;
    float handle = tanto::kHandleEnd * 0.5f;
    float grip = tanto::kGripDefault;
    float weight = tanto::kWeightDefault;  // tanto.txt `weight`, of the katana's
    // dual_wield.txt (DualWield.h): the hand that holds it (1 the right, 0 the left) and which
    // way (its own reverse grip, or forward).
    int side = 1;
    dualwield::Grip way = dualwield::Grip::Reverse;
    bool crouched = false;
    bool nearMouth = false;
    uintptr_t item = 0;     // its thing, to see where the game shows it
    float anchor = 0.0f;    // how much the drawn right hand is kept on its handle
    // Dropped (NativeDrop.h): where it lies, Jin's model space; and while it turns into the
    // hand from there (picked up), the place it came from.
    float fallen[16] = {};
    bool fromGround = false;
    // Its sheath in the left hand (Scabbard.h SheathHold): its own joint (594) moved so that
    // the sheath is at `sheath`, written by PoseTanto while it is not where it rests.
    bool sheathMoved = false;
    bool sheathHeld = false;
    uint32_t sheathJoint = tanto::kJoint;
    float sheathJointPose[16] = {};
};
std::mutex g_tantoPoseMutex;
TantoPose g_tantoPose;
float g_tantoHeld[16] = {};  // the tanto as it was shown in the hand last (g_tantoPoseMutex)
bool g_tantoHeldKnown = false;

// The tanto as HeldBlade.h has it, from what DriveTanto decided for this image.
heldblade::Spec TantoSpec(const TantoPose& p) {
    return heldblade::InHand(heldblade::Tanto(p.handle, p.length, p.grip, p.weight), p.side, p.way);
}

// The player's hand of `side` as a joint (DualWield.h HandJoint), from PoseJinArms this image
// or the last; false when it is not known.
bool PlayerHandJoint(int side, float out[16]) {
    std::lock_guard lock(g_handsMutex);
    if (side < 0 || side > 1 || !g_handJointKnown[side] || GetTickCount64() - g_handJointTick > 100) {
        return false;
    }
    std::memcpy(out, g_handJoint[side], sizeof(g_handJoint[side]));
    return true;
}

// The grip a hand takes a blade in (DualWield.h ChooseGrip), the classic rule (the owner,
// 2026-12-06: "the way you grabbed it is the way it comes out"): by how the player's hand of
// `side` lies along the blade, whose frame (its +Z from its handle to its tip, Jin's model
// space) is `blade`; `slide` along the katana's hilt for the grip frame. Across the handle, or
// not known, or `blade` null (a force pull from afar: the hand never met the handle), that
// hand's own grip (HeldBlade.h OwnGrip: the katana forward in the right hand and reverse in
// the left, the tanto reverse). Only ever asked at a take: never while it is held. `how`:
// "drawn", "caught" and so on, for the log.
dualwield::Grip GripAtTake(heldblade::Kind kind, int side, const float* blade, float slide,
                           const char* how) {
    const dualwield::Config c = DualConfig();
    const bool on = c.on && c.gripChoice;
    const dualwield::Grip own = c.on ? heldblade::OwnGrip(kind, side) : heldblade::OwnGrip(kind);
    float hand[16], frame[16];
    const bool known = on && blade && PlayerHandJoint(side, hand) &&
                       dualwield::GripFrame(side, hand, slide, frame);
    float dot = NAN;
    const dualwield::Grip way = on ? dualwield::ChooseGrip(known ? frame + 8 : nullptr,
                                                           blade ? blade + 8 : nullptr, own,
                                                           c.gripAxis, &dot)
                                   : own;
    char why[96];
    if (!on) {
        std::snprintf(why, sizeof(why), "%s, its own grip", !c.on ? "dual_wield.txt off" : "nogripchoice");
    } else if (!blade) {
        std::snprintf(why, sizeof(why), "from afar, the %s hand's own grip", dualwield::SideName(side));
    } else if (!std::isfinite(dot)) {
        std::snprintf(why, sizeof(why), "the hand not known, the %s hand's own grip",
                      dualwield::SideName(side));
    } else if (std::fabs(dot) < c.gripAxis) {
        std::snprintf(why, sizeof(why), "across the handle, %.2f: the %s hand's own grip", dot,
                      dualwield::SideName(side));
    } else {
        std::snprintf(why, sizeof(why), "the thumb toward its %s, %.2f",
                      way == dualwield::Grip::Forward ? "guard" : "pommel", dot);
    }
    Log("grip: %s TAKEN by the %s hand: %s (%s; %s)", heldblade::KindName(kind),
        dualwield::SideName(side), way == dualwield::Grip::Reverse ? "reverse" : "forward", why,
        how);
    return way;
}

bool BowOnHand();  // the bow is out, on joint 639 (the game's): below

// The katana's and the tanto's reach for the right grip, and the tanto's draw (Tanto.h). After
// DriveDraw, in the same image: `wrists` the player's (model space), `root` Jin's.
void DriveTanto(uintptr_t joints, uint32_t count, const float root[16], const float wrists[2][3],
                const bool tracked[2], const nativedraw::SwordDraw::Output& draw,
                const float leftHand[16]) {
    using tanto::Event;
    using tanto::Pick;
    using tanto::State;
    constexpr float kIdentity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    static std::mutex mutex;
    static tanto::Draw blade;
    static Pick lastPick = Pick::None;
    static bool gripWas = false;
    static float offset[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    static bool offsetKnown = false;
    static float rootWas[16] = {};
    static LARGE_INTEGER lastTime{};
    static uintptr_t attachedItem = 0;
    static uint32_t attachedFrom = 0;
    static tanto::AttachLatch latch;  // its joint while out, chosen as it leaves its sheath
    static bool sharedSaid = false;
    static int sayWhy = -1;
    static int storedImages = 0;       // images since it came back to its sheath
    static bool takenCrouched = false;  // a crouched draw stays one until it is put away
    // Its fall, as the katana's (NativeDrop.h, groundray item 2), and where it was picked up.
    static nativedrop::Fallen fallen;
    static nativedrop::HandSpeed speed;
    static weaponphysics::HandSpin spin;  // weapon_physics.txt: its spin in the hand
    static uint32_t drops = 0;
    static float pickFrom[16] = {};
    static uint32_t giveBacks = g_giveBacks.load(std::memory_order_relaxed);
    // The force pull (Tanto.h ChoosePull, the owner 2026-12-06: "Tanto needs force pull"): what
    // each hand's grip takes from the ground, decided in the last image (as the picks are), and
    // that image's measures for the log.
    static tanto::Loose pullClaim[2] = {tanto::Loose::None, tanto::Loose::None};
    static tanto::LooseThing pullThings[2][tanto::kLooseKinds];
    // Its sheath on the ground (Scabbard.h SheathHold; groundray item 3), the hand that holds
    // it's speed for the throw, and its glide back to a hand (in the world).
    static nativedrop::Fallen sheathFallen;
    static nativedrop::HandSpeed sheathSpeed;
    static weaponphysics::HandSpin sheathSpin;  // weapon_physics.txt: its spin in the hand
    static nativedrop::ForcePull sheathPull;
    static uint32_t sheathDrops = 0;
    static bool rightSheathPick = false;  // the last image: a right grip takes it from the belt
    static float rightToSheathWas = -1.0f;  // and how far the right wrist was from its middle
    static float sheathWas[16] = {};      // where it was shown last, if not on the belt
    static bool sheathWasMoved = false;
    // Its sheath in the left hand (Scabbard.h): the hold, its joint on the hips while it rests
    // (so that a moved joint is never read back as where it rests), and the left grip's pick.
    static scabbard::SheathHold sheathHold;
    static bool sheathMovedWas = false;
    static float jointInHips[16] = {};
    static bool jointInHipsKnown = false;
    static scabbard::LeftPick lastLeft = scabbard::LeftPick::None;
    static bool leftGripWas = false;
    std::lock_guard lock(mutex);
    LARGE_INTEGER time{}, frequency{};
    QueryPerformanceCounter(&time);
    QueryPerformanceFrequency(&frequency);
    const float dt = static_cast<float>(static_cast<double>(time.QuadPart - lastTime.QuadPart) /
                                        static_cast<double>(frequency.QuadPart));
    lastTime = time;
    tanto::Config cfg;
    {
        std::lock_guard config(g_tantoMutex);
        cfg = g_tantoConfig;
    }
    const bool grip = xr::GripHeld(1) && xr::GadgetHeld(1) == torsogadgets::Item::None &&
                      !realhit::JinIsDead();
    const bool pressed = grip && !gripWas;
    gripWas = grip;
    const bool leftGrip = xr::GripHeld(0) && xr::GadgetHeld(0) == torsogadgets::Item::None &&
                          !realhit::JinIsDead();
    static bool leftWas = false;
    const bool leftPressed = leftGrip && !leftWas;
    leftWas = leftGrip;
    const bool pressedBy[2] = {leftPressed, pressed};

    CarriedThing things[32];
    const int n = cfg.on ? ListThings(things, 32) : 0;
    const CarriedThing* thing = nullptr;
    for (int i = 0; i < n && !thing; ++i) {
        thing = things[i].type == tanto::kType && things[i].placed ? &things[i] : nullptr;
    }
    // Its own joint (594, with its sheath): while it is put on another one (`attach`), the
    // one it came from. Its sheath stays there, and so does where it is put back.
    const uint32_t own = !thing ? 0 : attachedItem == thing->item ? attachedFrom : thing->joint;
    float objModel[16]{}, jointModel[16]{};
    bool known = thing && own < count &&
                 nativesword::Carry(thing->world, root, kIdentity, objModel) &&
                 ReadFloats(joints + own * 0x40, jointModel, 16) &&
                 nativesword::Rigid(jointModel);
    {
        // While its sheath is held or on its way back, its joint is the mod's: where it rests
        // comes from the hips, as learnt while it rested.
        float hips[16]{};
        const bool hipsKnown = ReadFloats(joints + nativelegs::kHips * 0x40, hips, 16) &&
                               nativesword::Rigid(hips);
        if (known && hipsKnown && sheathMovedWas && jointInHipsKnown) {
            nativedraw::Compose(jointInHips, hips, jointModel);
        } else if (known && hipsKnown && !sheathMovedWas) {
            jointInHipsKnown = nativesword::Carry(jointModel, hips, kIdentity, jointInHips);
        } else if (sheathMovedWas && !(hipsKnown && jointInHipsKnown)) {
            known = false;
        }
    }
    // Its own joint may be moved only if nothing else hangs on it (bout 152: type 42, its
    // sheath, does), and it is none of the joints the mod already moves for the katana, the
    // scabbard, the bow and the hands.
    int32_t sharedWith = -1;
    for (int i = 0; known && i < n; ++i) {
        if (&things[i] != thing && things[i].joint == own) {
            sharedWith = things[i].type;
        }
    }
    const bool reserved = own == nativedraw::kScabbard || own == nativesword::kProps[0] ||
                          own == nativesword::kProps[1] || own == nativesword::kHands[0] ||
                          own == nativesword::kHands[1] || own == 5;  // 5: the bow's, on his back
    // Learnt while it rests and Jin stands still: the thing's place is read one image late.
    const bool still = std::hypot(root[12] - rootWas[12], root[13] - rootWas[13],
                                  root[14] - rootWas[14]) < 0.5f &&
                       root[0] * rootWas[0] + root[1] * rootWas[1] + root[2] * rootWas[2] > 0.99995f;
    std::memcpy(rootWas, root, sizeof(rootWas));
    // Not just after it was shown out of its sheath: its place is read one image late.
    storedImages = blade.state() == State::Stored ? (storedImages < 1000 ? storedImages + 1 : 1000) : 0;
    if (known && still && storedImages > 10 && !attachedItem && !sheathMovedWas) {
        float local[16];
        if (nativesword::Carry(objModel, jointModel, kIdentity, local)) {
            if (!offsetKnown || !nativedraw::Blend(offset, local, 0.2f, offset)) {
                std::memcpy(offset, local, sizeof(offset));
            }
            offsetKnown = true;
        }
    }
    float sheath[16]{};
    if (known) {
        if (offsetKnown) {
            nativedraw::Compose(offset, jointModel, sheath);
        } else {
            std::memcpy(sheath, objModel, sizeof(sheath));
        }
    }
    const float length = tanto::TipOf(thing && thing->boxed ? thing->box[6] : NAN);
    const float handle = tanto::HandleMiddle(thing && thing->boxed ? thing->box[2] : NAN);

    // dual_wield.txt (DualWield.h, docs/DUAL-WIELD.md): the tanto in the left hand. A left
    // grip at its handle (within `reach`, nearer its handle than its sheath's middle, the left
    // hand free) draws it, as the right one's does; and either hand's grip within `pass` of the
    // handle of the tanto in the other hand takes it over. The press is claimed one image
    // ahead, as the right hand's pick is (g_tantoClaim, g_tantoClaimLeft).
    const dualwield::Config dual = DualConfig();
    int side = g_tantoSide.load(std::memory_order_relaxed);
    bool leftTake = false;
    // The toss (DualWield.h Catches; the owner, 2026-12-06: "and vice versa with the tanto"):
    // which hand let it go last (-1 none since), when, whether toward the other hand, and the
    // hand that caught it in the air this image (-1 none).
    static int tossFrom = -1;
    static uint64_t tossAt = 0;
    static bool tossed = false;
    int caughtBy = -1;
    bool rightPassNear = false;  // the right grip is near the handle of the tanto in the left
    {
        static bool leftPick = false;          // the last image: a left grip takes it from its sheath
        static bool passNear[2] = {};          // the last image: that hand's grip takes it over
        if (blade.state() == State::Stored || blade.state() == State::Dropped) {
            side = 1;  // put away or lying where it fell: the right hand's again
        }
        // Pulled from the ground by the left hand: it lands there (the right press, if both
        // pull at once, keeps it the right's).
        if (blade.state() == State::Dropped && leftPressed && !pressed &&
            pullClaim[0] == tanto::Loose::Tanto) {
            side = 0;
        }
        const bool katanaInLeft = g_katanaSide.load(std::memory_order_relaxed) == 0 &&
                                  draw.state == nativedraw::State::Held;
        const bool katanaInRight = g_katanaSide.load(std::memory_order_relaxed) == 1 &&
                                   (draw.state == nativedraw::State::Held || draw.hold[1]);
        const bool leftFree = tracked[0] && !draw.hold[0] && !katanaInLeft &&
                              !g_sheathHeld.load(std::memory_order_relaxed) &&
                              xr::GadgetHeld(0) == torsogadgets::Item::None && !BowOnHand() &&
                              !xr::BowGripHeld() && !g_leftOnHilt.load(std::memory_order_relaxed) &&
                              HeroRiding() == 0;
        // Nor with the tanto's sheath in the right hand (feat/tanto-pull-sheath): it neither
        // catches a toss nor takes a pass then.
        const bool rightFree = tracked[1] && !katanaInRight &&
                               xr::GadgetHeld(1) == torsogadgets::Item::None &&
                               !g_sheathHeldRight.load(std::memory_order_relaxed);
        leftTake = leftPressed && leftPick && blade.state() == State::Stored;
        float toHandle = -1.0f, toMiddle = -1.0f;
        if (known && tracked[0]) {
            const float h[3] = {0.0f, 0.0f, handle}, m[3] = {0.0f, 0.0f, 0.5f * length};
            float hAt[3], mAt[3];
            // Its sheath as it was shown last: in the right hand, or on the ground, the tanto
            // is drawn from there (2026-12-06).
            const float* from = sheathWasMoved ? sheathWas : sheath;
            nativedraw::ToModel(h, from, hAt);
            nativedraw::ToModel(m, from, mAt);
            toHandle = std::hypot(wrists[0][0] - hAt[0], wrists[0][1] - hAt[1], wrists[0][2] - hAt[2]);
            toMiddle = std::hypot(wrists[0][0] - mAt[0], wrists[0][1] - mAt[1], wrists[0][2] - mAt[2]);
        }
        // grab_system.txt (phase 3): when the core hovers its handle, not by the wrist's reach.
        const bool leftNear = GrabSelects() ? GrabHover(0) == grabsys::kTanto
                                            : toHandle >= 0.0f && toHandle <= cfg.reach &&
                                                  toHandle < toMiddle;
        leftPick = dual.on && dual.left && cfg.on && known && leftFree &&
                   blade.state() == State::Stored && leftNear;
        if (leftTake) {
            side = 0;
            Log("tanto: TAKEN by the left hand (the wrist %.0f cm from its handle, %.0f from its "
                "sheath's middle)", toHandle, toMiddle);
        }
        // The toss: in the air, a free hand whose grip is down catches it when its handle comes
        // within `catch` of that wrist; the other hand is asked first. Its grip is then decided
        // as it is picked up (GripAtTake, below).
        const uint64_t tick = GetTickCount64();
        const bool flying = blade.state() == State::Dropped && fallen.active() && !fallen.resting();
        if (dual.on && dual.toss && flying && tossFrom >= 0 && !realhit::JinIsDead()) {
            const float age = static_cast<float>(tick - tossAt) / 1000.0f;
            const nativedrop::Part part =
                heldblade::Handle(heldblade::Tanto(handle, length, cfg.grip, cfg.weight));
            for (int k = 0; k < 2 && caughtBy < 0; ++k) {
                const int s = k == 0 ? 1 - tossFrom : tossFrom;
                if (s == 0 && !dual.left) {
                    continue;
                }
                float at[3];
                nativedraw::ToModel(wrists[s], root, at);
                const float d = fallen.Distance(at, part);
                if (dualwield::Catches(true, age, dual.catchTime, s == 0 ? leftGrip : grip,
                                       s == 0 ? leftFree : rightFree, d, dual.catchReach)) {
                    caughtBy = s;
                    side = s;
                }
            }
        }
        if (tossFrom >= 0 && caughtBy < 0 &&
            (!fallen.active() || fallen.resting() ||
             static_cast<float>(tick - tossAt) / 1000.0f > dual.catchTime)) {
            if (tossed && fallen.active()) {
                Log("toss: the tanto from the %s to the %s hand: missed (%s): it falls on",
                    dualwield::SideName(tossFrom), dualwield::SideName(1 - tossFrom),
                    fallen.resting() ? "it landed" : "too late to catch");
            }
            tossFrom = -1;
            tossed = false;
        }
        // The pass: the other hand's grip near the handle of the tanto all the way in a hand.
        bool nearNow[2] = {};
        if (dual.on && dual.left && blade.state() == State::Held) {
            float shownTanto[16]{};
            bool shownKnown = false;
            {
                std::lock_guard pose(g_tantoPoseMutex);
                shownKnown = g_tantoHeldKnown;
                std::memcpy(shownTanto, g_tantoHeld, sizeof(shownTanto));
            }
            const int other = 1 - side;
            const bool otherFree = other == 0 ? leftFree : rightFree;
            if (shownKnown && otherFree) {
                const float on[3] = {0.0f, 0.0f, tanto::HandOn(handle, cfg.grip)};
                float at[3];
                nativedraw::ToModel(on, shownTanto, at);
                const float d = std::hypot(wrists[other][0] - at[0], wrists[other][1] - at[1],
                                           wrists[other][2] - at[2]);
                nearNow[other] = d <= dual.pass;
                const bool otherPressed = other == 0 ? leftPressed : pressed;
                if (dualwield::PassTo(otherPressed && passNear[other], d, dual.pass, otherFree)) {
                    Log("dual: the tanto PASSED to the %s hand (its grip %.0f cm from the handle; "
                        "the %s lets go)",
                        dualwield::SideName(other), d, dualwield::SideName(side));
                    char how[48];
                    std::snprintf(how, sizeof(how), "passed from the %s hand", dualwield::SideName(side));
                    g_tantoWay.store(static_cast<int>(GripAtTake(heldblade::Kind::Tanto, other,
                                                                 shownTanto, 0.0f, how)),
                                     std::memory_order_relaxed);
                    side = other;
                }
            }
        }
        passNear[0] = nearNow[0];
        passNear[1] = nearNow[1];
        g_tantoClaimLeft.store(leftPick || nearNow[0], std::memory_order_relaxed);
        rightPassNear = nearNow[1];  // the right press is the pass (g_tantoClaim, below)
        g_tantoSide.store(side, std::memory_order_relaxed);
    }

    // Its sheath (Scabbard.h SheathHold). Bout 169: the left grip took it off the belt, tethered,
    // and let go it went back. The owner, 2026-12-06: "tanto scabbard should also be grippable
    // and droppable". Now, as the katana's scabbard: either hand takes it (the left as before,
    // by ChooseLeft; the right when its grip is nearer the sheath's middle than the tanto's
    // handle, rightSheathPick), let go further than `sheathdrop` (35 cm) from its place on the
    // belt it FALLS (groundray item 3, the three rays and the landing of NativeDrop.h), nearer
    // it goes back on the body; on the ground either grip takes it again, pulled to the hand
    // (Tanto.h ChoosePull, its own glide). With the tanto in it, the tanto goes with it. Only
    // while the tanto is moved by another joint (`attach`, 637 by default), so that 594 carries
    // only the sheath, or the sheath with the tanto in it.
    float sheathHome[16]{};
    std::memcpy(sheathHome, sheath, sizeof(sheathHome));
    scabbard::SheathHold::Output held;
    const bool bowUp = BowOnHand() || xr::BowGripHeld();
    const bool movable = known && cfg.attach != 0 && own == tanto::kJoint;
    const bool tantoInRight = blade.state() != State::Stored && blade.state() != State::Dropped &&
                              side == 1;
    const bool gaveNow = g_giveBacks.load(std::memory_order_relaxed) != giveBacks;
    const float katanaPullSpeed = g_pullSpeed.load(std::memory_order_relaxed);
    float leftToSheath = -1.0f;
    {
        // Its fall, as the tanto's (above): the rays, an answer about one image later.
        {
            nativedrop::GroundAsk ask;
            nativedrop::GroundAnswer answer;
            const bool rested = sheathFallen.resting();
            if (groundray::Take(3, sheathDrops, &ask, &answer) &&
                g_groundRays.load(std::memory_order_relaxed)) {
                sheathFallen.Answer(ask, answer);
            }
            const bool want = g_groundRays.load(std::memory_order_relaxed) && sheathFallen.Ask(&ask);
            groundray::Post(3, sheathDrops, want ? &ask : nullptr);
            sheathFallen.Update(dt > 0.0f && dt <= 0.5f ? dt : 0.0f);
            LogPhysics(sheathFallen, "tanto sheath", rested);
            if (sheathFallen.resting() && !rested) {
                Log("tanto sheath: LANDED %s, sloping %.1f deg, surface %d (%s)",
                    sheathFallen.answered() ? "on the ground (rays)" : "at foot height (no rays)",
                    std::atan(sheathFallen.line().rise) * 57.29578f, sheathFallen.surface(),
                    nativedrop::SurfaceName(sheathFallen.surface()));
            }
        }
        const bool gripBy[2] = {xr::GripHeld(0) && !realhit::JinIsDead(),
                                xr::GripHeld(1) && !realhit::JinIsDead()};
        const bool leftPressedAny = gripBy[0] && !leftGripWas;
        leftGripWas = gripBy[0];
        static bool rightGripWas = false;
        const bool rightPressedAny = gripBy[1] && !rightGripWas;
        rightGripWas = gripBy[1];
        scabbard::LeftReach left;
        left.scabbard = draw.hold[0] ? 0.0f : draw.reach[0];
        left.scabbardFree = !draw.scabbardDropped && draw.reach[0] >= 0.0f;
        if (movable && tracked[0]) {
            const float middle[3] = {0.0f, 0.0f, 0.5f * length};
            float at[3];
            nativedraw::ToModel(middle, sheath, at);
            left.sheath = std::hypot(wrists[0][0] - at[0], wrists[0][1] - at[1],
                                     wrists[0][2] - at[2]);
        }
        left.sheathFree = movable && tracked[0] && !draw.hold[0] && !bowUp &&
                          xr::GadgetHeld(0) == torsogadgets::Item::None &&
                          !g_leftOnHilt.load(std::memory_order_relaxed) && HeroRiding() == 0 &&
                          !sheathHold.held() && !sheathHold.onGround();
        leftToSheath = left.sheathFree ? left.sheath : -1.0f;
        {
            std::lock_guard palm(g_grabMutex);
            const uint64_t tick = GetTickCount64();
            left.hand.palmKnown = tracked[0] && g_palmTick[0] != 0 && tick - g_palmTick[0] <= 100;
            std::memcpy(left.hand.palm, g_palm[0], sizeof(left.hand.palm));
            left.weights = g_grabWeights;
            left.gadget = xr::GadgetHeld(0) == torsogadgets::Item::None ? g_gadgetNear[0] : -1.0f;
            left.gadgetReach = g_gadgetReach[0];
            left.gadgetFree = left.gadget >= 0.0f;
        }
        scabbard::LeftPick pick = scabbard::ChooseLeft(left);
        if (GrabSelects()) {
            // grab_system.txt (phase 3): what the core hovers for the left hand.
            const int hover = GrabHover(0);
            pick = hover == grabsys::kScabbard ? scabbard::LeftPick::Scabbard
                   : hover == grabsys::kSheath ? scabbard::LeftPick::Sheath
                   : hover == grabsys::kBow    ? scabbard::LeftPick::Bow
                   : hover >= grabsys::kGourd  ? scabbard::LeftPick::Gadget
                                               : scabbard::LeftPick::None;
        }
        static scabbard::LeftPick saidPick = scabbard::LeftPick::None;
        if (pick != saidPick && (pick == scabbard::LeftPick::Sheath ||
                                 saidPick == scabbard::LeftPick::Sheath)) {
            Log("sheath: the left grip would take %s (the sheath %.0f cm, the scabbard %.0f, a "
                "gadget %.0f)", scabbard::LeftName(pick), left.sheath, left.scabbard, left.gadget);
        }
        saidPick = pick;
        // Which hand the hold is given: the one that holds it, else the one that takes it from
        // the belt (the last image's pick) or from the ground (the last image's pull).
        int sheathSide = sheathHold.held() ? sheathHold.side() : 0;
        bool take = false, pickUp = false;
        if (!sheathHold.held()) {
            const bool leftTakes = leftPressedAny && lastLeft == scabbard::LeftPick::Sheath &&
                                   !xr::GadgetHasGrip(0) && !leftTake &&
                                   !g_tantoClaimLeft.load(std::memory_order_relaxed) && side != 0;
            const bool rightTakes = rightPressedAny && rightSheathPick && !xr::GadgetHasGrip(1) &&
                                    !tantoInRight;
            if (sheathHold.onGround()) {
                if (leftPressed && pullClaim[0] == tanto::Loose::Sheath) {
                    sheathSide = 0;
                    pickUp = true;
                } else if (pressed && pullClaim[1] == tanto::Loose::Sheath) {
                    sheathSide = 1;
                    pickUp = true;
                }
            } else if (leftTakes) {
                sheathSide = 0;
                take = true;
            } else if (rightTakes) {
                sheathSide = 1;
                take = true;
            }
        }
        float handPose[16]{};
        bool handOk = false;
        if (sheathSide == 0) {
            std::memcpy(handPose, leftHand, sizeof(handPose));
            handOk = tracked[0] && nativesword::Rigid(leftHand);
        } else {
            handOk = tracked[1] && PlayerHandJoint(1, handPose) && nativesword::Rigid(handPose);
        }
        // The throw: the speed of the hand that holds it, up to the image it lets go.
        float handAt[3]{};
        nativedraw::ToModel(wrists[sheathHold.side()], root, handAt);
        sheathSpeed.Add(handAt, sheathHold.held() && tracked[sheathHold.side()] ? dt : 0.0f);
        scabbard::SheathHold::Input hold;
        hold.dt = dt;
        hold.side = sheathSide;
        hold.grip = gripBy[sheathSide];
        hold.take = take;
        hold.pickUp = pickUp;
        hold.handValid = handOk;
        std::memcpy(hold.hand, handPose, sizeof(hold.hand));
        hold.homeValid = movable;
        std::memcpy(hold.home, sheath, sizeof(hold.home));
        hold.away = HeroRiding() != 0 || HeroInFinisher() || realhit::Finishing() ||
                    realhit::JinIsDead() || bowUp;
        hold.dropFrom = cfg.sheathDrop;
        hold.lyingKnown = sheathFallen.active() &&
                          nativesword::Carry(sheathFallen.place(), root, kIdentity, hold.lying);
        // Back on the belt from the ground: a load, fast travel or Jin alive again (as the
        // katana's), and riding (the tanto may have to go back into it).
        hold.back = gaveNow || HeroRiding() != 0;
        const bool withTanto = blade.state() == State::Stored;
        held = sheathHold.Update(hold);
        const char* hand = dualwield::SideName(held.side);
        if (!held.dropped) {  // its turn in the hand, up to the image it lets go
            float world[16];
            const bool inHand = held.held && held.moved;
            if (inHand) {
                nativedraw::Compose(held.pose, root, world);
            }
            sheathSpin.Add(inHand ? world : nullptr, dt);
        }
        if (held.dropped) {
            float world[16];
            nativedraw::Compose(held.pose, root, world);
            const float* v = sheathSpeed.velocity();
            const bool ok = sheathFallen.Drop(world, v, sheathSpin.spin(), root[14],
                                              scabbard::SheathBody(length), WeaponPhysicsConfig());
            sheathDrops += ok ? 1 : 0;
            sheathPull = {};
            Log("tanto sheath: DROPPED %s by the %s hand at %.0f cm/s, %.0f cm from the belt, %.0f "
                "cm above his feet, %s", ok ? "(it falls)" : "(could not fall: back on the body)",
                hand, std::hypot(v[0], v[1], v[2]), held.off, world[14] - root[14],
                withTanto ? "with the tanto in it" : "empty");
            if (ok) {
                LogPhysicsStart(sheathFallen, "tanto sheath", world[14] - root[14]);
                AskFirst(3, sheathDrops, sheathFallen);
            }
            if (!ok) {
                hold.back = true;
                hold.dropFrom = cfg.sheathDrop;
                held = sheathHold.Update(hold);
            }
        } else if (held.pickedUp) {
            const tanto::LooseThing& t = pullThings[held.side][static_cast<int>(tanto::Loose::Sheath)];
            const bool realistic = g_realisticGrab.load(std::memory_order_relaxed);
            {
                const float speed = realistic ? nativedrop::kRealisticSpeed
                                              : std::fmin(1000.0f, katanaPullSpeed * cfg.pullSpeed);
                sheathPull.Start(sheathFallen.place(), t.distance, speed);
            }
            Log("tanto sheath: force pull: PICKED UP by the %s hand, %.0f cm away, its fingers "
                "%.0f deg off it, in %.2f s%s", hand, t.distance,
                t.aim >= -1.0f ? std::acos(std::fmin(1.0f, t.aim)) * 57.29578f : -1.0f,
                tanto::PullSeconds(t.distance, katanaPullSpeed, cfg.pullSpeed),
                t.distance <= tanto::kPullNear ? " (within reach)" : "");
            xr::TickPulse(0.5f);
            sheathFallen.Clear();
        } else if (held.taken) {
            Log("tanto sheath: TAKEN in the %s hand (%.0f cm from its middle), %s", hand,
                held.side == 0 ? left.sheath : rightToSheathWas,
                withTanto ? "with the tanto in it" : "empty");
            xr::TickPulse(0.4f);
        } else if (held.released) {
            if (hold.back) {
                Log("tanto sheath: %s: back on the body (from %.0f cm away)",
                    gaveNow ? "given back (a load, fast travel, or Jin alive again)" : "riding",
                    held.off);
                sheathFallen.Clear();
            } else {
                Log("tanto sheath: let go by the %s hand %.0f cm from the belt (within %.0f%s): back "
                    "on the body", hand, held.off, cfg.sheathDrop,
                    hold.away ? ", or riding, a game move, the bow, death" : "");
            }
        }
        if (!held.held || !held.moved) {
            sheathPull = {};
        }
        lastLeft = pick;
        g_sheathClaim.store(pick == scabbard::LeftPick::Sheath, std::memory_order_relaxed);
        g_sheathHeld.store(held.held && held.side == 0, std::memory_order_relaxed);
        g_sheathHeldRight.store(held.held && held.side == 1, std::memory_order_relaxed);
        if (held.moved) {
            std::memcpy(sheath, held.pose, sizeof(sheath));
            // On its way from the ground to the hand: from where it lay (ForcePull, in the world).
            float target[16], glide[16], model[16];
            nativedraw::Compose(held.pose, root, target);
            if (sheathPull.active() && sheathPull.Update(dt > 0.0f && dt <= 0.5f ? dt : 0.0f,
                                                         target, glide) &&
                nativesword::Carry(glide, root, kIdentity, model)) {
                std::memcpy(sheath, model, sizeof(sheath));
            }
        }
        sheathMovedWas = held.moved;
        sheathWasMoved = held.moved;
        std::memcpy(sheathWas, sheath, sizeof(sheathWas));
    }

    // Which blade the right grip takes (the owner: the katana, unless crouched).
    tanto::Reach reach;
    reach.katana = draw.reach[1];
    reach.katanaLimit = nativedraw::kReach[1];
    reach.katanaFree = nativedraw::HiltFree(draw);
    float handleAt[3]{};
    const float handlePlace[3] = {0.0f, 0.0f, handle};
    if (known && tracked[1]) {
        nativedraw::ToModel(handlePlace, sheath, handleAt);
        reach.tanto = std::hypot(wrists[1][0] - handleAt[0], wrists[1][1] - handleAt[1],
                                 wrists[1][2] - handleAt[2]);
    }
    reach.tantoLimit = cfg.reach;
    reach.tantoFree = known && tracked[1] && blade.state() == State::Stored &&
                      tanto::TantoMayBeTaken(draw.state == nativedraw::State::Held &&
                                                 g_katanaSide.load(std::memory_order_relaxed) == 1,
                                             draw.hold[1] && g_katanaSide.load(std::memory_order_relaxed) == 1) &&
                      xr::GadgetHeld(1) == torsogadgets::Item::None && !xr::LeftTriggerHeld() &&
                      !(held.held && held.side == 1);  // the right hand holds its sheath
    reach.crouched = tanto::Crouched(g_crouchDrop.load(std::memory_order_relaxed), cfg.crouch,
                                     HeroRiding() != 0);
    {
        std::lock_guard palm(g_grabMutex);
        const uint64_t tick = GetTickCount64();
        reach.palmKnown = tracked[1] && g_palmTick[1] != 0 && tick - g_palmTick[1] <= 100;
        std::memcpy(reach.palm, g_palm[1], sizeof(reach.palm));
        reach.weights = g_grabWeights;
        reach.gadget = xr::GadgetHeld(1) == torsogadgets::Item::None ? g_gadgetNear[1] : -1.0f;
        reach.gadgetReach = g_gadgetReach[1];
    }
    grab::Result scores;
    Pick pick = tanto::Choose(reach, &scores);
    if (GrabSelects()) {
        // grab_system.txt (phase 3): what the core hovers for the right hand.
        const int hover = GrabHover(1);
        pick = hover == grabsys::kKatana  ? Pick::Katana
               : hover == grabsys::kTanto ? (reach.tantoFree ? Pick::Tanto : Pick::None)
               : hover >= grabsys::kGourd ? Pick::Gadget
                                          : Pick::None;
    }
    g_rightPick.store(static_cast<int>(pick), std::memory_order_relaxed);
    g_rightPickTick.store(reach.palmKnown && reach.weights.palm > 0.0f ? GetTickCount64() : 0,
                          std::memory_order_relaxed);
    {
        // An ambiguous grab (two within the margin), when the pair or the winner changes.
        static int saidBest = -1, saidSecond = -1;
        const int best = scores.ambiguous ? scores.best : -1;
        const int second = scores.ambiguous ? scores.second : -1;
        if (best != saidBest || second != saidSecond) {
            saidBest = best;
            saidSecond = second;
            if (best >= 0) {
                Log("grab: right hand AMBIGUOUS: %s %.2f, %s %.2f (the palm's up %.2f; the hilt "
                    "%.0f cm, the tanto %.0f, a gadget %.0f; %s): %s",
                    tanto::PickName(tanto::FromId(best)), scores.score,
                    tanto::PickName(tanto::FromId(second)), scores.secondScore, reach.palm[2],
                    reach.katana, reach.tanto, reach.gadget,
                    reach.crouched ? "crouched" : "standing", tanto::PickName(pick));
            }
        }
    }

    tanto::Draw::Input in;
    in.dt = dt;
    in.known = known;
    in.grip = side == 0 ? leftGrip : grip;  // the hand that holds it (dual_wield.txt)
    // DriveDraw took this press's claim from the last image's pick (g_tantoClaim): so does this.
    in.take = (side == 1 && pressed && lastPick == Pick::Tanto && !rightSheathPick) || leftTake;
    in.handValid = known && tracked[side] && nativedraw::ToLocal(wrists[side], sheath, in.hand);
    in.length = length;
    {
        std::lock_guard pose(g_tantoPoseMutex);
        if (known && g_tantoHeldKnown) {
            const float tip[3] = {0.0f, 0.0f, length};
            float tipModel[3];
            nativedraw::ToModel(tip, g_tantoHeld, tipModel);
            in.bladeKnown = nativedraw::ToLocal(tipModel, sheath, in.tip);
            for (int axis = 0; axis < 3; ++axis) {
                in.along[axis] = g_tantoHeld[8] * sheath[axis * 4] +
                                 g_tantoHeld[9] * sheath[axis * 4 + 1] +
                                 g_tantoHeld[10] * sheath[axis * 4 + 2];
            }
        }
    }
    in.gameMove = HeroInFinisher() || realhit::Finishing();
    // Riding, or the bow out (637 is its arrow, 639 the bow): back in its sheath. Dead: it
    // falls from his hand, as the katana does.
    const bool bow = BowOnHand();
    // The katana's thing on 637: by its own +0xF0 (1 also in NativeDraw.h's Sheathed, drawn in
    // the game but shown in the scabbard: bouts 163 and 164), or out of its scabbard.
    // Or raised by the thumb in the scabbard (RaiseKatana).
    const bool katanaOnJoint = tanto::KatanaOnItsJoint(
        g_swordDraw.load(std::memory_order_relaxed) ? SwordDrawn() : -1,
        (draw.state != nativedraw::State::Stored && draw.state != nativedraw::State::Sheathed &&
         draw.state != nativedraw::State::Unknown) ||
            g_katanaRaised.load(std::memory_order_relaxed));
    // Never on one joint with the katana: back to its sheath rather than change joints.
    const bool shared = tanto::SharesWithKatana(blade.state(), latch.joint(), katanaOnJoint);
    if (shared && !sharedSaid) {
        Log("tanto: the katana came onto its joint %u while it was %s: back to its sheath",
            latch.joint(), tanto::StateName(blade.state()));
    }
    sharedSaid = shared;
    in.away = HeroRiding() != 0 || bow || shared;
    in.dead = realhit::JinIsDead();
    in.drop = cfg.drop;
    // Its fall: the hand's speed as it lets go, the rays (the camera update casts them, an
    // answer comes about one image later) and where it lies.
    float handWorld[3]{};
    nativedraw::ToModel(wrists[side], root, handWorld);
    speed.Add(handWorld, tracked[side] ? dt : 0.0f);
    {
        float model[16], world[16];
        bool held = false;
        {
            std::lock_guard pose(g_tantoPoseMutex);
            held = g_tantoHeldKnown && blade.state() == State::Held;
            std::memcpy(model, g_tantoHeld, sizeof(model));
        }
        if (held) {
            nativedraw::Compose(model, root, world);
        }
        spin.Add(held ? world : nullptr, dt);
    }
    {
        nativedrop::GroundAsk ask;
        nativedrop::GroundAnswer answer;
        const bool rested = fallen.resting();
        if (groundray::Take(2, drops, &ask, &answer) &&
            g_groundRays.load(std::memory_order_relaxed)) {
            fallen.Answer(ask, answer);
        }
        const bool want = g_groundRays.load(std::memory_order_relaxed) && fallen.Ask(&ask);
        groundray::Post(2, drops, want ? &ask : nullptr);
        fallen.Update(dt > 0.0f && dt <= 0.5f ? dt : 0.0f);
        LogPhysics(fallen, "tanto", rested);
        if (fallen.resting() && !rested) {
            if (fallen.stuck()) {
                Log("tanto: STUCK %.1f cm in the ground, surface %d (%s)", fallen.depth(),
                    fallen.surface(), nativedrop::SurfaceName(fallen.surface()));
            } else {
                Log("tanto: LANDED %s, surface %d (%s)",
                    fallen.answered() ? "on the ground (rays)" : "at foot height (no rays)",
                    fallen.surface(), nativedrop::SurfaceName(fallen.surface()));
            }
        }
    }
    const heldblade::Spec spec = heldblade::Tanto(handle, length, cfg.grip, cfg.weight);
    const bool realistic = g_realisticGrab.load(std::memory_order_relaxed);
    // From the ground (Tanto.h ChoosePull): the hand whose grip the last image gave it, within
    // 45 cm as always, or pulled from up to 2 m by a hand that points at it (the owner,
    // 2026-12-06: "Tanto needs force pull"; bout 163 took the 2 m pull out for a re-grip at the
    // belt, which the aim and the body's reach now keep out). Or caught in the air by a free
    // gripping hand (the toss, DualWield.h Catches; `side` is the catching hand then): its grip
    // is down already, and it is within the catch's reach.
    const tanto::LooseThing& pulled = pullThings[side][static_cast<int>(tanto::Loose::Tanto)];
    const float lying = caughtBy >= 0 && fallen.active()
                            ? fallen.Distance(handWorld, heldblade::Handle(spec))
                            : pulled.distance;
    in.pickUp = (blade.state() == State::Dropped && pressedBy[side] &&
                 pullClaim[side] == tanto::Loose::Tanto) ||
                caughtBy >= 0;
    in.pickTime = realistic || caughtBy >= 0
                      ? lying / nativedrop::kRealisticSpeed
                      : tanto::PullSeconds(lying, g_pullSpeed.load(std::memory_order_relaxed),
                                           cfg.pullSpeed);
    const uint32_t gave = g_giveBacks.load(std::memory_order_relaxed);
    in.giveBack = gave != giveBacks || shared;
    in.sheathHeld = held.held;  // wider to go in (Tanto.h kAlignHeld), but armed first
    in.sheathTaken = held.taken;
    giveBacks = gave;
    const State before = blade.state();
    const tanto::Draw::Output out = blade.Update(in);
    if (out.event == Event::Dropped) {
        // From where it was shown in the hand last, at the hand's speed.
        float model[16], place[16];
        bool shownKnown = false;
        {
            std::lock_guard pose(g_tantoPoseMutex);
            shownKnown = g_tantoHeldKnown;
            std::memcpy(model, g_tantoHeld, sizeof(model));
        }
        nativedraw::Compose(model, root, place);
        const float* v = speed.velocity();
        const bool ok = shownKnown && fallen.Drop(place, v, spin.spin(), root[14],
                                                  heldblade::DropBody(
                                                      spec, g_bladeStick.load(std::memory_order_relaxed)),
                                                  WeaponPhysicsConfig());
        drops += ok ? 1 : 0;
        Log("tanto: DROPPED %s at %.0f cm/s, %.0f cm above his feet%s", ok ? "(it falls)" : "(could not fall)",
            std::hypot(v[0], v[1], v[2]), place[14] - root[14],
            in.dead ? ", on Jin's death" : "");
        if (ok) {
            LogPhysicsStart(fallen, "tanto", place[14] - root[14]);
            AskFirst(2, drops, fallen);
        }
        // The toss (dual_wield.txt): which hand let it go, and whether toward the other one.
        tossFrom = ok && !in.dead ? side : -1;
        tossAt = GetTickCount64();
        tossed = false;
        if (tossFrom >= 0) {
            const nativedrop::Part part = heldblade::Handle(spec);
            const float middle[3] = {0.0f, 0.0f, 0.5f * (part.from + part.to)};
            float handleAt[3], otherAt[3];
            nativedraw::ToModel(middle, place, handleAt);
            const int other = 1 - tossFrom;
            nativedraw::ToModel(wrists[other], root, otherAt);
            tossed = dual.on && dual.toss && tracked[other] &&
                     dualwield::IsToss(v, handleAt, otherAt, xr::GripHeld(other), dual.catchReach);
            if (tossed) {
                Log("toss: the tanto from the %s hand toward the %s at %.0f cm/s",
                    dualwield::SideName(tossFrom), dualwield::SideName(other),
                    std::hypot(v[0], v[1], v[2]));
            }
        }
        if (!ok) {
            blade = tanto::Draw();  // nothing to show where it fell: back in its sheath
        }
    } else if (out.event == Event::PickedUp) {
        std::memcpy(pickFrom, fallen.place(), sizeof(pickFrom));
        // The grip is how the hand meets its handle, as it lay (DualWield.h ChooseGrip; the
        // owner, 2026-12-06: "the way you grabbed it is the way it comes out"): caught, or taken
        // within reach. Pulled from afar the hand never met it: that hand's own grip.
        float lay[16];
        const bool close = caughtBy >= 0 || lying <= nativedrop::kReach;
        const bool layKnown = close && nativesword::Carry(fallen.place(), root, kIdentity, lay);
        g_tantoWay.store(static_cast<int>(GripAtTake(heldblade::Kind::Tanto, side,
                                                     layKnown ? lay : nullptr, 0.0f,
                                                     caughtBy >= 0 ? "caught in the air"
                                                     : close       ? "picked up"
                                                                   : "force pulled from afar")),
                         std::memory_order_relaxed);
        if (caughtBy >= 0) {
            Log("toss: the tanto from the %s to the %s hand: CAUGHT (its handle %.0f cm from the "
                "wrist, %.2f s after it was let go)",
                dualwield::SideName(tossFrom >= 0 ? tossFrom : 1 - caughtBy),
                dualwield::SideName(caughtBy), lying,
                static_cast<double>(GetTickCount64() - tossAt) / 1000.0);
        } else {
            Log("tanto: force pull: PICKED UP by the %s hand, %.0f cm away, its fingers %.0f deg "
                "off it, in %.2f s%s", dualwield::SideName(side), lying,
                pulled.aim >= -1.0f ? std::acos(std::fmin(1.0f, pulled.aim)) * 57.29578f : -1.0f,
                in.pickTime,
                realistic                         ? " (realistic grab)"
                : lying <= tanto::kPullNear       ? " (within reach)"
                                                  : "");
        }
        tossFrom = -1;
        tossed = false;
        xr::TickPulse(0.5f);
        fallen.Clear();
    } else if (fallen.active() && blade.state() != State::Dropped) {
        Log("tanto: where it fell: %s", in.giveBack ? "given back, in its sheath" : "back in its sheath");
        fallen.Clear();
    }

    // tanto.txt `attach` (637 by default): while it is out of its sheath, the thing hangs on
    // that joint (its +0xF0, which the game itself changes from 592 to 637 for the katana's
    // draw), and PoseTanto moves that joint. Its own joint keeps its sheath. Written again in
    // any image where it is not that (in case the game puts it back), and counted.
    static uint32_t rewrites = 0;
    static uint64_t rewriteLog = 0;
    // The katana is on 637 whenever the game has it drawn (katanaOnJoint): the tanto hangs on
    // `spare` then (639), so that neither shows where the other is. Chosen once as it leaves
    // its sheath and kept until it is back (Tanto.h AttachLatch): never switched under a
    // tanto in the hand, sliding or lying where it fell (bouts 163 and 164).
    const uint32_t target = latch.Update(cfg, out.state, katanaOnJoint);
    if (cfg.attach && thing && known && out.state != State::Stored && target < count &&
        target != own) {
        uint32_t on = tanto::kNoJoint;
        ReadBytes(thing->item + 0xF0, &on, 4);
        if (attachedItem != thing->item) {
            attachedItem = thing->item;
            attachedFrom = own;
            rewrites = 0;
            Log("tanto: put on joint %u while out (from its own %u, with its sheath)%s", target,
                own, target == cfg.attach ? "" : ": the katana is on 637");
        } else if (on != target) {
            ++rewrites;
        }
        if (on != target) {
            const uint32_t value = target;
            WriteBytesSafe(thing->item + 0xF0, &value, 4);
        }
        const uint64_t tick = GetTickCount64();
        if (rewrites && tick - rewriteLog >= 1000) {
            rewriteLog = tick;
            Log("tanto: the game put it back on joint %u: written again %u times", on, rewrites);
            rewrites = 0;
        }
    }
    if (attachedItem && (out.state == State::Stored || !cfg.on || !thing ||
                         thing->item != attachedItem)) {
        WriteBytesSafe(attachedItem + 0xF0, &attachedFrom, 4);
        Log("tanto: back on its own joint %u", attachedFrom);
        attachedItem = 0;
    }

    switch (out.event) {
        case Event::Took:
            takenCrouched = reach.crouched;
            // Which way it is held (dual_wield.txt, DualWield.h): by how the hand lies along it.
            g_tantoWay.store(static_cast<int>(GripAtTake(heldblade::Kind::Tanto,
                                                         g_tantoSide.load(std::memory_order_relaxed),
                                                         sheath, 0.0f, "drawn from its sheath")),
                             std::memory_order_relaxed);
            Log("tanto: TAKEN (%s, the wrist %.0f cm from its handle, the katana's hilt %.0f cm; "
                "its joint %u, %s)",
                reach.crouched ? "crouched" : "standing", reach.tanto, reach.katana, own,
                offsetKnown ? "its place learnt" : "its place NOT learnt yet");
            xr::TickPulse(0.5f);
            break;
        case Event::Freed:
            Log("tanto: FREE, in the hand (%.0f cm out of %.0f)", out.travel, length);
            xr::TickPulse(0.7f);
            break;
        case Event::Inserting: Log("tanto: its tip in the mouth: going into its sheath"); break;
        case Event::Sheathed:
            if (out.escaped) {
                Log("tanto: ESCAPE: its tip held at the mouth for %.1f s, put away whatever "
                    "its angle",
                    static_cast<double>(tanto::kEscapeTime));
            } else {
                Log("tanto: PUT AWAY by hand");
            }
            xr::TickPulse(0.6f);
            break;
        case Event::PutBack:
            Log("tanto: let go %s: it goes back to its sheath by itself (no drop yet)",
                before == State::Sliding ? "while sliding out" : "away from its sheath");
            break;
        case Event::Home: Log("tanto: back in its sheath"); break;
        case Event::ByGame: Log("tanto: one of the game's moves has Jin's body: the tanto is its"); break;
        case Event::Dropped:   // logged above, with its fall
        case Event::PickedUp:
        case Event::None: break;
    }
    // In reach: a tick, and why not when the katana goes first.
    const bool tantoIn = reach.tantoFree && reach.tanto >= 0.0f && reach.tanto <= reach.tantoLimit;
    const int why = !tantoIn ? -1 : pick == Pick::Tanto ? 0 : pick == Pick::Katana ? 1 : 2;
    if (why != sayWhy) {
        if (why == 0) {
            Log("tanto: in reach (%.0f cm, %s): a right grip takes it", reach.tanto,
                reach.crouched ? "crouched: before the katana" : "standing, away from the hilt");
            xr::TickPulse(0.25f);
        } else if (why == 1) {
            Log("tanto: in reach (%.0f cm) but the katana's hilt is too (%.0f cm), standing: the "
                "katana goes first", reach.tanto, reach.katana);
        } else if (why == 2) {
            Log("tanto: in reach (%.0f cm) but the katana's hilt is near (%.0f cm, within %.0f), "
                "standing: neither", reach.tanto, reach.katana, reach.katanaLimit + tanto::kStandMargin);
        }
        sayWhy = why;
    }
    // The right hand takes its sheath off the belt (2026-12-06: "tanto scabbard should also be
    // grippable"): within its reach of the sheath's middle (Scabbard.h kSheathReach, the left
    // hand's), and nearer it than the tanto's handle; never while the right grip would take the
    // katana or a gadget, near the katana's hilt (the katana first), or with the right hand busy.
    float rightToSheath = -1.0f;
    if (movable && tracked[1] && !held.held && !held.onGround) {
        const float middle[3] = {0.0f, 0.0f, 0.5f * length};
        float at[3];
        nativedraw::ToModel(middle, sheath, at);
        rightToSheath = std::hypot(wrists[1][0] - at[0], wrists[1][1] - at[1], wrists[1][2] - at[2]);
    }
    const bool katanaInRightNow = g_katanaSide.load(std::memory_order_relaxed) == 1 &&
                                  (draw.state == nativedraw::State::Held || draw.hold[1]);
    const bool katanaInLeftNow = g_katanaSide.load(std::memory_order_relaxed) == 0 &&
                                 draw.state == nativedraw::State::Held;
    const bool tantoOutNow = out.state != State::Stored && out.state != State::Dropped;
    const bool rightBusy = !tracked[1] || katanaInRightNow || (tantoOutNow && side == 1) ||
                           xr::GadgetHeld(1) != torsogadgets::Item::None ||
                           (held.held && held.side == 1) || HeroRiding() != 0;
    const bool leftBusy = !tracked[0] || draw.hold[0] || katanaInLeftNow ||
                          (tantoOutNow && side == 0) || (held.held && held.side == 0) ||
                          xr::GadgetHeld(0) != torsogadgets::Item::None || BowOnHand() ||
                          xr::BowGripHeld() || g_leftOnHilt.load(std::memory_order_relaxed) ||
                          HeroRiding() != 0;
    const bool nearHilt = reach.katanaFree && reach.katana >= 0.0f &&
                          reach.katana <= reach.katanaLimit + tanto::kStandMargin;
    // grab_system.txt (phase 3): when the core hovers it for the right hand.
    const bool rightSheathNow =
        GrabSelects()
            ? !rightBusy && !bowUp && rightToSheath >= 0.0f && GrabHover(1) == grabsys::kSheath
            : !rightBusy && !bowUp && rightToSheath >= 0.0f &&
                  rightToSheath <= scabbard::kSheathReach && !nearHilt &&
                  (pick == Pick::None || (pick == Pick::Tanto && rightToSheath < reach.tanto));
    if (rightSheathNow != rightSheathPick) {
        Log("tanto sheath: the right grip %s (its middle %.0f cm, the tanto's handle %.0f)",
            rightSheathNow ? "would take it" : "would no longer take it", rightToSheath, reach.tanto);
    }
    rightSheathPick = rightSheathNow;
    rightToSheathWas = rightToSheath;

    // The force pull (Tanto.h ChoosePull), for the next image's presses: each hand's grip takes
    // one loose thing. The katana's own two as DriveDraw has them (g_fallen, g_fallenScabbard),
    // the tanto and its sheath here; all measured in the world, from the wrist to the part that
    // is held, and against the hand's fingers' way.
    {
        tanto::PullRules rules;
        rules.realistic = realistic;
        rules.pull = cfg.pull;
        rules.aimCos = tanto::AimCos(cfg.aim);
        bool katanaLoose = false, scabbardLoose = false;
        float katanaPlace[16]{}, scabbardPlace[16]{};
        {
            std::lock_guard bladeLock(g_bladeMutex);
            katanaLoose = g_fallen && !g_forcePull.active();
            scabbardLoose = g_fallenScabbard && !g_scabbardPull.active();
            std::memcpy(katanaPlace, g_fallenPlace, sizeof(katanaPlace));
            std::memcpy(scabbardPlace, g_fallenScabbardPlace, sizeof(scabbardPlace));
        }
        float fingers[2][3]{};
        bool fingersKnown[2] = {};
        {
            std::lock_guard palm(g_grabMutex);
            const uint64_t tick = GetTickCount64();
            for (int s = 0; s < 2; ++s) {
                fingersKnown[s] = tracked[s] && g_palmTick[s] != 0 && tick - g_palmTick[s] <= 100;
                std::memcpy(fingers[s], g_fingersWay[s], sizeof(fingers[s]));
            }
        }
        const nativedrop::Part tantoPart = heldblade::Handle(spec);
        const nativedrop::Part sheathPart{0.0f, length + scabbard::kTantoMore};
        const bool sheathLoose = held.onGround && sheathFallen.active() && !sheathPull.active();
        const bool tantoLoose = out.state == State::Dropped && fallen.active();
        for (int s = 0; s < 2; ++s) {
            float at[3], origin[3], tip[3], way[3];
            const float zero[3] = {0.0f, 0.0f, 0.0f};
            nativedraw::ToModel(wrists[s], root, at);
            nativedraw::ToModel(zero, root, origin);
            nativedraw::ToModel(fingers[s], root, tip);
            for (int k = 0; k < 3; ++k) {
                way[k] = tip[k] - origin[k];  // the fingers' way, in the world
            }
            const bool busy = s == 0 ? leftBusy : rightBusy;
            tanto::LooseThing (&things)[tanto::kLooseKinds] = pullThings[s];
            const auto measure = [&](tanto::Loose kind, bool there, const float place[16],
                                     const nativedrop::Part& part, bool needsAim) {
                tanto::LooseThing& t = things[static_cast<int>(kind)];
                t = tanto::LooseThing{};
                t.needsAim = needsAim;
                if (!there || busy) {
                    return;
                }
                t.available = true;
                t.distance = nativedrop::PartDistance(place, at, part);
                float to[3];
                if (fingersKnown[s] && nativedrop::PartWay(place, at, part, to)) {
                    t.aim = way[0] * to[0] + way[1] * to[1] + way[2] * to[2];
                }
            };
            measure(tanto::Loose::Katana, s == 1 && katanaLoose, katanaPlace, nativedrop::kHandle,
                    false);
            measure(tanto::Loose::Scabbard, s == 0 && scabbardLoose, scabbardPlace,
                    nativedrop::kScabbardBody, false);
            measure(tanto::Loose::Tanto, tantoLoose && (s == 1 || (dual.on && dual.left)),
                    fallen.place(), tantoPart, true);
            measure(tanto::Loose::Sheath, sheathLoose, sheathFallen.place(), sheathPart, true);
            // At his body: within kAtBody of what this hand could take there (bout 163: a
            // re-grip after sheathing pulled the tanto from 1.3 m).
            const auto within = [](float d) { return d >= 0.0f && d <= tanto::kAtBody; };
            rules.atBody =
                s == 1 ? (reach.katanaFree && within(reach.katana)) || within(rightToSheath) ||
                             (out.state == State::Stored && !held.onGround && within(reach.tanto)) ||
                             pick != Pick::None
                       : (!draw.scabbardDropped && within(draw.reach[0])) || within(leftToSheath) ||
                             lastLeft != scabbard::LeftPick::None;
            const tanto::Loose claim = tanto::ChoosePull(things, rules);
            // A grip that pulled nothing with a tanto thing beyond reach: why, for the log.
            if (pressedBy[s] && pullClaim[s] == tanto::Loose::None) {
                for (const tanto::Loose kind : {tanto::Loose::Tanto, tanto::Loose::Sheath}) {
                    const tanto::LooseThing& t = things[static_cast<int>(kind)];
                    const char* whyNot = "";
                    if (t.available && t.distance > tanto::kPullNear &&
                        t.distance <= tanto::kPullFar && !tanto::Pullable(t, rules, &whyNot)) {
                        Log("tanto: force pull NOT: the %s grip %.0f cm from %s, %s (its fingers "
                            "%.0f deg off it, within %.0f pulls)", dualwield::SideName(s),
                            t.distance, tanto::LooseName(kind), whyNot,
                            t.aim >= -1.0f ? std::acos(std::fmin(1.0f, t.aim)) * 57.29578f : -1.0f,
                            cfg.aim);
                    }
                }
            }
            static uint64_t readySaid[2] = {};
            const uint64_t nowMs = GetTickCount64();
            if (claim != pullClaim[s] && nowMs - readySaid[s] >= 1000 &&
                (claim == tanto::Loose::Tanto || claim == tanto::Loose::Sheath)) {
                readySaid[s] = nowMs;
                const tanto::LooseThing& t = things[static_cast<int>(claim)];
                Log("tanto: force pull ready: a %s grip takes %s (%.0f cm, its fingers %.0f deg "
                    "off it)%s", dualwield::SideName(s), tanto::LooseName(claim), t.distance,
                    t.aim >= -1.0f ? std::acos(std::fmin(1.0f, t.aim)) * 57.29578f : -1.0f,
                    (s == 1 && things[0].available) || (s == 0 && things[1].available)
                        ? ", before the katana's"
                        : "");
            }
            pullClaim[s] = claim;
            g_tantoYield[s].store(claim == tanto::Loose::Tanto || claim == tanto::Loose::Sheath,
                                  std::memory_order_relaxed);
        }
        // Lit on the ground as the katana's (LightDropped): the tanto at its handle, the sheath
        // along it.
        std::lock_guard bladeLock(g_bladeMutex);
        g_tantoLoose[0] = tantoLoose;
        std::memcpy(g_tantoLoosePlace[0], fallen.place(), sizeof(g_tantoLoosePlace[0]));
        g_tantoLooseZ[0][0] = tantoPart.from;
        g_tantoLooseZ[0][1] = tantoPart.to + 3.0f;
        g_tantoLoose[1] = sheathLoose;
        std::memcpy(g_tantoLoosePlace[1], sheathFallen.place(), sizeof(g_tantoLoosePlace[1]));
        g_tantoLooseZ[1][0] = sheathPart.from;
        g_tantoLooseZ[1][1] = sheathPart.to;
    }
    const bool pullRight = pullClaim[1] == tanto::Loose::Tanto || pullClaim[1] == tanto::Loose::Sheath;
    const bool pullLeft = pullClaim[0] == tanto::Loose::Tanto || pullClaim[0] == tanto::Loose::Sheath;
    if (pullLeft) {
        g_tantoClaimLeft.store(true, std::memory_order_relaxed);
    }
    lastPick = pick;
    g_tantoClaim.store(pick == Pick::Tanto || pullRight || rightPassNear || rightSheathNow,
                       std::memory_order_relaxed);
    g_tantoGrip.store(out.hold, std::memory_order_relaxed);
    // Lying where it fell, the right hand is free (gadgets, RB) unless a grip there takes it.
    g_tantoOut.store(out.state != State::Stored && out.state != State::Dropped && side == 1,
                     std::memory_order_relaxed);
    g_tantoOutLeft.store(out.state != State::Stored && out.state != State::Dropped && side == 0,
                         std::memory_order_relaxed);
    {
        // For the grab system (GrabShadow): the tanto and its sheath as this image has them.
        std::lock_guard grabLock(g_grabSysMutex);
        GrabTantoSeen& g = g_grabTanto;
        g.known = known && cfg.on && nativesword::Rigid(sheath);
        std::memcpy(g.sheath, sheath, sizeof(g.sheath));
        g.handle = handle;
        g.length = length;
        g.tantoStored = out.state == State::Stored;
        g.tantoSide = out.state != State::Stored && out.state != State::Dropped ? side : -1;
        g.sheathSide = held.held ? held.side : -1;
        g.sheathOnBody = movable && !held.held && !held.onGround;
        g.crouched = reach.crouched;
    }

    std::lock_guard pose(g_tantoPoseMutex);
    TantoPose& p = g_tantoPose;
    p.tick = known ? GetTickCount64() : 0;
    p.state = out.state;
    p.travel = out.travel;
    p.turn = out.turn;
    p.attach = attachedItem != 0;
    p.joint = p.attach ? target : own;
    p.safe = p.attach ? target < count : sharedWith < 0 && !reserved && offsetKnown;
    std::memcpy(p.sheath, sheath, sizeof(p.sheath));
    std::memcpy(p.offset, offset, sizeof(p.offset));
    p.sheathHeld = held.held;
    p.sheathJoint = own;
    p.sheathMoved = held.moved && known &&
                    scabbard::MovedJoint(jointModel, sheathHome, sheath, p.sheathJointPose);
    p.length = length;
    p.handle = handle;
    p.grip = cfg.grip;
    p.weight = cfg.weight;
    p.side = g_tantoSide.load(std::memory_order_relaxed);
    p.way = static_cast<dualwield::Grip>(g_tantoWay.load(std::memory_order_relaxed));
    // Taken crouched, it stays ready to assassinate while it is out: the player may rise a
    // little to reach a standing enemy's neck.
    takenCrouched = takenCrouched && out.state != State::Stored;
    p.crouched = reach.crouched || takenCrouched;
    p.nearMouth = out.nearMouth;
    p.item = thing ? thing->item : 0;
    // Where it lies, or where it was picked up from, in his model space now.
    p.fromGround = out.fromGround;
    if (out.state == State::Dropped || out.fromGround) {
        if (!nativesword::Carry(out.fromGround ? pickFrom : fallen.place(), root, kIdentity,
                                p.fallen)) {
            std::memcpy(p.fallen, p.sheath, sizeof(p.fallen));
        }
    }
    // The drawn right hand on its handle, from the take until it is in the hand (PoseJinArms).
    p.anchor = tanto::AnchorWeight(out.state, out.turn, p.anchor, dt);
    if (out.state == State::Stored) {
        g_tantoHeldKnown = false;
    }
    static int refused = -1;
    const int refuse = !known || out.state == State::Stored || p.safe ? 0
                       : sharedWith >= 0                             ? 1
                       : reserved                                    ? 2
                                                                     : 3;
    if (refuse != refused) {
        refused = refuse;
        if (refuse == 1) {
            Log("tanto: its joint %u also carries a thing of type %d: it is NOT moved (try "
                "'attach <joint>' in tanto.txt; docs/TANTO.md)", own, sharedWith);
        } else if (refuse == 2) {
            Log("tanto: its joint %u is one the mod moves for something else: it is NOT moved",
                own);
        } else if (refuse == 3) {
            Log("tanto: its place on joint %u is not learnt yet (stand still a moment): NOT moved",
                own);
        }
    }
}

// tanto_probe.txt: every 2 s, Jin's carried things: type, joint, place, box, and whether
// another hangs on the same joint, to confirm which is the tanto (Tanto.h: type 6, a GUESS).
void TantoProbe(uintptr_t job, uintptr_t joints, uint32_t count) {
    static std::atomic<uint64_t> last{0};
    if (!g_tantoProbe.load(std::memory_order_relaxed)) {
        return;
    }
    const uint64_t now = GetTickCount64();
    uint64_t was = last.load(std::memory_order_relaxed);
    if (now - was < 2000 || !last.compare_exchange_strong(was, now)) {
        return;
    }
    constexpr float kIdentity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    float root[16]{};
    const bool rooted = ReadFloats(job, root, 16) && nativesword::Rigid(root);
    CarriedThing things[32];
    const int n = ListThings(things, 32);
    Log("tanto probe: %d carried things (the GUESS: type %d is the tanto, on joint %u; the "
        "katana is type 7)", n, tanto::kType, tanto::kJoint);
    for (int i = 0; i < n; ++i) {
        const CarriedThing& t = things[i];
        int shares = 0;
        for (int j = 0; j < n; ++j) {
            shares += j != i && t.joint != tanto::kNoJoint && things[j].joint == t.joint ? 1 : 0;
        }
        float model[16]{}, joint[16]{};
        const bool placed = t.placed && rooted &&
                            nativesword::Carry(t.world, root, kIdentity, model);
        if (t.joint == tanto::kNoJoint) {  // not on Jin (his inventory): nothing to place
            Log("tanto probe:   %d %llX type %d on no joint", i,
                static_cast<unsigned long long>(t.item), t.type);
            continue;
        }
        const bool jointRead = t.joint < count && ReadFloats(joints + t.joint * 0x40, joint, 16);
        const float gap = placed && jointRead
                              ? std::hypot(model[12] - joint[12], model[13] - joint[13],
                                           model[14] - joint[14])
                              : -1.0f;
        Log("tanto probe:   %d %llX vtable +0x%llX%s type %d%s joint %u%s, at (%.1f, %.1f, %.1f) "
            "in Jin, its Z (%.2f, %.2f, %.2f), %.1f cm from its joint; box Z %.1f to %.1f, Y %.1f "
            "to %.1f",
            i, static_cast<unsigned long long>(t.item), static_cast<unsigned long long>(t.vtable),
            t.vtable == kCarriedThingVtable ? "" : " (NOT a carried thing's)", t.type,
            t.type == tanto::kType ? " (the tanto)"
            : t.type == 7          ? " (the katana)"
            : t.type == 41         ? " (the katana's scabbard?)"
            : t.type == 42         ? " (the tanto's sheath?)"
                                   : "",
            t.joint, shares ? " (SHARED)" : "", model[12], model[13], model[14], model[8],
            model[9], model[10], gap, t.boxed ? t.box[2] : 0.0f, t.boxed ? t.box[6] : 0.0f,
            t.boxed ? t.box[1] : 0.0f, t.boxed ? t.box[5] : 0.0f);
    }
}

// Shows the tanto where DriveTanto has it: on its sheath's line, or in the drawn right hand;
// its blade for real hits, the assassination's feed, and its sheath's highlight. After every
// edit of the arms and hands, and after ShowBlade. `heading` is the room's turn (its weight,
// NativeWeight.h), `recoil` the hand's push this image (recoil.txt; model space), or null.
void PoseTanto(uintptr_t job, uintptr_t joints, uint32_t count, float heading,
               const float* recoil, bool second) {
    using tanto::State;
    constexpr float kIdentity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    static std::mutex mutex;
    static float frozen[16] = {};
    static bool frozenKnown = false;
    static glow::Fade fade;
    static LARGE_INTEGER lastTime{};
    std::lock_guard lock(mutex);
    LARGE_INTEGER time{}, frequency{};
    QueryPerformanceCounter(&time);
    QueryPerformanceFrequency(&frequency);
    const float dt = static_cast<float>(static_cast<double>(time.QuadPart - lastTime.QuadPart) /
                                        static_cast<double>(frequency.QuadPart));
    lastTime = time;
    TantoProbe(job, joints, count);
    TantoPose p;
    {
        std::lock_guard pose(g_tantoPoseMutex);
        p = g_tantoPose;
    }
    // Its sheath in the left hand, or on its way back to the belt (Scabbard.h): its own joint,
    // which carries the sheath (and the tanto, while it is in it).
    if (p.sheathMoved && p.tick && GetTickCount64() - p.tick <= 100 && p.sheathJoint < count &&
        nativesword::Rigid(p.sheathJointPose)) {
        WriteJoint(joints, p.sheathJoint, p.sheathJointPose);
    }
    realhit::TantoFeed feed;
    {
        std::lock_guard config(g_tantoMutex);
        feed.config = g_tantoConfig;
    }
    feed.crouched = p.crouched;
    const uint64_t now = GetTickCount64();
    float root[16]{};
    if (!p.tick || now - p.tick > 100 || p.state == State::Stored || !ReadFloats(job, root, 16) ||
        !nativesword::Rigid(root)) {
        frozenKnown = false;
        realhit::SetTanto(feed);
        fade.Update(false, dt);
        return;
    }
    // On its sheath's line, `travel` out (straight: a tanto hardly curves). Dropped: where it
    // lies; picked up: from there into the hand.
    float along[16], line[16], shown[16];
    nativedraw::AlongCurve(p.travel, 0.0f, along);
    nativedraw::Compose(along, p.sheath, line);
    if (p.state == State::Dropped || p.fromGround) {
        std::memcpy(line, p.fallen, sizeof(line));
        frozenKnown = false;
    }
    std::memcpy(shown, line, sizeof(shown));
    const heldblade::Spec spec = TantoSpec(p);
    bool inHand = false;  // all the way in the hand: it trails, and is pushed (HeldBlade.h)
    if (p.state == State::Held || (p.state == State::Returning && p.turn > 0.0f)) {
        float hand[16]{}, held[16]{};
        // The katana's grip turned half way: the reverse grip (bout 155), the hand `grip` cm
        // toward its guard (bout 156).
        const bool handOk = ReadFloats(joints + nativesword::kHands[spec.side] * 0x40, hand, 16) &&
                            heldblade::FromHand(spec, hand, held);
        if (p.state == State::Held && handOk) {
            std::memcpy(frozen, held, sizeof(frozen));
            frozenKnown = true;
        }
        const float* to = p.state == State::Held && handOk ? held : frozenKnown ? frozen : line;
        nativedraw::Blend(line, to, nativedraw::SmoothStep(0.0f, 1.0f, p.turn), shown);
        inHand = p.state == State::Held && handOk && p.turn >= 1.0f;
    }
    // Its weight, as the katana's (WeighBlade, NativeWeight.h), by its own: it trails less and
    // comes back faster. Round the hand, not out of what it touches, nor at its sheath.
    {
        static nativeweight::Blade weight;
        static uint64_t logged = 0;
        static float most = 0.0f;
        float world[16], moved[16], model[16];
        nativedraw::Compose(shown, root, world);
        const bool on = inHand && !p.nearMouth &&
                        !g_swordTouching.load(std::memory_order_relaxed) &&
                        !(realhit::MovesFree() && realhit::Finishing());
        const float w = heldblade::Weight(
            spec, nativeweight::WeightFor(g_swordWeight.load(std::memory_order_relaxed), 0.0f));
        if (!inHand && !p.nearMouth) {
            weight = nativeweight::Blade();
        } else if (weight.Update(world, heading, w, on, dt, moved, spec.hand) &&
                   nativesword::Carry(moved, root, kIdentity, model)) {
            std::memcpy(shown, model, sizeof(shown));
            most = std::fmax(most, weight.trail());
        }
        if (now - logged >= 2000) {
            if (most > 0.035f) {
                Log("weight: the tanto trailed up to %.1f deg (weight %.2f)", most * 57.2957795f,
                    w);
            }
            logged = now;
            most = 0.0f;
        }
    }
    // Where the game showed it, against where the last image put it (its place is read one
    // image late): whether moving its joint moves it. Once a second while it is out.
    static float putWas[3] = {};
    static bool putKnown = false;
    static uint64_t shownLog = 0;
    float seen[3]{};
    if (putKnown && p.item && ReadFloats(p.item + 0x180, seen, 3) && now - shownLog >= 1000) {
        shownLog = now;
        uint32_t on = tanto::kNoJoint;
        ReadBytes(p.item + 0xF0, &on, 4);
        Log("tanto: %s (%s), shown %.1f cm from where the mod put it (on joint %u)",
            tanto::StateName(p.state), p.safe ? "moved" : "NOT moved",
            std::hypot(seen[0] - putWas[0], seen[1] - putWas[1], seen[2] - putWas[2]), on);
    }
    bool written = false;
    if (p.safe && p.joint < count) {
        float joint[16];
        if (p.attach) {
            std::memcpy(joint, shown, sizeof(joint));  // a GUESS: on that joint as it is
            written = WriteJoint(joints, p.joint, joint);
        } else if (nativesword::Carry(kIdentity, p.offset, shown, joint)) {
            written = WriteJoint(joints, p.joint, joint);  // its thing = offset * joint
        }
    }
    {
        std::lock_guard pose(g_tantoPoseMutex);
        std::memcpy(g_tantoHeld, shown, sizeof(g_tantoHeld));
        g_tantoHeldKnown = p.state == State::Held && written;
    }
    // Its blade: real hits (less than the katana's) and the assassination.
    const float handleAt[3] = {0.0f, 0.0f, p.handle}, tipAt[3] = {0.0f, 0.0f, p.length};
    float handleModel[3], tipModel[3];
    nativedraw::ToModel(handleAt, shown, handleModel);
    nativedraw::ToModel(tipAt, shown, tipModel);
    nativedraw::ToModel(handleModel, root, feed.handle);
    nativedraw::ToModel(tipModel, root, feed.tip);
    feed.held = p.state == State::Held && written;
    {
        const float origin[3] = {0.0f, 0.0f, 0.0f};
        float at[3];
        nativedraw::ToModel(origin, shown, at);
        nativedraw::ToModel(at, root, putWas);
        putKnown = written;
    }
    // Real hits and blocks (BlockHit.cpp: its first and last place are the segment an attack
    // must cross) follow its own blade, below the fist in the reverse grip (HeldBlade.h
    // SwingZ). Also with `damage 0`: it still guards (RealHit.cpp leaves its hits out). Without
    // the hand's push (recoil.txt), as ShowBlade does for the katana: the push is no swing.
    if (feed.held) {
        float model[swing::kPoints][3], world[swing::kPoints][3];
        for (int i = 0; i < swing::kPoints; ++i) {
            const float at[3] = {0.0f, 0.0f, heldblade::SwingZ(spec, i)};
            nativedraw::ToModel(at, shown, model[i]);
            for (int k = 0; k < 3; ++k) {
                model[i][k] -= recoil ? recoil[k] : 0.0f;
            }
            nativedraw::ToModel(model[i], root, world[i]);
        }
        // dual_wield.txt: with the katana in the other hand, the second blade (FirstBlade).
        if (second) {
            realhit::SetSecondBlade(model, world, true);
        } else {
            realhit::SetBlade(model, world, true);
        }
    }
    realhit::SetTanto(feed);
    // Its sheath lights up as the scabbard does, while the tip is near its mouth.
    const bool lit = g_highlight.load(std::memory_order_relaxed) &&
                     (p.nearMouth || p.state == State::Inserting);
    static bool litWas = false;
    if (lit != litWas) {
        Log("highlight: the tanto's sheath %s", lit ? "ON" : "off");
        litWas = lit;
    }
    glow::Line glowLine;
    glowLine.strength = fade.Update(lit, dt);
    if (glowLine.strength <= 0.0f) {
        return;
    }
    float world[16];
    nativedraw::Compose(p.sheath, root, world);
    for (int i = 0; i < glow::kPoints; ++i) {
        const float at[3] = {0.0f, 0.0f,
                             p.length * static_cast<float>(i) / static_cast<float>(glow::kPoints - 1)};
        nativedraw::ToModel(at, world, glowLine.point[i]);
    }
    std::lock_guard blade(g_bladeMutex);
    g_glowLine = glowLine;
    g_glowTick = GetTickCount64();
}

// The drawn right hand on the tanto's handle while it slides out or in (the katana's anchor,
// hilt::Grip, at the tanto's place on its sheath's line): its target, and how much of it.
bool TantoHandle(nativearms::HandTarget* hand, float* share) {
    TantoPose p;
    {
        std::lock_guard pose(g_tantoPoseMutex);
        p = g_tantoPose;
    }
    *share = p.anchor;
    if (!(p.anchor > 0.0f) || !p.tick || GetTickCount64() - p.tick > 100 ||
        !nativesword::Rigid(p.sheath)) {
        return false;
    }
    float along[16], line[16];
    nativedraw::AlongCurve(p.travel, 0.0f, along);
    nativedraw::Compose(along, p.sheath, line);
    // In the hand it is the katana's grip turned to its way (the reverse grip, bout 155, or
    // forward: HeldBlade.h InGrip), in the hand that takes it (dual_wield.txt).
    return heldblade::HandFor(TantoSpec(p), line, hand);
}

// Whether the tanto is all the way in the drawn right hand now (DriveTanto, this image): out
// of its sheath and turned into the hand. Then it, not the katana, is the blade that stops at
// walls, the ground and Jin, trails and is pushed (HeldBlade.h). `spec`, `sheath` (its place
// on his belt, his model space) and `nearMouth` (its tip at its sheath's mouth), if not null.
bool TantoHeldNow(heldblade::Spec* spec = nullptr, float* sheath = nullptr,
                  bool* nearMouth = nullptr) {
    TantoPose p;
    {
        std::lock_guard pose(g_tantoPoseMutex);
        p = g_tantoPose;
    }
    const bool held = p.tick != 0 && GetTickCount64() - p.tick <= 100 &&
                      p.state == tanto::State::Held && p.turn >= 1.0f;
    if (spec) {
        *spec = TantoSpec(p);
    }
    if (sheath) {
        std::memcpy(sheath, p.sheath, sizeof(p.sheath));
    }
    if (nearMouth) {
        *nearMouth = p.nearMouth;
    }
    return held;
}

// dual_wield.txt (DualWield.h, docs/DUAL-WIELD.md), once an image in PoseJinArms before the
// draw: the player's hands as joints (for the grip at a take, the pass and the catch), and
// which held blades are held in reverse, for the blocks (BlockHit.h SetGrips). A blade is
// never turned over while it is held: the wrist-roll flip of the first build is gone (the
// owner, 2026-12-06: "Rolling it over isn't the way I want to handle the grip flipping, let's
// just do the classic: the way you grabbed it is the way it comes out"). `targets` are the
// player's hands (model space).
void DualWieldHands(const nativearms::HandTarget targets[2], const bool tracked[2]) {
    const uint64_t now = GetTickCount64();
    {
        std::lock_guard hands(g_handsMutex);
        for (int side = 0; side < 2; ++side) {
            g_handJointKnown[side] =
                tracked[side] && dualwield::HandJoint(side, targets[side], g_handJoint[side]);
        }
        g_handJointTick = now;
    }
    const dualwield::Config c = DualConfig();
    if (!c.on) {
        // As before: the katana forward and the tanto reverse, in the right hand.
        g_katanaWay.store(static_cast<int>(dualwield::Grip::Forward), std::memory_order_relaxed);
        g_tantoWay.store(static_cast<int>(dualwield::Grip::Reverse), std::memory_order_relaxed);
    }
    // The first blade is the katana whenever it is in a hand, else the tanto (FirstBlade); the
    // second the tanto beside the katana.
    const bool katanaHeld = g_swordOut.load(std::memory_order_relaxed);
    const bool tantoHeld = TantoHeldNow();
    const bool katanaReverse =
        static_cast<dualwield::Grip>(g_katanaWay.load(std::memory_order_relaxed)) == dualwield::Grip::Reverse;
    const bool tantoReverse =
        static_cast<dualwield::Grip>(g_tantoWay.load(std::memory_order_relaxed)) == dualwield::Grip::Reverse;
    blockhit::SetGrips(katanaHeld ? katanaReverse : tantoHeld && tantoReverse,
                       katanaHeld && tantoHeld && tantoReverse);
}

// The tanto's sheath where it is (on the belt or in the left hand), and the tanto lying where
// it fell while the katana is in the hand (Scabbard.h colliders).
void TantoColliders(SheathColliders* out, bool tantoHeld) {
    TantoPose p;
    {
        std::lock_guard pose(g_tantoPoseMutex);
        p = g_tantoPose;
    }
    if (p.tick == 0 || GetTickCount64() - p.tick > 100 || !nativesword::Rigid(p.sheath)) {
        return;
    }
    std::memcpy(out->tantoPose, p.sheath, sizeof(out->tantoPose));
    out->tantoLength = p.length;
    out->tanto = true;
    if (!tantoHeld && p.state == tanto::State::Dropped && nativesword::Rigid(p.fallen)) {
        scabbard::BladeCapsule(p.fallen, tanto::kGuardZ, p.length, heldblade::kTantoBladeRadius,
                               &out->otherBlade);
        out->other = true;
    }
}

// What the old code has in a hand now (grabsys::ItemId, -1 nothing): the shadow's "old took".
int OldHolds(int side, const nativedraw::SwordDraw::Output& draw) {
    using nativedraw::State;
    const int katanaSide = g_katanaSide.load(std::memory_order_relaxed);
    if (katanaSide == side && (draw.hold[1] || draw.state == State::Held)) {
        return grabsys::kKatana;
    }
    if (side == 0 && g_leftOnHilt.load(std::memory_order_relaxed)) {
        return grabsys::kKatana;  // the second hand on its hilt (HiltAnchor.h LeftHold)
    }
    if (side == 0 && katanaSide == 1 && draw.hold[0]) {
        return grabsys::kScabbard;
    }
    if (side == 1 ? g_tantoOut.load(std::memory_order_relaxed)
                  : g_tantoOutLeft.load(std::memory_order_relaxed)) {
        return grabsys::kTanto;
    }
    if (side == 1 ? g_sheathHeldRight.load(std::memory_order_relaxed)
                  : g_sheathHeld.load(std::memory_order_relaxed)) {
        return grabsys::kSheath;
    }
    const int gadget = GrabGadgetId(xr::GadgetHeld(side));
    if (gadget >= 0) {
        return gadget;
    }
    if (side == 0 && (BowOnHand() || xr::BowGripHeld())) {
        return grabsys::kBow;
    }
    if (side == 1 && g_arrowFree.load(std::memory_order_relaxed) > 0.5f) {
        return grabsys::kQuiver;  // an arrow from it in the hand (ArrowHand.h)
    }
    return -1;
}

// The grab system's hover and shadow (Grab.h, docs/GRAB-SYSTEM.md, phases 2 and 3), each image
// after the gadgets are measured. Jin's things as the core's items, from what DriveDraw,
// DriveTanto, MeasureBowReach and MeasureGadgets saw this image (index == grabsys::ItemId; a
// thing not known, lying or flying is Absent: pick-ups, catches and pulls stay the old code's);
// each hand from its own measured grip (DualWield.h GripFrame, the right's the game's own, the
// left's the game's two-hand one: the palm's centre where a held hilt's axis passes through the
// fist, and the fist's axis), so no side-specific rule here; the hover with its hysteresis,
// written for the old paths' picks of the next image (phase 3, grab_system.txt); and with the
// shadow on, one line per press: what the old code took with that hand, and what this core would
// have taken (Grab.h PressWatch, Describe). Not while riding (the reins are not items here),
// dead, or with both the shadow and the selection off.
void GrabShadow(const nativearms::HandTarget targets[2], const bool tracked[2],
                const nativedraw::SwordDraw::Output& draw, const float scabbard[16]) {
    using nativedraw::State;
    namespace tg = torsogadgets;
    static std::mutex mutex;
    std::lock_guard lock(mutex);
    grabsys::Config cfg;
    GrabTantoSeen tanto;
    GrabPlacesSeen places;
    {
        std::lock_guard grabLock(g_grabSysMutex);
        cfg = g_grabSysConfig;
        tanto = g_grabTanto;
        places = g_grabPlaces;
    }
    static grabsys::Hover hovers[2];
    static grabsys::PressWatch watches[2];
    static float lastAt[2][3] = {};
    static bool lastKnown[2] = {};
    static LARGE_INTEGER lastTime{};
    static int saidHover[2] = {-1, -1};
    static int presses = 0, agreed = 0, disagreed = 0, skipped = 0;
    LARGE_INTEGER time{}, frequency{};
    QueryPerformanceCounter(&time);
    QueryPerformanceFrequency(&frequency);
    const float dt = lastTime.QuadPart != 0
                         ? static_cast<float>(static_cast<double>(time.QuadPart - lastTime.QuadPart) /
                                              static_cast<double>(frequency.QuadPart))
                         : 0.0f;
    lastTime = time;
    const uint64_t now = GetTickCount64();
    if ((!cfg.shadow && !cfg.select) || HeroRiding() != 0 || realhit::JinIsDead()) {
        for (int side = 0; side < 2; ++side) {
            hovers[side].Reset();
            g_grabHover[side].store(-1, std::memory_order_relaxed);
            lastKnown[side] = false;
            saidHover[side] = -1;
        }
        g_grabHoverTick.store(0, std::memory_order_relaxed);
        return;
    }
    const grabsys::Reaches& reaches = cfg.reaches;
    float identity[16];
    grabsys::Identity(identity);
    grabsys::Item items[grabsys::kItemCount];
    for (int i = 0; i < grabsys::kItemCount; ++i) {
        items[i].id = i;
        items[i].name = grabsys::ItemName(i);
    }
    const int katanaSide = g_katanaSide.load(std::memory_order_relaxed);
    const int holds[2] = {OldHolds(0, draw), OldHolds(1, draw)};
    // The katana and its scabbard (joint 592 and NativeDraw's places on it).
    const bool scabbardKnown = nativesword::Rigid(scabbard) && draw.state != State::Unknown;
    if (scabbardKnown) {
        float sword[16], sheathFrame[16];
        nativedraw::Compose(draw.sword, scabbard, sword);
        nativedraw::Compose(draw.scabbard, scabbard, sheathFrame);
        grabsys::State katana = grabsys::State::Absent;
        if (draw.state == State::Stored || draw.state == State::Sheathed ||
            draw.state == State::Drawing) {
            katana = draw.scabbardDropped ? grabsys::State::Absent : grabsys::State::InSlot;
        } else if (draw.state == State::Sliding || draw.state == State::Held) {
            katana = grabsys::State::Held;
            std::lock_guard blade(g_bladeMutex);
            if (draw.state == State::Held && g_blade.tick != 0 && now - g_blade.tick <= 100) {
                nativedraw::Compose(g_blade.matrix, scabbard, sword);  // in the hand
            }
        }
        if (grabsys::Rigid(sword)) {
            items[grabsys::kKatana] = grabsys::Katana(sword, katana, reaches);
            items[grabsys::kKatana].heldBy = katana == grabsys::State::Held ? katanaSide : -1;
        }
        if (grabsys::Rigid(sheathFrame) && !draw.scabbardDropped) {
            const bool inLeft = draw.hold[0] && katanaSide == 1;
            items[grabsys::kScabbard] = grabsys::Scabbard(
                sheathFrame, inLeft ? grabsys::State::Held : grabsys::State::InSlot, reaches);
            items[grabsys::kScabbard].heldBy = inLeft ? 0 : -1;
        }
    }
    // The tanto and its sheath (DriveTanto).
    if (tanto.known && grabsys::Rigid(tanto.sheath)) {
        float tantoFrame[16];
        std::memcpy(tantoFrame, tanto.sheath, sizeof(tantoFrame));
        grabsys::State state = tanto.tantoStored ? grabsys::State::InSlot : grabsys::State::Absent;
        if (tanto.tantoSide >= 0) {
            std::lock_guard pose(g_tantoPoseMutex);
            if (g_tantoHeldKnown && grabsys::Rigid(g_tantoHeld)) {
                std::memcpy(tantoFrame, g_tantoHeld, sizeof(tantoFrame));
                state = grabsys::State::Held;
            }
        }
        items[grabsys::kTanto] =
            grabsys::Tanto(tantoFrame, state, tanto.handle, tanto.crouched, reaches);
        items[grabsys::kTanto].heldBy = state == grabsys::State::Held ? tanto.tantoSide : -1;
        const grabsys::State sheath = tanto.sheathSide >= 0 ? grabsys::State::Held
                                      : tanto.sheathOnBody ? grabsys::State::InSlot
                                                           : grabsys::State::Absent;
        items[grabsys::kSheath] = grabsys::Sheath(tanto.sheath, sheath, tanto.length, reaches);
        items[grabsys::kSheath].heldBy = tanto.sheathSide;
    }
    // The bow on his back (the game shows it only in the left hand: an engine limit, declared
    // on the item) and the quiver (MeasureBowReach).
    if (places.bowTick != 0 && now - places.bowTick <= 200) {
        float at[16];
        std::memcpy(at, identity, sizeof(at));
        if (places.bow) {
            std::memcpy(at + 12, places.bowAt, 3 * sizeof(float));
            const bool out = BowOnHand();
            items[grabsys::kBow] = grabsys::AtPlace(
                grabsys::kBow, at, out ? grabsys::State::Held : grabsys::State::InSlot,
                grabsys::Body::Back, reaches.bow, 1.0f / 3.0f, grabsys::kLeftHand);
            items[grabsys::kBow].heldBy = out ? 0 : -1;
        }
        if (places.quiver) {
            std::memcpy(at + 12, places.quiverAt, 3 * sizeof(float));
            items[grabsys::kQuiver] = grabsys::AtPlace(grabsys::kQuiver, at, grabsys::State::InSlot,
                                                       grabsys::Body::Hips, reaches.quiver, 0.0f);
        }
    }
    // The gadgets (MeasureGadgets): each at its place, the kunai along the left forearm.
    if (places.gadgetTick != 0 && now - places.gadgetTick <= 200) {
        const tg::Item heldNow[2] = {xr::GadgetHeld(0), xr::GadgetHeld(1)};
        for (int i = 0; i < tg::kItems; ++i) {
            const tg::Item item = tg::kPlaces[i].item;
            const int id = GrabGadgetId(item);
            if (id < 0) {
                continue;
            }
            const int heldBy = heldNow[0] == item ? 0 : heldNow[1] == item ? 1 : -1;
            if (!places.gadget[i] && heldBy < 0) {
                continue;
            }
            const grabsys::Body body = tg::kPlaces[i].anchor == tg::Anchor::Wrist
                                           ? grabsys::Body::LeftForearm
                                       : tg::kPlaces[i].anchor == tg::Anchor::Chest
                                           ? grabsys::Body::Chest
                                           : grabsys::Body::Belt;
            const float reach = reaches.gadget + (item == tg::Item::Gourd ? tg::kGourdExtraCm : 0.0f);
            items[id] = grabsys::AtPlace(id, identity,
                                         heldBy >= 0 ? grabsys::State::Held : grabsys::State::InSlot,
                                         body, reach, 0.5f, grabsys::kEitherHand, places.from[i],
                                         places.to[i]);
            items[id].heldBy = heldBy;
        }
    }
    // The hands, each from its own grip.
    grabsys::Hand hands[2];
    for (int side = 0; side < 2; ++side) {
        hands[side].side = side;
        float joint[16], frame[16];
        if (!tracked[side] || !dualwield::HandJoint(side, targets[side], joint) ||
            !dualwield::GripFrame(side, joint, 0.0f, frame)) {
            lastKnown[side] = false;
            continue;
        }
        const float middle[3] = {0.0f, 0.0f, hilt::Middle(0.0f)};
        float fist[3];
        nativedraw::ToModel(middle, frame, fist);
        grabsys::MakeHand(side, fist, frame + 8, targets[side].wrist, &hands[side]);
        hands[side].holding = holds[side];
        hands[side].speed =
            lastKnown[side] && dt > 0.0f && dt < 0.5f
                ? std::hypot(fist[0] - lastAt[side][0], fist[1] - lastAt[side][1],
                             fist[2] - lastAt[side][2]) / dt
                : 0.0f;
        std::memcpy(lastAt[side], fist, sizeof(lastAt[side]));
        lastKnown[side] = hands[side].tracked;
    }
    // The hover, for the old paths' picks of the next image (phase 3).
    uint32_t modelled = 0;
    for (int i = 0; i < grabsys::kItemCount; ++i) {
        modelled |= items[i].state != grabsys::State::Absent ? 1u << i : 0u;
    }
    for (int side = 0; side < 2; ++side) {
        const grabsys::Candidate& c =
            hovers[side].Update(hands[side], items, grabsys::kItemCount, cfg.weights, now);
        const int hover = c.valid() ? items[c.item].id : -1;
        g_grabHover[side].store(hover, std::memory_order_relaxed);
        if (cfg.select && hover != saidHover[side]) {
            if (hover >= 0) {
                Log("grab: the %s hand hovers the %s's %s (score %.2f, %.0f cm, along %.2f, "
                    "facing %.2f)",
                    grabsys::SideName(side), grabsys::ItemName(hover),
                    items[c.item].handles[c.handle].name, c.score, c.m.distance, c.m.along,
                    c.m.facing);
            } else {
                Log("grab: the %s hand hovers nothing", grabsys::SideName(side));
            }
        }
        saidHover[side] = hover;
    }
    g_grabModelled.store(modelled, std::memory_order_relaxed);
    g_grabHoverTick.store(now, std::memory_order_relaxed);
    if (!cfg.shadow) {
        return;
    }
    // The shadow: one line per press.
    for (int side = 0; side < 2; ++side) {
        grabsys::PressReport report;
        if (!watches[side].Update(xr::GripHeld(side), holds[side], hands[side], items,
                                  grabsys::kItemCount, hovers[side], now, 400, &report)) {
            continue;
        }
        char line[640];
        grabsys::Describe(report, cfg.weights, line, sizeof(line));
        Log("grab shadow: %s", line);
        ++presses;
        if (!report.compared) {
            ++skipped;
        } else if (report.agree()) {
            ++agreed;
        } else {
            ++disagreed;
        }
        if (presses % 20 == 0) {
            Log("grab shadow: %d presses: %d agree, %d DISAGREE, %d not compared%s", presses,
                agreed, disagreed, skipped,
                cfg.select ? " (the selection is ON: the old paths take only the hover)" : "");
        }
    }
}

// A held scabbard as a weapon (Scabbard.h, scabbard.txt): the katana's in the left hand, or
// the tanto's sheath, its ends in the world for RealHit's blocks and blunt hits. `root` is
// Jin's, `scabbard` joint 592 as the game had it.
void FeedScabbard(const float root[16], const float scabbard[16],
                  const nativedraw::SwordDraw::Output& draw) {
    realhit::ScabbardFeed feed;
    {
        std::lock_guard lock(g_scabbardMutex);
        feed.config = g_scabbardConfig;
    }
    float model[16]{};
    float from = 0.0f, to = 0.0f;
    if (draw.hold[0] && !draw.scabbardDropped && nativesword::Rigid(scabbard)) {
        nativedraw::Compose(draw.scabbard, scabbard, model);
        feed.held = nativesword::Rigid(model);
        feed.kind = scabbard::Kind::Katana;
        from = scabbard::kKatanaFrom;
        to = scabbard::kKatanaTo;
    } else {
        TantoPose p;
        {
            std::lock_guard pose(g_tantoPoseMutex);
            p = g_tantoPose;
        }
        if (p.sheathHeld && p.tick && GetTickCount64() - p.tick <= 100 &&
            nativesword::Rigid(p.sheath)) {
            std::memcpy(model, p.sheath, sizeof(model));
            feed.held = true;
            feed.kind = scabbard::Kind::Tanto;
            from = 0.0f;
            to = p.length + scabbard::kTantoMore;
        }
    }
    if (feed.held) {
        const float a[3] = {0.0f, 0.0f, from}, b[3] = {0.0f, 0.0f, to};
        float am[3], bm[3];
        nativedraw::ToModel(a, model, am);
        nativedraw::ToModel(b, model, bm);
        nativedraw::ToModel(am, root, feed.from);
        nativedraw::ToModel(bm, root, feed.to);
    }
    realhit::SetScabbard(feed);
}

bool BowOut(bool onHand);  // vr_bow.txt: the bow is out, on joint 639

// bow_nock.txt's anim (BowAnim.h; the owner after bout 197: "let the game animate more"):
// while an arrow is nocked or drawn, and through the game's release after a shot, Jin's arms
// are mostly the game's own aim and draw, turned onto the player's line. `player` the hands
// from the controllers (his model space), `own` whether both arms are the player's now (not in
// a game's move). Returns the game's share used, with the hands to pose in `out`; 0 leaves
// `out` alone (the player's hands, as before). Once a second while the bow is out: the share
// and the draw.
float BowAnimArms(uintptr_t joints, uint32_t count, const nativearms::HandTarget player[2],
                  const bool valid[2], bool own, nativearms::HandTarget out[2]) {
    static std::mutex mutex;
    static bowanim::Ramp ramp;
    static LARGE_INTEGER last{};
    static uint64_t looseTick = 0, logTick = 0;
    static bool wasDrawn = false;
    static uint32_t refused = 0;
    std::lock_guard lock(mutex);
    LARGE_INTEGER time{}, frequency{};
    QueryPerformanceCounter(&time);
    QueryPerformanceFrequency(&frequency);
    const float dt = last.QuadPart != 0
                         ? static_cast<float>(static_cast<double>(time.QuadPart - last.QuadPart) /
                                              static_cast<double>(frequency.QuadPart))
                         : 0.0f;
    last = time;
    const uint64_t now = GetTickCount64();
    const vrbow::Config config = xr::BowConfig();
    const bownock::Config nock = xr::BowGripConfig().nock;
    uint64_t tick = 0;
    const vrbow::DrawOutput draw = xr::BowDraw(&tick);
    const bool fresh = tick != 0 && now - tick <= 200;
    const bool bowOut = config.on && BowOut(BowOnHand());
    const vrbow::Stage stage = fresh && bowOut ? draw.stage : vrbow::Stage::Idle;
    const bool drawn = stage == vrbow::Stage::Drawing || stage == vrbow::Stage::Full;
    if (wasDrawn && !drawn) {
        looseTick = now;  // a shot (or the bow put away): the game's release plays
    }
    wasDrawn = drawn;
    const bool releasing = looseTick != 0 && now - looseTick < bowanim::kReleaseMs;
    const bool wanted = bowOut && own && valid[0] && valid[1] &&
                        bowanim::Wanted(stage, fresh && draw.arrow, releasing);
    const float ramped = ramp.Update(wanted, dt);
    float share = bowanim::GameShare(nock.anim, ramped);
    float angle = 0.0f;
    bool aligned = false;
    if (share > 0.0f && own && valid[0] && valid[1]) {
        float hands[2][16]{}, uppers[2][16]{};
        bool read = true;
        for (int side = 0; side < 2 && read; ++side) {
            const nativearms::ArmJoints& arm = nativearms::kArms[side];
            read = count > arm.last && ReadFloats(joints + arm.hand * 0x40, hands[side], 16) &&
                   ReadFloats(joints + arm.upper * 0x40, uppers[side], 16) &&
                   nativesword::Rigid(hands[side]);
        }
        if (read) {
            const nativearms::HandTarget game[2] = {bowanim::FromHand(hands[0], 0),
                                                    bowanim::FromHand(hands[1], 1)};
            float pivot[3];
            for (int k = 0; k < 3; ++k) {
                pivot[k] = 0.5f * (uppers[0][12 + k] + uppers[1][12 + k]);  // his shoulders
            }
            aligned = bowanim::Hands(game, player, pivot, share, out, &angle);
        }
        refused += aligned ? 0 : 1;
    }
    if (!aligned) {
        share = 0.0f;
    }
    g_bowAnimShare.store(share, std::memory_order_relaxed);
    if (bowOut && stage != vrbow::Stage::Idle && now - logTick >= 1000) {
        logTick = now;
        Log("bow: anim: the game's share of the arms %.2f (bow_nock.txt anim %.2f, %.0f%% "
            "in)%s; %s%s, drawn %.0f cm (RT from %.0f, full at %.0f), tension %.2f; the game's "
            "line turned %.1f deg onto the hands'%s",
            share, nock.anim, ramped * 100.0f,
            wanted ? "" : " (not wanted now: the player's arms)",
            vrbow::StageName(stage), releasing ? " (the game's release)" : "",
            draw.apart * 100.0f, config.drawStart * 100.0f, config.fullDraw * 100.0f,
            draw.tension, angle / bowanim::kDegree,
            refused > 0 ? " (the game's hands could not be turned onto it in some images)" : "");
        refused = 0;
    }
    return share;
}

nativedraw::SwordDraw::Output PoseJinArms(uintptr_t job, uintptr_t joints, uint32_t count,
                                          const HandFrame& frame,
                                          const nativesword::Before& before, float scabbard[16],
                                          LateArm* late) {
    float world[16]{};  // Jin's root: rows forward, left, up, position
    if (!frame.tick || GetTickCount64() - frame.tick > 100 || !ReadFloats(job, world, 16)) {
        return {};
    }
    for (int row = 0; row < 3; ++row) {
        const float* axis = world + row * 4;
        if (!(std::fabs(nativearms::Dot(axis, axis) - 1.0f) < 0.02f)) {
            return {};  // not the rigid root matrix this conversion needs
        }
    }
    // Directions from game space to Jin's root frame.
    const auto toModel = [&world](const float v[3], float out[3]) {
        for (int row = 0; row < 3; ++row) {
            out[row] = nativearms::Dot(v, world + row * 4);
        }
    };
    // Read after the spine is posed, so the elbows follow the chest that is drawn.
    float chest[(nativespine::kChest + 1) * 16]{};
    nativespine::Torso torso;
    if (!ReadFloats(joints, chest, (nativespine::kChest + 1) * 16) ||
        !nativespine::ReadTorso(chest, nativespine::kChest + 1, &torso)) {
        return {};
    }
    const float control = g_control.load(std::memory_order_relaxed);
    // The one-hand guard (NativeArms.h LeftArmKeep): in a pair the left arm stays the
    // player's unless his left hand held the hilt.
    float leftControl = control;
    {
        static std::mutex keepMutex;
        static nativearms::LeftArmKeep keep;
        static LARGE_INTEGER keepTime{};
        static int kept = 0;
        std::lock_guard lock(keepMutex);
        LARGE_INTEGER time{}, frequency{};
        QueryPerformanceCounter(&time);
        QueryPerformanceFrequency(&frequency);
        const float dt =
            keepTime.QuadPart != 0
                ? static_cast<float>(static_cast<double>(time.QuadPart - keepTime.QuadPart) /
                                     static_cast<double>(frequency.QuadPart))
                : 0.0f;
        keepTime = time;
        const bool pairHolds = arbiter::CurrentOwner() == arbiter::Owner::Pair;
        leftControl = keep.Update(control, pairHolds,
                                  g_leftOnHilt.load(std::memory_order_relaxed),
                                  dt > 0.0f && dt < 0.5f ? dt : 0.0f);
        const int state = !pairHolds ? 0 : keep.twoHands() ? 2 : 1;
        if (state != kept) {
            kept = state;
            Log("arms: %s",
                state == 1   ? "a pair has his body: the left arm stays the player's (one hand on "
                               "the sword)"
                : state == 2 ? "a pair has his body: both arms are the game's (both hands on "
                               "the hilt)"
                             : "the pair let go: the arms are as before");
        }
    }
    g_leftControl.store(leftControl, std::memory_order_relaxed);
    if (!(control > 0.0f) && !(leftControl > 0.0f)) {
        // Mushin's focus goes on without the hands (MushinGame.h Drive): its sound and hits.
        mushin::Drive(g_mainImageBase, mushin::Hands{});
        return {};  // climbing or rolling: the game has his arms
    }
    ProbeReinJoints(joints, count, false);  // bout 139
    nativearms::HandTarget targets[2]{};
    float wrists[2][3]{};
    bool tracked[2] = {};
    int posed[2] = {0, 0};
    float error[2] = {0.0f, 0.0f};
    float lift[2] = {0.0f, 0.0f};
    float gripsAt[2][3]{};  // the controllers' grips, for the gadgets
    for (int side = 0; side < 2; ++side) {
        if (!frame.valid[side]) {
            continue;
        }
        float stage[3], game[3], turned[3], grip[3];
        for (int i = 0; i < 3; ++i) {
            stage[i] = frame.position[side][i] - frame.recenter[i];
        }
        cameramath::StageToGame(stage, game);
        cameramath::Yaw(frame.turn, game, turned);
        for (int i = 0; i < 3; ++i) {
            turned[i] = frame.eyeFromRoot[i] + turned[i] * 100.0f;  // from Jin's root
        }
        toModel(turned, grip);
        std::memcpy(gripsAt[side], grip, sizeof(grip));
        float axes[3][3];
        for (int axis = 0; axis < 3; ++axis) {
            float unit[3] = {0.0f, 0.0f, 0.0f};
            unit[axis] = 1.0f;
            cameramath::Rotate(frame.orientation[side], unit, stage);
            cameramath::StageToGame(stage, game);
            cameramath::Yaw(frame.turn, game, turned);
            toModel(turned, axes[axis]);
        }
        targets[side] = nativearms::TargetFromGrip(
            side, grip, axes[0], axes[1], axes[2],
            g_palmLength.load(std::memory_order_relaxed),
            g_palmDepth.load(std::memory_order_relaxed));
        {
            std::lock_guard palm(g_grabMutex);  // for the grabs (GrabChoice.h)
            grab::PalmOf(side, axes[0], g_palm[side]);
            std::memcpy(g_fingersWay[side], targets[side].fingers, sizeof(g_fingersWay[side]));
            g_palmTick[side] = GetTickCount64();
        }
        std::memcpy(wrists[side], targets[side].wrist, sizeof(wrists[side]));
        // Not while the game has some of his arms.
        tracked[side] = (side == 0 ? leftControl : control) >= 1.0f;
    }
    DualWieldHands(targets, tracked);  // dual_wield.txt: the hands' joints, and the flip
    if (!(control > 0.0f)) {
        // A pair has his body, the right arm too, and the sword: only the player's left arm
        // is posed (LeftArmKeep), on the game's torso. Nothing else of the draw or the
        // hands' touches runs, as before.
        if (frame.valid[0]) {
            float error = 0.0f, lift = 0.0f;
            PoseOneArm(joints, count, 0, leftControl, torso, targets[0], &error, &lift);
        }
        mushin::Drive(g_mainImageBase, mushin::Hands{});  // the focus goes on (see above)
        return {};
    }
    // The left hand as it will be drawn, like joint 513: X along the fingers, Z away from
    // the thumb.
    float leftHand[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    {
        const nativearms::HandTarget& left = targets[0];
        float x[3] = {left.fingers[0], left.fingers[1], left.fingers[2]};
        float z[3], y[3];
        const float along = nativearms::Dot(left.thumb, x);
        for (int i = 0; i < 3; ++i) {
            z[i] = -(left.thumb[i] - x[i] * along);
        }
        if (tracked[0] && nativearms::Normalize(x) && nativearms::Normalize(z)) {
            nativearms::Cross(z, x, y);
            for (int i = 0; i < 3; ++i) {
                leftHand[i] = x[i];
                leftHand[4 + i] = y[i];
                leftHand[8 + i] = z[i];
                leftHand[12 + i] = left.wrist[i];
            }
        } else {
            tracked[0] = false;
        }
    }
    const nativedraw::SwordDraw::Output draw =
        DriveDraw(joints, world, wrists, leftHand, tracked, scabbard);
    {
        // The katana's grip as its hilt is taken in the scabbard (dual_wield.txt, DualWield.h):
        // by how the hand lies along it, by either hand (the left's default is reverse). A
        // pick-up, a catch and a pass decide theirs in DriveDraw.
        static bool holdWas = false;
        const bool fromScabbard = draw.state != nativedraw::State::Held &&
                                  draw.state != nativedraw::State::Sliding &&
                                  draw.state != nativedraw::State::Dropped &&
                                  draw.state != nativedraw::State::Unknown;
        if (draw.hold[1] && !holdWas && fromScabbard && nativesword::Rigid(scabbard)) {
            float model[16];
            nativedraw::Compose(draw.sword, scabbard, model);
            const int side = g_katanaSide.load(std::memory_order_relaxed);
            // The left hand's place on the hilt was found from its fist (DriveDraw); the
            // right's from its wrist, as always.
            const float slide = side == 0 ? g_hiltSlide.load(std::memory_order_relaxed)
                                          : hilt::SlideFor(draw.grab);
            g_katanaWay.store(static_cast<int>(GripAtTake(heldblade::Kind::Katana, side, model,
                                                          slide, "drawn from its scabbard")),
                              std::memory_order_relaxed);
        }
        holdWas = draw.hold[1];
    }
    DriveTanto(joints, count, world, wrists, tracked, draw, leftHand);  // tanto.txt (Tanto.h)
    FeedScabbard(world, scabbard, draw);  // scabbard.txt: a held one blocks and hits
    {
        float eye[3];  // the view, in his model space
        toModel(frame.eyeFromRoot, eye);
        // The bow's and the quivers' spots hang on the same anchors as the gadgets.
        // The left elbow as the mod last posed it (PoseArmSafely; the last image's: the arms
        // are posed after this), so the forearm's things lie along it.
        float elbowAt[3];
        bool elbowRead = false;
        {
            std::lock_guard lock(g_leftElbowMutex);
            elbowRead = g_leftElbowTick != 0 && GetTickCount64() - g_leftElbowTick < 200;
            std::memcpy(elbowAt, g_leftElbow, sizeof(elbowAt));
        }
        elbowRead = elbowRead && std::isfinite(elbowAt[0]) && std::isfinite(elbowAt[1]) &&
                    std::isfinite(elbowAt[2]);
        const float* elbow = elbowRead ? elbowAt : nullptr;
        const torsogadgets::Body body = BodyAnchors(chest, torso, leftHand, tracked[0], elbow);
        MeasureBowReach(world, wrists, gripsAt, frame.valid, body, eye, draw);  // vr_bow.txt, the grips
        // His neck base (joint 12) for the collar's cap (collar.txt, CollarCap.h).
        float neckJoint[16]{};
        const bool neckRead =
            count > nativespine::kNeckBase &&
            ReadFloats(joints + nativespine::kNeckBase * 0x40, neckJoint, 16) &&
            std::isfinite(neckJoint[12]) && std::isfinite(neckJoint[13]) &&
            std::isfinite(neckJoint[14]);
        MeasureGadgets(chest, torso, gripsAt, frame.valid, leftHand, tracked[0], eye, draw,
                       world, targets, tracked, elbow,
                       neckRead ? neckJoint + 12 : nullptr);  // torso_gadgets.txt
        MeasureReins(world, chest, gripsAt, frame.valid);  // reins.txt
    }
    GrabShadow(targets, tracked, draw, scabbard);  // grab_system.txt (Grab.h): hover and shadow
    // With the sword in his hand, the left arm waits for it. A held scabbard needs it now.
    // Not with the katana in the left hand itself (dual_wield.txt): no second hand on it then.
    const int katanaSide = g_katanaSide.load(std::memory_order_relaxed);
    const int tantoSide = g_tantoSide.load(std::memory_order_relaxed);
    late->waits = g_anchors.load(std::memory_order_relaxed) && !draw.hold[0] && katanaSide == 1 &&
                  (draw.state == nativedraw::State::Held ||
                   g_leftShare.load(std::memory_order_relaxed) > 0.0f);
    // A grip that holds the reins holds nothing else (Reins.h), so its hand goes to them.
    const ReinHands rein = HoldReins(world, before, gripsAt, frame.valid);
    late->rein = rein.weight[0];
    // With the reins following his hands (ReinFollow.h): his fists, for the horse's rein ends.
    const bool reinsFollow = g_reinsFollow.load(std::memory_order_relaxed);
    float fists[2][3] = {{NAN, NAN, NAN}, {NAN, NAN, NAN}};
    float fistWeight[2] = {0.0f, 0.0f};
    // bow_nock.txt's anim: with an arrow on the string, the game's own aim and draw (BowAnim.h).
    // Before the loop, so that both hands are read as the game posed them.
    // The draw hand hooked on the string (ArrowHand.h): the player's share of it points along
    // the arrow, at the rest, so the wrist is straight; the game's share stays the game's.
    nativearms::HandTarget players[2] = {targets[0], targets[1]};
    const float hooked = g_arrowHooked.load(std::memory_order_relaxed);
    if (hooked > 0.0f && frame.valid[0] && frame.valid[1]) {
        float rest[3];
        arrowhand::RestGuess(targets[0], rest);
        players[1] = arrowhand::Straighten(targets[1], rest, hooked);
    }
    nativearms::HandTarget bowHands[2]{};
    const float bowShare = BowAnimArms(joints, count, players, frame.valid,
                                       control >= 1.0f && leftControl >= 1.0f, bowHands);
    // The blade that stops at walls and Jin and is pushed (HeldBlade.h): the first blade
    // (dual_wield.txt, DualWield.h FirstBlade: the katana if it is in a hand, else the tanto),
    // in the hand that holds it. One blade has them.
    const bool katanaInHand = draw.state == nativedraw::State::Held && !(draw.place > 0.0f);
    float tantoSheath[16]{};
    bool tantoMouth = false;
    heldblade::Spec tantoBlade;
    const bool tantoInHand = TantoHeldNow(&tantoBlade, tantoSheath, &tantoMouth);
    const dualwield::First first = dualwield::FirstBlade(katanaInHand, tantoInHand);
    const int bladeSide = first == dualwield::First::Tanto ? tantoSide
                          : first == dualwield::First::Katana ? katanaSide
                                                              : katanaSide;
    for (int side = 0; side < 2; ++side) {
        if (!frame.valid[side]) {
            continue;
        }
        nativearms::HandTarget target = players[side];
        if (bowShare > 0.0f) {
            target = bowHands[side];
        }
        if (side == 0 && katanaSide == 1 && draw.leftShare > 0.0f && nativesword::Rigid(scabbard)) {
            float hand[16];  // on the scabbard, or on its way back from it
            nativedraw::Compose(draw.leftHand, scabbard, hand);
            nativearms::HandTarget grip{};
            for (int k = 0; k < 3; ++k) {
                grip.wrist[k] = hand[12 + k];
                grip.fingers[k] = hand[k];
                grip.thumb[k] = -hand[8 + k];
            }
            hilt::Glide(grip, draw.leftShare, &target);
        }
        if (rein.weight[side] > 0.0f && reinsFollow) {
            // His hand stays with the player's, only kept within reach of the rein's rest
            // place, and the rein's end comes to his fist (PinReinsToHands).
            const nativearms::HandTarget follow =
                reinfollow::Follow(target, rein.grip[side], reinfollow::Reach());
            hilt::Glide(follow, rein.weight[side], &target);
            reinanchor::Fist(side, target, fists[side]);
            fistWeight[side] = rein.weight[side];
        } else if (rein.weight[side] > 0.0f) {
            hilt::Glide(rein.grip[side], rein.weight[side], &target);  // on the saddle
        }
        if (side == 0 && late->waits) {
            late->seen = true;
            late->real = targets[0];
            late->control = leftControl;
            std::memcpy(late->world, world, sizeof(late->world));
            late->torso = torso;
            late->target = target;
            posed[0] = 2;  // later
            continue;
        }
        bool anchored = false;
        if (side == katanaSide) {
            // The last grip is kept while it lets go, after the sword has left it.
            static std::mutex gripMutex;
            static nativearms::HandTarget grip;  // in the scabbard's space
            static bool known = false;
            std::lock_guard lock(gripMutex);
            const bool held = draw.state == nativedraw::State::Held;
            const float share = hilt::HandShare(held, draw.place, draw.weight);
            if (!g_anchors.load(std::memory_order_relaxed) || !(share > 0.0f)) {
                known = false;
            } else if (draw.hold[1] || (held && known)) {
                // Its way (dual_wield.txt): reverse, the hand turned round on the hilt.
                heldblade::Spec spec = KatanaSpec();
                if (katanaSide != 0) {  // the left hand's place is g_hiltSlide's (DriveDraw)
                    spec.slide = hilt::SlideFor(draw.grab);
                }
                known = heldblade::HandFor(spec, draw.sword, &grip);
            }
            nativearms::HandTarget model{};
            if (known && nativesword::Rigid(scabbard)) {
                nativedraw::ToModel(grip.wrist, scabbard, model.wrist);
                for (int k = 0; k < 3; ++k) {
                    for (int row = 0; row < 3; ++row) {
                        model.fingers[k] += grip.fingers[row] * scabbard[row * 4 + k];
                        model.thumb[k] += grip.thumb[row] * scabbard[row * 4 + k];
                    }
                }
                hilt::Glide(model, share, &target);
                anchored = true;
            }
        }
        if (side == katanaSide && !anchored && draw.weight > 0.0f) {  // keeps his hand on the handle
            float held[3];
            nativedraw::ToModel(draw.anchor, scabbard, held);
            for (int i = 0; i < 3; ++i) {
                target.wrist[i] += (held[i] - target.wrist[i]) * draw.weight;
            }
        }
        // The same on the tanto's handle while it slides (tanto.txt; bout 152: "my hand slid
        // right through it"). The katana's hand is never on it then.
        if (side == tantoSide && !anchored && !(side == katanaSide && draw.weight > 0.0f) &&
            g_anchors.load(std::memory_order_relaxed)) {
            nativearms::HandTarget onTanto{};
            float share = 0.0f;
            if (TantoHandle(&onTanto, &share)) {
                hilt::Glide(onTanto, share, &target);
                anchored = true;
            }
        }
        float swordBuzz = 0.0f;
        // The blade in the right hand (HeldBlade.h): the katana, or the tanto all the way in
        // the hand in its reverse grip (tanto.txt). The same stops, push and weight for both.
        heldblade::Spec handBlade = KatanaSpec();
        const bool tantoHeld = side == bladeSide && first == dualwield::First::Tanto;
        if (tantoHeld) {
            handBlade = tantoBlade;
        }
        const bool katanaHeld = side == bladeSide && first == dualwield::First::Katana;
        // recoil.txt: the hand that holds the drawn blade goes back with its push, and the
        // blade with it. Not while the game has his arms, or in its finisher or counter.
        if (side == bladeSide && (katanaHeld || tantoHeld) &&
            control >= 1.0f && blockhit::RecoilOn() && !realhit::Finishing()) {
            float shift[3];
            if (RecoilShift(shift)) {
                toModel(shift, late->recoil);
                for (int k = 0; k < 3; ++k) {
                    target.wrist[k] += late->recoil[k];
                }
            }
        }
        // The sword in his right hand stops at solid things, and the hand goes with it. Not
        // in the game's finishers and counters, climbs and rolls (it has his body then), and
        // not while it is pulled to the hand or about to go in the scabbard.
        if (side == bladeSide) {
            bool pulled = false;
            {
                std::lock_guard blade(g_bladeMutex);
                pulled = g_forcePull.active();
            }
            const bool held = katanaHeld || tantoHeld;
            const char* why = realhit::Finishing()  ? "a finisher"
                              : control < 1.0f      ? "the game has his arms"
                              : realhit::JinIsDead() ? "Jin is dead"
                              : tantoHeld && tantoMouth ? "at the tanto's sheath"
                              : !tantoHeld && pulled ? "pulled to the hand"
                              : !tantoHeld && draw.nearMouth ? "at the scabbard"
                                                    : nullptr;
            // The blade stops at Jin himself first, and not in the game's own moves either.
            const bool gameMove = realhit::Finishing() || control < 1.0f || HeroInFinisher();
            SheathColliders sheaths;
            if (!draw.scabbardDropped && nativesword::Rigid(scabbard)) {
                nativedraw::Compose(draw.scabbard, scabbard, sheaths.katanaPose);
                sheaths.katana = nativesword::Rigid(sheaths.katanaPose);
            }
            TantoColliders(&sheaths, tantoHeld);
            const float bodyBuzz = StopSwordAtBody(
                joints, chest, torso, scabbard, held,
                why ? why : gameMove ? "one of the game's moves" : nullptr, !gameMove, handBlade,
                tantoHeld ? tantoSheath : nullptr, sheaths, &target);
            swordBuzz = std::fmax(TouchSword(world, held, why, handBlade, &target), bodyBuzz);
        }
        // Only the drawn hand stops. The sword has used the player's own above. A hand on
        // the reins stays on them.
        const float armControl = side == 0 ? leftControl : control;
        const float onHandle = side == katanaSide ? (anchored ? 1.0f : draw.weight)
                               : side == 0        ? draw.leftShare
                               : anchored         ? 1.0f
                                                  : 0.0f;
        const float selfBuzz = StopAtSelf(side, joints, armControl,
                                          std::fmax(onHandle, rein.weight[side]), &target);
        const float buzz = TouchHand(side, world, armControl >= 1.0f &&
                                   !(side == 0 && katanaSide == 1 && draw.hold[0]) &&
                                   !(anchored || (side == katanaSide && draw.weight > 0.0f)) &&
                                   !(rein.weight[side] > 0.0f), &target);
        FeelTouch(side, selfBuzz, std::fmax(buzz, swordBuzz));
        posed[side] = PoseOneArm(joints, count, side, armControl, torso, target, &error[side],
                                 &lift[side])
                          ? 1
                          : 0;
    }
    {
        std::lock_guard lock(g_reinFistMutex);
        std::memcpy(g_reinFist, fists, sizeof(fists));
        std::memcpy(g_reinFistWeight, fistWeight, sizeof(fistWeight));
        g_reinFistTick = GetTickCount64();
    }
    ProbeReinJoints(joints, count, true);
    ReinBisect(joints, count, false);
    ReinAttachJin(job, joints, count);  // rein_attach_probe.txt

    static std::atomic<uint64_t> lastLog{0};
    const uint64_t now = GetTickCount64();
    uint64_t last = lastLog.load(std::memory_order_relaxed);
    if (now - last >= 1000 && lastLog.compare_exchange_strong(last, now)) {
        LARGE_INTEGER time{};
        LARGE_INTEGER frequency{};
        QueryPerformanceCounter(&time);
        QueryPerformanceFrequency(&frequency);
        const double sinceCamera =
            static_cast<double>(time.QuadPart - g_cameraQpc.load(std::memory_order_relaxed)) *
            1000.0 / static_cast<double>(frequency.QuadPart);
        Log("arms: tracked=%d/%d posed=%d/%d wrist error=%.1f/%.1f cm elbow lift=%.0f/%.0f%%, "
            "%.2f ms after the camera update for eye %d",
            frame.valid[0] ? 1 : 0, frame.valid[1] ? 1 : 0, posed[0], posed[1], error[0],
            error[1], lift[0] * 100.0f, lift[1] * 100.0f, sinceCamera, g_cameraEye.load(std::memory_order_relaxed));
    }
    return draw;
}


// The combat arbiter's 'body:' trace (CombatArbiter.h; the owner, bout 92: "track my position
// to the VRIK body to get an even closer look"). While the game has Jin's body (its move, or a
// pair of ours) and for 0.5 s after, 10 times a second: how far his drawn head and wrists
// (joints 18, 513 and 561, as posed) are from the player's view and wrists (the controllers'
// grips, as PoseJinArms finds the wrists). In his model space, in cm: the same distances as in
// the world of the 'proxyinput: snapshot' lines. The head gap includes the eye's offset from
// his head joint, so the 'owner player' lines after a hold show its resting size. -1: not
// known (a hand not tracked).
void TraceBodyGap(uintptr_t job, uintptr_t joints, uint32_t count, const HandFrame& frame) {
    arbiter::Owner owner = arbiter::Owner::Player;
    if (count <= nativesword::kHands[1] || !arbiter::BodyTraceDue(&owner)) {
        return;
    }
    float world[16]{};  // Jin's root: rows forward, left, up, position
    if (!frame.tick || GetTickCount64() - frame.tick > 100 || !ReadFloats(job, world, 16)) {
        return;
    }
    const auto toModel = [&world](const float v[3], float out[3]) {
        for (int row = 0; row < 3; ++row) {
            out[row] = nativearms::Dot(v, world + row * 4);
        }
    };
    const auto apart = [](const float a[3], const float b[3]) {
        const float d[3] = {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
        return std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    };
    float view[3], head[3];
    toModel(frame.viewFromRoot, view);
    const float headGap =
        ReadFloats(joints + kHeadJoint * 0x40 + 0x30, head, 3) ? apart(view, head) : -1.0f;
    float handGap[2] = {-1.0f, -1.0f};
    for (int side = 0; side < 2; ++side) {
        float wrist[3];
        if (!frame.valid[side] ||
            !ReadFloats(joints + nativesword::kHands[side] * 0x40 + 0x30, wrist, 3)) {
            continue;
        }
        float stage[3], game[3], turned[3], grip[3];
        for (int i = 0; i < 3; ++i) {
            stage[i] = frame.position[side][i] - frame.recenter[i];
        }
        cameramath::StageToGame(stage, game);
        cameramath::Yaw(frame.turn, game, turned);
        for (int i = 0; i < 3; ++i) {
            turned[i] = frame.eyeFromRoot[i] + turned[i] * 100.0f;  // from Jin's root
        }
        toModel(turned, grip);
        float axes[3][3];
        for (int axis = 0; axis < 3; ++axis) {
            float unit[3] = {0.0f, 0.0f, 0.0f};
            unit[axis] = 1.0f;
            cameramath::Rotate(frame.orientation[side], unit, stage);
            cameramath::StageToGame(stage, game);
            cameramath::Yaw(frame.turn, game, turned);
            toModel(turned, axes[axis]);
        }
        const nativearms::HandTarget target = nativearms::TargetFromGrip(
            side, grip, axes[0], axes[1], axes[2], g_palmLength.load(std::memory_order_relaxed),
            g_palmDepth.load(std::memory_order_relaxed));
        handGap[side] = apart(target.wrist, wrist);
    }
    Log("body: owner %s game share %.2f, head gap %.1f cm, left hand gap %.1f cm, right hand gap "
        "%.1f cm (right hand %.0f cm/s)",
        arbiter::OwnerName(owner), 1.0f - g_control.load(std::memory_order_relaxed), headGap,
        handGap[0], handGap[1], arbiter::HandSpeed());
}

// The crouch keeper (game/Sneak.h, docs/SNEAK.md): the game's crouch read from his hips, and B
// pressed when the player crouches for real, stands up again, or when his crouch ended with no
// button. Never in a fight. From PublishHeadOffset, under its lock.
void KeepCrouch(float hipsUp, bool onFoot, float dt) {
    static sneak::CrouchSense sense;
    static sneak::Keeper keeper;
    static int said = -1;
    static bool saidGaveUp = false;
    sneak::Settings settings;
    {
        std::lock_guard lock(g_sneakMutex);
        settings = g_sneak;
    }
    const bool crouched = sense.Update(hipsUp, onFoot, dt);
    // The enemies' noticing (SneakNotice.cpp) is scaled while this reads him crouched.
    sneak::PublishCrouch(crouched && onFoot && sense.known());
    const int now = !sense.known() || !onFoot ? -1 : crouched ? 1 : 0;
    if (now != said && now >= 0) {
        Log("sneak: the game's crouch %s (hips %.0f cm up; crouched at or under %.0f, standing "
            "over %.0f)",
            now ? "ON" : "off", hipsUp, sneak::kCrouchIn, sneak::kCrouchOut);
    }
    said = now;
    const uint64_t button = input::LastStandButton();
    sneak::Input in;
    // Not in a scripted shot, nor for 2 s after one (the game stands him for its scenes).
    const uint64_t scripted = g_scriptedTick.load(std::memory_order_relaxed);
    in.known = sense.known() && onFoot && (scripted == 0 || GetTickCount64() - scripted > 2000);
    in.crouched = crouched;
    in.drop = g_crouchDrop.load(std::memory_order_relaxed);
    in.fight = roommove::GameFight();
    in.sinceButton = button == 0 ? 1e9f : static_cast<float>(GetTickCount64() - button) / 1000.0f;
    const uint64_t crouchButton = input::LastCrouchButton();
    in.sinceCrouchButton =
        crouchButton == 0 ? 1e9f : static_cast<float>(GetTickCount64() - crouchButton) / 1000.0f;
    in.dt = dt;
    const sneak::Why why = keeper.Update(settings, in);
    if (why != sneak::Why::None) {
        input::PressB();
        Log("sneak: B pressed: %s (the player's head %.0f cm down, hips %.0f cm up, try %d)",
            sneak::WhyName(why), in.drop, hipsUp, keeper.tries());
    }
    if (keeper.gaveUp() != saidGaveUp) {
        saidGaveUp = keeper.gaveUp();
        if (saidGaveUp) {
            Log("sneak: %d presses of B did not crouch him: the keeper waits for a crouch that "
                "holds, a button, or the player standing up", sneak::kMostTries);
        }
    }
}

// Publishes where the drawn head is, from his root, for the camera. `joints` is the
// unedited model-space pose, so the body turn is applied here. `job` starts with the
// root matrix.
void PublishHeadOffset(uintptr_t job, uintptr_t joints) {
    float world[16]{};
    float unturned[3]{};
    float hips[3]{};
    if (!ReadFloats(job, world, 16) ||
        !ReadFloats(joints + kHeadJoint * 0x40 + 0x30, unturned, 3) ||
        !ReadFloats(joints + nativelegs::kHips * 0x40 + 0x30, hips, 3)) {
        return;
    }
    float turn = 0.0f;
    if (g_bodyTurn.load(std::memory_order_relaxed) != 0.0f) {
        turn = cameramath::WrapRadians(g_drawnHeading.load(std::memory_order_relaxed) -
                                       std::atan2(world[1], world[0]));
    }
    const float up[3] = {world[2], world[6], world[10]};  // world up in his root frame
    float upright[3];
    nativeposture::UprightHead(hips, unturned, g_upright.load(std::memory_order_relaxed), up,
                               upright);
    float head[3];
    nativeturn::TurnedPoint(hips, upright, turn, head);
    // The eye anchor's head (EyeAnchor.h CrouchHeight): in the game's crouch it follows him
    // down, at most the drop of eye_anchor.txt under his standing head. Set below.
    float follow[3] = {head[0], head[1], head[2]};
    bool gameCrouch = false;
    // The game's crouch (its button) does not take the view down with his head: the player's
    // own head decides (NativePosture.h StandingHead). On foot only. The legacy camera's.
    {
        static std::mutex standingMutex;
        static nativeposture::StandingHead standing;
        static eyeanchor::CrouchLatch crouchLatch;  // the game's crouch, with a gap (EyeAnchor.h)
        static LARGE_INTEGER standingTime{};
        static int said = -1;
        std::lock_guard lock(standingMutex);
        LARGE_INTEGER time{}, frequency{};
        QueryPerformanceCounter(&time);
        QueryPerformanceFrequency(&frequency);
        const float dt = static_cast<float>(static_cast<double>(time.QuadPart - standingTime.QuadPart) /
                                            static_cast<double>(frequency.QuadPart));
        standingTime = time;
        const bool onFoot = HeroRiding() == 0 && !HeroAirborne() && !HeroInFinisher() &&
                            g_control.load(std::memory_order_relaxed) >= 1.0f;
        const float hipsUp = nativearms::Dot(hips, up);
        const float headUp = nativearms::Dot(head, up);
        const float used = standing.Update(hipsUp, headUp, onFoot, dt);
        {
            float drop = eyeanchor::kCrouchDrop;
            {
                std::lock_guard settingsLock(g_anchorSettingsMutex);
                drop = g_anchorSettings.crouchDrop;
            }
            gameCrouch = crouchLatch.Update(hipsUp, onFoot);
            KeepCrouch(hipsUp, onFoot, dt);
            const float followUp =
                gameCrouch ? eyeanchor::CrouchHeight(headUp, hipsUp, standing.standing(),
                                                     standing.known(), onFoot, drop)
                           : headUp;
            if (std::isfinite(followUp) && followUp != headUp) {
                for (int i = 0; i < 3; ++i) {
                    follow[i] += up[i] * (followUp - headUp);
                }
            }
        }
        if (std::isfinite(used) && used != headUp) {
            for (int i = 0; i < 3; ++i) {
                head[i] += up[i] * (used - headUp);
            }
        }
        const int now = standing.crouched() ? 1 : 0;
        if (now != said && g_cameraLegacy.load(std::memory_order_relaxed)) {
            said = now;
            if (now) {
                Log("view: the game crouches Jin (hips %.0f cm up): the view stays at his "
                    "standing height (%.0f cm, his head %.0f cm lower); the player's head "
                    "decides", hipsUp, standing.standing(), standing.standing() - headUp);
            } else {
                Log("view: the view follows his head again (hips %.0f cm up)", hipsUp);
            }
        }
        static int saidAnchor = -1;
        const int crouchNow = gameCrouch ? 1 : 0;
        if (crouchNow != saidAnchor && !g_cameraLegacy.load(std::memory_order_relaxed)) {
            saidAnchor = crouchNow;
            Log("anchor: the game's crouch %s (hips %.0f cm up, head %.0f cm, standing %.0f cm): "
                "the anchor follows his head",
                crouchNow ? "STARTS" : "ends", hipsUp, headUp, standing.standing());
        }
    }
    static std::atomic<uint64_t> lastLog{0};
    const uint64_t logNow = GetTickCount64();
    uint64_t logged = lastLog.load(std::memory_order_relaxed);
    if (turn != 0.0f && logNow - logged >= 1000 &&
        lastLog.compare_exchange_strong(logged, logNow)) {
        Log("head: turn=%.0f deg, hips=(%.1f,%.1f) head unturned=(%.1f,%.1f) "
            "drawn=(%.1f,%.1f) cm, apart %.1f cm",
            turn * 57.2957795f, hips[0], hips[1], unturned[0], unturned[1], head[0],
            head[1], std::hypot(head[0] - unturned[0], head[1] - unturned[1]));
    }
    HeadOffset offset;
    offset.tick = GetTickCount64();
    RawHead raw;
    raw.tick = offset.tick;
    bool rawFine = ReadFloats(joints + kHeadJoint * 0x40, raw.axes, 3) &&
                   ReadFloats(joints + kHeadJoint * 0x40 + 0x10, raw.axes + 3, 3) &&
                   ReadFloats(joints + kHeadJoint * 0x40 + 0x20, raw.axes + 6, 3);
    for (int i = 0; i < 3; ++i) {
        offset.value[i] = head[0] * world[i] + head[1] * world[4 + i] + head[2] * world[8 + i];
        offset.follow[i] =
            follow[0] * world[i] + follow[1] * world[4 + i] + follow[2] * world[8 + i];
        if (!std::isfinite(offset.follow[i])) {
            offset.follow[i] = offset.value[i];
        }
        raw.offset[i] = unturned[0] * world[i] + unturned[1] * world[4 + i] +
                        unturned[2] * world[8 + i];
        rawFine = rawFine && std::isfinite(raw.offset[i]);
        if (!std::isfinite(offset.value[i])) {
            return;
        }
    }
    offset.crouch = gameCrouch;
    std::lock_guard lock(g_headOffsetMutex);
    g_headOffset = offset;
    if (rawFine) {
        g_rawHead = raw;
    }
}

// Logs each change of Jin's rig (HeroRig.h): its joint count and what the mod makes of it.
void NoteHeroRig(uint32_t count, herorig::Verdict verdict) {
    static std::atomic<uint64_t> said{0};
    const uint64_t key = (static_cast<uint64_t>(count) << 8) | static_cast<uint64_t>(verdict);
    if (said.exchange(key, std::memory_order_relaxed) != key) {
        Log("hero: Jin's skeleton has %u joints: %s", count, herorig::VerdictName(verdict));
    }
}

// Whether Jin's newest pose was another rig's whose head the view hangs on (HeroRig.h): only
// the view is his then, none of the mod's body.
bool HeroRigForeign() {
    const uint64_t tick = g_foreignHeadTick.load(std::memory_order_relaxed);
    return tick != 0 && GetTickCount64() - tick <= 250;
}

// Another rig than the grown Jin's (young Jin in the flashback, docs/FLASHBACK.md): if its
// joint 18 is a head, publish it for the camera as PublishHeadOffset does, without the body
// turn, the upright or the crouch, which are made for the grown rig. Nothing is edited.
void PublishForeignHead(uintptr_t job, uintptr_t joints, uint32_t count) {
    float chain[herorig::kChain][3];
    bool read = count >= herorig::kChain && count <= 4096;
    for (uint32_t joint = 0; read && joint < herorig::kChain; ++joint) {
        read = ReadFloats(joints + joint * 0x40 + 0x30, chain[joint], 3);
    }
    const herorig::Verdict verdict = herorig::Check(count, read ? chain : nullptr);
    NoteHeroRig(count, verdict);
    float world[16]{};
    if (verdict != herorig::Verdict::Head || !ReadFloats(job, world, 16)) {
        g_foreignHeadTick.store(0, std::memory_order_relaxed);
        return;
    }
    const float* head = chain[herorig::kHead];
    HeadOffset offset;
    offset.tick = GetTickCount64();
    for (int i = 0; i < 3; ++i) {
        offset.value[i] = head[0] * world[i] + head[1] * world[4 + i] + head[2] * world[8 + i];
        if (!std::isfinite(offset.value[i])) {
            g_foreignHeadTick.store(0, std::memory_order_relaxed);
            return;
        }
        offset.follow[i] = offset.value[i];
    }
    offset.crouch = false;
    {
        std::lock_guard lock(g_headOffsetMutex);
        g_headOffset = offset;  // not g_rawHead: no cutscene in his eyes without a hidden head
    }
    g_foreignHeadTick.store(offset.tick, std::memory_order_relaxed);
}

// The left image's finished pose, reused for the right image of the same pair. Jin and
// his horse have one each.
struct HeldPose {
    const char* name;
    uint64_t tick = 0;
    uintptr_t output = 0;  // which palette it was for
    uint32_t count = 0;
    float root[16] = {};
    float joints[kHeroJoints * 16] = {};
    std::mutex mutex{};
    std::atomic<uint64_t> lastLog{0};
};
HeldPose g_heldJin{"jin"};
HeldPose g_heldHorse{"the horse"};

bool CopyPoseSafely(float* to, const float* from, size_t bytes) {
    __try {
        std::memcpy(to, from, bytes);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool RebaseSafely(const HeldPose& held, const float root[16], float* joints) {
    __try {
        return nativehold::Rebase(held.joints, held.root, root, joints, held.count);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// On foot and on the horse. Both are held while he rides, so they stay together.
bool PairHoldWanted() {
    return g_pairHold.load(std::memory_order_relaxed) && HeroRiding() >= 0;
}

bool HorseHoldWanted() {
    return g_pairHold.load(std::memory_order_relaxed) &&
           g_horseHold.load(std::memory_order_relaxed) && HeroRiding() == 1;
}

// Before a right-eye image: draws him or the horse exactly where the left one did.
// Returns false if there is nothing to reuse, and then the pose is made as usual.
bool ReuseLeftPose(HeldPose& held, uintptr_t job, uintptr_t output, uintptr_t joints,
                   uint32_t count, bool wanted) {
    if (!wanted || !NextImageIsRightEye()) {
        return false;
    }
    float root[16]{};
    if (!ReadFloats(job, root, 16)) {
        return false;
    }
    bool used = false;
    float moved = 0.0f;
    {
        std::lock_guard lock(held.mutex);
        if (!held.tick || GetTickCount64() - held.tick > 50 || held.output != output ||
            held.count != count) {
            return false;
        }
        moved = std::hypot(root[12] - held.root[12], root[13] - held.root[13],
                           root[14] - held.root[14]);
        used = RebaseSafely(held, root, reinterpret_cast<float*>(joints));
        held.tick = 0;  // one right image per left one
    }
    const uint64_t now = GetTickCount64();
    uint64_t logged = held.lastLog.load(std::memory_order_relaxed);
    if (now - logged >= 1000 && held.lastLog.compare_exchange_strong(logged, now)) {
        Log("hold: right eye reused=%d, %s had moved %.1f cm since the left", used ? 1 : 0,
            held.name, moved);
    }
    return used;
}

// After a left-eye pose is finished, with every edit in it.
void KeepLeftPose(HeldPose& held, uintptr_t job, uintptr_t output, uintptr_t joints,
                  uint32_t count, bool wanted) {
    if (g_cameraEye.load(std::memory_order_relaxed) != 1 || !wanted || count > kHeroJoints) {
        return;  // mono, or not the pose for a left image
    }
    std::lock_guard lock(held.mutex);
    held.tick = 0;
    if (ReadFloats(job, held.root, 16) &&
        CopyPoseSafely(held.joints, reinterpret_cast<const float*>(joints),
                       count * 16 * sizeof(float))) {
        held.output = output;
        held.count = count;
        held.tick = GetTickCount64();
    }
}

bool InFirstPersonVr() {
    return g_lockedView.load(std::memory_order_relaxed) &&
           GetTickCount64() - g_lockTick.load(std::memory_order_relaxed) <= 100;
}

bool TurnHorseSafely(float* joints, uint32_t count, float angle, float neck) {
    __try {
        return nativehorse::TurnHorse(joints, count, angle, neck);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool MoveHorseSafely(float* joints, uint32_t count, float x, float y) {
    __try {
        return nativehorse::MoveHorse(joints, count, x, y);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool ReinEndsSafely(const float* joints, uint32_t count, float ends[2][3], float seat[16]) {
    __try {
        if (!reinanchor::Ends(joints, count, ends)) {
            return false;
        }
        std::memcpy(seat, joints + reinanchor::kRider * 16, 16 * sizeof(float));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The bits (joints 46 and 56) in his model space, by the horse's joint 8 (`seat`), and the
// horse's joints that lie on each rein (within 6 cm of the line from its end to its bit), for
// the rein probe (bout 139: which joints carry the rein that is seen).
bool ReinBitsSafely(const float* joints, uint32_t count, const float seat[16], float bits[2][3],
                    int chain[2][24], int links[2]) {
    __try {
        if (count != reinanchor::kHorseJoints) {
            return false;
        }
        for (int side = 0; side < 2; ++side) {
            if (!nativedraw::ToLocal(joints + reinfollow::kBits[side] * 16 + 12, seat,
                                     bits[side])) {
                return false;
            }
            const float* end = joints + reinanchor::kEnds[side] * 16 + 12;
            const float* bit = joints + reinfollow::kBits[side] * 16 + 12;
            links[side] = 0;
            for (uint32_t j = 0; j < count && links[side] < 24; ++j) {
                if (reins::SegmentDistance(joints + j * 16 + 12, end, bit) <= 6.0f) {
                    chain[side][links[side]++] = static_cast<int>(j);
                }
            }
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
// Where the reins' ends are on the drawn horse, in his model space, for his hands on them
// (ReinAnchor.h). After FaceHorse, which turns the drawn horse and him with it.
void NoteReinEnds(uintptr_t job, uintptr_t joints, uint32_t count) {
    if (!g_reinAnchors.load(std::memory_order_relaxed) || HeroRiding() != 1) {
        return;
    }
    float ends[2][3]{}, seat[16]{}, world[16]{};  // world: the horse's root
    if (!ReinEndsSafely(reinterpret_cast<const float*>(joints), count, ends, seat) ||
        !ReadFloats(job, world, 16)) {
        return;
    }
    float bits[2][3]{};
    int chain[2][24]{};
    int links[2] = {0, 0};
    const bool bitsKnown = ReinBitsSafely(reinterpret_cast<const float*>(joints), count, seat,
                                          bits, chain, links);
    static uint64_t probed = 0;
    if (bitsKnown && GetTickCount64() - probed >= 3000) {
        probed = GetTickCount64();
        char list[2][160] = {};
        for (int side = 0; side < 2; ++side) {
            int at = 0;
            for (int i = 0; i < links[side] && at < 150; ++i) {
                at += std::snprintf(list[side] + at, sizeof(list[side]) - at, " %d",
                                    chain[side][i]);
            }
        }
        Log("rein probe: horse joints within 6 cm of the left rein (end 10 to bit 46):%s; of "
            "the right (11 to 56):%s; the bits at %.0f %.0f %.0f and %.0f %.0f %.0f from his "
            "root",
            list[0], list[1], bits[0][0], bits[0][1], bits[0][2], bits[1][0], bits[1][1],
            bits[1][2]);
    }
    static uint64_t placed = 0;
    if (g_reinBisect.load(std::memory_order_relaxed) && GetTickCount64() - placed >= 3000) {
        // Where the rein's joints are (bout 142: 59-90), in his model space like the ends.
        placed = GetTickCount64();
        char text[900] = {};
        int at = 0;
        for (uint32_t j = 59; j <= 90 && j < count && at < 860; ++j) {
            float m[16], local[3];
            if (ReadFloats(joints + static_cast<uintptr_t>(j) * 64, m, 16) &&
                nativedraw::ToLocal(m + 12, seat, local)) {
                at += std::snprintf(text + at, sizeof(text) - at, " %u(%.0f %.0f %.0f)", j,
                                    local[0], local[1], local[2]);
            }
        }
        Log("rein bisect: the horse's joints 59-90 from his root:%s", text);
    }
    std::lock_guard lock(g_reinEndsMutex);
    std::memcpy(g_reinEnds, ends, sizeof(ends));
    g_reinBitsKnown = bitsKnown;
    std::memcpy(g_reinBits, bits, sizeof(bits));
    for (int k = 0; k < 3; ++k) {
        g_reinSeat[k] = world[12 + k] + seat[12] * world[k] + seat[13] * world[4 + k] +
                        seat[14] * world[8 + k];
    }
    g_reinEndsTick = GetTickCount64();
}

int PinEndsSafely(float* joints, uint32_t count, const float ends[2][3], const float weight[2]) {
    __try {
        return reinfollow::PinEnds(joints, count, ends, weight);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

// The reins follow his hands (ReinFollow.h): the drawn horse's rein ends go to his fists, as
// PoseJinArms last posed them. After NoteReinEnds, which keeps where they were at rest.
int RestEndsSafely(float* joints, uint32_t count, const float weight[2]) {
    __try {
        return reinfollow::RestEnds(joints, count, weight);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

void PinReinsToHands(uintptr_t joints, uint32_t count) {
    if (!g_reinsFollow.load(std::memory_order_relaxed) ||
        !g_reinAnchors.load(std::memory_order_relaxed) || HeroRiding() != 1) {
        return;
    }
    float fists[2][3]{}, weight[2]{};
    {
        std::lock_guard lock(g_reinFistMutex);
        if (g_reinFistTick != 0 && GetTickCount64() - g_reinFistTick <= 200) {
            std::memcpy(fists, g_reinFist, sizeof(fists));
            std::memcpy(weight, g_reinFistWeight, sizeof(weight));
        }
    }
    // An end no hand holds lies on the neck (bout 138); a held one goes to its fist.
    const float rest[2] = {1.0f - std::fmin(1.0f, std::fmax(0.0f, weight[0])),
                           1.0f - std::fmin(1.0f, std::fmax(0.0f, weight[1]))};
    const int resting = RestEndsSafely(reinterpret_cast<float*>(joints), count, rest);
    float ends[2][3]{}, share[2]{};
    int moved = 0;
    if (reinfollow::EndTargets(fists, weight, ends, share)) {
        moved = PinEndsSafely(reinterpret_cast<float*>(joints), count, ends, share);
    }    static uint64_t logged = 0;
    const uint64_t now = GetTickCount64();
    if (now - logged >= 2000) {
        logged = now;
        Log("reins: the rein ends follow his hands (%d moved, %d on the neck; left %.0f %.0f %.0f "
            "at %.0f%%, right %.0f %.0f %.0f at %.0f%%, his model cm)",
            moved, resting, ends[0][0], ends[0][1], ends[0][2], share[0] * 100.0f, ends[1][0],
            ends[1][1], ends[1][2], share[1] * 100.0f);
    }
}

// Keeps the drawn horse facing the way it did while it backs up, and on a straight line
// (see NativeHorse.h).
// Only its drawn pose changes.
void FaceHorse(uintptr_t job, uintptr_t joints, uint32_t count) {
    float world[16]{};  // the horse's root: rows forward, left, up, position
    if (count != nativehorse::kJoints || !ReadFloats(job, world, 16)) {
        return;  // another skeleton
    }
    if (!(world[10] > 0.98f)) {
        // A tilted root was not in the recording, so it is drawn as the game has it.
        const float tilted = cameramath::Heading(world, world + 8);
        if (HeroRiding() == 1 && std::isfinite(tilted)) {
            g_horseHeading.store(tilted, std::memory_order_relaxed);
            g_horseHeadingTick.store(GetTickCount64(), std::memory_order_release);
        }
        return;
    }
    const float root = std::atan2(world[1], world[0]);
    float saddle[3]{};  // the point the turn goes around, so the turn does not move it
    if (!ReadFloats(joints + nativehorse::kSaddle * 0x40 + 0x30, saddle, 3)) {
        return;
    }
    const float at[2] = {
        world[12] + saddle[0] * world[0] + saddle[1] * world[4] + saddle[2] * world[8],
        world[13] + saddle[0] * world[1] + saddle[1] * world[5] + saddle[2] * world[9]};
    const int pull = xr::HorsePull();
    float turn = 0.0f;
    float neck = 0.0f;
    float shift[2]{};  // world
    float gameSpeed = 0.0f;
    // Where the player steers. With the left stick alone (RideSteer.h) the stick holds a
    // world heading (RideAim), which is the goal. Without one (a pull past 110 degrees,
    // or ride_steer.txt with a rate of 0) the game takes it from the drawn horse, so the
    // goal is the heading it had when the push began plus the stick's angle; a goal that
    // turned with it would spin the drawn horse round. Otherwise the game takes the stick
    // from the view.
    float goal = NAN;
    float push = 0.0f;
    static std::mutex goalMutex;
    static bool wasPushing = false;
    static float pushFrom = 0.0f;
    std::unique_lock goalLock(goalMutex);
    const bool pushing = xr::PushAngle(&push);
    const uint64_t horseTick = g_horseHeadingTick.load(std::memory_order_acquire);
    const bool horseKnown = horseTick != 0 && GetTickCount64() - horseTick <= 200;
    if (pushing && !wasPushing) {
        pushFrom = horseKnown ? g_horseHeading.load(std::memory_order_relaxed) : root;
    }
    wasPushing = pushing;
    const float from = pushFrom;
    goalLock.unlock();
    float held = 0.0f;
    if (pushing && g_horseByStick.load(std::memory_order_relaxed) && xr::RideHeading(&held)) {
        goal = cameramath::WrapRadians(held);
    } else if (pushing && g_horseByStick.load(std::memory_order_relaxed)) {
        goal = cameramath::WrapRadians(from + push);
    } else if (pushing) {
        std::lock_guard lock(g_handMutex);
        if (GetTickCount64() - g_handFrame.tick <= 200) {
            goal = cameramath::WrapRadians(g_handFrame.gaze + push);
        }
    }
    {
        // Runs once for each left-eye (or mono) image. The right eye reuses its pose.
        static std::mutex mutex;
        static nativehorse::HorseHeading heading;
        static LARGE_INTEGER last{};
        std::lock_guard lock(mutex);
        LARGE_INTEGER time{}, frequency{};
        QueryPerformanceCounter(&time);
        QueryPerformanceFrequency(&frequency);
        const float dt = static_cast<float>(static_cast<double>(time.QuadPart - last.QuadPart) /
                                            static_cast<double>(frequency.QuadPart));
        last = time;
        turn = heading.Update(root,
                              HeroRiding() == 1 && g_horseTurn.load(std::memory_order_relaxed),
                              pull == 2, pull != 0, xr::PlayerPushing(), dt, goal);
        neck = heading.neck();
        if (HeroRiding() == 1 && std::isfinite(turn)) {
            g_horseHeading.store(cameramath::WrapRadians(root + turn),
                                 std::memory_order_relaxed);
            g_horseHeadingTick.store(GetTickCount64(), std::memory_order_release);
        }
        static nativehorse::HorseSpeed speed;
        const bool known = speed.Update(world + 12, dt);
        gameSpeed = speed.speed();
        xr::SetRide(known && HeroRiding() == 1 &&
                        g_horseBack.load(std::memory_order_relaxed),
                    gameSpeed);
        static nativehorse::HorsePath path;
        path.Update(heading.path(),
                    HeroRiding() == 1 && g_horseTurn.load(std::memory_order_relaxed) &&
                        g_horseStraight.load(std::memory_order_relaxed),
                    at, root + turn, dt);
        shift[0] = path.x();
        shift[1] = path.y();
    }
    const bool posed = TurnHorseSafely(reinterpret_cast<float*>(joints), count, turn,
                                       neck);
    const float offset = std::hypot(shift[0], shift[1]);
    if (posed && offset > 0.01f) {
        MoveHorseSafely(reinterpret_cast<float*>(joints), count,
                        shift[0] * world[0] + shift[1] * world[1],
                        shift[0] * world[4] + shift[1] * world[5]);
    }
    static std::atomic<uint64_t> lastLog{0};
    const uint64_t now = GetTickCount64();
    uint64_t logged = lastLog.load(std::memory_order_relaxed);
    if ((turn != 0.0f || offset > 0.01f) && now - logged >= 500 &&
        lastLog.compare_exchange_strong(logged, now)) {
        // Jin's place against the game's saddle shows whether he moves with the drawn
        // horse: then it changes with the offset. His root shows whether he turns with
        // it: then jin-drawn is about 0, and otherwise it is about -turn.
        float jin[2]{};
        const uintptr_t pawn = g_heroPawn.load(std::memory_order_acquire);
        const bool read = pawn && ReadFloats(pawn + kPawnRoot, jin, 2);
        float jinAt[2]{};
        if (pawn) {
            ReadFloats(pawn + kPawnPosition, jinAt, 2);
        }
        Log("horse: drawn posed=%d turn=%.0f game=%.0f at %.0f cm/s pull=%d neck=%.2f "
            "offset=%.0f (%.0f,%.0f) jin from saddle=(%.0f,%.0f) cm goal=%.0f jin-drawn=%.0f "
            "deg%s",
            posed ? 1 : 0, turn * 57.2957795f, root * 57.2957795f, gameSpeed, pull, neck,
            offset,
            shift[0], shift[1], jinAt[0] - at[0], jinAt[1] - at[1],
            goal * 57.2957795f,
            cameramath::WrapRadians(std::atan2(jin[1], jin[0]) - root - turn) * 57.2957795f,
            read ? "" : " (not read)");
    }
}

// The horse's left-eye pose is the game's own, turned while it backs up. The right eye
// reuses it.
void OnHorsePoseDone(uintptr_t job, uintptr_t output, uintptr_t joints) {
    uintptr_t countField = 0;
    if (!InFirstPersonVr() || !ReadPointer(job + kJobCount, &countField)) {
        return;
    }
    const uint32_t count = static_cast<uint32_t>(countField);
    static std::atomic<uint32_t> loggedCount{0};
    if (loggedCount.exchange(count) != count) {
        Log("hold: the horse has %u joints", count);
    }
    if (count < 20 || count > kHeroJoints) {
        return;
    }
    const bool wanted = HorseHoldWanted();
    if (!ReuseLeftPose(g_heldHorse, job, output, joints, count, wanted)) {
        FaceHorse(job, joints, count);
        NoteReinEnds(job, joints, count);  // the reins' ends, for his hands on them
        PinReinsToHands(joints, count);    // and then to his hands (ReinFollow.h)
        ReinBisect(joints, count, true);
        KeepLeftPose(g_heldHorse, job, output, joints, count, wanted);
    }
}

bool SinkBodySafely(float* joints, uint32_t count, const float up[3]) {
    __try {
        return nativeturn::SinkBody(joints, count, up);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Moves his whole body out of sight. The camera's head position was saved before this.
void HideBody(uintptr_t job, uintptr_t joints, uint32_t count) {
    float world[16]{};  // Jin's root: rows forward, left, up, position
    if (!ReadFloats(job, world, 16)) {
        return;
    }
    const float up[3] = {world[2], world[6], world[10]};  // world up in his root frame
    SinkBodySafely(reinterpret_cast<float*>(joints), count, up);
}

nativesword::Before RememberProps(uintptr_t joints) {
    __try {
        return nativesword::Remember(reinterpret_cast<const float*>(joints));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return {};
    }
}

// Moves the prop with its hand. Returns its new distance to that hand, or -1.
float CarrySafely(uintptr_t joints, const nativesword::Before& before, int prop, int hand) {
    __try {
        float* all = reinterpret_cast<float*>(joints);
        float* now = all + nativesword::kProps[prop] * 16;
        const float* moved = all + nativesword::kHands[hand] * 16;
        return nativesword::Carry(before.props[prop], before.hands[hand], moved, now)
                   ? nativesword::Distance(now, moved)
                   : -1.0f;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1.0f;
    }
}

// Keeps what Jin holds in his hands, after the arms are posed (see NativeSword.h).
// `before` is the game's own pose. Not for the right eye, which reuses the left's.
void HoldProps(uintptr_t joints, const nativesword::Before& before) {
    static std::mutex mutex;
    static nativesword::HoldGate gate;
    static int last[2] = {-1, -1};
    static uint64_t logged = 0;
    std::lock_guard lock(mutex);
    gate.Update(before);
    const bool on = g_swordHold.load(std::memory_order_relaxed);
    float after[2] = {-1.0f, -1.0f};
    for (int prop = 0; prop < 2; ++prop) {
        if (on && gate.hand(prop) >= 0) {
            after[prop] = CarrySafely(joints, before, prop, gate.hand(prop));
        }
    }
    const uint64_t now = GetTickCount64();
    const bool changed = gate.hand(0) != last[0] || gate.hand(1) != last[1];
    const bool held = gate.hand(0) >= 0 || gate.hand(1) >= 0;
    if (before.valid && (changed || (held && now - logged >= 1000))) {
        logged = now;
        last[0] = gate.hand(0);
        last[1] = gate.hand(1);
        // Hands: 0 left, 1 right, -1 neither. The game's distances are before any edit.
        Log("sword: 637 hand=%d (game L %.0f R %.0f cm, now %.0f), 639 hand=%d (game L %.0f "
            "R %.0f cm, now %.0f)%s",
            last[0], nativesword::Distance(before.props[0], before.hands[0]),
            nativesword::Distance(before.props[0], before.hands[1]), after[0], last[1],
            nativesword::Distance(before.props[1], before.hands[0]),
            nativesword::Distance(before.props[1], before.hands[1]), after[1],
            on ? "" : " (off)");
    }
}

bool WriteJoint(uintptr_t joints, uint32_t joint, const float matrix[16]) {
    __try {
        std::memcpy(reinterpret_cast<float*>(joints) + joint * 16, matrix, 16 * sizeof(float));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Keeps the scabbard in its holster, before anything reads joint 592 (see Holster).
void PinScabbard(uintptr_t joints) {
    g_holsterTurned.store(false, std::memory_order_relaxed);
    static std::mutex mutex;
    static horsesword::Holsters holster;
    static LARGE_INTEGER lastTime{};
    static uint64_t logged = 0;
    const int drawn = g_swordDraw.load(std::memory_order_relaxed) ? SwordDrawn() : -1;
    const int riding = HeroRiding();
    const bool airborne = HeroAirborne();
    // dismount_draw.txt (or horse_sword.txt): the saddle has its own place (HorseSword.h).
    const bool split = g_dismountDraw.load(std::memory_order_relaxed) ||
                       g_horseSword.load(std::memory_order_relaxed);
    float hips[16]{}, joint[16]{}, pinned[16]{};
    if (drawn < 0 || !ReadFloats(joints + nativelegs::kHips * 0x40, hips, 16) ||
        !ReadFloats(joints + nativedraw::kScabbard * 0x40, joint, 16)) {
        return;
    }
    std::lock_guard lock(mutex);
    LARGE_INTEGER time{}, frequency{};
    QueryPerformanceCounter(&time);
    QueryPerformanceFrequency(&frequency);
    const float dt = static_cast<float>(static_cast<double>(time.QuadPart - lastTime.QuadPart) /
                                        static_cast<double>(frequency.QuadPart));
    lastTime = time;
    // Not while he climbs or rolls, when it swings about.
    const bool learn = drawn == 0 && g_control.load(std::memory_order_relaxed) >= 1.0f;
    const horsesword::Holsters::Which was = holster.which();
    const bool known = holster.Update(split, riding, learn, airborne, dt, hips, joint, pinned);
    if (split && holster.which() != was) {
        Log("holster: the scabbard goes to its place %s (%s)",
            holster.which() == horsesword::Holsters::Which::Saddle ? "IN THE SADDLE"
                                                                   : "ON FOOT",
            known ? "known" : "not learned yet, the game's for now");
    }
    if (!known) {
        // Not learned yet (on foot right after riding, before it has been sheathed a while):
        // the game's own place, but still turned half way, or a sword drawn now came out
        // upside down (2026-12-04, the owner: "when I pull the sword out it's upside down").
        std::memcpy(pinned, joint, sizeof(pinned));
    }
    const bool turn = g_swordTurn.load(std::memory_order_relaxed);
    if (turn) {
        nativedraw::TurnHalf(pinned);
    }
    if (!WriteJoint(joints, nativedraw::kScabbard, pinned)) {
        return;
    }
    g_holsterTurned.store(turn, std::memory_order_relaxed);
    const uint64_t now = GetTickCount64();
    if (now - logged >= 1000) {
        logged = now;
        const float dot = joint[8] * pinned[8] + joint[9] * pinned[9] + joint[10] * pinned[10];
        Log("holster: the game had it %.1f cm and %.0f deg away (game=%d)",
            nativesword::Distance(joint, pinned),
            std::acos(std::fmax(-1.0f, std::fmin(1.0f, dot))) * 57.2957795f, drawn);
    }
}

bool BowOnHand();          // the bow is out, on joint 639 (the game's)
bool BowOut(bool onHand);  // vr_bow.txt: the bow is out, on joint 639

// Shows the sword in the scabbard while it is drawn or put away by hand, after HoldProps.
// The game may move the scabbard to joint 639 then, so that one goes with it.
void PlaceSword(uintptr_t joints, const float scabbard[16],
                const nativedraw::SwordDraw::Output& draw, bool bowOut) {
    if (draw.state == nativedraw::State::Unknown || !nativesword::Rigid(scabbard)) {
        return;  // off, or not known
    }
    if (bowOut) {
        // 639 is the bow and 637 the arrow (BowOut): only the scabbard is placed.
        float moved[16];
        nativedraw::Compose(draw.scabbard, scabbard, moved);
        if (draw.moved) {
            WriteJoint(joints, nativedraw::kScabbard, moved);
        }
        return;
    }
    float now637[16]{}, blade[16]{};
    constexpr float kIdentity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    if (draw.state == nativedraw::State::Held && !(draw.place > 0.0f) &&
        ReadFloats(joints + nativesword::kProps[0] * 0x40, now637, 16) &&
        nativesword::Carry(now637, scabbard, kIdentity, blade)) {
        std::lock_guard lock(g_bladeMutex);
        g_blade.tick = GetTickCount64();
        std::memcpy(g_blade.matrix, blade, sizeof(blade));
    }
    float moved[2][16];  // the sword, and the scabbard
    nativedraw::Compose(draw.sword, scabbard, moved[0]);
    nativedraw::Compose(draw.scabbard, scabbard, moved[1]);
    // His drawn hand can be short of the player's, with the arm stretched. A held
    // scabbard goes with the drawn one, and a sword in it as well.
    float wrist[3]{}, drawnHand[3]{};
    if (draw.hold[0] &&
        ReadFloats(joints + nativesword::kHands[0] * 0x40 + 0x30, drawnHand, 3)) {
        nativedraw::ToModel(draw.leftWrist, scabbard, wrist);
        const float shift[3] = {drawnHand[0] - wrist[0], drawnHand[1] - wrist[1],
                                drawnHand[2] - wrist[2]};
        const float size = std::hypot(shift[0], shift[1], shift[2]);
        static std::atomic<uint64_t> logged{0};
        const uint64_t tick = GetTickCount64();
        uint64_t lastLog = logged.load(std::memory_order_relaxed);
        if (tick - lastLog >= 1000 && logged.compare_exchange_strong(lastLog, tick)) {
            Log("draw: scabbard in the hand, moved %.1f cm to the drawn one", size);
        }
        // Also while the last of the blade leaves it, on its way to his hand.
        const bool inside = draw.state != nativedraw::State::Dropped && draw.place > 0.0f;
        for (int i = 0; i < 3 && size < 60.0f; ++i) {
            moved[1][12 + i] += shift[i];
            moved[0][12 + i] += inside ? shift[i] : 0.0f;
        }
    }
    float now[16]{}, mixed[16]{};
    if (draw.place >= 1.0f) {
        WriteJoint(joints, nativesword::kProps[0], moved[0]);
    } else if (draw.place > 0.0f &&
               ReadFloats(joints + nativesword::kProps[0] * 0x40, now, 16) &&
               nativedraw::Blend(now, moved[0],
                                 g_anchors.load(std::memory_order_relaxed)
                                     ? hilt::SwordShare(draw.place)  // with his hand
                                     : draw.place,
                                 mixed)) {
        WriteJoint(joints, nativesword::kProps[0], mixed);
    }
    WriteJoint(joints, nativesword::kProps[1], moved[1]);
    if (draw.moved) {
        WriteJoint(joints, nativedraw::kScabbard, moved[1]);
    }
}

// Shows a sword or scabbard that was picked up on its way to his hand, after everything
// else has placed it there.
void PullItems(uintptr_t job, uintptr_t joints, nativedraw::State state) {
    constexpr float kIdentity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    static LARGE_INTEGER lastTime{};
    float root[16]{}, joint[16]{}, hand[16]{}, place[16]{}, model[16]{};
    LARGE_INTEGER time{}, frequency{};
    QueryPerformanceCounter(&time);
    QueryPerformanceFrequency(&frequency);
    std::lock_guard lock(g_bladeMutex);
    const float dt = static_cast<float>(static_cast<double>(time.QuadPart - lastTime.QuadPart) /
                                        static_cast<double>(frequency.QuadPart));
    lastTime = time;
    const uint32_t sword = nativesword::kProps[0];
    if (!ReadFloats(job, root, 16)) {
        return;
    }
    if (state == nativedraw::State::Held && g_forcePull.active() &&
        ReadFloats(joints + sword * 0x40, joint, 16) && nativesword::Rigid(joint)) {
        nativedraw::Compose(joint, root, hand);
        if (g_forcePull.Update(dt, hand, place) &&
            nativesword::Carry(place, root, kIdentity, model)) {
            WriteJoint(joints, sword, model);
        }
    }
    if (state == nativedraw::State::Drawing || state == nativedraw::State::Sliding) {
        g_scabbardPull = {};  // the sword is on its way out or in: no more gliding
    } else if (g_scabbardPull.active() &&
               ReadFloats(joints + nativedraw::kScabbard * 0x40, joint, 16) &&
               nativesword::Rigid(joint)) {
        nativedraw::Compose(joint, root, hand);
        if (g_scabbardPull.Update(dt, hand, place) &&
            nativesword::Carry(place, root, kIdentity, model)) {
            WriteJoint(joints, nativedraw::kScabbard, model);
            WriteJoint(joints, nativesword::kProps[1], model);
            if (state == nativedraw::State::Sheathed ||
                state == nativedraw::State::Stored) {
                WriteJoint(joints, sword, model);
            }
        }
    }
}

// Lets the blade trail behind the hand, as if it had weight (see NativeWeight.h). Only
// what is shown: g_blade already has where the sword really is, for everything else.
void WeighBlade(uintptr_t job, uintptr_t joints, const HandFrame& frame,
                const nativedraw::SwordDraw::Output& draw) {
    static std::mutex mutex;
    static nativeweight::Blade blade;
    static LARGE_INTEGER lastTime{};
    static uint64_t logged = 0;
    static float most = 0.0f;
    std::lock_guard lock(mutex);
    LARGE_INTEGER time{}, frequency{};
    QueryPerformanceCounter(&time);
    QueryPerformanceFrequency(&frequency);
    const float dt = static_cast<float>(static_cast<double>(time.QuadPart - lastTime.QuadPart) /
                                        static_cast<double>(frequency.QuadPart));
    lastTime = time;
    constexpr float kIdentity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    const uint32_t sword = nativesword::kProps[0];
    float root[16]{}, joint[16]{}, world[16]{}, shown[16]{}, model[16]{};
    if (!ReadFloats(job, root, 16) || !nativesword::Rigid(root) ||
        !ReadFloats(joints + sword * 0x40, joint, 16) || !nativesword::Rigid(joint)) {
        blade = nativeweight::Blade();
        return;
    }
    bool pulled = false;
    {
        std::lock_guard other(g_bladeMutex);
        pulled = g_forcePull.active();
    }
    // Not on its way to or from the scabbard, or to the hand, or near the scabbard. Not
    // while it is held out of something (physical_sword.txt): it would trail into it.
    // Nor in the game's moves when they play freely: the blade trailed its fast swing.
    const bool on = !(draw.place > 0.0f) && !draw.nearMouth && !pulled &&
                    !g_swordTouching.load(std::memory_order_relaxed) &&
                    !(realhit::MovesFree() && realhit::Finishing());
    nativedraw::Compose(joint, root, world);
    const float weight =
        nativeweight::WeightFor(g_swordWeight.load(std::memory_order_relaxed),
                                g_leftShare.load(std::memory_order_relaxed));
    const bool moved = blade.Update(world, frame.turn, weight, on, dt, shown,
                                    g_anchors.load(std::memory_order_relaxed)
                                        ? hilt::Middle(g_hiltSlide.load(std::memory_order_relaxed))
                                        : nativeweight::kPivot[2]);
    if (moved && nativesword::Carry(shown, root, kIdentity, model)) {
        WriteJoint(joints, sword, model);
    }
    most = std::fmax(most, moved ? blade.trail() : 0.0f);
    const uint64_t now = GetTickCount64();
    if (now - logged >= 2000) {
        if (most > 0.035f) {
            Log("weight: trailed up to %.1f deg (weight %.2f now, the setting is %.2f)",
                most * 57.2957795f, weight, g_swordWeight.load(std::memory_order_relaxed));
        }
        logged = now;
        most = 0.0f;
    }
}

// Pushes the drawn blade when it meets an attack. Only what is shown: real hits and blocks
// use the blade from before this (ShowBlade), so that the push itself is no swing. With
// recoil.txt the push is by what met it (Recoil.h Plan), and the right hand goes back too
// (in the next image, PoseJinArms). Never while the game has his arms, or in its finisher or
// counter. Once an image, for the blade in the right hand (HeldBlade.h): the katana on
// `sword` (637), turned round `pivotZ` along it, or the tanto on the joint it hangs on.
void KickBlade(uintptr_t job, uintptr_t joints, bool held, uint32_t sword, float pivotZ) {
    static std::mutex mutex;
    static recoil::Recoil push;
    static LARGE_INTEGER lastTime{};
    static uint32_t seen = 0;
    std::lock_guard lock(mutex);
    LARGE_INTEGER time{}, frequency{};
    QueryPerformanceCounter(&time);
    QueryPerformanceFrequency(&frequency);
    const float dt = static_cast<float>(static_cast<double>(time.QuadPart - lastTime.QuadPart) /
                                        static_cast<double>(frequency.QuadPart));
    lastTime = time;
    constexpr float kIdentity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    float root[16]{}, joint[16]{}, world[16]{}, model[16]{}, turn[3]{}, shift[3]{};
    blockhit::Met met;
    float age = 0.0f;
    const bool any = blockhit::Last(&met, &age);
    const bool fresh = any && met.number != seen;
    seen = any ? met.number : seen;
    float strength = 1.0f, settle = recoil::kSettle;
    const bool full = blockhit::RecoilOn(&strength, &settle);
    const bool own = g_control.load(std::memory_order_relaxed) >= 1.0f && !realhit::Finishing();
    if (!held || !own || !g_blockEffects.load(std::memory_order_relaxed) ||
        !ReadFloats(job, root, 16) || !nativesword::Rigid(root) ||
        !ReadFloats(joints + sword * 0x40, joint, 16) || !nativesword::Rigid(joint)) {
        push = recoil::Recoil();
        SetRecoilShift(nullptr);
        return;
    }
    nativedraw::Compose(joint, root, world);
    if (fresh && age < 0.2f && full) {
        recoil::Hit hit;
        hit.guard = met.guard;
        hit.twoHands = met.twoHands;
        hit.weapon = recoil::ClassOf(met.type, met.length);
        hit.speed = std::sqrt(nativeweight::Dot(met.move, met.move));
        hit.lever = recoil::LeverOf(world, pivotZ, met.at);
        const recoil::Kick kick = recoil::Plan(hit, strength, settle);
        // Where the enemy's weapon went; if that is not known, from him to Jin.
        const bool moving = hit.speed >= blade::kMoving;
        const bool pushed = push.Push(world + 8, moving ? met.move : met.away, kick);
        Log("recoil: a %s by %s, from a %s (type %d, %.0f cm) at %.0f cm/s%s, %.0f cm along "
            "the blade, %s: %.1f cm / %.1f deg, back in %.2f s, felt x%.2f%s",
            blade::Name(met.guard), blockhit::Name(met.source), recoil::Name(hit.weapon),
            met.type, met.length, hit.speed, moving ? "" : " (not known: away from him)",
            hit.lever, met.twoHands ? "both hands" : "one hand", kick.shift,
            kick.angle * 57.2957795f, kick.settle, kick.felt,
            pushed ? "" : ", but it could not be pushed that way");
    } else if (fresh && age < 0.2f) {
        const recoil::Kick kick = recoil::Legacy(met.guard, met.twoHands);
        const bool pushed = push.Push(world + 8, met.move, kick);
        Log("block: the blade is pushed up to %.0f deg%s", kick.angle * 57.2957795f,
            pushed ? "" : ", but not this way");
    }
    if (!push.Update(dt, turn, shift)) {
        SetRecoilShift(nullptr);
        return;
    }
    SetRecoilShift(full ? shift : nullptr);
    recoil::Apply(turn, pivotZ, world);
    if (nativesword::Carry(world, root, kIdentity, model)) {
        WriteJoint(joints, sword, model);
    }
}

// Lets a scabbard that his left hand holds trail a little, with the sword if that is in
// it. Only what is shown. Not while the sword goes out or in, or is about to go in.
void WeighScabbard(uintptr_t job, uintptr_t joints, const HandFrame& frame,
                   const nativedraw::SwordDraw::Output& draw) {
    using nativedraw::State;
    static std::mutex mutex;
    static nativeweight::Blade scabbard;
    static LARGE_INTEGER lastTime{};
    static uint64_t logged = 0;
    static float most = 0.0f;
    std::lock_guard lock(mutex);
    LARGE_INTEGER time{}, frequency{};
    QueryPerformanceCounter(&time);
    QueryPerformanceFrequency(&frequency);
    const float dt = static_cast<float>(static_cast<double>(time.QuadPart - lastTime.QuadPart) /
                                        static_cast<double>(frequency.QuadPart));
    lastTime = time;
    constexpr float kIdentity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    const uint32_t own = nativesword::kProps[1], sword = nativesword::kProps[0];
    float root[16]{}, joint[16]{}, world[16]{}, shown[16]{}, model[16]{}, blade[16]{};
    bool pulled = false;
    {
        std::lock_guard other(g_bladeMutex);
        pulled = g_scabbardPull.active();
    }
    if (!g_anchors.load(std::memory_order_relaxed) || draw.state == State::Unknown ||
        draw.scabbardDropped || pulled || !ReadFloats(job, root, 16) ||
        !nativesword::Rigid(root) || !ReadFloats(joints + own * 0x40, joint, 16) ||
        !nativesword::Rigid(joint)) {
        scabbard = nativeweight::Blade();
        return;
    }
    const bool full = draw.state == State::Stored || draw.state == State::Sheathed ||
                      draw.state == State::Drawing || draw.state == State::Sliding;
    const bool still = draw.state == State::Stored || draw.state == State::Sheathed ||
                       draw.state == State::Dropped ||
                       (draw.state == State::Held && !(draw.place > 0.0f));
    const bool on = still && draw.hold[0] && !draw.hold[1] && !draw.nearMouth &&
                    draw.leftShare >= 1.0f;
    nativedraw::Compose(joint, root, world);
    const bool moved = scabbard.Update(
        world, frame.turn,
        nativeweight::ScabbardWeight(g_swordWeight.load(std::memory_order_relaxed), full), on,
        dt, shown, nativedraw::kHoldMiddle, false);
    if (moved && nativesword::Carry(shown, root, kIdentity, model)) {
        float with[16]{};
        if (full && ReadFloats(joints + sword * 0x40, blade, 16) &&
            nativesword::Carry(blade, joint, model, with)) {
            WriteJoint(joints, sword, with);
        }
        WriteJoint(joints, own, model);
        if (draw.moved) {
            WriteJoint(joints, nativedraw::kScabbard, model);
        }
    }
    most = std::fmax(most, moved ? scabbard.trail() : 0.0f);
    const uint64_t now = GetTickCount64();
    if (now - logged >= 2000) {
        if (most > 0.02f) {
            Log("weight: the scabbard trailed up to %.1f deg (%s)", most * 57.2957795f,
                full ? "with the sword" : "empty");
        }
        logged = now;
        most = 0.0f;
    }
}

// Poses the left arm after the sword's last change, so that a left hand on the hilt goes
// with the sword that is shown, its weight included. Only once, as a second time could
// stretch the arm again.
// blade_wipe.txt `stow`: how long the mod taps D-pad right.
constexpr unsigned kWipePressMs = 120;

// The wipe's log lines: each take, DONE and cancel, and while it holds (and 4 s after DONE)
// twice a second, or 10 times with "probe": Jin's action (gamemove::kJinAction) and whether
// the game has the sword drawn, to find where the game's move flicks the blade and where it
// puts it away (docs/BLADE-WIPE.md).
void LogWipe(const bladewipe::Wiper& wiper, bladewipe::Event event,
             const bladewipe::Config& config, const bladewipe::Input& in) {
    static uint64_t startedAt = 0, lastLine = 0, lastTake = 0;
    if (event == bladewipe::Event::Took) {
        lastTake = GetTickCount64();
    }
    const uint64_t now = GetTickCount64();
    const float line = std::hypot(in.palm[0], in.palm[1]);
    switch (event) {
        case bladewipe::Event::Took:
            Log("wipe: the left trigger PINCHES the blade %.1f cm along the sword, on its %s side "
                "(the palm %.1f cm off the blade's line); a stroke ends at %.1f cm, lets go %.0f "
                "cm off; blood left %.0f%%",
                wiper.slide(), wiper.side() > 0.0f ? "+Y" : "-Y", line,
                bladewipe::DoneAt(config), config.drift, wiper.blood() * 100.0f);
            break;
        case bladewipe::Event::Stroke:
            Log("wipe: STROKE %d at %.0f cm/s took %.0f%% of the blood (rate %.2f): %.0f%% left",
                wiper.strokes(), wiper.strokeSpeed(), wiper.stroke() * 100.0f, config.rate,
                wiper.blood() * 100.0f);
            break;
        case bladewipe::Event::Finished:
            startedAt = now;
            Log("wipe: DONE (%s: stroke %d at %.0f cm/s took %.0f%%) at %.1f cm along, %.2f s "
                "after the take: the game's clean: %s; the arms follow it for at most %u ms "
                "(sword arm up to %.0f%%, left arm up to %.0f%%)",
                wiper.why(), wiper.strokes(), wiper.strokeSpeed(), wiper.stroke() * 100.0f,
                wiper.slide(), lastTake ? static_cast<double>(now - lastTake) / 1000.0 : 0.0,
                bladewipe::TriggerName(config.trigger), config.followMs, config.right * 100.0f,
                config.left * 100.0f);
            break;
        case bladewipe::Event::Cancelled:
            Log("wipe: CANCELLED (%s) at %.0f%% of the stroke, %.1f cm along, the palm %.1f cm "
                "off the blade",
                wiper.why(), wiper.progress(config) * 100.0f, wiper.slide(), wiper.away());
            break;
        default:
            break;
    }
    const bool watching = wiper.holds() || (startedAt != 0 && now - startedAt <= 4000);
    if (!watching || now - lastLine < (config.probe ? 100u : 500u)) {
        return;
    }
    lastLine = now;
    uint32_t action = 0;
    const uintptr_t pawn = g_heroPawn.load(std::memory_order_acquire);
    const bool actionRead =
        pawn && ReadBytes(pawn + gamemove::kJinAction, &action, sizeof(action));
    Log("wipe: %s, blood %.0f%%, %.0f%% of the stroke, %.1f cm along (%.0f cm/s), the game's share %.2f "
        "(sword arm %.2f), the palm %.1f cm off the blade; Jin's action %lld, the game has the "
        "sword %s, %.2f s since DONE",
        bladewipe::StateName(wiper.state()), wiper.blood() * 100.0f, wiper.progress(config) * 100.0f,
        wiper.slide(), wiper.speed(), wiper.share(), wiper.rightShare(config), wiper.away(),
        actionRead ? static_cast<long long>(action) : -1LL,
        SwordDrawn() == 1 ? "DRAWN" : SwordDrawn() == 0 ? "PUT AWAY" : "unknown",
        startedAt ? static_cast<double>(now - startedAt) / 1000.0 : 0.0);
}

void PoseLateArm(uintptr_t joints, uint32_t count, const LateArm& late,
                 const nativedraw::SwordDraw::Output& draw) {
    static std::mutex mutex;
    static hilt::LeftHold hold;
    static nativearms::HandTarget grip;  // the last one, for when the sword is let go
    static bool known = false;
    static LARGE_INTEGER lastTime{};
    static bladewipe::Wiper wiper;   // blade_wipe.txt
    std::lock_guard lock(mutex);
    LARGE_INTEGER time{}, frequency{};
    QueryPerformanceCounter(&time);
    QueryPerformanceFrequency(&frequency);
    const float dt = static_cast<float>(static_cast<double>(time.QuadPart - lastTime.QuadPart) /
                                        static_cast<double>(frequency.QuadPart));
    lastTime = time;
    const bool was = hold.hold();
    if (!late.waits) {
        hold = hilt::LeftHold();
        known = false;
        if (wiper.holds()) {
            Log("wipe: ENDED, the sword left the right hand (%s)",
                bladewipe::StateName(wiper.state()));
        }
        wiper = bladewipe::Wiper();
        g_wipeShare[0].store(0.0f, std::memory_order_relaxed);
        g_wipeShare[1].store(0.0f, std::memory_order_relaxed);
        g_wipePinch.store(0.0f, std::memory_order_relaxed);
        g_wipeHolds.store(false, std::memory_order_relaxed);
    } else if (!late.seen) {
        return;  // the hand was lost for a moment: nothing changes
    } else {
        bool pulled = false;
        {
            std::lock_guard other(g_bladeMutex);
            pulled = g_forcePull.active();
        }
        float sword[16]{}, wrist[3] = {NAN, NAN, NAN};
        const bool held = draw.state == nativedraw::State::Held && !(draw.place > 0.0f) &&
                          !pulled && late.control >= 1.0f &&
                          ReadFloats(joints + nativesword::kProps[0] * 0x40, sword, 16) &&
                          nativedraw::ToLocal(late.real.wrist, sword, wrist);
        // blade_wipe.txt (BladeWipe.h): the free hand's trigger (the left: the sword is always
        // in Jin's right hand) with its palm on the blade, past the guard, pinches it to wipe.
        bladewipe::Config wipeConfig;
        {
            std::lock_guard settings(g_wipeMutex);
            wipeConfig = g_wipeConfig;
        }
        wipeConfig.amount = blood::BladeAmount();  // blood.txt: more blood takes more strokes
        float blade[16]{};
        const bool bladeRead = ReadFloats(joints + nativesword::kProps[0] * 0x40, blade, 16) &&
                               nativesword::Rigid(blade);
        bladewipe::Input wipeIn;
        wipeIn.pinch = xr::TriggerHeld(0);
        wipeIn.dt = dt;
        wipeIn.allowed = wipeConfig.on && held && bladeRead && !hold.hold() &&
                         !(late.rein > 0.0f) && !HeroInFinisher() && !standoff::FreezeDraw() &&
                         !realhit::JinIsDead() && HeroRiding() == 0 && !xr::BowGripHeld() &&
                         !xr::GadgetHasGrip(0);
        if (bladeRead) {
            float palm[3];
            bladewipe::PalmOf(late.real, palm);
            nativedraw::ToLocal(palm, blade, wipeIn.palm);
        }
        const bladewipe::Event wipeEvent = wiper.Update(wipeIn, wipeConfig);
        LogWipe(wiper, wipeEvent, wipeConfig, wipeIn);
        if (wipeEvent == bladewipe::Event::Finished) {
            g_wipeDoneTick.store(GetTickCount64(), std::memory_order_relaxed);
            if (wipeConfig.trigger == bladewipe::Trigger::Gesture) {
                input::SheatheGesture(wipeConfig.holdMs, wipeConfig.stickMs);
            } else if (wipeConfig.trigger == bladewipe::Trigger::Stow) {
                input::PressDpadRight(kWipePressMs);
            }
        }
        // grab_system.txt (phase 3): a new press takes the hilt as the second hand only when
        // the core hovers the katana for the left hand; a hold goes on as before.
        const bool second = held && (hold.hold() || GrabAllows(0, grabsys::kKatana));
        hold.Update(second, xr::GripHeld(0) && !wiper.holds(), wrist,
                    g_hiltSlide.load(std::memory_order_relaxed),
                    held ? hilt::LeftTurnFor(sword, late.real, hold.turn()) : NAN, dt);
        nativearms::HandTarget target = late.target;
        if (hold.weight() > 0.0f) {
            if (held) {
                known = hilt::LeftGrip(sword, hold.slide(), hold.turn(), &grip);
            }
            if (known) {
                hilt::Glide(grip, hold.weight(), &target);
            }
        } else {
            known = false;
        }
        nativearms::HandTarget wipeGrip{};
        const bool onBlade = wiper.weight() > 0.0f && bladeRead &&
                             bladewipe::Grip(blade, wiper.slide(), wiper.side(), &wipeGrip);
        if (onBlade) {
            hilt::Glide(wipeGrip, wiper.weight(), &target);
        }
        g_wipeShare[0].store(wiper.leftShare(wipeConfig), std::memory_order_relaxed);
        g_wipeShare[1].store(wiper.rightShare(wipeConfig), std::memory_order_relaxed);
        g_wipePinch.store(onBlade ? wiper.weight() : 0.0f, std::memory_order_relaxed);
        g_wipeHolds.store(wiper.holds(), std::memory_order_relaxed);
        // A hand on the reins (late.rein) stays on them, as one on the hilt does.
        const float selfBuzz = StopAtSelf(
            0, joints, late.control,
            std::fmax(std::fmax(std::fmax(hold.weight(), draw.leftShare), late.rein),
                      onBlade ? wiper.weight() : 0.0f),
            &target);
        const float buzz = TouchHand(
            0, late.world, late.control >= 1.0f && !known && !onBlade && !(late.rein > 0.0f),
            &target);
        // blade_wipe.txt: a light buzz while the hand slides on the blade, smoothed with the
        // rest, and a crisp tick when the wipe is done, not smoothed.
        FeelTouch(0, selfBuzz, std::fmax(buzz, wiper.buzz()));
        if (wiper.tick() > 0.0f && g_touchHaptics.load(std::memory_order_relaxed)) {
            xr::TouchBuzz(0, wiper.tick());
        }
        float error = 0.0f, lift = 0.0f;
        PoseOneArm(joints, count, 0, late.control, late.torso, target, &error, &lift);
        // How far the drawn wrist bends, and how far it would without the turn (with the
        // same forearm, so this one is only close).
        static float bent = 0.0f, unturned = 0.0f;
        float forearm[16]{}, hand[16]{};
        nativearms::HandTarget plain{};
        if (hold.hold() && hold.weight() >= 1.0f && hilt::LeftGrip(sword, hold.slide(), 0.0f, &plain) &&
            ReadFloats(joints + nativearms::kArms[0].forearm * 0x40, forearm, 16) &&
            ReadFloats(joints + nativearms::kArms[0].hand * 0x40, hand, 16)) {
            const float along[3] = {hand[12] - forearm[12], hand[13] - forearm[13],
                                    hand[14] - forearm[14]};
            bent = std::fmax(bent, nativearms::AngleBetween(along, hand));
            unturned = std::fmax(unturned, nativearms::AngleBetween(along, plain.fingers));
        }
        static uint64_t logged = 0;
        const uint64_t now = GetTickCount64();
        if (hold.hold() != was || (hold.hold() && now - logged >= 1000)) {
            logged = now;
            Log("anchor: the left hand %s the hilt, %.1f cm along it (the right one %.1f), "
                "turned %.0f deg, the player's %.1f cm away, the arm %.1f cm short, the wrist "
                "bent up to %.0f deg (about %.0f without the turn)",
                hold.hold() ? (was ? "holds" : "TAKES") : "LETS GO of", hold.slide(),
                g_hiltSlide.load(std::memory_order_relaxed), hold.turn() * 57.29578f,
                hold.away(wrist), error, bent * 57.29578f, unturned * 57.29578f);
            bent = unturned = 0.0f;
        }
    }
    g_leftToHilt.store(hold.distance(), std::memory_order_relaxed);
    g_leftOnHilt.store(hold.hold(), std::memory_order_relaxed);
    g_leftSlide.store(hold.slide(), std::memory_order_relaxed);
    g_leftShare.store(hold.weight(), std::memory_order_relaxed);
}

// Lights up the scabbard when the player is trying to put the sword away. Keeps where it
// was drawn, in the world, for the camera update of the same image. Last of all: anything
// else may still move the scabbard.
constexpr float kHiltGlow = 24.0f;  // cm of the handle lit, from the scabbard's mouth

void LightScabbard(uintptr_t job, uintptr_t joints, const nativedraw::SwordDraw::Output& draw) {
    static std::mutex mutex;
    static glow::Fade fade;
    static LARGE_INTEGER lastTime{};
    static bool wasOn = false;
    std::lock_guard lock(mutex);
    LARGE_INTEGER time{}, frequency{};
    QueryPerformanceCounter(&time);
    QueryPerformanceFrequency(&frequency);
    const float dt = static_cast<float>(static_cast<double>(time.QuadPart - lastTime.QuadPart) /
                                        static_cast<double>(frequency.QuadPart));
    lastTime = time;
    const bool sheathe = g_highlight.load(std::memory_order_relaxed) &&
                    nativedraw::ShowTarget(draw.nearMouth, draw.miss, draw.inserting, draw.lined);
    // Bout 71: the hilt in the scabbard on his body, lit as a free right hand comes within
    // 35 cm of it (bright within the draw's reach), in the same style.
    using nativedraw::State;
    const bool stored = draw.state == State::Stored || draw.state == State::Sheathed;
    const float toHilt = draw.reach[1];
    // Bout 73 (owner): the hilt on his body is NOT lit; only a dropped sword is.
    constexpr bool kLightHiltOnBody = false;
    const bool hilt = kLightHiltOnBody && !sheathe && g_highlight.load(std::memory_order_relaxed) && stored &&
                      !draw.hold[1] && !draw.scabbardDropped && toHilt >= 0.0f &&
                      toHilt <= 35.0f && xr::GadgetHeld(1) == torsogadgets::Item::None;
    static bool hiltWas = false;
    static float hiltStrength = 0.35f;
    if (hilt) {
        hiltStrength = toHilt <= nativedraw::kReach[1] ? 1.0f : 0.35f;
    }
    if (hilt != hiltWas) {
        if (hilt) {
            Log("highlight: the hilt lit (the right wrist %.0f cm from it, its reach %.0f)",
                toHilt, nativedraw::kReach[1]);
        }
        hiltWas = hilt;
    }
    const bool on = sheathe || hilt;
    if (sheathe != wasOn) {
        Log("highlight: %s", sheathe ? "ON" : "off");
        wasOn = sheathe;
    }
    static bool showHilt = false;
    if (on) {
        showHilt = hilt;
    }
    glow::Line line;
    line.strength = fade.Update(on, dt) * (showHilt ? hiltStrength : 1.0f);
    float root[16]{}, joint[16]{}, world[16]{};
    if (line.strength > 0.0f) {
        if (!ReadFloats(job, root, 16) ||
            !ReadFloats(joints + nativedraw::kScabbard * 0x40, joint, 16) ||
            !nativesword::Rigid(joint)) {
            line.strength = 0.0f;
        } else {
            nativedraw::Compose(joint, root, world);
            const float curve = g_swordCurve.load(std::memory_order_relaxed);
            const float level = g_swordLevel.load(std::memory_order_relaxed);
            for (int i = 0; i < glow::kPoints; ++i) {
                const float f = static_cast<float>(i) / static_cast<float>(glow::kPoints - 1);
                if (showHilt) {
                    // The handle, out of the mouth (the grip is at -Z: "wrist at Z -11").
                    const float at[3] = {0.0f, 0.0f, -kHiltGlow * f};
                    nativedraw::ToModel(at, world, line.point[i]);
                    continue;
                }
                const float z = nativedraw::kClear * f;
                const float at[3] = {0.0f, nativedraw::CurveY(z, curve, level), z};
                nativedraw::ToModel(at, world, line.point[i]);
            }
        }
    }
    std::lock_guard blade(g_bladeMutex);
    g_glowLine = line;
    g_glowTick = GetTickCount64();
}

// Opens his empty hands (open_hand.txt), and closes them on the hilt and the scabbard, but
// only through their anchors (anchors.txt). Both follow the blend of his arms, so that
// after a climb they come back together: the fingers used to wait until the arms were
// back, 0.8 s later. With the bow out (`bowOut`), the right hand that has an arrow pinches it
// and then hooks the string (ArrowHand.h). Otherwise, on the horse and with the bow, they are
// the game's. The horse is to wait for rein physics (the player).
void PoseFingers(uintptr_t joints, uint32_t count, const nativedraw::SwordDraw::Output& draw,
                 bool bowOut) {
    using nativedraw::State;
    constexpr uint32_t kEach = 25;  // joints in a hand
    static std::mutex mutex;
    static std::vector<float> m;
    static fingers::OpenEase openEase[2];
    static fingers::OpenEase emptyEase[2];
    static fingers::OpenEase fistEase[2];
    static fingers::OpenEase gripEase[fingers::kGripCount];
    static fingers::ThumbEase thumbEase;
    static arrowhand::Blend arrowBlend;
    static int thumbLogged = -1;
    static LARGE_INTEGER last{};
    static int logged[2] = {-1, -1};
    std::lock_guard lock(mutex);
    LARGE_INTEGER time{}, frequency{};
    QueryPerformanceCounter(&time);
    QueryPerformanceFrequency(&frequency);
    const float dt = static_cast<float>(static_cast<double>(time.QuadPart - last.QuadPart) /
                                        static_cast<double>(frequency.QuadPart));
    last = time;
    if (count <= fingers::kHands[1] + kEach) {
        return;
    }
    const float control =
        g_jinArms.load(std::memory_order_relaxed)
            ? std::fmax(0.0f, std::fmin(1.0f, g_control.load(std::memory_order_relaxed)))
            : 0.0f;
    bool pulled[2] = {};  // still on its way to the hand
    {
        std::lock_guard other(g_bladeMutex);
        pulled[0] = g_scabbardPull.active();
        pulled[1] = g_forcePull.active();
    }
    // While the game has his arms, what he held still counts: `draw` says nothing then.
    const bool known = draw.state != State::Unknown;
    const bool anchors = g_anchors.load(std::memory_order_relaxed) && known;
    const bool onHilt = g_leftOnHilt.load(std::memory_order_relaxed);
    const bool onBlade = g_wipePinch.load(std::memory_order_relaxed) > 0.0f;  // blade_wipe.txt
    // The tanto in the right hand closes it as the katana's hilt does (tanto.txt). Either blade
    // in the left hand (dual_wield.txt) closes it as on the hilt with two hands (kLeftHilt).
    const int katanaSide = g_katanaSide.load(std::memory_order_relaxed);
    const int tantoSide = g_tantoSide.load(std::memory_order_relaxed);
    const bool katanaHolds = (draw.hold[1] || draw.state == State::Held) && !pulled[1];
    const bool tantoHolds = g_tantoGrip.load(std::memory_order_relaxed);
    const bool leftBlade = (katanaHolds && katanaSide == 0) || (tantoHolds && tantoSide == 0);
    const bool holds[2] = {(draw.hold[0] && katanaSide == 1) || onHilt || onBlade || leftBlade,
                           (katanaHolds && katanaSide == 1) || (tantoHolds && tantoSide == 1)};
    // The right hand with an arrow (ArrowHand.h): free from the quiver to the nock, hooked on
    // the string from the nock to the loose. Its own blend of 0.1 s, a cross-fade between them.
    arrowhand::Pose arrowPose = arrowhand::Pose::None;
    {
        uint64_t bowTick = 0;
        const vrbow::DrawOutput bow = xr::BowDraw(&bowTick);
        const bool fresh = bowTick != 0 && GetTickCount64() - bowTick <= 200;
        const bool onString = bow.stage == vrbow::Stage::Nocked ||
                              bow.stage == vrbow::Stage::Drawing ||
                              bow.stage == vrbow::Stage::Full;
        arrowPose = arrowhand::PoseFor(bowOut && xr::BowConfig().on && fresh && bow.arrow,
                                       onString);
    }
    arrowBlend.Update(arrowPose, dt);
    g_arrowFree.store(arrowBlend.free(), std::memory_order_relaxed);
    g_arrowHooked.store(arrowBlend.hooked(), std::memory_order_relaxed);
    const bool grips[fingers::kGripCount] = {anchors && holds[1],
                                             anchors && (onHilt || leftBlade),
                                             anchors && draw.hold[0] && !pulled[0],
                                             anchors && onBlade && !onHilt,
                                             arrowPose == arrowhand::Pose::Free,
                                             arrowPose == arrowhand::Pose::Hooked};
    float share[fingers::kGripCount];
    for (int g = 0; g < fingers::kGripCount; ++g) {
        share[g] = gripEase[g].Update(grips[g], dt) * control;
    }
    share[fingers::kRightArrow] = arrowBlend.free() * control;
    share[fingers::kRightDraw] = arrowBlend.hooked() * control;
    const bool touched = xr::LeftStickTouched();
    const float goal = fingers::ThumbGoal(draw.state == State::Sliding, draw.thumbUp,
                                          xr::LeftStickHeld(), touched);
    const float thumb = thumbEase.Update(grips[fingers::kLeftScabbard] ? goal : 0.0f, dt);
    const int state = !grips[fingers::kLeftScabbard] ? -1
                      : goal > 1.0f                  ? 2
                      : goal > 0.0f                  ? 1
                                                     : 0;
    if (state != thumbLogged) {
        static const char* const kStates[] = {"off the scabbard", "WRAPPED", "READY", "FLAT"};
        thumbLogged = state;
        Log("thumb: %s (stick touched=%d, the sword is %.1f cm out, the guard up %.0f%%)",
            kStates[state + 1], touched ? 1 : 0, draw.travel, draw.thumbUp * 100.0f);
    }
    // In the saddle a hand opens too unless it holds the reins (bout 138: "when I load in,
    // this should already be let go": the game's riding fists looked like holding them).
    const bool riding = HeroRiding() == 1;
    const bool may = g_openHand.load(std::memory_order_relaxed) && known &&
                     !xr::LeftTriggerHeld();
    m.resize((fingers::kHands[1] + kEach) * 16);
    // A fist (the owner, 2026-12-06): grip and trigger held on a hand, with no weapon in
    // either hand (no katana, tanto, scabbard, bow or gadget), and the player's arms.
    const bool noWeapons = known && !holds[0] && !holds[1] && !bowOut && !pulled[0] &&
                           !pulled[1];
    for (int side = 0; side < 2; ++side) {
        const bool onReins = riding && xr::ReinHeld(side);
        // The grip alone closes the three last fingers, the index pointing and the thumb up;
        // the trigger too closes the whole fist.
        const bool fisting = noWeapons && !onReins && !xr::GadgetHasGrip(side) &&
                             xr::GripHeld(side);
        const bool pointing = fisting && !xr::TriggerHeld(side);
        const float fist = fistEase[side].Update(fisting, dt) * control;
        const bool empty = known && !holds[side] && !onReins && !xr::LeftTriggerHeld();
        g_handEmpty[side].store(emptyEase[side].Update(empty, dt), std::memory_order_relaxed);
        // With anchors, the open hand stays under the grip, and they blend.
        const bool open = may && !onReins && (anchors || !holds[side]);
        const float amount = openEase[side].Update(open, dt) * control;
        const int now = side == 1 ? (grips[fingers::kRightDraw]    ? 6
                                     : grips[fingers::kRightArrow] ? 5
                                     : grips[fingers::kRightHilt]  ? 2
                                     : fisting                     ? (pointing ? 8 : 7)
                                     : open                        ? 1
                                                                   : 0)
                        : grips[fingers::kLeftHilt]     ? 2
                        : grips[fingers::kLeftScabbard] ? 3
                        : grips[fingers::kLeftBlade]    ? 4
                        : fisting                       ? (pointing ? 8 : 7)
                                                        : (open ? 1 : 0);
        if (logged[side] != now) {
            static const char* const kPoses[] = {
                "has the game's pose",
                "OPENS",
                "CLOSES on the hilt",
                "CLOSES on the scabbard",
                "PINCHES the blade",
                "PINCHES the arrow (between the thumb and the side of the index, near its nock)",
                "HOOKS the string (the index and middle fingers round the nock)",
                "CLOSES into a fist (grip and trigger, no weapon in either hand)",
                "POINTS (the grip alone: the index out, the thumb up, the rest closed)"};
            logged[side] = now;
            Log("fingers: the %s hand %s (arms %.0f%% the player's)",
                side == 0 ? "left" : "right", kPoses[now], control * 100.0f);
        }
        const uint32_t hand = fingers::kHands[side];
        float gripped = 0.0f;
        for (int g = 0; g < fingers::kGripCount; ++g) {
            gripped += fingers::kGripPoses[g].side == side ? share[g] : 0.0f;
        }
        g_fingerFree[side].store(amount * (1.0f - std::fmin(1.0f, gripped)),
                                 std::memory_order_relaxed);
        bool wanted = amount > 0.0f || fist > 0.0f;
        for (int g = 0; g < fingers::kGripCount; ++g) {
            wanted = wanted || (fingers::kGripPoses[g].side == side && share[g] > 0.0f);
        }
        if (!wanted ||
            !ReadFloats(joints + hand * 0x40, m.data() + hand * 16, kEach * 16) ||
            !fingers::PoseHand(m.data(), side, amount, share, thumb, fist, pointing)) {
            continue;
        }
        for (const auto& chain : fingers::kChain) {
            for (int k = 1; k < 4; ++k) {
                const uint32_t joint = hand + chain[k];
                WriteJoint(joints, joint, m.data() + joint * 16);
            }
        }
    }
}

// Bends the fingers of his open, empty hands at surfaces, the other hand, the hilt and the
// scabbard (fingers.txt, with open_hand.txt). Not in a grip, which only the anchors make.
// After everything that moves his hands, the sword or the scabbard.
void BendFingers(uintptr_t job, uintptr_t joints, uint32_t count,
                 const nativedraw::SwordDraw::Output& draw) {
    constexpr uint32_t kEach = 25;             // joints in a hand
    constexpr float kHandle = 1.0f;            // cm thick: the game's fingers are this close
    constexpr float kSheath = 2.5f;            // its box is 5 cm wide
    constexpr float kPalm = 1.2f;              // half of how thick a palm is
    constexpr int kParts = 4;                  // of the curved scabbard
    constexpr float kOtherHand = 30.0f;        // cm: closer than this, it counts
    static std::mutex mutex;
    static std::vector<float> m;
    static fingers::Ease ease[2][fingers::kFingers];
    static fingers::Ease tipEase[2][fingers::kFingers];
    static LARGE_INTEGER last{};
    static uint64_t logTick = 0;
    static unsigned bends = 0, images = 0;
    static float before[2][fingers::kFingers] = {};
    static float nearest = 1.0e6f, furthest = 0.0f, worst = 1.0e6f, closest = 1.0e6f;
    static double slowest = 0.0;
    std::lock_guard lock(mutex);
    float world[16]{}, sword[16]{}, sheath[16]{};
    if (!g_fingers.load(std::memory_order_relaxed) ||
        g_control.load(std::memory_order_relaxed) < 1.0f ||
        !g_jinArms.load(std::memory_order_relaxed) ||
        count <= fingers::kHands[1] + kEach || !ReadFloats(job, world, 16) ||
        !nativesword::Rigid(world)) {
        for (int side = 0; side < 2; ++side) {
            for (int i = 0; i < fingers::kFingers; ++i) {
                ease[side][i] = tipEase[side][i] = fingers::Ease();
            }
        }
        std::memset(before, 0, sizeof(before));
        return;
    }
    LARGE_INTEGER time{}, frequency{}, done{};
    QueryPerformanceCounter(&time);
    QueryPerformanceFrequency(&frequency);
    const float dt = static_cast<float>(static_cast<double>(time.QuadPart - last.QuadPart) /
                                        static_cast<double>(frequency.QuadPart));
    last = time;
    const uint64_t now = GetTickCount64();
    m.resize((fingers::kHands[1] + kEach) * 16);
    for (const uint32_t hand : fingers::kHands) {
        if (!ReadFloats(joints + hand * 0x40, m.data() + hand * 16, kEach * 16)) {
            return;
        }
    }
    // The hilt, and the curved scabbard in straight parts.
    const bool known = draw.state != nativedraw::State::Unknown;
    const bool haveSword = known &&
                           ReadFloats(joints + nativesword::kProps[0] * 0x40, sword, 16) &&
                           nativesword::Rigid(sword);
    const bool haveSheath = known &&
                            ReadFloats(joints + nativesword::kProps[1] * 0x40, sheath, 16) &&
                            nativesword::Rigid(sheath);
    float hilt[2][3] = {}, line[kParts + 1][3] = {};
    const float ends[2][3] = {{0.0f, 0.0f, hilt::kBottom}, {0.0f, 0.0f, hilt::kRightHigh}};
    nativedraw::ToModel(ends[0], sword, hilt[0]);
    nativedraw::ToModel(ends[1], sword, hilt[1]);
    for (int i = 0; i <= kParts; ++i) {
        const float z = nativedrop::kScabbardBody.to * static_cast<float>(i) / kParts;
        const float at[3] = {0.0f, nativedraw::CurveY(z, g_swordCurve.load(
                                       std::memory_order_relaxed),
                                   g_swordLevel.load(std::memory_order_relaxed)), z};
        nativedraw::ToModel(at, sheath, line[i]);
    }
    const auto held = [&](const float p[3]) {
        float least = 1.0e6f;
        if (haveSword) {
            least = fingers::ToSegment(p, hilt[0], hilt[1]) - kHandle;
        }
        for (int i = 0; i < kParts && haveSheath; ++i) {
            least = std::fmin(least, fingers::ToSegment(p, line[i], line[i + 1]) - kSheath);
        }
        return least;
    };
    FingerSurface surfaces[2][fingers::kFingers][kFingerRays];
    {
        std::lock_guard shared(g_touchMutex);
        if (g_fingerSurfaceTick != 0 && now - g_fingerSurfaceTick <= 100) {
            std::memcpy(surfaces, g_fingerSurface, sizeof(surfaces));
        }
    }
    for (auto& side : surfaces) {  // to his own space
        for (auto& finger : side) {
            for (FingerSurface& one : finger) {
                float at[3], out[3];
                one.known = one.known && nativedraw::ToLocal(one.at, world, at);
                for (int row = 0; row < 3 && one.known; ++row) {
                    out[row] = nativearms::Dot(one.out, world + row * 4);
                }
                if (one.known) {
                    std::memcpy(one.at, at, sizeof(at));
                    std::memcpy(one.out, out, sizeof(out));
                }
            }
        }
    }
    const float* leftAt = m.data() + fingers::kHands[0] * 16 + 12;
    const float* rightAt = m.data() + fingers::kHands[1] * 16 + 12;
    const bool together = std::hypot(leftAt[0] - rightAt[0], leftAt[1] - rightAt[1],
                                     leftAt[2] - rightAt[2]) < kOtherHand;
    for (int side = 0; side < 2; ++side) {
        const uint32_t hand = fingers::kHands[side];
        fingers::Finger other[fingers::kFingers];
        bool haveOther[fingers::kFingers] = {};
        for (int i = 0; i < fingers::kFingers; ++i) {
            haveOther[i] = together && fingers::Read(m.data(), 1 - side, i, &other[i]);
        }
        const float free = g_fingerFree[side].load(std::memory_order_relaxed);
        float palm[4][2][3] = {};  // the other hand's, from its wrist to each knuckle
        for (int i = 0; i < 4 && together; ++i) {
            const float* wrist = m.data() + fingers::kHands[1 - side] * 16 + 12;
            const float* knuckle =
                m.data() + (fingers::kHands[1 - side] + fingers::kChain[i][1]) * 16 + 12;
            std::memcpy(palm[i][0], wrist, sizeof(palm[i][0]));
            std::memcpy(palm[i][1], knuckle, sizeof(palm[i][1]));
        }
        float points[fingers::kFingers][kFingerRays][3] = {};
        bool all = true;
        // The same points that stop the hand (see HandTouch.h).
        float body[handtouch::kPoints][3];
        for (int j = 0; j < handtouch::kPoints; ++j) {
            const float* own = m.data() + hand * 16;
            const float along = (side == 0 ? 1.0f : -1.0f) * handtouch::kAlong[j];
            const float across = (side == 0 ? -1.0f : 1.0f) * handtouch::kAcross[j];
            for (int k = 0; k < 3; ++k) {
                body[j][k] = own[12 + k] + own[k] * along + own[8 + k] * across;
            }
        }
        for (int i = 0; i < fingers::kFingers; ++i) {
            fingers::Finger finger;
            if (!fingers::Read(m.data(), side, i, &finger)) {
                all = false;
                ease[side][i] = tipEase[side][i] = fingers::Ease();
                continue;
            }
            // How much closer the hand can get to what is near this finger.
            float clear = 1.0e6f;
            for (const FingerSurface& one : surfaces[side][i]) {
                float least = 1.0e6f;
                for (int j = 0; j < handtouch::kPoints && one.known; ++j) {
                    least = std::fmin(least, fingers::ToPatch(body[j], one.at, one.out) -
                                                 handtouch::kRadius[j]);
                }
                clear = std::fmin(clear, least);
            }
            const float nearer = std::fmax(0.0f, clear);
            nativedraw::ToModel(finger.joint[2], world, points[i][0]);
            nativedraw::ToModel(finger.tip, world, points[i][1]);
            nativedraw::ToModel(finger.joint[1], world, points[i][2]);
            const auto solid = [&](const float p[3], float moved) {
                float least = 1.0e6f;
                for (const FingerSurface& one : surfaces[side][i]) {
                    if (one.known) {
                        const float at[3] = {one.at[0] + one.out[0] * moved,
                                             one.at[1] + one.out[1] * moved,
                                             one.at[2] + one.out[2] * moved};
                        least = std::fmin(least, fingers::ToPatch(p, at, one.out));
                    }
                }
                return least;
            };
            const auto around = [&](const float p[3]) {
                float least = 1.0e6f;
                for (int j = 0; j < 4 && together; ++j) {
                    least = std::fmin(least, fingers::ToSegment(p, palm[j][0], palm[j][1]) -
                                                 kPalm);
                }
                for (int j = 0; j < fingers::kFingers; ++j) {
                    if (haveOther[j]) {
                        const fingers::Finger& o = other[j];
                        least = std::fmin(least, fingers::ToSegment(p, o.joint[1], o.joint[2]) -
                                                     fingers::kRadius);
                        least = std::fmin(least, fingers::ToSegment(p, o.joint[2], o.joint[3]) -
                                                     fingers::kRadius);
                        least = std::fmin(least, fingers::ToSegment(p, o.joint[3], o.tip) -
                                                     fingers::kRadius);
                    }
                }
                return least;
            };
            const auto things = [&](const float p[3]) { return std::fmin(around(p), held(p)); };
            const auto everything = [&](const float p[3]) {
                return std::fmin(solid(p, 0.0f), things(p));
            };
            float share = 0.0f, tip = 0.0f;
            if (free > 0.0f) {
                share = fingers::Prepare(
                    finger, i, before[side][i], clear,
                    [&](const float p[3]) { return solid(p, nearer); },
                    [&](const float p[3]) { return solid(p, 0.0f); }, &tip);
                const float other_ = fingers::React(finger, i, before[side][i], things);
                if (std::fabs(other_) > std::fabs(share)) {
                    share = tip = other_;
                }
                float turn[3];
                fingers::TurnsFor(finger, i, share, tip, turn);
                if (fingers::GapOf(finger, turn, things) < 0.0f) {
                    tip = share;  // ahead of the rest, it would be in something else
                }
                // One of them may have moved it into the other.
                const float left = fingers::Gap(finger, i, share, everything);
                if (left < -0.05f) {
                    const float both = fingers::Solve(finger, i, share, 0.0f, everything);
                    if (fingers::Gap(finger, i, both, everything) > left) {
                        share = tip = both;
                    }
                }
                nearest = std::fmin(nearest, fingers::Gap(finger, i, 0.0f, everything));
                worst = std::fmin(worst, fingers::Gap(finger, i, share, everything));
                closest = std::fmin(closest, clear);
                furthest = std::fmax(furthest, std::fabs(share));
            }
            before[side][i] = share;
            bends += share != 0.0f;
            const float eased = ease[side][i].Update(share, dt) * free;
            const float easedTip = tipEase[side][i].Update(tip, dt) * free;
            if (eased != 0.0f || easedTip != 0.0f) {
                float turn[3];
                fingers::TurnsFor(finger, i, eased, easedTip, turn);
                fingers::ApplyTurns(m.data(), side, i, finger, turn);
                for (int k = 1; k < 4; ++k) {
                    const uint32_t joint = hand + fingers::kChain[i][k];
                    WriteJoint(joints, joint, m.data() + joint * 16);
                }
            }
        }
        std::lock_guard shared(g_touchMutex);
        g_fingerTick[side] = all ? now : 0;
        std::memcpy(g_fingerPoints[side], points, sizeof(points));
        const float* y = m.data() + hand * 16 + 4;
        for (int k = 0; k < 3; ++k) {  // left palm +Y, right palm -Y
            const float palm = y[0] * world[k] + y[1] * world[4 + k] + y[2] * world[8 + k];
            g_fingerPalm[side][k] = side == 0 ? palm : -palm;
        }
    }
    QueryPerformanceCounter(&done);
    slowest = std::fmax(slowest, 1.0e6 * static_cast<double>(done.QuadPart - time.QuadPart) /
                                     static_cast<double>(frequency.QuadPart));
    ++images;
    if (now - logTick >= 1000) {
        if (bends > 0) {
            Log("fingers: %.1f bent an image by up to %.0f%%, the nearest thing %.1f cm away "
                "before that and %.1f after, the hand %.1f cm from stopping, hands %s, %.0f us "
                "at most", static_cast<double>(bends) / images, furthest * 100.0f, nearest,
                worst, std::fmin(closest, 99.0f), together ? "together" : "apart", slowest);
        }
        bends = images = 0;
        slowest = 0.0;
        nearest = worst = closest = 1.0e6f;
        furthest = 0.0f;
        logTick = now;
    }
}

void CullNearEye(uintptr_t job, uintptr_t joints, uint32_t count, const HandFrame& frame);
bool HideInSphere(uintptr_t job, uintptr_t joints, uint32_t count, const HandFrame& frame);
bool ConeCull(uintptr_t job, uintptr_t joints, uint32_t count, const HandFrame& frame);
void WatchBowJob(uintptr_t job, uintptr_t joints);
void HoldBowThings(uintptr_t job, uintptr_t joints, bool bowOut);
void PublishKnuckles(uintptr_t job, uintptr_t joints);
void NockArrow(uintptr_t job, uintptr_t joints, const nativesword::Before& before, bool bowOut);

// One arm, with nothing kept for play (PoseArmSafely keeps the elbow for the gadgets).
bool PoseCutsceneArmSafely(uintptr_t joints, uint32_t count, int side,
                           const nativearms::HandTarget& target,
                           const nativearms::ElbowGuide& guide) {
    __try {
        return nativearms::PoseArm(reinterpret_cast<float*>(joints), count, side, target, guide);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// A cutscene from his eyes (docs/CUTSCENE-POV.md, "Arms"): the player's tracked hands get a
// share of his arms while the scene leaves them calm (cutscenepov::ArmBlend, cutscene_arms.txt).
// The scene keeps the rest of his body. The controllers are placed as in play (PoseJinArms):
// from the eye, turned from XR space by the view's heading.
void PoseCutsceneArms(uintptr_t job, uintptr_t joints, uint32_t count) {
    cutscenepov::ArmSettings settings;
    PovHands hands;
    {
        std::lock_guard lock(g_povArmsMutex);
        settings = g_povArms;
        hands = g_povHands;
    }
    static std::mutex mutex;
    static cutscenepov::ArmBlend blend[2];
    static LARGE_INTEGER last{};
    static uint64_t lastLog = 0;
    static float most[2] = {}, fastest[2] = {};
    static int posed[2] = {}, images = 0;
    std::lock_guard lock(mutex);
    LARGE_INTEGER time{}, frequency{};
    QueryPerformanceCounter(&time);
    QueryPerformanceFrequency(&frequency);
    const float dt = last.QuadPart == 0
                         ? 0.0f
                         : static_cast<float>(static_cast<double>(time.QuadPart - last.QuadPart) /
                                              static_cast<double>(frequency.QuadPart));
    last = time;
    const uint64_t now = GetTickCount64();
    float world[16]{};  // his root: rows forward, left, up, position
    bool usable = settings.share > 0.0f && hands.tick != 0 && now - hands.tick <= 100 &&
                  ReadFloats(job, world, 16);
    for (int row = 0; row < 3 && usable; ++row) {
        const float* axis = world + row * 4;
        usable = std::fabs(nativearms::Dot(axis, axis) - 1.0f) < 0.02f;
    }
    float chest[(nativespine::kChest + 1) * 16]{};
    nativespine::Torso torso;
    usable = usable && ReadFloats(joints, chest, (nativespine::kChest + 1) * 16) &&
             nativespine::ReadTorso(chest, nativespine::kChest + 1, &torso);
    if (!usable) {
        blend[0].Reset();
        blend[1].Reset();
        return;
    }
    const auto toModel = [&world](const float v[3], float out[3]) {
        for (int row = 0; row < 3; ++row) {
            out[row] = nativearms::Dot(v, world + row * 4);
        }
    };
    ++images;
    for (int side = 0; side < 2; ++side) {
        const nativearms::ArmJoints& arm = nativearms::kArms[side];
        float shoulder[3]{}, hand[3]{}, wrist[3]{};
        const bool read = ReadFloats(joints + arm.upper * 0x40 + 0x30, shoulder, 3) &&
                          ReadFloats(joints + arm.hand * 0x40 + 0x30, hand, 3);
        for (int i = 0; i < 3; ++i) {
            wrist[i] = read ? hand[i] - shoulder[i] : NAN;  // the scene's, before our edit
        }
        float position[3]{}, orientation[4]{};
        const uint64_t tick = xr::HandPoseTickMs(side);
        const bool tracked = tick != 0 && now - tick <= 100 &&
                             xr::HandPose(side, position, orientation);
        const float share = blend[side].Update(wrist, tracked, true, dt, settings);
        most[side] = std::fmax(most[side], share);
        fastest[side] = std::fmax(fastest[side], blend[side].speed());
        if (!(share > 0.0f)) {
            continue;
        }
        float stage[3], game[3], turned[3], grip[3], axes[3][3];
        for (int i = 0; i < 3; ++i) {
            stage[i] = position[i] - hands.recenter[i];
        }
        cameramath::StageToGame(stage, game);
        cameramath::Yaw(hands.turn, game, turned);
        for (int i = 0; i < 3; ++i) {
            turned[i] = hands.eye[i] + turned[i] * 100.0f - world[12 + i];  // from his root
        }
        toModel(turned, grip);
        for (int axis = 0; axis < 3; ++axis) {
            float unit[3] = {0.0f, 0.0f, 0.0f};
            unit[axis] = 1.0f;
            cameramath::Rotate(orientation, unit, stage);
            cameramath::StageToGame(stage, game);
            cameramath::Yaw(hands.turn, game, turned);
            toModel(turned, axes[axis]);
        }
        nativearms::HandTarget target = nativearms::TargetFromGrip(
            side, grip, axes[0], axes[1], axes[2], g_palmLength.load(std::memory_order_relaxed),
            g_palmDepth.load(std::memory_order_relaxed));
        if (!BlendHandSafely(reinterpret_cast<const float*>(joints), count, side, share, &target,
                             share)) {
            continue;
        }
        nativearms::ElbowGuide guide;
        nativespine::TorsoElbows(torso, side, &guide);
        guide.start = g_liftStart.load(std::memory_order_relaxed) * 0.0174532925f;
        guide.full = g_liftFull.load(std::memory_order_relaxed) * 0.0174532925f;
        if (PoseCutsceneArmSafely(joints, count, side, target, guide)) {
            ++posed[side];
        }
    }
    if (now - lastLog >= 1000) {
        lastLog = now;
        Log("cutscene: arms (share %.2f): the player's share up to %.2f left, %.2f right; the "
            "scene's wrists up to %.0f and %.0f cm/s; posed %d and %d of %d images",
            settings.share, most[0], most[1], fastest[0], fastest[1], posed[0], posed[1],
            images);
        most[0] = most[1] = fastest[0] = fastest[1] = 0.0f;
        posed[0] = posed[1] = images = 0;
    }
}

void OnModelPoseDone(SafetyHookContext& ctx) {
    const uintptr_t job = static_cast<uintptr_t>(ctx.rbx);
    const uintptr_t joints = static_cast<uintptr_t>(ctx.rsi);
    uintptr_t output = 0;
    uintptr_t countField = 0;
    if (!joints || !ReadPointer(job + kJobOutput, &output)) {
        return;
    }
    if (IsHorseOutput(output)) {
        OnHorsePoseDone(job, output, joints);
        return;
    }
    if (!IsHeroOutput(output)) {
        deathprobe::OnPoseJob(job, joints, output);  // death_probe.txt: a traced corpse's job
        ReinAttachJob(job, joints);  // rein_attach_probe.txt
        WatchBowJob(job, joints);  // vr_bow.txt: the bow's own skeleton, while it is out
        return;
    }
    if (!ReadPointer(job + kJobCount, &countField)) {
        return;
    }
    // Jin's job writes palette + 0x40 and has 655 joints, so joint i is matrix i.
    const uint32_t count = static_cast<uint32_t>(countField);
    if (count != kHeroJoints) {
        PublishForeignHead(job, joints, count);  // young Jin in the flashback (HeroRig.h)
        return;
    }
    NoteHeroRig(count, herorig::Verdict::Grown);
    g_foreignHeadTick.store(0, std::memory_order_relaxed);
    PublishHeadOffset(job, joints);  // before any edit
    const int poseTest = g_poseTest.load(std::memory_order_relaxed);
    if (poseTest == 1 || poseTest == 3 || (poseTest == 2 && NextImageIsRightEye())) {
        uint32_t first = 0;
        uint32_t end = count;
        if (poseTest == 3) {
            first = g_poseTestFirst.load(std::memory_order_relaxed);
            end = g_poseTestLast.load(std::memory_order_relaxed) + 1;
        }
        if (first < end && end <= count && RaiseJoints(joints, first, end)) {
            g_poseTestEdits.fetch_add(1, std::memory_order_relaxed);
        } else {
            g_poseTestFailures.fetch_add(1, std::memory_order_relaxed);
        }
    }
    if (CutscenePovActive()) {
        // A cutscene seen from his eyes: the game keeps his body; the head goes, and the
        // player has a share of his arms while the scene leaves them calm.
        headwear::NoteFirstPerson();  // his hidden parts stay out of the view
        PoseCutsceneArms(job, joints, count);
        RaiseKatana({}, false);  // a hilt the thumb held up goes back on its own joint
        if (g_headJointsReady.load(std::memory_order_acquire) &&
            g_hideHead.load(std::memory_order_relaxed) && CollapseHead(joints, count)) {
            g_headHidden.fetch_add(1, std::memory_order_relaxed);
        }
        return;
    }
    if (!InFirstPersonVr()) {
        RaiseKatana({}, false);  // a hilt the thumb held up goes back on its own joint
        return;
    }
    headwear::NoteFirstPerson();  // hide_hair.txt and the rest: only through his eyes
    if (ReuseLeftPose(g_heldJin, job, output, joints, count, PairHoldWanted())) {
        return;  // already has every edit, including the hidden head
    }
    const nativesword::Before props = RememberProps(joints);  // before any edit below
    const HandFrame frame = SampleHands();  // one sample for the spine and the arms
    bool hidden = false;
    // anchor_bubble.txt: the anchor joint before the player's lean and drop, and as drawn.
    const int bubbleJoint = BubbleSettings().joint;
    float bubbleBody[3]{};
    bool bubbleBodyRead = false;
    if (g_bodyFollow.load(std::memory_order_relaxed)) {
        float drop = 0.0f;
        float up[3]{}, root[3]{};
        const Stance stance = TurnJin(job, joints, count, frame);
        hidden = stance.hidden;
        g_jinHiddenNow.store(hidden, std::memory_order_relaxed);
        bubbleBodyRead = BubbleJointFromRoot(job, joints, count, bubbleJoint, bubbleBody);
        if (PoseJinSpine(job, joints, count, frame, stance.turn, stance.stride,
                         stance.control, stance.speed, &drop, up, root) &&
            g_legFollow.load(std::memory_order_relaxed)) {
            PoseJinLegs(joints, count, drop, up, stance);
            StepJinFeet(joints, count, up, stance);
        }
    } else {
        g_jinHiddenNow.store(false, std::memory_order_relaxed);
        g_bodyTurn.store(0.0f, std::memory_order_relaxed);
        g_upright.store(0.0f, std::memory_order_relaxed);
        g_control.store(1.0f, std::memory_order_relaxed);
        bubbleBodyRead = BubbleJointFromRoot(job, joints, count, bubbleJoint, bubbleBody);
    }
    {
        float bubbleDrawn[3]{};
        if (bubbleBodyRead &&
            BubbleJointFromRoot(job, joints, count, bubbleJoint, bubbleDrawn)) {
            PublishBubbleNeck(bubbleJoint, bubbleBody, bubbleDrawn);
        }
    }
    nativedraw::SwordDraw::Output draw;
    float scabbard[16]{};
    LateArm late;
    if (g_jinArms.load(std::memory_order_relaxed)) {
        PinScabbard(joints);
        draw = PoseJinArms(job, joints, count, frame, props, scabbard, &late);
        // While the game has his arms (climbing or rolling), no button may draw it, and
        // it stays where it was: in the scabbard unless the player drew it.
        const int drawn = draw.state == nativedraw::State::Unknown &&
                                  g_swordDraw.load(std::memory_order_relaxed)
                              ? SwordDrawn()
                              : -1;
        if (drawn >= 0 &&
            ReadFloats(joints + nativedraw::kScabbard * 0x40, scabbard, 16)) {
            const bool out = g_swordOut.load(std::memory_order_relaxed);
            draw.state = out          ? nativedraw::State::Held
                         : drawn == 1 ? nativedraw::State::Sheathed
                                      : nativedraw::State::Stored;
            draw.place = !out ? 1.0f : 0.0f;
            float root[16]{};
            if (ReadFloats(job, root, 16)) {
                ShowFallen(root, scabbard, &draw);  // or where it fell
                ShowFallenScabbard(root, scabbard, &draw);
            }
            xr::SwordState buttons;
            buttons.known = true;
            buttons.stored = !out;
            buttons.tanto = g_tantoOut.load(std::memory_order_relaxed) ||
                            g_tantoOutLeft.load(std::memory_order_relaxed);
            xr::SetSword(buttons);
        }
    }
    HoldProps(joints, props);  // after everything that moves his hands
    if (g_anchors.load(std::memory_order_relaxed) &&
        draw.state == nativedraw::State::Held) {
        const uint32_t sword = nativesword::kProps[0];
        // The blade follows his hand as far as the player turns it (in a finisher, part).
        const float control = g_jinArms.load(std::memory_order_relaxed)
                                  ? std::fmax(g_control.load(std::memory_order_relaxed),
                                              g_turnShare.load(std::memory_order_relaxed))
                                  : 0.0f;  // the game has his arms, and its own grip
        float hand[16]{}, game[16]{}, steady[16]{}, joint[16]{};
        // From the hand that holds it, its way (dual_wield.txt, HeldBlade.h): with neither
        // changed, hilt::SwordFromHand of the right hand at its slide, as before.
        heldblade::Spec spec = KatanaSpec();
        spec.slide = g_hiltSlide.load(std::memory_order_relaxed);
        if (control > 0.0f &&
            ReadFloats(joints + nativesword::kHands[spec.side] * 0x40, hand, 16) &&
            heldblade::FromHand(spec, hand, steady)) {
            if (control >= 1.0f) {
                WriteJoint(joints, sword, steady);
            } else if (ReadFloats(joints + sword * 0x40, game, 16) &&
                       nativedraw::Blend(game, steady, control, joint)) {
                WriteJoint(joints, sword, joint);
            }
        }
    }
    const bool bowOnHand = BowOnHand();
    arbiter::NoteBowOnHand(bowOnHand);  // no sword fight with the bow out (the combat arbiter)
    const bool bowOut = BowOut(bowOnHand);  // vr_bow.txt: then 637 and 639 are the arrow and bow
    RaiseKatana(draw, bowOut);  // the thumb's koiguchi shows: the stored katana on 637
    PlaceSword(joints, scabbard, draw, bowOut);
    HoldBowThings(job, joints, bowOut);  // after HoldProps put the arrow in the right hand
    if (draw.state != nativedraw::State::Unknown && !bowOut) {
        PullItems(job, joints, draw.state);
    }
    if (draw.state == nativedraw::State::Held) {
        WeighBlade(job, joints, frame, draw);
    }
    float unpushed[16]{};
    const bool bladeHeld =
        draw.state == nativedraw::State::Held &&
        ReadFloats(joints + nativesword::kProps[0] * 0x40, unpushed, 16);
    for (int k = 0; k < 3 && bladeHeld; ++k) {
        unpushed[12 + k] -= late.recoil[k];  // nor the hand's push (recoil.txt)
    }
    // The push (recoil.txt) once an image, for the blade in the right hand: the katana here,
    // or the tanto after PoseTanto has put it in the hand (HeldBlade.h).
    TantoPose tantoPose;
    {
        std::lock_guard pose(g_tantoPoseMutex);
        tantoPose = g_tantoPose;
    }
    const bool tantoOut = tantoPose.tick != 0 && GetTickCount64() - tantoPose.tick <= 100 &&
                          tantoPose.state != tanto::State::Stored;
    // The first blade's push (dual_wield.txt FirstBlade): the katana whenever it is in a hand.
    if (!tantoOut || bladeHeld) {
        KickBlade(job, joints, bladeHeld, nativesword::kProps[0],
                  g_anchors.load(std::memory_order_relaxed)
                      ? hilt::Middle(g_hiltSlide.load(std::memory_order_relaxed))
                      : nativeweight::kPivot[2]);  // the last change to the sword
    }
    WeighScabbard(job, joints, frame, draw);
    PoseLateArm(joints, count, late, draw);
    LightScabbard(job, joints, draw);
    PoseFingers(joints, count, draw, bowOut);
    BendFingers(job, joints, count, draw);
    KeepOthers(joints, count, draw);
    TraceBodyGap(job, joints, count, frame);  // the combat arbiter's 'body:' lines
    // dual_wield.txt (DualWield.h FirstBlade): with the katana in a hand, it is the first blade
    // for real hits and blocks, and the tanto in the other hand the second (its own track).
    ShowBlade(job, bladeHeld ? unpushed : nullptr);
    PoseTanto(job, joints, count, frame.turn, late.recoil,
              bladeHeld);  // tanto.txt: after ShowBlade, its blade instead (or the second)
    if (tantoOut && !bladeHeld) {
        // Its push as the katana's: on the joint it hangs on while out (only when it is that
        // joint's own place, tanto.txt `attach`), round the hand on its handle.
        const bool tantoHeld = TantoHeldNow() && tantoPose.attach && tantoPose.safe;
        KickBlade(job, joints, tantoHeld, tantoPose.joint, TantoSpec(tantoPose).hand);
    }
    // eye_sphere_hide.txt (the eye anchor's): only what of the head reaches into its sphere.
    const bool sphereHide = !g_cameraLegacy.load(std::memory_order_relaxed) &&
                            g_sphereHide.load(std::memory_order_relaxed);
    if (g_headJointsReady.load(std::memory_order_acquire) &&
        g_hideHead.load(std::memory_order_relaxed) &&
        (ConeCull(job, joints, count, frame) ||  // body_cull.txt: the cone, or else
         (sphereHide ? HideInSphere(job, joints, count, frame) : CollapseHead(joints, count))) &&
        g_headHidden.fetch_add(1, std::memory_order_relaxed) == 0) {
        Log("camlock: collapsing jin's head joints in the model-space pose (check on "
            "screen)");
    }
    PublishKnuckles(job, joints);  // vr_bow.txt: the arrow's line, from his drawn hands
    NockArrow(job, joints, props, bowOut);  // the 7th number 3: the arrow between the fingers
    CullNearEye(job, joints, count, frame);
    if (hidden) {
        HideBody(job, joints, count);  // after every other edit
    }
    KeepLeftPose(g_heldJin, job, output, joints, count, PairHoldWanted());
}

// eye_sphere_hide.txt: of Jin's head (the face, hair, helmet and mask: joints 17 to 493), only
// the joints whose parts reach into the eye anchor's sphere are hidden (EyeAnchor.h
// SphereHide), instead of the whole head (CollapseHead). The sphere is where the view is (the
// player's head pose included), as CullNearEye has it. Falls back to the whole head when the
// view is not known. Returns whether the head was edited.
bool SphereHideSafely(eyeanchor::SphereHide& hide, uintptr_t joints, uint32_t count,
                      const float centre[3], float radius, float margin) {
    __try {
        return hide.Apply(reinterpret_cast<float*>(joints), count, centre, radius, margin);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool HideInSphere(uintptr_t job, uintptr_t joints, uint32_t count, const HandFrame& frame) {
    static std::mutex mutex;
    static eyeanchor::SphereHide hide;
    static uint64_t lastLog = 0;
    std::lock_guard lock(mutex);
    float world[16]{};
    eyeanchor::Settings settings;
    {
        std::lock_guard settingsLock(g_anchorSettingsMutex);
        settings = g_anchorSettings;
    }
    float centre[3];
    bool known = frame.tick && GetTickCount64() - frame.tick <= 100 && ReadFloats(job, world, 16);
    for (int row = 0; row < 3 && known; ++row) {
        centre[row] = nativearms::Dot(frame.viewFromRoot, world + row * 4);
    }
    if (!known || !SphereHideSafely(hide, joints, count, centre, settings.radius, settings.margin)) {
        hide.Clear();
        return CollapseHead(joints, count);
    }
    const uint64_t now = GetTickCount64();
    if (now - lastLog >= 1000) {
        lastLog = now;
        Log("anchor: %u of %u head joints in the sphere hidden (radius %.0f cm, margin %.0f cm, "
            "parts %.0f cm)",
            hide.count(), eyeanchor::kHeadLast - eyeanchor::kHeadFirst + 1, settings.radius,
            settings.margin, eyeanchor::kPart);
    }
    return true;
}

// body_cull.txt (BodyCull.h, docs/BODY-CULL-PLAN.md): instead of the whole head, only the
// joints of his head, collar and shoulder pads whose parts may reach into a cone in front of
// the view, past its near plane, are shrunk. False when it is off or the view is not known (the
// caller then hides the head as before).
bool ConeCullSafely(bodycull::Cull& cull, uintptr_t joints, uint32_t count, const float eye[3],
                    const float forward[3], const bodycull::Settings& settings) {
    __try {
        return cull.Apply(reinterpret_cast<float*>(joints), count, eye, forward, settings);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool ConeCull(uintptr_t job, uintptr_t joints, uint32_t count, const HandFrame& frame) {
    static std::mutex mutex;
    static bodycull::Cull cull;
    static uint64_t lastLog = 0;
    bodycull::Settings settings;
    {
        std::lock_guard settingsLock(g_bodyCullMutex);
        settings = g_bodyCull;
    }
    {
        // Never past the view's own near plane (view_near.txt), or a part between the two
        // would be neither cut by it nor hidden.
        std::lock_guard nearLock(g_viewNearMutex);
        settings.nearCm = std::fmin(settings.nearCm,
                                    g_viewNear.on ? g_viewNear.cm : viewnear::kGameCm);
    }
    std::lock_guard lock(mutex);
    float world[16]{};
    const bool known = settings.on && frame.tick && GetTickCount64() - frame.tick <= 100 &&
                       ReadFloats(job, world, 16);
    float eye[3], forward[3];
    for (int row = 0; row < 3 && known; ++row) {
        eye[row] = nativearms::Dot(frame.viewFromRoot, world + row * 4);
        forward[row] = nativearms::Dot(frame.viewForward, world + row * 4);
    }
    if (!known || !ConeCullSafely(cull, joints, count, eye, forward, settings)) {
        cull.Clear();
        return false;
    }
    const uint64_t now = GetTickCount64();
    if (now - lastLog >= 1000) {
        lastLog = now;
        char list[200] = "";
        int used = 0;
        uint32_t runFirst = 0, runLast = 0;
        bool inRun = false;
        const auto flush = [&]() {
            if (inRun && used < 180) {
                used += runFirst == runLast
                            ? std::snprintf(list + used, sizeof(list) - used, " %u", runFirst)
                            : std::snprintf(list + used, sizeof(list) - used, " %u-%u", runFirst,
                                            runLast);
            }
            inRun = false;
        };
        for (uint32_t joint = 0; joint <= bodycull::kMostJoint; ++joint) {
            if (cull.hidden(joint)) {
                if (inRun && joint == runLast + 1) {
                    runLast = joint;
                } else {
                    flush();
                    runFirst = runLast = joint;
                    inRun = true;
                }
            }
        }
        flush();
        Log("bodycull: %u joints in the view cone hidden (%.0f deg, %.0f cm, past %.1f cm, "
            "parts %.0f cm; the rest of his head shown):%s",
            cull.count(), settings.angle, settings.length, settings.nearCm, settings.part,
            list);
    }
    return true;
}

// In the saddle, hides what comes close to the eye (see NearCull.h). After every other
// edit but hiding the body, so it sees where the parts really are.
bool CullSafely(nearcull::Cull& cull, uintptr_t joints, uint32_t count, const float eye[3],
                float radius, bool keepArms) {
    __try {
        return cull.Apply(reinterpret_cast<float*>(joints), count, eye, radius, keepArms);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void CullNearEye(uintptr_t job, uintptr_t joints, uint32_t count, const HandFrame& frame) {
    static std::mutex mutex;
    static nearcull::Cull cull;
    std::lock_guard lock(mutex);
    float world[16]{};  // Jin's root: rows forward, left, up, position
    // In the saddle, and in the game's own moves on foot (finishers, counters): there his
    // arms swing through the view (bout 26), so they may be hidden too, further out.
    const bool inMove = HeroRiding() == 0 && HeroInFinisher();
    // anchor_bubble.txt's near_hide: on foot too, his trunk's parts nearer the eye than about
    // the near plane are hidden instead of cut open by it (the arms and hands kept).
    const float bubbleHide = BubbleSettings().nearHide;
    const bool onFootHide = HeroRiding() == 0 && !inMove && BubbleOwnsView() && bubbleHide > 0.0f;
    const float radius = inMove        ? nearcull::kMoveRadius
                         : onFootHide ? bubbleHide
                                      : g_cullRadius.load(std::memory_order_relaxed);
    if ((HeroRiding() != 1 && !inMove && !onFootHide) || !(radius > 0.0f) || !frame.tick ||
        GetTickCount64() - frame.tick > 100 || !ReadFloats(job, world, 16)) {
        cull.Clear();
        g_culled.store(0, std::memory_order_relaxed);
        return;
    }
    float eye[3];  // the view, in his model space
    for (int row = 0; row < 3; ++row) {
        eye[row] = nativearms::Dot(frame.viewFromRoot, world + row * 4);
    }
    if (!CullSafely(cull, joints, count, eye, radius, !inMove)) {
        cull.Clear();
    }
    g_culled.store(cull.count(), std::memory_order_relaxed);
    static uint32_t lastFirst = 0;
    static uint64_t lastLog = 0;
    const uint64_t now = GetTickCount64();
    uint32_t first = 0;
    for (uint32_t joint = nearcull::kFirst; joint <= nearcull::kLast && !first; ++joint) {
        first = cull.hidden(joint) ? joint : 0;
    }
    if (now - lastLog >= 1000 && (cull.count() > 0 || lastFirst != 0)) {
        lastLog = now;
        lastFirst = first;
        char list[160] = "";
        int used = 0;
        for (uint32_t joint = nearcull::kFirst; joint <= nearcull::kLast && used < 140; ++joint) {
            if (cull.hidden(joint)) {
                used += std::snprintf(list + used, sizeof(list) - used, " %u", joint);
            }
        }
        Log("%s: %u joints near the eye hidden (within %.0f cm):%s",
            inMove ? "move" : onFootHide ? "anchor: bubble near_hide" : "ride", cull.count(),
            radius, list);
    }
}

// Remembers the palette of the horse Jin rides, or forgets it when he is off it.
void UpdateHorse(uintptr_t pawn) {
    uintptr_t mount = 0, vtable = 0, palette = 0;
    const bool read = ReadPointer(pawn + kPawnMount, &mount);
    const bool horse = read && mount && ReadPointer(mount, &vtable) &&
                       vtable == g_mainImageBase + kHorseVtable &&
                       ReadPointer(mount + kPawnPalette, &palette) && palette;
    if (horse) {
        g_lastHorse.store(mount, std::memory_order_relaxed);
    }
    if (!horse) {
        static std::atomic<uintptr_t> lastOther{0};
        if (read && mount && vtable && lastOther.exchange(vtable) != vtable) {
            Log("hold: not a known horse (vtable module+0x%llX), left alone",
                static_cast<unsigned long long>(vtable - g_mainImageBase));
        }
        for (auto& known : g_horsePalettes) {
            known.store(0, std::memory_order_release);
        }
        return;
    }
    for (const auto& known : g_horsePalettes) {
        if (known.load(std::memory_order_relaxed) == palette) {
            return;
        }
    }
    const uint32_t slot = g_horsePaletteNext.fetch_add(1, std::memory_order_relaxed) % 4;
    g_horsePalettes[slot].store(palette, std::memory_order_release);
    Log("hold: horse palette %p (slot %u)", reinterpret_cast<void*>(palette), slot);
}

// Jin's newest root, and the root and head of his latest skeleton pose (game cm).
// `front` is set to the way his drawn body faces, or left alone if that cannot be
// read. `follow`, if given, receives the eye anchor's head (HeadOffset::follow), or the
// same as `head`; `crouch` whether the game crouches him.
bool ReadHero(uintptr_t view, float liveRoot[3], float root[3], float head[3],
              float* front, float* follow = nullptr, bool* crouch = nullptr) {
    uintptr_t pawn = 0, vtable = 0, palette = 0;
    if (!ReadPointer(view + kViewPawn, &pawn) || !pawn || !ReadPointer(pawn, &vtable) ||
        vtable != g_mainImageBase + kHeroVtable ||
        !ReadPointer(pawn + kPawnPalette, &palette) || !palette) {
        return false;
    }
    RememberHeroPalette(palette);
    g_heroPawn.store(pawn, std::memory_order_release);
    roommove::SetJin(pawn);
    UpdateHorse(pawn);
    if (!ReadFloats(pawn + kPawnPosition, liveRoot, 3) ||
        !ReadFloats(palette + 0x30, root, 3) ||
        !ReadFloats(palette + (kHeadJoint + 1) * 0x40 + 0x30, head, 3)) {
        return false;
    }
    float matrix[12]{};  // rows forward, left, up
    if (ReadFloats(pawn + kPawnRoot, matrix, 12) &&
        std::fabs(nativearms::Dot(matrix, matrix) - 1.0f) < 0.02f &&
        std::fabs(nativearms::Dot(matrix + 8, matrix + 8) - 1.0f) < 0.02f) {
        *front = cameramath::WrapRadians(cameramath::Heading(matrix, matrix + 8) +
                                         g_bodyTurn.load(std::memory_order_relaxed));
    }
    {
        std::lock_guard lock(g_headOffsetMutex);
        if (g_headOffset.tick && GetTickCount64() - g_headOffset.tick <= 250) {
            for (int i = 0; i < 3; ++i) {
                head[i] = root[i] + g_headOffset.value[i];
                if (follow) {
                    follow[i] = root[i] + g_headOffset.follow[i];
                }
            }
            if (crouch) {
                *crouch = g_headOffset.crouch;
            }
        } else if (g_headHidden.load(std::memory_order_relaxed) != 0 &&
                   g_hideHead.load(std::memory_order_relaxed)) {
            return false;  // the published head joint may be an edited one
        }
    }
    float headDistance = 0.0f;
    float rootDistance = 0.0f;
    for (int i = 0; i < 3; ++i) {
        if (!std::isfinite(liveRoot[i]) || !std::isfinite(root[i]) || !std::isfinite(head[i])) {
            return false;
        }
        if (follow && !std::isfinite(follow[i])) {
            follow[i] = head[i];  // the caller sets NAN: no fresh anchor head
        }
        headDistance += (head[i] - root[i]) * (head[i] - root[i]);
        rootDistance += (liveRoot[i] - root[i]) * (liveRoot[i] - root[i]);
    }
    // A head further than 2.5 m from the root, or a skeleton more than 2 m behind
    // the pawn, is a torn read or a rig that is being replaced.
    return headDistance < 250.0f * 250.0f && rootDistance < 200.0f * 200.0f;
}

// Whether the game runs a finisher with Jin: one that a killing swing started (RealHit.h).
// The game's own sign of one is not known yet; record_states.txt records what to look for.
// The game's own moves of Jin's: its finishers, and a paired reaction of an enemy's to a VR
// swing (his block or parry pulls Jin in, bout 91: 'the animation fights too much, relinquish
// control to it at least at the same rate as finishers'). The combat arbiter says which, and
// for how long a pair may have him (CombatArbiter.h: at most 0.8 s, then the player's).
bool HeroInFinisher() { return arbiter::GameHasBody(); }

// Logs each (view, caller) pair once, and every change of the active main camera.
void LogCameraSite(uintptr_t view, uint32_t site, CameraKind kind) {
    static std::mutex mutex;
    static uintptr_t seenView[64]{};
    static uint32_t seenSite[64]{};
    static int seen = 0;
    static uint32_t activeSite = 0;
    static uint64_t lastSwitchLog = 0;
    float lens[6]{};  // +0x670 fov .. +0x684 tanV
    ReadFloats(view + 0x670, lens, 6);
    std::lock_guard lock(mutex);
    bool known = false;
    for (int i = 0; i < seen && !known; ++i) {
        known = seenView[i] == view && seenSite[i] == site;
    }
    if (!known && seen < 64) {
        seenView[seen] = view;
        seenSite[seen] = site;
        ++seen;
        Log("camlock: site ret=+0x%X kind=%s view=%p fov=%.3f aspect=%.3f", site,
            KindName(kind), reinterpret_cast<void*>(view), lens[0], lens[3]);
    }
    const uint64_t now = GetTickCount64();
    if (kind != CameraKind::Other && site != activeSite && now - lastSwitchLog >= 250) {
        activeSite = site;
        lastSwitchLog = now;
        Log("camlock: active camera ret=+0x%X kind=%s fov=%.3f native=%.3f aspect=%.3f", site,
            KindName(kind), lens[0], g_nativeFov.load(std::memory_order_relaxed), lens[3]);
    }
}

// The eye anchor (EyeAnchor.h, docs/EYE-ANCHOR.md): each mode proposes where the anchor goes,
// and the one resolver places it. `eye` has the legacy pieces' anchor on the way in (it seeds
// the resolver when the switch comes from camera_legacy.txt) and the resolver's on the way
// out. `head` is the eye anchor's head (it follows the game's crouch down), `root` his pose's
// root, `liveRoot` his newest.
void PlaceEyeAnchor(eyeanchor::Resolver& resolver, eyeanchor::CrouchGate& crouchGate,
                    eyeanchor::Summary& summary, bool wasLegacy, double roomTotal[2],
                    const float liveRoot[3], const float root[3], const float head[3],
                    bool gameCrouch, bool inMove, float dt, float eye[3]) {
    using eyeanchor::Mode;
    using eyeanchor::Proposal;
    eyeanchor::Settings settings;
    {
        std::lock_guard lock(g_anchorSettingsMutex);
        settings = g_anchorSettings;
    }
    if (wasLegacy || !resolver.seeded()) {
        resolver.Seed(eye, liveRoot);  // from where the view is: no jump
    }
    float offset[3];
    for (int i = 0; i < 3; ++i) {
        offset[i] = head[i] - root[i];
    }
    const int riding = HeroRiding();
    Proposal list[8];
    int count = 0;
    list[count++] = Proposal::Make(Mode::OnFoot, offset);
    // Room scale moved him under the player in this image (RoomMove.h).
    const roommove::State room = roommove::Read();
    const bool stepped = room.total[0] != roomTotal[0] || room.total[1] != roomTotal[1];
    roomTotal[0] = room.total[0];
    roomTotal[1] = room.total[1];
    if (stepped && riding == 0) {
        list[count++] = Proposal::Make(Mode::RoomStep, offset);
    }
    if (crouchGate.Update(gameCrouch && riding == 0 && !inMove, dt)) {
        Proposal crouch = Proposal::Make(Mode::Crouch, offset);
        crouch.vertical = settings.crouchTime;
        list[count++] = crouch;
    }
    float horse[3];
    if (riding == 1) {
        Proposal ride = Proposal::Make(Mode::Riding, offset);
        if (ReadMountPosition(horse)) {
            ride.horse = horse[2];
        }
        list[count++] = ride;
    }
    if (g_climbing.load(std::memory_order_relaxed) && riding == 0) {
        list[count++] = Proposal::Make(Mode::Climbing, offset);
    }
    // Settled in a standoff (Standoff.h Settled, bout 227): no more corrections, so the
    // anchor is held (its spring at kStandoffHold) and the auto-centre stays off below.
    const bool standoffSettled = standoff::Settled();
    if (standoff::Running()) {
        Proposal held = Proposal::Make(Mode::Standoff, offset);
        if (standoffSettled) {
            constexpr float kStandoffHold = 30.0f;  // s: as good as still
            held.horizontal = kStandoffHold;
            held.vertical = kStandoffHold;
        }
        list[count++] = held;
    }
    if (inMove && g_moveView.load(std::memory_order_relaxed)) {
        list[count++] = Proposal::Make(Mode::Move, offset);
    }
    eyeanchor::Result result =
        resolver.Update(list, count, liveRoot, dt, eye, g_rideTime.load(std::memory_order_relaxed));
    if (standoffSettled && result.winner == Mode::Standoff) {
        result.centre = false;  // settled: no auto-centre (the summary's count says so too)
    }
    g_anchorCentre.store(!result.valid || result.centre, std::memory_order_relaxed);
    if (riding == 1 && result.valid) {
        const float moved = std::fabs(eye[2] - result.target[2]);
        if (moved > g_rideSmoothed.load(std::memory_order_relaxed)) {
            g_rideSmoothed.store(moved, std::memory_order_relaxed);
        }
    }
    const uint64_t cutscene = g_anchorCutscene.load(std::memory_order_relaxed);
    if (cutscene && GetTickCount64() - cutscene <= 1000) {
        summary.Note(Mode::Cutscene);
    }
    summary.Add(result, eye);
}

// View::SetPose only copies from rdx, so it gets a private matrix. The game's own
// camera state is never written and cannot integrate the VR pose.
// Finds what is on the palm's side of each finger, and what is in front of it.
void TouchFingers(uintptr_t ignore, uint64_t now) {
    constexpr float kBehind = 5.0f;  // cm, from the back of the hand
    constexpr float kOut = fingers::kReadyTip + 6.0f;    // cm out of the palm
    constexpr float kAhead = fingers::kReadyTip + 2.0f;  // cm past the fingertip
    float points[2][fingers::kFingers][kFingerRays][3], palm[2][3];
    bool fresh[2];
    {
        std::lock_guard shared(g_touchMutex);
        std::memcpy(points, g_fingerPoints, sizeof(points));
        std::memcpy(palm, g_fingerPalm, sizeof(palm));
        for (int side = 0; side < 2; ++side) {
            fresh[side] = g_fingerTick[side] != 0 && now - g_fingerTick[side] <= 100;
        }
    }
    FingerSurface found[2][fingers::kFingers][kFingerRays];
    for (int side = 0; side < 2; ++side) {
        for (int finger = 0; finger < fingers::kFingers && fresh[side]; ++finger) {
            for (int i = 0; i < kFingerRays; ++i) {
                float from[3], to[3], way[3];
                for (int k = 0; k < 3; ++k) {  // the last ray: from the knuckle past the tip
                    way[k] = i < 2 ? palm[side][k]
                                   : points[side][finger][1][k] - points[side][finger][2][k];
                }
                if (!nativearms::Normalize(way)) {
                    continue;
                }
                for (int k = 0; k < 3; ++k) {
                    from[k] = points[side][finger][i][k] - (i < 2 ? way[k] * kBehind : 0.0f);
                    to[k] = i < 2 ? points[side][finger][i][k] + way[k] * kOut
                                  : points[side][finger][1][k] + way[k] * kAhead;
                }
                FingerSurface& surface = found[side][finger][i];
                surface.known =
                    groundray::CastTouch(from, to, ignore, surface.at, surface.out) &&
                    std::fabs(nativearms::Dot(surface.out, surface.out) - 1.0f) < 0.1f &&
                    nativearms::Dot(surface.out, way) < 0.0f &&
                    std::isfinite(surface.at[0] + surface.at[1] + surface.at[2]);
            }
        }
    }
    std::lock_guard shared(g_touchMutex);
    std::memcpy(g_fingerSurface, found, sizeof(found));
    g_fingerSurfaceTick = now;
}

// Finds what the player's hands touch. `view` is 0 when Jin cannot be read. Once a second
// while something is touched, it logs how far the drawn hands are from the player's.
// Jin, and what leaves him out of rays, when he is the one to show.
bool ReadJin(uintptr_t view, uintptr_t* jin, uintptr_t* ignore) {
    uintptr_t vtable = 0, body = 0;
    return view && ReadPointer(view + kViewPawn, jin) && *jin && ReadPointer(*jin, &vtable) &&
           vtable == g_mainImageBase + kHeroVtable && ReadPointer(*jin + 0x328, &body) &&
           body && ReadPointer(body + 0x40, ignore) && *ignore;
}

// Mushin's strike dash (MushinLayers.h DashZ, RoomMove.cpp): the ground under Jin, for the move's
// hook to keep him a little over it. Two rays down, at where he will be and kLiftAhead along the
// dash, from 60 cm over his feet (so a branch or a roof over him is not taken for the ground)
// to 150 cm under them; the higher ground of the two, so he never dips into rising ground.
void DashGround(uintptr_t ignore) {
    float at[3] = {}, way = 0.0f;
    if (!ignore || !groundray::CanCast() || !roommove::DashAim(at, &way)) {
        return;
    }
    bool found = false;
    float best = 0.0f;
    for (int k = 0; k < 2; ++k) {
        const float ahead = k ? mushinlayers::kLiftAhead : 0.0f;
        const float x = at[0] + std::cos(way) * ahead;
        const float y = at[1] + std::sin(way) * ahead;
        const float from[3] = {x, y, at[2] + 60.0f};
        const float to[3] = {x, y, at[2] - 150.0f};
        float hit[3], normal[3];
        int surface = -1;
        if (groundray::CastSolid(from, to, ignore, groundray::kSolidFlag, hit, normal,
                                 &surface) &&
            std::isfinite(hit[2]) && (!found || hit[2] > best)) {
            best = hit[2];
            found = true;
        }
    }
    if (found) {
        roommove::SetDashGround(best);
    }
}

// What the rays of the hands and of the sword found with groundray::CastHard: hard things
// without the flag that they look for, such as metal ornaments. For the log.
struct HardSeen {
    static constexpr int kKinds = nativedrop::kSurfaceCount + 1;  // the last: not known
    unsigned met[kKinds] = {};
    unsigned used[kKinds] = {};    // nearer than what the flag found
    unsigned passed[kKinds] = {};  // not hard, gone through
    int64_t flags[kKinds] = {};    // the last flags seen, -1 if not known

    static int Index(int surface) {
        return surface >= 0 && surface < nativedrop::kSurfaceCount ? surface
                                                                   : nativedrop::kSurfaceCount;
    }
    bool Any() const {
        for (int i = 0; i < kKinds; ++i) {
            if (met[i] || passed[i]) {
                return true;
            }
        }
        return false;
    }
    void Text(char* out, size_t size) const {
        size_t used_ = 0;
        out[0] = '\0';
        for (int pass = 0; pass < 2; ++pass) {
            for (int i = 0; i < kKinds && used_ + 80 < size; ++i) {
                const unsigned count = pass == 0 ? met[i] : passed[i];
                if (!count) {
                    continue;
                }
                const int surface = i < nativedrop::kSurfaceCount ? i : -1;
                char flagText[24];
                if (flags[i] >= 0) {
                    std::snprintf(flagText, sizeof(flagText), "0x%llX",
                                  static_cast<unsigned long long>(flags[i]));
                } else {
                    std::snprintf(flagText, sizeof(flagText), "?");
                }
                if (pass == 0) {
                    used_ += std::snprintf(out + used_, size - used_,
                                           "%s%s met %u, used %u (flags %s)",
                                           used_ ? ", " : "", nativedrop::SurfaceName(surface),
                                           count, used[i], flagText);
                } else {
                    used_ += std::snprintf(out + used_, size - used_,
                                           "%s%s gone through %u (flags %s)", used_ ? ", " : "",
                                           nativedrop::SurfaceName(surface), count, flagText);
                }
            }
        }
    }
};

// The nearer of what the rays with the flag found (`found`, at `at`) and a hard thing
// without it. True if either is there; `at`, `normal` and `surface` are then the nearer one.
// rule, met and why (the blade, BladeLayers.h): the second ray's rule, and what the nearer
// one was: `why` is Through when it was the first ray's.
bool NearerHard(const float from[3], const float to[3], uintptr_t ignore, uint32_t mask,
                bool found, float at[3], float normal[3], int* surface, HardSeen* seen,
                const bladelayers::Rule* rule = nullptr, groundray::Met* met = nullptr,
                bladelayers::Stop* why = nullptr) {
    float hardAt[3], hardNormal[3];
    int hardSurface = -1;
    int64_t flags = -1;
    groundray::Passed passed;
    groundray::Met hardMet;
    bladelayers::Stop hardWhy = bladelayers::Stop::Through;
    const bool hard = groundray::CastHard(from, to, ignore, mask, hardAt, hardNormal,
                                          &hardSurface, &flags, &passed, rule, &hardMet,
                                          &hardWhy);
    for (int i = 0; i < passed.count; ++i) {
        const int index = HardSeen::Index(passed.surface[i]);
        ++seen->passed[index];
        seen->flags[index] = passed.flags[i];
    }
    if (!hard) {
        return found;
    }
    const int index = HardSeen::Index(hardSurface);
    ++seen->met[index];
    seen->flags[index] = flags;
    const auto squared = [from](const float* p) {
        const float d[3] = {p[0] - from[0], p[1] - from[1], p[2] - from[2]};
        return d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
    };
    if (found && squared(at) <= squared(hardAt)) {
        return true;
    }
    ++seen->used[index];
    std::memcpy(at, hardAt, sizeof(hardAt));
    std::memcpy(normal, hardNormal, sizeof(hardNormal));
    *surface = hardSurface;
    if (met) {
        *met = hardMet;
    }
    if (why) {
        *why = hardWhy;
    }
    return true;
}

// The bladeprobe: lines (blade_layers.txt, docs/BLADE-TREES.md). One line for each object
// that the blade meets, the first time, with its flags: one poke at a tree tells them.
void LogBladeMet(const groundray::Met& met, int surface, bladelayers::Stop why, uint32_t mask,
                 const float at[3], uint64_t now) {
    static bladelayers::Seen seen;
    static bladelayers::Limit limit(8, 1000);
    if (!seen.First(met.entry ? met.entry : 1) || !limit.Allow(now)) {
        return;
    }
    char flags[24];
    bladelayers::FlagText(met.flags, flags, sizeof(flags));
    char by[48];
    if (why == bladelayers::Stop::Through) {
        std::snprintf(by, sizeof(by), "the first ray (flags 0x%X)", mask);
    } else {
        std::snprintf(by, sizeof(by), "the second ray (%s)", bladelayers::StopName(why));
    }
    Log("bladeprobe: met %s, flags %s, owner type %d (%s) vtable +0x%llX, entry %llX, at "
        "(%.0f, %.0f, %.0f), by %s",
        nativedrop::SurfaceName(surface), flags, met.type, propkind::Name(met.type),
        static_cast<unsigned long long>(met.vtable), static_cast<unsigned long long>(met.entry),
        at[0], at[1], at[2], by);
}

// What is near a fast tip that met nothing: everything that the ray is asked about, whatever
// its flags, and what a ray that keeps everything meets. At most every kCensusGap ms.
void LogBladeCensus(const char* what, const float from[3], const float to[3], uintptr_t ignore,
                    float speed, uint32_t mask, const bladelayers::Rule& rule) {
    groundray::Census census;
    if (!groundray::Look(from, to, ignore, &census)) {
        return;
    }
    char text[900];
    size_t used = 0;
    text[0] = '\0';
    for (int i = 0; i < census.crossedCount && used + 160 < sizeof(text); ++i) {
        const groundray::Met& m = census.crossed[i];
        char flags[24];
        bladelayers::FlagText(m.flags, flags, sizeof(flags));
        const bool first = m.flags >= 0 && (static_cast<uint32_t>(m.flags) & mask);
        const bool second =
            m.flags >= 0 && bladelayers::SecondKeeps(static_cast<uint32_t>(m.flags), mask, rule) &&
            bladelayers::SecondStops(census.surface[i], m.flags, rule) != bladelayers::Stop::Through;
        used += std::snprintf(text + used, sizeof(text) - used,
                              "%s%s %s at %.0f cm (%s, vt +0x%llX; stops it: %s)",
                              used ? ", " : "", nativedrop::SurfaceName(census.surface[i]), flags,
                              census.along[i], propkind::Name(m.type),
                              static_cast<unsigned long long>(m.vtable),
                              first ? "first ray" : second ? "second ray" : "NO");
    }
    if (used + 40 < sizeof(text)) {
        used += std::snprintf(text + used, sizeof(text) - used, "%sasked about %d:",
                              used ? "; " : "", census.askedCount);
    }
    for (int i = 0; i < census.askedCount && i < groundray::Census::kAsked &&
                    used + 40 < sizeof(text);
         ++i) {
        char flags[24];
        bladelayers::FlagText(census.asked[i].flags, flags, sizeof(flags));
        used += std::snprintf(text + used, sizeof(text) - used, " %s (%s, vt +0x%llX)", flags,
                              propkind::Name(census.asked[i].type),
                              static_cast<unsigned long long>(census.asked[i].vtable));
    }
    const float length = bladetouch::Distance(from, to);
    Log("bladeprobe: %s at %.0f cm/s met nothing in %.0f cm; near it: %s", what,
        static_cast<double>(speed), static_cast<double>(length), text);
}

void TouchHands(uintptr_t view, const float centre[16], uint64_t now) {
    static std::mutex mutex;
    static handtouch::Hand hands[2];
    static LARGE_INTEGER last{};
    static uint64_t logTick = 0;
    static unsigned rays = 0, images = 0, released[2] = {};
    static double micros = 0.0, slowest = 0.0;
    static HardSeen hard;
    std::lock_guard lock(mutex);
    const bool fingersOn = g_fingers.load(std::memory_order_relaxed);
    const bool handsOn = g_handTouch.load(std::memory_order_relaxed);
    if (!handsOn) {
        hands[0] = hands[1] = handtouch::Hand();
        released[0] = released[1] = 0;
        if (!fingersOn) {
            return;
        }
    }
    LARGE_INTEGER time{}, frequency{}, done{};
    QueryPerformanceCounter(&time);
    QueryPerformanceFrequency(&frequency);
    const float dt = static_cast<float>(static_cast<double>(time.QuadPart - last.QuadPart) /
                                        static_cast<double>(frequency.QuadPart));
    last = time;
    uintptr_t jin = 0, vtable = 0, body = 0, ignore = 0;
    const bool known = view && ReadPointer(view + kViewPawn, &jin) && jin &&
                       ReadPointer(jin, &vtable) && vtable == g_mainImageBase + kHeroVtable &&
                       ReadPointer(jin + 0x328, &body) && body &&
                       ReadPointer(body + 0x40, &ignore) && ignore && groundray::CanCast();
    if (fingersOn && known) {
        TouchFingers(ignore, now);
    }
    if (!handsOn) {
        return;
    }
    float points[2][handtouch::kPoints][3];
    bool active[2];
    {
        std::lock_guard shared(g_touchMutex);
        std::memcpy(points, g_touchPoints, sizeof(points));
        for (int side = 0; side < 2; ++side) {
            active[side] = known && g_touchActive[side] && g_touchTick[side] != 0 &&
                           now - g_touchTick[side] <= 100;
        }
    }
    handtouch::Contact contact[2];
    for (int side = 0; side < 2; ++side) {
        // About the shoulder: 25 cm below the eyes, and 18 cm to the side.
        float anchor[3];
        const float out = side == 0 ? 18.0f : -18.0f;
        const float size = std::hypot(centre[4], centre[5]);
        anchor[0] = centre[12] + (size > 0.1f ? centre[4] / size * out : 0.0f);
        anchor[1] = centre[13] + (size > 0.1f ? centre[5] / size * out : 0.0f);
        anchor[2] = centre[14] - 25.0f;
        hands[side].Update(anchor, points[side], active[side], dt,
                           [ignore](const float* from, const float* to, float* at,
                                    float* normal) {
                               ++rays;
                               int surface = -1;
                               return NearerHard(
                                   from, to, ignore, groundray::kSolidFlag,
                                   groundray::CastTouch(from, to, ignore, at, normal), at,
                                   normal, &surface, &hard);
                           });
        contact[side] = hands[side].contact();
    }
    {
        std::lock_guard shared(g_touchMutex);
        g_touchContact[0] = contact[0];
        g_touchContact[1] = contact[1];
        g_contactTick = now;
    }
    QueryPerformanceCounter(&done);
    const double spent = 1.0e6 * static_cast<double>(done.QuadPart - time.QuadPart) /
                         static_cast<double>(frequency.QuadPart);
    micros += spent;
    slowest = std::fmax(slowest, spent);
    ++images;
    if (now - logTick >= 1000) {
        if (hands[0].touching() || hands[1].touching()) {
            const auto off = [](const handtouch::Hand& hand) {
                return std::sqrt(nativearms::Dot(hand.offset(), hand.offset()));
            };
            Log("touch: left %.1f cm, right %.1f cm from the player's hands (%d/%d "
                "surfaces), let go %u/%u times; %.1f rays and %.0f us an image, %.0f us at "
                "most", off(hands[0]), off(hands[1]), contact[0].count, contact[1].count,
                hands[0].released() - released[0], hands[1].released() - released[1],
                static_cast<double>(rays) / images, micros / images, slowest);
            released[0] = hands[0].released();
            released[1] = hands[1].released();
        }
        if (hard.Any()) {
            char text[512];
            hard.Text(text, sizeof(text));
            Log("touch: second ray, things without flag 0x2: %s", text);
            hard = HardSeen();
        }
        rays = images = 0;
        micros = slowest = 0.0;
        logTick = now;
    }
}

// Finds what the drawn katana meets (BladeTouch.h), for the pose (TouchSword). `view` is 0
// when Jin cannot be read. Once a second while it touches, or has let go, it logs how far
// the drawn sword is from the player's, why it let go, and the surfaces that it met.
void TouchSwordWorld(uintptr_t view, const float centre[16], uint64_t now) {
    static std::mutex mutex;
    static bladetouch::Blade blade;
    static LARGE_INTEGER last{};
    static uint64_t logTick = 0;
    static unsigned rays = 0, images = 0, touched = 0;
    static unsigned met[nativedrop::kSurfaceCount + 1] = {};  // the last: not known
    static unsigned released[bladetouch::Blade::kWhys] = {}, missed = 0;
    static float most = 0.0f, mostTurn = 0.0f;
    static double micros = 0.0, slowest = 0.0;
    static unsigned byRay = 0, kept = 0, crossed = 0;
    static HardSeen hard;
    // sparks.txt: where it touches (ContactSparks.h). The last pose and correction, to tell
    // how fast a place of the sword moves.
    static contactsparks::Stream stream;
    static float lastPose[16] = {};
    static bladetouch::Correction lastFix;
    static bool lastKnown = false;
    std::lock_guard lock(mutex);
    if (!g_physicalSword.load(std::memory_order_relaxed)) {
        blade = bladetouch::Blade();
        std::memset(released, 0, sizeof(released));
        missed = byRay = kept = crossed = 0;
        lastKnown = false;
        std::lock_guard shared(g_swordTouchMutex);
        g_swordContact = bladetouch::Contact();
        g_swordContactTick = 0;
        return;
    }
    LARGE_INTEGER time{}, frequency{}, done{};
    QueryPerformanceCounter(&time);
    QueryPerformanceFrequency(&frequency);
    const float dt = static_cast<float>(static_cast<double>(time.QuadPart - last.QuadPart) /
                                        static_cast<double>(frequency.QuadPart));
    last = time;
    uintptr_t jin = 0, ignore = 0;
    const bool known = ReadJin(view, &jin, &ignore) && groundray::CanCast();
    float pose[16];
    bladetouch::Shape shape;
    bool active = false;
    {
        std::lock_guard shared(g_swordTouchMutex);
        // The katana or the tanto (HeldBlade.h): another blade starts again.
        static heldblade::Kind kind = heldblade::Kind::Katana;
        if (g_swordTouchKind != kind) {
            kind = g_swordTouchKind;
            blade = bladetouch::Blade();
            lastKnown = false;
        }
        std::memcpy(pose, g_swordTouchPose, sizeof(pose));
        shape = g_swordTouchShape;
        active = known && g_swordTouchActive && g_swordTouchTick != 0 &&
                 now - g_swordTouchTick <= 100;
    }
    // About the right shoulder: 25 cm below the eyes, and 18 cm to the side.
    float anchor[3];
    const float size = std::hypot(centre[4], centre[5]);
    anchor[0] = centre[12] - (size > 0.1f ? centre[4] / size * 18.0f : 0.0f);
    anchor[1] = centre[13] - (size > 0.1f ? centre[5] / size * 18.0f : 0.0f);
    anchor[2] = centre[14] - 25.0f;
    const uint32_t mask = g_swordMask.load(std::memory_order_relaxed);
    // prop_hits.txt: a cut goes through breakable props (the game breaks them); a slow push
    // stops at them as at anything solid (PropKind.h).
    const bool passProps = !propkind::StopsAtBreakable(realhit::TipSpeed(), realhit::PropsOn());
    const bladelayers::Rule rule{g_bladeExtra.load(std::memory_order_relaxed),
                                 g_bladeSkip.load(std::memory_order_relaxed),
                                 g_bladeSoft.load(std::memory_order_relaxed), passProps};
    const bool probe = g_bladeProbe.load(std::memory_order_relaxed);
    // Where each hit was, and its surface: for the sparks of the plane that it gave.
    struct Hit {
        float at[3];
        int surface;
    };
    static Hit hits[48];
    int hitCount = 0;
    blade.Update(anchor, pose, shape, active, dt,
                 g_swordTurnLength.load(std::memory_order_relaxed),
                 [ignore, mask, &hitCount, &rule, probe, now, passProps](
                     const float* from, const float* to, float* at, float* normal) {
                     ++rays;
                     int surface = -1;
                     groundray::Met metHit;
                     bladelayers::Stop why = bladelayers::Stop::Through;
                     const bool hit = NearerHard(
                         from, to, ignore, mask,
                         groundray::CastSolid(from, to, ignore, mask, at, normal, &surface,
                                              &metHit, passProps),
                         at, normal, &surface, &hard, &rule, &metHit, &why);
                     if (hit && probe) {
                         LogBladeMet(metHit, surface, why, mask, at, now);
                     }
                     if (hit) {
                         const bool named = surface >= 0 && surface < nativedrop::kSurfaceCount;
                         ++met[named ? surface : nativedrop::kSurfaceCount];
                         if (hitCount < 48) {
                             std::memcpy(hits[hitCount].at, at, sizeof(hits[0].at));
                             hits[hitCount++].surface = surface;
                         }
                     }
                     return hit;
                 });
    // blade_layers.txt's probe: a fast tip that met nothing looks at what is near it, along
    // the way it went (and on 10 cm), and along the blade.
    {
        static float lastTip[3] = {};
        static bool tipKnown = false;
        static uint64_t lastCensus = 0;
        static float tipTime = 0.0f;
        float tip[3], hand[3];
        bladetouch::ToWorld(shape.local[bladetouch::kTip], pose, tip);
        bladetouch::ToWorld(shape.local[bladetouch::kHand], pose, hand);
        const float moved = tipKnown ? bladetouch::Distance(tip, lastTip) : 0.0f;
        tipTime += dt > 0.0f && dt <= 0.5f ? dt : 0.0f;
        // The second image of a stereo pair has the same pose: wait for one that differs.
        if (!active || !tipKnown || moved > 0.01f) {
            const float speed = tipKnown && tipTime > 0.0f ? moved / tipTime : 0.0f;
            if (probe && active && tipKnown &&
                bladelayers::WantCensus(speed, hitCount > 0, now, lastCensus) &&
                moved < bladetouch::kJump) {
                lastCensus = now;
                float past[3];
                for (int k = 0; k < 3; ++k) {
                    past[k] = tip[k] + (tip[k] - lastTip[k]) / moved * 10.0f;
                }
                LogBladeCensus("the tip", lastTip, past, ignore, speed, mask, rule);
                LogBladeCensus("the blade", hand, tip, ignore, speed, mask, rule);
            }
            std::memcpy(lastTip, tip, sizeof(tip));
            tipTime = 0.0f;
        }
        tipKnown = active;
    }
    // sparks.txt: the first place that it touches gives a burst as it comes, and a stream
    // as it slides along.
    {
        // The second image of a stereo pair has the same pose: speeds are from the last pose
        // that differs, and stay as they were in between.
        static float speedTime = 0.0f, lastImpact = 0.0f, lastSlide[3] = {};
        bool moved = !lastKnown;
        for (int k = 0; k < 16 && !moved; ++k) {
            moved = std::fabs(pose[k] - lastPose[k]) > 1.0e-4f;
        }
        speedTime += dt > 0.0f && dt <= 0.5f ? dt : 0.0f;
        contactsparks::Touch touch;
        const bladetouch::Contact& contact = blade.contact();
        if (blockhit::ContactSparks() && active && contact.count > 0 && lastKnown &&
            speedTime > 0.0f && speedTime <= 0.5f) {
            const bladetouch::Plane& plane = contact.planes[0];
            float player[3], was[3], pivot[3], wasPivot[3], drawn[3], wasDrawn[3];
            bladetouch::ToWorld(plane.local, pose, player);
            bladetouch::ToWorld(plane.local, lastPose, was);
            bladetouch::ToWorld(shape.local[bladetouch::kHand], pose, pivot);
            bladetouch::ToWorld(shape.local[bladetouch::kHand], lastPose, wasPivot);
            bladetouch::Place(blade.correction(), pivot, player, drawn);
            bladetouch::Place(lastFix, wasPivot, was, wasDrawn);
            if (moved) {
                float into = 0.0f, along = 0.0f;
                float slide[3];
                for (int k = 0; k < 3; ++k) {
                    into -= (player[k] - was[k]) / speedTime * plane.out[k];
                    slide[k] = (drawn[k] - wasDrawn[k]) / speedTime;
                    along += slide[k] * plane.out[k];
                }
                lastImpact = std::fmax(0.0f, into);
                for (int k = 0; k < 3; ++k) {
                    lastSlide[k] = slide[k] - along * plane.out[k];
                }
            }
            touch.on = true;
            std::memcpy(touch.at, plane.at, sizeof(touch.at));
            std::memcpy(touch.out, plane.out, sizeof(touch.out));
            touch.impact = lastImpact;
            std::memcpy(touch.slide, lastSlide, sizeof(touch.slide));
            float nearest = 1.0f;  // cm
            for (int i = 0; i < hitCount; ++i) {
                const float d = bladetouch::Distance(hits[i].at, plane.at);
                if (d < nearest) {
                    nearest = d;
                    touch.surface = hits[i].surface;
                }
            }
        }
        contactsparks::Made made;
        if (stream.Update(touch, dt, &made)) {
            blockhit::Contact(&made.burst, touch.surface, false);
            if (g_touchHaptics.load(std::memory_order_relaxed)) {
                xr::TickPulse(made.tick, haptics::Category::Contact);
            }
        } else if (touch.on) {
            blockhit::Contact(nullptr, touch.surface, false);
        }
        if (moved || !active) {
            std::memcpy(lastPose, pose, sizeof(lastPose));
            lastFix = blade.correction();
            speedTime = 0.0f;
        }
        lastKnown = active;
    }
    {
        std::lock_guard shared(g_swordTouchMutex);
        g_swordContact = blade.contact();
        g_swordContactTick = now;
    }
    QueryPerformanceCounter(&done);
    const double spent = 1.0e6 * static_cast<double>(done.QuadPart - time.QuadPart) /
                         static_cast<double>(frequency.QuadPart);
    micros += spent;
    slowest = std::fmax(slowest, spent);
    ++images;
    touched += blade.touching() ? 1 : 0;
    most = std::fmax(most, blade.pushed());
    mostTurn = std::fmax(mostTurn, bladetouch::Angle(blade.correction()));
    if (now - logTick >= 1000) {
        unsigned let[bladetouch::Blade::kWhys];
        bool anyLet = false;
        for (int i = 0; i < bladetouch::Blade::kWhys; ++i) {
            let[i] = blade.letGo(i) - released[i];
            anyLet = anyLet || let[i] > 0;
            released[i] = blade.letGo(i);
        }
        if (touched > 0 || anyLet) {
            char surfaces[256] = {};
            size_t used = 0;
            for (int i = 0; i <= nativedrop::kSurfaceCount && used + 40 < sizeof(surfaces); ++i) {
                if (met[i] > 0) {
                    used += std::snprintf(surfaces + used, sizeof(surfaces) - used, "%s%s %u",
                                          used ? ", " : "",
                                          i < nativedrop::kSurfaceCount
                                              ? nativedrop::SurfaceName(i)
                                              : "not known",
                                          met[i]);
                }
            }
            Log("swordtouch: touching in %u of %u images, up to %.1f cm and %.0f deg from the "
                "player's sword, %d planes now; let go %u far, %u turned, %u round, %u in a "
                "corner (the player's in the open), %u again from the shoulder%s; kept in the "
                "world in %u images while the player's was in it; between the points %u not "
                "found, %u held by the ray along the blade, %u waited with its line in "
                "something; %.1f rays and %.0f us an image, %.0f us at most; met %s (flags "
                "0x%X, turn length %.0f cm)",
                touched, images, most, mostTurn * 57.2957795f, blade.contact().count, let[0],
                let[1], let[2], let[3], let[bladetouch::Blade::kAgain],
                blade.through() ? ", still in it" : "", blade.kept() - kept,
                blade.missed() - missed, blade.byRay() - byRay, blade.crossed() - crossed,
                static_cast<double>(rays) / images, micros / images, slowest,
                used ? surfaces : "nothing", mask,
                g_swordTurnLength.load(std::memory_order_relaxed));
        }
        if (hard.Any()) {
            char text[512];
            hard.Text(text, sizeof(text));
            Log("swordtouch: second ray, things without flag 0x%X (it also stops at flags "
                "0x%X unless soft, never at 0x%X): %s",
                mask, rule.extra, rule.skip, text);
            hard = HardSeen();
        }
        missed = blade.missed();
        byRay = blade.byRay();
        kept = blade.kept();
        crossed = blade.crossed();
        std::memset(met, 0, sizeof(met));
        rays = images = touched = 0;
        most = mostTurn = 0.0f;
        micros = slowest = 0.0;
        logTick = now;
    }
}

// The anchor bubble (AnchorBubble.h, docs/CAMERA-ANCHOR.md): the view placed from Jin's drawn
// neck base, rigidly, with the player's neck free in a bubble round it. `centre` and `rest` are
// the views composed from `eye` (the anchor) with the player's head now and at the recentre;
// the anchor `eye` is moved so the view lands where the bubble says, by the handover's share.
// The hands go with it (they hang on the same anchor), the player's lean does not change.
// Returns the bubble's share: 1 owns the view, 0 is today's camera (riding, a stale pose,
// anchor_bubble.txt off). Logs once a second.
bool RoomStrictActive();

float PlaceInBubble(bool bodyHero, const float centre[16], const float rest[16],
                    const float root[3], float facing, float eye[16], uint64_t now) {
    static std::mutex mutex;
    static anchorbubble::Handover handover;
    static LARGE_INTEGER last{};
    static float kept[3] = {};  // the last move, while the bubble hands back
    static uint64_t logTick = 0;
    static uint32_t images = 0, zones[3] = {};
    static float most = 0.0f, mostHeld = 0.0f, sum[3] = {};
    static float lowest = 1.0e9f, nearest = 1.0e9f;
    static const char* saidWhy = nullptr;
    static uint32_t lifted = 0;
    static float mostLift = 0.0f;
    // Strict room scale keeps his body under the player's neck: only the wall lead is left
    // across the floor (AnchorBubble.h WithLead, the same ellipse as StrictLeadExcess).
    const bool strictRoom = RoomStrictActive();
    const anchorbubble::Settings settings =
        strictRoom ? anchorbubble::WithLead(BubbleSettings(),
                                            g_roomLead.load(std::memory_order_relaxed))
                   : BubbleSettings();
    BubbleNeck neck;
    {
        std::lock_guard lock(g_bubbleNeckMutex);
        neck = g_bubbleNeck;
    }
    const bool riding = HeroRiding() != 0;
    const bool fresh = neck.tick != 0 && now - neck.tick <= 100 && neck.joint == settings.joint;
    const char* why = !settings.on ? "off (anchor_bubble.txt)"
                      : !bodyHero  ? "Jin's body is not his (or not read)"
                      : riding     ? "riding: the saddle's own camera"
                      : !fresh     ? "no fresh pose of his"
                                   : nullptr;
    anchorbubble::Placed placed;
    const float back = g_neckBack.load(std::memory_order_relaxed);
    const float down = g_neckDown.load(std::memory_order_relaxed);
    float heading = g_drawnHeading.load(std::memory_order_relaxed);
    if (!std::isfinite(heading)) {
        heading = facing;
    }
    if (!why) {
        float lean[3], body[3], drawn[3];
        nativespine::NeckLean(centre, rest, lean, back, down);
        for (int i = 0; i < 3; ++i) {
            body[i] = root[i] + neck.body[i];
            drawn[i] = root[i] + neck.drawn[i];
        }
        placed = anchorbubble::Place(body, drawn, heading, lean, centre, centre + 8, back, down,
                                     settings);
        if (!placed.valid) {
            why = "the pose did not add up";
        }
    }
    std::lock_guard lock(mutex);
    LARGE_INTEGER time{}, frequency{};
    QueryPerformanceCounter(&time);
    QueryPerformanceFrequency(&frequency);
    const float dt = last.QuadPart == 0
                         ? 1.0f
                         : static_cast<float>(static_cast<double>(time.QuadPart - last.QuadPart) /
                                              static_cast<double>(frequency.QuadPart));
    last = time;
    const float share = handover.Update(why == nullptr, dt, settings.handover);
    g_bubbleWeight.store(share, std::memory_order_relaxed);
    if (placed.valid) {
        for (int i = 0; i < 3; ++i) {
            kept[i] = placed.eye[i] - centre[12 + i];
        }
    }
    if (why != saidWhy) {
        Log("anchor: bubble %s%s", why ? "NOT USED: " : "IN USE",
            why ? why : " (the view on Jin's neck base, the player's neck in the bubble)");
        saidWhy = why;
    }
    if (placed.valid) {
        ++images;
        ++zones[static_cast<int>(placed.zone)];
        const float size = std::sqrt(placed.offset[0] * placed.offset[0] +
                                     placed.offset[1] * placed.offset[1] +
                                     placed.offset[2] * placed.offset[2]);
        most = std::fmax(most, size);
        float pulled[3];
        for (int i = 0; i < 3; ++i) {
            pulled[i] = placed.offset[i] - placed.held[i];
            sum[i] += placed.offset[i];
        }
        mostHeld = std::fmax(mostHeld, std::sqrt(pulled[0] * pulled[0] + pulled[1] * pulled[1] +
                                                 pulled[2] * pulled[2]));
        // The eye from his drawn neck base, in his level frame.
        float rel[3], eyeBody[3];
        for (int i = 0; i < 3; ++i) {
            rel[i] = placed.eye[i] - (root[i] + neck.drawn[i]);
        }
        anchorbubble::ToBody(rel, heading, eyeBody);
        lowest = std::fmin(lowest, eyeBody[2]);
        nearest = std::fmin(nearest, std::sqrt(rel[0] * rel[0] + rel[1] * rel[1] + rel[2] * rel[2]));
        if (placed.lift > 0.01f) {
            ++lifted;
            mostLift = std::fmax(mostLift, placed.lift);
        }
        // For room scale's log line (FollowSteps): the eye's final height over his neck base.
        g_eyeOverNeck.store(eyeBody[2], std::memory_order_relaxed);
        g_eyeOverNeckTick.store(now, std::memory_order_relaxed);
    }
    if (now - logTick >= 1000) {
        if (images) {
            const float n = static_cast<float>(images);
            Log("anchor: bubble (joint %d): the player's neck %.1f forward %.1f left %.1f up cm "
                "from his drawn neck on average, %.1f at most; free %u, cushion %u, held at the "
                "edge %u of %u images, pulled in up to %.1f cm; the eye at least %.1f cm over "
                "his neck base and %.1f from it, the floor (%.0f cm) lifted it in %u images, up "
                "to %.1f cm; %s; share %.2f",
                settings.joint, sum[0] / n, sum[1] / n, sum[2] / n, most, zones[0], zones[1],
                zones[2], images, mostHeld, lowest, nearest, settings.eyeFloor, lifted, mostLift,
                strictRoom ? "strict room scale (the lead across the floor)" : "legacy room scale",
                share);
        }
        logTick = now;
        lifted = 0;
        mostLift = 0.0f;
        images = zones[0] = zones[1] = zones[2] = 0;
        most = mostHeld = 0.0f;
        sum[0] = sum[1] = sum[2] = 0.0f;
        lowest = nearest = 1.0e9f;
    }
    if (!(share > 0.0f)) {
        return 0.0f;
    }
    for (int i = 0; i < 3; ++i) {
        eye[12 + i] += kept[i] * share;
    }
    return share;
}

// The eye's guard (LeanBody.h GuardPush): when the player's neck (the view less the neck
// model) is more than guard_back cm behind Jin's drawn neck base, guard_side cm to his side,
// or guard_low cm under it, the view (`eye`, the anchor) is moved by what is over, eased. Logs once a
// second while it acts. Returns true when it moved `eye`.
bool GuardEye(bool onHero, const float centre[16], const float root[3], float eye[16],
              uint64_t now) {
    static std::mutex mutex;
    static leanbody::Ease3 ease;
    static LARGE_INTEGER last{};
    static uint64_t logTick = 0;
    static float worst = 0.0f;
    static uint32_t acted = 0, images = 0;
    const leanbody::Settings settings = LeanBodySettings();
    DrawnNeck neck;
    {
        std::lock_guard lock(g_drawnNeckMutex);
        neck = g_drawnNeck;
    }
    const bool usable = onHero && settings.on && settings.guard && neck.tick != 0 &&
                        now - neck.tick <= 100 && HeroRiding() == 0;
    float goal[3] = {0.0f, 0.0f, 0.0f};
    float size = 0.0f;
    if (usable) {
        float player[3], jin[3];
        leanbody::PlayerNeck(centre, g_neckBack.load(std::memory_order_relaxed),
                             g_neckDown.load(std::memory_order_relaxed), player);
        for (int i = 0; i < 3; ++i) {
            jin[i] = root[i] + neck.fromRoot[i];
        }
        size = leanbody::GuardPush(player, jin, g_drawnHeading.load(std::memory_order_relaxed),
                                   settings.guardBack, settings.guardLow, goal,
                                   settings.guardSide);
    }
    std::lock_guard lock(mutex);
    LARGE_INTEGER time{}, frequency{};
    QueryPerformanceCounter(&time);
    QueryPerformanceFrequency(&frequency);
    const float dt = static_cast<float>(static_cast<double>(time.QuadPart - last.QuadPart) /
                                        static_cast<double>(frequency.QuadPart));
    last = time;
    const float* push = ease.Update(goal, dt, 0.05f);
    const float moved = std::sqrt(push[0] * push[0] + push[1] * push[1] + push[2] * push[2]);
    ++images;
    if (size > 0.0f) {
        ++acted;
        worst = std::fmax(worst, size);
    }
    if (now - logTick >= 1000) {
        if (acted) {
            Log("lean: the eye's guard moved the view out of Jin's neck in %u of %u images, up "
                "to %.1f cm (now %.1f level, %.1f up; guard_back %.0f, guard_side %.0f, "
                "guard_low %.0f cm)",
                acted, images, worst, std::hypot(push[0], push[1]), push[2],
                settings.guardBack, settings.guardSide, settings.guardLow);
        }
        logTick = now;
        acted = images = 0;
        worst = 0.0f;
    }
    if (!(moved > 0.01f)) {
        return false;
    }
    for (int i = 0; i < 3; ++i) {
        eye[12 + i] += push[i];
    }
    return true;
}

// The eye's floor (LeanBody.h EyeFloorPush): the final eye (the view's position after every
// offset) kept eye_floor cm over Jin's drawn neck base up his chest, and eye_forward cm in front
// of it near that floor, with the soft eye_ramp. The view (`eye`, the anchor) is moved, eased
// over 0.05 s, the hands are not. On foot, as the guard; not riding (the saddle's view is
// anchored on its own). Logs once a second while it acts, with the eye's heights over the neck.
// Returns true when it moved `eye`.
bool FloorEye(bool onHero, const float centre[16], const float root[3], float eye[16],
              uint64_t now) {
    static std::mutex mutex;
    static leanbody::Ease3 ease;
    static LARGE_INTEGER last{};
    static uint64_t logTick = 0;
    static float worst = 0.0f, lowest = 1.0e9f, highest = -1.0e9f, sum = 0.0f;
    static uint32_t acted = 0, images = 0, measured = 0;
    const leanbody::Settings settings = LeanBodySettings();
    DrawnNeck neck;
    {
        std::lock_guard lock(g_drawnNeckMutex);
        neck = g_drawnNeck;
    }
    const bool usable = onHero && settings.on && settings.eyeFloor > 0.0f && neck.tick != 0 &&
                        now - neck.tick <= 100 && HeroRiding() == 0;
    float goal[3] = {0.0f, 0.0f, 0.0f};
    float size = 0.0f, height = NAN;
    if (usable) {
        float jin[3];
        for (int i = 0; i < 3; ++i) {
            jin[i] = root[i] + neck.fromRoot[i];
        }
        size = leanbody::EyeFloorPush(centre + 12, jin, neck.up,
                                      g_drawnHeading.load(std::memory_order_relaxed),
                                      settings.eyeFloor, settings.eyeRamp, settings.eyeForward,
                                      goal, &height);
    }
    std::lock_guard lock(mutex);
    LARGE_INTEGER time{}, frequency{};
    QueryPerformanceCounter(&time);
    QueryPerformanceFrequency(&frequency);
    const float dt = static_cast<float>(static_cast<double>(time.QuadPart - last.QuadPart) /
                                        static_cast<double>(frequency.QuadPart));
    last = time;
    const float* push = ease.Update(goal, dt, 0.05f);
    const float moved = std::sqrt(push[0] * push[0] + push[1] * push[1] + push[2] * push[2]);
    ++images;
    if (std::isfinite(height)) {
        ++measured;
        sum += height;
        lowest = std::fmin(lowest, height);
        highest = std::fmax(highest, height);
    }
    if (size > 0.0f) {
        ++acted;
        worst = std::fmax(worst, size);
    }
    if (now - logTick >= 1000) {
        if (acted) {
            Log("lean: eye floor pushed the view up %.1f cm (%u of %u images; now %.1f up, %.1f "
                "level); the eye %.1f to %.1f cm over Jin's neck base, %.1f on average "
                "(eye_floor %.0f, eye_ramp %.0f, eye_forward %.0f cm)",
                worst, acted, images, push[2], std::hypot(push[0], push[1]), lowest, highest,
                measured ? sum / static_cast<float>(measured) : 0.0f, settings.eyeFloor,
                settings.eyeRamp, settings.eyeForward);
        }
        logTick = now;
        acted = images = measured = 0;
        worst = sum = 0.0f;
        lowest = 1.0e9f;
        highest = -1.0e9f;
    }
    if (!(moved > 0.01f)) {
        return false;
    }
    for (int i = 0; i < 3; ++i) {
        eye[12 + i] += push[i];
    }
    return true;
}

// Strict room scale is in use (room_scale.txt there and not `legacy`, the hook ready).
bool RoomStrictActive() {
    return g_roomScale.load(std::memory_order_relaxed) &&
           g_roomStrict.load(std::memory_order_relaxed) && roommove::Ready();
}

// Jin can follow the player now: his own body, on foot, not climbing, rolling, in the air or in
// one of the game's moves (g_roomOkTick, from his last pose). The legacy follow also waits while
// the stick moves him or the view turns; the strict one does not: the stick moves him, and the
// player's own moves are added on top.
bool RoomFollowAllowed(bool onHero, uint64_t now, bool strict) {
    const uint64_t ok = g_roomOkTick.load(std::memory_order_relaxed);
    return g_roomScale.load(std::memory_order_relaxed) && roommove::Ready() && onHero &&
           ok != 0 && now - ok <= 100 &&
           (strict || (!xr::PlayerMoving() && !xr::PlayerTurning()));
}

// The strict lead's half axes (cm, his level frame): the bubble's, but no more than
// room_scale.txt's lead. The bubble uses the same, so the view stops where the lead does.
void StrictLeadAxes(const anchorbubble::Settings& bubble, float* forward, float* back,
                    float* side) {
    const float lead = g_roomLead.load(std::memory_order_relaxed);
    *forward = std::fmin(bubble.forward, lead);
    *back = std::fmin(bubble.back, lead);
    *side = std::fmin(bubble.side, lead);
}

// What the strict lead dropped from the room (cm) and in how many images, for FollowSteps' log.
std::atomic<float> g_roomDropped{0.0f};
std::atomic<uint32_t> g_roomDropImages{0};

// Strict room scale, in the camera's recentre step (before the view is composed): while Jin
// cannot follow (`held`: a wall, a pair holds him; or not allowed: a climb, a roll, the air)
// and the bubble owns the view, the player's neck may lead his by the lead's ellipse. `out`
// gets what is past it (world X, Y, cm), to drop from the room. `eye`, `head`, `recenter` and
// `rest` as for ComposeView (the lead does not depend on `eye`).
bool StrictLeadExcess(const float eye[16], float facing, const cameramath::HeadSample& head,
                      const cameramath::Recenter& recenter, const cameramath::HeadSample& rest,
                      bool held, uint64_t now, float out[2]) {
    out[0] = out[1] = 0.0f;
    if (!RoomStrictActive() || !BubbleOwnsView()) {
        return false;
    }
    if (!held && RoomFollowAllowed(true, now, true)) {
        return false;
    }
    float view[16], restView[16], lean[3];
    cameramath::ComposeView(eye, facing, head, recenter, view);
    cameramath::ComposeView(eye, facing, rest, recenter, restView);
    nativespine::NeckLean(view, restView, lean, g_neckBack.load(std::memory_order_relaxed),
                          g_neckDown.load(std::memory_order_relaxed));
    float forward = 0.0f, back = 0.0f, side = 0.0f;
    StrictLeadAxes(BubbleSettings(), &forward, &back, &side);
    roomfollow::LeadExcess(lean, g_drawnHeading.load(std::memory_order_relaxed), forward, back,
                           side, out);
    const float size = std::hypot(out[0], out[1]);
    if (!(size > 1.0e-3f) || size > 200.0f) {
        out[0] = out[1] = 0.0f;
        return false;
    }
    g_roomDropped.store(g_roomDropped.load(std::memory_order_relaxed) + size,
                        std::memory_order_relaxed);
    g_roomDropImages.fetch_add(1, std::memory_order_relaxed);
    return true;
}

// Room scale. Legacy: asks for Jin to be moved under the player after a step. Strict: asks,
// every image, for all of the player's neck's lead (`lean`, world cm) to be moved, with the
// room total this image's view already took in (`seen`). Once a second while he is moved it
// logs: strict, the lag between the player's neck and his (median and most), the walls and
// the eye over his neck base; both, the most the view moved by itself between two images.
void FollowSteps(bool onHero, const float lean[3], const float centre[16],
                 const cameramath::HeadSample& head, float turn, uint64_t now,
                 const double seen[2]) {
    static std::mutex mutex;
    static roomfollow::Follow follow;
    static float lastEye[2] = {}, lastHead[2] = {}, lastTurn = 0.0f;
    static uint64_t lastTick = 0, logTick = 0;
    static float worst = 0.0f, loggedAdded = 0.0f, loggedPushed = 0.0f;
    static uint32_t images = 0;
    // Strict's second.
    static roomfollow::LagStats lag, eyeHeight;
    static float eyeLowest = 1.0e9f;
    static uint32_t waited = 0, walled = 0, unread = 0;
    static unsigned loggedWalls = 0;
    std::lock_guard lock(mutex);
    const bool strict = RoomStrictActive();
    const bool allowed = RoomFollowAllowed(onHero, now, strict);
    if (strict) {
        follow = roomfollow::Follow();  // the legacy follow starts afresh if it comes back
        if (allowed) {
            roommove::AskStrict(lean, seen);
        }
    }
    const bool was = follow.following();
    if (!strict) {
        float left[2];
        follow.Update(lean, allowed, left);
        if (follow.following() || was) {
            roommove::Ask(left);
        }
    }

    // The head's own movement, in the world. Anything else in the view's is an error.
    float stage[3] = {head.position[0], head.position[1], head.position[2]};
    float game[3], world[3];
    cameramath::StageToGame(stage, game);
    cameramath::Yaw(turn, game, world);
    const float at[2] = {world[0] * 100.0f, world[1] * 100.0f};
    // Strict: not while the stick moves him or the view turns (the view goes with him then).
    const bool moving = strict ? allowed && !xr::PlayerMoving() && !xr::PlayerTurning()
                               : follow.following() && was;
    if (moving && now - lastTick <= 50 && turn == lastTurn) {
        worst = std::fmax(worst, std::hypot((centre[12] - lastEye[0]) - (at[0] - lastHead[0]),
                                            (centre[13] - lastEye[1]) - (at[1] - lastHead[1])));
        ++images;
    }
    lastEye[0] = centre[12];
    lastEye[1] = centre[13];
    lastHead[0] = at[0];
    lastHead[1] = at[1];
    lastTurn = turn;
    lastTick = now;

    if (strict) {
        const roommove::State state = roommove::Read();
        if (onHero) {
            if (allowed && !state.game) {
                lag.Add(std::hypot(lean[0], lean[1]));
                walled += state.blocked ? 1 : 0;
            } else {
                ++waited;
            }
            const float eye = g_eyeOverNeck.load(std::memory_order_relaxed);
            const uint64_t eyeTick = g_eyeOverNeckTick.load(std::memory_order_relaxed);
            if (eyeTick != 0 && now - eyeTick <= 100 && std::isfinite(eye)) {
                eyeHeight.Add(eye);
                eyeLowest = std::fmin(eyeLowest, eye);
            } else {
                ++unread;
            }
        }
        if (state.walls != loggedWalls) {
            if (state.blocked) {
                Log("room: strict, BLOCKED by a wall (toward %.2f, %.2f in the world): he slides "
                    "along it; the player's neck leads him by up to %.0f cm, and the view stops "
                    "there",
                    state.wall[0], state.wall[1], g_roomLead.load(std::memory_order_relaxed));
            }
            loggedWalls = state.walls;
        }
        if (logTick == 0) {
            logTick = now;
        }
        if (now - logTick >= 1000) {
            const float dropped = g_roomDropped.exchange(0.0f, std::memory_order_relaxed);
            const uint32_t dropImages = g_roomDropImages.exchange(0, std::memory_order_relaxed);
            if (lag.seen() > 0 || dropImages > 0) {  // on foot (not riding, not a cutscene)
                Log("room: strict, the player's neck from his: median %.1f cm, %.1f at most (%d "
                    "images followed, %u waited%s); moved %.1f cm, pushed back %.1f cm; at a "
                    "wall in %u images%s, the lead dropped %.1f cm in %u; the eye over his neck "
                    "base: median %.1f cm, %.1f at least (%u images without it); the view moved "
                    "by itself %.2f cm at most in an image (%u images)",
                    lag.Median(), lag.most(), lag.seen(), waited,
                    state.game ? ", a pair moves him now" : "", state.added - loggedAdded,
                    state.pushed - loggedPushed, walled, state.blocked ? ", BLOCKED now" : "",
                    dropped, dropImages, eyeHeight.Median(),
                    eyeHeight.seen() ? eyeLowest : 0.0f, unread, worst, images);
            }
            loggedAdded = state.added;
            loggedPushed = state.pushed;
            lag.Reset();
            eyeHeight.Reset();
            eyeLowest = 1.0e9f;
            waited = walled = unread = 0;
            worst = 0.0f;
            images = 0;
            logTick = now;
        }
        return;
    }

    if (follow.following() != was || (follow.following() && now - logTick >= 1000)) {
        const roommove::State state = roommove::Read();
        Log("room: %s, %.1f cm to go (neck %+.1f cm), moved %.1f cm, pushed back %.1f cm%s; "
            "the view moved by itself %.2f cm at most in an image (%u images); threads: "
            "camera %lu, Jin %u",
            !follow.following() ? "STOPPED" : was ? "following" : "STARTED",
            std::hypot(lean[0], lean[1]), lean[2], state.added - loggedAdded,
            state.pushed - loggedPushed,
            state.blocked ? ", BLOCKED" : state.game ? ", WAITING (a pair moves him)" : "", worst,
            images,
            GetCurrentThreadId(), state.thread);
        loggedAdded = state.added;
        loggedPushed = state.pushed;
        worst = 0.0f;
        images = 0;
        logTick = now;
    }
}

// vr_bow.txt: what Jin carries, when the bow comes up and 1.5 s later, to find the bow's
// object and the joint it hangs on (to put it in the left hand, as the sword is put in the
// right). Only read. Each of his things: its type, the joint at +0xF0 (as for the carried
// sword), and its place (+0x150 is its matrix); and the drawn slot +0x2B8 and +0x2A0.
void LogCarried(const char* when) {
    constexpr uintptr_t kHolder = 0x9C8, kItems = 0x40, kItemCount = 0x48;
    const uintptr_t pawn = g_heroPawn.load(std::memory_order_acquire);
    uintptr_t vtable = 0, holder = 0, items = 0, drawn = 0;
    int32_t count = 0, changes = 0;
    if (!pawn || !ReadPointer(pawn, &vtable) || vtable != g_mainImageBase + kHeroVtable ||
        !ReadPointer(pawn + kHolder, &holder) || !holder ||
        !ReadPointer(holder + kItems, &items) || !ReadBytes(holder + kItemCount, &count, 4) ||
        count <= 0 || count > 64) {
        Log("bow: carried (%s): Jin's things cannot be read", when);
        return;
    }
    ReadPointer(holder + 0x2B8, &drawn);
    ReadBytes(holder + 0x2A0, &changes, 4);
    Log("bow: carried (%s): %d things, drawn slot %llX, +0x2A0=%d", when, count,
        static_cast<unsigned long long>(drawn), changes);
    for (int32_t i = 0; i < count; ++i) {
        uintptr_t item = 0, itemVtable = 0, data = 0;
        int32_t type = -1;
        uint32_t joint = 0;
        float place[3] = {};
        if (!ReadPointer(items + i * sizeof(uintptr_t), &item) || !item ||
            !ReadPointer(item, &itemVtable)) {
            continue;
        }
        if (ReadPointer(item + 0x28, &data) && data) {
            ReadBytes(data + 0x330, &type, 4);
        }
        ReadBytes(item + 0xF0, &joint, 4);
        ReadFloats(item + 0x150 + 0x30, place, 3);
        Log("bow:   thing %d at %llX vtable +0x%llX type %d joint %u at (%.0f, %.0f, %.0f)", i,
            static_cast<unsigned long long>(item),
            static_cast<unsigned long long>(itemVtable - g_mainImageBase), type, joint,
            place[0], place[1], place[2]);
    }
}

bool WriteFloat(uintptr_t address, float value);
// One of Jin's things by its type, and the joint it hangs on; 0 if he has none.
uintptr_t FindThing(int32_t wanted, uint32_t* joint) {
    constexpr uintptr_t kHolder = 0x9C8, kItems = 0x40, kItemCount = 0x48;
    const uintptr_t pawn = g_heroPawn.load(std::memory_order_acquire);
    uintptr_t vtable = 0, holder = 0, items = 0;
    int32_t count = 0;
    if (!pawn || !ReadPointer(pawn, &vtable) || vtable != g_mainImageBase + kHeroVtable ||
        !ReadPointer(pawn + kHolder, &holder) || !holder ||
        !ReadPointer(holder + kItems, &items) || !ReadBytes(holder + kItemCount, &count, 4) ||
        count <= 0 || count > 64) {
        return 0;
    }
    for (int32_t i = 0; i < count; ++i) {
        uintptr_t item = 0, data = 0;
        int32_t type = -1;
        if (ReadPointer(items + i * sizeof(uintptr_t), &item) && item &&
            ReadPointer(item + 0x28, &data) && data && ReadBytes(data + 0x330, &type, 4) &&
            type == wanted) {
            ReadBytes(item + 0xF0, joint, 4);
            return item;
        }
    }
    return 0;
}

// ---------------------------------------------------------------------------------------
// The bow with the grips (vr_bow.txt's 6th number, bow_grips.txt, BowGrips.h).

constexpr int32_t kBowType = 10;     // the bow: on joint 5 (his back) put away, 639 out
constexpr int32_t kQuiverType = 13;  // probably the quiver: on joint 5, at his hips (bout 19)
constexpr int32_t kArrowType = 25;   // the arrow in the right hand, on 637 while the bow is out
constexpr int32_t kSwordType = 7;    // the katana: 592 stored, 637 drawn
constexpr uint32_t kBack = 5;        // the joint the bow and the quiver hang on, put away

// A thing's place in Jin's model space (`root` his world matrix, rows forward, left, up,
// position). False if it cannot be read.
bool ThingInModel(uintptr_t item, const float root[16], float out[3]) {
    float world[3];
    return item && ReadFloats(item + 0x150 + 0x30, world, 3) &&
           nativedraw::ToLocal(world, root, out);
}

// ---------------------------------------------------------------------------------------
// quiver_mesh.txt (QuiverMesh.h): Jin's quiver where the right grip takes arrows, and its
// arrows as many as he has.

std::mutex g_quiverMutex;
quivermesh::Settings g_quiverSettings;  // the control thread's reading of the file
// What the meshes draw in the quiver (MeasureBowReach, read by MeasureGadgets), in his model
// space: the grab spot (the quiver's mouth), the quiver's up, a side for the arrows' circle.
struct QuiverDraw {
    bool known = false;
    float spot[3] = {};
    float axis[3] = {0.0f, 0.0f, 1.0f};
    float side[3] = {1.0f, 0.0f, 0.0f};
    int arrows = 0;  // how many are drawn
    float lift = 0.0f;
};
QuiverDraw g_quiverDraw;

quivermesh::Settings QuiverSettings() {
    std::lock_guard lock(g_quiverMutex);
    return g_quiverSettings;
}

int QuiverArrows(int* kind);  // with Jin's gadget counts, below

// A carried thing's local position: +0x120 (QuiverMesh.h), the w after it left alone.
constexpr uintptr_t kThingLocal = 0x120;
constexpr uintptr_t kThingParent = 0x38;    // the entity it hangs on
constexpr uintptr_t kThingAttached = 0xF4;  // a byte: on its parent's joint
constexpr uintptr_t kParentJoints = 0x278;  // the parent's joint matrices, (joint + 1) * 0x40
constexpr uint32_t kHidesBowAndQuiver = 0x1CF5301;  // the game's "Hide bow and quiver" option

bool WriteLocal(uintptr_t item, const float local[3]) {
    return WriteFloat(item + kThingLocal, local[0]) &&
           WriteFloat(item + kThingLocal + 4, local[1]) &&
           WriteFloat(item + kThingLocal + 8, local[2]);
}

// Puts the game's quiver (`item`, on `joint`) where its mouth is on the grab spot (`spot`, in
// his model space; `root` his world matrix), or back where the game had it when `want` is
// false. `axis` (his model space): the quiver's up, when it could be read.
void MoveQuiver(uintptr_t item, uint32_t joint, const float root[16], const float spot[3],
                bool want, const quivermesh::Settings& settings, float axis[3], bool* axisKnown) {
    static quivermesh::Keeper keeper;
    static uint64_t logged = 0;
    static int lastWhy = -1;
    *axisKnown = false;
    uintptr_t parent = 0, joints = 0;
    uint8_t attached = 0;
    float local[3]{}, thing[16]{}, jointAt[16]{};
    const bool readable =
        item && joint == kBack && ReadPointer(item + kThingParent, &parent) && parent &&
        ReadBytes(item + kThingAttached, &attached, 1) && attached &&
        ReadFloats(item + kThingLocal, local, 3) && ReadFloats(item + 0x150, thing, 16) &&
        nativesword::Rigid(thing) && ReadPointer(parent + kParentJoints, &joints) && joints &&
        ReadFloats(joints + (static_cast<uintptr_t>(joint) + 1) * 0x40, jointAt, 16);
    if (readable) {
        // The quiver's up (its Z), turned into his model space.
        for (int k = 0; k < 3; ++k) {
            axis[k] = thing[8] * root[k * 4] + thing[9] * root[k * 4 + 1] +
                      thing[10] * root[k * 4 + 2];
        }
        *axisKnown = std::isfinite(axis[0]) && std::isfinite(axis[1]) && std::isfinite(axis[2]);
    }
    const auto putBack = [&](const char* why) {
        if (keeper.wrote() && keeper.item() == item && item) {
            WriteLocal(item, keeper.own());
            Log("quiver: the game's quiver put back where the game hangs it (%s)", why);
        }
        keeper.Forget();
    };
    if (!want || !readable) {
        putBack(!want ? "quiver_mesh.txt off, move 0, or not the hip quiver"
                      : "it cannot be read now");
        if (want && lastWhy != 1) {
            lastWhy = 1;
            Log("quiver: the game's quiver (type 13) cannot be read: item %llX, joint %u, "
                "attached %u; it is not moved",
                static_cast<unsigned long long>(item), joint, attached);
        } else if (!want) {
            lastWhy = -1;
        }
        return;
    }
    if (keeper.Seen(item, local)) {
        uint8_t hidden = 0;
        const bool hideRead = ReadBytes(g_mainImageBase + kHidesBowAndQuiver, &hidden, 1);
        Log("quiver: the game's quiver %llX on joint %u, its own local place (%.1f, %.1f, %.1f) "
            "cm; the game's 'Hide bow and quiver' option (+0x%X) %s",
            static_cast<unsigned long long>(item), joint, local[0], local[1], local[2],
            kHidesBowAndQuiver,
            !hideRead ? "cannot be read"
            : hidden  ? "is ON: the game does not draw it (the mod's arrows still show)"
                      : "is off");
    }
    float spotWorld[3], origin[3], next[3];
    for (int k = 0; k < 3; ++k) {
        spotWorld[k] = root[12 + k] + spot[0] * root[k] + spot[1] * root[4 + k] +
                       spot[2] * root[8 + k];
    }
    const float up[3] = {thing[8], thing[9], thing[10]};
    if (!quivermesh::Origin(spotWorld, up, settings.mouth, origin) ||
        !quivermesh::LocalFor(jointAt, origin, next)) {
        return;
    }
    if (!quivermesh::MoveOk(keeper.own(), next)) {
        putBack("the move would be too far");
        if (lastWhy != 2) {
            lastWhy = 2;
            Log("quiver: NOT moved: (%.1f, %.1f, %.1f) is more than %.0f cm from the game's own "
                "(%.1f, %.1f, %.1f)",
                next[0], next[1], next[2], quivermesh::kMostMove, keeper.own()[0],
                keeper.own()[1], keeper.own()[2]);
        }
        return;
    }
    if (WriteLocal(item, next)) {
        keeper.Wrote(next);
    }
    const uint64_t now = GetTickCount64();
    if (lastWhy != 0 || now - logged >= 10000) {
        const float d[3] = {next[0] - keeper.own()[0], next[1] - keeper.own()[1],
                            next[2] - keeper.own()[2]};
        Log("quiver: %s: its mouth (%.0f cm up its Z) on the grab spot (%.0f, %.0f, %.0f in "
            "Jin), its local place (%.1f, %.1f, %.1f), %.1f cm from the game's own",
            lastWhy != 0 ? "the game's quiver MOVED" : "moved", settings.mouth, spot[0],
            spot[1], spot[2], next[0], next[1], next[2], quivermesh::Length(d));
        lastWhy = 0;
        logged = now;
    }
}

// The anchors that what the grips take from his body hangs on (torsogadgets::AnchorFrame):
// from `joints` 0 to 10 as posed (model space), the chest's axes, and the left hand as drawn
// (`leftHand` like joint 513, or null: no wrist anchor). The gadgets, the bow's spot and the
// quivers' spots all use it, so they follow his body together.
torsogadgets::Body BodyAnchors(const float* joints, const nativespine::Torso& torso,
                               const float* leftHand, bool leftTracked, const float* elbow) {
    torsogadgets::Body body;
    if (elbow && leftHand && leftTracked) {
        body.elbowKnown = true;
        std::memcpy(body.elbow, elbow, sizeof(body.elbow));
    }
    for (int i = 0; i < 3; ++i) {
        body.chest[i] = joints[nativespine::kChest * 16 + 12 + i];
        body.hips[i] = joints[3 * 16 + 12 + i];
        body.forward[i] = torso.forward[i];
        body.left[i] = torso.left[i];
        body.up[i] = torso.up[i];
        if (leftHand) {
            body.wrist[i] = leftHand[12 + i];
            body.wristForward[i] = leftHand[i];
            // Its Y is Z (away from the thumb) x X (the fingers): into the palm. The back of
            // the hand is the other way.
            body.wristUp[i] = -leftHand[4 + i];
        }
    }
    body.wristKnown = leftHand && leftTracked;
    body.wristUpKnown = body.wristKnown;
    return body;
}

// The bow on his back (0) and the quiver (1), in his model space, for the marker
// (MeasureGadgets): where the grips take them.
struct BowMarks {
    bool known[2] = {};
    bool in[2] = {};
    float point[2][3] = {};
    float wrist[2] = {-1.0f, -1.0f};  // cm from the wrist (as the grips measure), -1 none
    float radius[2] = {};             // the grips' reach
};
std::mutex g_bowMarksMutex;
BowMarks g_bowMarks;

// Where the hands are from the bow on Jin's back and from his quiver, in his model space,
// for the grips (read by PlayBowGrips). `wrists` are the player's, in his model space, and
// `gripsAt` the controllers' grips (where a press is, BowGrips.h's kQuiverFront);
// `body` the anchors the spots hang on (BodyAnchors); `eye` the view, only for the log;
// `draw` is the sword's.
void MeasureBowReach(const float root[16], const float wrists[2][3],
                     const float gripsAt[2][3], const bool valid[2],
                     const torsogadgets::Body& body, const float eye[3],
                     const nativedraw::SwordDraw::Output& draw) {
    const vrbow::Config config = xr::BowConfig();
    static std::atomic<bool> spotsLogged{false};
    if (!config.on || !config.grips) {
        spotsLogged.store(false, std::memory_order_relaxed);
        {
            // No grips, no grab spot: the game's quiver goes back where the game hangs it.
            uint32_t joint = 0;
            float axis[3]{};
            const float none[3]{};
            bool axisKnown = false;
            MoveQuiver(FindThing(kQuiverType, &joint), joint, root, none, false,
                       QuiverSettings(), axis, &axisKnown);
            std::lock_guard quiverLock(g_quiverMutex);
            g_quiverDraw = QuiverDraw();
        }
        std::lock_guard lock(g_bowMarksMutex);
        g_bowMarks = BowMarks();
        return;
    }
    const bowgrips::Config grips = xr::BowGripConfig();
    bowgrips::Reaches reach;
    reach.known = true;
    reach.swordOut = draw.state == nativedraw::State::Held ||
                     draw.state == nativedraw::State::Drawing ||
                     draw.state == nativedraw::State::Sliding;
    uint32_t bowJoint = 0, quiverJoint = 0;
    float bow[3]{}, quiver[3]{};
    // The spots, children of the chest and the belt (BowGrips.h).
    float bowSpot[3]{}, quiverSpot[3]{};
    const bool hasQuiver = grips.quiver != bowgrips::Quiver::None;
    const bool bowSpotKnown = bowgrips::SpotPoint(body, bowgrips::kBowSpot, bowSpot);
    const bool quiverSpotKnown =
        hasQuiver && bowgrips::SpotPoint(body, bowgrips::QuiverSpot(grips.quiver), quiverSpot);
    if (!spotsLogged.exchange(true, std::memory_order_relaxed)) {
        Log("bow: spots in Jin's model space: the bow's at (%.0f, %.0f, %.0f) on the chest, the "
            "quiver's at (%.0f, %.0f, %.0f) %s; the chest (joint 10) at (%.0f, %.0f, %.0f), the "
            "hips (joint 3) at (%.0f, %.0f, %.0f)",
            bowSpot[0], bowSpot[1], bowSpot[2], quiverSpot[0], quiverSpot[1], quiverSpot[2],
            bowgrips::QuiverName(grips.quiver), body.chest[0], body.chest[1], body.chest[2],
            body.hips[0], body.hips[1], body.hips[2]);
    }
    const uintptr_t bowItem = FindThing(kBowType, &bowJoint);
    const bool bowKnown = bowJoint == kBack && ThingInModel(bowItem, root, bow);
    if (valid[0]) {
        reach.bow =
            bowgrips::Measure(wrists[0], bowKnown, bow, bowSpotKnown, bowSpot, grips.bowReach);
    }
    {
        // Bout 71: "the scabbard goes first" refused the bow to a hand 33 to 48 cm from it.
        // Only when the hand is nearer the scabbard than the bow.
        float bowCm = reach.bow.object;
        if (reach.bow.spot >= 0.0f && (bowCm < 0.0f || reach.bow.spot < bowCm)) {
            bowCm = reach.bow.spot;
        }
        reach.scabbardFirst = draw.inReach[0] &&
                              !(draw.reach[0] >= 0.0f && bowCm >= 0.0f && bowCm < draw.reach[0]);
    }
    const uintptr_t quiverItem = FindThing(kQuiverType, &quiverJoint);
    const bool hip = grips.quiver == bowgrips::Quiver::Hip;
    // quiver_mesh.txt (QuiverMesh.h): the game's quiver to the grab spot, its arrows as many
    // as Jin has of the half bow's kind, and none left gives nothing.
    {
        const quivermesh::Settings quiverMesh = QuiverSettings();
        float quiverAxis[3] = {0.0f, 0.0f, 1.0f};
        bool quiverAxisKnown = false;
        MoveQuiver(quiverItem, quiverJoint, root, quiverSpot,
                   quiverMesh.on && quiverMesh.move && hip && quiverSpotKnown, quiverMesh,
                   quiverAxis, &quiverAxisKnown);
        int arrowKind = -1;
        const int arrowsLeft = quiverMesh.on && hasQuiver ? QuiverArrows(&arrowKind) : -1;
        reach.quiverEmpty = quivermesh::Empty(quiverMesh.on && hasQuiver, arrowsLeft);
        static int loggedKind = -2, loggedLeft = -2;
        if (quiverMesh.on && (arrowKind != loggedKind || arrowsLeft != loggedLeft)) {
            Log("quiver: the half bow is set to %s arrows (craft item %d): %d left (-1 not "
                "known)%s; %d drawn in the quiver",
                quivermesh::ArrowKindName(arrowKind), arrowKind, arrowsLeft,
                reach.quiverEmpty ? ": NONE, a grip at the quiver takes nothing" : "",
                quivermesh::Shown(arrowsLeft, quiverMesh.arrows));
            loggedKind = arrowKind;
            loggedLeft = arrowsLeft;
        } else if (!quiverMesh.on) {
            loggedKind = loggedLeft = -2;
        }
        QuiverDraw shaft;
        shaft.known = quiverMesh.on && hasQuiver && quiverSpotKnown;
        std::memcpy(shaft.spot, quiverSpot, sizeof(shaft.spot));
        if (quiverAxisKnown && hip) {
            std::memcpy(shaft.axis, quiverAxis, sizeof(shaft.axis));
        } else {
            std::memcpy(shaft.axis, body.up, sizeof(shaft.axis));
        }
        std::memcpy(shaft.side, body.forward, sizeof(shaft.side));
        shaft.arrows = quivermesh::Shown(arrowsLeft, quiverMesh.arrows);
        shaft.lift = quiverMesh.lift;
        std::lock_guard quiverLock(g_quiverMutex);
        g_quiverDraw = shaft;
    }
    const bool quiverKnown = hip && ThingInModel(quiverItem, root, quiver);
    if (valid[1] && hasQuiver) {
        reach.quiver = bowgrips::Measure(wrists[1], quiverKnown, quiver, quiverSpotKnown,
                                         quiverSpot, grips.quiverReach);
    }
    // What the grips there are meant for (BowGrips.h, bouts 100-199): the right hand at the
    // sheathed sword's hilt draws it, and a grip in front of him is not reaching behind him.
    {
        float quiverCm = reach.quiver.object;
        if (reach.quiver.spot >= 0.0f && (quiverCm < 0.0f || reach.quiver.spot < quiverCm)) {
            quiverCm = reach.quiver.spot;
        }
        reach.hiltFirst = bowgrips::HiltFirst(nativedraw::HiltFree(draw) && draw.inReach[1],
                                              draw.reach[1], quiverCm);
        reach.bowInFront =
            valid[0] && bowgrips::InFront(body, bowgrips::kBowSpot, gripsAt[0], true);
        reach.quiverInFront =
            valid[1] && hasQuiver &&
            bowgrips::InFront(body, bowgrips::QuiverSpot(grips.quiver), gripsAt[1], false);
    }
    {
        // For the grab system (GrabShadow): the bow on his back and the quiver.
        std::lock_guard grabLock(g_grabSysMutex);
        GrabPlacesSeen& g = g_grabPlaces;
        g.bowTick = GetTickCount64();
        g.bow = bowKnown || bowSpotKnown;
        std::memcpy(g.bowAt, bowKnown ? bow : bowSpot, sizeof(g.bowAt));
        g.quiver = hasQuiver && !reach.quiverEmpty && (quiverKnown || quiverSpotKnown);
        std::memcpy(g.quiverAt, quiverKnown ? quiver : quiverSpot, sizeof(g.quiverAt));
    }
    if (GrabSelects()) {
        // grab_system.txt (phase 3): a grip at the bow or the quiver takes it only when the core
        // hovers it; else the press is "meant for something else" (BowGrips.h InFront: no
        // refusal buzz), and the gadgets are not held off by the bow's place.
        if (!GrabAllows(0, grabsys::kBow)) {
            reach.bowInFront = true;
        } else if (GrabHover(0) == grabsys::kBow) {
            reach.scabbardFirst = false;
            reach.bowInFront = false;
        }
        if (!GrabAllows(1, grabsys::kQuiver)) {
            reach.quiverInFront = true;
        } else if (GrabHover(1) == grabsys::kQuiver) {
            reach.hiltFirst = false;
            reach.quiverInFront = false;
        }
    }
    xr::SetBowReach(reach);
    {
        BowMarks marks;
        // The game's thing where it can be read, its spot on the body otherwise.
        marks.known[0] = valid[0];
        marks.in[0] = reach.bow.in;
        marks.radius[0] = grips.bowReach;
        marks.radius[1] = grips.quiverReach;
        for (int side = 0; side < 2; ++side) {
            const bowgrips::Reach& r = side == 0 ? reach.bow : reach.quiver;
            marks.wrist[side] = r.object >= 0.0f && (r.spot < 0.0f || r.object < r.spot)
                                    ? r.object
                                    : r.spot;
        }
        std::memcpy(marks.point[0], bowKnown ? bow : bowSpot, sizeof(bow));
        marks.known[1] = valid[1] && hasQuiver;
        marks.in[1] = reach.quiver.in;
        std::memcpy(marks.point[1], quiverKnown ? quiver : quiverSpot, sizeof(quiver));
        std::lock_guard lock(g_bowMarksMutex);
        g_bowMarks = marks;
    }

    // Once a second while a grip is near: what is where, to place them.
    static std::mutex mutex;
    static uint64_t logged = 0;
    std::lock_guard lock(mutex);
    const uint64_t now = GetTickCount64();
    const bool close = (reach.bow.spot >= 0.0f && reach.bow.spot <= 2.0f * grips.bowReach) ||
                       (reach.quiver.spot >= 0.0f &&
                        reach.quiver.spot <= 2.0f * grips.quiverReach);
    if (close && now - logged >= 1000) {
        logged = now;
        static const char* const kStates[] = {"not known", "STORED",   "DRAWING", "SLIDING",
                                              "HELD",      "SHEATHED", "DROPPED"};
        const int state = static_cast<int>(draw.state);
        uint64_t drawTick = 0;
        const vrbow::DrawOutput bowDraw = xr::BowDraw(&drawTick);
        const bool fresh = drawTick != 0 && now - drawTick <= 200;
        Log("bow: reach: left wrist %.0f cm from the bow on his back (joint %u, at %.0f %.0f "
            "%.0f) and %.0f from the shoulder spot (at %.0f %.0f %.0f)%s%s; right wrist %.0f "
            "cm from the quiver (type 13, joint %u, at %.0f %.0f %.0f) and %.0f from its spot "
            "(at %.0f %.0f %.0f)%s; eye at %.0f %.0f %.0f; the sword %s (%s)%s; the bow %s, %s",
            reach.bow.object, bowJoint, bow[0], bow[1], bow[2], reach.bow.spot, bowSpot[0],
            bowSpot[1], bowSpot[2], reach.bow.in ? " IN REACH" : "",
            reach.scabbardFirst ? " (the scabbard goes first: it is nearer)" : "",
            reach.quiver.object, quiverJoint, quiver[0], quiver[1], quiver[2],
            reach.quiver.spot, quiverSpot[0], quiverSpot[1], quiverSpot[2],
            reach.quiver.in ? " IN REACH" : "", eye[0], eye[1], eye[2],
            reach.swordOut ? "OUT" : "away", state >= 0 && state < 7 ? kStates[state] : "?",
            reach.swordOut && !grips.withSword ? ", the grips take nothing" : "",
            fresh && bowDraw.bow ? "HELD" : "not held",
            fresh ? vrbow::StageName(bowDraw.stage) : "no draw");
    }
}

// The index fingers' base joints (the knuckles): the hand's joint and 4 (FingerPose.h's
// chain), 517 on the left hand and 565 on the right. The arrow rests on the left one and is
// nocked at the right one.
constexpr uint32_t kKnuckles[2] = {fingers::kHands[0] + fingers::kChain[0][1],
                                   fingers::kHands[1] + fingers::kChain[0][1]};

// The nock, as posed: the right index knuckle with the game's fingers, and where the index and
// middle fingers hook the string as far as they do (ArrowHand.h's HookPoint and NockAt). For
// the arrow's line (NockArrow) and the aim (PublishKnuckles) alike, so the arrow's nock sits in
// the hook. False if the knuckle cannot be read.
bool DrawNock(uintptr_t joints, float out[3]) {
    constexpr uint32_t kRight = fingers::kHands[1];
    float knuckle[3]{}, index[3]{}, middle[3]{}, hook[3]{};
    if (!ReadFloats(joints + kKnuckles[1] * 0x40 + 0x30, knuckle, 3)) {
        return false;
    }
    const float hooked = g_arrowHooked.load(std::memory_order_relaxed);
    const bool hookKnown =
        hooked > 0.0f &&
        ReadFloats(joints + (kRight + fingers::kChain[0][3]) * 0x40 + 0x30, index, 3) &&
        ReadFloats(joints + (kRight + fingers::kChain[1][3]) * 0x40 + 0x30, middle, 3) &&
        arrowhand::HookPoint(index, middle, hook);
    arrowhand::NockAt(knuckle, hookKnown ? hook : nullptr, hooked, out);
    return true;
}

// The arrow's line from Jin's drawn hands, in the world: from the right index knuckle (the
// nock) through the left one (the arrow rest). Published by each pose of Jin (left image),
// after every edit of his hands, for the aim (AimBow).
struct Knuckles {
    uint64_t tick = 0;
    float nock[3] = {};
    float rest[3] = {};
    // With the 7th number 3 (NockArrow, ArrowNock.h): the rest between the left index and
    // middle fingers, and the bow's own line (unit), each when known; `arrowTick` when given.
    uint64_t arrowTick = 0;
    bool betweenKnown = false;
    float between[3] = {};
    bool bowLineKnown = false;
    float bowLine[3] = {};
};
std::mutex g_knucklesMutex;
Knuckles g_knuckles;

void PublishKnuckles(uintptr_t job, uintptr_t joints) {
    const vrbow::Config config = xr::BowConfig();
    if (!config.on) {
        return;
    }
    float root[16]{}, at[2][3]{}, world[2][3]{};
    if (!ReadFloats(job, root, 16) || !nativesword::Rigid(root) ||
        !ReadFloats(joints + kKnuckles[0] * 0x40 + 0x30, at[0], 3) ||
        !DrawNock(joints, at[1])) {  // the right index knuckle, or the hook (ArrowHand.h)
        return;
    }
    nativedraw::ToModel(at[0], root, world[0]);
    nativedraw::ToModel(at[1], root, world[1]);
    std::lock_guard lock(g_knucklesMutex);
    g_knuckles.tick = GetTickCount64();
    std::memcpy(g_knuckles.rest, world[0], sizeof(world[0]));
    std::memcpy(g_knuckles.nock, world[1], sizeof(world[1]));
}

// ---------------------------------------------------------------------------------------
// Gadgets on Jin's body (torso_gadgets.txt, TorsoGadgets.h, docs/TORSO-GADGETS.md).

// Jin's health, or -1.
float JinHealth() {
    const uintptr_t pawn = g_heroPawn.load(std::memory_order_acquire);
    float health = -1.0f;
    if (!pawn || !ReadFloats(pawn + 0x1974, &health, 1)) {
        return -1.0f;
    }
    return health;
}


// Jin's gadget counts: the path from the game's own count getter (GadgetCounts.h), found once.
// Bout 202: the old check compared the setter's bytes where the mod's own arrow count hook had
// already put its jump, so it never passed. The getter and the code it calls are not hooked.

// The image's .text, for the getter's signature when it is not at its place.
bool ImageText(uint32_t* begin, uint32_t* size) {
    if (!g_mainImageBase) {
        return false;
    }
    const auto* base = reinterpret_cast<const uint8_t*>(g_mainImageBase);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) {
        return false;
    }
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) {
        return false;
    }
    const IMAGE_SECTION_HEADER* section = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++section) {
        if (std::memcmp(section->Name, ".text", 6) == 0) {
            *begin = section->VirtualAddress;
            *size = section->Misc.VirtualSize;
            return true;
        }
    }
    return false;
}

const gadgetcounts::Path& CountPath() {
    static const gadgetcounts::Path path = [] {
        namespace gc = gadgetcounts;
        gc::Path found;
        uint32_t textBegin = 0, textSize = 0;
        if (!ImageText(&textBegin, &textSize)) {
            Log("gadgets: Jin's gadget counts NOT found (the game's .text not read): every "
                "gadget is shown, as before");
            return found;
        }
        // Only the image's own code is read.
        const auto fetch = [&](uint32_t rva, size_t size) -> const uint8_t* {
            if (rva < textBegin || static_cast<uint64_t>(rva) + size >
                                       static_cast<uint64_t>(textBegin) + textSize) {
                return nullptr;
            }
            return reinterpret_cast<const uint8_t*>(g_mainImageBase + rva);
        };
        const char* how = "at its place";
        if (!gc::Follow(gc::kCountGet, fetch, found)) {
            how = "by its signature";
            sigs::Pattern pattern;
            size_t where[2] = {};
            const size_t n =
                sigs::Parse(gc::kCountGetPattern, pattern)
                    ? sigs::FindAll(reinterpret_cast<const uint8_t*>(g_mainImageBase + textBegin),
                                    textSize, pattern, where, 1)
                    : 0;
            if (n == 1) {
                gc::Follow(textBegin + static_cast<uint32_t>(where[0]), fetch, found);
            } else {
                Log("gadgets: the game's count getter is not at +0x%X, and its signature matches "
                    "%zu places in .text",
                    gc::kCountGet, n);
            }
        }
        if (found.found) {
            Log("gadgets: Jin's gadget counts found through the game's count getter +0x%X (%s): "
                "the inventory +0x%X (+0x%X passed), the bank by the byte +0x%X (%u: +0x%X, %u: "
                "+0x%X, else +0x%X), Jin's count at the bank +%d + kind*4; a gadget he has none "
                "of is hidden and cannot be taken",
                found.countGet, how, found.inventoryArg - 0x28u, found.inventoryArg,
                found.slotByte, found.slotValue[0], found.bank[0] + 0x28, found.slotValue[1],
                found.bank[1] + 0x28, found.bank[2] + 0x28, found.countDisp);
        } else {
            Log("gadgets: Jin's gadget counts NOT found (the game's count getter, its bank "
                "getter or its save-slot tests have other bytes): every gadget is shown, as "
                "before");
        }
        return found;
    }();
    return path;
}

bool CountReadFound() { return g_mainImageBase && CountPath().found; }

// The save-slot byte the bank getter tests, or -1.
int CountSlot() {
    if (!CountReadFound()) {
        return -1;
    }
    uint8_t slot = 0;
    if (!ReadBytes(g_mainImageBase + CountPath().slotByte, &slot, 1)) {
        return -1;
    }
    return slot;
}

// The count of craft item `kind` in each of the inventory's three banks, for the log (the
// one that is Jin's: JinCraftCount): the bank for neither save-slot test, the first test's,
// the second's (+0xC50, +0x2F40, +0x4AE0 on this build). -1 for one that cannot be read.
void CraftCounts(int kind, int out[3]) {
    for (int i = 0; i < 3; ++i) {
        out[i] = -1;
    }
    if (!CountReadFound() || kind < 0 || kind >= infinitearrows::kKinds) {
        return;
    }
    const gadgetcounts::Path& path = CountPath();
    constexpr int kOrder[3] = {2, 0, 1};
    for (int i = 0; i < 3; ++i) {
        ReadBytes(g_mainImageBase + path.inventoryArg + path.bank[kOrder[i]] + path.countDisp +
                      kind * 4,
                  &out[i], 4);
    }
}

// Where Jin's count of craft item `kind` is now (the bank the game's getter picks), or 0.
uintptr_t JinCraftCountAt(int kind) {
    const int slot = CountSlot();
    if (kind < 0 || kind >= infinitearrows::kKinds || slot < 0) {
        return 0;
    }
    return g_mainImageBase + gadgetcounts::CountAt(CountPath(), static_cast<uint8_t>(slot), kind);
}

// Jin's count of craft item `kind`, or -1 if it cannot be read (or makes no sense): not
// known, so the gadget is shown.
int JinCraftCount(int kind) {
    const uintptr_t at = JinCraftCountAt(kind);
    int32_t count = -1;
    const bool read = at && ReadBytes(at, &count, 4);
    return gadgetcounts::Sane(read, count);
}

// The half bow's arrow kind (quiver_mesh.txt, QuiverMesh.h): the inventory's equipped-ammo
// setter, followed once at its place or by its signature; its save-slot test must read the
// count path's byte.
const quivermesh::EquipPath& EquipPath() {
    static const quivermesh::EquipPath path = [] {
        quivermesh::EquipPath found;
        uint32_t textBegin = 0, textSize = 0;
        if (!CountReadFound() || !ImageText(&textBegin, &textSize)) {
            Log("quiver: the half bow's arrow kind NOT found (no count path): every arrow is "
                "drawn and the quiver always gives one");
            return found;
        }
        const auto fetch = [&](uint32_t rva, size_t size) -> const uint8_t* {
            if (rva < textBegin || static_cast<uint64_t>(rva) + size >
                                       static_cast<uint64_t>(textBegin) + textSize) {
                return nullptr;
            }
            return reinterpret_cast<const uint8_t*>(g_mainImageBase + rva);
        };
        const char* how = "at its place";
        if (!quivermesh::FollowEquip(quivermesh::kEquipSet, fetch, CountPath(), found)) {
            how = "by its signature";
            sigs::Pattern pattern;
            size_t where[2] = {};
            const size_t n =
                sigs::Parse(quivermesh::kEquipSetPattern, pattern)
                    ? sigs::FindAll(reinterpret_cast<const uint8_t*>(g_mainImageBase + textBegin),
                                    textSize, pattern, where, 2)
                    : 0;
            if (n == 1) {
                quivermesh::FollowEquip(textBegin + static_cast<uint32_t>(where[0]), fetch,
                                        CountPath(), found);
            }
        }
        if (found.found) {
            Log("quiver: the half bow's arrow kind found through the equipped-ammo setter +0x%X "
                "(%s): the inventory +0x%X, bank +0x%X when the byte +0x%X is %u, else +0x%X, "
                "then +0x%X + gear kind %d * 4",
                found.setter, how, found.inventory, found.bankTrue, found.slotByte,
                found.slotValue, found.bankElse, found.table, quivermesh::kHalfBow);
        } else {
            Log("quiver: the half bow's arrow kind NOT found (the equipped-ammo setter has other "
                "bytes): every arrow is drawn and the quiver always gives one");
        }
        return found;
    }();
    return path;
}

// The craft item kind of the arrows the half bow is set to, or -1 if it cannot be read.
int HalfBowArrowKind() {
    const int slot = CountSlot();
    const quivermesh::EquipPath& path = EquipPath();
    if (slot < 0 || !path.found) {
        return -1;
    }
    int32_t value = -1;
    const uint32_t at = quivermesh::EquippedAt(path, static_cast<uint8_t>(slot),
                                               quivermesh::kHalfBow);
    const bool read = at != 0 && ReadBytes(g_mainImageBase + at, &value, 4);
    return quivermesh::ArrowKind(read, value);
}

// How many arrows Jin has of the kind the half bow is set to (the HUD's count), -1 not known.
// `kind`: that kind, -1 not known.
int QuiverArrows(int* kind) {
    const int k = HalfBowArrowKind();
    if (kind) {
        *kind = k;
    }
    return k >= 0 ? JinCraftCount(k) : -1;
}

// Jin's counts of the gadgets the mod draws, logged on the first read, on each load (a new
// Jin) and on each change (a throw, a pickup, a purchase, a load's copy from the save). Pose
// thread. Logs only.
void WatchGadgetCounts() {
    namespace gc = gadgetcounts;
    if (!CountReadFound()) {
        return;
    }
    static gc::CountLog log;
    gc::Snapshot now;
    now.slot = CountSlot();
    for (int i = 0; i < gc::kWatched; ++i) {
        now.count[i] = JinCraftCount(gc::kWatchedKinds[i]);
    }
    const gc::Why why = log.Update(g_heroPawn.load(std::memory_order_acquire), now);
    if (why == gc::Why::None) {
        return;
    }
    const int32_t bank =
        now.slot >= 0 ? gc::BankFor(CountPath(), static_cast<uint8_t>(now.slot)) + 0x28 : 0;
    Log("gadgets: counts (%s): kunai %d, sticky bomb %d, smoke bomb %d (the save-slot byte %d, "
        "the bank +0x%X; -1 is not known, so shown)",
        gc::WhyName(why), now.count[0], now.count[1], now.count[2], now.slot,
        static_cast<unsigned>(bank));
}

bool WriteInt32(uintptr_t address, int32_t value);

// The game's quick-fire tool, the one RB throws (TorsoGadgets.h QuickFireAmmo; RE-NOTES.md
// "The ghost tools"). Jin's tool now is CHero +0x6D4 (CURRENT_QUICK_FIRE_AMMO's getter
// +0xBF6A30). His saved choice is a dword of the inventory: +0x1CF7A54, or +0x1CF9D44 when
// the byte +0x1D865F8 is 1 (PREFERRED_QUICK_FIRE_AMMO's getter +0x8E2C10, with +0x59A960).
// Every frame the hero's update (+0x8FC955, +0x8FD1D0) makes the saved choice his tool when
// he has it, and tells the HUD; the game's own select keys (+0x901686) only write the choice
// (+0x52B7D0) and call the same. So the mod writes the choice and reads the tool back.
constexpr uint32_t kQuickFireGetter = 0x8E2C10;
// The new build's bytes (2026-12-03; the port missed this array: it embeds RIP
// displacements to the two choices below and to a string, and two calls).
constexpr uint8_t kQuickFireGetterBytes[] = {
    0x48, 0x83, 0xEC, 0x28, 0x48, 0x8B, 0x49, 0x38, 0x80, 0xB9, 0x70, 0x40, 0x00, 0x00, 0x00,
    0x75, 0x2B, 0xE8, 0xBA, 0x40, 0xF6, 0xFF, 0x84, 0xC0, 0x74, 0x22, 0x48, 0x8D, 0x0D, 0x9F,
    0xF3, 0x5E, 0x01, 0xE8, 0x2A, 0x7D, 0xCB, 0xFF, 0x8B, 0x0D, 0x18, 0x4E, 0x41, 0x01, 0x84,
    0xC0, 0x0F, 0x45, 0x0D, 0xFF, 0x70, 0x41, 0x01, 0x8B, 0xC1, 0x48, 0x83, 0xC4, 0x28, 0xC3};
constexpr uint32_t kSaveSlotTest = 0x59A960;  // cmp byte [+0x1D865F8], 1; sete al; ret
constexpr uint8_t kSaveSlotTestBytes[] = {0x80, 0x3D, 0x91, 0xBC, 0x7E, 0x01,
                                          0x01, 0x0F, 0x94, 0xC0, 0xC3};
constexpr uint32_t kSaveSlotByte = 0x1D865F8;
constexpr uint32_t kQuickFireChoice[2] = {0x1CF7A54, 0x1CF9D44};
constexpr uint32_t kHeroQuickFire = 0x6D4;

bool QuickFireFound() {
    if (!g_mainImageBase) {
        return false;
    }
    static const bool found = [] {
        const auto* base = reinterpret_cast<const uint8_t*>(g_mainImageBase);
        const bool ok =
            std::memcmp(base + kQuickFireGetter, kQuickFireGetterBytes,
                        sizeof(kQuickFireGetterBytes)) == 0 &&
            std::memcmp(base + kSaveSlotTest, kSaveSlotTestBytes, sizeof(kSaveSlotTestBytes)) == 0;
        Log("gadgets: the game's quick-fire tool %s (Jin +0x%X, his saved choice +0x%X or "
            "+0x%X)",
            ok ? "found: a thrown tool is selected before RB"
               : "NOT found (other bytes): RB throws whatever the game has selected",
            kHeroQuickFire, kQuickFireChoice[0], kQuickFireChoice[1]);
        return ok;
    }();
    return found;
}

// Jin's saved choice's address, or 0.
uintptr_t QuickFireChoiceAt() {
    uint8_t slot = 0;
    if (!g_mainImageBase || !ReadBytes(g_mainImageBase + kSaveSlotByte, &slot, 1)) {
        return 0;
    }
    return g_mainImageBase + kQuickFireChoice[slot == 1 ? 1 : 0];
}

// Every ammo launched (+0xBA9C70, the launch all of them end in: vtable +0x228, rcx the
// ammo). Its velocity (+0x1E0, cm/s, set through vtable +0x178), its target (+0x670) and
// arrival (+0x730, the game clock) are set by then (RE-NOTES.md "Arrows in flight"). +0x370
// is NOT its velocity but the pull on it each frame, its gravity (0, 0, -980): bout 68 turned
// that along the hand, and the sticky bomb floated. A thrown gadget's velocity is turned
// along the hand there; with gadget_probe.txt every one near Jin is logged.
constexpr uint32_t kAmmoLaunch = 0xBA9C70;
constexpr uint8_t kAmmoLaunchBytes[] = {0x4C, 0x8B, 0xDC, 0x49, 0x89, 0x5B,
                                        0x18, 0x49, 0x89, 0x7B, 0x20, 0x55};
// The ammo's velocity setter (vtable +0x178 of all five classes): stores it at +0x1E0 and
// wakes the body (+0x93F840). Called only when the vtable holds this one.
constexpr uint32_t kAmmoSetVelocity = 0x591F50;
constexpr uint32_t kAmmoVelocity = 0x1E0;
constexpr uint32_t kAmmoGravity = 0x370;
constexpr uint32_t kAmmoThrowSpeed = 0x780;  // the speed a bomb's throw is solved with

using AmmoSetVelocityFn = void(__fastcall*)(uintptr_t ammo, const float* velocity);

bool SetAmmoVelocity(uintptr_t ammo, uintptr_t vtable, const float velocity[3]) {
    uintptr_t setter = 0;
    if (!ReadPointer(vtable + 0x178, &setter) || setter != g_mainImageBase + kAmmoSetVelocity) {
        return false;
    }
    alignas(16) float v[4] = {velocity[0], velocity[1], velocity[2], 0.0f};
    __try {
        reinterpret_cast<AmmoSetVelocityFn>(setter)(ammo, v);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    float check[3]{};
    return ReadFloats(ammo + kAmmoVelocity, check, 3) && std::fabs(check[0] - v[0]) < 1.0f &&
           std::fabs(check[1] - v[1]) < 1.0f && std::fabs(check[2] - v[2]) < 1.0f;
}
struct AmmoClass {
    const char* name;
    uint32_t vtable;
};
constexpr AmmoClass kAmmoClasses[] = {
    {"CAmmo", 0x1274618}, {"CBullet", 0x12748C0}, {"CBomb", 0x1274F98},
    {"CGrenade", 0x1275250}, {"CMissile", 0x129E6A8},
};

const char* AmmoClassName(uintptr_t vtable) {
    for (const AmmoClass& c : kAmmoClasses) {
        if (vtable == g_mainImageBase + c.vtable) {
            return c.name;
        }
    }
    return nullptr;
}

// Where a bomb sets off (RE-NOTES.md "Where a bomb sets off", found statically 2026-12-03):
// CBomb's per-frame call (+0xBB0D60) sets it off once the game's clock passes its trigger
// time (+0x7B0, 0x7FFFFFFF none) through vtable +0x210 (+0xBB2550) and the ammo's hit
// (+0xBAD500), which spawns its trigger effect (the smoke bomb's smoke) at GetPosition of the
// bomb (+0x93C070, +0x93BA70). The trigger time comes from its settings, which the game's
// scripts make: on impact (+0x7AC, after +0x79C s, at the touch), when stuck (+0x7AE, after
// +0x7A0), on damage (+0x7AD, after +0x798), a fuse (PRIME: +0x7B0 itself), and for CGrenade
// when it stops (+0xBB4, after +0xBB8 s, once at rest +0xBAC s). +0x7AF sticks it on a touch.
// Read only; any that cannot be read leaves `known` false.
constexpr uint32_t kBombVtable = 0x1274F98;
constexpr uint32_t kGrenadeVtable = 0x1275250;
constexpr uintptr_t kGameClock = 0x149EDF4;  // int, 1/1440 s
constexpr int32_t kNoTrigger = 0x7FFFFFFF;

struct BombTriggers {
    bool known = false;
    bool grenade = false;  // CGrenade: its "stopped" trigger is read too
    uint8_t impact = 0, damage = 0, stuck = 0, sticky = 0, stopped = 0;
    float impactDelay = 0.0f, damageDelay = 0.0f, stuckDelay = 0.0f, stoppedDelay = 0.0f,
          restSeconds = 0.0f;
    int32_t trigger = kNoTrigger;  // +0x7B0, the game's clock
    int32_t clock = 0;
};

bool IsBomb(uintptr_t vtable) {
    return g_mainImageBase && (vtable == g_mainImageBase + kBombVtable ||
                               vtable == g_mainImageBase + kGrenadeVtable);
}

BombTriggers ReadBombTriggers(uintptr_t ammo, uintptr_t vtable) {
    BombTriggers t;
    if (!ammo || !IsBomb(vtable)) {
        return t;
    }
    t.grenade = vtable == g_mainImageBase + kGrenadeVtable;
    bool ok = ReadBytes(ammo + 0x7AC, &t.impact, 1) && ReadBytes(ammo + 0x7AD, &t.damage, 1) &&
              ReadBytes(ammo + 0x7AE, &t.stuck, 1) && ReadBytes(ammo + 0x7AF, &t.sticky, 1) &&
              ReadFloats(ammo + 0x79C, &t.impactDelay, 1) &&
              ReadFloats(ammo + 0x798, &t.damageDelay, 1) &&
              ReadFloats(ammo + 0x7A0, &t.stuckDelay, 1) &&
              ReadBytes(ammo + 0x7B0, &t.trigger, 4) &&
              ReadBytes(g_mainImageBase + kGameClock, &t.clock, 4);
    if (ok && t.grenade) {
        ok = ReadBytes(ammo + 0xBB4, &t.stopped, 1) &&
             ReadFloats(ammo + 0xBB8, &t.stoppedDelay, 1) &&
             ReadFloats(ammo + 0xBAC, &t.restSeconds, 1);
    }
    t.known = ok;
    return t;
}

// "impact (after 0.00 s), stopped (...), ...; a fuse in 1.20 s" for the log.
void DescribeTriggers(const BombTriggers& t, char* out, size_t size) {
    if (!t.known) {
        std::snprintf(out, size, "its triggers not readable");
        return;
    }
    char fuse[64];
    if (t.trigger == kNoTrigger) {
        std::snprintf(fuse, sizeof(fuse), "no fuse");
    } else {
        std::snprintf(fuse, sizeof(fuse), "a fuse in %.2f s", (t.trigger - t.clock) / 1440.0f);
    }
    char stopped[96] = "";
    if (t.grenade) {
        std::snprintf(stopped, sizeof(stopped),
                      ", when stopped %s (+0xBB4, after %.2f s at rest, %.2f s)",
                      t.stopped ? "ON" : "off", t.restSeconds, t.stoppedDelay);
    }
    std::snprintf(out, size,
                  "its triggers: on impact %s (+0x7AC, %.2f s), when stuck %s (+0x7AE, %.2f s), "
                  "on damage %s (+0x7AD, %.2f s)%s, sticks %s (+0x7AF); %s (+0x7B0)",
                  t.impact ? "ON" : "off", t.impactDelay, t.stuck ? "ON" : "off", t.stuckDelay,
                  t.damage ? "ON" : "off", t.damageDelay, stopped, t.sticky ? "yes" : "no", fuse);
}

// Where a bomb is, as GetPosition (+0x93C070) has it: +0x120, or through its parent's joint
// (+0x38, the byte +0xF4, joint +0xF0, the parent's joints at +0x278) when stuck to one.
bool BombPlace(uintptr_t ammo, float out[3]) {
    uintptr_t parent = 0;
    uint8_t attached = 0;
    float local[3]{};
    if (!ReadFloats(ammo + 0x120, local, 3)) {
        return false;
    }
    if (!ReadPointer(ammo + 0x38, &parent) || !parent || !ReadBytes(ammo + 0xF4, &attached, 1) ||
        !attached) {
        std::memcpy(out, local, sizeof(local));
        return true;
    }
    int32_t joint = 0;
    uintptr_t joints = 0;
    float m[16]{};
    if (!ReadBytes(ammo + 0xF0, &joint, 4) || joint < -1 || joint > 4096 ||
        !ReadPointer(parent + 0x278, &joints) || !joints ||
        !ReadFloats(joints + (static_cast<uintptr_t>(joint) + 1) * 0x40, m, 16)) {
        return false;
    }
    for (int i = 0; i < 3; ++i) {
        out[i] = local[0] * m[i] + local[1] * m[4 + i] + local[2] * m[8 + i] + m[12 + i];
    }
    return true;
}

// A thrown gadget's launch, followed for 150 ms, and a bomb until it sets off (in
// MeasureGadgets).
struct GadgetFlight {
    uintptr_t ammo = 0;
    uintptr_t vtable = 0;
    uint64_t tick = 0;
    float start[3] = {};
    float sent[3] = {};
    bool logged = true;
    torsogadgets::Item item = torsogadgets::Item::None;
    bool followed = true;  // a bomb: set off, gone or given up (and said so)
    bool landingKnown = false;
    float landing[3] = {};  // where it first comes down to Jin's feet's height (LandingPoint)
    float jin[3] = {};      // Jin at the launch
    float last[3] = {};     // its last place read
    bool lastKnown = false;
    uint64_t lastTick = 0;
};
std::mutex g_gadgetFlightMutex;
GadgetFlight g_gadgetFlight;
// The RB press (GadgetThrow::tick) whose launch was found last (GadgetLaunchFound).
std::atomic<uint64_t> g_gadgetLaunchFound{0};

// The direct throw (SmokeAtPointGame.h Throw): the let-gos waiting for the game's next frame,
// those it made nothing for (thrown the old way after all), and where each hand held its
// gadget last (MeasureGadgets: the world, as its mesh was drawn), under g_releaseMutex.
std::mutex g_releaseMutex;
constexpr int kMostReleases = 4;
GadgetRelease g_releases[kMostReleases];
int g_releaseCount = 0;
GadgetRelease g_fallbacks[kMostReleases];
int g_fallbackCount = 0;
struct HeldWorld {
    uint64_t tick = 0;
    int item = -1;
    float at[3] = {};  // the held gadget's middle (cm, the world)
};
HeldWorld g_heldWorld[2];

void OnAmmoLaunch(SafetyHookContext& ctx) {
    namespace tg = torsogadgets;
    const uintptr_t ammo = static_cast<uintptr_t>(ctx.rcx);
    // A gadget made at the hand (ThrowReleasedGadgets): its velocity is the hand's already.
    if (ammo && ammo == smokeatpoint::Launching()) {
        return;
    }
    const bool probe = g_gadgetProbe.load(std::memory_order_relaxed);
    const uint64_t now = GetTickCount64();
    // Kage-Kubi's smoke bomb (KageKubiGame.h): its flight turned onto the enemy it cut, so the
    // smoke rises on him (it sets off where the bomb is: RE-NOTES "Where a bomb sets off").
    if (float to[3]; ammo && kagekubi::TakeSmokeLaunch(now, to)) {
        uintptr_t vt = 0;
        float from[3]{}, gravity[3]{};
        bool turned = false;
        if (ReadPointer(ammo, &vt) && AmmoClassName(vt) && ReadFloats(ammo + 0x640, from, 3) &&
            ReadFloats(ammo + kAmmoGravity, gravity, 3)) {
            float v[3];
            const float gz = gravity[2] < -1.0f ? gravity[2] : -980.0f;
            turned = kagekubi::Lob(from, to, gz, kagekubi::kLobSeconds, v) &&
                     SetAmmoVelocity(ammo, vt, v) && WriteInt32(ammo + 0x730, 0);
        }
        kagekubi::NoteSmokeLaunched(now, turned);
        return;
    }
    xr::GadgetThrow thrown = xr::LastGadgetThrow();
    // Within 1.5 s of a throw's RB, and not while the bow is up (its arrows are its own).
    const bool fresh = thrown.tick != 0 && now >= thrown.tick && now - thrown.tick <= 1500 &&
                       thrown.tick != g_gadgetLaunchFound.load(std::memory_order_relaxed) &&
                       !xr::LeftTriggerHeld();
    if (!ammo || (!probe && !fresh)) {
        return;
    }
    const uintptr_t pawn = g_heroPawn.load(std::memory_order_acquire);
    uintptr_t vtable = 0, from = 0, target = 0;
    float start[3]{}, game[3]{}, jin[3]{}, gravity[3]{}, throwSpeed = 0.0f;
    int32_t arrival = 0;
    if (!pawn || !ReadPointer(ammo, &vtable) || !ReadFloats(ammo + 0x640, start, 3) ||
        !ReadFloats(ammo + kAmmoVelocity, game, 3) ||
        !ReadFloats(pawn + kPawnPosition, jin, 3)) {
        return;
    }
    ReadFloats(ammo + kAmmoGravity, gravity, 3);
    ReadFloats(ammo + kAmmoThrowSpeed, &throwSpeed, 1);
    ReadPointer(static_cast<uintptr_t>(ctx.rsp), &from);  // who launched it
    ReadPointer(ammo + 0x670, &target);
    ReadBytes(ammo + 0x730, &arrival, 4);
    const float fromJin = std::hypot(start[0] - jin[0], start[1] - jin[1], start[2] - jin[2]);
    if (!(fromJin <= 400.0f)) {
        return;  // not near Jin: not his
    }
    const char* kind = AmmoClassName(vtable);
    const uint64_t fromOffset =
        from >= g_mainImageBase && from - g_mainImageBase < 0x4000000 ? from - g_mainImageBase : 0;
    const float speed = std::sqrt(game[0] * game[0] + game[1] * game[1] + game[2] * game[2]);
    float gh = 0.0f, gp = 0.0f;
    vrbow::Angles(game, &gh, &gp);
    if (probe) {
        static uint64_t window = 0;
        static int inWindow = 0;
        if (now - window >= 1000) {
            window = now;
            inWindow = 0;
        }
        if (++inWindow <= 8) {
            Log("gadget probe: an ammo launched %.0f cm from Jin: %s (vtable +0x%llX), "
                "launched from +0x%llX; from (%.0f, %.0f, %.0f) at %.0f cm/s (+0x1E0), heading "
                "%.1f pitch %.1f; its gravity (+0x370) (%.0f, %.0f, %.0f), its throw's speed "
                "(+0x780) %.0f; target %llX, arrival %d; %llu ms after the mod's last RB for a "
                "throw",
                fromJin, kind ? kind : "not a known ammo class",
                static_cast<unsigned long long>(vtable - g_mainImageBase),
                static_cast<unsigned long long>(fromOffset), start[0], start[1], start[2], speed,
                gh / vrbow::kDegree, gp / vrbow::kDegree, gravity[0], gravity[1], gravity[2],
                throwSpeed, static_cast<unsigned long long>(target), arrival,
                static_cast<unsigned long long>(thrown.tick ? now - thrown.tick : 0));
        }
    }
    if (!fresh || !kind) {
        return;
    }
    g_gadgetLaunchFound.store(thrown.tick, std::memory_order_release);
    const tg::Config config = xr::GadgetConfig();
    // The hand's line in the world: the room's heading there is the arms' (HandFrame).
    float turn = 0.0f;
    bool turnKnown = false;
    {
        std::lock_guard lock(g_handMutex);
        if (g_handFrame.tick != 0 && now - g_handFrame.tick <= 500) {
            turn = g_handFrame.turn;
            turnKnown = true;
        }
    }
    float hand[3]{}, sent[3]{}, apart = 0.0f;
    tg::Aim aim = tg::Aim::Unusable;
    // At least the game's own speed (its target's, or its throw's), and never the floating
    // 980 cm/s of bout 68.
    const float least = tg::ThrowSpeed(speed, throwSpeed, config.leastSpeed);
    if (turnKnown) {
        tg::RoomToGame(thrown.dir, turn, hand);
        aim = tg::AimThrow(game, hand, config.keepDegrees, least, sent, &apart);
    }
    bool wrote = false;
    if (config.aim && aim != tg::Aim::Unusable) {
        // Through the game's own setter; arrived at once, so it is not steered back to the
        // game's target on the way (as the bow's arrows, OnArrowLaunch). Its gravity is left.
        wrote = SetAmmoVelocity(ammo, vtable, sent) && WriteInt32(ammo + 0x730, 0);
    } else {
        std::memcpy(sent, game, sizeof(sent));
    }
    float hh = 0.0f, hp = 0.0f;
    vrbow::Angles(hand, &hh, &hp);
    Log("gadgets: the %s's launch found (%s %llX, launched from +0x%llX, %llu ms after RB): "
        "the game's line heading %.1f pitch %.1f at %.0f cm/s (target %llX, its throw's "
        "speed %.0f, its gravity %.0f), the hand's heading %.1f pitch %.1f, %.0f deg apart: "
        "%s, at %.0f cm/s%s",
        tg::Noun(thrown.item), kind, static_cast<unsigned long long>(ammo),
        static_cast<unsigned long long>(fromOffset),
        static_cast<unsigned long long>(now - thrown.tick), gh / vrbow::kDegree,
        gp / vrbow::kDegree, speed, static_cast<unsigned long long>(target), throwSpeed,
        gravity[2], hh / vrbow::kDegree, hp / vrbow::kDegree, apart,
        !turnKnown ? "the room's heading not known, left alone"
        : !config.aim && aim != tg::Aim::Unusable ? "left to the game's aim (6th number 0)"
                                                  : tg::AimName(aim),
        tg::Length(sent),
        config.aim && aim != tg::Aim::Unusable && !wrote ? " (NOT WRITTEN)" : "");
    // A bomb's trigger effect (the smoke bomb's smoke) is spawned where the bomb is when it
    // sets off, not at the game's target or at Jin: say where that should be on the line it
    // was sent along, and follow it there (FollowGadgetFlight).
    const bool bomb = IsBomb(vtable);
    float landing[3]{}, landingSeconds = 0.0f;
    const float pull = std::isfinite(gravity[2]) && gravity[2] < -1.0f ? gravity[2] : -980.0f;
    const bool landingKnown =
        bomb && tg::LandingPoint(start, sent, pull, jin[2], 10.0f, landing, &landingSeconds);
    if (bomb) {
        char triggers[400];
        DescribeTriggers(ReadBombTriggers(ammo, vtable), triggers, sizeof(triggers));
        const float away[3] = {landing[0] - jin[0], landing[1] - jin[1], 0.0f};
        if (landingKnown) {
            Log("gadgets: the %s's %s is set to appear where the bomb sets off (the game "
                "spawns it at the bomb then, +0xBAD500), not at Jin: on the line it was sent "
                "along it first comes down to his feet's height %.1f m from him at (%.0f, %.0f, "
                "%.0f), %.2f s after the launch (no drag, no bounce); %s",
                tg::Noun(thrown.item), thrown.item == tg::Item::Smoke ? "smoke" : "blast",
                tg::Length(away) / 100.0f, landing[0], landing[1], landing[2], landingSeconds,
                triggers);
        } else {
            Log("gadgets: the %s's %s is set to appear where the bomb sets off (the game "
                "spawns it at the bomb then, +0xBAD500), not at Jin: where it comes down is "
                "not predicted (it does not come down to his feet's height within 10 s on that "
                "line); %s",
                tg::Noun(thrown.item), thrown.item == tg::Item::Smoke ? "smoke" : "blast",
                triggers);
        }
    }
    std::lock_guard lock(g_gadgetFlightMutex);
    g_gadgetFlight.ammo = ammo;
    g_gadgetFlight.vtable = vtable;
    g_gadgetFlight.tick = now;
    std::memcpy(g_gadgetFlight.start, start, sizeof(start));
    std::memcpy(g_gadgetFlight.sent, sent, sizeof(sent));
    g_gadgetFlight.item = thrown.item;
    g_gadgetFlight.logged = false;
    g_gadgetFlight.followed = !bomb;
    g_gadgetFlight.landingKnown = landingKnown;
    std::memcpy(g_gadgetFlight.landing, landing, sizeof(landing));
    std::memcpy(g_gadgetFlight.jin, jin, sizeof(jin));
    std::memcpy(g_gadgetFlight.last, start, sizeof(start));
    g_gadgetFlight.lastKnown = false;
    g_gadgetFlight.lastTick = now;
}

// A thrown bomb, each pose update until it sets off (or is gone, or 10 s pass): where it is
// then is where its trigger effect (the smoke) appears. Returns true when it is done.
bool FollowBomb(GadgetFlight* flight, uint64_t now) {
    namespace tg = torsogadgets;
    uintptr_t vtable = 0;
    float at[3]{};
    const bool alive = ReadPointer(flight->ammo, &vtable) && vtable == flight->vtable &&
                       BombPlace(flight->ammo, at);
    int32_t trigger = kNoTrigger, clock = 0;
    const bool timed = alive && ReadBytes(flight->ammo + 0x7B0, &trigger, 4) &&
                       ReadBytes(g_mainImageBase + kGameClock, &clock, 4);
    if (alive) {
        std::memcpy(flight->last, at, sizeof(at));
        flight->lastKnown = true;
        flight->lastTick = now;
    }
    const bool setOff = timed && trigger != kNoTrigger && trigger <= clock;
    const bool late = now - flight->tick >= 10000;
    if (alive && !setOff && !late) {
        return false;
    }
    const float* where = flight->last;
    const float fromJin[3] = {where[0] - flight->jin[0], where[1] - flight->jin[1], 0.0f};
    const float fromLanding[3] = {where[0] - flight->landing[0], where[1] - flight->landing[1],
                                  where[2] - flight->landing[2]};
    char landing[96];
    if (flight->landingKnown) {
        std::snprintf(landing, sizeof(landing), "%.1f m from where it was set to come down",
                      tg::Length(fromLanding) / 100.0f);
    } else {
        std::snprintf(landing, sizeof(landing), "its landing was not predicted");
    }
    const char* noun = tg::Noun(flight->item);
    const char* effect = flight->item == tg::Item::Smoke ? "smoke" : "blast";
    if (setOff) {
        // The touch that set it off, when it was one (impact, stuck): the trigger's +0xA0.
        float touch[3]{};
        char touchText[96] = "no touch recorded (a fuse, or not a touch)";
        if (ReadFloats(flight->ammo + 0x7B0 + 0xA0, touch, 3) &&
            (touch[0] != 0.0f || touch[1] != 0.0f || touch[2] != 0.0f)) {
            std::snprintf(touchText, sizeof(touchText),
                          "the touch that set it off at (%.0f, %.0f, %.0f)", touch[0], touch[1],
                          touch[2]);
        }
        char triggers[400];
        DescribeTriggers(ReadBombTriggers(flight->ammo, vtable), triggers, sizeof(triggers));
        Log("gadgets: the %s set off %llu ms after its launch at (%.0f, %.0f, %.0f): its %s "
            "is there, %.1f m from Jin (where he was at the throw) and %s; %s; %s",
            noun, static_cast<unsigned long long>(now - flight->tick), where[0], where[1],
            where[2], effect, tg::Length(fromJin) / 100.0f, landing, touchText, triggers);
    } else if (!alive) {
        Log("gadgets: the %s gone (not readable, or another object) %llu ms after its launch "
            "without being seen to set off; %s at (%.0f, %.0f, %.0f) %llu ms after the launch, "
            "%.1f m from Jin and %s (its %s most likely appeared there)",
            noun, static_cast<unsigned long long>(now - flight->tick),
            flight->lastKnown ? "last seen" : "never read; sent from", where[0], where[1],
            where[2], static_cast<unsigned long long>(flight->lastTick - flight->tick),
            tg::Length(fromJin) / 100.0f, landing, effect);
    } else {
        Log("gadgets: the %s not set off 10 s after its launch (its trigger time +0x7B0 %d, "
            "2147483647 none; the clock %d); now at (%.0f, %.0f, %.0f), %.1f m from Jin and "
            "%s: not followed further",
            noun, trigger, clock, where[0], where[1], where[2], tg::Length(fromJin) / 100.0f,
            landing);
    }
    return true;
}

// Where a thrown gadget went, 150 ms after its launch, and where a bomb set off (pose
// thread).
void FollowGadgetFlight(uint64_t now) {
    GadgetFlight flight;
    bool line150 = false;
    {
        std::lock_guard lock(g_gadgetFlightMutex);
        if (!g_gadgetFlight.ammo || (g_gadgetFlight.logged && g_gadgetFlight.followed)) {
            return;
        }
        if (!g_gadgetFlight.logged && now - g_gadgetFlight.tick >= 150) {
            g_gadgetFlight.logged = true;
            line150 = true;
        }
        flight = g_gadgetFlight;
    }
    if (!flight.followed && FollowBomb(&flight, now)) {
        flight.followed = true;
    }
    {
        // Kept unless a newer throw's launch has replaced it meanwhile.
        std::lock_guard lock(g_gadgetFlightMutex);
        if (g_gadgetFlight.ammo == flight.ammo && g_gadgetFlight.tick == flight.tick) {
            g_gadgetFlight.followed = flight.followed;
            std::memcpy(g_gadgetFlight.last, flight.last, sizeof(flight.last));
            g_gadgetFlight.lastKnown = flight.lastKnown;
            g_gadgetFlight.lastTick = flight.lastTick;
        }
    }
    if (!line150) {
        return;
    }
    uintptr_t vtable = 0;
    float at[3]{}, velocity[3]{};
    if (!ReadPointer(flight.ammo, &vtable) || vtable != flight.vtable ||
        !ReadFloats(flight.ammo + 0x120, at, 3) ||
        !ReadFloats(flight.ammo + kAmmoVelocity, velocity, 3)) {
        Log("gadgets: the %s 150 ms after its launch: gone (or not readable)",
            torsogadgets::Noun(flight.item));
        return;
    }
    const float travel[3] = {at[0] - flight.start[0], at[1] - flight.start[1],
                             at[2] - flight.start[2]};
    float vh = 0.0f, vp = 0.0f;
    vrbow::Angles(velocity, &vh, &vp);
    Log("gadgets: the %s %llu ms after its launch: %.0f cm on, %.0f deg from the line it was "
        "sent along (more than a few: the game steered it), now at %.0f cm/s heading %.1f "
        "pitch %.1f (falling: its gravity works)",
        torsogadgets::Noun(flight.item), static_cast<unsigned long long>(now - flight.tick),
        torsogadgets::Length(travel), torsogadgets::DegreesBetween(travel, flight.sent),
        torsogadgets::Length(velocity), vh / vrbow::kDegree, vp / vrbow::kDegree);
}

// gadget_probe.txt: Jin's quick-fire tool and saved choice, and his ammo counts (craft items
// 6 to 18 in all three banks), logged when they change (pose thread). Logs only.
// docs/GADGET-RENDER-PLAN.md (a): does the game put a gadget's own model on Jin while he
// throws or heals? His carried things (ListThings) are slots by type (the weapon type enum,
// its names' pointers at .data +0x17B7830: 6 Tanto, 7 Katana, 10 Mediumbow, 13 Quiver, 41
// KatanaSaya, 42 TantoSaya, as seen live; and 2 QuickFire on joint 10, 12 Throw, 23 Heal, 25
// GrappleRope on the right hand, ...); most have no model (box 0) until one is put in. With
// gadget_probe.txt, each change of a thing's type, joint, data (+0x28: its model's block) or
// box is logged, at most 600 lines a session. Only read.
void ProbeCarriedProps() {
    struct Seen {
        uintptr_t item = 0;
        int32_t type = -1;
        uint32_t joint = 0;
        uintptr_t data = 0;
        bool boxed = false;
        float box[8] = {};
    };
    static Seen seen[64];
    static int seenCount = 0;
    static int lines = 0;
    if (lines >= 600) {
        return;
    }
    CarriedThing things[64];
    const int n = ListThings(things, 64);
    if (n == 0) {
        return;  // Jin not read (a load): keep the last list
    }
    Seen now[64];
    for (int i = 0; i < n; ++i) {
        Seen& s = now[i];
        s.item = things[i].item;
        s.type = things[i].type;
        s.joint = things[i].joint;
        s.boxed = things[i].boxed;
        std::memcpy(s.box, things[i].box, sizeof(s.box));
        ReadPointer(s.item + 0x28, &s.data);
        const Seen* before = nullptr;
        for (int k = 0; k < seenCount; ++k) {
            if (seen[k].item == s.item) {
                before = &seen[k];
                break;
            }
        }
        const bool changed = !before || before->type != s.type || before->joint != s.joint ||
                             before->data != s.data || before->boxed != s.boxed ||
                             std::memcmp(before->box, s.box, sizeof(s.box)) != 0;
        if (changed && lines < 600) {
            ++lines;
            Log("gadget probe: thing %llX type %d %s: joint %d%s, data %llX, box %s X %.1f..%.1f "
                "Y %.1f..%.1f Z %.1f..%.1f%s",
                static_cast<unsigned long long>(s.item), s.type,
                before ? "changed" : "seen", static_cast<int>(s.joint),
                before && before->joint != s.joint ? " (was another)" : "",
                static_cast<unsigned long long>(s.data), s.boxed ? "LOADED" : "none",
                s.box[0], s.box[4], s.box[1], s.box[5], s.box[2], s.box[6],
                before && before->data != s.data ? " (new data)" : "");
        }
    }
    for (int k = 0; k < seenCount && lines < 600; ++k) {
        bool still = false;
        for (int i = 0; i < n; ++i) {
            still = still || now[i].item == seen[k].item;
        }
        if (!still) {
            ++lines;
            Log("gadget probe: thing %llX type %d gone", static_cast<unsigned long long>(seen[k].item),
                seen[k].type);
        }
    }
    std::memcpy(seen, now, sizeof(Seen) * static_cast<size_t>(n));
    seenCount = n;
}

// One of Jin's craft kind `kind` taken straight from his count (when the game's adjust is not
// found): the HUD's counter may show the old count until its next change.
bool SpendStraight(int kind, int* left) {
    const uintptr_t at = g_mainImageBase ? JinCraftCountAt(kind) : 0;
    int32_t count = -1;
    if (!at || !ReadBytes(at, &count, 4) || count < 1) {
        if (left) *left = count;
        return false;
    }
    const bool ok = WriteInt32(at, count - 1);
    if (left) *left = ok ? count - 1 : count;
    return ok;
}

// The camera update (the game's thread): each gadget let go since the last one, made at the
// hand and launched along it, its count spent; one the game made nothing for goes back to the
// input thread, which throws it the old way.
void ThrowReleasedGadgets(uintptr_t jin) {
    namespace tg = torsogadgets;
    GadgetRelease releases[kMostReleases];
    int count = 0;
    HeldWorld held[2];
    {
        std::lock_guard lock(g_releaseMutex);
        if (g_releaseCount == 0) {
            return;
        }
        count = g_releaseCount;
        std::copy(g_releases, g_releases + count, releases);
        g_releaseCount = 0;
        held[0] = g_heldWorld[0];
        held[1] = g_heldWorld[1];
    }
    HandFrame frame;
    {
        std::lock_guard lock(g_handMutex);
        frame = g_handFrame;
    }
    const tg::Config config = xr::GadgetConfig();
    const uint64_t now = GetTickCount64();
    LARGE_INTEGER qpc{}, frequency{};
    QueryPerformanceCounter(&qpc);
    QueryPerformanceFrequency(&frequency);
    float feet[3] = {};
    const bool jinPlaced = jin && ReadFloats(jin + kPawnPosition, feet, 3);
    for (int r = 0; r < count; ++r) {
        const GadgetRelease& release = releases[r];
        const tg::Item item = static_cast<tg::Item>(release.item);
        const double ms = smokeatpoint::MsBetween(release.qpc, qpc.QuadPart, frequency.QuadPart);
        // Where the hand let go: its gadget as last drawn (one pose update before, at most
        // 150 ms), else the root's frame can not place it: the old throw.
        const int side = release.side == 0 ? 0 : 1;
        const bool placeKnown = held[side].tick != 0 && now - held[side].tick <= 150 &&
                                held[side].item == release.item;
        const bool frameKnown = frame.tick != 0 && now - frame.tick <= 500;
        smokeatpoint::ThrowAsk ask;
        ask.ammo = release.ammo;
        std::memcpy(ask.place, held[side].at, sizeof(ask.place));
        tg::RoomToGame(release.dir, frame.turn, ask.line);
        ask.least = config.leastSpeed;
        ask.groundZ = jinPlaced ? feet[2] : held[side].at[2] - 100.0f;
        ask.thrower = jin;
        smokeatpoint::ThrowMade made;
        if (!placeKnown || !frameKnown || !jin) {
            made.fail = !jin          ? "Jin is not known"
                        : !frameKnown ? "the room's heading is not known"
                                      : "where the hand held it is not known (not drawn lately)";
        } else {
            made = smokeatpoint::Throw(ask);
        }
        if (!made.object) {
            Log("gadget: %s released at grip-up +%.0f ms: NOT made at the hand (%s): thrown the "
                "old way (its tool, then RB)",
                tg::Noun(item), ms, made.fail);
            std::lock_guard lock(g_releaseMutex);
            if (g_fallbackCount < kMostReleases) {
                g_fallbacks[g_fallbackCount++] = release;
            }
            continue;
        }
        // Its count: the game's own adjust (the HUD follows), else written straight.
        const int kind = tg::CraftKind(item);
        const int before = kind >= 0 ? JinCraftCount(kind) : -1;
        const bool adjusted = kind >= 0 && smokeatpoint::Spend(jin, kind);
        int after = kind >= 0 ? JinCraftCount(kind) : -1;
        bool straight = false;
        if (kind >= 0 && !adjusted) {
            straight = SpendStraight(kind, &after);
        }
        float heading = 0.0f, pitch = 0.0f;
        vrbow::Angles(made.velocity, &heading, &pitch);
        char attack[96] = "";
        if (made.attack == 1) {
            std::snprintf(attack, sizeof(attack), ", its hit Jin's KunaiDamage %.0f", made.damage);
        } else if (made.attack == 2) {
            std::snprintf(attack, sizeof(attack), ", its hit its own %.0f", made.damage);
        } else if (made.classId == smokeatpoint::kClassBullet) {
            std::snprintf(attack, sizeof(attack), ", its hit NOT set (no damage on a hit)");
        }
        char fuse[64] = "";
        if (made.fuse >= 0.0f) {
            std::snprintf(fuse, sizeof(fuse), ", a backstop fuse of %.2f s", made.fuse);
        }
        Log("gadget: %s released at grip-up +%.0f ms, velocity (%.0f, %.0f, %.0f) cm/s = %.1f m/s "
            "along the hand (heading %.1f pitch %.1f; the hand %.1f m/s; the game's own %.0f, its "
            "throw's %.0f, at least %.0f cm/s), from (%.0f, %.0f, %.0f): %s %llX, owner %s%s%s; "
            "launched %s%s, started %s; %s %d -> %d (%s)",
            tg::Noun(item), ms, made.velocity[0], made.velocity[1], made.velocity[2],
            made.speed / 100.0f, heading / vrbow::kDegree, pitch / vrbow::kDegree, release.speed,
            made.ownSpeed, made.throwSpeed, config.leastSpeed, ask.place[0], ask.place[1],
            ask.place[2], smokeatpoint::ClassName(made.classId),
            static_cast<unsigned long long>(made.object), made.owner ? "Jin (+0x5A0)" : "NOT Jin",
            attack, fuse, made.launched ? "yes" : "NO",
            made.velocityKept ? "" : " (its velocity given again after the launch)",
            made.started ? "yes" : "not yet", tg::Noun(item), before, after,
            adjusted   ? "the game's adjust: the HUD follows"
            : straight ? "written straight: the HUD may show the old count"
            : kind < 0 ? "not counted"
                       : "NOT spent");
        if (made.fail[0]) {
            Log("gadget: %s: %s", tg::Noun(item), made.fail);
        }
    }
}

void ProbeGadgets() {
    static int lastTool = -3, lastChoice = -3;
    static int lastCounts[3][19];
    static bool countsKnown = false;
    if (!g_gadgetProbe.load(std::memory_order_relaxed)) {
        countsKnown = false;
        lastTool = lastChoice = -3;
        return;
    }
    const uintptr_t pawn = g_heroPawn.load(std::memory_order_acquire);
    int32_t tool = -2, choice = -2;
    if (pawn && QuickFireFound()) {
        ReadBytes(pawn + kHeroQuickFire, &tool, 4);
        const uintptr_t at = QuickFireChoiceAt();
        if (at) {
            ReadBytes(at, &choice, 4);
        }
    }
    if (tool != lastTool || choice != lastChoice) {
        lastTool = tool;
        lastChoice = choice;
        Log("gadget probe: Jin's quick-fire tool is %s (%d), his saved choice %s (%d)",
            torsogadgets::AmmoName(tool), tool, torsogadgets::AmmoName(choice), choice);
    }
    // The three banks in CraftCounts' order: +0xC50, +0x2F40, +0x4AE0 on this build.
    static const char* const kBankNames[3] = {"+0xC50 (neither)", "+0x2F40 (byte 1)",
                                              "+0x4AE0 (byte 2)"};
    int counts[3][19];
    for (int k = 0; k < 19; ++k) {
        int three[3];
        CraftCounts(k, three);
        for (int b = 0; b < 3; ++b) {
            counts[b][k] = three[b];
        }
    }
    if (countsKnown) {
        for (int k = 6; k < 19; ++k) {
            for (int b = 0; b < 3; ++b) {
                if (counts[b][k] != lastCounts[b][k]) {
                    Log("gadget probe: craft item %d (%s) in bank %s: %d -> %d", k,
                        infinitearrows::KindName(k), kBankNames[b], lastCounts[b][k],
                        counts[b][k]);
                }
            }
        }
    }
    // One shot when the probe goes on and on each load (a new Jin): every place a gadget's
    // count could be, so one session settles which is his: all three banks, the horse's share
    // (bank +0x114), the one the game's getter reads (as the HUD does) and his most (the hero
    // +0x40D8: 0 is not his yet, so the game will not select it either).
    static uintptr_t dumpedFor = 1;
    if (!countsKnown || (pawn && pawn != dumpedFor)) {
        dumpedFor = pawn;
        const int slot = CountSlot();
        Log("gadget probe: the counts' path %s; the save-slot byte %d; Jin %llX",
            CountReadFound() ? "found (the game's getter)" : "NOT found", slot,
            static_cast<unsigned long long>(pawn));
        const gadgetcounts::Path& path = CountPath();
        for (int k = 0; k < 19; ++k) {
            int32_t horse = -1, most = -1;
            if (path.found && slot >= 0) {
                ReadBytes(g_mainImageBase + path.inventoryArg +
                              gadgetcounts::BankFor(path, static_cast<uint8_t>(slot)) + 0x114 +
                              k * 4,
                          &horse, 4);
            }
            if (pawn) {
                ReadBytes(pawn + gadgetcounts::kHeroMost + k * 4, &most, 4);
            }
            Log("gadget probe: craft item %2d %-19s banks %d %d %d, his (the getter's) %d, the "
                "horse's %d, his most %d",
                k, infinitearrows::KindName(k), counts[0][k], counts[1][k], counts[2][k],
                JinCraftCount(k), horse, most);
        }
    }
    std::memcpy(lastCounts, counts, sizeof(counts));
    countsKnown = true;
    ProbeCarriedProps();
}

// How far each controller's grip is from each place on Jin's body, in his model space, for
// the gadgets (read by PlayGadgets). `joints` are joints 0 to 10 as posed (model space),
// `torso` the chest's axes, `grips` the controllers' grips and `leftHand` the left hand as
// drawn (X along the fingers), `eye` the view. Also, after a press the gadgets made: what
// it did (Jin's health after a heal; the kunai counts and his things after a throw).
// The marker of the torso gadgets (TorsoGadgets.h MarkerFor), in the world, for the
// camera to place in each image (as the scabbard's highlight).
std::mutex g_gadgetGlowMutex;
glow::Line g_gadgetGlow;
uint64_t g_gadgetGlowTick = 0;
// The torso gadgets' meshes in the world (render/GadgetMeshData.h), under g_gadgetGlowMutex.
gadgetmesh::Placed g_gadgetPlaced[gadgetmesh::kMostShown];
int g_gadgetPlacedCount = 0;
uint64_t g_gadgetPlacedTick = 0;

// The mesh for a torso gadget, or -1 (the ones without a place on him have none).
int MeshShape(torsogadgets::Item item) {
    switch (item) {
        case torsogadgets::Item::Gourd: return gadgetmesh::kGourd;
        case torsogadgets::Item::Kunai: return gadgetmesh::kKunai;
        case torsogadgets::Item::Sticky: return gadgetmesh::kSticky;
        case torsogadgets::Item::Smoke: return gadgetmesh::kSmoke;
        default: return -1;
    }
}

void Cross3(const float a[3], const float b[3], float out[3]) {
    out[0] = a[1] * b[2] - a[2] * b[1];
    out[1] = a[2] * b[0] - a[0] * b[2];
    out[2] = a[0] * b[1] - a[1] * b[0];
}

bool Unit3(float v[3]) {
    const float l = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (!(l > 1.0e-4f) || !std::isfinite(l)) {
        return false;
    }
    v[0] /= l;
    v[1] /= l;
    v[2] /= l;
    return true;
}

// A gadget held in Jin's hand (`hand`: where the arms put his wrist, and his fingers and
// thumb; his model space) the way that hand holds the katana's hilt (game/HiltAnchor.h): the
// gadget's +Z where the hilt goes, and its 0 in the middle of the fingers.
bool HeldPlace(const nativearms::HandTarget& hand, int side, gadgetmesh::Placed* out) {
    const float* kF = side == 1 ? hilt::kFingers : hilt::kLeftFingers;
    const float* kT = side == 1 ? hilt::kThumb : hilt::kLeftThumb;
    const float* kW = side == 1 ? hilt::kWrist : hilt::kLeftWrist;
    // The middle of the fingers along the hilt: right -1.8 to +5.3, left -15.1 to -9.2.
    const float grip = side == 1 ? 1.75f : -12.15f;
    float f[3] = {hand.fingers[0], hand.fingers[1], hand.fingers[2]};
    float t[3] = {hand.thumb[0], hand.thumb[1], hand.thumb[2]};
    float ns[3], nw[3];
    Cross3(kF, kT, ns);
    if (!Unit3(f) || !Unit3(t) || !Unit3(ns)) {
        return false;
    }
    Cross3(f, t, nw);
    if (!Unit3(nw)) {
        return false;
    }
    float axis[3][3];  // the sword's X, Y and Z
    for (int e = 0; e < 3; ++e) {
        for (int k = 0; k < 3; ++k) {
            axis[e][k] = f[k] * kF[e] + t[k] * kT[e] + nw[k] * ns[e];
        }
        if (!Unit3(axis[e])) {
            return false;
        }
    }
    for (int k = 0; k < 3; ++k) {
        const float origin = hand.wrist[k] - (axis[0][k] * kW[0] + axis[1][k] * kW[1] +
                                              axis[2][k] * kW[2]);
        out->origin[k] = origin + axis[2][k] * grip;
        out->x[k] = axis[0][k];
        out->y[k] = axis[1][k];
        out->z[k] = axis[2][k];
        if (!std::isfinite(out->origin[k])) {
            return false;
        }
    }
    return true;
}

// From his model space to the world (`world`: his root, rows forward, left, up, place).
void PlacedToWorld(const float world[16], gadgetmesh::Placed* p) {
    float o[3], x[3], y[3], z[3];
    for (int k = 0; k < 3; ++k) {
        o[k] = world[12 + k] + p->origin[0] * world[k] + p->origin[1] * world[4 + k] +
               p->origin[2] * world[8 + k];
        x[k] = p->x[0] * world[k] + p->x[1] * world[4 + k] + p->x[2] * world[8 + k];
        y[k] = p->y[0] * world[k] + p->y[1] * world[4 + k] + p->y[2] * world[8 + k];
        z[k] = p->z[0] * world[k] + p->z[1] * world[4 + k] + p->z[2] * world[8 + k];
    }
    for (int k = 0; k < 3; ++k) {
        p->origin[k] = o[k];
        p->x[k] = x[k];
        p->y[k] = y[k];
        p->z[k] = z[k];
    }
}


// Shows the place a free hand is near, or the thing a hand holds, as a short upright
// glowing bar (8 cm) drawn over the image. `point` is in Jin's model space, `world` his
// root (rows forward, left, up, position).
void ShowGadgetMarker(bool on, const float point[3], const float world[16], float strength) {
    static glow::Fade fade;
    static uint64_t last = 0;
    static float at[3] = {};
    const uint64_t now = GetTickCount64();
    const float dt = last ? static_cast<float>(now - last) / 1000.0f : 0.0f;
    last = now;
    if (on) {
        std::memcpy(at, point, sizeof(at));
    }
    glow::Line line;
    line.strength = fade.Update(on, dt) * std::fmax(strength, on ? strength : 0.6f);
    if (line.strength > 0.0f) {
        for (int i = 0; i < glow::kPoints; ++i) {
            const float m[3] = {at[0], at[1],
                                at[2] + 4.0f - 8.0f * static_cast<float>(i) /
                                                   static_cast<float>(glow::kPoints - 1)};
            for (int k = 0; k < 3; ++k) {
                line.point[i][k] = world[12 + k] + m[0] * world[k] + m[1] * world[4 + k] +
                                   m[2] * world[8 + k];
            }
        }
    }
    std::lock_guard lock(g_gadgetGlowMutex);
    g_gadgetGlow = line;
    g_gadgetGlowTick = now;
}

// The dropped sword or scabbard on the ground, lit as the scabbard is to sheathe: faint
// within 6 m of a hand, bright within the force pull's reach (2 m), so it can be found and
// pulled. Only the one nearer a hand. `grips` are in his model space, `world` his root.
std::mutex g_droppedGlowMutex;
glow::Line g_droppedGlow;
uint64_t g_droppedGlowTick = 0;

void LightDropped(const float grips[2][3], const bool valid[2], const float world[16]) {
    static glow::Fade fade;
    static uint64_t last = 0;
    static int shown = -1;
    const uint64_t now = GetTickCount64();
    const float dt = last ? static_cast<float>(now - last) / 1000.0f : 0.0f;
    last = now;
    // 0 the sword, 1 its scabbard, 2 the tanto, 3 its sheath (2026-12-06: force-pulled too).
    constexpr int kThings = 4;
    static const char* const kNames[kThings] = {"sword", "scabbard", "tanto", "tanto's sheath"};
    bool fallen[kThings] = {};
    float place[kThings][16]{};
    float zRange[kThings][2] = {{-15.0f, 12.0f}, {0.0f, nativedraw::kClear}, {}, {}};
    {
        std::lock_guard blade(g_bladeMutex);
        fallen[0] = g_fallen && !g_forcePull.active();
        fallen[1] = g_fallenScabbard && !g_scabbardPull.active();
        std::memcpy(place[0], g_fallenPlace, sizeof(place[0]));
        std::memcpy(place[1], g_fallenScabbardPlace, sizeof(place[1]));
        for (int i = 0; i < 2; ++i) {
            fallen[2 + i] = g_tantoLoose[i];
            std::memcpy(place[2 + i], g_tantoLoosePlace[i], sizeof(place[2 + i]));
            zRange[2 + i][0] = g_tantoLooseZ[i][0];
            zRange[2 + i][1] = g_tantoLooseZ[i][1];
        }
    }
    int which = -1;
    float best = -1.0f;
    const bool allowed = g_highlight.load(std::memory_order_relaxed);
    for (int item = 0; item < kThings && allowed; ++item) {
        float at[3]{};
        if (!fallen[item] || !nativedraw::ToLocal(place[item] + 12, world, at)) {
            continue;
        }
        for (int side = 0; side < 2; ++side) {
            if (!valid[side]) {
                continue;
            }
            const float d = torsogadgets::Distance(grips[side], at);
            if (d <= nativedrop::kPullReach && (best < 0.0f || d < best)) {  // bout 74: lit only in pull range
                best = d;
                which = item;
            }
        }
    }
    if (which != shown) {
        if (which >= 0) {
            Log("highlight: the dropped %s lit (%.0f cm from a hand; bright within %.0f, the "
                "force pull's reach)",
                kNames[which], best, nativedrop::kPullReach);
        }
        shown = which;
    }
    static float keep[16] = {};
    static float keepZ[2] = {};
    static float strength = 0.0f;
    if (which >= 0) {
        std::memcpy(keep, place[which], sizeof(keep));
        keepZ[0] = zRange[which][0];
        keepZ[1] = zRange[which][1];
        strength = best <= nativedrop::kPullReach ? 1.0f : 0.35f;
    }
    glow::Line line;
    line.strength = fade.Update(which >= 0, dt) * strength;
    if (line.strength > 0.0f) {
        // Along it, as the scabbard's highlight (its joint's Z, the blade's length).
        for (int i = 0; i < glow::kPoints; ++i) {
            // Bout 73: the sword's glow only around its grip and guard (its joint is at the
            // grip), not down the blade; the scabbard keeps its length.
            const float t = static_cast<float>(i) / static_cast<float>(glow::kPoints - 1);
            // The tanto glows round its handle, its sheath along it.
            const float z = keepZ[0] + (keepZ[1] - keepZ[0]) * t;
            const float at[3] = {0.0f, 0.0f, z};
            nativedraw::ToModel(at, keep, line.point[i]);
        }
    }
    std::lock_guard lock(g_droppedGlowMutex);
    g_droppedGlow = line;
    g_droppedGlowTick = now;
}

void MeasureGadgets(const float* joints, const nativespine::Torso& torso,
                    const float grips[2][3], const bool valid[2], const float leftHand[16],
                    bool leftTracked, const float eye[3],
                    const nativedraw::SwordDraw::Output& draw, const float world[16],
                    const nativearms::HandTarget hands[2], const bool handsTracked[2],
                    const float* elbow, const float* neck) {
    namespace tg = torsogadgets;
    LightDropped(grips, valid, world);
    const tg::Config config = xr::GadgetConfig();
    static std::mutex mutex;
    std::lock_guard lock(mutex);
    static bool placesLogged = false;
    WatchGadgetCounts();
    ProbeGadgets();  // gadget_probe.txt
    FollowGadgetFlight(GetTickCount64());
    if (!config.on) {
        placesLogged = false;
        ShowGadgetMarker(false, eye, world, 0.0f);
        std::lock_guard glow(g_gadgetGlowMutex);
        g_gadgetPlacedCount = 0;
        return;
    }
    const tg::Body body = BodyAnchors(joints, torso, leftHand, leftTracked, elbow);
    // Bout 110 (the owner: "record where I want to grab it"): where each RG press is, around
    // the left forearm, to put the kunai there. Along it from the wrist to the elbow, how far
    // off its line, and how far round it: from its top (his up) and from the back of the hand.
    {
        static bool rgWas = false;
        static int spotLogs = 0;
        const bool rg = xr::GripHeld(1);
        if (rg && !rgWas && spotLogs < 60 && !(valid[1] && body.wristKnown && body.elbowKnown)) {
            ++spotLogs;
            Log("kunai spot: RG pressed, not measured: the right hand %s, the left wrist %s, "
                "the left elbow %s",
                valid[1] ? "known" : "NOT known", body.wristKnown ? "known" : "NOT known",
                body.elbowKnown ? "known" : "NOT known");
        } else if (rg && !rgWas && spotLogs < 60) {
            float f[3], d[3], u[3] = {0.0f, 0.0f, 1.0f}, b[3];
            float length = 0.0f;
            for (int i = 0; i < 3; ++i) {
                f[i] = body.wrist[i] - body.elbow[i];
                d[i] = grips[1][i] - body.wrist[i];
                b[i] = body.wristUp[i];
            }
            length = tg::Length(f);
            if (length > 1.0f) {
                for (float& v : f) {
                    v /= length;
                }
                const auto dot = [](const float* x, const float* y) {
                    return x[0] * y[0] + x[1] * y[1] + x[2] * y[2];
                };
                const float along = -dot(d, f);  // + toward the elbow
                float r[3];
                for (int i = 0; i < 3; ++i) {
                    r[i] = d[i] + f[i] * along;
                }
                // Round the arm from a reference "up": 0 on top, +90 on his left side.
                const auto round = [&](float* up) {
                    const float k = dot(up, f);
                    for (int i = 0; i < 3; ++i) {
                        up[i] -= f[i] * k;
                    }
                    const float n = tg::Length(up);
                    if (!(n > 1.0e-3f)) {
                        return 0.0f;
                    }
                    for (int i = 0; i < 3; ++i) {
                        up[i] /= n;
                    }
                    float left[3];
                    tg::Cross(up, f, left);
                    return std::atan2(dot(r, left), dot(r, up)) * 57.2957795f;
                };
                const float fromTop = round(u);
                const float fromBack = round(b);
                ++spotLogs;
                Log("kunai spot: RG pressed %.1f cm from the wrist toward the elbow (the forearm "
                    "%.1f cm), %.1f cm off its line, %.0f deg round from its top and %.0f from the "
                    "back of the hand (+ toward his left)",
                    along, length, tg::Length(r), fromTop, fromBack);
            }
        }
        rgWas = rg;
        // And for the other gadgets (the owner, after the kunai: "we can do the same thing for
        // the rest"): each grip's press in the chest's and the belt's frames, as kPlaces
        // offsets (forward, left, up cm).
        static bool gripWas[2] = {};
        for (int side = 0; side < 2; ++side) {
            const bool g = xr::GripHeld(side);
            if (g && !gripWas[side] && valid[side] && spotLogs < 120) {
                float in[2][3] = {};
                bool got[2] = {};
                const tg::Anchor anchors[2] = {tg::Anchor::Chest, tg::Anchor::Belt};
                for (int a = 0; a < 2; ++a) {
                    tg::Frame f;
                    if (tg::AnchorFrame(body, anchors[a], &f)) {
                        float d[3];
                        for (int k = 0; k < 3; ++k) {
                            d[k] = grips[side][k] - f.at[k];
                        }
                        in[a][0] = d[0] * f.forward[0] + d[1] * f.forward[1] + d[2] * f.forward[2];
                        in[a][1] = d[0] * f.left[0] + d[1] * f.left[1] + d[2] * f.left[2];
                        in[a][2] = d[0] * f.up[0] + d[1] * f.up[1] + d[2] * f.up[2];
                        got[a] = true;
                    }
                }
                ++spotLogs;
                Log("gadget spot: %s pressed at chest {%.1f, %.1f, %.1f}%s and belt {%.1f, %.1f, "
                    "%.1f}%s (forward, left, up cm)",
                    side == 0 ? "LG" : "RG", in[0][0], in[0][1], in[0][2],
                    got[0] ? "" : " (not known)", in[1][0], in[1][1], in[1][2],
                    got[1] ? "" : " (not known)");
            }
            gripWas[side] = g;
        }
    }
    tg::Reaches reach;
    reach.known = true;
    tg::Unknown(&reach);
    float places[tg::kItems][3]{};
    bool placed[tg::kItems] = {};
    for (int i = 0; i < tg::kItems; ++i) {
        placed[i] = tg::PlacePoint(body, tg::kPlaces[i], places[i]);
    }
    // The owner (2026-12-05): a gadget Jin has none of is not on him, not drawn and not taken,
    // until he gets more. Read every frame: no place, so no reach and no mesh (one in a hand
    // stays there until thrown or put back).
    {
        static tg::CountWatch watch;
        for (int i = 0; i < tg::kItems; ++i) {
            const tg::Item item = tg::kPlaces[i].item;
            const int kind = tg::CraftKind(item);
            if (kind < 0 || !tg::kPlaces[i].built) {
                continue;
            }
            const int raw = JinCraftCount(kind);
            const int count = GadgetCount(i);
            if (!tg::OnHim(count)) {
                placed[i] = false;
            }
            int was = -1;
            switch (watch.Update(item, raw, &was)) {
                case tg::CountChange::None: break;
                case tg::CountChange::First:
                    if (raw < 0) {
                        Log("gadgets: %s count not known, shown", tg::Noun(item));
                    } else {
                        Log("gadgets: %s %d, %s", tg::Noun(item), raw,
                            tg::OnHim(count) ? "shown" : "hidden");
                    }
                    break;
                case tg::CountChange::Hidden:
                    Log("gadgets: %s %d, %s%s", tg::Noun(item), raw,
                        tg::OnHim(count) ? "shown" : "hidden",
                        tg::OnHim(count) ? " (infinite_arrows.txt all: one is given on take)"
                                         : "");
                    break;
                case tg::CountChange::Shown:
                    if (raw < 0) {
                        Log("gadgets: %s count not known (was %d), shown", tg::Noun(item), was);
                    } else {
                        Log("gadgets: %s %d, shown", tg::Noun(item), raw);
                    }
                    break;
                case tg::CountChange::Other:
                    if (raw < 0) {
                        Log("gadgets: %s count not known (was %d), shown", tg::Noun(item), was);
                    } else {
                        Log("gadgets: %s %d (was %d)", tg::Noun(item), raw, was);
                    }
                    break;
            }
        }
    }
    for (int side = 0; side < 2; ++side) {
        // Bout 24: "in the sword's reach" (the hilt, the scabbard) refused every take of the
        // gourd. Only a hand that holds the scabbard or the handle is the sword's now; within
        // a gadget's reach the gadget wins the press (xr::GadgetHasGrip).
        // dual_wield.txt: the katana's hand plays NativeDraw's 1 (the left one with the katana
        // in it), and a blade in the left hand keeps it busy too.
        const bool katanaLeft = g_katanaSide.load(std::memory_order_relaxed) == 0;
        reach.busy[side] = draw.hold[katanaLeft ? 1 - side : side] ||
                           (katanaLeft && side == 0 && draw.state == nativedraw::State::Held) ||
                           (side == 1 && (g_tantoOut.load(std::memory_order_relaxed) ||
                                          g_tantoClaim.load(std::memory_order_relaxed) ||
                                          g_sheathHeldRight.load(std::memory_order_relaxed))) ||
                           (side == 0 && (g_sheathHeld.load(std::memory_order_relaxed) ||
                                          g_tantoOutLeft.load(std::memory_order_relaxed) ||
                                          g_tantoClaimLeft.load(std::memory_order_relaxed)));
        if (!valid[side]) {
            continue;
        }
        for (int i = 0; i < tg::kItems; ++i) {
            // The forearm's darts are for the other hand only.
            if (placed[i] && !(side == 0 && tg::kPlaces[i].anchor == tg::Anchor::Wrist)) {
                reach.distance[side][i] = tg::Distance(grips[side], places[i]);
                // A long one anywhere along it (the kunai pair, as worn).
                tg::Frame frame;
                tg::Pose pose;
                float from[3], to[3];
                if (tg::AnchorFrame(body, tg::kPlaces[i].anchor, &frame) &&
                    tg::WornPose(tg::kPlaces[i].item, frame, places[i], &pose) &&
                    tg::GrabStretch(tg::kPlaces[i].item, pose, from, to)) {
                    reach.distance[side][i] = tg::DistanceToSegment(grips[side], from, to);
                }
            }
        }
    }
    {
        // Bout 71: the hand going for the hilt took the bombs on its way. The sword goes first
        // within its grab reach or when nearer, and a gadget needs a hand that stays.
        static tg::Settle settle[2];
        static bool firstWas[2] = {};
        const uint64_t tick = GetTickCount64();
        for (int side = 0; side < 2; ++side) {
            float nearest = -1.0f;
            int nearestItem = -1;
            for (int i = 0; i < tg::kItems; ++i) {
                const float d = reach.distance[side][i];
                if (tg::kPlaces[i].built && d >= 0.0f && (nearest < 0.0f || d < nearest)) {
                    nearest = d;
                    nearestItem = i;
                }
            }
            const float itemReach =
                nearestItem >= 0 ? tg::ItemReach(config, tg::kPlaces[nearestItem].item)
                                 : config.reach;
            reach.swordFirst[side] =
                tg::SwordFirst(draw.reach[side], nativedraw::kReach[side], nearest, itemReach);
            {
                std::lock_guard palm(g_grabMutex);
                g_gadgetNear[side] = nearest >= 0.0f && nearest <= itemReach ? nearest : -1.0f;
                g_gadgetReach[side] = itemReach;
            }
            // The right hand by the palm's way too (GrabChoice.h, DriveTanto): a gadget that
            // wins there is the gadget's, a blade that wins is the blades'.
            const uint64_t decided = g_rightPickTick.load(std::memory_order_relaxed);
            if (side == 1 && decided != 0 && tick - decided <= 100) {
                const auto pick = static_cast<tanto::Pick>(g_rightPick.load(std::memory_order_relaxed));
                if (pick == tanto::Pick::Gadget) {
                    reach.swordFirst[side] = false;
                } else if (pick == tanto::Pick::Katana || pick == tanto::Pick::Tanto) {
                    reach.swordFirst[side] = true;
                }
            }
            reach.settled[side] = settle[side].Update(
                nearest >= 0.0f && nearest <= itemReach, tick, config.settleMs);
            const bool close = nearest >= 0.0f && nearest <= 2.0f * config.reach;
            if (reach.swordFirst[side] && close && !firstWas[side]) {
                Log("gadgets: %s %.0f cm from the %s, %.0f from the nearest gadget: the sword "
                    "goes first (its reach %.0f)",
                    side == 0 ? "LG" : "RG", draw.reach[side],
                    side == 0 ? "scabbard" : "hilt", nearest, nativedraw::kReach[side]);
            }
            firstWas[side] = reach.swordFirst[side] && close;
        }
    }
    {
        // For the grab system (GrabShadow): where each gadget is taken, a point or (the kunai)
        // a stretch along the forearm, as the reach above measures it.
        GrabPlacesSeen seen;
        for (int i = 0; i < tg::kItems; ++i) {
            seen.gadget[i] = placed[i] && tg::kPlaces[i].built;
            std::memcpy(seen.from[i], places[i], sizeof(seen.from[i]));
            std::memcpy(seen.to[i], places[i], sizeof(seen.to[i]));
            tg::Frame frame;
            tg::Pose pose;
            float from[3], to[3];
            if (seen.gadget[i] && tg::AnchorFrame(body, tg::kPlaces[i].anchor, &frame) &&
                tg::WornPose(tg::kPlaces[i].item, frame, places[i], &pose) &&
                tg::GrabStretch(tg::kPlaces[i].item, pose, from, to)) {
                std::memcpy(seen.from[i], from, sizeof(seen.from[i]));
                std::memcpy(seen.to[i], to, sizeof(seen.to[i]));
            }
        }
        std::lock_guard grabLock(g_grabSysMutex);
        GrabPlacesSeen& g = g_grabPlaces;
        g.gadgetTick = GetTickCount64();
        std::memcpy(g.gadget, seen.gadget, sizeof(g.gadget));
        std::memcpy(g.from, seen.from, sizeof(g.from));
        std::memcpy(g.to, seen.to, sizeof(g.to));
    }
    if (GrabSelects()) {
        // grab_system.txt (phase 3): a hand takes only the gadget the core hovers for it, at
        // once (the core's hover has its own dwell and its fast-hand rule): every other place is
        // out of that hand's reach (so its marker goes too, and the gourd no longer holds off
        // the quiver), and the sword no longer goes first.
        for (int side = 0; side < 2; ++side) {
            const int hover = GrabHover(side);
            bool hovered = false;
            for (int i = 0; i < tg::kItems; ++i) {
                const int id = GrabGadgetId(tg::kPlaces[i].item);
                if (id >= 0 && id == hover) {
                    hovered = true;
                } else {
                    reach.distance[side][i] = -1.0f;
                }
            }
            reach.swordFirst[side] = !hovered;
            reach.settled[side] = reach.settled[side] || hovered;
        }
    }
    xr::SetGadgetReach(reach);
    {
        // Where they are: the place a free hand comes near (30 cm), or what a hand holds.
        const tg::Item held[2] = {xr::GadgetHeld(0), xr::GadgetHeld(1)};
        const tg::Marker marker = tg::MarkerFor(reach, held, config.reach, 30.0f);
        static tg::Item shown = tg::Item::None;
        bool on = false;
        float point[3]{};
        if (marker.item != tg::Item::None) {
            const int index = static_cast<int>(marker.item);
            if (marker.held && valid[marker.side]) {
                std::memcpy(point, grips[marker.side], sizeof(point));
                on = true;
            } else if (!marker.held && placed[index]) {
                std::memcpy(point, places[index], sizeof(point));
                on = true;
            }
        }
        const tg::Item now = on ? marker.item : tg::Item::None;
        if (now != shown) {
            if (now != tg::Item::None) {
                Log("gadgets: marker shown on the %s (%s)", tg::Noun(now),
                    marker.held ? "in the hand" : tg::kPlaces[static_cast<int>(now)].where);
            }
            shown = now;
        }
        float strength = marker.strength;
        // The bow on his back (the left hand) or the quiver (the right), in the same style:
        // measured from the wrist, as the grips take them, faint within 15 cm more than
        // their reach and bright in it. In reach they win over a gadget (the grips' take
        // does: Miss::BowPlace); otherwise only with no gadget near. Bout 71 showed the
        // quiver's marker once: the gourd's and the bombs' won.
        static int bowShown = -1;
        int bowNow = -1;
        {
            BowMarks marks;
            {
                std::lock_guard bowLock(g_bowMarksMutex);
                marks = g_bowMarks;
            }
            float best = -1.0f;
            bool bestIn = false;
            for (int side = 0; side < 2; ++side) {
                if (!marks.known[side] || !valid[side] || draw.hold[side] ||
                    xr::GadgetHeld(side) != tg::Item::None || !(marks.wrist[side] >= 0.0f) ||
                    marks.wrist[side] > marks.radius[side] + 15.0f) {
                    continue;
                }
                if (on && !marks.in[side]) {
                    continue;
                }
                if (best < 0.0f || (marks.in[side] && !bestIn) ||
                    (marks.in[side] == bestIn && marks.wrist[side] < best)) {
                    best = marks.wrist[side];
                    bestIn = marks.in[side];
                    bowNow = side;
                }
            }
            if (bowNow >= 0) {
                on = true;
                std::memcpy(point, marks.point[bowNow], sizeof(point));
                strength = marks.in[bowNow] ? 1.0f : 0.35f;
            }
        }
        if (bowNow != bowShown) {
            if (bowNow >= 0) {
                Log("gadgets: marker shown on %s", bowNow == 0 ? "the bow on his back"
                                                                : "the quiver");
            }
            bowShown = bowNow;
        }
        // Not shown (the owner, 2026-12-03: "those orange colliders on the gadgets don't need
        // to present themselves, the grab is pretty good"); the reach is still measured.
        (void)on;
        (void)strength;
        ShowGadgetMarker(false, point, world, 0.0f);
    }
    {
        // Their meshes: in the hand that holds one, else at its place on him.
        gadgetmesh::Placed shown[gadgetmesh::kMostShown];
        int count = 0;
        static int lastCount = -1, lastHeld[2] = {-1, -1};
        static tg::Pivot pivots[tg::kItems];
        static uint64_t lastMeshTick = 0;
        const uint64_t meshTick = GetTickCount64();
        const float dt = lastMeshTick ? static_cast<float>(meshTick - lastMeshTick) / 1000.0f : 0.0f;
        lastMeshTick = meshTick;
        const tg::Item held[2] = {xr::GadgetHeld(0), xr::GadgetHeld(1)};
        const bool meshes = g_gadgetMeshes.load(std::memory_order_relaxed);
        // Where each held gadget is in the world, as its mesh is drawn (meshes or not): the
        // direct throw makes it there when the hand lets go (ThrowReleasedGadgets).
        for (int side = 0; side < 2; ++side) {
            gadgetmesh::Placed there;
            if (held[side] != tg::Item::None && handsTracked[side] &&
                HeldPlace(hands[side], side, &there)) {
                PlacedToWorld(world, &there);
                std::lock_guard release(g_releaseMutex);
                g_heldWorld[side].tick = meshTick;
                g_heldWorld[side].item = static_cast<int>(held[side]);
                std::memcpy(g_heldWorld[side].at, there.origin, sizeof(there.origin));
            }
        }
        // First his own arms, hands and body, never seen: their depth hides what is behind
        // them (gadgetmesh::kOccluderBall, kOccluderTube; bout 115, "the correct Z-depth").
        if (meshes) {
            PosedArm arms[2];
            {
                std::lock_guard lock(g_leftElbowMutex);
                arms[0] = g_posedArm[0];
                arms[1] = g_posedArm[1];
            }
            const auto tube = [&](const float a[3], const float b[3], float r) {
                gadgetmesh::Placed p;
                p.shape = gadgetmesh::kOccluderTube;
                float z[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
                const float len = tg::Length(z);
                if (!(len > 1.0f) || count >= gadgetmesh::kMostShown) {
                    return;
                }
                float u[3] = {z[0] / len, z[1] / len, z[2] / len};
                float h[3] = {0.0f, 0.0f, 1.0f};
                if (std::fabs(u[2]) > 0.9f) {
                    h[0] = 1.0f;
                    h[2] = 0.0f;
                }
                float x[3], y[3];
                tg::Cross(h, u, x);
                const float xl = tg::Length(x);
                tg::Cross(u, x, y);
                for (int k = 0; k < 3; ++k) {
                    p.origin[k] = a[k];
                    p.z[k] = z[k];
                    p.x[k] = x[k] / xl * r;
                    p.y[k] = y[k] / xl * r;
                }
                PlacedToWorld(world, &p);
                shown[count++] = p;
            };
            const auto ball = [&](const float c[3], float r) {
                if (count >= gadgetmesh::kMostShown) {
                    return;
                }
                gadgetmesh::Placed p;
                p.shape = gadgetmesh::kOccluderBall;
                for (int k = 0; k < 3; ++k) {
                    p.origin[k] = c[k];
                    p.x[k] = p.y[k] = p.z[k] = 0.0f;
                }
                p.x[0] = p.y[1] = p.z[2] = r;
                PlacedToWorld(world, &p);
                shown[count++] = p;
            };
            const uint64_t now = GetTickCount64();
            for (int side = 0; side < 2; ++side) {
                const PosedArm& a = arms[side];
                if (a.tick == 0 || now - a.tick > 200) {
                    continue;
                }
                // As thick as his armoured arm (bout 118: at 3.3 cm the forearm's sleeve and
                // bracer were thicker, and the kunai showed through their edge), a little
                // under the kunai's 6.5 cm, so it lies on it, seen.
                tube(a.shoulder, a.elbow, 6.0f);
                tube(a.elbow, a.wrist, 5.0f);
                ball(a.elbow, 5.5f);
                if (held[side] == tg::Item::None) {  // a held gadget is in that fist
                    float palm[3];
                    for (int k = 0; k < 3; ++k) {
                        palm[k] = a.wrist[k] + 7.0f * a.fingers[k];
                    }
                    ball(palm, 4.0f);
                }
            }
            tube(body.hips, body.chest, 11.0f);
        }
        const int occluders = count;
        // The collar's cap (collar.txt, CollarCap.h): after the occluders, so his arms and
        // hands in front of it hide it. Only while his head is hidden and his body is not.
        int capped = 0;
        {
            collarcap::Settings collar;
            {
                std::lock_guard collarLock(g_collarMutex);
                collar = g_collar;
            }
            const bool want = meshes && collar.on && neck != nullptr &&
                              g_hideHead.load(std::memory_order_relaxed) &&
                              !g_jinHiddenNow.load(std::memory_order_relaxed) &&
                              count < gadgetmesh::kMostShown;
            gadgetmesh::Placed cap;
            cap.shape = gadgetmesh::kCollarCap;
            if (want && collarcap::Place(collar, neck, body.forward, body.left, body.up,
                                         cap.origin, cap.x, cap.y, cap.z)) {
                PlacedToWorld(world, &cap);
                shown[count++] = cap;
                capped = 1;
            }
            static int lastCapped = -1;
            if (capped != lastCapped) {
                Log("collar: the cap over Jin's neck opening %s (radius %.1f cm, half height "
                    "%.1f cm, %.1f cm up, %.1f cm forward of joint 12)%s",
                    capped ? "SHOWN" : "not shown", collar.radius, collar.height, collar.up,
                    collar.forward,
                    capped        ? ""
                    : !collar.on  ? ": collar.txt has it off"
                    : !meshes     ? ": no_gadget_meshes.txt"
                    : !neck       ? ": his neck base was not read"
                    : !g_hideHead.load(std::memory_order_relaxed) ? ": his head is shown"
                                                                    : ": his body is hidden");
                lastCapped = capped;
            }
        }
        for (int i = 0; meshes && i < tg::kItems && count < gadgetmesh::kMostShown; ++i) {
            const int shape = MeshShape(tg::kPlaces[i].item);
            if (shape < 0 || !tg::kPlaces[i].built) {
                continue;
            }
            gadgetmesh::Placed mesh;
            mesh.shape = shape;
            bool ok = false;
            int inHand = -1;
            for (int side = 0; side < 2; ++side) {
                if (held[side] == tg::kPlaces[i].item) {
                    inHand = side;
                }
            }
            // All in his model space, then to the world.
            if (inHand >= 0) {
                ok = handsTracked[inHand] && HeldPlace(hands[inHand], inHand, &mesh);
            } else if (placed[i]) {
                // A child of its anchor, giving a little to a free hand that comes to it.
                if (shape == gadgetmesh::kKunai) {
                    mesh.shape = gadgetmesh::kKunaiWorn;  // the pair in its strap
                }
                tg::Frame frame;
                tg::Pose pose;
                if (tg::AnchorFrame(body, tg::kPlaces[i].anchor, &frame) &&
                    tg::WornPose(tg::kPlaces[i].item, frame, places[i], &pose)) {
                    const bool free[2] = {valid[0] && held[0] == tg::Item::None,
                                          valid[1] && held[1] == tg::Item::None};
                    float axis[3];
                    const float angle = pivots[i].Update(frame, places[i], grips, free, dt, axis);
                    if (tg::kPlaces[i].anchor != tg::Anchor::Wrist) {  // no swing on a forearm
                        tg::PivotPose(frame, tg::kPlaces[i].item, axis, angle, &pose);
                    }
                    // Bout 119 (the owner): "shrink kunai 50% and should look good": the pair
                    // on the forearm at half size (in the hand it stays as it is).
                    const float size = mesh.shape == gadgetmesh::kKunaiWorn ? 0.5f : 1.0f;
                    for (int k = 0; k < 3; ++k) {
                        mesh.origin[k] = pose.at[k];
                        mesh.x[k] = pose.x[k] * size;
                        mesh.y[k] = pose.y[k] * size;
                        mesh.z[k] = pose.z[k] * size;
                    }
                    ok = true;
                }
            }
            if (ok) {
                PlacedToWorld(world, &mesh);
                shown[count++] = mesh;
            }
        }
        // The quiver's arrows (quiver_mesh.txt, QuiverMesh.h): as many as Jin has (at most the
        // file's `arrows`), standing in its mouth at the grab spot; none when he has none.
        if (meshes) {
            QuiverDraw quiverDraw;
            {
                std::lock_guard quiverLock(g_quiverMutex);
                quiverDraw = g_quiverDraw;
            }
            for (int i = 0; quiverDraw.known && i < quiverDraw.arrows &&
                            count < gadgetmesh::kMostShown;
                 ++i) {
                quivermesh::Arrow arrow;
                if (!quivermesh::ArrowAt(i, quiverDraw.arrows, quiverDraw.spot, quiverDraw.axis,
                                         quiverDraw.side, quiverDraw.lift, &arrow)) {
                    break;
                }
                gadgetmesh::Placed mesh;
                mesh.shape = gadgetmesh::kArrowShaft;
                for (int k = 0; k < 3; ++k) {
                    mesh.origin[k] = arrow.at[k];
                    mesh.z[k] = arrow.z[k];
                    mesh.x[k] = arrow.x[k];
                }
                // y = z x x, so x, y, z turn as the shape's own axes.
                mesh.y[0] = arrow.z[1] * arrow.x[2] - arrow.z[2] * arrow.x[1];
                mesh.y[1] = arrow.z[2] * arrow.x[0] - arrow.z[0] * arrow.x[2];
                mesh.y[2] = arrow.z[0] * arrow.x[1] - arrow.z[1] * arrow.x[0];
                PlacedToWorld(world, &mesh);
                shown[count++] = mesh;
            }
        }
        if (count != lastCount ||static_cast<int>(held[0]) != lastHeld[0] ||
            static_cast<int>(held[1]) != lastHeld[1]) {
            Log("gadget meshes: %d shown (and %d of his body's occluders)%s%s%s",
                count - occluders - capped, occluders, meshes ? "" : " (no_gadget_meshes.txt)",
                held[0] != tg::Item::None ? ", one in the left hand" : "",
                held[1] != tg::Item::None ? ", one in the right hand" : "");
            lastCount = count;
            lastHeld[0] = static_cast<int>(held[0]);
            lastHeld[1] = static_cast<int>(held[1]);
        }
        std::lock_guard glow(g_gadgetGlowMutex);
        for (int i = 0; i < count; ++i) {
            g_gadgetPlaced[i] = shown[i];
        }
        g_gadgetPlacedCount = count;
        g_gadgetPlacedTick = GetTickCount64();
    }

    const uint64_t now = GetTickCount64();
    const int gourd = static_cast<int>(tg::Item::Gourd);
    const int kunai = static_cast<int>(tg::Item::Kunai);
    if (!placesLogged) {
        placesLogged = true;
        Log("gadgets: places in Jin's model space: the gourd at (%.0f, %.0f, %.0f) %s, the "
            "kunai at (%.0f, %.0f, %.0f) %s; the chest (joint 10) at (%.0f, %.0f, %.0f), the "
            "hips (joint 3) at (%.0f, %.0f, %.0f), the eye at (%.0f, %.0f, %.0f)",
            places[gourd][0], places[gourd][1], places[gourd][2], tg::kPlaces[gourd].where,
            places[kunai][0], places[kunai][1], places[kunai][2], tg::kPlaces[kunai].where,
            body.chest[0], body.chest[1], body.chest[2], body.hips[0], body.hips[1],
            body.hips[2], eye[0], eye[1], eye[2]);
    }
    // Once a second while a hand is near a place: how near, to place them.
    static uint64_t logged = 0;
    bool close = false;
    for (int side = 0; side < 2; ++side) {
        for (int i = 0; i < tg::kItems; ++i) {
            const float d = reach.distance[side][i];
            close = close || (tg::kPlaces[i].built && d >= 0.0f && d <= 2.0f * config.reach);
        }
    }
    if (close && now - logged >= 1000) {
        logged = now;
        const int sticky = static_cast<int>(tg::Item::Sticky);
        const int smoke = static_cast<int>(tg::Item::Smoke);
        Log("gadgets: reach: LG %.0f cm from the gourd, %.0f from the kunai, %.0f from the "
            "sticky bomb and %.0f from the smoke bomb%s; RG %.0f, %.0f, %.0f and %.0f%s "
            "(within %.0f takes)",
            reach.distance[0][gourd], reach.distance[0][kunai], reach.distance[0][sticky],
            reach.distance[0][smoke], reach.busy[0] ? ", in the sword's reach" : "",
            reach.distance[1][gourd], reach.distance[1][kunai], reach.distance[1][sticky],
            reach.distance[1][smoke], reach.busy[1] ? ", in the sword's reach" : "",
            config.reach);
    }

    // After a press: what came of it.
    static uint64_t seen = 0;
    static tg::Item what = tg::Item::None;
    static float healthBefore = -1.0f;
    static int countsBefore[3] = {-1, -1, -1};
    static bool carriedLogged = true;
    static bool afterLogged = true;
    tg::Item item = tg::Item::None;
    const uint64_t press = xr::GadgetPress(&item);
    if (press != 0 && press != seen) {
        seen = press;
        what = item;
        healthBefore = JinHealth();
        CraftCounts(tg::CraftKind(item), countsBefore);
        carriedLogged = item == tg::Item::Gourd;
        afterLogged = false;
    }
    if (!carriedLogged && now - seen >= 300) {
        carriedLogged = true;
        LogCarried("0.3 s after a gadget's RB");  // does the game put the tool in his hand?
    }
    if (!afterLogged && now - seen >= 1500) {
        afterLogged = true;
        if (what == tg::Item::Gourd) {
            const float health = JinHealth();
            Log("gadgets: Jin's health %.1f at the heal press, %.1f 1.5 s later (%s)",
                healthBefore, health,
                health > healthBefore + 0.01f ? "HEALED" : "no heal seen");
        } else {
            int counts[3];
            CraftCounts(tg::CraftKind(what), counts);
            Log("gadgets: the %s count (craft item %d) in the inventory's three banks (+0xC50, "
                "+0x2F40, +0x4AE0): %d %d %d at the throw, %d %d %d 1.5 s later (one less: "
                "thrown, unless infinite_arrows.txt says all); Jin's health %.1f",
                tg::Noun(what), tg::CraftKind(what), countsBefore[0], countsBefore[1],
                countsBefore[2], counts[0], counts[1], counts[2], JinHealth());
        }
    }
}

// What the bow's skeleton job needs from Jin's pose: where the bow is and where the right
// hand holds the string, in the world. With vr_bow.txt's 7th number 3, `hand` is the nock on
// the arrow's line and `lock` how far the arrow is locked in (NockArrow).
struct BowString {
    uint64_t tick = 0;
    float bow[3] = {};
    float hand[3] = {};
    float lock = 1.0f;  // 0 to 1: the string's middle is on the hand this far
};
std::mutex g_bowStringMutex;
BowString g_bowString;
std::atomic<bool> g_bowWatch{false};  // the bow is out: look for its skeleton job

// After Jin's hands are posed, while the bow is out: until the right grip takes an arrow
// from the quiver, the arrow (joint 637) waits in it; and where the right hand holds the
// string is published for the bow's own skeleton (WatchBowJob).
void HoldBowThings(uintptr_t job, uintptr_t joints, bool bowOut) {
    const vrbow::Config config = xr::BowConfig();
    g_bowWatch.store(bowOut && config.on, std::memory_order_relaxed);
    if (!bowOut || !config.on) {
        return;
    }
    float root[16]{}, nock[3]{};
    uint32_t joint = 0;
    const uintptr_t bow = FindThing(kBowType, &joint);
    float bowAt[3]{};
    if (!ReadFloats(job, root, 16) || !nativesword::Rigid(root) || !bow ||
        !ReadFloats(bow + 0x150 + 0x30, bowAt, 3)) {
        return;
    }
    // The nock: the right index knuckle, as the arrow's line has it (PublishKnuckles). With
    // the 7th number 3, NockArrow gives the nock on the arrow's line once the fingers are
    // posed, so that the bow's job never sees the knuckle in between.
    if (config.line < 3 && ReadFloats(joints + kKnuckles[1] * 0x40 + 0x30, nock, 3)) {
        float world[3];
        nativedraw::ToModel(nock, root, world);
        std::lock_guard lock(g_bowStringMutex);
        g_bowString.tick = GetTickCount64();
        std::memcpy(g_bowString.bow, bowAt, sizeof(bowAt));
        std::memcpy(g_bowString.hand, world, sizeof(world));
        g_bowString.lock = 1.0f;
    }

    // The arrow in the quiver until it is taken.
    const bowgrips::Config grips = xr::BowGripConfig();
    uint64_t tick = 0;
    const vrbow::DrawOutput draw = xr::BowDraw(&tick);
    const uint64_t now = GetTickCount64();
    static bool waiting = false;
    bool wait = false;
    if (config.grips && grips.arrowInQuiver && tick != 0 && now - tick <= 200 && !draw.arrow) {
        uint32_t arrowJoint = 0, swordJoint = 0, quiverJoint = 0;
        const bool arrow = FindThing(kArrowType, &arrowJoint) && arrowJoint == nativesword::kProps[0];
        const bool sword = FindThing(kSwordType, &swordJoint) && swordJoint == nativesword::kProps[0];
        float quiver[3]{}, arrowAt[16]{};
        const uintptr_t quiverItem = FindThing(kQuiverType, &quiverJoint);
        if (arrow && !sword &&
            ReadFloats(joints + nativesword::kProps[0] * 0x40, arrowAt, 16)) {
            if (grips.quiver == bowgrips::Quiver::Hip && ThingInModel(quiverItem, root, quiver)) {
                wait = true;
            } else if (grips.quiver != bowgrips::Quiver::None) {
                // The spot, a child of his chest or belt as posed: where the grips take it
                // (MeasureBowReach), not from his head as before.
                float body[(nativespine::kChest + 1) * 16]{};
                nativespine::Torso torso;
                if (ReadFloats(joints, body, (nativespine::kChest + 1) * 16) &&
                    nativespine::ReadTorso(body, nativespine::kChest + 1, &torso) &&
                    bowgrips::SpotPoint(BodyAnchors(body, torso, nullptr, false),
                                        bowgrips::QuiverSpot(grips.quiver), quiver)) {
                    wait = true;
                }
            }
            if (wait) {
                std::memcpy(arrowAt + 12, quiver, sizeof(quiver));
                WriteJoint(joints, nativesword::kProps[0], arrowAt);
            }
        }
    }
    if (wait != waiting) {
        waiting = wait;
        Log("bow: the arrow (joint 637) %s", wait ? "waits in the quiver until RG takes one"
                                                  : "is in the right hand");
    }
}

// An axis learned in a joint's frame, for the log: "+X" when it is one of the joint's axes,
// the numbers otherwise.
void AxisText(const float axis[3], bool snapped, char* out, size_t size) {
    if (snapped) {
        const int k = std::fabs(axis[0]) > 0.5f ? 0 : std::fabs(axis[1]) > 0.5f ? 1 : 2;
        std::snprintf(out, size, "%c%c", axis[k] > 0.0f ? '+' : '-', "XYZ"[k]);
    } else {
        std::snprintf(out, size, "(%.2f, %.2f, %.2f)", axis[0], axis[1], axis[2]);
    }
}

// vr_bow.txt's 7th number 3 (ArrowNock.h): the nocked arrow, on each pose of Jin (the left
// image) after his hands and fingers are posed. `before` is the game's own pose, `bowOut`
// whether the bow is out (on joint 639).
//  - It learns, from the game's own pose while the game draws, which way the arrow (637)
//    points in its joint and which way the bow's line points in the bow's (639): the arrow
//    lies from the right hand to the bow then (arrownock::AxisFinder).
//  - It publishes the rest (between the left index and middle fingers) and the bow's line,
//    for the aim (AimBow).
//  - While an arrow is nocked, it lays the arrow on its line, eased in at the nock
//    (arrownock::Lock), and publishes where the string's middle goes: the nock on the line, as
//    far as the arrow is locked in (WatchBowJob).
void NockArrow(uintptr_t job, uintptr_t joints, const nativesword::Before& before, bool bowOut) {
    static std::mutex mutex;
    static arrownock::AxisFinder arrowAxis;  // the arrow's length in joint 637, toward the tip
    static arrownock::AxisFinder bowAxis;    // the bow's line in joint 639, toward the target
    static arrownock::Reach reach;           // how far the arrow's front reaches ahead of 637
    static bool learnedLogged = false, reachLogged = false;
    static arrownock::Lock lock;
    static LARGE_INTEGER last{};
    static uint64_t rtSince = 0, logTick = 0;
    static bool wasRT = false, wasNocked = false, wasLocked = false;
    std::lock_guard guard(mutex);
    LARGE_INTEGER time{}, frequency{};
    QueryPerformanceCounter(&time);
    QueryPerformanceFrequency(&frequency);
    const float dt = static_cast<float>(static_cast<double>(time.QuadPart - last.QuadPart) /
                                        static_cast<double>(frequency.QuadPart));
    last = time;
    const vrbow::Config config = xr::BowConfig();
    const uint64_t now = GetTickCount64();
    if (!config.on || config.line < 3 || !bowOut) {
        lock.Update(false, false, dt);
        wasNocked = wasLocked = false;
        return;
    }
    uint64_t tick = 0;
    const vrbow::DrawOutput draw = xr::BowDraw(&tick);
    const bool fresh = tick != 0 && now - tick <= 200;
    const bool rt = fresh && draw.holdRT;
    if (rt != wasRT) {
        wasRT = rt;
        rtSince = now;
    }

    // What the game's own draw shows: the arrow from the right hand to the bow.
    uint32_t arrowJoint = 0;
    const bool arrowOnHand =
        FindThing(kArrowType, &arrowJoint) && arrowJoint == nativesword::kProps[0];
    if (rt && now - rtSince >= arrownock::kLearnAfterMs && arrowOnHand && before.valid) {
        const float* arrow = before.props[0];
        const float* bowAt = before.props[1];
        const float line[3] = {bowAt[12] - arrow[12], bowAt[13] - arrow[13], bowAt[14] - arrow[14]};
        float known[3];
        if (arrownock::Length(line) >= arrownock::kLearnApart) {
            arrowAxis.Add(arrow, line);
            bowAxis.Add(bowAt, line);
            if (arrowAxis.Axis(known, nullptr, nullptr)) {
                reach.Add(arrow, known, bowAt + 12);  // the bow along the game's arrow
            }
        }
        if (!reachLogged && reach.Known()) {
            reachLogged = true;
            Log("bow: learned from the game's own draw (%d images): the arrow's front reaches "
                "at least %.1f cm ahead of its joint; a hand drawn further back slides it "
                "forward, its front kept on the rest",
                reach.samples(), reach.value());
        }
        float a[3], b[3], aOff = 0.0f, bOff = 0.0f;
        bool aSnap = false, bSnap = false;
        if (!learnedLogged && arrowAxis.Axis(a, &aOff, &aSnap) && bowAxis.Axis(b, &bOff, &bSnap)) {
            learnedLogged = true;
            char aText[48], bText[48];
            AxisText(a, aSnap, aText, sizeof(aText));
            AxisText(b, bSnap, bText, sizeof(bText));
            Log("bow: learned from the game's own draw (%d images): the arrow points along its "
                "joint's %s (the game's line %.1f deg off it%s), the bow's line along its joint's "
                "%s (%.1f deg off%s; +X was used until now): the arrow is laid on its line and "
                "pivots at most %.0f deg off the bow's",
                arrowAxis.samples(), aText, aOff / arrownock::kDegree,
                aSnap ? "" : "; no axis within 15 deg, so the average", bText,
                bOff / arrownock::kDegree, bSnap ? "" : "; no axis within 15 deg, so the average",
                xr::BowGripConfig().pivot);
        }
    }

    // The rest, the nock and the bow's line, as posed.
    float root[16]{};
    if (!ReadFloats(job, root, 16) || !nativesword::Rigid(root)) {
        return;
    }
    constexpr uint32_t kLeft = fingers::kHands[0];
    float index[2][3]{}, middle[2][3]{}, rest[3]{}, nock[3]{}, bowJoint[16]{};
    const bool fingersRead =
        ReadFloats(joints + (kLeft + fingers::kChain[0][1]) * 0x40 + 0x30, index[0], 3) &&
        ReadFloats(joints + (kLeft + fingers::kChain[0][2]) * 0x40 + 0x30, index[1], 3) &&
        ReadFloats(joints + (kLeft + fingers::kChain[1][1]) * 0x40 + 0x30, middle[0], 3) &&
        ReadFloats(joints + (kLeft + fingers::kChain[1][2]) * 0x40 + 0x30, middle[1], 3);
    const bool between = fingersRead && arrownock::RestPoint(index, middle, rest);
    if (!between && fingersRead) {
        std::memcpy(rest, index[0], sizeof(rest));  // the left index knuckle, as before
    }
    const bool nockKnown = DrawNock(joints, nock);  // the knuckle, or the hook (ArrowHand.h)
    float bowLocal[3]{}, forward[3]{};
    // The bow's line as learned, or +X until the game's first draw (arrownock::kBowAxis,
    // bout 201: the first nock of a session pivoted freely, not laid).
    const bool bowLearned = arrownock::AxisOr(bowAxis, arrownock::kBowAxis, bowLocal);
    bool forwardKnown = ReadFloats(joints + nativesword::kProps[1] * 0x40, bowJoint, 16) &&
                        nativesword::Rigid(bowJoint);
    if (forwardKnown) {  // the bow's line as the bow is held now
        arrownock::FromJoint(bowJoint, bowLocal, forward);
        forwardKnown = arrownock::Normalize(forward);
    }
    if (forwardKnown && between) {  // the head a little to the right (ArrowNock.h)
        const float up[3] = {0.0f, 0.0f, 1.0f};
        arrownock::ShiftRest(forward, up, rest);
    }
    {
        float world[3]{}, line[3]{};
        nativedraw::ToModel(rest, root, world);
        arrownock::FromJoint(root, forward, line);
        std::lock_guard shared(g_knucklesMutex);
        g_knuckles.arrowTick = now;
        g_knuckles.betweenKnown = fingersRead;
        std::memcpy(g_knuckles.between, world, sizeof(world));
        g_knuckles.bowLineKnown = forwardKnown;
        std::memcpy(g_knuckles.bowLine, line, sizeof(line));
    }

    // The arrow on its line, while it is nocked.
    const bool inHand = fresh && draw.arrow;
    const bool nocked = inHand && (draw.stage == vrbow::Stage::Nocked ||
                                   draw.stage == vrbow::Stage::Drawing ||
                                   draw.stage == vrbow::Stage::Full);
    const float share = lock.Update(nocked, inHand, dt);
    const float limit = xr::BowGripConfig().pivot * arrownock::kDegree;
    arrownock::Line line;
    const bool lined = fingersRead && nockKnown &&
                       arrownock::Pivot(rest, nock, forwardKnown ? forward : nullptr, limit, &line);
    float axis[3]{};
    const bool axisLearned = arrownock::AxisOr(arrowAxis, arrownock::kArrowAxis, axis);
    const float arrowReach = arrownock::ReachOr(reach);
    bool laid = false;
    float held[16]{}, onLine[16]{}, shown[16]{}, slid = 0.0f;
    // The arrow is solved from the posed hands (SolveArrow): its nock at the right hand, its
    // front on the rest, its length on the line between, however much of the arms the game's
    // animation posed (bow_nock.txt's anim, BowAnim.h). It is mixed with where the right hand
    // holds it (the game's own arrow, 637) only by the lock-in's ease at the nock, never by the
    // game's share of the arms (bout 198: laid only by the player's share, 25%, its front left
    // the rest). 637 is the game's own arrow mesh in the right hand: there is no other to hide.
    const float armShare = g_bowAnimShare.load(std::memory_order_relaxed);
    // The arrow in the hand's own pose first (ArrowHand.h): free, its nock kPinchBack behind
    // the pinch of the thumb and the index; hooked, its nock in the hook (the nock above). Its
    // line is the game's grip's until the lock-in lays it. Before the game's first draw has
    // taught the arrow's axis, its joint's +X (what every draw so far has taught).
    const float free = g_arrowFree.load(std::memory_order_relaxed);
    const float hooked = g_arrowHooked.load(std::memory_order_relaxed);
    const bool heldRead = inHand && ReadFloats(joints + nativesword::kProps[0] * 0x40, held, 16);
    bool seated = false;
    float pinchMoved = 0.0f;
    if (heldRead && (free > 0.0f || hooked > 0.0f)) {
        const float* seatAxis = axis;  // learned, or the defaults every draw has shown (+X)
        float move[3]{}, pinch[3]{};
        static float handJoints[(fingers::kHands[1] + 25) * 16];  // under the lock
        constexpr uint32_t kRight = fingers::kHands[1];
        fingers::Finger index{}, thumb{};
        if (free > 0.0f &&
            ReadFloats(joints + kRight * 0x40, handJoints + kRight * 16, 25 * 16) &&
            fingers::Read(handJoints, 1, 0, &index) &&
            fingers::Read(handJoints, 1, fingers::kThumb, &thumb) &&
            arrowhand::PinchPoint(index, thumb, pinch) &&
            arrowhand::Seat(held, seatAxis, 0.0f, pinch, arrowhand::kPinchBack, move)) {
            for (int k = 0; k < 3; ++k) {
                held[12 + k] += move[k] * free;
            }
            pinchMoved = arrownock::Length(move);
            seated = true;
        }
        if (hooked > 0.0f && nockKnown &&
            arrowhand::Seat(held, seatAxis, 0.0f, nock, 0.0f, move)) {
            for (int k = 0; k < 3; ++k) {
                held[12 + k] += move[k] * hooked;
            }
            seated = true;
        }
    }
    if (share > 0.0f && lined && heldRead &&
        arrownock::SolveArrow(held, axis, nock, rest, line, arrowReach, onLine, &slid) &&
        nativedraw::Blend(held, onLine, share, shown)) {
        laid = WriteJoint(joints, nativesword::kProps[0], shown);
    } else if (seated) {
        WriteJoint(joints, nativesword::kProps[0], held);
    }

    // Where the string's middle goes: the nock on the line, as far as the arrow is locked in.
    float stringAt[3]{};
    std::memcpy(stringAt, nock, sizeof(stringAt));
    for (int k = 0; k < 3 && lined; ++k) {
        stringAt[k] += (line.nock[k] - nock[k]) * share;
    }
    uint32_t bowThing = 0;
    const uintptr_t bowItem = FindThing(kBowType, &bowThing);
    float bowAt[3]{}, stringWorld[3]{};
    if (nockKnown && bowItem && ReadFloats(bowItem + 0x150 + 0x30, bowAt, 3)) {
        nativedraw::ToModel(stringAt, root, stringWorld);
        std::lock_guard shared(g_bowStringMutex);
        g_bowString.tick = now;
        std::memcpy(g_bowString.bow, bowAt, sizeof(bowAt));
        std::memcpy(g_bowString.hand, stringWorld, sizeof(stringWorld));
        g_bowString.lock = nocked ? share : 0.0f;
    }

    // What it did: at the nock, once locked in, and twice a second while nocked.
    const float fromHand[3] = {line.nock[0] - nock[0], line.nock[1] - nock[1],
                               line.nock[2] - nock[2]};
    const float hand = arrownock::Length(fromHand);
    float rise = 0.0f, side = 0.0f;
    if (lined && forwardKnown) {
        const float own[3] = {rest[0] - nock[0], rest[1] - nock[1], rest[2] - nock[2]};
        arrownock::OffParts(own, forward, &rise, &side);
    }
    constexpr float r = 1.0f / arrownock::kDegree;
    if (nocked && !wasNocked) {
        Log("bow: the arrow locks in: it rests %s, %.0f cm from the nock; %s",
            between       ? "between the left index and middle fingers"
            : fingersRead ? "on the left index knuckle (the fingers are not a hand's: as before)"
                          : "NOWHERE (the left fingers cannot be read)",
            lined ? line.depth : -1.0f,
            !forwardKnown ? "the bow cannot be read: it pivots freely"
            : bowLearned && axisLearned
                ? "laid on its line in 0.25 s"
                : "laid on its line in 0.25 s (by the lines every game draw has shown, +X; the "
                  "game's first draw confirms them)");
        logTick = now;
    }
    if (nocked && lock.on() && !wasLocked) {
        Log("bow: the arrow is on its line%s: the hand's line %.1f deg off the bow's (%.1f up, "
            "%.1f left), the arrow %.1f deg off it (limit %.0f)%s",
            laid ? "" : " (NOT laid)", line.off * r, rise * r, side * r, line.pivot * r,
            limit * r, forwardKnown ? "" : "; the bow's line not known");
    }
    if (nocked && now - logTick >= 500) {
        logTick = now;
        Log("bow: arrow: drawn %.0f cm along its line, the hand's line %.1f deg off the bow's "
            "(%.1f up, %.1f left), the arrow %.1f%s (limit %.0f), the nock %.1f cm from the hand, "
            "laid %.0f%%%s with the arms %.0f%% the game's; its front on the rest (reaches %.1f "
            "cm%s), slid forward %.1f cm%s; the nock in the hook of the index and middle "
            "fingers %.0f%%",
            line.depth, line.off * r, rise * r, side * r, line.pivot * r,
            line.limited ? " LIMITED" : "", limit * r, hand, share * 100.0f,
            !lined ? " (no line)" : (laid || share <= 0.0f ? "" : " (NOT laid)"),
            armShare * 100.0f, arrowReach, reach.Known() ? "" : ": until the game's draw shows it", slid,
            line.front ? "; the hand is in front of the bow: drawn 0, the nock on the rest" : "",
            hooked * 100.0f);
    }
    // The free arrow, once a second while it is in the hand: how far it was moved into the
    // pinch from the game's grip.
    static uint64_t freeTick = 0;
    if (inHand && !nocked && free > 0.0f && now - freeTick >= 1000) {
        freeTick = now;
        Log("bow: the free arrow is pinched %.0f%% (between the thumb and the side of the index, "
            "its nock %.0f cm behind the pinch; moved %.1f cm from the game's grip; its axis %s)",
            free * 100.0f, arrowhand::kPinchBack, pinchMoved,
            axisLearned ? "learned" : "+X until the game's first draw teaches it");
    }
    wasNocked = nocked;
    wasLocked = nocked && lock.on();
}

// vr_bow.txt's 7th number 3: the bow's own skeleton posed by the hand (arrownock::BowBend), so
// that the game's draw is played as far as the string is pulled, and not by the game's clock.
// The string's middle (and any joint that the game's draw moves almost as far, such as the
// string's other half) goes to the nock, as far as the arrow is locked in; every other joint
// goes from its pose at rest to its pose at the game's full draw as far as the string is
// pulled of the game's full draw. After a shot the string goes back in 40 ms, after a
// let-down in 150 ms. Until the game's first draw has shown its full draw, only the string's
// middle moves, as before but eased in and out. Called by WatchBowJob under its lock: `m` the
// bow's joints as the game posed them, `world` its world matrix, `string` the string's middle.
void BendBow(uintptr_t joints, const float* m, int count, const float world[16],
             const BowString& bow, const vrbow::DrawOutput& draw, bool drawn, bool onString,
             int string, const bowgrips::StringFinder& finder, uint64_t now,
             float* mostPulled) {
    static arrownock::BowBend bend;
    static arrownock::Follow held;  // how much of the last pull is still shown
    static float lastPull[3] = {};  // the last pull, from where the string's middle rests
    static bool shot = false;       // RT was down while the string was held: a shot
    static LARGE_INTEGER last{};
    static uint64_t logTick = 0;
    static bool readyLogged = false;
    LARGE_INTEGER time{}, frequency{};
    QueryPerformanceCounter(&time);
    QueryPerformanceFrequency(&frequency);
    const float dt = static_cast<float>(static_cast<double>(time.QuadPart - last.QuadPart) /
                                        static_cast<double>(frequency.QuadPart));
    last = time;
    bend.Update(m, count, drawn, now);
    if (bend.Ready() && !readyLogged) {
        readyLogged = true;
        char moved[512] = {};
        size_t used = 0;
        for (int j = 0; j < count && used + 24 < sizeof(moved); ++j) {
            used += static_cast<size_t>(std::snprintf(moved + used, sizeof(moved) - used,
                                                      "%s%d %.1f", j ? ", " : "", j,
                                                      bend.Moved(j)));
        }
        Log("bow: the game's full draw learned: it moves the string's middle (joint %d) %.1f "
            "cm; each joint (cm): %s. From now on the bow bends as far as the hand pulls the "
            "string, and the joints that move at least %.0f%% as far go with the nock",
            bend.string(), bend.Full(bend.string()), moved, arrownock::BowBend::kString * 100.0f);
    }
    const bowgrips::Config grips = xr::BowGripConfig();
    if (grips.stringJoint < 0) {
        return;  // bow_grips.txt's 4th number -1: the string, and so the bow, left alone
    }
    // The string's middle: bow_grips.txt's, or the one the game's draw moves the most, which
    // the bend knows during the first draw, before the finder names it at its end.
    if (string < 0) {
        string = bend.string();
    }
    float rest[3]{}, hand[3]{}, pulled[3]{};
    const bool pullable = string >= 0 && string < count && nativesword::Rigid(world) &&
                          (bend.Rest(string, rest) || finder.Rest(string, rest)) &&
                          nativedraw::ToLocal(bow.hand, world, hand);
    const bool live = onString && pullable;
    float pull = 0.0f;
    if (live) {
        pull = bowgrips::PullString(rest, hand, grips.maxDraw, pulled);
        for (int k = 0; k < 3; ++k) {
            lastPull[k] = pulled[k] - rest[k];
        }
        shot = draw.holdRT;
        *mostPulled = std::fmax(*mostPulled, pull);
    }
    const float share =
        held.Update(live ? bow.lock : 0.0f, dt,
                    live ? 0.0f : (shot ? arrownock::kLooseTime : arrownock::kLetDownTime));
    const float shownPull[3] = {lastPull[0] * share, lastPull[1] * share, lastPull[2] * share};
    const float shown = arrownock::Length(shownPull);
    float bent = 0.0f;
    bool wrote = false;
    if (bend.Ready() && string >= 0 && string < count) {
        bent = arrownock::DrawShare(shown, bend.Full(string));
        float out[arrownock::BowBend::kMax * 16];
        bool posed[arrownock::BowBend::kMax] = {};
        if (bend.Pose(bent, string, shownPull, out, posed)) {
            wrote = true;
            for (int j = 0; j < count; ++j) {
                wrote = (!posed[j] || WriteJoint(joints, static_cast<uint32_t>(j), out + j * 16)) &&
                        wrote;
            }
        }
    } else if (pullable && share > 0.0f) {
        const uintptr_t at = joints + static_cast<uintptr_t>(string) * 0x40 + 0x30;
        wrote = WriteFloat(at, rest[0] + shownPull[0]) &&
                WriteFloat(at + 4, rest[1] + shownPull[1]) &&
                WriteFloat(at + 8, rest[2] + shownPull[2]);
    }
    if (live && now - logTick >= 500) {
        logTick = now;
        Log("bow: the string (joint %d%s) on the nock: pulled %.0f cm (at most %.0f) of the "
            "game's full draw's %.0f, the bow %.0f%% bent%s, on the nock %.0f%%%s",
            string, grips.stringJoint > 0 ? ", from bow_grips.txt" : ", found", pull,
            grips.maxDraw, bend.Full(string), bent * 100.0f,
            bend.Ready() ? "" : " (its full draw not known yet: the game's first draw shows it)",
            share * 100.0f, wrote ? "" : " (NOT WRITTEN)");
    }
}

// Every skeleton job but Jin's and the horse's, while the bow is out: the bow's own skeleton
// is the one whose world matrix is on the bow (a few cm). Once seen, its joints are logged;
// the game's own draw finds the string's middle (the joint it moves the most), and while the
// right hand has a nocked arrow that joint follows the hand, at most `maxDraw` from where
// it rests. Jobs run on several threads.
void WatchBowJob(uintptr_t job, uintptr_t joints) {
    if (!g_bowWatch.load(std::memory_order_relaxed)) {
        return;
    }
    uintptr_t countField = 0;
    if (!ReadPointer(job + kJobCount, &countField)) {
        return;
    }
    const uint32_t count = static_cast<uint32_t>(countField);
    if (count < 1 || count > static_cast<uint32_t>(bowgrips::StringFinder::kMax)) {
        return;
    }
    float world[16]{};
    if (!ReadFloats(job, world, 16)) {
        return;
    }
    BowString bow;
    {
        std::lock_guard lock(g_bowStringMutex);
        bow = g_bowString;
    }
    const uint64_t now = GetTickCount64();
    if (bow.tick == 0 || now - bow.tick > 200) {
        return;
    }
    const float apart =
        std::hypot(world[12] - bow.bow[0], world[13] - bow.bow[1], world[14] - bow.bow[2]);
    constexpr float kOnTheBow = 5.0f;  // cm
    static std::mutex mutex;
    static float nearest = 1.0e9f;
    static uint32_t nearestCount = 0;
    static uint64_t nearestLog = 0;
    static int nearestLogs = 0;
    static bool everSeen = false;
    static uint32_t seenCount = 0;
    static bowgrips::StringFinder finder;
    static bool wasDrawn = false;
    static int found = -1;
    static uint64_t pullLog = 0;
    static float mostPulled = 0.0f;
    std::lock_guard lock(mutex);
    // Once seen, only a job with as many joints (an arrow at the bow may be as near).
    if (!(apart <= kOnTheBow) || (everSeen && count != seenCount)) {
        if (apart < nearest) {
            nearest = apart;
            nearestCount = count;
        }
        if (!everSeen && nearestLogs < 10 && now - nearestLog >= 2000) {
            nearestLog = now;
            ++nearestLogs;
            Log("bow: no skeleton job on the bow yet (within %.0f cm); the nearest small one "
                "was %.0f cm away, with %u joints",
                kOnTheBow, nearest, nearestCount);
            nearest = 1.0e9f;
        }
        return;
    }
    float m[bowgrips::StringFinder::kMax * 16];
    if (!ReadFloats(joints, m, count * 16)) {
        return;
    }
    if (!everSeen) {
        everSeen = true;
        seenCount = count;
        Log("bow: its own skeleton job %llX: %u joints, its world matrix %.1f cm from the "
            "bow's object, %s; joints in its model space (cm):",
            static_cast<unsigned long long>(job), count, apart, nativesword::Rigid(world) ? "rigid" : "NOT RIGID (scaled?)");
        for (uint32_t j = 0; j < count; ++j) {
            const float* p = m + j * 16;
            Log("bow:   joint %u at (%.1f, %.1f, %.1f), X (%.2f %.2f %.2f)", j, p[12], p[13],
                p[14], p[0], p[1], p[2]);
        }
    }

    uint64_t tick = 0;
    const vrbow::DrawOutput draw = xr::BowDraw(&tick);
    const bool fresh = tick != 0 && now - tick <= 200;
    const bool drawn = fresh && draw.holdRT;  // the game draws while RT is down
    finder.Update(m, static_cast<int>(count), drawn);
    if (wasDrawn && !drawn) {
        float moved = 0.0f, secondMoved = 0.0f;
        int second = -1;
        const int best = finder.Best(&moved, &second, &secondMoved);
        Log("bow: the game's draw moved joint %d of the bow %.1f cm (the next, joint %d, %.1f "
            "cm)%s; the string was pulled %.1f cm at most",
            best >= 0 ? best : -1, moved, second, secondMoved,
            best >= 0 ? ": the string's middle" : ": nothing moved enough to be the string",
            mostPulled);
        if (best >= 0) {
            found = best;
        }
        mostPulled = 0.0f;
    }
    wasDrawn = drawn;

    const bowgrips::Config grips = xr::BowGripConfig();
    const int string = grips.stringJoint > 0 ? grips.stringJoint
                       : grips.stringJoint == 0 ? found
                                                : -1;
    const bool onString = fresh && draw.arrow &&
                          (draw.stage == vrbow::Stage::Nocked ||
                           draw.stage == vrbow::Stage::Drawing ||
                           draw.stage == vrbow::Stage::Full);
    if (xr::BowConfig().line >= 3) {
        // The owner after bout 107: the game's own draw should have more of the bow ("game
        // controls more"): its draw plays as it is, and the arrow still locks in on its line.
        // bow_bend.txt poses the bow's skeleton by the hand's pull again (BendBow).
        if (g_bowBend.load(std::memory_order_relaxed)) {
            BendBow(joints, m, static_cast<int>(count), world, bow, draw, drawn, onString,
                    string, finder, now, &mostPulled);
        }
        return;
    }
    float rest[3]{}, hand[3]{}, pulled[3]{};
    if (string < 0 || string >= static_cast<int>(count) || !onString ||
        !nativesword::Rigid(world) || !finder.Rest(string, rest) ||
        !nativedraw::ToLocal(bow.hand, world, hand)) {
        return;
    }
    const float pull = bowgrips::PullString(rest, hand, grips.maxDraw, pulled);
    const uintptr_t at = joints + static_cast<uintptr_t>(string) * 0x40 + 0x30;
    const bool wrote = WriteFloat(at, pulled[0]) && WriteFloat(at + 4, pulled[1]) &&
                       WriteFloat(at + 8, pulled[2]);
    mostPulled = std::fmax(mostPulled, pull);
    if (now - pullLog >= 500) {
        pullLog = now;
        Log("bow: the string (joint %d%s) on the right hand: pulled %.0f cm (at most %.0f), "
            "the hand %.0f cm from where it rests%s",
            string, grips.stringJoint > 0 ? ", from bow_grips.txt" : ", found", pull,
            grips.maxDraw, bowgrips::Distance(hand, rest), wrote ? "" : " (NOT WRITTEN)");
    }
}

// vr_bow.txt: the bow's own object. Jin's things list it as type 10, on joint 5 (his back)
// when put away and on joint 639 when out (bout 17). Bout 19 showed why it was not in his
// hand: the object sits exactly on joint 639 (0.0 cm), and 639 was 25 to 68 cm from his
// left hand, because PlaceSword put 639 where the scabbard is, as it does when the game
// moves the scabbard to 639 for a draw. While the bow is out, 639 is the bow, and 637 the
// arrow in the right hand (type 25), so the sword's code leaves both alone (BowOut) and
// HoldProps keeps them in the hands as the game holds them.
uintptr_t FindBow(uint32_t* joint) { return FindThing(kBowType, joint); }

// Is the bow out (on joint 639)? Read from Jin's things on each pose: a stale answer would
// put the bow on his hip, or the scabbard in his hand, for a moment. BowOnHand is the game's
// own state, whatever vr_bow.txt says (the combat arbiter's gate); BowOut what the sword's
// code leaves alone with vr_bow.txt's bow in the hand.
bool BowOnHand() {
    uint32_t joint = 0;
    return FindBow(&joint) && joint == nativesword::kProps[1];
}

bool BowOut(bool onHand) {
    const vrbow::Config config = xr::BowConfig();
    return config.on && config.bowInHand && onHand;
}

// Twice a second while the bow is up: where the bow's object is (+0x150) against joint 639
// and his left hand (513) in his world matrices, and whether it has its own skeleton.
void ProbeBow() {
    constexpr uint32_t kBowJoint = 639, kLeftHand = 513;
    uint32_t joint = 0;
    const uintptr_t bow = FindBow(&joint);
    const uintptr_t pawn = g_heroPawn.load(std::memory_order_acquire);
    uintptr_t palette = 0;
    if (!bow || !pawn || !ReadPointer(pawn + kPawnPalette, &palette) || !palette) {
        Log("bow: object: not found (Jin's things or his world matrices cannot be read)");
        return;
    }
    float object[16]{}, at639[16]{}, hand[16]{};
    const bool haveObject = ReadMatrix(bow + 0x150, object);
    const bool have639 = ReadMatrix(palette + (kBowJoint + 1) * 0x40, at639);
    const bool haveHand = ReadMatrix(palette + (kLeftHand + 1) * 0x40, hand);
    uintptr_t rig = 0, rigPalette = 0;
    float rigRoot[16]{};
    const bool haveRig = ReadPointer(bow + 0x38, &rig) && rig &&
                         ReadPointer(rig + kPawnPalette, &rigPalette) && rigPalette &&
                         ReadMatrix(rigPalette, rigRoot);
    const auto apart = [](const float* a, const float* b) {
        return std::hypot(a[12] - b[12], a[13] - b[13], a[14] - b[14]);
    };
    Log("bow: object %llX on joint %u: at (%.0f, %.0f, %.0f), %.1f cm from joint 639 and %.1f "
        "from the left hand; 639 is %.1f cm from the hand (the game holds it about 9); own "
        "skeleton %s at (%.0f, %.0f, %.0f), %.1f cm from 639%s; %s",
        static_cast<unsigned long long>(bow), joint, object[12], object[13], object[14],
        haveObject && have639 ? apart(object, at639) : -1.0f,
        haveObject && haveHand ? apart(object, hand) : -1.0f,
        have639 && haveHand ? apart(at639, hand) : -1.0f,
        haveRig ? "yes" : "none", rigRoot[12], rigRoot[13], rigRoot[14],
        haveRig && have639 ? apart(rigRoot, at639) : -1.0f,
        haveRig && rig == pawn ? " (it is Jin's own: +0x38 is the owner)" : "",
        xr::BowConfig().bowInHand ? "the sword's code leaves 637 and 639 alone"
                                  : "bow in hand OFF (5th number)");
}

// The bow's line for the arrow's launch (OnArrowTurn, OnArrowLaunch): published by AimBow on
// each drawn image, and kept for vrbow::kLaunchWindowMs after it.
struct BowShot {
    uint64_t tick = 0;       // the last drawn image, ms; 0 for none
    float dir[3] = {};       // the arrow's line (vr_bow.txt's 7th number), smoothed
    float bowHand[3] = {};   // world, cm: the left controller
    float tension = 0.0f;
    uint64_t looseTick = 0;  // when RT was let go
    // Both lines, unsmoothed: from the right controller through the left one, and from the
    // right index knuckle through the left one (Jin's drawn hands).
    float controllers[3] = {};
    bool knuckleValid = false;
    float knuckles[3] = {};
    float rest[3] = {};      // the left index knuckle, world
    bool byKnuckles = false;  // `dir` is the knuckles' line
    bool moveStart = false;   // the arrow is moved to start at `rest` (7th number 2)
};
std::mutex g_bowShotMutex;
BowShot g_bowShot;
std::atomic<uintptr_t> g_turnedArrow{0};  // the last arrow OnArrowTurn turned

// An arrow of Jin's just launched, followed for a moment (FollowArrow): where the game
// really sends it, and to put its start on the arrow's line (7th number 2).
struct ArrowWatch {
    uintptr_t arrow = 0;
    uintptr_t vtable = 0;
    uint64_t tick = 0;      // its launch, ms
    int step = 0;           // 0 waiting for the next image, 1 for 120 ms later, 2 done
    BowShot shot;
    float first[3] = {};    // its place on the next image (after any move)
    uint64_t firstTick = 0;
};
std::mutex g_arrowWatchMutex;
ArrowWatch g_arrowWatch;

// The game's HUD maps (its "UI maps"): an array of 0x58 pointers, one for each map in the
// list that +0x832530 names (from "OverlayTitleE3" at .data +0x17BB800). 16 is "Reticle"
// and 17 "ReticleBow". A map is shown by +0x6F7D80 (and two others), which set its byte
// +0x75E, and hidden by +0x6F9220(map), which clears it and fades it out [static].
constexpr uint32_t kUiMapGetter = 0x99A600;  // cmp edx, 57h; ...; lea rcx, [maps]
constexpr uint8_t kUiMapGetterBytes[] = {0x83, 0xFA, 0x57, 0x77, 0x0F, 0x48,
                                         0x63, 0xC2, 0x48, 0x8D, 0x0D};
constexpr uint32_t kUiMaps = 0x348F7F8;
constexpr uint32_t kUiMapHide = 0x6F9220;
constexpr uint8_t kUiMapHideBytes[] = {0x40, 0x57, 0x48, 0x83, 0xEC, 0x30, 0x80,
                                       0xB9, 0x5E, 0x07, 0x00, 0x00, 0x00};
constexpr uint32_t kUiMapOpen = 0x75E;
constexpr int kUiReticle = 16, kUiReticleBow = 17;
uintptr_t g_uiMaps = 0;
using UiMapHide = void(__fastcall*)(uintptr_t map);
UiMapHide g_uiMapHide = nullptr;

bool HideUiMapSafely(uintptr_t map) {
    __try {
        g_uiMapHide(map);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// vr_bow.txt's 8th number: while the bow is out, the game's aiming reticle in the middle of
// the view is hidden (1 the bow's, 2 also the general one). Its centre is the head's, not
// the arrow's. On the camera's thread, each image: a map the game opened is closed again.
void HideReticle(const vrbow::Config& config, bool bowOut, uint64_t now) {
    static bool wasOpen[2] = {};
    static uint64_t openLogged[2] = {};
    static int hidden[2] = {};
    static uint64_t countTick = 0;
    if (!g_uiMaps || !g_uiMapHide) {
        return;
    }
    const int maps[2] = {kUiReticleBow, kUiReticle};
    const char* const names[2] = {"ReticleBow", "Reticle"};
    for (int i = 0; i < 2; ++i) {
        uintptr_t map = 0;
        uint8_t open = 0;
        if (!ReadPointer(g_uiMaps + maps[i] * sizeof(uintptr_t), &map) || !map ||
            !ReadBytes(map + kUiMapOpen, &open, 1)) {
            continue;
        }
        // Its changes, at most once a second (it may open again each image).
        if ((open != 0) != wasOpen[i] && now - openLogged[i] >= 1000) {
            openLogged[i] = now;
            wasOpen[i] = open != 0;
            Log("bow: the game's %s (HUD map %d) %s%s", names[i], maps[i],
                open ? "OPENED" : "closed", bowOut ? ", with the bow out" : "");
        }
        const bool hide = config.on && bowOut && config.reticle >= i + 1;
        if (hide && open && HideUiMapSafely(map)) {
            if (hidden[i]++ == 0) {
                Log("bow: the game's %s hidden (vr_bow.txt's 8th number %d)", names[i],
                    config.reticle);
            }
        }
    }
    if ((hidden[0] > 0 || hidden[1] > 0) && now - countTick >= 5000) {
        countTick = now;
        Log("bow: reticles hidden %d (bow) and %d (general) times in 5 s; more than a few means "
            "the game opens them again each image", hidden[0], hidden[1]);
        hidden[0] = hidden[1] = 0;
    }
}

// The arrow on the image after its launch, and 120 ms later: where the game put it and
// where it flies, against the knuckles' line and the controllers'. With the 7th number at 2
// it is moved, on that first image, onto the line through the left knuckle.
void FollowArrow(uint64_t now) {
    std::lock_guard lock(g_arrowWatchMutex);
    ArrowWatch& w = g_arrowWatch;
    if (!w.arrow || w.step >= 2 || now <= w.tick) {
        return;
    }
    uintptr_t vtable = 0, parent = 0;
    uint8_t attached = 0;
    float place[3]{}, placed[3]{}, launched[3]{}, velocity[3]{}, matrix[3]{}, pull[3]{};
    if (!ReadPointer(w.arrow, &vtable) || vtable != w.vtable ||
        !ReadFloats(w.arrow + 0x120, place, 3) ||
        !ReadFloats(w.arrow + kAmmoVelocity, velocity, 3)) {
        Log("bow: ARROW %llX is gone after %llu ms", static_cast<unsigned long long>(w.arrow),
            static_cast<unsigned long long>(now - w.tick));
        w.step = 2;
        return;
    }
    ReadFloats(w.arrow + kAmmoGravity, pull, 3);  // its gravity, not its velocity
    ReadPointer(w.arrow + 0x38, &parent);
    ReadBytes(w.arrow + 0xF4, &attached, 1);
    ReadFloats(w.arrow + 0x630, placed, 3);
    ReadFloats(w.arrow + 0x640, launched, 3);
    ReadFloats(w.arrow + 0x150 + 0x30, matrix, 3);
    const BowShot& shot = w.shot;
    const float speed = std::sqrt(velocity[0] * velocity[0] + velocity[1] * velocity[1] +
                                  velocity[2] * velocity[2]);
    float h = 0.0f, p = 0.0f;
    vrbow::Angles(velocity, &h, &p);
    const float toKnuckles = shot.knuckleValid ? vrbow::AngleBetween(velocity, shot.knuckles)
                                               : -1.0f;
    const float toControllers = vrbow::AngleBetween(velocity, shot.controllers);
    float along = 0.0f;
    const float off = shot.knuckleValid ? vrbow::FromLine(place, shot.rest, shot.knuckles, &along)
                                        : -1.0f;
    const bool free = parent == 0 || attached == 0;
    if (w.step == 0) {
        // Onto the line through the left knuckle, where it is along it now.
        bool moved = false;
        float shift[3]{};
        if (shot.moveStart && shot.knuckleValid && free && off >= 0.0f && off < 50.0f) {
            // Onto `dir` through the knuckle: the line the arrow was given (the knuckles'
            // line, smoothed).
            float at[3];
            vrbow::FromLine(place, shot.rest, shot.dir, &along);
            for (int k = 0; k < 3; ++k) {
                at[k] = shot.rest[k] + shot.dir[k] * along;
                shift[k] = at[k] - place[k];
            }
            moved = WriteFloat(w.arrow + 0x120, at[0]) && WriteFloat(w.arrow + 0x124, at[1]) &&
                    WriteFloat(w.arrow + 0x128, at[2]);
            for (int k = 0; k < 3 && moved; ++k) {
                WriteFloat(w.arrow + 0x630 + k * 4, placed[k] + shift[k]);
                WriteFloat(w.arrow + 0x640 + k * 4, launched[k] + shift[k]);
                place[k] = at[k];
            }
        }
        Log("bow: ARROW %llX on the next image (%llu ms): at (%.0f, %.0f, %.0f) (+0x120; its "
            "matrix (%.0f, %.0f, %.0f)), %s; launched from +0x630 (%.0f, %.0f, %.0f) and +0x640 "
            "(%.0f, %.0f, %.0f); flies %.1f/%.1f at %.0f cm/s (+0x1E0), its gravity (+0x370) "
            "%.0f %.0f %.0f: %.1f deg from the knuckles' line and %.1f from the controllers'; "
            "%.1f cm off the knuckles' line, %.0f along it from the left knuckle%s",
            static_cast<unsigned long long>(w.arrow),
            static_cast<unsigned long long>(now - w.tick), place[0], place[1], place[2],
            matrix[0], matrix[1], matrix[2], free ? "free" : "STILL ATTACHED", placed[0],
            placed[1], placed[2], launched[0], launched[1], launched[2], h / vrbow::kDegree,
            p / vrbow::kDegree, speed, pull[0], pull[1], pull[2], toKnuckles / vrbow::kDegree,
            toControllers / vrbow::kDegree, off, along,
            moved ? "; MOVED onto it" : (shot.moveStart ? "; not moved" : ""));
        if (moved) {
            Log("bow: ARROW %llX moved %.1f cm, to start on the line through the left knuckle",
                static_cast<unsigned long long>(w.arrow),
                std::sqrt(shift[0] * shift[0] + shift[1] * shift[1] + shift[2] * shift[2]));
        }
        std::memcpy(w.first, place, sizeof(w.first));
        w.firstTick = now;
        w.step = 1;
        return;
    }
    if (now - w.firstTick < 120) {
        return;
    }
    const float travel[3] = {place[0] - w.first[0], place[1] - w.first[1], place[2] - w.first[2]};
    const float moved = std::sqrt(travel[0] * travel[0] + travel[1] * travel[1] +
                                  travel[2] * travel[2]);
    float th = 0.0f, tp = 0.0f;
    vrbow::Angles(travel, &th, &tp);
    Log("bow: ARROW %llX %llu ms later: flew %.0f cm, %.1f/%.1f: %.1f deg from the knuckles' "
        "line and %.1f from the controllers'; now %.1f cm off the knuckles' line (%.0f along "
        "it)",
        static_cast<unsigned long long>(w.arrow),
        static_cast<unsigned long long>(now - w.firstTick), moved, th / vrbow::kDegree,
        tp / vrbow::kDegree,
        shot.knuckleValid ? vrbow::AngleBetween(travel, shot.knuckles) / vrbow::kDegree : -1.0f,
        vrbow::AngleBetween(travel, shot.controllers) / vrbow::kDegree, off, along);
    w.step = 2;
}

// VR archery (vr_bow.txt, VrBow.h). The arrow is the line from the right hand through the
// left: with the 7th number 3 (the default), from the right index knuckle through the rest
// between the left index and middle fingers, pivoting at most 12 degrees off the bow's line
// (NockArrow, ArrowNock.h). While the bow is drawn:
//  - the line is published for the arrow's launch (modes 1 and 2, OnArrowLaunch): the arrow
//    leaves along it, at the game's speed;
//  - the right stick turns the game camera until its middle is on that line, `aimDistance`
//    ahead of the bow (modes 2 and 3). That turns Jin's upper body, not the arrows.
// The VR view does not follow either. `base` is the game camera, `eye` where the recentred
// head is in the world, `turn` the XR stage's heading in the world. 4 log lines a second
// while nocked or drawn, 1 while only raised.
void AimBow(const float base[16], const float eye[3], const cameramath::Recenter& origin,
            float turn, float gaze, float jinFront, uint64_t now) {
    static std::mutex mutex;
    static vrbow::AimSmooth smooth;
    static vrbow::AimSmooth arrowSmooth;
    static vrbow::Steer steer;
    static vrbow::Stage lastStage = vrbow::Stage::Idle;
    static LARGE_INTEGER last{};
    static uint64_t logTick = 0, raisedTick = 0, probeTick = 0;
    static bool laterLogged = true;
    static float fovRaised = 0.0f;
    std::lock_guard lock(mutex);
    const vrbow::Config config = xr::BowConfig();
    uint64_t tick = 0;
    const vrbow::DrawOutput draw = xr::BowDraw(&tick);
    const vrbow::Stage stage =
        config.on && tick != 0 && now - tick <= 100 ? draw.stage : vrbow::Stage::Idle;
    LARGE_INTEGER time{}, frequency{};
    QueryPerformanceCounter(&time);
    QueryPerformanceFrequency(&frequency);
    const float dt = static_cast<float>(static_cast<double>(time.QuadPart - last.QuadPart) /
                                        static_cast<double>(frequency.QuadPart));
    last = time;
    const float fov = g_nativeFov.load(std::memory_order_relaxed);
    const bool drawn = stage == vrbow::Stage::Drawing || stage == vrbow::Stage::Full;
    const bool wasDrawn = lastStage == vrbow::Stage::Drawing || lastStage == vrbow::Stage::Full;
    FollowArrow(now);
    if (config.on) {
        uint32_t bowJoint = 0;
        const bool bowOut = FindBow(&bowJoint) && bowJoint == nativesword::kProps[1];
        HideReticle(config, stage != vrbow::Stage::Idle || bowOut, now);
    }

    if (stage != vrbow::Stage::Idle && lastStage == vrbow::Stage::Idle) {
        raisedTick = now;
        laterLogged = false;
        fovRaised = fov;
        LogCarried("raised");
    }
    if (!laterLogged && now - raisedTick >= 1500) {
        laterLogged = true;
        if (stage != vrbow::Stage::Idle) {
            Log("bow: the game's FOV %.3f when raised, %.3f now (a change is its aim zoom)",
                fovRaised, fov);
            LogCarried("1.5 s later");
        }
    }
    if (stage == vrbow::Stage::Idle) {
        smooth.Reset();
        arrowSmooth.Reset();
        steer.Reset();
        lastStage = stage;
        return;
    }
    if (now - probeTick >= 500) {
        probeTick = now;
        ProbeBow();
    }

    const float cameraHeading = cameramath::Heading(base, base + 8);
    const float cameraPitch = std::asin(std::fmax(-1.0f, std::fmin(1.0f, base[2])));
    float hands[2][3]{}, q[4];
    bool tracked = true;
    for (int side = 0; side < 2; ++side) {
        const uint64_t handTick = xr::HandPoseTickMs(side);
        float onStage[3];
        if (handTick == 0 || now - handTick > 100 || !xr::HandPose(side, onStage, q)) {
            tracked = false;
            continue;
        }
        vrbow::StageToWorld(onStage, origin.position, turn, eye, hands[side]);
    }
    float dir[3] = {}, want[3] = {};
    const bool line = tracked && vrbow::ArrowLine(hands[0], hands[1], dir) &&
                      vrbow::AimFrom(base + 12, hands[0], dir, config.aimDistance, want);
    // The knuckles' line: from Jin's drawn right index knuckle through his left one. With the
    // 7th number 3 it is the arrow's line, from that knuckle (the nock) through the rest
    // between the left index and middle fingers, turned toward the bow's own line to at most
    // bow_grips.txt's 9th number off it (arrownock::Pivot): the arrow is aimed from its head,
    // so where the draw hand is counts as well as where the bow hand points.
    Knuckles knuckles;
    {
        std::lock_guard shared(g_knucklesMutex);
        knuckles = g_knuckles;
    }
    float knuckleDir[3] = {};
    const bool knucklesFresh = knuckles.tick != 0 && now - knuckles.tick <= 100;
    const bool arrowFresh = config.line >= 3 && knuckles.arrowTick != 0 &&
                            now - knuckles.arrowTick <= 100 && knuckles.betweenKnown;
    arrownock::Line arrow;
    bool knuckleLine = false;
    if (arrowFresh && knucklesFresh) {
        knuckleLine = arrownock::Pivot(knuckles.between, knuckles.nock,
                                       knuckles.bowLineKnown ? knuckles.bowLine : nullptr,
                                       xr::BowGripConfig().pivot * arrownock::kDegree, &arrow);
        std::memcpy(knuckleDir, arrow.dir, sizeof(knuckleDir));
    } else {
        knuckleLine = knucklesFresh && vrbow::ArrowLine(knuckles.rest, knuckles.nock, knuckleDir);
    }
    const float* restPoint = arrowFresh ? knuckles.between : knuckles.rest;
    const bool byKnuckles = config.line >= 1 && knuckleLine;
    float arrowHeading = 0.0f, arrowPitch = 0.0f, wantHeading = 0.0f, wantPitch = 0.0f;
    float knuckleHeading = 0.0f, knucklePitch = 0.0f;
    if (knuckleLine) {
        vrbow::Angles(knuckleDir, &knuckleHeading, &knucklePitch);
    }
    const float apartLines =
        line && knuckleLine ? vrbow::AngleBetween(dir, knuckleDir) / vrbow::kDegree : -1.0f;
    if (line) {
        vrbow::Angles(dir, &arrowHeading, &arrowPitch);
        vrbow::Angles(want, &wantHeading, &wantPitch);
        smooth.Update(wantHeading, wantPitch, dt);
    }
    if (byKnuckles) {
        arrowSmooth.Update(knuckleHeading, knucklePitch, dt);
    } else if (line) {
        arrowSmooth.Update(arrowHeading, arrowPitch, dt);
    }
    const float offHeading = cameramath::WrapRadians(smooth.heading() - cameraHeading);
    const float offPitch = smooth.pitch() - cameraPitch;
    vrbow::Steer::Output stick;
    if (drawn && line && config.steer) {
        stick = steer.Update(config, offHeading, offPitch, cameraHeading, cameraPitch, dt);
        xr::SetBowSteer(stick.x, stick.y);
        for (int axis = 0; axis < 2; ++axis) {
            if (stick.stoppedNow[axis]) {
                Log("bow: the camera turned the wrong way for the %s: it is not steered until "
                    "the next draw%s", axis == 0 ? "heading" : "pitch",
                    axis == 1 ? " (vr_bow.txt's 4th number turns the pitch the other way)" : "");
            }
        }
    }
    if (drawn && (line || byKnuckles) && config.launch) {
        // For the arrow's launch, on the game's thread.
        const float h = arrowSmooth.heading(), p = arrowSmooth.pitch();
        std::lock_guard shared(g_bowShotMutex);
        g_bowShot.tick = now;
        g_bowShot.dir[0] = std::cos(p) * std::cos(h);
        g_bowShot.dir[1] = std::cos(p) * std::sin(h);
        g_bowShot.dir[2] = std::sin(p);
        std::memcpy(g_bowShot.bowHand, hands[0], sizeof(g_bowShot.bowHand));
        std::memcpy(g_bowShot.controllers, dir, sizeof(g_bowShot.controllers));
        g_bowShot.knuckleValid = knuckleLine;
        std::memcpy(g_bowShot.knuckles, knuckleDir, sizeof(g_bowShot.knuckles));
        std::memcpy(g_bowShot.rest, restPoint, sizeof(g_bowShot.rest));
        g_bowShot.byKnuckles = byKnuckles;
        g_bowShot.moveStart = byKnuckles && config.line >= 2;
        g_bowShot.tension = draw.tension;
    }
    if (wasDrawn && !drawn) {
        {
            std::lock_guard shared(g_bowShotMutex);
            g_bowShot.looseTick = now;
        }
        Log("bow: loosed or let down: the controllers' line %.1f/%.1f, the knuckles' line "
            "%.1f/%.1f%s (%.1f deg apart), the launch gets %.1f/%.1f (smoothed, the %s), the "
            "head %.1f; the game camera %.1f deg to the side and %.1f up from the aim%s",
            arrowHeading / vrbow::kDegree, arrowPitch / vrbow::kDegree,
            knuckleHeading / vrbow::kDegree, knucklePitch / vrbow::kDegree,
            knuckleLine ? "" : " (NOT KNOWN)", apartLines,
            arrowSmooth.heading() / vrbow::kDegree, arrowSmooth.pitch() / vrbow::kDegree,
            byKnuckles ? "knuckles'" : "controllers'", gaze / vrbow::kDegree,
            offHeading / vrbow::kDegree, offPitch / vrbow::kDegree,
            config.launch ? "" : " (mode without the launch)");
        if (arrowFresh) {
            Log("bow: at the loose the arrow's line (the knuckles' above) ran from the right "
                "index knuckle through the rest between the left index and middle fingers, %.0f "
                "cm along it; the hand's line was %.1f deg off the bow's and the arrow %.1f%s "
                "(limit %.0f)%s",
                arrow.depth, arrow.off / vrbow::kDegree, arrow.pivot / vrbow::kDegree,
                arrow.limited ? " LIMITED" : "", xr::BowGripConfig().pivot,
                knuckles.bowLineKnown ? "" : "; the bow's line not known yet, so not limited");
        }
        steer.Reset();
    }
    const uint64_t every = stage == vrbow::Stage::Ready ? 1000 : 250;
    if (now - logTick >= every || stage != lastStage) {
        logTick = now;
        constexpr float r = 1.0f / vrbow::kDegree;
        Log("bow: %s draw=%.0fcm tension=%.2f%s controllers=%.1f/%.1f knuckles=%.1f/%.1f%s "
            "(%.1f deg apart) smoothed=%.1f/%.1f%s camera=%.1f/%.1f off=%.1f/%.1f "
            "stick=%.2f,%.2f view=%.1f jin=%.1f fov=%.3f mode=%d line=%d pivot=%.1f/%.1f%s",
            vrbow::StageName(stage), draw.apart * 100.0f, draw.tension,
            tracked ? "" : " UNTRACKED", arrowHeading * r, arrowPitch * r, knuckleHeading * r,
            knucklePitch * r, knuckleLine ? "" : " (not known)", apartLines,
            arrowSmooth.heading() * r, arrowSmooth.pitch() * r,
            drawn && config.launch ? " (for the launch)" : "", cameraHeading * r,
            cameraPitch * r, offHeading * r, offPitch * r, stick.x, stick.y, gaze * r,
            jinFront * r, fov, config.mode, config.line, arrow.off * r, arrow.pivot * r,
            !arrowFresh               ? " (not the arrow's line)"
            : !knuckles.bowLineKnown ? " (no bow's line)"
            : arrow.limited          ? " LIMITED"
                                     : "");
    }
    lastStage = stage;
}

// The arrow's launch (+0x8734E0, `this` the launcher, rdi the new arrow). For the player it
// turns the arrow toward a point on the main view's middle line: from the view's place
// (+0x170, xmm3) along its forward (+0x140, xmm2), 10 cm past the arrow (xmm1). At
// +0x873679 the mod gives it the bow's line from the arrow itself instead, so the arrow
// points along the hands. Only Jin's arrows (rbx is the shooter here), and only within
// kLaunchWindowMs of a drawn image.
bool WriteFloat(uintptr_t address, float value);
constexpr uint32_t kArrowTurn = 0x873679;
constexpr uint8_t kArrowTurnBytes[] = {0x0F, 0x5C, 0xCB, 0x0F, 0x59, 0xCA};
// After the aim gave the arrow its velocity (+0x872B60 into [rsp+0x70]: the velocity at +0,
// a target id at +0x10, a point at +0x20), before the arrow takes it (vtable +0x178).
constexpr uint32_t kArrowLaunch = 0x8737A5;
constexpr uint8_t kArrowLaunchBytes[] = {0x48, 0x8B, 0x07, 0x48, 0x8D, 0x54, 0x24, 0x70};

bool TakeBowShot(BowShot* shot) {
    const vrbow::Config config = xr::BowConfig();
    if (!config.on || !config.launch) {
        return false;
    }
    std::lock_guard lock(g_bowShotMutex);
    if (!vrbow::LaunchFresh(g_bowShot.tick, GetTickCount64())) {
        return false;
    }
    *shot = g_bowShot;
    return true;
}

// Jin, or a launcher whose shooter ([+0x5A8] -> +0x28, as the launch reads it) is Jin.
bool JinsLaunch(uintptr_t who) {
    const uintptr_t pawn = g_heroPawn.load(std::memory_order_acquire);
    uintptr_t holder = 0, shooter = 0;
    return pawn && who &&
           (who == pawn || (ReadPointer(who + 0x5A8, &holder) && holder &&
                            ReadPointer(holder + 0x28, &shooter) && shooter == pawn));
}

void OnArrowTurn(SafetyHookContext& ctx) {
    BowShot shot;
    if (!TakeBowShot(&shot) || !JinsLaunch(static_cast<uintptr_t>(ctx.rbx))) {
        return;
    }
    // From the arrow itself: xmm1 - xmm3 is then nothing, and the point is the arrow + 10 cm
    // along the bow's line.
    ctx.xmm3 = ctx.xmm1;
    for (int i = 0; i < 3; ++i) {
        ctx.xmm2.f32[i] = shot.dir[i];
    }
    ctx.xmm2.f32[3] = 0.0f;
    g_turnedArrow.store(static_cast<uintptr_t>(ctx.rdi), std::memory_order_relaxed);
}

void OnArrowLaunch(SafetyHookContext& ctx) {
    const uintptr_t arrow = static_cast<uintptr_t>(ctx.rdi);
    const uintptr_t out = static_cast<uintptr_t>(ctx.rsp) + 0x70;
    const bool turned = g_turnedArrow.exchange(0, std::memory_order_relaxed) == arrow;
    // Every launch of Jin's, aimed by the mod or not: one while the mod still draws is the
    // game's own shot (its hold limit, bout 193), which ends the mod's draw (BowGrips.h).
    if (arrow && (turned || JinsLaunch(static_cast<uintptr_t>(ctx.rbx)))) {
        xr::NoteBowLaunch();
    }
    BowShot shot;
    if (!arrow || !TakeBowShot(&shot)) {
        return;
    }
    if (!turned && !JinsLaunch(static_cast<uintptr_t>(ctx.rbx))) {
        // While Jin's bow is drawn: someone else's, or Jin's under another name (a probe).
        static uint64_t logged = 0;
        const uint64_t now = GetTickCount64();
        uintptr_t holder = 0, shooter = 0;
        ReadPointer(static_cast<uintptr_t>(ctx.rbx) + 0x5A8, &holder);
        if (holder) {
            ReadPointer(holder + 0x28, &shooter);
        }
        if (now - logged >= 1000) {
            logged = now;
            Log("bow: an arrow %llX was launched while the bow is drawn, not seen as Jin's "
                "(rbx %llX, its shooter %llX, Jin %llX): left alone",
                static_cast<unsigned long long>(arrow),
                static_cast<unsigned long long>(ctx.rbx),
                static_cast<unsigned long long>(shooter),
                static_cast<unsigned long long>(g_heroPawn.load(std::memory_order_relaxed)));
        }
        return;
    }
    float game[4]{}, mine[3]{}, at[3]{}, point[3]{};
    int32_t target = 0, kind = -2;
    ReadFloats(arrow + 0x640, at, 3);  // where it was launched from
    // A little help toward the enemy nearest its line (ArrowAssist.h, no_arrow_assist.txt).
    if (g_arrowAssist.load(std::memory_order_relaxed)) {
        static float places[32][3];
        const float* start = shot.moveStart ? shot.rest : at;
        const int count = debugtools::EnemyPlaces(places, 32);
        const arrowassist::Pick pick = arrowassist::Assist(start, shot.dir, places, count);
        if (pick.index >= 0) {
            Log("bow: arrow helped %.1f deg toward an enemy %.0f m away, %.1f deg off its line "
                "(of %d near)",
                pick.turnDeg, pick.cm / 100.0f, pick.offDeg, count);
        }
    }
    if (!ReadFloats(out, game, 4) || !vrbow::LaunchVelocity(game, shot.dir, mine)) {
        Log("bow: an arrow of Jin's was launched with a velocity that cannot be read or used");
        return;
    }
    const bool wrote = WriteFloat(out, mine[0]) && WriteFloat(out + 4, mine[1]) &&
                       WriteFloat(out + 8, mine[2]);
    ReadBytes(out + 0x10, &target, 4);
    ReadFloats(out + 0x20, point, 3);
    // The game steers an aimed arrow each frame to its target until its arrival (+0x10, the
    // game clock in 1/1440 s, given to the arrow at +0x730 by +0xBAC620), so in bout 20 the
    // arrows launched along the hands curved back to the cursor. Arrived at once, it flies
    // by its velocity (RE-NOTES.md "In flight"); its aim point goes onto the hands' line.
    bool freed = false;
    const float* from = shot.moveStart ? shot.rest : at;  // where the arrow's line starts
    if (wrote) {
        const float reach = std::hypot(point[0] - from[0], point[1] - from[1], point[2] - from[2]);
        float onLine[3];
        for (int k = 0; k < 3; ++k) {
            onLine[k] = from[k] + shot.dir[k] * (std::isfinite(reach) ? reach : 0.0f);
        }
        freed = WriteFloat(out + 0x10, 0.0f) /* the int 0: arrived */ && WriteFloat(out + 0x20, onLine[0]) &&
                WriteFloat(out + 0x24, onLine[1]) && WriteFloat(out + 0x28, onLine[2]);
    }
    if (ctx.r14) {
        ReadBytes(static_cast<uintptr_t>(ctx.r14) + 0x30, &kind, 4);  // the aim's kind
    }
    float h = 0.0f, p = 0.0f, gh = 0.0f, gp = 0.0f, ch = 0.0f, cp = 0.0f, kh = 0.0f, kp = 0.0f;
    vrbow::Angles(shot.dir, &h, &p);
    vrbow::Angles(game, &gh, &gp);
    vrbow::Angles(shot.controllers, &ch, &cp);
    vrbow::Angles(shot.knuckles, &kh, &kp);
    const uint64_t now = GetTickCount64();
    Log("bow: ARROW %llX launched along the %s%s: %.1f/%.1f, the game's aim %.1f/%.1f (%.1f "
        "deg apart), %.0f cm/s, turned %s; from (%.0f, %.0f, %.0f), %.0f cm from the bow hand "
        "and %.1f from the left knuckle; aim kind %d, arrival %d%s, point (%.0f, %.0f, %.0f); "
        "%llu ms after the last drawn image, %lld after RT up, tension %.2f",
        static_cast<unsigned long long>(arrow), shot.byKnuckles ? "knuckles" : "controllers",
        wrote ? "" : " (NOT WRITTEN)", h / vrbow::kDegree, p / vrbow::kDegree,
        gh / vrbow::kDegree, gp / vrbow::kDegree,
        vrbow::AngleBetween(game, mine) / vrbow::kDegree,
        std::sqrt(game[0] * game[0] + game[1] * game[1] + game[2] * game[2]),
        turned ? "yes" : "no", at[0], at[1], at[2],
        std::hypot(at[0] - shot.bowHand[0], at[1] - shot.bowHand[1], at[2] - shot.bowHand[2]),
        shot.knuckleValid ? std::hypot(at[0] - shot.rest[0], at[1] - shot.rest[1],
                                       at[2] - shot.rest[2])
                          : -1.0f,
        kind, target, freed ? " (freed: it is not steered to it)" : " (still steered)", point[0],
        point[1], point[2],
        static_cast<unsigned long long>(now - shot.tick),
        shot.looseTick ? static_cast<long long>(now) - static_cast<long long>(shot.looseTick)
                       : -1LL,
        shot.tension);
    Log("bow: ARROW %llX lines: the controllers' %.1f/%.1f, the knuckles' %.1f/%.1f%s, %.1f deg "
        "apart; its start %.1f cm off the knuckles' line",
        static_cast<unsigned long long>(arrow), ch / vrbow::kDegree, cp / vrbow::kDegree,
        kh / vrbow::kDegree, kp / vrbow::kDegree, shot.knuckleValid ? "" : " (NOT KNOWN)",
        shot.knuckleValid ? vrbow::AngleBetween(shot.controllers, shot.knuckles) / vrbow::kDegree
                          : -1.0f,
        shot.knuckleValid ? vrbow::FromLine(at, shot.rest, shot.knuckles, nullptr) : -1.0f);
    std::lock_guard watch(g_arrowWatchMutex);
    g_arrowWatch = ArrowWatch();
    g_arrowWatch.arrow = arrow;
    ReadPointer(arrow, &g_arrowWatch.vtable);
    g_arrowWatch.tick = now;
    g_arrowWatch.shot = shot;
}

// infinite_arrows.txt (InfiniteArrows.h): the inventory's two count setters, +0x52C970
// (Jin's) and +0x52CB00 (the horse's, on Iki), right after the old count is read. A lower
// count for a covered kind becomes the old one again, so the setter writes nothing.
std::atomic<uint64_t> g_keptLogged{0};
std::atomic<uint32_t> g_keptSince{0};  // kept since the last log line

void KeepArrows(SafetyHookContext& ctx, bool spilled) {
    const auto mode =
        static_cast<infinitearrows::Mode>(g_infiniteArrows.load(std::memory_order_relaxed));
    if (mode == infinitearrows::Mode::Off) {
        return;
    }
    const int kind = static_cast<int>(ctx.rbp);
    const int was = static_cast<int>(static_cast<uint32_t>(ctx.rcx));
    const int wanted = static_cast<int>(static_cast<uint32_t>(ctx.rsi));
    if (!infinitearrows::Covers(mode, kind) || wanted >= was) {
        return;
    }
    uint64_t reason = 0;
    ReadBytes(static_cast<uintptr_t>(ctx.rsp) + infinitearrows::kReasonAt, &reason, 8);
    const int keep = infinitearrows::Keep(mode, kind, was, wanted, spilled, reason);
    if (keep == wanted) {
        return;  // the horse's arrows going back to Jin
    }
    ctx.rsi = (ctx.rsi & ~0xFFFFFFFFull) | static_cast<uint32_t>(keep);
    const uint32_t since = g_keptSince.fetch_add(1, std::memory_order_relaxed) + 1;
    const uint64_t now = GetTickCount64();
    uint64_t last = g_keptLogged.load(std::memory_order_relaxed);
    if (now - last >= 1000 && g_keptLogged.compare_exchange_strong(last, now)) {
        g_keptSince.store(0, std::memory_order_relaxed);
        Log("bow: infinite arrows: kept %s at %d (the game set %d%s, reason %016llX); %u kept "
            "since the last line",
            infinitearrows::KindName(kind), was, wanted, spilled ? ", on the horse" : "",
            static_cast<unsigned long long>(reason), since);
    }
}

// The gadgets' counts as the game sets them, against the mod's own read (JinCraftCount):
// the same dword, or the bank or the inventory is not what the mod reads every frame. At
// most 40 lines a session.
void CheckGadgetCount(const SafetyHookContext& ctx) {
    static std::atomic<int> lines{0};
    const int kind = static_cast<int>(ctx.rbp);
    if (kind < 15 || kind > 17 || lines.load(std::memory_order_relaxed) >= 40) {
        return;
    }
    const int was = static_cast<int>(static_cast<uint32_t>(ctx.rcx));
    const int wanted = static_cast<int>(static_cast<uint32_t>(ctx.rsi));
    if (was == wanted) {
        return;
    }
    lines.fetch_add(1, std::memory_order_relaxed);
    const uintptr_t mine = JinCraftCountAt(kind);
    int32_t read = -1;
    if (mine) {
        ReadBytes(mine, &read, 4);
    }
    const bool same = mine && ctx.rbx == g_mainImageBase + infinitearrows::kInventory &&
                      read == was;
    Log("gadgets: the game sets the %s count %d -> %d; the mod reads %d there (%s)",
        infinitearrows::KindName(kind), was, wanted, read,
        same ? "the same dword" : "NOT the same: the gadgets' counts read wrong");
}

// Kage-Kubi's smoke bomb (`smoke cost 0`): the throw's spend is not written while its drop
// runs (KageKubiGame.h KeepSmokeCount). True when it kept the count.
bool KeepKageSmoke(SafetyHookContext& ctx) {
    if (static_cast<int>(ctx.rbp) != kagekubi::kCraftSmoke) {
        return false;
    }
    const int was = static_cast<int>(static_cast<uint32_t>(ctx.rcx));
    const int wanted = static_cast<int>(static_cast<uint32_t>(ctx.rsi));
    const int keep = kagekubi::KeepSmokeCount(was, wanted);
    if (keep == wanted) {
        return false;
    }
    ctx.rsi = (ctx.rsi & ~0xFFFFFFFFull) | static_cast<uint32_t>(keep);
    return true;
}

void OnArrowCount(SafetyHookContext& ctx) {
    CheckGadgetCount(ctx);
    if (KeepKageSmoke(ctx)) {
        return;
    }
    KeepArrows(ctx, false);
}
void OnArrowSpilled(SafetyHookContext& ctx) { KeepArrows(ctx, true); }

// ------------------------------------------------------------- POV cutscenes
//
// docs/CUTSCENE-POV.md. While a scripted camera owns the main view, the view may sit in Jin's
// eyes instead, the player's head turning it: CutscenePov.h decides image by image, with the
// reasons, and this applies it. The game keeps his body (none of the gameplay edits run);
// only his head is hidden. Anything else is shown as before: the game's shot, flat.
//
// The menu camera: the title screen and the pause menu (MenuCameraReturn). Every scripted
// camera in the bouts of 2026-12-03 was this one.
constexpr uint32_t kMenuReturn = 0xA38D31;
// In the same function as the game's cutscene FOV code (CutsceneFovShared, FovOwnerCutscene):
// seen live on 2026-11-30 (as +0xA33174 on the old build) for 2.1 s shots in free play, with
// the FOV hook firing and Jin's skeleton posed all along. In the eyes without more evidence.
constexpr uint32_t kCinematicReturn = 0xA33664;

struct PovRun {
    bool active = false;
    uint32_t site = 0;
    uint64_t start = 0;
    uint64_t last = 0;        // its last image
    uint64_t lastLog = 0;
    LARGE_INTEGER time{};     // for dt
    cutscenepov::Director director;
    cameramath::Recenter origin;
    bool haveOrigin = false;
    uint64_t recenterCount = 0;
    bool loggedAxes = false;
    bool samePawn = false;
    // Stereo in matched pairs, as in play (stereo_on.txt): its own state.
    uint64_t pairNumber = 0;
    int nextEye = 0;
    float pairCentre[16] = {};
    cameramath::HeadSample pairHead;
    float pairHalfIpd = 0.0f;
    uint64_t pairTick = 0;
};
std::mutex g_povMutex;
PovRun g_povRun;
std::atomic<bool> g_povRunActive{false};  // g_povRun.active, without the lock

void EndCutsceneRun(const char* why) {
    std::lock_guard lock(g_povMutex);
    PovRun& run = g_povRun;
    g_povView.store(0, std::memory_order_relaxed);
    if (!run.active) {
        return;
    }
    run.active = false;
    g_povRunActive.store(false, std::memory_order_relaxed);
    const cutscenepov::Summary& sum = run.director.summary();
    Log("cutscene: ended after %.1f s (%s; camera +0x%X): in Jin's eyes %.1f s (%.0f%%), %d "
        "switches (%d avoided, %d delayed by the dwell, the closest two %.1f s apart; %d game "
        "shots), %d cuts, %d comfort exits, %d far shots, most shake %.0f cm/s, most turn "
        "%.0f deg/s; first image: %s; last on the screen for: %s",
        sum.seconds, why, run.site, sum.povSeconds,
        sum.seconds > 0.0f ? 100.0f * sum.povSeconds / sum.seconds : 0.0f, sum.switches,
        sum.avoided, sum.delayed, sum.closest < 1.0e8f ? sum.closest : -1.0f, sum.shots,
        sum.cuts, sum.wild, sum.farShots, sum.mostShake, sum.mostTurn / cutscenepov::kDegree,
        cutscenepov::ReasonText(sum.firstReason),
        sum.flatReason == cutscenepov::Reason::Pov ? "never"
                                                   : cutscenepov::ReasonText(sum.flatReason));
}

// Jin as a cutscene has him: his head joint as the game posed it (world cm), the way his
// body faces, and how long ago his skeleton was posed. False if his pawn cannot be read.
bool ReadCutsceneJin(uintptr_t view, float head[3], float* heading, float* age,
                     uintptr_t* pawnOut, float axes[9]) {
    uintptr_t pawn = 0, vtable = 0, palette = 0;
    if (!ReadPointer(view + kViewPawn, &pawn) || !pawn || !ReadPointer(pawn, &vtable) ||
        vtable != g_mainImageBase + kHeroVtable ||
        !ReadPointer(pawn + kPawnPalette, &palette) || !palette) {
        return false;
    }
    *pawnOut = pawn;
    RememberHeroPalette(palette);  // so that his pose job publishes his head
    float root[3]{}, matrix[12]{};
    if (!ReadFloats(palette + 0x30, root, 3) || !ReadFloats(pawn + kPawnRoot, matrix, 12)) {
        return false;
    }
    if (std::fabs(nativearms::Dot(matrix, matrix) - 1.0f) >= 0.02f ||
        std::fabs(nativearms::Dot(matrix + 8, matrix + 8) - 1.0f) >= 0.02f) {
        return false;  // no way he faces: a torn read
    }
    *heading = cameramath::Heading(matrix, matrix + 8);
    RawHead raw;
    {
        std::lock_guard lock(g_headOffsetMutex);
        raw = g_rawHead;
    }
    if (!raw.tick) {
        return false;
    }
    *age = static_cast<float>(GetTickCount64() - raw.tick) * 0.001f;
    for (int i = 0; i < 3; ++i) {
        head[i] = root[i] + raw.offset[i];
    }
    std::memcpy(axes, raw.axes, sizeof(raw.axes));
    return std::isfinite(head[0]) && std::isfinite(head[1]) && std::isfinite(head[2]);
}

// The near plane a view renders with (View +0x664, cm; set by View::SetNear and so by
// view_near.txt, ViewNear.h), or 0 if unreadable. Native stereo's warp needs it to turn the
// game's reverse-Z depth into distance (docs/NATIVE-STEREO.md).
float ViewNearCm(uintptr_t view) {
    float cm = 0.0f;
    return ReadFloats(view + viewnear::kViewNear, &cm, 1) && viewnear::ValidCm(cm) ? cm : 0.0f;
}

// A scripted camera's image. True when it was put in Jin's eyes (ctx.rdx replaced and the
// view recorded); false leaves it to the caller, which shows the game's shot.
bool PoseCutscene(SafetyHookContext& ctx, uintptr_t view, uint32_t site, uint64_t frame,
                  uint64_t now) {
    const bool menu = site == kMenuReturn;
    std::unique_lock lock(g_povMutex);
    PovRun& run = g_povRun;
    if (menu) {
        lock.unlock();
        EndCutsceneRun("the menu camera");
        return false;
    }
    cutscenepov::Settings settings;
    {
        std::lock_guard settingsLock(g_povSettingsMutex);
        settings = g_povSettings;
    }
    settings.eyeForward = g_eyeForward.load(std::memory_order_relaxed);
    settings.eyeUp = g_eyeUp.load(std::memory_order_relaxed);
    cutscenepov::AddSite(settings.povSites, kCinematicReturn);

    LARGE_INTEGER time{}, frequency{};
    QueryPerformanceCounter(&time);
    QueryPerformanceFrequency(&frequency);
    const bool fresh = !run.active || now - run.last > 1000;
    if (fresh) {
        if (run.active) {
            lock.unlock();
            EndCutsceneRun("no scripted camera for a second");
            lock.lock();
        }
        const uint64_t keepPairs = run.pairNumber;
        run = PovRun();
        run.active = true;
        g_povRunActive.store(true, std::memory_order_relaxed);
        run.start = now;
        run.site = site;
        run.director.Begin();
        run.pairNumber = keepPairs;
        run.time = time;
    } else if (site != run.site) {
        Log("cutscene: %.1f s in, the camera +0x%X -> +0x%X", (now - run.start) * 0.001f,
            run.site, site);
        run.site = site;
    }
    const float dt = fresh ? 0.0f
                           : static_cast<float>(static_cast<double>(time.QuadPart -
                                                                    run.time.QuadPart) /
                                                static_cast<double>(frequency.QuadPart));
    run.time = time;
    run.last = now;

    float shot[16]{};
    const bool shotRead = ReadMatrix(static_cast<uintptr_t>(ctx.rdx), shot);
    cameramath::HeadSample head;
    float tangents[2]{}, viewAspect = 0.0f;
    const bool immersive =
        shotRead && xr::ImmersiveWanted() && xr::LatestHead(&head) &&
        ReadFloats(view + 0x680, tangents, 2) && ReadFloats(view + 0x67C, &viewAspect, 1) &&
        std::isfinite(tangents[0]) && std::isfinite(tangents[1]) && tangents[0] > 0.01f &&
        tangents[1] > 0.01f;

    cutscenepov::Sample sample;
    sample.dt = dt;
    sample.site = site;
    sample.enabled = g_cutscenePov.load(std::memory_order_relaxed);
    sample.hold = g_cutsceneHold.load(std::memory_order_relaxed);
    sample.skipping = cutsceneskip::Skipping();  // held A: the game's shot, sped up
    sample.immersive = immersive;
    // The game's cutscene FOV code ran since this cutscene began (it runs right after the
    // pose, so a cutscene's first image only has it from the list of known cameras).
    const uint64_t fovTick = patterns::CurrentFovTick();
    sample.cinematic = fovTick != 0 && fovTick + 50 >= run.start;
    const uint64_t movieTick = patterns::MovieTick();
    sample.movie = movieTick != 0 && now - movieTick <= 300;
    uintptr_t pawn = 0;
    float axes[9]{};
    PrepareHeadJoints();
    sample.jinRead = ReadCutsceneJin(view, sample.head, &sample.heading, &sample.headAge,
                                     &pawn, axes);
    for (int i = 0; i < 3; ++i) {
        sample.camera[i] = shot[12 + i];
    }
    const cutscenepov::Decision decision = run.director.Update(sample, settings);
    const float distance = std::sqrt(
        (sample.head[0] - shot[12]) * (sample.head[0] - shot[12]) +
        (sample.head[1] - shot[13]) * (sample.head[1] - shot[13]) +
        (sample.head[2] - shot[14]) * (sample.head[2] - shot[14]));
    const float offCentre = sample.jinRead ? cutscenepov::AngleToHead(shot, sample.head) : -1.0f;
    const cutscenepov::Motion& motion = run.director.motion();

    if (fresh) {
        const uintptr_t playPawn = g_heroPawn.load(std::memory_order_relaxed);
        run.samePawn = pawn && pawn == playPawn;
        Log("cutscene: started, camera +0x%X (cutscene FOV code %s, game fov %.1f deg), Jin %s "
            "(pawn %s the one in play), skeleton posed %.0f ms ago, head %.1f m from the shot "
            "and %.0f deg off its centre; movie %s -> %s",
            site, sample.cinematic ? "ran" : "not yet",
            patterns::CurrentFov() / cutscenepov::kDegree, sample.jinRead ? "read" : "NOT read",
            run.samePawn ? "is" : (pawn ? "is NOT" : "unknown, not"),
            sample.jinRead ? sample.headAge * 1000.0f : -1.0f, distance * 0.01f, offCentre,
            sample.movie ? "playing" : "no",
            decision.pov ? "in Jin's eyes" : cutscenepov::ReasonText(decision.reason));
    } else if (decision.changed) {
        Log("cutscene: %.1f s in: %s (%s); shake %.0f cm/s, turn %.0f deg/s, speed %.0f cm/s, "
            "head %.1f m from the shot",
            (now - run.start) * 0.001f, decision.pov ? "the screen -> Jin's eyes"
                                                     : "Jin's eyes -> the screen",
            cutscenepov::ReasonText(decision.reason), motion.shake(),
            motion.turn() / cutscenepov::kDegree, motion.speed(), distance * 0.01f);
    }
    if (sample.jinRead && !run.loggedAxes) {
        run.loggedAxes = true;
        Log("cutscene: Jin's head joint %u axes (model space) x=(%.2f,%.2f,%.2f) "
            "y=(%.2f,%.2f,%.2f) z=(%.2f,%.2f,%.2f), body heading %.0f deg",
            kHeadJoint, axes[0], axes[1], axes[2], axes[3], axes[4], axes[5], axes[6], axes[7],
            axes[8], sample.heading / cutscenepov::kDegree);
    }
    if (now - run.lastLog >= 1000) {
        run.lastLog = now;
        Log("cutscene: %s at %.1f s, camera +0x%X, fov code %s, head %.1f m from the shot "
            "(%.0f deg off), posed %.0f ms ago, shake %.0f cm/s, turn %.0f deg/s, speed %.0f "
            "cm/s, eye=(%.1f,%.1f,%.1f), heads hidden %llu",
            decision.pov ? "in Jin's eyes" : cutscenepov::ReasonText(decision.reason),
            (now - run.start) * 0.001f, site, sample.cinematic ? "ran" : "no",
            distance * 0.01f, offCentre, sample.jinRead ? sample.headAge * 1000.0f : -1.0f,
            motion.shake(), motion.turn() / cutscenepov::kDegree, motion.speed(),
            decision.eye[0], decision.eye[1], decision.eye[2],
            static_cast<unsigned long long>(g_headHidden.load(std::memory_order_relaxed)));
    }

    if (!decision.pov) {
        g_povView.store(0, std::memory_order_relaxed);
        return false;
    }
    // Straight ahead is the way Jin faces when the cutscene first puts the player in his
    // eyes; a recenter request does the same again.
    const uint64_t requests = xr::RecenterCount();
    if (!run.haveOrigin || requests != run.recenterCount) {
        run.origin = cameramath::MakeRecenter(head);
        run.recenterCount = requests;
        run.haveOrigin = true;
        run.nextEye = 0;
    }
    cutscenepov::ClampLean(head.position, run.origin.position, settings.leanLimit);
    float eye[16]{};
    eye[12] = decision.eye[0];
    eye[13] = decision.eye[1];
    eye[14] = decision.eye[2];
    float centre[16];
    cameramath::ComposeView(eye, decision.facing, head, run.origin, centre);
    if (decision.changed) {
        xr::NoteCutsceneEyes();  // a short fade from black: no pop from the screen
    }
    {
        // For the controllers in his pose job (PoseCutsceneArms), as HandFrame in play.
        std::lock_guard armsLock(g_povArmsMutex);
        g_povHands.tick = now;
        g_povHands.turn = decision.facing - run.origin.yaw;
        for (int i = 0; i < 3; ++i) {
            g_povHands.eye[i] = decision.eye[i];
            g_povHands.recenter[i] = run.origin.position[i];
        }
    }
    thread_local float t_povPose[16];
    capture::RenderedView rendered;
    const float halfIpd = xr::HalfIpdMetres();
    // Native stereo (maindepth::Active, docs/NATIVE-STEREO.md): the middle view, as in play.
    if (g_pairStereo.load(std::memory_order_relaxed) && halfIpd > 0.0f && !maindepth::Active()) {
        if (run.nextEye == 0 || now - run.pairTick > 50) {
            run.nextEye = 0;
            ++run.pairNumber;
            std::memcpy(run.pairCentre, centre, sizeof(run.pairCentre));
            run.pairHead = head;
            run.pairHalfIpd = halfIpd;
        }
        run.pairTick = now;
        std::memcpy(centre, run.pairCentre, sizeof(centre));
        head = cameramath::EyeSample(run.pairHead, run.nextEye, run.pairHalfIpd);
        cameramath::EyeView(centre, run.nextEye, run.pairHalfIpd, t_povPose);
        rendered.pair = run.pairNumber;
        rendered.eye = run.nextEye;
        run.nextEye ^= 1;
    } else {
        run.nextEye = 0;
        std::memcpy(t_povPose, centre, sizeof(t_povPose));
    }
    ctx.rdx = reinterpret_cast<uintptr_t>(t_povPose);
    rendered.why = floatui::Why::Play;  // in Jin's eyes: the floating UI stays away
    rendered.vr = true;
    rendered.head = head;
    rendered.tanH = tangents[0];
    rendered.tanV = tangents[1];
    rendered.aspect = viewAspect;
    rendered.nearCm = ViewNearCm(view);
    g_povTick.store(now, std::memory_order_relaxed);
    g_povView.store(view, std::memory_order_relaxed);
    lock.unlock();
    RecordView(frame, rendered);
    return true;
}

void OnSetPose(SafetyHookContext& ctx) {
    const uintptr_t view = static_cast<uintptr_t>(ctx.rcx);
    uintptr_t returnAddress = 0;
    uintptr_t mainView = 0;
    if (!view || !ReadPointer(ctx.rsp, &returnAddress) ||
        !ReadPointer(g_mainImageBase + kMainView, &mainView)) {
        return;
    }
    const uint32_t site = returnAddress >= g_mainImageBase && returnAddress < g_mainImageEnd
                              ? static_cast<uint32_t>(returnAddress - g_mainImageBase)
                              : 0;
    const CameraKind kind = KindOf(view, mainView, site);
    LogCameraSite(view, site, kind);
    if (kind == CameraKind::Scripted && view == mainView) {
        // skip_seek.txt: the cutscene's timeline probe (SkipSeekProbe.h); the caller's
        // registers are intact at SetPose's first instruction.
        skipseek::OnScriptedPose(site, static_cast<uintptr_t>(ctx.rbx),
                                 static_cast<uintptr_t>(ctx.rsi),
                                 static_cast<uintptr_t>(ctx.rbp), view);
    }
    if (kind != CameraKind::Other) {
        standoff::NoteCamera(site, kind == CameraKind::Scripted);
    }
    if (kind == CameraKind::Other) {
        return;  // shadow, reflection and tool views stay untouched
    }
    // The cutscene skip (held A, docs/CUTSCENE-SKIP.md): what the main view shows, and the
    // game's clock slot set here, on the game's thread.
    cutsceneskip::NoteImage(kind == CameraKind::Scripted && site != kMenuReturn,
                            kind == CameraKind::Player,
                            kind == CameraKind::Scripted && site == kMenuReturn);
    // main_menu.txt (dev): the title menu's labels are changed only while the menu camera is up.
    mainmenu::NoteImage(kind == CameraKind::Player,
                        kind == CameraKind::Scripted && site == kMenuReturn);
    // occupation_dump.txt, crunch_occupy.txt (dev): read and request on the game's thread.
    occupation::NoteImage(kind == CameraKind::Player,
                          kind == CameraKind::Scripted && site == kMenuReturn);
    // systemic_dump.txt (dev, Big Crunch 0.2): the read-only dumps, on the game's thread.
    systemicdump::NoteImage(kind == CameraKind::Player,
                            kind == CameraKind::Scripted && site == kMenuReturn);
    // The game's own sounds for the focus (GameSound.h), started and ended on the game's thread.
    gamesound::Tick();
    g_lastView.store(view, std::memory_order_relaxed);

    const uint64_t frame = probe::FrameIndex();
    const uint64_t now = GetTickCount64();
    float base[16]{};
    if (kind == CameraKind::Scripted) {
        g_scriptedTick.store(now, std::memory_order_relaxed);  // the crouch keeper waits
        g_lockedView.store(0, std::memory_order_relaxed);
        if (CutscenePovActive()) {
            g_anchorCutscene.store(now, std::memory_order_relaxed);  // EyeAnchor's log
        }
        if (!PoseCutscene(ctx, view, site, frame, now)) {
            // Not in Jin's eyes: the game's own camera, so the floating UI shows its screen.
            capture::RenderedView scripted;
            scripted.why = floatui::Why::Scripted;
            RecordView(frame, scripted);
        }
        return;
    }
    if (g_povRunActive.load(std::memory_order_relaxed)) {
        EndCutsceneRun("the gameplay camera is back");
    }
    if (!ReadMatrix(static_cast<uintptr_t>(ctx.rdx), base)) {
        g_lockedView.store(0, std::memory_order_relaxed);
        capture::RenderedView scripted;
        scripted.why = kind == CameraKind::Scripted ? floatui::Why::Scripted
                                                    : floatui::Why::Unreadable;
        RecordView(frame, scripted);
        return;
    }

    if (groundray::Waiting()) {
        // [[Jin + 0x328] + 0x40] is what the game's own ground check for him ignores.
        uintptr_t pawn = 0;
        uintptr_t vtable = 0;
        uintptr_t body = 0;
        uintptr_t ignore = 0;
        if (ReadPointer(view + kViewPawn, &pawn) && pawn && ReadPointer(pawn, &vtable) &&
            vtable == g_mainImageBase + kHeroVtable && ReadPointer(pawn + 0x328, &body) &&
            body && ReadPointer(body + 0x40, &ignore)) {
            groundray::AnswerAll(ignore);
        }
    }

    // Third-person boom to Jin's head: forward, left and up in the camera's axes.
    const float forward = g_headAnchorBoom.load(std::memory_order_relaxed);
    const float left = g_eyeHeight.load(std::memory_order_relaxed);
    const float up = g_upHeight.load(std::memory_order_relaxed);
    float eye[16];
    std::memcpy(eye, base, sizeof(eye));
    for (int i = 0; i < 3; ++i) {
        eye[12 + i] += base[i] * forward + base[4 + i] * left + base[8 + i] * up;
    }
    const float heading = cameramath::Heading(base, base + 8);

    static std::mutex recenterMutex;
    static cameramath::Recenter recenter;
    static cameramath::HeadSample recenterHead;  // its full pose, for the neck
    static uint64_t recenterEpoch = 0;
    static uint64_t recenterCount = 0;
    static bool haveRecenter = false;
    static cameramath::ViewHeading viewHeading;
    static float lastEye[3]{};
    static uint64_t lastVrTick = 0;
    static moveview::MoveAnchor headAnchor;  // HeadAnchor, and his head in the game's moves
    static cameramath::RideHeight rideHeight;
    // The eye anchor (EyeAnchor.h): the one resolver, unless camera_legacy.txt. The legacy
    // pieces above still run each image, so either way the switch does not jump.
    static eyeanchor::Resolver anchorResolver;
    static eyeanchor::CrouchGate anchorCrouch;
    static eyeanchor::Summary anchorSummary;
    static uint64_t anchorLogTick = 0;
    static bool anchorWasLegacy = true;
    static double anchorRoomTotal[2] = {};
    // Room scale's total moves of Jin that the room's centre has taken in (RoomMove.h).
    static double roomTotal[2] = {};
    static LARGE_INTEGER lastAnchorTime{};
    // Matched-pair stereo: consecutive game frames render the left and right eye
    // from one frozen centre view. Only the world's own motion differs between them;
    // walking (3 cm per frame at a run) would otherwise read as false depth.
    static uint64_t pairNumber = 0;
    static int nextEye = 0;
    static float pairCentre[16]{};
    static cameramath::HeadSample pairHead;
    static float pairHalfIpd = 0.0f;
    static uint64_t pairTick = 0;

    capture::RenderedView rendered;
    float tangents[2]{};
    float viewAspect = 0.0f;
    bool onHero = false;
    float heroRoot[3]{};
    float jinFront = NAN;  // the way Jin faces, for the bow's log
    cameramath::HeadSample head;
    if (xr::ImmersiveWanted() && !g_cutsceneHold.load(std::memory_order_relaxed) &&
        xr::LatestHead(&head) && ReadFloats(view + 0x680, tangents, 2) &&
        ReadFloats(view + 0x67C, &viewAspect, 1) &&
        std::isfinite(tangents[0]) && std::isfinite(tangents[1]) && tangents[0] > 0.01f &&
        tangents[1] > 0.01f) {
        cameramath::Recenter origin;
        cameramath::HeadSample restHead;
        float facing = heading;
        double roomSeen[2] = {0.0, 0.0};  // roomTotal, as this image's room has it
        {
            std::lock_guard lock(recenterMutex);
            // First person hangs on Jin, not on the chase camera. The boom is only
            // a fallback for moments when his pawn or skeleton cannot be read.
            float liveRoot[3], root[3], headBone[3];
            float front = heading;  // the game camera's, if Jin cannot be read
            PrepareHeadJoints();
            const bool inMove = HeroInFinisher();  // one of the game's own moves
            float followHead[3] = {NAN, NAN, NAN};  // the eye anchor's head
            bool gameCrouch = false;
            onHero = ReadHero(view, liveRoot, root, headBone, &front, followHead, &gameCrouch);
            const bool legacyCamera = g_cameraLegacy.load(std::memory_order_relaxed);
            if (onHero) {
                jinFront = front;
                {
                    const autocal::Chase chase = autocal::ChaseOffset(base, headBone);
                    std::lock_guard chaseLock(g_chaseMutex);
                    g_chase = chase;
                    g_chaseTick = now;
                }
                for (int i = 0; i < 3; ++i) {
                    heroRoot[i] = liveRoot[i];
                }
                static LARGE_INTEGER frequency{};
                if (!frequency.QuadPart) {
                    QueryPerformanceFrequency(&frequency);
                }
                LARGE_INTEGER time{};
                QueryPerformanceCounter(&time);
                const float dt = static_cast<float>(
                    static_cast<double>(time.QuadPart - lastAnchorTime.QuadPart) /
                    static_cast<double>(frequency.QuadPart));
                lastAnchorTime = time;
                headAnchor.Update(liveRoot, root, headBone, dt, inMove,
                                  g_moveView.load(std::memory_order_relaxed), eye + 12);
                // On the horse its root carries the slopes at once, and the gait's
                // bounce on top is smoothed (RideHeight). Still one anchor: this only
                // refines the height HeadAnchor gives.
                float horseRoot[3];
                if (HeroRiding() == 1 && ReadMountPosition(horseRoot)) {
                    const float raw = eye[14];
                    eye[14] = rideHeight.Update(raw, horseRoot[2], dt,
                                                g_rideTime.load(std::memory_order_relaxed));
                    const float moved = std::fabs(eye[14] - raw);
                    if (moved > g_rideSmoothed.load(std::memory_order_relaxed)) {
                        g_rideSmoothed.store(moved, std::memory_order_relaxed);
                    }
                } else {
                    rideHeight.Reset();
                }
                if (!legacyCamera) {
                    PlaceEyeAnchor(anchorResolver, anchorCrouch, anchorSummary, anchorWasLegacy,
                                   anchorRoomTotal, liveRoot, root, followHead, gameCrouch,
                                   inMove, dt, eye + 12);
                }
            } else {
                headAnchor.Lost(inMove);
                rideHeight.Reset();
                anchorResolver.Reset();
            }
            anchorWasLegacy = legacyCamera || !onHero;
            if (!legacyCamera && now - anchorLogTick >= 1000) {
                anchorLogTick = now;
                char line[320];
                if (anchorSummary.Take(line, sizeof(line))) {
                    Log("anchor: %s; eye offset %.1f forward %.1f up cm", line,
                        g_eyeForward.load(std::memory_order_relaxed),
                        g_eyeUp.load(std::memory_order_relaxed));
                }
            }
            moveview::Stats moveStats;
            if (headAnchor.Finished(inMove, &moveStats)) {
                Log("view: in the game's %s the view was up to %.1f cm from Jin's head "
                    "(%s; the old smoothing alone: %.1f cm), his newest root up to %.1f cm "
                    "from his pose's; %d images, %d without Jin",
                    realhit::MoveName(), moveStats.lag,
                    g_moveView.load(std::memory_order_relaxed) ? "on his head"
                                                               : "smoothed, no_move_view.txt",
                    moveStats.oldLag, moveStats.rootGap, moveStats.images, moveStats.lost);
            }
            // Recentering, a teleport, or a return from a menu or cutscene faces the
            // way Jin faces; otherwise only the player's own turns change it. The game
            // camera is no use here: it drifts, and recentering to it was seen to face
            // up to 155 degrees away from him.
            const float dx = eye[12] - lastEye[0];
            const float dy = eye[13] - lastEye[1];
            const float dz = eye[14] - lastEye[2];
            const bool returned = now - lastVrTick > 500;
            if (returned || dx * dx + dy * dy + dz * dz > 300.0f * 300.0f) {
                viewHeading.Reset();
            }
            lastVrTick = now;
            std::memcpy(lastEye, eye + 12, sizeof(lastEye));
            const uint64_t epoch = xr::SessionEpoch();
            const uint64_t requests = xr::RecenterCount();
            if (!haveRecenter || epoch != recenterEpoch || requests != recenterCount) {
                recenterCount = requests;
                recenter = cameramath::MakeRecenter(head);
                recenterHead = head;
                recenterEpoch = epoch;
                haveRecenter = true;
                nextEye = 0;
                viewHeading.Reset();
                Log("camlock: recentered at (%.2f,%.2f,%.2f) m yaw=%.1f deg, facing=%.1f "
                    "game camera=%.1f",
                    recenter.position[0], recenter.position[1], recenter.position[2],
                    recenter.yaw * 57.2957795f, front * 57.2957795f,
                    heading * 57.2957795f);
            } else if (returned) {
                // The menu screen is fixed in the room, so the player has usually
                // turned to it since recentering. Straight ahead is now where they
                // look. The position stays, so leaning and crouching do too.
                recenter.yaw = cameramath::MakeRecenter(head).yaw;
                nextEye = 0;
                Log("camlock: returned, yaw=%.1f deg, facing=%.1f game camera=%.1f",
                    recenter.yaw * 57.2957795f, front * 57.2957795f,
                    heading * 57.2957795f);
            }
            // Smooth turn: the view follows the game camera's turn. Snap turn: the view turns
            // by the step at once, and the game camera is not turned (turn_mode.txt).
            facing = viewHeading.Update(heading, xr::SmoothTurning(), front);
            if (const float snap = xr::TakeSnapTurn(); snap != 0.0f) {
                facing = viewHeading.Turn(snap);
            }
            // A standoff's walk-up turns the view to its opponent (Standoff.h TakeViewTurn).
            if (const float turn = standoff::TakeViewTurn(); turn != 0.0f) {
                facing = viewHeading.Turn(turn);
            }
            // Jin was moved toward the player, and the camera hangs on him. The room's
            // centre moves as far, so the view stays where it is.
            const roommove::State moved = roommove::Read();
            const double move[2] = {moved.total[0] - roomTotal[0],
                                    moved.total[1] - roomTotal[1]};
            roomTotal[0] = moved.total[0];
            roomTotal[1] = moved.total[1];
            if (onHero && (move[0] != 0.0 || move[1] != 0.0)) {
                float room[3];
                roomfollow::WorldToRoom(move, facing - recenter.yaw, room);
                for (int i = 0; i < 3; ++i) {
                    recenter.position[i] += room[i];
                    recenterHead.position[i] += room[i];
                }
            }
            // Strict room scale at a wall, or while he cannot follow on foot (a climb, a roll,
            // a pair): the player's neck leads his by at most the lead, and there the view
            // stops. What is past it is dropped from the room, so stepping back moves the view
            // at once (RoomFollow.h LeadExcess; the Cyberpunk port's head_lead_limit).
            if (onHero && !HeroRigForeign()) {
                float excess[2];
                if (StrictLeadExcess(eye, facing, head, recenter, recenterHead,
                                     moved.blocked || moved.game,
                                     now, excess)) {
                    const double drop[2] = {excess[0], excess[1]};
                    float room[3];
                    roomfollow::WorldToRoom(drop, facing - recenter.yaw, room);
                    for (int i = 0; i < 3; ++i) {
                        recenter.position[i] += room[i];
                        recenterHead.position[i] += room[i];
                    }
                }
            }
            origin = recenter;
            restHead = recenterHead;
            roomSeen[0] = roomTotal[0];
            roomSeen[1] = roomTotal[1];
        }
        // Young Jin in the flashback (HeroRig.h): the view on his head, none of the body.
        const bool foreignRig = onHero && HeroRigForeign();
        const bool bodyHero = onHero && !foreignRig;
        if (onHero) {
            const float eyeForward = g_eyeForward.load(std::memory_order_relaxed) +
                                     (foreignRig ? herorig::kEyeForwardCm : 0.0f);
            eye[12] += std::cos(facing) * eyeForward;
            eye[13] += std::sin(facing) * eyeForward;
            eye[14] += g_eyeUp.load(std::memory_order_relaxed);
        }
        thread_local float t_pose[16];
        float centre[16];
        cameramath::ComposeView(eye, facing, head, origin, centre);
        // anchor_bubble.txt (AnchorBubble.h, docs/CAMERA-ANCHOR.md): when the bubble owns the
        // view, the guard and the floor below are not used: it places the view from his body.
        const bool bubbleWhole = g_bubbleWeight.load(std::memory_order_relaxed) >= 1.0f;
        // The eye's guard (LeanBody.h): the player's neck kept out of Jin's drawn neck and
        // collar. The whole view moves, the rest view with it, so the lean is not changed.
        if (!bubbleWhole && GuardEye(bodyHero, centre, heroRoot, eye, now)) {
            cameramath::ComposeView(eye, facing, head, origin, centre);
        }
        // The eye's floor (LeanBody.h): then the final eye itself kept over Jin's neck base
        // and out of his torso, looking down or hunched included.
        if (!bubbleWhole && FloorEye(bodyHero, centre, heroRoot, eye, now)) {
            cameramath::ComposeView(eye, facing, head, origin, centre);
        }
        // Taken before a stereo pair swaps in its frozen centre view.
        float lean[3], restView[16];
        cameramath::ComposeView(eye, facing, restHead, origin, restView);
        // The anchor bubble: the view on his drawn neck base, the player's neck in the bubble.
        if (PlaceInBubble(bodyHero, centre, restView, heroRoot, facing, eye, now) > 0.0f) {
            cameramath::ComposeView(eye, facing, head, origin, centre);
            cameramath::ComposeView(eye, facing, restHead, origin, restView);
        }
        nativespine::NeckLean(centre, restView, lean,
                              g_neckBack.load(std::memory_order_relaxed),
                              g_neckDown.load(std::memory_order_relaxed));
        TouchHands(bodyHero ? view : 0, centre, now);
        TouchSwordWorld(bodyHero ? view : 0, centre, now);
        uintptr_t jin = 0, ignore = 0;
        const bool jinKnown = ReadJin(bodyHero ? view : 0, &jin, &ignore);
        DashGround(jinKnown ? ignore : 0);
        hitlog::Sample(jinKnown ? jin : 0);
        hitlog::WatchTags();
        hitlog::AimScan(jinKnown ? jin : 0);
        // The combat arbiter first: who has Jin's body now (it may end a pair of ours at its
        // limit, or at the player's new swing), before the swing path asks it.
        arbiter::Update();
        // Both hands: the left one holds the hilt, and the player's real left hand is on it
        // too, not only its grip held from further off (one hand would swing it then).
        realhit::Update(jinKnown ? jin : 0, ignore,
                        g_leftOnHilt.load(std::memory_order_relaxed) &&
                            g_leftToHilt.load(std::memory_order_relaxed) <= kBothHandsCm);
        // The torso gadgets let go since the last frame, made at the hand now.
        ThrowReleasedGadgets(jinKnown ? jin : 0);
        // dismember.txt: a killing cut waits for his death, then the part comes off.
        dismember::Step(GetTickCount64());
        // death_probe.txt: enemies dying near Jin, traced (DeathProbeGame.h).
        deathprobe::Step(jinKnown ? jin : 0);
        blockhit::LogSparks();
        FollowSteps(bodyHero, lean, centre, head, facing - origin.yaw, now, roomSeen);
        const float gaze = nativespine::GazeHeading(centre);
        // intro_horde.txt: more Mongols in the big story battles, where the head does not look
        // (MoreEnemies.cpp).
        enemies::HordeTick(centre + 12, gaze, bodyHero);
        {
            // The left stick steers the horse from its own heading, not from the view.
            const uint64_t horseTick = g_horseHeadingTick.load(std::memory_order_acquire);
            const bool riding = bodyHero && horseTick != 0 && now - horseTick <= 200 &&
                                HeroRiding() == 1;
            xr::SetRideSteer(riding ? g_horseHeading.load(std::memory_order_relaxed) : NAN,
                             gaze, g_horseByStick.load(std::memory_order_relaxed));
        }
        const float halfIpd = xr::HalfIpdMetres();
        // Native stereo (native_stereo.txt, docs/NATIVE-STEREO.md) renders the middle view every
        // frame, and the headset makes both eyes from it and its depth: no pairs while it runs.
        // Its part B (game/SyncStereo.h) renders twice a tick: with the same camera, no pairs;
        // with eyes=1 every tick is a whole pair, this the left eye.
        const bool tickPairs = syncstereo::PairsPerTick();
        if (tickPairs) {
            nextEye = 0;
        }
        if ((g_pairStereo.load(std::memory_order_relaxed) || tickPairs) && halfIpd > 0.0f &&
            !maindepth::Active() && !syncstereo::OnePerTick()) {
            std::lock_guard lock(recenterMutex);
            if (nextEye == 0 || now - pairTick > 50) {
                nextEye = 0;
                ++pairNumber;
                std::memcpy(pairCentre, centre, sizeof(pairCentre));
                pairHead = head;
                pairHalfIpd = halfIpd;
            }
            pairTick = now;
            std::memcpy(centre, pairCentre, sizeof(centre));
            head = cameramath::EyeSample(pairHead, nextEye, pairHalfIpd);
            cameramath::EyeView(centre, nextEye, pairHalfIpd, t_pose);
            rendered.pair = pairNumber;
            rendered.eye = nextEye;
            nextEye ^= 1;
        } else {
            nextEye = 0;
            std::memcpy(t_pose, centre, sizeof(t_pose));
        }
        if (bodyHero) {
            HandFrame frame;
            frame.tick = now;
            frame.turn = facing - origin.yaw;
            frame.gaze = gaze;
            realhit::SetGaze(gaze);
            frame.facing = facing;
            for (int i = 0; i < 3; ++i) {
                frame.eyeFromRoot[i] = eye[12 + i] - heroRoot[i];
                frame.viewFromRoot[i] = centre[12 + i] - heroRoot[i];
                frame.viewForward[i] = centre[i];
                frame.root[i] = heroRoot[i];
                frame.recenter[i] = origin.position[i];
                frame.lean[i] = lean[i];
            }
            {
                std::lock_guard lock(g_handMutex);
                g_handFrame = frame;
            }
            AimBow(base, eye + 12, origin, facing - origin.yaw, gaze, jinFront,
                   now);
        }
        LARGE_INTEGER cameraTime{};
        QueryPerformanceCounter(&cameraTime);
        g_cameraQpc.store(cameraTime.QuadPart, std::memory_order_relaxed);
        // A whole pair per tick (native stereo's second render, eyes=1) is one image to the
        // skeleton and the hands: nothing is held for the right eye, it is drawn in the same tick.
        g_cameraEye.store(rendered.pair && !syncstereo::PairsPerTick() ? rendered.eye : -1,
                          std::memory_order_relaxed);
        g_gazeMinusCamera.store(
            cameramath::WrapRadians(cameramath::Heading(t_pose, t_pose + 8) - heading),
            std::memory_order_relaxed);
        const uint64_t count = g_cameraCount.fetch_add(1, std::memory_order_relaxed) + 1;
        if (trace::Enabled()) {
            trace::Camera(count, frame, t_pose);
        }
        ctx.rdx = reinterpret_cast<uintptr_t>(t_pose);
        rendered.vr = true;
        rendered.why = floatui::Why::Play;
        rendered.head = head;
        rendered.tanH = tangents[0];
        rendered.tanV = tangents[1];
        rendered.nearCm = ViewNearCm(view);
        {
            // With the very camera that this image is drawn with. The right eye's image
            // has the left one's pose, so its scabbard is in the same place too.
            glow::Line line;
            {
                std::lock_guard lock(g_bladeMutex);
                if (g_glowTick != 0 && now - g_glowTick <= 100) {
                    line = g_glowLine;
                }
            }
            glow::Project(line, t_pose, tangents[0], tangents[1], &rendered.scabbard);
            glow::Line gadget;
            {
                std::lock_guard lock(g_gadgetGlowMutex);
                if (g_gadgetGlowTick != 0 && now - g_gadgetGlowTick <= 100) {
                    gadget = g_gadgetGlow;
                }
            }
            glow::Project(gadget, t_pose, tangents[0], tangents[1], &rendered.gadget);
            {
                gadgetmesh::Placed placed[gadgetmesh::kMostShown];
                int count = 0;
                {
                    std::lock_guard lock(g_gadgetGlowMutex);
                    if (g_gadgetPlacedTick != 0 && now - g_gadgetPlacedTick <= 100) {
                        count = g_gadgetPlacedCount;
                        for (int i = 0; i < count; ++i) {
                            placed[i] = g_gadgetPlaced[i];
                        }
                    }
                }
                rendered.meshes.count = 0;
                for (int i = 0; i < count; ++i) {
                    if (gadgetmesh::Project(placed[i], t_pose, tangents[0], tangents[1], 0.9f,
                                            &rendered.meshes.item[rendered.meshes.count])) {
                        ++rendered.meshes.count;
                    }
                }
            }
            glow::Line dropped;
            {
                std::lock_guard lock(g_droppedGlowMutex);
                if (g_droppedGlowTick != 0 && now - g_droppedGlowTick <= 100) {
                    dropped = g_droppedGlow;
                }
            }
            glow::Project(dropped, t_pose, tangents[0], tangents[1], &rendered.dropped);
            glow::Line mount;
            {
                std::lock_guard lock(g_mountGlowMutex);
                if (g_mountGlowTick != 0 && now - g_mountGlowTick <= 100) {
                    mount = g_mountGlow;
                }
            }
            glow::Project(mount, t_pose, tangents[0], tangents[1], &rendered.mount);

            blockhit::Met met;
            float age = 0.0f;
            sparks::Burst burst;
            // The game's own guards have the game's own sparks.
            if (g_blockEffects.load(std::memory_order_relaxed) && blockhit::Last(&met, &age) &&
                met.source != blockhit::Source::GameParry &&
                met.source != blockhit::Source::GameBlock) {
                // Away from the attack, and up.
                float speed = 0.0f;
                for (float v : met.move) {
                    speed += v * v;
                }
                speed = std::sqrt(speed);
                for (int k = 0; k < 3; ++k) {
                    burst.at[k] = met.at[k];
                    burst.away[k] = (speed > 1.0f ? -met.move[k] / speed : 0.0f) +
                                    (k == 2 ? 0.6f : 0.0f);
                }
                burst.power = met.guard == blade::Guard::Perfect ? 1.0f
                              : met.guard == blade::Guard::Soft  ? 0.8f
                                                                 : 0.6f;
                burst.seed = met.number;
            }
            // sparks.txt: and where the blade met something solid. The newest two at once.
            sparks::Burst all[3], two[2];
            float ages[3], twoAges[2];
            all[0] = burst;
            ages[0] = burst.power > 0.0f ? age : -1.0f;
            blockhit::ContactBursts(all + 1, ages + 1);
            sparks::Newest(all, ages, 3, two, twoAges);
            static std::mutex sparksMutex;
            static sparks::ForPair forPair;
            std::lock_guard sparksLock(sparksMutex);
            forPair.Update(rendered.pair, two[0], twoAges[0], two[1], twoAges[1]);
            sparks::Project(forPair.burst(), forPair.age(), forPair.older(), forPair.olderAge(),
                            t_pose, tangents[0], tangents[1], &rendered.sparks);
        }
        rendered.aspect = viewAspect;
        g_lockTick.store(now, std::memory_order_relaxed);
        g_lockedView.store(view, std::memory_order_relaxed);
        ApplyPitchNear(view);
        PublishEyePose(facing, centre + 12, now);
    } else {
        // Not in VR: the game's framing is left alone, but the body anchor still
        // needs the head position.
        rendered.why = !xr::ImmersiveWanted() ? floatui::Why::Unfocused
                       : g_cutsceneHold.load(std::memory_order_relaxed) ? floatui::Why::Hold
                                                                        : floatui::Why::Unreadable;
        g_lockedView.store(0, std::memory_order_relaxed);
        PublishEyePose(heading, eye + 12, now);
    }
    RecordView(frame, rendered);
    {
        std::lock_guard lock(g_secondEyeMutex);
        g_secondEyeReady = rendered.vr && rendered.pair != 0 && rendered.eye == 0 &&
                           syncstereo::PairsPerTick();
        if (g_secondEyeReady) {
            g_secondEye = rendered;
            g_secondEye.eye = 1;
            g_secondEye.head = cameramath::EyeSample(pairHead, 1, pairHalfIpd);
            g_secondEyeFrame = frame;
        }
    }

    g_poseX.store(eye[12], std::memory_order_relaxed);
    g_poseY.store(eye[13], std::memory_order_relaxed);
    g_poseZ.store(eye[14], std::memory_order_relaxed);
    g_poseValid.store(true, std::memory_order_relaxed);
    proxy::CaptureFromPosePath();

    static std::atomic<uint64_t> lastLog{0};
    if (now - lastLog.load(std::memory_order_relaxed) >= 1000) {
        lastLog.store(now, std::memory_order_relaxed);
        Log("camlock: vr=%d ret=+0x%X heading=%.1f eye=(%.1f,%.1f,%.1f) tan=(%.3f,%.3f) "
            "native fov=%.3f gaze-cam=%.1f anchor=%s hidden=%llu",
            rendered.vr ? 1 : 0, site, heading * 57.2957795f, eye[12], eye[13], eye[14],
            tangents[0], tangents[1], g_nativeFov.load(std::memory_order_relaxed),
            g_gazeMinusCamera.load(std::memory_order_relaxed) * 57.2957795f,
            !onHero ? "boom" : HeroRigForeign() ? "young jin (the view only)" : "jin",
            static_cast<unsigned long long>(g_headHidden.load(std::memory_order_relaxed)));
        if (onHero && HeroRiding() == 1) {
            Log("ride: eye height smoothed by up to %.1f cm in the last second, upper body "
                "lifted %.1f cm, %u parts hidden near the eye",
                g_rideSmoothed.exchange(0.0f, std::memory_order_relaxed),
                g_seatLift.load(std::memory_order_relaxed),
                g_culled.load(std::memory_order_relaxed));
        }
    }
}

// The head's pitch for view_near.txt's down_cull. While the anchor bubble owns the view the eye
// is in front of his chest, and a near plane grown to 34 cm would cut the chest and belly open
// (docs/CAMERA-ANCHOR.md): the plane stays at near_cull, unless anchor_bubble.txt `down_cull 1`.
float NearPitchDegrees() {
    if (BubbleOwnsView() && !BubbleSettings().downCull) {
        return 0.0f;
    }
    return xr::HeadPitchDegrees();
}

// view_near.txt's down_cull (bout 186): the game calls View::SetNear only when its volumes blend
// (19 calls in a minute), so a near plane that follows the head's pitch is set here, each
// update of the view in play, through the game's own SetNear (it rebuilds the projection), only
// when the wanted plane moved by 0.5 cm or more. OnSetNear gives the call the same value.
void ApplyPitchNear(uintptr_t view) {
    static bool ok = false, checked = false;
    if (!checked) {
        checked = true;
        ok = static_cast<bool>(g_nearHook);
    }
    if (!ok || !view) return;
    viewnear::Settings settings;
    {
        std::lock_guard lock(g_viewNearMutex);
        settings = g_viewNear;
    }
    if (!settings.on || !(settings.downCm > settings.cm)) return;
    const float asked = g_nearAsked.load(std::memory_order_relaxed);
    const float want = viewnear::Near(asked > 0.0f ? asked : viewnear::kGameCm, true, false, settings,
                                      NearPitchDegrees());
    float now = 0.0f;
    if (!ReadFloats(view + viewnear::kViewNear, &now, 1) || std::fabs(now - want) < 0.5f) return;
    using SetNearFn = void(__fastcall*)(uintptr_t, float);
    const auto setNear = reinterpret_cast<SetNearFn>(reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)) +
                                                     viewnear::kSetNearOffset);
    setNear(view, want);
}

// The view whose pose the mod just replaced: in play, or in Jin's eyes in a cutscene.
bool OwnsView(uintptr_t view) {
    if (!view) {
        return false;
    }
    if (view == g_lockedView.load(std::memory_order_relaxed) &&
        GetTickCount64() - g_lockTick.load(std::memory_order_relaxed) <= 100) {
        return true;
    }
    return view == g_povView.load(std::memory_order_relaxed) && CutscenePovActive();
}

// Widens only the view whose pose we just replaced. The game passes its own value
// again as soon as the lock is gone, so there is nothing to restore.
void OnSetFov(SafetyHookContext& ctx) {
    const uintptr_t view = static_cast<uintptr_t>(ctx.rcx);
    if (!OwnsView(view)) {
        return;
    }
    float needH = 0.0f, needV = 0.0f, aspect = 0.0f;
    if (!xr::HeadsetTangents(&needH, &needV) || !ReadFloats(view + 0x67C, &aspect, 1) ||
        !std::isfinite(aspect) || aspect < 0.1f || aspect > 10.0f) {
        return;
    }
    g_nativeFov.store(ctx.xmm1.f32[0], std::memory_order_relaxed);
    ctx.xmm1.f32[0] = g_fillView.load(std::memory_order_relaxed)
                          ? 2.0f * std::atan(needV)
                          : cameramath::CoverFov(needH, needV, aspect);
}

// View::SetNear's first instruction (ViewNear.h): the mod's own views get the mod's near
// plane, so a cutscene's NEAR_CLIP (made for the game's shot camera) does not cut near
// meshes away in Jin's eyes, and nothing nearer than it to the eye is drawn.
void OnSetNear(SafetyHookContext& ctx) {
    const uintptr_t view = static_cast<uintptr_t>(ctx.rcx);
    if (!OwnsView(view)) {
        return;  // shadows, reflections, the game's shot on the screen
    }
    const bool cutscene = view == g_povView.load(std::memory_order_relaxed) &&
                          CutscenePovActive();
    viewnear::Settings settings;
    {
        std::lock_guard lock(g_viewNearMutex);
        settings = g_viewNear;
    }
    const float asked = ctx.xmm1.f32[0];
    const float given = viewnear::Near(asked, true, cutscene, settings, NearPitchDegrees());
    g_nearCalls.fetch_add(1, std::memory_order_relaxed);
    g_nearAsked.store(asked, std::memory_order_relaxed);
    g_nearGiven.store(given, std::memory_order_relaxed);
    g_nearInCutscene.store(cutscene, std::memory_order_relaxed);
    if (given != asked) {
        g_nearChanged.fetch_add(1, std::memory_order_relaxed);
        ctx.xmm1.f32[0] = given;
    }
}

// The game's own timer for putting a drawn sword away. It stays the game's when the
// player does not have the sword in hand.
void OnSwordTimer(SafetyHookContext& ctx) {
    const bool changed = nativedraw::HoldTimer(
        ctx.xmm2.f32[0], g_swordDraw.load(std::memory_order_relaxed) &&
                             g_swordInUse.load(std::memory_order_relaxed));
    static std::atomic<uint64_t> calls{0}, held{0}, logged{0};
    calls.fetch_add(1, std::memory_order_relaxed);
    if (changed) {
        held.fetch_add(1, std::memory_order_relaxed);
    }
    const uint64_t now = GetTickCount64();
    uint64_t last = logged.load(std::memory_order_relaxed);
    if (now - last >= 5000 && logged.compare_exchange_strong(last, now)) {
        Log("draw: the game's put-away timer is %s (%llu checks, %llu held off)",
            changed ? "OFF" : "its own", static_cast<unsigned long long>(calls.load()),
            static_cast<unsigned long long>(held.load()));
    }
}

void OnGrassTiles(SafetyHookContext& ctx) {
    g_grassTileCalls.fetch_add(1, std::memory_order_relaxed);
    grass::ScaleTileLimit(ctx.xmm13.f32[0], g_grassScale.load(std::memory_order_relaxed));
}

// The parameter's name from the game's table, or "" (SteadyRender.h kNamesTable).
const char* SteadyName(int id) {
    static const char* const* table = nullptr;
    static bool checked = false;
    if (!checked) {
        checked = true;
        __try {
            const auto* t = reinterpret_cast<const char* const*>(
                reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)) + steady::kNamesTable);
            if (std::strcmp(t[0], "EXPOSURE") == 0 &&
                std::strcmp(t[steady::kDofHighQuality], "DOF_HIGH_QUALITY") == 0) {
                table = t;
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            table = nullptr;
        }
    }
    return table && id >= 0 && id < steady::kCount ? table[id] : "";
}

// For the log (docs/STEADY-RENDER.md): what a cutscene changes against the last set seen in
// play, before the pins. The first owner seen only: other views may have sets of their own.
void SteadyDiagnose(uintptr_t owner, const uint8_t* set, bool cutscene) {
    static uintptr_t first = 0;
    static uint8_t play[steady::kResultBytes];
    static bool havePlay = false;
    static uint64_t lastLog = 0;
    static int lastCount = -1;
    static uint64_t others = 0;
    if (!first) first = owner;
    if (owner != first) {
        if (++others == 1) Log("steady: another volume set at %p (only the first is compared)",
                               reinterpret_cast<void*>(owner));
        return;
    }
    if (!cutscene) {
        std::memcpy(play, set, sizeof(play));
        havePlay = true;
        lastCount = -1;
        return;
    }
    const uint64_t now = GetTickCount64();
    if (!havePlay || now - lastLog < 1000) return;
    int ids[24] = {};
    const int n = steady::Differs(set, play, ids, 24);
    if (n == lastCount) return;
    lastCount = n;
    lastLog = now;
    char line[1024];
    int at = std::snprintf(line, sizeof(line), "steady: the cutscene's volumes change %d of %d "
                                               "values from play:", n, steady::kCount);
    for (int i = 0; i < n && i < 24 && at > 0 && at < static_cast<int>(sizeof(line)) - 48; ++i) {
        const char* name = SteadyName(ids[i]);
        at += std::snprintf(line + at, sizeof(line) - at, " %s", *name ? name : "?");
        if (!*name) at += std::snprintf(line + at, sizeof(line) - at, "%d", ids[i]);
    }
    Log("%s%s", line, n > 24 ? " ..." : "");
}

void OnSteadyBlend(SafetyHookContext& ctx) {
    g_steadyBlends.fetch_add(1, std::memory_order_relaxed);
    const uintptr_t owner = static_cast<uintptr_t>(ctx.rdi);
    uint8_t* set = reinterpret_cast<uint8_t*>(owner + steady::kResult);
    if (!steady::LooksLikeSet(set)) {
        g_steadySkips.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    const bool cutscene = g_povRunActive.load(std::memory_order_relaxed);
    SteadyDiagnose(owner, set, cutscene);
    // Mushin's gust (mushin_wind.txt, MushinWind.h): the world's wind, while one runs.
    mushin::ApplyWind(set);
    // Mushin's storm (mushin.txt's storm and bolts words, MushinStorm.h): the sky, the flashes.
    mushin::ApplyStorm(set);
    // Chi-Homura's effects (ChiHomuraGame.h): spawned, kept and stopped on the game's thread.
    chihomura::GameTick();
    const bool inEyes = cutscene && CutscenePovActive();
    if (steady::ForceEye(g_cutsceneDof.load(std::memory_order_relaxed), cutscene, inEyes)) {
        const steady::Applied eye = steady::ApplyPins(set, steady::kEyePins, steady::kEyePinCount);
        g_eyePinBlends.fetch_add(1, std::memory_order_relaxed);
        if (eye.changed) {
            g_eyePinWrites.fetch_add(static_cast<uint64_t>(eye.changed), std::memory_order_relaxed);
        }
    }
    if (!steady::Force(g_steadyOn.load(std::memory_order_relaxed), cutscene, inEyes)) {
        return;
    }
    const steady::Applied a = steady::Apply(set);
    g_steadyForced.fetch_add(1, std::memory_order_relaxed);
    if (a.changed) {
        g_steadyWrites.fetch_add(static_cast<uint64_t>(a.changed), std::memory_order_relaxed);
        g_steadyMask.fetch_or(a.mask, std::memory_order_relaxed);
    }
    if (a.skipped) {
        g_steadySkips.fetch_add(static_cast<uint64_t>(a.skipped), std::memory_order_relaxed);
    }
}

void OnGrassDraw(SafetyHookContext& ctx) {
    g_grassDrawCalls.fetch_add(1, std::memory_order_relaxed);
    grass::ScaleFade(ctx.xmm14.f32[0], ctx.xmm13.f32[0],
                     g_grassScale.load(std::memory_order_relaxed));
}

bool WriteFloat(uintptr_t address, float value) {
    __try {
        *reinterpret_cast<float*>(address) = value;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool WriteInt32(uintptr_t address, int32_t value) {
    __try {
        *reinterpret_cast<int32_t*>(address) = value;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Runs inside SetFov, after it derived tanH from the window's aspect. Narrowing
// tanH to the headset's spends every column on what the player can see; at 16:9
// about 46% of them were outside the lenses. tanH is derived state: SetFov rebuilds
// it as soon as the game's own FOV returns, so this needs no restore.
void OnRebuildProjection(SafetyHookContext& ctx) {
    const uintptr_t view = static_cast<uintptr_t>(ctx.rcx);
    float needH = 0.0f, needV = 0.0f, tanV = 0.0f;
    if (!g_fillView.load(std::memory_order_relaxed) || !OwnsView(view) ||
        !xr::HeadsetTangents(&needH, &needV) || !ReadFloats(view + 0x684, &tanV, 1) ||
        std::fabs(tanV - needV) > 0.01f) {
        return;  // not our view, or not our FOV
    }
    WriteFloat(view + 0x680, needH);
}

void OnViewCopy(SafetyHookContext& ctx) {
    const uintptr_t view = static_cast<uintptr_t>(ctx.rcx);
    if (!view) {
        return;
    }
    float values[16]{};
    if (!ReadMatrix(view + 0x100, values)) {
        return;
    }
    const float boom = g_headAnchorBoom.load(std::memory_order_relaxed);
    const float eyeHeight = g_eyeHeight.load(std::memory_order_relaxed);
    const float upOffset = g_up.load(std::memory_order_relaxed);
    if (boom == 0.0f && eyeHeight == 0.0f) {
        return;
    }
    values[12] += values[0] * boom + values[8] * eyeHeight;
    values[13] += values[1] * boom + values[9] * eyeHeight;
    values[14] += values[2] * boom + values[10] * eyeHeight;
    WriteMatrix(view + 0x100, values);
    static uint64_t lastViewLog = 0;
    const uint64_t now = GetTickCount64();
    if (now - lastViewLog >= 1000) {
        lastViewLog = now;
        Log("camera: view copy view=%p p=(%.2f,%.2f,%.2f)", reinterpret_cast<void*>(view),
            values[12], values[13], values[14]);
    }
}

void OnPoseUpdate(SafetyHookContext& ctx) {
    static uint64_t lastLog = 0;
    const uint64_t now = GetTickCount64();
    if (now - lastLog < 1000) {
        return;
    }
    lastLog = now;
    const uintptr_t camera = static_cast<uintptr_t>(ctx.rcx) - 0x290;
    uintptr_t view = 0;
    __try {
        view = *reinterpret_cast<const uintptr_t*>(camera + 0x2A0);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        view = 0;
    }
    float pose[16]{};
    if (!view || !ReadMatrix(camera + 0x150, pose)) {
        Log("camera: view submit camera=%p view=%p (unreadable)",
            reinterpret_cast<void*>(camera), reinterpret_cast<void*>(view));
        return;
    }
    uintptr_t active = 0;
    __try {
        active = *reinterpret_cast<const uintptr_t*>(view + 0x730);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        active = 0;
    }
    Log("camera: view submit camera=%p view=%p active=%p match=%d", reinterpret_cast<void*>(camera),
        reinterpret_cast<void*>(view), reinterpret_cast<void*>(active), active == camera);
    Log("camera: pose[0]=%.3f %.3f %.3f %.3f | %.3f %.3f %.3f %.3f", pose[0], pose[1],
        pose[2], pose[3], pose[4], pose[5], pose[6], pose[7]);
    Log("camera: pose[8]=%.3f %.3f %.3f %.3f | %.3f %.3f %.3f %.3f", pose[8], pose[9],
        pose[10], pose[11], pose[12], pose[13], pose[14], pose[15]);
}

constexpr size_t kBoneStride = 0x30;       // quat +0x00, position +0x10, scale +0x20
constexpr uint32_t kMaxBoneRecords = 65536;
constexpr float kBoneHeadRadius = 250.0f;  // cm from the first-person head
constexpr int kMaxBoneHits = 64;
constexpr int kLoggedBoneHits = 12;
constexpr int kNearbyBoneHits = 3;
constexpr int kBoneNeighborSpan = 2;

struct BoneHit {
    uint32_t index;
    float distance;
};

bool FiniteBoneValues(const float values[4], int count) {
    for (int i = 0; i < count; ++i) {
        if (!std::isfinite(values[i]) || std::fabs(values[i]) > 1.0e6f) {
            return false;
        }
    }
    return true;
}

// Read-only scan of the transform job's TRS source array ([rbx+0x168], stride
// 0x30). Logs every record whose position is within kBoneHeadRadius of the last
// camera pose position, closest first, plus the index-adjacent records of the
// closest hits as parent/child candidates. S is never written.
void ProbeSkeletonBones(uintptr_t object, uint64_t now) {
    static uint64_t lastProbe = 0;
    if (now - lastProbe < 1000) {
        return;
    }
    lastProbe = now;
    if (!object) {
        Log("bone: no transform object at the camera hook yet");
        return;
    }
    uintptr_t source = 0;
    uint64_t rawCount = 0;
    if (!ReadQword(object + 0x168, &source) || !ReadQword(object + 0xF8, &rawCount)) {
        Log("bone: object=%p has no readable S/count", reinterpret_cast<void*>(object));
        return;
    }
    uint64_t count = rawCount;
    if (count > kMaxBoneRecords) {
        const uint32_t low = static_cast<uint32_t>(rawCount);
        Log("bone: count qword=0x%llX implausible; low dword=%u",
            static_cast<unsigned long long>(rawCount), low);
        count = low;
    }
    if (!source || !count || count > kMaxBoneRecords) {
        Log("bone: object=%p S=%p count=%llu unusable", reinterpret_cast<void*>(object),
            reinterpret_cast<void*>(source), static_cast<unsigned long long>(count));
        return;
    }
    const size_t readable = ReadableExtent(source, static_cast<size_t>(count) * kBoneStride);
    const uint32_t records = static_cast<uint32_t>(readable / kBoneStride);
    const bool poseValid = g_poseValid.load(std::memory_order_relaxed);
    const float headX = g_poseX.load(std::memory_order_relaxed);
    const float headY = g_poseY.load(std::memory_order_relaxed);
    const float headZ = g_poseZ.load(std::memory_order_relaxed);
    if (!poseValid || !records) {
        Log("bone: object=%p S=%p count=%llu readable=%zu records=%u poseValid=%d (no scan)",
            reinterpret_cast<void*>(object), reinterpret_cast<void*>(source),
            static_cast<unsigned long long>(count), readable, records, poseValid ? 1 : 0);
        return;
    }

    BoneHit hits[kMaxBoneHits]{};
    int hitCount = 0;
    int totalHits = 0;
    uint32_t closestIndex = 0;
    float closest = 0.0f;
    bool closestFound = false;
    for (uint32_t index = 0; index < records; ++index) {
        float quat[4]{};
        float position[4]{};
        float scale[4]{};
        if (!ReadBoneRecord(source + static_cast<uintptr_t>(index) * kBoneStride, quat,
                            position, scale)) {
            continue;
        }
        if (!FiniteBoneValues(position, 3) || !FiniteBoneValues(quat, 4) ||
            !FiniteBoneValues(scale, 3)) {
            continue;
        }
        const float dx = position[0] - headX;
        const float dy = position[1] - headY;
        const float dz = position[2] - headZ;
        const float distance = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (!closestFound || distance < closest) {
            closest = distance;
            closestIndex = index;
            closestFound = true;
        }
        if (distance > kBoneHeadRadius) {
            continue;
        }
        ++totalHits;
        if (hitCount < kMaxBoneHits) {
            hits[hitCount].index = index;
            hits[hitCount].distance = distance;
            ++hitCount;
        }
    }
    // Closest first: the head/neck records should lead the log.
    for (int a = 1; a < hitCount; ++a) {
        const BoneHit key = hits[a];
        int b = a - 1;
        while (b >= 0 && hits[b].distance > key.distance) {
            hits[b + 1] = hits[b];
            --b;
        }
        hits[b + 1] = key;
    }
    Log("bone: object=%p S=%p count=%llu records=%u head=(%.2f,%.2f,%.2f) "
        "hits=%d (listed=%d) within=%.0fcm closest=%lld d=%.1fcm",
        reinterpret_cast<void*>(object), reinterpret_cast<void*>(source),
        static_cast<unsigned long long>(count), records, headX, headY, headZ, totalHits,
        hitCount, kBoneHeadRadius,
        closestFound ? static_cast<long long>(closestIndex) : -1LL, closest);

    const int logged = hitCount < kLoggedBoneHits ? hitCount : kLoggedBoneHits;
    for (int hit = 0; hit < logged; ++hit) {
        const uint32_t index = hits[hit].index;
        float quat[4]{};
        float position[4]{};
        float scale[4]{};
        if (!ReadBoneRecord(source + static_cast<uintptr_t>(index) * kBoneStride, quat,
                            position, scale)) {
            continue;
        }
        Log("bone: index=%u pos=(%.2f,%.2f,%.2f) quat=(%.3f,%.3f,%.3f,%.3f) "
            "scale=(%.2f,%.2f,%.2f) d=%.1fcm",
            index, position[0], position[1], position[2], quat[0], quat[1], quat[2],
            quat[3], scale[0], scale[1], scale[2], hits[hit].distance);
    }
    for (int hit = 0; hit < logged && hit < kNearbyBoneHits; ++hit) {
        const int center = static_cast<int>(hits[hit].index);
        for (int delta = -kBoneNeighborSpan; delta <= kBoneNeighborSpan; ++delta) {
            if (delta == 0) {
                continue;
            }
            const int neighbour = center + delta;
            if (neighbour < 0 || neighbour >= static_cast<int>(records)) {
                continue;
            }
            float quat[4]{};
            float position[4]{};
            float scale[4]{};
            if (!ReadBoneRecord(source + static_cast<uintptr_t>(neighbour) * kBoneStride,
                                quat, position, scale)) {
                continue;
            }
            if (!FiniteBoneValues(position, 3) || !FiniteBoneValues(quat, 4) ||
                !FiniteBoneValues(scale, 3)) {
                continue;
            }
            const float dx = position[0] - headX;
            const float dy = position[1] - headY;
            const float dz = position[2] - headZ;
            Log("bone:   near=%d of=%u pos=(%.2f,%.2f,%.2f) "
                "quat=(%.3f,%.3f,%.3f,%.3f) scale=(%.2f,%.2f,%.2f) d=%.1fcm",
                neighbour, hits[hit].index, position[0], position[1], position[2],
                quat[0], quat[1], quat[2], quat[3], scale[0], scale[1], scale[2],
                std::sqrt(dx * dx + dy * dy + dz * dz));
        }
    }
}

// ---------------------------------------------------------------------------
// Bone hierarchy probe (read-only, opt-in with bone_parent_probe.txt).
//
// The palette build job (0xB2E580, called from the transform dispatcher) only
// converts 0x30-stride TRS records to 0x40 matrices and applies the model
// matrix, so it never touches a parent index. The two places a parent table
// could still be reached from that job are:
//   [job+0xB0]  an int32 array of [job+0xF4] entries copied in from the job's
//               buffer object ([buffer+0x10]) at the top of 0xB2E580;
//   [job+0x100] the skeleton instance, whose +0x10 is the 0x30-stride TRS
//               array, +0x18 an int32 count and +0x28 an int16 count.
// This probe tests both (plus every pointer in the skeleton's first 0x80
// bytes) for a parent table: entry 0 a root (-1 or 0), every other entry -1 or
// an index strictly below its own position. An accepted table is then checked
// against the palette, because a real parent's translation sits within
// kBoneParentMaxCm of its child. Nothing is written.

constexpr uintptr_t kJobPalette = 0xA8;    // builder rcx; bone i at +0x80 + i*0x40
constexpr uintptr_t kJobTable = 0xB0;      // int32 table pointer
constexpr uintptr_t kJobMatrixCount = 0xF0;
constexpr uintptr_t kJobTableCount = 0xF4;
constexpr uintptr_t kJobTrsCount = 0xF8;
constexpr uintptr_t kJobSkeleton = 0x100;
constexpr float kBoneParentMaxCm = 80.0f;
constexpr int kHierarchyCandidates[] = { 18, 22, 70, 123, 293, 356, 417, 490, 505, 553 };

// Defined later with the rig helpers; declared here so the validator can use it.
bool IsCommittedReadable(uintptr_t address);

struct ParentTable {
    uintptr_t address = 0;
    uint32_t count = 0;
    uint32_t width = 0;
    int roots = 0;
    int distinct = 0;
    int outOfOrder = 0;
    bool valid = false;
};

bool ReadParentEntry(uintptr_t address, uint32_t index, uint32_t width, int32_t* out) {
    if (width == 2) {
        int16_t value = 0;
        if (!ReadBytes(address + static_cast<uintptr_t>(index) * 2, &value, sizeof(value))) {
            return false;
        }
        *out = value;
        return true;
    }
    return ReadBytes(address + static_cast<uintptr_t>(index) * 4, out, sizeof(*out));
}

// strict=true keeps only tables whose parents precede their children, which is
// what a single-pass palette build needs. strict=false accepts a parent table
// in any order and only counts the ordering violations, so a non-topological
// array is still reported instead of being discarded.
ParentTable ValidateParentTable(uintptr_t address, uint32_t count, uint32_t width,
                               bool strict = true) {
    ParentTable table;
    table.address = address;
    table.count = count;
    table.width = width;
    if (!address || count < 32 || count > 65536 || (width != 2 && width != 4)) {
        return table;
    }
    const size_t bytes = static_cast<size_t>(count) * width;
    if (!IsCommittedReadable(address) || ReadableExtent(address, bytes) < bytes) {
        return table;
    }
    bool seen[4096]{};
    for (uint32_t i = 0; i < count; ++i) {
        int32_t value = 0;
        if (!ReadParentEntry(address, i, width, &value)) {
            return table;
        }
        if (i == 0) {
            if (value != -1 && value != 0) {
                return table;
            }
            if (value == -1) {
                table.roots++;
            }
            continue;
        }
        if (value == -1) {
            if (++table.roots > 8) {
                return table;
            }
            continue;
        }
        if (value < 0 || value >= static_cast<int32_t>(count)) {
            return table;
        }
        if (value >= static_cast<int32_t>(i)) {
            table.outOfOrder++;
            if (strict) {
                return table;
            }
        }
        if (value < static_cast<int32_t>(sizeof(seen)) && !seen[value]) {
            seen[value] = true;
            table.distinct++;
        }
    }
    table.valid = table.roots >= 1 && table.distinct >= 8 &&
                  table.outOfOrder <= static_cast<int>(count) / 20;
    return table;
}

// Scans a bounded block at 8-byte aligned offsets for a parent table of
// `count` entries. Early rejection keeps this cheap: a random candidate fails
// on its first few entries.
ParentTable ScanForParentTable(uintptr_t base, size_t size, uint32_t count) {
    ParentTable none;
    if (!base || size < 64) {
        return none;
    }
    const size_t readable = ReadableExtent(base, size);
    for (size_t offset = 0; offset + static_cast<size_t>(count) * 2 <= readable; offset += 8) {
        for (uint32_t width : { 2u, 4u }) {
            if (offset + static_cast<size_t>(count) * width > readable) {
                continue;
            }
            ParentTable table = ValidateParentTable(base + offset, count, width);
            if (table.valid) {
                return table;
            }
        }
    }
    return none;
}

bool ReadBoneTranslation(uintptr_t palette, uint32_t bone, float out[3]) {
    const uintptr_t entry =
        palette + (static_cast<uintptr_t>(bone) + 1) * static_cast<uintptr_t>(0x40);
    float row[4]{};
    if (!ReadBytes(entry + 0x30, row, sizeof(row))) {
        return false;
    }
    for (int i = 0; i < 3; ++i) {
        if (!std::isfinite(row[i]) || std::fabs(row[i]) > 1.0e7f) {
            return false;
        }
        out[i] = row[i];
    }
    return true;
}

// Logs parent[i] for the candidate bones plus the palette distance check. This
// is the validation the other session needs: parent < child holds by
// construction, so the geometry is the independent test. The job's +0xA8 may be
// the palette base P or P-0x80 (the builder writes at rcx+0x80 and bone i is at
// P+(i+1)*0x40), so both biases are reported.
void LogParentTable(const ParentTable& table, uintptr_t palette) {
    Log("bonehier: table=%p width=%u count=%u roots=%d distinct=%d outOfOrder=%d palette=%p",
        reinterpret_cast<void*>(table.address), table.width, table.count, table.roots,
        table.distinct, table.outOfOrder, reinterpret_cast<void*>(palette));
    int32_t values[16]{};
    int shown = 0;
    for (int i = 0; i < 16 && static_cast<uint32_t>(i) < table.count; ++i) {
        if (!ReadParentEntry(table.address, i, table.width, &values[i])) {
            break;
        }
        shown++;
    }
    if (shown > 0) {
        Log("bonehier: head=[%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d]", values[0],
            values[1], values[2], values[3], values[4], values[5], values[6], values[7],
            values[8], values[9], values[10], values[11], values[12], values[13],
            values[14], values[15]);
    }
    const uintptr_t biases[2] = { 0, 0x80 };
    for (int candidate : kHierarchyCandidates) {
        int32_t parent = 0;
        if (!ReadParentEntry(table.address, static_cast<uint32_t>(candidate), table.width,
                             &parent)) {
            continue;
        }
        float child[3]{};
        float parentPos[3]{};
        if (parent < 0 || !palette ||
            !ReadBoneTranslation(palette, static_cast<uint32_t>(candidate), child)) {
            Log("bonehier: bone=%d parent=%d (no palette check)", candidate, parent);
            continue;
        }
        float distances[2] = { -1.0f, -1.0f };
        for (int i = 0; i < 2; ++i) {
            if (!ReadBoneTranslation(palette + biases[i], static_cast<uint32_t>(parent),
                                     parentPos)) {
                continue;
            }
            const float dx = child[0] - parentPos[0];
            const float dy = child[1] - parentPos[1];
            const float dz = child[2] - parentPos[2];
            distances[i] = std::sqrt(dx * dx + dy * dy + dz * dz);
        }
        Log("bonehier: bone=%d parent=%d order=%s d0=%.2fcm d80=%.2fcm near=%d", candidate, parent,
            parent < candidate ? "ok" : "BAD", distances[0], distances[1],
            (distances[0] >= 0.0f && distances[0] <= kBoneParentMaxCm) ||
                    (distances[1] >= 0.0f && distances[1] <= kBoneParentMaxCm)
                ? 1
                : 0);
    }
}

void ProbeBoneHierarchy(uintptr_t job, uint64_t now) {
    static uint64_t lastProbe = 0;
    static uintptr_t probedJobs[8]{};
    static int probedCount = 0;
    if (!job || probedCount >= 8 || now - lastProbe < 1000) {
        return;
    }
    for (int i = 0; i < probedCount; ++i) {
        if (probedJobs[i] == job) {
            return;
        }
    }
    if (GetFileAttributesW((g_dir + L"bone_parent_probe.txt").c_str()) ==
        INVALID_FILE_ATTRIBUTES) {
        return;
    }
    lastProbe = now;
    probedJobs[probedCount++] = job;

    uint32_t matrixCount = 0;
    uint32_t tableCount = 0;
    uint32_t trsCount = 0;
    ReadBytes(job + kJobMatrixCount, &matrixCount, sizeof(matrixCount));
    ReadBytes(job + kJobTableCount, &tableCount, sizeof(tableCount));
    ReadBytes(job + kJobTrsCount, &trsCount, sizeof(trsCount));
    uintptr_t palette = 0;
    uintptr_t table = 0;
    uintptr_t skeleton = 0;
    ReadQword(job + kJobPalette, &palette);
    ReadQword(job + kJobTable, &table);
    ReadQword(job + kJobSkeleton, &skeleton);
    Log("bonehier: job=%p matrices=%u tableCount=%u trs=%u palette=%p table=%p skeleton=%p",
        reinterpret_cast<void*>(job), matrixCount, tableCount, trsCount,
        reinterpret_cast<void*>(palette), reinterpret_cast<void*>(table),
        reinterpret_cast<void*>(skeleton));
    if (!palette || tableCount < 32 || tableCount > 4096) {
        Log("bonehier: job fields implausible; skipping");
        return;
    }

    bool found = false;
    if (table) {
        const ParentTable strictTable = ValidateParentTable(table, tableCount, 4, true);
        Log("bonehier: jobTable strict=%d roots=%d distinct=%d", strictTable.valid ? 1 : 0,
            strictTable.roots, strictTable.distinct);
        if (strictTable.valid) {
            LogParentTable(strictTable, palette);
            found = true;
        } else {
            const ParentTable relaxed = ValidateParentTable(table, tableCount, 4, false);
            Log("bonehier: jobTable relaxed=%d roots=%d distinct=%d outOfOrder=%d",
                relaxed.valid ? 1 : 0, relaxed.roots, relaxed.distinct, relaxed.outOfOrder);
            if (relaxed.valid) {
                LogParentTable(relaxed, palette);
                found = true;
            }
        }
    }

    if (skeleton && !found) {
        uint64_t head[16]{};
        if (ReadBytes(skeleton, head, sizeof(head))) {
            Log("bonehier: skeleton+0x00=%p +0x08=%p +0x10=%p +0x18=%p", 
                reinterpret_cast<void*>(head[0]), reinterpret_cast<void*>(head[1]),
                reinterpret_cast<void*>(head[2]), reinterpret_cast<void*>(head[3]));
            Log("bonehier: skeleton+0x20=%p +0x28=%p +0x30=%p +0x38=%p",
                reinterpret_cast<void*>(head[4]), reinterpret_cast<void*>(head[5]),
                reinterpret_cast<void*>(head[6]), reinterpret_cast<void*>(head[7]));
        }
        // The array is either inline in the skeleton or behind one of its
        // first pointers; scan both with the job's own count.
        const uint32_t count = tableCount;
        ParentTable hit = ScanForParentTable(skeleton, 0x4000, count);
        if (!hit.valid) {
            for (int i = 0; i < 8 && !hit.valid; ++i) {
                if (!head[i] || head[i] < 0x10000) {
                    continue;
                }
                hit = ScanForParentTable(static_cast<uintptr_t>(head[i]), 0x2000, count);
                if (hit.valid) {
                    Log("bonehier: table behind skeleton+0x%02X (%p)", i * 8,
                        reinterpret_cast<void*>(head[i]));
                }
            }
        }
        if (hit.valid) {
            LogParentTable(hit, palette);
            found = true;
        }
    }
    Log("bonehier: result=%s", found ? "table" : "none");
}

// ---------------------------------------------------------------------------
// Live rig scan: find Jin's skeleton without the camera component's rig
// pointer, which is null in normal gameplay. Scene nodes are polymorphic, so an
// object starts with a pointer into the main module image (its vtable). Once a
// second, walk a bounded, rotating window of committed private memory, treat
// every module-image pointer as an object start, follow object+0x278 to the
// palette, validate 0x40-stride bone matrices (w ~= 1, finite translation) and
// compare the nearest bone translation with the last camera pose position (the
// first-person head). The window rotates so a large heap is covered over
// several passes without a per-frame spike; nothing is ever written.

constexpr uintptr_t kRigPaletteOffset = 0x278;
constexpr size_t kRigPaletteStride = 0x40;
constexpr uint32_t kRigMaxBones = 1024;  // covers the 656-joint hero palette
constexpr uint32_t kRigMinBones = 8;
constexpr float kRigHeadRadiusCm = 250.0f;
constexpr size_t kRigChunkBytes = 16 * 1024;
constexpr uint64_t kRigBytesPerPass = 256ull * 1024 * 1024;
constexpr uint64_t kRigMsPerPass = 250;
constexpr uint64_t kRigRegionCap = 2000000;
constexpr uint64_t kRigObjectCap = 1000000;
constexpr int kRigHitsPerPass = 8;
constexpr int kRigLoggedCandidates = 48;
constexpr uintptr_t kRigHighStart = 0x10000000000ull;  // heap arena above 1 TB

std::atomic<bool> g_rigScanRunning{false};
std::thread g_rigScanThread;
uintptr_t g_rigCursor = 0;
uintptr_t g_rigLoggedPalette[kRigLoggedCandidates]{};
int g_rigLoggedCount = 0;

struct RigPaletteInfo {
    uint32_t bones;
    uint32_t nearestIndex;
    float nearestDistance;
    float nearestPosition[3];
    float header[4];
    uint32_t countOffset;
    uint32_t countValue;
    bool columnLayout;
};

struct RigHit {
    uintptr_t object;    // scene node whose field was followed
    uintptr_t rig;       // object that owns the palette (== object for bone nodes)
    uintptr_t palette;
    int32_t boneIndex;   // scene node's palette bone index at +0xF0
    int32_t boneFlag;    // byte at +0xF4 (nonzero = palette-attached)
    bool viaNode;        // true when object+0x38 -> rig -> +0x278 was the route
    RigPaletteInfo info;
};

struct RigScanStats {
    uint64_t regions;
    uint64_t bytes;
    uint64_t modulePointers;
    uint64_t palettePointers;
    uint64_t palettes;
    uint64_t hits;
    uint64_t faults;
    bool limited;
    bool wrapped;
};

bool ReadableProtect(DWORD protect) {
    if ((protect & (PAGE_NOACCESS | PAGE_GUARD)) != 0) {
        return false;
    }
    const DWORD readable = PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY |
                           PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE |
                           PAGE_EXECUTE_WRITECOPY;
    return (protect & readable) != 0;
}

bool IsCommittedReadable(uintptr_t address) {
    MEMORY_BASIC_INFORMATION info{};
    if (VirtualQuery(reinterpret_cast<void*>(address), &info, sizeof(info)) != sizeof(info)) {
        return false;
    }
    return info.State == MEM_COMMIT && ReadableProtect(info.Protect);
}

// Copies one chunk without needing unwinding; false means the page changed
// under us and the chunk should be skipped.
bool CopyChunk(uintptr_t address, void* out, size_t size) {
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// A palette bone is a 4x4 with w ~= 1 and a finite translation. Scale and
// shear are allowed (animation blends can scale), so only finiteness, the w
// term and a non-degenerate basis are checked. Bone i lives at
// palette + (i + 1) * 0x40, translation at +0x30 (m[12..14]) for the row layout.
bool BoneMatrixPlausible(const float m[16]) {
    for (int i = 0; i < 15; ++i) {
        if (!std::isfinite(m[i]) || std::fabs(m[i]) > 1.0e6f) {
            return false;
        }
    }
    if (!std::isfinite(m[15]) || std::fabs(m[15] - 1.0f) > 0.01f) {
        return false;
    }
    return (std::fabs(m[0]) + std::fabs(m[5]) + std::fabs(m[10])) > 0.01f;
}

bool ValidateRigPalette(uintptr_t palette, float headX, float headY, float headZ,
                        RigPaletteInfo* out) {
    if (!out || !palette || (palette & 0x7) != 0) {
        return false;
    }
    // Cheapest discriminator first: a real palette's first bone is a plausible
    // matrix, while most object fields that happen to be pointers are not.
    float first[16]{};
    if (!ReadMatrix(palette + kRigPaletteStride, first) || !BoneMatrixPlausible(first)) {
        return false;
    }
    if (!IsCommittedReadable(palette)) {
        return false;
    }
    const size_t needed = kRigPaletteStride * (kRigMinBones + 1);
    if (ReadableExtent(palette, needed) < needed) {
        return false;
    }
    // The bone palette is row-major (translation at +0x30); fall back to the
    // column layout only when the first entry has no row translation at all.
    const bool column = (std::fabs(first[3]) + std::fabs(first[7]) + std::fabs(first[11])) >
                        (std::fabs(first[12]) + std::fabs(first[13]) + std::fabs(first[14]));

    uint32_t bones = 0;
    uint32_t nearestIndex = 0;
    float nearestDistance = 1.0e30f;
    float nearestPosition[3]{};
    for (uint32_t index = 0; index < kRigMaxBones; ++index) {
        float m[16]{};
        if (!ReadMatrix(palette + static_cast<uintptr_t>(index + 1) * kRigPaletteStride, m)) {
            break;
        }
        if (!BoneMatrixPlausible(m)) {
            break;
        }
        const float x = column ? m[3] : m[12];
        const float y = column ? m[7] : m[13];
        const float z = column ? m[11] : m[14];
        const float dx = x - headX;
        const float dy = y - headY;
        const float dz = z - headZ;
        const float distance = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (distance < nearestDistance) {
            nearestDistance = distance;
            nearestIndex = index;
            nearestPosition[0] = x;
            nearestPosition[1] = y;
            nearestPosition[2] = z;
        }
        ++bones;
    }
    if (bones < kRigMinBones) {
        return false;
    }
    out->bones = bones;
    static uintptr_t mappedPalette = 0;
    if (palette != mappedPalette && nearestDistance < 50.0f) {
        mappedPalette = palette;
        for (uint32_t index = 0; index < bones; ++index) {
            float m[16]{};
            if (!ReadMatrix(palette + static_cast<uintptr_t>(index + 1) * kRigPaletteStride, m)) {
                break;
            }
            const float x = column ? m[3] : m[12];
            const float y = column ? m[7] : m[13];
            const float z = column ? m[11] : m[14];
            Log("rigmap: bone=%u pos=(%.2f,%.2f,%.2f)", index, x, y, z);
        }
        Log("rigmap: palette=%p bones=%u nearest=%u", reinterpret_cast<void*>(palette), bones,
            nearestIndex);
    }
    out->nearestIndex = nearestIndex;
    out->nearestDistance = nearestDistance;
    out->nearestPosition[0] = nearestPosition[0];
    out->nearestPosition[1] = nearestPosition[1];
    out->nearestPosition[2] = nearestPosition[2];
    out->columnLayout = column;
    out->countOffset = 0;
    out->countValue = 0;
    out->header[0] = 0.0f;
    out->header[1] = 0.0f;
    out->header[2] = 0.0f;
    out->header[3] = 0.0f;
    ReadBytes(palette, out->header, sizeof(out->header));
    return true;
}

// Optional: a bone count is often stored next to the palette pointer. Report
// the first field in the rig object whose low dword matches the validated count
// (or the usual count +/- 1 for a terminator/neutral bone), if any.
void FindRigCountField(uintptr_t object, RigPaletteInfo* info) {
    for (uintptr_t offset = 0x200; offset <= 0x340; offset += 8) {
        if (offset == kRigPaletteOffset) {
            continue;
        }
        uint64_t value = 0;
        if (!ReadQword(object + offset, &value)) {
            continue;
        }
        const uint32_t low = static_cast<uint32_t>(value);
        if (low == info->bones || low == info->bones - 1 || low == info->bones + 1) {
            info->countOffset = static_cast<uint32_t>(offset);
            info->countValue = low;
            return;
        }
    }
}

int32_t ReadS32(uintptr_t address) {
    int32_t value = 0;
    ReadBytes(address, &value, sizeof(value));
    return value;
}

uint8_t ReadU8(uintptr_t address) {
    uint8_t value = 0;
    ReadBytes(address, &value, sizeof(value));
    return value;
}

bool RigPaletteLogged(uintptr_t palette) {
    for (int i = 0; i < g_rigLoggedCount; ++i) {
        if (g_rigLoggedPalette[i] == palette) {
            return true;
        }
    }
    if (g_rigLoggedCount >= kRigLoggedCandidates) {
        return true;
    }
    g_rigLoggedPalette[g_rigLoggedCount] = palette;
    ++g_rigLoggedCount;
    return false;
}

void LogBoneChains(uintptr_t palette, uint32_t bones, bool column) {
    static uintptr_t loggedPalette = 0;
    if (palette == loggedPalette || bones < 32 || bones > 1024) {
        return;
    }
    loggedPalette = palette;
    struct Bone { float p[3]; };
    Bone entries[1024]{};
    for (uint32_t i = 0; i < bones; ++i) {
        float m[16]{};
        if (!ReadMatrix(palette + static_cast<uintptr_t>(i + 1) * 0x40, m)) {
            return;
        }
        entries[i].p[0] = column ? m[3] : m[12];
        entries[i].p[1] = column ? m[7] : m[13];
        entries[i].p[2] = column ? m[11] : m[14];
    }
    auto dist = [](const Bone& a, const Bone& b) {
        const float x = a.p[0] - b.p[0];
        const float y = a.p[1] - b.p[1];
        const float z = a.p[2] - b.p[2];
        return std::sqrt(x * x + y * y + z * z);
    };
    int logged = 0;
    for (uint32_t a = 0; a < bones && logged < 24; ++a) {
        for (uint32_t b = 0; b < bones && logged < 24; ++b) {
            if (a == b) continue;
            const float ab = dist(entries[a], entries[b]);
            if (std::fabs(ab - 29.18f) > 3.0f) continue;
            for (uint32_t c = 0; c < bones && logged < 24; ++c) {
                if (c == a || c == b) continue;
                const float bc = dist(entries[b], entries[c]);
                if (std::fabs(bc - 24.08f) > 3.0f) continue;
                const float ac = dist(entries[a], entries[c]);
                if (ac > 55.0f) continue;
                Log("chain: a=%u b=%u c=%u len=%.2f/%.2f/%.2f pos=(%.1f,%.1f,%.1f)",
                    a, b, c, ab, bc, ac, entries[a].p[0], entries[a].p[1], entries[a].p[2]);
                ++logged;
            }
        }
    }
}

void LogRigCandidate(const RigHit& hit) {
    const RigPaletteInfo& info = hit.info;
    if (hit.viaNode) {
        if (info.countOffset) {
            Log("rigscan: candidate node=%p rig=%p palette=%p boneIndex=%d flag=%d "
                "bones=%u nearest=%u d=%.1fcm pos=(%.2f,%.2f,%.2f) layout=%s "
                "count=+0x%X:%u hdr=(%.1f,%.1f,%.1f,%.1f)",
                reinterpret_cast<void*>(hit.object), reinterpret_cast<void*>(hit.rig),
                reinterpret_cast<void*>(hit.palette), hit.boneIndex, hit.boneFlag,
                static_cast<unsigned>(info.bones), static_cast<unsigned>(info.nearestIndex),
                info.nearestDistance, info.nearestPosition[0], info.nearestPosition[1],
                info.nearestPosition[2], info.columnLayout ? "column" : "row",
                static_cast<unsigned>(info.countOffset),
                static_cast<unsigned>(info.countValue), info.header[0], info.header[1],
                info.header[2], info.header[3]);
        } else {
            Log("rigscan: candidate node=%p rig=%p palette=%p boneIndex=%d flag=%d "
                "bones=%u nearest=%u d=%.1fcm pos=(%.2f,%.2f,%.2f) layout=%s "
                "count=? hdr=(%.1f,%.1f,%.1f,%.1f)",
                reinterpret_cast<void*>(hit.object), reinterpret_cast<void*>(hit.rig),
                reinterpret_cast<void*>(hit.palette), hit.boneIndex, hit.boneFlag,
                static_cast<unsigned>(info.bones), static_cast<unsigned>(info.nearestIndex),
                info.nearestDistance, info.nearestPosition[0], info.nearestPosition[1],
                info.nearestPosition[2], info.columnLayout ? "column" : "row",
                info.header[0], info.header[1], info.header[2], info.header[3]);
        }
        return;
    }
    if (info.countOffset) {
        Log("rigscan: candidate rig=%p palette=%p boneIndex=%d flag=%d bones=%u "
            "nearest=%u d=%.1fcm pos=(%.2f,%.2f,%.2f) layout=%s count=+0x%X:%u "
            "hdr=(%.1f,%.1f,%.1f,%.1f)",
            reinterpret_cast<void*>(hit.rig), reinterpret_cast<void*>(hit.palette),
            hit.boneIndex, hit.boneFlag, static_cast<unsigned>(info.bones),
            static_cast<unsigned>(info.nearestIndex), info.nearestDistance,
            info.nearestPosition[0], info.nearestPosition[1], info.nearestPosition[2],
            info.columnLayout ? "column" : "row",
            static_cast<unsigned>(info.countOffset), static_cast<unsigned>(info.countValue),
            info.header[0], info.header[1], info.header[2], info.header[3]);
    } else {
        Log("rigscan: candidate rig=%p palette=%p boneIndex=%d flag=%d bones=%u "
            "nearest=%u d=%.1fcm pos=(%.2f,%.2f,%.2f) layout=%s count=? "
            "hdr=(%.1f,%.1f,%.1f,%.1f)",
            reinterpret_cast<void*>(hit.rig), reinterpret_cast<void*>(hit.palette),
            hit.boneIndex, hit.boneFlag, static_cast<unsigned>(info.bones),
            static_cast<unsigned>(info.nearestIndex), info.nearestDistance,
            info.nearestPosition[0], info.nearestPosition[1], info.nearestPosition[2],
            info.columnLayout ? "column" : "row", info.header[0], info.header[1],
            info.header[2], info.header[3]);
    }
}

void LogRigHit(const RigHit& hit) {
    const RigPaletteInfo& info = hit.info;
    if (hit.viaNode) {
        if (info.countOffset) {
            Log("rigscan: hit node=%p rig=%p palette=%p bone=%u pos=(%.2f,%.2f,%.2f) "
                "d=%.1fcm bones=%u count=+0x%X:%u",
                reinterpret_cast<void*>(hit.object), reinterpret_cast<void*>(hit.rig),
                reinterpret_cast<void*>(hit.palette),
                static_cast<unsigned>(info.nearestIndex), info.nearestPosition[0],
                info.nearestPosition[1], info.nearestPosition[2], info.nearestDistance,
                static_cast<unsigned>(info.bones), static_cast<unsigned>(info.countOffset),
                static_cast<unsigned>(info.countValue));
        } else {
            Log("rigscan: hit node=%p rig=%p palette=%p bone=%u pos=(%.2f,%.2f,%.2f) "
                "d=%.1fcm bones=%u count=?",
                reinterpret_cast<void*>(hit.object), reinterpret_cast<void*>(hit.rig),
                reinterpret_cast<void*>(hit.palette),
                static_cast<unsigned>(info.nearestIndex), info.nearestPosition[0],
                info.nearestPosition[1], info.nearestPosition[2], info.nearestDistance,
                static_cast<unsigned>(info.bones));
        }
        return;
    }
    if (info.countOffset) {
        Log("rigscan: hit rig=%p palette=%p bone=%u pos=(%.2f,%.2f,%.2f) d=%.1fcm "
            "bones=%u count=+0x%X:%u",
            reinterpret_cast<void*>(hit.rig), reinterpret_cast<void*>(hit.palette),
            static_cast<unsigned>(info.nearestIndex), info.nearestPosition[0],
            info.nearestPosition[1], info.nearestPosition[2], info.nearestDistance,
            static_cast<unsigned>(info.bones), static_cast<unsigned>(info.countOffset),
            static_cast<unsigned>(info.countValue));
    } else {
        Log("rigscan: hit rig=%p palette=%p bone=%u pos=(%.2f,%.2f,%.2f) d=%.1fcm "
            "bones=%u count=?",
            reinterpret_cast<void*>(hit.rig), reinterpret_cast<void*>(hit.palette),
            static_cast<unsigned>(info.nearestIndex), info.nearestPosition[0],
            info.nearestPosition[1], info.nearestPosition[2], info.nearestDistance,
            static_cast<unsigned>(info.bones));
    }
}

bool PlausiblePointer(uint64_t value) {
    const uintptr_t pointer = static_cast<uintptr_t>(value);
    return pointer >= 0x10000 && pointer < 0x7FFFFFFEFFFFull && (pointer & 0x7) == 0;
}

// Validates one palette and records it. Returns true when the palette passed,
// so the caller can skip the slower node+0x38 route for the same object.
bool TryRigCandidate(uintptr_t object, uintptr_t rig, bool viaNode, uintptr_t palette,
                     float headX, float headY, float headZ, RigScanStats* stats,
                     RigHit* hits, int* hitCount) {
    RigPaletteInfo info{};
    if (!ValidateRigPalette(palette, headX, headY, headZ, &info)) {
        return false;
    }
    ++stats->palettes;
    RigHit hit{};
    hit.object = object;
    hit.rig = rig;
    hit.palette = palette;
    hit.boneIndex = ReadS32(object + 0xF0);
    hit.boneFlag = ReadU8(object + 0xF4);
    hit.viaNode = viaNode;
    hit.info = info;
    FindRigCountField(rig, &hit.info);
    if (!hit.info.countOffset && rig != object) {
        FindRigCountField(object, &hit.info);
    }
    if (!RigPaletteLogged(palette)) {
        LogRigCandidate(hit);
    }
    if (hit.info.nearestDistance <= kRigHeadRadiusCm) {
        bool seen = false;
        for (int i = 0; i < *hitCount; ++i) {
            if (hits[i].palette == palette) {
                seen = true;
                break;
            }
        }
        if (!seen) {
            ++stats->hits;
            if (*hitCount < kRigHitsPerPass) {
                hits[*hitCount] = hit;
                ++*hitCount;
            } else {
                // Keep the closest palettes: replace the farthest one.
                int farthest = 0;
                for (int i = 1; i < *hitCount; ++i) {
                    if (hits[i].info.nearestDistance >
                        hits[farthest].info.nearestDistance) {
                        farthest = i;
                    }
                }
                if (hit.info.nearestDistance < hits[farthest].info.nearestDistance) {
                    hits[farthest] = hit;
                }
            }
        }
    }
    return true;
}

// Test one known scene structure for both palette routes.
void ProbeKnownRigObject(uintptr_t object, float headX, float headY, float headZ,
                         RigScanStats* stats, RigHit* hits, int* hitCount) {
    if (!object) {
        return;
    }
    uint64_t field = 0;
    if (ReadQword(object + kRigPaletteOffset, &field) && PlausiblePointer(field)) {
        ++stats->palettePointers;
        if (TryRigCandidate(object, object, false, static_cast<uintptr_t>(field), headX,
                            headY, headZ, stats, hits, hitCount)) {
            return;
        }
    }
    if (!ReadQword(object + 0x38, &field) || !PlausiblePointer(field)) {
        return;
    }
    const uintptr_t rig = static_cast<uintptr_t>(field);
    uint64_t paletteRaw = 0;
    if (!ReadQword(rig + kRigPaletteOffset, &paletteRaw) ||
        !PlausiblePointer(paletteRaw)) {
        return;
    }
    ++stats->palettePointers;
    TryRigCandidate(object, rig, true, static_cast<uintptr_t>(paletteRaw), headX, headY,
                    headZ, stats, hits, hitCount);
}

// The View object is known from the pose-copy hook. Walking its pointer fields
// is cheap and can reach the player node directly, before the heap sweep has
// covered the region that contains it. Nothing is written.
void ProbeKnownSceneObjects(float headX, float headY, float headZ, RigScanStats* stats,
                            RigHit* hits, int* hitCount) {
    const uintptr_t view = g_lastView.load(std::memory_order_relaxed);
    if (!view) {
        return;
    }
    uint64_t cameraRaw = 0;
    const uintptr_t camera =
        ReadQword(view + 0x730, &cameraRaw) ? static_cast<uintptr_t>(cameraRaw) : 0;
    const uintptr_t bases[2] = {view, camera};
    for (uintptr_t base : bases) {
        if (!base || !IsCommittedReadable(base)) {
            continue;
        }
        ProbeKnownRigObject(base, headX, headY, headZ, stats, hits, hitCount);
        for (uintptr_t offset = 0; offset < 0x800; offset += 8) {
            uint64_t value = 0;
            if (!ReadQword(base + offset, &value) || !PlausiblePointer(value)) {
                continue;
            }
            ProbeKnownRigObject(static_cast<uintptr_t>(value), headX, headY, headZ, stats,
                                hits, hitCount);
        }
    }
}

void ScanRigChunk(uintptr_t base, const uint8_t* data, size_t size, float headX,
                  float headY, float headZ, RigScanStats* stats, RigHit* hits,
                  int* hitCount) {
    for (size_t offset = 0; offset + 8 <= size; offset += 8) {
        uint64_t raw = 0;
        std::memcpy(&raw, data + offset, 8);
        if (raw < g_mainImageBase || raw >= g_mainImageEnd) {
            continue;
        }
        ++stats->modulePointers;
        if (stats->modulePointers > kRigObjectCap) {
            stats->limited = true;
            return;
        }
        const uintptr_t object = base + offset;

        // Bone nodes store the palette directly at +0x278 (Ghidra 0x93B2C0:
        // entry = (bone + 1) * 0x40 + *(node + 0x278)).
        uint64_t field = 0;
        if (ReadQword(object + kRigPaletteOffset, &field) && PlausiblePointer(field)) {
            ++stats->palettePointers;
            if (TryRigCandidate(object, object, false,
                                static_cast<uintptr_t>(field), headX, headY, headZ, stats,
                                hits, hitCount)) {
                continue;
            }
        }

        // Attached nodes point at a shared rig at +0x38 whose +0x278 is the
        // palette (Ghidra 0x93B370). This is the camera/bone-attachment route.
        if (!ReadQword(object + 0x38, &field) || !PlausiblePointer(field)) {
            continue;
        }
        const uintptr_t rig = static_cast<uintptr_t>(field);
        uint64_t paletteRaw = 0;
        if (!ReadQword(rig + kRigPaletteOffset, &paletteRaw) ||
            !PlausiblePointer(paletteRaw)) {
            continue;
        }
        ++stats->palettePointers;
        TryRigCandidate(object, rig, true, static_cast<uintptr_t>(paletteRaw), headX,
                        headY, headZ, stats, hits, hitCount);
    }
}

RigScanStats ScanRigWindow(float headX, float headY, float headZ) {
    RigScanStats stats{};
    SYSTEM_INFO system{};
    GetSystemInfo(&system);
    const uintptr_t minimum =
        reinterpret_cast<uintptr_t>(system.lpMinimumApplicationAddress);
    const uintptr_t maximum =
        reinterpret_cast<uintptr_t>(system.lpMaximumApplicationAddress);

    uintptr_t cursor = g_rigCursor;
    if (cursor < minimum || cursor >= maximum) {
        cursor = kRigHighStart;
        if (cursor < minimum || cursor >= maximum) {
            cursor = minimum;
        }
    }
    uintptr_t address = cursor;
    const uint64_t started = GetTickCount64();
    const uint64_t deadline = started + kRigMsPerPass;
    uint8_t buffer[kRigChunkBytes];
    RigHit hits[kRigHitsPerPass]{};
    int hitCount = 0;

    ProbeKnownSceneObjects(headX, headY, headZ, &stats, hits, &hitCount);

    while (address < maximum) {
        if (stats.bytes >= kRigBytesPerPass || stats.regions >= kRigRegionCap ||
            stats.modulePointers >= kRigObjectCap || GetTickCount64() >= deadline) {
            stats.limited = true;
            break;
        }
        MEMORY_BASIC_INFORMATION region{};
        if (VirtualQuery(reinterpret_cast<void*>(address), &region, sizeof(region)) !=
            sizeof(region)) {
            address += system.dwPageSize;
            continue;
        }
        const uintptr_t regionBase = reinterpret_cast<uintptr_t>(region.BaseAddress);
        const uintptr_t regionEnd = regionBase + region.RegionSize;
        if (regionEnd <= address) {
            address += system.dwPageSize;
            continue;
        }
        const bool scan = region.State == MEM_COMMIT && region.Type == MEM_PRIVATE &&
                          ReadableProtect(region.Protect);
        if (!scan) {
            address = regionEnd;
            continue;
        }
        uintptr_t at = address > regionBase ? address : regionBase;
        ++stats.regions;
        while (at < regionEnd) {
            if (stats.bytes >= kRigBytesPerPass || GetTickCount64() >= deadline) {
                stats.limited = true;
                break;
            }
            size_t want = regionEnd - at;
            if (want > kRigChunkBytes) {
                want = kRigChunkBytes;
            }
            const uint64_t remaining = kRigBytesPerPass - stats.bytes;
            if (want > remaining) {
                want = static_cast<size_t>(remaining);
            }
            if (!CopyChunk(at, buffer, want)) {
                ++stats.faults;
            } else {
                ScanRigChunk(at, buffer, want, headX, headY, headZ, &stats, hits, &hitCount);
            }
            at += want;
            stats.bytes += want;
            if (stats.modulePointers >= kRigObjectCap) {
                stats.limited = true;
                break;
            }
        }
        address = at;
        if (stats.limited) {
            break;
        }
    }

    if (address >= maximum) {
        g_rigCursor = minimum;
        stats.wrapped = true;
    } else {
        g_rigCursor = address;
    }

    // Closest palette first: Jin's head rig should lead the log.
    for (int a = 1; a < hitCount; ++a) {
        const RigHit key = hits[a];
        int b = a - 1;
        while (b >= 0 && hits[b].info.nearestDistance > key.info.nearestDistance) {
            hits[b + 1] = hits[b];
            --b;
        }
        hits[b + 1] = key;
    }
    for (int i = 0; i < hitCount; ++i) {
        LogRigHit(hits[i]);
    }
    const uint64_t elapsed = GetTickCount64() - started;
    Log("rigscan: pass regions=%llu bytes=%lluMB modulePtrs=%llu palettePtrs=%llu "
        "palettes=%llu hits=%llu faults=%llu cursor=%p wrapped=%d limited=%d "
        "head=(%.2f,%.2f,%.2f) %llums",
        static_cast<unsigned long long>(stats.regions),
        static_cast<unsigned long long>(stats.bytes / (1024 * 1024)),
        static_cast<unsigned long long>(stats.modulePointers),
        static_cast<unsigned long long>(stats.palettePointers),
        static_cast<unsigned long long>(stats.palettes),
        static_cast<unsigned long long>(stats.hits),
        static_cast<unsigned long long>(stats.faults),
        reinterpret_cast<void*>(g_rigCursor), stats.wrapped ? 1 : 0, stats.limited ? 1 : 0,
        headX, headY, headZ, static_cast<unsigned long long>(elapsed));
    return stats;
}

void RigScanThread() {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    Log("rigscan: off unless rig_scan.txt exists (budget=%llu MB and %llu ms per pass, "
        "module=%p..%p)",
        static_cast<unsigned long long>(kRigBytesPerPass / (1024 * 1024)),
        static_cast<unsigned long long>(kRigMsPerPass),
        reinterpret_cast<void*>(g_mainImageBase), reinterpret_cast<void*>(g_mainImageEnd));
    uint64_t lastPass = 0;
    while (g_rigScanRunning.load(std::memory_order_relaxed)) {
        const uint64_t now = GetTickCount64();
        const bool enabled = GetFileAttributesW((g_dir + L"rig_scan.txt").c_str()) !=
                             INVALID_FILE_ATTRIBUTES;
        if (g_rigDiagnostics.exchange(enabled, std::memory_order_relaxed) != enabled) {
            Log("rigscan: diagnostics %s", enabled ? "ON" : "OFF");
        }
        if (enabled && g_poseValid.load(std::memory_order_relaxed) && now - lastPass >= 1000) {
            lastPass = now;
            const float headX = g_poseX.load(std::memory_order_relaxed);
            const float headY = g_poseY.load(std::memory_order_relaxed);
            const float headZ = g_poseZ.load(std::memory_order_relaxed);
            ScanRigWindow(headX, headY, headZ);
        }
        for (int i = 0; i < 10 && g_rigScanRunning.load(std::memory_order_relaxed); ++i) {
            Sleep(100);
        }
    }
    Log("rigscan: stopped");
}

void OnPostProcess(SafetyHookContext& ctx) {
    // Publish the transform object so hw.trigger can be armed with rbx=caller.
    sites::PublishCameraCaller(static_cast<uintptr_t>(ctx.rbx));
    const uint64_t now = GetTickCount64();
    if (g_rigDiagnostics.load(std::memory_order_relaxed)) {
        ProbeSkeletonBones(static_cast<uintptr_t>(ctx.rbx), now);
    }
    ProbeBoneHierarchy(static_cast<uintptr_t>(ctx.rbx), now);
    static uint64_t lastCallerLog = 0;
    if (now - lastCallerLog >= 2000) {
        lastCallerLog = now;
        const uintptr_t caller = static_cast<uintptr_t>(ctx.rbx);
        __try {
            const uint64_t f80 = *reinterpret_cast<const uint64_t*>(caller + 0x80);
            const uint64_t f98 = *reinterpret_cast<const uint64_t*>(caller + 0x98);
            const uint64_t fa8 = *reinterpret_cast<const uint64_t*>(caller + 0xA8);
            const uint64_t fb0 = *reinterpret_cast<const uint64_t*>(caller + 0xB0);
            const uint64_t f168 = *reinterpret_cast<const uint64_t*>(caller + 0x168);
            Log("camera: caller rbx=%p f80=%p f98=%p fa8=%p fb0=%p f168=%p",
                reinterpret_cast<void*>(caller), reinterpret_cast<void*>(f80),
                reinterpret_cast<void*>(f98), reinterpret_cast<void*>(fa8),
                reinterpret_cast<void*>(fb0), reinterpret_cast<void*>(f168));
            for (uint64_t pointer : {f80, f98, fa8, fb0, f168}) {
                if (pointer < 0x10000) {
                    continue;
                }
                const float* v = reinterpret_cast<const float*>(pointer);
                Log("camera:   ptr %p = (%.2f,%.2f,%.2f,%.2f)", reinterpret_cast<void*>(pointer),
                    v[0], v[1], v[2], v[3]);
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    }
    const float boom = g_headAnchorBoom.load(std::memory_order_relaxed);
    const float eyeHeight = g_eyeHeight.load(std::memory_order_relaxed);
    const float upOffset = g_up.load(std::memory_order_relaxed);
    if (boom == 0.0f && eyeHeight == 0.0f) {
        return;
    }
    const uintptr_t camera = static_cast<uintptr_t>(ctx.rsi) + 0x2C0;
    float matrix[16]{};
    if (!ReadMatrix(camera, matrix) || !CameraLike(matrix)) {
        return;
    }
    const float yaw = g_yaw.load(std::memory_order_relaxed);
    matrix[12] += matrix[8] * boom + matrix[4] * eyeHeight;
    matrix[13] += matrix[9] * boom + matrix[5] * eyeHeight;
    matrix[14] += matrix[10] * boom + matrix[6] * eyeHeight;
    if (yaw != 0.0f) {
        ApplyYaw(matrix, yaw);
    }
    const float pitch = g_pitch.load(std::memory_order_relaxed);
    if (pitch != 0.0f) {
        ApplyPitch(matrix, pitch);
    }
    if (WriteMatrix(camera, matrix)) {
        static uint64_t lastLog = 0;
        if (now - lastLog >= 1000) {
            lastLog = now;
            Log("camera: post-process boom=%.1f eye=%.1f at %p m=[%.2f %.2f %.2f %.2f | %.2f %.2f %.2f %.2f | %.2f %.2f %.2f %.2f | %.2f %.2f %.2f %.2f]", boom, eyeHeight, reinterpret_cast<void*>(camera), matrix[0], matrix[1], matrix[2], matrix[3], matrix[4], matrix[5], matrix[6], matrix[7], matrix[8], matrix[9], matrix[10], matrix[11], matrix[12], matrix[13], matrix[14], matrix[15]);
        }
    }
}

void OnRenderCamera(SafetyHookContext& ctx) {
    const uintptr_t address = static_cast<uintptr_t>(ctx.rax);
    static uintptr_t lastAddress = 0;
    static uint64_t lastTick = 0;
    const uint64_t tick = GetTickCount64();
    if (address == lastAddress && tick == lastTick) {
        return;
    }
    lastAddress = address;
    lastTick = tick;
    float matrix[16]{};
    if (!ReadMatrix(address, matrix) || !CameraLike(matrix)) {
        return;
    }
    const float boom = g_headAnchorBoom.load(std::memory_order_relaxed);
    const float eyeHeight = g_eyeHeight.load(std::memory_order_relaxed);
    const float upOffset = g_up.load(std::memory_order_relaxed);
    if (boom == 0.0f && eyeHeight == 0.0f) {
        return;
    }
    matrix[12] += matrix[8] * boom;
    matrix[13] += matrix[9] * boom;
    matrix[14] += matrix[10] * boom;
    if (eyeHeight != 0.0f) {
        matrix[12] += matrix[4] * eyeHeight;
        matrix[13] += matrix[5] * eyeHeight;
        matrix[14] += matrix[6] * eyeHeight;
    }
    WriteMatrix(address, matrix);
    static uint64_t lastLog = 0;
    const uint64_t now = GetTickCount64();
    if (now - lastLog >= 1000) {
        lastLog = now;
        Log("camera: render hook boom=%.1f eye=%.1f at %p", boom, eyeHeight,
            reinterpret_cast<void*>(address));
    }
}

void OnBuilderEntry(SafetyHookContext& ctx) {
    t_base = static_cast<uintptr_t>(ctx.rcx) + 0x80;
    t_source = static_cast<uintptr_t>(ctx.rdx);
    t_count = static_cast<uint32_t>(ctx.r8);
    static uint64_t lastProbe = 0;
    const uint64_t now = GetTickCount64();
    if (now - lastProbe >= 1000) {
        lastProbe = now;
        const uintptr_t src = static_cast<uintptr_t>(ctx.rdx);
        const uint32_t count = static_cast<uint32_t>(ctx.r8);
        uintptr_t buffer = 0;
        if (src > 0x10000) {
            ReadBytes(src + 0xA8, &buffer, sizeof(buffer));
        }
        Log("camera: builder rcx=%p rbx=%p rdx=%p count=%u buffer=%p",
            reinterpret_cast<void*>(ctx.rcx), reinterpret_cast<void*>(ctx.rbx),
            reinterpret_cast<void*>(ctx.rdx), count, reinterpret_cast<void*>(buffer));
        float first[16]{};
        if (src > 0x10000 && ReadMatrix(src, first)) {
            Log("camera: source[0] t=(%.2f,%.2f,%.2f) m=[%.2f %.2f %.2f]",
                first[12], first[13], first[14], first[0], first[1], first[2]);
            for (int index = 0; index < 12 && index < static_cast<int>(count); ++index) {
                float m[16]{};
                if (ReadMatrix(src + index * 0x40, m)) {
                    Log("camera: source[%d] t=(%.2f,%.2f,%.2f) m=[%.2f %.2f %.2f]",
                        index, m[12], m[13], m[14], m[0], m[1], m[2]);
                }
            }
        }
    }
}

void OnBuilderReturn(SafetyHookContext& ctx) {
    ++g_calls;
    const uintptr_t base = t_base;
    if (!base) {
        return;
    }
    const uintptr_t camera = base + kCameraOffset;
    float matrix[16]{};
    const bool readable = ReadMatrix(camera, matrix);
    const bool cameraLike = readable && CameraLike(matrix);
    static uint64_t lastSourceSearch = 0;
    const uint64_t nowSearch = GetTickCount64();
    if (cameraLike && t_source && t_count && nowSearch - lastSourceSearch >= 2000) {
        lastSourceSearch = nowSearch;
        for (uint32_t index = 0; index < t_count && index < 512; ++index) {
            float candidate[16]{};
            if (!ReadMatrix(t_source + index * 0x40, candidate)) {
                continue;
            }
            const float dx = candidate[12] - matrix[12];
            const float dy = candidate[13] - matrix[13];
            const float dz = candidate[14] - matrix[14];
            if (std::fabs(dx) < 5.0f && std::fabs(dy) < 5.0f && std::fabs(dz) < 5.0f) {
                Log("camera: source match index=%u address=%p t=(%.2f,%.2f,%.2f)", index,
                    reinterpret_cast<void*>(t_source + index * 0x40), candidate[12],
                    candidate[13], candidate[14]);
                break;
            }
        }
    }
    const uint64_t now = GetTickCount64();
    if (now - g_lastStatusLog.load(std::memory_order_relaxed) >= 1000) {
        g_lastStatusLog.store(now, std::memory_order_relaxed);
        Log("camera: status calls=%llu base=%p readable=%d like=%d "
            "m=[%.2f %.2f %.2f %.2f | %.2f %.2f %.2f %.2f]",
            static_cast<unsigned long long>(g_calls.load()), reinterpret_cast<void*>(base),
            readable ? 1 : 0, cameraLike ? 1 : 0, matrix[0], matrix[1], matrix[2], matrix[3],
            matrix[4], matrix[5], matrix[6], matrix[7]);
    }

    if (!cameraLike) {
        return;
    }
    PublishSnapshot(matrix);
    const float fov = patterns::CurrentFov();
    const bool narrowFov = fov > 0.01f && fov < 0.75f;
    if (g_cutsceneHold.load(std::memory_order_relaxed) || narrowFov ||
        xr::CutsceneDetected()) {
        const uint64_t now = GetTickCount64();
        if (now - g_lastCutsceneLog.load(std::memory_order_relaxed) >= 1000) {
            g_lastCutsceneLog.store(now, std::memory_order_relaxed);
            Log("camera: cutscene hold (fov=%.3f rad, manual=%d, letterbox=%d)", fov,
                g_cutsceneHold.load(std::memory_order_relaxed) ? 1 : 0,
                xr::CutsceneDetected() ? 1 : 0);
        }
        return;
    }

    const int targetCount = g_targetCount.load(std::memory_order_relaxed);
    bool targeted = false;
    for (int i = 0; i < targetCount; ++i) {
        if (g_targets[i].load(std::memory_order_relaxed) == base) {
            targeted = true;
            break;
        }
    }
    if (!targeted) {
        if (targetCount == 0) {
            LogCameraBase(base, matrix);
        }
        return;
    }

    if (!xr::StereoEnabled() && !g_firstPerson.load(std::memory_order_relaxed)) {
        // Mono virtual-screen mode: the XR quad layer owns the screen pose, so
        // the game camera must not also follow the HMD.
        return;
    }

    float yaw = g_yaw.load(std::memory_order_relaxed);
    const bool firstPerson = g_firstPerson.load(std::memory_order_relaxed);
    if (yaw == 0.0f && xr::Active() && (!xr::StereoEnabled() || firstPerson)) {
        yaw = xr::HeadYawDegrees();
    }
    if (yaw != 0.0f) {
        ApplyYaw(matrix, yaw);
    }
    const float pitch = g_pitch.load(std::memory_order_relaxed);
    if (pitch != 0.0f) {
        ApplyPitch(matrix, pitch);
    }
    if (firstPerson) {
        ApplyPitch(matrix, xr::HeadPitchDegrees());
    }
    if (xr::StereoEnabled()) {
        const int eye = xr::CurrentEye();        const float sign = eye == 0 ? -1.0f : 1.0f;
        const float halfIpd = xr::StereoHalfIpd();
        matrix[12] += matrix[0] * sign * halfIpd;
        matrix[13] += matrix[1] * sign * halfIpd;
        matrix[14] += matrix[2] * sign * halfIpd;
        // Toe-in: separate camera orientations for the two eyes. The rig uses the
        // palette orientation even when it recomputes the position, so this is the
        // reliable per-eye camera delta.
        const float toe = xr::StereoToeDegrees();
        ApplyYaw(matrix, eye == 0 ? -toe : toe);
        const uint64_t now = GetTickCount64();
        if (now - g_lastStereoLog.load(std::memory_order_relaxed) >= 1000) {
            g_lastStereoLog.store(now, std::memory_order_relaxed);
            Log("camera: stereo eye=%d t=(%.2f,%.2f,%.2f)", eye, matrix[12], matrix[13],
                matrix[14]);
        }
    }
    // Room-scale translation is intentionally NOT applied to the game camera:
    // the XR projection already uses the HMD pose, so translating the game image
    // as well double-counts head movement and makes the view drift incorrectly.
    // The game camera stays at the rig position; only orientation is driven here.
    const float boom = g_headAnchorBoom.load(std::memory_order_relaxed);
    if (boom != 0.0f) {
        // Move toward the third-person look target along the camera's forward
        // axis; positive values push the camera into Jin's head region.
        matrix[12] += matrix[8] * boom;
        matrix[13] += matrix[9] * boom;
        matrix[14] += matrix[10] * boom;
    }
    const float eyeHeight = g_eyeHeight.load(std::memory_order_relaxed);
    const float upOffset = g_up.load(std::memory_order_relaxed);
    if (firstPerson && eyeHeight != 0.0f) {
        matrix[12] += matrix[4] * eyeHeight;
        matrix[13] += matrix[5] * eyeHeight;
        matrix[14] += matrix[6] * eyeHeight;
    }
    if (WriteMatrix(camera, matrix)) {
        const uint64_t now = GetTickCount64();
        if (now - g_lastWriteLog.load(std::memory_order_relaxed) >= 1000) {
            g_lastWriteLog.store(now, std::memory_order_relaxed);
            Log("camera: applied yaw=%.2f to base=%p camera=%p", yaw,
                reinterpret_cast<void*>(base), reinterpret_cast<void*>(camera));
        }
    }
}

uintptr_t ReadHexFile(const std::wstring& path) {
    std::ifstream file(path);
    if (!file) {
        return 0;
    }
    std::string text;
    std::getline(file, text);
    if (text.empty()) {
        return 0;
    }
    return static_cast<uintptr_t>(std::strtoull(text.c_str(), nullptr, 16));
}

int ReadHexList(const std::wstring& path, uintptr_t out[8]) {
    std::ifstream file(path);
    if (!file) {
        return 0;
    }
    int count = 0;
    std::string line;
    while (std::getline(file, line) && count < 8) {
        const auto start = line.find_first_not_of(" \t\r\n");
        if (start == std::string::npos || line[start] == '#') {
            continue;
        }
        const char* text = line.c_str() + start;
        char* end = nullptr;
        const unsigned long long value = std::strtoull(text, &end, 16);
        if (end != text && value) {
            out[count++] = static_cast<uintptr_t>(value);
        }
    }
    return count;
}

float ReadFloatFile(const std::wstring& path) {
    std::ifstream file(path);
    if (!file) {
        return 0.0f;
    }
    float value = 0.0f;
    file >> value;
    return value;
}

void PollSwordButtons(const wchar_t* name, const char* where, const horsesword::Plan& fallback,
                      std::atomic<bool>* on, horsesword::Plan* plan) {
    const bool exists =
        GetFileAttributesW((g_dir + name).c_str()) != INVALID_FILE_ATTRIBUTES;
    horsesword::Plan next = fallback;
    bool named = false;
    if (exists) {
        std::ifstream file(g_dir + name);
        std::string text((std::istreambuf_iterator<char>(file)),
                         std::istreambuf_iterator<char>());
        named = text.find_first_not_of(" ,\t\r\n") != std::string::npos;
        if (named && !horsesword::Parse(text.c_str(), &next)) {
            Log("draw: %ls names a button it does not know (LB, X, Y or RB): the default "
                "instead", name);
            next = fallback;
            named = false;
        }
    }
    bool changed = false;
    {
        std::lock_guard lock(g_horsePlanMutex);
        changed = plan->count != next.count ||
                  std::memcmp(plan->button, next.button, sizeof(next.button)) != 0;
        *plan = next;
    }
    if (on->exchange(exists) != exists || (exists && changed)) {
        char names[96] = {};
        size_t used = 0;
        for (int i = 0; i < next.count && used + 4 < sizeof(names); ++i) {
            used += std::snprintf(names + used, sizeof(names) - used, "%s%s", i ? " " : "",
                                  horsesword::Name(next.button[i]));
        }
        Log("draw: %ls %s: in %s the draw starts as the hand takes the handle, pressing %s "
            "(%s), then the last again every 150 ms until the game draws it",
            name, exists ? "ON" : "off", where, names, named ? "named in the file" : "the default");
    }
}

void ControlThread() {
    const std::wstring targetPath = g_dir + L"camera_target.txt";
    const std::wstring yawPath = g_dir + L"camera_yaw.txt";
    const std::wstring pitchPath = g_dir + L"camera_pitch.txt";
    const std::wstring upPath = g_dir + L"camera_up.txt";
    const std::wstring resetPath = g_dir + L"camera_reset.txt";
    const std::wstring toePath = g_dir + L"stereo_toe.txt";
    const std::wstring ipdPath = g_dir + L"stereo_ipd.txt";
    const std::wstring cutscenePath = g_dir + L"cutscene_hold.txt";
    const std::wstring boomPath = g_dir + L"camera_boom.txt";
    const std::wstring firstPersonPath = g_dir + L"first_person.txt";
    const std::wstring eyeHeightPath = g_dir + L"camera_eye.txt";
    while (g_controlRunning.load(std::memory_order_relaxed)) {
        if (GetFileAttributesW(resetPath.c_str()) != INVALID_FILE_ATTRIBUTES) {
            g_loggedCount.store(0, std::memory_order_relaxed);
            DeleteFileW(resetPath.c_str());
            Log("camera: reset candidate list");
        }
        const bool hold =
            GetFileAttributesW(cutscenePath.c_str()) != INVALID_FILE_ATTRIBUTES;
        if (hold != g_cutsceneHold.load(std::memory_order_relaxed)) {
            g_cutsceneHold.store(hold, std::memory_order_relaxed);
            Log("camera: cutscene hold %s", hold ? "ON" : "OFF");
        }
        const float toe = ReadFloatFile(toePath);
        const float ipd = ReadFloatFile(ipdPath);
        const float boom = ReadFloatFile(boomPath);
        if (boom != g_headAnchorBoom.load(std::memory_order_relaxed)) {
            g_headAnchorBoom.store(boom, std::memory_order_relaxed);
            Log("camera: head anchor boom=%.2f cm", boom);
        }
        const bool firstPerson =
            GetFileAttributesW(firstPersonPath.c_str()) != INVALID_FILE_ATTRIBUTES;
        if (firstPerson != g_firstPerson.load(std::memory_order_relaxed)) {
            g_firstPerson.store(firstPerson, std::memory_order_relaxed);
            Log("camera: first-person %s", firstPerson ? "ON" : "OFF");
        }
        const float eyeHeight = ReadFloatFile(eyeHeightPath);
        if (eyeHeight != g_eyeHeight.load(std::memory_order_relaxed)) {
            g_eyeHeight.store(eyeHeight, std::memory_order_relaxed);
            Log("camera: eye height=%.2f cm", eyeHeight);
        }
        if (toe != 0.0f) {
            const float previous = xr::StereoToeDegrees();
            if (previous != toe) {
                xr::SetStereoToe(toe);
                Log("camera: stereo toe=%.3f deg", toe);
            }
        }
        if (ipd != 0.0f) {
            const float previous = xr::StereoHalfIpd();
            if (previous != ipd) {
                xr::SetStereoHalfIpd(ipd);
                Log("camera: stereo half-ipd=%.2f cm", ipd);
            }
        }
        const uintptr_t target = ReadHexFile(targetPath);
        const float yaw = ReadFloatFile(yawPath);
        const float pitch = ReadFloatFile(pitchPath);
        // steady_render.txt (SteadyRender.h, docs/STEADY-RENDER.md): the game's cutscene
        // quality boost stays off in Jin's eyes, and in a big story battle the two distance
        // boosts below are capped ("<shadow> <grass>", 1 is the game's own).
        // no_steady_render.txt turns it off.
        steady::Caps steadyCaps;
        bool steadyBig = false;
        {
            const bool on = GetFileAttributesW((g_dir + L"steady_render.txt").c_str()) !=
                                INVALID_FILE_ATTRIBUTES &&
                            GetFileAttributesW((g_dir + L"no_steady_render.txt").c_str()) ==
                                INVALID_FILE_ATTRIBUTES;
            if (on) {
                float caps[2] = {0.0f, 0.0f};
                std::ifstream file(g_dir + L"steady_render.txt");
                file >> caps[0] >> caps[1];
                steadyCaps.shadow = steady::ValidCap(caps[0], steady::kBigShadowCap);
                steadyCaps.grass = steady::ValidCap(caps[1], steady::kBigGrassCap);
            }
            steadyBig = on && enemies::HordeBigBattle();
            static bool said = false;
            static bool lastBig = false;
            static float lastCaps[2] = {0.0f, 0.0f};
            static uint64_t lastWrites = 0;
            static uint64_t lastLog = 0;
            if (g_steadyOn.exchange(on) != on || !said || lastCaps[0] != steadyCaps.shadow ||
                lastCaps[1] != steadyCaps.grass) {
                said = true;
                lastCaps[0] = steadyCaps.shadow;
                lastCaps[1] = steadyCaps.grass;
                Log("steady: %s (hook %d); big battle caps: shadows %.2f, grass %.2f",
                    on ? "ON" : "off", g_steadyHook ? 1 : 0, steadyCaps.shadow, steadyCaps.grass);
            }
            if (steadyBig != lastBig) {
                lastBig = steadyBig;
                Log("steady: %s", steadyBig ? "a big battle: the shadow and grass distances capped"
                                            : "no big battle: the distances as set");
            }
            const uint64_t writes = g_steadyWrites.load(std::memory_order_relaxed);
            const uint64_t now = GetTickCount64();
            if (writes != lastWrites && now - lastLog >= 5000) {
                lastLog = now;
                lastWrites = writes;
                const uint32_t mask = g_steadyMask.exchange(0);
                char names[256] = "";
                int at = 0;
                for (int i = 0; i < steady::kPinCount && at >= 0 && at < 200; ++i) {
                    if (mask & (1u << i)) {
                        const char* name = SteadyName(steady::kPins[i].id);
                        at += std::snprintf(names + at, sizeof(names) - at, " %s",
                                            *name ? name : "?");
                    }
                }
                Log("steady: gameplay quality in Jin's eyes: %llu of %llu blends forced, %llu "
                    "values written in all, %llu not as expected; lately:%s",
                    static_cast<unsigned long long>(g_steadyForced.load()),
                    static_cast<unsigned long long>(g_steadyBlends.load()),
                    static_cast<unsigned long long>(writes),
                    static_cast<unsigned long long>(g_steadySkips.load()), names);
            }
        }
        // grass_detail.txt: how many times further the detailed blades reach (1 to 4).
        // 1 is the game's own. Without a number, the default is used. Capped in a big battle
        // (steady_render.txt, above).
        {
            float scale = 0.0f;
            std::ifstream file(g_dir + L"grass_detail.txt");
            if (!(file >> scale)) {
                scale = grass::kDefaultScale;
            }
            scale = grass::ValidScale(
                steady::CapScale(grass::ValidScale(scale), steadyBig, steadyCaps.grass));
            const float old = g_grassScale.exchange(scale);
            if (old != scale) {
                Log("grass: scale=%.2f (hooks %d), and %llu tile and %llu draw calls at %.2f",
                    scale, g_grassTileHook && g_grassDrawHook ? 1 : 0,
                    static_cast<unsigned long long>(g_grassTileCalls.exchange(0)),
                    static_cast<unsigned long long>(g_grassDrawCalls.exchange(0)), old);
            }
        }
        // sword_curve.txt: the radius of the blade's curve in cm, and then how far from the
        // guard it is level. A radius of 0 is straight, and a negative one bends the other
        // way. Without them, the defaults are used.
        {
            float radius = nativedraw::kCurve, level = nativedraw::kLevel;
            std::ifstream file(g_dir + L"sword_curve.txt");
            if (!(file >> radius)) {
                radius = nativedraw::kCurve;
            }
            if (!(file >> level)) {
                level = nativedraw::kLevel;
            }
            radius = nativedraw::ValidCurve(radius);
            level = nativedraw::ValidLevel(level);
            const float oldLevel = g_swordLevel.exchange(level);
            if (g_swordCurve.exchange(radius) != radius || oldLevel != level) {
                Log("draw: blade curve %.0f cm, level at %.0f cm", radius, level);
            }
        }
        // sword_weight.txt: 0 (off) to 2. Without a number, it is 1.
        {
            float weight = 1.0f;
            std::ifstream file(g_dir + L"sword_weight.txt");
            if (!(file >> weight)) {
                weight = 1.0f;
            }
            weight = nativeweight::ValidWeight(weight);
            if (g_swordWeight.exchange(weight) != weight) {
                Log("weight: %.2f", weight);
            }
        }
        // no_block_effects.txt: no sparks, and no push, when the blade meets an attack.
        g_blockEffects.store(GetFileAttributesW((g_dir + L"no_block_effects.txt").c_str()) ==
                                 INVALID_FILE_ATTRIBUTES,
                             std::memory_order_relaxed);
        // sparks.txt: sparks wherever the blade meets something solid (ContactSparks.h).
        blockhit::SetContactSparks(GetFileAttributesW((g_dir + L"sparks.txt").c_str()) !=
                                   INVALID_FILE_ATTRIBUTES);
        // eye_tag.txt: which eye each window image is, in its corner (recordings, AER).
        capture::SetEyeTag(GetFileAttributesW((g_dir + L"eye_tag.txt").c_str()) !=
                           INVALID_FILE_ATTRIBUTES);
        // controller_overlay.txt: the Touch controllers in the window's lower corners, with
        // what is pressed (recordings; render/ControllerOverlay.h).
        capture::SetControllerOverlay(GetFileAttributesW((g_dir + L"controller_overlay.txt").c_str()) !=
                                      INVALID_FILE_ATTRIBUTES);
        // window_sparks.txt: the sparks are in the window too, for recordings.
        capture::SetWindowSparks(GetFileAttributesW((g_dir + L"window_sparks.txt").c_str()) !=
                                 INVALID_FILE_ATTRIBUTES);
        // bow_bend.txt: the hand's pull poses the bow's skeleton (the game's draw otherwise).
        const bool bowBend = GetFileAttributesW((g_dir + L"bow_bend.txt").c_str()) !=
                             INVALID_FILE_ATTRIBUTES;
        if (g_bowBend.exchange(bowBend) != bowBend) {
            Log("bow: %s", bowBend ? "the hand's pull poses the bow (bow_bend.txt)"
                                   : "the game's own draw plays the bow");
        }
        // no_gadget_meshes.txt hides the torso gadgets' meshes.
        const bool meshesOn = GetFileAttributesW((g_dir + L"no_gadget_meshes.txt").c_str()) ==
                              INVALID_FILE_ATTRIBUTES;
        if (g_gadgetMeshes.exchange(meshesOn) != meshesOn) {
            Log("gadget meshes: turned %s by the player", meshesOn ? "on" : "off");
        }
        // no_highlight.txt never lights up the scabbard.
        const bool highlightOn = GetFileAttributesW((g_dir + L"no_highlight.txt").c_str()) ==
                                 INVALID_FILE_ATTRIBUTES;
        if (g_highlight.exchange(highlightOn) != highlightOn) {
            Log("highlight: turned %s by the player", highlightOn ? "on" : "off");
        }
        // no_sword_turn.txt keeps the sword and scabbard the way the game has them.
        const bool halfTurn = GetFileAttributesW((g_dir + L"no_sword_turn.txt").c_str()) ==
                            INVALID_FILE_ATTRIBUTES;
        if (g_swordTurn.exchange(halfTurn) != halfTurn) {
            Log("draw: the sword and scabbard are %s", halfTurn ? "turned half way" : "the game's way");
        }
        // force_pull_speed.txt: cm/s, from 20 to 1000. Without one, the default is used.
        {
            const float speed =
                nativedrop::ValidPullSpeed(ReadFloatFile(g_dir + L"force_pull_speed.txt"));
            if (g_pullSpeed.exchange(speed) != speed) {
                Log("drop: force pull at %.0f cm/s", speed);
            }
        }
        // auto_center.txt: <foot start deg> <foot wait s>, how far and how long the player
        // looks away, standing, before Jin's body turns to the view. Any number left out,
        // or out of range, keeps its default.
        {
            float value[2] = {nativeturn::kStandStart * 57.2957795f, nativeturn::kStandWait};
            std::ifstream file(g_dir + L"auto_center.txt");
            float read = 0.0f;
            for (int i = 0; i < 2 && file >> read; ++i) {
                if (i == 0 ? nativeturn::ValidStandStart(read) : nativeturn::ValidStandWait(read)) {
                    value[i] = read;
                }
            }
            const float start = value[0] / 57.2957795f;
            const bool changed = (g_standStart.exchange(start) != start) |
                                 (g_standWait.exchange(value[1]) != value[1]);
            if (changed) {
                Log("turn: standing body turn from %.0f deg after %.2f s", value[0], value[1]);
            }
        }
        // ride_camera.txt: <height time s> <cull radius cm>. Any number left out, or out of
        // range, keeps its default; 0 turns either off.
        {
            float value[2] = {cameramath::RideHeight::kTime, nearcull::kRadius};
            std::ifstream file(g_dir + L"ride_camera.txt");
            float read = 0.0f;
            for (int i = 0; i < 2 && file >> read; ++i) {
                if (i == 0 ? cameramath::ValidRideTime(read) : nearcull::ValidRadius(read)) {
                    value[i] = read;
                }
            }
            const bool changed = (g_rideTime.exchange(value[0]) != value[0]) |
                                 (g_cullRadius.exchange(value[1]) != value[1]);
            if (changed) {
                Log("ride: eye height smoothed over %.2f s, parts within %.0f cm of the eye "
                    "hidden",
                    value[0], value[1]);
            }
        }
        // shadow_distance.txt: how many times further the sun's shadows reach (0.5 to 4).
        // 1 is the game's own. Without a number, the default is used.
        {
            static shadows::Distance distance;
            static float lastScale = 0.0f;
            static float lastBase = 0.0f;
            static bool wroteLast = false;
            const uintptr_t address =
                reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)) + shadows::kDistanceOffset;
            float scale = 0.0f;
            std::ifstream file(g_dir + L"shadow_distance.txt");
            if (!(file >> scale)) {
                scale = shadows::kDefaultScale;
            }
            scale = steady::CapScale(scale, steadyBig, steadyCaps.shadow);  // steady_render.txt
            float now = 0.0f;
            if (ReadFloats(address, &now, 1)) {
                const float want = distance.Update(now, scale);
                const bool wrote = want != now && WriteFloat(address, want);
                // Each new scale or game value, or a failed write, but not every poll.
                if (scale != lastScale || (scale != 0.0f && distance.base() != lastBase) ||
                    (want != now && !wrote && wroteLast)) {
                    Log("shadows: scale=%.2f, game %.0f cm, was %.0f, now %.0f%s", scale,
                        distance.base(), now, want, want != now && !wrote ? " (FAILED)" : "");
                    lastScale = scale;
                    lastBase = distance.base();
                }
                wroteLast = wrote;
            }
        }
        // camera_legacy.txt: the old camera pieces, untouched (EyeAnchor.h Route). Without it
        // the eye anchor places the view (docs/EYE-ANCHOR.md).
        {
            const bool legacy =
                eyeanchor::Route(GetFileAttributesW((g_dir + L"camera_legacy.txt").c_str()) !=
                                 INVALID_FILE_ATTRIBUTES) == eyeanchor::Path::Legacy;
            static bool said = false;
            if (g_cameraLegacy.exchange(legacy) != legacy || !said) {
                said = true;
                Log("anchor: the camera is the %s",
                    eyeanchor::PathName(legacy ? eyeanchor::Path::Legacy : eyeanchor::Path::Anchor));
            }
            // eye_sphere_hide.txt: only what of his head reaches into the anchor's sphere is
            // hidden, not the whole head. Not with camera_legacy.txt.
            const bool sphere = GetFileAttributesW((g_dir + L"eye_sphere_hide.txt").c_str()) !=
                                INVALID_FILE_ATTRIBUTES;
            if (g_sphereHide.exchange(sphere) != sphere) {
                Log("anchor: %s", sphere ? "only the head joints in the sphere are hidden"
                                         : "the whole head is hidden");
            }
            // eye_anchor.txt: "<crouch time s> <crouch drop cm> <sphere radius cm> <margin cm>".
            std::string text;
            {
                std::ifstream file(g_dir + L"eye_anchor.txt");
                std::getline(file, text);
            }
            const eyeanchor::Settings settings = eyeanchor::ParseSettings(text.c_str());
            bool changed = false;
            {
                std::lock_guard lock(g_anchorSettingsMutex);
                changed = std::memcmp(&g_anchorSettings, &settings, sizeof(settings)) != 0;
                g_anchorSettings = settings;
            }
            if (changed) {
                Log("anchor: crouch eased over %.2f s, down to %.0f cm under standing; sphere "
                    "%.0f cm, margin %.0f cm",
                    settings.crouchTime, settings.crouchDrop, settings.radius, settings.margin);
            }
        }
        // sneak.txt: the crouch keeper's numbers (game/Sneak.h, docs/SNEAK.md). On without it.
        {
            std::string text;
            {
                std::ifstream file(g_dir + L"sneak.txt");
                text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
            }
            const sneak::Settings settings = sneak::Parse(text);
            bool changed = false;
            {
                std::lock_guard lock(g_sneakMutex);
                changed = std::memcmp(&g_sneak, &settings, sizeof(settings)) != 0 || !g_sneakSaid;
                g_sneak = settings;
                g_sneakSaid = true;
            }
            sneak::SetNotice(settings.notice);
            if (changed) {
                Log("sneak: keep=%d body=%d body_drop=%.0f cm notice=%.2f (the rate the enemies' "
                    "awareness of Jin fills, times notice while he is crouched)",
                    settings.keep ? 1 : 0, settings.body ? 1 : 0, settings.bodyDrop,
                    settings.notice);
            }
        }
        // lean_body.txt: the spine lean's limit, fade and ease, and the eye's guard
        // (game/LeanBody.h, docs/LEAN-AND-BODY.md). On without it.
        {
            std::string text;
            {
                std::ifstream file(g_dir + L"lean_body.txt");
                text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
            }
            const leanbody::Settings settings = leanbody::Parse(text);
            static bool said = false;
            bool changed = false;
            {
                std::lock_guard lock(g_leanBodyMutex);
                changed = std::memcmp(&g_leanBody, &settings, sizeof(settings)) != 0 || !said;
                g_leanBody = settings;
                said = true;
            }
            if (changed) {
                Log("lean: %s; the lean up to %.0f cm, all of it under %.0f cm/s and none over "
                    "%.0f, eased over %.2f s; the eye's guard %s (back %.0f cm, side %.0f cm, low %.0f "
                    "cm); the eye's floor %s (%.0f cm over his neck base, ramp %.0f, forward %.0f "
                    "cm)",
                    settings.on ? "ON" : "OFF (as before)", settings.maxLean, settings.fadeStart,
                    settings.fadeEnd, settings.ease, settings.on && settings.guard ? "on" : "off",
                    settings.guardBack, settings.guardSide, settings.guardLow,
                    settings.on && settings.eyeFloor > 0.0f ? "on" : "off", settings.eyeFloor,
                    settings.eyeRamp, settings.eyeForward);
            }
        }
        // anchor_bubble.txt: the view rigidly on Jin's neck base, the player's neck in a bubble
        // round it (game/AnchorBubble.h, docs/CAMERA-ANCHOR.md). On without it.
        {
            std::string text;
            {
                std::ifstream file(g_dir + L"anchor_bubble.txt");
                text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
            }
            const anchorbubble::Settings settings = anchorbubble::Parse(text);
            static bool said = false;
            bool changed = false;
            {
                std::lock_guard lock(g_bubbleMutex);
                changed = std::memcmp(&g_bubble, &settings, sizeof(settings)) != 0 || !said;
                g_bubble = settings;
                said = true;
            }
            if (changed) {
                Log("anchor: bubble %s%s: joint %d, the eye %.0f cm in front of it and %.0f over "
                    "(looking level), never under %.0f cm over it (eased in from %.0f); the "
                    "player's neck free %.0f forward, %.0f back, %.0f to "
                    "the sides, %.0f up, %.0f down (cm; across the floor no more than the lead "
                    "with strict room scale), the last %.0f cushioned; handover %.2f "
                    "s; near_hide %.0f cm; the near plane looking down: %s; the guard, the floor "
                    "and the auto-centre %s on foot",
                    settings.on ? "ON" : "OFF (today's camera)",
                    text.empty() ? " (the defaults)" : " (anchor_bubble.txt)", settings.joint,
                    settings.eyeForward, settings.eyeUp, settings.eyeFloor,
                    settings.eyeFloor + settings.eyeRamp, settings.forward, settings.back,
                    settings.side, settings.up, settings.down, settings.soft, settings.handover,
                    settings.nearHide,
                    settings.downCull ? "view_near.txt's down_cull" : "near_cull, not grown",
                    settings.on ? "replaced" : "as before");
            }
        }
        // collar.txt: the cap over Jin's neck opening while his head is hidden
        // (game/CollarCap.h, docs/LEAN-AND-BODY.md). On without it.
        {
            std::string text;
            {
                std::ifstream file(g_dir + L"collar.txt");
                text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
            }
            const collarcap::Settings settings = collarcap::Parse(text);
            static bool said = false;
            bool changed = false;
            {
                std::lock_guard lock(g_collarMutex);
                changed = std::memcmp(&g_collar, &settings, sizeof(settings)) != 0 || !said;
                g_collar = settings;
                said = true;
            }
            if (changed) {
                Log("collar: the cap over Jin's neck opening %s (radius %.1f cm, half height "
                    "%.1f cm, %.1f cm up, %.1f cm forward of joint 12; collar.txt)",
                    settings.on ? "ON" : "OFF (as before)", settings.radius, settings.height,
                    settings.up, settings.forward);
            }
        }
        // body_cull.txt: the view cone instead of hiding his whole head (game/BodyCull.h,
        // docs/BODY-CULL-PLAN.md). Off without it.
        {
            bodycull::Settings settings;  // off
            {
                std::ifstream file(g_dir + L"body_cull.txt");
                if (file) {
                    std::string text;
                    text.assign(std::istreambuf_iterator<char>(file),
                                std::istreambuf_iterator<char>());
                    settings = bodycull::Parse(text);
                }
            }
            static bool said = false;
            bool changed = false;
            {
                std::lock_guard lock(g_bodyCullMutex);
                changed = std::memcmp(&g_bodyCull, &settings, sizeof(settings)) != 0 || !said;
                g_bodyCull = settings;
                said = true;
            }
            if (changed) {
                Log("bodycull: %s (cone %.0f deg, %.0f cm, past the near plane %.1f cm, parts "
                    "%.0f cm, shown again %.0f cm further; %d joint sets; body_cull.txt)",
                    settings.on ? "ON: his head shown, only what is in the view cone hidden"
                                : "OFF: his whole head hidden (as before)",
                    settings.angle, settings.length, settings.nearCm, settings.part,
                    settings.showMore, settings.sets);
            }
        }
        // eye_offset.txt: "<forward> <up>" in cm from the head joint to the eyes.
        {
            float eyeForward = 0.0f;
            float eyeUp = 8.0f;
            std::ifstream file(g_dir + L"eye_offset.txt");
            float a = 0.0f, b = 0.0f;
            if (file >> a >> b && std::fabs(a) <= 50.0f && std::fabs(b) <= 50.0f) {
                eyeForward = a;
                eyeUp = b;
            }
            const float oldForward = g_eyeForward.exchange(eyeForward);
            const float oldUp = g_eyeUp.exchange(eyeUp);
            if (oldForward != eyeForward || oldUp != eyeUp) {
                Log("camlock: eye offset forward=%.1f up=%.1f cm", eyeForward, eyeUp);
            }
        }
        // anchors.txt holds the hilt with the game's own grip.
        const bool anchors = GetFileAttributesW((g_dir + L"anchors.txt").c_str()) !=
                             INVALID_FILE_ATTRIBUTES;
        if (g_anchors.exchange(anchors) != anchors) {
            Log("anchor: the hilt %s", anchors ? "ON" : "off");
        }
        // no_rein_anchors.txt leaves his hands with the controllers on the reins.
        const bool reinAnchors = GetFileAttributesW((g_dir + L"no_rein_anchors.txt").c_str()) ==
                                 INVALID_FILE_ATTRIBUTES;
        if (g_reinAnchors.exchange(reinAnchors) != reinAnchors) {
            Log("reins: his hands on the reins %s", reinAnchors ? "ON (when reins.txt holds them)"
                                                               : "off (no_rein_anchors.txt)");
        }
        // no_reins_follow_hands.txt puts his hands back on the saddle's rein ends; without it
        // his hands stay with the player's and the reins follow them (ReinFollow.h).
        const bool reinsFollow =
            GetFileAttributesW((g_dir + L"no_reins_follow_hands.txt").c_str()) ==
            INVALID_FILE_ATTRIBUTES;
        if (g_reinsFollow.exchange(reinsFollow) != reinsFollow) {
            Log("reins: %s", reinsFollow
                                 ? "the reins follow his hands (ON)"
                                 : "his hands go onto the saddle's rein ends "
                                   "(no_reins_follow_hands.txt)");
        }
        // rein_bisect.txt lifts candidate joints in turn, to see which carry the rein.
        const bool bisect = GetFileAttributesW((g_dir + L"rein_bisect.txt").c_str()) !=
                            INVALID_FILE_ATTRIBUTES;
        if (g_reinBisect.exchange(bisect) != bisect) {
            Log("rein bisect: %s", bisect ? "ON (one group lifted 25 cm at a time, 4 s each)" : "off");
        }
        // rein_attach_probe.txt: what holds the rein's hand end (ReinAttachProbe.h).
        PollReinAttachProbe();
        // open_hand.txt opens his empty hands.
        const bool openHand = GetFileAttributesW((g_dir + L"open_hand.txt").c_str()) !=
                              INVALID_FILE_ATTRIBUTES;
        if (g_openHand.exchange(openHand) != openHand) {
            Log("fingers: open hands %s", openHand ? "ON" : "off");
        }
        // fingers.txt bends his fingers round the hilt, surfaces and each other.
        const bool fingersOn = GetFileAttributesW((g_dir + L"fingers.txt").c_str()) !=
                               INVALID_FILE_ATTRIBUTES;
        if (g_fingers.exchange(fingersOn) != fingersOn) {
            Log("fingers: %s", fingersOn ? "ON" : "off");
        }
        g_touchHaptics.store(GetFileAttributesW((g_dir + L"no_touch_haptics.txt").c_str()) ==
                                 INVALID_FILE_ATTRIBUTES,
                             std::memory_order_relaxed);
        // haptics.txt: the combat haptics' words (xr/Haptics.h, docs/HAPTICS.md). No file:
        // all on at 1.
        {
            std::string text;
            std::ifstream file(g_dir + L"haptics.txt");
            if (file) {
                text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
            }
            xr::SetHaptics(haptics::Parse(text));
        }
        // physical_blocks.txt makes the real blade block.
        blockhit::SetOn(GetFileAttributesW((g_dir + L"physical_blocks.txt").c_str()) !=
                        INVALID_FILE_ATTRIBUTES);
        // real_hits.txt makes real swings hit enemies.
        realhit::SetGuards(GetFileAttributesW((g_dir + L"enemy_guards.txt").c_str()) !=
                           INVALID_FILE_ATTRIBUTES);
        realhit::SetFinishers(GetFileAttributesW((g_dir + L"finishers.txt").c_str()) !=
                              INVALID_FILE_ATTRIBUTES);
        // finisher_old_feel.txt: the mod keeps turning and centring his body in the game's
        // moves, with the old blend and timing (RealHit.h SetMoveFeel).
        realhit::SetMoveFeel(GetFileAttributesW((g_dir + L"finisher_old_feel.txt").c_str()) ==
                             INVALID_FILE_ATTRIBUTES);
        // guard_break.txt: swings that an enemy's guard stops wear it down, and break it.
        realhit::SetGuardBreak(GetFileAttributesW((g_dir + L"guard_break.txt").c_str()) !=
                               INVALID_FILE_ATTRIBUTES);
        roommove::SetPace(GetFileAttributesW((g_dir + L"combat_pace.txt").c_str()) !=
                          INVALID_FILE_ATTRIBUTES);
        realhit::SetDamageByHit(GetFileAttributesW((g_dir + L"damage_by_hit.txt").c_str()) !=
                                INVALID_FILE_ATTRIBUTES);
        // damage_power.txt: on without it, `off` in it turns it off, and its words tune it
        // (DamagePower.h): real hits do the game's MeleeDamage by power and body part.
        {
            std::ifstream file(g_dir + L"damage_power.txt");
            const bool exists = static_cast<bool>(file);
            std::string text;
            if (exists) {
                text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
                if (text.size() > 4096) {
                    text.resize(4096);
                }
            }
            damagepower::SetFile(exists, text);
        }
        // dismember.txt: on without it (the probe and the cut, following the game's Blood
        // option), `off` or `probe` in it, and its words tune it (Dismember.h).
        {
            std::ifstream file(g_dir + L"dismember.txt");
            const bool exists = static_cast<bool>(file);
            std::string text;
            if (exists) {
                text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
                if (text.size() > 4096) {
                    text.resize(4096);
                }
            }
            dismember::SetFile(exists, text);
        }
        // death_probe.txt (off without it) and death_anims.txt (on without it): deaths traced,
        // and the mod's killing hits with the blade's real speed (DeathProbe.h).
        for (const bool anims : {false, true}) {
            std::ifstream file(g_dir + (anims ? L"death_anims.txt" : L"death_probe.txt"));
            const bool exists = static_cast<bool>(file);
            std::string text;
            if (exists) {
                text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
                if (text.size() > 4096) {
                    text.resize(4096);
                }
            }
            if (anims) {
                deathprobe::SetAnimsFile(exists, text);
            } else {
                deathprobe::SetFile(exists, text);
            }
        }
        // blood.txt: on without it (x2.5, only with the game's Blood option on), `off` or
        // `blood <x>` in it (Blood.h).
        {
            std::ifstream file(g_dir + L"blood.txt");
            const bool exists = static_cast<bool>(file);
            std::string text;
            if (exists) {
                text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
                if (text.size() > 4096) {
                    text.resize(4096);
                }
            }
            blood::SetFile(exists, text);
        }
        // gash.txt: on without it (blood spots along a blade's cut, only with the game's Blood
        // option on), `off` or `probe` in it (Gash.h).
        {
            std::ifstream file(g_dir + L"gash.txt");
            const bool exists = static_cast<bool>(file);
            std::string text;
            if (exists) {
                text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
                if (text.size() > 4096) {
                    text.resize(4096);
                }
            }
            gash::SetFile(exists, text);
        }
        // Jin's hair, mask and helmet left out of the view only, his shadow keeping them, and
        // the read-only probe (HeadwearGame.h): the launcher's three files, headwear.txt and
        // headwear_probe.txt.
        headwear::Poll(g_dir);
        // no_arrow_assist.txt: no help toward an enemy near the arrow's line (ArrowAssist.h).
        {
            const bool assist =
                GetFileAttributesW((g_dir + L"no_arrow_assist.txt").c_str()) ==
                INVALID_FILE_ATTRIBUTES;
            if (assist != g_arrowAssist.exchange(assist, std::memory_order_relaxed)) {
                Log("bow: arrow aim help %s", assist ? "ON (ArrowAssist.h)"
                                                     : "off (no_arrow_assist.txt)");
            }
        }
        // no_heavy_swing.txt: every swing is the light attack (HeavySwing.h).
        realhit::SetHeavySwings(GetFileAttributesW((g_dir + L"no_heavy_swing.txt").c_str()) ==
                                INVALID_FILE_ATTRIBUTES);
        // prop_hits.txt: real swings break breakable props (PropKind.h, RealHit.h).
        realhit::SetProps(GetFileAttributesW((g_dir + L"prop_hits.txt").c_str()) !=
                          INVALID_FILE_ATTRIBUTES);
        // animal_hits.txt: real swings hit animals too (AnimalKind.h).
        realhit::SetAnimals(GetFileAttributesW((g_dir + L"animal_hits.txt").c_str()) !=
                            INVALID_FILE_ATTRIBUTES);
        // hit_tag.txt: a tag hash in hex for every hit (empty: the one asked before the
        // guard-break branch, 0027FF8070A4ED1C). An experiment toward enemies who guard.
        {
            uint64_t tag = 0;
            std::ifstream file(g_dir + L"hit_tag.txt");
            if (file) {
                std::string text;
                file >> text;
                tag = text.empty() ? 0x0027FF8070A4ED1Cull : std::strtoull(text.c_str(), nullptr, 16);
            }
            realhit::SetExtraTag(tag);
        }
        {
            int react = 1;
            std::ifstream file(g_dir + L"guard_react.txt");
            if (file) {
                file >> react;
            }
            realhit::SetGuardReact(react != 0);
        }
        {
            int kind = -1;
            std::ifstream file(g_dir + L"hit_kind.txt");
            if (file && !(file >> kind)) {
                kind = 9;  // an empty file: the game's own attacks' kind
            }
            realhit::SetHitKind(kind);
        }
        {
            // enemy_dodge.txt: "<chance> <cooldown ms> <rule type> [sidestep]"; empty: 0.6 1500 1
            // (the evade set; the old 4 or 5 still mean 1). The sidestep (2026-12-06) is on
            // unless a fourth number 0 turns it off.
            float chance = 0.6f;
            int cooldown = 1500, ruleType = 1, sidestep = 1;
            std::ifstream file(g_dir + L"enemy_dodge.txt");
            const bool on = static_cast<bool>(file);
            if (on && file >> chance >> cooldown >> ruleType) {
                int value = 1;
                if (file >> value) {
                    sidestep = value;
                }
            }
            enemydodge::Set(on, chance, cooldown, ruleType, sidestep != 0);
        }
        {
            // enemy_defend.txt: real hits count toward the enemies' decision to defend (on with
            // no file; "off", "game" or the most real hits; EnemyDefend.h).
            std::ifstream file(g_dir + L"enemy_defend.txt");
            std::string text;
            if (file) {
                text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
            }
            enemydefend::Set(enemydefend::Parse(text, static_cast<bool>(file)));
        }
        {
            // enemy_block_anim.txt (on with no file) and kage_kill_anim.txt (off with no file):
            // an enemy plays his own Blocked or Kill reaction (EnemyReaction.h).
            std::ifstream block(g_dir + L"enemy_block_anim.txt");
            std::ifstream kill(g_dir + L"kage_kill_anim.txt");
            std::string blockText, killText;
            if (block) {
                blockText.assign(std::istreambuf_iterator<char>(block), std::istreambuf_iterator<char>());
            }
            if (kill) {
                killText.assign(std::istreambuf_iterator<char>(kill), std::istreambuf_iterator<char>());
            }
            enemyreaction::SetSwitches(enemyreaction::ParseBlock(blockText, static_cast<bool>(block)),
                                       enemyreaction::ParseKill(killText, static_cast<bool>(kill)));
        }
        realhit::SetAimTarget(GetFileAttributesW((g_dir + L"aim_target.txt").c_str()) !=
                              INVALID_FILE_ATTRIBUTES);
        realhit::SetPairReact(GetFileAttributesW((g_dir + L"pair_react.txt").c_str()) !=
                              INVALID_FILE_ATTRIBUTES);
        realhit::SetSoloReact(GetFileAttributesW((g_dir + L"react_solo.txt").c_str()) !=
                              INVALID_FILE_ATTRIBUTES);
        realhit::SetBrowse(GetFileAttributesW((g_dir + L"react_browse.txt").c_str()) !=
                           INVALID_FILE_ATTRIBUTES);
        fakeattack::SetOn(GetFileAttributesW((g_dir + L"fake_attack.txt").c_str()) !=
                          INVALID_FILE_ATTRIBUTES);
        fakeattack::SetProbe(GetFileAttributesW((g_dir + L"plan_probe.txt").c_str()) !=
                             INVALID_FILE_ATTRIBUTES);
        fakeattack::SetGuard(GetFileAttributesW((g_dir + L"fake_guard.txt").c_str()) !=
                             INVALID_FILE_ATTRIBUTES);
        fakeattack::SetEvents(GetFileAttributesW((g_dir + L"fake_events.txt").c_str()) !=
                              INVALID_FILE_ATTRIBUTES);
        // combat_trace.txt: the combat arbiter's 'body:' trace with no limit (CombatArbiter.h).
        arbiter::SetTrace(GetFileAttributesW((g_dir + L"combat_trace.txt").c_str()) !=
                          INVALID_FILE_ATTRIBUTES);
        standoff::SetOn(GetFileAttributesW((g_dir + L"standoff_probe.txt").c_str()) !=
                        INVALID_FILE_ATTRIBUTES);
        // blade_wipe.txt: wiping the blade with the left hand (BladeWipe.h). Its words ("none",
        // "stow" or "gesture", "drift <cm>", "done <0-1>", "rate <x>", "hold <ms>", "stick <ms>",
        // "follow <ms>", "right <0-1>", "left <0-1>", "probe") may be on any line.
        {
            std::ifstream file(g_dir + L"blade_wipe.txt");
            const bool exists = static_cast<bool>(file);
            std::string text;
            if (exists) {
                text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
                if (text.size() > 4096) {
                    text.resize(4096);
                }
            }
            const bladewipe::Config wipe = bladewipe::Parse(exists, text);
            std::lock_guard settings(g_wipeMutex);
            const bladewipe::Config& was = g_wipeConfig;
            if (wipe.on != was.on || wipe.trigger != was.trigger || wipe.followMs != was.followMs ||
                wipe.right != was.right || wipe.left != was.left || wipe.probe != was.probe ||
                wipe.drift != was.drift || wipe.done != was.done || wipe.rate != was.rate ||
                wipe.holdMs != was.holdMs ||
                wipe.stickMs != was.stickMs) {
                if (wipe.on) {
                    Log("wipe: blade_wipe.txt ON: the free hand's trigger pinches; lets go %.0f "
                        "cm off the blade, a stroke ends at %.0f%% of the blade (%.1f cm along) "
                        "and takes up to %.0f%% of the blood; the game's clean %s (held %u ms, the stick "
                        "from %u ms), followed for at most %u ms, the sword arm up to %.0f%% and "
                        "the left arm up to %.0f%% the game's%s",
                        wipe.drift, wipe.done * 100.0f, bladewipe::DoneAt(wipe), wipe.rate * 100.0f,
                        bladewipe::TriggerName(wipe.trigger), wipe.holdMs, wipe.stickMs,
                        wipe.followMs, wipe.right * 100.0f, wipe.left * 100.0f,
                        wipe.probe ? "; probe lines 10 a second" : "");
                } else {
                    Log("wipe: blade_wipe.txt off");
                }
            }
            g_wipeConfig = wipe;
        }
        // scabbard.txt: a held scabbard or sheath blocks and hits (Scabbard.h); on by default.
        {
            std::ifstream file(g_dir + L"scabbard.txt");
            std::string text;
            if (file) {
                text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
                if (text.size() > 4096) {
                    text.resize(4096);
                }
            }
            const scabbard::Config next = scabbard::Parse(text);
            std::lock_guard lock(g_scabbardMutex);
            const scabbard::Config& was = g_scabbardConfig;
            static bool said = false;
            if (!said || was.on != next.on || was.block != next.block || was.hits != next.hits ||
                was.blunt != next.blunt || was.sheath != next.sheath || was.poke != next.poke ||
                was.speed != next.speed) {
                Log("scabbard: a held scabbard %s: blocks %s, hits %s (the katana's scabbard "
                    "%.2f, the tanto's sheath %.2f of the katana's damage, a poke %.2f), from "
                    "%.0f cm/s", next.on ? "is a weapon" : "is no weapon (off)",
                    scabbard::Blocks(next) ? "ON" : "off", scabbard::Hits(next) ? "ON" : "off",
                    next.blunt, next.sheath, next.poke, next.speed);
                said = true;
            }
            g_scabbardConfig = next;
        }
        // tanto.txt: the tanto by hand and its assassinations (Tanto.h, docs/TANTO.md). Its
        // words ("reach 12", "neck 20", "damage 0.5", ...) may be on any line.
        {
            std::ifstream file(g_dir + L"tanto.txt");
            const bool exists = static_cast<bool>(file);
            std::string text;
            if (exists) {
                text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
                if (text.size() > 4096) {
                    text.resize(4096);
                }
            }
            const tanto::Config next = tanto::Parse(exists, text);
            {
                // dual_wield.txt (DualWield.h, docs/DUAL-WIELD.md): no file is ON with the
                // defaults; `off` turns it all off.
                std::ifstream dual(g_dir + L"dual_wield.txt");
                std::string words;
                if (dual) {
                    words.assign(std::istreambuf_iterator<char>(dual), std::istreambuf_iterator<char>());
                    if (words.size() > 2048) {
                        words.resize(2048);
                    }
                }
                const dualwield::Config d = dualwield::Parse(static_cast<bool>(dual), words);
                static bool dualSaid = false;
                std::lock_guard lock(g_dualMutex);
                const dualwield::Config& was = g_dualConfig;
                if (!dualSaid || was.on != d.on || was.gripChoice != d.gripChoice ||
                    was.left != d.left || was.toss != d.toss || was.gripAxis != d.gripAxis ||
                    was.pass != d.pass || was.catchReach != d.catchReach ||
                    was.catchTime != d.catchTime) {
                    char text[320];
                    dualwield::Describe(d, text, sizeof(text));
                    Log("dual: dual_wield.txt %s", text);
                    dualSaid = true;
                }
                g_dualConfig = d;
            }
            {
                // grab_prefer.txt: the grabs' weights (GrabChoice.h), a development knob.
                std::ifstream prefer(g_dir + L"grab_prefer.txt");
                std::string words;
                if (prefer) {
                    words.assign(std::istreambuf_iterator<char>(prefer), std::istreambuf_iterator<char>());
                    if (words.size() > 1024) {
                        words.resize(1024);
                    }
                }
                const grab::Weights w = grab::ParseWeights(words);
                std::lock_guard lock(g_grabMutex);
                const grab::Weights& was = g_grabWeights;
                if (was.distance != w.distance || was.palm != w.palm || was.crouch != w.crouch ||
                    was.priority != w.priority || was.margin != w.margin) {
                    Log("grab: by nearness %.2f and the palm's way %.2f, crouching %.2f, the old "
                        "order %.2f, ambiguous within %.2f%s", w.distance, w.palm, w.crouch,
                        w.priority, w.margin, w.palm > 0.0f ? "" : " (the palm's way OFF)");
                }
                g_grabWeights = w;
            }
            {
                // grab_system.txt (Grab.h, docs/GRAB-SYSTEM.md): the shadow and the selection.
                std::ifstream file(g_dir + L"grab_system.txt");
                std::string words;
                if (file) {
                    words.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
                    if (words.size() > 2048) {
                        words.resize(2048);
                    }
                }
                const grabsys::Config c = grabsys::Parse(static_cast<bool>(file), words);
                static bool said = false;
                std::lock_guard lock(g_grabSysMutex);
                const grabsys::Config& was = g_grabSysConfig;
                const grabsys::Weights& a = was.weights;
                const grabsys::Weights& b = c.weights;
                const grabsys::Reaches& p = was.reaches;
                const grabsys::Reaches& q = c.reaches;
                if (!said || was.select != c.select || was.shadow != c.shadow ||
                    a.distance != b.distance || a.along != b.along || a.facing != b.facing ||
                    a.priority != b.priority || a.margin != b.margin || a.exit != b.exit ||
                    a.dwellMs != b.dwellMs || a.fastCmS != b.fastCmS || a.across != b.across ||
                    p.hilt != q.hilt || p.mouth != q.mouth || p.tanto != q.tanto ||
                    p.sheath != q.sheath || p.bow != q.bow || p.quiver != q.quiver ||
                    p.gadget != q.gadget) {
                    Log("grab system: selection %s, shadow %s; score: distance %.2f, along %.2f, "
                        "facing %.2f, priority %.2f; hover: margin %.2f, exit %.2f, dwell %u ms, "
                        "fast %.0f cm/s; across %.2f; reaches (cm from the palm): hilt %.0f, mouth "
                        "%.0f, tanto %.0f, sheath %.0f, bow %.0f, quiver %.0f, gadget %.0f%s",
                        c.select ? "ON (the press takes only the hovered handle)" : "off",
                        c.shadow ? "on" : "off", b.distance, b.along, b.facing, b.priority,
                        b.margin, b.exit, b.dwellMs, b.fastCmS, b.across, q.hilt, q.mouth, q.tanto,
                        q.sheath, q.bow, q.quiver, q.gadget,
                        c.exists ? "" : " (no grab_system.txt: the defaults)");
                    said = true;
                }
                g_grabSysConfig = c;
                g_grabSelect.store(c.select, std::memory_order_relaxed);
            }
            bool changed = false;
            {
                std::lock_guard lock(g_tantoMutex);
                const tanto::Config& was = g_tantoConfig;
                changed = was.on != next.on || was.reach != next.reach || was.neck != next.neck ||
                          was.damage != next.damage || was.crouch != next.crouch ||
                          was.grip != next.grip || was.button != next.button ||
                          was.attach != next.attach || was.assassinate != next.assassinate ||
                          was.weight != next.weight || was.drop != next.drop ||
                          was.spare != next.spare || was.pull != next.pull ||
                          was.pullSpeed != next.pullSpeed || was.aim != next.aim ||
                          was.sheathDrop != next.sheathDrop;
                g_tantoConfig = next;
            }
            if (changed && next.on) {
                Log("tanto: tanto.txt ON: taken within %.0f cm of its handle (the katana first "
                    "unless crouched %.0f cm), hits at %.2f of the katana's and no finishers, "
                    "assassinations %s (its tip within %.0f cm of an unaware neck, button %s)%s; "
                    "the hand %.1f cm toward its guard, weight %.2f of the katana's, let go it "
                    "%s, on joint %u while the katana is out",
                    next.reach, next.crouch, next.damage, next.assassinate ? "ON" : "off",
                    next.neck, tanto::ButtonName(next.button),
                    next.attach ? ", attach (an experiment)" : "", next.grip, next.weight,
                    next.drop ? "falls" : "goes back to its sheath", next.spare);
                if (next.pull) {
                    Log("tanto: force pull ON: from up to %.0f cm by a hand whose fingers point "
                        "within %.0f deg of it (within %.0f cm any grip), at %.2f times the "
                        "katana's speed; its sheath, let go further than %.0f cm from the belt, %s",
                        tanto::kPullFar, next.aim, tanto::kPullNear, next.pullSpeed,
                        next.sheathDrop, next.sheathDrop > 0.0f ? "falls" : "never falls (tethered)");
                } else {
                    Log("tanto: force pull off (nopull): taken from the ground within %.0f cm; its "
                        "sheath, let go further than %.0f cm from the belt, %s",
                        tanto::kPullNear, next.sheathDrop,
                        next.sheathDrop > 0.0f ? "falls" : "never falls (tethered)");
                }
            } else if (changed) {
                Log("tanto: tanto.txt off");
            }
            const bool probe = GetFileAttributesW((g_dir + L"tanto_probe.txt").c_str()) !=
                               INVALID_FILE_ATTRIBUTES;
            if (g_tantoProbe.exchange(probe) != probe) {
                Log("tanto probe: tanto_probe.txt %s", probe ? "ON: Jin's carried things every 2 s"
                                                              : "off");
            }
        }
        // standoffs.txt: standoffs in VR (Standoff.h). Its words ("phases 2 3", "screen",
        // "any") may be on any line, so the whole small file is read.
        {
            std::ifstream file(g_dir + L"standoffs.txt");
            const bool exists = static_cast<bool>(file);
            std::string text;
            if (exists) {
                text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
                if (text.size() > 4096) {
                    text.resize(4096);
                }
            }
            standoff::SetVr(exists, text);
        }
        // mushin.txt: Mushin, the focus (MushinGame.h, docs/MUSHIN.md); its words on any line.
        {
            std::ifstream file(g_dir + L"mushin.txt");
            const bool exists = static_cast<bool>(file);
            std::string text;
            if (exists) {
                text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
                if (text.size() > 4096) {
                    text.resize(4096);
                }
            }
            mushin::SetSettings(exists, text);
            mushin::SetStormSettings(exists, text);  // its "storm" and "bolts" words
        }
        // mushin_wind.txt: the focus's gust of the game's wind and the breath (MushinWind.h);
        // on without it, "off" or its words on any line.
        {
            std::ifstream file(g_dir + L"mushin_wind.txt");
            const bool exists = static_cast<bool>(file);
            std::string text;
            if (exists) {
                text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
                if (text.size() > 4096) {
                    text.resize(4096);
                }
            }
            mushin::SetWindSettings(exists, text);
        }
        // mushin_layers.txt: which systems keep real time in Mushin's focus (MushinLayers.h);
        // the defaults without it (Jin, the wind and the leaves real, the rest slowed).
        {
            std::ifstream file(g_dir + L"mushin_layers.txt");
            const bool exists = static_cast<bool>(file);
            std::string text;
            if (exists) {
                text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
                if (text.size() > 4096) {
                    text.resize(4096);
                }
            }
            mushin::SetLayers(exists, text);
        }
        // movement_probe.txt: one CSV line per move solve of Jin's (MoveSolveGame.h), read only.
        movesolve::SetProbe(GetFileAttributesW((g_dir + L"movement_probe.txt").c_str()) !=
                                INVALID_FILE_ATTRIBUTES,
                            g_dir);
        // kage_kubi.txt: Kage-Kubi, the tanto's blink and cut (KageKubiGame.h,
        // docs/KAGE-KUBI.md). A development switch: on with no file, "off" in it turns it off.
        {
            std::ifstream file(g_dir + L"kage_kubi.txt");
            const bool exists = static_cast<bool>(file);
            std::string text;
            if (exists) {
                text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
                if (text.size() > 4096) {
                    text.resize(4096);
                }
            }
            kagekubi::SetSettings(exists, text);
        }
        // iai.txt: the Iai Flash, a fast draw across the draw line is a cut (IaiGame.h,
        // docs/IAI-FLASH.md). A development switch: on with no file, "off" in it turns it off.
        {
            std::ifstream file(g_dir + L"iai.txt");
            const bool exists = static_cast<bool>(file);
            std::string text;
            if (exists) {
                text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
                if (text.size() > 4096) {
                    text.resize(4096);
                }
            }
            iai::SetSettings(exists, text);
        }
        // chi_homura.txt: Chi-Homura, the blade's life-stealing fire (ChiHomuraGame.h,
        // docs/CHI-HOMURA.md). A development switch: on with no file, "off" in it turns it off.
        {
            std::ifstream file(g_dir + L"chi_homura.txt");
            const bool exists = static_cast<bool>(file);
            std::string text;
            if (exists) {
                text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
                if (text.size() > 4096) {
                    text.resize(4096);
                }
            }
            chihomura::SetSettings(exists, text);
        }
        // Mushin is locked only on a new game: the owner wants it to come after the first
        // mission's flashback teaches the standoff. A new game is told by the intro's big
        // battle (HordeBigBattle, Komoda beach) being fought before any standoff this session;
        // a continue or a load past it never sees that, so Mushin is open from the start.
        {
            static bool locked = false, unlockedForGood = false;
            if (!unlockedForGood && standoff::EverStarted()) {
                unlockedForGood = true;
                if (locked) {
                    locked = false;
                    Log("Mushin: UNLOCKED by the first standoff");
                }
            }
            if (!unlockedForGood && !locked && enemies::HordeBigBattle()) {
                locked = true;
                Log("Mushin: locked (a new game: the intro battle) until Jin's first standoff");
            }
            // The owner, bout 208: Mushin must be there to rely on; the new-game lock is off.
            mushin::SetUnlocked(true);
        }
        // no_guard_cut.txt: real hits no longer cut through enemies' guards (still in Mushin).
        mushin::SetGuardCut(GetFileAttributesW((g_dir + L"no_guard_cut.txt").c_str()) ==
                            INVALID_FILE_ATTRIBUTES);
        realhit::SetOn(GetFileAttributesW((g_dir + L"real_hits.txt").c_str()) !=
                       INVALID_FILE_ATTRIBUTES);
        // more_attackers.txt: "<melee> <archers> <together> <free archers> <crowd>
        // <attacks> <at once> <often> <archer gap> <melee in ranged waves>", each optional. More melee enemies and
        // archers attack at once, archers shoot while the melee enemies attack (off by
        // default: the melee then only wait), archers are not counted in the melee attack
        // slots, melee waves get up to <crowd> attackers and last <attacks> times as many
        // attacks, <at once> of them swing at the same time, each enemy waits 1/<often> as
        // long between attacks, and an arrow wave's archers draw one after another,
        // <archer gap> seconds apart, and the melee attackers keep attacking while a ranged wave
        // runs (<melee in ranged waves>, on unless 0) (MoreAttackers.h).
        {
            std::ifstream file(g_dir + L"more_attackers.txt");
            const bool on = static_cast<bool>(file);
            std::string text;
            if (on) {
                text.assign(std::istreambuf_iterator<char>(file), {});
            }
            attackers::Set(on, attackers::Parse(text.c_str()));
        }
        // more_enemies.txt: "<how often> <how many> <groups>", each optional. The open
        // world's wandering groups and ambushes spawn more often, more of them, and more
        // of each pool at once (MoreEnemies.h).
        {
            std::ifstream file(g_dir + L"more_enemies.txt");
            const bool on = static_cast<bool>(file);
            std::string text;
            if (on) {
                text.assign(std::istreambuf_iterator<char>(file), {});
            }
            enemies::Set(on, enemies::Parse(text.c_str()));
        }
        // intro_horde.txt: "<enemies> <cap> <ratio> <min fps> <min allies> <wave> <gap> <most>
        // <ally harm> <keep>", each optional. In a story battle with samurai allies, such as
        // the intro's beach, the Mongol rosters get more members, in waves, out of view, and
        // the Mongols' hits on the allies do more damage: no ally is added (IntroHorde.h).
        {
            std::ifstream file(g_dir + L"intro_horde.txt");
            const bool on = static_cast<bool>(file);
            std::string text;
            if (on) {
                text.assign(std::istreambuf_iterator<char>(file), {});
            }
            enemies::SetHorde(on, horde::Parse(text.c_str()));
        }
        // parry_timing.txt: <perfect> <soft> <block> seconds before the blades meet.
        {
            float lead[3] = {0.10f, 0.25f, 1.20f};
            std::ifstream file(g_dir + L"parry_timing.txt");
            float in[3];
            if (file >> in[0] >> in[1] >> in[2]) {
                std::memcpy(lead, in, sizeof(lead));
            }
            blockhit::SetParryLeads(lead[0], lead[1], lead[2]);
        }
        // first_person_cameras.txt: camera owners kept in Jin's head (hex offsets).
        {
            uint32_t sites[8] = {};
            std::ifstream file(g_dir + L"first_person_cameras.txt");
            int n = 0;
            std::string word;
            while (n < 8 && file >> word) {
                const uint32_t site = static_cast<uint32_t>(std::strtoul(word.c_str(), nullptr, 16));
                if (site != 0 && site != kWarpReturn) {
                    sites[n++] = site;
                }
            }
            bool changed = false;
            for (int i = 0; i < 8; ++i) {
                changed |= g_firstPersonSites[i].exchange(sites[i]) != sites[i];
            }
            if (changed) {
                Log("camlock: %d more camera owner(s) stay in Jin's head", n);
            }
        }
        // parry_swing.txt: <soft> <perfect> swing speeds, cm/s.
        {
            float in[2] = {blade::kSoftSwing, blade::kPerfectSwing};
            std::ifstream file(g_dir + L"parry_swing.txt");
            float read[2];
            if (file >> read[0] >> read[1]) {
                in[0] = read[0];
                in[1] = read[1];
            }
            blockhit::SetParrySwing(in[0], in[1]);
        }
        // pole_parry.txt: how a pole's thrust is parried, "name value" lines (PoleParry.h);
        // the defaults without it.
        {
            std::ifstream file(g_dir + L"pole_parry.txt");
            std::string text;
            if (file) {
                text.assign(std::istreambuf_iterator<char>(file), {});
            }
            blockhit::SetPoleParry(blade::ParsePoleParry(text));
        }
        // dodge_counter.txt: after a perfect dodge, a swing at an enemy out of reach asks the
        // dash strike (DodgeCounter.h); on without it.
        {
            std::ifstream file(g_dir + L"dodge_counter.txt");
            std::string text;
            if (file) {
                text.assign(std::istreambuf_iterator<char>(file), {});
            }
            realhit::SetDodgeCounter(dodgecounter::Parse(text));
        }
        // recoil.txt: "<strength> <return seconds>" (1 and 0.3 without them). Blocks and
        // parries push the blade and the hand by the weapon, its speed and the guard.
        {
            const bool on = GetFileAttributesW((g_dir + L"recoil.txt").c_str()) !=
                            INVALID_FILE_ATTRIBUTES;
            float strength = 1.0f, settle = recoil::kSettle;
            if (on) {
                std::ifstream file(g_dir + L"recoil.txt");
                float read = 0.0f;
                if (file >> read) {
                    strength = read;
                    if (file >> read) {
                        settle = read;
                    }
                }
            }
            blockhit::SetRecoil(on, strength, settle);
            hitlog::WatchBlocks(on);
        }
        // bow_nock.txt: the nock at the string, the draw's start and full draw, and the game's
        // share of the arms (BowNock.h). "string <cm> brace <cm> span <cm> angle <deg> snap 0|1
        // start <cm> full <cm> margin <cm> anim <0-1>"; no file is the defaults (on). Read
        // first: its start and full are vr_bow.txt's draw.
        bownock::Config nockFile;
        {
            std::string text;
            std::ifstream file(g_dir + L"bow_nock.txt");
            if (file) {
                text.assign(std::istreambuf_iterator<char>(file),
                            std::istreambuf_iterator<char>());
            }
            nockFile = bownock::Parse(text);
        }
        // vr_bow.txt: VR archery (VrBow.h). "<mode 0-3> <aim distance m> <full stick
        // degrees> <invert pitch 0/1> <bow in hand 0/1> <grips 1 / triggers 0> <line 0-3>
        // <reticle 0-2>", all optional.
        {
            const bool exists = GetFileAttributesW((g_dir + L"vr_bow.txt").c_str()) !=
                                INVALID_FILE_ATTRIBUTES;
            float numbers[8] = {};
            int count = 0;
            if (exists) {
                std::ifstream file(g_dir + L"vr_bow.txt");
                while (count < 8 && file >> numbers[count]) {
                    ++count;
                }
            }
            vrbow::Config bow = vrbow::Parse(exists, numbers, count);
            bow.drawStart = nockFile.start;
            bow.fullDraw = nockFile.full;
            const vrbow::Config was = xr::BowConfig();
            if (bow.on != was.on || bow.mode != was.mode ||
                bow.aimDistance != was.aimDistance || bow.fullStick != was.fullStick ||
                bow.invertPitch != was.invertPitch || bow.bowInHand != was.bowInHand ||
                bow.grips != was.grips || bow.line != was.line || bow.reticle != was.reticle) {
                if (bow.on) {
                    Log("bow: vr_bow.txt ON: mode %d (arrows launched along the hands %s, "
                        "stick on the game camera %s), through %.0f m ahead, full stick at "
                        "%.0f deg off, pitch %s, bow in the left hand %s, %s, the arrow's line "
                        "%s, the game's reticle %s; launch hooks %s",
                        bow.mode, bow.launch ? "yes" : "no", bow.steer ? "yes" : "no",
                        bow.aimDistance / 100.0f, bow.fullStick,
                        bow.invertPitch ? "INVERTED" : "normal", bow.bowInHand ? "yes" : "no",
                        bow.grips ? "taken with the GRIPS (LG the bow, RG an arrow)"
                                  : "raised with the TRIGGERS (LT, then RT)",
                        bow.line == 0   ? "from the controllers"
                        : bow.line == 1 ? "from the index knuckles"
                        : bow.line == 2 ? "from the index knuckles, starting at the left one"
                                        : "LOCKED IN at the nock: from the right index knuckle "
                                          "through the rest between the left index and middle "
                                          "fingers, pivoting off the bow's line (bow_grips.txt's "
                                          "9th number), laid on it, the bow bent by the hand",
                        bow.reticle == 0   ? "shown"
                        : bow.reticle == 1 ? "hidden (the bow's)"
                                           : "hidden (the bow's and the general one)",
                        g_arrowTurnHook && g_arrowLaunchHook ? "in" : "NOT INSTALLED");
                } else {
                    Log("bow: vr_bow.txt off");
                }
            }
            xr::SetBow(bow);
        }
        // bow_grips.txt: the bow with the grips (BowGrips.h). "<quiver 0 hip / 1 shoulder /
        // 2 none> <bow reach cm> <quiver reach cm> <string joint -1 off / 0 found / N> <max
        // draw cm> <arrow in the quiver 0/1> <player's LT 0 kept / 1 passes> <with the sword
        // 1 takes / 0 not> <pivot degrees 0-90>", all optional.
        {
            float numbers[9] = {};
            int count = 0;
            if (GetFileAttributesW((g_dir + L"bow_grips.txt").c_str()) !=
                INVALID_FILE_ATTRIBUTES) {
                std::ifstream file(g_dir + L"bow_grips.txt");
                while (count < 9 && file >> numbers[count]) {
                    ++count;
                }
            }
            bowgrips::Config grips = bowgrips::Parse(numbers, count);
            grips.nock = nockFile;  // bow_nock.txt, read above
            const bowgrips::Config was = xr::BowGripConfig();
            static bool loggedNock = false;
            if (!loggedNock || grips.nock.string != was.nock.string ||
                grips.nock.brace != was.nock.brace || grips.nock.span != was.nock.span ||
                grips.nock.angle != was.nock.angle ||
                grips.nock.snap != was.nock.snap || grips.nock.read != was.nock.read ||
                grips.nock.start != was.nock.start || grips.nock.full != was.nock.full ||
                grips.nock.margin != was.nock.margin || grips.nock.anim != was.nock.anim) {
                loggedNock = true;
                Log("bow: draw: from the rest, behind the bow only: RT (the game's draw) past "
                    "%.0f cm, or %.0f cm past the nearest after the nock; full at %.0f cm; the "
                    "game's own aim and draw have %.0f%% of the arms while an arrow is on the "
                    "string (bow_nock.txt start %.0f, full %.0f, margin %.0f, anim %.2f%s)",
                    grips.nock.start * 100.0f, grips.nock.margin * 100.0f,
                    grips.nock.full * 100.0f, grips.nock.anim * 100.0f,
                    grips.nock.start * 100.0f, grips.nock.full * 100.0f,
                    grips.nock.margin * 100.0f, grips.nock.anim,
                    grips.nock.anim > 0.0f ? "" : ": the arms all the player's, as before");
                if (grips.nock.snap) {
                    Log("bow: nock: the arrow snaps onto the string when the arrow hand is "
                        "within %.0f cm of the string (%.0f cm behind the arrow rest, %.0f up "
                        "and down from the nocking point), behind the bow, its line within %.0f "
                        "deg of square to the bow (bow_nock.txt %s%s)",
                        grips.nock.string * 100.0f, grips.nock.brace * 100.0f,
                        grips.nock.span * 100.0f, grips.nock.angle,
                        grips.nock.read ? "read" : "not there: defaults",
                        grips.nock.oldZone ? "; its \"zone\" is no longer read: \"string\" is "
                                             "the radius now" : "");
                } else {
                    Log("bow: nock: snap 0, the old nock: the wrists within 20 cm (bow_nock.txt)");
                }
            }
            static bool loggedGrips = false;
            if (!loggedGrips || grips.quiver != was.quiver || grips.bowReach != was.bowReach ||
                grips.quiverReach != was.quiverReach || grips.stringJoint != was.stringJoint ||
                grips.maxDraw != was.maxDraw || grips.arrowInQuiver != was.arrowInQuiver ||
                grips.playerLT != was.playerLT || grips.withSword != was.withSword ||
                grips.pivot != was.pivot) {
                loggedGrips = true;
                Log("bow: grips: the bow within %.0f cm of the left wrist (on his back, or "
                    "behind the left shoulder), the quiver %s within %.0f cm of the right "
                    "wrist, the string %s, pulled at most %.0f cm, the arrow %s, the player's "
                    "LT %s, with the sword out the grips %s, the nocked arrow pivots at most "
                    "%.0f deg off the bow's line (bow_grips.txt %s)",
                    grips.bowReach, bowgrips::QuiverName(grips.quiver), grips.quiverReach,
                    grips.stringJoint < 0    ? "left alone"
                    : grips.stringJoint == 0 ? "joint found from the game's draw"
                                             : "joint from bow_grips.txt",
                    grips.maxDraw,
                    grips.arrowInQuiver ? "in the quiver until taken" : "as the game holds it",
                    grips.playerLT ? "passes to the game" : "kept from the game",
                    grips.withSword ? "still take (the game puts it away)" : "take nothing",
                    grips.pivot, count > 0 ? "read" : "not there or empty: defaults");
                if (grips.stringJoint > 0) {
                    Log("bow: grips: the string is joint %d of the bow's skeleton",
                        grips.stringJoint);
                }
            }
            xr::SetBowGrips(grips);
        }
        // quiver_mesh.txt (QuiverMesh.h): the game's quiver where the right grip takes arrows,
        // its arrows as many as Jin has, and none left gives nothing. On with the file.
        {
            const bool exists = GetFileAttributesW((g_dir + L"quiver_mesh.txt").c_str()) !=
                                INVALID_FILE_ATTRIBUTES;
            std::string text;
            if (exists) {
                std::ifstream file(g_dir + L"quiver_mesh.txt");
                std::ostringstream all;
                all << file.rdbuf();
                text = all.str();
            }
            const quivermesh::Settings next = quivermesh::Parse(exists, text);
            quivermesh::Settings was;
            {
                std::lock_guard lock(g_quiverMutex);
                was = g_quiverSettings;
                g_quiverSettings = next;
            }
            static bool loggedQuiver = false;
            if (!loggedQuiver || next.on != was.on || next.move != was.move ||
                next.mouth != was.mouth || next.arrows != was.arrows || next.lift != was.lift) {
                loggedQuiver = true;
                if (next.on) {
                    Log("quiver: quiver_mesh.txt ON: the game's quiver %s; up to %d arrows drawn "
                        "in it, as many as Jin has of the half bow's kind (%.0f cm lift); none "
                        "left: a grip at the quiver takes nothing (a short empty buzz)",
                        next.move ? "moved so its mouth is on the grab spot" : "left where the "
                                                                                "game hangs it",
                        next.arrows, next.lift);
                    if (next.move) {
                        Log("quiver: its mouth is %.0f cm up its own Z from its origin", next.mouth);
                    }
                } else {
                    Log("quiver: quiver_mesh.txt off: the game's quiver where the game hangs it, "
                        "no arrows drawn, and the quiver always gives one");
                }
            }
        }
        // torso_gadgets.txt: gadgets taken from places on Jin's body with the grips
        // (TorsoGadgets.h). "<reach cm> <throw m/s> <unused, was the drink's s> <heal 0 D-pad
        // up / 1 down / 2 left / 3 right> <mouth cm> <aim 0 the game's / 1 along the hand>
        // <keep degrees>", all optional; off without the file.
        {
            const bool exists = GetFileAttributesW((g_dir + L"torso_gadgets.txt").c_str()) !=
                                INVALID_FILE_ATTRIBUTES;
            float numbers[10] = {};
            int count = 0;
            if (exists) {
                std::ifstream file(g_dir + L"torso_gadgets.txt");
                while (count < 10 && file >> numbers[count]) {
                    ++count;
                }
            }
            const torsogadgets::Config gadgets = torsogadgets::Parse(exists, numbers, count);
            const torsogadgets::Config was = xr::GadgetConfig();
            if (gadgets.on != was.on || gadgets.reach != was.reach ||
                gadgets.throwSpeed != was.throwSpeed || gadgets.heal != was.heal ||
                gadgets.mouthRadius != was.mouthRadius || gadgets.aim != was.aim ||
                gadgets.keepDegrees != was.keepDegrees ||
                gadgets.leastSpeed != was.leastSpeed || gadgets.settleMs != was.settleMs ||
                gadgets.direct != was.direct) {
                if (gadgets.on) {
                    Log("gadgets: torso_gadgets.txt ON: a grip within %.0f cm of a kunai (on "
                        "the left forearm, right hand only), a sticky bomb (chest pouch, "
                        "right) or a smoke bomb (right flank, in front) or the gourd "
                        "(on the belt at his right front) takes it; the gourd held within "
                        "%.0f cm of the mouth: the trigger of its hand (RG/RT, LG/LT) presses "
                        "%s (the heal, one per press, %.1f s apart at least) and that trigger "
                        "does not reach the game while it is there; a tool let go at "
                        "%.1f m/s or more is %s, launched %s (the game's own line kept within "
                        "%.0f deg of the hand's, the old way) at %.0f m/s or the game's speed "
                        "when more, with its gravity; a hand takes after %llu ms in reach, and "
                        "never when the sword's hilt or scabbard is in its reach or nearer",
                        gadgets.reach, gadgets.mouthRadius,
                        torsogadgets::HealButtonName(gadgets.heal),
                        static_cast<float>(gadgets.healGapMs) / 1000.0f, gadgets.throwSpeed,
                        gadgets.direct ? "made at the hand on the game's next frame (no RB; the "
                                         "old way only if the game's code is not found)"
                                       : "made the game's selected tool, then RB throws it (10th "
                                         "number 0, the old way)",
                        gadgets.aim ? "along the hand" : "where the game aims (6th number 0)",
                        gadgets.keepDegrees, gadgets.leastSpeed / 100.0f,
                        static_cast<unsigned long long>(gadgets.settleMs));
                } else {
                    Log("gadgets: torso_gadgets.txt off");
                }
            }
            xr::SetGadgets(gadgets);
        }
        // gadget_probe.txt: logs only. Jin's quick-fire tool and saved choice when they
        // change, his ammo counts (craft items 6 to 18, all three banks) when they change, and
        // every ammo launched within 4 m of him: to find the black powder bomb's throw.
        {
            const bool probe = GetFileAttributesW((g_dir + L"gadget_probe.txt").c_str()) !=
                               INVALID_FILE_ATTRIBUTES;
            if (g_gadgetProbe.exchange(probe, std::memory_order_relaxed) != probe) {
                Log("gadget probe: gadget_probe.txt %s",
                    probe ? "ON: logs Jin's quick-fire tool, his ammo counts and every ammo "
                            "launched near him (logs only)"
                          : "off");
            }
        }
        // infinite_arrows.txt: Jin's arrows are not used up ("all": no ammo is), for bow
        // tests (InfiniteArrows.h). Removed, they are spent again.
        {
            std::ifstream file(g_dir + L"infinite_arrows.txt");
            const bool exists = static_cast<bool>(file);
            std::string text;
            if (exists) {
                std::getline(file, text, '\0');
            }
            const infinitearrows::Mode mode = infinitearrows::Parse(exists, text);
            const int was = g_infiniteArrows.exchange(static_cast<int>(mode));
            if (was != static_cast<int>(mode)) {
                if (mode != infinitearrows::Mode::Off) {
                    Log("bow: infinite arrows ON (%s: a lower count is not written; count hooks "
                        "%s)",
                        mode == infinitearrows::Mode::Arrows
                            ? "the six kinds of arrows"
                            : "arrows, darts, kunai and bombs",
                        g_arrowCountHook && g_arrowSpilledHook ? "in" : "NOT INSTALLED");
                } else {
                    Log("bow: infinite arrows off (arrows are spent again)");
                }
            }
        }
        // infinite_resolve.txt: Jin's Resolve stays at its maximum (InfiniteResolve.h): the
        // setter's hook refuses every spend, and the top-up fills it after a load. Removed, it
        // is spent again.
        {
            std::ifstream file(g_dir + L"infinite_resolve.txt");
            const bool exists = static_cast<bool>(file);
            std::string text;
            if (exists) {
                std::getline(file, text, '\0');
            }
            infiniteresolve::SetFile(exists, text);
            infiniteresolve::TopUp(g_mainImageBase);
        }
        // arrow_deflect.txt: "<radius cm> <lead s> <perfect lead s> <swat cm/s> <perfect
        // cm/s>", each optional. The blade swatting at an arrow presses LB just before it
        // lands (ArrowPath.h).
        {
            const bool exists = GetFileAttributesW((g_dir + L"arrow_deflect.txt").c_str()) !=
                                INVALID_FILE_ATTRIBUTES;
            float numbers[5] = {};
            int count = 0;
            if (exists) {
                std::ifstream file(g_dir + L"arrow_deflect.txt");
                while (count < 5 && file >> numbers[count]) {
                    ++count;
                }
            }
            arrows::Set(arrows::Parse(exists, numbers, count));
        }
        // game_parry.txt: the blade presses LB, and the game makes its own parry.
        blockhit::SetGameParry(GetFileAttributesW((g_dir + L"game_parry.txt").c_str()) !=
                               INVALID_FILE_ATTRIBUTES);
        // hit_log.txt: a diagnostic that logs every hit (HitLog.h).
        hitlog::SetOn(GetFileAttributesW((g_dir + L"hit_log.txt").c_str()) !=
                      INVALID_FILE_ATTRIBUTES);
        hitlog::SetPairTrace(GetFileAttributesW((g_dir + L"pair_trace.txt").c_str()) !=
                             INVALID_FILE_ATTRIBUTES);
        hitlog::SetStateLog(GetFileAttributesW((g_dir + L"melee_tags.txt").c_str()) !=
                            INVALID_FILE_ATTRIBUTES);
        // record_states.txt: Jin and the last enemy, 20 times a second (HitLog.h).
        hitlog::SetRecording(GetFileAttributesW((g_dir + L"record_states.txt").c_str()) !=
                             INVALID_FILE_ATTRIBUTES);
        // self_touch.txt makes them stop at Jin himself, the hilt and the scabbard.
        const bool selfTouch = GetFileAttributesW((g_dir + L"self_touch.txt").c_str()) !=
                               INVALID_FILE_ATTRIBUTES;
        if (g_selfTouch.exchange(selfTouch) != selfTouch) {
            Log("self: hands stop at Jin himself: %s", selfTouch ? "ON" : "off");
        }
        // hand_touch.txt makes his drawn hands stop at solid things.
        const bool handTouch = GetFileAttributesW((g_dir + L"hand_touch.txt").c_str()) !=
                               INVALID_FILE_ATTRIBUTES;
        if (g_handTouch.exchange(handTouch) != handTouch) {
            Log("touch: hands stop at solid things: %s", handTouch ? "ON" : "off");
        }
        // no_sword_body.txt lets the drawn katana go through Jin himself (SwordBody.h).
        const bool swordBody = GetFileAttributesW((g_dir + L"no_sword_body.txt").c_str()) ==
                               INVALID_FILE_ATTRIBUTES;
        if (g_swordBody.exchange(swordBody) != swordBody) {
            Log("swordbody: the drawn katana stops at Jin himself: %s",
                swordBody ? "ON" : "off");
        }
        // physical_sword.txt makes the drawn katana stop at solid things, with the hand.
        // Optional: `<turn length> <flags>`, default `30 0x2` (BladeTouch.h, CastSolid).
        {
            std::ifstream file(g_dir + L"physical_sword.txt");
            const bool on = static_cast<bool>(file);
            float length = bladetouch::kTurnLength;
            std::string flags;
            uint32_t mask = groundray::kSolidFlag;
            if (on && file >> length) {
                if (file >> flags) {
                    try {
                        mask = static_cast<uint32_t>(std::stoul(flags, nullptr, 0));
                    } catch (...) {
                        mask = groundray::kSolidFlag;
                    }
                }
            } else {
                length = bladetouch::kTurnLength;
            }
            if (!(length >= 0.0f && length <= 200.0f)) {
                length = bladetouch::kTurnLength;
            }
            if (mask == 0) {
                mask = groundray::kSolidFlag;
            }
            // blade_layers.txt (BladeLayers.h): what the second ray stops at, and its probe.
            // Its `solid` wins over the flags above.
            {
                std::ifstream layersFile(g_dir + L"blade_layers.txt");
                bladelayers::Layers layers;
                int bad = 0;
                if (layersFile) {
                    const std::string text((std::istreambuf_iterator<char>(layersFile)),
                                           std::istreambuf_iterator<char>());
                    layers = bladelayers::Parse(text, &bad);
                }
                if (layers.solid) {
                    mask = layers.solid;
                }
                const bool changed =
                    (g_bladeExtra.exchange(layers.extra) != layers.extra) |
                    (g_bladeSkip.exchange(layers.skip) != layers.skip) |
                    (g_bladeSoft.exchange(layers.soft) != layers.soft) |
                    (g_bladeProbe.exchange(layers.probe) != layers.probe);
                static bool told = false;
                static int toldBad = -1;
                if (changed || !told || bad != toldBad) {
                    told = true;
                    toldBad = bad;
                    Log("bladeprobe: the second ray stops at flags 0x%X unless the surface is "
                        "soft (0x%X), never at 0x%X; the probe %s; blade_layers.txt %s, %d "
                        "line(s) not understood",
                        layers.extra, layers.soft, layers.skip, layers.probe ? "ON" : "off",
                        layersFile ? "read" : "not there (the defaults)", bad);
                }
            }
            const float oldLength = g_swordTurnLength.exchange(length);
            const uint32_t oldMask = g_swordMask.exchange(mask);
            if (g_physicalSword.exchange(on) != on || (on && (oldLength != length ||
                                                              oldMask != mask))) {
                Log("swordtouch: the sword stops at solid things: %s (turn length %.0f cm, "
                    "flags 0x%X)", on ? "ON" : "off", length, mask);
            }
        }
        // no_room_steps.txt lets his feet slide when he follows the player's steps.
        const bool roomSteps = GetFileAttributesW((g_dir + L"no_room_steps.txt").c_str()) ==
                               INVALID_FILE_ATTRIBUTES;
        if (g_roomSteps.exchange(roomSteps) != roomSteps) {
            Log("step: steps %s", roomSteps ? "ON" : "off");
        }
        // room_scale.txt makes Jin follow the player's steps. What it holds picks the mode:
        // strict (the default, his neck under the player's every update) or `legacy`
        // (RoomFollow.h, docs/CAMERA-ANCHOR.md section 8).
        const bool roomScale = GetFileAttributesW((g_dir + L"room_scale.txt").c_str()) !=
                               INVALID_FILE_ATTRIBUTES;
        roomfollow::Settings roomMode;
        if (roomScale) {
            std::ifstream file(g_dir + L"room_scale.txt");
            roomMode = roomfollow::Parse(std::string(std::istreambuf_iterator<char>(file),
                                                     std::istreambuf_iterator<char>()));
        }
        const bool strictChanged = g_roomStrict.exchange(roomMode.strict) != roomMode.strict;
        const bool leadChanged = g_roomLead.exchange(roomMode.lead) != roomMode.lead;
        static bool roomSaid = false;
        if (strictChanged || !roomSaid) {
            roommove::SetStrict(roomMode.strict);
        }
        if (g_roomScale.exchange(roomScale) != roomScale || strictChanged || leadChanged ||
            !roomSaid) {
            if (!roomScale) {
                Log("room: scale off");
            } else if (roomMode.strict) {
                Log("room: scale ON, STRICT: his neck kept under the player's every update, no "
                    "dead zone; at a wall the player's neck leads him by up to %.0f cm, then the "
                    "view stops (room_scale.txt: `legacy` for the follow of before)",
                    roomMode.lead);
            } else {
                Log("room: scale ON, LEGACY: he follows a step of 8 cm or more, eased "
                    "(room_scale.txt says legacy)");
            }
            roomSaid = true;
        }
        // recenter.txt recenters once, like holding the right stick click.
        if (DeleteFileW((g_dir + L"recenter.txt").c_str())) {
            xr::RequestRecenter();
        }
        // pose_test.txt runs the on-screen checks above.
        {
            int mode = 0;
            uint32_t first = 0;
            uint32_t last = 0;
            std::ifstream file(g_dir + L"pose_test.txt");
            if (!(file >> mode) || mode < 1 || mode > 3 ||
                (mode == 3 && (!(file >> first >> last) || last < first || last >= 655))) {
                mode = 0;
                first = last = 0;
            }
            const uint32_t oldFirst = g_poseTestFirst.exchange(first);
            const uint32_t oldLast = g_poseTestLast.exchange(last);
            const int previous = g_poseTest.exchange(mode);
            if (previous != mode || oldFirst != first || oldLast != last) {
                Log("posetest: mode %d (joints %u-%u) -> %d (joints %u-%u), edits=%llu "
                    "failed=%llu",
                    previous, oldFirst, oldLast, mode, first, last,
                    static_cast<unsigned long long>(g_poseTestEdits.exchange(0)),
                    static_cast<unsigned long long>(g_poseTestFailures.exchange(0)));
            }
        }
        // no_body_follow.txt gives the chest and spine back to the game's animation.
        const bool follow = GetFileAttributesW((g_dir + L"no_body_follow.txt").c_str()) ==
                            INVALID_FILE_ATTRIBUTES;
        if (g_bodyFollow.exchange(follow) != follow) {
            Log("spine: body follow %s", follow ? "on" : "off");
        }
        // neck_offset.txt: "<back> <down>" from the eyes to the base of the neck, cm.
        {
            float back = nativespine::kNeckBack;
            float down = nativespine::kNeckDown;
            std::ifstream file(g_dir + L"neck_offset.txt");
            float a = 0.0f, b = 0.0f;
            if (file >> a >> b && std::fabs(a) <= 60.0f && std::fabs(b) <= 60.0f) {
                back = a;
                down = b;
            }
            const float oldBack = g_neckBack.exchange(back);
            const float oldDown = g_neckDown.exchange(down);
            if (oldBack != back || oldDown != down) {
                Log("spine: neck offset back=%.1f down=%.1f cm", back, down);
            }
        }
        // no_leg_follow.txt gives the hips and legs back to the game's animation.
        const bool legs = GetFileAttributesW((g_dir + L"no_leg_follow.txt").c_str()) ==
                          INVALID_FILE_ATTRIBUTES;
        if (g_legFollow.exchange(legs) != legs) {
            Log("legs: follow %s", legs ? "on" : "off");
        }
        // no_horse_hold.txt lets the horse move between the two eyes' images.
        const bool horseOn = GetFileAttributesW((g_dir + L"no_horse_hold.txt").c_str()) ==
                             INVALID_FILE_ATTRIBUTES;
        if (g_horseHold.exchange(horseOn) != horseOn) {
            Log("hold: horse %s", horseOn ? "on" : "off");
        }
        // no_pair_hold.txt lets Jin move between the two eyes' images.
        const bool holdOn = GetFileAttributesW((g_dir + L"no_pair_hold.txt").c_str()) ==
                            INVALID_FILE_ATTRIBUTES;
        if (g_pairHold.exchange(holdOn) != holdOn) {
            Log("hold: %s", holdOn ? "on" : "off");
        }
        // no_walk_turn.txt turns Jin the way he walks, as the game does.
        const bool walkOn = GetFileAttributesW((g_dir + L"no_walk_turn.txt").c_str()) ==
                            INVALID_FILE_ATTRIBUTES;
        if (g_walkTurn.exchange(walkOn) != walkOn) {
            Log("turn: facing the view while walking %s", walkOn ? "on" : "off");
        }
        // no_horse_back.txt sends the stick to the game as it is on the horse.
        const bool horseBackOn = GetFileAttributesW((g_dir + L"no_horse_back.txt").c_str()) ==
                                 INVALID_FILE_ATTRIBUTES;
        if (g_horseBack.exchange(horseBackOn) != horseBackOn) {
            Log("horse: pulling back %s", horseBackOn ? "on" : "off");
        }
        // no_sword_hold.txt leaves what he holds where the game puts it.
        const bool swordOn = GetFileAttributesW((g_dir + L"no_sword_hold.txt").c_str()) ==
                             INVALID_FILE_ATTRIBUTES;
        if (g_swordHold.exchange(swordOn) != swordOn) {
            Log("sword: holding %s", swordOn ? "on" : "off");
        }
        // no_sword_draw.txt gives the sword's buttons back to the game.
        const bool drawOn = GetFileAttributesW((g_dir + L"no_sword_draw.txt").c_str()) ==
                            INVALID_FILE_ATTRIBUTES;
        if (g_swordDraw.exchange(drawOn) != drawOn) {
            Log("draw: by hand %s", drawOn ? "on" : "off");
        }
        // no_ground_rays.txt lands dropped items at the height of his feet.
        const bool groundRays =
            GetFileAttributesW((g_dir + L"no_ground_rays.txt").c_str()) ==
            INVALID_FILE_ATTRIBUTES;
        if (g_groundRays.exchange(groundRays) != groundRays) {
            Log("ground: rays for dropped items %s", groundRays ? "ON" : "off");
        }
        // no_blade_stick.txt never sticks the katana in the ground.
        const bool bladeStick =
            GetFileAttributesW((g_dir + L"no_blade_stick.txt").c_str()) ==
            INVALID_FILE_ATTRIBUTES;
        if (g_bladeStick.exchange(bladeStick) != bladeStick) {
            Log("drop: the katana can stick in the ground: %s", bladeStick ? "ON" : "off");
        }
        // weapon_physics.txt: dropped and thrown weapons as rigid bodies (WeaponPhysics.h). No
        // file is on; its words tune it, `off` is the old drop.
        {
            std::string text;
            std::ifstream file(g_dir + L"weapon_physics.txt");
            if (file) {
                text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
            }
            const weaponphysics::Config physics = weaponphysics::Parse(text);
            static bool said = false;
            bool changed = false;
            {
                std::lock_guard lock(g_weaponPhysicsMutex);
                changed = !said || physics != g_weaponPhysics;
                g_weaponPhysics = physics;
            }
            if (changed) {
                said = true;
                char describe[200];
                weaponphysics::DescribeConfig(describe, sizeof(describe), physics);
                Log("physics: weapons let go of %s (weapon_physics.txt)", describe);
            }
        }
        // realistic_grab.txt picks things up only within reach, with no force pull.
        const bool realistic =
            GetFileAttributesW((g_dir + L"realistic_grab.txt").c_str()) !=
            INVALID_FILE_ATTRIBUTES;
        if (g_realisticGrab.exchange(realistic) != realistic) {
            Log("drop: %s", realistic ? "realistic grab" : "force pull");
        }
        // dismount_draw.txt and horse_sword.txt, with the buttons they name (HorseSword.h).
        PollSwordButtons(L"dismount_draw.txt", "the air", horsesword::DefaultAir(),
                         &g_dismountDraw, &g_airPlan);
        PollSwordButtons(L"horse_sword.txt", "the saddle", horsesword::DefaultHorse(),
                         &g_horseSword, &g_horsePlan);
        // ride_steer.txt: <straight band deg> <turn rate deg/s> <lead deg> for the left
        // stick on the horse (RideAim in RideSteer.h). Any number left out, or out of
        // range, keeps its default; a rate of 0 steers from the horse's own heading again.
        {
            const xr::SteerTuning defaults;
            float value[3] = {defaults.band / xr::kSteerDegree, defaults.rate / xr::kSteerDegree,
                              defaults.lead / xr::kSteerDegree};
            std::ifstream file(g_dir + L"ride_steer.txt");
            float read = 0.0f;
            for (int i = 0; i < 3 && file >> read; ++i) {
                const bool valid = i == 0   ? xr::ValidBand(read)
                                   : i == 1 ? xr::ValidRate(read)
                                            : xr::ValidLead(read);
                if (valid) {
                    value[i] = read;
                }
            }
            static float last[3] = {-1.0f, -1.0f, -1.0f};
            if (std::memcmp(last, value, sizeof(value)) != 0) {
                std::memcpy(last, value, sizeof(value));
                xr::SteerTuning tuning;
                tuning.band = value[0] * xr::kSteerDegree;
                tuning.rate = value[1] * xr::kSteerDegree;
                tuning.lead = value[2] * xr::kSteerDegree;
                xr::SetSteerTuning(tuning);
                if (value[1] > 0.0f) {
                    Log("horse: the stick holds a heading within %.0f deg of straight, and "
                        "turns it up to %.0f deg/s, at most %.0f deg ahead of the horse",
                        value[0], value[1], value[2]);
                } else {
                    Log("horse: the stick steers from the horse's own heading (ride_steer.txt "
                        "rate 0)");
                }
            }
        }
        // horse_gaze_steer.txt steers the horse by the view again, as the game does.
        const bool byStick = GetFileAttributesW((g_dir + L"horse_gaze_steer.txt").c_str()) ==
                                 INVALID_FILE_ATTRIBUTES
                                 ? xr::kHorseByStickOnly
                                 : false;
        if (g_horseByStick.exchange(byStick) != byStick) {
            Log("horse: steered by %s", byStick ? "the left stick alone" : "the view and stick");
        }
        // no_horse_straight.txt lets the drawn horse curve with the game's.
        const bool straightOn =
            GetFileAttributesW((g_dir + L"no_horse_straight.txt").c_str()) ==
            INVALID_FILE_ATTRIBUTES;
        if (g_horseStraight.exchange(straightOn) != straightOn) {
            Log("horse: straight path %s", straightOn ? "on" : "off");
        }
        // no_horse_turn.txt lets the drawn horse turn around when it backs up.
        const bool horseTurnOn = GetFileAttributesW((g_dir + L"no_horse_turn.txt").c_str()) ==
                                 INVALID_FILE_ATTRIBUTES;
        if (g_horseTurn.exchange(horseTurnOn) != horseTurnOn) {
            Log("horse: facing forward %s", horseTurnOn ? "on" : "off");
        }
        // riding_hide.txt hides his body in loops on the horse (a test, see g_saddleHide).
        const bool saddleHideOn =
            GetFileAttributesW((g_dir + L"riding_hide.txt").c_str()) !=
            INVALID_FILE_ATTRIBUTES;
        if (g_saddleHide.exchange(saddleHideOn) != saddleHideOn) {
            Log("saddle: hiding %s", saddleHideOn ? "on" : "off");
        }
        // no_thatch_hide.txt always shows his body on thatch.
        const bool hideOn = GetFileAttributesW((g_dir + L"no_thatch_hide.txt").c_str()) ==
                            INVALID_FILE_ATTRIBUTES;
        if (g_thatchHide.exchange(hideOn) != hideOn) {
            Log("thatch: hiding %s", hideOn ? "on" : "off");
        }
        // no_thatch_hop.txt leaves climbing down thatch to the game.
        const bool hopOn = GetFileAttributesW((g_dir + L"no_thatch_hop.txt").c_str()) ==
                           INVALID_FILE_ATTRIBUTES;
        if (g_thatchHop.exchange(hopOn) != hopOn) {
            Log("thatch: hop %s", hopOn ? "on" : "off");
        }
        // no_roll_release.txt keeps the player's arms in a roll.
        const bool rollOn = GetFileAttributesW((g_dir + L"no_roll_release.txt").c_str()) ==
                            INVALID_FILE_ATTRIBUTES;
        if (g_rollRelease.exchange(rollOn) != rollOn) {
            Log("roll: release %s", rollOn ? "on" : "off");
        }
        // no_move_view.txt smooths the view in the game's moves too, as before.
        const bool moveViewOn = GetFileAttributesW((g_dir + L"no_move_view.txt").c_str()) ==
                                INVALID_FILE_ATTRIBUTES;
        if (g_moveView.exchange(moveViewOn) != moveViewOn) {
            Log("view: on Jin's head in the game's moves %s", moveViewOn ? "on" : "off");
        }
        // no_climb_release.txt keeps the player's pose while he climbs.
        const bool climbOn = GetFileAttributesW((g_dir + L"no_climb_release.txt").c_str()) ==
                             INVALID_FILE_ATTRIBUTES;
        if (g_climbRelease.exchange(climbOn) != climbOn) {
            Log("climb: release %s", climbOn ? "on" : "off");
        }
        // no_riding_upright.txt keeps the game's lean on the horse, without auto-centre.
        const bool seatOn =
            GetFileAttributesW((g_dir + L"no_riding_upright.txt").c_str()) ==
            INVALID_FILE_ATTRIBUTES;
        if (g_seatOn.exchange(seatOn) != seatOn) {
            Log("centre: upright on the horse %s", seatOn ? "on" : "off");
        }
        // no_square.txt keeps the turn the game gives his chest.
        const bool squareOn = GetFileAttributesW((g_dir + L"no_square.txt").c_str()) ==
                              INVALID_FILE_ATTRIBUTES;
        if (g_squareOn.exchange(squareOn) != squareOn) {
            Log("turn: square chest %s", squareOn ? "on" : "off");
        }
        // no_reach_buffer.txt keeps his arms at their own length.
        const bool bufferOn =
            GetFileAttributesW((g_dir + L"no_reach_buffer.txt").c_str()) ==
            INVALID_FILE_ATTRIBUTES;
        if (g_reachBuffer.exchange(bufferOn) != bufferOn) {
            Log("arms: reach buffer %s", bufferOn ? "on" : "off");
        }
        // no_upright.txt keeps the game's lean, and turns auto-centre off.
        const bool uprightOn = GetFileAttributesW((g_dir + L"no_upright.txt").c_str()) ==
                               INVALID_FILE_ATTRIBUTES;
        if (g_uprightOn.exchange(uprightOn) != uprightOn) {
            Log("centre: upright %s", uprightOn ? "on" : "off");
        }
        // no_body_turn.txt leaves Jin's body facing the way the game faces him.
        const bool turnOn = GetFileAttributesW((g_dir + L"no_body_turn.txt").c_str()) ==
                            INVALID_FILE_ATTRIBUTES;
        if (g_bodyTurnOn.exchange(turnOn) != turnOn) {
            Log("turn: body turn %s", turnOn ? "on" : "off");
        }
        // body_test.txt: "<forward cm> <left cm> <twist degrees> [<crouch cm>]", a
        // fixed pose in
        // Jin's root frame for checking the spine on screen.
        {
            std::ifstream file(g_dir + L"body_test.txt");
            float a = 0.0f, b = 0.0f, t = 0.0f, crouch = 0.0f;
            const bool test = (file >> a >> b >> t) && std::fabs(a) <= 100.0f &&
                              std::fabs(b) <= 100.0f && std::fabs(t) <= 60.0f;
            if (!(test && (file >> crouch) && crouch >= 0.0f && crouch <= 50.0f)) {
                crouch = 0.0f;
            }
            g_bodyTestDrop.store(crouch);
            if (test) {
                g_bodyTestForward.store(a);
                g_bodyTestLeft.store(b);
                g_bodyTestTwist.store(t);
            }
            if (g_bodyTest.exchange(test) != test) {
                Log("spine: fixed test pose %s", test ? "on" : "off");
            }
        }
        // no_jin_arms.txt gives the arms back to the game's animation.
        const bool arms = GetFileAttributesW((g_dir + L"no_jin_arms.txt").c_str()) ==
                          INVALID_FILE_ATTRIBUTES;
        if (g_jinArms.exchange(arms) != arms) {
            Log("arms: %s", arms ? "follow the controllers" : "follow the game");
        }
        // elbow_lift.txt: "<start> <full>" degrees of wrist bend for the elbow lift.
        {
            float start = 25.0f;
            float full = 80.0f;
            std::ifstream file(g_dir + L"elbow_lift.txt");
            float a = 0.0f, b = 0.0f;
            if (file >> a >> b && a >= 0.0f && b >= a + 5.0f && b <= 180.0f) {
                start = a;
                full = b;
            }
            const float oldStart = g_liftStart.exchange(start);
            const float oldFull = g_liftFull.exchange(full);
            if (oldStart != start || oldFull != full) {
                Log("arms: elbow lift from %.0f to %.0f degrees of wrist bend", start, full);
            }
        }
        // hand_offset.txt: "<length> <depth>" in cm from the grip to Jin's wrist.
        {
            float length = 2.0f;
            float depth = 3.0f;
            std::ifstream file(g_dir + L"hand_offset.txt");
            float a = 0.0f, b = 0.0f;
            if (file >> a >> b && std::fabs(a) <= 30.0f && std::fabs(b) <= 30.0f) {
                length = a;
                depth = b;
            }
            const float oldLength = g_palmLength.exchange(length);
            const float oldDepth = g_palmDepth.exchange(depth);
            if (oldLength != length || oldDepth != depth) {
                Log("arms: hand offset length=%.1f depth=%.1f cm", length, depth);
            }
        }
        // reach.txt: the reach scale from auto calibration (AutoCalibrate.h), live.
        {
            std::ifstream file(g_dir + L"reach.txt");
            const std::string text((std::istreambuf_iterator<char>(file)),
                                   std::istreambuf_iterator<char>());
            const float reach = autocal::ParseReach(text);
            if (reach != xr::ReachScale()) {
                xr::SetReachScale(reach);
                Log("calibrate: reach scale %.2f%s", reach,
                    reach == 1.0f ? " (the controllers as they are)" : " (reach.txt)");
            }
        }
        // stereo_on.txt turns on matched-pair stereo, live.
        const bool pairs = GetFileAttributesW((g_dir + L"stereo_on.txt").c_str()) !=
                           INVALID_FILE_ATTRIBUTES;
        if (g_pairStereo.exchange(pairs) != pairs) {
            Log("camlock: stereo %s (half eye distance %.1f mm)", pairs ? "ON" : "OFF",
                xr::HalfIpdMetres() * 1000.0f);
        }
        // POV cutscenes (docs/CUTSCENE-POV.md): no_cutscene_pov.txt turns them off;
        // cutscene_pov.txt may hold its limits and camera lists, one "<name> <value>" a line.
        const bool povOn = GetFileAttributesW((g_dir + L"no_cutscene_pov.txt").c_str()) ==
                           INVALID_FILE_ATTRIBUTES;
        if (g_cutscenePov.exchange(povOn) != povOn) {
            Log("cutscene: POV cutscenes %s", povOn ? "ON (no_cutscene_pov.txt turns them off)"
                                                    : "off (no_cutscene_pov.txt)");
        }
        {
            static std::string lastText = "?";
            std::ifstream file(g_dir + L"cutscene_pov.txt");
            const std::string text = file ? std::string(std::istreambuf_iterator<char>(file),
                                                        std::istreambuf_iterator<char>())
                                          : std::string();
            if (text != lastText) {
                lastText = text;
                cutscenepov::Settings settings;
                int bad = 0;
                size_t at = 0;
                while (at < text.size()) {
                    size_t end = text.find('\n', at);
                    if (end == std::string::npos) {
                        end = text.size();
                    }
                    const std::string line = text.substr(at, end - at);
                    if (!cutscenepov::ParseLine(line.c_str(), &settings)) {
                        ++bad;
                        Log("cutscene: cutscene_pov.txt: not understood: %s", line.c_str());
                    }
                    at = end + 1;
                }
                int pov = 0, flat = 0;
                for (int i = 0; i < cutscenepov::kListedSites; ++i) {
                    pov += settings.povSites[i] ? 1 : 0;
                    flat += settings.flatSites[i] ? 1 : 0;
                }
                {
                    std::lock_guard lock(g_povSettingsMutex);
                    g_povSettings = settings;
                }
                Log("cutscene: settings%s: shots up to %.0f m from Jin (the game's camera "
                    "past it, his eyes again within %.0f m for %.1f s), at least %.1f s between "
                    "two switches (at once past %.0f m or for comfort), after leaving mid-shot "
                    "the next shot (at most %.0f s), too hard past %.0f "
                    "cm/s of shake or %.0f deg/s of turn, calm for %.1f s, the view turns with "
                    "him at %.0f deg/s, lean %.0f cm; %d more cameras in his eyes, %d never; %d "
                    "lines not understood",
                    text.empty() ? " (the defaults)" : " (cutscene_pov.txt)",
                    settings.maxDistance * 0.01f, settings.returnDistance * 0.01f,
                    settings.returnSeconds, settings.dwellSeconds, settings.farNow * 0.01f,
                    settings.stayShot, settings.wildShake,
                    settings.wildTurn / cutscenepov::kDegree, settings.calmSeconds,
                    settings.yawRate / cutscenepov::kDegree, settings.leanLimit, pov, flat, bad);
            }
        }
        // cutscene_dof.txt: the game's depth of field in Jin's eyes (off without it).
        {
            const bool keep = GetFileAttributesW((g_dir + L"cutscene_dof.txt").c_str()) !=
                              INVALID_FILE_ATTRIBUTES;
            if (g_cutsceneDof.exchange(keep) != keep || !g_cutsceneDofLogged) {
                g_cutsceneDofLogged = true;
                Log("dof: in a cutscene in Jin's eyes, %s",
                    keep ? "the game's depth of field (cutscene_dof.txt)"
                         : "no depth of field (DOF_RADIUS 0, as in play); cutscene_dof.txt "
                           "keeps the game's");
            }
            static uint64_t lastWrites = 0;
            static uint64_t lastLog = 0;
            const uint64_t writes = g_eyePinWrites.load(std::memory_order_relaxed);
            const uint64_t tick = GetTickCount64();
            if (writes != lastWrites && tick - lastLog >= 5000) {
                lastLog = tick;
                Log("dof: the cutscene's depth of field turned off %llu times in Jin's eyes "
                    "(%llu blends pinned so far)",
                    static_cast<unsigned long long>(writes - lastWrites),
                    static_cast<unsigned long long>(
                        g_eyePinBlends.load(std::memory_order_relaxed)));
                lastWrites = writes;
            }
        }
        // view_near.txt (ViewNear.h): the near plane of the mod's views. No file: on, 15 cm.
        {
            static std::string lastText = "?";
            std::ifstream file(g_dir + L"view_near.txt");
            const std::string text = file ? std::string(std::istreambuf_iterator<char>(file),
                                                        std::istreambuf_iterator<char>())
                                          : std::string();
            if (text != lastText) {
                lastText = text;
                const viewnear::Settings plane = viewnear::Parse(text.c_str());
                {
                    std::lock_guard lock(g_viewNearMutex);
                    g_viewNear = plane;
                }
                Log("near: settings%s: %s, near plane %.1f cm in play and in Jin's eyes%s (the "
                    "game's own is %.0f cm in play; a cutscene's NEAR_CLIP is for its shot "
                    "camera); %d words not understood",
                    text.empty() ? " (the defaults)" : " (view_near.txt)",
                    plane.on ? "ON" : "OFF (the game's near plane everywhere)", plane.cm,
                    plane.gameInCutscene ? ", but the cutscene's own in his eyes (game_cutscene)"
                                            : "",
                    viewnear::kGameCm, plane.unknown);
            }
            // Each change of what the game asks for (a cutscene's shots change it).
            static uint64_t lastCalls = 0;
            static float lastAsked = -2.0f;
            const uint64_t calls = g_nearCalls.load(std::memory_order_relaxed);
            const float asked = g_nearAsked.load(std::memory_order_relaxed);
            if (calls != lastCalls && asked != lastAsked) {
                Log("near: the game asks %.1f cm for the view (%s), it gets %.1f cm; %llu of %llu "
                    "calls changed",
                    asked,
                    g_nearInCutscene.load(std::memory_order_relaxed) ? "a cutscene in Jin's eyes"
                                                                     : "play",
                    g_nearGiven.load(std::memory_order_relaxed),
                    static_cast<unsigned long long>(g_nearChanged.load(std::memory_order_relaxed)),
                    static_cast<unsigned long long>(calls));
                lastAsked = asked;
            }
            lastCalls = calls;
        }
        // cutscene_skip.txt: the held A that skips a cutscene (docs/CUTSCENE-SKIP.md). No file:
        // on, with its defaults; "off" turns it off.
        cutsceneskip::ReadSettings(g_dir);
        skipseek::ReadSwitch(g_dir);  // skip_seek.txt: the timeline probe (dev)
        skipprobe::ReadSwitch(g_dir);  // skip_probe.txt: the game's own skip, caught (dev)
        mainmenu::ReadSwitch(g_dir);   // main_menu.txt: the title menu cut down (dev)
        // occupation_dump.txt, crunch_occupy.txt: the Big Crunch's occupation (dev, Occupation.h)
        occupation::ReadSwitch(g_dir);
        // systemic_dump.txt, jin_buffs.txt: Big Crunch 0.2's probe and Jin's buffs (dev)
        systemicdump::ReadSwitch(g_dir);
        jinbuffs::ReadSwitch(g_dir);
        // cutscene_arms.txt: "<share> [<calm cm/s> <busy cm/s>]", the player's share of Jin's
        // calm arms in a cutscene from his eyes (0 is off). No file: the defaults (0.5).
        {
            static std::string lastText = "?";
            std::ifstream file(g_dir + L"cutscene_arms.txt");
            const std::string text = file ? std::string(std::istreambuf_iterator<char>(file),
                                                        std::istreambuf_iterator<char>())
                                          : std::string();
            if (text != lastText) {
                lastText = text;
                cutscenepov::ArmSettings arms;
                const bool understood = cutscenepov::ParseArms(text.c_str(), &arms);
                {
                    std::lock_guard lock(g_povArmsMutex);
                    g_povArms = arms;
                }
                Log("cutscene: arms%s: the player's share %.2f of calm arms (all of it under %.0f "
                    "cm/s of the scene's wrist, none past %.0f)%s",
                    text.empty() ? " (the defaults)" : " (cutscene_arms.txt)", arms.share,
                    arms.calmSpeed, arms.busySpeed,
                    understood ? "" : "; cutscene_arms.txt NOT understood, the defaults");
            }
        }
        // show_head.txt turns off the head-joint edit.
        const bool hide = GetFileAttributesW((g_dir + L"show_head.txt").c_str()) ==
                          INVALID_FILE_ATTRIBUTES;
        if (g_hideHead.exchange(hide) != hide) {
            Log("camlock: head-joint edit %s", hide ? "ON" : "OFF");
        }
        // no_view_fill.txt returns to square pixels.
        const bool fill = GetFileAttributesW((g_dir + L"no_view_fill.txt").c_str()) ==
                          INVALID_FILE_ATTRIBUTES;
        if (g_fillView.exchange(fill) != fill) {
            Log("camlock: view fill %s", fill ? "ON" : "OFF");
        }
        // Frames between the camera update and its Present (0..8, default 0)
        // beyond the normal one-update-per-Present pairing.
        const std::wstring latencyPath = g_dir + L"pose_latency.txt";
        int latency = 0;
        if (GetFileAttributesW(latencyPath.c_str()) != INVALID_FILE_ATTRIBUTES) {
            const float value = ReadFloatFile(latencyPath);
            latency = value >= 0.0f && value <= 8.0f ? static_cast<int>(value) : 0;
        }
        if (g_poseLatency.exchange(latency, std::memory_order_relaxed) != latency) {
            Log("camlock: pose latency=%d frames", latency);
        }
        g_pitch.store(pitch, std::memory_order_relaxed);
        g_upHeight.store(ReadFloatFile(upPath), std::memory_order_relaxed);
        uintptr_t targets[8]{};
        const int targetCount = ReadHexList(targetPath, targets);
        static uintptr_t previousTargets[8]{};
        static int previousCount = -1;
        bool changed = targetCount != previousCount;
        for (int i = 0; i < targetCount; ++i) {
            g_targets[i].store(targets[i], std::memory_order_relaxed);
            if (targets[i] != previousTargets[i]) {
                changed = true;
            }
        }
        for (int i = targetCount; i < 8; ++i) {
            g_targets[i].store(0, std::memory_order_relaxed);
        }
        g_targetCount.store(targetCount, std::memory_order_relaxed);
        for (int i = 0; i < targetCount; ++i) {
            previousTargets[i] = targets[i];
        }
        previousCount = targetCount;
        const float previousYaw = g_yaw.exchange(yaw);
        if (changed || yaw != previousYaw) {
            Log("camera: control targets=%d first=%p yaw=%.2f", targetCount,
                reinterpret_cast<void*>(targetCount ? targets[0] : 0), yaw);
        }
        (void)target;
        for (int i = 0; i < 5 && g_controlRunning.load(std::memory_order_relaxed); ++i) {
            Sleep(100);
        }
    }
}

}  // namespace

bool CalibrationJin(autocal::JinBody* jin, autocal::Chase* chase) {
    const float palm = g_palmLength.load(std::memory_order_relaxed);
    const uint64_t now = GetTickCount64();
    *jin = autocal::DefaultJin(palm);
    {
        std::lock_guard lock(g_leftElbowMutex);
        const PosedArm& left = g_posedArm[0];
        const PosedArm& right = g_posedArm[1];
        if (left.tick && right.tick && now - left.tick <= 200 && now - right.tick <= 200) {
            *jin = autocal::JinFromShoulders(left.shoulder, right.shoulder, palm);
        }
    }
    std::lock_guard lock(g_chaseMutex);
    if (!g_chaseTick || now - g_chaseTick > 200) {
        return false;
    }
    *chase = g_chase;
    return true;
}

void Start(const std::wstring& moduleDir) {
    if (g_installed.load()) {
        return;
    }
    g_dir = moduleDir;
    HMODULE module = GetModuleHandleW(nullptr);
    if (!module) {
        return;
    }
    auto* base = reinterpret_cast<uint8_t*>(module);

    // Main module image range: scene-node vtables point into it, which is the
    // cheap object filter the rig scan uses.
    g_mainImageBase = reinterpret_cast<uintptr_t>(module);
    g_mainImageEnd = 0;
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic == IMAGE_DOS_SIGNATURE) {
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
        if (nt->Signature == IMAGE_NT_SIGNATURE) {
            g_mainImageEnd = g_mainImageBase + nt->OptionalHeader.SizeOfImage;
        }
    }
    if (g_mainImageEnd <= g_mainImageBase) {
        g_mainImageEnd = g_mainImageBase + 0x2000000;  // fallback: 32 MB image
    }

    g_viewHook = safetyhook::create_mid(base + kSetPose, &OnSetPose);
    g_fovSetHook = safetyhook::create_mid(base + kSetFov, &OnSetFov);
    g_projectionHook = safetyhook::create_mid(base + kRebuildProjection, &OnRebuildProjection);
    if (!g_viewHook || !g_fovSetHook || !g_projectionHook) {
        Log("camera: hook installation FAILED (pose=%d fov=%d projection=%d)",
            bool(g_viewHook), bool(g_fovSetHook), bool(g_projectionHook));
        g_viewHook = {};
        g_fovSetHook = {};
        g_projectionHook = {};
        return;
    }
    Log("camlock: View::SetPose +0x%X and View::SetFov +0x%X hooked", kSetPose, kSetFov);

    // Optional: the camera does not depend on it.
    // Same instruction as the legacy builder-return hook, so never install both.
    if (GetFileAttributesW((g_dir + L"legacy_camera_hooks.txt").c_str()) ==
        INVALID_FILE_ATTRIBUTES) {
        g_modelPoseHook = safetyhook::create_mid(base + kModelPoseDone, &OnModelPoseDone);
        if (!g_modelPoseHook) {
            Log("camera: model-space pose hook FAILED; jin's arms and head are unedited");
        }
    }

    // Optional (vr_bow.txt): the arrow's launch. Only where the bytes are this build's; the
    // velocity one is what aims, the turn only points the arrow the same way.
    if (std::memcmp(base + kArrowLaunch, kArrowLaunchBytes, sizeof(kArrowLaunchBytes)) == 0 &&
        std::memcmp(base + kArrowTurn, kArrowTurnBytes, sizeof(kArrowTurnBytes)) == 0) {
        g_arrowTurnHook = safetyhook::create_mid(base + kArrowTurn, &OnArrowTurn);
        g_arrowLaunchHook = safetyhook::create_mid(base + kArrowLaunch, &OnArrowLaunch);
    }
    // The game's HUD maps, to hide the aiming reticle (vr_bow.txt's 8th number).
    if (std::memcmp(base + kUiMapGetter, kUiMapGetterBytes, sizeof(kUiMapGetterBytes)) == 0 &&
        std::memcmp(base + kUiMapHide, kUiMapHideBytes, sizeof(kUiMapHideBytes)) == 0) {
        int32_t disp = 0;
        std::memcpy(&disp, base + kUiMapGetter + sizeof(kUiMapGetterBytes), 4);
        const uint32_t maps = kUiMapGetter + 8 + 7 + disp;  // the lea is 7 bytes, at +8
        if (maps == kUiMaps) {
            g_uiMaps = reinterpret_cast<uintptr_t>(base) + maps;
            g_uiMapHide = reinterpret_cast<UiMapHide>(base + kUiMapHide);
        }
    }
    Log("bow: the game's HUD maps %s (+0x%X, hide +0x%X)",
        g_uiMapHide ? "found: the aiming reticle can be hidden" : "NOT found (other bytes)",
        kUiMaps, kUiMapHide);
    if (g_arrowTurnHook && g_arrowLaunchHook) {
        Log("bow: the arrow's launch hooked (+0x%X, +0x%X)", kArrowTurn, kArrowLaunch);
    } else {
        g_arrowTurnHook = {};
        g_arrowLaunchHook = {};
        Log("bow: the arrow's launch NOT hooked (other bytes); arrows keep the game's aim, and "
            "the game's own shot at its hold limit is taken from the time RT is held");
    }
    xr::SetBowLaunchWatched(static_cast<bool>(g_arrowLaunchHook));
    // Every ammo's launch, for the thrown gadgets (torso_gadgets.txt) and gadget_probe.txt.
    if (std::memcmp(base + kAmmoLaunch, kAmmoLaunchBytes, sizeof(kAmmoLaunchBytes)) == 0) {
        g_ammoLaunchHook = safetyhook::create_mid(base + kAmmoLaunch, &OnAmmoLaunch);
    }
    Log("gadgets: the ammo's launch %s (+0x%X)",
        g_ammoLaunchHook ? "hooked: a thrown tool can be launched along the hand"
                         : "NOT hooked (other bytes): thrown tools keep the game's aim",
        kAmmoLaunch);

    // Optional (infinite_arrows.txt): the inventory's count setters. Both or neither.
    if (std::memcmp(base + infinitearrows::kCountCheck, infinitearrows::kCountBytes,
                    sizeof(infinitearrows::kCountBytes)) == 0 &&
        std::memcmp(base + infinitearrows::kSpilledCheck, infinitearrows::kSpilledBytes,
                    sizeof(infinitearrows::kSpilledBytes)) == 0) {
        g_arrowCountHook = safetyhook::create_mid(base + infinitearrows::kCountHook, &OnArrowCount);
        g_arrowSpilledHook =
            safetyhook::create_mid(base + infinitearrows::kSpilledHook, &OnArrowSpilled);
    }
    if (g_arrowCountHook && g_arrowSpilledHook) {
        Log("bow: the arrow counts hooked (+0x%X, +0x%X); infinite_arrows.txt keeps them",
            infinitearrows::kCountHook, infinitearrows::kSpilledHook);
    } else {
        g_arrowCountHook = {};
        g_arrowSpilledHook = {};
        Log("bow: the arrow counts NOT hooked (other bytes); infinite_arrows.txt does nothing");
    }
    // Optional (infinite_resolve.txt): the game's Resolve setter (InfiniteResolveGame.h).
    infiniteresolve::Install(reinterpret_cast<uintptr_t>(base));
    // Jin's gadget counts (torso_gadgets.txt): found now, so the log says it at the start.
    CountPath();
    // Kage-Kubi's smoke bomb made at a point (SmokeAtPointGame.h): found now, logged.
    smokeatpoint::Install(reinterpret_cast<uintptr_t>(base));
    // Chi-Homura's effects (ChiHomuraGame.h): the game's particle code, found now, logged.
    chihomura::Install(reinterpret_cast<uintptr_t>(base));

    // Optional. Both or neither: one without the other would look wrong.
    if (std::memcmp(base + grass::kTileOffset, grass::kTileBytes, sizeof(grass::kTileBytes)) ==
            0 &&
        std::memcmp(base + grass::kDrawOffset, grass::kDrawBytes, sizeof(grass::kDrawBytes)) ==
            0) {
        g_grassTileHook = safetyhook::create_mid(base + grass::kTileOffset, &OnGrassTiles);
        g_grassDrawHook = safetyhook::create_mid(base + grass::kDrawOffset, &OnGrassDraw);
    }
    // Optional (SteadyRender.h): after the game blends its volumes' values.
    if (std::memcmp(base + steady::kBlendDoneOffset, steady::kBlendDoneBytes,
                    sizeof(steady::kBlendDoneBytes)) == 0) {
        g_steadyHook = safetyhook::create_mid(base + steady::kBlendDoneOffset, &OnSteadyBlend);
    }
    // Optional (MushinLayers.h): the systems' time steps that keep real time in Mushin's focus.
    // Each site's bytes are checked; they do nothing outside the focus.
    mushin::InstallLayers(reinterpret_cast<uintptr_t>(base));
    // Optional (MoveSolve.h): Jin's moves on his own clock in the move solve, and its probe.
    movesolve::Install(reinterpret_cast<uintptr_t>(base));
    mushin::InstallStorm(reinterpret_cast<uintptr_t>(base));
    // Optional (SyncStereo.h): native stereo's probe and second render, only with a word in
    // native_stereo.txt at start; every place checked by its bytes first.
    syncstereo::Install(reinterpret_cast<uintptr_t>(base), g_dir);
    // Optional (ViewNear.h): the near plane of the mod's views.
    if (std::memcmp(base + viewnear::kSetNearOffset, viewnear::kSetNearBytes,
                    sizeof(viewnear::kSetNearBytes)) == 0) {
        g_nearHook = safetyhook::create_mid(base + viewnear::kSetNearOffset, &OnSetNear);
    }
    Log(g_nearHook ? "near: View::SetNear +0x%X hooked"
                   : "near: View::SetNear +0x%X NOT hooked (other bytes); view_near.txt does "
                     "nothing",
        viewnear::kSetNearOffset);
    Log(g_steadyHook ? "steady: hooked (the volumes' blend)"
                     : "steady: the volumes' blend NOT hooked (other bytes); steady_render.txt "
                       "only caps the distances in big battles");
    if (g_grassTileHook && g_grassDrawHook) {
        Log("grass: hooked");
    } else {
        g_grassTileHook = {};
        g_grassDrawHook = {};
        Log("grass: hooks NOT installed; grass_detail.txt does nothing");
    }

    if (std::memcmp(base + nativedraw::kTimerOffset, nativedraw::kTimerBytes,
                    sizeof(nativedraw::kTimerBytes)) == 0) {
        g_swordTimerHook = safetyhook::create_mid(base + nativedraw::kTimerOffset,
                                                  &OnSwordTimer);
    }
    Log("draw: put-away timer hook %s",
        g_swordTimerHook ? "installed" : "NOT installed; the game still puts the sword away");

    // Optional: without it, dropped items land at the height of Jin's feet.
    groundray::Install(reinterpret_cast<uintptr_t>(base));

    // Optional: without it, Jin does not follow the player's steps.
    roommove::Install(reinterpret_cast<uintptr_t>(base));
    realhit::Install(reinterpret_cast<uintptr_t>(base));
    // damage_power.txt: Jin's MeleeDamage, if the stat getter is as expected (DamagePowerGame.h).
    damagepower::Install(reinterpret_cast<uintptr_t>(base));
    // dismember.txt: the game's dismemberment and the piece's hook (DismemberGame.h).
    dismember::Install(reinterpret_cast<uintptr_t>(base));
    // death_probe.txt / death_anims.txt: DROP_GADGET's log-only hook (DeathProbeGame.h).
    deathprobe::Install(reinterpret_cast<uintptr_t>(base), g_dir);
    // blood.txt: more blood, through the game's blood scale's readers (BloodGame.h).
    blood::Install(reinterpret_cast<uintptr_t>(base));
    // gash.txt: the game's ADD_BLOOD_AT_FIXED_POS for spots along a cut (GashGame.h).
    gash::Install(reinterpret_cast<uintptr_t>(base));
    // Jin's hair, mask and helmet in the view only: the empty-mesh skips (HeadwearGame.h).
    headwear::Install(reinterpret_cast<uintptr_t>(base));
    enemydodge::Install(reinterpret_cast<uintptr_t>(base));
    // Before fakeattack: plan_probe.txt's hook takes the start of the same function.
    enemydefend::Install(reinterpret_cast<uintptr_t>(base));
    // Optional: without it, a guarded swing shows only the sparks (EnemyReactionGame.h).
    enemyreaction::Install(reinterpret_cast<uintptr_t>(base));
    blockhit::Install(reinterpret_cast<uintptr_t>(base));
    arrows::Install(reinterpret_cast<uintptr_t>(base));
    // Before the hit log: its probes patch the start of +0xB164A0, which this checks.
    fakeattack::Install(reinterpret_cast<uintptr_t>(base),
                        GetFileAttributesW((g_dir + L"fake_attack.txt").c_str()) != INVALID_FILE_ATTRIBUTES ||
                            GetFileAttributesW((g_dir + L"plan_probe.txt").c_str()) != INVALID_FILE_ATTRIBUTES ||
                            GetFileAttributesW((g_dir + L"fake_guard.txt").c_str()) != INVALID_FILE_ATTRIBUTES);
    hitlog::Install(reinterpret_cast<uintptr_t>(base));
    // Logging only: the standoff probe (docs/STANDOFF-PLAN.md step 1).
    standoff::Install(reinterpret_cast<uintptr_t>(base),
                      GetFileAttributesW((g_dir + L"standoff_probe.txt").c_str()) !=
                          INVALID_FILE_ATTRIBUTES);
    attackers::Install(reinterpret_cast<uintptr_t>(base));
    enemies::Install(reinterpret_cast<uintptr_t>(base));
    // The enemies' noticing while Jin is crouched (sneak.txt notice, docs/SNEAK.md).
    sneak::InstallNotice(reinterpret_cast<uintptr_t>(base));

    // The palette hooks predate the camera lock. Their entries are per-object
    // instance data (commit b949fee), so two of them moved objects, not the
    // camera. They are research tools now, installed only on request.
    if (GetFileAttributesW((g_dir + L"legacy_camera_hooks.txt").c_str()) !=
        INVALID_FILE_ATTRIBUTES) {
        g_entryHook = safetyhook::create_mid(base + kBuilderEntry, &OnBuilderEntry);
        g_returnHook = safetyhook::create_mid(base + kBuilderReturn, &OnBuilderReturn);
        g_renderHook = safetyhook::create_mid(base + 0xAB412E, &OnRenderCamera);
        Log("camera: legacy palette hooks INSTALLED (they write instance data)");
    }

    g_controlRunning.store(true);
    g_controlThread = std::thread(ControlThread);
    autocal::Start(moduleDir);
    g_rigCursor = 0;
    g_rigScanRunning.store(true);
    g_rigScanThread = std::thread(RigScanThread);
    g_installed.store(true);
    Log("camera: hooks at module+0x%llX / +0x%llX; controls camera_target.txt / "
        "camera_yaw.txt in %ls",
        static_cast<unsigned long long>(kBuilderEntry),
        static_cast<unsigned long long>(kBuilderReturn), moduleDir.c_str());
}

void Stop() {
    if (!g_installed.exchange(false)) {
        return;
    }
    autocal::Stop();
    g_controlRunning.store(false);
    if (g_controlThread.joinable()) {
        g_controlThread.join();
    }
    g_rigScanRunning.store(false);
    if (g_rigScanThread.joinable()) {
        g_rigScanThread.join();
    }
    g_returnHook = {};
    g_entryHook = {};
    g_renderHook = {};
    g_postHook = {};
    g_viewHook = {};
    g_fovSetHook = {};
    g_projectionHook = {};
    g_modelPoseHook = {};
    g_grassTileHook = {};
    g_grassDrawHook = {};
    g_steadyHook = {};
    g_nearHook = {};
    g_swordTimerHook = {};
    g_ammoLaunchHook = {};
    groundray::Remove();
    roommove::Remove();
    realhit::Remove();
    deathprobe::Remove();
    enemydodge::Remove();
    enemydefend::Remove();
    enemyreaction::Remove();
    blockhit::Remove();
    hitlog::Remove();
    chihomura::Remove();
    fakeattack::Remove();
    standoff::Remove();
    attackers::Remove();
    enemies::Remove();
    sneak::RemoveNotice();
    infiniteresolve::Remove();
    jinbuffs::Remove();
    systemicdump::Remove();
}

bool TopUpGadget(int item) {
    const auto mode =
        static_cast<infinitearrows::Mode>(g_infiniteArrows.load(std::memory_order_relaxed));
    const int kind = torsogadgets::CraftKind(static_cast<torsogadgets::Item>(item));
    if (mode != infinitearrows::Mode::AllAmmo || kind < 0 || !g_mainImageBase) {
        return false;
    }
    // Jin's own bank, the one the game's setter picks (InfiniteArrows.h CountAt).
    const uintptr_t at = JinCraftCountAt(kind);
    int32_t count = -1;
    if (!at || !ReadBytes(at, &count, 4) || count != 0) {
        return false;
    }
    const bool ok = WriteInt32(at, 1);
    Log("gadgets: the %s count was 0: %s (infinite_arrows.txt says all ammo)",
        torsogadgets::Noun(static_cast<torsogadgets::Item>(item)),
        ok ? "set to 1, so RB can throw it" : "could NOT be set");
    return ok;
}

int SmokeBombCount() {
    return g_mainImageBase ? JinCraftCount(kagekubi::kCraftSmoke) : -1;
}

bool GiveSmokeBomb() {
    const uintptr_t at = g_mainImageBase ? JinCraftCountAt(kagekubi::kCraftSmoke) : 0;
    int32_t count = -1;
    if (!at || !ReadBytes(at, &count, 4) || count != 0) {
        return false;
    }
    const bool ok = WriteInt32(at, 1);
    Log("%s: smoke: Jin had no smoke bomb: %s (smoke cost 0)", kagekubi::kName,
        ok ? "one given, so RB throws it" : "one could NOT be given");
    return ok;
}

bool SpendSmokeBomb(int* left) {
    const uintptr_t at = g_mainImageBase ? JinCraftCountAt(kagekubi::kCraftSmoke) : 0;
    int32_t count = -1;
    if (!at || !ReadBytes(at, &count, 4) || count < 1) {
        if (left) *left = count;
        return false;
    }
    const bool ok = WriteInt32(at, count - 1);
    if (left) *left = ok ? count - 1 : count;
    return ok;
}

int GadgetCount(int item) {
    if (item < 0 || item >= torsogadgets::kItems) {
        return -1;
    }
    const int kind = torsogadgets::CraftKind(static_cast<torsogadgets::Item>(item));
    const int count = kind >= 0 ? JinCraftCount(kind) : -1;
    // infinite_arrows.txt "all": none left is still shown, and taking it gives one
    // (TopUpGadget), so throws can be tested without the game's pickups.
    const auto mode =
        static_cast<infinitearrows::Mode>(g_infiniteArrows.load(std::memory_order_relaxed));
    if (count == 0 && mode == infinitearrows::Mode::AllAmmo) {
        return -1;
    }
    return count;
}

int QuickFireTool(int want) {
    const uintptr_t pawn = g_heroPawn.load(std::memory_order_acquire);
    if (!pawn || !QuickFireFound()) {
        return -2;
    }
    if (want >= 0 && want < 31) {
        const uintptr_t at = QuickFireChoiceAt();
        int32_t choice = -1;
        if (at && ReadBytes(at, &choice, 4) && choice != want) {
            WriteInt32(at, want);
        }
    }
    int32_t tool = -2;
    if (!ReadBytes(pawn + kHeroQuickFire, &tool, 4) || tool < -1 || tool >= 31) {
        return -2;
    }
    return tool;
}

int QuickFireChoice(int want) {
    const uintptr_t pawn = g_heroPawn.load(std::memory_order_acquire);
    if (!pawn || !QuickFireFound()) {
        return -2;
    }
    const uintptr_t at = QuickFireChoiceAt();
    int32_t choice = -2;
    if (!at || !ReadBytes(at, &choice, 4) || choice < -1 || choice >= 31) {
        return -2;  // not readable, or not a tool: nothing is written over it
    }
    if (want >= 0 && want < 31 && choice != want) {
        WriteInt32(at, want);
    }
    return choice;
}

uint64_t GadgetLaunchFound() {
    return g_gadgetLaunchFound.load(std::memory_order_acquire);
}

bool DirectThrowReady() { return smokeatpoint::ThrowReady(); }

void ReleaseGadget(const GadgetRelease& release) {
    std::lock_guard lock(g_releaseMutex);
    if (g_releaseCount < kMostReleases) {
        g_releases[g_releaseCount++] = release;
    }
}

bool TakeGadgetFallback(GadgetRelease* out) {
    std::lock_guard lock(g_releaseMutex);
    if (g_fallbackCount == 0) {
        return false;
    }
    *out = g_fallbacks[0];
    for (int i = 1; i < g_fallbackCount; ++i) {
        g_fallbacks[i - 1] = g_fallbacks[i];
    }
    --g_fallbackCount;
    return true;
}

int RenderedEye() {
    return g_cameraEye.load(std::memory_order_relaxed);
}

bool RecordSecondEye() {
    capture::RenderedView view;
    uint64_t frame = 0;
    {
        std::lock_guard lock(g_secondEyeMutex);
        if (!g_secondEyeReady) {
            return false;
        }
        g_secondEyeReady = false;
        view = g_secondEye;
        frame = g_secondEyeFrame;
    }
    RecordView(frame + 1, view);
    return true;
}

capture::RenderedView RenderedViewFor(uint64_t presentFrame) {
    // Frame N is presented after N-1 others. State recorded at N-1 belongs to it
    // with no render-ahead; each queued frame moves the match one entry back.
    const uint64_t back = 1 + static_cast<uint64_t>(g_poseLatency.load(std::memory_order_relaxed));
    const uint64_t target = presentFrame > back ? presentFrame - back : 0;
    std::lock_guard lock(g_viewMutex);
    const uint64_t available = g_viewCount < 32 ? g_viewCount : 32;
    for (uint64_t i = 0; i < available; ++i) {
        const ViewRecord& record = g_viewHistory[(g_viewCount - 1 - i) % 32];
        if (record.frame <= target) {
            // The floating UI: an image whose newest record is long before it was not posed
            // by the mod at all (the game stopped posing its camera: a menu, the map or a
            // loading screen). Without it, such an image was shown from the last pose the
            // mod set, as if the head were still there.
            if (xr::FloatingUiOn() && floatui::Stale(record.frame, target)) {
                capture::RenderedView stale;
                stale.why = floatui::Why::Stale;
                return stale;
            }
            return record.view;
        }
    }
    return {};
}

bool GetSnapshot(Snapshot* out) {
    if (!out) {
        return false;
    }
    const uint32_t first = g_snapshotSeq.load(std::memory_order_acquire);
    if (first & 1u) {
        return false;
    }
    *out = g_snapshot;
    const uint32_t second = g_snapshotSeq.load(std::memory_order_acquire);
    return first == second && out->valid;
}

bool GetEyePose(EyePose* out) {
    if (!out) {
        return false;
    }
    for (int attempt = 0; attempt < 3; ++attempt) {
        const uint32_t first = g_eyeSeq.load(std::memory_order_acquire);
        if (first & 1u) {
            continue;
        }
        *out = g_eyePose;
        const uint32_t second = g_eyeSeq.load(std::memory_order_acquire);
        if (first == second) {
            return out->valid;
        }
    }
    return false;
}

}  // namespace tsv::camera




























