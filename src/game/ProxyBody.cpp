#include "game/ProxyBody.h"

#include <cstdio>
#include <cstring>
#include <fstream>

#include "common/Log.h"

namespace tsv::proxy {
namespace {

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
    Log("proxy: loaded lod=%u joints=%u verts=%u indices=%u parts=%u headless=%d",
        header.lod, header.jointCount, header.vertexCount, header.indexCount, header.partCount,
        (header.flags & 4) != 0);
    return true;
}

void Stop() {}

}  // namespace tsv::proxy
