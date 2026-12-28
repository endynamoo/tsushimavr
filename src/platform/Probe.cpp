// D3D12 observation probe for Ghost of Tsushima.
//
// Read-only: it counts, logs, and snapshots upload-heap constant buffers.
// It never forces a resource state, never re-records a command list, and never
// touches game memory. Everything it learns is written next to the DLL.

#include <thread>
#include "platform/Probe.h"
#include "platform/SliceProbe.h"
#include "core/SwitchFiles.h"

#include <d3d12.h>
#include <dxgi1_6.h>
#include <share.h>
#include <tlhelp32.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include <safetyhook.hpp>

#include "common/Ini.h"
#include "core/ModSwitches.h"
#include "common/Log.h"
#include "core/GameBuild.h"
#include "debug/DebugTools.h"
#include "game/AudioProbe.h"
#include "game/CameraProbe.h"
#include "game/EnemyScan.h"
#include "game/FlatFastForwardGame.h"
#include "game/GameSound.h"
#include "game/ProxyBody.h"
#include "game/ProxyInput.h"
#include "game/SplashSkipGame.h"
#include "game/TitleBackgroundGame.h"
#include "game/TitleSceneGame.h"
#include "game/StoryProbeGame.h"
#include "game/BattlefieldDeadGame.h"
#include "game/SystemicDumpGame.h"
#include "game/JinBuffsGame.h"
#include "game/InstructionHook.h"
#include "game/MeleePhysics.h"
#include "game/BowPhysics.h"
#include "game/ModSaveGame.h"
#include "platform/CrashFormat.h"
#include "platform/CrashGuard.h"
#include "platform/ExitGuard.h"
#include "platform/MemoryScan.h"
#include "platform/PageGuard.h"
#include "platform/DrawTrace.h"
#include "platform/FrameTimeMeter.h"
#include "render/HudSplit.h"
#include "render/UiCapture.h"  // vr-ui-capture
#include "render/MainDepth.h"
#include "render/HeadsetResolutionGame.h"
#include "platform/FocusGuard.h"
#include "platform/PatternScan.h"
#include "platform/VTable.h"
#include "xr/HeadTracking.h"

namespace tsv::probe {
namespace {

// ---------------------------------------------------------------- config

struct Config {
    // Diagnostics are opt-in: the list hooks take a global lock on every root
    // CBV call and nothing in the VR path reads their output.
    bool dumpCbvs = false;
    bool logModules = true;
    bool hookList = false;
    bool hookDescriptors = false;
    int maxSnapshotsPerSec = 4000;
    int snapshotBytes = 256;
    int statsEveryPresents = 300;
    int sweepIntervalMs = 0;
    int cameraLogsPerSec = 4;
} g_cfg;

std::wstring g_dir;
std::wstring g_iniPath;

// ---------------------------------------------------------------- counters

std::atomic<uint64_t> g_frame{0};
std::atomic<uint64_t> g_presents{0};
std::atomic<uint64_t> g_eclCalls{0};
std::atomic<uint64_t> g_cbvCalls{0};
std::atomic<uint64_t> g_rootConstCalls{0};
std::atomic<uint64_t> g_cbvUnknown{0};
std::atomic<uint64_t> g_snapshots{0};
std::atomic<uint64_t> g_rtCalls{0};
std::atomic<uint32_t> g_deviceCount{0};
std::atomic<uint32_t> g_queueCount{0};
std::atomic<uint32_t> g_swapchainCount{0};
std::atomic<uint64_t> g_lastPresentTick{0};
std::atomic<uint64_t> g_presentsAtLastStats{0};
std::atomic<ID3D12Device*> g_gameDevice{nullptr};
std::atomic<ID3D12CommandQueue*> g_gameQueue{nullptr};
std::atomic<ID3D12CommandQueue*> g_presentQueue{nullptr};
std::atomic<probe::PresentCallback> g_presentCallback{nullptr};
std::atomic<probe::PresentTimer> g_presentTimer{nullptr};  // B13-perf (SetPresentTimer)

// ---------------------------------------------------------------- upload map

struct UploadBuffer {
    uint64_t base = 0;
    uint64_t size = 0;
    const uint8_t* cpu = nullptr;
};

std::mutex g_uploadMutex;
std::map<uint64_t, UploadBuffer> g_uploads;

// ---------------------------------------------------------------- buffers

// Every buffer resource the device creates, keyed by its GPU VA range. A CBV
// BufferLocation is classified through this table, which also records whether
// the memory is CPU-visible. DEFAULT-heap memory is never mapped or read.
struct TrackedBuffer {
    uint64_t base = 0;
    uint64_t size = 0;
    uint8_t* cpu = nullptr;
    uint32_t heapType = 0;
    uint32_t announced = 0;
};

constexpr uint32_t kMaxTrackedBuffers = 16384;

std::mutex g_bufferMutex;
TrackedBuffer g_buffers[kMaxTrackedBuffers];
uint32_t g_bufferCount = 0;
std::atomic<uint32_t> g_bufferOverflow{0};

// Returns true only when [address, address+size) is committed, readable, and
// free of guard pages. VirtualQuery never faults, so this is safe to call on a
// random GPU VA or a stale CPU pointer.
bool IsReadableRange(const void* address, size_t size) {
    if (!address || size == 0) {
        return false;
    }
    uintptr_t cursor = reinterpret_cast<uintptr_t>(address);
    const uintptr_t end = cursor + size;
    if (end < cursor) {
        return false;
    }
    while (cursor < end) {
        MEMORY_BASIC_INFORMATION info{};
        if (VirtualQuery(reinterpret_cast<void*>(cursor), &info, sizeof(info)) !=
            sizeof(info)) {
            return false;
        }
        if (info.State != MEM_COMMIT ||
            (info.Protect & (PAGE_NOACCESS | PAGE_GUARD)) != 0) {
            return false;
        }
        const uintptr_t regionEnd =
            reinterpret_cast<uintptr_t>(info.BaseAddress) + info.RegionSize;
        if (regionEnd <= cursor) {
            return false;
        }
        cursor = regionEnd;
    }
    return true;
}

void RegisterBufferResource(ID3D12Resource* resource, const D3D12_RESOURCE_DESC* desc,
                            const D3D12_HEAP_PROPERTIES* knownHeap) {
    if (!resource || !desc || desc->Dimension != D3D12_RESOURCE_DIMENSION_BUFFER) {
        return;
    }
    D3D12_HEAP_PROPERTIES heapProps{};
    if (knownHeap) {
        heapProps = *knownHeap;
    } else if (FAILED(resource->GetHeapProperties(&heapProps, nullptr))) {
        return;
    }
    const uint64_t base = resource->GetGPUVirtualAddress();
    if (!base || !desc->Width) {
        return;
    }

    TrackedBuffer entry{};
    entry.base = base;
    entry.size = desc->Width;
    entry.heapType = static_cast<uint32_t>(heapProps.Type);
    if (heapProps.Type == D3D12_HEAP_TYPE_UPLOAD ||
        heapProps.Type == D3D12_HEAP_TYPE_READBACK) {
        // Persistently CPU-visible (the probe never Unmaps it). READBACK data is
        // only meaningful after the game copies into it; reading it is harmless.
        void* cpu = nullptr;
        const D3D12_RANGE readRange{0, 0};
        if (SUCCEEDED(resource->Map(0, &readRange, &cpu)) && cpu) {
            entry.cpu = static_cast<uint8_t*>(cpu);
            if (heapProps.Type == D3D12_HEAP_TYPE_UPLOAD) {
                sliceprobe::NoteUpload(base, desc->Width, cpu);  // slice.txt only
            }
        }
    }
    // DEFAULT heaps keep cpu == nullptr: no Map, no GPU-VA dereference.

    std::lock_guard lock(g_bufferMutex);
    uint32_t index = 0;
    while (index < g_bufferCount && g_buffers[index].base < entry.base) {
        ++index;
    }
    if (index < g_bufferCount && g_buffers[index].base == entry.base) {
        entry.announced = g_buffers[index].announced;
        g_buffers[index] = entry;
        return;
    }
    if (g_bufferCount >= kMaxTrackedBuffers) {
        g_bufferOverflow.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    std::memmove(&g_buffers[index + 1], &g_buffers[index],
                 (g_bufferCount - index) * sizeof(TrackedBuffer));
    g_buffers[index] = entry;
    ++g_bufferCount;
}

bool FindBuffer(uint64_t va, TrackedBuffer* out) {
    std::lock_guard lock(g_bufferMutex);
    uint32_t lo = 0;
    uint32_t hi = g_bufferCount;
    while (lo < hi) {
        const uint32_t mid = (lo + hi) / 2;
        if (g_buffers[mid].base <= va) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    if (lo == 0) {
        return false;
    }
    const TrackedBuffer& buffer = g_buffers[lo - 1];
    if (va < buffer.base || va >= buffer.base + buffer.size) {
        return false;
    }
    *out = buffer;
    return true;
}

// True the first time a DEFAULT-heap buffer is reported (and false after).
bool MarkBufferAnnounced(uint64_t base) {
    std::lock_guard lock(g_bufferMutex);
    uint32_t index = 0;
    while (index < g_bufferCount && g_buffers[index].base < base) {
        ++index;
    }
    if (index >= g_bufferCount || g_buffers[index].base != base) {
        return false;
    }
    if (g_buffers[index].announced) {
        return false;
    }
    g_buffers[index].announced = 1;
    return true;
}

uint32_t TrackedBufferCount() {
    std::lock_guard lock(g_bufferMutex);
    return g_bufferCount;
}

struct ViewPatch {
    uint64_t va = 0;
    size_t offset = 0;
    float delta[3]{};
    uint64_t tick = 0;
    bool active = false;
};
std::mutex g_viewPatchMutex;
ViewPatch g_viewPatch;

const UploadBuffer* FindUpload(D3D12_GPU_VIRTUAL_ADDRESS va);

void RefreshViewPatch() {
    static uint64_t lastCheck = 0;
    const uint64_t now = GetTickCount64();
    if (now - lastCheck < 500) {
        return;
    }
    lastCheck = now;
    switches::Stream file(g_dir, L"view_patch.txt");
    ViewPatch next{};
    if (file) {
        std::string text;
        std::getline(file, text);
        unsigned long long va = 0;
        unsigned long long offset = 0;
        float dx = 0.0f, dy = 0.0f, dz = 0.0f;
        if (std::sscanf(text.c_str(), "%llx %llx %f %f %f", &va, &offset, &dx, &dy, &dz) == 5) {
            next.va = va;
            next.offset = static_cast<size_t>(offset);
            next.delta[0] = dx;
            next.delta[1] = dy;
            next.delta[2] = dz;
            next.active = true;
            next.tick = now;
        }
    }
    std::lock_guard lock(g_viewPatchMutex);
    const bool changed = next.active != g_viewPatch.active || next.va != g_viewPatch.va ||
                         next.offset != g_viewPatch.offset;
    g_viewPatch = next;
    if (changed && next.active) {
        Log("viewpatch: va=%p off=0x%zX delta=(%.1f,%.1f,%.1f)",
            reinterpret_cast<void*>(next.va), next.offset, next.delta[0], next.delta[1],
            next.delta[2]);
    }
}

void ApplyViewPatch() {
    RefreshViewPatch();
    ViewPatch patch{};
    {
        std::lock_guard patchLock(g_viewPatchMutex);
        patch = g_viewPatch;
    }
    if (!patch.active || !patch.va) {
        return;
    }
    const UploadBuffer* buffer = FindUpload(patch.va);
    if (!buffer || !buffer->cpu) {
        return;
    }
    const uint64_t offset = patch.va - buffer->base;
    if (offset + patch.offset + 64 > buffer->size) {
        return;
    }
    float* m = reinterpret_cast<float*>(
        const_cast<uint8_t*>(buffer->cpu) + offset + patch.offset);
    m[12] += patch.delta[0];
    m[13] += patch.delta[1];
    m[14] += patch.delta[2];
}

// ---------------------------------------------------------------- cbv dump

#pragma pack(push, 1)
struct CbvRecord {
    uint64_t frame;
    uint64_t va;      // GPU VA, or 0x8000'0000'0000'0000 | (root << 32) | offset
    uint64_t tickMs;
    uint32_t hash;
    uint32_t size;
    uint8_t data[256];
};
#pragma pack(pop)

#pragma pack(push, 1)
struct CbvHeader {
    char magic[8];  // "TSVCBV1\0"
    uint32_t version;
    uint32_t recordSize;
    uint32_t sampleBytes;
    uint32_t reserved;
};
#pragma pack(pop)

std::mutex g_cbvMutex;
FILE* g_cbvFile = nullptr;
std::mutex g_hashMutex;
std::unordered_map<uint64_t, uint32_t> g_lastHash;
std::atomic<uint32_t> g_recordsThisSecond{0};
std::atomic<uint64_t> g_rateWindowTick{0};

// ---------------------------------------------------------------- originals

SafetyHookInline g_createDeviceHook;
bool g_deviceExportHooked = false;

using PFN_CreateCommandQueue = HRESULT(STDMETHODCALLTYPE*)(ID3D12Device*,
                                                           const D3D12_COMMAND_QUEUE_DESC*,
                                                           REFIID, void**);
using PFN_CreateCommandList = HRESULT(STDMETHODCALLTYPE*)(ID3D12Device*, UINT,
                                                          D3D12_COMMAND_LIST_TYPE,
                                                          ID3D12CommandAllocator*,
                                                          ID3D12PipelineState*, REFIID, void**);
using PFN_CreateCommittedResource = HRESULT(STDMETHODCALLTYPE*)(
    ID3D12Device*, const D3D12_HEAP_PROPERTIES*, D3D12_HEAP_FLAGS,
    const D3D12_RESOURCE_DESC*, D3D12_RESOURCE_STATES, const D3D12_CLEAR_VALUE*,
    REFIID, void**);
using PFN_CreatePlacedResource = HRESULT(STDMETHODCALLTYPE*)(
    ID3D12Device*, ID3D12Heap*, UINT64, const D3D12_RESOURCE_DESC*,
    D3D12_RESOURCE_STATES, const D3D12_CLEAR_VALUE*, REFIID, void**);
using PFN_ExecuteCommandLists = void(STDMETHODCALLTYPE*)(ID3D12CommandQueue*, UINT,
                                                         ID3D12CommandList* const*);
using PFN_SetGraphicsRootCbv = void(STDMETHODCALLTYPE*)(ID3D12GraphicsCommandList*, UINT,
                                                        D3D12_GPU_VIRTUAL_ADDRESS);
using PFN_SetGraphicsRoot32 = void(STDMETHODCALLTYPE*)(ID3D12GraphicsCommandList*, UINT, UINT,
                                                       const void*, UINT);
using PFN_SetGraphicsRootDescriptorTable = void(STDMETHODCALLTYPE*)(
    ID3D12GraphicsCommandList*, UINT, D3D12_GPU_DESCRIPTOR_HANDLE);
using PFN_SetDescriptorHeaps = void(STDMETHODCALLTYPE*)(ID3D12GraphicsCommandList*, UINT,
                                                        ID3D12DescriptorHeap* const*);
using PFN_OMSetRenderTargets = void(STDMETHODCALLTYPE*)(ID3D12GraphicsCommandList*, UINT,
                                                        const D3D12_CPU_DESCRIPTOR_HANDLE*, BOOL,
                                                        const D3D12_CPU_DESCRIPTOR_HANDLE*);
using PFN_CreateDescriptorHeap = HRESULT(STDMETHODCALLTYPE*)(ID3D12Device*,
                                                             const D3D12_DESCRIPTOR_HEAP_DESC*,
                                                             REFIID, void**);
using PFN_CreateConstantBufferView = void(STDMETHODCALLTYPE*)(ID3D12Device*,
                                                              const D3D12_CONSTANT_BUFFER_VIEW_DESC*,
                                                              D3D12_CPU_DESCRIPTOR_HANDLE);
using PFN_CreateSwapChain = HRESULT(STDMETHODCALLTYPE*)(IDXGIFactory*, IUnknown*,
                                                       DXGI_SWAP_CHAIN_DESC*,
                                                       IDXGISwapChain**);
using PFN_CreateSwapChainForHwnd = HRESULT(STDMETHODCALLTYPE*)(
    IDXGIFactory2*, IUnknown*, HWND, const DXGI_SWAP_CHAIN_DESC1*,
    const DXGI_SWAP_CHAIN_FULLSCREEN_DESC*, IDXGIOutput*, IDXGISwapChain1**);
using PFN_CreateSwapChainForComposition = HRESULT(STDMETHODCALLTYPE*)(
    IDXGIFactory2*, IUnknown*, const DXGI_SWAP_CHAIN_DESC1*, IDXGIOutput*,
    IDXGISwapChain1**);
using PFN_Present = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT);
using PFN_Present1 = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain1*, UINT, UINT,
                                                 const DXGI_PRESENT_PARAMETERS*);

PFN_CreateCommandQueue g_createCommandQueue = nullptr;
PFN_CreateCommandList g_createCommandList = nullptr;
PFN_CreateCommittedResource g_createCommittedResource = nullptr;
PFN_CreatePlacedResource g_createPlacedResource = nullptr;
PFN_ExecuteCommandLists g_executeCommandLists = nullptr;
PFN_SetGraphicsRootCbv g_setGraphicsRootCbv = nullptr;
PFN_SetGraphicsRoot32 g_setGraphicsRoot32 = nullptr;
PFN_SetGraphicsRootDescriptorTable g_setGraphicsRootDescriptorTable = nullptr;
PFN_SetDescriptorHeaps g_setDescriptorHeaps = nullptr;
PFN_OMSetRenderTargets g_omSetRenderTargets = nullptr;
PFN_CreateDescriptorHeap g_createDescriptorHeap = nullptr;
PFN_CreateConstantBufferView g_createConstantBufferView = nullptr;
PFN_CreateSwapChain g_createSwapChain = nullptr;
PFN_CreateSwapChainForHwnd g_createSwapChainForHwnd = nullptr;
PFN_CreateSwapChainForComposition g_createSwapChainForComposition = nullptr;
// Trampolines of the inline Present hooks. Published right after the hook is
// created, so a thread that enters the detour first waits for them.
std::atomic<PFN_Present> g_present{nullptr};
std::atomic<PFN_Present1> g_present1{nullptr};
thread_local int t_presentDepth = 0;

VTablePatch g_deviceQueueCreatePatch;   // ID3D12Device::CreateCommandQueue (8)
VTablePatch g_deviceCreateListPatch;    // ID3D12Device::CreateCommandList (12)
VTablePatch g_deviceDescHeapPatch;      // ID3D12Device::CreateDescriptorHeap (14)
VTablePatch g_deviceCbvPatch;           // ID3D12Device::CreateConstantBufferView (17)
VTablePatch g_deviceCommittedPatch;     // ID3D12Device::CreateCommittedResource (27)
VTablePatch g_devicePlacedPatch;        // ID3D12Device::CreatePlacedResource (29)
VTablePatch g_queueEclPatch;            // ID3D12CommandQueue::ExecuteCommandLists (10)
VTablePatch g_listCbvPatch;             // SetGraphicsRootConstantBufferView (38)
VTablePatch g_listRoot32Patch;          // SetGraphicsRoot32BitConstants (36)
VTablePatch g_factoryCreatePatch;       // IDXGIFactory::CreateSwapChain (10)
VTablePatch g_factoryHwndPatch;         // CreateSwapChainForHwnd (15)
VTablePatch g_factoryCompositionPatch;  // CreateSwapChainForComposition (24)
SafetyHookInline g_presentHook;         // IDXGISwapChain::Present (vtable 8)
SafetyHookInline g_present1Hook;        // IDXGISwapChain1::Present1 (vtable 22)
// resolution.txt (render/HeadsetResolutionGame.h): only with the file.
SafetyHookInline g_resizeHook;          // IDXGISwapChain::ResizeBuffers (vtable 13)
SafetyHookInline g_resize1Hook;         // IDXGISwapChain3::ResizeBuffers1 (vtable 39)

bool g_queueVtablePatched = false;
bool g_factoryVtablePatched = false;
bool g_swapchainHooked = false;

// Every ID3D12GraphicsCommandListN interface has its own vtable; patch each
// distinct one the game creates a list from, once.
std::mutex g_listVtableMutex;
std::unordered_set<void*> g_listVtables;
std::atomic<uint32_t> g_listVtableCount{0};
std::atomic<uint64_t> g_tableCalls{0};
std::atomic<uint64_t> g_tableCbvHits{0};

// Descriptor tracking: CBV descriptors by CPU handle, and heaps by GPU range.
struct CbvDescriptor {
    D3D12_GPU_VIRTUAL_ADDRESS va = 0;
    uint32_t size = 0;
};

struct TrackedHeap {
    ID3D12DescriptorHeap* heapBorrowed = nullptr;  // logged only, never dereferenced
    D3D12_CPU_DESCRIPTOR_HANDLE cpuStart{};
    D3D12_GPU_DESCRIPTOR_HANDLE gpuStart{};
    uint32_t increment = 0;
    uint32_t count = 0;
    D3D12_DESCRIPTOR_HEAP_TYPE type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    D3D12_DESCRIPTOR_HEAP_FLAGS flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
};

std::mutex g_descMutex;
std::unordered_map<size_t, CbvDescriptor> g_cbvDescriptors;
std::vector<TrackedHeap> g_heaps;  // sorted by gpuStart.ptr
std::atomic<uint64_t> g_tableUnknownVa{0};
std::atomic<uint64_t> g_defaultCbvHits{0};
std::atomic<uint64_t> g_cameraReports{0};

// Root CBVs are deferred until ExecuteCommandLists: some engines bind the slot
// first and fill the upload buffer later in the frame, so reading at bind time
// captures the previous frame (or zeros).
std::mutex g_pendingMutex;
std::unordered_map<ID3D12GraphicsCommandList*, std::vector<uint64_t>> g_pendingCbvs;
std::atomic<uint64_t> g_tableHeapHits{0};
std::atomic<uint64_t> g_tableNoHeap{0};
std::atomic<uint64_t> g_tableDescriptors{0};

// ---------------------------------------------------------------- helpers

std::wstring ModuleDir(HMODULE self) {
    wchar_t path[MAX_PATH]{};
    GetModuleFileNameW(self, path, MAX_PATH);
    std::wstring dir(path);
    const auto slash = dir.find_last_of(L"\\/");
    if (slash != std::wstring::npos) {
        dir.resize(slash + 1);
    }
    return dir;
}

uint32_t Fnv1a(const uint8_t* data, size_t size) {
    uint32_t hash = 2166136261u;
    for (size_t i = 0; i < size; ++i) {
        hash ^= data[i];
        hash *= 16777619u;
    }
    return hash;
}

void OpenCbvFile() {
    if (!g_cfg.dumpCbvs) {
        return;
    }
    const std::wstring path = g_dir + L"tsushimavr_cbv.bin";
    char narrow[MAX_PATH * 4]{};
    WideCharToMultiByte(CP_UTF8, 0, path.c_str(), -1, narrow, sizeof(narrow), nullptr, nullptr);
    g_cbvFile = _fsopen(narrow, "wb", _SH_DENYNO);
    if (!g_cbvFile) {
        Log("cbv: cannot open %ls", path.c_str());
        return;
    }
    CbvHeader header{};
    std::memcpy(header.magic, "TSVCBV1", 8);
    header.version = 1;
    header.recordSize = sizeof(CbvRecord);
    header.sampleBytes = 256;
    std::fwrite(&header, sizeof(header), 1, g_cbvFile);
    std::fflush(g_cbvFile);
    Log("cbv: dumping to %ls (record=%zu bytes)", path.c_str(), sizeof(CbvRecord));
}

void CloseCbvFile() {
    std::lock_guard lock(g_cbvMutex);
    if (g_cbvFile) {
        std::fclose(g_cbvFile);
        g_cbvFile = nullptr;
    }
}

const UploadBuffer* FindUpload(D3D12_GPU_VIRTUAL_ADDRESS va) {
    std::lock_guard lock(g_uploadMutex);
    auto it = g_uploads.upper_bound(va);
    if (it == g_uploads.begin()) {
        return nullptr;
    }
    --it;
    const UploadBuffer& buffer = it->second;
    if (va >= buffer.base && va < buffer.base + buffer.size) {
        return &it->second;
    }
    return nullptr;
}

void RegisterUpload(ID3D12Resource* resource, const D3D12_RESOURCE_DESC* desc) {
    if (!resource || !desc || desc->Dimension != D3D12_RESOURCE_DIMENSION_BUFFER) {
        return;
    }
    D3D12_HEAP_PROPERTIES heapProps{};
    if (FAILED(resource->GetHeapProperties(&heapProps, nullptr)) ||
        heapProps.Type != D3D12_HEAP_TYPE_UPLOAD) {
        return;
    }
    const uint64_t base = resource->GetGPUVirtualAddress();
    if (!base || !desc->Width) {
        return;
    }
    // RegisterBufferResource already mapped the resource; reuse that pointer so
    // the probe never issues a second Map for the same allocation.
    const uint8_t* cpu = nullptr;
    TrackedBuffer tracked{};
    if (FindBuffer(base, &tracked) && tracked.cpu) {
        cpu = tracked.cpu;
    } else {
        void* mapped = nullptr;
        const D3D12_RANGE readRange{0, 0};
        if (FAILED(resource->Map(0, &readRange, &mapped)) || !mapped) {
            return;
        }
        cpu = static_cast<const uint8_t*>(mapped);
    }
    std::lock_guard lock(g_uploadMutex);
    if (g_uploads.size() < 200000) {
        g_uploads[base] = UploadBuffer{base, desc->Width, cpu};
    }
}

void WriteSnapshot(uint64_t key, const void* data, size_t size) {
    const uint64_t now = GetTickCount64();
    uint64_t window = g_rateWindowTick.load(std::memory_order_relaxed);
    if (now - window >= 1000) {
        if (g_rateWindowTick.compare_exchange_strong(window, now)) {
            g_recordsThisSecond = 0;
        }
    }
    if (g_recordsThisSecond.load(std::memory_order_relaxed) >=
        static_cast<uint32_t>(g_cfg.maxSnapshotsPerSec)) {
        return;
    }
    ++g_recordsThisSecond;

    CbvRecord record{};
    record.frame = g_frame.load(std::memory_order_relaxed);
    record.va = key;
    record.tickMs = now;
    record.hash = Fnv1a(static_cast<const uint8_t*>(data), size);
    record.size = static_cast<uint32_t>(size);
    std::memcpy(record.data, data, size);

    {
        std::lock_guard lock(g_cbvMutex);
        if (g_cbvFile) {
            std::fwrite(&record, sizeof(record), 1, g_cbvFile);
            if ((g_snapshots.load(std::memory_order_relaxed) & 0xFF) == 0) {
                std::fflush(g_cbvFile);
            }
        }
    }
    ++g_snapshots;
}

// ---------------------------------------------------------------- camera oracle

enum class BasisSource { kRoot32, kRootCbv, kTable, kUpload };

const char* SourceName(BasisSource source) {
    switch (source) {
        case BasisSource::kRoot32:
            return "root32";
        case BasisSource::kRootCbv:
            return "root";
        case BasisSource::kTable:
            return "table";
        case BasisSource::kUpload:
            return "upload";
    }
    return "?";
}

struct BasisMatch {
    size_t offset = 0;
    float position[3]{};
    float dots[6]{};
};

// A view matrix is either row-major (rows hold right/up/forward) or
// column-major (columns do); accept whichever orientation matches the palette.
bool FindCameraBasis(const uint8_t* data, size_t size, size_t step,
                     const camera::Snapshot& snapshot, BasisMatch* out) {
    if (!data || size < 64 || step < 4) {
        return false;
    }
    const float sx = snapshot.right[0], sy = snapshot.right[1], sz = snapshot.right[2];
    const float tx = snapshot.up[0], ty = snapshot.up[1], tz = snapshot.up[2];
    const float wx = snapshot.forward[0], wy = snapshot.forward[1], wz = snapshot.forward[2];
    for (size_t offset = 0; offset + 64 <= size; offset += step) {
        const float* m = reinterpret_cast<const float*>(data + offset);
        const float rl2 = m[0] * m[0] + m[1] * m[1] + m[2] * m[2];
        const float ul2 = m[4] * m[4] + m[5] * m[5] + m[6] * m[6];
        const float fl2 = m[8] * m[8] + m[9] * m[9] + m[10] * m[10];
        // Squared-length reject first: most 16-byte windows are not a basis at
        // all, and the full test costs three sqrt calls.
        if (rl2 < 0.8f || rl2 > 1.25f || ul2 < 0.8f || ul2 > 1.25f || fl2 < 0.8f ||
            fl2 > 1.25f) {
            continue;
        }
        const float rl = std::sqrt(rl2);
        const float ul = std::sqrt(ul2);
        const float fl = std::sqrt(fl2);
        if (std::fabs(rl - 1.0f) > 0.05f || std::fabs(ul - 1.0f) > 0.05f ||
            std::fabs(fl - 1.0f) > 0.05f) {
            continue;
        }
        const float rr = std::fabs(m[0] * sx + m[1] * sy + m[2] * sz);
        const float uu = std::fabs(m[4] * tx + m[5] * ty + m[6] * tz);
        const float ff = std::fabs(m[8] * wx + m[9] * wy + m[10] * wz);
        const float cr = std::fabs(m[0] * sx + m[4] * sy + m[8] * sz);
        const float cu = std::fabs(m[1] * tx + m[5] * ty + m[9] * tz);
        const float cf = std::fabs(m[2] * wx + m[6] * wy + m[10] * wz);
        if ((rr > 0.95f && uu > 0.95f && ff > 0.95f) ||
            (cr > 0.95f && cu > 0.95f && cf > 0.95f)) {
            out->offset = offset;
            out->position[0] = m[12];
            out->position[1] = m[13];
            out->position[2] = m[14];
            out->dots[0] = rr;
            out->dots[1] = uu;
            out->dots[2] = ff;
            out->dots[3] = cr;
            out->dots[4] = cu;
            out->dots[5] = cf;
            return true;
        }
    }
    return false;
}

// At most cameraLogsPerSec match lines, and each distinct location at most once
// every 2 s. Both are fixed-size and allocation-free.
std::atomic<uint64_t> g_cameraLogWindowTick{0};
std::atomic<uint32_t> g_cameraLogsInWindow{0};

bool CameraLogAllowed() {
    if (g_cfg.cameraLogsPerSec <= 0) {
        return false;
    }
    const uint64_t now = GetTickCount64();
    uint64_t window = g_cameraLogWindowTick.load(std::memory_order_relaxed);
    if (now - window >= 1000) {
        if (g_cameraLogWindowTick.compare_exchange_strong(window, now)) {
            g_cameraLogsInWindow.store(0, std::memory_order_relaxed);
        }
    }
    return g_cameraLogsInWindow.fetch_add(1, std::memory_order_relaxed) <
           static_cast<uint32_t>(g_cfg.cameraLogsPerSec);
}

struct CameraLogSlot {
    uint64_t key = 0;
    uint64_t tick = 0;
};

constexpr uint32_t kCameraLogSlots = 64;
CameraLogSlot g_cameraLogSlots[kCameraLogSlots];
std::mutex g_cameraLogSlotMutex;

bool CameraLogFresh(uint64_t key) {
    const uint64_t now = GetTickCount64();
    std::lock_guard lock(g_cameraLogSlotMutex);
    CameraLogSlot* oldest = &g_cameraLogSlots[0];
    for (CameraLogSlot& slot : g_cameraLogSlots) {
        if (slot.key == key && slot.tick != 0 && now - slot.tick < 2000) {
            return false;
        }
        if (slot.tick < oldest->tick) {
            oldest = &slot;
        }
    }
    oldest->key = key;
    oldest->tick = now;
    return true;
}

void ReportCameraBasis(BasisSource source, uint64_t table, size_t descriptor,
                       D3D12_GPU_VIRTUAL_ADDRESS va, const BasisMatch& match) {
    const uint64_t key = (va ^ (static_cast<uint64_t>(match.offset) << 1) ^
                          (static_cast<uint64_t>(descriptor) * 0x9E3779B97F4A7C15ull) ^
                          (table >> 4)) |
                         1;
    if (!CameraLogFresh(key) || !CameraLogAllowed()) {
        return;
    }
    ++g_cameraReports;
    Log("cbv: camera basis table=0x%llX desc=0x%zX va=%p offset=0x%zX "
        "dots=%.2f/%.2f/%.2f col=%.2f/%.2f/%.2f t=(%.2f,%.2f,%.2f) src=%s",
        static_cast<unsigned long long>(table), descriptor, reinterpret_cast<void*>(va),
        match.offset, match.dots[0], match.dots[1], match.dots[2], match.dots[3],
        match.dots[4], match.dots[5], match.position[0], match.position[1],
        match.position[2], SourceName(source));
}

// Per-buffer gate for the read/hash path: one look per 50 ms is plenty for a
// debug oracle and bounds the cost of ring buffers rebound every frame.
struct ScanWindowSlot {
    uint64_t key = 0;
    uint64_t tick = 0;
};

constexpr uint32_t kScanWindowSlots = 1024;
ScanWindowSlot g_scanWindows[kScanWindowSlots];
std::mutex g_scanWindowMutex;

bool ScanWindowOpen(uint64_t key) {
    if (!key) {
        return true;
    }
    const uint64_t now = GetTickCount64();
    const uint32_t slot =
        static_cast<uint32_t>((key * 0x9E3779B97F4A7C15ull) >> 54) & (kScanWindowSlots - 1);
    std::lock_guard lock(g_scanWindowMutex);
    ScanWindowSlot& window = g_scanWindows[slot];
    if (window.key == key && now - window.tick < 50) {
        return false;
    }
    window.key = key;
    window.tick = now;
    return true;
}

void ScanCbvForCamera(BasisSource source, uint64_t table, size_t descriptor,
                      D3D12_GPU_VIRTUAL_ADDRESS va, const uint8_t* data, size_t size) {
    if (!data || size < 64) {
        return;
    }
    camera::Snapshot snapshot{};
    if (!camera::GetSnapshot(&snapshot)) {
        return;
    }
    BasisMatch match{};
    if (FindCameraBasis(data, size, 4, snapshot, &match)) {
        ReportCameraBasis(source, table, descriptor, va, match);
    }
}

// A CBV that resolves to a DEFAULT-heap buffer. Its contents cannot be read
// without a command-list copy (which the probe refuses to record), so report
// it once and leave the resource untouched.
void NoteUnreadableCbv(D3D12_GPU_VIRTUAL_ADDRESS va, uint64_t table, size_t descriptor) {
    TrackedBuffer buffer{};
    if (!FindBuffer(va, &buffer) || buffer.cpu) {
        return;
    }
    ++g_defaultCbvHits;
    if (!CameraLogAllowed() || !MarkBufferAnnounced(buffer.base)) {
        return;
    }
    Log("cbv: default-heap table=0x%llX desc=0x%zX va=%p size=%llu heap=%u "
        "(not cpu-visible; no Map or read attempted)",
        static_cast<unsigned long long>(table), descriptor, reinterpret_cast<void*>(va),
        static_cast<unsigned long long>(buffer.size), buffer.heapType);
}


void SnapshotCbv(D3D12_GPU_VIRTUAL_ADDRESS va, BasisSource source, uint64_t table,
                 size_t descriptor) {
    if (!g_cfg.dumpCbvs || !va) {
        return;
    }
    const UploadBuffer* buffer = FindUpload(va);
    if (!buffer || !buffer->cpu) {
        NoteUnreadableCbv(va, table, descriptor);
        ++g_cbvUnknown;
        return;
    }

    const uint64_t offset = va - buffer->base;
    if (offset >= buffer->size) {
        return;
    }
    const size_t available = static_cast<size_t>(buffer->size - offset);
    size_t size = static_cast<size_t>(g_cfg.snapshotBytes);
    if (size > available) {
        size = available;
    }
    if (size < 16) {
        return;
    }

    const uint8_t* data = buffer->cpu + offset;
    if (!IsReadableRange(data, size)) {
        return;
    }
    ScanCbvForCamera(source, table, descriptor, va, data, size);

    const uint32_t hash = Fnv1a(data, size);
    {
        std::lock_guard lock(g_hashMutex);
        if (g_lastHash.size() > 131072) {
            g_lastHash.clear();
        }
        auto it = g_lastHash.find(va);
        if (it != g_lastHash.end() && it->second == hash) {
            return;
        }
        g_lastHash[va] = hash;
    }
    WriteSnapshot(va, data, size);
}

// Fallback sweep for mapped UPLOAD buffers that are never bound as a root CBV
// or reached through a descriptor table. Cheap by construction: a rotating
// batch of 128 small buffers, <=64 KB each, at most every sweepIntervalMs.
struct SweepCandidate {
    uint64_t base = 0;
    uint64_t size = 0;
    const uint8_t* cpu = nullptr;
};

constexpr uint32_t kSweepBatch = 128;

std::atomic<uint32_t> g_sweepCursor{0};
std::atomic<uint64_t> g_lastSweepTick{0};

void SweepUploadsForCamera() {
    if (!g_cfg.dumpCbvs || g_cfg.sweepIntervalMs <= 0) {
        return;
    }
    const uint64_t now = GetTickCount64();
    uint64_t last = g_lastSweepTick.load(std::memory_order_relaxed);
    if (now - last < static_cast<uint64_t>(g_cfg.sweepIntervalMs)) {
        return;
    }
    if (!g_lastSweepTick.compare_exchange_strong(last, now)) {
        return;
    }
    camera::Snapshot snapshot{};
    if (!camera::GetSnapshot(&snapshot)) {
        return;
    }

    SweepCandidate batch[kSweepBatch];
    uint32_t count = 0;
    // UPLOAD memory is write-combined, so reads are slow. 256 KB per pass keeps
    // the worst-case cost around a millisecond every sweepIntervalMs.
    size_t budget = 256u << 10;
    {
        std::lock_guard lock(g_uploadMutex);
        const uint32_t total = static_cast<uint32_t>(g_uploads.size());
        if (!total) {
            return;
        }
        const uint32_t start = g_sweepCursor.load(std::memory_order_relaxed) % total;
        auto it = g_uploads.begin();
        std::advance(it, start);
        uint32_t visited = 0;
        while (visited < total && count < kSweepBatch && budget > 0) {
            const UploadBuffer& buffer = it->second;
            if (buffer.cpu && buffer.size >= 64) {
                const size_t bytes = static_cast<size_t>(std::min<uint64_t>(buffer.size, 64u << 10));
                if (bytes <= budget) {
                    batch[count].base = buffer.base;
                    batch[count].size = buffer.size;
                    batch[count].cpu = buffer.cpu;
                    ++count;
                    budget -= bytes;
                }
            }
            ++it;
            if (it == g_uploads.end()) {
                it = g_uploads.begin();
            }
            ++visited;
        }
        g_sweepCursor.store((start + visited) % total, std::memory_order_relaxed);
    }

    for (uint32_t i = 0; i < count; ++i) {
        const SweepCandidate& candidate = batch[i];
        if (!ScanWindowOpen(candidate.base)) {
            continue;
        }
        const size_t size =
            static_cast<size_t>(std::min<uint64_t>(candidate.size, 64u << 10));
        if (!IsReadableRange(candidate.cpu, size)) {
            continue;
        }
        BasisMatch match{};
        if (FindCameraBasis(candidate.cpu, size, 16, snapshot, &match)) {
            ReportCameraBasis(BasisSource::kUpload, 0, 0, candidate.base, match);
        }
    }
}

void LogStats() {
    const uint64_t presents = g_presents.load();
    const uint64_t last = g_presentsAtLastStats.exchange(presents);
    const uint64_t now = GetTickCount64();
    const uint64_t lastTick = g_lastPresentTick.exchange(now);
    const double seconds = lastTick ? (now - lastTick) / 1000.0 : 0.0;
    const double fps = (seconds > 0.0) ? (presents - last) / seconds : 0.0;

    size_t uploadCount = 0;
    {
        std::lock_guard lock(g_uploadMutex);
        uploadCount = g_uploads.size();
    }
    size_t descriptorCount = 0;
    size_t heapCount = 0;
    {
        std::lock_guard lock(g_descMutex);
        descriptorCount = g_cbvDescriptors.size();
        heapCount = g_heaps.size();
    }
    const uint32_t bufferCount = TrackedBufferCount();

    Log("stats: frame=%llu presents=%llu fps=%.1f ecl=%llu queues=%u devices=%u swapchains=%u "
        "cbvCalls=%llu root32=%llu tables=%llu tableCbv=%llu tableHeaps=%llu tableNoHeap=%llu "
        "tableDesc=%llu tableUnknownVa=%llu defaultCbv=%llu cameraHits=%llu "
        "buffers=%u bufferOverflow=%u rtCalls=%llu cbvUnknown=%llu "
        "cbvRecords=%llu uploads=%zu listVtables=%u cbvDesc=%zu heaps=%zu",
        static_cast<unsigned long long>(g_frame.load()),
        static_cast<unsigned long long>(presents), fps,
        static_cast<unsigned long long>(g_eclCalls.load()), g_queueCount.load(),
        g_deviceCount.load(), g_swapchainCount.load(),
        static_cast<unsigned long long>(g_cbvCalls.load()),
        static_cast<unsigned long long>(g_rootConstCalls.load()),
        static_cast<unsigned long long>(g_tableCalls.load()),
        static_cast<unsigned long long>(g_tableCbvHits.load()),
        static_cast<unsigned long long>(g_tableHeapHits.load()),
        static_cast<unsigned long long>(g_tableNoHeap.load()),
        static_cast<unsigned long long>(g_tableDescriptors.load()),
        static_cast<unsigned long long>(g_tableUnknownVa.load()),
        static_cast<unsigned long long>(g_defaultCbvHits.load()),
        static_cast<unsigned long long>(g_cameraReports.load()),
        bufferCount, g_bufferOverflow.load(),
        static_cast<unsigned long long>(g_rtCalls.load()),
        static_cast<unsigned long long>(g_cbvUnknown.load()),
        static_cast<unsigned long long>(g_snapshots.load()), uploadCount,
        g_listVtableCount.load(), descriptorCount, heapCount);
}

void LogAdapter(ID3D12Device* device) {
    D3D12_FEATURE_DATA_ARCHITECTURE architecture{};
    architecture.NodeIndex = 0;
    device->CheckFeatureSupport(D3D12_FEATURE_ARCHITECTURE, &architecture, sizeof(architecture));
    Log("device: nodes=%u uma=%d cacheCoherentUMA=%d", device->GetNodeCount(),
        architecture.UMA, architecture.CacheCoherentUMA);

    const LUID luid = device->GetAdapterLuid();
    Log("device: adapter luid=%08X:%08X", luid.HighPart, luid.LowPart);

    HMODULE dxgiModule = GetModuleHandleW(L"dxgi.dll");
    if (!dxgiModule) {
        return;
    }
    using PFN_CreateDXGIFactory2 = HRESULT(WINAPI*)(UINT, REFIID, void**);
    auto createFactory2 =
        reinterpret_cast<PFN_CreateDXGIFactory2>(GetProcAddress(dxgiModule, "CreateDXGIFactory2"));
    if (!createFactory2) {
        return;
    }
    IDXGIFactory2* factory = nullptr;
    if (FAILED(createFactory2(0, IID_PPV_ARGS(&factory))) || !factory) {
        return;
    }
    IDXGIFactory4* factory4 = nullptr;
    if (SUCCEEDED(factory->QueryInterface(IID_PPV_ARGS(&factory4))) && factory4) {
        IDXGIAdapter1* adapter = nullptr;
        if (SUCCEEDED(factory4->EnumAdapterByLuid(luid, IID_PPV_ARGS(&adapter))) && adapter) {
            DXGI_ADAPTER_DESC1 desc{};
            if (SUCCEEDED(adapter->GetDesc1(&desc))) {
                char name[256]{};
                WideCharToMultiByte(CP_UTF8, 0, desc.Description, -1, name, sizeof(name), nullptr,
                                    nullptr);
                Log("device: gpu=\"%s\" vendor=%04X device=%04X vram=%lluMB", name,
                    desc.VendorId, desc.DeviceId,
                    static_cast<unsigned long long>(desc.DedicatedVideoMemory / (1024 * 1024)));
            }
            adapter->Release();
        }
        factory4->Release();
    }
    factory->Release();
}

// ---------------------------------------------------------------- hooks

// One entry per command-list vtable. Interface versions (and proxy layers)
// have different vtables and sometimes different implementations, so the
// original function pointer MUST be the one from the same vtable.
struct ListOriginals {
    void** vtable = nullptr;
    VTablePatch cbvPatch;
    VTablePatch root32Patch;
    VTablePatch tablePatch;
    VTablePatch rtsPatch;
    PFN_SetGraphicsRootCbv cbv = nullptr;
    PFN_SetGraphicsRoot32 root32 = nullptr;
    PFN_SetGraphicsRootDescriptorTable table = nullptr;
    PFN_OMSetRenderTargets rts = nullptr;
};

std::mutex g_listOrigMutex;
std::vector<std::unique_ptr<ListOriginals>> g_listOriginals;

const ListOriginals* FindListOriginals(void** vtable) {
    std::lock_guard lock(g_listOrigMutex);
    for (const auto& entry : g_listOriginals) {
        if (entry->vtable == vtable) {
            return entry.get();
        }
    }
    return nullptr;
}

const ListOriginals* ListOriginalsFor(ID3D12GraphicsCommandList* self) {
    void** vtable = *reinterpret_cast<void***>(self);
    thread_local void** cachedVtable = nullptr;
    thread_local const ListOriginals* cached = nullptr;
    if (vtable == cachedVtable) {
        return cached;
    }
    const ListOriginals* found = FindListOriginals(vtable);
    if (found) {
        cachedVtable = vtable;
        cached = found;
    }
    return found;
}

void STDMETHODCALLTYPE HookExecuteCommandLists(ID3D12CommandQueue* self, UINT count,
                                               ID3D12CommandList* const* lists) {
    ++g_eclCalls;
    for (UINT i = 0; i < count; ++i) {
        auto* list = reinterpret_cast<ID3D12GraphicsCommandList*>(lists[i]);
        std::vector<uint64_t> pending;
        {
            std::lock_guard lock(g_pendingMutex);
            auto it = g_pendingCbvs.find(list);
            if (it != g_pendingCbvs.end()) {
                pending = std::move(it->second);
                g_pendingCbvs.erase(it);
            }
        }
        for (uint64_t va : pending) {
            if (ScanWindowOpen(va)) {
                SnapshotCbv(va, BasisSource::kRootCbv, 0, 0);
            }
        }
    }
    SweepUploadsForCamera();
    ApplyViewPatch();
    drawtrace::OnExecute(self, count, lists);
    // perf_meter.txt `lists`: one pair every 10 s runs with the GPU's clock between its lists.
    if (frametime::Taking() && frametime::Execute(self, count, lists, g_executeCommandLists)) return;
    g_executeCommandLists(self, count, lists);
}

void STDMETHODCALLTYPE HookSetGraphicsRootCbv(ID3D12GraphicsCommandList* self, UINT root,
                                              D3D12_GPU_VIRTUAL_ADDRESS va) {
    ++g_cbvCalls;
    const ListOriginals* originals = ListOriginalsFor(self);
    const auto call = (originals && originals->cbv) ? originals->cbv : g_setGraphicsRootCbv;
    if (call) {
        call(self, root, va);
    }
    if (va && g_cfg.dumpCbvs) {
        std::lock_guard lock(g_pendingMutex);
        auto& pending = g_pendingCbvs[self];
        if (pending.size() < 256 && (pending.empty() || pending.back() != va)) {
            pending.push_back(va);
        }
    }
}

void STDMETHODCALLTYPE HookSetGraphicsRoot32(ID3D12GraphicsCommandList* self, UINT root,
                                             UINT num32BitValues, const void* data,
                                             UINT destOffset) {
    ++g_rootConstCalls;
    const ListOriginals* originals = ListOriginalsFor(self);
    const auto call = (originals && originals->root32) ? originals->root32 : g_setGraphicsRoot32;
    if (call) {
        call(self, root, num32BitValues, data, destOffset);
    }
    if (!g_cfg.dumpCbvs || !data || num32BitValues == 0) {
        return;
    }
    size_t bytes = static_cast<size_t>(num32BitValues) * 4;
    if (bytes > 256) {
        bytes = 256;
    }
    const uint64_t key = 0x8000000000000000ull | (static_cast<uint64_t>(root) << 32) |
                         static_cast<uint64_t>(destOffset);
    const uint32_t hash = Fnv1a(static_cast<const uint8_t*>(data), bytes);
    ScanCbvForCamera(BasisSource::kRoot32, 0, 0, key, static_cast<const uint8_t*>(data),
                     bytes);
    {
        std::lock_guard lock(g_hashMutex);
        auto it = g_lastHash.find(key);
        if (it != g_lastHash.end() && it->second == hash) {
            return;
        }
        g_lastHash[key] = hash;
    }
    WriteSnapshot(key, data, bytes);
}

// ---------------------------------------------------------------- descriptor tables

struct TableProbeEntry {
    uint64_t handle = 0;
    uint64_t tick = 0;      // when the descriptors were resolved
    uint64_t bindTick = 0;  // when this table last passed the bind throttle
    uint64_t va[4] = {};
    uint64_t descriptor[4] = {};
    uint32_t size[4] = {};
    uint32_t count = 0;
};

constexpr uint32_t kTableProbeEntries = 2048;
constexpr uint64_t kTableProbeTtlMs = 100;
constexpr uint64_t kTableBindIntervalMs = 50;
TableProbeEntry g_tableProbes[kTableProbeEntries];
std::mutex g_tableProbeMutex;

bool FindTrackedHeap(uint64_t gpu, TrackedHeap* out) {
    std::lock_guard lock(g_descMutex);
    size_t lo = 0;
    size_t hi = g_heaps.size();
    while (lo < hi) {
        const size_t mid = (lo + hi) / 2;
        if (g_heaps[mid].gpuStart.ptr <= gpu) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    if (lo == 0) {
        return false;
    }
    const TrackedHeap& heap = g_heaps[lo - 1];
    if (!heap.increment || !heap.count) {
        return false;
    }
    if (gpu < heap.gpuStart.ptr ||
        gpu >= heap.gpuStart.ptr + static_cast<uint64_t>(heap.count) * heap.increment) {
        return false;
    }
    *out = heap;
    return true;
}

// Resolve up to four descriptors starting at the table handle. Descriptor
// contents are re-read at most every kTableProbeTtlMs; the CB contents are read
// fresh on every bind.
bool ResolveTableCbvs(D3D12_GPU_DESCRIPTOR_HANDLE base, TableProbeEntry* out) {
    TrackedHeap heap{};
    if (!FindTrackedHeap(base.ptr, &heap)) {
        ++g_tableNoHeap;
        if (g_tableNoHeap.load(std::memory_order_relaxed) <= 6) {
            Log("table: gpu=0x%llX matches no tracked heap",
                static_cast<unsigned long long>(base.ptr));
        }
        return false;
    }
    ++g_tableHeapHits;
    const uint64_t index = (base.ptr - heap.gpuStart.ptr) / heap.increment;
    constexpr uint32_t kScan = 4;
    out->count = 0;
    // A CBV descriptor is { u64 BufferLocation; u32 SizeInBytes; u32 pad }.
    // Read the descriptors themselves: engines usually build shader-visible
    // tables by copying, so the CreateConstantBufferView address map misses them.
    for (uint32_t i = 0; i < kScan && index + i < heap.count && out->count < kScan; ++i) {
        const uintptr_t cpu =
            heap.cpuStart.ptr + static_cast<uintptr_t>(index + i) * heap.increment;
        uint64_t va = 0;
        uint32_t size = 0;
        ++g_tableDescriptors;
        if (IsReadableRange(reinterpret_cast<const void*>(cpu), 24)) {
            std::memcpy(&va, reinterpret_cast<const void*>(cpu), sizeof(va));
            std::memcpy(&size, reinterpret_cast<const void*>(cpu + 8), sizeof(size));
        }
        if (!va || (va % 16) != 0 || size == 0 || size > 65536 || (size % 16) != 0) {
            // Fallback for heaps whose CPU memory was not directly readable or
            // whose descriptor was created through CreateConstantBufferView.
            std::lock_guard lock(g_descMutex);
            const auto it = g_cbvDescriptors.find(static_cast<size_t>(cpu));
            if (it == g_cbvDescriptors.end()) {
                continue;
            }
            va = it->second.va;
            size = it->second.size;
            if (!va || size == 0 || size > 65536) {
                continue;
            }
        }
        out->va[out->count] = va;
        out->size[out->count] = size;
        out->descriptor[out->count] = static_cast<uint64_t>(cpu);
        ++out->count;
    }
    return true;
}

void ProbeDescriptorTable(D3D12_GPU_DESCRIPTOR_HANDLE base) {
    if (!g_cfg.dumpCbvs) {
        return;
    }
    const uint64_t now = GetTickCount64();
    const uint32_t slot =
        static_cast<uint32_t>((base.ptr * 0x9E3779B97F4A7C15ull) >> 53) &
        (kTableProbeEntries - 1);
    TableProbeEntry entry{};
    bool needResolve = true;
    {
        std::lock_guard lock(g_tableProbeMutex);
        TableProbeEntry& cached = g_tableProbes[slot];
        if (cached.handle == base.ptr) {
            // One look per table per kTableBindIntervalMs: this reads the CB
            // contents 20 times a second per table, which is plenty for the
            // oracle, and keeps the per-bind cost to one mutex + compare.
            if (now - cached.bindTick < kTableBindIntervalMs) {
                return;
            }
            cached.bindTick = now;
            if (now - cached.tick < kTableProbeTtlMs) {
                entry = cached;
                needResolve = false;
            }
        }
    }
    if (needResolve) {
        TableProbeEntry resolved{};
        resolved.handle = base.ptr;
        resolved.tick = now;
        resolved.bindTick = now;
        ResolveTableCbvs(base, &resolved);  // leaves count == 0 when unresolved
        {
            std::lock_guard lock(g_tableProbeMutex);
            g_tableProbes[slot] = resolved;
        }
        entry = resolved;
    }

    for (uint32_t i = 0; i < entry.count; ++i) {
        const uint64_t va = entry.va[i];
        const size_t descriptor = static_cast<size_t>(entry.descriptor[i]);
        TrackedBuffer buffer{};
        if (!FindBuffer(va, &buffer)) {
            // Not a buffer this device created after the hooks were installed.
            const uint64_t misses = g_tableUnknownVa.fetch_add(1, std::memory_order_relaxed) + 1;
            if (misses <= 6) {
                Log("table: cbv va=%p size=%u not in resource map",
                    reinterpret_cast<void*>(va), entry.size[i]);
            }
            continue;
        }
        ++g_tableCbvHits;
        if (!buffer.cpu) {
            NoteUnreadableCbv(va, base.ptr, descriptor);
            continue;
        }
        const uint64_t offset = va - buffer.base;
        size_t available =
            static_cast<size_t>(std::min<uint64_t>(buffer.size - offset, entry.size[i]));
        if (available > 256) {
            available = 256;
        }
        if (available < 16) {
            continue;
        }
        const uint8_t* data = buffer.cpu + offset;
        if (!IsReadableRange(data, available)) {
            continue;
        }
        if (FindUpload(va)) {
            SnapshotCbv(va, BasisSource::kTable, base.ptr, descriptor);
        } else {
            // READBACK-backed CBV: no binary snapshot, but the bytes are readable.
            ScanCbvForCamera(BasisSource::kTable, base.ptr, descriptor, va, data, available);
        }
    }
}

void STDMETHODCALLTYPE HookSetGraphicsRootDescriptorTable(
    ID3D12GraphicsCommandList* self, UINT root, D3D12_GPU_DESCRIPTOR_HANDLE base) {
    ++g_tableCalls;
    const ListOriginals* originals = ListOriginalsFor(self);
    const auto call =
        (originals && originals->table) ? originals->table : g_setGraphicsRootDescriptorTable;
    if (call) {
        call(self, root, base);
    }
    if (!base.ptr) {
        return;
    }
    ProbeDescriptorTable(base);
}

void STDMETHODCALLTYPE HookOMSetRenderTargets(ID3D12GraphicsCommandList* self, UINT count,
                                              const D3D12_CPU_DESCRIPTOR_HANDLE* rtvs, BOOL single,
                                              const D3D12_CPU_DESCRIPTOR_HANDLE* dsv) {
    ++g_rtCalls;
    const ListOriginals* originals = ListOriginalsFor(self);
    const auto call = (originals && originals->rts) ? originals->rts : g_omSetRenderTargets;
    if (call) {
        call(self, count, rtvs, single, dsv);
    }
}

HRESULT STDMETHODCALLTYPE HookCreateDescriptorHeap(ID3D12Device* self,
                                                   const D3D12_DESCRIPTOR_HEAP_DESC* desc,
                                                   REFIID riid, void** out) {
    const HRESULT hr = g_createDescriptorHeap(self, desc, riid, out);
    if (SUCCEEDED(hr) && out && *out && desc && desc->NumDescriptors) {
        ID3D12DescriptorHeap* heap = nullptr;
        if (SUCCEEDED(static_cast<IUnknown*>(*out)->QueryInterface(IID_PPV_ARGS(&heap))) && heap) {
            TrackedHeap tracked{};
            // Borrowed: kept for diagnostics only and never dereferenced after
            // this call, so no AddRef (heaps can number in the hundreds).
            tracked.heapBorrowed = heap;
            tracked.cpuStart = heap->GetCPUDescriptorHandleForHeapStart();
            tracked.gpuStart = heap->GetGPUDescriptorHandleForHeapStart();
            tracked.increment = self->GetDescriptorHandleIncrementSize(desc->Type);
            tracked.count = desc->NumDescriptors;
            tracked.type = desc->Type;
            tracked.flags = desc->Flags;
            // Only shader-visible CBV/SRV/UAV heaps can back a root descriptor
            // table; skipping RTV/DSV/sampler heaps avoids reading their
            // payload as a CBV.
            if (tracked.gpuStart.ptr && tracked.cpuStart.ptr && tracked.increment &&
                tracked.type == D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV) {
                std::lock_guard lock(g_descMutex);
                const auto pos = std::lower_bound(
                    g_heaps.begin(), g_heaps.end(), tracked.gpuStart.ptr,
                    [](const TrackedHeap& entry, uint64_t gpu) {
                        return entry.gpuStart.ptr < gpu;
                    });
                g_heaps.insert(pos, tracked);
                if (g_heaps.size() <= 8) {
                    Log("heap: type=%d flags=0x%X count=%u inc=%u gpu=0x%llX cpu=0x%zX heap=%p",
                        static_cast<int>(tracked.type), static_cast<unsigned>(tracked.flags),
                        tracked.count, tracked.increment,
                        static_cast<unsigned long long>(tracked.gpuStart.ptr),
                        static_cast<size_t>(tracked.cpuStart.ptr),
                        static_cast<void*>(tracked.heapBorrowed));
                }
            }
            heap->Release();
        }
    }
    return hr;
}

void STDMETHODCALLTYPE HookCreateConstantBufferView(ID3D12Device* self,
                                                    const D3D12_CONSTANT_BUFFER_VIEW_DESC* desc,
                                                    D3D12_CPU_DESCRIPTOR_HANDLE handle) {
    g_createConstantBufferView(self, desc, handle);
    if (!desc || !handle.ptr) {
        return;
    }
    std::lock_guard lock(g_descMutex);
    g_cbvDescriptors[handle.ptr] =
        CbvDescriptor{desc->BufferLocation, desc->SizeInBytes ? desc->SizeInBytes : 256};
}

HRESULT STDMETHODCALLTYPE HookCreateCommandQueue(ID3D12Device* self,
                                                 const D3D12_COMMAND_QUEUE_DESC* desc,
                                                 REFIID riid, void** out) {
    const HRESULT hr = g_createCommandQueue(self, desc, riid, out);
    if (SUCCEEDED(hr) && out && *out) {
        ++g_queueCount;
        if (desc) {
            Log("queue: created type=%d priority=%d flags=0x%X node=0x%X", desc->Type,
                desc->Priority, desc->Flags, desc->NodeMask);
        }
        ID3D12CommandQueue* queue = nullptr;
        if (SUCCEEDED(static_cast<IUnknown*>(*out)->QueryInterface(IID_PPV_ARGS(&queue))) &&
            queue) {
            if (!g_queueVtablePatched) {
                // Every queue type shares this vtable.
                if (g_queueEclPatch.Install(*reinterpret_cast<void***>(queue), 10,
                                            reinterpret_cast<void*>(&HookExecuteCommandLists))) {
                    g_executeCommandLists =
                        reinterpret_cast<PFN_ExecuteCommandLists>(g_queueEclPatch.original());
                    g_queueVtablePatched = true;
                    Log("queue: ExecuteCommandLists hooked (slot 10)");
                }
            }
            // Only a DIRECT queue can run the mod's draws and be given to OpenXR. The first
            // queue made is not always one: NVIDIA Streamline (DLSS, Reflex) and async
            // compute make COMPUTE and COPY queues as well, and on NVIDIA one of those can
            // come first. That queue then ran the mod's DIRECT command lists, which is
            // undefined in D3D12 (a crash or a lost device on NVIDIA).
            ID3D12CommandQueue* expected = nullptr;
            if (desc && desc->Type == D3D12_COMMAND_LIST_TYPE_DIRECT &&
                g_gameQueue.compare_exchange_strong(expected, queue)) {
                queue->AddRef();  // kept: the XR thread may use it until the game exits
                g_gameDevice.store(self, std::memory_order_release);
                Log("queue: %p is the first DIRECT queue (the mod's fallback for VR)",
                    static_cast<void*>(queue));
            }
            queue->Release();
        }
    }
    return hr;
}

void InstallCommandListVtable(IUnknown* object) {
    if (!object || !g_cfg.hookList) {
        return;
    }
    ID3D12GraphicsCommandList* list = nullptr;
    if (FAILED(object->QueryInterface(IID_PPV_ARGS(&list))) || !list) {
        return;
    }
    void** vtable = *reinterpret_cast<void***>(list);
    {
        std::lock_guard lock(g_listVtableMutex);
        if (!g_listVtables.insert(vtable).second) {
            list->Release();
            return;
        }
    }

    // One entry per vtable: derived interfaces have their own tables and the
    // original pointer must come from the same table it replaces.
    auto entry = std::make_unique<ListOriginals>();
    entry->vtable = vtable;

    if (entry->cbvPatch.Install(vtable, 38, reinterpret_cast<void*>(&HookSetGraphicsRootCbv))) {
        entry->cbv = reinterpret_cast<PFN_SetGraphicsRootCbv>(entry->cbvPatch.original());
    }
    if (entry->root32Patch.Install(vtable, 36,
                                   reinterpret_cast<void*>(&HookSetGraphicsRoot32))) {
        entry->root32 = reinterpret_cast<PFN_SetGraphicsRoot32>(entry->root32Patch.original());
    }
    if (g_cfg.hookDescriptors) {
        if (entry->tablePatch.Install(
                vtable, 32, reinterpret_cast<void*>(&HookSetGraphicsRootDescriptorTable))) {
            entry->table =
                reinterpret_cast<PFN_SetGraphicsRootDescriptorTable>(entry->tablePatch.original());
        }
        if (entry->rtsPatch.Install(vtable, 46,
                                    reinterpret_cast<void*>(&HookOMSetRenderTargets))) {
            entry->rts = reinterpret_cast<PFN_OMSetRenderTargets>(entry->rtsPatch.original());
        }
    }
    {
        std::lock_guard lock(g_listOrigMutex);
        g_listOriginals.push_back(std::move(entry));
    }

    ++g_listVtableCount;
    Log("command list: vtable %p hooked (total=%u)", vtable, g_listVtableCount.load());
    list->Release();
}

HRESULT STDMETHODCALLTYPE HookCreateCommandList(ID3D12Device* self, UINT nodeMask,
                                                D3D12_COMMAND_LIST_TYPE type,
                                                ID3D12CommandAllocator* allocator,
                                                ID3D12PipelineState* initialState, REFIID riid,
                                                void** out) {
    const HRESULT hr =
        g_createCommandList(self, nodeMask, type, allocator, initialState, riid, out);
    if (SUCCEEDED(hr) && out && *out) {
        InstallCommandListVtable(static_cast<IUnknown*>(*out));
        drawtrace::HookList(static_cast<IUnknown*>(*out));
        hudsplit::HookList(static_cast<IUnknown*>(*out));
        maindepth::HookList(static_cast<IUnknown*>(*out));  // native_stereo.txt at start only
    }
    return hr;
}

HRESULT STDMETHODCALLTYPE HookCreateCommittedResource(
    ID3D12Device* self, const D3D12_HEAP_PROPERTIES* heap, D3D12_HEAP_FLAGS flags,
    const D3D12_RESOURCE_DESC* desc, D3D12_RESOURCE_STATES state,
    const D3D12_CLEAR_VALUE* clear, REFIID riid, void** out) {
    const HRESULT hr = g_createCommittedResource(self, heap, flags, desc, state, clear, riid, out);
    if (SUCCEEDED(hr) && out && *out) {
        auto* resource = static_cast<ID3D12Resource*>(*out);
        // Track every buffer (all heap types) so descriptor CBVs resolve; only
        // the upload map is used by the view patch.
        RegisterBufferResource(resource, desc, heap);
        if (heap && heap->Type == D3D12_HEAP_TYPE_UPLOAD) {
            RegisterUpload(resource, desc);
        }
    }
    return hr;
}

HRESULT STDMETHODCALLTYPE HookCreatePlacedResource(ID3D12Device* self, ID3D12Heap* heapObject,
                                                   UINT64 heapOffset,
                                                   const D3D12_RESOURCE_DESC* desc,
                                                   D3D12_RESOURCE_STATES state,
                                                   const D3D12_CLEAR_VALUE* clear, REFIID riid,
                                                   void** out) {
    const HRESULT hr =
        g_createPlacedResource(self, heapObject, heapOffset, desc, state, clear, riid, out);
    if (SUCCEEDED(hr) && out && *out) {
        auto* resource = static_cast<ID3D12Resource*>(*out);
        RegisterBufferResource(resource, desc, nullptr);
        RegisterUpload(resource, desc);
    }
    return hr;
}

void InstallDeviceVtable(ID3D12Device* device) {
    static bool patched = false;
    if (patched) {
        return;
    }
    void** vtable = *reinterpret_cast<void***>(device);

    if (g_deviceQueueCreatePatch.Install(vtable, 8,
                                         reinterpret_cast<void*>(&HookCreateCommandQueue))) {
        g_createCommandQueue =
            reinterpret_cast<PFN_CreateCommandQueue>(g_deviceQueueCreatePatch.original());
        Log("device: CreateCommandQueue hooked (slot 8)");
    }
    if (g_deviceCreateListPatch.Install(vtable, 12,
                                        reinterpret_cast<void*>(&HookCreateCommandList))) {
        g_createCommandList =
            reinterpret_cast<PFN_CreateCommandList>(g_deviceCreateListPatch.original());
        Log("device: CreateCommandList hooked (slot 12)");
    }
    if (g_cfg.hookDescriptors) {
        if (g_deviceDescHeapPatch.Install(vtable, 14,
                                          reinterpret_cast<void*>(&HookCreateDescriptorHeap))) {
            g_createDescriptorHeap =
                reinterpret_cast<PFN_CreateDescriptorHeap>(g_deviceDescHeapPatch.original());
            Log("device: CreateDescriptorHeap hooked (slot 14)");
        }
        if (g_deviceCbvPatch.Install(vtable, 17,
                                     reinterpret_cast<void*>(&HookCreateConstantBufferView))) {
            g_createConstantBufferView =
                reinterpret_cast<PFN_CreateConstantBufferView>(g_deviceCbvPatch.original());
            Log("device: CreateConstantBufferView hooked (slot 17)");
        }
    }
    if (g_deviceCommittedPatch.Install(vtable, 27,
                                       reinterpret_cast<void*>(&HookCreateCommittedResource))) {
        g_createCommittedResource =
            reinterpret_cast<PFN_CreateCommittedResource>(g_deviceCommittedPatch.original());
        Log("device: CreateCommittedResource hooked (slot 27)");
    }
    if (g_devicePlacedPatch.Install(vtable, 29,
                                    reinterpret_cast<void*>(&HookCreatePlacedResource))) {
        g_createPlacedResource =
            reinterpret_cast<PFN_CreatePlacedResource>(g_devicePlacedPatch.original());
        Log("device: CreatePlacedResource hooked (slot 29)");
    }
    drawtrace::HookDevice(device);
    sliceprobe::HookDevice(device);  // slice.txt only (SliceProbe.h)
    hudsplit::HookDevice(device);
    maindepth::HookDevice(device);  // native_stereo.txt at start only

    patched = true;
}

HRESULT WINAPI HookD3D12CreateDevice(IUnknown* adapter, D3D_FEATURE_LEVEL minimumLevel,
                                     REFIID riid, void** deviceOut) {
    const HRESULT hr = g_createDeviceHook.call<HRESULT>(adapter, minimumLevel, riid, deviceOut);
    if (SUCCEEDED(hr) && deviceOut && *deviceOut) {
        ++g_deviceCount;
        ID3D12Device* device = nullptr;
        if (SUCCEEDED(static_cast<IUnknown*>(*deviceOut)->QueryInterface(IID_PPV_ARGS(&device))) &&
            device) {
            Log("device: D3D12CreateDevice succeeded (level=0x%X)", minimumLevel);
            LogAdapter(device);
            InstallDeviceVtable(device);
            // The first; the device of the first DIRECT queue replaces it (a later device
            // can be another adapter's, made only to look at it, and released).
            ID3D12Device* none = nullptr;
            g_gameDevice.compare_exchange_strong(none, device, std::memory_order_acq_rel);
            crash::Mark(progress::Stage::Device);
            device->Release();
        }
    }
    return hr;
}

// Present is hooked INLINE on the DXGI function, never through the vtable.
//
// The Steam overlay inline-hooks whatever function it finds in vtable slot 8
// every time a swapchain is created, and keeps a single "original" pointer. With
// our detour in the slot, the second swapchain (resolution or display-mode
// change) made it hook HookPresent itself and overwrite that pointer, so
// HookPresent -> DXGI Present -> overlay -> HookPresent recursed until the stack
// overflowed (0xC00000FD). Leaving the slot alone keeps the address the overlay
// already knows, and its first byte stays a jump, so it does not hook again.
constexpr int kMaxPresentDepth = 16;

struct PresentScope {
    PresentScope() { ++t_presentDepth; }
    ~PresentScope() { --t_presentDepth; }
};

// Last line of defence: a foreign hook that chains back into us must produce a
// log line, not a stack overflow.
bool PresentRecursing() {
    if (t_presentDepth <= kMaxPresentDepth) {
        return false;
    }
    static std::atomic<bool> logged{false};
    if (!logged.exchange(true)) {
        Log("present: RECURSION depth=%d - another hook chains back into ours; "
            "frame dropped",
            t_presentDepth);
    }
    return true;
}

template <typename T> T WaitForTrampoline(const std::atomic<T>& slot) {
    T call = slot.load(std::memory_order_acquire);
    while (!call) {
        YieldProcessor();
        call = slot.load(std::memory_order_acquire);
    }
    return call;
}

void OnPresent(IDXGISwapChain* self, UINT flags) {
    // Nested calls are the same frame, and a TEST present shows nothing.
    if (t_presentDepth != 1 || (flags & DXGI_PRESENT_TEST)) {
        return;
    }
    drawtrace::OnPresent();
    sliceprobe::OnPresent();
    exitguard::NoteGameRan();
    ++g_presents;
    ++g_frame;
    if (g_cfg.statsEveryPresents > 0 &&
        (g_presents.load(std::memory_order_relaxed) % g_cfg.statsEveryPresents) == 0) {
        LogStats();
    }
    const probe::PresentCallback callback = g_presentCallback.load(std::memory_order_relaxed);
    if (!callback || exitguard::Exiting()) {
        return;
    }
    // Flip-model swapchains rotate their buffers in D3D12: buffer 0 is the frame
    // being presented only every other time.
    IDXGISwapChain3* swapchain3 = nullptr;
    if (FAILED(self->QueryInterface(IID_PPV_ARGS(&swapchain3))) || !swapchain3) {
        return;
    }
    const UINT index = swapchain3->GetCurrentBackBufferIndex();
    swapchain3->Release();
    ID3D12Resource* buffer = nullptr;
    if (SUCCEEDED(self->GetBuffer(index, IID_PPV_ARGS(&buffer))) && buffer) {
        const D3D12_RESOURCE_DESC desc = buffer->GetDesc();
        callback(buffer, static_cast<uint32_t>(desc.Width), static_cast<uint32_t>(desc.Height),
                 static_cast<int>(desc.Format));
        buffer->Release();
    }
}

// A lost device shows first as Present's result: say why, once, with the breadcrumbs.
void CheckPresentResult(IDXGISwapChain* self, HRESULT hr) {
    if (!crash::IsDeviceLost(static_cast<uint32_t>(hr))) {
        return;
    }
    ID3D12Device* device = nullptr;
    if (SUCCEEDED(self->GetDevice(IID_PPV_ARGS(&device))) && device) {
        crash::CheckDevice(device, hr, "Present");
        device->Release();
    } else {
        crash::CheckDevice(g_gameDevice.load(std::memory_order_acquire), hr, "Present");
    }
}

HRESULT STDMETHODCALLTYPE HookPresent(IDXGISwapChain* self, UINT sync, UINT flags) {
    const auto call = WaitForTrampoline(g_present);
    PresentScope scope;
    if (PresentRecursing()) {
        return S_OK;
    }
    LARGE_INTEGER t0{}, t1{}, t2{};
    const probe::PresentTimer timer = g_presentTimer.load(std::memory_order_relaxed);
    if (timer) QueryPerformanceCounter(&t0);
    OnPresent(self, flags);
    if (timer) QueryPerformanceCounter(&t1);
    const HRESULT hr = call(self, sync, flags);
    if (timer && t_presentDepth == 1 && !(flags & DXGI_PRESENT_TEST)) {
        QueryPerformanceCounter(&t2);
        timer(t1.QuadPart - t0.QuadPart, t2.QuadPart - t1.QuadPart);
    }
    CheckPresentResult(self, hr);
    return hr;
}

HRESULT STDMETHODCALLTYPE HookPresent1(IDXGISwapChain1* self, UINT sync, UINT flags,
                                       const DXGI_PRESENT_PARAMETERS* params) {
    const auto call = WaitForTrampoline(g_present1);
    PresentScope scope;
    if (PresentRecursing()) {
        return S_OK;
    }
    LARGE_INTEGER t0{}, t1{}, t2{};
    const probe::PresentTimer timer = g_presentTimer.load(std::memory_order_relaxed);
    if (timer) QueryPerformanceCounter(&t0);
    OnPresent(self, flags);
    if (timer) QueryPerformanceCounter(&t1);
    const HRESULT hr = call(self, sync, flags, params);
    if (timer && t_presentDepth == 1 && !(flags & DXGI_PRESENT_TEST)) {
        QueryPerformanceCounter(&t2);
        timer(t1.QuadPart - t0.QuadPart, t2.QuadPart - t1.QuadPart);
    }
    CheckPresentResult(self, hr);
    return hr;
}

// NVIDIA Streamline (sl.interposer.dll, loaded by the game on every GPU) can hand out
// proxy objects in place of the D3D12 ones. A proxy queue must not run the mod's command
// lists, which are not proxies: ask Streamline for the native one. Returns the queue
// itself when it is not a proxy, or Streamline is not there. The result is referenced.
ID3D12CommandQueue* NativeQueue(ID3D12CommandQueue* queue) {
    HMODULE streamline = GetModuleHandleW(L"sl.interposer.dll");
    using GetNativeFn = int(__cdecl*)(void*, void**);
    const auto getNative = streamline ? reinterpret_cast<GetNativeFn>(
                                            GetProcAddress(streamline, "slGetNativeInterface"))
                                      : nullptr;
    void* native = nullptr;
    if (getNative && getNative(queue, &native) == 0 && native && native != queue) {
        ID3D12CommandQueue* nativeQueue = nullptr;
        if (SUCCEEDED(static_cast<IUnknown*>(native)->QueryInterface(IID_PPV_ARGS(&nativeQueue))) &&
            nativeQueue) {
            Log("streamline: present queue %p is a proxy; the native queue %p is used",
                static_cast<void*>(queue), static_cast<void*>(nativeQueue));
            return nativeQueue;
        }
    }
    queue->AddRef();
    return queue;
}

// D3D12 swapchains are created from the queue they present on.
void RememberPresentQueue(IUnknown* device) {
    ID3D12CommandQueue* given = nullptr;
    if (!device || FAILED(device->QueryInterface(IID_PPV_ARGS(&given))) || !given) {
        Log("swapchain: created without a D3D12 queue");
        return;
    }
    ID3D12CommandQueue* queue = NativeQueue(given);
    given->Release();
    if (queue->GetDesc().Type != D3D12_COMMAND_LIST_TYPE_DIRECT) {
        Log("swapchain: present queue %p is not a DIRECT queue (type %d): not used",
            static_cast<void*>(queue), static_cast<int>(queue->GetDesc().Type));
        queue->Release();
        return;
    }
    // Keeps the reference on purpose: the capture path may still use the old one.
    if (g_presentQueue.exchange(queue, std::memory_order_acq_rel) != queue) {
        Log("swapchain: present queue=%p type=%d", static_cast<void*>(queue),
            static_cast<int>(queue->GetDesc().Type));
    }
}

bool SwapchainWindowed(IDXGISwapChain* swapchain) {
    BOOL fullscreen = FALSE;
    return !(swapchain && SUCCEEDED(swapchain->GetFullscreenState(&fullscreen, nullptr)) && fullscreen);
}

HRESULT STDMETHODCALLTYPE HookResizeBuffers(IDXGISwapChain* self, UINT count, UINT width,
                                            UINT height, DXGI_FORMAT format, UINT flags) {
    uint32_t w = width, h = height;
    headsetres::Override(&w, &h, SwapchainWindowed(self), "ResizeBuffers");
    return g_resizeHook.stdcall<HRESULT>(self, count, w, h, format, flags);
}

HRESULT STDMETHODCALLTYPE HookResizeBuffers1(IDXGISwapChain3* self, UINT count, UINT width,
                                             UINT height, DXGI_FORMAT format, UINT flags,
                                             const UINT* nodeMasks, IUnknown* const* queues) {
    uint32_t w = width, h = height;
    headsetres::Override(&w, &h, SwapchainWindowed(self), "ResizeBuffers1");
    return g_resize1Hook.stdcall<HRESULT>(self, count, w, h, format, flags, nodeMasks, queues);
}

// resolution.txt: the game's resizes at the mod's size too (only with the file).
void InstallResizeHooks(IDXGISwapChain* swapchain) {
    if (!headsetres::Active()) return;
    void** vtable = *reinterpret_cast<void***>(swapchain);
    g_resizeHook = safetyhook::create_inline(vtable[13], reinterpret_cast<void*>(&HookResizeBuffers));
    Log("resolution: ResizeBuffers %s at %p", g_resizeHook ? "hooked" : "NOT hooked", vtable[13]);
    IDXGISwapChain3* swapchain3 = nullptr;
    if (SUCCEEDED(swapchain->QueryInterface(IID_PPV_ARGS(&swapchain3))) && swapchain3) {
        void* target = (*reinterpret_cast<void***>(swapchain3))[39];
        g_resize1Hook = safetyhook::create_inline(target, reinterpret_cast<void*>(&HookResizeBuffers1));
        Log("resolution: ResizeBuffers1 %s at %p", g_resize1Hook ? "hooked" : "NOT hooked", target);
        swapchain3->Release();
    }
}

void InstallSwapchainHooks(IDXGISwapChain* swapchain) {
    if (!swapchain) {
        return;
    }
    void** vtable = *reinterpret_cast<void***>(swapchain);
    if (g_swapchainHooked) {
        // Every DXGI swapchain shares one implementation. Say so if that breaks.
        if (g_presentHook && vtable[8] != static_cast<void*>(g_presentHook.target())) {
            Log("swapchain: Present target changed %p -> %p (not hooked)",
                static_cast<void*>(g_presentHook.target()), vtable[8]);
        }
        return;
    }
    g_swapchainHooked = true;

    g_presentHook = safetyhook::create_inline(vtable[8], reinterpret_cast<void*>(&HookPresent));
    if (g_presentHook) {
        g_present.store(g_presentHook.original<PFN_Present>(), std::memory_order_release);
        Log("swapchain: Present inline-hooked at %p", vtable[8]);
    } else {
        Log("swapchain: FAILED to hook Present at %p", vtable[8]);
    }

    // Slot 22 exists only on IDXGISwapChain1 and later.
    IDXGISwapChain1* swapchain1 = nullptr;
    if (SUCCEEDED(swapchain->QueryInterface(IID_PPV_ARGS(&swapchain1))) && swapchain1) {
        void* target = (*reinterpret_cast<void***>(swapchain1))[22];
        g_present1Hook = safetyhook::create_inline(target, reinterpret_cast<void*>(&HookPresent1));
        if (g_present1Hook) {
            g_present1.store(g_present1Hook.original<PFN_Present1>(), std::memory_order_release);
            Log("swapchain: Present1 inline-hooked at %p", target);
        } else {
            Log("swapchain: FAILED to hook Present1 at %p", target);
        }
        swapchain1->Release();
    }
    InstallResizeHooks(swapchain);
}

void LogSwapchain(const DXGI_SWAP_CHAIN_DESC1& desc) {
    Log("swapchain: %ux%u format=%d buffers=%u effect=%d alpha=%d flags=0x%X", desc.Width,
        desc.Height, desc.Format, desc.BufferCount, desc.SwapEffect, desc.AlphaMode, desc.Flags);
}

HRESULT STDMETHODCALLTYPE HookCreateSwapChainForHwnd(
    IDXGIFactory2* self, IUnknown* device, HWND hwnd, const DXGI_SWAP_CHAIN_DESC1* desc,
    const DXGI_SWAP_CHAIN_FULLSCREEN_DESC* fullscreen, IDXGIOutput* restrict,
    IDXGISwapChain1** out) {
    // resolution.txt: the swapchain at the mod's size (render/HeadsetResolutionGame.h).
    DXGI_SWAP_CHAIN_DESC1 sized{};
    if (desc) {
        sized = *desc;
        if (headsetres::Override(&sized.Width, &sized.Height, !fullscreen || fullscreen->Windowed,
                                 "CreateSwapChainForHwnd")) {
            desc = &sized;
        }
    }
    const HRESULT hr =
        g_createSwapChainForHwnd(self, device, hwnd, desc, fullscreen, restrict, out);
    if (SUCCEEDED(hr) && out && *out) {
        ++g_swapchainCount;
        if (desc) {
            LogSwapchain(*desc);
        }
        RememberPresentQueue(device);
        InstallSwapchainHooks(*out);
    }
    return hr;
}

HRESULT STDMETHODCALLTYPE HookCreateSwapChainForComposition(IDXGIFactory2* self, IUnknown* device,
                                                             const DXGI_SWAP_CHAIN_DESC1* desc,
                                                             IDXGIOutput* restrict,
                                                             IDXGISwapChain1** out) {
    DXGI_SWAP_CHAIN_DESC1 sized{};
    if (desc) {
        sized = *desc;
        if (headsetres::Override(&sized.Width, &sized.Height, true, "CreateSwapChainForComposition")) {
            desc = &sized;
        }
    }
    const HRESULT hr = g_createSwapChainForComposition(self, device, desc, restrict, out);
    if (SUCCEEDED(hr) && out && *out) {
        ++g_swapchainCount;
        if (desc) {
            LogSwapchain(*desc);
        }
        RememberPresentQueue(device);
        InstallSwapchainHooks(*out);
    }
    return hr;
}

HRESULT STDMETHODCALLTYPE HookCreateSwapChain(IDXGIFactory* self, IUnknown* device,
                                              DXGI_SWAP_CHAIN_DESC* desc,
                                              IDXGISwapChain** out) {
    DXGI_SWAP_CHAIN_DESC sized{};
    if (desc) {
        sized = *desc;
        if (headsetres::Override(&sized.BufferDesc.Width, &sized.BufferDesc.Height,
                                 sized.Windowed != FALSE, "CreateSwapChain")) {
            desc = &sized;
        }
    }
    const HRESULT hr = g_createSwapChain(self, device, desc, out);
    if (SUCCEEDED(hr) && out && *out) {
        ++g_swapchainCount;
        if (desc) {
            Log("swapchain: %ux%u format=%d buffers=%u effect=%d", desc->BufferDesc.Width,
                desc->BufferDesc.Height, desc->BufferDesc.Format, desc->BufferCount,
                desc->SwapEffect);
        }
        RememberPresentQueue(device);
        InstallSwapchainHooks(*out);
    }
    return hr;
}

void InstallFactoryVtable() {
    if (g_factoryVtablePatched) {
        return;
    }
    HMODULE dxgiModule = GetModuleHandleW(L"dxgi.dll");
    if (!dxgiModule) {
        return;
    }
    using PFN_CreateDXGIFactory2 = HRESULT(WINAPI*)(UINT, REFIID, void**);
    auto createFactory2 =
        reinterpret_cast<PFN_CreateDXGIFactory2>(GetProcAddress(dxgiModule, "CreateDXGIFactory2"));
    if (!createFactory2) {
        return;
    }
    IDXGIFactory2* factory = nullptr;
    if (FAILED(createFactory2(0, IID_PPV_ARGS(&factory))) || !factory) {
        return;
    }
    void** vtable = *reinterpret_cast<void***>(factory);
    if (g_factoryCreatePatch.Install(vtable, 10,
                                     reinterpret_cast<void*>(&HookCreateSwapChain))) {
        g_createSwapChain = reinterpret_cast<PFN_CreateSwapChain>(g_factoryCreatePatch.original());
    }
    if (g_factoryHwndPatch.Install(vtable, 15,
                                   reinterpret_cast<void*>(&HookCreateSwapChainForHwnd))) {
        g_createSwapChainForHwnd =
            reinterpret_cast<PFN_CreateSwapChainForHwnd>(g_factoryHwndPatch.original());
    }
    if (g_factoryCompositionPatch.Install(
            vtable, 24, reinterpret_cast<void*>(&HookCreateSwapChainForComposition))) {
        g_createSwapChainForComposition =
            reinterpret_cast<PFN_CreateSwapChainForComposition>(
                g_factoryCompositionPatch.original());
    }
    factory->Release();
    g_factoryVtablePatched = true;
    Log("factory: swapchain creation hooked (slots 10/15/24)");
}

void LogEnvironment() {
    wchar_t exe[MAX_PATH]{};
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if (GetFileAttributesExW(exe, GetFileExInfoStandard, &data)) {
        const uint64_t size = (static_cast<uint64_t>(data.nFileSizeHigh) << 32) | data.nFileSizeLow;
        Log("game: %ls size=%llu time=%08X%08X", exe, size, data.ftLastWriteTime.dwHighDateTime,
            data.ftLastWriteTime.dwLowDateTime);
    }

    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Khronos\\OpenXR\\1", 0, KEY_READ, &key) ==
        ERROR_SUCCESS) {
        wchar_t runtime[1024]{};
        DWORD size = sizeof(runtime);
        DWORD type = 0;
        if (RegQueryValueExW(key, L"ActiveRuntime", nullptr, &type,
                             reinterpret_cast<LPBYTE>(runtime), &size) == ERROR_SUCCESS) {
            Log("openxr: ActiveRuntime=%ls", runtime);
        }
        RegCloseKey(key);
    }
}

void DumpModules() {
    if (!g_cfg.logModules) {
        return;
    }
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32,
                                               GetCurrentProcessId());
    if (snapshot == INVALID_HANDLE_VALUE) {
        return;
    }
    MODULEENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    if (Module32FirstW(snapshot, &entry)) {
        do {
            char name[256]{};
            WideCharToMultiByte(CP_UTF8, 0, entry.szModule, -1, name, sizeof(name), nullptr,
                                nullptr);
            Log("module: %-40s base=%p size=0x%X", name, entry.modBaseAddr, entry.modBaseSize);
        } while (Module32NextW(snapshot, &entry));
    }
    CloseHandle(snapshot);
}

void LoadConfig() {
    Ini ini;
    if (ini.Load(g_iniPath)) {
        g_cfg.dumpCbvs = ini.GetBool("Probe", "DumpCbvs", g_cfg.dumpCbvs);
        g_cfg.logModules = ini.GetBool("Probe", "LogModules", g_cfg.logModules);
        g_cfg.hookList = ini.GetBool("Probe", "HookList", g_cfg.hookList);
        g_cfg.hookDescriptors = ini.GetBool("Probe", "HookDescriptors", g_cfg.hookDescriptors);
        g_cfg.maxSnapshotsPerSec =
            ini.GetInt("Probe", "MaxSnapshotsPerSec", g_cfg.maxSnapshotsPerSec);
        g_cfg.snapshotBytes = ini.GetInt("Probe", "SnapshotBytes", g_cfg.snapshotBytes);
        g_cfg.statsEveryPresents =
            ini.GetInt("Probe", "StatsEveryPresents", g_cfg.statsEveryPresents);
        g_cfg.sweepIntervalMs =
            ini.GetInt("Probe", "SweepIntervalMs", g_cfg.sweepIntervalMs);
        g_cfg.cameraLogsPerSec =
            ini.GetInt("Probe", "CameraLogsPerSec", g_cfg.cameraLogsPerSec);
        Log("ini: loaded %ls", g_iniPath.c_str());
    } else {
        Log("ini: not found, defaults");
    }
    if (g_cfg.snapshotBytes < 16) {
        g_cfg.snapshotBytes = 16;
    }
    if (g_cfg.snapshotBytes > 256) {
        g_cfg.snapshotBytes = 256;
    }
    if (g_cfg.sweepIntervalMs < 0) {
        g_cfg.sweepIntervalMs = 0;
    }
    if (g_cfg.cameraLogsPerSec < 1) {
        g_cfg.cameraLogsPerSec = 1;
    }
    if (g_cfg.cameraLogsPerSec > 32) {
        g_cfg.cameraLogsPerSec = 32;
    }
}

// Nothing was hooked or started: flat_mode.txt was there, or the game is not the
// supported build.
bool g_flat = false;

}  // namespace

bool Start() {
    extern HMODULE g_selfModule;
    g_dir = ModuleDir(g_selfModule);
    g_iniPath = g_dir + L"tsushimavr.ini";
    // save.txt (docs/MOD-SAVE.md): the game's saves in <game>\TsushimaVR Save\, first thing,
    // before the game's save system starts; in flat and safe mode too, so that the player's
    // save is the same one however the game is played. Its own byte checks stand for the build.
    modsave::Install(g_dir);
    if (switches::SwitchOn(g_dir, modswitch::kFlatFile)) {
        g_flat = true;
        Log("probe: %ls is there: the mod stays off, and the game is played flat",
            modswitch::kFlatFile);
        crash::Mark(progress::Stage::Flat);
        // story.txt probe (docs/STORY-STAMP.md): the owner's flat run. Read only: the task
        // graph once a second on a thread of its own, written out as in VR. Nothing else of
        // the mod runs.
        if (switches::SwitchOn(g_dir, L"story.txt") && !crash::SafeMode()) {
            storyprobe::Start(false);
            const std::wstring dir = g_dir;
            std::thread([dir] {
                Log("probe: flat: the story probe runs on its own thread");
                for (;;) {
                    storyprobe::ReadSwitch(dir);
                    storyprobe::NoteImage();
                    Sleep(250);
                }
            }).detach();
        }
        // battlefield.txt probe (docs/BATTLEFIELD-DEAD.md): read only, on a thread of its own;
        // the dead and the objects near Jin, so the flat run can capture the prologue's beach.
        battlefield::StartThread(g_dir, crash::SafeMode(), false);  // flat: never writes
        // flat_ff.txt (game/FlatFastForward.h): the cutscene fast-forward, alone: View::SetPose
        // hooked and the game's clock slot, driven from the pad and the keyboard. Off without it.
        flatff::Start(g_dir, crash::SafeMode());
        return true;
    }

    LoadConfig();
    LogEnvironment();
    // resolution.txt (EXPERIMENTAL, docs/HEADSET-RESOLUTION.md): before the game's swapchain.
    headsetres::Init(g_dir, crash::SafeMode());
    Log("probe: starting");

    // Exact-build gate. On another build, the mod stays off as in flat mode: its offsets
    // would point into the wrong objects. unsupported_build.txt is for developers who
    // check a new build: then only the game-memory hooks are left out, as before.
    const bool buildSupported = build::Check();
    if (!buildSupported &&
        !switches::SwitchOn(g_dir, L"unsupported_build.txt")) {
        g_flat = true;
        Log("probe: not the supported build (%s): the mod stays off, and the game is played flat",
            build::PinnedLabel());
        crash::Mark(progress::Stage::Flat);
        return true;
    }
    OpenCbvFile();
    if (!crash::SafeMode()) {
        sliceprobe::Init(g_dir);  // slice.txt (SliceProbe.h): before drawtrace, which hooks for it
        drawtrace::Init(g_dir);
        hudsplit::Init(g_dir);  // the HUD split (render/HudSplit.h): before the device
        uicapture::Init(g_dir, hudsplit::Enabled());  // vr-ui-capture: ui_window.txt, on its hooks
        maindepth::Init(g_dir);  // native stereo (docs/NATIVE-STEREO.md): off without the file
    }

    HMODULE systemD3D12 = LoadLibraryExW(L"C:\\Windows\\System32\\d3d12.dll", nullptr,
                                        LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!systemD3D12) {
        Log("probe: FATAL cannot load system d3d12.dll (err=%lu)", GetLastError());
        return false;
    }
    crash::EnableDred(systemD3D12);  // before the game makes its device
    void* createDevice = reinterpret_cast<void*>(GetProcAddress(systemD3D12, "D3D12CreateDevice"));
    if (!createDevice) {
        Log("probe: FATAL no D3D12CreateDevice export");
        return false;
    }
    if (auto hook = safetyhook::create_inline(createDevice, &HookD3D12CreateDevice)) {
        g_createDeviceHook = std::move(hook);
        g_deviceExportHooked = true;
        Log("probe: D3D12CreateDevice hooked at %p", createDevice);
    } else {
        Log("probe: FATAL safetyhook create_inline failed");
        return false;
    }

    InstallFactoryVtable();
    DumpModules();
    if (buildSupported) {
        patterns::ScanAndHook();
        // skip_splash.txt: straight to the title menu, the boot movie never made (on with no
        // file; docs/MAIN-MENU.md "Straight to the title"). Before the game's first frame.
        splashskip::Start(g_dir, crash::SafeMode());
        // title_scene.txt: Legends' real menu scene behind the title (off with no file;
        // docs/MAIN-MENU.md "The Legends scene behind the title"). Before titlebg, which
        // leaves its grade out when the scene is shown.
        titlescene::Start(g_dir, crash::SafeMode());
        // systemic_dump.txt (Big Crunch 0.2's read-only probe; off with no file): its code
        // found and the spawn's log-only hook. jin_buffs.txt (off with no file): Jin's hooks.
        systemicdump::Start(g_dir, crash::SafeMode());
        jinbuffs::Start(g_dir, crash::SafeMode());
        // The one hook at the waves' SetInstruction (InstructionHook.h): checked, then hooked, before
        // more attackers looks at its bytes (camera::Start) and before the training yard holds.
        instrhook::Start(crash::SafeMode());
        storyprobe::Start(crash::SafeMode());  // story.txt probe: off in safe mode
        // battlefield.txt: the probe (read only) and step A, the dead pools opened up (BattlefieldDead.h).
        battlefield::StartThread(g_dir, crash::SafeMode(), true);
        // title_background.txt: the title's background in the Legends red in the headset
        // (legends with no file; docs/MAIN-MENU.md "The Legends background").
        titlebg::Start(g_dir, crash::SafeMode());
        guard::Start(g_dir);
        camera::Start(g_dir);
        audio::Start(g_dir);
        gamesound::Start(g_dir);  // the game's own sounds for the focus (docs/GAME-SOUND.md)
        debugtools::Start(g_dir);  // the Debug tab's newer diagnostics (src/debug/DebugTools.h)
    } else {
        Log("probe: unsupported build — pattern, page-guard and camera hooks skipped");
    }
    scan::Start(g_dir);
    // focus::Start();  // disabled: focus/pause suppression did not hold in game
    enemy::Start(g_dir);
    proxy::Load(g_dir + L"assets\\proxy_body.bin");
    proxy::PoseSelfTest();
    proxy::SelfTest();
    melee::SelfTest();
    bow::SelfTest();
    xr::Start();
    {
        // The hooks' thread freezes (externals/safetyhook, patched: docs/STARTUP-HANG.md): how
        // many, and how many found another thread's freeze in progress (that race hung starts).
        const safetyhook::FreezeStats fs = safetyhook::freeze_stats();
        Log("hooks: %llu thread freezes so far, %llu waited for another thread's (the last: thread %u for "
            "thread %u); one at a time, each resumes only its own",
            static_cast<unsigned long long>(fs.freezes), static_cast<unsigned long long>(fs.waited),
            fs.last_waiter, fs.last_other);
    }
    Log("probe: armed (frame stats every %d presents)", g_cfg.statsEveryPresents);
    return true;
}

void Shutdown() {
    if (g_flat) {
        Log("probe: shutdown (flat)");
        LogFlush();
        return;
    }
    xr::Stop();
    enemy::Stop();
    debugtools::Stop();
    audio::Stop();
    gamesound::Stop();
    camera::Stop();
    guard::Stop();
    scan::Stop();
    drawtrace::Stop();
    if (g_deviceExportHooked) {
        g_createDeviceHook = {};
        g_deviceExportHooked = false;
    }
    CloseCbvFile();
    Log("probe: shutdown");
    LogFlush();
}

}  // namespace tsv::probe

namespace tsv::probe {

ID3D12Device* Device() {
    return g_gameDevice.load(std::memory_order_relaxed);
}

ID3D12CommandQueue* Queue() {
    return g_gameQueue.load(std::memory_order_relaxed);
}

ID3D12CommandQueue* PresentQueue() {
    return g_presentQueue.load(std::memory_order_acquire);
}

uint64_t FrameIndex() {
    return g_frame.load(std::memory_order_acquire);
}

uint64_t ExecuteCalls() {
    return g_eclCalls.load(std::memory_order_relaxed);
}

void SetPresentCallback(PresentCallback callback) {
    g_presentCallback.store(callback, std::memory_order_relaxed);
}

void SetPresentTimer(PresentTimer timer) {
    g_presentTimer.store(timer, std::memory_order_relaxed);
}

}  // namespace tsv::probe



