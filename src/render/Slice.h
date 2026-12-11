#pragma once

// Mesh slicing (docs/MESH-SLICING.md), the pure part: no D3D12, no Windows, so
// tests/slice_selftest.cpp checks it offline. Stage 0 is the read-only probe
// (platform/SliceProbe.cpp): it needs
//   - slice.txt's mode;
//   - a shader container's kind (DXIL or DXBC), its program version and its output signature
//     (OSGN / OSG5 / OSG1), read from the bytecode by hand, no compiler;
//   - a serialized root signature's size in DWORDs and its flags (the RTS0 part), to know
//     whether one more root CBV fits under the 64-DWORD limit;
//   - a test for 4x4 matrices in raw memory (affine, orthographic, perspective), to look for
//     the shadow cameras' matrices;
//   - which pass a depth target is (the main pass or a shadow cascade), by its size and format.

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

namespace tsv::slice {

// The device and pipeline-library slots the probe hooks (tests/slice_vtable.cpp checks them
// against the SDK's C vtables).
namespace slot {
constexpr size_t kCreateGraphicsPipelineState = 10;  // ID3D12Device
constexpr size_t kCreateRootSignature = 16;          // ID3D12Device
constexpr size_t kCreatePipelineLibrary = 44;        // ID3D12Device1
constexpr size_t kCreatePipelineState = 47;          // ID3D12Device2
constexpr size_t kLoadGraphicsPipeline = 9;          // ID3D12PipelineLibrary
constexpr size_t kLoadPipeline = 13;                 // ID3D12PipelineLibrary1
}  // namespace slot

// ------------------------------------------------------------------ slice.txt

enum class Mode : uint8_t { Off, Probe, On };

// The file's mode word only (render/SliceCut.h ParseConfig reads every word): no word, or
// `probe`, is stage 0's probe; `on` and `fixed` are stage 1 (the probe as well); `off` turns it
// off. The last mode word wins. `*later` is kept for old callers and is always false now;
// `*unknown` is set by ParseConfig's words only (ParseMode skips the others).
inline Mode ParseMode(const std::string& text, bool* later = nullptr, bool* unknown = nullptr) {
    if (later) *later = false;
    if (unknown) *unknown = false;
    Mode mode = Mode::Probe;
    size_t i = 0;
    while (i < text.size()) {
        while (i < text.size() && (text[i] == ' ' || text[i] == '\t' || text[i] == '\r' ||
                                   text[i] == '\n')) {
            ++i;
        }
        if (i < text.size() && text[i] == '#') {  // a comment to the end of the line
            while (i < text.size() && text[i] != '\n') ++i;
            continue;
        }
        size_t j = i;
        while (j < text.size() && text[j] != ' ' && text[j] != '\t' && text[j] != '\r' &&
               text[j] != '\n') {
            ++j;
        }
        const std::string word = text.substr(i, j - i);
        i = j;
        if (word == "off") {
            mode = Mode::Off;
        } else if (word == "probe") {
            mode = Mode::Probe;
        } else if (word == "on" || word == "fixed") {
            mode = Mode::On;
        }
    }
    return mode;
}

// ------------------------------------------------------------------ shader containers

enum class Container : uint8_t { None, Dxbc, Dxil };

inline const char* ContainerName(Container c) {
    return c == Container::Dxil ? "DXIL" : c == Container::Dxbc ? "DXBC" : "unknown";
}

struct SigElement {
    char name[24] = {};
    uint32_t index = 0;
    uint32_t systemValue = 0;  // D3D_NAME (DXIL's semantic kinds share the numbers)
    uint32_t componentType = 0;
    uint32_t reg = 0;
    uint8_t mask = 0;
    uint32_t stream = 0;
};

constexpr int kMostElements = 32;

struct ShaderInfo {
    Container kind = Container::None;
    uint32_t programType = 0xFFFF;  // 0 PS, 1 VS, 2 GS, 3 HS, 4 DS, 5 CS
    uint32_t major = 0, minor = 0;
    bool rootSignature = false;  // an RTS0 part (a root signature inside the shader)
    char outputPart[5] = {};     // "OSGN", "OSG5" or "OSG1", empty when none
    int outputs = 0;
    bool truncated = false;      // more than kMostElements outputs
    SigElement out[kMostElements];
    uint32_t hash = 0;           // of the output signature (names, indices, system values, masks)
};

inline uint32_t Read32(const uint8_t* p) {
    uint32_t v = 0;
    std::memcpy(&v, p, 4);
    return v;
}

inline uint32_t Fnv(uint32_t h, const void* data, size_t size) {
    const auto* b = static_cast<const uint8_t*>(data);
    for (size_t i = 0; i < size; ++i) {
        h ^= b[i];
        h *= 16777619u;
    }
    return h;
}

// A DXBC-style container: "DXBC", a 16-byte digest, version, total size, part count, then the
// part offsets; each part is a fourCC, its size and its data. Calls `part` for each part that
// lies inside `size`. False when the header is not a container.
template <typename Fn>
inline bool ForEachPart(const uint8_t* data, size_t size, Fn&& part) {
    if (!data || size < 32 || std::memcmp(data, "DXBC", 4) != 0) return false;
    const uint32_t total = Read32(data + 24);
    const uint32_t count = Read32(data + 28);
    if (total > size || count > 64 || 32ull + 4ull * count > size) return false;
    for (uint32_t i = 0; i < count; ++i) {
        const uint32_t at = Read32(data + 32 + 4 * i);
        if (static_cast<uint64_t>(at) + 8 > total) continue;
        const uint32_t partSize = Read32(data + at + 4);
        if (static_cast<uint64_t>(at) + 8 + partSize > total) continue;
        part(data + at, data + at + 8, partSize);
    }
    return true;
}

// A signature part (OSGN 24-byte elements, OSG5 28 with the stream first, OSG1 32 with the
// stream first and the min precision last). Names are offsets from the part's data.
inline void ParseSignature(const char fourcc[4], const uint8_t* p, uint32_t size, ShaderInfo* out) {
    if (size < 8) return;
    const bool five = std::memcmp(fourcc, "OSG5", 4) == 0;
    const bool one = std::memcmp(fourcc, "OSG1", 4) == 0 || std::memcmp(fourcc, "ISG1", 4) == 0;
    const uint32_t stride = one ? 32 : five ? 28 : 24;
    const uint32_t count = Read32(p);
    const uint32_t first = Read32(p + 4);
    std::memcpy(out->outputPart, fourcc, 4);
    out->outputPart[4] = 0;
    uint32_t h = 2166136261u;
    for (uint32_t i = 0; i < count; ++i) {
        const uint64_t at = static_cast<uint64_t>(first) + static_cast<uint64_t>(i) * stride;
        if (at + stride > size) break;
        const uint8_t* e = p + at;
        const uint8_t* f = (five || one) ? e + 4 : e;
        SigElement s;
        s.stream = (five || one) ? Read32(e) : 0;
        const uint32_t nameAt = Read32(f);
        s.index = Read32(f + 4);
        s.systemValue = Read32(f + 8);
        s.componentType = Read32(f + 12);
        s.reg = Read32(f + 16);
        s.mask = f[20];
        size_t n = 0;
        while (nameAt + n < size && n + 1 < sizeof(s.name) && p[nameAt + n]) {
            const char c = static_cast<char>(p[nameAt + n]);
            s.name[n++] = (c >= 32 && c < 127) ? c : '?';
        }
        s.name[n] = 0;
        h = Fnv(h, s.name, n);
        h = Fnv(h, &s.index, 4);
        h = Fnv(h, &s.systemValue, 4);
        h = Fnv(h, &s.componentType, 4);
        h = Fnv(h, &s.reg, 4);
        h = Fnv(h, &s.mask, 1);
        if (out->outputs < kMostElements) {
            out->out[out->outputs++] = s;
        } else {
            out->truncated = true;
        }
    }
    out->hash = h;
}

// The shader's kind, version and output signature. False when it is not a container.
inline bool ParseShader(const uint8_t* data, size_t size, ShaderInfo* out) {
    *out = ShaderInfo{};
    return ForEachPart(data, size, [&](const uint8_t* head, const uint8_t* p, uint32_t partSize) {
        const char* cc = reinterpret_cast<const char*>(head);
        if (std::memcmp(cc, "DXIL", 4) == 0 && partSize >= 4) {
            out->kind = Container::Dxil;
            const uint32_t v = Read32(p);  // minor 4 | major 4 | ... | kind 16 (high)
            out->minor = v & 0xF;
            out->major = (v >> 4) & 0xF;
            out->programType = v >> 16;
        } else if ((std::memcmp(cc, "SHEX", 4) == 0 || std::memcmp(cc, "SHDR", 4) == 0) &&
                   partSize >= 4 && out->kind != Container::Dxil) {
            out->kind = Container::Dxbc;
            const uint32_t v = Read32(p);
            out->minor = v & 0xF;
            out->major = (v >> 4) & 0xF;
            out->programType = v >> 16;
        } else if (std::memcmp(cc, "RTS0", 4) == 0) {
            out->rootSignature = true;
        } else if (std::memcmp(cc, "OSGN", 4) == 0 || std::memcmp(cc, "OSG5", 4) == 0 ||
                   std::memcmp(cc, "OSG1", 4) == 0) {
            if (!out->outputPart[0]) ParseSignature(cc, p, partSize, out);
        }
    });
}

inline const char* ProgramName(uint32_t type) {
    switch (type) {
    case 0: return "ps";
    case 1: return "vs";
    case 2: return "gs";
    case 3: return "hs";
    case 4: return "ds";
    case 5: return "cs";
    case 13: return "ms";
    case 14: return "as";
    default: return "?s";
    }
}

inline const char* SystemValueName(uint32_t sv) {
    switch (sv) {
    case 0: return nullptr;
    case 1: return "SV_Position";
    case 2: return "SV_ClipDistance";
    case 3: return "SV_CullDistance";
    case 4: return "SV_RenderTargetArrayIndex";
    case 5: return "SV_ViewportArrayIndex";
    case 6: return "SV_VertexID";
    case 7: return "SV_PrimitiveID";
    case 8: return "SV_InstanceID";
    case 9: return "SV_IsFrontFace";
    case 10: return "SV_SampleIndex";
    default: return "SV_?";
    }
}

inline void MaskText(uint8_t mask, char out[5]) {
    int n = 0;
    for (int i = 0; i < 4; ++i) {
        if (mask & (1u << i)) out[n++] = "xyzw"[i];
    }
    out[n] = 0;
}

// "vs_6_0 DXIL, OSG1 5 outputs: SV_Position0 xyzw r0, NORMAL0 xyz r1, TEXCOORD0 xy r2, ...".
inline std::string DescribeShader(const ShaderInfo& s) {
    char head[96];
    std::snprintf(head, sizeof(head), "%s_%u_%u %s%s, ", ProgramName(s.programType), s.major,
                  s.minor, ContainerName(s.kind), s.rootSignature ? " (RTS0 inside)" : "");
    std::string text = head;
    if (!s.outputPart[0]) return text + "no output signature";
    char part[48];
    std::snprintf(part, sizeof(part), "%s %d outputs%s:", s.outputPart, s.outputs,
                  s.truncated ? " (more not listed)" : "");
    text += part;
    for (int i = 0; i < s.outputs; ++i) {
        const SigElement& e = s.out[i];
        char mask[5];
        MaskText(e.mask, mask);
        const char* sv = SystemValueName(e.systemValue);
        char one[96];
        std::snprintf(one, sizeof(one), "%s %s%u%s%s %s r%u", i ? "," : "", e.name, e.index,
                      sv && std::strcmp(sv, e.name) != 0 ? "=" : "",
                      sv && std::strcmp(sv, e.name) != 0 ? sv : "", mask, e.reg);
        text += one;
    }
    return text;
}

// The outputs a GS must read: the position is the one the slice clips by (SV_Position).
inline int PositionOutput(const ShaderInfo& s) {
    for (int i = 0; i < s.outputs; ++i) {
        if (s.out[i].systemValue == 1) return i;
    }
    return -1;
}

// ------------------------------------------------------------------ root signatures

struct RootSigInfo {
    bool parsed = false;
    uint32_t version = 0;  // 1: 1.0, 2: 1.1, 3: 1.2
    uint32_t flags = 0;
    uint32_t params = 0;
    uint32_t dwords = 0;   // tables 1, descriptors 2, constants their count
    uint32_t tables = 0, constants = 0, descriptors = 0, samplers = 0;
};

constexpr uint32_t kRootDwordLimit = 64;
constexpr uint32_t kRootCbvDwords = 2;

// The RTS0 data: version, parameter count and offset, static sampler count and offset, flags;
// each parameter is type, visibility, payload offset (offsets from the RTS0 data's start).
inline bool ParseRts0(const uint8_t* p, size_t size, RootSigInfo* out) {
    if (size < 24) return false;
    RootSigInfo r;
    r.version = Read32(p);
    r.params = Read32(p + 4);
    const uint32_t paramsAt = Read32(p + 8);
    r.samplers = Read32(p + 12);
    r.flags = Read32(p + 20);
    if (r.version < 1 || r.version > 3 || r.params > 64 ||
        static_cast<uint64_t>(paramsAt) + 12ull * r.params > size) {
        return false;
    }
    for (uint32_t i = 0; i < r.params; ++i) {
        const uint8_t* q = p + paramsAt + 12 * i;
        const uint32_t type = Read32(q);
        const uint32_t payload = Read32(q + 8);
        switch (type) {
        case 0:  // a descriptor table
            r.dwords += 1;
            ++r.tables;
            break;
        case 1:  // root constants: register, space, count
            if (static_cast<uint64_t>(payload) + 12 > size) return false;
            r.dwords += Read32(p + payload + 8);
            ++r.constants;
            break;
        case 2:
        case 3:
        case 4:  // a root CBV, SRV or UAV
            r.dwords += 2;
            ++r.descriptors;
            break;
        default:
            return false;
        }
    }
    r.parsed = true;
    *out = r;
    return true;
}

// A serialized root signature (a container with RTS0, as D3D12SerializeRootSignature makes),
// or bare RTS0 data.
inline bool ParseRootSignature(const uint8_t* blob, size_t size, RootSigInfo* out) {
    *out = RootSigInfo{};
    bool found = false;
    const bool container = ForEachPart(blob, size, [&](const uint8_t* head, const uint8_t* p,
                                                       uint32_t partSize) {
        if (!found && std::memcmp(head, "RTS0", 4) == 0) found = ParseRts0(p, partSize, out);
    });
    if (container) return found;
    return ParseRts0(blob, size, out);
}

// A root signature blob that is a whole shader (a root signature taken from a shader's RTS0):
// the container has program code too. Stage 1 leaves those as they are.
inline bool ShaderInside(const uint8_t* blob, size_t size) {
    bool code = false;
    ForEachPart(blob, size, [&](const uint8_t* head, const uint8_t*, uint32_t) {
        code = code || std::memcmp(head, "DXIL", 4) == 0 || std::memcmp(head, "SHEX", 4) == 0 ||
               std::memcmp(head, "SHDR", 4) == 0;
    });
    return code;
}

inline bool RoomForRootCbv(const RootSigInfo& r) {
    return r.parsed && r.dwords + kRootCbvDwords <= kRootDwordLimit && r.params < 64;
}

// D3D12_ROOT_SIGNATURE_FLAGS the slice cares about.
constexpr uint32_t kFlagInputLayout = 0x1;
constexpr uint32_t kFlagDenyVs = 0x2;
constexpr uint32_t kFlagDenyGs = 0x10;
constexpr uint32_t kFlagDenyPs = 0x20;
constexpr uint32_t kFlagLocal = 0x80;            // LOCAL_ROOT_SIGNATURE (ray tracing)
constexpr uint32_t kFlagHeapIndexed = 0x400;     // CBV_SRV_UAV_HEAP_DIRECTLY_INDEXED (SM 6.6)
constexpr uint32_t kFlagSamplerIndexed = 0x800;  // SAMPLER_HEAP_DIRECTLY_INDEXED

inline std::string RootFlagText(uint32_t flags) {
    static const struct {
        uint32_t bit;
        const char* name;
    } kBits[] = {{0x1, "IA"},        {0x2, "noVS"},        {0x4, "noHS"},    {0x8, "noDS"},
                 {0x10, "noGS"},     {0x20, "noPS"},       {0x40, "SO"},     {0x80, "LOCAL"},
                 {0x100, "noAS"},    {0x200, "noMS"},      {0x400, "HEAPIDX"},
                 {0x800, "SAMPIDX"}};
    if (!flags) return "none";
    std::string out;
    for (const auto& b : kBits) {
        if (flags & b.bit) {
            if (!out.empty()) out += '|';
            out += b.name;
        }
    }
    const uint32_t known = 0xFFF;
    if (flags & ~known) {
        char rest[16];
        std::snprintf(rest, sizeof(rest), "%s0x%X", out.empty() ? "" : "|", flags & ~known);
        out += rest;
    }
    return out;
}

inline std::string DescribeRootSig(const RootSigInfo& r) {
    if (!r.parsed) return "not parsed";
    char text[200];
    const std::string flags = RootFlagText(r.flags);
    std::snprintf(text, sizeof(text),
                  "v1.%u, %u params (%u tables, %u constants, %u descriptors), %u of 64 DWORDs, "
                  "%u static samplers, flags %s; one more root CBV %s",
                  r.version - 1, r.params, r.tables, r.constants, r.descriptors, r.dwords,
                  r.samplers, flags.c_str(), RoomForRootCbv(r) ? "fits" : "does NOT fit");
    return text;
}

// ------------------------------------------------------------------ matrices

enum class MatrixKind : uint8_t { None, Affine, Ortho, Perspective };

inline const char* MatrixName(MatrixKind k) {
    switch (k) {
    case MatrixKind::Affine: return "affine (rotation + move: a view or world matrix)";
    case MatrixKind::Ortho: return "orthographic (projection or view-projection)";
    case MatrixKind::Perspective: return "perspective (projection or view-projection)";
    default: return "none";
    }
}

struct MatrixHit {
    MatrixKind kind = MatrixKind::None;
    bool columns = false;  // the w part is the last column (row vectors), else the last row
};

inline float Dot3(const float* a, const float* b) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

// A 4x4 of floats as either convention: `w` the homogeneous part (4 values), `axes` the three
// other rows (or columns) of the 3x3 part.
inline float Cosine(const float* a, const float* b, float la, float lb) {
    return std::fabs(Dot3(a, b)) / (la * lb);
}

inline MatrixKind ClassifyParts(const float axes[3][3], const float w[4]) {
    const float lengths[3] = {std::sqrt(Dot3(axes[0], axes[0])), std::sqrt(Dot3(axes[1], axes[1])),
                              std::sqrt(Dot3(axes[2], axes[2]))};
    for (const float l : lengths) {
        if (l > 1e6f) return MatrixKind::None;
    }
    if (!(lengths[0] > 1e-6f) || !(lengths[1] > 1e-6f)) return MatrixKind::None;
    const float wl = std::sqrt(w[0] * w[0] + w[1] * w[1] + w[2] * w[2]);
    if (wl < 1e-5f && std::fabs(w[3] - 1.0f) < 1e-4f) {
        // w is (0, 0, 0, 1): affine, or orthographic when the axes are scaled. All three axes
        // must be there and at right angles.
        if (!(lengths[2] > 1e-6f)) return MatrixKind::None;
        float cosines = 0.0f;
        for (int i = 0; i < 3; ++i) {
            for (int j = i + 1; j < 3; ++j) {
                cosines = std::fmax(cosines, Cosine(axes[i], axes[j], lengths[i], lengths[j]));
            }
        }
        if (cosines > 0.02f) return MatrixKind::None;
        bool unit = true;
        for (const float l : lengths) unit = unit && std::fabs(l - 1.0f) < 0.02f;
        return unit ? MatrixKind::Affine : MatrixKind::Ortho;
    }
    // A perspective's w is the view direction (a unit vector) and the eye's distance: the x and
    // y axes are at right angles to it and to each other, and the z axis is along it (or nothing,
    // for a reverse-Z infinite projection).
    if (std::fabs(wl - 1.0f) >= 0.02f) return MatrixKind::None;
    if (Cosine(axes[0], axes[1], lengths[0], lengths[1]) > 0.02f ||
        Cosine(axes[0], w, lengths[0], wl) > 0.02f || Cosine(axes[1], w, lengths[1], wl) > 0.02f) {
        return MatrixKind::None;
    }
    if (lengths[2] > 1e-6f && Cosine(axes[2], w, lengths[2], wl) < 0.98f) return MatrixKind::None;
    return MatrixKind::Perspective;
}

inline MatrixHit ClassifyMatrix(const float m[16]) {
    MatrixHit hit;
    for (int i = 0; i < 16; ++i) {
        if (!std::isfinite(m[i]) || std::fabs(m[i]) > 1e7f) return hit;
    }
    // The last row is w (column vectors: out = M x).
    {
        const float axes[3][3] = {{m[0], m[1], m[2]}, {m[4], m[5], m[6]}, {m[8], m[9], m[10]}};
        const float w[4] = {m[12], m[13], m[14], m[15]};
        const MatrixKind k = ClassifyParts(axes, w);
        if (k != MatrixKind::None) {
            hit.kind = k;
            return hit;
        }
    }
    // The last column is w (row vectors: out = x M).
    {
        const float axes[3][3] = {{m[0], m[4], m[8]}, {m[1], m[5], m[9]}, {m[2], m[6], m[10]}};
        const float w[4] = {m[3], m[7], m[11], m[15]};
        const MatrixKind k = ClassifyParts(axes, w);
        if (k != MatrixKind::None) {
            hit.kind = k;
            hit.columns = true;
        }
    }
    return hit;
}

struct FoundMatrix {
    uint32_t offset = 0;
    MatrixHit hit;
    float m[16] = {};
};

// 4x4 float matrices in raw memory, at every 16-byte step. Overlapping hits are skipped (the
// next search starts past a hit). Returns how many, at most `most`.
inline int FindMatrices(const uint8_t* bytes, size_t size, FoundMatrix* out, int most) {
    int n = 0;
    for (size_t at = 0; at + 64 <= size && n < most;) {
        float m[16];
        std::memcpy(m, bytes + at, 64);
        const MatrixHit hit = ClassifyMatrix(m);
        if (hit.kind == MatrixKind::None) {
            at += 16;
            continue;
        }
        out[n].offset = static_cast<uint32_t>(at);
        out[n].hit = hit;
        std::memcpy(out[n].m, m, sizeof(m));
        ++n;
        at += 64;
    }
    return n;
}

inline std::string DescribeMatrix(const FoundMatrix& f) {
    char text[400];
    std::snprintf(text, sizeof(text),
                  "+0x%X %s%s [%.4g %.4g %.4g %.4g | %.4g %.4g %.4g %.4g | %.4g %.4g %.4g %.4g | "
                  "%.4g %.4g %.4g %.4g]",
                  f.offset, MatrixName(f.hit.kind), f.hit.columns ? " (w in the last column)" : "",
                  f.m[0], f.m[1], f.m[2], f.m[3], f.m[4], f.m[5], f.m[6], f.m[7], f.m[8], f.m[9],
                  f.m[10], f.m[11], f.m[12], f.m[13], f.m[14], f.m[15]);
    return text;
}

// ------------------------------------------------------------------ passes

enum class PassClass : uint8_t { Unknown, Main, Shadow, Other };

inline const char* PassClassName(PassClass p) {
    switch (p) {
    case PassClass::Main: return "main";
    case PassClass::Shadow: return "shadow";
    case PassClass::Other: return "other";
    default: return "no depth target";
    }
}

// By the bound depth target: a square D32_FLOAT (40) or D16_UNORM (55) of 1024 or more is a
// shadow map (the traces' cascades are 3072x3072 D32_FLOAT); a wide one of 1280 or more is the
// main pass (2560x1440 D32_FLOAT_S8X24_UINT in the traces).
inline PassClass ClassifyPass(uint32_t width, uint32_t height, uint32_t format) {
    if (!width || !height) return PassClass::Unknown;
    if (width == height && width >= 1024 && (format == 40 || format == 55)) return PassClass::Shadow;
    if (width >= 1280 && width > height) return PassClass::Main;
    return PassClass::Other;
}

// ------------------------------------------------------------------ the stage-0 tallies

// How the marked enemy's draws were told apart over one summary window.
struct Tally {
    uint32_t sites = 0;          // his draw records at A/B (the engine)
    uint32_t sitesDrawn = 0;     // of them, followed by a D3D12 draw on the same thread before
                                 // the next record
    uint32_t binder = 0;         // his palette binder calls
    uint32_t blocksMapped = 0;   // his constant blocks inside a mapped upload buffer
    uint32_t blocksUnmapped = 0; // ... not inside one
    uint32_t boundExact = 0;     // root CBV/SRV binds at exactly one of his blocks' addresses
    uint32_t boundInside = 0;    // ... inside one of his blocks
    uint32_t drawsByAddress = 0; // D3D12 draws with one of his blocks still bound
    uint32_t drawsByTag = 0;     // D3D12 draws on a thread whose last record was his
    uint32_t drawsBoth = 0;      // both
    uint32_t addressSameThread = 0;  // by address, and the thread's last record was his
    uint32_t main = 0, shadow = 0, other = 0;  // by address (or by tag when none by address)
};

// The stage-0 verdict for hypothesis 1, from one window's tally.
inline const char* TellApart(const Tally& t) {
    if (!t.sites) return "no record of his seen (no marked enemy drawn?)";
    if (t.drawsByAddress && t.drawsBoth * 10 >= t.drawsByAddress * 9) {
        return "YES by the constant address, and the thread tag agrees";
    }
    if (t.drawsByAddress) return "YES by the constant address (the tag does not agree)";
    if (t.drawsByTag && t.sitesDrawn * 10 >= t.sites * 9) {
        return "by the thread tag only (no address match)";
    }
    return "NO: neither the address nor the tag finds his D3D12 draws (stop rule)";
}

inline std::string DescribeTally(const Tally& t) {
    char text[600];
    std::snprintf(
        text, sizeof(text),
        "his records %u (followed by a D3D12 draw on the same thread: %u), binder %u (blocks in "
        "an upload buffer %u, not %u); binds at his block: exact %u, inside %u; his D3D12 draws: "
        "by address %u (same thread as his record %u), by tag %u, both %u; passes: main %u, "
        "shadow %u, other %u; verdict: %s",
        t.sites, t.sitesDrawn, t.binder, t.blocksMapped, t.blocksUnmapped, t.boundExact,
        t.boundInside, t.drawsByAddress, t.addressSameThread, t.drawsByTag, t.drawsBoth, t.main,
        t.shadow, t.other, TellApart(t));
    return text;
}

}  // namespace tsv::slice
