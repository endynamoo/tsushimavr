// slice.txt stage 0: the read-only probe (SliceProbe.h; docs/MESH-SLICING.md "Stage 0").
//
// The hooks only read and count: lock-free atomics and per-thread state, never a lock or a
// log line on a render thread. The control thread (Poll) picks the marked enemy and writes the
// lines. Every read of game or upload memory is guarded; the first fault turns the probe off.

#include "platform/SliceProbe.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

#include "common/Log.h"
#include "core/SwitchFiles.h"
#include "debug/DebugTools.h"
#include "game/Headwear.h"
#include "platform/DrawTraceFormat.h"
#include "platform/VTable.h"
#include "render/Slice.h"

namespace tsv::sliceprobe {
namespace {

// ---------------------------------------------------------------- state

constexpr uint64_t kMarkMs = 250;
constexpr uint64_t kSummaryMs = 2000;
constexpr uint64_t kTotalsMs = 10000;
constexpr uint64_t kLastHitMs = 15000;
constexpr float kNearestCm = 1500.0f;
constexpr uint64_t kSnapshotMs = 2000;
constexpr uint32_t kMostLines = 2000;
constexpr uint32_t kBlockBytes = 0x94;   // the binder's per-draw constant block (HEADWEAR.md)
constexpr uint32_t kContextBlockA = 0x22B0;
constexpr uint32_t kContextBlockB = 0x2390;
constexpr uint32_t kModelAt = 0x2E8;     // as Jin's (Headwear.h kHeroModel), as BodyViewGame
constexpr uint32_t kCameraBytes = 0x800; // scanned for matrices
constexpr uint32_t kFreshPresents = 3;   // a block's address is his this many presents

std::wstring g_dir;
bool g_wanted = false;  // set once by Init, before any hook exists
std::atomic<bool> g_on{false};
std::atomic<const char*> g_faultWhere{nullptr};
std::atomic<uint64_t> g_present{0};

// The marked enemy (written by Poll, read by the hooks).
std::atomic<uint64_t> g_markWho{0};
std::atomic<uint64_t> g_markModel{0};
std::atomic<uint64_t> g_lastHit{0};
std::atomic<uint64_t> g_lastHitTick{0};

void Fault(const char* where) {
    const char* expected = nullptr;
    g_faultWhere.compare_exchange_strong(expected, where);
    g_on.store(false, std::memory_order_relaxed);
}

// No C++ objects here: it must not need unwinding. False for a null or low address (not a
// fault); a fault turns the probe off.
bool ReadRaw(uintptr_t address, void* out, size_t size, const char* where) {
    if (address < 0x10000) return false;
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Fault(where);
        return false;
    }
}

template <typename T>
bool ReadValue(uintptr_t address, T* out, const char* where) {
    return ReadRaw(address, out, sizeof(T), where);
}

// ---------------------------------------------------------------- upload buffers

struct Range {
    std::atomic<uint64_t> gpu{0};
    std::atomic<uint64_t> size{0};
    std::atomic<uint64_t> cpu{0};  // published last
};
constexpr uint32_t kMostRanges = 4096;
Range g_ranges[kMostRanges];
std::atomic<uint32_t> g_rangeCount{0};
std::atomic<uint32_t> g_rangeHint{0};

uint32_t RangeCount() {
    return std::min(g_rangeCount.load(std::memory_order_acquire), kMostRanges);
}

// The newest buffer holding `cpu` (a reused address finds its live buffer first).
bool CpuToGpu(uint64_t cpu, uint64_t* gpu, uint32_t* which) {
    const uint32_t n = RangeCount();
    const uint32_t hint = g_rangeHint.load(std::memory_order_relaxed);
    const auto test = [&](uint32_t i) {
        const uint64_t c = g_ranges[i].cpu.load(std::memory_order_acquire);
        const uint64_t s = g_ranges[i].size.load(std::memory_order_relaxed);
        if (!c || cpu < c || cpu >= c + s) return false;
        *gpu = g_ranges[i].gpu.load(std::memory_order_relaxed) + (cpu - c);
        *which = i;
        return true;
    };
    if (hint < n && test(hint)) return true;
    for (uint32_t i = n; i-- > 0;) {
        if (test(i)) {
            g_rangeHint.store(i, std::memory_order_relaxed);
            return true;
        }
    }
    return false;
}

bool GpuToCpu(uint64_t gpu, uint64_t* cpu) {
    const uint32_t n = RangeCount();
    for (uint32_t i = n; i-- > 0;) {
        const uint64_t c = g_ranges[i].cpu.load(std::memory_order_acquire);
        const uint64_t g = g_ranges[i].gpu.load(std::memory_order_relaxed);
        const uint64_t s = g_ranges[i].size.load(std::memory_order_relaxed);
        if (c && gpu >= g && gpu < g + s) {
            *cpu = c + (gpu - g);
            return true;
        }
    }
    return false;
}

// ---------------------------------------------------------------- his blocks

// His constant blocks' GPU addresses, by 256-byte page (a root CBV is 256-aligned).
struct BlockSlot {
    std::atomic<uint64_t> start{0};
    std::atomic<uint64_t> present{0};
};
constexpr uint32_t kBlockSlots = 1024;
BlockSlot g_blocks[kBlockSlots];
std::atomic<uint64_t> g_ringBase{0}, g_ringSize{0};  // the upload buffer of his last block

uint32_t PageSlot(uint64_t va) {
    return static_cast<uint32_t>(((va >> 8) * 0x9E3779B97F4A7C15ull) >> 54) & (kBlockSlots - 1);
}

void NoteBlock(uint64_t gpu) {
    const uint64_t present = g_present.load(std::memory_order_relaxed);
    for (const uint64_t page : {gpu, gpu + kBlockBytes - 1}) {
        BlockSlot& s = g_blocks[PageSlot(page)];
        s.start.store(gpu, std::memory_order_relaxed);
        s.present.store(present, std::memory_order_release);
    }
}

// 1: `va` is one of his blocks' address; 2: within 256 bytes of one; 0: neither.
int HisBlock(uint64_t va) {
    if (!va) return 0;
    const BlockSlot& s = g_blocks[PageSlot(va)];
    const uint64_t present = s.present.load(std::memory_order_acquire);
    if (present + kFreshPresents < g_present.load(std::memory_order_relaxed)) return 0;
    const uint64_t start = s.start.load(std::memory_order_relaxed);
    if (!start) return 0;
    if (va == start) return 1;
    const uint64_t d = va > start ? va - start : start - va;
    return d < 256 ? 2 : 0;
}

// ---------------------------------------------------------------- tallies (hooks -> Poll)

struct Counts {
    std::atomic<uint32_t> sites{0}, sitesDrawn{0}, binder{0}, blocksMapped{0}, blocksUnmapped{0};
    std::atomic<uint32_t> boundExact{0}, boundInside{0};
    std::atomic<uint32_t> byAddress{0}, byTag{0}, both{0}, sameThread{0};
    std::atomic<uint32_t> main{0}, shadow{0}, other{0};
    std::atomic<uint32_t> ownerWho{0}, ownerModel{0};
    std::atomic<uint32_t> engineMain{0}, engineShadow{0}, engineOther{0};
    std::atomic<uint32_t> kinds[3] = {};
    std::atomic<uint32_t> ringCbv{0}, ringSrv{0}, ringUav{0};
    std::atomic<uint32_t> ringCbvParams{0}, ringSrvParams{0};  // bit masks of root parameters
    std::atomic<uint32_t> hisParams{0};  // the parameters his block was bound at
    std::atomic<uint32_t> binderSame{0};  // no context slot changed in the binder
};
Counts g_counts;
std::atomic<uint64_t> g_sampleCpu{0}, g_sampleGpu{0};
std::atomic<uint32_t> g_sampleRange{~0u};
std::atomic<uint32_t> g_sampleSlot{0};  // 0x22B0 or 0x2390

// Small sets of what his draws used: key -> count.
template <int N>
struct KeyCounts {
    std::atomic<uint64_t> key[N] = {};
    std::atomic<uint32_t> count[N] = {};
    std::atomic<uint64_t> extra[N] = {};
    void Add(uint64_t k, uint64_t x = 0) {
        if (!k) return;
        for (int i = 0; i < N; ++i) {
            uint64_t have = key[i].load(std::memory_order_relaxed);
            if (have == 0) {
                if (key[i].compare_exchange_strong(have, k, std::memory_order_relaxed)) {
                    extra[i].store(x, std::memory_order_relaxed);
                    have = k;
                }
            }
            if (have == k) {
                count[i].fetch_add(1, std::memory_order_relaxed);
                return;
            }
        }
    }
};
KeyCounts<16> g_hisPsos;
KeyCounts<8> g_hisRoots;
KeyCounts<8> g_hisPasses;  // key: the depth target's PackView (+1, so none is not 0)

// The cameras his records were listed under (engine): camera -> kind in extra.
KeyCounts<16> g_cameras;
bool g_cameraScanned[16] = {};  // the control thread's

// Snapshots of the root CBVs bound for one of his draws: [0] main pass, [1] shadow.
struct Snapshot {
    std::atomic<int> state{0};  // 0 free, 1 writing, 2 ready
    std::atomic<uint64_t> tick{0};
    int count = 0;
    uint32_t param[4] = {};
    uint64_t va[4] = {};
    uint64_t dsv = 0;
    uint8_t bytes[4][256] = {};
};
Snapshot g_snapshots[2];

// ---------------------------------------------------------------- root signatures and PSOs

struct KeySlot {
    std::atomic<uint64_t> key{0};
    std::atomic<uint64_t> a{0};
    std::atomic<uint64_t> b{0};
};

template <uint32_t N>
struct Table {
    KeySlot slots[N];
    std::atomic<uint32_t> full{0};
    static uint32_t Hash(uint64_t k) {
        return static_cast<uint32_t>((k * 0x9E3779B97F4A7C15ull) >> 40) & (N - 1);
    }
    void Put(uint64_t k, uint64_t a, uint64_t b) {
        if (!k) return;
        uint32_t at = Hash(k);
        for (uint32_t i = 0; i < 64; ++i, at = (at + 1) & (N - 1)) {
            KeySlot& s = slots[at];
            uint64_t have = s.key.load(std::memory_order_acquire);
            if (have == 0) {
                if (s.key.compare_exchange_strong(have, k, std::memory_order_acq_rel)) have = k;
            }
            if (have == k) {
                s.a.store(a, std::memory_order_relaxed);
                s.b.store(b, std::memory_order_release);
                return;
            }
        }
        full.fetch_add(1, std::memory_order_relaxed);
    }
    bool Get(uint64_t k, uint64_t* a, uint64_t* b) const {
        if (!k) return false;
        uint32_t at = Hash(k);
        for (uint32_t i = 0; i < 64; ++i, at = (at + 1) & (N - 1)) {
            const KeySlot& s = slots[at];
            const uint64_t have = s.key.load(std::memory_order_acquire);
            if (have == 0) return false;
            if (have == k) {
                *b = s.b.load(std::memory_order_acquire);
                *a = s.a.load(std::memory_order_relaxed);
                return true;
            }
        }
        return false;
    }
};

// Root signature -> (version 8 | params 8 | dwords 8 | parsed 8 | flags << 32, samplers).
Table<4096> g_roots;
// PSO -> (root signature, VS signature id 16 | gs 1 | hs 1 | ds 1 | ms 1 | stream 1 | library 1
// << 16 | dsv format << 32).
Table<32768> g_psos;

uint64_t PackRoot(const slice::RootSigInfo& r) {
    return (r.version & 0xFF) | ((r.params & 0xFF) << 8) | ((std::min(r.dwords, 255u)) << 16) |
           (r.parsed ? 1ull << 24 : 0) | (static_cast<uint64_t>(r.flags) << 32);
}

slice::RootSigInfo UnpackRoot(uint64_t a) {
    slice::RootSigInfo r;
    r.version = a & 0xFF;
    r.params = (a >> 8) & 0xFF;
    r.dwords = (a >> 16) & 0xFF;
    r.parsed = ((a >> 24) & 1) != 0;
    r.flags = static_cast<uint32_t>(a >> 32);
    return r;
}

struct Totals {
    std::atomic<uint32_t> roots{0}, rootsParsed{0}, rootsRoom{0}, rootsDenyGs{0}, rootsHeap{0};
    std::atomic<uint32_t> rootsVersion[4] = {};
    std::atomic<uint32_t> rootsMostDwords{0};
    std::atomic<uint32_t> graphics{0}, stream{0}, libraries{0}, libraryLoads{0};
    std::atomic<uint32_t> vsDxil{0}, vsDxbc{0}, vsNone{0}, withGs{0}, withTess{0}, withMesh{0};
    std::atomic<uint32_t> streamUnknown{0};
};
Totals g_totals;

// Creation time only (never a draw hook): the distinct VS output signatures and root
// signature shapes, for the log and the trace header.
struct SigEntry {
    uint32_t hash = 0;
    std::string text;
    uint32_t psos = 0;
    bool logged = false;
    bool position = false;
};
std::mutex g_sigLock;
std::vector<SigEntry> g_sigs;
struct RootEntry {
    uint64_t packed = 0;
    std::string text;
    uint32_t count = 0;
    bool logged = false;
};
std::vector<RootEntry> g_rootShapes;  // g_sigLock

uint32_t NoteVs(const slice::ShaderInfo& s) {
    const uint32_t hash = slice::Fnv(s.hash, &s.kind, 1) ^ (s.major << 4 | s.minor);
    std::lock_guard guard(g_sigLock);
    for (size_t i = 0; i < g_sigs.size(); ++i) {
        if (g_sigs[i].hash == hash) {
            ++g_sigs[i].psos;
            return static_cast<uint32_t>(i + 1);
        }
    }
    if (g_sigs.size() >= 4000) return 0xFFFF;
    SigEntry e;
    e.hash = hash;
    e.text = slice::DescribeShader(s);
    e.psos = 1;
    e.position = slice::PositionOutput(s) >= 0;
    g_sigs.push_back(std::move(e));
    return static_cast<uint32_t>(g_sigs.size());
}

void NoteRootShape(const slice::RootSigInfo& r) {
    const uint64_t packed = PackRoot(r);
    std::lock_guard guard(g_sigLock);
    for (RootEntry& e : g_rootShapes) {
        if (e.packed == packed) {
            ++e.count;
            return;
        }
    }
    if (g_rootShapes.size() >= 2000) return;
    RootEntry e;
    e.packed = packed;
    e.text = slice::DescribeRootSig(r);
    e.count = 1;
    g_rootShapes.push_back(std::move(e));
}

// ---------------------------------------------------------------- per-thread state

struct SiteTag {
    bool his = false;
    bool drawn = false;
};
thread_local SiteTag t_site;

struct ListState {
    const void* list = nullptr;
    uint64_t pso = 0, root = 0, dsv = 0, dsvView = 0;
    uint64_t va[16] = {};
    uint8_t kind[16] = {};
    uint16_t hisMask = 0;
};
constexpr int kListsPerThread = 8;
thread_local ListState t_lists[kListsPerThread];
thread_local int t_nextList = 0;

ListState& StateOf(const void* list) {
    for (ListState& s : t_lists) {
        if (s.list == list) return s;
    }
    ListState& s = t_lists[t_nextList];
    t_nextList = (t_nextList + 1) % kListsPerThread;
    s = ListState{};
    s.list = list;
    return s;
}

bool Marked() {
    return g_markWho.load(std::memory_order_relaxed) != 0;
}

// ---------------------------------------------------------------- device hooks

using PFN_CreateRootSignature = HRESULT(STDMETHODCALLTYPE*)(ID3D12Device*, UINT, const void*,
                                                            SIZE_T, REFIID, void**);
using PFN_CreateGraphicsPso = HRESULT(STDMETHODCALLTYPE*)(ID3D12Device*,
                                                          const D3D12_GRAPHICS_PIPELINE_STATE_DESC*,
                                                          REFIID, void**);
using PFN_CreatePso = HRESULT(STDMETHODCALLTYPE*)(ID3D12Device2*,
                                                  const D3D12_PIPELINE_STATE_STREAM_DESC*, REFIID,
                                                  void**);
using PFN_CreateLibrary = HRESULT(STDMETHODCALLTYPE*)(ID3D12Device1*, const void*, SIZE_T, REFIID,
                                                      void**);
using PFN_LoadGraphics = HRESULT(STDMETHODCALLTYPE*)(ID3D12PipelineLibrary*, LPCWSTR,
                                                     const D3D12_GRAPHICS_PIPELINE_STATE_DESC*,
                                                     REFIID, void**);
using PFN_LoadPipeline = HRESULT(STDMETHODCALLTYPE*)(ID3D12PipelineLibrary1*, LPCWSTR,
                                                     const D3D12_PIPELINE_STATE_STREAM_DESC*,
                                                     REFIID, void**);

// ID3D12Device slots (tests/slice_selftest.cpp checks them against the SDK).
constexpr size_t kSlotCreateGraphicsPso = slice::slot::kCreateGraphicsPipelineState;
constexpr size_t kSlotCreateRootSignature = slice::slot::kCreateRootSignature;
constexpr size_t kSlotCreatePipelineLibrary = slice::slot::kCreatePipelineLibrary;
constexpr size_t kSlotCreatePipelineState = slice::slot::kCreatePipelineState;
constexpr size_t kSlotLoadGraphicsPipeline = slice::slot::kLoadGraphicsPipeline;
constexpr size_t kSlotLoadPipeline = slice::slot::kLoadPipeline;

VTablePatch g_rootPatch, g_graphicsPatch, g_streamPatch, g_libraryPatch, g_loadPatch,
    g_load1Patch;
PFN_CreateRootSignature g_createRoot = nullptr;
PFN_CreateGraphicsPso g_createGraphics = nullptr;
PFN_CreatePso g_createStream = nullptr;
PFN_CreateLibrary g_createLibrary = nullptr;
PFN_LoadGraphics g_loadGraphics = nullptr;
PFN_LoadPipeline g_loadPipeline = nullptr;
std::atomic<bool> g_libraryHooked{false};
std::mutex g_libraryLock;  // creation time only

bool SafeParseRoot(const void* blob, size_t size, slice::RootSigInfo* out) {
    __try {
        return slice::ParseRootSignature(static_cast<const uint8_t*>(blob), size, out);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Fault("a root signature's blob");
        return false;
    }
}

bool SafeParseShader(const void* code, size_t size, slice::ShaderInfo* out) {
    __try {
        return slice::ParseShader(static_cast<const uint8_t*>(code), size, out);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Fault("a vertex shader's bytecode");
        return false;
    }
}

HRESULT STDMETHODCALLTYPE HookCreateRoot(ID3D12Device* self, UINT mask, const void* blob,
                                         SIZE_T size, REFIID riid, void** out) {
    const HRESULT hr = g_createRoot(self, mask, blob, size, riid, out);
    if (SUCCEEDED(hr) && out && *out && g_on.load(std::memory_order_relaxed)) {
        slice::RootSigInfo r;
        const bool parsed = blob && SafeParseRoot(blob, size, &r);
        g_totals.roots.fetch_add(1, std::memory_order_relaxed);
        if (parsed) {
            g_totals.rootsParsed.fetch_add(1, std::memory_order_relaxed);
            if (slice::RoomForRootCbv(r)) g_totals.rootsRoom.fetch_add(1, std::memory_order_relaxed);
            if (r.flags & slice::kFlagDenyGs) g_totals.rootsDenyGs.fetch_add(1, std::memory_order_relaxed);
            if (r.flags & slice::kFlagHeapIndexed) g_totals.rootsHeap.fetch_add(1, std::memory_order_relaxed);
            g_totals.rootsVersion[std::min(r.version, 3u)].fetch_add(1, std::memory_order_relaxed);
            uint32_t most = g_totals.rootsMostDwords.load(std::memory_order_relaxed);
            while (r.dwords > most &&
                   !g_totals.rootsMostDwords.compare_exchange_weak(most, r.dwords)) {
            }
            NoteRootShape(r);
        }
        g_roots.Put(reinterpret_cast<uint64_t>(*out), PackRoot(r), r.samplers);
    }
    return hr;
}

struct PsoFacts {
    const void* root = nullptr;
    const void* vs = nullptr;
    size_t vsSize = 0;
    bool gs = false, hs = false, ds = false, ms = false;
    uint32_t dsvFormat = 0;
    bool unknownType = false;
};

// A pipeline stream: subobjects of a type word and the type's struct, each aligned to a pointer
// (d3dx12's CD3DX12_PIPELINE_STATE_STREAM_SUBOBJECT). No C++ objects: guarded.
template <typename T>
constexpr size_t Sub() {
    struct alignas(void*) S {
        D3D12_PIPELINE_STATE_SUBOBJECT_TYPE type;
        T inner;
    };
    return sizeof(S);
}
struct SerializedRoot {  // D3D12_SERIALIZED_ROOT_SIGNATURE_DESC (type 29; not in every SDK)
    const void* blob;
    SIZE_T size;
};

size_t SubSize(uint32_t type) {
    switch (type) {
    case 0: return Sub<ID3D12RootSignature*>();
    case 1: case 2: case 3: case 4: case 5: case 6: case 24: case 25:
        return Sub<D3D12_SHADER_BYTECODE>();
    case 7: return Sub<D3D12_STREAM_OUTPUT_DESC>();
    case 8: return Sub<D3D12_BLEND_DESC>();
    case 9: return Sub<UINT>();
    case 10: return Sub<D3D12_RASTERIZER_DESC>();
    case 11: return Sub<D3D12_DEPTH_STENCIL_DESC>();
    case 12: return Sub<D3D12_INPUT_LAYOUT_DESC>();
    case 13: return Sub<D3D12_INDEX_BUFFER_STRIP_CUT_VALUE>();
    case 14: return Sub<D3D12_PRIMITIVE_TOPOLOGY_TYPE>();
    case 15: return Sub<D3D12_RT_FORMAT_ARRAY>();
    case 16: return Sub<DXGI_FORMAT>();
    case 17: return Sub<DXGI_SAMPLE_DESC>();
    case 18: return Sub<UINT>();
    case 19: return Sub<D3D12_CACHED_PIPELINE_STATE>();
    case 20: return Sub<D3D12_PIPELINE_STATE_FLAGS>();
    case 21: return Sub<D3D12_DEPTH_STENCIL_DESC1>();
    case 22: return Sub<D3D12_VIEW_INSTANCING_DESC>();
    case 26: return Sub<D3D12_DEPTH_STENCIL_DESC2>();
    case 27: return Sub<D3D12_RASTERIZER_DESC1>();
    case 28: return Sub<D3D12_RASTERIZER_DESC2>();
    case 29: return Sub<SerializedRoot>();
    default: return 0;
    }
}

bool WalkStream(const D3D12_PIPELINE_STATE_STREAM_DESC* desc, PsoFacts* f) {
    __try {
        const auto* p = static_cast<const uint8_t*>(desc->pPipelineStateSubobjectStream);
        const size_t total = desc->SizeInBytes;
        size_t at = 0;
        while (p && at + sizeof(uint32_t) <= total) {
            uint32_t type = 0;
            std::memcpy(&type, p + at, sizeof(type));
            const size_t step = SubSize(type);
            if (!step || at + step > total) {
                f->unknownType = step == 0;
                break;
            }
            const uint8_t* inner = p + at + sizeof(void*);  // every inner here is pointer-aligned
            switch (type) {
            case 0: {
                ID3D12RootSignature* r = nullptr;
                std::memcpy(&r, inner, sizeof(r));
                f->root = r;
                break;
            }
            case 1: {
                D3D12_SHADER_BYTECODE b{};
                std::memcpy(&b, inner, sizeof(b));
                f->vs = b.pShaderBytecode;
                f->vsSize = b.BytecodeLength;
                break;
            }
            case 3: case 4: case 5: case 25: {
                D3D12_SHADER_BYTECODE b{};
                std::memcpy(&b, inner, sizeof(b));
                if (b.pShaderBytecode && b.BytecodeLength) {
                    if (type == 5) f->gs = true;
                    if (type == 3) f->ds = true;
                    if (type == 4) f->hs = true;
                    if (type == 25) f->ms = true;
                }
                break;
            }
            case 16: {
                DXGI_FORMAT d{};
                std::memcpy(&d, p + at + sizeof(uint32_t), sizeof(d));  // 4-byte inner
                f->dsvFormat = static_cast<uint32_t>(d);
                break;
            }
            default:
                break;
            }
            at += step;
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Fault("a pipeline stream");
        return false;
    }
}

void NotePso(void* pso, const PsoFacts& f, bool stream, bool library) {
    if (!pso || !g_on.load(std::memory_order_relaxed)) return;
    uint32_t sigId = 0;
    if (f.vs && f.vsSize) {
        slice::ShaderInfo s;
        if (SafeParseShader(f.vs, f.vsSize, &s)) {
            (s.kind == slice::Container::Dxil ? g_totals.vsDxil : g_totals.vsDxbc)
                .fetch_add(1, std::memory_order_relaxed);
            sigId = NoteVs(s);
        } else {
            g_totals.vsNone.fetch_add(1, std::memory_order_relaxed);
        }
    } else {
        g_totals.vsNone.fetch_add(1, std::memory_order_relaxed);
    }
    if (f.gs) g_totals.withGs.fetch_add(1, std::memory_order_relaxed);
    if (f.hs || f.ds) g_totals.withTess.fetch_add(1, std::memory_order_relaxed);
    if (f.ms) g_totals.withMesh.fetch_add(1, std::memory_order_relaxed);
    if (f.unknownType) g_totals.streamUnknown.fetch_add(1, std::memory_order_relaxed);
    const uint64_t bits = (sigId & 0xFFFF) | (f.gs ? 1u << 16 : 0) | (f.hs ? 1u << 17 : 0) |
                          (f.ds ? 1u << 18 : 0) | (f.ms ? 1u << 19 : 0) |
                          (stream ? 1u << 20 : 0) | (library ? 1u << 21 : 0) |
                          (static_cast<uint64_t>(f.dsvFormat) << 32);
    g_psos.Put(reinterpret_cast<uint64_t>(pso), reinterpret_cast<uint64_t>(f.root), bits);
}

PsoFacts FactsOf(const D3D12_GRAPHICS_PIPELINE_STATE_DESC* d) {
    PsoFacts f;
    f.root = d->pRootSignature;
    f.vs = d->VS.pShaderBytecode;
    f.vsSize = d->VS.BytecodeLength;
    f.gs = d->GS.pShaderBytecode && d->GS.BytecodeLength;
    f.hs = d->HS.pShaderBytecode && d->HS.BytecodeLength;
    f.ds = d->DS.pShaderBytecode && d->DS.BytecodeLength;
    f.dsvFormat = static_cast<uint32_t>(d->DSVFormat);
    return f;
}

HRESULT STDMETHODCALLTYPE HookCreateGraphics(ID3D12Device* self,
                                             const D3D12_GRAPHICS_PIPELINE_STATE_DESC* desc,
                                             REFIID riid, void** out) {
    const HRESULT hr = g_createGraphics(self, desc, riid, out);
    if (SUCCEEDED(hr) && out && *out && desc) {
        g_totals.graphics.fetch_add(1, std::memory_order_relaxed);
        NotePso(*out, FactsOf(desc), false, false);
    }
    return hr;
}

HRESULT STDMETHODCALLTYPE HookCreateStream(ID3D12Device2* self,
                                           const D3D12_PIPELINE_STATE_STREAM_DESC* desc,
                                           REFIID riid, void** out) {
    const HRESULT hr = g_createStream(self, desc, riid, out);
    if (SUCCEEDED(hr) && out && *out && desc) {
        g_totals.stream.fetch_add(1, std::memory_order_relaxed);
        PsoFacts f;
        if (WalkStream(desc, &f)) NotePso(*out, f, true, false);
    }
    return hr;
}

HRESULT STDMETHODCALLTYPE HookLoadGraphics(ID3D12PipelineLibrary* self, LPCWSTR name,
                                           const D3D12_GRAPHICS_PIPELINE_STATE_DESC* desc,
                                           REFIID riid, void** out) {
    const HRESULT hr = g_loadGraphics(self, name, desc, riid, out);
    if (SUCCEEDED(hr) && out && *out && desc) {
        g_totals.libraryLoads.fetch_add(1, std::memory_order_relaxed);
        NotePso(*out, FactsOf(desc), false, true);
    }
    return hr;
}

HRESULT STDMETHODCALLTYPE HookLoadPipeline(ID3D12PipelineLibrary1* self, LPCWSTR name,
                                           const D3D12_PIPELINE_STATE_STREAM_DESC* desc,
                                           REFIID riid, void** out) {
    const HRESULT hr = g_loadPipeline(self, name, desc, riid, out);
    if (SUCCEEDED(hr) && out && *out && desc) {
        g_totals.libraryLoads.fetch_add(1, std::memory_order_relaxed);
        PsoFacts f;
        if (WalkStream(desc, &f)) NotePso(*out, f, true, true);
    }
    return hr;
}

HRESULT STDMETHODCALLTYPE HookCreateLibrary(ID3D12Device1* self, const void* blob, SIZE_T size,
                                            REFIID riid, void** out) {
    const HRESULT hr = g_createLibrary(self, blob, size, riid, out);
    if (SUCCEEDED(hr) && out && *out) {
        g_totals.libraries.fetch_add(1, std::memory_order_relaxed);
        if (!g_libraryHooked.load(std::memory_order_acquire)) {
            std::lock_guard guard(g_libraryLock);
            if (!g_libraryHooked.load(std::memory_order_relaxed)) {
                auto* unknown = static_cast<IUnknown*>(*out);
                ID3D12PipelineLibrary* library = nullptr;
                if (SUCCEEDED(unknown->QueryInterface(IID_PPV_ARGS(&library))) && library) {
                    void** vtable = *reinterpret_cast<void***>(library);
                    if (g_loadPatch.Install(vtable, kSlotLoadGraphicsPipeline,
                                            reinterpret_cast<void*>(&HookLoadGraphics))) {
                        g_loadGraphics = reinterpret_cast<PFN_LoadGraphics>(g_loadPatch.original());
                    }
                    ID3D12PipelineLibrary1* one = nullptr;
                    if (SUCCEEDED(library->QueryInterface(IID_PPV_ARGS(&one))) && one) {
                        if (*reinterpret_cast<void***>(one) == vtable &&
                            g_load1Patch.Install(vtable, kSlotLoadPipeline,
                                                 reinterpret_cast<void*>(&HookLoadPipeline))) {
                            g_loadPipeline = reinterpret_cast<PFN_LoadPipeline>(g_load1Patch.original());
                        }
                        one->Release();
                    }
                    library->Release();
                }
                g_libraryHooked.store(true, std::memory_order_release);
            }
        }
    }
    return hr;
}

// ---------------------------------------------------------------- the control thread's

uint32_t g_lines = 0;
uint64_t g_lastMark = 0, g_lastSummary = 0, g_lastTotals = 0;
bool g_faultSaid = false;
bool g_noneSaid = false;
uint64_t g_saidPsos[64] = {};
int g_saidPsoCount = 0;
std::string g_lastTotalsText;

bool Line() {
    if (g_lines >= kMostLines) {
        if (g_lines == kMostLines) {
            ++g_lines;
            Log("slice probe: %u lines, quiet now (restart the game for more)", kMostLines);
        }
        return false;
    }
    ++g_lines;
    return true;
}

float DistanceSq(const debugtools::NearFoe& f) {
    return f.dx * f.dx + f.dy * f.dy;
}

void ChooseMark(uint64_t now) {
    uint64_t who = 0;
    const char* why = "";
    float cm = -1.0f;
    const uint64_t hit = g_lastHit.load(std::memory_order_relaxed);
    if (hit && now - g_lastHitTick.load(std::memory_order_relaxed) <= kLastHitMs &&
        debugtools::InWorld(hit)) {
        who = hit;
        why = "the one Jin last hit";
    } else {
        debugtools::NearFoe foes[24];
        debugtools::FoeCount count;
        const int n = debugtools::AllFoesNear(foes, 24, kNearestCm, &count);
        int best = -1;
        for (int i = 0; i < n; ++i) {
            if (foes[i].who && (best < 0 || DistanceSq(foes[i]) < DistanceSq(foes[best]))) best = i;
        }
        if (best >= 0) {
            who = foes[best].who;
            why = "the nearest living enemy";
            cm = std::sqrt(DistanceSq(foes[best]));
        }
    }
    const uint64_t was = g_markWho.load(std::memory_order_relaxed);
    if (who == was) return;
    uint64_t model = 0;
    if (who) ReadValue(who + kModelAt, &model, "the marked enemy's model");
    g_markModel.store(model, std::memory_order_relaxed);
    g_markWho.store(who, std::memory_order_relaxed);
    if (!who) {
        if (!g_noneSaid && Line()) {
            Log("slice probe: nobody marked (no enemy hit in %llu s and none within %.0f m)",
                static_cast<unsigned long long>(kLastHitMs / 1000), kNearestCm / 100.0f);
        }
        g_noneSaid = true;
        return;
    }
    g_noneSaid = false;
    if (Line()) {
        if (cm >= 0.0f) {
            Log("slice probe: marked 0x%llX (model 0x%llX), %s, %.0f cm away",
                static_cast<unsigned long long>(who), static_cast<unsigned long long>(model), why,
                cm);
        } else {
            Log("slice probe: marked 0x%llX (model 0x%llX), %s",
                static_cast<unsigned long long>(who), static_cast<unsigned long long>(model), why);
        }
    }
}

std::string PassesText() {
    std::string text;
    for (int i = 0; i < 8; ++i) {
        const uint64_t key = g_hisPasses.key[i].load(std::memory_order_relaxed);
        if (!key) continue;
        const uint32_t n = g_hisPasses.count[i].exchange(0, std::memory_order_relaxed);
        const drawtrace::View v = drawtrace::UnpackView(key - 1);
        char one[120];
        std::snprintf(one, sizeof(one), "%s%ux%u %s (%s) %u", text.empty() ? "" : ", ", v.width,
                      v.height, drawtrace::FormatName(v.format),
                      slice::PassClassName(slice::ClassifyPass(v.width, v.height, v.format)), n);
        text += one;
    }
    return text.empty() ? std::string("none") : text;
}

std::string SigText(uint32_t id) {
    std::lock_guard guard(g_sigLock);
    if (!id || id > g_sigs.size()) return "VS not read";
    char head[32];
    std::snprintf(head, sizeof(head), "VS #%u: ", id);
    return head + g_sigs[id - 1].text;
}

void LogHisPipelines() {
    for (int i = 0; i < 16; ++i) {
        const uint64_t pso = g_hisPsos.key[i].load(std::memory_order_relaxed);
        if (!pso) continue;
        bool said = false;
        for (int j = 0; j < g_saidPsoCount; ++j) said = said || g_saidPsos[j] == pso;
        if (said) continue;
        if (g_saidPsoCount < 64) g_saidPsos[g_saidPsoCount++] = pso;
        uint64_t root = 0, bits = 0;
        const bool known = g_psos.Get(pso, &root, &bits);
        uint64_t rootInfo = 0, samplers = 0;
        const bool rootKnown = known && g_roots.Get(root, &rootInfo, &samplers);
        const slice::RootSigInfo r = UnpackRoot(rootInfo);
        const std::string rootText = rootKnown ? slice::DescribeRootSig(r) : "not seen made";
        const std::string vs = known ? SigText(static_cast<uint32_t>(bits & 0xFFFF)) : "PSO not seen made";
        if (!Line()) return;
        Log("slice probe: H2/H4 his PSO 0x%llX (%u draws so far%s%s%s): root signature 0x%llX "
            "(%s); %s",
            static_cast<unsigned long long>(pso),
            g_hisPsos.count[i].load(std::memory_order_relaxed),
            known && (bits & (1u << 16)) ? ", has a GS already" : "",
            known && (bits & (3u << 17)) ? ", tessellated" : "",
            known && (bits & (1u << 21)) ? ", from a pipeline library" : "",
            static_cast<unsigned long long>(root), rootText.c_str(), vs.c_str());
    }
}

// The upload buffer of his last block: how the game binds it.
void LogRing() {
    const uint64_t cpu = g_sampleCpu.load(std::memory_order_relaxed);
    if (!cpu) return;
    MEMORY_BASIC_INFORMATION info{};
    const bool queried =
        VirtualQuery(reinterpret_cast<void*>(cpu), &info, sizeof(info)) == sizeof(info);
    const uint64_t gpu = g_sampleGpu.load(std::memory_order_relaxed);
    if (!Line()) return;
    Log("slice probe: H1 his last block: context +0x%X -> cpu 0x%llX (%s, protect 0x%lX%s) -> gpu "
        "0x%llX%s; its buffer gpu 0x%llX size %llu is bound by root CBV %u times (params 0x%X), "
        "root SRV %u (0x%X), root UAV %u; his block bound at params 0x%X; binder calls that "
        "changed neither slot %u",
        g_sampleSlot.load(std::memory_order_relaxed), static_cast<unsigned long long>(cpu),
        queried ? (info.Type == MEM_MAPPED ? "mapped" : info.Type == MEM_PRIVATE ? "private" : "image")
                : "not queried",
        queried ? info.Protect : 0ul,
        queried && (info.Protect & PAGE_WRITECOMBINE) ? " write-combined: an upload heap" : "",
        static_cast<unsigned long long>(gpu),
        gpu ? "" : " (in no upload buffer the mod tracks)",
        static_cast<unsigned long long>(g_ringBase.load(std::memory_order_relaxed)),
        static_cast<unsigned long long>(g_ringSize.load(std::memory_order_relaxed)),
        g_counts.ringCbv.exchange(0), g_counts.ringCbvParams.exchange(0), g_counts.ringSrv.exchange(0),
        g_counts.ringSrvParams.exchange(0), g_counts.ringUav.exchange(0),
        g_counts.hisParams.exchange(0), g_counts.binderSame.exchange(0));
}

void LogMatrices(const char* what, uint64_t where, const uint8_t* bytes, size_t size) {
    slice::FoundMatrix found[6];
    const int n = slice::FindMatrices(bytes, size, found, 6);
    if (!Line()) return;
    Log("slice probe: H3 %s 0x%llX: %d matrices in its first %zu bytes", what,
        static_cast<unsigned long long>(where), n, size);
    for (int i = 0; i < n; ++i) {
        if (!Line()) return;
        const std::string text = slice::DescribeMatrix(found[i]);
        Log("slice probe: H3   %s", text.c_str());
    }
}

void ScanCameras(uint64_t mainCamera) {
    static uint8_t bytes[kCameraBytes];
    for (int i = 0; i < 16; ++i) {
        const uint64_t camera = g_cameras.key[i].load(std::memory_order_relaxed);
        if (!camera || g_cameraScanned[i]) continue;
        g_cameraScanned[i] = true;
        const int32_t kind = static_cast<int32_t>(g_cameras.extra[i].load(std::memory_order_relaxed));
        if (!ReadRaw(camera, bytes, sizeof(bytes), "a camera object")) return;
        char what[96];
        std::snprintf(what, sizeof(what), "engine camera (kind %d%s, his records %u)", kind,
                      camera == mainCamera ? ", the main camera" : kind == 1 ? ", shadow" : "",
                      g_cameras.count[i].load(std::memory_order_relaxed));
        LogMatrices(what, camera, bytes, sizeof(bytes));
    }
}

void LogSnapshots() {
    for (int s = 0; s < 2; ++s) {
        Snapshot& snap = g_snapshots[s];
        if (snap.state.load(std::memory_order_acquire) != 2) continue;
        const drawtrace::View v = drawtrace::UnpackView(snap.dsv);
        for (int i = 0; i < snap.count; ++i) {
            char what[128];
            std::snprintf(what, sizeof(what), "his %s-pass draw (%ux%u): root CBV param %u",
                          s ? "shadow" : "main", v.width, v.height, snap.param[i]);
            LogMatrices(what, snap.va[i], snap.bytes[i], sizeof(snap.bytes[i]));
        }
        if (!snap.count && Line()) {
            Log("slice probe: H3 his %s-pass draw (%ux%u): no root CBV in a tracked upload buffer",
                s ? "shadow" : "main", v.width, v.height);
        }
        snap.state.store(0, std::memory_order_release);
    }
}

void LogNewShapes() {
    std::vector<std::string> lines;
    {
        std::lock_guard guard(g_sigLock);
        for (size_t i = 0; i < g_rootShapes.size() && lines.size() < 6; ++i) {
            RootEntry& e = g_rootShapes[i];
            if (e.logged) continue;
            e.logged = true;
            lines.push_back("H2 root signature shape: " + e.text);
        }
        for (size_t i = 0; i < g_sigs.size() && lines.size() < 12; ++i) {
            SigEntry& e = g_sigs[i];
            if (e.logged || i >= 200) continue;
            e.logged = true;
            char head[40];
            std::snprintf(head, sizeof(head), "H4 VS #%zu: ", i + 1);
            lines.push_back(head + e.text + (e.position ? "" : " (NO SV_Position)"));
        }
    }
    for (const std::string& l : lines) {
        if (!Line()) return;
        Log("slice probe: %s", l.c_str());
    }
}

void LogTotals() {
    char text[700];
    const Totals& t = g_totals;
    std::snprintf(
        text, sizeof(text),
        "H2 root signatures: %u made, %u parsed (v1.0 %u, v1.1 %u, v1.2 %u), most %u of 64 DWORDs, "
        "one more root CBV fits in %u, GS denied in %u, heap directly indexed in %u; H4 pipelines: "
        "CreateGraphicsPipelineState %u, CreatePipelineState %u (unknown subobjects %u), "
        "pipeline libraries %u (loads %u); VS DXIL %u, DXBC %u, none or unread %u; with a GS "
        "%u, tessellation %u, mesh shaders %u; %zu VS output signatures",
        t.roots.load(), t.rootsParsed.load(), t.rootsVersion[1].load(), t.rootsVersion[2].load(),
        t.rootsVersion[3].load(), t.rootsMostDwords.load(), t.rootsRoom.load(),
        t.rootsDenyGs.load(), t.rootsHeap.load(), t.graphics.load(), t.stream.load(),
        t.streamUnknown.load(), t.libraries.load(), t.libraryLoads.load(), t.vsDxil.load(),
        t.vsDxbc.load(), t.vsNone.load(), t.withGs.load(), t.withTess.load(), t.withMesh.load(),
        [] {
            std::lock_guard guard(g_sigLock);
            return g_sigs.size();
        }());
    if (g_lastTotalsText == text) return;
    g_lastTotalsText = text;
    if (Line()) Log("slice probe: %s", text);
}

void Summary(uint64_t mainCamera) {
    slice::Tally t;
    Counts& c = g_counts;
    t.sites = c.sites.exchange(0);
    t.sitesDrawn = c.sitesDrawn.exchange(0);
    t.binder = c.binder.exchange(0);
    t.blocksMapped = c.blocksMapped.exchange(0);
    t.blocksUnmapped = c.blocksUnmapped.exchange(0);
    t.boundExact = c.boundExact.exchange(0);
    t.boundInside = c.boundInside.exchange(0);
    t.drawsByAddress = c.byAddress.exchange(0);
    t.drawsByTag = c.byTag.exchange(0);
    t.drawsBoth = c.both.exchange(0);
    t.addressSameThread = c.sameThread.exchange(0);
    t.main = c.main.exchange(0);
    t.shadow = c.shadow.exchange(0);
    t.other = c.other.exchange(0);
    const uint32_t who = c.ownerWho.exchange(0), model = c.ownerModel.exchange(0);
    const uint32_t em = c.engineMain.exchange(0), es = c.engineShadow.exchange(0),
                   eo = c.engineOther.exchange(0);
    const uint32_t k0 = c.kinds[0].exchange(0), k1 = c.kinds[1].exchange(0),
                   k2 = c.kinds[2].exchange(0);
    const std::string passes = PassesText();
    if (!Marked() && !t.sites) return;
    const std::string tally = slice::DescribeTally(t);
    if (Line()) {
        Log("slice probe: H1 (2 s) %s", tally.c_str());
    }
    if (Line()) {
        Log("slice probe: H1 his owner word matched the person %u, his model %u; engine passes: "
            "main %u, shadow %u, other %u; his D3D12 draws by call: Draw %u, DrawIndexed %u, "
            "ExecuteIndirect %u; by depth target: %s",
            who, model, em, es, eo, k0, k1, k2, passes.c_str());
    }
    LogRing();
    LogHisPipelines();
    ScanCameras(mainCamera);
    LogSnapshots();
}

}  // namespace

// ---------------------------------------------------------------- public

void Init(const std::wstring& dir) {
    g_dir = dir;
    bool there = false;
    const std::string text = switches::SwitchText(dir, L"slice.txt", &there);
    if (!there) return;
    bool later = false, unknown = false;
    const slice::Mode mode = slice::ParseMode(text, &later, &unknown);
    if (mode == slice::Mode::Off) {
        Log("slice probe: slice.txt says off");
        return;
    }
    g_wanted = true;
    g_on.store(true, std::memory_order_relaxed);
    Log("slice probe: ON (slice.txt, read-only, stage 0 of docs/MESH-SLICING.md): the draw "
        "trace's hooks and the device's root-signature and pipeline hooks will be installed; "
        "nothing on screen changes%s%s",
        later ? "; `on`/`fixed` are stage 1's, not built: the probe only" : "",
        unknown ? "; a word of slice.txt NOT understood" : "");
}

bool Wanted() {
    return g_wanted;
}

bool Probing() {
    return g_on.load(std::memory_order_relaxed);
}

void HookDevice(ID3D12Device* device) {
    if (!g_wanted || !device) return;
    static bool patched = false;
    if (patched) return;
    patched = true;
    void** vtable = *reinterpret_cast<void***>(device);
    if (g_rootPatch.Install(vtable, kSlotCreateRootSignature,
                            reinterpret_cast<void*>(&HookCreateRoot))) {
        g_createRoot = reinterpret_cast<PFN_CreateRootSignature>(g_rootPatch.original());
    }
    if (g_graphicsPatch.Install(vtable, kSlotCreateGraphicsPso,
                                reinterpret_cast<void*>(&HookCreateGraphics))) {
        g_createGraphics = reinterpret_cast<PFN_CreateGraphicsPso>(g_graphicsPatch.original());
    }
    // The newer methods only where the device is that interface with this same vtable.
    ID3D12Device1* one = nullptr;
    if (SUCCEEDED(device->QueryInterface(IID_PPV_ARGS(&one))) && one) {
        if (*reinterpret_cast<void***>(one) == vtable &&
            g_libraryPatch.Install(vtable, kSlotCreatePipelineLibrary,
                                   reinterpret_cast<void*>(&HookCreateLibrary))) {
            g_createLibrary = reinterpret_cast<PFN_CreateLibrary>(g_libraryPatch.original());
        }
        one->Release();
    }
    ID3D12Device2* two = nullptr;
    if (SUCCEEDED(device->QueryInterface(IID_PPV_ARGS(&two))) && two) {
        if (*reinterpret_cast<void***>(two) == vtable &&
            g_streamPatch.Install(vtable, kSlotCreatePipelineState,
                                  reinterpret_cast<void*>(&HookCreateStream))) {
            g_createStream = reinterpret_cast<PFN_CreatePso>(g_streamPatch.original());
        }
        two->Release();
    }
    Log("slice probe: device hooks: CreateRootSignature %s, CreateGraphicsPipelineState %s, "
        "CreatePipelineLibrary %s, CreatePipelineState %s",
        g_rootPatch.installed() ? "yes" : "NO", g_graphicsPatch.installed() ? "yes" : "NO",
        g_libraryPatch.installed() ? "yes" : "no", g_streamPatch.installed() ? "yes" : "no");
}

void NoteUpload(uint64_t gpu, uint64_t size, const void* cpu) {
    if (!g_wanted || !gpu || !size || !cpu) return;
    const uint32_t i = g_rangeCount.fetch_add(1, std::memory_order_relaxed);
    if (i >= kMostRanges) return;
    g_ranges[i].gpu.store(gpu, std::memory_order_relaxed);
    g_ranges[i].size.store(size, std::memory_order_relaxed);
    g_ranges[i].cpu.store(reinterpret_cast<uint64_t>(cpu), std::memory_order_release);
}

void OnPresent() {
    if (g_wanted) g_present.fetch_add(1, std::memory_order_relaxed);
}

void OnReset(const void* list, const void* pso) {
    if (!Probing()) return;
    ListState& s = StateOf(list);
    s = ListState{};
    s.list = list;
    s.pso = reinterpret_cast<uint64_t>(pso);
}

void OnRootSignature(const void* list, const void* rootSignature) {
    if (!Probing()) return;
    ListState& s = StateOf(list);
    s.root = reinterpret_cast<uint64_t>(rootSignature);
    std::memset(s.va, 0, sizeof(s.va));
    std::memset(s.kind, 0, sizeof(s.kind));
    s.hisMask = 0;
}

void OnRootArgument(const void* list, RootKind kind, uint32_t param, uint64_t value) {
    if (!Probing()) return;
    ListState& s = StateOf(list);
    if (param < 16) {
        s.va[param] = value;
        s.kind[param] = kind;
        s.hisMask &= static_cast<uint16_t>(~(1u << param));
    }
    if (!Marked() || (kind != kRootCbv && kind != kRootSrv && kind != kRootUav)) return;
    const uint64_t base = g_ringBase.load(std::memory_order_relaxed);
    if (base && value >= base && value < base + g_ringSize.load(std::memory_order_relaxed)) {
        const uint32_t bit = param < 32 ? 1u << param : 0;
        if (kind == kRootCbv) {
            g_counts.ringCbv.fetch_add(1, std::memory_order_relaxed);
            g_counts.ringCbvParams.fetch_or(bit, std::memory_order_relaxed);
        } else if (kind == kRootSrv) {
            g_counts.ringSrv.fetch_add(1, std::memory_order_relaxed);
            g_counts.ringSrvParams.fetch_or(bit, std::memory_order_relaxed);
        } else {
            g_counts.ringUav.fetch_add(1, std::memory_order_relaxed);
        }
    }
    if (kind == kRootUav) return;
    const int his = HisBlock(value);
    if (!his) return;
    (his == 1 ? g_counts.boundExact : g_counts.boundInside).fetch_add(1, std::memory_order_relaxed);
    if (param < 16) {
        s.hisMask |= static_cast<uint16_t>(1u << param);
        g_counts.hisParams.fetch_or(1u << param, std::memory_order_relaxed);
    }
}

void OnPipeline(const void* list, const void* pso) {
    if (!Probing()) return;
    StateOf(list).pso = reinterpret_cast<uint64_t>(pso);
}

void OnTargets(const void* list, uint64_t dsvResource, uint64_t dsvPackedView) {
    if (!Probing()) return;
    ListState& s = StateOf(list);
    s.dsv = dsvResource;
    s.dsvView = dsvResource ? dsvPackedView : 0;
}

namespace {

void TakeSnapshot(const ListState& s, int which) {
    Snapshot& snap = g_snapshots[which];
    const uint64_t now = GetTickCount64();
    if (snap.state.load(std::memory_order_relaxed) != 0 ||
        now - snap.tick.load(std::memory_order_relaxed) < kSnapshotMs) {
        return;
    }
    int expected = 0;
    if (!snap.state.compare_exchange_strong(expected, 1, std::memory_order_acquire)) return;
    snap.tick.store(now, std::memory_order_relaxed);
    snap.count = 0;
    snap.dsv = s.dsvView;
    for (uint32_t p = 0; p < 16 && snap.count < 4; ++p) {
        if (s.kind[p] != kRootCbv || !s.va[p]) continue;
        uint64_t cpu = 0;
        if (!GpuToCpu(s.va[p], &cpu)) continue;
        if (!ReadRaw(cpu, snap.bytes[snap.count], sizeof(snap.bytes[0]), "an upload buffer")) break;
        snap.param[snap.count] = p;
        snap.va[snap.count] = s.va[p];
        ++snap.count;
    }
    snap.state.store(2, std::memory_order_release);
}

}  // namespace

uint32_t OnDraw(const void* list, int kind) {
    if (!Probing()) return 0;
    const bool tag = t_site.his;
    if (tag && !t_site.drawn) {
        t_site.drawn = true;
        g_counts.sitesDrawn.fetch_add(1, std::memory_order_relaxed);
    }
    if (!Marked()) return 0;
    const ListState& s = StateOf(list);
    const bool address = s.hisMask != 0;
    if (!address && !tag) return 0;
    if (address) g_counts.byAddress.fetch_add(1, std::memory_order_relaxed);
    if (tag) g_counts.byTag.fetch_add(1, std::memory_order_relaxed);
    if (address && tag) {
        g_counts.both.fetch_add(1, std::memory_order_relaxed);
        g_counts.sameThread.fetch_add(1, std::memory_order_relaxed);
    }
    // Where his draws are: by address when found that way, else by the tag.
    const drawtrace::View v = drawtrace::UnpackView(s.dsvView);
    const slice::PassClass pass = slice::ClassifyPass(v.width, v.height, v.format);
    (pass == slice::PassClass::Main     ? g_counts.main
     : pass == slice::PassClass::Shadow ? g_counts.shadow
                                        : g_counts.other)
        .fetch_add(1, std::memory_order_relaxed);
    g_counts.kinds[kind < 0 || kind > 2 ? 0 : kind].fetch_add(1, std::memory_order_relaxed);
    g_hisPasses.Add(s.dsvView + 1);
    g_hisPsos.Add(s.pso);
    g_hisRoots.Add(s.root);
    if (address && (pass == slice::PassClass::Main || pass == slice::PassClass::Shadow)) {
        TakeSnapshot(s, pass == slice::PassClass::Shadow ? 1 : 0);
    }
    uint32_t param = 0;
    while (param < 16 && !(s.hisMask & (1u << param))) ++param;
    return (address ? 1u : 0u) | (tag ? 2u : 0u) | (param << 8);
}

void OnSite(int site, uintptr_t record, uintptr_t listSlot, uintptr_t mainCameraAt) {
    (void)site;
    t_site.his = false;
    t_site.drawn = false;
    if (!Probing() || !Marked()) return;
    uintptr_t binding = 0;
    uint64_t owner = 0;
    if (!ReadValue(record + headwear::kRecordBinding, &binding, "a draw record") ||
        !ReadValue(binding + headwear::kBindingOwner, &owner, "a draw record's binding")) {
        return;
    }
    const uint64_t who = g_markWho.load(std::memory_order_relaxed);
    const uint64_t model = g_markModel.load(std::memory_order_relaxed);
    const bool byWho = owner == who;
    const bool byModel = model && owner == model;
    if (!byWho && !byModel) return;
    t_site.his = true;
    g_counts.sites.fetch_add(1, std::memory_order_relaxed);
    (byWho ? g_counts.ownerWho : g_counts.ownerModel).fetch_add(1, std::memory_order_relaxed);
    uintptr_t list = 0;
    uint64_t camera = 0, mainCamera = 0;
    int32_t kind = 0;
    if (ReadValue(listSlot, &list, "a draw list's slot") && list &&
        ReadValue(list, &camera, "a draw list") && camera) {
        ReadValue(camera + headwear::kCameraKind, &kind, "a draw list's camera");
    }
    if (mainCameraAt) ReadValue(mainCameraAt, &mainCamera, "the main camera");
    const headwear::Pass pass = headwear::PassOf(camera, mainCamera, kind, false);
    (pass == headwear::Pass::Main     ? g_counts.engineMain
     : pass == headwear::Pass::Shadow ? g_counts.engineShadow
                                      : g_counts.engineOther)
        .fetch_add(1, std::memory_order_relaxed);
    g_cameras.Add(camera, static_cast<uint32_t>(kind));
}

bool HisBinding(uintptr_t binding) {
    if (!Probing() || !Marked() || !binding) return false;
    uint64_t owner = 0;
    if (!ReadValue(binding + headwear::kBindingOwner, &owner, "the binder's binding")) return false;
    const uint64_t model = g_markModel.load(std::memory_order_relaxed);
    return owner == g_markWho.load(std::memory_order_relaxed) || (model && owner == model);
}

void BinderBefore(uintptr_t context, uint64_t before[2]) {
    before[0] = before[1] = 0;
    if (!context) return;
    ReadValue(context + kContextBlockA, &before[0], "the binder's context");
    ReadValue(context + kContextBlockB, &before[1], "the binder's context");
}

void BinderAfter(uintptr_t context, const uint64_t before[2]) {
    if (!Probing() || !context) return;
    uint64_t after[2] = {};
    ReadValue(context + kContextBlockA, &after[0], "the binder's context");
    ReadValue(context + kContextBlockB, &after[1], "the binder's context");
    g_counts.binder.fetch_add(1, std::memory_order_relaxed);
    int which = after[0] != before[0] ? 0 : after[1] != before[1] ? 1 : -1;
    if (which < 0) {
        g_counts.binderSame.fetch_add(1, std::memory_order_relaxed);
        which = after[0] ? 0 : 1;
    }
    const uint64_t cpu = after[which];
    if (!cpu) return;
    uint64_t gpu = 0;
    uint32_t range = 0;
    if (CpuToGpu(cpu, &gpu, &range)) {
        g_counts.blocksMapped.fetch_add(1, std::memory_order_relaxed);
        NoteBlock(gpu);
        g_ringBase.store(g_ranges[range].gpu.load(std::memory_order_relaxed), std::memory_order_relaxed);
        g_ringSize.store(g_ranges[range].size.load(std::memory_order_relaxed), std::memory_order_relaxed);
        g_sampleRange.store(range, std::memory_order_relaxed);
    } else {
        g_counts.blocksUnmapped.fetch_add(1, std::memory_order_relaxed);
    }
    g_sampleCpu.store(cpu, std::memory_order_relaxed);
    g_sampleGpu.store(gpu, std::memory_order_relaxed);
    g_sampleSlot.store(which ? kContextBlockB : kContextBlockA, std::memory_order_relaxed);
}

void NoteHit(uintptr_t target) {
    if (!g_wanted || !target) return;
    g_lastHit.store(target, std::memory_order_relaxed);
    g_lastHitTick.store(GetTickCount64(), std::memory_order_relaxed);
}

void Poll(uintptr_t mainCameraAt) {
    if (!g_wanted) return;
    const char* fault = g_faultWhere.load(std::memory_order_relaxed);
    if (fault && !g_faultSaid) {
        g_faultSaid = true;
        Log("slice probe: OFF until restart: a guarded read faulted in %s (nothing was written; "
            "the game's calls go on unchanged)",
            fault);
    }
    if (!Probing()) return;
    const uint64_t now = GetTickCount64();
    if (now - g_lastMark >= kMarkMs) {
        g_lastMark = now;
        ChooseMark(now);
    }
    LogNewShapes();
    if (now - g_lastTotals >= kTotalsMs) {
        g_lastTotals = now;
        LogTotals();
    }
    if (now - g_lastSummary >= kSummaryMs) {
        g_lastSummary = now;
        uint64_t mainCamera = 0;
        if (mainCameraAt) ReadValue(mainCameraAt, &mainCamera, "the main camera");
        Summary(mainCamera);
    }
}

std::string TraceHeader() {
    if (!g_wanted) return std::string();
    std::string text = "## slice probe: root signature shapes (count: shape)\n";
    std::lock_guard guard(g_sigLock);
    for (const RootEntry& e : g_rootShapes) {
        char head[24];
        std::snprintf(head, sizeof(head), "%u: ", e.count);
        text += head + e.text + "\n";
    }
    text += "\n## slice probe: vertex shader output signatures (#id, PSOs: signature)\n";
    for (size_t i = 0; i < g_sigs.size(); ++i) {
        char head[40];
        std::snprintf(head, sizeof(head), "#%zu, %u: ", i + 1, g_sigs[i].psos);
        text += head + g_sigs[i].text + "\n";
    }
    return text + "\n";
}

}  // namespace tsv::sliceprobe
