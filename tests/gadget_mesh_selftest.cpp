// Offline checks for the torso gadgets' meshes (render/GadgetMeshData.h, render/GadgetMesh.h):
// the shapes, the models file (versions 1 and 2), where they land in an image, and draws on the
// software device, with textures, from both kinds of shader.
//   build\bin\gadget_mesh_selftest.exe
// And to look at a models file without the game (six views, to a PNG):
//   build\bin\gadget_mesh_selftest.exe --render <gadget_models.bin> <out.png>
// And lit as in the game, over a sky and ground the light is read from, by a low sun from the
// upper left (six views: a held kunai, a loose one, the gourd, a held arrow, a quiver's arrow,
// the smoke bomb); `-` for the mod's own shapes:
//   build\bin\gadget_mesh_selftest.exe --render-lit <gadget_models.bin or -> <out.png>
// And the dead samurai's baked light (hero_body_selftest --install <dir> --dump <prefix> writes the vertices):
//   build\bin\gadget_mesh_selftest.exe --render-body <prefix>_baked.vtx <out.png>

#include <d3d12.h>
#include <d3d12sdklayers.h>
#include <dxgi1_4.h>
#include <objbase.h>
#include <wincodec.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

#include "render/GadgetMesh.h"
#include "render/GadgetMeshData.h"
#include "render/MeshOcclusion.h"
#include "render/ShaderSet.h"
#ifdef TSV_GADGET_SHADE
#include "game/HandDepth.h"
#include "render/GadgetShade.h"
#endif

using namespace tsv;

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL %s\n", name);
    }
}

// Looking along +X, left +Y, up +Z, from the origin (rows forward, left, up, position).
constexpr float kCamera[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

bool g_debugLayer = false;  // TSV_D3D12_DEBUG: Bench::DebugLayerClean

void EnableDebugLayer() {
    ID3D12Debug* debug = nullptr;
    if (GetEnvironmentVariableA("TSV_D3D12_DEBUG", nullptr, 0) > 0 &&
        SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&debug)))) {
        debug->EnableDebugLayer();
        debug->Release();
        g_debugLayer = true;
        std::printf("d3d12 debug layer on\n");
    }
}

void TestShapes() {
    std::vector<gadgetmesh::Vertex> v;
    gadgetmesh::Range r[gadgetmesh::kShapes];
    gadgetmesh::Build(&v, r);
    Check("shapes: built", !v.empty());
    uint32_t next = 0;
    for (int s = 0; s < gadgetmesh::kShapes; ++s) {
        // A runtime shape (the dead samurai: SetRuntimeShape) has none built.
        Check("shapes: each has triangles", gadgetmesh::IsRuntimeShape(s) ? r[s].count == 0
                                                                         : r[s].count >= 30 && r[s].count % 3 == 0);
        Check("shapes: one after another", r[s].first == next);
        next = r[s].first + r[s].count;
    }
    Check("shapes: all used", next == v.size());
    bool finite = true, unit = true, colours = true;
    float lowest[gadgetmesh::kShapes], highest[gadgetmesh::kShapes], widest[gadgetmesh::kShapes];
    for (int s = 0; s < gadgetmesh::kShapes; ++s) {
        lowest[s] = 1e9f;
        highest[s] = -1e9f;
        widest[s] = 0.0f;
        for (uint32_t i = r[s].first; i < r[s].first + r[s].count; ++i) {
            const gadgetmesh::Vertex& x = v[i];
            for (int k = 0; k < 3; ++k) {
                finite = finite && std::isfinite(x.p[k]) && std::isfinite(x.n[k]);
                colours = colours && x.c[k] >= 0.0f && x.c[k] <= 1.0f;
            }
            const float n = std::sqrt(x.n[0] * x.n[0] + x.n[1] * x.n[1] + x.n[2] * x.n[2]);
            unit = unit && std::fabs(n - 1.0f) < 0.02f;
            lowest[s] = std::fmin(lowest[s], x.p[2]);
            highest[s] = std::fmax(highest[s], x.p[2]);
            widest[s] = std::fmax(widest[s], std::hypot(x.p[0], x.p[1]));
        }
    }
    Check("shapes: finite", finite);
    Check("shapes: unit normals", unit);
    Check("shapes: colours", colours);
    // Sizes in cm: a gourd about 23 tall and 10 wide, the waist at 0; a kunai about 24 long,
    // its blade above; bombs about 6.6 across.
    Check("gourd: size", highest[gadgetmesh::kGourd] - lowest[gadgetmesh::kGourd] > 20.0f &&
                             highest[gadgetmesh::kGourd] - lowest[gadgetmesh::kGourd] < 26.0f &&
                             widest[gadgetmesh::kGourd] > 4.5f && widest[gadgetmesh::kGourd] < 6.0f);
    Check("gourd: the big bulb below the waist", lowest[gadgetmesh::kGourd] < -10.0f &&
                                                     highest[gadgetmesh::kGourd] < 12.0f);
    Check("kunai: blade up, ring down", highest[gadgetmesh::kKunai] > 16.0f &&
                                             lowest[gadgetmesh::kKunai] < -6.0f);
    Check("bombs: size", widest[gadgetmesh::kSticky] > 3.0f && widest[gadgetmesh::kSticky] < 3.6f &&
                             widest[gadgetmesh::kSmoke] > 3.0f && widest[gadgetmesh::kSmoke] < 3.6f);
    // Outward normals on the gourd: at the widest ring they point away from the axis.
    bool outward = true;
    for (uint32_t i = r[gadgetmesh::kGourd].first;
         i < r[gadgetmesh::kGourd].first + r[gadgetmesh::kGourd].count; ++i) {
        const gadgetmesh::Vertex& x = v[i];
        if (std::fabs(x.p[2] + 6.6f) < 1.1f) {
            outward = outward && (x.n[0] * x.p[0] + x.n[1] * x.p[1]) > 0.0f;
        }
    }
    Check("gourd: normals outward", outward);
}

// The bytes of a models file, little-endian, as tools/gadget_models.py writes them.
struct FileBytes {
    std::vector<uint8_t> bytes;
    void U32(uint32_t v) {
        for (int k = 0; k < 4; ++k) bytes.push_back(static_cast<uint8_t>(v >> (8 * k)));
    }
    void F(float f) {
        uint32_t v;
        std::memcpy(&v, &f, 4);
        U32(v);
    }
    void Raw(const std::vector<uint8_t>& more) {
        bytes.insert(bytes.end(), more.begin(), more.end());
    }
};

void TestModels() {
    std::vector<gadgetmesh::Vertex> built;
    gadgetmesh::Range r[gadgetmesh::kShapes];
    gadgetmesh::Build(&built, r);
    Check("models: the worn kunai is the kunai until loaded",
          r[gadgetmesh::kKunaiWorn].count == r[gadgetmesh::kKunai].count);
    // A version 1 file with a gourd of one triangle and an unknown shape 9.
    FileBytes file;
    file.bytes = {'T', 'G', 'M', 'S'};
    file.U32(1);
    file.U32(2);
    file.U32(gadgetmesh::kGourd);
    file.U32(3);
    for (int v = 0; v < 3; ++v) {
        const float row[9] = {float(v), 0, 0, 0, 0, 1, 2.0f, 0.5f, 0.5f};
        for (float f : row) file.F(f);
    }
    file.U32(9);
    file.U32(3);
    for (int v = 0; v < 27; ++v) file.F(0.0f);
    gadgetmesh::Models models;
    Check("models: parsed", gadgetmesh::ParseModels(file.bytes.data(), file.bytes.size(), &models));
    Check("models: version 1", models.version == 1 && models.textures.empty());
    Check("models: the gourd only", models.got[gadgetmesh::kGourd] &&
                                        !models.got[gadgetmesh::kKunai] &&
                                        models.vertices[gadgetmesh::kGourd].size() == 3);
    Check("models: version 1 is one part with no texture",
          models.parts[gadgetmesh::kGourd].size() == 1 &&
              models.parts[gadgetmesh::kGourd][0].count == 3 &&
              models.parts[gadgetmesh::kGourd][0].texture == gadgetmesh::kNoTexture);
    Check("models: colours kept within 0..1",
          models.vertices[gadgetmesh::kGourd][0].c[0] == 1.0f &&
              models.vertices[gadgetmesh::kGourd][0].c[1] == 0.5f);
    Check("models: version 1 has no UVs", models.vertices[gadgetmesh::kGourd][2].uv[0] == 0.0f &&
                                              models.vertices[gadgetmesh::kGourd][2].p[0] == 2.0f);
    gadgetmesh::Composed all;
    gadgetmesh::Compose(built, r, models, &all);
    Check("models: the gourd replaced", all.ranges[gadgetmesh::kGourd].count == 3);
    Check("models: the rest kept",
          all.ranges[gadgetmesh::kKunai].count == r[gadgetmesh::kKunai].count &&
              all.ranges[gadgetmesh::kSmoke].count == r[gadgetmesh::kSmoke].count);
    Check("models: one after another", all.ranges[gadgetmesh::kKunai].first == 3);
    Check("models: a part each (none for the runtime shape)", all.parts.size() == gadgetmesh::kShapes - 1 &&
                                     all.partRanges[gadgetmesh::kSmoke].first == 3 &&
                                     all.partRanges[gadgetmesh::kSmoke].count == 1 &&
                                     all.parts[3].first == all.ranges[gadgetmesh::kSmoke].first &&
                                     all.parts[3].texture == gadgetmesh::kNoTexture);
    // Not one: wrong magic, short, a count of vertices not a multiple of 3, version 3; and
    // nothing taken then.
    std::vector<uint8_t> bad = file.bytes;
    bad[0] = 'X';
    gadgetmesh::Models kept = models;
    Check("models: wrong magic", !gadgetmesh::ParseModels(bad.data(), bad.size(), &kept));
    Check("models: short", !gadgetmesh::ParseModels(file.bytes.data(), 40, &kept));
    bad = file.bytes;
    bad[16] = 4;  // the gourd's count: 4
    Check("models: not triangles", !gadgetmesh::ParseModels(bad.data(), bad.size(), &kept));
    bad = file.bytes;
    bad[4] = 3;
    Check("models: version 3", !gadgetmesh::ParseModels(bad.data(), bad.size(), &kept));
    Check("models: nothing taken on a failure", kept.version == 1 && kept.got[gadgetmesh::kGourd]);
}

// A version 2 file: two textures (4 x 2 with its 3 levels, and 1 x 1), a gourd of a textured
// part and an untextured one, a kunai on the second texture, and an unknown shape 9.
FileBytes V2File() {
    FileBytes f;
    f.bytes = {'T', 'G', 'M', 'S'};
    f.U32(2);
    f.U32(2);  // textures
    f.U32(3);  // shapes
    f.U32(4);
    f.U32(2);
    f.U32(3);
    for (int i = 0; i < (8 + 2 + 1) * 4; ++i) f.bytes.push_back(static_cast<uint8_t>(i));
    f.U32(1);
    f.U32(1);
    f.U32(1);
    f.Raw({200, 100, 50, 255});
    const auto vertices = [&f](int count, float u) {
        for (int v = 0; v < count; ++v) {
            const float row[11] = {float(v), 1, 2, 0, 0, 1, u, 0.25f * v, 0.5f, 0.5f, 0.5f};
            for (float x : row) f.F(x);
        }
    };
    f.U32(gadgetmesh::kGourd);
    f.U32(2);  // parts
    f.U32(0);  // texture 0
    f.U32(6);
    vertices(6, 3.5f);  // a UV past 1: it wraps
    f.U32(0xFFFFFFFFu);  // no texture
    f.U32(3);
    vertices(3, 0.0f);
    f.U32(gadgetmesh::kKunai);
    f.U32(1);
    f.U32(1);
    f.U32(3);
    vertices(3, 0.5f);
    f.U32(9);
    f.U32(1);
    f.U32(0);
    f.U32(3);
    vertices(3, 0.0f);
    return f;
}

void TestModelsV2() {
    const FileBytes file = V2File();
    gadgetmesh::Models m;
    Check("v2: parsed", gadgetmesh::ParseModels(file.bytes.data(), file.bytes.size(), &m));
    Check("v2: version and textures", m.version == 2 && m.textures.size() == 2);
    Check("v2: a texture's size and levels", m.textures[0].width == 4 && m.textures[0].height == 2 &&
                                                 m.textures[0].levels == 3 &&
                                                 m.textures[0].texels.size() == 44);
    Check("v2: a texture's texels", m.textures[0].texels[0] == 0 &&
                                        m.textures[0].texels[43] == 43 &&
                                        m.textures[1].texels.size() == 4 &&
                                        m.textures[1].texels[0] == 200);
    Check("v2: levels start where they should", gadgetmesh::LevelOffset(m.textures[0], 1) == 32 &&
                                                    gadgetmesh::LevelOffset(m.textures[0], 2) == 40);
    Check("v2: the gourd and the kunai", m.got[gadgetmesh::kGourd] && m.got[gadgetmesh::kKunai] &&
                                             !m.got[gadgetmesh::kSticky]);
    const std::vector<gadgetmesh::Part>& gourd = m.parts[gadgetmesh::kGourd];
    Check("v2: the gourd's parts", gourd.size() == 2 && gourd[0].first == 0 && gourd[0].count == 6 &&
                                       gourd[0].texture == 0 && gourd[1].first == 6 &&
                                       gourd[1].count == 3 &&
                                       gourd[1].texture == gadgetmesh::kNoTexture);
    Check("v2: the gourd's vertices", m.vertices[gadgetmesh::kGourd].size() == 9);
    const gadgetmesh::Vertex& v = m.vertices[gadgetmesh::kGourd][2];
    Check("v2: a vertex's fields", v.p[0] == 2.0f && v.p[2] == 2.0f && v.n[2] == 1.0f &&
                                       v.uv[0] == 3.5f && v.uv[1] == 0.5f && v.c[0] == 0.5f);
    Check("v2: the kunai on the second texture", m.parts[gadgetmesh::kKunai].size() == 1 &&
                                                     m.parts[gadgetmesh::kKunai][0].texture == 1);

    // Composed with our shapes: the parts' first counts in the whole buffer.
    std::vector<gadgetmesh::Vertex> built;
    gadgetmesh::Range r[gadgetmesh::kShapes];
    gadgetmesh::Build(&built, r);
    gadgetmesh::Composed all;
    gadgetmesh::Compose(built, r, m, &all);
    const gadgetmesh::Range kunai = all.ranges[gadgetmesh::kKunai];
    const gadgetmesh::Range gourdParts = all.partRanges[gadgetmesh::kGourd];
    Check("compose: the gourd's two parts first",
          gourdParts.first == 0 && gourdParts.count == 2 && all.parts[1].first == 6);
    Check("compose: the kunai's part where its vertices are",
          kunai.first == 9 && kunai.count == 3 && all.partRanges[gadgetmesh::kKunai].count == 1 &&
              all.parts[all.partRanges[gadgetmesh::kKunai].first].first == 9 &&
              all.parts[all.partRanges[gadgetmesh::kKunai].first].texture == 1);
    Check("compose: ours after", all.ranges[gadgetmesh::kSticky].first == 12 &&
                                     all.ranges[gadgetmesh::kSticky].count ==
                                         r[gadgetmesh::kSticky].count &&
                                     all.parts.size() == 2 + 1 + 3 + 1 + 2 + 1 + 1 + 1 + 1 + 1);  // the scroll, the two occluders, the collar's cap, the arrow, the held arrow, the finger bone, our own kunai
    bool covered = true;
    for (int s = 0; s < gadgetmesh::kShapes; ++s) {
        uint32_t sum = 0;
        const gadgetmesh::Range pr = all.partRanges[s];
        for (uint32_t p = pr.first; p < pr.first + pr.count; ++p) {
            covered = covered && all.parts[p].first == all.ranges[s].first + sum;
            sum += all.parts[p].count;
        }
        covered = covered && sum == all.ranges[s].count;
    }
    Check("compose: each shape's parts cover its vertices", covered);

    // Not one, and nothing taken: every shorter file; a byte more; textures of the wrong size.
    gadgetmesh::Models kept = m;
    int truncated = 0;
    for (size_t size = 0; size < file.bytes.size(); ++size) {
        truncated += gadgetmesh::ParseModels(file.bytes.data(), size, &kept) ? 0 : 1;
    }
    Check("v2: every truncated file refused", truncated == static_cast<int>(file.bytes.size()));
    std::vector<uint8_t> bad = file.bytes;
    bad.push_back(0);
    Check("v2: a byte too many", !gadgetmesh::ParseModels(bad.data(), bad.size(), &kept));
    const auto with = [&file](size_t at, uint32_t value) {
        std::vector<uint8_t> b = file.bytes;
        std::memcpy(&b[at], &value, 4);
        return b;
    };
    // Where things are: the first texture's width, height and levels at 16, 20 and 24, its
    // 44 bytes of texels from 28; the second texture's 16 bytes; then the gourd: its id at 88,
    // its part count at 92, its first part's texture at 96, vertex count at 100, and its
    // first vertex from 104.
    const struct {
        const char* name;
        size_t at;
        uint32_t value;
    } wrong[] = {
        {"v2: a texture 0 wide", 16, 0},
        {"v2: a texture too wide", 16, 8192},
        {"v2: a texture wider than its texels", 16, 8},
        {"v2: more levels than the chain has", 24, 4},
        {"v2: no levels", 24, 0},
        {"v2: too many textures", 8, 17},
        {"v2: no parts", 92, 0},
        {"v2: too many parts", 92, 17},
        {"v2: a part's texture past the textures", 96, 2},
        {"v2: a vertex count not a multiple of 3", 100, 7},
        {"v2: a vertex count too big", 100, 9},
    };
    for (const auto& w : wrong) {
        const std::vector<uint8_t> b = with(w.at, w.value);
        Check(w.name, !gadgetmesh::ParseModels(b.data(), b.size(), &kept));
    }
    const std::vector<uint8_t> none = with(96, 0xFFFFFFFFu);
    gadgetmesh::Models untextured;
    Check("v2: a part may have no texture",
          gadgetmesh::ParseModels(none.data(), none.size(), &untextured) &&
              untextured.parts[gadgetmesh::kGourd][0].texture == gadgetmesh::kNoTexture);
    std::vector<uint8_t> b = file.bytes;
    const float nan = std::nanf("");
    std::memcpy(&b[104], &nan, 4);
    Check("v2: a vertex not a number", !gadgetmesh::ParseModels(b.data(), b.size(), &kept));
    Check("v2: nothing taken on a failure", kept.version == 2 && kept.textures.size() == 2);
}

void TestProject() {
    gadgetmesh::Placed placed;
    placed.shape = gadgetmesh::kGourd;
    placed.origin[0] = 60.0f;  // 60 cm ahead
    gadgetmesh::Instance in;
    Check("project: ahead", gadgetmesh::Project(placed, kCamera, 1.0f, 1.0f, 1.0f, &in));
    // The origin: (x, y) / w = (0, 0), z / w within 0..1.
    const float w = in.row[3][3];
    Check("project: in the middle", std::fabs(in.row[0][3] / w) < 1e-4f &&
                                        std::fabs(in.row[1][3] / w) < 1e-4f && w > 59.0f);
    Check("project: depth inside", in.row[2][3] / w > 0.0f && in.row[2][3] / w < 1.0f);
    // A point 10 cm to its left is to the image's left (x < 0), 10 cm up is up (y > 0).
    const float p[4] = {0.0f, 10.0f, 10.0f, 1.0f};
    float clip[4];
    for (int r = 0; r < 4; ++r) {
        clip[r] = in.row[r][0] * p[0] + in.row[r][1] * p[1] + in.row[r][2] * p[2] + in.row[r][3];
    }
    Check("project: left is left", clip[0] / clip[3] < -0.1f);
    Check("project: up is up", clip[1] / clip[3] > 0.1f);
    Check("project: the eye is behind it", in.eye[0] < -59.0f);
    placed.shape = -1;
    Check("project: no shape", !gadgetmesh::Project(placed, kCamera, 1.0f, 1.0f, 1.0f, &in));
    placed.shape = gadgetmesh::kKunai;
    placed.origin[0] = std::nanf("");
    Check("project: unreadable", !gadgetmesh::Project(placed, kCamera, 1.0f, 1.0f, 1.0f, &in));
}

// A software device and a render target to draw into and read back.
struct Bench {
    UINT width = 0, height = 0;
    ID3D12Device* device = nullptr;
    ID3D12CommandQueue* queue = nullptr;
    ID3D12CommandAllocator* allocator = nullptr;
    ID3D12GraphicsCommandList* list = nullptr;
    ID3D12DescriptorHeap* heap = nullptr;
    ID3D12Resource* target = nullptr;
    ID3D12Resource* readback = nullptr;
    ID3D12Fence* fence = nullptr;
    UINT64 fenceValue = 0;
    static constexpr DXGI_FORMAT kFormat = DXGI_FORMAT_R8G8B8A8_UNORM;

    // `background`: the colour Run clears to, which the target is made for.
    bool Setup(UINT w, UINT h, const float background[4]) {
        width = w;
        height = h;
        IDXGIFactory4* factory = nullptr;
        IDXGIAdapter* adapter = nullptr;
        if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))) ||
            FAILED(factory->EnumWarpAdapter(IID_PPV_ARGS(&adapter))) ||
            FAILED(D3D12CreateDevice(adapter, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device)))) {
            std::printf("FAIL draw: no software device\n");
            return false;
        }
        D3D12_COMMAND_QUEUE_DESC queueDesc{};
        D3D12_DESCRIPTOR_HEAP_DESC heapDesc{D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 1};
        D3D12_HEAP_PROPERTIES own{D3D12_HEAP_TYPE_DEFAULT}, back{D3D12_HEAP_TYPE_READBACK};
        D3D12_RESOURCE_DESC image{};
        image.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        image.Width = width;
        image.Height = height;
        image.DepthOrArraySize = 1;
        image.MipLevels = 1;
        image.Format = kFormat;
        image.SampleDesc = {1, 0};
        image.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
        D3D12_CLEAR_VALUE clear{kFormat, {background[0], background[1], background[2],
                                          background[3]}};
        D3D12_RESOURCE_DESC buffer{};
        buffer.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        buffer.Width = static_cast<UINT64>(width) * 4 * height;
        buffer.Height = 1;
        buffer.DepthOrArraySize = 1;
        buffer.MipLevels = 1;
        buffer.SampleDesc = {1, 0};
        buffer.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        if (FAILED(device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&queue))) ||
            FAILED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,
                                                  IID_PPV_ARGS(&allocator))) ||
            FAILED(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator,
                                             nullptr, IID_PPV_ARGS(&list))) ||
            FAILED(list->Close()) ||
            FAILED(device->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&heap))) ||
            FAILED(device->CreateCommittedResource(&own, D3D12_HEAP_FLAG_NONE, &image,
                                                   D3D12_RESOURCE_STATE_RENDER_TARGET, &clear,
                                                   IID_PPV_ARGS(&target))) ||
            FAILED(device->CreateCommittedResource(&back, D3D12_HEAP_FLAG_NONE, &buffer,
                                                   D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                                   IID_PPV_ARGS(&readback))) ||
            FAILED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)))) {
            std::printf("FAIL draw: could not set up the test\n");
            return false;
        }
        device->CreateRenderTargetView(target, nullptr, heap->GetCPUDescriptorHandleForHeapStart());
        return true;
    }

    // Clears to `background`, lets `draw` draw, and reads the image back (RGBA, rows packed).
    template <class Draw>
    bool Run(const float background[4], Draw draw, std::vector<uint8_t>* out) {
        if (FAILED(allocator->Reset()) || FAILED(list->Reset(allocator, nullptr))) {
            return false;
        }
        const D3D12_CPU_DESCRIPTOR_HANDLE rtv = heap->GetCPUDescriptorHandleForHeapStart();
        const D3D12_VIEWPORT viewport{0, 0, float(width), float(height), 0, 1};
        const D3D12_RECT scissor{0, 0, LONG(width), LONG(height)};
        list->RSSetViewports(1, &viewport);
        list->RSSetScissorRects(1, &scissor);
        list->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
        list->ClearRenderTargetView(rtv, background, 0, nullptr);
        draw(list, rtv);
        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Transition.pResource = target;
        barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
        barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE;
        list->ResourceBarrier(1, &barrier);
        D3D12_TEXTURE_COPY_LOCATION to{}, from{};
        to.pResource = readback;
        to.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        to.PlacedFootprint.Footprint = {kFormat, width, height, 1, width * 4};
        from.pResource = target;
        from.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        list->CopyTextureRegion(&to, 0, 0, 0, &from, nullptr);
        std::swap(barrier.Transition.StateBefore, barrier.Transition.StateAfter);
        list->ResourceBarrier(1, &barrier);
        bool ok = SUCCEEDED(list->Close());
        ID3D12CommandList* lists[] = {list};
        queue->ExecuteCommandLists(1, lists);
        ok = ok && SUCCEEDED(queue->Signal(fence, ++fenceValue));
        ok = ok && SUCCEEDED(fence->SetEventOnCompletion(fenceValue, nullptr));
        ok = ok && SUCCEEDED(device->GetDeviceRemovedReason());
        void* data = nullptr;
        ok = ok && SUCCEEDED(readback->Map(0, nullptr, &data));
        if (ok) {
            out->resize(static_cast<size_t>(width) * 4 * height);
            std::memcpy(out->data(), data, out->size());
            readback->Unmap(0, nullptr);
        } else {
            std::printf("FAIL draw: the device did not finish\n");
        }
        if (g_debugLayer) {
            Check("d3d12 debug layer: no warning or error", DebugLayerClean());
        }
        return ok;
    }

    // With TSV_D3D12_DEBUG set (and the Graphics Tools installed): what the debug layer said
    // since the last call, printed; true when it was neither a warning nor an error. Resource
    // states and descriptors are checked there, which the software device itself does not.
    bool DebugLayerClean() {
        ID3D12InfoQueue* info = nullptr;
        if (FAILED(device->QueryInterface(IID_PPV_ARGS(&info)))) {
            return true;
        }
        int bad = 0;
        for (UINT64 i = 0; i < info->GetNumStoredMessages(); ++i) {
            SIZE_T size = 0;
            info->GetMessage(i, nullptr, &size);
            std::vector<uint8_t> bytes(size);
            D3D12_MESSAGE* message = reinterpret_cast<D3D12_MESSAGE*>(bytes.data());
            if (SUCCEEDED(info->GetMessage(i, message, &size)) &&
                message->Severity <= D3D12_MESSAGE_SEVERITY_WARNING) {
                ++bad;
                std::printf("  d3d12: %s\n", message->pDescription);
            }
        }
        info->ClearStoredMessages();
        info->Release();
        return bad == 0;
    }
};

constexpr UINT kWidth = 256, kHeight = 256;
constexpr float kBlue[4] = {0.0f, 0.0f, 1.0f, 1.0f};

// The headset's painter (the free functions), with our own shapes only.
bool Render(const gadgetmesh::Shown& shown, std::vector<uint8_t>* out) {
    Bench bench;
    if (!bench.Setup(kWidth, kHeight, kBlue)) {
        return false;
    }
    gadgetmesh::Error error;
    if (!gadgetmesh::Initialize(bench.device, Bench::kFormat, &error)) {
        std::printf("FAIL draw: %s failed (0x%08X)\n", error.step,
                    static_cast<unsigned>(error.result));
        return false;
    }
    const bool ok = bench.Run(kBlue, [&](ID3D12GraphicsCommandList* list,
                                          D3D12_CPU_DESCRIPTOR_HANDLE rtv) {
        gadgetmesh::Draw(list, shown, rtv, kWidth, kHeight);
    }, out);
    gadgetmesh::Stop();
    return ok;
}

void TestDraw() {
    // A gourd 40 cm ahead, upright, and a sticky bomb up and to the left of it.
    gadgetmesh::Shown shown;
    gadgetmesh::Placed gourd;
    gourd.shape = gadgetmesh::kGourd;
    gourd.origin[0] = 40.0f;
    gadgetmesh::Placed bomb;
    bomb.shape = gadgetmesh::kSticky;
    bomb.origin[0] = 40.0f;
    bomb.origin[1] = 20.0f;
    bomb.origin[2] = 20.0f;
    Check("draw: gourd placed",
          gadgetmesh::Project(gourd, kCamera, 1.0f, 1.0f, 1.0f, &shown.item[shown.count++]));
    Check("draw: bomb placed",
          gadgetmesh::Project(bomb, kCamera, 1.0f, 1.0f, 1.0f, &shown.item[shown.count++]));
    std::vector<uint8_t> image;
    if (!Render(shown, &image)) {
        Check("draw: rendered", false);
        return;
    }
    const auto at = [&](int x, int y, int k) { return image[(y * kWidth + x) * 4 + k]; };
    // The middle is the gourd's waist (the red cord), a little below it its tan body.
    const int cx = kWidth / 2, cy = kHeight / 2;
    Check("draw: the middle is drawn", !(at(cx, cy, 2) > 240 && at(cx, cy, 0) < 15));
    const int by = cy + 22;  // 7 cm below the waist at 40 cm: about 22 pixels
    Check("draw: the body is warm (more red than blue)", at(cx, by, 0) > at(cx, by, 2));
    // The corners are untouched.
    Check("draw: corners untouched", at(2, 2, 2) > 240 && at(2, 2, 0) < 15 &&
                                         at(kWidth - 3, kHeight - 3, 2) > 240);
    // The bomb: up and to the left (image x < middle, y < middle), dark.
    const int bx = cx - static_cast<int>(0.5f * kWidth * 20.0f / 40.0f);
    const int bomby = cy - static_cast<int>(0.5f * kHeight * 20.0f / 40.0f);
    Check("draw: the bomb is up and left, and dark",
          at(bx, bomby, 2) < 200 && at(bx, bomby, 0) < 120);
    int changed = 0;
    for (UINT i = 0; i < kWidth * kHeight; ++i) {
        changed += !(image[i * 4 + 2] > 240 && image[i * 4] < 15);
    }
    std::printf("draw: %d pixels changed\n", changed);
    Check("draw: a fair part of the image", changed > 1500 && changed < 30000);
}

void TestDepth() {
    // A dark bomb straight behind the gourd's lower bulb, drawn after it: the gourd stays in
    // front (the meshes' own depth).
    gadgetmesh::Shown shown;
    gadgetmesh::Placed gourd;
    gourd.shape = gadgetmesh::kGourd;
    gourd.origin[0] = 40.0f;
    gadgetmesh::Placed bomb;
    bomb.shape = gadgetmesh::kSticky;
    bomb.origin[0] = 52.0f;
    bomb.origin[2] = -7.0f * 52.0f / 40.0f;  // on the same line from the eye as (40, 0, -7)
    gadgetmesh::Project(gourd, kCamera, 1.0f, 1.0f, 1.0f, &shown.item[shown.count++]);
    gadgetmesh::Project(bomb, kCamera, 1.0f, 1.0f, 1.0f, &shown.item[shown.count++]);
    std::vector<uint8_t> image;
    if (!Render(shown, &image)) {
        Check("depth: rendered", false);
        return;
    }
    const int x = kWidth / 2, y = kHeight / 2 + 22;
    const uint8_t* p = &image[(y * kWidth + x) * 4];
    std::printf("depth: the pixel there is %d %d %d\n", p[0], p[1], p[2]);
    Check("depth: the gourd in front of the bomb behind it", p[0] > p[2] + 20);
}

// A square in a shape's YZ plane facing -X (the eye, in these tests): `half` cm each way from
// (0, y, z), with UVs from 0 at its top left (as the eye sees it) to `repeat` at its bottom
// right, in colour `c`. Left is +Y.
void Square(float y, float z, float half, float repeat, const float c[3],
            std::vector<gadgetmesh::Vertex>* out) {
    const float corner[4][4] = {
        {y + half, z + half, 0.0f, 0.0f},
        {y - half, z + half, repeat, 0.0f},
        {y - half, z - half, repeat, repeat},
        {y + half, z - half, 0.0f, repeat},
    };
    for (int i : {0, 1, 2, 0, 2, 3}) {
        gadgetmesh::Vertex v{};
        v.p[1] = corner[i][0];
        v.p[2] = corner[i][1];
        v.n[0] = -1.0f;
        v.uv[0] = corner[i][2];
        v.uv[1] = corner[i][3];
        for (int k = 0; k < 3; ++k) v.c[k] = c[k];
        out->push_back(v);
    }
}

void AddPart(gadgetmesh::Models* m, int shape, int texture,
             const std::vector<gadgetmesh::Vertex>& v) {
    gadgetmesh::Part part;
    part.first = static_cast<uint32_t>(m->vertices[shape].size());
    part.count = static_cast<uint32_t>(v.size());
    part.texture = texture;
    m->vertices[shape].insert(m->vertices[shape].end(), v.begin(), v.end());
    m->parts[shape].push_back(part);
    m->got[shape] = true;
}

// A 16 x 16 checker of red and green in cells of 4 texels, whose smaller levels are all
// yellow: a draw that shows yellow sampled a smaller level.
gadgetmesh::Texture Checker() {
    gadgetmesh::Texture t;
    t.width = t.height = 16;
    t.levels = gadgetmesh::FullChain(16, 16);
    t.texels.resize(gadgetmesh::LevelOffset(t, t.levels));
    for (uint32_t y = 0; y < 16; ++y) {
        for (uint32_t x = 0; x < 16; ++x) {
            uint8_t* p = &t.texels[(y * 16 + x) * 4];
            const bool red = ((x / 4) + (y / 4)) % 2 == 0;
            p[0] = red ? 255 : 0;
            p[1] = red ? 0 : 255;
            p[2] = 0;
            p[3] = 255;
        }
    }
    for (size_t i = gadgetmesh::LevelOffset(t, 1); i < t.texels.size(); i += 4) {
        t.texels[i] = 255;
        t.texels[i + 1] = 255;
        t.texels[i + 2] = 0;
        t.texels[i + 3] = 255;
    }
    return t;
}

// Where things are drawn (kCamera, tangents 1, 256 x 256): a shape space point (40, y, z) lands
// on pixel (128 - 3.2 y, 128 - 3.2 z).
//  - the sticky bomb's place: a textured square (16 texels on about 32 pixels: the largest
//    level) left of the middle, and an untextured white one right of it;
//  - the gourd's: a textured square of two repeats below the middle (it has to wrap);
//  - the smoke bomb's: a textured square 400 cm away, a few pixels across (a smaller level).
gadgetmesh::Models TexturedScene() {
    gadgetmesh::Models m;
    m.version = 2;
    m.textures.push_back(Checker());
    const float white[3] = {1.0f, 1.0f, 1.0f};
    std::vector<gadgetmesh::Vertex> v;
    Square(6.0f, 8.0f, 5.0f, 1.0f, white, &v);
    AddPart(&m, gadgetmesh::kSticky, 0, v);
    v.clear();
    Square(-6.0f, 8.0f, 3.0f, 1.0f, white, &v);
    AddPart(&m, gadgetmesh::kSticky, gadgetmesh::kNoTexture, v);
    v.clear();
    Square(0.0f, -10.0f, 10.0f, 2.0f, white, &v);
    AddPart(&m, gadgetmesh::kGourd, 0, v);
    v.clear();
    Square(0.0f, 0.0f, 8.0f, 1.0f, white, &v);
    AddPart(&m, gadgetmesh::kSmoke, 0, v);
    return m;
}

gadgetmesh::Shown TexturedShown() {
    gadgetmesh::Shown shown;
    const struct {
        int shape;
        float x, y, z;
    } placed[] = {{gadgetmesh::kSticky, 40.0f, 0.0f, 0.0f},
                  {gadgetmesh::kGourd, 40.0f, 0.0f, 0.0f},
                  {gadgetmesh::kSmoke, 400.0f, 160.0f, -160.0f}};
    for (const auto& p : placed) {
        gadgetmesh::Placed where;
        where.shape = p.shape;
        where.origin[0] = p.x;
        where.origin[1] = p.y;
        where.origin[2] = p.z;
        gadgetmesh::Project(where, kCamera, 1.0f, 1.0f, 1.0f, &shown.item[shown.count++]);
    }
    return shown;
}

bool Red(const uint8_t* p) { return p[0] > 120 && p[1] < 60 && p[2] < 60; }
bool Green(const uint8_t* p) { return p[1] > 120 && p[0] < 60 && p[2] < 60; }
bool Yellow(const uint8_t* p) { return p[0] > 120 && p[1] > 120 && p[2] < 60; }
bool White(const uint8_t* p) { return p[0] > 120 && p[1] > 120 && p[2] > 120; }

bool TexturedRender(Bench& bench, gadgetmesh::Painter& painter, const gadgetmesh::Models& models,
                    const char* label, std::vector<uint8_t>* image) {
    gadgetmesh::Error error;
    if (!painter.InitializeWith(bench.device, Bench::kFormat, &models, &error)) {
        std::printf("FAIL %s: %s failed (0x%08X)\n", label, error.step,
                    static_cast<unsigned>(error.result));
        return false;
    }
    painter.TexturesReady(5000);
    const gadgetmesh::Shown shown = TexturedShown();
    return bench.Run(kBlue, [&](ID3D12GraphicsCommandList* list, D3D12_CPU_DESCRIPTOR_HANDLE rtv) {
        painter.Draw(list, shown, rtv, kWidth, kHeight);
    }, image);
}

void TestTexturedDraw() {
    Bench bench;
    if (!bench.Setup(kWidth, kHeight, kBlue)) {
        Check("textured: a software device", false);
        return;
    }
    const gadgetmesh::Models scene = TexturedScene();
    std::vector<uint8_t> images[2];
    const shaders::Kind kinds[2] = {shaders::Kind::Dxil, shaders::Kind::Dxbc};
    for (int k = 0; k < 2; ++k) {
        char label[128];
        const auto name = [&](const char* what) {
            std::snprintf(label, sizeof(label), "textured (%s): %s", shaders::KindName(kinds[k]),
                          what);
            return label;
        };
        gadgetmesh::Painter painter;
        painter.OnlyShaders(kinds[k]);
        std::vector<uint8_t>& image = images[k];
        if (!TexturedRender(bench, painter, scene, name("drawn"), &image)) {
            Check(name("drawn"), false);
            continue;
        }
        Check(name("the texture is on the GPU"), painter.Textures() == 1 && painter.TexturesReady());
        const auto at = [&](int x, int y) { return &image[(y * kWidth + x) * 4]; };
        // The near square: both colours of the checker, in cells of about 8 pixels.
        int red = 0, green = 0, yellow = 0;
        for (int y = 90; y < 115; ++y) {
            for (int x = 96; x < 122; ++x) {
                red += Red(at(x, y));
                green += Green(at(x, y));
                yellow += Yellow(at(x, y));
            }
        }
        std::printf("  %s: near square %d red, %d green, %d yellow of 650 pixels\n",
                    shaders::KindName(kinds[k]), red, green, yellow);
        Check(name("the checker's red and green both show"), red > 150 && green > 150);
        Check(name("near, the largest level only"), yellow == 0);
        // Its untextured neighbour has its vertices' white.
        Check(name("a part with no texture has its own colour"), White(at(147, 103)));
        // The square of two repeats, along a row inside one row of cells: 8 cells, 7 changes
        // from red to green or back (pixels between two cells count for neither).
        int changes = 0, last = -1;
        for (int x = 98; x < 158; ++x) {
            const int now = Red(at(x, 156)) ? 0 : (Green(at(x, 156)) ? 1 : -1);
            if (now >= 0) {
                changes += last >= 0 && now != last;
                last = now;
            }
        }
        std::printf("  %s: %d colour changes along the repeated square\n",
                    shaders::KindName(kinds[k]), changes);
        Check(name("the texture wraps"), changes >= 6 && changes <= 8);
        // The far square: the smaller levels' yellow.
        const uint8_t* distant = at(77, 179);
        std::printf("  %s: far square %d %d %d\n", shaders::KindName(kinds[k]), distant[0],
                    distant[1], distant[2]);
        Check(name("far away, a smaller level"), Yellow(distant));
        painter.Stop();
    }
    if (!images[0].empty() && images[0].size() == images[1].size()) {
        int apart = 0;
        for (size_t i = 0; i < images[0].size(); ++i) {
            apart = std::max(apart, std::abs(int(images[0][i]) - int(images[1][i])));
        }
        std::printf("  textured: DXIL and DXBC differ by %d at most\n", apart);
        Check("textured: DXIL and DXBC draw the same", apart <= 3);
    }

    // Textures that could not be made: the textured parts in their vertices' colours.
    gadgetmesh::Models bare = scene;
    bare.textures.clear();
    gadgetmesh::Painter painter;
    std::vector<uint8_t> image;
    if (!TexturedRender(bench, painter, bare, "textured: none", &image)) {
        Check("textured: drawn without textures", false);
        return;
    }
    int coloured = 0, white = 0;
    for (int y = 90; y < 115; ++y) {
        for (int x = 96; x < 122; ++x) {
            const uint8_t* p = &image[(y * kWidth + x) * 4];
            coloured += Red(p) || Green(p) || Yellow(p);
            white += White(p);
        }
    }
    Check("textured: without its texture a part has its vertices' colour",
          coloured == 0 && white > 500 && !painter.TexturesReady() && painter.Textures() == 0);
    painter.Stop();
}

// --render: the models file drawn from a few sides to a PNG, to look at without the game.
bool WritePng(const char* path, UINT width, UINT height, const std::vector<uint8_t>& rgba) {
    wchar_t wide[MAX_PATH] = {};
    if (!MultiByteToWideChar(CP_ACP, 0, path, -1, wide, MAX_PATH)) {
        return false;
    }
    std::vector<uint8_t> bgr(static_cast<size_t>(width) * height * 3);
    for (size_t i = 0; i < static_cast<size_t>(width) * height; ++i) {
        bgr[i * 3] = rgba[i * 4 + 2];
        bgr[i * 3 + 1] = rgba[i * 4 + 1];
        bgr[i * 3 + 2] = rgba[i * 4];
    }
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    IWICImagingFactory* factory = nullptr;
    IWICStream* stream = nullptr;
    IWICBitmapEncoder* encoder = nullptr;
    IWICBitmapFrameEncode* frame = nullptr;
    WICPixelFormatGUID format = GUID_WICPixelFormat24bppBGR;
    bool ok = SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                         IID_PPV_ARGS(&factory))) &&
              SUCCEEDED(factory->CreateStream(&stream)) &&
              SUCCEEDED(stream->InitializeFromFilename(wide, GENERIC_WRITE)) &&
              SUCCEEDED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) &&
              SUCCEEDED(encoder->Initialize(stream, WICBitmapEncoderNoCache)) &&
              SUCCEEDED(encoder->CreateNewFrame(&frame, nullptr)) &&
              SUCCEEDED(frame->Initialize(nullptr)) && SUCCEEDED(frame->SetSize(width, height)) &&
              SUCCEEDED(frame->SetPixelFormat(&format)) &&
              format == GUID_WICPixelFormat24bppBGR &&
              SUCCEEDED(frame->WritePixels(height, width * 3, static_cast<UINT>(bgr.size()),
                                           bgr.data())) &&
              SUCCEEDED(frame->Commit()) && SUCCEEDED(encoder->Commit());
    if (frame) frame->Release();
    if (encoder) encoder->Release();
    if (stream) stream->Release();
    if (factory) factory->Release();
    return ok;
}

// Turned `turn` degrees about the up axis after leaning `lean` degrees back (about Y).
void Turn(float turn, float lean, gadgetmesh::Placed* p) {
    const float a = turn * 3.14159265f / 180.0f, b = lean * 3.14159265f / 180.0f;
    const float ca = std::cos(a), sa = std::sin(a), cb = std::cos(b), sb = std::sin(b);
    // Columns of Rz(a) Ry(b): where the shape's X, Y and Z go.
    const float x[3] = {ca * cb, sa * cb, -sb};
    const float y[3] = {-sa, ca, 0.0f};
    const float z[3] = {ca * sb, sa * sb, cb};
    for (int k = 0; k < 3; ++k) {
        p->x[k] = x[k];
        p->y[k] = y[k];
        p->z[k] = z[k];
    }
}

int RenderFile(const char* bin, const char* png) {
    std::ifstream file(bin, std::ios::binary);
    const std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(file)),
                                     std::istreambuf_iterator<char>());
    gadgetmesh::Models models;
    if (!gadgetmesh::ParseModels(bytes.data(), bytes.size(), &models)) {
        std::printf("%s: not a models file\n", bin);
        return 1;
    }
    constexpr UINT kCell = 512, kColumns = 3, kRows = 2;
    const float grey[4] = {0.62f, 0.62f, 0.62f, 1.0f};
    Bench bench;
    if (!bench.Setup(kCell * kColumns, kCell * kRows, grey)) {
        return 1;
    }
    gadgetmesh::Painter painter;
    gadgetmesh::Error error;
    if (!painter.InitializeWith(bench.device, Bench::kFormat, &models, &error)) {
        std::printf("painter: %s failed (0x%08X)\n", error.step,
                    static_cast<unsigned>(error.result));
        return 1;
    }
    const bool textured = painter.TexturesReady(10000);
    std::printf("%s: version %u, %zu textures (%s)\n", bin, models.version, models.textures.size(),
                textured ? "drawn" : "not drawn");
    for (const gadgetmesh::Texture& t : models.textures) {
        std::printf("  texture %u x %u, %u levels\n", t.width, t.height, t.levels);
    }
    // Each cell: a shape, how far (cm), how it is turned and leant (degrees), how far up its
    // Z axis the middle of the cell is, and the cell's half-angle tangent. Top: the gourd from
    // two sides and its big bulb close up (about as a hand holds it to the eye); bottom: the
    // kunai, the pair as worn, and the pair's strap and handles close up.
    const struct {
        int shape;
        float distance, turn, lean, middle, tangent;
    } cells[kColumns * kRows] = {
        {gadgetmesh::kGourd, 40.0f, 30.0f, 0.0f, 1.0f, 0.42f},
        {gadgetmesh::kGourd, 40.0f, 210.0f, 15.0f, 1.0f, 0.42f},
        {gadgetmesh::kGourd, 20.0f, 60.0f, 0.0f, -5.0f, 0.33f},
        {gadgetmesh::kKunai, 40.0f, 60.0f, 0.0f, 5.5f, 0.36f},
        {gadgetmesh::kKunaiWorn, 40.0f, 20.0f, 0.0f, 6.5f, 0.36f},
        {gadgetmesh::kKunaiWorn, 18.0f, 40.0f, 0.0f, 9.0f, 0.36f},
    };
    std::vector<uint8_t> image;
    const bool ok = bench.Run(grey, [&](ID3D12GraphicsCommandList* list,
                                        D3D12_CPU_DESCRIPTOR_HANDLE rtv) {
        for (UINT i = 0; i < kColumns * kRows; ++i) {
            const float left = float((i % kColumns) * kCell), top = float((i / kColumns) * kCell);
            const D3D12_VIEWPORT viewport{left, top, float(kCell), float(kCell), 0.0f, 1.0f};
            const D3D12_RECT scissor{LONG(left), LONG(top), LONG(left + kCell), LONG(top + kCell)};
            list->RSSetViewports(1, &viewport);
            list->RSSetScissorRects(1, &scissor);
            gadgetmesh::Placed placed;
            placed.shape = cells[i].shape;
            Turn(cells[i].turn, cells[i].lean, &placed);
            placed.origin[0] = cells[i].distance - placed.z[0] * cells[i].middle;
            placed.origin[1] = -placed.z[1] * cells[i].middle;
            placed.origin[2] = -placed.z[2] * cells[i].middle;
            gadgetmesh::Shown shown;
            if (gadgetmesh::Project(placed, kCamera, cells[i].tangent, cells[i].tangent, 1.0f,
                                    &shown.item[0])) {
                shown.count = 1;
                painter.Draw(list, shown, rtv, bench.width, bench.height);
            }
        }
    }, &image);
    painter.Stop();
    if (!ok || !WritePng(png, bench.width, bench.height, image)) {
        std::printf("could not write %s\n", png);
        return 1;
    }
    std::printf("wrote %s\n", png);
    return 0;
}

// --- Lit, as in the game (fix/gadget-polish) ----------------------------------------------------

// A scene image the light is read from: a sky over the upper part, a sunlit field below, and a
// dark band (a tree line) between, cleared into a render target the painter reads.
struct Scene {
    ID3D12Resource* image = nullptr;
    ID3D12DescriptorHeap* heap = nullptr;
    bool Make(Bench& bench) {
        D3D12_HEAP_PROPERTIES own{D3D12_HEAP_TYPE_DEFAULT};
        D3D12_RESOURCE_DESC desc{};
        desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        desc.Width = bench.width;
        desc.Height = bench.height;
        desc.DepthOrArraySize = 1;
        desc.MipLevels = 1;
        desc.Format = Bench::kFormat;
        desc.SampleDesc = {1, 0};
        desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
        D3D12_DESCRIPTOR_HEAP_DESC heapDesc{D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 1};
        return SUCCEEDED(bench.device->CreateCommittedResource(&own, D3D12_HEAP_FLAG_NONE, &desc,
                                                               D3D12_RESOURCE_STATE_RENDER_TARGET, nullptr,
                                                               IID_PPV_ARGS(&image))) &&
               SUCCEEDED(bench.device->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&heap)));
    }
    // Clears it (sky, trees, field) and copies it under the target, then leaves it for the
    // painter to read.
    // `gamePainter`, `game` (may be null): a shape the game draws, drawn into the scene itself
    // (the way the painter draws without a scene's light), as the game's nocked arrow beside the
    // extra ones.
    void Paint(Bench& bench, ID3D12GraphicsCommandList* list, gadgetmesh::Painter* gamePainter = nullptr,
               const gadgetmesh::Shown* game = nullptr) {
        const D3D12_CPU_DESCRIPTOR_HANDLE rtv = heap->GetCPUDescriptorHandleForHeapStart();
        bench.device->CreateRenderTargetView(image, nullptr, rtv);
        const LONG w = LONG(bench.width), h = LONG(bench.height);
        const float sky[4] = {0.62f, 0.74f, 0.90f, 1.0f}, trees[4] = {0.16f, 0.22f, 0.12f, 1.0f},
                    field[4] = {0.42f, 0.46f, 0.26f, 1.0f};
        const D3D12_RECT top{0, 0, w, h * 45 / 100}, band{0, h * 45 / 100, w, h * 55 / 100},
            bottom{0, h * 55 / 100, w, h};
        list->ClearRenderTargetView(rtv, sky, 1, &top);
        list->ClearRenderTargetView(rtv, trees, 1, &band);
        list->ClearRenderTargetView(rtv, field, 1, &bottom);
        if (gamePainter && game && game->count > 0) {
            gamePainter->Draw(list, *game, rtv, bench.width, bench.height);
        }
        D3D12_RESOURCE_BARRIER b[2] = {};
        for (D3D12_RESOURCE_BARRIER& x : b) x.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        b[0].Transition.pResource = image;
        b[0].Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
        b[0].Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE;
        b[1].Transition.pResource = bench.target;
        b[1].Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
        b[1].Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_DEST;
        list->ResourceBarrier(2, b);
        list->CopyResource(bench.target, image);
        b[0].Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_SOURCE;
        b[0].Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        b[1].Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
        b[1].Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
        list->ResourceBarrier(2, b);
    }
    // Back to a render target, for the next Paint.
    void Done(ID3D12GraphicsCommandList* list) {
        D3D12_RESOURCE_BARRIER b{};
        b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        b.Transition.pResource = image;
        b.Transition.StateBefore = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        b.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
        list->ResourceBarrier(1, &b);
    }
    ~Scene() {
        if (image) image->Release();
        if (heap) heap->Release();
    }
};

// One view: `shape` `distance` cm ahead, turned and leant (Turn), the cell's middle `middle` cm
// up its Z; held in a fist of `fist` cm (0 none). The sun from the upper left and a little
// toward the eye, warm, 60% of the light.
struct LitCell {
    int shape;
    float distance, turn, lean, middle, tangent, fist;
    // The game's own shape beside it, `twin` cm above it (0: none), drawn into the scene as the
    // game would (darker and warmer than ours, by kTwinTint); with `copyShare`, the shape copies
    // its look (Placed::copy).
    float twin = 0.0f;
    float copyShare = 0.0f;
};
const float kTwinTint[3] = {0.60f, 0.57f, 0.53f};

bool LitView(Bench& bench, gadgetmesh::Painter& painter, Scene& scene, const LitCell& cell,
             std::vector<uint8_t>* image) {
    gadgetmesh::Placed placed;
    placed.shape = cell.shape;
    Turn(cell.turn, cell.lean, &placed);
    placed.origin[0] = cell.distance - placed.z[0] * cell.middle;
    placed.origin[1] = -placed.z[1] * cell.middle;
    placed.origin[2] = -placed.z[2] * cell.middle;
    float toward[3] = {-0.35f, 0.55f, 0.76f};
    const float l = std::sqrt(toward[0] * toward[0] + toward[1] * toward[1] + toward[2] * toward[2]);
    for (float& v : toward) v /= l;
    gadgetmesh::Shown shown;
#ifdef TSV_GADGET_SHADE
    if (cell.fist > 0.0f) handdepth::HoldIn(&placed, cell.fist);
    gadgetmesh::SunLight sun;
    std::memcpy(sun.toward, toward, sizeof(toward));
    sun.colour[0] = 1.06f;
    sun.colour[1] = 1.0f;
    sun.colour[2] = 0.90f;
    sun.share = 0.6f;
    const bool projected =
        gadgetmesh::Project(placed, kCamera, cell.tangent, cell.tangent, 0.9f, &shown.item[0], toward, nullptr, &sun);
#else
    const bool projected =
        gadgetmesh::Project(placed, kCamera, cell.tangent, cell.tangent, 0.9f, &shown.item[0], toward);
#endif
    shown.count = projected ? 1 : 0;
    // The game's twin: the same shape `twin` cm above it (+Z), in the scene.
    gadgetmesh::Shown game;
    if (cell.twin > 0.0f && projected) {
        gadgetmesh::Placed twin = placed;
        twin.origin[2] += cell.twin;
        for (int k = 0; k < 3; ++k) twin.tint[k] = kTwinTint[k];
        twin.fist[3] = 0.0f;
        game.count = gadgetmesh::Project(twin, kCamera, cell.tangent, cell.tangent, 1.0f, &game.item[0], toward) ? 1 : 0;
#ifdef TSV_GADGET_COPY
        // The step from the twin to this one, in this one's own space (its axes are unit).
        const float step[3] = {0.0f, 0.0f, -cell.twin};
        placed.copy[0] = step[0] * placed.x[0] + step[1] * placed.x[1] + step[2] * placed.x[2];
        placed.copy[1] = step[0] * placed.y[0] + step[1] * placed.y[1] + step[2] * placed.y[2];
        placed.copy[2] = step[0] * placed.z[0] + step[1] * placed.z[1] + step[2] * placed.z[2];
        placed.copy[3] = cell.copyShare;
        gadgetmesh::Project(placed, kCamera, cell.tangent, cell.tangent, 0.9f, &shown.item[0], toward, nullptr, &sun);
        // The trims as the game draws them (arrow_brightness 1): the projection's 0.9 undone.
        for (int k = 0; k < 3; ++k) shown.item[0].tint[k] = 1.0f;
#endif
    }
    const float black[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    return bench.Run(black, [&](ID3D12GraphicsCommandList* list, D3D12_CPU_DESCRIPTOR_HANDLE rtv) {
        scene.Paint(bench, list, &painter, &game);
        painter.Draw(list, shown, rtv, bench.width, bench.height, scene.image);
        scene.Done(list);
    }, image);
}

const LitCell kLitCells[6] = {
    {gadgetmesh::kKunai, 30.0f, 60.0f, -25.0f, 5.5f, 0.42f, 4.0f},
    {gadgetmesh::kKunai, 30.0f, 200.0f, 35.0f, 6.0f, 0.42f, 0.0f},
    {gadgetmesh::kGourd, 38.0f, 30.0f, 0.0f, 0.0f, 0.42f, 0.0f},
    {gadgetmesh::kArrowHeld, 60.0f, 75.0f, 80.0f, -30.0f, 0.7f, 3.0f, 6.0f, 0.9f},
    {gadgetmesh::kArrowShaft, 26.0f, 40.0f, 15.0f, 20.0f, 0.42f, 0.0f},
    {gadgetmesh::kSmoke, 22.0f, 30.0f, 10.0f, 0.0f, 0.42f, 0.0f},
};

int RenderLit(const char* bin, const char* png) {
    gadgetmesh::Models models;
    bool have = false;
    if (bin && std::strcmp(bin, "-") != 0) {
        std::ifstream file(bin, std::ios::binary);
        const std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        have = gadgetmesh::ParseModels(bytes.data(), bytes.size(), &models);
        std::printf("%s: %s\n", bin, have ? "the game's models" : "not a models file (our own shapes)");
    }
    constexpr UINT kCell = 512, kColumns = 3, kRows = 2;
    const float black[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    Bench bench;
    Scene scene;
    if (!bench.Setup(kCell, kCell, black) || !scene.Make(bench)) {
        return 1;
    }
    gadgetmesh::Painter painter;
    gadgetmesh::Error error;
    if (!painter.InitializeWith(bench.device, Bench::kFormat, have ? &models : nullptr, &error)) {
        std::printf("painter: %s failed (0x%08X)\n", error.step, static_cast<unsigned>(error.result));
        return 1;
    }
    painter.TexturesReady(10000);
    std::vector<uint8_t> sheet(static_cast<size_t>(kCell) * kColumns * kCell * kRows * 4);
    for (UINT i = 0; i < kColumns * kRows; ++i) {
        std::vector<uint8_t> image;
        if (!LitView(bench, painter, scene, kLitCells[i], &image)) {
            std::printf("view %u: not drawn\n", i);
            return 1;
        }
        const UINT left = (i % kColumns) * kCell, top = (i / kColumns) * kCell;
        for (UINT y = 0; y < kCell; ++y) {
            std::memcpy(&sheet[((static_cast<size_t>(top) + y) * kCell * kColumns + left) * 4],
                        &image[static_cast<size_t>(y) * kCell * 4], static_cast<size_t>(kCell) * 4);
        }
    }
    painter.Stop();
    if (!WritePng(png, kCell * kColumns, kCell * kRows, sheet)) {
        std::printf("could not write %s\n", png);
        return 1;
    }
    std::printf("wrote %s\n", png);
    return 0;
}

#ifdef TSV_GADGET_SHADE
bool NearF(float a, float b, float tolerance) { return std::fabs(a - b) <= tolerance; }

// The shading's pure parts (render/GadgetShade.h): what the shader does, step for step.
void TestShade() {
    namespace gs = gadgetshade;
    Check("shade: E is the grey card's", NearF(gs::SceneLight(0.18f), 1.0f, 1e-5f) &&
                                              NearF(gs::SceneLight(0.9f), gs::kMostLight, 1e-5f));
    const float grass[3] = {0.18f, 0.21f, 0.07f};
    float lit[3];
    gs::LightOf(grass, lit);
    Check("shade: grass lights with its brightness, not its green",
          NearF(gs::Luma(lit), gs::Luma(grass), 1e-4f) && lit[1] - lit[2] < 0.5f * (grass[1] - grass[2]));
    Check("shade: a reflection up sees the sky, down the ground",
          NearF(gs::MirrorBehind(0.1f, 0.9f, 1.0f), 0.9f, 1e-6f) && NearF(gs::MirrorBehind(0.1f, 0.9f, -1.0f), 0.1f, 1e-6f) &&
              NearF(gs::MirrorBehind(0.1f, 0.9f, 0.0f), 0.5f, 1e-6f));
    Check("shade: ring weights favour the side faced",
          NearF(gs::RingWeight(1.0f, 0.0f, 0.0f, 0.0f), 1.0f, 1e-6f) &&
              gs::RingWeight(0.0f, -1.0f, 0.0f, -1.0f) > 1.9f && gs::RingWeight(0.0f, 1.0f, 0.0f, -1.0f) < 0.2f);
    Check("shade: steel is sharper than wood, but no mirror", gs::Shininess(gs::Roughness(1.0f)) > 30.0f &&
                                                                   gs::Shininess(gs::Roughness(1.0f)) < 150.0f &&
                                                                   gs::Shininess(gs::Roughness(0.0f)) < 15.0f &&
                                                                   gs::Shininess(gs::Roughness(0.0f)) > 5.0f);
    // Forged steel (the owner on 9217b007e: "metal too smooth, needs roughness").
    float least = 1.0f, most = 0.0f, sum = 0.0f, hashLeast = 1.0f, hashMost = 0.0f;
    int n = 0;
    double acrossStep = 0.0, alongStep = 0.0;
    for (int ix = 0; ix < 40; ++ix) {
        for (int iz = 0; iz < 80; ++iz) {
            const float x = -1.5f + 0.075f * ix, z = 4.0f + 0.15f * iz;
            const float r = gs::SteelRoughness(gs::Streaks(x, z), gs::Blotches(x, z));
            least = std::fmin(least, r);
            most = std::fmax(most, r);
            sum += r;
            ++n;
            acrossStep += std::fabs(gs::Streaks(x + 0.2f, z) - gs::Streaks(x, z));
            alongStep += std::fabs(gs::Streaks(x, z + 0.2f) - gs::Streaks(x, z));
            const float h = gs::Hash01(ix - 20, iz * 7 - 300);
            hashLeast = std::fmin(hashLeast, h);
            hashMost = std::fmax(hashMost, h);
        }
    }
    std::printf("  steel: roughness %.3f to %.3f, mean %.3f; streak change across %.3f, along %.3f\n", least, most,
                sum / n, acrossStep / n, alongStep / n);
    Check("steel: rough, within forged steel's 0.35..0.58", least >= 0.35f && most <= 0.58f);
    Check("steel: it varies over the blade", least < 0.41f && most > 0.49f);
    Check("steel: about 0.45 on average", NearF(sum / n, 0.45f, 0.03f));
    Check("steel: streaks change across the blade, hardly along it", acrossStep > 6.0 * alongStep);
    Check("steel: the hash within 0..1", hashLeast >= 0.0f && hashMost < 1.0f && hashMost - hashLeast > 0.9f);
    Check("steel: the same hash each time", gs::Hash01(3, -7) == gs::Hash01(3, -7) && gs::Hash01(3, -7) != gs::Hash01(-7, 3));
    Check("steel: forge scale and edges darken it", gs::SteelShade(0.0f, 1.0f) < gs::SteelShade(1.0f, 1.0f) &&
                                                       gs::SteelShade(1.0f, 0.0f) < gs::SteelShade(1.0f, 1.0f) &&
                                                       gs::SteelShade(0.0f, 0.0f) >= 0.5f && gs::SteelShade(1.0f, 1.0f) <= 1.051f);
    const float old = gs::Shininess(0.32f), now = gs::Shininess(gs::kRoughMetal);
    Check("steel: a dimmer highlight than the mirror's", gs::Highlight(1.0f, now) < 0.5f * gs::Highlight(1.0f, old));
    Check("steel: and a wider one", gs::Highlight(0.97f, now) > 2.0f * gs::Highlight(0.97f, old));
    Check("steel: brushed: drawn out across the grooves",
          gs::BrushedHighlight(0.97f, 0.0f, 0.2431f, now) > 4.0f * gs::BrushedHighlight(0.97f, 0.2431f, 0.0f, now));
    Check("steel: brushed: its peak where N meets H", gs::BrushedHighlight(1.0f, 0.0f, 0.0f, now) > 1.0f);
    Check("steel: a rough reflection is dimmer at grazing", NearF(gs::FresnelRough(0.04f, 0.0f, 0.45f), 0.55f, 1e-5f) &&
                                                               NearF(gs::FresnelRough(0.6f, 0.0f, 0.45f), 0.6f, 1e-5f) &&
                                                               NearF(gs::FresnelRough(0.3f, 1.0f, 0.45f), 0.3f, 1e-6f));
    Check("steel: its mirror blurred", gs::MirrorSharpness(gs::kRoughMetal) < 4.5f && gs::MirrorSharpness(0.2f) == 6.0f &&
                                          gs::MirrorBlur(gs::kRoughMetal) > 0.5f);
    Check("shade: Fresnel at normal incidence is F0", NearF(gs::Fresnel(0.04f, 1.0f), 0.04f, 1e-6f));
    Check("shade: Fresnel at grazing is all", NearF(gs::Fresnel(0.04f, 0.0f), 1.0f, 1e-6f));
    Check("shade: a dark blade still shines as steel", gs::F0(0.02f, 1.0f) > 0.25f && NearF(gs::F0(0.5f, 0.0f), 0.04f, 1e-6f));
    Check("shade: the highlight peaks where N meets H", gs::Highlight(1.0f, 188.0f) > 20.0f &&
                                                             gs::Highlight(0.9f, 188.0f) < 0.01f);
    // The fist: a ball of 4 cm at the origin.
    const float fist[3] = {0.0f, 0.0f, 0.0f};
    const float close[3] = {0.0f, 0.0f, 5.0f}, down[3] = {0.0f, 0.0f, -1.0f}, up[3] = {0.0f, 0.0f, 1.0f};
    const float distant[3] = {0.0f, 0.0f, 40.0f};
    Check("fist: a face toward it near it is shaded", gs::FistOcclusion(close, down, fist, 4.0f) < 0.5f);
    Check("fist: a face away from it is not", NearF(gs::FistOcclusion(close, up, fist, 4.0f), 1.0f, 1e-6f));
    Check("fist: far from it, hardly", gs::FistOcclusion(distant, down, fist, 4.0f) > 0.98f);
    Check("fist: none, none", NearF(gs::FistOcclusion(close, down, fist, 0.0f), 1.0f, 1e-6f));
    const float below[3] = {0.0f, 0.0f, -8.0f}, beside[3] = {10.0f, 0.0f, -8.0f};
    Check("fist: its shadow below it under a high sun", gs::FistShadow(below, up, fist, 4.0f) < 0.01f);
    Check("fist: none beside its shadow", gs::FistShadow(beside, up, fist, 4.0f) > 0.99f);
    Check("fist: none above it", gs::FistShadow(close, up, fist, 4.0f) > 0.99f);
    // The game's light.
    const float sunC[3] = {3.0f, 2.6f, 2.0f}, moonC[3] = {0.02f, 0.03f, 0.05f};
    float colour[3];
    bool moon = true;
    Check("light: the sun's when it is brighter", gs::LightColour(sunC, moonC, colour, &moon) && !moon &&
                                                       colour[0] > colour[2] &&
                                                       NearF(0.2126f * colour[0] + 0.7152f * colour[1] +
                                                                 0.0722f * colour[2], 1.0f, 0.05f));
    const float dark[3] = {0.0f, 0.0f, 0.0f};
    Check("light: the moon's at night", gs::LightColour(dark, moonC, colour, &moon) && moon && colour[2] > colour[0]);
    const float bad[3] = {NAN, 1.0f, 1.0f};
    Check("light: white when neither reads", !gs::LightColour(bad, nullptr, colour, &moon) && colour[0] == 1.0f &&
                                                 colour[1] == 1.0f && colour[2] == 1.0f);
    const float red[3] = {5.0f, 0.0f, 0.0f};
    gs::LightColour(red, nullptr, colour, &moon);
    Check("light: its hue kept within bounds", colour[1] >= 0.4f && colour[0] <= 1.8f);
    Check("light: its share by height", gs::DirectShare(0.9f, false) > gs::DirectShare(0.1f, false) &&
                                            gs::DirectShare(0.9f, true) < gs::DirectShare(0.9f, false) &&
                                            NearF(gs::DirectShare(0.9f, false), 0.6f, 1e-4f));
}

// The vertices' metal, the new arrows, the finger bones and the fist in the shape's space.
void TestPolishShapes() {
    std::vector<gadgetmesh::Vertex> v;
    gadgetmesh::Range r[gadgetmesh::kShapes];
    gadgetmesh::Build(&v, r);
    int bladeMetal = 0, blade = 0, wrapMetal = 0;
    for (uint32_t i = r[gadgetmesh::kKunai].first; i < r[gadgetmesh::kKunai].first + r[gadgetmesh::kKunai].count; ++i) {
        if (v[i].p[2] > 5.0f) {
            ++blade;
            bladeMetal += v[i].m == 1.0f;
        }
        if (std::fabs(v[i].p[2]) < 4.0f && std::hypot(v[i].p[0], v[i].p[1]) < 0.9f) wrapMetal += v[i].m > 0.0f;
    }
    Check("metal: the kunai's blade is steel", blade > 0 && bladeMetal == blade);
    Check("metal: its cord wrap is not", wrapMetal == 0);
    int gourdMetal = 0;
    for (uint32_t i = r[gadgetmesh::kGourd].first; i < r[gadgetmesh::kGourd].first + r[gadgetmesh::kGourd].count; ++i) {
        gourdMetal += v[i].m > 0.0f;
    }
    Check("metal: the gourd has none", gourdMetal == 0);
    const float steel[3] = {0.58f, 0.60f, 0.64f}, wrap[3] = {0.14f, 0.12f, 0.11f}, body[3] = {0.50f, 0.33f, 0.15f};
    Check("metal: a file's grey steel", gadgetmesh::MetalFromColour(steel) > 0.9f);
    Check("metal: a file's dark wrap and tan gourd are not", gadgetmesh::MetalFromColour(wrap) < 0.01f &&
                                                                gadgetmesh::MetalFromColour(body) < 0.01f);
    gadgetmesh::Vertex darkBlade{};
    darkBlade.p[2] = 9.0f;
    std::memcpy(darkBlade.c, wrap, sizeof(wrap));
    Check("metal: a file kunai's blade is steel whatever its colour",
          gadgetmesh::FileMetal(gadgetmesh::kKunai, darkBlade) == 1.0f &&
              gadgetmesh::FileMetal(gadgetmesh::kGourd, darkBlade) == 0.0f);
    // The held arrow looks like the game's (and the quiver's like it): lacquer, gold, rust, the
    // barred feathers seen from both sides, and a steel head.
    const gadgetmesh::detail::ArrowLook look;
    const auto has = [&](int shape, const float c[3]) {
        for (uint32_t i = r[shape].first; i < r[shape].first + r[shape].count; ++i) {
            if (v[i].c[0] == c[0] && v[i].c[1] == c[1] && v[i].c[2] == c[2]) return true;
        }
        return false;
    };
    for (int shape : {static_cast<int>(gadgetmesh::kArrowHeld), static_cast<int>(gadgetmesh::kArrowShaft)}) {
        Check("arrow: the game's look", has(shape, look.lacquer) && has(shape, look.gold) && has(shape, look.rust) &&
                                            has(shape, look.white) && has(shape, look.bar) && has(shape, look.nock));
    }
    int front = 0, back = 0, headMetal = 0, head = 0;
    for (uint32_t i = r[gadgetmesh::kArrowHeld].first; i < r[gadgetmesh::kArrowHeld].first + r[gadgetmesh::kArrowHeld].count; ++i) {
        const gadgetmesh::Vertex& x = v[i];
        const bool feather = (x.c[0] == look.white[0] || x.c[0] == look.bar[0]) && x.n[2] == 0.0f;
        if (feather) {
            // The vanes' normals are square to their radial line: count both turns.
            const float side = x.p[0] * x.n[1] - x.p[1] * x.n[0];
            front += side > 0.0f;
            back += side < 0.0f;
        }
        if (x.p[2] < -66.5f) {
            ++head;
            headMetal += x.m == 1.0f;
        }
    }
    Check("arrow: its feathers seen from both sides", front > 0 && front == back);
    Check("arrow: its head is steel", head > 0 && headMetal == head);
    // The finger bones: depth only, and kept with the game's depth (not a stand-in).
    Check("fingers: depth only", gadgetmesh::IsOccluder(gadgetmesh::kOccluderFinger) &&
                                     !gadgetmesh::IsStandIn(gadgetmesh::kOccluderFinger) &&
                                     gadgetmesh::IsStandIn(gadgetmesh::kOccluderBall) &&
                                     gadgetmesh::IsStandIn(gadgetmesh::kOccluderTube));
    const float a[3] = {0.0f, 0.0f, 0.0f}, b[3] = {3.0f, 0.0f, 0.0f};
    handdepth::Bone bone;
    Check("fingers: a bone", handdepth::BoneFrom(a, b, 1.0f, &bone));
    Check("fingers: ... runs on past both joints", NearF(bone.origin[0], -0.5f, 1e-5f) && NearF(bone.z[0], 4.0f, 1e-5f));
    Check("fingers: ... its thickness", NearF(std::hypot(bone.x[0], bone.x[1], bone.x[2]), 1.0f, 1e-5f) &&
                                             NearF(std::hypot(bone.y[0], bone.y[1], bone.y[2]), 1.0f, 1e-5f) &&
                                             NearF(bone.x[0] * bone.z[0] + bone.x[1] * bone.z[1] + bone.x[2] * bone.z[2], 0.0f, 1e-4f));
    Check("fingers: none of no length", !handdepth::BoneFrom(a, a, 1.0f, &bone));
    float chains[handdepth::kFingers][handdepth::kPoints][3] = {};
    for (int f = 0; f < handdepth::kFingers; ++f) {
        for (int j = 0; j < handdepth::kPoints; ++j) {
            chains[f][j][0] = 8.0f + 2.5f * j;
            chains[f][j][1] = 2.0f - f;
        }
    }
    Check("fingers: a hand's fingers", handdepth::ChainsSane(chains));
    chains[2][3][0] = 60.0f;
    Check("fingers: one far off is not", !handdepth::ChainsSane(chains));
    chains[2][3][0] = NAN;
    Check("fingers: one not a number is not", !handdepth::ChainsSane(chains));
    // The fist in the shape's space: held at its 0; a half-size shape's fist twice as big.
    gadgetmesh::Placed held;
    held.shape = gadgetmesh::kKunai;
    held.origin[0] = 40.0f;
    handdepth::HoldIn(&held, 4.0f);
    gadgetmesh::Instance in;
    Check("fist: placed", gadgetmesh::Project(held, kCamera, 1.0f, 1.0f, 1.0f, &in));
    Check("fist: at the shape's 0", NearF(in.fist[0], 0.0f, 1e-4f) && NearF(in.fist[1], 0.0f, 1e-4f) &&
                                        NearF(in.fist[2], 0.0f, 1e-4f) && NearF(in.fist[3], 4.0f, 1e-4f));
    gadgetmesh::Placed half = held;
    for (int k = 0; k < 3; ++k) {
        half.x[k] *= 0.5f;
        half.y[k] *= 0.5f;
        half.z[k] *= 0.5f;
    }
    half.fist[2] = 2.0f;  // 2 cm up its Z: 4 of its own units
    Check("fist: a half-size shape", gadgetmesh::Project(half, kCamera, 1.0f, 1.0f, 1.0f, &in) &&
                                         NearF(in.fist[3], 8.0f, 1e-3f) && NearF(in.fist[2], 4.0f, 1e-3f));
    Check("eye: a half-size shape's eye in its own units", NearF(in.eye[0], -80.0f, 1e-3f));
    gadgetmesh::Placed loose = held;
    loose.fist[3] = 0.0f;
    gadgetmesh::Project(loose, kCamera, 1.0f, 1.0f, 1.0f, &in);
    Check("fist: none when not held", in.fist[3] == 0.0f);
    gadgetmesh::SunLight sun;
    sun.colour[0] = 1.2f;
    sun.share = 2.0f;
    gadgetmesh::Project(loose, kCamera, 1.0f, 1.0f, 1.0f, &in, sun.toward, nullptr, &sun);
    Check("sun: its colour and share passed, the share at most 1", NearF(in.sun[0], 1.2f, 1e-6f) && in.sun[3] == 1.0f);
}

#ifdef TSV_GADGET_COPY
// The look copied from the game's twin (multi_hold.txt arrow_match), and our own kunai.
void TestCopy() {
    namespace gs = gadgetshade;
    Check("copy: alike is copied", NearF(gs::CopyTrust(0.10f, 0.12f, 0.02f), 1.0f, 1e-6f));
    Check("copy: 16 times as bright or dark still is", NearF(gs::CopyTrust(1.6f, 0.10f, 0.0f), 1.0f, 0.01f) &&
                                                          NearF(gs::CopyTrust(0.00625f, 0.10f, 0.0f), 1.0f, 0.05f));
    Check("copy: 64 times is not", gs::CopyTrust(6.4f, 0.10f, 0.0f) < 0.01f);
    Check("copy: another hue is not", gs::CopyTrust(0.10f, 0.10f, 0.21f) < 0.01f);
    Check("copy: a near-black one whatever its hue", gs::CopyTrust(0.0015f, 0.02f, 0.3f) > 0.99f);
    const float grey[3] = {0.2f, 0.2f, 0.2f}, sky[3] = {0.38f, 0.55f, 0.81f};
    const float dim[3] = {0.002f, 0.002f, 0.002f};
    Check("copy: a hue whatever its brightness", gs::HueApart(grey, dim) < 0.02f);
    Check("copy: hues", gs::HueApart(grey, grey) < 1e-6f && gs::HueApart(grey, sky) > 0.16f);
    // Our own kunai in a kunai's place.
    Check("own kunai: in a kunai's place", gadgetmesh::KunaiShape(gadgetmesh::kKunai, true) == gadgetmesh::kKunaiOwn &&
                                               gadgetmesh::KunaiShape(gadgetmesh::kKunaiWorn, true) == gadgetmesh::kKunaiOwn &&
                                               gadgetmesh::KunaiShape(gadgetmesh::kKunai, false) == gadgetmesh::kKunai &&
                                               gadgetmesh::KunaiShape(gadgetmesh::kGourd, true) == gadgetmesh::kGourd);
    std::vector<gadgetmesh::Vertex> v;
    gadgetmesh::Range r[gadgetmesh::kShapes];
    gadgetmesh::Build(&v, r);
    bool same = r[gadgetmesh::kKunaiOwn].count == r[gadgetmesh::kKunai].count;
    for (uint32_t i = 0; same && i < r[gadgetmesh::kKunai].count; ++i) {
        const gadgetmesh::Vertex& a = v[r[gadgetmesh::kKunai].first + i];
        const gadgetmesh::Vertex& b = v[r[gadgetmesh::kKunaiOwn].first + i];
        same = std::memcmp(&a, &b, sizeof(a)) == 0;
    }
    Check("own kunai: ours, steel and all", same);
    Check("own kunai: never a file's", gadgetmesh::kKunaiOwn > gadgetmesh::kFirstOccluder &&
                                           !gadgetmesh::IsOccluder(gadgetmesh::kKunaiOwn));

    Bench bench;
    if (!bench.Setup(kWidth, kHeight, kBlue)) {
        Check("copy: a software device", false);
        return;
    }
    // A file whose kunai is a red square: drawn with ours by default, with the file's for `game`.
    gadgetmesh::Models m;
    m.version = 2;
    const float red[3] = {1.0f, 0.0f, 0.0f};
    std::vector<gadgetmesh::Vertex> square;
    Square(0.0f, 0.0f, 6.0f, 1.0f, red, &square);
    AddPart(&m, gadgetmesh::kKunai, gadgetmesh::kNoTexture, square);
    gadgetmesh::Painter painter;
    gadgetmesh::Error error;
    if (!painter.InitializeWith(bench.device, Bench::kFormat, &m, &error)) {
        Check("own kunai: painter", false);
        return;
    }
    gadgetmesh::Shown shown;
    gadgetmesh::Placed kunai;
    kunai.shape = gadgetmesh::kKunai;
    kunai.origin[0] = 40.0f;
    gadgetmesh::Project(kunai, kCamera, 1.0f, 1.0f, 1.0f, &shown.item[shown.count++]);
    int reds[2] = {};
    for (int game = 0; game < 2; ++game) {
        gadgetmesh::UseOwnKunai(game == 0);
        std::vector<uint8_t> image;
        bench.Run(kBlue, [&](ID3D12GraphicsCommandList* list, D3D12_CPU_DESCRIPTOR_HANDLE rtv) {
            painter.Draw(list, shown, rtv, kWidth, kHeight);
        }, &image);
        for (size_t i = 0; i < image.size(); i += 4) reds[game] += Red(&image[i]);
    }
    gadgetmesh::UseOwnKunai(true);
    painter.Stop();
    std::printf("  own kunai: %d red pixels with ours, %d with the file's\n", reds[0], reds[1]);
    Check("own kunai: ours by default", reds[0] == 0);
    Check("own kunai: the file's with kunai_model game", reds[1] > 300);

    // A shape beside the game's own (drawn into the scene darker and warmer): copied, it looks
    // like the game's; not copied, like our own. A ball, so every one of its pixels has its twin
    // in sight (an arrow's shaft is a pixel or two wide here; ChildToGame's steps are checked in
    // multi_hold_selftest).
    Scene scene;
    const float black[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    Bench lit;
    if (!lit.Setup(kWidth, kHeight, black) || !scene.Make(lit)) {
        Check("copy: a scene", false);
        return;
    }
    gadgetmesh::Painter arrows;
    if (!arrows.InitializeWith(lit.device, Bench::kFormat, nullptr, &error)) {
        Check("copy: painter", false);
        return;
    }
    // The smoke bomb, the game's 8 cm above it.
    LitCell cell = {gadgetmesh::kSmoke, 30.0f, 30.0f, 10.0f, 4.0f, 0.42f, 0.0f, 8.0f, 0.0f};
    LitCell bare = cell;
    bare.shape = -1;
    std::vector<uint8_t> plain, withGame, ours, copied;
    // The scene and its game arrow alone: the arrow cell with nothing of ours (none placed).
    LitView(lit, arrows, scene, bare, &plain);
    LitCell gameOnly = cell;
    LitView(lit, arrows, scene, gameOnly, &ours);
    cell.copyShare = 1.0f;
    LitView(lit, arrows, scene, cell, &copied);
    // The game's arrow alone: drawn by a cell whose own shape is not projected (none of ours).
    {
        gadgetmesh::Shown game;
        gadgetmesh::Placed twin;
        twin.shape = cell.shape;
        Turn(cell.turn, cell.lean, &twin);
        twin.origin[0] = cell.distance - twin.z[0] * cell.middle;
        twin.origin[1] = -twin.z[1] * cell.middle;
        twin.origin[2] = -twin.z[2] * cell.middle + cell.twin;
        for (int k = 0; k < 3; ++k) twin.tint[k] = kTwinTint[k];
        float toward[3] = {-0.35f, 0.55f, 0.76f};
        const float l = std::sqrt(toward[0] * toward[0] + toward[1] * toward[1] + toward[2] * toward[2]);
        for (float& x : toward) x /= l;
        game.count = gadgetmesh::Project(twin, kCamera, cell.tangent, cell.tangent, 1.0f, &game.item[0], toward) ? 1 : 0;
        gadgetmesh::Shown none;
        lit.Run(black, [&](ID3D12GraphicsCommandList* list, D3D12_CPU_DESCRIPTOR_HANDLE rtv) {
            scene.Paint(lit, list, &arrows, &game);
            arrows.Draw(list, none, rtv, lit.width, lit.height, scene.image);
            scene.Done(list);
        }, &withGame);
    }
    arrows.Stop();
    if (const char* dump = std::getenv("TSV_COPY_DUMP")) {
        std::string base(dump);
        WritePng((base + "_game.png").c_str(), kWidth, kHeight, withGame);
        WritePng((base + "_ours.png").c_str(), kWidth, kHeight, ours);
        WritePng((base + "_copied.png").c_str(), kWidth, kHeight, copied);
    }
    // Mean luminance (0..255 sRGB as stored) of the game arrow's pixels and of ours, each where its
    // image differs from the one without it.
    const auto luma = [](const uint8_t* p) { return 0.2126 * p[0] + 0.7152 * p[1] + 0.0722 * p[2]; };
    double gameSum = 0, oursSum = 0, copiedSum = 0;
    int gameN = 0, oursN = 0, copiedN = 0;
    for (size_t i = 0; i < plain.size(); i += 4) {
        const bool g = std::memcmp(&withGame[i], &plain[i], 3) != 0;
        if (g) {
            gameSum += luma(&withGame[i]);
            ++gameN;
        }
        if (std::memcmp(&ours[i], &withGame[i], 3) != 0) {
            oursSum += luma(&ours[i]);
            ++oursN;
        }
        if (std::memcmp(&copied[i], &withGame[i], 3) != 0) {
            copiedSum += luma(&copied[i]);
            ++copiedN;
        }
    }
    const double gameMean = gameN ? gameSum / gameN : 0, oursMean = oursN ? oursSum / oursN : 0,
                 copiedMean = copiedN ? copiedSum / copiedN : 0;
    std::printf("  copy: the game's %.1f (%d px), ours %.1f (%d px), ours copied %.1f (%d px)\n", gameMean,
                gameN, oursMean, oursN, copiedMean, copiedN);
    Check("copy: the arrows drawn", gameN > 500 && oursN > 500 && copiedN > 500);
    Check("copy: copied, ours is as bright as the game's",
          std::fabs(copiedMean - gameMean) < 0.5 * std::fabs(oursMean - gameMean) &&
              std::fabs(copiedMean - gameMean) < 0.12 * gameMean);
}

#endif

// Drawn lit over a scene: steel shines, a fist shades the handle, DXIL and DXBC alike.
void TestLitDraw() {
    Bench bench;
    Scene scene;
    const float black[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    if (!bench.Setup(kWidth, kHeight, black) || !scene.Make(bench)) {
        Check("lit: a software device", false);
        return;
    }
    std::vector<uint8_t> images[2];
    const shaders::Kind kinds[2] = {shaders::Kind::Dxil, shaders::Kind::Dxbc};
    LitCell cell = {gadgetmesh::kKunai, 30.0f, 60.0f, -25.0f, 5.5f, 0.42f, 0.0f};
    for (int k = 0; k < 2; ++k) {
        gadgetmesh::Painter painter;
        painter.OnlyShaders(kinds[k]);
        gadgetmesh::Error error;
        if (!painter.InitializeWith(bench.device, Bench::kFormat, nullptr, &error) ||
            !LitView(bench, painter, scene, cell, &images[k])) {
            Check("lit: drawn", false);
            return;
        }
        painter.Stop();
    }
    // The scene alone (no shape), to tell the kunai's pixels.
    std::vector<uint8_t> background;
    {
        gadgetmesh::Painter painter;
        gadgetmesh::Error error;
        LitCell none = cell;
        none.shape = -1;
        if (!painter.InitializeWith(bench.device, Bench::kFormat, nullptr, &error) ||
            !LitView(bench, painter, scene, none, &background)) {
            Check("lit: the scene alone", false);
            return;
        }
        painter.Stop();
    }
    int apart = 0, drawn = 0, bright = 0;
    for (size_t i = 0; i < images[0].size(); i += 4) {
        for (int c = 0; c < 3; ++c) {
            apart = std::max(apart, std::abs(int(images[0][i + c]) - int(images[1][i + c])));
        }
        const uint8_t* p = &images[0][i];
        const bool kunai = p[0] != background[i] || p[1] != background[i + 1] || p[2] != background[i + 2];
        drawn += kunai;
        bright += kunai && p[0] > 235 && p[1] > 235 && p[2] > 225;
    }
    std::printf("  lit: DXIL and DXBC differ by %d at most; %d pixels drawn, %d of them a highlight\n", apart, drawn,
                bright);
    Check("lit: DXIL and DXBC draw the same", apart <= 3);
    Check("lit: the kunai is drawn", drawn > 800);
    // Held: its handle is darker in the fist's shade than loose.
    std::vector<uint8_t> loose, held;
    gadgetmesh::Painter painter;
    gadgetmesh::Error error;
    if (!painter.InitializeWith(bench.device, Bench::kFormat, nullptr, &error)) {
        Check("lit: painter", false);
        return;
    }
    LitView(bench, painter, scene, cell, &loose);
    cell.fist = 4.0f;
    LitView(bench, painter, scene, cell, &held);
    painter.Stop();
    long sumLoose = 0, sumHeld = 0;
    for (size_t i = 0; i < loose.size(); i += 4) {
        if (std::abs(int(loose[i]) - int(held[i])) + std::abs(int(loose[i + 1]) - int(held[i + 1])) > 0) {
            sumLoose += loose[i] + loose[i + 1] + loose[i + 2];
            sumHeld += held[i] + held[i + 1] + held[i + 2];
        }
    }
    std::printf("  lit: where the fist shades it, %ld loose against %ld held\n", sumLoose, sumHeld);
    Check("lit: the fist shades what it holds", sumHeld < sumLoose);
}

// --- The dead samurai's baked light (render/MeshOcclusion.h; the owner, bout 407: "It looks unshaded") ---

// A cube of `half` cm each way sitting on the ground (z 0) at (cx, cy), its faces' normals out.
void Cube(float cx, float cy, float half, std::vector<gadgetmesh::Vertex>* out) {
    const float c[3] = {0.5f, 0.5f, 0.5f};
    for (int axis = 0; axis < 3; ++axis) {
        for (int sign = -1; sign <= 1; sign += 2) {
            float n[3] = {0.0f, 0.0f, 0.0f};
            n[axis] = static_cast<float>(sign);
            const int u = (axis + 1) % 3, v = (axis + 2) % 3;
            float corner[4][3];
            const float su[4] = {-1, 1, 1, -1}, sv[4] = {-1, -1, 1, 1};
            for (int k = 0; k < 4; ++k) {
                float p[3];
                p[axis] = sign * half;
                p[u] = su[k] * half;
                p[v] = sv[k] * half;
                corner[k][0] = cx + p[0];
                corner[k][1] = cy + p[1];
                corner[k][2] = half + p[2];
            }
            // Wound so that the normal is (b - a) x (c - a)'s way.
            const int order[6] = {0, 1, 2, 0, 2, 3};
            const float e1[3] = {corner[1][0] - corner[0][0], corner[1][1] - corner[0][1], corner[1][2] - corner[0][2]};
            const float e2[3] = {corner[2][0] - corner[0][0], corner[2][1] - corner[0][1], corner[2][2] - corner[0][2]};
            const float f[3] = {e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]};
            const bool flip = f[0] * n[0] + f[1] * n[1] + f[2] * n[2] < 0.0f;
            for (int k = 0; k < 6; ++k) {
                const int at = flip ? order[5 - k] : order[k];
                gadgetmesh::detail::Push(out, corner[at], n, c);
            }
        }
    }
}

// The bake on the CPU: a cube on flat ground.
void TestOcclusionBake() {
    namespace mo = meshocclusion;
    Check("bake: an unbaked vertex is open and has no bent normal",
          gadgetmesh::Vertex{}.o[3] == 1.0f && gadgetmesh::Vertex{}.o[0] == 0.0f && gadgetmesh::Vertex{}.o[2] == 0.0f);
    std::vector<gadgetmesh::Vertex> v;
    Cube(0.0f, 0.0f, 20.0f, &v);
    std::vector<gadgetmesh::Vertex> shade;
    mo::Stats st;
    const bool ok = mo::Bake(&v, [](float, float) { return 0.0f; }, &shade, &st);
    std::printf("  bake: %s (%s): %d unique vertices, grid %d x %d x %d, mean open %.2f, deep %.0f%%, shade %d "
                "vertices (darkest %.2f)\n",
                ok ? "baked" : "NOT baked", st.why, st.unique, st.cells[0], st.cells[1], st.cells[2], st.meanOpen,
                st.deepShare * 100.0f, st.shadeVertices, st.shadeMost);
    Check("bake: baked", ok && st.ok);
    Check("bake: each corner and face once (24 of 36)", st.unique == 24);
    float topOpen = 0.0f, sideLow = 1.0f, sideHigh = 0.0f, sideBentUp = 0.0f, bottom = 1.0f;
    bool unit = true;
    for (const gadgetmesh::Vertex& x : v) {
        const float l = std::sqrt(x.o[0] * x.o[0] + x.o[1] * x.o[1] + x.o[2] * x.o[2]);
        unit = unit && std::fabs(l - 1.0f) < 1e-3f;
        if (x.n[2] > 0.5f) topOpen = std::max(topOpen, x.o[3]);
        if (x.n[2] < -0.5f) bottom = std::min(bottom, x.o[3]);
        if (std::fabs(x.n[2]) < 0.5f && x.p[2] < 1.0f) {
            sideLow = std::min(sideLow, x.o[3]);
            sideBentUp = std::max(sideBentUp, x.o[2]);
        }
        if (std::fabs(x.n[2]) < 0.5f && x.p[2] > 39.0f) sideHigh = std::max(sideHigh, x.o[3]);
    }
    std::printf("  bake: top %.2f, a side at the ground %.2f (bent up %.2f) and at the top %.2f, the bottom %.2f\n",
                topOpen, sideLow, sideBentUp, sideHigh, bottom);
    Check("bake: bent normals unit", unit);
    Check("bake: the top sees the sky", topOpen > 0.9f);
    Check("bake: a side's foot sees less of it than its top", sideLow < sideHigh - 0.1f);
    Check("bake: a side's foot is open upward (bent normal up)", sideBentUp > 0.2f);
    Check("bake: the face on the ground sees none", bottom < 0.05f);
    // Its shade: darkest beside it, nothing at its rim, every vertex the ground's shade.
    float nearDark = 0.0f, rimDark = 0.0f;
    bool marked = !shade.empty();
    for (const gadgetmesh::Vertex& x : shade) {
        marked = marked && x.m == gadgetmesh::kGroundShade && x.p[2] > 0.0f && x.p[2] < 3.0f;
        const float d = std::max(std::fabs(x.p[0]), std::fabs(x.p[1]));
        if (d > 20.0f && d < 30.0f) nearDark = std::max(nearDark, 1.0f - x.o[3]);
        if (d > 20.0f + mo::kShadeRimCm - 1.0f) rimDark = std::max(rimDark, 1.0f - x.o[3]);
    }
    std::printf("  bake: its shade %.2f beside it, %.2f at the rim\n", nearDark, rimDark);
    Check("bake: the shade on the ground, just over it", marked && st.shadeVertices == static_cast<int>(shade.size()));
    Check("bake: the shade darkest beside it", nearDark > 0.2f);
    Check("bake: no shade at the rim", rimDark < 1e-3f);
    // No ground: no shade, and the bottom face open below.
    std::vector<gadgetmesh::Vertex> w;
    Cube(0.0f, 0.0f, 20.0f, &w);
    std::vector<gadgetmesh::Vertex> none;
    Check("bake: without a ground, no shade", mo::Bake(&w, mo::Ground(), &none, &st) && none.empty());
    float open = 0.0f;
    for (const gadgetmesh::Vertex& x : w) open = std::max(open, x.n[2] < -0.5f ? x.o[3] : 0.0f);
    Check("bake: without a ground, the bottom is open", open > 0.9f);
    std::vector<gadgetmesh::Vertex> empty;
    Check("bake: nothing to bake", !mo::Bake(&empty, mo::Ground(), nullptr, &st) && std::string(st.why) == "no triangles");
}

void TestSphereInView() {
    const float ahead[3] = {100.0f, 0.0f, 0.0f}, behind[3] = {-100.0f, 0.0f, 0.0f}, side[3] = {10.0f, 100.0f, 0.0f};
    Check("in view: ahead", gadgetmesh::SphereInView(ahead, 10.0f, kCamera, 1.0f, 1.0f));
    Check("in view: behind, not", !gadgetmesh::SphereInView(behind, 10.0f, kCamera, 1.0f, 1.0f));
    Check("in view: far to the side, not", !gadgetmesh::SphereInView(side, 10.0f, kCamera, 1.0f, 1.0f));
    Check("in view: a big ball reaching in from the side", gadgetmesh::SphereInView(side, 80.0f, kCamera, 1.0f, 1.0f));
    Check("in view: behind but reaching past the eye", gadgetmesh::SphereInView(behind, 150.0f, kCamera, 1.0f, 1.0f));
    const float nan[3] = {std::nanf(""), 0.0f, 0.0f};
    Check("in view: not a number, not", !gadgetmesh::SphereInView(nan, 10.0f, kCamera, 1.0f, 1.0f));
}

// The baked light on the device: a ball (the runtime shape) 60 cm ahead, lit by the sun from its left,
// then its right: its lit side follows the sun (the shader takes Vertex::o and the sun's way); its sky
// taken away it is darker; its shade darkens the image under it; baked, a face turned away is drawn.
bool BakedView(Bench& bench, gadgetmesh::Painter& painter, Scene& scene, const gadgetmesh::RuntimeModel& model,
               const float toward[3], float distance, std::vector<uint8_t>* image) {
    gadgetmesh::RuntimeModel copy = model;
    if (!gadgetmesh::SetRuntimeModel(gadgetmesh::kDeadBody, std::move(copy))) return false;
    gadgetmesh::Placed placed;
    placed.shape = gadgetmesh::kDeadBody;
    placed.origin[0] = distance;
    gadgetmesh::SunLight sun;
    float l = std::sqrt(toward[0] * toward[0] + toward[1] * toward[1] + toward[2] * toward[2]);
    for (int k = 0; k < 3; ++k) sun.toward[k] = toward[k] / l;
    sun.share = 0.6f;
    gadgetmesh::Shown shown;
    shown.count = gadgetmesh::Project(placed, kCamera, 0.42f, 0.42f, 1.0f, &shown.item[0], sun.toward, nullptr, &sun) ? 1 : 0;
    const float black[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    return bench.Run(black, [&](ID3D12GraphicsCommandList* list, D3D12_CPU_DESCRIPTOR_HANDLE rtv) {
        scene.Paint(bench, list);
        painter.Draw(list, shown, rtv, bench.width, bench.height, scene.image);
        scene.Done(list);
    }, image);
}

gadgetmesh::RuntimeModel Ball(float open, const float bent[3]) {
    gadgetmesh::RuntimeModel m;
    const float grey[3] = {0.6f, 0.6f, 0.6f};
    gadgetmesh::detail::Sphere(10.0f, 0.0f, 32, 16, grey, &m.vertices);
    for (gadgetmesh::Vertex& v : m.vertices) {
        for (int k = 0; k < 3; ++k) v.o[k] = bent ? bent[k] : v.n[k];
        v.o[3] = open;
    }
    gadgetmesh::Part part;
    part.count = static_cast<uint32_t>(m.vertices.size());
    m.parts.push_back(part);
    return m;
}

// The image's luma summed over the left and right halves where it differs from `background`.
void Halves(const std::vector<uint8_t>& image, const std::vector<uint8_t>& background, long* left, long* right,
            int* drawn) {
    *left = *right = 0;
    *drawn = 0;
    for (UINT y = 0; y < kHeight; ++y) {
        for (UINT x = 0; x < kWidth; ++x) {
            const size_t i = (static_cast<size_t>(y) * kWidth + x) * 4;
            if (image[i] == background[i] && image[i + 1] == background[i + 1] && image[i + 2] == background[i + 2]) {
                continue;
            }
            ++*drawn;
            (x < kWidth / 2 ? *left : *right) += image[i] + image[i + 1] + image[i + 2];
        }
    }
}

void TestBakedLight() {
    Bench bench;
    Scene scene;
    const float black[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    if (!bench.Setup(kWidth, kHeight, black) || !scene.Make(bench)) {
        Check("baked: a software device", false);
        return;
    }
    const shaders::Kind kinds[2] = {shaders::Kind::Dxil, shaders::Kind::Dxbc};
    for (const shaders::Kind kind : kinds) {
        gadgetmesh::Painter painter;
        painter.OnlyShaders(kind);
        gadgetmesh::Error error;
        char name[160];
        if (!painter.InitializeWith(bench.device, Bench::kFormat, nullptr, &error)) {
            std::snprintf(name, sizeof(name), "baked (%s): painter", shaders::KindName(kind));
            Check(name, false);
            continue;
        }
        // The scene alone: an empty model.
        std::vector<uint8_t> background, fromLeft, fromRight, shut, flatOpen;
        gadgetmesh::RuntimeModel nothing;
        const float sunLeft[3] = {-0.3f, 0.9f, 0.4f}, sunRight[3] = {-0.3f, -0.9f, 0.4f};
        const float away[3] = {0.0f, -0.6f, -0.8f};  // the open way down and to the right: the sun from the left unseen
        bool ok = true;
        {
            gadgetmesh::Shown none;
            ok = bench.Run(black, [&](ID3D12GraphicsCommandList* list, D3D12_CPU_DESCRIPTOR_HANDLE rtv) {
                scene.Paint(bench, list);
                painter.Draw(list, none, rtv, bench.width, bench.height, scene.image);
                scene.Done(list);
            }, &background);
        }
        ok = ok && BakedView(bench, painter, scene, Ball(1.0f, nullptr), sunLeft, 60.0f, &fromLeft);
        ok = ok && BakedView(bench, painter, scene, Ball(1.0f, nullptr), sunRight, 60.0f, &fromRight);
        ok = ok && BakedView(bench, painter, scene, Ball(0.15f, away), sunLeft, 60.0f, &shut);
        std::snprintf(name, sizeof(name), "baked (%s): drawn", shaders::KindName(kind));
        Check(name, ok);
        if (!ok) {
            painter.Stop();
            continue;
        }
        long lL = 0, lR = 0, rL = 0, rR = 0, sL = 0, sR = 0;
        int dl = 0, dr = 0, ds = 0;
        Halves(fromLeft, background, &lL, &lR, &dl);
        Halves(fromRight, background, &rL, &rR, &dr);
        Halves(shut, background, &sL, &sR, &ds);
        std::printf("  baked (%s): sun from the left: left %ld right %ld; from the right: left %ld right %ld; its sky "
                    "shut: %ld (%d, %d, %d pixels)\n",
                    shaders::KindName(kind), lL, lR, rL, rR, sL + sR, dl, dr, ds);
        std::snprintf(name, sizeof(name), "baked (%s): the ball drawn", shaders::KindName(kind));
        Check(name, dl > 1500 && dr > 1500);
        std::snprintf(name, sizeof(name), "baked (%s): the sun from the left lights its left", shaders::KindName(kind));
        Check(name, lL > lR + lR / 4);
        std::snprintf(name, sizeof(name), "baked (%s): the sun from the right lights its right", shaders::KindName(kind));
        Check(name, rR > rL + rL / 4);
        std::snprintf(name, sizeof(name), "baked (%s): its sky shut and the sun outside its open cone: darker",
                      shaders::KindName(kind));
        Check(name, (sL + sR) * 10 < (lL + lR) * 6);
        // Its shade on the ground: a sheet 15 cm under the eye, seen from above, black by its alpha.
        gadgetmesh::RuntimeModel sheet;
        const float down[3] = {0.0f, 0.0f, 1.0f}, c[3] = {0.5f, 0.5f, 0.5f};
        const float q[4][3] = {{40.0f, -15.0f, -15.0f}, {80.0f, -15.0f, -15.0f}, {80.0f, 15.0f, -15.0f}, {40.0f, 15.0f, -15.0f}};
        for (int k : {0, 1, 2, 0, 2, 3}) gadgetmesh::detail::Push(&sheet.vertices, q[k], down, c);
        for (gadgetmesh::Vertex& v : sheet.vertices) {
            v.m = gadgetmesh::kGroundShade;
            v.o[0] = 0.0f;
            v.o[1] = -0.6f;  // open away from the sun (from the left)
            v.o[2] = 0.8f;
            v.o[3] = 0.3f;
        }
        gadgetmesh::Part part;
        part.count = 6;
        sheet.parts.push_back(part);
        gadgetmesh::RuntimeModel open = sheet;
        for (gadgetmesh::Vertex& v : open.vertices) {
            v.o[0] = v.o[1] = 0.0f;
            v.o[2] = 1.0f;
            v.o[3] = 1.0f;
        }
        std::vector<uint8_t> shaded, unshaded;
        const float sunHigh[3] = {-0.2f, 0.5f, 0.85f};
        ok = BakedView(bench, painter, scene, sheet, sunHigh, 0.0f, &shaded) &&
             BakedView(bench, painter, scene, open, sunHigh, 0.0f, &unshaded);
        long shL = 0, shR = 0, unL = 0, unR = 0, bgL = 0, bgR = 0;
        int shN = 0, unN = 0, bgN = 0;
        Halves(shaded, background, &shL, &shR, &shN);
        Halves(unshaded, background, &unL, &unR, &unN);
        Halves(background, shaded, &bgL, &bgR, &bgN);  // the background where the shade drew
        std::printf("  baked (%s): the shade darkened %d pixels (%ld to %ld); open, %d changed\n",
                    shaders::KindName(kind), shN, bgL + bgR, shL + shR, unN);
        std::snprintf(name, sizeof(name), "baked (%s): its shade darkens the ground", shaders::KindName(kind));
        Check(name, ok && shN > 500 && (shL + shR) * 10 < (bgL + bgR) * 8);
        std::snprintf(name, sizeof(name), "baked (%s): open to the sky and the sun, no shade", shaders::KindName(kind));
        Check(name, ok && unN == 0);
        // Two-sided: a square turned away from the eye is drawn baked, not unbaked (its facing cuts it).
        gadgetmesh::RuntimeModel back;
        const float awayN[3] = {1.0f, 0.0f, 0.0f};
        const float b[4][3] = {{0.0f, -8.0f, -8.0f}, {0.0f, 8.0f, -8.0f}, {0.0f, 8.0f, 8.0f}, {0.0f, -8.0f, 8.0f}};
        for (int k : {0, 1, 2, 0, 2, 3}) gadgetmesh::detail::Push(&back.vertices, b[k], awayN, c);
        back.parts.push_back(part);
        gadgetmesh::RuntimeModel unbaked = back;
        for (gadgetmesh::Vertex& v : back.vertices) {
            v.o[0] = 1.0f;
            v.o[3] = 1.0f;
        }
        std::vector<uint8_t> twoSided, oneSided;
        ok = BakedView(bench, painter, scene, back, sunLeft, 60.0f, &twoSided) &&
             BakedView(bench, painter, scene, unbaked, sunLeft, 60.0f, &oneSided);
        long t0 = 0, t1 = 0;
        int tN = 0, oN = 0;
        Halves(twoSided, background, &t0, &t1, &tN);
        Halves(oneSided, background, &t0, &t1, &oN);
        std::printf("  baked (%s): a face turned away: %d pixels baked, %d unbaked\n", shaders::KindName(kind), tN, oN);
        std::snprintf(name, sizeof(name), "baked (%s): two-sided baked, one-sided not", shaders::KindName(kind));
        Check(name, ok && tN > 1000 && oN == 0);
        gadgetmesh::SetRuntimeModel(gadgetmesh::kDeadBody, gadgetmesh::RuntimeModel{});
        painter.Stop();
    }
}

// --render-body: a baked body as hero_body_selftest --install ... --dump <prefix> wrote it (<prefix>_baked.vtx:
// the painter's vertices, its shade first; game-derived: keep it out of the repository), seen from 2 m
// off and 1.3 m up, untextured: the sun from the left, from the right, and the same unbaked (as before).
int RenderBody(const char* vtx, const char* png) {
    std::ifstream file(vtx, std::ios::binary);
    const std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    const size_t n = bytes.size() / sizeof(gadgetmesh::Vertex);
    if (n == 0 || n % 3 != 0) {
        std::printf("%s: not a vertex dump\n", vtx);
        return 1;
    }
    gadgetmesh::RuntimeModel baked;
    baked.vertices.resize(n);
    std::memcpy(baked.vertices.data(), bytes.data(), n * sizeof(gadgetmesh::Vertex));
    for (gadgetmesh::Vertex& v : baked.vertices) v.c[0] = v.c[1] = v.c[2] = 0.62f;
    gadgetmesh::Part part;
    part.count = static_cast<uint32_t>(n);
    baked.parts.push_back(part);
    gadgetmesh::RuntimeModel plain = baked;
    plain.vertices.clear();
    for (const gadgetmesh::Vertex& v : baked.vertices) {
        if (v.m == gadgetmesh::kGroundShade) continue;
        gadgetmesh::Vertex u = v;
        u.o[0] = u.o[1] = u.o[2] = 0.0f;
        u.o[3] = 1.0f;
        plain.vertices.push_back(u);
    }
    plain.parts[0].count = static_cast<uint32_t>(plain.vertices.size());
    constexpr UINT kCell = 512, kColumns = 3;
    const float black[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    Bench bench;
    Scene scene;
    if (!bench.Setup(kCell, kCell, black) || !scene.Make(bench)) return 1;
    gadgetmesh::Painter painter;
    gadgetmesh::Error error;
    if (!painter.InitializeWith(bench.device, Bench::kFormat, nullptr, &error)) return 1;
    // The camera: 2 m off along -y, 1.3 m up, looking at (0, 0, 20).
    const float eye[3] = {0.0f, -200.0f, 130.0f};
    float f[3] = {0.0f - eye[0], 0.0f - eye[1], 20.0f - eye[2]};
    float l = std::sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
    for (float& c : f) c /= l;
    float left[3] = {-f[1], f[0], 0.0f};  // up x forward
    l = std::sqrt(left[0] * left[0] + left[1] * left[1]);
    for (float& c : left) c /= l;
    const float up[3] = {f[1] * left[2] - f[2] * left[1], f[2] * left[0] - f[0] * left[2], f[0] * left[1] - f[1] * left[0]};
    const float camera[16] = {f[0], f[1], f[2], 0, left[0], left[1], left[2], 0, up[0], up[1], up[2], 0, eye[0], eye[1], eye[2], 1};
    const float suns[3][3] = {{-0.6f, -0.3f, 0.75f}, {0.6f, -0.3f, 0.75f}, {-0.6f, -0.3f, 0.75f}};
    std::vector<uint8_t> sheet(static_cast<size_t>(kCell) * kColumns * kCell * 4);
    for (UINT i = 0; i < kColumns; ++i) {
        gadgetmesh::RuntimeModel m = i < 2 ? baked : plain;
        gadgetmesh::SetRuntimeModel(gadgetmesh::kDeadBody, std::move(m));
        gadgetmesh::Placed placed;
        placed.shape = gadgetmesh::kDeadBody;
        gadgetmesh::SunLight sun;
        const float sl = std::sqrt(suns[i][0] * suns[i][0] + suns[i][1] * suns[i][1] + suns[i][2] * suns[i][2]);
        for (int k = 0; k < 3; ++k) sun.toward[k] = suns[i][k] / sl;
        sun.share = 0.6f;
        sun.colour[0] = 1.16f;
        sun.colour[1] = 0.97f;
        sun.colour[2] = 0.82f;
        gadgetmesh::Shown shown;
        shown.count = gadgetmesh::Project(placed, camera, 0.36f, 0.36f, 0.9f, &shown.item[0], sun.toward, nullptr, &sun) ? 1 : 0;
        std::vector<uint8_t> image;
        if (!bench.Run(black, [&](ID3D12GraphicsCommandList* list, D3D12_CPU_DESCRIPTOR_HANDLE rtv) {
                scene.Paint(bench, list);
                painter.Draw(list, shown, rtv, bench.width, bench.height, scene.image);
                scene.Done(list);
            }, &image)) {
            return 1;
        }
        for (UINT y = 0; y < kCell; ++y) {
            std::memcpy(&sheet[(static_cast<size_t>(y) * kCell * kColumns + i * kCell) * 4],
                        &image[static_cast<size_t>(y) * kCell * 4], static_cast<size_t>(kCell) * 4);
        }
    }
    gadgetmesh::SetRuntimeModel(gadgetmesh::kDeadBody, gadgetmesh::RuntimeModel{});
    painter.Stop();
    if (!WritePng(png, kCell * kColumns, kCell, sheet)) return 1;
    std::printf("wrote %s (%zu vertices)\n", png, n);
    return 0;
}
#endif

}  // namespace

int main(int argc, char** argv) {
    EnableDebugLayer();  // before any device: they are made with it or without it
    if (argc == 4 && std::strcmp(argv[1], "--render") == 0) {
        return RenderFile(argv[2], argv[3]);
    }
    if (argc == 4 && std::strcmp(argv[1], "--render-lit") == 0) {
        return RenderLit(argv[2], argv[3]);
    }
#ifdef TSV_GADGET_SHADE
    if (argc == 4 && std::strcmp(argv[1], "--render-body") == 0) {
        return RenderBody(argv[2], argv[3]);
    }
#endif
    TestShapes();
    TestModels();
    TestModelsV2();
    TestProject();
    TestDraw();
    TestDepth();
    TestTexturedDraw();
#ifdef TSV_GADGET_SHADE
    TestShade();
    TestPolishShapes();
    TestLitDraw();
    TestOcclusionBake();
    TestSphereInView();
    TestBakedLight();
#ifdef TSV_GADGET_COPY
    TestCopy();
#endif
#endif
    std::printf("gadget_mesh_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
