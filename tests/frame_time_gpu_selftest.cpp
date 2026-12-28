// The frame-time meter (src/platform/FrameTimeMeter.cpp) on Windows' software device: the stamps
// round the mod's own lists, a whole pair's lists run with the meter's stamps between them (the
// work itself unchanged), and the lines it writes. No game, no headset.
//
//   build\bin\frame_time_gpu_selftest.exe

#include <windows.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <wrl/client.h>

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "platform/FrameTimeMeter.h"
#include "platform/Probe.h"

using Microsoft::WRL::ComPtr;
using namespace tsv;

namespace {
int g_checks = 0;
int g_failures = 0;
std::mutex g_lock;
std::vector<std::string> g_lines;
ID3D12CommandQueue* g_queue = nullptr;
int g_calls = 0;

void Check(const char* name, bool ok) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL %s\n", name);
    }
}
bool Logged(const char* text, std::string* line = nullptr) {
    std::lock_guard lock(g_lock);
    for (const std::string& l : g_lines) {
        if (l.find(text) == std::string::npos) continue;
        if (line) *line = l;
        return true;
    }
    return false;
}
bool WaitLogged(const char* text, std::string* line = nullptr) {
    for (int i = 0; i < 100; ++i) {
        if (Logged(text, line)) return true;
        Sleep(50);
    }
    return false;
}
void STDMETHODCALLTYPE Real(ID3D12CommandQueue* queue, UINT count, ID3D12CommandList* const* lists) {
    ++g_calls;
    queue->ExecuteCommandLists(count, lists);
}
}  // namespace

// What the meter asks of the rest of the mod.
namespace tsv {
void Log(const char* fmt, ...) {
    char line[2048];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(line, sizeof(line), fmt, args);
    va_end(args);
    std::lock_guard lock(g_lock);
    g_lines.emplace_back(line);
}
namespace probe {
ID3D12CommandQueue* PresentQueue() { return g_queue; }
}  // namespace probe
}  // namespace tsv

int main() {
    ComPtr<IDXGIFactory4> factory;
    ComPtr<IDXGIAdapter> warp;
    ComPtr<ID3D12Device> device;
    ComPtr<ID3D12CommandQueue> queue;
    D3D12_COMMAND_QUEUE_DESC queueDesc{};
    ComPtr<ID3D12Fence> fence;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))) || FAILED(factory->EnumWarpAdapter(IID_PPV_ARGS(&warp))) ||
        FAILED(D3D12CreateDevice(warp.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device))) ||
        FAILED(device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&queue))) ||
        FAILED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)))) {
        std::printf("FAIL no software device\n");
        return 1;
    }
    g_queue = queue.Get();
    // The work: a buffer's counter copied on by each list, in order; the last value says all ran.
    constexpr int kLists = 6;
    const auto buffer = [&](D3D12_HEAP_TYPE type, UINT64 size, D3D12_RESOURCE_STATES state) {
        D3D12_HEAP_PROPERTIES heap{};
        heap.Type = type;
        D3D12_RESOURCE_DESC desc{};
        desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        desc.Width = size;
        desc.Height = desc.DepthOrArraySize = desc.MipLevels = 1;
        desc.SampleDesc.Count = 1;
        desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        ComPtr<ID3D12Resource> r;
        device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, state, nullptr, IID_PPV_ARGS(&r));
        return r;
    };
    constexpr UINT64 kBytes = 4u << 20;
    ComPtr<ID3D12Resource> from = buffer(D3D12_HEAP_TYPE_UPLOAD, kBytes, D3D12_RESOURCE_STATE_GENERIC_READ);
    ComPtr<ID3D12Resource> to = buffer(D3D12_HEAP_TYPE_READBACK, kBytes * kLists, D3D12_RESOURCE_STATE_COPY_DEST);
    uint32_t* source = nullptr;
    const uint32_t* read = nullptr;
    if (!from || !to || FAILED(from->Map(0, nullptr, reinterpret_cast<void**>(&source))) ||
        FAILED(to->Map(0, nullptr, reinterpret_cast<void**>(const_cast<uint32_t**>(&read))))) {
        std::printf("FAIL no buffers\n");
        return 1;
    }
    struct List {
        ComPtr<ID3D12CommandAllocator> allocator;
        ComPtr<ID3D12GraphicsCommandList> list;
    };
    List lists[kLists];
    for (List& l : lists) {
        device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&l.allocator));
        device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, l.allocator.Get(), nullptr, IID_PPV_ARGS(&l.list));
        l.list->Close();
    }
    UINT64 value = 0;
    const auto idle = [&] {
        queue->Signal(fence.Get(), ++value);
        while (fence->GetCompletedValue() < value) Sleep(0);
    };

    frametime::detail::g_windowMs.store(400);
    frametime::Start();
    frametime::SetOn(true, true);
    Check("the stamps' lists are made on the meter's thread", WaitLogged("frame time: lists: ON"));

    // Images as the game makes them: two submissions of three lists, the last list the mod's own
    // capture, then the present; every second one is a pair's right image.
    int taken = 0;
    bool allRan = true;
    for (int image = 0; image < 60 && !Logged("frame time: lists: the longest"); ++image) {
        const bool right = image % 2 == 1;
        source[0] = static_cast<uint32_t>(1000 + image);
        for (int i = 0; i < kLists; ++i) {
            lists[i].allocator->Reset();
            lists[i].list->Reset(lists[i].allocator.Get(), nullptr);
            const void* key = lists[i].list.Get();
            if (frametime::Noting()) {
                frametime::NoteReset(key);
                if (i < 2) {
                    frametime::Target shadow;
                    shadow.width = shadow.height = 3072;
                    shadow.depth = DXGI_FORMAT_D32_FLOAT;
                    frametime::Target world;
                    world.width = 1792;
                    world.height = 1920;
                    world.colour = DXGI_FORMAT_R16G16B16A16_FLOAT;
                    world.depth = DXGI_FORMAT_D32_FLOAT_S8X24_UINT;
                    frametime::NoteTarget(key, i ? world : shadow);
                    for (int d = 0; d < 10; ++d) frametime::NoteDraw(key);
                }
            }
            const bool ours = i == kLists - 1;
            const int ticket = ours ? frametime::Begin(frametime::Work::Capture, queue.Get(), lists[i].list.Get()) : -1;
            lists[i].list->CopyBufferRegion(to.Get(), kBytes * static_cast<UINT64>(i), from.Get(), 0, kBytes);
            if (ours) frametime::End(frametime::Work::Capture, ticket, lists[i].list.Get());
            lists[i].list->Close();
        }
        for (int half = 0; half < 2; ++half) {
            ID3D12CommandList* three[3];
            for (int i = 0; i < 3; ++i) three[i] = lists[half * 3 + i].list.Get();
            if (frametime::Taking() && frametime::Execute(queue.Get(), 3, three, &Real)) {
                ++taken;
            } else {
                Real(queue.Get(), 3, three);
            }
        }
        idle();
        for (int i = 0; i < kLists; ++i) allRan = allRan && read[kBytes / 4 * static_cast<UINT64>(i)] == source[0];
        frametime::OnPresent(right);
        if (frametime::detail::g_phase.load() == static_cast<int>(frametime::Phase::Reading)) {
            WaitLogged("frame time: lists: the longest");
        }
    }
    Check("every list ran, the taken ones too, in order", allRan);
    Check("one pair was taken: four submissions", taken == 4);
    std::string pair, longest, ours, threads;
    Check("the pair's line", WaitLogged("frame time: lists: a pair:", &pair));
    Check("both images, six lists each", pair.find("the left image") != std::string::npos &&
                                             pair.find("the right image") != std::string::npos &&
                                             pair.find("in 6 lists (") != pair.rfind("in 6 lists ("));
    Check("the world's size from the notes", pair.find("the world at 1792x1920") != std::string::npos);
    Check("the kinds of work", pair.find("shadow maps ") != std::string::npos &&
                                   pair.find("no draws (compute, copies) ") != std::string::npos &&
                                   pair.find("the mod's capture ") != std::string::npos);
    Check("the longest lists", WaitLogged("frame time: lists: the longest:", &longest) &&
                                   longest.find("10 of 10 draws into 1792x1920") != std::string::npos);
    Check("the mod's own lists by the GPU's clock", [&] {
        // A slot is read when the ring comes round to it: more captures than it has slots.
        for (int i = 0; i < 80; ++i) {
            lists[0].allocator->Reset();
            lists[0].list->Reset(lists[0].allocator.Get(), nullptr);
            const int ticket = frametime::Begin(frametime::Work::Capture, queue.Get(), lists[0].list.Get());
            lists[0].list->CopyBufferRegion(to.Get(), 0, from.Get(), 0, kBytes);
            frametime::End(frametime::Work::Capture, ticket, lists[0].list.Get());
            lists[0].list->Close();
            ID3D12CommandList* one[] = {lists[0].list.Get()};
            queue->ExecuteCommandLists(1, one);
            idle();
        }
        return WaitLogged("frame time: 10 s: the GPU on the mod's own lists", &ours);
    }());
    // A thread that never waits, by its name: a good part of a core (this test may run at idle
    // priority beside a game, so not all of one).
    std::atomic<bool> spin{true};
    std::thread spinner([&spin] {
        frametime::NameThread(L"spinner");
        while (spin.load(std::memory_order_relaxed)) {
        }
    });
    double busiest = 0.0;
    for (int i = 0; i < 100 && busiest <= 10.0; ++i) {
        Sleep(50);
        std::lock_guard lock(g_lock);
        for (const std::string& l : g_lines) {
            const size_t at = l.find("spinner#");
            if (l.find("frame time: 10 s: threads:") == std::string::npos || at == std::string::npos) continue;
            const double share = std::atof(l.c_str() + l.find(' ', at));
            if (share > busiest) {
                busiest = share;
                threads = l;
            }
        }
    }
    spin = false;
    spinner.join();
    Check("the threads' line: a thread that spins is busy", busiest > 10.0 && busiest <= 110.0);
    Check("not switched off by itself", !Logged("could not be read"));
    Check("the device is well", device->GetDeviceRemovedReason() == S_OK);
    std::printf("  %s\n  %s\n  %s\n  %s\n", pair.c_str(), longest.c_str(), ours.c_str(), threads.c_str());
    std::printf("frame_time_gpu_selftest: %d checks, %d failures\n", g_checks, g_failures);
    std::fflush(stdout);
    TerminateProcess(GetCurrentProcess(), g_failures ? 1 : 0);  // the meter's thread runs on
    return 0;
}
