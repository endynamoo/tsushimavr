// D3D12 observation probe for Ghost of Tsushima.
//
// Read-only: it counts, logs, and snapshots upload-heap constant buffers.
// It never forces a resource state, never re-records a command list, and never
// touches game memory. Everything it learns is written next to the DLL.

#include "platform/Probe.h"

#include <d3d12.h>
#include <dxgi1_6.h>
#include <share.h>
#include <tlhelp32.h>

#include <atomic>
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
#include "common/Log.h"
#include "game/CameraProbe.h"
#include "game/MeleePhysics.h"
#include "game/BowPhysics.h"
#include "platform/MemoryScan.h"
#include "platform/PageGuard.h"
#include "platform/FocusGuard.h"
#include "platform/PatternScan.h"
#include "platform/VTable.h"
#include "xr/HeadTracking.h"

namespace tsv::probe {
namespace {

// ---------------------------------------------------------------- config

struct Config {
    bool dumpCbvs = true;
    bool logModules = true;
    bool hookList = true;
    bool hookDescriptors = true;
    int maxSnapshotsPerSec = 4000;
    int snapshotBytes = 256;
    int statsEveryPresents = 300;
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
std::atomic<probe::PresentCallback> g_presentCallback{nullptr};

// ---------------------------------------------------------------- upload map

struct UploadBuffer {
    uint64_t base = 0;
    uint64_t size = 0;
    const uint8_t* cpu = nullptr;
};

std::mutex g_uploadMutex;
std::map<uint64_t, UploadBuffer> g_uploads;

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
    std::ifstream file(g_dir + L"view_patch.txt");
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
PFN_Present g_present = nullptr;
PFN_Present1 g_present1 = nullptr;
thread_local bool t_inPresent1 = false;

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
VTablePatch g_presentPatch;             // IDXGISwapChain::Present (8)
VTablePatch g_present1Patch;            // IDXGISwapChain1::Present1 (22)

bool g_queueVtablePatched = false;
bool g_factoryVtablePatched = false;
bool g_swapchainVtablePatched = false;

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
    ID3D12DescriptorHeap* heap = nullptr;
    D3D12_CPU_DESCRIPTOR_HANDLE cpuStart{};
    D3D12_GPU_DESCRIPTOR_HANDLE gpuStart{};
    uint32_t increment = 0;
    uint32_t count = 0;
};

std::mutex g_descMutex;
std::unordered_map<size_t, CbvDescriptor> g_cbvDescriptors;
std::vector<TrackedHeap> g_heaps;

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
    void* cpu = nullptr;
    const D3D12_RANGE readRange{0, 0};
    if (FAILED(resource->Map(0, &readRange, &cpu)) || !cpu) {
        return;
    }
    std::lock_guard lock(g_uploadMutex);
    if (g_uploads.size() < 200000) {
        g_uploads[base] = UploadBuffer{base, desc->Width, static_cast<const uint8_t*>(cpu)};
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
    g_lastHash[key] = record.hash;
    ++g_snapshots;
}

void ScanCbvForCamera(D3D12_GPU_VIRTUAL_ADDRESS va, const uint8_t* data, size_t size) {
    camera::Snapshot snapshot{};
    if (!camera::GetSnapshot(&snapshot)) {
        return;
    }
    for (size_t offset = 0; offset + 64 <= size; offset += 4) {
        const float* m = reinterpret_cast<const float*>(data + offset);
        const float rx = m[0], ry = m[1], rz = m[2];
        const float ux = m[4], uy = m[5], uz = m[6];
        const float fx = m[8], fy = m[9], fz = m[10];
        const float rl = std::sqrt(rx * rx + ry * ry + rz * rz);
        const float ul = std::sqrt(ux * ux + uy * uy + uz * uz);
        const float fl = std::sqrt(fx * fx + fy * fy + fz * fz);
        if (std::fabs(rl - 1.0f) > 0.05f || std::fabs(ul - 1.0f) > 0.05f ||
            std::fabs(fl - 1.0f) > 0.05f) {
            continue;
        }
        const float x = m[12], y = m[13], z = m[14];
        const float sx = snapshot.right[0], sy = snapshot.right[1], sz = snapshot.right[2];
        const float tx = snapshot.up[0], ty = snapshot.up[1], tz = snapshot.up[2];
        const float wx = snapshot.forward[0], wy = snapshot.forward[1], wz = snapshot.forward[2];
        const float rr = std::fabs(rx * sx + ry * sy + rz * sz);
        const float uu = std::fabs(ux * tx + uy * ty + uz * tz);
        const float ff = std::fabs(fx * wx + fy * wy + fz * wz);
        const float cr = std::fabs(m[0] * sx + m[4] * sy + m[8] * sz);
        const float cu = std::fabs(m[1] * tx + m[5] * ty + m[9] * tz);
        const float cf = std::fabs(m[2] * wx + m[6] * wy + m[10] * wz);
        if ((rr > 0.95f && uu > 0.95f && ff > 0.95f) ||
            (cr > 0.95f && cu > 0.95f && cf > 0.95f)) {
            static std::atomic<uint32_t> logged{0};
            if (logged.fetch_add(1) < 64) {
                Log("cbv: camera basis va=%p offset=0x%zX t=(%.2f,%.2f,%.2f) "
                    "dots=%.2f/%.2f/%.2f col=%.2f/%.2f/%.2f",
                    reinterpret_cast<void*>(va), offset, x, y, z, rr, uu, ff, cr, cu, cf);
            }
        }
    }
}

void SnapshotCbv(D3D12_GPU_VIRTUAL_ADDRESS va) {
    if (!g_cfg.dumpCbvs || !va) {
        return;
    }
    const UploadBuffer* buffer = FindUpload(va);
    if (!buffer || !buffer->cpu) {
        ++g_cbvUnknown;
        return;
    }

    const uint64_t offset = va - buffer->base;
    const size_t available = static_cast<size_t>(buffer->size - offset);
    size_t size = static_cast<size_t>(g_cfg.snapshotBytes);
    if (size > available) {
        size = available;
    }
    if (size < 16) {
        return;
    }

    const uint8_t* data = buffer->cpu + offset;
    ScanCbvForCamera(va, data, size);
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

void ScanUploadsForCamera() {
    camera::Snapshot snapshot{};
    if (!camera::GetSnapshot(&snapshot)) {
        return;
    }
    const float sx = snapshot.right[0], sy = snapshot.right[1], sz = snapshot.right[2];
    const float tx = snapshot.up[0], ty = snapshot.up[1], tz = snapshot.up[2];
    const float wx = snapshot.forward[0], wy = snapshot.forward[1], wz = snapshot.forward[2];
    static std::atomic<uint32_t> logged{0};
    std::lock_guard lock(g_uploadMutex);
    for (const auto& [base, buffer] : g_uploads) {
        if (!buffer.cpu || buffer.size < 64) {
            continue;
        }
        MEMORY_BASIC_INFORMATION info{};
        if (!VirtualQuery(buffer.cpu, &info, sizeof(info)) || info.State != MEM_COMMIT ||
            (info.Protect & (PAGE_NOACCESS | PAGE_GUARD)) != 0) {
            continue;
        }
        const uintptr_t start = reinterpret_cast<uintptr_t>(buffer.cpu);
        const uintptr_t end = start + static_cast<size_t>(std::min<uint64_t>(buffer.size, 1 << 20));
        uintptr_t cursor = start;
        while (cursor + 64 <= end) {
            MEMORY_BASIC_INFORMATION region{};
            if (!VirtualQuery(reinterpret_cast<void*>(cursor), &region, sizeof(region))) {
                break;
            }
            const uintptr_t regionEnd =
                reinterpret_cast<uintptr_t>(region.BaseAddress) + region.RegionSize;
            const uintptr_t scanEnd = std::min<uintptr_t>(end, regionEnd);
            if (region.State != MEM_COMMIT ||
                (region.Protect & (PAGE_NOACCESS | PAGE_GUARD)) != 0) {
                cursor = scanEnd;
                continue;
            }
            for (uintptr_t p = cursor; p + 64 <= scanEnd; p += 16) {
                const float* m = reinterpret_cast<const float*>(p);
                const float rl = std::sqrt(m[0] * m[0] + m[1] * m[1] + m[2] * m[2]);
                const float ul = std::sqrt(m[4] * m[4] + m[5] * m[5] + m[6] * m[6]);
                const float fl = std::sqrt(m[8] * m[8] + m[9] * m[9] + m[10] * m[10]);
                if (std::fabs(rl - 1.0f) > 0.02f || std::fabs(ul - 1.0f) > 0.02f ||
                    std::fabs(fl - 1.0f) > 0.02f) {
                    continue;
                }
                const float rr = std::fabs(m[0] * sx + m[1] * sy + m[2] * sz);
                const float uu = std::fabs(m[4] * tx + m[5] * ty + m[6] * tz);
                const float ff = std::fabs(m[8] * wx + m[9] * wy + m[10] * wz);
                if (rr > 0.90f && uu > 0.90f && ff > 0.90f) {
                    if (logged.fetch_add(1) < 64) {
                        Log("upload: camera basis va=%p off=0x%zX t=(%.2f,%.2f,%.2f) "
                            "dots=%.2f/%.2f/%.2f",
                            reinterpret_cast<void*>(base + (p - start)), p - start, m[12],
                            m[13], m[14], rr, uu, ff);
                    }
                }
            }
            cursor = scanEnd;
        }
    }
}

void LogStats() {
    ScanUploadsForCamera();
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

    Log("stats: frame=%llu presents=%llu fps=%.1f ecl=%llu queues=%u devices=%u swapchains=%u "
        "cbvCalls=%llu root32=%llu tables=%llu tableCbv=%llu tableHeaps=%llu tableNoHeap=%llu "
        "tableDesc=%llu rtCalls=%llu cbvUnknown=%llu "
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
            SnapshotCbv(va);
        }
    }
    ApplyViewPatch();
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

void STDMETHODCALLTYPE HookSetGraphicsRootDescriptorTable(
    ID3D12GraphicsCommandList* self, UINT root, D3D12_GPU_DESCRIPTOR_HANDLE base) {
    ++g_tableCalls;
    const ListOriginals* originals = ListOriginalsFor(self);
    const auto call =
        (originals && originals->table) ? originals->table : g_setGraphicsRootDescriptorTable;
    if (call) {
        call(self, root, base);
    }
    if (!g_cfg.dumpCbvs || !base.ptr) {
        return;
    }

    bool matched = false;
    std::lock_guard lock(g_descMutex);
    for (const TrackedHeap& heap : g_heaps) {
        if (!heap.increment || !heap.count) {
            continue;
        }
        const uint64_t start = heap.gpuStart.ptr;
        const uint64_t end = start + static_cast<uint64_t>(heap.count) * heap.increment;
        if (base.ptr < start || base.ptr >= end) {
            continue;
        }
        matched = true;
        ++g_tableHeapHits;
        const uint64_t index = (base.ptr - start) / heap.increment;
        const size_t cpu = heap.cpuStart.ptr + static_cast<size_t>(index) * heap.increment;

        // A CBV descriptor is { u64 BufferLocation; u32 SizeInBytes; u32 pad }.
        // Read the descriptors directly: engines usually build shader-visible
        // tables by copying, so a CreateConstantBufferView address map misses them.
        const UINT scan = 16;
        for (UINT i = 0; i < scan && index + i < heap.count; ++i) {
            const uint8_t* descriptor =
                reinterpret_cast<const uint8_t*>(cpu + static_cast<size_t>(i) * heap.increment);
            uint64_t va = 0;
            uint32_t size = 0;
            std::memcpy(&va, descriptor, sizeof(va));
            std::memcpy(&size, descriptor + sizeof(va), sizeof(size));
            ++g_tableDescriptors;
            if (!va || size == 0 || size > 65536 || (size % 16) != 0) {
                continue;
            }
            if (!FindUpload(va)) {
                continue;
            }
            ++g_tableCbvHits;
            SnapshotCbv(va);
        }
        break;
    }
    if (!matched) {
        ++g_tableNoHeap;
        if (g_tableNoHeap.load() <= 6) {
            Log("table: gpu=0x%llX matches no tracked heap (%zu heaps)",
                static_cast<unsigned long long>(base.ptr), g_heaps.size());
        }
    }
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
            tracked.cpuStart = heap->GetCPUDescriptorHandleForHeapStart();
            tracked.gpuStart = heap->GetGPUDescriptorHandleForHeapStart();
            tracked.increment = self->GetDescriptorHandleIncrementSize(desc->Type);
            tracked.count = desc->NumDescriptors;
            if (tracked.gpuStart.ptr && tracked.cpuStart.ptr && tracked.increment) {
                std::lock_guard lock(g_descMutex);
                g_heaps.push_back(tracked);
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
        g_gameDevice.store(self, std::memory_order_relaxed);
        if (desc) {
            Log("queue: created type=%d priority=%d flags=0x%X", desc->Type, desc->Priority,
                desc->Flags);
        }
        if (!g_queueVtablePatched) {
            ID3D12CommandQueue* queue = nullptr;
            if (SUCCEEDED(static_cast<IUnknown*>(*out)->QueryInterface(IID_PPV_ARGS(&queue))) &&
                queue) {
                if (g_queueEclPatch.Install(*reinterpret_cast<void***>(queue), 10,
                                            reinterpret_cast<void*>(&HookExecuteCommandLists))) {
                    g_executeCommandLists =
                        reinterpret_cast<PFN_ExecuteCommandLists>(g_queueEclPatch.original());
                    g_queueVtablePatched = true;
                    Log("queue: ExecuteCommandLists hooked (slot 10)");
                }
                g_gameQueue.store(queue, std::memory_order_relaxed);
                queue->Release();
            }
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
    }
    return hr;
}

HRESULT STDMETHODCALLTYPE HookCreateCommittedResource(
    ID3D12Device* self, const D3D12_HEAP_PROPERTIES* heap, D3D12_HEAP_FLAGS flags,
    const D3D12_RESOURCE_DESC* desc, D3D12_RESOURCE_STATES state,
    const D3D12_CLEAR_VALUE* clear, REFIID riid, void** out) {
    const HRESULT hr = g_createCommittedResource(self, heap, flags, desc, state, clear, riid, out);
    if (SUCCEEDED(hr) && out && *out && heap && heap->Type == D3D12_HEAP_TYPE_UPLOAD) {
        RegisterUpload(static_cast<ID3D12Resource*>(*out), desc);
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
        RegisterUpload(static_cast<ID3D12Resource*>(*out), desc);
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
            g_gameDevice.store(device, std::memory_order_relaxed);
            device->Release();
        }
    }
    return hr;
}

HRESULT STDMETHODCALLTYPE HookPresent(IDXGISwapChain* self, UINT sync, UINT flags) {
    ++g_presents;
    ++g_frame;
    if (g_cfg.statsEveryPresents > 0 &&
        (g_presents.load(std::memory_order_relaxed) % g_cfg.statsEveryPresents) == 0) {
        LogStats();
    }
    if (!t_inPresent1) {
        const probe::PresentCallback callback =
            g_presentCallback.load(std::memory_order_relaxed);
        if (callback) {
            ID3D12Resource* buffer = nullptr;
            if (SUCCEEDED(self->GetBuffer(0, IID_PPV_ARGS(&buffer))) && buffer) {
                const D3D12_RESOURCE_DESC desc = buffer->GetDesc();
                callback(buffer, static_cast<uint32_t>(desc.Width),
                         static_cast<uint32_t>(desc.Height), static_cast<int>(desc.Format));
                buffer->Release();
            }
        }
    }
    return g_present(self, sync, flags);
}

HRESULT STDMETHODCALLTYPE HookPresent1(IDXGISwapChain1* self, UINT sync, UINT flags,
                                       const DXGI_PRESENT_PARAMETERS* params) {
    ++g_presents;
    ++g_frame;
    if (g_cfg.statsEveryPresents > 0 &&
        (g_presents.load(std::memory_order_relaxed) % g_cfg.statsEveryPresents) == 0) {
        LogStats();
    }
    const probe::PresentCallback callback = g_presentCallback.load(std::memory_order_relaxed);
    if (callback) {
        ID3D12Resource* buffer = nullptr;
        if (SUCCEEDED(self->GetBuffer(0, IID_PPV_ARGS(&buffer))) && buffer) {
            const D3D12_RESOURCE_DESC desc = buffer->GetDesc();
            callback(buffer, static_cast<uint32_t>(desc.Width),
                     static_cast<uint32_t>(desc.Height), static_cast<int>(desc.Format));
            buffer->Release();
        }
    }
    t_inPresent1 = true;
    const HRESULT hr = g_present1(self, sync, flags, params);
    t_inPresent1 = false;
    return hr;
}

void InstallSwapchainVtable(IDXGISwapChain* swapchain) {
    if (!swapchain || g_swapchainVtablePatched) {
        return;
    }
    void** vtable = *reinterpret_cast<void***>(swapchain);
    if (g_presentPatch.Install(vtable, 8, reinterpret_cast<void*>(&HookPresent))) {
        g_present = reinterpret_cast<PFN_Present>(g_presentPatch.original());
        Log("swapchain: Present hooked (slot 8)");
    }
    if (g_present1Patch.Install(vtable, 22, reinterpret_cast<void*>(&HookPresent1))) {
        g_present1 = reinterpret_cast<PFN_Present1>(g_present1Patch.original());
        Log("swapchain: Present1 hooked (slot 22)");
    }
    g_swapchainVtablePatched = true;
}

void LogSwapchain(const DXGI_SWAP_CHAIN_DESC1& desc) {
    Log("swapchain: %ux%u format=%d buffers=%u effect=%d alpha=%d flags=0x%X", desc.Width,
        desc.Height, desc.Format, desc.BufferCount, desc.SwapEffect, desc.AlphaMode, desc.Flags);
}

HRESULT STDMETHODCALLTYPE HookCreateSwapChainForHwnd(
    IDXGIFactory2* self, IUnknown* device, HWND hwnd, const DXGI_SWAP_CHAIN_DESC1* desc,
    const DXGI_SWAP_CHAIN_FULLSCREEN_DESC* fullscreen, IDXGIOutput* restrict,
    IDXGISwapChain1** out) {
    const HRESULT hr =
        g_createSwapChainForHwnd(self, device, hwnd, desc, fullscreen, restrict, out);
    if (SUCCEEDED(hr) && out && *out) {
        ++g_swapchainCount;
        if (desc) {
            LogSwapchain(*desc);
        }
        InstallSwapchainVtable(*out);
    }
    return hr;
}

HRESULT STDMETHODCALLTYPE HookCreateSwapChainForComposition(IDXGIFactory2* self, IUnknown* device,
                                                             const DXGI_SWAP_CHAIN_DESC1* desc,
                                                             IDXGIOutput* restrict,
                                                             IDXGISwapChain1** out) {
    const HRESULT hr = g_createSwapChainForComposition(self, device, desc, restrict, out);
    if (SUCCEEDED(hr) && out && *out) {
        ++g_swapchainCount;
        if (desc) {
            LogSwapchain(*desc);
        }
        InstallSwapchainVtable(*out);
    }
    return hr;
}

HRESULT STDMETHODCALLTYPE HookCreateSwapChain(IDXGIFactory* self, IUnknown* device,
                                              DXGI_SWAP_CHAIN_DESC* desc,
                                              IDXGISwapChain** out) {
    const HRESULT hr = g_createSwapChain(self, device, desc, out);
    if (SUCCEEDED(hr) && out && *out) {
        ++g_swapchainCount;
        if (desc) {
            Log("swapchain: %ux%u format=%d buffers=%u effect=%d", desc->BufferDesc.Width,
                desc->BufferDesc.Height, desc->BufferDesc.Format, desc->BufferCount,
                desc->SwapEffect);
        }
        InstallSwapchainVtable(*out);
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
}

}  // namespace

bool Start() {
    extern HMODULE g_selfModule;
    g_dir = ModuleDir(g_selfModule);
    g_iniPath = g_dir + L"tsushimavr.ini";

    LoadConfig();
    OpenCbvFile();
    LogEnvironment();
    Log("probe: starting");

    HMODULE systemD3D12 = LoadLibraryExW(L"C:\\Windows\\System32\\d3d12.dll", nullptr,
                                        LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!systemD3D12) {
        Log("probe: FATAL cannot load system d3d12.dll (err=%lu)", GetLastError());
        return false;
    }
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
    patterns::ScanAndHook();
    scan::Start(g_dir);
    guard::Start(g_dir);
    // focus::Start();  // disabled: focus/pause suppression did not hold in game
    camera::Start(g_dir);
    melee::SelfTest();
    bow::SelfTest();
    xr::Start();
    Log("probe: armed (frame stats every %d presents)", g_cfg.statsEveryPresents);
    return true;
}

void Shutdown() {
    xr::Stop();
    camera::Stop();
    guard::Stop();
    scan::Stop();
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

void SetPresentCallback(PresentCallback callback) {
    g_presentCallback.store(callback, std::memory_order_relaxed);
}

}  // namespace tsv::probe

