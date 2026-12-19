#include "game/GrassTouchGame.h"

#include <windows.h>

#include <d3d12.h>

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>
#include <utility>

#include "common/Log.h"
#include "core/PerfHook.h"
#include "feature/Feature.h"
#include "game/RigMapGame.h"  // WornJoint: his joint numbers on the heroine's rig

namespace tsv::grasstouch {
namespace {

// --- The game's places (build v1053.9.1110.1020; docs/GRASS-TOUCH.md) ------------------------------

constexpr uintptr_t kLocalHero = 0x34DBC30;  // the player (StandoffWatch.h)
constexpr uintptr_t kPalette = 0x278;        // world joints: joint i at entry i + 1 (DeathProbe.h)
constexpr uintptr_t kPaletteStride = 0x40;

// The displacement maps' object: two render targets (one a tick, by the frame counter's lowest
// bit), the map's centre in the world, and the block of constants the grass's shader reads.
constexpr uintptr_t kMaps = 0x181AF30;
constexpr uintptr_t kFrameCounter = 0x1A06750;  // the tick adds 1 to it (SyncStereo.h)
constexpr uintptr_t kTargets = 0x18, kTargetSize = 0x628, kColour = 0x28;
constexpr uintptr_t kCentre = 0xC80;
// The object's first floats: the map's scale; the push away from the camera (scale, exponent,
// reach in cm, the height's share below and above the camera).
constexpr int kTuning = 6;
// A texture's record and its D3D12 resource, as the game's own clear (+0x4FA690) reads them.
constexpr uintptr_t kRecord = 0x18, kPoolIndex = 0x38, kPoolCopy = 0x3C, kOwnHolder = 0x20,
                    kResource = 0x8;
constexpr uintptr_t kPools = 0x149CD38, kPoolCopies = 0x149CEA8;

struct Code {
    const char* what;
    uintptr_t offset;
    uint8_t bytes[80];
    size_t size;
};

// The pass that clears the map and then draws the displacement particles into it: its begin
// (+0x60EF20, of one argument, the device context, kept in rdi) is first in the render passes'
// table (+0x1222BE0) and runs in each render. Hooked right after its call of the clear, where
// the particles are still to come.
constexpr uintptr_t kCleared = 0x60EFF0;
constexpr Code kCodes[] = {
    {"the map's pass", 0x60EF20,
     {0x48, 0x89, 0x5C, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x8B, 0xF9, 0x0F, 0x29,
      0x74, 0x24, 0x20},
     18},
    // mov rdx, rdi; mov r9d, [rsp + 0x40]; call the clear; then kCleared: mov rbx, [rsp + 0x48].
    {"after its clear", 0x60EFE3, {0x48, 0x8B, 0xD7, 0x44, 0x8B, 0x4C, 0x24, 0x40, 0xE8, 0xD0, 0xE3, 0xEC,
      0xFF, 0x48, 0x8B, 0x5C, 0x24, 0x48, 0x33, 0xC0}, 20},
    // lea rcx, [the maps' object]; call +0xAB9F30: the bytes hold the object's address.
    {"its target", 0x60EFA0,
     {0x48, 0x8D, 0x0D, 0x89, 0xBF, 0x20, 0x01, 0xE8, 0x84, 0xAF, 0x4A, 0x00}, 12},
    // [frame counter] & 1, times 0x628, plus 0x18.
    {"which map", 0xAB9F30,
     {0x8B, 0x05, 0x1A, 0xC8, 0xF4, 0x00, 0x83, 0xE0, 0x01, 0x48, 0x69, 0xC0, 0x28, 0x06, 0x00,
      0x00, 0x48, 0x83, 0xC0, 0x18, 0x48, 0x03, 0xC1, 0xC3},
     24},
    // The texture's record to its D3D12 resource (kPools and kPoolCopies are in the bytes).
    {"its resource", 0x4FA6F0,
     {0x48, 0x8B, 0x43, 0x18, 0x48, 0x63, 0x48, 0x38, 0x85, 0xC9, 0x78, 0x28, 0x83, 0x3D, 0xA5,
      0x27, 0xFA, 0x00, 0x00, 0x74, 0x05, 0x8B, 0x50, 0x3C, 0xEB, 0x02, 0x33, 0xD2, 0x48, 0x8B,
      0x05, 0x25, 0x26, 0xFA, 0x00, 0x48, 0x8D, 0x0C, 0x49, 0x48, 0x63, 0xD2, 0x48, 0x8B, 0x0C,
      0xC8, 0x48, 0x8B, 0x04, 0xD1, 0xEB, 0x04, 0x48, 0x8B, 0x40, 0x20, 0x8B, 0x4B, 0x0C, 0x0F,
      0x57, 0xC0, 0x48, 0x8B, 0x70, 0x08},
     66},
    // The clear: list = [[context]], its vtable's +0x180 (ClearRenderTargetView).
    {"the game's clear", 0x4FA7D4,
     {0x48, 0x8B, 0x08, 0x48, 0xC7, 0x44, 0x24, 0x20, 0x00, 0x00, 0x00, 0x00, 0x48, 0x8B, 0x01,
      0xFF, 0x90, 0x80, 0x01, 0x00, 0x00},
     21},
    // The shader's block: the centre read at +0xC80, the block kept at +0xCA0.
    {"the shader's block", 0xABA080,
     {0x0F, 0x10, 0x87, 0x80, 0x0C, 0x00, 0x00, 0x48, 0x89, 0x87, 0xA0, 0x0C, 0x00, 0x00}, 14},
    // The grass's draw binds that block (+0x181BBD0 is the object's +0xCA0).
    {"the grass's read of it", 0x79A9E8, {0x48, 0x8B, 0x15, 0xE1, 0x11, 0x08, 0x01}, 7},
};

constexpr uint64_t kLogMs = 10000;
constexpr uint64_t kProbeMs = 5000;      // `probe`: the shapes logged this often
constexpr uint64_t kProofMs = 10000;     // `probe`: the map read back this often
constexpr uint64_t kProofWaitMs = 1000;  // the copy's frames are over on the GPU by then
constexpr uint32_t kProofAfter = 120;    // the first proof: after this many written passes
constexpr uint64_t kBladeFreshMs = 250;
constexpr UINT kRtvs = 16;

// --- Guarded reads (no C++ objects in the functions with __try) -----------------------------------

bool Read(uintptr_t address, void* out, size_t size) {
    if (address < 0x10000) return false;
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

template <typename T>
bool ReadValue(uintptr_t address, T* out) {
    return Read(address, out, sizeof(T));
}

bool SameCode(uintptr_t base, const Code& code) {
    uint8_t got[sizeof(code.bytes)] = {};
    return Read(base + code.offset, got, code.size) && std::memcmp(got, code.bytes, code.size) == 0;
}

// --- State ----------------------------------------------------------------------------------------

std::atomic<uintptr_t> g_base{0};
std::atomic<bool> g_ready{false};
SafetyHookMid g_passHook;

enum class Miss : int { kNone, kNoContext, kNoTarget, kNoResource, kNotTheMap, kOffCorner, kNoRtv,
                        kFault, kCount };

const char* MissName(Miss miss) {
    switch (miss) {
        case Miss::kNoContext: return "no command list";
        case Miss::kNoTarget: return "no target";
        case Miss::kNoResource: return "no resource";
        case Miss::kNotTheMap: return "not the 256x256 R16G16_FLOAT map";
        case Miss::kOffCorner: return "the map's centre is not on a corner of its cells";
        case Miss::kNoRtv: return "no view of it";
        case Miss::kFault: return "a fault";
        default: return "none";
    }
}

struct PassWindow {
    uint32_t passes = 0, written = 0, empty = 0;
    uint64_t cells = 0;
    int peak = 0;
    float strongest = 0.0f;
    uint32_t missed[static_cast<int>(Miss::kCount)] = {};
};

// Between the threads: the settings (the control thread), the cells (the game's thread writes
// them, the render's passes read them), and what the passes did for the 10 s line.
std::mutex g_lock;
Settings g_settings;
Cells g_cells;              // the newest, from the last tick
Cells g_drawn;              // the ones of the frame being rendered: the same for both eyes
uint32_t g_drawnFrame = 0;  // the frame counter they were taken for
bool g_drawnSet = false;
PassWindow g_passes;
bool g_missTold[static_cast<int>(Miss::kCount)] = {};

// The game's thread only.
struct Blade {
    V3 hilt, tip;
    uint64_t at = 0;
};
Blade g_blades[2];
Grid g_grass;  // what the grass holds
std::chrono::steady_clock::time_point g_lastTick;
bool g_ticked = false;
uint64_t g_logAt = 0, g_probeAt = 0;
uint32_t g_ticks = 0;
uint32_t g_pushed[kPartCount] = {};  // ticks each part pushed

// --- The shapes (the game's thread) ---------------------------------------------------------------

bool Joint(uintptr_t palette, int32_t joint, float m[16]) {
    if (joint < kRootJoint || joint > kMostJoint) return false;
    // His joint numbers on the worn rig (the heroine's, mapped: RigMapGame.h; his own: the same).
    if (joint >= 0) joint = rigmap::WornJoint(joint);
    if (joint < kRootJoint) return false;
    if (!Read(palette + static_cast<uintptr_t>(joint + 1) * kPaletteStride, m, sizeof(float) * 16)) {
        return false;
    }
    for (int i = 0; i < 16; ++i) {
        if (!std::isfinite(m[i])) return false;
    }
    return true;
}

V3 Translation(const float m[16]) { return {m[12], m[13], m[14]}; }

// The arms' joints; the fingertip 2 cm past the middle finger's last joint, along the hand.
ArmJoints ReadArms(uintptr_t palette) {
    ArmJoints j;
    for (int side = 0; side < 2; ++side) {
        float e[16], w[16], t[16];
        if (!Joint(palette, kForearm[side], e) || !Joint(palette, kWrist[side], w) ||
            !Joint(palette, kMiddleTip[side], t)) {
            continue;
        }
        j.elbow[side] = Translation(e);
        j.wrist[side] = Translation(w);
        const V3 last = Translation(t);
        const V3 along = Sub(last, j.wrist[side]);
        const float len = Length(along);
        j.tip[side] = len > 1e-3f ? Add(last, Mul(along, kTipBeyond / len)) : last;
        j.known[side] = true;
    }
    return j;
}

struct Shapes {
    bool known = false;  // the player and the joints were read
    V3 root;
    int count = 0;
    Capsule shape[kPartCount];
};

Shapes ReadShapes(uintptr_t base, const Settings& s, uint64_t now) {
    Shapes out;
    uintptr_t jin = 0, palette = 0;
    float root[16];
    if (!ReadValue(base + kLocalHero, &jin) || jin < 0x10000 ||
        !ReadValue(jin + kPalette, &palette) || palette < 0x10000 ||
        !Joint(palette, kRootJoint, root)) {
        return out;
    }
    out.known = true;
    out.root = Translation(root);
    if (s.body) {
        out.shape[out.count++] = BodyCapsule(out.root, {root[0], root[1], root[2]}, s.bodyRadius);
    }
    if (s.hands) {
        out.count += ArmCapsules(ReadArms(palette), out.root, s.handRadius, out.shape + out.count,
                                 kPartCount - out.count);
    }
    for (int k = 0; s.blade && k < 2; ++k) {
        const Blade& b = g_blades[k];
        if (!b.at || now - b.at > kBladeFreshMs) continue;
        if (BladeCapsule(kBlade + k, b.hilt, b.tip, out.root, s.bladeRadius,
                         &out.shape[out.count])) {
            ++out.count;
        }
    }
    return out;
}

void LogShapes(const Shapes& shapes, const Settings& s, const Cells& cells) {
    if (!shapes.known) {
        Log("%s: probe: the player's joints not read", kName);
        return;
    }
    for (int i = 0; i < shapes.count; ++i) {
        const Capsule& c = shapes.shape[i];
        const float a = c.a.z - shapes.root.z, b = c.b.z - shapes.root.z;
        Log("%s: probe: %s: (%.0f, %.0f) to (%.0f, %.0f) cm from the player, %.0f to %.0f cm above "
            "the ground, radius %.0f, pushes %.0f%% to %.0f%%",
            kName, PartName(c.part), c.a.x - shapes.root.x, c.a.y - shapes.root.y,
            c.b.x - shapes.root.x, c.b.y - shapes.root.y, a, b, c.radius,
            100.0f * (c.gated ? Weight(a, s.low) : 1.0f), 100.0f * (c.gated ? Weight(b, s.low) : 1.0f));
    }
    const Push close = ReadAt(cells, shapes.root.x + 50.0f, shapes.root.y);
    const Push away = ReadAt(cells, shapes.root.x + 100.0f, shapes.root.y);
    Log("%s: probe: the player at (%.0f, %.0f, %.0f); %d cell(s) pushed; a blade of grass 50 cm to the "
        "world's +x reads (%.2f, %.2f), 100 cm (%.2f, %.2f)",
        kName, shapes.root.x, shapes.root.y, shapes.root.z, cells.count, close.x, close.y, away.x,
        away.y);
}

// --- The map (the render's thread) ----------------------------------------------------------------

struct MapNow {
    ID3D12GraphicsCommandList* list = nullptr;
    ID3D12Resource* map = nullptr;
    float cx = 0.0f, cy = 0.0f;
    float tuning[kTuning] = {};
};

// The context's open command list and this frame's map, as the game's clear finds them.
Miss FindMap(uintptr_t base, uintptr_t context, MapNow* out) {
    __try {
        const auto word = [](uintptr_t at) { return *reinterpret_cast<const uintptr_t*>(at); };
        const auto number = [](uintptr_t at) { return *reinterpret_cast<const int32_t*>(at); };
        const uintptr_t holder = context ? word(context) : 0;
        out->list = holder ? reinterpret_cast<ID3D12GraphicsCommandList*>(word(holder)) : nullptr;
        if (!out->list) return Miss::kNoContext;
        const uintptr_t maps = base + kMaps;
        const uintptr_t which = static_cast<uintptr_t>(number(base + kFrameCounter) & 1);
        const uintptr_t record = word(maps + kTargets + which * kTargetSize + kColour + kRecord);
        if (!record) return Miss::kNoTarget;
        const int32_t index = number(record + kPoolIndex);
        uintptr_t texture = 0;
        if (index >= 0) {
            const int32_t copy = number(base + kPoolCopies) ? number(record + kPoolCopy) : 0;
            const uintptr_t pools = word(base + kPools);
            const uintptr_t pool = pools ? word(pools + static_cast<uintptr_t>(index) * 24) : 0;
            texture = pool ? word(pool + static_cast<uintptr_t>(copy) * 8) : 0;
        } else {
            texture = word(record + kOwnHolder);
        }
        out->map = texture ? reinterpret_cast<ID3D12Resource*>(word(texture + kResource)) : nullptr;
        if (!out->map) return Miss::kNoResource;
        const D3D12_RESOURCE_DESC desc = out->map->GetDesc();
        if (desc.Dimension != D3D12_RESOURCE_DIMENSION_TEXTURE2D || desc.Width != kMapCells ||
            desc.Height != static_cast<UINT>(kMapCells) || desc.SampleDesc.Count != 1 ||
            (desc.Format != DXGI_FORMAT_R16G16_FLOAT && desc.Format != DXGI_FORMAT_R16G16_TYPELESS)) {
            return Miss::kNotTheMap;
        }
        const float* centre = reinterpret_cast<const float*>(maps + kCentre);
        out->cx = centre[0];
        out->cy = centre[1];
        std::memcpy(out->tuning, reinterpret_cast<const void*>(maps), sizeof(out->tuning));
        return OnCellCorner(out->cx, out->cy) ? Miss::kNone : Miss::kOffCorner;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return Miss::kFault;
    }
}

// The view of the map the clears are given: a small heap of the mod's own. The CPU reads a slot
// as the clear is recorded, so it is free again at once.
std::mutex g_viewLock;
ID3D12Device* g_device = nullptr;
ID3D12DescriptorHeap* g_heap = nullptr;
UINT g_step = 0, g_next = 0;

bool ViewOf(ID3D12Resource* map, D3D12_CPU_DESCRIPTOR_HANDLE* out) {
    std::lock_guard lock(g_viewLock);
    if (!g_heap) {
        if (!g_device && FAILED(map->GetDevice(IID_PPV_ARGS(&g_device)))) return false;
        D3D12_DESCRIPTOR_HEAP_DESC desc{};
        desc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
        desc.NumDescriptors = kRtvs;
        if (FAILED(g_device->CreateDescriptorHeap(&desc, IID_PPV_ARGS(&g_heap)))) return false;
        g_step = g_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    }
    D3D12_CPU_DESCRIPTOR_HANDLE at = g_heap->GetCPUDescriptorHandleForHeapStart();
    at.ptr += static_cast<SIZE_T>(g_next) * g_step;
    g_next = (g_next + 1) % kRtvs;
    D3D12_RENDER_TARGET_VIEW_DESC view{};
    view.Format = DXGI_FORMAT_R16G16_FLOAT;
    view.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;
    g_device->CreateRenderTargetView(map, &view, at);
    *out = at;
    return true;
}

// Each pushed cell is one texel, cleared to its push. The game has just cleared the whole map on
// this list, so it is a render target here; a clear binds nothing, so the game's state stays.
int WriteCells(const MapNow& map, D3D12_CPU_DESCRIPTOR_HANDLE view, const Cells& cells) {
    int n = 0;
    for (int i = 0; i < cells.count; ++i) {
        int column = 0, row = 0;
        if (!Texel(cells.cell[i].x, cells.cell[i].y, map.cx, map.cy, &column, &row)) continue;
        const float push[4] = {cells.cell[i].push.x, cells.cell[i].push.y, 0.0f, 0.0f};
        const D3D12_RECT at{column, row, column + 1, row + 1};
        map.list->ClearRenderTargetView(view, push, 1, &at);
        ++n;
    }
    return n;
}

// The proof: the map copied to a buffer right after the cells were written, and read a second
// later. Once by itself, then every 10 s with `probe`.
struct Copy {
    ID3D12Resource* buffer = nullptr;
    bool pending = false;
    uint64_t at = 0;
    Cells cells;
    float cx = 0.0f, cy = 0.0f;
};
std::mutex g_copyLock;
Copy g_copy;
std::atomic<uint32_t> g_writtenPasses{0};
std::atomic<uint64_t> g_proofAt{0};  // when the last copy was asked; 0: none yet
int g_proofs = 0;                    // g_copyLock
constexpr UINT kPitch = kMapCells * 4;  // 1024: a multiple of 256, as a copy needs

void CopyMap(const MapNow& map, const Cells& cells, uint64_t now) {
    std::lock_guard lock(g_copyLock);
    if (g_copy.pending) return;
    if (!g_copy.buffer) {
        D3D12_HEAP_PROPERTIES heap{};
        heap.Type = D3D12_HEAP_TYPE_READBACK;
        D3D12_RESOURCE_DESC desc{};
        desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        desc.Width = static_cast<UINT64>(kPitch) * kMapCells;
        desc.Height = 1;
        desc.DepthOrArraySize = 1;
        desc.MipLevels = 1;
        desc.SampleDesc.Count = 1;
        desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        const HRESULT hr = g_device->CreateCommittedResource(
            &heap, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
            IID_PPV_ARGS(&g_copy.buffer));
        if (FAILED(hr)) {
            Log("%s: PROOF not possible: no buffer to read the map back (0x%08lX)", kName,
                static_cast<unsigned long>(hr));
            g_proofAt.store(now);
            return;
        }
    }
    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition.pResource = map.map;
    barrier.Transition.Subresource = 0;
    barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
    barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE;
    map.list->ResourceBarrier(1, &barrier);
    D3D12_TEXTURE_COPY_LOCATION to{}, from{};
    to.pResource = g_copy.buffer;
    to.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    to.PlacedFootprint.Footprint = {DXGI_FORMAT_R16G16_FLOAT, static_cast<UINT>(kMapCells),
                                    static_cast<UINT>(kMapCells), 1, kPitch};
    from.pResource = map.map;
    from.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    map.list->CopyTextureRegion(&to, 0, 0, 0, &from, nullptr);
    std::swap(barrier.Transition.StateBefore, barrier.Transition.StateAfter);
    map.list->ResourceBarrier(1, &barrier);
    g_copy.cells = cells;
    g_copy.cx = map.cx;
    g_copy.cy = map.cy;
    g_copy.at = now;
    g_copy.pending = true;
    g_proofAt.store(now);
}

// The game's thread: a copy old enough is read and compared.
void ReadProof(uint64_t now) {
    std::lock_guard lock(g_copyLock);
    if (!g_copy.pending || now - g_copy.at < kProofWaitMs) return;
    g_copy.pending = false;
    void* data = nullptr;
    const D3D12_RANGE all{0, static_cast<SIZE_T>(kPitch) * kMapCells};
    if (FAILED(g_copy.buffer->Map(0, &all, &data)) || !data) {
        Log("%s: PROOF not possible: the copy could not be read", kName);
        return;
    }
    const Proof p = Compare(g_copy.cells, g_copy.cx, g_copy.cy, static_cast<const uint16_t*>(data));
    const D3D12_RANGE none{0, 0};
    g_copy.buffer->Unmap(0, &none);
    Log("%s: PROOF %d: the game's displacement map read back from the GPU: %s: %d of %d cell(s) hold "
        "the mod's push (worst difference %.3f, strongest push %.2f), %d other cell(s) not 0 (read "
        "before the game adds its own particles); centre (%.0f, %.0f). This proves the map, not the "
        "look: whether the grass bends is for the headset",
        kName, ++g_proofs, p.written > 0 && p.held == p.written ? "WRITTEN" : "NOT as written", p.held,
        p.written, p.worst, p.strongest, p.strangers, g_copy.cx, g_copy.cy);
}

void NoteMiss(Miss why) {
    const int k = static_cast<int>(why);
    bool first = false;
    {
        std::lock_guard lock(g_lock);
        ++g_passes.missed[k];
        first = !g_missTold[k];
        g_missTold[k] = true;
    }
    if (first) Log("%s: the map NOT written: %s", kName, MissName(why));
}

// After the game's own clear of the map, on its command list, in each render.
void AfterClear(uintptr_t context) {
    const uintptr_t base = g_base.load(std::memory_order_relaxed);
    uint32_t frame = 0;
    if (!base || !g_ready.load(std::memory_order_relaxed) || !ReadValue(base + kFrameCounter, &frame)) {
        return;
    }
    Cells cells;
    bool probe = false;
    {
        std::lock_guard lock(g_lock);
        ++g_passes.passes;
        if (!g_settings.on) return;
        probe = g_settings.probe;
        // Both eyes' renders of a tick get the same cells, whatever the game's thread wrote since.
        if (!g_drawnSet || frame != g_drawnFrame) {
            g_drawn = g_cells;
            g_drawnFrame = frame;
            g_drawnSet = true;
        }
        if (g_drawn.count == 0) {
            ++g_passes.empty;
            return;
        }
        cells = g_drawn;
    }
    MapNow map;
    Miss miss = FindMap(base, context, &map);
    D3D12_CPU_DESCRIPTOR_HANDLE view{};
    if (miss == Miss::kNone && !ViewOf(map.map, &view)) miss = Miss::kNoRtv;
    if (miss != Miss::kNone) {
        NoteMiss(miss);
        return;
    }
    const int n = WriteCells(map, view, cells);
    float strongest = 0.0f;
    for (int i = 0; i < cells.count; ++i) strongest = std::fmax(strongest, Size(cells.cell[i].push));
    {
        std::lock_guard lock(g_lock);
        ++g_passes.written;
        g_passes.cells += static_cast<uint64_t>(n);
        if (n > g_passes.peak) g_passes.peak = n;
        if (strongest > g_passes.strongest) g_passes.strongest = strongest;
    }
    const uint32_t passes = g_writtenPasses.fetch_add(1) + 1;
    if (passes == 1) {
        Log("%s: the game's displacement map found, first cells written: 256x256 R16G16_FLOAT, 39 cm a "
            "cell, centre (%.0f, %.0f), %d cell(s); the game's own: map scale %.2f; push away from the "
            "camera: scale %.2f, exponent %.2f, to %.0f cm, height x%.2f below it and x%.2f above",
            kName, map.cx, map.cy, n, map.tuning[0], map.tuning[1], map.tuning[2], map.tuning[3],
            map.tuning[4], map.tuning[5]);
    }
    const uint64_t now = GetTickCount64(), proof = g_proofAt.load();
    if (proof == 0 ? passes >= kProofAfter : (probe && now - proof >= kProofMs)) {
        CopyMap(map, cells, now);
    }
}

void OnCleared(safetyhook::Context& ctx) { AfterClear(ctx.rdi); }

// --- The 10 s line --------------------------------------------------------------------------------

void LogWindow(uint64_t now, const Settings& s) {
    if (!g_logAt) g_logAt = now;
    if (now - g_logAt < kLogMs) return;
    g_logAt = now;
    PassWindow w;
    {
        std::lock_guard lock(g_lock);
        w = g_passes;
        g_passes = PassWindow{};
    }
    const float ticks = g_ticks ? static_cast<float>(g_ticks) : 1.0f;
    const auto share = [&](int part) { return 100.0f * static_cast<float>(g_pushed[part]) / ticks; };
    std::string missed;
    for (int k = 1; k < static_cast<int>(Miss::kCount); ++k) {
        if (!w.missed[k]) continue;
        missed += (missed.empty() ? "; NOT written: " : ", ") + std::to_string(w.missed[k]) + " (" +
                  MissName(static_cast<Miss>(k)) + ")";
    }
    Log("%s: last 10 s: %s%u tick(s), %u map pass(es) (%.2f a tick), %u written with %.1f cell(s) on "
        "average (most %d, strongest push %.2f), %u with nothing to push%s; pushing: body %.0f%%, "
        "forearms %.0f%%/%.0f%%, hands %.0f%%/%.0f%%, blades %.0f%%/%.0f%% of the ticks",
        kName, s.on ? "" : "off; ", g_ticks, w.passes, static_cast<float>(w.passes) / ticks, w.written,
        w.written ? static_cast<double>(w.cells) / w.written : 0.0, w.peak, w.strongest, w.empty,
        missed.c_str(), share(kBody), share(kLeftForearm), share(kRightForearm), share(kLeftHand),
        share(kRightHand), share(kBlade), share(kSecondBlade));
    g_ticks = 0;
    for (uint32_t& p : g_pushed) p = 0;
}

}  // namespace

void Install(uintptr_t base) {
    g_base.store(base, std::memory_order_relaxed);
    bool ready = true;
    std::string found;
    for (const Code& c : kCodes) {
        const bool same = SameCode(base, c);
        ready = ready && same;
        char one[96];
        std::snprintf(one, sizeof(one), "%s%s +0x%llX %s", found.empty() ? "" : ", ", c.what,
                      static_cast<unsigned long long>(c.offset), same ? "found" : "NOT found");
        found += one;
    }
    if (ready) {
        g_passHook = safetyhook::create_mid(
            reinterpret_cast<void*>(base + kCleared),
            TSV_PERF_MID(OnCleared, "GrassTouchGame: the map's cells"));
    }
    const bool hooked = static_cast<bool>(g_passHook);
    g_ready.store(ready && hooked);
    Log("%s: the code of the game's displacement map %s (%s)%s", kName,
        ready ? "found" : "NOT found (another build?): off", found.c_str(),
        !ready   ? ""
        : hooked ? "; its pass hooked. That alone moves no grass: see `first cells written`, `PROOF` "
                   "and the 10 s line"
                 : "; its pass could NOT be hooked: off");
}

void Remove() {
    g_ready.store(false);
    g_passHook = {};
    // The heap and the buffer stay until the process ends: a list the GPU still runs may use them.
}

void SetSettings(bool exists, const std::string& text) {
    const Settings s = Parse(text, exists);
    static bool told = false;
    {
        std::lock_guard lock(g_lock);
        if (told && Same(g_settings, s)) return;
        g_settings = s;
    }
    told = true;
    char low[64];
    if (s.low > 0.0f) {
        std::snprintf(low, sizeof(low), "below %.0f cm above the ground", s.low);
    } else {
        std::snprintf(low, sizeof(low), "at any height (low off)");
    }
    Log("%s: grass_touch.txt %s: %s%s%s; body %s (radius %.0f cm), hands and forearms %s (radius %.0f "
        "cm), blades %s (radius %.0f cm), both pushing %s; strength %.2f%s",
        kName, exists ? "there" : "not there (on by default)", s.on ? "ON" : "off",
        s.probe ? ", PROBE (the shapes and the map read back are logged)" : "",
        s.test ? ", TEST (all the grass within 3 m laid one way)" : "", s.body ? "on" : "off",
        s.bodyRadius, s.hands ? "on" : "off", s.handRadius, s.blade ? "on" : "off", s.bladeRadius, low,
        s.strength, s.effects ? "; `effect` is no longer used (the map is written directly)" : "");
}

void NoteBlade(int which, const float hilt[3], const float tip[3]) {
    if (which < 0 || which > 1 || !hilt || !tip) return;
    g_blades[which].hilt = {hilt[0], hilt[1], hilt[2]};
    g_blades[which].tip = {tip[0], tip[1], tip[2]};
    g_blades[which].at = GetTickCount64();
}

void GameTick() {
    const uintptr_t base = g_base.load(std::memory_order_relaxed);
    if (!base || !g_ready.load(std::memory_order_relaxed)) return;
    Settings s;
    {
        std::lock_guard lock(g_lock);
        s = g_settings;
    }
    const uint64_t now = GetTickCount64();
    const auto clock = std::chrono::steady_clock::now();
    const float dt = g_ticked ? std::chrono::duration<float>(clock - g_lastTick).count() : kStale;
    g_lastTick = clock;
    g_ticked = true;
    ++g_ticks;
    Cells cells;
    if (s.on) {
        const Shapes shapes = ReadShapes(base, s, now);
        if (shapes.known) {
            Grid want = WindowAt(shapes.root);
            if (s.test) {
                TestDisc(shapes.root, want);
            } else {
                for (int i = 0; i < shapes.count; ++i) {
                    const Capsule& c = shapes.shape[i];
                    if (AddShape(c, shapes.root.z, s.low, s.strength, want) > 0.0f) ++g_pushed[c.part];
                }
                Limit(want);
            }
            Settle(g_grass, want, dt);
            cells = Written(g_grass);
        } else {
            g_grass = Grid{};
        }
        if (s.probe && now - g_probeAt >= kProbeMs) {
            g_probeAt = now;
            LogShapes(shapes, s, cells);
        }
    } else {
        g_grass = Grid{};
    }
    {
        std::lock_guard lock(g_lock);
        g_cells = cells;
    }
    ReadProof(now);
    LogWindow(now, s);
}

// The feature table's row (docs/FEATURE-BASE.md P4): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "grasstouch"; }
    // The body's, the arms' and the blades' pushes for this tick's renders.
    void OnBlend(const feature::BlendCtx&) override {
        grasstouch::GameTick();
    }
    // The map's code, checked and logged, and its pass hooked.
    bool Install(const feature::InstallCtx& c) override {
        grasstouch::Install(c.base);
        return true;
    }
    void Remove() override {
        grasstouch::Remove();
    }
    // The control thread's reads of this feature's files (P7), at its points (Features.cpp
    // `.reads`), moved from the hub as they were.
    void ReadSwitch(const feature::SwitchView& v) override {
        // grass_touch.txt: the player's body, arms and blades push the grass and the bushes aside
        // through the game's displacement map (GrassTouchGame.h, docs/GRASS-TOUCH.md). A
        // development switch: on with no file, "off" in it turns it off.
        {
            switches::Stream file(v.Dir(), L"grass_touch.txt");
            const bool exists = static_cast<bool>(file);
            std::string text;
            if (exists) {
                text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
                if (text.size() > 4096) {
                    text.resize(4096);
                }
            }
            grasstouch::SetSettings(exists, text);
        }
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::grasstouch
