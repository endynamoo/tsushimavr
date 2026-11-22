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

// Last camera pose position seen at the pose-copy hook (module+0x806E50).
// In first person this is Jin's head, which is the anchor for the skeleton
// bone probe below.
std::atomic<float> g_poseX{0.0f};
std::atomic<float> g_poseY{0.0f};
std::atomic<float> g_poseZ{0.0f};
std::atomic<bool> g_poseValid{false};

void PublishSnapshot(const float matrix[16]) {
    g_snapshotSeq.fetch_add(1, std::memory_order_acq_rel);
    for (int i = 0; i < 3; ++i) {
        g_snapshot.right[i] = matrix[i];
        g_snapshot.up[i] = matrix[4 + i];
        g_snapshot.forward[i] = matrix[8 + i];
        g_snapshot.position[i] = matrix[12 + i];
    }
    g_snapshot.valid = true;
    g_snapshotSeq.fetch_add(1, std::memory_order_acq_rel);
    static bool logged = false;
    if (!logged) {
        logged = true;
        Log("camera: snapshot pos=(%.2f,%.2f,%.2f)", matrix[12], matrix[13], matrix[14]);
    }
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
    static uint64_t lastCopyLog = 0;
    const uint64_t now = GetTickCount64();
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

void OnPostProcess(SafetyHookContext& ctx) {
    // Publish the transform object so hw.trigger can be armed with rbx=caller.
    sites::PublishCameraCaller(static_cast<uintptr_t>(ctx.rbx));
    const uint64_t now = GetTickCount64();
    ProbeSkeletonBones(static_cast<uintptr_t>(ctx.rbx), now);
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

}  // namespace tsv::camera


























