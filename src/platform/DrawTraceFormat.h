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
};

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
        std::snprintf(line, sizeof(line), "%llu t%u L=0x%llX CLEARDEPTH dsv=0x%llX flags=%llu %s", seq, t,
                      list, u(0), u(4), view.c_str());
        return line;
    }
    case kPipeline:
        std::snprintf(line, sizeof(line), "%llu t%u L=0x%llX PSO 0x%llX", seq, t, list, u(0));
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
    return out;
}

}  // namespace tsv::drawtrace
