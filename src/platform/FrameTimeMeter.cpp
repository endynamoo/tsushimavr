// Where a frame's time goes, in the game (FrameTimeMeter.h, core/FrameTime.h, docs/FRAME-TIME.md).

#include "platform/FrameTimeMeter.h"

#include <windows.h>
#include <d3d12.h>
#include <tlhelp32.h>
#include <wrl/client.h>

#include <intrin.h>

#include <algorithm>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include "common/Log.h"
#include "platform/ExitGuard.h"
#include "platform/Probe.h"

namespace tsv::frametime {

namespace detail {
std::atomic<int> g_phase{static_cast<int>(Phase::Idle)};
std::atomic<uint32_t> g_windowMs{10000};
}

namespace {

using Microsoft::WRL::ComPtr;

std::atomic<bool> g_on{true};
std::atomic<bool> g_lists{false};
HANDLE g_wake = nullptr;

double QpcPerMs() {
    static const double v = [] {
        LARGE_INTEGER f{};
        QueryPerformanceFrequency(&f);
        return static_cast<double>(f.QuadPart) / 1000.0;
    }();
    return v;
}
int64_t Qpc() {
    LARGE_INTEGER t{};
    QueryPerformanceCounter(&t);
    return t.QuadPart;
}

// A readback buffer of `count` stamps, mapped for good (the CPU only reads it).
bool MakeReadback(ID3D12Device* device, UINT count, ComPtr<ID3D12Resource>* buffer, const volatile uint64_t** mapped) {
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_READBACK;
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    desc.Width = static_cast<UINT64>(count) * sizeof(uint64_t);
    desc.Height = 1;
    desc.DepthOrArraySize = 1;
    desc.MipLevels = 1;
    desc.SampleDesc = {1, 0};
    desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    if (FAILED(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_COPY_DEST,
                                               nullptr, IID_PPV_ARGS(buffer->ReleaseAndGetAddressOf())))) {
        return false;
    }
    void* at = nullptr;
    if (FAILED((*buffer)->Map(0, nullptr, &at)) || !at) return false;
    *mapped = static_cast<const volatile uint64_t*>(at);
    return true;
}

bool MakeQueries(ID3D12Device* device, UINT count, ComPtr<ID3D12QueryHeap>* heap) {
    D3D12_QUERY_HEAP_DESC desc{};
    desc.Type = D3D12_QUERY_HEAP_TYPE_TIMESTAMP;
    desc.Count = count;
    return SUCCEEDED(device->CreateQueryHeap(&desc, IID_PPV_ARGS(heap->ReleaseAndGetAddressOf())));
}

// --- The mod's own lists -------------------------------------------------------------------------

constexpr UINT kRing = 32;  // lists of one kind in flight at most: the capture has 8 slots, the eyes 1

struct Ring {
    bool tried = false, ready = false;
    ComPtr<ID3D12QueryHeap> heap;
    ComPtr<ID3D12Resource> back;
    const volatile uint64_t* mapped = nullptr;
    uint64_t frequency = 0;
    ID3D12CommandQueue* queue = nullptr;  // only to compare
    uint32_t next = 0;
    bool open[kRing] = {};          // recorded and not read yet
    uint64_t last[kRing] = {};      // the end stamp read there before: the GPU's clock only grows
    uint32_t waited[kRing] = {};
    std::mutex sumLock;
    GpuSum sum;
};
// Kept to the end of the process: D3D objects must not be let go of from DllMain.
Ring& RingOf(Work what) {
    static Ring* rings = new Ring[2];
    return rings[what == Work::Eyes ? 0 : 1];
}

void Prepare(Ring& r, ID3D12CommandQueue* queue, const char* name) {
    r.tried = true;
    ComPtr<ID3D12Device> device;
    r.ready = SUCCEEDED(queue->GetDevice(IID_PPV_ARGS(&device))) && MakeQueries(device.Get(), 2 * kRing, &r.heap) &&
              MakeReadback(device.Get(), 2 * kRing, &r.back, &r.mapped) &&
              SUCCEEDED(queue->GetTimestampFrequency(&r.frequency)) && r.frequency;
    r.queue = queue;
    Log("frame time: the GPU's clock round %s: %s", name, r.ready ? "on (two stamps a list)" : "NOT made: not timed");
}

// --- The game's lists ----------------------------------------------------------------------------

constexpr UINT kStamps = 512;
constexpr int kRuns = kStamps;  // a call takes a stamp more than its lists: the stamps run out first
constexpr int kQueues = 8;
constexpr UINT kMostInCall = 64;
constexpr uint32_t kNotes = 1024;  // a power of two

struct Note {
    std::atomic<const void*> list{nullptr};
    std::atomic<uint32_t> generation{0};
    ListNote note;  // one thread records a list; the submission after its Close reads it
};
struct Run {
    std::atomic<bool> filled{false};
    int queue = 0;
    UINT begin = 0, end = 0;
    bool right = false, noted = false;
    ListNote note;
    Work ours = Work::Count;
};
struct QueueSeen {
    ID3D12CommandQueue* queue = nullptr;  // referenced
    uint64_t frequency = 0, gpu = 0, cpu = 0;
    bool usable = false;
    ComPtr<ID3D12Fence> fence;
    uint64_t value = 0;
    std::atomic<bool> used{false};  // in this sample
};
struct Lists {
    bool tried = false, ready = false, broken = false;
    ComPtr<ID3D12Device> device;
    ComPtr<ID3D12QueryHeap> heap;
    ComPtr<ID3D12Resource> back;
    const volatile uint64_t* mapped = nullptr;
    ComPtr<ID3D12CommandAllocator> stampAllocator, resolveAllocator;
    ComPtr<ID3D12GraphicsCommandList> resolve;
    ID3D12CommandList* stamps[kStamps] = {};
    Note notes[kNotes];
    Run runs[kRuns];
    std::mutex queueLock;
    QueueSeen queues[kQueues];
    int queueCount = 0;
    HANDLE event = nullptr;
};
Lists& L() {
    static Lists* lists = new Lists;
    return *lists;
}
std::atomic<Lists*> g_ready{nullptr};  // set once by the meter's thread: the stamps' lists are made
std::atomic<uint32_t> g_generation{0};
std::atomic<uint32_t> g_stampNext{0}, g_runNext{0};
std::atomic<int> g_inflight{0};
std::atomic<bool> g_right{false};
std::atomic<uint32_t> g_overflow{0};
std::atomic<ExecuteFn> g_real{nullptr};
std::mutex g_samplerLock;
Sampler g_sampler;

void Publish() {
    detail::g_phase.store(static_cast<int>(g_sampler.Now()), std::memory_order_release);
}

uint32_t NoteHash(const void* list) {
    return static_cast<uint32_t>((reinterpret_cast<uintptr_t>(list) * 0x9E3779B97F4A7C15ull) >> 48) & (kNotes - 1);
}

// The note of `list`: found, or (with `make`) taken. Null when the table is crowded there.
Note* NoteOf(const void* list, bool make) {
    Lists* l = g_ready.load(std::memory_order_acquire);
    if (!l || !list) return nullptr;
    uint32_t at = NoteHash(list);
    for (int i = 0; i < 16; ++i, at = (at + 1) & (kNotes - 1)) {
        const void* key = l->notes[at].list.load(std::memory_order_acquire);
        if (key == list) return &l->notes[at];
        if (key) continue;
        if (!make) return nullptr;
        const void* none = nullptr;
        if (l->notes[at].list.compare_exchange_strong(none, list, std::memory_order_acq_rel) || none == list) {
            return &l->notes[at];
        }
    }
    return nullptr;
}

// Whether `queue`'s methods are D3D12's own: a proxy (NVIDIA Streamline) must not be given lists that
// are not its own.
bool NativeQueue(ID3D12CommandQueue* queue) {
    HMODULE module = nullptr;
    void* vtable = *reinterpret_cast<void**>(queue);
    wchar_t path[MAX_PATH] = {};
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            static_cast<LPCWSTR>(vtable), &module) ||
        !GetModuleFileNameW(module, path, MAX_PATH)) {
        return false;
    }
    const wchar_t* name = wcsrchr(path, L'\\');
    name = name ? name + 1 : path;
    return _wcsnicmp(name, L"d3d12", 5) == 0;
}

// The queue's place in the list, or -1 (not a DIRECT queue of D3D12's own, or no room).
int QueueOf(Lists& l, ID3D12CommandQueue* queue) {
    std::lock_guard lock(l.queueLock);
    for (int i = 0; i < l.queueCount; ++i) {
        if (l.queues[i].queue == queue) return l.queues[i].usable ? i : -1;
    }
    if (l.queueCount >= kQueues) return -1;
    const int at = l.queueCount++;
    QueueSeen& q = l.queues[at];
    q.queue = queue;
    queue->AddRef();
    const D3D12_COMMAND_LIST_TYPE type = queue->GetDesc().Type;
    const bool native = NativeQueue(queue);
    q.usable = type == D3D12_COMMAND_LIST_TYPE_DIRECT && native &&
               SUCCEEDED(l.device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&q.fence))) &&
               SUCCEEDED(queue->GetTimestampFrequency(&q.frequency)) && q.frequency;
    Log("frame time: lists: q%d is the queue %p (type %d%s): %s", at, static_cast<void*>(queue), static_cast<int>(type),
        native ? "" : ", a proxy", q.usable ? "its lists are timed" : "its lists are NOT timed");
    return q.usable ? at : -1;
}

// The meter's thread: the queries, and a tiny list of its own for each stamp.
void PrepareLists() {
    Lists& l = L();
    if (l.tried) return;
    ID3D12CommandQueue* queue = probe::PresentQueue();
    if (!queue) return;
    l.tried = true;
    l.event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    bool ok = l.event && SUCCEEDED(queue->GetDevice(IID_PPV_ARGS(&l.device))) &&
              MakeQueries(l.device.Get(), kStamps, &l.heap) &&
              MakeReadback(l.device.Get(), kStamps, &l.back, &l.mapped) &&
              SUCCEEDED(l.device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&l.stampAllocator))) &&
              SUCCEEDED(l.device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&l.resolveAllocator))) &&
              SUCCEEDED(l.device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, l.resolveAllocator.Get(), nullptr,
                                                    IID_PPV_ARGS(&l.resolve))) &&
              SUCCEEDED(l.resolve->Close());
    for (UINT i = 0; ok && i < kStamps; ++i) {
        ID3D12GraphicsCommandList* list = nullptr;
        ok = SUCCEEDED(l.device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, l.stampAllocator.Get(), nullptr,
                                                   IID_PPV_ARGS(&list)));
        if (!ok) break;
        list->EndQuery(l.heap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, i);
        ok = SUCCEEDED(list->Close());
        l.stamps[i] = list;  // kept for good
    }
    l.ready = ok;
    if (ok) g_ready.store(&l, std::memory_order_release);
    Log("frame time: lists: %s", ok ? "ON (perf_meter.txt `lists`): one pair every 10 s with the GPU's clock between its "
                                      "command lists (native stereo only)"
                                    : "NOT possible: the stamps could not be made");
}

// Waits until `queue` has passed everything given to it so far. False after a second.
bool WaitQueue(Lists& l, QueueSeen& q) {
    if (FAILED(q.queue->Signal(q.fence.Get(), ++q.value))) return false;
    if (q.fence->GetCompletedValue() >= q.value) return true;
    if (FAILED(q.fence->SetEventOnCompletion(q.value, l.event))) return false;
    WaitForSingleObject(l.event, 1000);
    return q.fence->GetCompletedValue() >= q.value;
}

// The meter's thread, once a pair was taken: its stamps, and the lines.
void ReadPair() {
    Lists& l = L();
    // The submissions that began before the phase changed.
    for (int i = 0; i < 1000 && g_inflight.load(std::memory_order_acquire) != 0; ++i) Sleep(1);
    const int count = static_cast<int>(std::min<uint32_t>(g_runNext.load(std::memory_order_acquire), kRuns));
    UINT stamps = 0;  // only those that ran are resolved
    for (int i = 0; i < count; ++i) {
        if (l.runs[i].filled.load(std::memory_order_acquire)) stamps = std::max(stamps, l.runs[i].end + 1);
    }
    int queues = 0, first = -1;
    {
        std::lock_guard lock(l.queueLock);
        queues = l.queueCount;
    }
    bool ok = g_inflight.load(std::memory_order_acquire) == 0;
    for (int i = 0; ok && i < queues; ++i) {
        QueueSeen& q = l.queues[i];
        if (!q.usable || !q.used.exchange(false)) continue;
        ok = WaitQueue(l, q) && SUCCEEDED(q.queue->GetClockCalibration(&q.gpu, &q.cpu));
        if (first < 0) first = i;
    }
    const ExecuteFn real = g_real.load(std::memory_order_acquire);
    if (ok && first >= 0 && stamps && real) {
        ok = SUCCEEDED(l.resolveAllocator->Reset()) && SUCCEEDED(l.resolve->Reset(l.resolveAllocator.Get(), nullptr));
        if (ok) {
            l.resolve->ResolveQueryData(l.heap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, 0, stamps, l.back.Get(), 0);
            ok = SUCCEEDED(l.resolve->Close());
        }
        if (ok) {
            ID3D12CommandList* lists[] = {l.resolve.Get()};
            real(l.queues[first].queue, 1, lists);
            ok = WaitQueue(l, l.queues[first]);
        }
    }
    if (!ok) {
        // Something still runs, or the device is going: the stamps' lists must not be used again.
        l.broken = true;
        Log("frame time: lists: the sampled pair could not be read: off for the rest of this run");
        return;
    }
    std::vector<ListRun> runs;
    double t0 = 1e300;
    for (int i = 0; i < count; ++i) {
        const Run& r = l.runs[i];
        if (!r.filled.load(std::memory_order_acquire)) continue;
        const QueueSeen& q = l.queues[r.queue];
        // On one clock for all queues: each queue's own calibration against the CPU's.
        const auto at = [&](UINT stamp) {
            const double ticks = static_cast<double>(static_cast<int64_t>(l.mapped[stamp] - q.gpu));
            return ticks * 1000.0 / static_cast<double>(q.frequency) + static_cast<double>(q.cpu) / QpcPerMs();
        };
        ListRun out;
        out.queue = r.queue;
        out.right = r.right;
        out.begin = at(r.begin);
        out.end = at(r.end);
        out.noted = r.noted;
        out.note = r.note;
        out.ours = r.ours;
        t0 = std::min(t0, out.begin);
        runs.push_back(out);
    }
    for (ListRun& r : runs) {
        r.begin -= t0;
        r.end -= t0;
    }
    const uint32_t over = g_overflow.exchange(0);
    if (runs.empty()) {
        Log("frame time: lists: a pair was sampled and none of its lists were seen");
        return;
    }
    Log("frame time: lists: a pair: %s%s", DescribePair(Summarize(runs)).c_str(),
        over ? " (some submissions did not fit)" : "");
    Log("frame time: lists: the longest:%s", DescribeLongest(runs, 14).c_str());
}

// --- The threads ----------------------------------------------------------------------------------

struct Watched {
    HANDLE handle = nullptr;
    std::string name;
    bool ours = false, seen = false, fresh = true;
    uint64_t cycles = 0;
};

using GetDescriptionFn = HRESULT(WINAPI*)(HANDLE, PWSTR*);
using SetDescriptionFn = HRESULT(WINAPI*)(HANDLE, PCWSTR);
using QueryThreadFn = LONG(NTAPI*)(HANDLE, int, void*, ULONG, ULONG*);

FARPROC Kernel(const char* name) {
    HMODULE module = GetModuleHandleW(L"kernel32.dll");
    return module ? GetProcAddress(module, name) : nullptr;
}

HMODULE Self() {
    static const HMODULE self = [] {
        HMODULE module = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(&Self), &module);
        return module;
    }();
    return self;
}

// Its description when it has one, else the module and offset it starts at.
void NameOf(Watched& w, DWORD id) {
    static const auto describe = reinterpret_cast<GetDescriptionFn>(Kernel("GetThreadDescription"));
    static const auto query = reinterpret_cast<QueryThreadFn>(
        GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueryInformationThread"));
    uintptr_t start = 0;
    HMODULE module = nullptr;
    char where[64] = "";
    constexpr int kWin32StartAddress = 9;
    if (query && query(w.handle, kWin32StartAddress, &start, sizeof(start), nullptr) >= 0 && start &&
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(start), &module)) {
        char path[MAX_PATH] = "";
        GetModuleFileNameA(module, path, MAX_PATH);
        const char* name = std::strrchr(path, '\\');
        std::snprintf(where, sizeof(where), "%.32s+0x%llX", name ? name + 1 : path,
                      static_cast<unsigned long long>(start - reinterpret_cast<uintptr_t>(module)));
        w.ours = module == Self();
    }
    char text[96] = "";
    PWSTR wide = nullptr;
    if (describe && SUCCEEDED(describe(w.handle, &wide)) && wide) {
        WideCharToMultiByte(CP_UTF8, 0, wide, -1, text, sizeof(text), nullptr, nullptr);
        LocalFree(wide);
    }
    char full[160];
    std::snprintf(full, sizeof(full), "%s#%lu", text[0] ? text : where[0] ? where : "thread",
                  static_cast<unsigned long>(id));
    w.name = full;
}

class ThreadBook {
public:
    // The process's threads now: new ones opened and named, gone ones let go of.
    void Refresh() {
        const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
        if (snapshot == INVALID_HANDLE_VALUE) return;
        for (auto& t : threads_) t.second.seen = false;
        const DWORD process = GetCurrentProcessId();
        THREADENTRY32 e{};
        e.dwSize = sizeof(e);
        for (BOOL more = Thread32First(snapshot, &e); more; more = Thread32Next(snapshot, &e)) {
            if (e.th32OwnerProcessID != process) continue;
            Watched& w = threads_[e.th32ThreadID];
            w.seen = true;
            if (w.handle) continue;
            w.handle = OpenThread(THREAD_QUERY_INFORMATION, FALSE, e.th32ThreadID);
            if (w.handle) NameOf(w, e.th32ThreadID);
        }
        CloseHandle(snapshot);
        for (auto it = threads_.begin(); it != threads_.end();) {
            if (it->second.seen && it->second.handle) {
                ++it;
                continue;
            }
            if (it->second.handle) CloseHandle(it->second.handle);
            it = threads_.erase(it);
        }
    }
    std::vector<ThreadUse> Read(double cyclesPerMs) {
        std::vector<ThreadUse> out;
        for (auto& t : threads_) {
            Watched& w = t.second;
            ULONG64 cycles = 0;
            if (!QueryThreadCycleTime(w.handle, &cycles)) continue;
            if (!w.fresh) {
                ThreadUse use;
                use.id = t.first;
                use.name = w.name;
                use.ours = w.ours;
                use.priority = GetThreadPriority(w.handle);
                use.busyMs = BusyMs(w.cycles, cycles, cyclesPerMs);
                out.push_back(std::move(use));
            }
            w.fresh = false;
            w.cycles = cycles;
        }
        return out;
    }

private:
    std::map<DWORD, Watched> threads_;
};

// --- The meter's thread ---------------------------------------------------------------------------

void LogOurs(double seconds) {
    GpuSum sums[2];
    const Work kinds[2] = {Work::Eyes, Work::Capture};
    for (int i = 0; i < 2; ++i) {
        Ring& r = RingOf(kinds[i]);
        std::lock_guard lock(r.sumLock);
        sums[i] = r.sum;
        r.sum = GpuSum{};
    }
    if (!sums[0].lists && !sums[1].lists) return;
    Log("frame time: 10 s: the GPU on the mod's own lists: the headset's eyes and HUD %.1f lists/s, %.3f ms each (worst "
        "%.2f), %.1f%% of the GPU's time; the image taken at each present %.1f lists/s, %.3f ms each (worst %.2f), "
        "%.1f%%%s",
        static_cast<double>(sums[0].lists) / seconds, sums[0].Each(), sums[0].worst, 100.0 * sums[0].Share(seconds),
        static_cast<double>(sums[1].lists) / seconds, sums[1].Each(), sums[1].worst, 100.0 * sums[1].Share(seconds),
        sums[0].lost + sums[1].lost ? " (some stamps not read)" : "");
}

DWORD WINAPI MeterThread(void*) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
    NameThread(L"TsushimaVR frame time");
    ThreadBook book;
    int64_t windowQpc = Qpc();
    uint64_t windowTsc = __rdtsc();
    int windows = 0;
    while (!exitguard::Exiting()) {
        const uint32_t window = detail::g_windowMs.load(std::memory_order_relaxed);
        WaitForSingleObject(g_wake, window < 1000 ? window : 1000);
        if (exitguard::Exiting()) break;
        if (g_lists.load(std::memory_order_relaxed) && g_on.load(std::memory_order_relaxed)) PrepareLists();
        if (detail::g_phase.load(std::memory_order_acquire) == static_cast<int>(Phase::Reading)) {
            ReadPair();
            std::lock_guard lock(g_samplerLock);
            g_sampler.Read();
            Publish();
        }
        const int64_t now = Qpc();
        const double ms = static_cast<double>(now - windowQpc) / QpcPerMs();
        if (ms < static_cast<double>(window)) continue;
        const uint64_t tsc = __rdtsc();
        const double cyclesPerMs = static_cast<double>(tsc - windowTsc) / ms;
        windowQpc = now;
        windowTsc = tsc;
        if (!g_on.load(std::memory_order_relaxed)) continue;
        LogOurs(ms / 1000.0);
        const std::vector<ThreadUse> threads = book.Read(cyclesPerMs);
        if (!threads.empty()) Log("frame time: 10 s: threads: %s", DescribeThreads(threads, ms, 10).c_str());
        // The list of threads once a minute: it is the whole system's, a few ms of this thread.
        if (windows++ % 6 == 0) book.Refresh();
    }
    return 0;
}

}  // namespace

void Start() {
    static std::atomic<bool> started{false};
    if (started.exchange(true)) return;
    g_wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!g_wake) return;
    if (HANDLE thread = CreateThread(nullptr, 256 * 1024, MeterThread, nullptr, 0, nullptr)) CloseHandle(thread);
}

void SetOn(bool on, bool lists) {
    const bool was = g_on.exchange(on, std::memory_order_relaxed);
    const bool wasLists = g_lists.exchange(lists, std::memory_order_relaxed);
    static bool said = false;
    if (said && was == on && wasLists == lists) return;
    said = true;
    Log("frame time: the meter %s; the game's own lists %s (perf_meter.txt: `off`, `lists`; docs/FRAME-TIME.md)",
        on ? "ON: every 10 s the GPU's time on the mod's lists and each thread's busy share" : "off",
        on && lists ? "timed too, one pair every 10 s" : "not timed (the word `lists` turns it on)");
}

void NameThread(const wchar_t* name) {
    static const auto describe = reinterpret_cast<SetDescriptionFn>(Kernel("SetThreadDescription"));
    if (describe) describe(GetCurrentThread(), name);
}

int Begin(Work what, ID3D12CommandQueue* queue, ID3D12GraphicsCommandList* list) {
    if (!queue || !list || !g_on.load(std::memory_order_relaxed)) return -1;
    Ring& r = RingOf(what);
    if (!r.tried) Prepare(r, queue, what == Work::Eyes ? "the headset's eyes" : "the image taken at each present");
    if (!r.ready || r.queue != queue) return -1;
    const uint32_t at = r.next % kRing;
    if (r.open[at]) {
        const uint64_t begin = r.mapped[2 * at], end = r.mapped[2 * at + 1];
        const double ms = end != r.last[at] ? StampMs(begin, end, r.frequency) : -1.0;
        // A list that was recorded and never ran, or a stamp that never came: given up after a while.
        if (ms < 0.0 && ++r.waited[at] < 100) return -1;
        std::lock_guard lock(r.sumLock);
        if (ms >= 0.0) {
            r.sum.Add(ms);
        } else {
            ++r.sum.lost;
        }
        r.last[at] = end;
        r.open[at] = false;
    }
    ++r.next;
    list->EndQuery(r.heap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, 2 * at);
    return static_cast<int>(at);
}

void End(Work what, int ticket, ID3D12GraphicsCommandList* list) {
    if (ticket < 0 || !list) return;
    Ring& r = RingOf(what);
    const UINT at = static_cast<UINT>(ticket);
    list->EndQuery(r.heap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, 2 * at + 1);
    list->ResolveQueryData(r.heap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, 2 * at, 2, r.back.Get(),
                           2ull * at * sizeof(uint64_t));
    r.open[at] = true;
    r.waited[at] = 0;
    if (Noting()) {
        if (Note* n = NoteOf(list, true)) n->generation.store(what == Work::Eyes ? 1u : 2u, std::memory_order_release);
    }
}

void NoteReset(const void* list) {
    if (Note* n = NoteOf(list, true)) {
        n->note = ListNote{};
        n->generation.store(g_generation.load(std::memory_order_relaxed), std::memory_order_release);
    }
}

void NoteTarget(const void* list, const Target& target) {
    if (Note* n = NoteOf(list, false)) n->note.Bind(target);
}

void NoteDraw(const void* list) {
    if (Note* n = NoteOf(list, false)) n->note.Draw();
}

bool Execute(ID3D12CommandQueue* queue, UINT count, ID3D12CommandList* const* lists, ExecuteFn real) {
    Lists* l = g_ready.load(std::memory_order_acquire);
    if (!l || !queue || !lists || !real || !count || count > kMostInCall) return false;
    struct Inflight {
        Inflight() { g_inflight.fetch_add(1, std::memory_order_acq_rel); }
        ~Inflight() { g_inflight.fetch_sub(1, std::memory_order_acq_rel); }
    } inflight;
    // Counted first, looked at after: the meter's thread waits for every submission that saw Taking.
    if (detail::g_phase.load(std::memory_order_seq_cst) != static_cast<int>(Phase::Taking)) return false;
    const int q = QueueOf(*l, queue);
    if (q < 0) return false;
    const uint32_t stamp = g_stampNext.fetch_add(count + 1, std::memory_order_acq_rel);
    const uint32_t run = g_runNext.fetch_add(count, std::memory_order_acq_rel);
    if (stamp + count + 1 > kStamps || run + count > static_cast<uint32_t>(kRuns)) {
        g_overflow.fetch_add(1, std::memory_order_relaxed);
        return false;
    }
    ID3D12CommandList* all[2 * kMostInCall + 1];
    for (UINT i = 0; i < count; ++i) {
        all[2 * i] = l->stamps[stamp + i];
        all[2 * i + 1] = lists[i];
    }
    all[2 * count] = l->stamps[stamp + count];
    l->queues[q].used.store(true, std::memory_order_relaxed);
    g_real.store(real, std::memory_order_release);
    // The notes first: once submitted, a list may be reset and noted again on its own thread.
    const uint32_t generation = g_generation.load(std::memory_order_relaxed);
    for (UINT i = 0; i < count; ++i) {
        Run& r = l->runs[run + i];
        r.queue = q;
        r.begin = stamp + i;
        r.end = stamp + i + 1;
        r.right = g_right.load(std::memory_order_relaxed);
        r.ours = Work::Count;
        r.noted = false;
        r.note = ListNote{};
        if (Note* n = NoteOf(lists[i], false)) {
            const uint32_t of = n->generation.load(std::memory_order_acquire);
            if (of == 1u || of == 2u) {
                r.ours = of == 1u ? Work::Eyes : Work::Capture;
            } else if (of == generation) {
                r.note = n->note;
                r.note.Settle();
                r.noted = true;
            }
        }
    }
    real(queue, 2 * count + 1, all);
    for (UINT i = 0; i < count; ++i) l->runs[run + i].filled.store(true, std::memory_order_release);
    return true;
}

void OnPresent(bool right) {
    Lists* l = g_ready.load(std::memory_order_acquire);
    if (!l) return;
    std::lock_guard lock(g_samplerLock);
    const bool wanted = g_on.load(std::memory_order_relaxed) && g_lists.load(std::memory_order_relaxed) && !l->broken;
    if (!g_sampler.OnPresent(right, GetTickCount64(), wanted)) {
        // The left image of the pair being taken was presented: what comes now is the right one's.
        if (g_sampler.Now() == Phase::Taking && !right) g_right.store(true, std::memory_order_relaxed);
        return;
    }
    const Phase phase = g_sampler.Now();
    if (phase == Phase::Noting) {
        // A new generation of notes (1 and 2 mark the mod's own lists): an older note is no note.
        uint32_t g = g_generation.load(std::memory_order_relaxed) + 1;
        if (g < 16) g = 16;
        g_generation.store(g, std::memory_order_relaxed);
    } else if (phase == Phase::Taking) {
        g_stampNext.store(0, std::memory_order_relaxed);
        g_runNext.store(0, std::memory_order_relaxed);
        g_right.store(false, std::memory_order_relaxed);
        for (Run& r : l->runs) r.filled.store(false, std::memory_order_relaxed);
    }
    Publish();
    if (phase == Phase::Reading) SetEvent(g_wake);
}

}  // namespace tsv::frametime
