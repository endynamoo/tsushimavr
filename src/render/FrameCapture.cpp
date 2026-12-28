#include "render/FrameCapture.h"
#include "render/FsrFrameGenGame.h"
#include "render/GameFrameGenGame.h"  // game-fg

#include <windows.h>
#include <d3d12.h>
#include <wrl/client.h>

#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>
#include <string>

#include "common/Log.h"
#include "game/CameraMath.h"
#include "platform/CrashGuard.h"
#include "platform/FrameTimeMeter.h"
#include "render/ControllerOverlay.h"
#include "render/ControllerPainter.h"
#include "render/GadgetMesh.h"
#include "render/HudSplit.h"
#include "render/CaptureRecovery.h"  // fix/ui-window-handoff
#include "render/UiCapture.h"  // vr-ui-capture
#include "render/UiCaptureRules.h"
#include "render/HudSplitRules.h"
#include "render/HudTint.h"
#include "render/GameDepthCopy.h"
#include "render/HeadsetResolutionGame.h"
#include "render/MainDepth.h"
#include "render/PoseTrace.h"
#include "render/Bolt.h"
#include "render/Flame.h"
#include "render/Paper.h"
#include "render/Realm.h"
#include "render/Sparks.h"

namespace tsv::capture {
namespace {

using Microsoft::WRL::ComPtr;

struct Slot {
    ComPtr<ID3D12Resource> texture;
    // render/HudSplit.h: the UI target before and after the UI pass, made when first needed
    ComPtr<ID3D12Resource> beforeUi;
    ComPtr<ID3D12Resource> afterUi;
    // The clean world: `texture` is the image from before the UI pass itself, so beforeUi is not
    // written (nor made) and the HUD reads `texture` in its place. Set with the image.
    bool beforeIsImage = false;
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> list;
    uint64_t fenceValue = 0;  // 0 = holds no image
    bool recording = false;   // Submit is recording into it (outside the lock)
    Frame frame;
    ComPtr<ID3D12Resource> strip;  // trace only: readback of the image centre
    uint64_t stripFence = 0;       // fence value of an unread strip, 0 = none
    gamedepth::DepthCopy depth;    // native stereo: the game's main depth of this image
    // The hit tint guard (render/HudTint.h): rows of beforeUi and afterUi, read back.
    ComPtr<ID3D12Resource> tintRows;
    uint64_t tintFence = 0;  // fence value of unread rows, 0 = none
    uint64_t tintFrame = 0;  // the image's presentFrame, for the log
    UINT tintWidth = 0;
    UINT tintPitch = 0;
    bool tintBgra = false;
};

// The most points one reading takes (hudtint::kRows rows of at most kTintColumns).
constexpr int kTintColumns = 512;
constexpr int kTintMost = hudtint::kRows * kTintColumns;

struct State {
    std::mutex mutex;
    ComPtr<ID3D12CommandQueue> queue;
    ComPtr<ID3D12Fence> fence;
    uint64_t lastValue = 0;
    Slot slots[kSlots];
    int held[2] = {-1, -1};  // owned by the XR thread until its next Acquire
    Stats stats;
    recovery::Failures failures;  // fix/ui-window-handoff: the failed recordings, for the log

    // The sparks in the window.
    sparks::Painter painter;
    ID3D12Device* painterDevice = nullptr;  // only to compare
    DXGI_FORMAT painterFormat = DXGI_FORMAT_UNKNOWN;
    bool painterReady = false;
    ComPtr<ID3D12DescriptorHeap> targets;  // one, written again for each image
    // The torso gadgets' meshes in the window too (with the sparks' switch).
    gadgetmesh::Painter meshes;
    DXGI_FORMAT meshesFormat = DXGI_FORMAT_UNKNOWN;
    bool meshesReady = false;
    // Chi-Homura's own fire in the window too (with the sparks' switch).
    flame::Painter flames;
    DXGI_FORMAT flamesFormat = DXGI_FORMAT_UNKNOWN;
    bool flamesReady = false;
    // Gofu's paper talismans in the window too (with the sparks' switch: recordings).
    paper::Painter papers;
    DXGI_FORMAT papersFormat = DXGI_FORMAT_UNKNOWN;
    bool papersReady = false;
    // Ikazuchi's lightning in the window too (with the sparks' switch: recordings).
    bolt::Painter bolts;
    DXGI_FORMAT boltsFormat = DXGI_FORMAT_UNKNOWN;
    bool boltsReady = false;
    // Kanashibari's Shura realm in the window too (with the sparks' switch: recordings).
    realm::Painter realms;
    DXGI_FORMAT realmsFormat = DXGI_FORMAT_UNKNOWN;
    bool realmsReady = false;
    // The controller overlay (controller_overlay.txt), in the window only.
    controlleroverlay::Painter controllers;
    DXGI_FORMAT controllersFormat = DXGI_FORMAT_UNKNOWN;
    bool controllersReady = false;
    // The hit tint guard (render/HudTint.h): what the rows said, held; and room for one reading.
    hudtint::Guard tint;
    bool tintLogged = false;  // the episode's start was logged (its end is then logged too)
    // A red image under the HUD (HudTint.h Survey), for the log: when it was last logged.
    bool redLogged = false;
    uint64_t redLog = 0;
    bool neutralUi = false;  // the last image's frame.neutralUi, for that line
    hudtint::Sample tintSamples[kTintMost];
    bool tintUse[kTintMost];
};

std::atomic<bool> g_windowSparks{false};
std::atomic<bool> g_eyeTag{false};
std::atomic<bool> g_windowPaintersAllowed{false};  // AllowWindowPainters
std::atomic<bool> g_controllerOverlay{false};
// The XR thread's last reading of the controllers (ControllerOverlay.h Pack), and when.
std::atomic<uint64_t> g_controllerInputs{0};
std::atomic<uint64_t> g_controllerInputsTick{0};
constexpr uint64_t kControllerInputsFreshMs = 250;

// Deliberately leaked: D3D objects must not be released from DllMain.
State& GetState() {
    static State* state = new State;
    return *state;
}

bool LogOnce(bool* logged, const char* message, HRESULT hr) {
    if (!*logged) {
        *logged = true;
        Log("capture: %s (0x%08X)", message, static_cast<unsigned>(hr));
    }
    return false;
}

// Values on the shared fence are only ordered within one queue, so let the old
// queue drain before another one starts signalling. Happens on swapchain
// recreation, never per frame.
bool UseQueue(State& s, ID3D12Device* device, ID3D12CommandQueue* queue) {
    if (s.queue.Get() == queue) {
        return true;
    }
    if (s.fence && s.fence->GetCompletedValue() < s.lastValue) {
        if (HANDLE event = CreateEventW(nullptr, FALSE, FALSE, nullptr)) {
            s.fence->SetEventOnCompletion(s.lastValue, event);
            WaitForSingleObject(event, 500);
            CloseHandle(event);
        }
        if (s.fence->GetCompletedValue() < s.lastValue) {
            crash::CheckDevice(device, S_OK, "the capture copy");
            return false;  // still busy: try again on the next frame
        }
    }
    if (!s.fence) {
        static bool logged = false;
        const HRESULT hr =
            device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&s.fence));
        if (FAILED(hr)) {
            return LogOnce(&logged, "fence creation failed", hr);
        }
    }
    s.queue = queue;
    Log("capture: using present queue %p type=%d", static_cast<void*>(queue),
        static_cast<int>(queue->GetDesc().Type));
    return true;
}

// The slot is free here (copy finished, not held, not recent), so replacing its
// texture on a resolution change cannot pull it from under the GPU or XR thread.
bool PrepareSlot(Slot& slot, ID3D12Device* device, const D3D12_RESOURCE_DESC& source) {
    static bool loggedList = false;
    static bool loggedTexture = false;
    HRESULT hr = S_OK;
    if (!slot.allocator) {
        hr = device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,
                                            IID_PPV_ARGS(&slot.allocator));
        if (FAILED(hr)) {
            return LogOnce(&loggedList, "command allocator creation failed", hr);
        }
    }
    if (!slot.list) {
        hr = device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, slot.allocator.Get(),
                                       nullptr, IID_PPV_ARGS(&slot.list));
        if (FAILED(hr)) {
            return LogOnce(&loggedList, "command list creation failed", hr);
        }
        // fix/ui-window-handoff: a list left open can never have its allocator reset again.
        hr = slot.list->Close();
        if (FAILED(hr)) {
            slot.list.Reset();
            slot.allocator.Reset();
            return LogOnce(&loggedList, "a new command list could not be closed", hr);
        }
    }
    if (slot.texture) {
        const D3D12_RESOURCE_DESC have = slot.texture->GetDesc();
        if (have.Width == source.Width && have.Height == source.Height &&
            have.Format == source.Format) {
            return true;
        }
        slot.texture.Reset();
        slot.beforeUi.Reset();
        slot.afterUi.Reset();
    }
    slot.fenceValue = 0;

    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    desc.Width = source.Width;
    desc.Height = source.Height;
    desc.DepthOrArraySize = 1;
    desc.MipLevels = 1;
    desc.Format = source.Format;
    desc.SampleDesc = {1, 0};
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_DEFAULT;
    hr = device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
                                         D3D12_RESOURCE_STATE_COMMON, nullptr,
                                         IID_PPV_ARGS(&slot.texture));
    if (FAILED(hr)) {
        return LogOnce(&loggedTexture, "texture creation failed", hr);
    }
    Log("capture: slot texture %llux%u format=%d", static_cast<unsigned long long>(source.Width),
        source.Height, static_cast<int>(source.Format));
    return true;
}

constexpr UINT kStripPitch = trace::kStripWidth * 4;  // already 256-byte aligned
static_assert(kStripPitch % D3D12_TEXTURE_DATA_PITCH_ALIGNMENT == 0);

// Records the copy of the image's centre strip. The backbuffer must be in
// COPY_SOURCE. Only 8-bit RGBA/BGRA is decoded; green is byte 1 in both.
bool RecordStrip(Slot& slot, ID3D12Device* device, ID3D12Resource* backbuffer,
                 const D3D12_RESOURCE_DESC& source) {
    if (source.Width < trace::kStripWidth || source.Height < trace::kStripHeight ||
        (source.Format != DXGI_FORMAT_R8G8B8A8_UNORM &&
         source.Format != DXGI_FORMAT_B8G8R8A8_UNORM)) {
        return false;
    }
    if (!slot.strip) {
        D3D12_HEAP_PROPERTIES heap{};
        heap.Type = D3D12_HEAP_TYPE_READBACK;
        D3D12_RESOURCE_DESC desc{};
        desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        desc.Width = static_cast<UINT64>(kStripPitch) * trace::kStripHeight;
        desc.Height = 1;
        desc.DepthOrArraySize = 1;
        desc.MipLevels = 1;
        desc.SampleDesc = {1, 0};
        desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        if (FAILED(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
                                                   D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                                   IID_PPV_ARGS(&slot.strip)))) {
            return false;
        }
    }
    D3D12_TEXTURE_COPY_LOCATION to{};
    to.pResource = slot.strip.Get();
    to.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    to.PlacedFootprint.Footprint = {source.Format, trace::kStripWidth, trace::kStripHeight, 1,
                                    kStripPitch};
    D3D12_TEXTURE_COPY_LOCATION from{};
    from.pResource = backbuffer;
    from.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    const UINT left = (static_cast<UINT>(source.Width) - trace::kStripWidth) / 2;
    const UINT top = (source.Height - trace::kStripHeight) / 2;
    const D3D12_BOX box{left, top, 0, left + trace::kStripWidth, top + trace::kStripHeight, 1};
    slot.list->CopyTextureRegion(&to, 0, 0, 0, &from, &box);
    return true;
}

void ReadStrips(State& s, uint64_t completed) {
    for (Slot& slot : s.slots) {
        if (!slot.stripFence || slot.stripFence > completed) {
            continue;
        }
        const uint64_t sequence = slot.stripFence;
        slot.stripFence = 0;
        void* mapped = nullptr;
        if (FAILED(slot.strip->Map(0, nullptr, &mapped)) || !mapped) {
            continue;
        }
        uint16_t columns[trace::kStripWidth]{};
        for (UINT y = 0; y < trace::kStripHeight; ++y) {
            const uint8_t* row = static_cast<const uint8_t*>(mapped) + y * kStripPitch;
            for (UINT x = 0; x < trace::kStripWidth; ++x) {
                columns[x] = static_cast<uint16_t>(columns[x] + row[x * 4 + 1]);
            }
        }
        const D3D12_RANGE nothingWritten{0, 0};
        slot.strip->Unmap(0, &nothingWritten);
        trace::Strip(sequence, columns);
    }
}

D3D12_RESOURCE_BARRIER Transition(ID3D12Resource* resource, D3D12_RESOURCE_STATES before,
                                  D3D12_RESOURCE_STATES after) {
    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition.pResource = resource;
    barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    barrier.Transition.StateBefore = before;
    barrier.Transition.StateAfter = after;
    return barrier;
}

// The hit tint guard (render/HudTint.h): hudtint::kRows rows of the image from before the UI pass
// (`beforeUi`) and of the slot's copy from after it (both in COMMON, left there) into the slot's
// readback buffer, read a few images later by ReadTints. False when they cannot be read (another
// format, sizes that differ).
bool RecordTintRows(Slot& slot, ID3D12Device* device, ID3D12GraphicsCommandList* list,
                    ID3D12Resource* beforeUi) {
    if (!beforeUi || !slot.afterUi) return false;
    const D3D12_RESOURCE_DESC after = slot.afterUi->GetDesc();
    const D3D12_RESOURCE_DESC before = beforeUi->GetDesc();
    bool bgra = false;
    if (!hudtint::Readable(static_cast<uint32_t>(after.Format), &bgra) || after.Width < 256 ||
        after.Height < 64 || after.Width > 16384 || before.Width != after.Width ||
        before.Height != after.Height || before.Format != after.Format) {
        return false;
    }
    const UINT width = static_cast<UINT>(after.Width);
    // Each row at a placed footprint: its offset 512-aligned, its pitch 256-aligned.
    const UINT align = D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT;
    const UINT pitch = (width * 4 + align - 1) / align * align;
    const UINT64 size = static_cast<UINT64>(pitch) * 2 * hudtint::kRows;
    if (slot.tintRows && slot.tintRows->GetDesc().Width < size) slot.tintRows.Reset();
    if (!slot.tintRows) {
        D3D12_HEAP_PROPERTIES heap{};
        heap.Type = D3D12_HEAP_TYPE_READBACK;
        D3D12_RESOURCE_DESC desc{};
        desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        desc.Width = size;
        desc.Height = 1;
        desc.DepthOrArraySize = 1;
        desc.MipLevels = 1;
        desc.SampleDesc = {1, 0};
        desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        if (FAILED(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
                                                   D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                                   IID_PPV_ARGS(&slot.tintRows)))) {
            static bool logged = false;
            slot.tintRows.Reset();
            return LogOnce(&logged, "the hit tint guard's readback failed", E_FAIL);
        }
    }
    ID3D12Resource* const images[2] = {beforeUi, slot.afterUi.Get()};
    const D3D12_RESOURCE_BARRIER in[2] = {
        Transition(images[0], D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_COPY_SOURCE),
        Transition(images[1], D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_COPY_SOURCE)};
    list->ResourceBarrier(2, in);
    for (int k = 0; k < 2; ++k) {
        for (int i = 0; i < hudtint::kRows; ++i) {
            D3D12_TEXTURE_COPY_LOCATION to{};
            to.pResource = slot.tintRows.Get();
            to.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
            to.PlacedFootprint.Offset = static_cast<UINT64>(pitch) * (k * hudtint::kRows + i);
            to.PlacedFootprint.Footprint = {after.Format, width, 1, 1, pitch};
            D3D12_TEXTURE_COPY_LOCATION from{};
            from.pResource = images[k];
            from.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
            const UINT y = hudtint::RowY(i, after.Height);
            const D3D12_BOX box{0, y, 0, width, y + 1, 1};
            list->CopyTextureRegion(&to, 0, 0, 0, &from, &box);
        }
    }
    const D3D12_RESOURCE_BARRIER out[2] = {
        Transition(images[0], D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_COMMON),
        Transition(images[1], D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_COMMON)};
    list->ResourceBarrier(2, out);
    slot.tintWidth = width;
    slot.tintPitch = pitch;
    slot.tintBgra = bgra;
    return true;
}

// The guard's turns, in the log: its start at most every hudtint::kLogGapMs, and the end of each
// start that was logged.
void NoteTintChange(State& s, hudtint::Change change, const hudtint::Verdict* v, uint64_t frame,
                    uint64_t now) {
    if (change == hudtint::Change::Started && v && s.tint.Report(now)) {
        s.tintLogged = true;
        Log("hud: hit tint kept out of the UI (%.0f%% of the screen, frame %llu; colour %.2f %.2f "
            "%.2f, %.0f%% of the changed points on its lines; render/HudTint.h)",
            v->share * 100.0f, static_cast<unsigned long long>(frame), v->colour[0], v->colour[1],
            v->colour[2], v->coherent * 100.0f);
    } else if (change == hudtint::Change::Ended && s.tintLogged) {
        s.tintLogged = false;
        Log("hud: the hit tint is gone (kept out of the UI for %.1f s)",
            static_cast<double>(s.tint.heldMs()) / 1000.0);
    }
}

// The rows of the slots whose copies are done, oldest first: each a reading for the guard.
void ReadTints(State& s, uint64_t completed) {
    for (;;) {
        int at = -1;
        for (int i = 0; i < kSlots; ++i) {
            const Slot& slot = s.slots[i];
            if (slot.tintFence && slot.tintFence <= completed &&
                (at < 0 || slot.tintFence < s.slots[at].tintFence)) {
                at = i;
            }
        }
        if (at < 0) break;
        Slot& slot = s.slots[at];
        slot.tintFence = 0;
        void* mapped = nullptr;
        const D3D12_RANGE all{0, static_cast<SIZE_T>(slot.tintPitch) * 2 * hudtint::kRows};
        if (!slot.tintRows || FAILED(slot.tintRows->Map(0, &all, &mapped)) || !mapped) continue;
        int step = hudtint::kStep;
        while (static_cast<int>(slot.tintWidth) / step > kTintColumns) step *= 2;
        int n = 0;
        for (int i = 0; i < hudtint::kRows; ++i) {
            const uint8_t* pre = static_cast<const uint8_t*>(mapped) +
                                 static_cast<size_t>(slot.tintPitch) * i;
            const uint8_t* post = static_cast<const uint8_t*>(mapped) +
                                  static_cast<size_t>(slot.tintPitch) * (hudtint::kRows + i);
            for (UINT x = static_cast<UINT>(step / 2); x < slot.tintWidth && n < kTintMost;
                 x += static_cast<UINT>(step)) {
                hudtint::Decode(pre + x * 4, slot.tintBgra, s.tintSamples[n].pre);
                hudtint::Decode(post + x * 4, slot.tintBgra, s.tintSamples[n].post);
                ++n;
            }
        }
        const D3D12_RANGE nothingWritten{0, 0};
        slot.tintRows->Unmap(0, &nothingWritten);
        const hudtint::Verdict v = hudtint::Classify(s.tintSamples, n, s.tintUse);
        const uint64_t now = GetTickCount64();
        NoteTintChange(s, s.tint.Update(v, now), &v, slot.tintFrame, now);
        // A red world under the HUD (the hit's flash): which image it is in, what the guard read,
        // and what the see-through grey UI over it put on the quads (render/HudTint.h Survey).
        // At most every hudtint::kLogGapMs.
        const hudtint::RedWorld red = hudtint::Survey(s.tintSamples, n);
        if (red.red() && (!s.redLogged || now - s.redLog >= hudtint::kLogGapMs)) {
            s.redLogged = true;
            s.redLog = now;
            Log("hud: a red image (frame %llu): %.0f%% of the points red before the UI pass, %.0f%% "
                "after it (%s); the UI pass changed %.0f%%, as a tint %.0f%% (%.0f%% on its lines, "
                "colour %.2f %.2f %.2f: %s); see-through grey UI over it at %.1f%% of the points, "
                "red on the quads up to %.2f without the fit, %.2f with it (%s; xr/HudLayout.h "
                "NeutralUi)",
                static_cast<unsigned long long>(slot.tintFrame), red.pre * 100.0f,
                red.post * 100.0f,
                red.pre >= hudtint::kRedShare ? "in the world, before the UI pass"
                                              : "only in the UI pass",
                v.changed * 100.0f, v.share * 100.0f, v.coherent * 100.0f, v.colour[0],
                v.colour[1], v.colour[2], v.tint ? "a tint" : "no tint", red.seeThrough * 100.0f,
                red.redBefore, red.redAfter, s.neutralUi ? "the fit on" : "the fit off");
        }
    }
}

// `from` into `to`: the whole, or only `part` (from the top left, into `to`'s top left).
void CopyWhole(ID3D12GraphicsCommandList* list, ID3D12Resource* to, ID3D12Resource* from,
               const D3D12_BOX* part) {
    if (!part) {
        list->CopyResource(to, from);
        return;
    }
    D3D12_TEXTURE_COPY_LOCATION dst{};
    dst.pResource = to;
    dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    D3D12_TEXTURE_COPY_LOCATION src{};
    src.pResource = from;
    src.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    list->CopyTextureRegion(&dst, 0, 0, 0, &src, part);
}

// One of the HUD split's images (render/HudSplit.h, in COMMON) into the slot's own texture of
// its size and format (made, or made again, here: the slot is free, see PrepareSlot), both
// left in COMMON. False when the texture could not be made.
// `part`, when given: only that part from the top left (resolution.txt's safety net, DrawnIn).
bool CopyAside(ID3D12Device* device, ID3D12GraphicsCommandList* list,
               ComPtr<ID3D12Resource>& texture, ID3D12Resource* source,
               const D3D12_BOX* part = nullptr) {
    D3D12_RESOURCE_DESC want = source->GetDesc();
    if (part) {
        want.Width = part->right;
        want.Height = part->bottom;
    }
    if (texture) {
        const D3D12_RESOURCE_DESC have = texture->GetDesc();
        if (have.Width != want.Width || have.Height != want.Height ||
            have.Format != want.Format) {
            texture.Reset();
        }
    }
    if (!texture) {
        D3D12_RESOURCE_DESC desc{};
        desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        desc.Width = want.Width;
        desc.Height = want.Height;
        desc.DepthOrArraySize = 1;
        desc.MipLevels = 1;
        desc.Format = want.Format;
        desc.SampleDesc = {1, 0};
        D3D12_HEAP_PROPERTIES heap{};
        heap.Type = D3D12_HEAP_TYPE_DEFAULT;
        const HRESULT hr = device->CreateCommittedResource(
            &heap, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_COMMON, nullptr,
            IID_PPV_ARGS(&texture));
        if (FAILED(hr)) {
            static bool logged = false;
            texture.Reset();
            return LogOnce(&logged, "texture for the HUD split's images failed", hr);
        }
    }
    const D3D12_RESOURCE_BARRIER copyIn[2] = {
        Transition(source, D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_COPY_SOURCE),
        Transition(texture.Get(), D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_COPY_DEST)};
    list->ResourceBarrier(2, copyIn);
    CopyWhole(list, texture.Get(), source, part);
    const D3D12_RESOURCE_BARRIER copyOut[2] = {
        Transition(source, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_COMMON),
        Transition(texture.Get(), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_COMMON)};
    list->ResourceBarrier(2, copyOut);
    return true;
}

// For this device and format. A new format is never used: the old pipeline could still be
// in use, and recordings are the only reason for this.
bool PreparePainter(State& s, ID3D12Device* device, DXGI_FORMAT format) {
    if (!g_windowPaintersAllowed.load(std::memory_order_acquire)) {
        return false;  // after the headset's pipelines (HeadTracking.cpp, MakePipelines)
    }
    if (s.painterFormat == DXGI_FORMAT_UNKNOWN) {
        s.painterDevice = device;
        s.painterFormat = format;
        // The same shaders as the headset's sparks, so the same switches (CrashGuard.h).
        if (!crash::PipelineAllowed("sparks")) {
            s.painterReady = false;
            return false;
        }
        sparks::Error error;
        D3D12_DESCRIPTOR_HEAP_DESC heap{};
        heap.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
        heap.NumDescriptors = 1;
        const HRESULT hr =
            s.targets ? S_OK : device->CreateDescriptorHeap(&heap, IID_PPV_ARGS(&s.targets));
        Log("pipeline: making window_sparks");
        crash::BeginPipeline("window_sparks");
        s.painterReady = SUCCEEDED(hr) && s.painter.Initialize(device, format, &error);
        crash::EndPipeline("window_sparks");
        if (s.painterReady) {
            Log("sparks: also in the window (format %d)", static_cast<int>(format));
        } else {
            Log("sparks: NOT in the window, %s failed (0x%08X)",
                FAILED(hr) ? "the descriptor heap" : error.step,
                static_cast<unsigned>(FAILED(hr) ? hr : error.result));
        }
    }
    return s.painterReady && s.painterDevice == device && s.painterFormat == format;
}

// Draws them where the 3D view is. The backbuffer has to be a render target.
void DrawWindowSparks(State& s, ID3D12Device* device, ID3D12GraphicsCommandList* list,
                      ID3D12Resource* backbuffer, const float region[4],
                      const sparks::Shown& shown, uint32_t width, uint32_t height,
                      const fxdepth::Input* depth) {
    const D3D12_CPU_DESCRIPTOR_HANDLE target = s.targets->GetCPUDescriptorHandleForHeapStart();
    device->CreateRenderTargetView(backbuffer, nullptr, target);
    const D3D12_VIEWPORT viewport{region[0], region[1], region[2], region[3], 0.0f, 1.0f};
    const D3D12_RECT scissor{static_cast<LONG>(std::floor(region[0])),
                             static_cast<LONG>(std::floor(region[1])),
                             static_cast<LONG>(std::ceil(region[0] + region[2])),
                             static_cast<LONG>(std::ceil(region[1] + region[3]))};
    list->RSSetViewports(1, &viewport);
    list->RSSetScissorRects(1, &scissor);
    list->OMSetRenderTargets(1, &target, FALSE, nullptr);
    s.painter.Draw(list, shown, width, height, depth);
}

// The game's folder, with its last backslash.
std::wstring ExeDirectory() {
    wchar_t path[MAX_PATH] = {};
    const DWORD n = GetModuleFileNameW(nullptr, path, MAX_PATH);
    std::wstring dir(path, n);
    const size_t cut = dir.find_last_of(L'\\');
    return cut == std::wstring::npos ? std::wstring() : dir.substr(0, cut + 1);
}

// Chi-Homura's own fire, for this format (once, as the sparks' painter).
bool PrepareFlames(State& s, ID3D12Device* device, DXGI_FORMAT format) {
    if (!g_windowPaintersAllowed.load(std::memory_order_acquire)) {
        return false;  // after the headset's pipelines, as the sparks' painter
    }
    if (s.flamesFormat == DXGI_FORMAT_UNKNOWN && s.targets) {
        s.flamesFormat = format;
        // The same shaders as the headset's fire, so the same switches (CrashGuard.h).
        if (!crash::PipelineAllowed("flame")) {
            return false;
        }
        flame::Error error;
        Log("pipeline: making window_flame");
        crash::BeginPipeline("window_flame");
        s.flamesReady = s.flames.Initialize(device, format, &error);
        crash::EndPipeline("window_flame");
        if (s.flamesReady) {
            Log("flame: also in the window (format %d)", static_cast<int>(format));
        } else {
            Log("flame: NOT in the window, %s failed (0x%08X)", error.step,
                static_cast<unsigned>(error.result));
        }
    }
    return s.flamesReady && s.flamesFormat == format;
}

// Gofu's paper talismans, for this format (once, as the sparks' painter).
bool PreparePapers(State& s, ID3D12Device* device, DXGI_FORMAT format) {
    if (!g_windowPaintersAllowed.load(std::memory_order_acquire)) {
        return false;  // after the headset's pipelines, as the sparks' painter
    }
    if (s.papersFormat == DXGI_FORMAT_UNKNOWN && s.targets) {
        s.papersFormat = format;
        // The same shaders as the headset's talismans, so the same switches (CrashGuard.h).
        if (!crash::PipelineAllowed("paper")) {
            return false;
        }
        paper::Error error;
        Log("pipeline: making window_paper");
        crash::BeginPipeline("window_paper");
        s.papersReady = s.papers.Initialize(device, format, paper::Mark(), &error);
        crash::EndPipeline("window_paper");
        if (s.papersReady) {
            Log("paper: also in the window (format %d)", static_cast<int>(format));
        } else {
            Log("paper: NOT in the window, %s failed (0x%08X)", error.step, static_cast<unsigned>(error.result));
        }
    }
    return s.papersReady && s.papersFormat == format;
}

// Ikazuchi's lightning, for this format (once, as the sparks' painter).
bool PrepareBolts(State& s, ID3D12Device* device, DXGI_FORMAT format) {
    if (!g_windowPaintersAllowed.load(std::memory_order_acquire)) {
        return false;  // after the headset's pipelines, as the sparks' painter
    }
    if (s.boltsFormat == DXGI_FORMAT_UNKNOWN && s.targets) {
        s.boltsFormat = format;
        // The same shaders as the headset's bolt, so the same switches (CrashGuard.h).
        if (!crash::PipelineAllowed("bolt")) {
            return false;
        }
        bolt::Error error;
        Log("pipeline: making window_bolt");
        crash::BeginPipeline("window_bolt");
        s.boltsReady = s.bolts.Initialize(device, format, &error);
        crash::EndPipeline("window_bolt");
        if (s.boltsReady) {
            Log("bolt: also in the window (format %d)", static_cast<int>(format));
        } else {
            Log("bolt: NOT in the window, %s failed (0x%08X)", error.step, static_cast<unsigned>(error.result));
        }
    }
    return s.boltsReady && s.boltsFormat == format;
}

// Kanashibari's Shura realm, for this format (once, as the sparks' painter).
bool PrepareRealms(State& s, ID3D12Device* device, DXGI_FORMAT format) {
    if (!g_windowPaintersAllowed.load(std::memory_order_acquire)) {
        return false;  // after the headset's pipelines, as the sparks' painter
    }
    if (s.realmsFormat == DXGI_FORMAT_UNKNOWN && s.targets) {
        s.realmsFormat = format;
        // The same shaders as the headset's realm, so the same switches (CrashGuard.h).
        if (!crash::PipelineAllowed("realm")) {
            return false;
        }
        realm::Error error;
        Log("pipeline: making window_realm");
        crash::BeginPipeline("window_realm");
        s.realmsReady = s.realms.Initialize(device, format, &error);
        crash::EndPipeline("window_realm");
        if (s.realmsReady) {
            Log("realm: also in the window (format %d)", static_cast<int>(format));
        } else {
            Log("realm: NOT in the window, %s failed (0x%08X)", error.step, static_cast<unsigned>(error.result));
        }
    }
    return s.realmsReady && s.realmsFormat == format;
}

// The gadgets' meshes, for this format (once, as the sparks' painter).
bool PrepareMeshes(State& s, ID3D12Device* device, DXGI_FORMAT format) {
    if (!g_windowPaintersAllowed.load(std::memory_order_acquire)) {
        return false;  // after the headset's pipelines, as the sparks' painter
    }
    if (s.meshesFormat == DXGI_FORMAT_UNKNOWN && s.targets) {
        s.meshesFormat = format;
        // The same shaders as the headset's meshes, so the same switches (CrashGuard.h).
        if (!crash::PipelineAllowed("gadget_meshes")) {
            s.meshesReady = false;
            return false;
        }
        gadgetmesh::Error error;
        int fromGame = 0;
        Log("pipeline: making window_gadget_meshes");
        crash::BeginPipeline("window_gadget_meshes");
        s.meshesReady = s.meshes.Initialize(device, format, &error, ExeDirectory().c_str(),
                                            &fromGame);
        crash::EndPipeline("window_gadget_meshes");
        if (s.meshesReady) {
            Log("gadget meshes: also in the window (format %d; %d of the game's own)",
                static_cast<int>(format), fromGame);
        } else {
            Log("gadget meshes: NOT in the window, %s failed (0x%08X)", error.step,
                static_cast<unsigned>(error.result));
        }
    }
    return s.meshesReady && s.meshesFormat == format;
}

// The controller overlay's pipeline, for this format (once, as the sparks' painter), and the
// one render target view the window's painters share.
bool PrepareControllers(State& s, ID3D12Device* device, DXGI_FORMAT format) {
    if (!g_windowPaintersAllowed.load(std::memory_order_acquire)) {
        return false;  // after the headset's pipelines, as the sparks' painter
    }
    if (s.controllersFormat == DXGI_FORMAT_UNKNOWN) {
        s.controllersFormat = format;
        if (!crash::PipelineAllowed("controller_overlay")) {
            s.controllersReady = false;
            return false;
        }
        HRESULT hr = S_OK;
        if (!s.targets) {
            D3D12_DESCRIPTOR_HEAP_DESC heap{};
            heap.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
            heap.NumDescriptors = 1;
            hr = device->CreateDescriptorHeap(&heap, IID_PPV_ARGS(&s.targets));
        }
        controlleroverlay::Error error;
        Log("pipeline: making controller_overlay");
        crash::BeginPipeline("controller_overlay");
        s.controllersReady = SUCCEEDED(hr) && s.controllers.Initialize(device, format, &error);
        crash::EndPipeline("controller_overlay");
        if (s.controllersReady) {
            Log("controller overlay: in the window (format %d)", static_cast<int>(format));
        } else {
            Log("controller overlay: NOT made, %s failed (0x%08X)",
                FAILED(hr) ? "the descriptor heap" : error.step,
                static_cast<unsigned>(FAILED(hr) ? hr : error.result));
        }
    }
    return s.controllersReady && s.controllersFormat == format;
}

// Whether there is anything to draw in the window, and where.
bool WindowSparks(State& s, ID3D12Device* device, const D3D12_RESOURCE_DESC& source,
                  const RenderedView& view, float region[4]) {
    if (!g_windowSparks.load(std::memory_order_relaxed) || !view.vr ||
        !(view.sparks.strength > 0.0f) || source.SampleDesc.Count != 1 ||
        !(source.Flags & D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET)) {
        return false;
    }
    const float width = static_cast<float>(source.Width);
    const float height = static_cast<float>(source.Height);
    float tanH = 0.0f, tanV = 0.0f;
    cameramath::ImageTangents(view.tanH, view.tanV, view.aspect, width, height, &tanH, &tanV);
    return sparks::Region(view.tanH, view.tanV, tanH, tanV, width, height, region) &&
           PreparePainter(s, device, source.Format);
}

}  // namespace

void SetWindowSparks(bool on) {
    if (g_windowSparks.exchange(on) != on) {
        Log("sparks: in the window, for recordings: %s", on ? "ON" : "off");
    }
}

void SetEyeTag(bool on) {
    if (g_eyeTag.exchange(on) != on) {
        Log("capture: the eye tag in the window's corner (eye_tag.txt): %s", on ? "ON" : "off");
    }
}

void SetControllerOverlay(bool on) {
    if (g_controllerOverlay.exchange(on) != on) {
        Log("controller overlay: in the window, for recordings (controller_overlay.txt): %s",
            on ? "ON" : "off");
    }
}

bool ControllerOverlayOn() {
    return g_controllerOverlay.load(std::memory_order_relaxed);
}

void SetControllerInputs(uint64_t packed) {
    g_controllerInputs.store(packed, std::memory_order_relaxed);
    g_controllerInputsTick.store(GetTickCount64(), std::memory_order_relaxed);
}

void AllowWindowPainters() {
    if (!g_windowPaintersAllowed.exchange(true, std::memory_order_acq_rel)) {
        Log("pipeline: the window's sparks and meshes may be made now (window_sparks.txt)");
    }
}

void Submit(ID3D12Resource* backbuffer, ID3D12CommandQueue* presentQueue,
            const RenderedView& view, uint64_t presentFrame) {
    if (!backbuffer || !presentQueue) {
        return;
    }
    // vr-ui-capture (ui_window.txt): this image's UI for the window, once a tick, a fence on this
    // queue after the game's own work saying when the GPU has drawn it. Before any skip below.
    uicapture::Publish(presentQueue, presentFrame, view);
    ComPtr<ID3D12Device> device;
    if (FAILED(backbuffer->GetDevice(IID_PPV_ARGS(&device)))) {
        return;
    }
    State& s = GetState();
    // Held only to pick the slot and to publish it: the recording between is done unlocked, so
    // the XR thread's Acquire never waits for this thread's command list (2026-12-09: the
    // headset starved in fights).
    std::unique_lock lock(s.mutex);
    if (!UseQueue(s, device.Get(), presentQueue)) {
        ++s.stats.skipped;
        return;
    }

    const uint64_t completed = s.fence->GetCompletedValue();
    const bool tracing = trace::Enabled();
    ReadStrips(s, completed);  // before a slot and its strip are reused
    ReadTints(s, completed);   // the same for the hit tint guard's rows
    NoteTintChange(s, s.tint.Tick(GetTickCount64()), nullptr, presentFrame, GetTickCount64());
    // Keep the three newest images, so a finished eye is not recycled while its partner is still
    // being rendered or copied (CaptureRecovery.h PickSlot).
    recovery::SlotView views[kSlots];
    for (int i = 0; i < kSlots; ++i) {
        views[i].held = i == s.held[0] || i == s.held[1];
        views[i].recording = s.slots[i].recording;
        views[i].fenceValue = s.slots[i].fenceValue;
        views[i].ready = s.slots[i].fenceValue <= completed;
    }
    const int pick = recovery::PickSlot(views, kSlots, s.lastValue);
    if (pick < 0) {
        ++s.stats.skipped;
        return;
    }
    Slot& slot = s.slots[pick];
    // Its old image is given up now: Acquire no longer sees it while it is written.
    slot.fenceValue = 0;
    slot.recording = true;
    lock.unlock();
    // fix/ui-window-handoff (CaptureRecovery.h): a failed recording costs this image only. The
    // slot's allocator and list are made again when the list was left open (it never ran on the
    // GPU), and the UI capture stands down if it was on.
    bool usedUiCapture = false;  // this image's slot took the UI capture's clean menu path
    const auto skip = [&](recovery::Step step, HRESULT hr) {
        if (recovery::RemakeList(step)) {
            slot.list.Reset();
            slot.allocator.Reset();
        }
        const bool uiWorking = uicapture::Working();
        if (recovery::StandDownUiCapture(step, uiWorking)) {
            uicapture::StandDown(usedUiCapture ? "the capture's copy of an image failed, on the window's clean menu path"
                                               : "the capture's copy of an image failed while the window was on");
        }
        std::lock_guard relock(s.mutex);
        slot.recording = false;
        ++s.stats.skipped;
        ++s.stats.failed;
        if (s.failures.Note()) {
            Log("capture: the copy of image %llu failed at %s (0x%08X) in slot %d%s%s; %s",
                static_cast<unsigned long long>(presentFrame), recovery::StepName(step), static_cast<unsigned>(hr),
                pick, usedUiCapture ? ", the UI capture's clean menu path" : "",
                uiWorking ? ", the UI capture on (it stands down: the window hides, today's images)" : "",
                recovery::RemakeList(step) ? "its allocator and list are made again" : "the slot is tried again");
        }
    };
    const D3D12_RESOURCE_DESC source = backbuffer->GetDesc();
    // resolution.txt's safety net (bout 246): when the game draws only a part of the swapchain
    // (its own output, from the top left), the eyes get only that part, so the view is never
    // off-centre. `shown` is the image the slot holds; the window's own drawing stays on the
    // whole backbuffer.
    const headsetres::Drawn drawn =
        headsetres::DrawnIn(static_cast<uint32_t>(source.Width), source.Height);
    D3D12_RESOURCE_DESC shown = source;
    D3D12_BOX partBox{0, 0, 0, drawn.size.width, drawn.size.height, 1};
    const D3D12_BOX* part = nullptr;
    if (drawn.cut) {
        shown.Width = drawn.size.width;
        shown.Height = drawn.size.height;
        part = &partBox;
    }
    if (!PrepareSlot(slot, device.Get(), shown)) {
        skip(recovery::Step::Prepare, E_FAIL);
        return;
    }
    if (const HRESULT hr = slot.allocator->Reset(); FAILED(hr)) {
        skip(recovery::Step::AllocatorReset, hr);
        return;
    }
    if (const HRESULT hr = slot.list->Reset(slot.allocator.Get(), nullptr); FAILED(hr)) {
        skip(recovery::Step::ListReset, hr);
        return;
    }

    const int timed = frametime::Begin(frametime::Work::Capture, presentQueue, slot.list.Get());  // docs/FRAME-TIME.md

    // The slot texture rests in COMMON: the XR thread's shader read promotes it
    // implicitly and it decays back once that submission completes.
    D3D12_RESOURCE_BARRIER begin[2] = {
        Transition(backbuffer, D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_COPY_SOURCE),
        Transition(slot.texture.Get(), D3D12_RESOURCE_STATE_COMMON,
                   D3D12_RESOURCE_STATE_COPY_DEST)};
    slot.list->ResourceBarrier(2, begin);
    // The game's UI target from before and after its UI pass of this same game frame, for the
    // HUD's quads (render/HudSplit.h): the copies rest in COMMON, and so do the slot's.
    hudsplit::NoteBackbuffer(backbuffer);
    const hudsplit::Pair split = hudsplit::Find(backbuffer, presentFrame);
    // The world in the headset without the UI (bout 131: the subtitles and the cutscene's
    // letterbox bars, both drawn in the UI pass, were in the eyes): the image from before the
    // UI pass instead of the presented one, when the view is the head's (not the floating
    // screen, which shows menus and the map) and the two are alike (HudSplitRules.h
    // CleanWorld). no_clean_world.txt turns it off.
    const bool cleanWorld = split && [&] {
        const D3D12_RESOURCE_DESC before = split.before->GetDesc();
        // vr-ui-capture: with the window on (menus=window), a menu's image too when the window
        // has its UI, so the UI is never in the window and the floating screen at once.
        const bool cleanView = uicapture::CleanView(view.vr, uicapture::Working(),
                                                    uicapture::MenusInWindow(),
                                                    !view.vr && uicapture::HaveForPresent(presentFrame));
        usedUiCapture = cleanView && !view.vr;
        return hudsplit::CleanWorld(hudsplit::WorldWithoutUi(), cleanView, true,
                                    before.Width == source.Width &&
                                        before.Height == source.Height &&
                                        before.Format == source.Format);
    }();
    if (cleanWorld) {
        const D3D12_RESOURCE_BARRIER in =
            Transition(split.before, D3D12_RESOURCE_STATE_COMMON, D3D12_RESOURCE_STATE_COPY_SOURCE);
        slot.list->ResourceBarrier(1, &in);
        CopyWhole(slot.list.Get(), slot.texture.Get(), split.before, part);
        const D3D12_RESOURCE_BARRIER out =
            Transition(split.before, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_COMMON);
        slot.list->ResourceBarrier(1, &out);
    } else {
        CopyWhole(slot.list.Get(), slot.texture.Get(), backbuffer, part);
    }
    hudsplit::NoteWorld(cleanWorld);
    // The split's images are the backbuffer's size (HudSplit matches them so): the same part.
    const auto asidePart = [&](ID3D12Resource* image) -> const D3D12_BOX* {
        if (!part) return nullptr;
        const D3D12_RESOURCE_DESC d = image->GetDesc();
        return d.Width == source.Width && d.Height == source.Height ? part : nullptr;
    };
    // With the clean world the slot's own image IS the one from before the UI pass (copied whole
    // above, the same size and format): the HUD reads it there, and the second copy of the same 31 MB
    // (at 2688 x 2880) is not made for every image (2026-12-28; nor its texture in each slot).
    const bool beforeIsImage = cleanWorld && !part;
    const bool haveBeforeUi =
        split &&
        (beforeIsImage ||
         CopyAside(device.Get(), slot.list.Get(), slot.beforeUi, split.before, asidePart(split.before))) &&
        CopyAside(device.Get(), slot.list.Get(), slot.afterUi, split.after, asidePart(split.after));
    slot.beforeIsImage = haveBeforeUi && beforeIsImage;
    // The hit tint guard (render/HudTint.h): rows of this pair for a later reading, and what the
    // readings so far hold, for this image's HUD.
    const bool tintGuard = hudsplit::TintGuard() && haveBeforeUi;
    const bool tintRows = tintGuard && RecordTintRows(slot, device.Get(), slot.list.Get(),
                                                      slot.beforeIsImage ? split.before : slot.beforeUi.Get());
    const bool tintKept = tintGuard && s.tint.on();
    hudsplit::NoteTint(tintKept);
    hudsplit::LogSecond(haveBeforeUi ? split : hudsplit::Pair{}, presentFrame);
    // With the split working and no pair, the HUD shows nothing rather than the key's bright
    // world (bout 131: the sky in the HUD while the game drew no HUD).
    const bool hudNothing = hudsplit::Choose(hudsplit::Working(), haveBeforeUi) ==
                            hudsplit::HudSource::Nothing;
    const bool strip = tracing && RecordStrip(slot, device.Get(), backbuffer, source);
    // Native stereo (native_stereo.txt with depth_state=) or the gadget meshes' depth
    // (game_depth.txt): the main depth of this same frame, on the same queue after the game's own
    // work, into the slot's depth texture. Its barriers move the game's buffer from the state the
    // file gives to COPY_SOURCE and back (GameDepthCopy.h). Recorded before the window's meshes
    // (fix/gadget-render), so recordings show them behind the game's surfaces as the headset does.
    bool depthCopied = false;
    if (maindepth::CopyWanted()) {
        if (ID3D12Resource* main = maindepth::Acquire(static_cast<uint32_t>(shown.Width),
                                                      shown.Height)) {
            // native_stereo.txt's state, or game_depth.txt's (the gadget meshes').
            uint32_t state = 0;
            bool byBuffer = false;
            depthCopied = maindepth::CopyState(&state, &byBuffer) &&
                          slot.depth.Record(device.Get(), slot.list.Get(), main,
                                            static_cast<D3D12_RESOURCE_STATES>(state),
                                            byBuffer ? gamedepth::CopyWay::Buffer
                                                     : gamedepth::CopyWay::Direct);
            main->Release();
        }
        maindepth::NoteCopy(depthCopied);
    }
    // The light effects (sparks, fire, lightning) behind the game's nearer surfaces and lighting
    // them, as in the headset (render/FxDepth.h, docs/JUTSU-FX.md): the depth copied just above,
    // read where each pixel of the window is (the 3D view's place in it included, as the meshes').
    fxdepth::Input windowFx;
    {
        const gamedepth::FileSettings fxFile = maindepth::GameDepth();
        const gamedepth::Params fxParams = gamedepth::ParamsFor(fxFile.depth);
        windowFx.texture = depthCopied && fxFile.depth.on ? slot.depth.Texture() : nullptr;
        windowFx.params[0] = fxParams.x;
        windowFx.params[1] = fxParams.y;
        windowFx.params[2] = fxParams.z;
        windowFx.params[3] = fxParams.w;
    }
    const fxdepth::Input* windowFxDepth = windowFx.texture ? &windowFx : nullptr;
    const uint32_t windowW = static_cast<uint32_t>(shown.Width), windowH = static_cast<uint32_t>(shown.Height);
    // After the copy: the headset draws its own.
    D3D12_RESOURCE_STATES last = D3D12_RESOURCE_STATE_COPY_SOURCE;
    D3D12_RESOURCE_STATES slotState = D3D12_RESOURCE_STATE_COPY_DEST;
    float region[4];
    if (WindowSparks(s, device.Get(), shown, view, region)) {
        const D3D12_RESOURCE_BARRIER target =
            Transition(backbuffer, last, D3D12_RESOURCE_STATE_RENDER_TARGET);
        slot.list->ResourceBarrier(1, &target);
        last = D3D12_RESOURCE_STATE_RENDER_TARGET;
        DrawWindowSparks(s, device.Get(), slot.list.Get(), backbuffer, region, view.sparks, windowW, windowH,
                         windowFxDepth);
    }
    // The gadgets' meshes too, where the 3D view is (recordings: window_sparks.txt).
    if (g_windowSparks.load(std::memory_order_relaxed) && view.vr && view.meshes.count > 0 &&
        source.SampleDesc.Count == 1 && (source.Flags & D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET)) {
        const float width = static_cast<float>(shown.Width);
        const float height = static_cast<float>(shown.Height);
        float tanH = 0.0f, tanV = 0.0f;
        cameramath::ImageTangents(view.tanH, view.tanV, view.aspect, width, height, &tanH, &tanV);
        float place[4];
        if (sparks::Region(view.tanH, view.tanV, tanH, tanV, width, height, place) &&
            PreparePainter(s, device.Get(), source.Format) &&
            PrepareMeshes(s, device.Get(), source.Format)) {
            if (last != D3D12_RESOURCE_STATE_RENDER_TARGET) {
                const D3D12_RESOURCE_BARRIER target =
                    Transition(backbuffer, last, D3D12_RESOURCE_STATE_RENDER_TARGET);
                slot.list->ResourceBarrier(1, &target);
                last = D3D12_RESOURCE_STATE_RENDER_TARGET;
            }
            const D3D12_CPU_DESCRIPTOR_HANDLE rtv = s.targets->GetCPUDescriptorHandleForHeapStart();
            device->CreateRenderTargetView(backbuffer, nullptr, rtv);
            const D3D12_VIEWPORT viewport{place[0], place[1], place[2], place[3], 0.0f, 1.0f};
            const D3D12_RECT scissor{static_cast<LONG>(std::floor(place[0])),
                                     static_cast<LONG>(std::floor(place[1])),
                                     static_cast<LONG>(std::ceil(place[0] + place[2])),
                                     static_cast<LONG>(std::ceil(place[1] + place[3]))};
            slot.list->RSSetViewports(1, &viewport);
            slot.list->RSSetScissorRects(1, &scissor);
            // Lit by the scene as in the headset: the slot holds this image without them.
            const D3D12_RESOURCE_BARRIER read = Transition(
                slot.texture.Get(), slotState, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
            slot.list->ResourceBarrier(1, &read);
            slotState = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
            // game_depth.txt: the game's depth of this image, copied above (as the headset's).
            const gamedepth::FileSettings windowDepth = maindepth::GameDepth();
            gadgetmesh::GameDepthInput windowDepthInput;
            windowDepthInput.texture = slot.depth.Texture();
            windowDepthInput.params = gamedepth::ParamsFor(windowDepth.depth);
            windowDepthInput.dropOccluders = !windowDepth.keepOccluders;
            windowDepthInput.softEdge = windowDepth.softEdge;
            windowDepthInput.fadeCm = windowDepth.fadeCm;
            const bool windowUsesDepth = depthCopied && windowDepth.depth.on && windowDepthInput.texture;
            s.meshes.Draw(slot.list.Get(), view.meshes, rtv, static_cast<uint32_t>(shown.Width),
                          static_cast<uint32_t>(shown.Height), slot.texture.Get(),
                          windowUsesDepth ? &windowDepthInput : nullptr);
        }
    }
    // Kanashibari's Shura realm, where the 3D view is (recordings: window_sparks.txt), under the fire.
    if (g_windowSparks.load(std::memory_order_relaxed) && view.vr && view.realm.strength > 0.0f &&
        source.SampleDesc.Count == 1 && (source.Flags & D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET)) {
        const float width = static_cast<float>(shown.Width);
        const float height = static_cast<float>(shown.Height);
        float tanH = 0.0f, tanV = 0.0f;
        cameramath::ImageTangents(view.tanH, view.tanV, view.aspect, width, height, &tanH, &tanV);
        float place[4];
        if (sparks::Region(view.tanH, view.tanV, tanH, tanV, width, height, place) &&
            PreparePainter(s, device.Get(), source.Format) && PrepareRealms(s, device.Get(), source.Format)) {
            if (last != D3D12_RESOURCE_STATE_RENDER_TARGET) {
                const D3D12_RESOURCE_BARRIER target =
                    Transition(backbuffer, last, D3D12_RESOURCE_STATE_RENDER_TARGET);
                slot.list->ResourceBarrier(1, &target);
                last = D3D12_RESOURCE_STATE_RENDER_TARGET;
            }
            const D3D12_CPU_DESCRIPTOR_HANDLE rtv = s.targets->GetCPUDescriptorHandleForHeapStart();
            device->CreateRenderTargetView(backbuffer, nullptr, rtv);
            const D3D12_VIEWPORT viewport{place[0], place[1], place[2], place[3], 0.0f, 1.0f};
            const D3D12_RECT scissor{static_cast<LONG>(std::floor(place[0])),
                                     static_cast<LONG>(std::floor(place[1])),
                                     static_cast<LONG>(std::ceil(place[0] + place[2])),
                                     static_cast<LONG>(std::ceil(place[1] + place[3]))};
            slot.list->RSSetViewports(1, &viewport);
            slot.list->RSSetScissorRects(1, &scissor);
            // game_depth.txt: the game's depth of this image, copied above (as the gadget meshes').
            const gamedepth::FileSettings windowDepth = maindepth::GameDepth();
            realm::DepthInput windowRealmDepth;
            windowRealmDepth.texture = depthCopied && windowDepth.depth.on ? slot.depth.Texture() : nullptr;
            const gamedepth::Params windowParams = gamedepth::ParamsFor(windowDepth.depth);
            windowRealmDepth.params[0] = windowParams.x;
            windowRealmDepth.params[1] = windowParams.y;
            windowRealmDepth.params[2] = windowParams.z;
            windowRealmDepth.params[3] = windowParams.w;
            s.realms.Draw(slot.list.Get(), view.realm, rtv, static_cast<uint32_t>(shown.Width),
                          static_cast<uint32_t>(shown.Height),
                          windowRealmDepth.texture ? &windowRealmDepth : nullptr);
        }
    }
    // Chi-Homura's own fire and the onryō's arts' looks (the Spirit school's soul flames and Gofu's
    // talismans on paper, Onibi's and Tsukumo's fire, Ikazuchi's lightning), where the 3D view is
    // (recordings: window_sparks.txt).
    if (g_windowSparks.load(std::memory_order_relaxed) && view.vr &&
        (view.flame.strength > 0.0f || view.spirit[0].strength > 0.0f || view.spirit[1].strength > 0.0f ||
         view.jutsuFire.strength > 0.0f || view.jutsuSpirit.strength > 0.0f || view.paper.strength > 0.0f ||
         view.bolt.strength > 0.0f) &&
        source.SampleDesc.Count == 1 && (source.Flags & D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET)) {
        const float width = static_cast<float>(shown.Width);
        const float height = static_cast<float>(shown.Height);
        float tanH = 0.0f, tanV = 0.0f;
        cameramath::ImageTangents(view.tanH, view.tanV, view.aspect, width, height, &tanH, &tanV);
        float place[4];
        const bool flames = (view.flame.strength > 0.0f || view.spirit[0].strength > 0.0f ||
                             view.spirit[1].strength > 0.0f || view.jutsuFire.strength > 0.0f ||
                             view.jutsuSpirit.strength > 0.0f) &&
                            PreparePainter(s, device.Get(), source.Format) &&
                            PrepareFlames(s, device.Get(), source.Format);
        const bool papers = view.paper.strength > 0.0f && PreparePainter(s, device.Get(), source.Format) &&
                            PreparePapers(s, device.Get(), source.Format);
        const bool bolts = view.bolt.strength > 0.0f && PreparePainter(s, device.Get(), source.Format) &&
                           PrepareBolts(s, device.Get(), source.Format);
        if (sparks::Region(view.tanH, view.tanV, tanH, tanV, width, height, place) && (flames || papers || bolts)) {
            if (last != D3D12_RESOURCE_STATE_RENDER_TARGET) {
                const D3D12_RESOURCE_BARRIER target =
                    Transition(backbuffer, last, D3D12_RESOURCE_STATE_RENDER_TARGET);
                slot.list->ResourceBarrier(1, &target);
                last = D3D12_RESOURCE_STATE_RENDER_TARGET;
            }
            const D3D12_CPU_DESCRIPTOR_HANDLE rtv = s.targets->GetCPUDescriptorHandleForHeapStart();
            device->CreateRenderTargetView(backbuffer, nullptr, rtv);
            const D3D12_VIEWPORT viewport{place[0], place[1], place[2], place[3], 0.0f, 1.0f};
            const D3D12_RECT scissor{static_cast<LONG>(std::floor(place[0])),
                                     static_cast<LONG>(std::floor(place[1])),
                                     static_cast<LONG>(std::ceil(place[0] + place[2])),
                                     static_cast<LONG>(std::ceil(place[1] + place[3]))};
            slot.list->RSSetViewports(1, &viewport);
            slot.list->RSSetScissorRects(1, &scissor);
            slot.list->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
            if (papers) {
                // No depth cut here: the window's place of the 3D view is cropped, the depth's is not.
                s.papers.Draw(slot.list.Get(), view.paper, static_cast<uint32_t>(shown.Width),
                              static_cast<uint32_t>(shown.Height), nullptr);
            }
            if (flames) {
                s.flames.Draw(slot.list.Get(), view.flame, windowW, windowH, windowFxDepth);
                for (const flame::Shown& lights : view.spirit) {
                    s.flames.Draw(slot.list.Get(), lights, windowW, windowH, windowFxDepth);
                }
                s.flames.Draw(slot.list.Get(), view.jutsuFire, windowW, windowH, windowFxDepth);
                s.flames.Draw(slot.list.Get(), view.jutsuSpirit, windowW, windowH, windowFxDepth);
            }
            if (bolts) s.bolts.Draw(slot.list.Get(), view.bolt, windowW, windowH, windowFxDepth);
        }
    }
    // controller_overlay.txt: the Touch controllers in the lower corners, the same on every
    // image (both eyes'), and never over the eye tag's corner (ControllerOverlay.h Place).
    if (g_controllerOverlay.load(std::memory_order_relaxed) &&
        (source.Flags & D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET) && source.SampleDesc.Count == 1) {
        const uint32_t width = static_cast<uint32_t>(source.Width);
        const controlleroverlay::Placement place = controlleroverlay::Place(width, source.Height);
        if (place.draw && PrepareControllers(s, device.Get(), source.Format)) {
            if (last != D3D12_RESOURCE_STATE_RENDER_TARGET) {
                const D3D12_RESOURCE_BARRIER target =
                    Transition(backbuffer, last, D3D12_RESOURCE_STATE_RENDER_TARGET);
                slot.list->ResourceBarrier(1, &target);
                last = D3D12_RESOURCE_STATE_RENDER_TARGET;
            }
            const uint64_t tick = g_controllerInputsTick.load(std::memory_order_relaxed);
            const bool fresh = tick != 0 && GetTickCount64() - tick <= kControllerInputsFreshMs;
            const controlleroverlay::Inputs inputs = controlleroverlay::Unpack(
                fresh ? g_controllerInputs.load(std::memory_order_relaxed) : 0);
            controlleroverlay::Shape shapes[2 * controlleroverlay::kMaxShapes];
            int count = 0;
            for (int side = 0; side < 2; ++side) {
                count += controlleroverlay::Build(inputs.hands[side], side, place.boxes[side],
                                                  inputs.valid, shapes + count);
            }
            const D3D12_CPU_DESCRIPTOR_HANDLE rtv = s.targets->GetCPUDescriptorHandleForHeapStart();
            device->CreateRenderTargetView(backbuffer, nullptr, rtv);
            slot.list->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
            s.controllers.Draw(slot.list.Get(), shapes, count, width, source.Height);
        }
    }
    // eye_tag.txt: which eye this image is, in the window's corner (after everything else).
    if (g_eyeTag.load(std::memory_order_relaxed) && view.vr && view.pair != 0 &&
        (source.Flags & D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET) && source.SampleDesc.Count == 1 &&
        PreparePainter(s, device.Get(), source.Format)) {
        if (last != D3D12_RESOURCE_STATE_RENDER_TARGET) {
            const D3D12_RESOURCE_BARRIER target =
                Transition(backbuffer, last, D3D12_RESOURCE_STATE_RENDER_TARGET);
            slot.list->ResourceBarrier(1, &target);
            last = D3D12_RESOURCE_STATE_RENDER_TARGET;
        }
        const D3D12_CPU_DESCRIPTOR_HANDLE rtv = s.targets->GetCPUDescriptorHandleForHeapStart();
        device->CreateRenderTargetView(backbuffer, nullptr, rtv);
        const float white[4] = {1.0f, 1.0f, 1.0f, 1.0f};
        const float black[4] = {0.0f, 0.0f, 0.0f, 1.0f};
        const D3D12_RECT corner{0, 0, controlleroverlay::kEyeTagPx, controlleroverlay::kEyeTagPx};
        slot.list->ClearRenderTargetView(rtv, view.eye == 1 ? white : black, 1, &corner);
    }
    // game-fg: this eye's generation from the game's own frame generation takes this image (copied
    // into its own presentColor on this list; its recorded generation runs right after the list).
    gamefg::Poll();  // game_fg.txt's words and probes, each present
    gamefg::Image fgImage;
    fgImage.cameraKnown = view.cameraKnown;
    std::memcpy(fgImage.camera, view.camera, sizeof(fgImage.camera));
    // The image's own tangents (the view's region in the window, as the headset is given them).
    cameramath::ImageTangents(view.tanH, view.tanV, view.aspect, static_cast<float>(shown.Width),
                              static_cast<float>(shown.Height), &fgImage.tanH, &fgImage.tanV);
    fgImage.caster = view.caster;
    // fix/fg-riding: the game's depth of this same image (copied above), for the patch's depth gate.
    if (depthCopied && slot.depth.Texture()) {
        const gamedepth::FileSettings fgDepth = maindepth::GameDepth();
        fgImage.depth = slot.depth.Texture();
        fgImage.depthGate.on = true;
        const gamedepth::Params p = gamedepth::MakeParams(true, 0.0f, fgDepth.depth.nearCm, fgDepth.depth.farCm);
        fgImage.depthGate.x = p.x;
        fgImage.depthGate.y = p.y;
        fgImage.depthGate.z = p.z;
    }
    const uint64_t fgGame = gamefg::AtCapture(device.Get(), slot.list.Get(), slot.texture.Get(), &slotState,
                                              view.pair != 0 ? static_cast<int>(view.eye) : -1, fgImage);
    D3D12_RESOURCE_BARRIER end[2] = {
        Transition(backbuffer, last, D3D12_RESOURCE_STATE_PRESENT),
        Transition(slot.texture.Get(), slotState, D3D12_RESOURCE_STATE_COMMON)};
    slot.list->ResourceBarrier(2, end);
    frametime::End(frametime::Work::Capture, timed, slot.list.Get());
    if (const HRESULT hr = slot.list->Close(); FAILED(hr)) {
        skip(recovery::Step::Close, hr);
        return;
    }

    ID3D12CommandList* lists[] = {slot.list.Get()};
    presentQueue->ExecuteCommandLists(1, lists);
    gamefg::AfterCapture(presentQueue);  // game-fg: before the slot's fence, so it covers the made frame
    lock.lock();
    slot.recording = false;
    slot.fenceValue = ++s.lastValue;
    presentQueue->Signal(s.fence.Get(), slot.fenceValue);
    slot.stripFence = strip ? slot.fenceValue : 0;
    slot.tintFence = tintRows ? slot.fenceValue : 0;
    slot.tintFrame = presentFrame;
    if (tracing) {
        trace::Present(slot.fenceValue, presentFrame, view.tanH,
                       static_cast<uint32_t>(source.Width), view.head.orientation);
    }

    slot.frame.slot = pick;
    slot.frame.width = static_cast<uint32_t>(shown.Width);
    slot.frame.height = shown.Height;
    slot.frame.sequence = slot.fenceValue;
    slot.frame.beforeUi = haveBeforeUi;
    slot.frame.hudNothing = hudNothing;
    slot.frame.clean = cleanWorld;
    for (int c = 0; c < 3; ++c) slot.frame.tint[c] = tintKept ? s.tint.colour()[c] : 0.0f;
    slot.frame.tint[3] = tintKept ? 1.0f : 0.0f;
    slot.frame.neutralUi = tintGuard;
    s.neutralUi = tintGuard;
    slot.frame.depth = depthCopied;
    slot.frame.view = view;
    // fsr_framegen.txt: the ticket of this eye's last FSR dispatch (render/FsrFrameGenGame.h).
    slot.frame.fgTicket = fsrfg::TicketAtPresent(view.pair != 0 ? view.eye : 1);
    slot.frame.fgGame = fgGame;
    ++s.stats.submitted;
    // fix/ui-window-handoff: failures past the first few, counted every 10 s while they go on.
    const uint64_t nowMs = GetTickCount64();
    if (s.failures.CountDue(nowMs)) {
        Log("capture: %u more copies of an image failed in the last 10 s (%u since the start; each "
            "cost its image only)",
            s.failures.pending, s.failures.total);
        s.failures.Taken(nowMs);
    }
}

bool Acquire(ID3D12Device* device, ID3D12DescriptorHeap* heap, uint32_t descriptorSize,
             Frame out[2], AcquireInfo* info) {
    State& s = GetState();
    // The game's present thread holds the lock only to pick a slot and to publish it (Submit),
    // never while recording; how long the XR thread waits is still measured.
    std::unique_lock lock(s.mutex, std::try_to_lock);
    if (!lock.owns_lock()) {
        LARGE_INTEGER before{}, after{}, frequency{};
        QueryPerformanceCounter(&before);
        lock.lock();
        QueryPerformanceCounter(&after);
        QueryPerformanceFrequency(&frequency);
        if (info && frequency.QuadPart) {
            info->lockWaitUs = static_cast<uint32_t>((after.QuadPart - before.QuadPart) *
                                                     1000000 / frequency.QuadPart);
        }
    }
    if (!device || !heap || !out || !s.fence) {
        return false;
    }
    const uint64_t completed = s.fence->GetCompletedValue();
    pairpick::SlotInfo infos[kSlots];
    for (int i = 0; i < kSlots; ++i) {
        const Slot& slot = s.slots[i];
        infos[i].fence = slot.fenceValue;
        infos[i].ready = slot.fenceValue && slot.fenceValue <= completed;
        infos[i].pair = slot.frame.view.pair;
        infos[i].eye = slot.frame.view.eye;
    }
    const pairpick::Pick pick = pairpick::Choose(infos, kSlots, s.held);
    if (info) info->why = pick.why;
    const int* best = pick.best;
    switch (pick.why) {
        case pairpick::Why::NoNewImage: ++s.stats.noNewImage; break;
        case pairpick::Why::WaitPartner: ++s.stats.waitPartner; break;
        case pairpick::Why::CopyLate: ++s.stats.copyLate; break;
        case pairpick::Why::Nothing: ++s.stats.nothing; break;
        case pairpick::Why::New: s.stats.shownImages += static_cast<uint64_t>(pick.newImages); break;
    }
    if (best[0] < 0 || best[1] < 0) {
        return false;
    }
    if (best[0] == s.held[0] && best[1] == s.held[1]) {
        ++s.stats.repeated;
    } else {
        for (int eye = 0; eye < 2; ++eye) {
            const D3D12_RESOURCE_DESC desc = s.slots[best[eye]].texture->GetDesc();
            D3D12_SHADER_RESOURCE_VIEW_DESC srv{};
            srv.Format = desc.Format;
            srv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
            srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
            srv.Texture2D.MipLevels = 1;
            D3D12_CPU_DESCRIPTOR_HANDLE handle = heap->GetCPUDescriptorHandleForHeapStart();
            handle.ptr += static_cast<SIZE_T>(best[eye]) * descriptorSize;
            device->CreateShaderResourceView(s.slots[best[eye]].texture.Get(), &srv, handle);
            // The UI target from before the UI pass kSlots further on, and from after it
            // 2 * kSlots further on (render/HudSplit.h), each in its own format.
            const Slot& slot = s.slots[best[eye]];
            ID3D12Resource* const beforeUi = slot.beforeIsImage ? slot.texture.Get() : slot.beforeUi.Get();
            if (slot.frame.beforeUi && beforeUi && slot.afterUi) {
                ID3D12Resource* const split[2] = {beforeUi, slot.afterUi.Get()};
                for (int k = 0; k < 2; ++k) {
                    D3D12_SHADER_RESOURCE_VIEW_DESC view = srv;
                    view.Format = split[k]->GetDesc().Format;
                    handle.ptr += static_cast<SIZE_T>(kSlots) * descriptorSize;
                    device->CreateShaderResourceView(split[k], &view, handle);
                }
            }
            s.held[eye] = best[eye];
        }
        ++s.stats.shown;
    }
    out[0] = s.slots[best[0]].frame;
    out[1] = s.slots[best[1]].frame;
    return true;
}

Stats GetStats() {
    State& s = GetState();
    std::lock_guard lock(s.mutex);
    return s.stats;
}

ID3D12Resource* SlotTexture(int slot) {
    if (slot < 0 || slot >= kSlots) {
        return nullptr;
    }
    State& s = GetState();
    std::lock_guard lock(s.mutex);
    return s.slots[slot].texture.Get();
}

ID3D12Resource* SlotUiAfter(int slot) {
    if (slot < 0 || slot >= kSlots) {
        return nullptr;
    }
    State& s = GetState();
    std::lock_guard lock(s.mutex);
    const Slot& held = s.slots[slot];
    return held.frame.beforeUi && (held.beforeIsImage || held.beforeUi) && held.afterUi ? held.afterUi.Get()
                                                                                        : nullptr;
}

ID3D12Resource* SlotDepth(int slot) {
    if (slot < 0 || slot >= kSlots) {
        return nullptr;
    }
    State& s = GetState();
    std::lock_guard lock(s.mutex);
    return s.slots[slot].frame.depth ? s.slots[slot].depth.Texture() : nullptr;
}

}  // namespace tsv::capture
