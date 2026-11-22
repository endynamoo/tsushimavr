#include "game/ProxyBody.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <mutex>

#include "common/Log.h"

namespace tsv::proxy {
namespace {

std::mutex g_mutex;
Mesh g_mesh;
RestPose g_rest;
BoneSet g_bones;

struct Header {
    char magic[8];
    uint32_t version;
    uint32_t headerBytes;
    uint32_t jointCount;
    uint32_t vertexCount;
    uint32_t indexCount;
    uint32_t partCount;
    uint32_t flags;
    uint32_t lod;
    uint32_t indexBytes;
    uint32_t reserved;
    uint8_t pad[16];
};

struct Bone {
    int32_t parent;
    int32_t pad0[3];
    float restT[3];
    float pad1;
    float restQ[4];
    float restS[3];
    float pad2;
    float inverseBind[16];
};
static_assert(sizeof(Bone) == 128, "Bone must be 128 bytes");

struct Part {
    uint32_t firstIndex;
    uint32_t indexCount;
    uint32_t skin;
    uint32_t nameHash;
};

struct Vertex {
    float position[3];
    float normal[3];
    uint16_t joints[4];
    float weights[4];
};
static_assert(sizeof(Vertex) == 48, "Vertex must be 48 bytes");

void NormalizeQuat(const float in[4], float out[4]) {
    const float length = std::sqrt(in[0] * in[0] + in[1] * in[1] + in[2] * in[2] +
                                   in[3] * in[3]);
    if (length < 1.0e-6f) {
        out[0] = out[1] = out[2] = 0.0f;
        out[3] = 1.0f;
        return;
    }
    for (int i = 0; i < 4; ++i) {
        out[i] = in[i] / length;
    }
}

// q = a * b, with the project convention q1 * q2 applies q2 first.
void MultiplyQuat(const float a[4], const float b[4], float out[4]) {
    const float x = a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1];
    const float y = a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0];
    const float z = a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3];
    const float w = a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2];
    out[0] = x;
    out[1] = y;
    out[2] = z;
    out[3] = w;
}

void RotateVector(const float q[4], const float v[3], float out[3]) {
    const float tx = 2.0f * (q[1] * v[2] - q[2] * v[1]);
    const float ty = 2.0f * (q[2] * v[0] - q[0] * v[2]);
    const float tz = 2.0f * (q[0] * v[1] - q[1] * v[0]);
    out[0] = v[0] + q[3] * tx + (q[1] * tz - q[2] * ty);
    out[1] = v[1] + q[3] * ty + (q[2] * tx - q[0] * tz);
    out[2] = v[2] + q[3] * tz + (q[0] * ty - q[1] * tx);
}

// p_world = p_parent + q_parent * (s_parent * p_local), from
// docs/PROXY-BODY-PLAN.md §4.3. Returns false on a bad parent or a cycle.
bool ComposeRestWorld(const std::vector<Bone>& bones, int joint, float position[3],
                      float rotation[4], float scale[3], int depth) {
    if (joint < 0 || joint >= static_cast<int>(bones.size()) || depth > 64) {
        return false;
    }
    const Bone& bone = bones[joint];
    float localQ[4]{};
    NormalizeQuat(bone.restQ, localQ);
    if (bone.parent < 0) {
        for (int i = 0; i < 3; ++i) {
            position[i] = bone.restT[i] * bone.restS[i];
            scale[i] = bone.restS[i];
        }
        std::memcpy(rotation, localQ, sizeof(localQ));
        return true;
    }
    float parentP[3]{};
    float parentQ[4]{};
    float parentS[3]{};
    if (!ComposeRestWorld(bones, bone.parent, parentP, parentQ, parentS, depth + 1)) {
        return false;
    }
    const float local[3] = {bone.restT[0] * parentS[0], bone.restT[1] * parentS[1],
                            bone.restT[2] * parentS[2]};
    float rotated[3]{};
    RotateVector(parentQ, local, rotated);
    for (int i = 0; i < 3; ++i) {
        position[i] = parentP[i] + rotated[i];
        scale[i] = parentS[i] * bone.restS[i];
    }
    MultiplyQuat(parentQ, localQ, rotation);
    return true;
}

bool RestJoint(const std::vector<Bone>& bones, int joint, float out[3]) {
    float rotation[4]{};
    float scale[3]{};
    return ComposeRestWorld(bones, joint, out, rotation, scale, 0);
}

}  // namespace

bool Load(const std::wstring& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        Log("proxy: file not found");
        return false;
    }
    Header header{};
    file.read(reinterpret_cast<char*>(&header), sizeof(header));
    if (std::memcmp(header.magic, "JINPROXY", 8) != 0 || header.version != 1 ||
        header.headerBytes != 64) {
        Log("proxy: bad header");
        return false;
    }
    if (header.jointCount == 0 || header.jointCount > 4096 || header.vertexCount == 0 ||
        header.vertexCount > 1000000 || header.indexCount == 0 ||
        header.indexCount > 4000000 || header.partCount > 1024) {
        Log("proxy: implausible counts");
        return false;
    }
    std::vector<Bone> bones(header.jointCount);
    std::vector<Part> parts(header.partCount);
    std::vector<Vertex> vertices(header.vertexCount);
    std::vector<uint16_t> indices;
    file.read(reinterpret_cast<char*>(bones.data()), bones.size() * sizeof(Bone));
    file.read(reinterpret_cast<char*>(parts.data()), parts.size() * sizeof(Part));
    file.read(reinterpret_cast<char*>(vertices.data()), vertices.size() * sizeof(Vertex));
    if (header.indexBytes == 2) {
        indices.resize(header.indexCount);
        file.read(reinterpret_cast<char*>(indices.data()), indices.size() * 2);
    } else if (header.indexBytes == 4) {
        std::vector<uint32_t> wide(header.indexCount);
        file.read(reinterpret_cast<char*>(wide.data()), wide.size() * 4);
        indices.assign(wide.begin(), wide.end());
    } else {
        Log("proxy: bad index width");
        return false;
    }
    if (!file) {
        Log("proxy: truncated file");
        return false;
    }

    Mesh mesh;
    mesh.positions.resize(vertices.size() * 3);
    mesh.normals.resize(vertices.size() * 3);
    mesh.joints.resize(vertices.size() * 4);
    mesh.weights.resize(vertices.size() * 4);
    for (size_t i = 0; i < vertices.size(); ++i) {
        std::memcpy(&mesh.positions[i * 3], vertices[i].position, sizeof(float) * 3);
        std::memcpy(&mesh.normals[i * 3], vertices[i].normal, sizeof(float) * 3);
        std::memcpy(&mesh.joints[i * 4], vertices[i].joints, sizeof(uint16_t) * 4);
        std::memcpy(&mesh.weights[i * 4], vertices[i].weights, sizeof(float) * 4);
    }
    mesh.indices = std::move(indices);

    BoneSet boneSet;
    boneSet.lod = header.lod;
    boneSet.flags = header.flags;
    boneSet.bones.resize(bones.size());
    for (size_t i = 0; i < bones.size(); ++i) {
        BoneRecord& out = boneSet.bones[i];
        out.parent = bones[i].parent;
        std::memcpy(out.restT, bones[i].restT, sizeof(out.restT));
        std::memcpy(out.restQ, bones[i].restQ, sizeof(out.restQ));
        std::memcpy(out.restS, bones[i].restS, sizeof(out.restS));
        std::memcpy(out.inverseBind, bones[i].inverseBind, sizeof(out.inverseBind));
    }

    RestPose rest;
    rest.valid = RestJoint(bones, kJointHips, rest.hips) &&
                 RestJoint(bones, kJointSpine, rest.spine) &&
                 RestJoint(bones, kJointChest, rest.chest) &&
                 RestJoint(bones, kJointHead, rest.head);
    if (rest.valid) {
        Log("proxy: rest hips=(%.2f,%.2f,%.2f) head=(%.2f,%.2f,%.2f) cm", rest.hips[0],
            rest.hips[1], rest.hips[2], rest.head[0], rest.head[1], rest.head[2]);
    } else {
        Log("proxy: rest anchors failed; using measured fallbacks");
    }
    {
        std::lock_guard lock(g_mutex);
        g_mesh = std::move(mesh);
        g_rest = rest;
        g_bones = std::move(boneSet);
    }

    Log("proxy: loaded lod=%u joints=%u verts=%u indices=%u parts=%u headless=%d",
        header.lod, header.jointCount, header.vertexCount, header.indexCount, header.partCount,
        (header.flags & 4) != 0);
    return true;
}

void Stop() {
    std::lock_guard lock(g_mutex);
    g_mesh = Mesh{};
    g_rest = RestPose{};
    g_bones = BoneSet{};
}

Mesh Snapshot() {
    std::lock_guard lock(g_mutex);
    return g_mesh;
}

BoneSet BoneSnapshot() {
    std::lock_guard lock(g_mutex);
    return g_bones;
}

proxypose::SelfTestReport PoseSelfTest() {
    const BoneSet bones = BoneSnapshot();
    const Mesh mesh = Snapshot();
    const size_t vertexCount = mesh.positions.size() / 3;
    if (bones.bones.empty() || mesh.joints.size() != vertexCount * 4 ||
        mesh.weights.size() != vertexCount * 4) {
        return proxypose::RunSelfTest(nullptr);
    }

    std::vector<proxypose::BoneInput> boneInput(bones.bones.size());
    for (size_t i = 0; i < bones.bones.size(); ++i) {
        const BoneRecord& src = bones.bones[i];
        proxypose::BoneInput& dst = boneInput[i];
        dst.parent = src.parent;
        dst.restT = {src.restT[0], src.restT[1], src.restT[2]};
        dst.restQ = {src.restQ[0], src.restQ[1], src.restQ[2], src.restQ[3]};
        dst.restS = {src.restS[0], src.restS[1], src.restS[2]};
        std::memcpy(dst.inverseBind.m, src.inverseBind, sizeof(dst.inverseBind.m));
    }

    std::vector<proxypose::VertexInput> vertices(vertexCount);
    for (size_t i = 0; i < vertexCount; ++i) {
        proxypose::VertexInput& dst = vertices[i];
        dst.position = {mesh.positions[i * 3], mesh.positions[i * 3 + 1],
                        mesh.positions[i * 3 + 2]};
        dst.normal = {mesh.normals[i * 3], mesh.normals[i * 3 + 1],
                      mesh.normals[i * 3 + 2]};
        std::memcpy(dst.joints, &mesh.joints[i * 4], sizeof(dst.joints));
        std::memcpy(dst.weights, &mesh.weights[i * 4], sizeof(dst.weights));
    }

    proxypose::SelfTestAsset asset;
    asset.lod = bones.lod;
    asset.bones = boneInput.data();
    asset.boneCount = static_cast<uint32_t>(boneInput.size());
    asset.vertices = vertices.data();
    asset.vertexCount = static_cast<uint32_t>(vertices.size());
    return proxypose::RunSelfTest(&asset);
}

RestPose RestPoseSnapshot() {
    std::lock_guard lock(g_mutex);
    return g_rest;
}

}  // namespace tsv::proxy
