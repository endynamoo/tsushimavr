#pragma once

// Pure logic of the D3D12 draw trace (platform/DrawTrace.cpp): the record layout, the
// head-mesh index counts, the packed view descriptions, and the text the trace file
// holds. No D3D12 here, so tests/draw_trace_selftest.cpp can check it offline.

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <tuple>
#include <vector>

namespace tsv::drawtrace {

enum Kind : uint16_t {
    kPresent = 1,     // a[0] = presents counted by the trace
    kExecute,         // list = queue; a[0] = list count, a[1] = queue type
    kExecuteList,     // list = command list; a[0] = queue, a[1] = index in the call
    kReset,           // a[0] = pipeline state
    kClose,           //
    kTargets,         // a[0] = rtv count | single << 8, a[1] = dsv handle, a[2] = dsv resource,
                      // a[3] = PackView, a[4] = PackSlice (a[1] = 0: no depth target)
    kRtv,             // a[0] = slot, a[1] = handle, a[2] = resource, a[3] = PackView, a[4] = PackSlice
    kClearDepth,      // a[0] = handle, a[1] = resource, a[2] = PackView, a[3] = PackSlice, a[4] = flags
    kPipeline,        // a[0] = pipeline state
    kIndexBuffer,     // a[0] = GPU VA, a[1] = size, a[2] = DXGI format (all 0: unbound)
    kViewport,        // a[0] = count, a[1..4] = x, y, w, h of the first one (float bits)
    kDraw,            // a[0] = vertices, a[1] = instances, a[2] = first vertex, a[3] = first instance
    kDrawIndexed,     // a[0] = indices, a[1] = instances, a[2] = first index,
                      // a[3] = base vertex (int32 bits), a[4] = first instance
    kIndirect,        // a[0] = signature, a[1] = max count, a[2] = argument buffer,
                      // a[3] = argument offset, a[4] = count buffer
    kBundle,          // a[0] = bundle (a command list)
    kBeginEvent,      // a[0] = metadata | size << 32, a[1..4] = first 32 bytes of the data
    kEndEvent,        //
    kMarker,          // as kBeginEvent
    // Added for the game's depth (docs/GAME-DEPTH-PLAN.md): where its states change.
    kBarrier,         // one D3D12_RESOURCE_BARRIER: a[0] = PackBarrier(type, flags, index,
                      // count); transition: a[1] = resource, a[2] = subresource, a[3] = before,
                      // a[4] = after; aliasing: a[1] = before, a[2] = after; UAV: a[1] = resource
    kTextureBarrier,  // one D3D12_TEXTURE_BARRIER (ID3D12GraphicsCommandList7::Barrier):
                      // a[0] = PackBarrier(1, flags, index, count), a[1] = resource,
                      // a[2] = layout before | after << 32, a[3] = access before | after << 32,
                      // a[4] = PackTextureRange
    kDiscard,         // a[0] = resource, a[1] = first subresource | count << 32 (~0: all)
    kCopy,            // a[0] = destination, a[1] = source, a[2] = destination subresource |
                      // source subresource << 32 (~0: whole or a buffer), a[3] = 1 region, 0 all
    // Added for mesh slicing's stage 0 (docs/MESH-SLICING.md; with slice.txt or draw_trace.txt).
    kRootSignature,   // a[0] = the graphics root signature set
    kRootArg,         // a[0] = RootArgKind, a[1] = root parameter, a[2] = GPU VA, the table's GPU
                      // descriptor handle, or the constant; a[3] = constants set (32-bit
                      // values, for kArgConstants), a[4] = the first constants (two per word)
    kSliceDraw,       // the next draw is the marked enemy's: a[0] = bit 0 by his constant
                      // block's address, bit 1 by the thread tag; a[1] = the root parameter
    // Added for the sun's shadow mask probe (game/ShadowMaskProbe.h; game_fg.txt mask_probe=1).
    kNote,            // a note from the mod, no list: a[0] = what (1: the shadow mask), a[1] = eye (0 left,
                      // 1 right, 2 not a pair's), a[2] = resource, a[3] = k, a[4] = the frame counter
};

// kRootArg's a[0].
enum RootArgKind : uint32_t { kArgTable = 0, kArgCbv, kArgSrv, kArgUav, kArgConstant, kArgConstants };

inline const char* RootArgName(uint64_t kind) {
    static const char* const kNames[] = {"TABLE", "CBV", "SRV", "UAV", "CONST", "CONSTS"};
    return kind < sizeof(kNames) / sizeof(kNames[0]) ? kNames[kind] : "?";
}

// The command list methods the trace hooks, as vtable slots of ID3D12GraphicsCommandList
// (ID3D12GraphicsCommandList7 for Barrier). tests/draw_trace_vtable.cpp checks them against
// the SDK's own C vtables.
namespace slot {
constexpr size_t kClose = 9;
constexpr size_t kReset = 10;
constexpr size_t kDrawInstanced = 12;
constexpr size_t kDrawIndexedInstanced = 13;
constexpr size_t kCopyTextureRegion = 16;
constexpr size_t kCopyResource = 17;
constexpr size_t kRSSetViewports = 21;
constexpr size_t kSetPipelineState = 25;
constexpr size_t kResourceBarrier = 26;
constexpr size_t kExecuteBundle = 27;
constexpr size_t kSetGraphicsRootSignature = 30;
constexpr size_t kSetGraphicsRootDescriptorTable = 32;
constexpr size_t kSetGraphicsRoot32BitConstant = 34;
constexpr size_t kSetGraphicsRoot32BitConstants = 36;
constexpr size_t kSetGraphicsRootConstantBufferView = 38;
constexpr size_t kSetGraphicsRootShaderResourceView = 40;
constexpr size_t kSetGraphicsRootUnorderedAccessView = 42;
constexpr size_t kIASetIndexBuffer = 43;
constexpr size_t kOMSetRenderTargets = 46;
constexpr size_t kClearDepthStencilView = 47;
constexpr size_t kDiscardResource = 51;
constexpr size_t kSetMarker = 56;
constexpr size_t kBeginEvent = 57;
constexpr size_t kEndEvent = 58;
constexpr size_t kExecuteIndirect = 59;
constexpr size_t kBarrier7 = 80;  // ID3D12GraphicsCommandList7::Barrier
}  // namespace slot

// kBarrier's a[0]: type 8 | flags 8 | index in the call 16 | barriers in the call 32.
inline uint64_t PackBarrier(uint32_t type, uint32_t flags, uint32_t index, uint32_t count) {
    return (type & 0xFFu) | ((flags & 0xFFu) << 8) | (static_cast<uint64_t>(index & 0xFFFFu) << 16) |
           (static_cast<uint64_t>(count) << 32);
}
inline uint32_t BarrierType(uint64_t a) { return static_cast<uint32_t>(a & 0xFF); }
inline uint32_t BarrierFlags(uint64_t a) { return static_cast<uint32_t>((a >> 8) & 0xFF); }
inline uint32_t BarrierIndex(uint64_t a) { return static_cast<uint32_t>((a >> 16) & 0xFFFF); }
inline uint32_t BarrierCount(uint64_t a) { return static_cast<uint32_t>(a >> 32); }

// kTextureBarrier's a[4]: first subresource or mip 32 | first plane 8 | planes 8 | flags 8.
inline uint64_t PackTextureRange(uint32_t indexOrFirstMip, uint32_t firstPlane, uint32_t planes,
                                 uint32_t flags) {
    return indexOrFirstMip | (static_cast<uint64_t>(firstPlane & 0xFF) << 32) |
           (static_cast<uint64_t>(planes & 0xFF) << 40) | (static_cast<uint64_t>(flags & 0xFF) << 48);
}

// kClearDepth's a[4]: flags 8 | stencil 8 | the depth's float bits << 32.
inline uint64_t PackClear(uint32_t flags, uint32_t stencil, uint32_t depthBits) {
    return (flags & 0xFFu) | ((stencil & 0xFFu) << 8) | (static_cast<uint64_t>(depthBits) << 32);
}

constexpr uint32_t kAllSubresources = 0xFFFFFFFFu;  // D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES

// D3D12_RESOURCE_STATES as text: "COMMON", or its bits by name joined by '|'.
inline std::string StateText(uint32_t states) {
    if (states == 0) return "COMMON";
    if (states == 0xAC3) return "GENERIC_READ";
    static const struct {
        uint32_t bit;
        const char* name;
    } kBits[] = {{0x1, "VERTEX_AND_CONSTANT_BUFFER"},
                 {0x2, "INDEX_BUFFER"},
                 {0x4, "RENDER_TARGET"},
                 {0x8, "UNORDERED_ACCESS"},
                 {0x10, "DEPTH_WRITE"},
                 {0x20, "DEPTH_READ"},
                 {0x40, "NON_PIXEL_SHADER_RESOURCE"},
                 {0x80, "PIXEL_SHADER_RESOURCE"},
                 {0x100, "STREAM_OUT"},
                 {0x200, "INDIRECT_ARGUMENT"},
                 {0x400, "COPY_DEST"},
                 {0x800, "COPY_SOURCE"},
                 {0x1000, "RESOLVE_DEST"},
                 {0x2000, "RESOLVE_SOURCE"},
                 {0x400000, "RAYTRACING_ACCELERATION_STRUCTURE"},
                 {0x1000000, "SHADING_RATE_SOURCE"}};
    std::string out;
    uint32_t left = states;
    for (const auto& b : kBits) {
        if (states & b.bit) {
            if (!out.empty()) out += '|';
            out += b.name;
            left &= ~b.bit;
        }
    }
    if (left) {
        char rest[24];
        std::snprintf(rest, sizeof(rest), "%s0x%X", out.empty() ? "" : "|", left);
        out += rest;
    }
    return out;
}

// D3D12_BARRIER_LAYOUT as text.
inline std::string LayoutText(uint32_t layout) {
    static const char* const kNames[] = {
        "COMMON",  // also PRESENT
        "GENERIC_READ",
        "RENDER_TARGET",
        "UNORDERED_ACCESS",
        "DEPTH_STENCIL_WRITE",
        "DEPTH_STENCIL_READ",
        "SHADER_RESOURCE",
        "COPY_SOURCE",
        "COPY_DEST",
        "RESOLVE_SOURCE",
        "RESOLVE_DEST",
        "SHADING_RATE_SOURCE",
        "VIDEO_DECODE_READ",
        "VIDEO_DECODE_WRITE",
        "VIDEO_PROCESS_READ",
        "VIDEO_PROCESS_WRITE",
        "VIDEO_ENCODE_READ",
        "VIDEO_ENCODE_WRITE",
        "DIRECT_QUEUE_COMMON",
        "DIRECT_QUEUE_GENERIC_READ",
        "DIRECT_QUEUE_UNORDERED_ACCESS",
        "DIRECT_QUEUE_SHADER_RESOURCE",
        "DIRECT_QUEUE_COPY_SOURCE",
        "DIRECT_QUEUE_COPY_DEST",
        "COMPUTE_QUEUE_COMMON",
        "COMPUTE_QUEUE_GENERIC_READ",
        "COMPUTE_QUEUE_UNORDERED_ACCESS",
        "COMPUTE_QUEUE_SHADER_RESOURCE",
        "COMPUTE_QUEUE_COPY_SOURCE",
        "COMPUTE_QUEUE_COPY_DEST",
        "VIDEO_QUEUE_COMMON",
    };
    if (layout == 0xFFFFFFFFu) return "UNDEFINED";
    if (layout < sizeof(kNames) / sizeof(kNames[0])) return kNames[layout];
    char text[24];
    std::snprintf(text, sizeof(text), "layout%u", layout);
    return text;
}

// 64 bytes, so one cache line per record.
struct Record {
    uint64_t seq = 0;   // global order of every hooked call
    uint64_t list = 0;  // command list (the queue for kExecute)
    uint16_t kind = 0;
    uint16_t pad = 0;
    uint32_t thread = 0;
    uint64_t a[5] = {};
};
static_assert(sizeof(Record) == 64, "one record is one cache line");

// Index counts of hero_head.xmesh's submeshes in C:\Apps\_tools\hero_runtime.glb
// (docs/HEAD-SHADOW-PLAN.md 3A). Hints only: the game may split them differently.
constexpr uint32_t kHeadCounts1536[] = {82452, 14715, 6624, 3996, 2712, 1596};
constexpr uint32_t kHeadCounts2310[] = {16488, 2937, 1317, 600, 540, 318};

// 1: a LOD1536 head count, 2: a LOD2310 one, 0: neither.
inline int HeadTier(uint64_t indexCount) {
    for (const uint32_t c : kHeadCounts1536) {
        if (indexCount == c) return 1;
    }
    for (const uint32_t c : kHeadCounts2310) {
        if (indexCount == c) return 2;
    }
    return 0;
}

// A view's resource as one number: width 16 | height 16 | array size 16 | format 8 |
// view dimension 4 | sample count 4 (each clamped to its field).
struct View {
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t arraySize = 0;
    uint32_t format = 0;
    uint32_t dimension = 0;
    uint32_t samples = 0;
};

inline uint64_t Clamp(uint64_t value, uint64_t max) {
    return value > max ? max : value;
}

inline uint64_t PackView(const View& v) {
    return Clamp(v.width, 0xFFFF) | (Clamp(v.height, 0xFFFF) << 16) |
           (Clamp(v.arraySize, 0xFFFF) << 32) | (Clamp(v.format, 0xFF) << 48) |
           (Clamp(v.dimension, 0xF) << 56) | (Clamp(v.samples, 0xF) << 60);
}

inline View UnpackView(uint64_t packed) {
    View v;
    v.width = static_cast<uint32_t>(packed & 0xFFFF);
    v.height = static_cast<uint32_t>((packed >> 16) & 0xFFFF);
    v.arraySize = static_cast<uint32_t>((packed >> 32) & 0xFFFF);
    v.format = static_cast<uint32_t>((packed >> 48) & 0xFF);
    v.dimension = static_cast<uint32_t>((packed >> 56) & 0xF);
    v.samples = static_cast<uint32_t>((packed >> 60) & 0xF);
    return v;
}

// Which part of the resource the view covers: first slice 16 | slice count 16 | mip 8.
inline uint64_t PackSlice(uint32_t first, uint32_t count, uint32_t mip) {
    return Clamp(first, 0xFFFF) | (Clamp(count, 0xFFFF) << 16) | (Clamp(mip, 0xFF) << 32);
}

inline uint32_t SliceFirst(uint64_t packed) { return static_cast<uint32_t>(packed & 0xFFFF); }
inline uint32_t SliceCount(uint64_t packed) { return static_cast<uint32_t>((packed >> 16) & 0xFFFF); }
inline uint32_t SliceMip(uint64_t packed) { return static_cast<uint32_t>((packed >> 32) & 0xFF); }

// Names of the formats a depth or shadow target is likely to have.
inline const char* FormatName(uint32_t format) {
    switch (format) {
    case 0: return "unknown";
    case 2: return "R32G32B32A32_FLOAT";
    case 10: return "R16G16B16A16_FLOAT";
    case 19: return "R32G8X24_TYPELESS";
    case 20: return "D32_FLOAT_S8X24_UINT";
    case 24: return "R10G10B10A2_UNORM";
    case 26: return "R11G11B10_FLOAT";
    case 28: return "R8G8B8A8_UNORM";
    case 29: return "R8G8B8A8_UNORM_SRGB";
    case 34: return "R16G16_FLOAT";
    case 39: return "R32_TYPELESS";
    case 40: return "D32_FLOAT";
    case 41: return "R32_FLOAT";
    case 44: return "R24G8_TYPELESS";
    case 45: return "D24_UNORM_S8_UINT";
    case 49: return "R8G8_UNORM";
    case 53: return "R16_TYPELESS";
    case 54: return "R16_FLOAT";
    case 55: return "D16_UNORM";
    case 56: return "R16_UNORM";
    case 57: return "R16_UINT";
    case 61: return "R8_UNORM";
    case 87: return "B8G8R8A8_UNORM";
    default: return "other";
    }
}

inline void Append(std::string& out, const char* text) {
    out += text;
}

inline std::string ViewText(uint64_t resource, uint64_t packed, uint64_t slice) {
    char line[160];
    if (!resource) {
        return "res=? (view not seen)";
    }
    const View v = UnpackView(packed);
    std::snprintf(line, sizeof(line), "res=0x%llX %ux%u arr=%u fmt=%u(%s) dim=%u ms=%u slice=%u+%u mip=%u",
                  static_cast<unsigned long long>(resource), v.width, v.height, v.arraySize,
                  v.format, FormatName(v.format), v.dimension, v.samples, SliceFirst(slice),
                  SliceCount(slice), SliceMip(slice));
    return line;
}

inline float FloatBits(uint64_t bits) {
    float f = 0.0f;
    const uint32_t b = static_cast<uint32_t>(bits);
    static_assert(sizeof(f) == sizeof(b));
    std::memcpy(&f, &b, sizeof(f));
    return f;
}

// The first bytes of a PIX event or marker: text when it reads as text.
inline std::string EventText(const Record& r) {
    const uint32_t metadata = static_cast<uint32_t>(r.a[0] & 0xFFFFFFFF);
    uint32_t size = static_cast<uint32_t>(r.a[0] >> 32);
    if (size > 32) size = 32;
    unsigned char bytes[32] = {};
    std::memcpy(bytes, &r.a[1], 32);
    std::string text;
    if (metadata == 0) {  // UTF-16
        for (uint32_t i = 0; i + 1 < size; i += 2) {
            const unsigned c = bytes[i] | (bytes[i + 1] << 8);
            if (c == 0) break;
            text += (c >= 32 && c < 127) ? static_cast<char>(c) : '.';
        }
    } else {  // ANSI, or PIX's own encoding (header words, then packed chars)
        for (uint32_t i = 0; i < size; ++i) {
            const unsigned char c = bytes[i];
            if (c == 0 && metadata == 1) break;
            text += (c >= 32 && c < 127) ? static_cast<char>(c) : '.';
        }
    }
    char head[48];
    std::snprintf(head, sizeof(head), "meta=%u size=%u \"", metadata,
                  static_cast<uint32_t>(r.a[0] >> 32));
    return head + text + "\"";
}

// One line of the full trace, without the newline.
inline std::string FormatRecord(const Record& r) {
    char line[320];
    const unsigned long long seq = r.seq;
    const unsigned long long list = r.list;
    const unsigned t = r.thread;
    const auto u = [&](int i) { return static_cast<unsigned long long>(r.a[i]); };
    switch (r.kind) {
    case kPresent:
        std::snprintf(line, sizeof(line), "%llu t%u ===== PRESENT %llu =====", seq, t, u(0));
        return line;
    case kExecute:
        std::snprintf(line, sizeof(line), "%llu t%u EXECUTE queue=0x%llX type=%llu lists=%llu", seq, t,
                      list, u(1), u(0));
        return line;
    case kExecuteList:
        std::snprintf(line, sizeof(line), "%llu t%u   exec[%llu] L=0x%llX queue=0x%llX", seq, t, u(1), list,
                      u(0));
        return line;
    case kReset:
        std::snprintf(line, sizeof(line), "%llu t%u L=0x%llX RESET pso=0x%llX", seq, t, list, u(0));
        return line;
    case kClose:
        std::snprintf(line, sizeof(line), "%llu t%u L=0x%llX CLOSE", seq, t, list);
        return line;
    case kTargets: {
        const std::string depth =
            r.a[1] ? ViewText(r.a[2], r.a[3], r.a[4]) : std::string("none");
        std::snprintf(line, sizeof(line), "%llu t%u L=0x%llX OM rtvs=%llu single=%llu dsv=0x%llX %s", seq,
                      t, list, u(0) & 0xFF, (u(0) >> 8) & 1, u(1), depth.c_str());
        return line;
    }
    case kRtv: {
        const std::string view = ViewText(r.a[2], r.a[3], r.a[4]);
        std::snprintf(line, sizeof(line), "%llu t%u L=0x%llX   rtv[%llu]=0x%llX %s", seq, t, list, u(0),
                      u(1), view.c_str());
        return line;
    }
    case kClearDepth: {
        const std::string view = ViewText(r.a[1], r.a[2], r.a[3]);
        std::snprintf(line, sizeof(line),
                      "%llu t%u L=0x%llX CLEARDEPTH dsv=0x%llX flags=%llu depth=%g stencil=%llu %s", seq,
                      t, list, u(0), u(4) & 0xFF, FloatBits(r.a[4] >> 32), (u(4) >> 8) & 0xFF,
                      view.c_str());
        return line;
    }
    case kBarrier: {
        const uint32_t type = BarrierType(r.a[0]);
        const uint32_t flags = BarrierFlags(r.a[0]);
        const char* split = flags == 1 ? " BEGIN_ONLY" : flags == 2 ? " END_ONLY" : "";
        if (type == 0) {
            const std::string before = StateText(static_cast<uint32_t>(r.a[3]));
            const std::string after = StateText(static_cast<uint32_t>(r.a[4]));
            char sub[16] = "all";
            if (static_cast<uint32_t>(r.a[2]) != kAllSubresources) {
                std::snprintf(sub, sizeof(sub), "%u", static_cast<uint32_t>(r.a[2]));
            }
            std::snprintf(line, sizeof(line), "%llu t%u L=0x%llX BARRIER[%u/%u] res=0x%llX sub=%s %s -> %s%s",
                          seq, t, list, BarrierIndex(r.a[0]), BarrierCount(r.a[0]), u(1), sub,
                          before.c_str(), after.c_str(), split);
        } else if (type == 1) {
            std::snprintf(line, sizeof(line), "%llu t%u L=0x%llX BARRIER[%u/%u] ALIASING 0x%llX -> 0x%llX%s",
                          seq, t, list, BarrierIndex(r.a[0]), BarrierCount(r.a[0]), u(1), u(2), split);
        } else {
            std::snprintf(line, sizeof(line), "%llu t%u L=0x%llX BARRIER[%u/%u] UAV res=0x%llX%s", seq, t,
                          list, BarrierIndex(r.a[0]), BarrierCount(r.a[0]), u(1), split);
        }
        return line;
    }
    case kTextureBarrier: {
        const std::string before = LayoutText(static_cast<uint32_t>(r.a[2]));
        const std::string after = LayoutText(static_cast<uint32_t>(r.a[2] >> 32));
        std::snprintf(line, sizeof(line),
                      "%llu t%u L=0x%llX TEXBARRIER[%u/%u] res=0x%llX sub=%lld planes=%llu+%llu %s -> %s "
                      "access=0x%llX->0x%llX flags=%llu",
                      seq, t, list, BarrierIndex(r.a[0]), BarrierCount(r.a[0]), u(1),
                      static_cast<long long>(static_cast<int32_t>(r.a[4] & 0xFFFFFFFF)),
                      (u(4) >> 32) & 0xFF, (u(4) >> 40) & 0xFF, before.c_str(), after.c_str(),
                      u(3) & 0xFFFFFFFF, u(3) >> 32, (u(4) >> 48) & 0xFF);
        return line;
    }
    case kDiscard:
        if (r.a[1] == ~0ull) {
            std::snprintf(line, sizeof(line), "%llu t%u L=0x%llX DISCARD res=0x%llX all", seq, t, list, u(0));
        } else {
            std::snprintf(line, sizeof(line), "%llu t%u L=0x%llX DISCARD res=0x%llX sub=%llu+%llu", seq, t,
                          list, u(0), u(1) & 0xFFFFFFFF, u(1) >> 32);
        }
        return line;
    case kCopy:
        std::snprintf(line, sizeof(line), "%llu t%u L=0x%llX %s dst=0x%llX/%lld src=0x%llX/%lld", seq, t,
                      list, r.a[3] ? "COPYREGION" : "COPYRESOURCE", u(0),
                      static_cast<long long>(static_cast<int32_t>(r.a[2] & 0xFFFFFFFF)), u(1),
                      static_cast<long long>(static_cast<int32_t>(r.a[2] >> 32)));
        return line;
    case kPipeline:
        std::snprintf(line, sizeof(line), "%llu t%u L=0x%llX PSO 0x%llX", seq, t, list, u(0));
        return line;
    case kRootSignature:
        std::snprintf(line, sizeof(line), "%llu t%u L=0x%llX ROOTSIG 0x%llX", seq, t, list, u(0));
        return line;
    case kRootArg:
        if (r.a[0] == kArgConstants) {
            std::snprintf(line, sizeof(line), "%llu t%u L=0x%llX ROOT[%llu] CONSTS n=%llu at=%llu first=0x%llX",
                          seq, t, list, u(1), u(3), u(2), u(4));
        } else {
            std::snprintf(line, sizeof(line), "%llu t%u L=0x%llX ROOT[%llu] %s 0x%llX", seq, t, list, u(1),
                          RootArgName(r.a[0]), u(2));
        }
        return line;
    case kNote:
        std::snprintf(line, sizeof(line), "%llu t%u NOTE %s eye=%s resource=0x%llX k=%llu counter=%llu", seq, t,
                      u(0) == 1 ? "shadow mask" : "?", u(1) == 0 ? "left" : u(1) == 1 ? "right" : "not-a-pair",
                      u(2), u(3), u(4));
        return line;
    case kSliceDraw:
        std::snprintf(line, sizeof(line), "%llu t%u L=0x%llX SLICE his next draw:%s%s (param %llu)", seq, t,
                      list, (u(0) & 1) ? " by his block's address" : "", (u(0) & 2) ? " by the thread tag" : "",
                      u(1));
        return line;
    case kIndexBuffer:
        std::snprintf(line, sizeof(line), "%llu t%u L=0x%llX IB va=0x%llX size=%llu fmt=%llu", seq, t, list,
                      u(0), u(1), u(2));
        return line;
    case kViewport:
        std::snprintf(line, sizeof(line), "%llu t%u L=0x%llX VIEWPORT n=%llu %.0f,%.0f %.0fx%.0f", seq, t,
                      list, u(0), FloatBits(r.a[1]), FloatBits(r.a[2]), FloatBits(r.a[3]),
                      FloatBits(r.a[4]));
        return line;
    case kDraw:
        std::snprintf(line, sizeof(line), "%llu t%u L=0x%llX DRAW v=%llu inst=%llu first=%llu firstInst=%llu",
                      seq, t, list, u(0), u(1), u(2), u(3));
        return line;
    case kDrawIndexed: {
        const int tier = HeadTier(r.a[0]);
        std::snprintf(line, sizeof(line),
                      "%llu t%u L=0x%llX DRAWIDX n=%llu inst=%llu start=%llu base=%d firstInst=%llu%s", seq,
                      t, list, u(0), u(1), u(2), static_cast<int>(static_cast<int32_t>(r.a[3])),
                      u(4), tier == 1 ? "  <HEAD1536?>" : tier == 2 ? "  <HEAD2310?>" : "");
        return line;
    }
    case kIndirect:
        std::snprintf(line, sizeof(line),
                      "%llu t%u L=0x%llX INDIRECT sig=0x%llX max=%llu args=0x%llX+%llu count=0x%llX", seq,
                      t, list, u(0), u(1), u(2), u(3), u(4));
        return line;
    case kBundle:
        std::snprintf(line, sizeof(line), "%llu t%u L=0x%llX BUNDLE 0x%llX", seq, t, list, u(0));
        return line;
    case kBeginEvent:
    case kMarker: {
        const std::string text = EventText(r);
        std::snprintf(line, sizeof(line), "%llu t%u L=0x%llX %s %s", seq, t, list,
                      r.kind == kMarker ? "MARKER" : "BEGIN", text.c_str());
        return line;
    }
    case kEndEvent:
        std::snprintf(line, sizeof(line), "%llu t%u L=0x%llX END", seq, t, list);
        return line;
    default:
        std::snprintf(line, sizeof(line), "%llu t%u L=0x%llX kind=%u", seq, t, list,
                      static_cast<unsigned>(r.kind));
        return line;
    }
}

// What the summary groups draws by: the depth target (resource and slice) bound when
// they were recorded; with no depth target, the first render target.
struct PassKey {
    uint64_t depth = 0;      // DSV resource, or the handle when its view was not seen
    uint64_t slice = 0;
    uint64_t color = 0;      // RTV 0 resource when there is no depth target
    bool operator<(const PassKey& o) const {
        return std::tie(depth, slice, color) < std::tie(o.depth, o.slice, o.color);
    }
};

struct PassStats {
    uint64_t firstSeq = 0;
    uint64_t view = 0;  // PackView of the depth (or colour) target
    bool resolved = false;
    uint32_t rtvCount = 0;
    uint64_t rtvView = 0;
    uint64_t binds = 0, draws = 0, indexed = 0, indirect = 0, instances = 0;
    uint64_t head1536 = 0, head2310 = 0;
    std::set<uint64_t> lists;
    std::set<uint32_t> threads;
    std::map<uint64_t, uint64_t> headCounts;  // index count -> draws
};

struct FrameStats {
    uint64_t records = 0, draws = 0, indexed = 0, indirect = 0, executes = 0, listsExecuted = 0;
    uint64_t head1536 = 0, head2310 = 0, targets = 0;
};

struct ListState {
    PassKey pass;
    bool bound = false;
    uint64_t ib = 0, ibSize = 0, ibFormat = 0, pso = 0;
};

// The depth targets' states (docs/GAME-DEPTH-PLAN.md): every barrier, discard and copy that
// touches a resource bound or cleared as a depth target, in the order the GPU runs them (a
// list's, when it is executed), and each one's state at every present. records must be sorted
// by seq. `maxEvents`: lines shown per depth target (four times that for the shadow mask).
// The sun's shadow mask (a resource a kNote names, game_fg.txt mask_probe=1; docs/UPSCALE.md
// "The sun's shadow mask per eye") is followed the same way, with its UAV barriers, the queue
// each list ran on, and each eye's NOTE where the engine recorded that eye's mask pass: its
// state at each present is the state a copy of it at present must start from.
inline std::string DepthStates(const std::vector<Record>& records, size_t maxEvents = 120) {
    struct Depth {
        uint64_t view = 0;
        uint64_t firstSeq = ~0ull;
        uint64_t binds = 0, draws = 0, clears = 0;
        uint32_t clearFlags = 0;
        float clearDepth = 0.0f;
        std::map<uint32_t, uint32_t> state;  // subresource (kAllSubresources: all) -> state
        bool known = false;
        bool layouts = false;  // its states are enhanced barriers' layouts
        bool colour = false;   // an R32_FLOAT render target, not a depth target
        bool mask = false;     // the sun's shadow mask (named by a kNote)
        uint64_t notes[3] = {};  // its NOTEs: left, right, not a pair's
        uint64_t uavs = 0;       // its UAV barriers
        uint64_t mismatches = 0, aliased = 0, discards = 0, copiedFrom = 0, copiedTo = 0;
        uint64_t events = 0;
        std::string text;
    };
    std::map<uint64_t, Depth> depths;
    for (const Record& r : records) {
        uint64_t resource = 0, view = 0;
        if (r.kind == kTargets && r.a[1] && r.a[2]) {
            resource = r.a[2];
            view = r.a[3];
        } else if (r.kind == kClearDepth && r.a[1]) {
            resource = r.a[1];
            view = r.a[2];
        } else if (r.kind == kRtv && r.a[2] && UnpackView(r.a[3]).format == 41) {
            // An R32_FLOAT colour target: perhaps the game's own linear copy of its depth.
            resource = r.a[2];
            view = r.a[3];
        }
        if (resource) {
            Depth& d = depths[resource];
            if (r.seq < d.firstSeq) {
                d.firstSeq = r.seq;
                d.view = view;
            }
            d.colour = d.colour || r.kind == kRtv;
        }
        if (r.kind == kNote && r.a[0] == 1 && r.a[2]) {
            Depth& d = depths[r.a[2]];
            d.mask = true;
            if (r.seq < d.firstSeq) d.firstSeq = r.seq;
        }
    }
    if (depths.empty()) return "\n## depth targets: none seen\n";

    // Per list: the bound depth target (for its draws) and what it asks of the depth targets
    // since its last reset, played when it is executed.
    std::map<uint64_t, uint64_t> bound;
    std::map<uint64_t, std::vector<const Record*>> pending;
    int frame = 0;  // as Summarize: the first present starts frame 0
    bool presented = false;
    char line[400];
    std::map<uint64_t, uint32_t> queueTypes;  // queue -> D3D12_COMMAND_LIST_TYPE
    char queueText[64] = "";  // the mask's lines: the queue the playing list runs on
    const auto Q = [&](const Depth& d) -> const char* { return d.mask ? queueText : ""; };
    const auto Note = [&](Depth& d, const std::string& text) {
        if (d.events++ < (d.mask ? maxEvents * 4 : maxEvents)) {
            d.text += text;
        }
    };
    const auto SetState = [&](Depth& d, uint32_t sub, uint32_t before, uint32_t after, const char* what,
                              uint64_t list) {
        // The state it was in before, as the trace knows it.
        uint32_t had = 0;
        bool haveHad = false;
        if (d.known) {
            auto it = d.state.find(sub);
            if (it == d.state.end()) it = d.state.find(kAllSubresources);
            if (it != d.state.end()) {
                had = it->second;
                haveHad = true;
            }
        }
        const bool mismatch = haveHad && had != before;
        d.mismatches += mismatch ? 1 : 0;
        if (sub == kAllSubresources) d.state.clear();
        d.state[sub] = after;
        d.known = true;
        char subText[16] = "all";
        if (sub != kAllSubresources) std::snprintf(subText, sizeof(subText), "%u", sub);
        const std::string b = d.layouts ? LayoutText(before) : StateText(before);
        const std::string a = d.layouts ? LayoutText(after) : StateText(after);
        std::snprintf(line, sizeof(line), "  f%d L=0x%llX%s %s sub=%s %s -> %s%s\n", frame,
                      static_cast<unsigned long long>(list), Q(d), what, subText, b.c_str(), a.c_str(),
                      mismatch ? "  (MISMATCH: the trace had it elsewhere)" : "");
        Note(d, line);
    };
    const auto Play = [&](const Record& e) {
        switch (e.kind) {
        case kBarrier: {
            const uint32_t type = BarrierType(e.a[0]);
            if (type == 0) {
                auto it = depths.find(e.a[1]);
                if (it == depths.end()) break;
                const uint32_t flags = BarrierFlags(e.a[0]);
                if (flags == 1) {  // a split barrier's start: the state changes at its end
                    std::snprintf(line, sizeof(line), "  f%d L=0x%llX%s split barrier begins -> %s\n", frame,
                                  static_cast<unsigned long long>(e.list), Q(it->second),
                                  StateText(static_cast<uint32_t>(e.a[4])).c_str());
                    Note(it->second, line);
                    break;
                }
                SetState(it->second, static_cast<uint32_t>(e.a[2]), static_cast<uint32_t>(e.a[3]),
                         static_cast<uint32_t>(e.a[4]), flags == 2 ? "TRANSITION(end)" : "TRANSITION",
                         e.list);
            } else if (type == 1) {
                for (int k = 1; k <= 2; ++k) {
                    auto it = depths.find(e.a[k]);
                    if (it == depths.end()) continue;
                    ++it->second.aliased;
                    std::snprintf(line, sizeof(line),
                                  "  f%d L=0x%llX%s ALIASING 0x%llX -> 0x%llX  (shares memory: its contents "
                                  "are not kept)\n",
                                  frame, static_cast<unsigned long long>(e.list), Q(it->second),
                                  static_cast<unsigned long long>(e.a[1]),
                                  static_cast<unsigned long long>(e.a[2]));
                    Note(it->second, line);
                }
            } else {
                auto it = depths.find(e.a[1]);
                if (it == depths.end() || !it->second.mask) break;
                ++it->second.uavs;
                std::snprintf(line, sizeof(line), "  f%d L=0x%llX%s UAV barrier  (its writes before it finish)\n",
                              frame, static_cast<unsigned long long>(e.list), queueText);
                Note(it->second, line);
            }
            break;
        }
        case kTextureBarrier: {
            auto it = depths.find(e.a[1]);
            if (it == depths.end()) break;
            it->second.layouts = true;
            const int32_t sub = static_cast<int32_t>(e.a[4] & 0xFFFFFFFF);
            SetState(it->second, sub < 0 ? kAllSubresources : static_cast<uint32_t>(sub),
                     static_cast<uint32_t>(e.a[2]), static_cast<uint32_t>(e.a[2] >> 32), "LAYOUT",
                     e.list);
            break;
        }
        case kDiscard: {
            auto it = depths.find(e.a[0]);
            if (it == depths.end()) break;
            ++it->second.discards;
            std::snprintf(line, sizeof(line), "  f%d L=0x%llX%s DISCARD  (its contents are undefined after)\n",
                          frame, static_cast<unsigned long long>(e.list), Q(it->second));
            Note(it->second, line);
            break;
        }
        case kCopy: {
            for (int k = 0; k <= 1; ++k) {
                auto it = depths.find(e.a[k]);
                if (it == depths.end()) continue;
                (k == 0 ? it->second.copiedTo : it->second.copiedFrom) += 1;
                std::snprintf(line, sizeof(line), "  f%d L=0x%llX%s %s %s 0x%llX\n", frame,
                              static_cast<unsigned long long>(e.list), Q(it->second),
                              e.a[3] ? "COPYREGION" : "COPYRESOURCE", k == 0 ? "from" : "to",
                              static_cast<unsigned long long>(e.a[1 - k]));
                Note(it->second, line);
            }
            break;
        }
        default:
            break;
        }
    };

    for (const Record& r : records) {
        switch (r.kind) {
        case kPresent: {
            for (auto& [resource, d] : depths) {
                std::string states;
                for (const auto& [sub, s] : d.state) {
                    char head[24] = "all";
                    if (sub != kAllSubresources) std::snprintf(head, sizeof(head), "sub%u", sub);
                    states += std::string(states.empty() ? "" : ", ") + head + "=" +
                              (d.layouts ? LayoutText(s) : StateText(s));
                }
                std::snprintf(line, sizeof(line), "  ----- present %llu: %s\n",
                              static_cast<unsigned long long>(r.a[0]),
                              d.known ? states.c_str() : "not known yet (no barrier executed)");
                d.text += line;  // always shown, past maxEvents too
            }
            frame += presented ? 1 : 0;
            presented = true;
            break;
        }
        case kReset:
            pending[r.list].clear();
            bound[r.list] = 0;
            break;
        case kTargets:
            bound[r.list] = r.a[1] ? r.a[2] : 0;
            if (r.a[1] && r.a[2]) ++depths[r.a[2]].binds;
            break;
        case kClearDepth:
            if (r.a[1]) {
                Depth& d = depths[r.a[1]];
                ++d.clears;
                d.clearFlags = static_cast<uint32_t>(r.a[4] & 0xFF);
                d.clearDepth = FloatBits(r.a[4] >> 32);
            }
            break;
        case kDraw:
        case kDrawIndexed:
        case kIndirect: {
            const uint64_t depth = bound[r.list];
            if (depth) {
                auto it = depths.find(depth);
                if (it != depths.end()) ++it->second.draws;
            }
            break;
        }
        case kBarrier:
        case kTextureBarrier:
        case kDiscard:
        case kCopy:
            pending[r.list].push_back(&r);
            break;
        case kExecute:
            queueTypes[r.list] = static_cast<uint32_t>(r.a[1]);
            break;
        case kExecuteList: {
            auto it = pending.find(r.list);
            if (it == pending.end()) break;
            const auto type = queueTypes.find(r.a[0]);
            const uint32_t t = type == queueTypes.end() ? 99 : type->second;
            std::snprintf(queueText, sizeof(queueText), " q=0x%llX(%s)",
                          static_cast<unsigned long long>(r.a[0]),
                          t == 0 ? "direct" : t == 2 ? "compute" : t == 3 ? "copy" : "?");
            for (const Record* e : it->second) Play(*e);
            it->second.clear();  // executed once; a list run again without a reset is rare
            break;
        }
        case kNote: {
            if (r.a[0] != 1) break;
            auto it = depths.find(r.a[2]);
            if (it == depths.end()) break;
            const uint64_t eye = r.a[1] < 2 ? r.a[1] : 2;
            ++it->second.notes[eye];
            std::snprintf(line, sizeof(line),
                          "  f%d NOTE the engine recorded the %s mask pass here (k=%llu counter=%llu); "
                          "its D3D12 lists run later\n",
                          frame, eye == 0 ? "left eye's" : eye == 1 ? "right eye's" : "not-a-pair",
                          static_cast<unsigned long long>(r.a[3]), static_cast<unsigned long long>(r.a[4]));
            Note(it->second, line);
            break;
        }
        default:
            break;
        }
    }

    // The main view's depth: the most draws.
    uint64_t main = 0, most = 0;
    for (const auto& [resource, d] : depths) {
        if (!d.colour && !d.mask && d.draws > most) {
            most = d.draws;
            main = resource;
        }
    }
    std::string out =
        "\n## depth targets: barriers, discards and copies in execution order, and the state at "
        "each present\n";
    std::vector<std::pair<uint64_t, const Depth*>> ordered;
    for (const auto& [resource, d] : depths) ordered.emplace_back(resource, &d);
    std::sort(ordered.begin(), ordered.end(),
              [](const auto& a, const auto& b) { return a.second->firstSeq < b.second->firstSeq; });
    for (const auto& [resource, dp] : ordered) {
        const Depth& d = *dp;
        const View v = UnpackView(d.view);
        if (d.mask) {
            std::snprintf(line, sizeof(line),
                          "shadow-mask 0x%llX (the sun's shadow mask: NOTEs left=%llu right=%llu not-a-pair=%llu) "
                          "| mismatches=%llu aliased=%llu discards=%llu copied-from=%llu copied-to=%llu "
                          "uav-barriers=%llu events=%llu\n",
                          static_cast<unsigned long long>(resource),
                          static_cast<unsigned long long>(d.notes[0]),
                          static_cast<unsigned long long>(d.notes[1]),
                          static_cast<unsigned long long>(d.notes[2]),
                          static_cast<unsigned long long>(d.mismatches),
                          static_cast<unsigned long long>(d.aliased),
                          static_cast<unsigned long long>(d.discards),
                          static_cast<unsigned long long>(d.copiedFrom),
                          static_cast<unsigned long long>(d.copiedTo),
                          static_cast<unsigned long long>(d.uavs),
                          static_cast<unsigned long long>(d.events));
            out += line;
            out += d.text;
            if (d.events > maxEvents * 4) {
                std::snprintf(line, sizeof(line), "  ... %llu more\n",
                              static_cast<unsigned long long>(d.events - maxEvents * 4));
                out += line;
            }
            continue;
        }
        std::snprintf(line, sizeof(line),
                      "%s 0x%llX %ux%u arr=%u fmt=%u(%s) ms=%u | binds=%llu draws=%llu clears=%llu "
                      "(last flags=%u depth=%g) mismatches=%llu aliased=%llu discards=%llu "
                      "copied-from=%llu copied-to=%llu events=%llu%s\n",
                      d.colour ? "r32-colour" : "depth", static_cast<unsigned long long>(resource),
                      v.width, v.height, v.arraySize, v.format,
                      FormatName(v.format), v.samples, static_cast<unsigned long long>(d.binds),
                      static_cast<unsigned long long>(d.draws), static_cast<unsigned long long>(d.clears),
                      d.clearFlags, d.clearDepth, static_cast<unsigned long long>(d.mismatches),
                      static_cast<unsigned long long>(d.aliased),
                      static_cast<unsigned long long>(d.discards),
                      static_cast<unsigned long long>(d.copiedFrom),
                      static_cast<unsigned long long>(d.copiedTo),
                      static_cast<unsigned long long>(d.events),
                      resource == main ? "  <MAIN VIEW? most draws>" : "");
        out += line;
        out += d.text;
        if (d.events > maxEvents) {
            std::snprintf(line, sizeof(line), "  ... %llu more\n",
                          static_cast<unsigned long long>(d.events - maxEvents));
            out += line;
        }
    }
    return out;
}

// The summary at the top of a trace file. records must be sorted by seq.
inline std::string Summarize(const std::vector<Record>& records, size_t maxCandidates = 400) {
    std::map<uint64_t, ListState> lists;
    std::map<PassKey, PassStats> passes;
    std::vector<FrameStats> frames(1);
    std::map<uint32_t, std::tuple<uint64_t, uint64_t, std::set<uint64_t>>> threads;
    std::map<uint64_t, std::tuple<uint64_t, uint64_t, std::set<uint64_t>>> signatures;
    std::set<uint64_t> recordedLists, executedLists;
    std::string candidates;
    size_t candidateCount = 0;
    int frame = -1;
    char line[400];

    for (const Record& r : records) {
        if (r.kind == kPresent) {
            ++frame;
            if (frame > 0) frames.emplace_back();
            continue;
        }
        FrameStats& f = frames.back();
        ++f.records;
        auto& th = threads[r.thread];
        ++std::get<0>(th);
        if (r.kind == kExecute) {
            ++f.executes;
            continue;
        }
        if (r.kind == kExecuteList) {
            ++f.listsExecuted;
            executedLists.insert(r.list);
            continue;
        }
        recordedLists.insert(r.list);
        std::get<2>(th).insert(r.list);
        ListState& ls = lists[r.list];
        switch (r.kind) {
        case kReset:
            ls = ListState{};
            ls.pso = r.a[0];
            break;
        case kTargets: {
            ++f.targets;
            PassKey key;
            uint64_t view = 0;
            bool resolved = false;
            if (r.a[1]) {
                key.depth = r.a[2] ? r.a[2] : r.a[1];
                key.slice = r.a[4];
                view = r.a[3];
                resolved = r.a[2] != 0;
            }
            ls.pass = key;
            ls.bound = true;
            PassStats& p = passes[key];
            if (p.binds++ == 0) {
                p.firstSeq = r.seq;
                p.view = view;
                p.resolved = resolved;
            }
            p.rtvCount = static_cast<uint32_t>(r.a[0] & 0xFF);
            break;
        }
        case kRtv:
            if (r.a[0] == 0 && ls.bound && ls.pass.depth == 0) {
                // No depth target: key the pass on the first render target instead.
                PassStats& old = passes[ls.pass];
                if (old.binds) --old.binds;
                if (old.binds == 0 && old.draws == 0) passes.erase(ls.pass);
                ls.pass.color = r.a[2] ? r.a[2] : r.a[1];
                PassStats& p = passes[ls.pass];
                if (p.binds++ == 0) {
                    p.firstSeq = r.seq;
                    p.view = r.a[3];
                    p.resolved = r.a[2] != 0;
                    p.rtvCount = 1;
                }
            }
            if (r.a[0] == 0 && ls.bound) {
                passes[ls.pass].rtvView = r.a[3];
            }
            break;
        case kPipeline:
            ls.pso = r.a[0];
            break;
        case kIndexBuffer:
            ls.ib = r.a[0];
            ls.ibSize = r.a[1];
            ls.ibFormat = r.a[2];
            break;
        case kDraw:
        case kDrawIndexed:
        case kIndirect: {
            PassStats& p = passes[ls.pass];
            if (p.binds == 0 && p.draws == 0) p.firstSeq = r.seq;
            ++p.draws;
            p.lists.insert(r.list);
            p.threads.insert(r.thread);
            ++f.draws;
            ++std::get<1>(th);
            if (r.kind == kIndirect) {
                ++p.indirect;
                ++f.indirect;
                auto& sig = signatures[r.a[0]];
                ++std::get<0>(sig);
                if (r.a[1] > std::get<1>(sig)) std::get<1>(sig) = r.a[1];
                std::get<2>(sig).insert(r.a[2]);
                break;
            }
            p.instances += r.a[1];
            if (r.kind != kDrawIndexed) break;
            ++p.indexed;
            ++f.indexed;
            const int tier = HeadTier(r.a[0]);
            if (!tier) break;
            ++p.headCounts[r.a[0]];
            if (tier == 1) { ++p.head1536; ++f.head1536; }
            else { ++p.head2310; ++f.head2310; }
            if (candidateCount++ < maxCandidates) {
                std::snprintf(line, sizeof(line),
                              "  f%d t%u L=0x%llX pass=0x%llX/%llu n=%llu start=%llu base=%d inst=%llu "
                              "ib=0x%llX size=%llu fmt=%llu pso=0x%llX seq=%llu tier=%d\n",
                              frame, r.thread, static_cast<unsigned long long>(r.list),
                              static_cast<unsigned long long>(ls.pass.depth ? ls.pass.depth : ls.pass.color),
                              static_cast<unsigned long long>(SliceFirst(ls.pass.slice)),
                              static_cast<unsigned long long>(r.a[0]),
                              static_cast<unsigned long long>(r.a[2]),
                              static_cast<int>(static_cast<int32_t>(r.a[3])),
                              static_cast<unsigned long long>(r.a[1]),
                              static_cast<unsigned long long>(ls.ib),
                              static_cast<unsigned long long>(ls.ibSize),
                              static_cast<unsigned long long>(ls.ibFormat),
                              static_cast<unsigned long long>(ls.pso),
                              static_cast<unsigned long long>(r.seq), tier);
                candidates += line;
            }
            break;
        }
        default:
            break;
        }
    }

    std::string out;
    Append(out, "## frames (between presents; frame 0 may miss lists recorded before the trace began)\n");
    for (size_t i = 0; i < frames.size(); ++i) {
        const FrameStats& f = frames[i];
        std::snprintf(line, sizeof(line),
                      "frame %zu: records=%llu draws=%llu indexed=%llu indirect=%llu executes=%llu "
                      "lists=%llu om=%llu head1536=%llu head2310=%llu\n",
                      i, static_cast<unsigned long long>(f.records),
                      static_cast<unsigned long long>(f.draws),
                      static_cast<unsigned long long>(f.indexed),
                      static_cast<unsigned long long>(f.indirect),
                      static_cast<unsigned long long>(f.executes),
                      static_cast<unsigned long long>(f.listsExecuted),
                      static_cast<unsigned long long>(f.targets),
                      static_cast<unsigned long long>(f.head1536),
                      static_cast<unsigned long long>(f.head2310));
        Append(out, line);
    }

    std::snprintf(line, sizeof(line), "\n## threads (lists recorded=%zu, executed=%zu)\n",
                  recordedLists.size(), executedLists.size());
    Append(out, line);
    for (const auto& [tid, th] : threads) {
        std::snprintf(line, sizeof(line), "thread %u: records=%llu draws=%llu lists=%zu\n", tid,
                      static_cast<unsigned long long>(std::get<0>(th)),
                      static_cast<unsigned long long>(std::get<1>(th)), std::get<2>(th).size());
        Append(out, line);
    }

    Append(out, "\n## passes by depth target, in first-use order (pass=depth resource/slice; "
                "no depth: colour target)\n");
    std::vector<std::pair<PassKey, const PassStats*>> ordered;
    for (const auto& [key, p] : passes) ordered.emplace_back(key, &p);
    std::sort(ordered.begin(), ordered.end(), [](const auto& a, const auto& b) {
        return a.second->firstSeq < b.second->firstSeq;
    });
    for (const auto& [key, pp] : ordered) {
        const PassStats& p = *pp;
        const View v = UnpackView(p.view);
        const char* what = key.depth ? (p.resolved ? "depth" : "depth-handle")
                                     : key.color ? "colour-only" : "unbound";
        std::snprintf(line, sizeof(line),
                      "pass %s=0x%llX slice=%u+%u %ux%u arr=%u fmt=%u(%s) rtvs=%u rt0fmt=%u | binds=%llu "
                      "draws=%llu indexed=%llu indirect=%llu inst=%llu lists=%zu threads=%zu "
                      "head1536=%llu head2310=%llu",
                      what, static_cast<unsigned long long>(key.depth ? key.depth : key.color),
                      SliceFirst(key.slice), SliceCount(key.slice), v.width, v.height, v.arraySize,
                      v.format, FormatName(v.format), p.rtvCount, UnpackView(p.rtvView).format,
                      static_cast<unsigned long long>(p.binds),
                      static_cast<unsigned long long>(p.draws),
                      static_cast<unsigned long long>(p.indexed),
                      static_cast<unsigned long long>(p.indirect),
                      static_cast<unsigned long long>(p.instances), p.lists.size(), p.threads.size(),
                      static_cast<unsigned long long>(p.head1536),
                      static_cast<unsigned long long>(p.head2310));
        Append(out, line);
        for (const auto& [count, n] : p.headCounts) {
            std::snprintf(line, sizeof(line), " [%llu x%llu]", static_cast<unsigned long long>(count),
                          static_cast<unsigned long long>(n));
            Append(out, line);
        }
        Append(out, "\n");
    }

    Append(out, "\n## ExecuteIndirect by signature\n");
    if (signatures.empty()) Append(out, "none\n");
    for (const auto& [sig, s] : signatures) {
        std::snprintf(line, sizeof(line), "sig 0x%llX: calls=%llu maxCount=%llu argBuffers=%zu\n",
                      static_cast<unsigned long long>(sig),
                      static_cast<unsigned long long>(std::get<0>(s)),
                      static_cast<unsigned long long>(std::get<1>(s)), std::get<2>(s).size());
        Append(out, line);
    }

    std::snprintf(line, sizeof(line), "\n## head-count draws (%zu, first %zu shown)\n", candidateCount,
                  candidateCount < maxCandidates ? candidateCount : maxCandidates);
    Append(out, line);
    out += candidates;
    out += DepthStates(records);
    return out;
}

}  // namespace tsv::drawtrace
