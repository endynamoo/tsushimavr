// Camera probe: intercept the transform-batch builder that writes the camera
// palette. The builder entry is module+0xEDEEF0 and its destination base is
// rcx+0x80; the camera entry is at base+0x240. A return hook at
// module+0xB2E1BC applies a live yaw offset to a chosen base.
//
// The same post-process hook also runs a read-only skeleton probe once a second:
// it scans the transform job's TRS source array ([rbx+0x168], stride 0x30,
// count at [rbx+0xF8]) and logs the records whose position is within 250 cm of
// the last camera pose position (module+0x806E50), i.e. the bones around the
// first-person head. Nothing is written.
//
// Live controls (polled every 500 ms, next to the DLL):
//   camera_target.txt  one hex base address (the palette base to modify)
//   camera_yaw.txt     one float, degrees (0 disables the write)
// With no target, the hook only logs unique camera-like palette bases so the
// right one can be chosen without guessing.

#include "game/CameraProbe.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <thread>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "game/ProxyInput.h"
#include "platform/CallSiteState.h"
#include "platform/PatternScan.h"
#include "xr/HeadTracking.h"

namespace tsv::camera {
namespace {

constexpr uintptr_t kBuilderEntry = 0xEDEEF0;   // rcx = destination - 0x80
constexpr uintptr_t kBuilderReturn = 0xB2E1BC;  // after the builder call
constexpr uintptr_t kCameraOffset = 0x240;

SafetyHookMid g_entryHook;
SafetyHookMid g_returnHook;
SafetyHookMid g_renderHook;
SafetyHookMid g_postHook;
SafetyHookMid g_viewHook;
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

// Last camera pose position seen at the pose-copy hook (module+0x806E50).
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

// Seqlock publish of the pose-path eye pose. The three basis triples are stored
// as-is; ProxyInput rebuilds the proper frame and logs viewSign once.
void PublishEyePose(const float matrix[16], uint64_t tickMs) {
    const float rx = matrix[0];
    const float ry = matrix[1];
    const float rz = matrix[2];
    const float ux = matrix[4];
    const float uy = matrix[5];
    const float uz = matrix[6];
    const float vx = matrix[8];
    const float vy = matrix[9];
    const float vz = matrix[10];
    const float cx = uy * vz - uz * vy;
    const float cy = uz * vx - ux * vz;
    const float cz = ux * vy - uy * vx;
    g_eyeSeq.fetch_add(1, std::memory_order_acq_rel);
    g_eyePose.right[0] = rx;
    g_eyePose.right[1] = ry;
    g_eyePose.right[2] = rz;
    g_eyePose.up[0] = ux;
    g_eyePose.up[1] = uy;
    g_eyePose.up[2] = uz;
    g_eyePose.view[0] = vx;
    g_eyePose.view[1] = vy;
    g_eyePose.view[2] = vz;
    g_eyePose.position[0] = matrix[12];
    g_eyePose.position[1] = matrix[13];
    g_eyePose.position[2] = matrix[14];
    g_eyePose.viewSign = cx * vx + cy * vy + cz * vz;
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

void OnPoseCopy(SafetyHookContext& ctx) {
    const uintptr_t view = static_cast<uintptr_t>(ctx.rcx);
    const uintptr_t pose = static_cast<uintptr_t>(ctx.rdx);
    if (view) {
        g_lastView.store(view, std::memory_order_relaxed);
    }
    static uint64_t lastRigLog = 0;
    if (GetTickCount64() - lastRigLog >= 2000) {
        lastRigLog = GetTickCount64();
        __try {
            const uintptr_t cam = *reinterpret_cast<const uintptr_t*>(view + 0x730);
            const uintptr_t rig = cam ? *reinterpret_cast<const uintptr_t*>(cam + 0x38) : 0;
            const uintptr_t palette = rig ? *reinterpret_cast<const uintptr_t*>(rig + 0x278) : 0;
            Log("rig: cam=%p rig=%p palette=%p", reinterpret_cast<void*>(cam),
                reinterpret_cast<void*>(rig), reinterpret_cast<void*>(palette));
            if (palette) {
                for (int index = 0; index < 256; ++index) {
                    float m[16]{};
                    const uintptr_t entry = palette + (index + 1) * 0x40;
                    if (!ReadMatrix(entry, m)) {
                        break;
                    }
                    if (std::fabs(m[15] - 1.0f) > 0.01f) {
                        break;
                    }
                    Log("rig: bone=%d p=(%.2f,%.2f,%.2f)", index, m[12], m[13], m[14]);
                }
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            Log("rig: read failed");
        }
    }
    float values[16]{};
    if (!ReadMatrix(pose, values)) {
        return;
    }
    const float boom = g_headAnchorBoom.load(std::memory_order_relaxed);
    const float eyeHeight = g_eyeHeight.load(std::memory_order_relaxed);
    const float upOffset = g_up.load(std::memory_order_relaxed);
    if (boom != 0.0f || eyeHeight != 0.0f) {
        const float upHeight = g_upHeight.load(std::memory_order_relaxed);
        values[12] += values[0] * boom + values[4] * eyeHeight + values[8] * upHeight;
        values[13] += values[1] * boom + values[5] * eyeHeight + values[9] * upHeight;
        values[14] += values[2] * boom + values[6] * eyeHeight + values[10] * upHeight;
        WriteMatrix(pose, values);
    }
    // Publish the final pose position for the skeleton bone probe. In first
    // person this is the head position, so bones within a couple of metres can
    // be found by position alone.
    g_poseX.store(values[12], std::memory_order_relaxed);
    g_poseY.store(values[13], std::memory_order_relaxed);
    g_poseZ.store(values[14], std::memory_order_relaxed);
    g_poseValid.store(true, std::memory_order_relaxed);
    const uint64_t now = GetTickCount64();
    PublishEyePose(values, now);
    // Latch the proxy input/anchor for this game frame. Read-only: the pose
    // path is the only source with the final eye pose in game cm.
    proxy::CaptureFromPosePath();
    static uint64_t lastCopyLog = 0;
    if (now - lastCopyLog >= 1000) {
        lastCopyLog = now;
        Log("camera: pose copy view=%p pose=%p p=(%.2f,%.2f,%.2f) f=(%.2f,%.2f,%.2f)",
            reinterpret_cast<void*>(view), reinterpret_cast<void*>(pose), values[12], values[13],
            values[14], values[8], values[9], values[10]);
    }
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
// The palette build job (0xB2E090, called from the transform dispatcher) only
// converts 0x30-stride TRS records to 0x40 matrices and applies the model
// matrix, so it never touches a parent index. The two places a parent table
// could still be reached from that job are:
//   [job+0xB0]  an int32 array of [job+0xF4] entries copied in from the job's
//               buffer object ([buffer+0x10]) at the top of 0xB2E090;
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
uintptr_t g_mainImageBase = 0;
uintptr_t g_mainImageEnd = 0;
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

        // Bone nodes store the palette directly at +0x278 (Ghidra 0x93AE40:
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
        // palette (Ghidra 0x93AEF0). This is the camera/bone-attachment route.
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
    Log("rigscan: watching 1/s (budget=%llu MB and %llu ms per pass, module=%p..%p)",
        static_cast<unsigned long long>(kRigBytesPerPass / (1024 * 1024)),
        static_cast<unsigned long long>(kRigMsPerPass),
        reinterpret_cast<void*>(g_mainImageBase), reinterpret_cast<void*>(g_mainImageEnd));
    uint64_t lastPass = 0;
    while (g_rigScanRunning.load(std::memory_order_relaxed)) {
        const uint64_t now = GetTickCount64();
        if (g_poseValid.load(std::memory_order_relaxed) && now - lastPass >= 1000) {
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
    ProbeSkeletonBones(static_cast<uintptr_t>(ctx.rbx), now);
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

    g_entryHook = safetyhook::create_mid(base + kBuilderEntry, &OnBuilderEntry);
    g_returnHook = safetyhook::create_mid(base + kBuilderReturn, &OnBuilderReturn);
    g_renderHook = safetyhook::create_mid(base + 0xAB3C3E, &OnRenderCamera);
    g_postHook = safetyhook::create_mid(base + 0xB2E309, &OnPostProcess);
    g_viewHook = safetyhook::create_mid(base + 0x806E50, &OnPoseCopy);
    if (!g_entryHook || !g_returnHook || !g_renderHook || !g_postHook || !g_viewHook) {
        Log("camera: hook installation FAILED (entry=%d return=%d)", bool(g_entryHook),
            bool(g_returnHook));
        return;
    }

    g_controlRunning.store(true);
    g_controlThread = std::thread(ControlThread);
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




























