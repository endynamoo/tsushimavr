// Renders the proxy body's bind-world (rest) mesh on top of the XR eye image.
// This is a debug/validation path: it reads only the proxy asset, never the
// game's animation palette, and it owns its root signature, PSO and dynamic
// vertex buffer so it cannot be broken by the OBJ MeshRenderer.

#include "game/ProxyRenderer.h"

#include <d3dcompiler.h>
#include <DirectXMath.h>
#include <windows.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include "common/Log.h"
#include "game/HandMount.h"
#include "game/ProxyBody.h"
#include "game/ProxyInput.h"
#include "game/ProxyPose.h"
#include "xr/HeadTracking.h"

namespace tsv::proxyrender {
namespace {

struct Vertex {
    float position[3];
    float normal[3];
};
static_assert(sizeof(Vertex) == 24, "proxy render vertex must be 24 bytes");

ID3D12RootSignature* g_root = nullptr;
ID3D12PipelineState* g_pso = nullptr;
ID3D12Resource* g_vertexBuffer = nullptr;
D3D12_VERTEX_BUFFER_VIEW g_vertexView{};

// Body-space triangle soup (centimetres, rest pose). Rebuilt into world space in
// the dynamic upload buffer once per eye.
std::vector<Vertex> g_soup;
uint32_t g_sourceVertices = 0;
uint32_t g_triangles = 0;
bool g_ready = false;
bool g_firstDraw = false;

// Articulation: the proxy owns a 656-joint skeleton; each frame the grip/HMD
// snapshot drives spine/neck/head + two-bone arm IK, then CPU skinning replaces
// the rest soup with posed vertices. Falls back to rest when inputs are absent.
tsv::proxypose::Skeleton g_skeleton;
tsv::proxypose::Pose g_pose;
std::vector<tsv::proxypose::VertexInput> g_skinVertices;
std::vector<uint16_t> g_indices;
std::vector<tsv::proxypose::Vec3> g_posedPositions;
std::vector<tsv::proxypose::Vec3> g_posedNormals;
bool g_skeletonReady = false;
uint32_t g_lastPoseSequence = 0;

// Continuous elbow-pole state per hand (left=0, right=1), in body centimetres.
tsv::proxypose::Vec3 g_polePrev[2] = {{0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}};
bool g_poleValid[2] = {false, false};
bool g_firstArticulated = false;
std::wstring g_exeDir;

// XR session focus counter. A desktop/headset round-trip bumps it and
// invalidates the tracking origin: all cached pose/pole state must restart.
uint64_t g_lastSessionEpoch = 0;
uint64_t g_lastGripRejectLog[2] = {0, 0};

// Latched on the first draw so both eyes project the same world-space body.
// A supplied worldAnchor overrides the position on every call.
bool g_bodyLatched = false;
DirectX::XMFLOAT3 g_latchedAnchor{};
DirectX::XMFLOAT3 g_latchedForward{};
DirectX::XMFLOAT3 g_latchedLeft{};

constexpr float kMetresPerCm = 0.01f;
constexpr float kDefaultDistance = 1.5f;
constexpr float kDefaultEyeDrop = 1.6f;

bool ReadFlagFile(const std::wstring& path) {
    const DWORD attributes = GetFileAttributesW(path.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_DIRECTORY)) {
        return false;
    }
    HANDLE handle = CreateFileW(path.c_str(), GENERIC_READ,
                                FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        // Present but unreadable: treat presence as ON, like other debug flags.
        return true;
    }
    char text[32]{};
    DWORD read = 0;
    ReadFile(handle, text, sizeof(text) - 1, &read, nullptr);
    CloseHandle(handle);

    size_t index = 0;
    while (index < read && std::isspace(static_cast<unsigned char>(text[index]))) {
        ++index;
    }
    std::string token;
    while (index < read && !std::isspace(static_cast<unsigned char>(text[index])) &&
           token.size() < 16) {
        token.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(text[index]))));
        ++index;
    }
    if (token == "0" || token == "off" || token == "false" || token == "no") {
        return false;
    }
    return true;
}

bool CompileShaders(ID3DBlob** vs, ID3DBlob** ps) {
    static const char* shader = R"(
cbuffer ProxyFrame : register(b0) {
    float4x4 viewProj;
    float4 tint;
};
struct VSIn {
    float3 position : POSITION;
    float3 normal : NORMAL;
};
struct VSOut {
    float4 position : SV_Position;
    float3 normal : NORMAL;
};
VSOut VSMain(VSIn input) {
    VSOut output;
    output.position = mul(float4(input.position, 1.0), viewProj);
    output.normal = input.normal;
    return output;
}
float4 PSMain(VSOut input) : SV_Target {
    float3 n = normalize(input.normal);
    float light = saturate(dot(n, normalize(float3(0.35, 0.8, -0.45))));
    float3 color = tint.rgb * (0.30 + 0.70 * light);
    return float4(color, 1.0);
}
)";
    ID3DBlob* error = nullptr;
    HRESULT hr = D3DCompile(shader, std::strlen(shader), "proxy", nullptr, nullptr, "VSMain",
                            "vs_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, vs, &error);
    if (FAILED(hr)) {
        Log("proxy: VS compile failed: %s",
            error ? static_cast<const char*>(error->GetBufferPointer()) : "?");
        if (error) error->Release();
        return false;
    }
    hr = D3DCompile(shader, std::strlen(shader), "proxy", nullptr, nullptr, "PSMain", "ps_5_0",
                    D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, ps, &error);
    if (FAILED(hr)) {
        Log("proxy: PS compile failed: %s",
            error ? static_cast<const char*>(error->GetBufferPointer()) : "?");
        if (error) error->Release();
        (*vs)->Release();
        *vs = nullptr;
        return false;
    }
    if (error) error->Release();
    return true;
}

void LogDeviceMessages(ID3D12Device* device) {
    ID3D12InfoQueue* info = nullptr;
    if (FAILED(device->QueryInterface(IID_PPV_ARGS(&info))) || !info) {
        return;
    }
    const UINT64 count = info->GetNumStoredMessages();
    for (UINT64 i = 0; i < count; ++i) {
        SIZE_T size = 0;
        info->GetMessage(i, nullptr, &size);
        if (size == 0) continue;
        std::vector<char> buffer(size);
        auto* message = reinterpret_cast<D3D12_MESSAGE*>(buffer.data());
        if (SUCCEEDED(info->GetMessage(i, message, &size))) {
            Log("proxy: debug: %s", message->pDescription);
        }
    }
    info->Release();
}

}  // namespace

uint32_t RetargetShoulderWeights(std::vector<tsv::proxypose::VertexInput>& vertices,
                                 const tsv::proxypose::Skeleton& skeleton);

bool Enabled(const std::wstring& exeDir) {
    static uint64_t lastCheck = 0;
    static bool known = false;
    static bool enabled = false;

    const uint64_t now = GetTickCount64();
    if (known && now - lastCheck < 1000) {
        return enabled;
    }
    lastCheck = now;

    const bool body = ReadFlagFile(exeDir + L"proxy_body.txt");
    const bool render = ReadFlagFile(exeDir + L"proxy_render.txt");
    const bool next = body || render;

    if (!known || next != enabled) {
        const bool was = known;
        known = true;
        if (next && !enabled) {
            g_bodyLatched = false;  // re-anchor the next time the flag is enabled
        }
        enabled = next;
        if (next) {
            Log("proxy: render ON (%s)", body ? "proxy_body.txt" : "proxy_render.txt");
        } else if (was) {
            Log("proxy: render OFF");
        }
    }
    return enabled;
}

bool Initialize(ID3D12Device* device, DXGI_FORMAT rtvFormat, const std::wstring& exeDir) {
    if (g_ready) {
        return true;
    }
    if (!device || rtvFormat == DXGI_FORMAT_UNKNOWN) {
        return false;
    }
    g_exeDir = exeDir;

    tsv::proxy::Mesh mesh = tsv::proxy::Snapshot();
    if (mesh.positions.empty() && !exeDir.empty()) {
        // The probe normally loads the asset at startup; this fallback keeps the
        // renderer independent if it starts before the probe's load completes.
        tsv::proxy::Load(exeDir + L"assets\\proxy_body.bin");
        mesh = tsv::proxy::Snapshot();
    }
    if (mesh.positions.empty() || mesh.indices.empty()) {
        Log("proxy: renderer waiting for proxy_body.bin");
        return false;
    }

    const size_t vertexCount = mesh.positions.size() / 3;
    if (mesh.normals.size() != mesh.positions.size() || vertexCount == 0 ||
        vertexCount > 1000000 || mesh.indices.size() % 3 != 0) {
        Log("proxy: renderer rejected mesh (verts=%zu normals=%zu indices=%zu)",
            vertexCount, mesh.normals.size() / 3, mesh.indices.size());
        return false;
    }
    for (const uint16_t index : mesh.indices) {
        if (index >= vertexCount) {
            Log("proxy: renderer rejected index %u >= %zu", index, vertexCount);
            return false;
        }
    }

    std::vector<Vertex> soup(mesh.indices.size());
    for (size_t i = 0; i < mesh.indices.size(); ++i) {
        const size_t source = static_cast<size_t>(mesh.indices[i]) * 3;
        soup[i].position[0] = mesh.positions[source + 0];
        soup[i].position[1] = mesh.positions[source + 1];
        soup[i].position[2] = mesh.positions[source + 2];
        soup[i].normal[0] = mesh.normals[source + 0];
        soup[i].normal[1] = mesh.normals[source + 1];
        soup[i].normal[2] = mesh.normals[source + 2];
    }

    const UINT bufferSize = static_cast<UINT>(soup.size() * sizeof(Vertex));
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_UPLOAD;
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    desc.Width = bufferSize;
    desc.Height = 1;
    desc.DepthOrArraySize = 1;
    desc.MipLevels = 1;
    desc.Format = DXGI_FORMAT_UNKNOWN;
    desc.SampleDesc = {1, 0};
    desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    HRESULT hr = device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
                                                 D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                                                 IID_PPV_ARGS(&g_vertexBuffer));
    if (FAILED(hr)) {
        Log("proxy: vertex buffer creation failed (0x%08X)", static_cast<unsigned>(hr));
        Stop();
        return false;
    }

    D3D12_ROOT_PARAMETER parameter{};
    parameter.ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    parameter.Constants.ShaderRegister = 0;
    parameter.Constants.RegisterSpace = 0;
    parameter.Constants.Num32BitValues = 20;  // row-major view-projection + tint
    parameter.ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    D3D12_ROOT_SIGNATURE_DESC rootDesc{};
    rootDesc.NumParameters = 1;
    rootDesc.pParameters = &parameter;
    rootDesc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

    ID3DBlob* serialized = nullptr;
    ID3DBlob* error = nullptr;
    hr = D3D12SerializeRootSignature(&rootDesc, D3D_ROOT_SIGNATURE_VERSION_1, &serialized, &error);
    if (FAILED(hr)) {
        Log("proxy: root signature serialize failed (0x%08X)%s%s", static_cast<unsigned>(hr),
            error ? ": " : "",
            error ? static_cast<const char*>(error->GetBufferPointer()) : "");
        if (error) error->Release();
        Stop();
        return false;
    }
    hr = device->CreateRootSignature(0, serialized->GetBufferPointer(), serialized->GetBufferSize(),
                                     IID_PPV_ARGS(&g_root));
    serialized->Release();
    if (FAILED(hr)) {
        Log("proxy: root signature creation failed (0x%08X)", static_cast<unsigned>(hr));
        Stop();
        return false;
    }

    ID3DBlob* vs = nullptr;
    ID3DBlob* ps = nullptr;
    if (!CompileShaders(&vs, &ps)) {
        Stop();
        return false;
    }

    D3D12_INPUT_ELEMENT_DESC layout[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0,
         D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
        {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12,
         D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0},
    };
    D3D12_GRAPHICS_PIPELINE_STATE_DESC pso{};
    pso.pRootSignature = g_root;
    pso.VS = {vs->GetBufferPointer(), vs->GetBufferSize()};
    pso.PS = {ps->GetBufferPointer(), ps->GetBufferSize()};
    pso.InputLayout = {layout, 2};
    pso.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    pso.RTVFormats[0] = rtvFormat;
    pso.NumRenderTargets = 1;
    pso.SampleDesc = {1, 0};
    pso.SampleMask = 0xFFFFFFFF;
    pso.NodeMask = 0;
    pso.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    pso.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    pso.RasterizerState.FrontCounterClockwise = FALSE;
    pso.DepthStencilState.DepthEnable = FALSE;
    pso.DepthStencilState.StencilEnable = FALSE;
    pso.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    hr = device->CreateGraphicsPipelineState(&pso, IID_PPV_ARGS(&g_pso));
    vs->Release();
    ps->Release();
    if (FAILED(hr)) {
        Log("proxy: PSO creation failed (0x%08X)", static_cast<unsigned>(hr));
        LogDeviceMessages(device);
        Stop();
        return false;
    }

    g_vertexView.BufferLocation = g_vertexBuffer->GetGPUVirtualAddress();
    g_vertexView.SizeInBytes = bufferSize;
    g_vertexView.StrideInBytes = sizeof(Vertex);

    g_soup = std::move(soup);
    g_sourceVertices = static_cast<uint32_t>(vertexCount);
    g_triangles = static_cast<uint32_t>(g_soup.size() / 3);

    // Build the articulation skeleton + skin vertices from the same asset.
    g_indices = mesh.indices;
    g_skinVertices.resize(vertexCount);
    for (size_t v = 0; v < vertexCount; ++v) {
        tsv::proxypose::VertexInput& sv = g_skinVertices[v];
        sv.position = {mesh.positions[v * 3], mesh.positions[v * 3 + 1],
                       mesh.positions[v * 3 + 2]};
        sv.normal = {mesh.normals[v * 3], mesh.normals[v * 3 + 1], mesh.normals[v * 3 + 2]};
        for (int k = 0; k < 4; ++k) {
            sv.joints[k] = mesh.joints[v * 4 + k];
            sv.weights[k] = mesh.weights[v * 4 + k];
        }
    }
    const tsv::proxy::BoneSet boneSet = tsv::proxy::BoneSnapshot();
    if (!boneSet.bones.empty()) {
        std::vector<tsv::proxypose::BoneInput> bones(boneSet.bones.size());
        for (size_t b = 0; b < boneSet.bones.size(); ++b) {
            const tsv::proxy::BoneRecord& rec = boneSet.bones[b];
            tsv::proxypose::BoneInput& bi = bones[b];
            bi.parent = rec.parent;
            bi.restT = {rec.restT[0], rec.restT[1], rec.restT[2]};
            bi.restQ = {rec.restQ[0], rec.restQ[1], rec.restQ[2], rec.restQ[3]};
            bi.restS = {rec.restS[0], rec.restS[1], rec.restS[2]};
            std::memcpy(bi.inverseBind.m, rec.inverseBind, sizeof(bi.inverseBind.m));
        }
        std::string error;
        g_skeletonReady = g_skeleton.Build(bones.data(), static_cast<uint32_t>(bones.size()),
                                           &error);
        if (g_skeletonReady) {
            g_pose.ResetToRest(g_skeleton);
            g_posedPositions.resize(vertexCount);
            g_posedNormals.resize(vertexCount);
            const uint32_t retargeted = RetargetShoulderWeights(g_skinVertices, g_skeleton);
            Log("proxy: articulation ready joints=%u shoulder_retarget=%u",
                g_skeleton.Count(), retargeted);
        } else {
            Log("proxy: articulation skeleton build failed: %s", error.c_str());
        }
    }

    g_ready = true;
    Log("proxy: renderer ready verts=%u tris=%u render_verts=%u", g_sourceVertices, g_triangles,
        static_cast<uint32_t>(g_soup.size()));
    return true;
}

// Drive the proxy skeleton from the live grip/HMD snapshot and CPU-skin the mesh
// into g_soup. Runs once per input frame (both eyes reuse the posed soup). When
// inputs are absent the body stays at rest. Pure proxy math: no game palette.

// Small local quaternion helpers: (x, y, z, w), active, q1 * q2 applies q2
// first. ProxyPose has no public free functions for these.
tsv::proxypose::Quat MultiplyQuat(const tsv::proxypose::Quat& a,
                                  const tsv::proxypose::Quat& b) {
    return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
            a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
            a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w,
            a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}

tsv::proxypose::Quat NormalizeQuat(const tsv::proxypose::Quat& q) {
    const float length = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    if (!(length > 1.0e-6f) || !std::isfinite(length)) {
        return {};
    }
    return {q.x / length, q.y / length, q.z / length, q.w / length};
}

tsv::proxypose::Vec3 RotateVector(const tsv::proxypose::Quat& q,
                                  const tsv::proxypose::Vec3& v) {
    const float tx = 2.0f * (q.y * v.z - q.z * v.y);
    const float ty = 2.0f * (q.z * v.x - q.x * v.z);
    const float tz = 2.0f * (q.x * v.y - q.y * v.x);
    return {v.x + q.w * tx + (q.y * tz - q.z * ty),
            v.y + q.w * ty + (q.z * tx - q.x * tz),
            v.z + q.w * tz + (q.x * ty - q.y * tx)};
}

tsv::proxypose::Quat AxisAngleQuat(const tsv::proxypose::Vec3& axis, float radians) {
    const float half = radians * 0.5f;
    const float s = std::sin(half);
    return {axis.x * s, axis.y * s, axis.z * s, std::cos(half)};
}

// Shoulder follow: rotate the clavicle a fraction of the way toward the wrist
// target so the shoulder girdle moves with the arm (docs/REVIEW-VRIK.md §6).
// Without this the shoulder mesh stays put while the upper arm swings to the
// hand. Clamped small so it cannot dislocate the girdle.
void ApplyClavicleFollow(tsv::proxypose::Pose& pose, const tsv::proxypose::Skeleton& skeleton,
                         int hand, const tsv::proxypose::Vec3& wrist) {
    const uint32_t clavicle = hand == 0 ? tsv::proxypose::kLeftClavicle
                                        : tsv::proxypose::kRightClavicle;
    const uint32_t upper =
        hand == 0 ? tsv::proxypose::kLeftUpperArm : tsv::proxypose::kRightUpperArm;
    const auto parent = static_cast<uint32_t>(skeleton.bones[clavicle].parent);
    if (parent >= skeleton.Count()) {
        return;
    }
    const tsv::proxypose::Vec3 c = pose.Position(clavicle);
    const tsv::proxypose::Vec3 s = pose.Position(upper);
    tsv::proxypose::Vec3 cur = {s.x - c.x, s.y - c.y, s.z - c.z};
    tsv::proxypose::Vec3 want = {wrist.x - c.x, wrist.y - c.y, wrist.z - c.z};
    const float curLen = std::sqrt(cur.x * cur.x + cur.y * cur.y + cur.z * cur.z);
    const float wantLen = std::sqrt(want.x * want.x + want.y * want.y + want.z * want.z);
    if (curLen < 1.0e-4f || wantLen < 1.0e-4f) {
        return;
    }
    cur = {cur.x / curLen, cur.y / curLen, cur.z / curLen};
    want = {want.x / wantLen, want.y / wantLen, want.z / wantLen};
    const float dot = cur.x * want.x + cur.y * want.y + cur.z * want.z;
    if (dot > 0.9995f) {
        return;
    }
    tsv::proxypose::Vec3 axis = {cur.y * want.z - cur.z * want.y,
                                 cur.z * want.x - cur.x * want.z,
                                 cur.x * want.y - cur.y * want.x};
    const float axisLen = std::sqrt(axis.x * axis.x + axis.y * axis.y + axis.z * axis.z);
    if (axisLen < 1.0e-5f) {
        return;
    }
    axis = {axis.x / axisLen, axis.y / axisLen, axis.z / axisLen};
    float angle = std::acos(dot < -1.0f ? -1.0f : (dot > 1.0f ? 1.0f : dot)) * 0.30f;
    const float kMaxFollow = 20.0f * 3.14159265f / 180.0f;
    if (angle > kMaxFollow) {
        angle = kMaxFollow;
    }
    const tsv::proxypose::Quat delta = AxisAngleQuat(axis, angle);
    const tsv::proxypose::Quat world = pose.Rotation(clavicle);
    const tsv::proxypose::Quat parentWorld = pose.Rotation(parent);
    const tsv::proxypose::Quat newWorld = MultiplyQuat(delta, world);
    const tsv::proxypose::Quat conjParent = {-parentWorld.x, -parentWorld.y, -parentWorld.z,
                                             parentWorld.w};
    pose.localQ[clavicle] = MultiplyQuat(conjParent, newWorld);
    pose.Compose(skeleton);
}

void FormatMountText(const tsv::proxymount::HandMount& mount, char* out, size_t size) {
    if (!mount.valid) {
        std::snprintf(out, size, "default");
        return;
    }
    std::snprintf(out, size, "(t=%.2f,%.2f,%.2f q=%.3f,%.3f,%.3f,%.3f)", mount.translation[0],
                  mount.translation[1], mount.translation[2], mount.rotation[0],
                  mount.rotation[1], mount.rotation[2], mount.rotation[3]);
}

void UpdateSkinnedPose() {
    if (!g_skeletonReady) {
        return;
    }
    // Diagnostic: proxy_arms_rest.txt skips the arm IK so the torso/shoulder mesh
    // can be judged without the upper arm counter-rotating to the hands.
    static uint64_t lastArmsRestCheck = 0;
    static bool armsRest = false;
    {
        const uint64_t now = GetTickCount64();
        if (now - lastArmsRestCheck >= 1000) {
            lastArmsRestCheck = now;
            armsRest = GetFileAttributesW((g_exeDir + L"proxy_arms_rest.txt").c_str()) !=
                       INVALID_FILE_ATTRIBUTES;
        }
    }
    tsv::proxymount::Update();

    // A focus regain (desktop/headset round-trip) invalidates the XR origin and
    // every pose derived from it. Reset the skeleton and pole cache, drop the
    // sequence latch and skip this frame; the next fresh snapshot solves from
    // rest instead of blending from a stale pose.
    const uint64_t epoch = tsv::xr::SessionEpoch();
    if (epoch != g_lastSessionEpoch) {
        g_lastSessionEpoch = epoch;
        g_lastPoseSequence = 0;
        g_poleValid[0] = false;
        g_poleValid[1] = false;
        g_pose.ResetToRest(g_skeleton);
        Log("proxy: xr epoch -> %llu (pose reset)",
            static_cast<unsigned long long>(epoch));
        return;
    }
    g_lastSessionEpoch = epoch;

    tsv::proxy::InputSnapshot snapshot{};
    if (!tsv::proxy::LatestSnapshot(&snapshot) || !snapshot.valid ||
        snapshot.sequence == g_lastPoseSequence) {
        return;
    }
    g_lastPoseSequence = snapshot.sequence;
    const uint64_t diagNow = GetTickCount64();

    namespace pp = tsv::proxypose;
    g_pose.ResetToRest(g_skeleton);

    // Hand-mount capture (docs/PROXY-INPUT.md "Mount calibration"). Sampling
    // uses the rest pose, before any arm solve writes the skeleton.
    if (tsv::proxymount::CaptureActive()) {
        const pp::Vec3 restHand[2] = {g_pose.Position(pp::kLeftHand),
                                      g_pose.Position(pp::kRightHand)};
        const pp::Quat restHandQ[2] = {g_pose.Rotation(pp::kLeftHand),
                                       g_pose.Rotation(pp::kRightHand)};
        for (int hand = 0; hand < 2; ++hand) {
            if (!snapshot.gripValid[hand]) {
                continue;
            }
            const auto& grip = snapshot.gripBody[hand];
            const float handPosition[3] = {restHand[hand].x, restHand[hand].y, restHand[hand].z};
            const float handRotation[4] = {restHandQ[hand].x, restHandQ[hand].y,
                                           restHandQ[hand].z, restHandQ[hand].w};
            tsv::proxymount::CaptureFeed(hand, grip.position, grip.orientation, handPosition,
                                         handRotation);
        }
    }

    // Baseline: the HMD head rotation has no neutral calibration yet and a
    // neutral pose requests a large clamped yaw/swing, which distorts the neck
    // and shoulder silhouette. Keep the head at rest until the calibration lands
    // (docs/REVIEW-VRIK.md §5).
#if 0
    if (snapshot.hmdValid) {
        const pp::Quat hmd = {snapshot.hmdBody.orientation[0], snapshot.hmdBody.orientation[1],
                              snapshot.hmdBody.orientation[2], snapshot.hmdBody.orientation[3]};
        pp::ApplyHeadRotation(g_skeleton, g_pose, hmd);
    }
#endif

    int solved = 0;
    pp::Vec3 rawWrist[2]{};
    pp::Vec3 wristTarget[2]{};
    bool wristValid[2] = {false, false};
    for (int hand = 0; hand < 2; ++hand) {
        if (armsRest) {
            break;
        }
        if (!snapshot.gripValid[hand]) {
            g_poleValid[hand] = false;
            continue;
        }
        rawWrist[hand] = {snapshot.gripBody[hand].position[0],
                          snapshot.gripBody[hand].position[1],
                          snapshot.gripBody[hand].position[2]};
        pp::Vec3 wrist = rawWrist[hand];
        pp::Quat handWorld{};
        const pp::Quat* handWorldPtr = nullptr;

        // Measured mount (docs/PROXY-INPUT.md): the wrist target is the raw
        // grip origin plus the grip-frame offset of the hand-bone head, and the
        // hand orientation is the grip frame mapped through the measured mount.
        const tsv::proxymount::HandMount& mount = tsv::proxymount::Current(hand);
        if (mount.valid) {
            const pp::Quat gripQ = {snapshot.gripBody[hand].orientation[0],
                                    snapshot.gripBody[hand].orientation[1],
                                    snapshot.gripBody[hand].orientation[2],
                                    snapshot.gripBody[hand].orientation[3]};
            const pp::Vec3 offset = {mount.translation[0], mount.translation[1],
                                     mount.translation[2]};
            const pp::Vec3 rotated = RotateVector(gripQ, offset);
            wrist.x += rotated.x;
            wrist.y += rotated.y;
            wrist.z += rotated.z;
            const pp::Quat mountQ = {mount.rotation[0], mount.rotation[1], mount.rotation[2],
                                     mount.rotation[3]};
            handWorld = NormalizeQuat(MultiplyQuat(gripQ, mountQ));
            handWorldPtr = &handWorld;
        }

        // Resume guard: a lost/recentered XR origin can yield one or two wild
        // grip poses. Reject a wrist target farther than 150 cm from the head
        // instead of folding the arm inside out.
        const pp::Vec3 head = g_pose.Position(pp::kHead);
        const float dx = wrist.x - head.x;
        const float dy = wrist.y - head.y;
        const float dz = wrist.z - head.z;
        const float distance = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (!std::isfinite(distance) || distance > 150.0f) {
            if (diagNow - g_lastGripRejectLog[hand] >= 1000) {
                g_lastGripRejectLog[hand] = diagNow;
                Log("proxy: grip rejected dist=%.1fcm hand=%s", distance,
                    hand == 0 ? "L" : "R");
            }
            g_poleValid[hand] = false;
            continue;
        }
        wristTarget[hand] = wrist;
        wristValid[hand] = true;

        // Torso push-out (DISABLED — it made the arm behaviour worse; see
        // docs/REVIEW-BODY-LAYER.md and the follow-up Kimi review). The real issue
        // is the torso yaw rotating under stationary hands, not the solver.
#if 0
        {
            constexpr float kTorsoRadiusCm = 20.0f;
            constexpr float kTorsoLowCm = 92.0f;
            constexpr float kTorsoHighCm = 146.0f;
            if (wrist.z > kTorsoLowCm && wrist.z < kTorsoHighCm) {
                const float radial = std::sqrt(wrist.x * wrist.x + wrist.y * wrist.y);
                if (radial > 1.0e-3f && radial < kTorsoRadiusCm) {
                    const float scale = kTorsoRadiusCm / radial;
                    wrist.x *= scale;
                    wrist.y *= scale;
                } else if (radial <= 1.0e-3f) {
                    wrist.y = kTorsoRadiusCm;
                }
            }
        }
#endif

        // Move the shoulder girdle a fraction toward the hand before solving, so
        // the clavicle/chest follow the arm instead of staying at the rest line.
        // Disabled: the shoulder-cap weights are retargeted to the clavicle below,
        // and counter-rotating the clavicle to the hand made the cap follow the
        // hand instead of the torso.
        // ApplyClavicleFollow(g_pose, g_skeleton, hand, wrist);

        // Elbow pole with continuity (docs/REVIEW-VRIK.md §4.3): project a stable
        // anatomical hint, fall back to the previous pole through the projection
        // singularity, flip to stay on the same side, then rate-limit. This stops
        // the elbow branch from popping mid-sweep.
        const float sideSign = hand == 0 ? 1.0f : -1.0f;
        const pp::Vec3 shoulder =
            g_pose.Position(hand == 0 ? pp::kLeftUpperArm : pp::kRightUpperArm);
        const pp::Vec3 hint = {-0.45f, 0.30f * sideSign, -0.75f};  // -F + 0.30*O - 0.75*U
        auto dot3 = [](const pp::Vec3& a, const pp::Vec3& b) {
            return a.x * b.x + a.y * b.y + a.z * b.z;
        };
        auto normalize3 = [&](const pp::Vec3& v) {
            const float length = std::sqrt(dot3(v, v));
            if (length < 1.0e-6f) {
                return pp::Vec3{0.0f, 0.0f, 0.0f};
            }
            return pp::Vec3{v.x / length, v.y / length, v.z / length};
        };
        const pp::Vec3 toTarget = normalize3(
            {wrist.x - shoulder.x, wrist.y - shoulder.y, wrist.z - shoulder.z});
        pp::Vec3 perp = {hint.x - toTarget.x * dot3(hint, toTarget),
                         hint.y - toTarget.y * dot3(hint, toTarget),
                         hint.z - toTarget.z * dot3(hint, toTarget)};
        perp = normalize3(perp);
        if (perp.x == 0.0f && perp.y == 0.0f && perp.z == 0.0f && g_poleValid[hand]) {
            const pp::Vec3& prev = g_polePrev[hand];
            perp = normalize3({prev.x - toTarget.x * dot3(prev, toTarget),
                               prev.y - toTarget.y * dot3(prev, toTarget),
                               prev.z - toTarget.z * dot3(prev, toTarget)});
        }
        if (g_poleValid[hand] && dot3(perp, g_polePrev[hand]) < 0.0f) {
            perp = {-perp.x, -perp.y, -perp.z};
        }
        if (g_poleValid[hand] && snapshot.dt > 0.0f) {
            const float alpha = 1.0f - std::exp(-snapshot.dt / 0.060f);
            perp = normalize3({g_polePrev[hand].x + (perp.x - g_polePrev[hand].x) * alpha,
                               g_polePrev[hand].y + (perp.y - g_polePrev[hand].y) * alpha,
                               g_polePrev[hand].z + (perp.z - g_polePrev[hand].z) * alpha});
        }
        g_polePrev[hand] = perp;
        g_poleValid[hand] = true;

        const pp::ArmResult result =
            pp::SolveArm(g_skeleton, g_pose, hand, wrist, perp, handWorldPtr);
        if (result.valid) {
            ++solved;
        }
    }

    g_pose.Compose(g_skeleton);
    g_pose.BuildSkin(g_skeleton);
    const pp::SkinStats stats = pp::SkinMesh(g_skeleton, g_pose, g_skinVertices.data(),
                                             static_cast<uint32_t>(g_skinVertices.size()),
                                             g_posedPositions.data(), g_posedNormals.data());
    if (stats.nanCount != 0) {
        return;  // keep the previous good soup rather than draw garbage
    }
    for (size_t i = 0; i < g_indices.size(); ++i) {
        const uint16_t source = g_indices[i];
        const pp::Vec3& p = g_posedPositions[source];
        const pp::Vec3& n = g_posedNormals[source];
        g_soup[i].position[0] = p.x;
        g_soup[i].position[1] = p.y;
        g_soup[i].position[2] = p.z;
        g_soup[i].normal[0] = n.x;
        g_soup[i].normal[1] = n.y;
        g_soup[i].normal[2] = n.z;
    }
    if (!g_firstArticulated) {
        g_firstArticulated = true;
        Log("proxy: articulated arms=%d maxDisp=%.2fcm nan=%u", solved, stats.maxDisplacementCm,
            stats.nanCount);
    }
    static uint64_t lastArmDiag = 0;
    if (diagNow - lastArmDiag >= 1000) {
        lastArmDiag = diagNow;
        if (snapshot.gripValid[1]) {
            const auto& gb = snapshot.gripBody[1].position;
            const auto& gw = snapshot.gripWorld[1].position;
            const pp::Vec3 shoulder = g_pose.Position(pp::kRightUpperArm);
            const pp::Vec3 hand = g_pose.Position(pp::kRightHand);
            Log("proxy: armR gripBody=(%.1f,%.1f,%.1f) gripWorld=(%.1f,%.1f,%.1f) "
                "shoulder=(%.1f,%.1f,%.1f) hand=(%.1f,%.1f,%.1f) yaw=%.1f",
                gb[0], gb[1], gb[2], gw[0], gw[1], gw[2], shoulder.x, shoulder.y, shoulder.z,
                hand.x, hand.y, hand.z, snapshot.anchor.targetYawDeg);
        }
    }

    // Mount visibility: the loaded offset/rotation and the wrist actually used
    // versus the raw grip, once a second (docs/PROXY-INPUT.md "Mount calibration").
    static uint64_t lastMountDiag = 0;
    if (diagNow - lastMountDiag >= 1000) {
        lastMountDiag = diagNow;
        char left[96]{};
        char right[96]{};
        FormatMountText(tsv::proxymount::Current(0), left, sizeof(left));
        FormatMountText(tsv::proxymount::Current(1), right, sizeof(right));
        Log("proxy: mount L=%s R=%s", left, right);
        if (wristValid[0] || wristValid[1]) {
            Log("proxy: mount wrist L raw=(%.1f,%.1f,%.1f) target=(%.1f,%.1f,%.1f) "
                "R raw=(%.1f,%.1f,%.1f) target=(%.1f,%.1f,%.1f)",
                rawWrist[0].x, rawWrist[0].y, rawWrist[0].z,
                wristValid[0] ? wristTarget[0].x : rawWrist[0].x,
                wristValid[0] ? wristTarget[0].y : rawWrist[0].y,
                wristValid[0] ? wristTarget[0].z : rawWrist[0].z, rawWrist[1].x,
                rawWrist[1].y, rawWrist[1].z,
                wristValid[1] ? wristTarget[1].x : rawWrist[1].x,
                wristValid[1] ? wristTarget[1].y : rawWrist[1].y,
                wristValid[1] ? wristTarget[1].z : rawWrist[1].z);
        }
    }
}

// Bind the shoulder cap to the clavicle instead of the upper arm. The upper arm
// counter-rotates to keep the hand on the controller, so cap vertices weighted to
// it stay visually pinned to the hand while the torso turns. Transfer most of the
// upper-arm influence for vertices near the clavicle head, then renormalize.
uint32_t RetargetShoulderWeights(std::vector<tsv::proxypose::VertexInput>& vertices,
                                 const tsv::proxypose::Skeleton& skeleton) {
    namespace pp = tsv::proxypose;
    const pp::Vec3 clavicle[2] = {skeleton.RestPosition(pp::kLeftClavicle),
                                  skeleton.RestPosition(pp::kRightClavicle)};
    const uint16_t upper[2][2] = {{static_cast<uint16_t>(pp::kLeftUpperArm),
                                   static_cast<uint16_t>(pp::kLeftUpperArm + 1)},
                                  {static_cast<uint16_t>(pp::kRightUpperArm),
                                   static_cast<uint16_t>(pp::kRightUpperArm + 1)}};
    const uint16_t clavicleIndex[2] = {static_cast<uint16_t>(pp::kLeftClavicle),
                                       static_cast<uint16_t>(pp::kRightClavicle)};
    uint32_t changed = 0;
    for (pp::VertexInput& vertex : vertices) {
        bool touched = false;
        for (int side = 0; side < 2; ++side) {
            int slot = -1;
            for (int k = 0; k < 4; ++k) {
                if ((vertex.joints[k] == upper[side][0] || vertex.joints[k] == upper[side][1]) &&
                    vertex.weights[k] > 0.0f) {
                    slot = k;
                    break;
                }
            }
            if (slot < 0) {
                continue;
            }
            const float dx = vertex.position.x - clavicle[side].x;
            const float dy = vertex.position.y - clavicle[side].y;
            const float dz = vertex.position.z - clavicle[side].z;
            const float distance = std::sqrt(dx * dx + dy * dy + dz * dz);
            // The upper-arm head sits ~13.4 cm from the clavicle head; the cap
            // extends past it, so the radius must cover the whole shoulder.
            constexpr float kCapRadiusCm = 22.0f;
            if (distance >= kCapRadiusCm) {
                continue;
            }
            const float transfer =
                vertex.weights[slot] * (1.0f - distance / kCapRadiusCm) * 0.7f;
            if (transfer <= 0.0f) {
                continue;
            }
            vertex.weights[slot] -= transfer;
            int target = -1;
            for (int k = 0; k < 4; ++k) {
                if (vertex.joints[k] == clavicleIndex[side]) {
                    target = k;
                    break;
                }
            }
            if (target < 0) {
                target = 0;
                for (int k = 1; k < 4; ++k) {
                    if (vertex.weights[k] < vertex.weights[target]) {
                        target = k;
                    }
                }
                vertex.joints[target] = clavicleIndex[side];
                vertex.weights[target] = 0.0f;
            }
            vertex.weights[target] += transfer;
            touched = true;
        }
        if (touched) {
            float sum = 0.0f;
            for (int k = 0; k < 4; ++k) {
                if (vertex.weights[k] < 0.0f) {
                    vertex.weights[k] = 0.0f;
                }
                sum += vertex.weights[k];
            }
            if (sum > 1.0e-5f) {
                for (int k = 0; k < 4; ++k) {
                    vertex.weights[k] /= sum;
                }
            }
            ++changed;
        }
    }
    return changed;
}

void Draw(ID3D12GraphicsCommandList* list, const float cameraPosition[3],
          const float cameraOrientation[4], float tanLeft, float tanRight, float tanDown,
          float tanUp, uint32_t width, uint32_t height, const float worldAnchor[3]) {
    if (!g_ready || !list || width == 0 || height == 0) {
        return;
    }
    UpdateSkinnedPose();
    using namespace DirectX;

    XMVECTOR orientation = XMVectorSet(cameraOrientation[0], cameraOrientation[1],
                                       cameraOrientation[2], cameraOrientation[3]);
    orientation = XMQuaternionNormalize(orientation);
    const float qx = XMVectorGetX(orientation);
    const float qy = XMVectorGetY(orientation);
    const float qz = XMVectorGetZ(orientation);
    const float qw = XMVectorGetW(orientation);

    // Body rest space is +X forward, +Y left, +Z up, cm. Use the head yaw only:
    // the body stays upright and faces the viewer instead of pitching with the HMD.
    const float yaw = std::atan2(2.0f * (qw * qy + qx * qz), 1.0f - 2.0f * (qy * qy + qz * qz));
    const XMVECTOR up = XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
    const XMVECTOR yawForward =
        XMVector3TransformNormal(XMVectorSet(0.0f, 0.0f, -1.0f, 0.0f), XMMatrixRotationY(yaw));
    const XMVECTOR currentForward = XMVectorNegate(yawForward);
    const XMVECTOR currentLeft = XMVector3Cross(up, currentForward);

    // Latch the default body transform once so both eyes see one world-space
    // object (stereo parallax). A supplied anchor still overrides the position.
    if (!g_bodyLatched) {
        XMVECTOR firstAnchor;
        if (worldAnchor) {
            firstAnchor = XMVectorSet(worldAnchor[0], worldAnchor[1], worldAnchor[2], 0.0f);
        } else {
            const XMVECTOR eye = XMVectorSet(cameraPosition[0], cameraPosition[1],
                                             cameraPosition[2], 0.0f);
            firstAnchor = XMVectorAdd(
                XMVectorAdd(eye, XMVectorScale(yawForward, kDefaultDistance)),
                XMVectorScale(up, -kDefaultEyeDrop));
        }
        XMStoreFloat3(&g_latchedAnchor, firstAnchor);
        XMStoreFloat3(&g_latchedForward, currentForward);
        XMStoreFloat3(&g_latchedLeft, currentLeft);
        g_bodyLatched = true;
    }

    XMVECTOR bodyForward = XMLoadFloat3(&g_latchedForward);
    XMVECTOR bodyLeft = XMLoadFloat3(&g_latchedLeft);
    if (worldAnchor) {
        float bf[3], bl[3], bu[3];
        if (tsv::proxy::BodyBasisStage(bf, bl, bu)) {
            bodyForward = XMVectorSet(bf[0], bf[1], bf[2], 0.0f);
            bodyLeft = XMVectorSet(bl[0], bl[1], bl[2], 0.0f);
        }
    }
    const XMVECTOR worldUp = XMVector3Cross(bodyForward, bodyLeft);
    const XMVECTOR anchor = worldAnchor
                                ? XMVectorSet(worldAnchor[0], worldAnchor[1], worldAnchor[2], 0.0f)
                                : XMLoadFloat3(&g_latchedAnchor);

    XMFLOAT3 forward{};
    XMFLOAT3 left{};
    XMFLOAT3 upValue{};
    XMStoreFloat3(&forward, bodyForward);
    XMStoreFloat3(&left, bodyLeft);
    XMStoreFloat3(&upValue, worldUp);
    const XMMATRIX bodyBasis = XMMatrixSet(
        forward.x, forward.y, forward.z, 0.0f,
        left.x, left.y, left.z, 0.0f,
        upValue.x, upValue.y, upValue.z, 0.0f,
        0.0f, 0.0f, 0.0f, 1.0f);

    // Diagnostic: prove whether the rendered body basis (and therefore the
    // shoulder line) actually rotates in stage space.
    {
        static uint64_t lastBasisLog = 0;
        const uint64_t now = GetTickCount64();
        if (now - lastBasisLog >= 1000) {
            lastBasisLog = now;
            const tsv::proxypose::Vec3 shoulderL = g_pose.Position(tsv::proxypose::kLeftUpperArm);
            const tsv::proxypose::Vec3 shoulderR = g_pose.Position(tsv::proxypose::kRightUpperArm);
            const XMVECTOR sl = XMVectorAdd(
                anchor, XMVector3TransformCoord(
                            XMVectorSet(shoulderL.x * kMetresPerCm, shoulderL.y * kMetresPerCm,
                                        shoulderL.z * kMetresPerCm, 1.0f),
                            bodyBasis));
            const XMVECTOR sr = XMVectorAdd(
                anchor, XMVector3TransformCoord(
                            XMVectorSet(shoulderR.x * kMetresPerCm, shoulderR.y * kMetresPerCm,
                                        shoulderR.z * kMetresPerCm, 1.0f),
                            bodyBasis));
            Log("proxy: basis f=(%.3f,%.3f,%.3f) anchor=(%.2f,%.2f,%.2f) "
                "SL=(%.2f,%.2f,%.2f) SR=(%.2f,%.2f,%.2f)",
                forward.x, forward.y, forward.z, XMVectorGetX(anchor), XMVectorGetY(anchor),
                XMVectorGetZ(anchor), XMVectorGetX(sl), XMVectorGetY(sl), XMVectorGetZ(sl),
                XMVectorGetX(sr), XMVectorGetY(sr), XMVectorGetZ(sr));
        }
    }

    const XMMATRIX cameraWorld =
        XMMatrixRotationQuaternion(orientation) *
        XMMatrixTranslation(cameraPosition[0], cameraPosition[1], cameraPosition[2]);
    const XMMATRIX view = XMMatrixInverse(nullptr, cameraWorld);
    constexpr float kNear = 0.05f;
    constexpr float kFar = 200.0f;
    const XMMATRIX projection =
        XMMatrixPerspectiveOffCenterRH(kNear * tanLeft, kNear * tanRight, kNear * tanDown,
                                       kNear * tanUp, kNear, kFar);
    const XMMATRIX viewProj = view * projection;

    void* mapped = nullptr;
    if (FAILED(g_vertexBuffer->Map(0, nullptr, &mapped)) || !mapped) {
        return;
    }
    Vertex* out = static_cast<Vertex*>(mapped);
    for (size_t i = 0; i < g_soup.size(); ++i) {
        const Vertex& source = g_soup[i];
        const XMVECTOR local = XMVectorSet(source.position[0] * kMetresPerCm,
                                           source.position[1] * kMetresPerCm,
                                           source.position[2] * kMetresPerCm, 1.0f);
        const XMVECTOR world = XMVectorAdd(anchor, XMVector3TransformCoord(local, bodyBasis));
        const XMVECTOR normal = XMVector3TransformNormal(
            XMVectorSet(source.normal[0], source.normal[1], source.normal[2], 0.0f), bodyBasis);
        out[i].position[0] = XMVectorGetX(world);
        out[i].position[1] = XMVectorGetY(world);
        out[i].position[2] = XMVectorGetZ(world);
        out[i].normal[0] = XMVectorGetX(normal);
        out[i].normal[1] = XMVectorGetY(normal);
        out[i].normal[2] = XMVectorGetZ(normal);
    }
    g_vertexBuffer->Unmap(0, nullptr);

    float constants[20]{};
    XMFLOAT4X4 packed{};
    XMStoreFloat4x4(&packed, XMMatrixTranspose(viewProj));
    std::memcpy(constants, &packed, sizeof(packed));
    constants[16] = 0.16f;  // teal so it cannot be mistaken for game geometry
    constants[17] = 0.86f;
    constants[18] = 0.55f;
    constants[19] = 1.0f;

    D3D12_VIEWPORT viewport{0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height),
                            0.0f, 1.0f};
    D3D12_RECT scissor{0, 0, static_cast<LONG>(width), static_cast<LONG>(height)};
    list->RSSetViewports(1, &viewport);
    list->RSSetScissorRects(1, &scissor);
    list->SetGraphicsRootSignature(g_root);
    list->SetGraphicsRoot32BitConstants(0, 20, constants, 0);
    list->IASetVertexBuffers(0, 1, &g_vertexView);
    list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    list->SetPipelineState(g_pso);
    list->DrawInstanced(static_cast<UINT>(g_soup.size()), 1, 0, 0);

    if (!g_firstDraw) {
        g_firstDraw = true;
        Log("proxy: first draw verts=%u tris=%u anchor=(%.2f,%.2f,%.2f)", g_sourceVertices,
            g_triangles, XMVectorGetX(anchor), XMVectorGetY(anchor), XMVectorGetZ(anchor));
    }
}

void Stop() {
    if (g_vertexBuffer) {
        g_vertexBuffer->Release();
        g_vertexBuffer = nullptr;
    }
    if (g_pso) {
        g_pso->Release();
        g_pso = nullptr;
    }
    if (g_root) {
        g_root->Release();
        g_root = nullptr;
    }
    g_vertexView = {};
    g_soup.clear();
    g_sourceVertices = 0;
    g_triangles = 0;
    g_ready = false;
    g_firstDraw = false;
    g_bodyLatched = false;
    g_skeletonReady = false;
    g_firstArticulated = false;
    g_lastPoseSequence = 0;
    g_poleValid[0] = false;
    g_poleValid[1] = false;
    g_skinVertices.clear();
    g_indices.clear();
    g_posedPositions.clear();
    g_posedNormals.clear();
}

}  // namespace tsv::proxyrender

