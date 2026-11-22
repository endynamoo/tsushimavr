#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "game/ProxyPose.h"

namespace tsv::proxy {

// CPU copy of the parsed proxy asset. Positions are the bind-world rest mesh in
// body space: centimetres, +X forward, +Y left, +Z up (right-handed). At rest
// the skin matrices are identity within 1.6e-4 cm (docs/PROXY-BODY-PLAN.md §8),
// so the stored positions are already the rest pose.
struct Mesh {
    std::vector<float> positions;  // xyz per vertex
    std::vector<float> normals;    // xyz per vertex
    std::vector<uint16_t> joints;  // 4 per vertex
    std::vector<float> weights;    // 4 per vertex
    std::vector<uint16_t> indices;
};

// Canonical joint roles (docs/PROXY-BODY-PLAN.md appendix B). The body asset
// keeps the full 656-joint palette, so these indices are stable.
inline constexpr int kJointRoot = 0;
inline constexpr int kJointHips = 3;
inline constexpr int kJointSpine = 7;   // mid-spine representative of 4/5/7/10
inline constexpr int kJointChest = 10;
inline constexpr int kJointHead = 18;
inline constexpr int kJointLeftHand = 513;
inline constexpr int kJointRightHand = 561;

// Rest-pose anchors in proxy body space (cm, +X forward, +Y left, +Z up),
// composed from the asset's parent-local TRS when the file loads. When no
// asset is available the fields keep the measured GLB values (the same numbers
// as docs/PROXY-BODY-PLAN.md §1) and valid stays false.
struct RestPose {
    bool valid = false;
    float hips[3] = {4.120f, 0.010f, 100.650f};
    float spine[3] = {2.733f, 0.010f, 118.615f};
    float chest[3] = {-0.254f, 0.010f, 131.082f};
    float head[3] = {7.196f, -0.030f, 165.871f};
};

// Skeleton records as read from the JINPROXY asset. inverseBind is row-vector
// DirectXMath convention (translation row 3), matching ProxyPose::BoneInput.
struct BoneRecord {
    int32_t parent = -1;
    float restT[3] = {0.0f, 0.0f, 0.0f};
    float restQ[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    float restS[3] = {1.0f, 1.0f, 1.0f};
    float inverseBind[16] = {1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f,
                             0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f};
};

struct BoneSet {
    uint32_t lod = 0;
    uint32_t flags = 0;
    std::vector<BoneRecord> bones;
};

// Parses assets\proxy_body.bin produced by tools/ik_prototype/skinned_proxy.py.
// Read-only: the game's animation/palette is not touched.
bool Load(const std::wstring& path);
void Stop();

// Thread-safe copy of the last successfully loaded mesh. Empty until Load()
// succeeds; safe to call from the render thread.
Mesh Snapshot();

// Thread-safe copy of the composed rest anchors. safe to call any time; when
// Load() has not run the measured fallback positions are returned with
// valid=false so a caller can log which source it used.
RestPose RestPoseSnapshot();

// Thread-safe copy of the parsed skeleton. Empty until Load() succeeds.
BoneSet BoneSnapshot();

// Runs the deterministic ProxyPose self-test against the loaded asset (or the
// synthetic suite alone when no asset loaded) and logs
// "proxypose: selftest ..." lines. Safe to call from Probe::Start.
proxypose::SelfTestReport PoseSelfTest();

}  // namespace tsv::proxy
