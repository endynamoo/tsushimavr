#include "xr/XrCapture.h"

#include <wrl/client.h>

#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>
#include <thread>
#include <vector>

#include "common/Log.h"
#include "core/SwitchFiles.h"
#include "render/ShaderSet.h"
#include "render/XrCaptureDraw.h"
#include "xr/XrCaptureMath.h"

namespace tsv::xr::xrcapture {
namespace {

using Microsoft::WRL::ComPtr;
using namespace tsv::xr::xrcap;

constexpr int kEntries = 32;       // layer images known (each swapchain the mod lays over the eyes)
constexpr UINT kPerSlot = 64;      // layer draws in one recorded frame (both eyes together)
constexpr DXGI_FORMAT kTargetFormat = xrcapturedraw::kTargetFormat;  // ffmpeg's bgra, sRGB bytes
constexpr UINT kTimingBytes = 256;  // after the frame in each readback: two GPU timestamps

// One swapchain's last image, copied as it was released.
struct Entry {
    XrSwapchain chain = XR_NULL_HANDLE;
    ComPtr<ID3D12Resource> copy;
    DXGI_FORMAT view = DXGI_FORMAT_UNKNOWN;  // the SRV's format (the swapchain's own)
    UINT width = 0, height = 0;
    bool filled = false;       // copied at least once (in PIXEL_SHADER_RESOURCE since)
    bool refused = false;      // not copyable (arrays, mips, samples, an odd format): left out
    uint64_t lastFrame = 0;
};

// A copy let go of: released once the XR queue has finished every list that could use it.
struct Grave {
    ComPtr<ID3D12Resource> resource;
    uint64_t idle = 0;
};

ID3D12Device* g_device = nullptr;
ID3D12CommandQueue* g_queue = nullptr;
DXGI_FORMAT g_eyeFormat = DXGI_FORMAT_UNKNOWN;
uint32_t g_eyeW = 0, g_eyeH = 0;
std::wstring g_dir;

Settings g_settings;               // XR thread
int g_width = 0, g_height = 0;     // the stream's size, fixed once the output is made
Pacer g_pacer;
bool g_due = false;
uint64_t g_frame = 0;
uint64_t g_idle = 0;

Entry g_entries[kEntries];
std::vector<Grave> g_graves;
ComPtr<ID3D12DescriptorHeap> g_cpuHeap;  // the copies' SRVs (copied into the slot's part of g_gpuHeap)
ComPtr<ID3D12DescriptorHeap> g_gpuHeap;  // kSlots x kPerSlot, shader visible
ComPtr<ID3D12DescriptorHeap> g_rtvHeap;
UINT g_srvStep = 0;
xrcapturedraw::Pipeline g_pipe;  // render/XrCaptureDraw.h
bool g_pipelineTried = false;
bool g_outputTried = false;
ComPtr<ID3D12Resource> g_target;
ComPtr<ID3D12Resource> g_readback[kSlots];
uint8_t* g_mapped[kSlots] = {};
UINT g_pitch = 0;
uint64_t g_frameBytes = 0;
ComPtr<ID3D12CommandAllocator> g_allocators[kSlots];
ComPtr<ID3D12GraphicsCommandList> g_list;
ComPtr<ID3D12QueryHeap> g_queries;
ComPtr<ID3D12Fence> g_fence;
uint64_t g_fenceValue = 0;  // XR thread
double g_tickUs = 0.0;      // microseconds per GPU timestamp tick

// The ring between the XR thread (fills `head`) and the writer (empties `tail`): XrCaptureMath.h Ring.
std::atomic<uint8_t> g_state[kSlots];
uint64_t g_slotFence[kSlots] = {};
uint32_t g_head = 0;  // XR thread
uint32_t g_tail = 0;  // writer

std::atomic<bool> g_connected{false};
std::atomic<bool> g_wantPipe{false};
std::atomic<bool> g_writerStarted{false};
std::atomic<bool> g_outputReady{false};  // the size, pitch and readbacks are made (the writer waits for it)
std::thread g_writer;
HANDLE g_stop = nullptr;
HANDLE g_wake = nullptr;
std::mutex g_pipeMutex;
std::wstring g_pipePath;  // under g_pipeMutex

// The 10 s line.
uint64_t g_taken = 0, g_dropped = 0, g_composeUs = 0;  // XR thread
std::atomic<uint64_t> g_written{0}, g_writeUs{0}, g_gpuUs{0};
uint64_t g_statsAt = 0;

int64_t NowUs() {
    LARGE_INTEGER now{}, frequency{};
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&frequency);
    return static_cast<int64_t>(static_cast<double>(now.QuadPart) * 1e6 / static_cast<double>(frequency.QuadPart));
}

const char* EyeName(Eye eye) {
    return eye == Eye::Left ? "left eye" : eye == Eye::Both ? "both eyes side by side" : "right eye";
}

// The typeless family of a swapchain format (the copy is made in it, read with the format itself).
DXGI_FORMAT Family(DXGI_FORMAT f) {
    switch (f) {
        case DXGI_FORMAT_R8G8B8A8_TYPELESS:
        case DXGI_FORMAT_R8G8B8A8_UNORM:
        case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:
            return DXGI_FORMAT_R8G8B8A8_TYPELESS;
        case DXGI_FORMAT_B8G8R8A8_TYPELESS:
        case DXGI_FORMAT_B8G8R8A8_UNORM:
        case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB:
            return DXGI_FORMAT_B8G8R8A8_TYPELESS;
        case DXGI_FORMAT_R16G16B16A16_TYPELESS:
        case DXGI_FORMAT_R16G16B16A16_FLOAT:
            return DXGI_FORMAT_R16G16B16A16_TYPELESS;
        case DXGI_FORMAT_R10G10B10A2_TYPELESS:
        case DXGI_FORMAT_R10G10B10A2_UNORM:
            return DXGI_FORMAT_R10G10B10A2_TYPELESS;
        default:
            return DXGI_FORMAT_UNKNOWN;
    }
}
bool Typeless(DXGI_FORMAT f) {
    return f == DXGI_FORMAT_R8G8B8A8_TYPELESS || f == DXGI_FORMAT_B8G8R8A8_TYPELESS ||
           f == DXGI_FORMAT_R16G16B16A16_TYPELESS || f == DXGI_FORMAT_R10G10B10A2_TYPELESS;
}

D3D12_RESOURCE_BARRIER Transition(ID3D12Resource* resource, D3D12_RESOURCE_STATES before,
                                  D3D12_RESOURCE_STATES after) {
    D3D12_RESOURCE_BARRIER b{};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition.pResource = resource;
    b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    b.Transition.StateBefore = before;
    b.Transition.StateAfter = after;
    return b;
}

// ---- The switch -------------------------------------------------------------------------------

void StartWriter();

void ReadSettings(bool force) {
    static uint64_t lastCheck = 0;
    static FILETIME lastWrite{};
    static bool lastThere = false;
    static bool read = false;
    const uint64_t now = GetTickCount64();
    if (!force && read && now - lastCheck < 1000) return;
    lastCheck = now;
    const std::wstring path = g_dir + L"xr_capture.txt";
    WIN32_FILE_ATTRIBUTE_DATA data{};
    const bool there = GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data) != 0;
    const FILETIME stamp = there ? data.ftLastWriteTime : FILETIME{};
    if (!force && read && there == lastThere && CompareFileTime(&stamp, &lastWrite) == 0) return;
    read = true;
    lastThere = there;
    lastWrite = stamp;
    bool on = false;
    const std::string text = switches::SwitchText(g_dir, L"xr_capture.txt", &on);
    Settings next = Parse(on, text);
    if (g_target && (next.width != g_width || next.height != g_height)) {
        Log("xr capture: the size stays %dx%d until the game starts again (xr_capture.txt asks %dx%d)", g_width,
            g_height, next.width, next.height);
        next.width = g_width;
        next.height = g_height;
    }
    const bool pipeChanged = next.pipe != g_settings.pipe;
    g_settings = next;
    {
        std::lock_guard lock(g_pipeMutex);
        g_pipePath = L"\\\\.\\pipe\\" + std::wstring(next.pipe.begin(), next.pipe.end());
    }
    if (next.on) {
        Log("xr capture: ON, the %s, %dx%d %s%s, %d fps, \\\\.\\pipe\\%s (xr_capture.txt)%s", EyeName(next.eye),
            next.width, next.height, next.fit ? "fit (the whole eye)" : "crop (the eye's middle)",
            next.fit ? "" : (next.scale != 1.0f ? ", scaled" : ", 1:1"), next.fps, next.pipe.c_str(),
            next.understood ? "" : "; some of it was not understood (on|off eye right|left|both size W H fps N "
                                   "pipe <name> fit|crop scale <1..4>)");
        if (pipeChanged && g_connected.load()) {
            Log("xr capture: the pipe's new name is used once the reader on the old one leaves");
        }
    } else {
        Log("xr capture: off (%s)", there ? "xr_capture.txt says off" : "no xr_capture.txt");
    }
    g_wantPipe.store(next.on);
    if (next.on) StartWriter();
    if (g_wake) SetEvent(g_wake);
}

// ---- GPU objects (made once) ------------------------------------------------------------------

bool MakePipeline() {
    if (g_pipe.pso) return true;
    if (g_pipelineTried) return false;
    g_pipelineTried = true;
    const char* step = "pipeline";
    const HRESULT hr = xrcapturedraw::Create(g_device, kTargetFormat, &g_pipe, &step);
    if (FAILED(hr)) {
        Log("xr capture: the %s failed (0x%08X): no recording", step, static_cast<unsigned>(hr));
        xrcapturedraw::Release(&g_pipe);
        return false;
    }
    Log("xr capture: pipeline ready (%s)", shaders::KindName(g_pipe.kind));
    return true;
}

bool MakeOutput() {
    if (g_target) return true;
    if (g_outputTried) return false;
    g_outputTried = true;
    g_width = g_settings.width;
    g_height = g_settings.height;
    D3D12_HEAP_PROPERTIES defaultHeap{D3D12_HEAP_TYPE_DEFAULT};
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    desc.Width = static_cast<UINT64>(g_width);
    desc.Height = static_cast<UINT>(g_height);
    desc.DepthOrArraySize = 1;
    desc.MipLevels = 1;
    desc.Format = kTargetFormat;
    desc.SampleDesc = {1, 0};
    desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    D3D12_CLEAR_VALUE clear{};
    clear.Format = kTargetFormat;
    HRESULT hr = g_device->CreateCommittedResource(&defaultHeap, D3D12_HEAP_FLAG_NONE, &desc,
                                                   D3D12_RESOURCE_STATE_COPY_SOURCE, &clear, IID_PPV_ARGS(&g_target));
    D3D12_DESCRIPTOR_HEAP_DESC rtvDesc{D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 1, D3D12_DESCRIPTOR_HEAP_FLAG_NONE, 0};
    if (SUCCEEDED(hr)) hr = g_device->CreateDescriptorHeap(&rtvDesc, IID_PPV_ARGS(&g_rtvHeap));
    if (SUCCEEDED(hr)) g_device->CreateRenderTargetView(g_target.Get(), nullptr, g_rtvHeap->GetCPUDescriptorHandleForHeapStart());
    g_pitch = RowPitch(static_cast<uint32_t>(g_width), 4);
    g_frameBytes = static_cast<uint64_t>(g_pitch) * static_cast<uint64_t>(g_height);
    D3D12_HEAP_PROPERTIES readbackHeap{D3D12_HEAP_TYPE_READBACK};
    D3D12_RESOURCE_DESC buffer{};
    buffer.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    buffer.Width = g_frameBytes + kTimingBytes;
    buffer.Height = 1;
    buffer.DepthOrArraySize = 1;
    buffer.MipLevels = 1;
    buffer.SampleDesc = {1, 0};
    buffer.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    for (int i = 0; i < kSlots && SUCCEEDED(hr); ++i) {
        hr = g_device->CreateCommittedResource(&readbackHeap, D3D12_HEAP_FLAG_NONE, &buffer,
                                               D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&g_readback[i]));
        void* mapped = nullptr;
        if (SUCCEEDED(hr)) hr = g_readback[i]->Map(0, nullptr, &mapped);  // kept mapped (a readback heap may be)
        g_mapped[i] = static_cast<uint8_t*>(mapped);
        if (SUCCEEDED(hr)) {
            hr = g_device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&g_allocators[i]));
        }
        g_state[i].store(static_cast<uint8_t>(SlotState::Free));
    }
    if (SUCCEEDED(hr)) {
        hr = g_device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, g_allocators[0].Get(), nullptr,
                                         IID_PPV_ARGS(&g_list));
    }
    if (SUCCEEDED(hr)) g_list->Close();
    D3D12_DESCRIPTOR_HEAP_DESC gpuDesc{D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, kSlots * kPerSlot,
                                       D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE, 0};
    if (SUCCEEDED(hr)) hr = g_device->CreateDescriptorHeap(&gpuDesc, IID_PPV_ARGS(&g_gpuHeap));
    D3D12_QUERY_HEAP_DESC queryDesc{D3D12_QUERY_HEAP_TYPE_TIMESTAMP, 2 * kSlots, 0};
    if (SUCCEEDED(hr) && FAILED(g_device->CreateQueryHeap(&queryDesc, IID_PPV_ARGS(&g_queries)))) {
        g_queries.Reset();  // no GPU timing, the recording still goes
    }
    UINT64 frequency = 0;
    if (g_queries && SUCCEEDED(g_queue->GetTimestampFrequency(&frequency)) && frequency) {
        g_tickUs = 1e6 / static_cast<double>(frequency);
    }
    if (FAILED(hr)) {
        Log("xr capture: the recording's image or readback failed (0x%08X, %dx%d): no recording",
            static_cast<unsigned>(hr), g_width, g_height);
        g_target.Reset();
        return false;
    }
    g_outputReady.store(true, std::memory_order_release);
    Log("xr capture: the recording's image %dx%d (sRGB BGRA), %d readback slots of %.1f MB", g_width, g_height,
        kSlots, static_cast<double>(g_frameBytes) / 1048576.0);
    return true;
}

// ---- The writer thread ------------------------------------------------------------------------

// Waits for `handle`, or the stop; false on the stop (or a timeout).
bool WaitFor(HANDLE handle, DWORD ms) {
    HANDLE both[2] = {handle, g_stop};
    return WaitForMultipleObjects(2, both, FALSE, ms) == WAIT_OBJECT_0;
}

// The next recorded slot, once the GPU is done with it (blocking up to `ms`); -1 if none.
int NextSlot(HANDLE fenceEvent, DWORD ms) {
    const int slot = static_cast<int>(g_tail % kSlots);
    if (g_state[slot].load(std::memory_order_acquire) != static_cast<uint8_t>(SlotState::Recorded)) return -1;
    const uint64_t value = g_slotFence[slot];
    if (g_fence->GetCompletedValue() < value) {
        if (FAILED(g_fence->SetEventOnCompletion(value, fenceEvent)) || !WaitFor(fenceEvent, ms)) return -1;
    }
    g_state[slot].store(static_cast<uint8_t>(SlotState::Writing), std::memory_order_relaxed);
    return slot;
}

void Done(int slot) {
    g_state[slot].store(static_cast<uint8_t>(SlotState::Free), std::memory_order_release);
    ++g_tail;
}

// Writes `bytes` on the pipe (overlapped, so the stop can cut it short). False if the reader left.
bool WritePipe(HANDLE pipe, HANDLE ioEvent, const uint8_t* data, uint64_t bytes) {
    while (bytes > 0) {
        const DWORD chunk = static_cast<DWORD>(std::min<uint64_t>(bytes, 64ull << 20));
        OVERLAPPED ov{};
        ov.hEvent = ioEvent;
        DWORD done = 0;
        if (!WriteFile(pipe, data, chunk, &done, &ov)) {
            if (GetLastError() != ERROR_IO_PENDING) return false;
            if (!WaitFor(ioEvent, INFINITE)) {
                CancelIoEx(pipe, &ov);
                GetOverlappedResult(pipe, &ov, &done, TRUE);
                return false;
            }
            if (!GetOverlappedResult(pipe, &ov, &done, FALSE)) return false;
        }
        if (done == 0) return false;
        data += done;
        bytes -= done;
    }
    return true;
}

void WriterMain() {
    HANDLE pipe = INVALID_HANDLE_VALUE;
    HANDLE ioEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    HANDLE fenceEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    std::vector<uint8_t> tight;  // the frame without the readback's row padding (made once)
    std::wstring path;
    bool failedLogged = false;
    uint64_t sessionFrames = 0;
    auto closePipe = [&](const char* why) {
        if (pipe == INVALID_HANDLE_VALUE) return;
        if (g_connected.load()) {
            Log("xr capture: the reader on the pipe %s (%llu frames written to it)", why,
                static_cast<unsigned long long>(sessionFrames));
        }
        g_connected.store(false);
        DisconnectNamedPipe(pipe);
        CloseHandle(pipe);
        pipe = INVALID_HANDLE_VALUE;
    };
    // Lets go of the frames recorded but not written (once the GPU has finished each: its allocator
    // is reset when the slot is taken again).
    auto drain = [&]() {
        for (int guard = 0; guard < kSlots; ++guard) {
            const int slot = NextSlot(fenceEvent, 1000);
            if (slot < 0) break;
            Done(slot);
        }
    };
    while (WaitForSingleObject(g_stop, 0) != WAIT_OBJECT_0) {
        if (!g_outputReady.load(std::memory_order_acquire)) {  // the XR thread makes it on its next frame
            WaitFor(g_wake, 250);
            continue;
        }
        if (!g_wantPipe.load() || !g_fence) {
            closePipe("was let go (xr_capture.txt off)");
            drain();
            WaitFor(g_wake, 250);
            continue;
        }
        if (pipe == INVALID_HANDLE_VALUE) {
            {
                std::lock_guard lock(g_pipeMutex);
                path = g_pipePath;
            }
            pipe = CreateNamedPipeW(path.c_str(), PIPE_ACCESS_OUTBOUND | FILE_FLAG_OVERLAPPED | FILE_FLAG_FIRST_PIPE_INSTANCE,
                                    PIPE_TYPE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS, 1,
                                    static_cast<DWORD>(std::min<uint64_t>(g_frameBytes, 64u << 20)),
                                    0, 0, nullptr);
            if (pipe == INVALID_HANDLE_VALUE) {
                if (!failedLogged) {
                    failedLogged = true;
                    Log("xr capture: the pipe %ls could not be made (error %lu): tried again every 2 s", path.c_str(),
                        GetLastError());
                }
                WaitFor(g_wake, 2000);
                continue;
            }
            failedLogged = false;
            Log("xr capture: waiting for a reader on %ls (tools/rec_xr.ps1)", path.c_str());
        }
        if (!g_connected.load()) {
            OVERLAPPED ov{};
            ov.hEvent = ioEvent;
            ResetEvent(ioEvent);
            bool connected = ConnectNamedPipe(pipe, &ov) != 0;
            if (!connected) {
                const DWORD error = GetLastError();
                if (error == ERROR_PIPE_CONNECTED) {
                    connected = true;
                } else if (error == ERROR_IO_PENDING) {
                    HANDLE three[3] = {ioEvent, g_stop, g_wake};
                    const DWORD woke = WaitForMultipleObjects(3, three, FALSE, INFINITE);
                    DWORD unused = 0;
                    if (woke == WAIT_OBJECT_0) {
                        connected = GetOverlappedResult(pipe, &ov, &unused, FALSE) != 0;
                    } else {
                        CancelIoEx(pipe, &ov);
                        GetOverlappedResult(pipe, &ov, &unused, TRUE);
                        continue;  // the stop, or the switch changed: looked at again
                    }
                }
            }
            if (!connected) {
                closePipe("could not connect");
                continue;
            }
            drain();  // nothing older than the reader goes to it
            sessionFrames = 0;
            if (!TightRows(static_cast<uint32_t>(g_width)) && tight.size() != static_cast<size_t>(g_width) * g_height * 4) {
                tight.assign(static_cast<size_t>(g_width) * g_height * 4, 0);
            }
            g_connected.store(true);
            Log("xr capture: a reader is on %ls: %dx%d bgra frames (ffmpeg -f rawvideo -pix_fmt bgra -s %dx%d)",
                path.c_str(), g_width, g_height, g_width, g_height);
        }
        const int slot = NextSlot(fenceEvent, 100);
        if (slot < 0) {
            HANDLE both[2] = {g_wake, g_stop};
            WaitForMultipleObjects(2, both, FALSE, 100);
            continue;
        }
        const int64_t start = NowUs();
        const uint8_t* frame = g_mapped[slot];
        if (g_tickUs > 0.0) {
            uint64_t stamps[2] = {};
            std::memcpy(stamps, frame + g_frameBytes, sizeof(stamps));
            if (stamps[1] > stamps[0]) {
                g_gpuUs.fetch_add(static_cast<uint64_t>(static_cast<double>(stamps[1] - stamps[0]) * g_tickUs));
            }
        }
        const uint64_t rowBytes = static_cast<uint64_t>(g_width) * 4;
        if (rowBytes != g_pitch) {
            for (int y = 0; y < g_height; ++y) {
                std::memcpy(tight.data() + rowBytes * y, frame + static_cast<uint64_t>(g_pitch) * y, rowBytes);
            }
            frame = tight.data();
        }
        const bool ok = WritePipe(pipe, ioEvent, frame, rowBytes * g_height);
        Done(slot);
        if (!ok) {
            closePipe("left");
            continue;
        }
        ++sessionFrames;
        g_written.fetch_add(1);
        g_writeUs.fetch_add(static_cast<uint64_t>(NowUs() - start));
    }
    closePipe("was closed (the session ended)");
    drain();
    if (ioEvent) CloseHandle(ioEvent);
    if (fenceEvent) CloseHandle(fenceEvent);
}

void StartWriter() {
    if (g_writerStarted.exchange(true)) return;
    g_stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    g_wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!g_stop || !g_wake) {
        Log("xr capture: no events for the writer: no recording");
        return;
    }
    g_writer = std::thread(WriterMain);
}

// ---- Layers -----------------------------------------------------------------------------------

Entry* Find(XrSwapchain chain) {
    for (Entry& e : g_entries) {
        if (e.chain == chain && chain != XR_NULL_HANDLE) return &e;
    }
    return nullptr;
}

D3D12_CPU_DESCRIPTOR_HANDLE CpuSrv(const Entry* e) {
    D3D12_CPU_DESCRIPTOR_HANDLE h = g_cpuHeap->GetCPUDescriptorHandleForHeapStart();
    h.ptr += static_cast<SIZE_T>(e - g_entries) * g_srvStep;
    return h;
}

// Makes (or remakes) `e`'s copy for an image of `desc`. A copy let go of waits in g_graves.
bool MakeCopy(Entry* e, const D3D12_RESOURCE_DESC& source, DXGI_FORMAT format) {
    if (e->copy) g_graves.push_back({std::move(e->copy), g_idle});
    e->filled = false;
    e->refused = false;
    const DXGI_FORMAT family = Family(source.Format);
    const DXGI_FORMAT view = Typeless(source.Format) ? format : source.Format;
    if (source.Dimension != D3D12_RESOURCE_DIMENSION_TEXTURE2D || source.DepthOrArraySize != 1 ||
        source.MipLevels != 1 || source.SampleDesc.Count != 1 || family == DXGI_FORMAT_UNKNOWN ||
        Family(view) != family) {
        e->refused = true;
        Log("xr capture: a layer's image is not one it copies (%ux%u, format %d/%d, array %u, mips %u, samples %u): "
            "left out of the recording", static_cast<unsigned>(source.Width), source.Height,
            static_cast<int>(source.Format), static_cast<int>(format), static_cast<unsigned>(source.DepthOrArraySize),
            static_cast<unsigned>(source.MipLevels), static_cast<unsigned>(source.SampleDesc.Count));
        return false;
    }
    D3D12_HEAP_PROPERTIES heap{D3D12_HEAP_TYPE_DEFAULT};
    D3D12_RESOURCE_DESC desc = source;
    desc.Format = family;
    desc.Flags = D3D12_RESOURCE_FLAG_NONE;
    desc.Alignment = 0;
    if (FAILED(g_device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_COPY_DEST,
                                                 nullptr, IID_PPV_ARGS(&e->copy)))) {
        e->refused = true;
        Log("xr capture: a layer's copy (%ux%u) could not be made: left out", static_cast<unsigned>(source.Width),
            source.Height);
        return false;
    }
    D3D12_SHADER_RESOURCE_VIEW_DESC srv{};
    srv.Format = view;
    srv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    srv.Texture2D.MipLevels = 1;
    g_device->CreateShaderResourceView(e->copy.Get(), &srv, CpuSrv(e));
    e->view = view;
    e->width = static_cast<UINT>(source.Width);
    e->height = source.Height;
    return true;
}

// The pose of `space` in `base` at `time` (a few per frame, kept for the frame).
struct Located {
    XrSpace space = XR_NULL_HANDLE;
    Pose pose;
    bool ok = false;
};

Pose ToPose(const XrPosef& p) {
    return {{p.orientation.x, p.orientation.y, p.orientation.z, p.orientation.w}, {p.position.x, p.position.y, p.position.z}};
}

bool LocateIn(XrSpace space, XrSpace base, XrTime time, Located* cache, int* count, Pose* out) {
    if (space == base) {
        *out = Pose{};
        return true;
    }
    for (int i = 0; i < *count; ++i) {
        if (cache[i].space == space) {
            *out = cache[i].pose;
            return cache[i].ok;
        }
    }
    XrSpaceLocation location{XR_TYPE_SPACE_LOCATION};
    const bool ok = XR_SUCCEEDED(xrLocateSpace(space, base, time, &location)) &&
                    (location.locationFlags & XR_SPACE_LOCATION_ORIENTATION_VALID_BIT) &&
                    (location.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT);
    const Pose pose = ok ? ToPose(location.pose) : Pose{};
    if (*count < 8) cache[(*count)++] = {space, pose, ok};
    *out = pose;
    return ok;
}

void LogUnknown(XrSwapchain chain) {
    static XrSwapchain said[8] = {};
    for (XrSwapchain s : said) {
        if (s == chain) return;
    }
    for (XrSwapchain& s : said) {
        if (s == XR_NULL_HANDLE) {
            s = chain;
            Log("xr capture: a layer's image was never copied (swapchain %p): left out of the recording",
                reinterpret_cast<void*>(chain));
            return;
        }
    }
}

void Fill(float out[4], float a, float b, float c, float d) {
    out[0] = a;
    out[1] = b;
    out[2] = c;
    out[3] = d;
}

Alpha AlphaOf(XrCompositionLayerFlags flags) {
    if (!(flags & XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT)) return Alpha::Opaque;
    return (flags & XR_COMPOSITION_LAYER_UNPREMULTIPLIED_ALPHA_BIT) ? Alpha::Unpremultiplied : Alpha::Premultiplied;
}

bool Visible(XrEyeVisibility visibility, int eye) {
    return visibility == XR_EYE_VISIBILITY_BOTH || (visibility == XR_EYE_VISIBILITY_LEFT && eye == 0) ||
           (visibility == XR_EYE_VISIBILITY_RIGHT && eye == 1);
}

void Rect01(const Entry* e, const XrRect2Di& rect, float out[4]) {
    const float w = static_cast<float>(std::max<UINT>(1, e->width)), h = static_cast<float>(std::max<UINT>(1, e->height));
    Fill(out, static_cast<float>(rect.offset.x) / w, static_cast<float>(rect.offset.y) / h,
         static_cast<float>(rect.extent.width) / w, static_cast<float>(rect.extent.height) / h);
}

}  // namespace

// ---- The XR thread's calls --------------------------------------------------------------------

void Init(ID3D12Device* device, ID3D12CommandQueue* queue, DXGI_FORMAT eyeFormat, uint32_t eyeW, uint32_t eyeH,
          const std::wstring& dir) {
    g_device = device;
    g_queue = queue;
    g_eyeFormat = eyeFormat;
    g_eyeW = eyeW;
    g_eyeH = eyeH;
    g_dir = dir;
    if (!g_device || !g_queue) return;
    D3D12_DESCRIPTOR_HEAP_DESC cpuDesc{D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, kEntries, D3D12_DESCRIPTOR_HEAP_FLAG_NONE, 0};
    if (FAILED(g_device->CreateDescriptorHeap(&cpuDesc, IID_PPV_ARGS(&g_cpuHeap))) ||
        FAILED(g_device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&g_fence)))) {
        Log("xr capture: no descriptor heap or fence: no recording");
        g_cpuHeap.Reset();
        g_fence.Reset();
        return;
    }
    g_srvStep = g_device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    g_graves.reserve(64);
    for (auto& s : g_state) s.store(static_cast<uint8_t>(SlotState::Free));
    ReadSettings(true);  // at once (and again for a new session): the layers drawn once (menus, the spinner)
                         // are copied from the start
}

void BeginFrame() {
    g_due = false;
    ++g_frame;
    if (!g_cpuHeap || !g_fence) return;
    ReadSettings(false);
    const uint64_t now = GetTickCount64();
    if (g_connected.load() && now - g_statsAt >= 10000) {
        if (g_statsAt && (g_taken || g_dropped)) {
            const uint64_t written = g_written.exchange(0);
            const uint64_t writeUs = g_writeUs.exchange(0);
            const uint64_t gpuUs = g_gpuUs.exchange(0);
            Log("xr capture: 10 s: %llu frames recorded, %llu dropped (no slot free: the reader is behind), %llu "
                "written (%.2f ms each), the composite %.0f us CPU and %.0f us GPU a frame",
                static_cast<unsigned long long>(g_taken), static_cast<unsigned long long>(g_dropped),
                static_cast<unsigned long long>(written), written ? writeUs / 1000.0 / written : 0.0,
                g_taken ? static_cast<double>(g_composeUs) / g_taken : 0.0,
                written ? static_cast<double>(gpuUs) / written : 0.0);
        }
        g_statsAt = now;
        g_taken = g_dropped = g_composeUs = 0;
    }
    if (!g_settings.on) return;
    if (!MakePipeline() || !MakeOutput()) return;  // once, as soon as the switch is on
    if (!g_connected.load()) return;
    if (!g_pacer.Due(NowUs(), g_settings.fps)) return;
    const int slot = static_cast<int>(g_head % kSlots);
    if (g_state[slot].load(std::memory_order_acquire) != static_cast<uint8_t>(SlotState::Free)) {
        ++g_dropped;  // the writer is behind: this frame is not recorded (the headset's is never held)
        return;
    }
    g_due = true;
}

bool Active() { return g_settings.on && g_cpuHeap && g_fence; }
bool Due() { return g_due; }
bool WantsLeft() { return g_settings.eye != Eye::Right; }

void Tap(ID3D12GraphicsCommandList* list, XrSwapchain chain, ID3D12Resource* image, DXGI_FORMAT format) {
    if (!Active() || !list || !image || chain == XR_NULL_HANDLE) return;
    Entry* e = Find(chain);
    const D3D12_RESOURCE_DESC desc = image->GetDesc();
    if (!e) {
        for (Entry& free : g_entries) {
            if (free.chain == XR_NULL_HANDLE) {
                e = &free;
                break;
            }
        }
        if (!e) {  // full: the one copied longest ago makes room (its chain is likely gone)
            e = &g_entries[0];
            for (Entry& old : g_entries) {
                if (old.lastFrame < e->lastFrame) e = &old;
            }
        }
        e->chain = chain;
        MakeCopy(e, desc, format);
    } else if (!e->refused && (desc.Width != e->width || desc.Height != e->height || Family(desc.Format) != Family(e->view))) {
        MakeCopy(e, desc, format);  // a handle used again for another image
    }
    if (e->refused || !e->copy) return;
    // A chain drawn every frame (the eyes, the HUD, the realm) is copied only on a recorded frame;
    // one drawn now and then (a menu's panel, the spinner's atlas) each time it is drawn.
    if (e->filled && !g_due && e->lastFrame + 1 >= g_frame) {
        e->lastFrame = g_frame;
        return;
    }
    D3D12_RESOURCE_BARRIER before[2] = {
        Transition(image, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_SOURCE),
        Transition(e->copy.Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_DEST)};
    list->ResourceBarrier(e->filled ? 2 : 1, before);  // a new copy starts in COPY_DEST
    list->CopyResource(e->copy.Get(), image);
    D3D12_RESOURCE_BARRIER after[2] = {
        Transition(image, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET),
        Transition(e->copy.Get(), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE)};
    list->ResourceBarrier(2, after);
    e->filled = true;
    e->lastFrame = g_frame;
}

void QueueIdle() {
    ++g_idle;
    if (g_graves.empty()) return;
    size_t kept = 0;
    for (Grave& g : g_graves) {
        if (g.idle < g_idle) {
            g.resource.Reset();  // every list that could read it was run before this frame's
        } else {
            g_graves[kept++] = std::move(g);
        }
    }
    g_graves.resize(kept);
}

void Compose(XrSpace viewSpace, const XrView* views, uint32_t viewCount, XrTime displayTime,
             const XrCompositionLayerBaseHeader* const* layers, uint32_t layerCount) {
    if (!g_due) return;
    g_due = false;
    if (!g_connected.load() || !g_pipe.pso || !g_target) return;
    const int64_t start = NowUs();
    const int slot = static_cast<int>(g_head % kSlots);
    if (g_state[slot].load(std::memory_order_acquire) != static_cast<uint8_t>(SlotState::Free)) return;
    if (FAILED(g_allocators[slot]->Reset()) || FAILED(g_list->Reset(g_allocators[slot].Get(), g_pipe.pso))) return;
    ID3D12GraphicsCommandList* list = g_list.Get();
    if (g_queries) list->EndQuery(g_queries.Get(), D3D12_QUERY_TYPE_TIMESTAMP, slot * 2);
    D3D12_RESOURCE_BARRIER toTarget =
        Transition(g_target.Get(), D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
    list->ResourceBarrier(1, &toTarget);
    const D3D12_CPU_DESCRIPTOR_HANDLE rtv = g_rtvHeap->GetCPUDescriptorHandleForHeapStart();
    static constexpr float kBlack[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    list->ClearRenderTargetView(rtv, kBlack, 0, nullptr);
    list->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
    ID3D12DescriptorHeap* heaps[] = {g_gpuHeap.Get()};
    list->SetDescriptorHeaps(1, heaps);

    // The first projection layer is the camera (the eye image as drawn, at the pose it was drawn
    // for); with none (the screen, a menu of quads), the eye as located for this frame.
    const XrCompositionLayerProjection* camera = nullptr;
    for (uint32_t i = 0; i < layerCount && layers; ++i) {
        if (layers[i] && layers[i]->type == XR_TYPE_COMPOSITION_LAYER_PROJECTION) {
            camera = reinterpret_cast<const XrCompositionLayerProjection*>(layers[i]);
            break;
        }
    }
    const bool both = g_settings.eye == Eye::Both;
    const int regionW = both ? g_width / 2 : g_width;
    UINT drawn = 0;
    Located located[8];
    int locatedCount = 0;
    for (int pass = 0; pass < (both ? 2 : 1); ++pass) {
        const int eye = both ? pass : (g_settings.eye == Eye::Left ? 0 : 1);
        XrSpace camSpace = viewSpace;
        Pose camPose;
        XrFovf fov{};
        int eyeW = static_cast<int>(g_eyeW), eyeH = static_cast<int>(g_eyeH);
        if (camera && camera->viewCount > 0 && camera->views) {
            const XrCompositionLayerProjectionView& v = camera->views[std::min<uint32_t>(eye, camera->viewCount - 1)];
            camSpace = camera->space;
            camPose = ToPose(v.pose);
            fov = v.fov;
            eyeW = v.subImage.imageRect.extent.width;
            eyeH = v.subImage.imageRect.extent.height;
        } else if (views && viewCount > static_cast<uint32_t>(eye)) {
            camPose = ToPose(views[eye].pose);
            fov = views[eye].fov;
        } else {
            continue;
        }
        const Placement place = Place(eyeW, eyeH, regionW, g_height, g_settings.fit, g_settings.scale);
        const CameraMap map = MapCamera(place.src, eyeW, eyeH, std::tan(fov.angleLeft), std::tan(fov.angleRight),
                                        std::tan(fov.angleUp), std::tan(fov.angleDown));
        D3D12_VIEWPORT viewport{static_cast<float>(pass * regionW) + place.dst.x, place.dst.y, place.dst.w,
                                place.dst.h, 0.0f, 1.0f};
        D3D12_RECT scissor{static_cast<LONG>(viewport.TopLeftX), static_cast<LONG>(viewport.TopLeftY),
                           static_cast<LONG>(viewport.TopLeftX + viewport.Width),
                           static_cast<LONG>(viewport.TopLeftY + viewport.Height)};
        list->RSSetViewports(1, &viewport);
        list->RSSetScissorRects(1, &scissor);
        for (uint32_t i = 0; i < layerCount && layers && drawn < kPerSlot; ++i) {
            const XrCompositionLayerBaseHeader* layer = layers[i];
            if (!layer) continue;
            Constants c{};
            Fill(c.cam, map.a0, map.a1, map.b0, map.b1);
            const Entry* e = nullptr;
            Pose spacePose;
            if (layer->type == XR_TYPE_COMPOSITION_LAYER_PROJECTION) {
                const auto* p = reinterpret_cast<const XrCompositionLayerProjection*>(layer);
                if (!p->views || p->viewCount == 0) continue;
                const XrCompositionLayerProjectionView& v = p->views[std::min<uint32_t>(eye, p->viewCount - 1)];
                e = Find(v.subImage.swapchain);
                if (!e || !e->filled) {
                    LogUnknown(v.subImage.swapchain);
                    continue;
                }
                if (!LocateIn(p->space, camSpace, displayTime, located, &locatedCount, &spacePose)) continue;
                const Pose view = xrcap::Compose(spacePose, ToPose(v.pose));
                // The camera's ray into this view: view^-1 * camera, as rows.
                const Quat q = QMul(Conj(view.q), camPose.q);
                const Vec3 cx = Rotate(q, {1, 0, 0}), cy = Rotate(q, {0, 1, 0}), cz = Rotate(q, {0, 0, 1});
                Fill(c.kind, static_cast<float>(Kind::Projection), static_cast<float>(AlphaOf(layer->layerFlags)), 0, 0);
                Rect01(e, v.subImage.imageRect, c.rect);
                Fill(c.centre, std::tan(v.fov.angleLeft), std::tan(v.fov.angleRight), std::tan(v.fov.angleUp),
                     std::tan(v.fov.angleDown));
                Fill(c.ax, cx.x, cy.x, cz.x, 0);
                Fill(c.ay, cx.y, cy.y, cz.y, 0);
                Fill(c.az, cx.z, cy.z, cz.z, 0);
            } else if (layer->type == XR_TYPE_COMPOSITION_LAYER_QUAD) {
                const auto* q = reinterpret_cast<const XrCompositionLayerQuad*>(layer);
                if (!Visible(q->eyeVisibility, eye)) continue;
                e = Find(q->subImage.swapchain);
                if (!e || !e->filled) {
                    LogUnknown(q->subImage.swapchain);
                    continue;
                }
                if (!LocateIn(q->space, camSpace, displayTime, located, &locatedCount, &spacePose)) continue;
                Vec3 centre, x, y, z;
                LayerFrame(camPose, xrcap::Compose(spacePose, ToPose(q->pose)), &centre, &x, &y, &z);
                Fill(c.kind, static_cast<float>(Kind::Quad), static_cast<float>(AlphaOf(layer->layerFlags)), 0, 0);
                Rect01(e, q->subImage.imageRect, c.rect);
                Fill(c.centre, centre.x, centre.y, centre.z, 0);
                Fill(c.ax, x.x, x.y, x.z, q->size.width * 0.5f);
                Fill(c.ay, y.x, y.y, y.z, q->size.height * 0.5f);
                Fill(c.az, z.x, z.y, z.z, 0);
            } else if (layer->type == XR_TYPE_COMPOSITION_LAYER_CYLINDER_KHR) {
                const auto* cy = reinterpret_cast<const XrCompositionLayerCylinderKHR*>(layer);
                if (!Visible(cy->eyeVisibility, eye) || cy->aspectRatio <= 0.0f) continue;
                e = Find(cy->subImage.swapchain);
                if (!e || !e->filled) {
                    LogUnknown(cy->subImage.swapchain);
                    continue;
                }
                if (!LocateIn(cy->space, camSpace, displayTime, located, &locatedCount, &spacePose)) continue;
                Vec3 centre, x, y, z;
                LayerFrame(camPose, xrcap::Compose(spacePose, ToPose(cy->pose)), &centre, &x, &y, &z);
                Fill(c.kind, static_cast<float>(Kind::Cylinder), static_cast<float>(AlphaOf(layer->layerFlags)), 0, 0);
                Rect01(e, cy->subImage.imageRect, c.rect);
                Fill(c.centre, centre.x, centre.y, centre.z, cy->radius);
                Fill(c.ax, x.x, x.y, x.z, cy->centralAngle);
                Fill(c.ay, y.x, y.y, y.z, cy->radius * cy->centralAngle / cy->aspectRatio);
                Fill(c.az, z.x, z.y, z.z, 0);
            } else {
                continue;  // other kinds the mod does not use
            }
            Fill(c.texel, 1.0f / static_cast<float>(std::max<UINT>(1, e->width)),
                 1.0f / static_cast<float>(std::max<UINT>(1, e->height)), 0, 0);
            const UINT index = static_cast<UINT>(slot) * kPerSlot + drawn++;
            D3D12_CPU_DESCRIPTOR_HANDLE dst = g_gpuHeap->GetCPUDescriptorHandleForHeapStart();
            dst.ptr += static_cast<SIZE_T>(index) * g_srvStep;
            g_device->CopyDescriptorsSimple(1, dst, CpuSrv(e), D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
            D3D12_GPU_DESCRIPTOR_HANDLE table = g_gpuHeap->GetGPUDescriptorHandleForHeapStart();
            table.ptr += static_cast<UINT64>(index) * g_srvStep;
            xrcapturedraw::Draw(list, g_pipe, c, table);
        }
    }
    D3D12_RESOURCE_BARRIER toCopy =
        Transition(g_target.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_SOURCE);
    list->ResourceBarrier(1, &toCopy);
    D3D12_TEXTURE_COPY_LOCATION src{};
    src.pResource = g_target.Get();
    src.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    src.SubresourceIndex = 0;
    D3D12_TEXTURE_COPY_LOCATION dst{};
    dst.pResource = g_readback[slot].Get();
    dst.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    dst.PlacedFootprint.Offset = 0;
    dst.PlacedFootprint.Footprint.Format = kTargetFormat;
    dst.PlacedFootprint.Footprint.Width = static_cast<UINT>(g_width);
    dst.PlacedFootprint.Footprint.Height = static_cast<UINT>(g_height);
    dst.PlacedFootprint.Footprint.Depth = 1;
    dst.PlacedFootprint.Footprint.RowPitch = g_pitch;
    list->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
    if (g_queries) {
        list->EndQuery(g_queries.Get(), D3D12_QUERY_TYPE_TIMESTAMP, slot * 2 + 1);
        list->ResolveQueryData(g_queries.Get(), D3D12_QUERY_TYPE_TIMESTAMP, slot * 2, 2, g_readback[slot].Get(),
                               g_frameBytes);
    }
    if (FAILED(list->Close())) return;
    ID3D12CommandList* lists[] = {list};
    g_queue->ExecuteCommandLists(1, lists);
    g_queue->Signal(g_fence.Get(), ++g_fenceValue);
    g_slotFence[slot] = g_fenceValue;
    g_state[slot].store(static_cast<uint8_t>(SlotState::Recorded), std::memory_order_release);
    ++g_head;
    ++g_taken;
    g_composeUs += static_cast<uint64_t>(NowUs() - start);
    if (g_wake) SetEvent(g_wake);
}

void Shutdown() {
    if (g_writerStarted.load()) {
        if (g_stop) SetEvent(g_stop);
        if (g_writer.joinable()) g_writer.join();
        g_writerStarted.store(false);
    }
    if (g_queue && g_fence) {  // the GPU done with every copy and readback before they go
        HANDLE event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        g_queue->Signal(g_fence.Get(), ++g_fenceValue);
        if (event && SUCCEEDED(g_fence->SetEventOnCompletion(g_fenceValue, event))) WaitForSingleObject(event, 2000);
        if (event) CloseHandle(event);
    }
    for (Entry& e : g_entries) e = Entry{};
    g_graves.clear();
    for (int i = 0; i < kSlots; ++i) {
        if (g_readback[i] && g_mapped[i]) g_readback[i]->Unmap(0, nullptr);
        g_mapped[i] = nullptr;
        g_readback[i].Reset();
        g_allocators[i].Reset();
        g_state[i].store(static_cast<uint8_t>(SlotState::Free));
    }
    g_list.Reset();
    g_queries.Reset();
    g_target.Reset();
    g_rtvHeap.Reset();
    g_gpuHeap.Reset();
    g_cpuHeap.Reset();
    xrcapturedraw::Release(&g_pipe);
    g_fence.Reset();
    if (g_stop) CloseHandle(g_stop);
    if (g_wake) CloseHandle(g_wake);
    g_stop = g_wake = nullptr;
    g_pipelineTried = g_outputTried = false;
    g_head = g_tail = 0;
    g_fenceValue = 0;
    g_connected.store(false);
    g_wantPipe.store(false);
    g_outputReady.store(false);
    g_settings = Settings{};
    g_device = nullptr;
    g_queue = nullptr;
}

}  // namespace tsv::xr::xrcapture
