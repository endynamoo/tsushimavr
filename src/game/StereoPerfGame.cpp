// Native stereo's frame rate in the game (StereoPerf.h, docs/NATIVE-STEREO.md B13-perf): where a
// pair's time goes, every 10 s, and shadow_all=.

#include "game/StereoPerfGame.h"

#include <windows.h>
#include <d3d12.h>

#include <intrin.h>

#include <atomic>
#include <cstdio>
#include <mutex>

#include "common/Log.h"
#include "game/SyncStereo.h"
#include "game/SyncStereoGame.h"
#include "platform/ExitGuard.h"
#include "platform/FrameTimeMeter.h"
#include "platform/Probe.h"

namespace tsv::stereoperf {
namespace {

uintptr_t g_base = 0;
std::atomic<bool> g_installed{false};
std::atomic<bool> g_shadowAll{false};
std::atomic<bool> g_perfLog{true};
bool g_wordsSeen = false;
Words g_words;  // the last logged (game thread, Poll)
double g_ticksPerMs = 0.0;

// --- The game's thread ---
StepClock g_steps;
TickWindow g_ticks;
int64_t g_lastEntry = 0;      // the frame end's hook began, this tick
int64_t g_prevEntry = 0;      // and the tick before
int64_t g_lastSecondEnd = 0;  // the last second render ended
uint64_t g_entryCycles = 0;      // this thread's CPU cycles at g_lastEntry
uint64_t g_secondEndCycles = 0;  // and at g_lastSecondEnd
uint32_t g_renders = 0;          // second renders so far, for kBusyEvery
int64_t g_rateQpc = 0;           // the time stamp counter against the clock, since the last line
uint64_t g_rateTsc = 0;

uint64_t ThreadCycles() {
    ULONG64 cycles = 0;
    return QueryThreadCycleTime(GetCurrentThread(), &cycles) ? cycles : 0;
}
uint64_t g_lastLog = 0;
std::atomic<DWORD> g_gameThread{0};

// --- The presents (the presenting thread) and the GPU (the waiter's thread) ---
constexpr uint32_t kRing = 512;
PresentMark g_ring[kRing];
std::atomic<uint64_t> g_published{0};  // the last value signalled and written to the ring
uint64_t g_signalled = 0;              // presenting thread
ID3D12Fence* g_fence = nullptr;        // deliberately kept to the end of the process
ID3D12CommandQueue* g_queue = nullptr;
HANDLE g_fenceEvent = nullptr;
HANDLE g_wake = nullptr;
std::atomic<bool> g_fenceBroken{false};
std::mutex g_presentMutex;  // the signal and the ring's slot (a second presenting thread)
std::mutex g_gpuMutex;  // g_gpu and the counts below (the waiter and the 10 s line)
GpuWindow g_gpu;
uint64_t g_onGameThread = 0, g_skippedMarks = 0;

DWORD WINAPI Waiter(void*) {
    frametime::NameThread(L"TsushimaVR present fence");
    uint64_t seen = 0;
    while (!exitguard::Exiting()) {
        const uint64_t published = g_published.load(std::memory_order_acquire);
        if (published <= seen || !g_fence) {
            WaitForSingleObject(g_wake, 100);
            continue;
        }
        if (published - seen > kRing / 2) {  // fell behind: the oldest are dropped
            std::lock_guard lock(g_gpuMutex);
            g_skippedMarks += published - kRing / 2 - seen;
            seen = published - kRing / 2;
        }
        const uint64_t v = seen + 1;
        if (g_fence->GetCompletedValue() < v) {
            if (FAILED(g_fence->SetEventOnCompletion(v, g_fenceEvent))) {
                g_fenceBroken.store(true, std::memory_order_relaxed);
                return 0;
            }
            if (g_fence->GetCompletedValue() < v) WaitForSingleObject(g_fenceEvent, 100);
            if (g_fence->GetCompletedValue() < v) continue;  // a device lost or a long frame
        }
        LARGE_INTEGER now{};
        QueryPerformanceCounter(&now);
        const uint64_t done = g_fence->GetCompletedValue();
        std::lock_guard lock(g_gpuMutex);
        for (uint64_t k = v; k <= done && k <= published; ++k) {
            PresentMark m = g_ring[k % kRing];
            m.done = now.QuadPart;
            g_gpu.Add(m, g_ticksPerMs);
            seen = k;
        }
    }
    return 0;
}

// The fence on the present queue, at the first present (the presenting thread).
bool MakeFence(ID3D12CommandQueue* queue) {
    ID3D12Device* device = nullptr;
    HRESULT hr = queue->GetDevice(IID_PPV_ARGS(&device));
    if (SUCCEEDED(hr) && device) {
        hr = device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&g_fence));
        device->Release();
    }
    g_fenceEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    g_wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    HANDLE thread = (SUCCEEDED(hr) && g_fence && g_fenceEvent && g_wake)
                        ? CreateThread(nullptr, 0, Waiter, nullptr, 0, nullptr)
                        : nullptr;
    if (!thread) {
        g_fenceBroken.store(true, std::memory_order_relaxed);
        Log("sync stereo: B13: the GPU's fence could NOT be made (0x%08lX): no GPU times this run",
            static_cast<unsigned long>(hr));
        return false;
    }
    CloseHandle(thread);
    g_queue = queue;
    Log("sync stereo: B13: a fence on the game's present queue times the GPU (each present)");
    return true;
}

void OnPresentTimed(int64_t ours, int64_t present) {
    if (!g_installed.load(std::memory_order_relaxed)) return;
    frametime::OnPresent(syncstereo::InSecondRender());  // perf_meter.txt `lists`
    if (g_fenceBroken.load(std::memory_order_relaxed) || exitguard::Exiting()) return;
    ID3D12CommandQueue* queue = probe::PresentQueue();
    if (!queue) return;
    std::lock_guard presentLock(g_presentMutex);
    if (!g_fence && !MakeFence(queue)) return;
    if (queue != g_queue) return;  // another queue's values are not ordered with ours
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    const uint64_t v = g_signalled + 1;
    PresentMark& m = g_ring[v % kRing];
    m.signal = now.QuadPart;
    m.done = 0;
    m.right = syncstereo::InSecondRender();
    m.ours = ours;
    m.present = present;
    if (FAILED(queue->Signal(g_fence, v))) return;
    g_signalled = v;
    if (GetCurrentThreadId() == g_gameThread.load(std::memory_order_relaxed)) {
        std::lock_guard lock(g_gpuMutex);
        ++g_onGameThread;
    }
    g_published.store(v, std::memory_order_release);
    SetEvent(g_wake);
}

double Ms(int64_t ticks) { return g_ticksPerMs > 0.0 ? static_cast<double>(ticks) / g_ticksPerMs : 0.0; }

}  // namespace

void Install(uintptr_t base) {
    g_base = base;
    LARGE_INTEGER f{};
    QueryPerformanceFrequency(&f);
    g_ticksPerMs = static_cast<double>(f.QuadPart) / 1000.0;
    g_installed.store(true, std::memory_order_relaxed);
    probe::SetPresentTimer(&OnPresentTimed);
    Log("sync stereo: B13 (frame rate): the second render's calls, the tick, the presents and the "
        "GPU timed; every 10 s `sync stereo: B13 10 s:` (perf_log=0 leaves it out)");
}

void OnWords(bool there, const std::string& text) {
    const Words w = ParseWords(there, text);
    // fix/ns-shadowmaps-2: shadow_all=1 leaves cascades out of the second render, which is
    // refused (SyncStereo.h kLeaveCascadesOutSafe): the views are drawn again.
    g_shadowAll.store(syncstereo::LeavesCascadesOut(w.shadowAll), std::memory_order_relaxed);
    g_perfLog.store(w.perfLog, std::memory_order_relaxed);
    if (g_wordsSeen && w.shadowAll == g_words.shadowAll && w.perfLog == g_words.perfLog) return;
    Log("sync stereo: B13 words%s: shadow_all=%d (%s), perf_log=%d",
        g_wordsSeen ? " (changed)" : "", w.shadowAll ? 1 : 0,
        syncstereo::LeavesCascadesOut(w.shadowAll)
            ? "the right eye draws none of the four shadow views again: it samples the left "
              "eye's maps, while cascades=left gives both eyes one fit"
        : w.shadowAll
            ? "REFUSED: leaving shadow cascades out of the second render crashed its frame end "
              "(2026-12-14); the right eye draws the shadow views again, from the left eye's fit"
            : "the right eye draws the shadow views as shadow_maps= says",
        w.perfLog ? 1 : 0);
    g_words = w;
    g_wordsSeen = true;
}

bool ShadowAll() { return g_shadowAll.load(std::memory_order_relaxed); }

bool IsShadowView(uintptr_t view) {
    if (!view || !g_base) return false;
    uintptr_t views[syncstereo::kShadowViewCount];
    for (int i = 0; i < syncstereo::kShadowViewCount; ++i) {
        views[i] = g_base + syncstereo::kShadowViews[i];
    }
    return KeepsLeftView(view, views, syncstereo::kShadowViewCount, true, true);
}

int64_t Now() {
    LARGE_INTEGER t{};
    QueryPerformanceCounter(&t);
    return t.QuadPart;
}

void FrameEndEntry(int64_t now) {
    g_gameThread.store(GetCurrentThreadId(), std::memory_order_relaxed);
    g_prevEntry = g_lastEntry;
    g_lastEntry = now;
    g_entryCycles = ThreadCycles();
}

uint64_t StepCycles() { return g_renders % kBusyEvery == 0 ? ThreadCycles() : 0; }

StepClock* Steps() { return &g_steps; }

void SecondRan(int64_t entry, int64_t ours0, int64_t calls0, int64_t calls1, int64_t end) {
    TickParts p;
    p.period = g_prevEntry ? g_lastEntry - g_prevEntry : 0;
    p.firstHalf = g_lastSecondEnd && g_lastSecondEnd < g_lastEntry ? g_lastEntry - g_lastSecondEnd : 0;
    p.hook = entry - g_lastEntry;
    p.pre = ours0 - entry;
    p.ours = (calls0 - ours0) + (end - calls1);
    p.calls = calls1 - calls0;
    const uint64_t cycles = ThreadCycles();
    if (g_secondEndCycles && g_entryCycles > g_secondEndCycles) p.firstCycles = g_entryCycles - g_secondEndCycles;
    if (g_entryCycles && cycles > g_entryCycles) p.secondCycles = cycles - g_entryCycles;
    g_secondEndCycles = cycles;
    ++g_renders;
    // A tick that had no second render before it (a menu, a skip) has no first half to measure.
    if (p.firstHalf == 0 || p.period > static_cast<int64_t>(g_ticksPerMs * 1000.0)) p.period = 0;
    g_ticks.Add(p);
    g_lastSecondEnd = end;
}

void Log10s(const char* const* callNames, int callCount, const char* const* tailNames,
            int tailCount) {
    const uint64_t now = GetTickCount64();
    if (g_lastLog == 0) {
        g_lastLog = now;
        return;
    }
    if (now - g_lastLog < 10000) return;
    g_lastLog = now;
    GpuWindow gpu;
    uint64_t onGame = 0, skipped = 0;
    {
        std::lock_guard lock(g_gpuMutex);
        gpu = g_gpu;
        onGame = g_onGameThread;
        skipped = g_skippedMarks;
        g_gpu.Clear();
        g_onGameThread = g_skippedMarks = 0;
    }
    const TickWindow t = g_ticks;
    const StepClock steps = g_steps;
    g_ticks.Clear();
    g_steps.Clear();
    // Windows counts a thread's cycles with the time stamp counter: its rate against our clock.
    const int64_t rateQpc = Now();
    const uint64_t rateTsc = __rdtsc();
    const double cyclesPerTick = g_rateQpc && rateQpc > g_rateQpc
                                     ? static_cast<double>(rateTsc - g_rateTsc) / static_cast<double>(rateQpc - g_rateQpc)
                                     : 0.0;
    g_rateQpc = rateQpc;
    g_rateTsc = rateTsc;
    if (!g_perfLog.load(std::memory_order_relaxed)) return;
    const double n = t.ticks ? static_cast<double>(t.ticks) : 1.0;
    const double period = Ms(t.period) / n, first = Ms(t.firstHalf) / n;
    const double calls = Ms(t.calls) / n, ours = Ms(t.ours) / n, pre = Ms(t.pre) / n;
    const double hook = Ms(t.hook) / n;
    // The steps that took the most, each its average a second render.
    char top[512] = "";
    int idx[6];
    const int count = TopSteps(steps, 6, idx);
    size_t at = 0;
    for (int k = 0; k < count && at < sizeof(top); ++k) {
        const int i = idx[k];
        const char* name = i >= kTailFirst ? (i - kTailFirst < tailCount ? tailNames[i - kTailFirst] : "?")
                                           : (i < callCount ? callNames[i] : "?");
        char busy[24] = "";
        const double share = steps.Busy(i, cyclesPerTick);
        if (share >= 0.0) snprintf(busy, sizeof(busy), " (%.0f%% busy)", 100.0 * share);
        const int w = snprintf(top + at, sizeof(top) - at, "%s%s %.2f%s", k ? ", " : "",
                               name ? name : "?", Ms(steps.ticks[i]) / n, busy);
        if (w > 0) at += static_cast<size_t>(w);
    }
    const Bound bound = Judge(gpu);
    const double pres = gpu.presents ? static_cast<double>(gpu.presents) : 1.0;
    Log("sync stereo: B13 10 s: %llu ticks with a second render: a pair every %.2f ms (worst "
        "%.2f) = %.1f pairs/s; the game's thread: first half (simulation + left eye) %.2f ms, "
        "second render %.2f ms (its calls %.2f, our own work around them %.2f, the checks before "
        "%.2f, the hook before %.2f); its steps (ms a render): %s; the game's thread itself ran for %.0f%% of the "
        "first half and %.0f%% of the second render (the rest it waited)",
        static_cast<unsigned long long>(t.ticks), period, Ms(t.worstPeriod),
        period > 0.0 ? 1000.0 / period : 0.0, first, pre + ours + calls, calls, ours, pre, hook,
        count ? top : "none", 100.0 * TickWindow::Share(t.firstCycles, t.firstHalf, cyclesPerTick),
        100.0 * TickWindow::Share(t.secondCycles, t.hook + t.pre + t.ours + t.calls, cyclesPerTick));
    if (g_fenceBroken.load(std::memory_order_relaxed) || gpu.presents == 0) {
        Log("sync stereo: B13 10 s: presents and GPU: %s",
            g_fenceBroken.load() ? "NOT timed (no fence)" : "no presents timed");
        return;
    }
    Log("sync stereo: B13 10 s: %llu presents (%llu in the second render, %llu on the game's "
        "thread%s): the mod's present work %.2f ms, Present itself %.2f ms (worst %.2f); the GPU "
        "behind at %.0f%% of them (done %.2f ms after the present on average, worst %.2f): "
        "while behind, the GPU took %.2f ms a left image (%llu) and %.2f ms a right image "
        "(%llu), so the GPU alone allows %.1f pairs/s; it was out of work for at most %.2f ms an image (%.0f%%); "
        "held back by %s",
        static_cast<unsigned long long>(gpu.presents), static_cast<unsigned long long>(gpu.right),
        static_cast<unsigned long long>(onGame), skipped ? ", some dropped" : "",
        gpu.oursMs / pres, gpu.presentMs / pres, gpu.worstPresentMs, 100.0 * gpu.BehindShare(),
        gpu.latencyMs / pres, gpu.worstLatencyMs, gpu.EyeMs(0),
        static_cast<unsigned long long>(gpu.intervals[0]), gpu.EyeMs(1),
        static_cast<unsigned long long>(gpu.intervals[1]),
        PairsPerSecond(gpu.EyeMs(0), gpu.EyeMs(1), 0.0), gpu.dryMs / pres, 100.0 * gpu.DryShare(),
        BoundName(bound));
}

}  // namespace tsv::stereoperf
