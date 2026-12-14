#include "game/HeapWatchGame.h"

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <mutex>
#include <string>

#include "common/Log.h"
#include "game/HeapWatch.h"
#include "game/PerfThrottle.h"  // perf/game-thread
#include "core/PerfMeter.h"

namespace tsv::heapwatch {
namespace {

// The main heap (mimalloc's, HeapWatch.h): +0xE99B8F `lea rcx,[rip+0xB047A2]` names it; the
// small-block pop's table read (+0xE94D7F) and the game's page-of-a-pointer (+0xE94CB6) give the
// layout. All checked byte for byte at Install.
constexpr uintptr_t kMainHeap = 0x199E338;
constexpr uintptr_t kHeapRefAt = 0xE99B8F;
constexpr uint8_t kHeapRefCode[] = {0x48, 0x8D, 0x0D, 0xA2, 0x47, 0xB0, 0x00};
constexpr uintptr_t kPopAt = 0xE94D7F;
constexpr uint8_t kPopCode[] = {0x48, 0x8D, 0x42, 0x07, 0x48, 0xC1, 0xE8, 0x03, 0x4C, 0x8B, 0x5C,
                                0xC1, 0x08, 0x49, 0x8B, 0x43, 0x10, 0x48, 0x85, 0xC0, 0x74};
constexpr uintptr_t kPageOfAt = 0xE94CB6;
constexpr uint8_t kPageOfCode[] = {0x48, 0x8D, 0x4A, 0xFF, 0x48, 0x81, 0xE1, 0x00, 0x00, 0x00, 0xFE,
                                   0x48, 0x8B, 0xC2, 0x48, 0x2B, 0xC1, 0x48, 0xC1, 0xE8, 0x10, 0x48,
                                   0x8D, 0x04, 0x80, 0x48, 0xC1, 0xE0, 0x04, 0x48, 0x05, 0x08, 0x01,
                                   0x00, 0x00, 0x48, 0x03, 0xC8, 0x8B, 0x41, 0x04, 0x48, 0x2B, 0xC8};

constexpr int kLinksPerList = 4;       // the head and the next 3
constexpr int kPagesPerQueue = 64;
constexpr int kMostPages = 2048;       // a check stops here
constexpr uint64_t kSweepMs = 500, kSummaryMs = 10000;
constexpr uint64_t kEventGapUs = 1000;  // at most one check a millisecond from events
// perf/game-thread: the same kind of event checks again only after this (PerfThrottle.h
// RepeatGate); a new kind at once. The 500 ms sweep still checks after every write.
constexpr uint64_t kRepeatMs = 250;

uintptr_t g_base = 0;
std::atomic<bool> g_on{false};
EventRing g_events;
std::mutex g_checkLock;  // one check at a time (only the owner thread checks anyway)
BinGate g_gate;          // under g_checkLock
perfthrottle::RepeatGate g_repeats(kRepeatMs);  // under g_checkLock (perf/game-thread)
std::atomic<uint64_t> g_repeatsWaited{0};       // events not checked: the same kind within kRepeatMs
std::atomic<uint64_t> g_checksAtEvents{0}, g_sweeps{0}, g_recordedOnly{0}, g_bad{0};
std::atomic<uint64_t> g_lastPages{0}, g_lastLinks{0}, g_faults{0}, g_unconfirmed{0};
uint64_t g_lastSweepMs = 0, g_lastSummaryMs = 0, g_lastEventCheckUs = 0;  // under g_checkLock

// No C++ objects in here: they must not need unwinding.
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
bool Get(uintptr_t address, T* out) {
    return Read(address, out, sizeof(T));
}

uint64_t NowUs() {
    LARGE_INTEGER c{}, f{};
    QueryPerformanceCounter(&c);
    QueryPerformanceFrequency(&f);
    return f.QuadPart ? static_cast<uint64_t>(c.QuadPart) * 1000000ull / static_cast<uint64_t>(f.QuadPart) : 0;
}

bool CodeMatches(uintptr_t at, const uint8_t* code, size_t size) {
    uint8_t got[64] = {};
    return size <= sizeof(got) && Read(g_base + at, got, size) && std::memcmp(got, code, size) == 0;
}

uintptr_t Heap() { return g_base + kMainHeap; }

// The heap's own thread (its +0xB20 holds its TEB).
bool OnOwnerThread() {
    uintptr_t owner = 0;
    return Get(Heap() + kHeapOwner, &owner) && owner && owner == reinterpret_cast<uintptr_t>(NtCurrentTeb());
}

void LastEvents(char* out, size_t size) {
    size_t at = 0;
    out[0] = 0;
    const uint64_t now = GetTickCount64();
    for (int k = 0; k < 6; ++k) {
        const char* name = nullptr;
        uint32_t thread = 0;
        uint64_t ms = 0;
        if (!g_events.Latest(k, &name, &thread, &ms)) break;
        const int w = std::snprintf(out + at, size - at, "%s%s (thread %u, %llu ms ago)", k ? "; " : "", name,
                                    thread, static_cast<unsigned long long>(now >= ms ? now - ms : 0));
        if (w < 0 || static_cast<size_t>(w) >= size - at) break;
        at += static_cast<size_t>(w);
    }
    if (!at) std::snprintf(out, size, "none yet");
}

void Report(const char* by, uintptr_t page, uint32_t blockSize, uint32_t used, const char* list, int depth,
            uintptr_t value, Link why) {
    g_bad.fetch_add(1, std::memory_order_relaxed);
    uint64_t seen = 0;
    if (!g_gate.Say(blockSize, GetTickCount64(), &seen)) return;
    char events[640];
    LastEvents(events, sizeof(events));
    Log("heap watch: BAD free list: the bin of 0x%X-byte blocks, page %p (%u used): its %s list's %s "
        "is 0x%llX (%s); found at %s (thread %lu). The mod's last events, latest first: %s (%llu "
        "report(s) for this bin; then one in 10 s). Report this line with the log.",
        blockSize, reinterpret_cast<void*>(page), used, list, depth == 0 ? "head" : "link",
        static_cast<unsigned long long>(value), LinkName(why), by, GetCurrentThreadId(), events,
        static_cast<unsigned long long>(seen));
}

// One list (the page's free or local free): the head and up to kLinksPerList - 1 links.
void CheckList(const char* by, uintptr_t page, uint32_t blockSize, uint32_t used, uintptr_t at, const char* list,
               uint64_t* links) {
    auto readOffset = [](uintptr_t entry, uint32_t* offset) { return Get(entry + 4, offset); };
    uintptr_t from = page + at, x = 0;
    if (!Get(from, &x)) return;
    for (int depth = 0; depth < kLinksPerList; ++depth) {
        ++*links;
        const Link l = Classify(x, page, readOffset);
        if (l == Link::End) return;
        if (Bad(l)) {
            // Confirmed only if a second read of the same place gives the same value (on the heap's
            // own thread nothing moves it between the two; this guards against a torn read).
            uintptr_t again = 0;
            if (!Get(from, &again) || again != x) {
                g_unconfirmed.fetch_add(1, std::memory_order_relaxed);
                return;
            }
            Report(by, page, blockSize, used, list, depth, x, l);
            return;
        }
        from = x;
        if (!Get(from, &x)) {
            g_faults.fetch_add(1, std::memory_order_relaxed);
            return;
        }
    }
}

// Every page of the heap's queues. Only on the heap's own thread, under g_checkLock.
void Check(const char* by) {
    TSV_PERF("heap watch: a check of the heap's pages");  // perf/game-thread
    const uintptr_t heap = Heap();
    uint64_t pages = 0, links = 0;
    for (int q = 0; q < kQueues && pages < kMostPages; ++q) {
        uintptr_t page = 0;
        if (!Get(heap + kHeapQueues + static_cast<uintptr_t>(q) * kQueueStride, &page)) break;
        for (int k = 0; page && k < kPagesPerQueue && pages < kMostPages; ++k) {
            uintptr_t owner = 0;
            uint32_t blockSize = 0, used = 0;
            if (!Get(page + kPageHeap, &owner) || owner != heap || !Get(page + kPageBlock, &blockSize) ||
                !Get(page + kPageUsed, &used)) {
                break;  // not a page of this heap (the queue moved, or the end)
            }
            ++pages;
            CheckList(by, page, blockSize, used, kPageFree, "free", &links);
            CheckList(by, page, blockSize, used, kPageLocalFree, "local free", &links);
            if (!Get(page + kPageNext, &page)) break;
        }
    }
    g_lastPages.store(pages, std::memory_order_relaxed);
    g_lastLinks.store(links, std::memory_order_relaxed);
}

void Summary(uint64_t now) {
    if (now - g_lastSummaryMs < kSummaryMs) return;
    g_lastSummaryMs = now;
    Log("heap watch: on; %llu checks at the mod's events (%llu repeats of an event within %llu ms left to the next "
        "check), %llu sweeps (500 ms), %llu events on other threads "
        "recorded only; the last check read %llu pages and %llu links; %llu bad link(s) found (0 expected), "
        "%llu unreadable, %llu not confirmed by a second read",
        static_cast<unsigned long long>(g_checksAtEvents.load()),
        static_cast<unsigned long long>(g_repeatsWaited.load()), static_cast<unsigned long long>(kRepeatMs),
        static_cast<unsigned long long>(g_sweeps.load()),
        static_cast<unsigned long long>(g_recordedOnly.load()), static_cast<unsigned long long>(g_lastPages.load()),
        static_cast<unsigned long long>(g_lastLinks.load()), static_cast<unsigned long long>(g_bad.load()),
        static_cast<unsigned long long>(g_faults.load()), static_cast<unsigned long long>(g_unconfirmed.load()));
}

// heap_net.txt next to the mod: `watch 0` turns the tripwire off.
bool SwitchOn() {
    HMODULE self = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(&SwitchOn), &self)) {
        return true;
    }
    wchar_t path[MAX_PATH] = {};
    const DWORD n = GetModuleFileNameW(self, path, MAX_PATH);
    if (!n || n >= MAX_PATH) return true;
    std::wstring dir(path, n);
    dir.resize(dir.find_last_of(L"\\/") + 1);
    std::ifstream file(dir + L"heap_net.txt");
    std::string word;
    int value = 1;
    while (file >> word) {
        if (word == "watch" && (file >> value)) return value != 0;
    }
    return true;
}

}  // namespace

void Install(uintptr_t base) {
    if (!base || g_base) return;
    g_base = base;
    const bool code = CodeMatches(kHeapRefAt, kHeapRefCode, sizeof(kHeapRefCode)) &&
                      CodeMatches(kPopAt, kPopCode, sizeof(kPopCode)) &&
                      CodeMatches(kPageOfAt, kPageOfCode, sizeof(kPageOfCode));
    const bool on = SwitchOn();
    g_on.store(code && on, std::memory_order_relaxed);
    Log("heap watch: %s (the main small-block heap at +0x199E338: each queue's pages, the head and %d "
        "links of their free and local free lists, at the mod's events on its own thread and every %llu ms; "
        "heap_net.txt `watch 0` turns it off)",
        !on ? "OFF (heap_net.txt watch 0)" : code ? "on" : "NOT ready (the heap's code is not as expected)",
        kLinksPerList - 1, static_cast<unsigned long long>(kSweepMs));
}

void Event(const char* what) {
    if (!g_on.load(std::memory_order_relaxed) || !what) return;
    g_events.Add(what, GetCurrentThreadId(), GetTickCount64());
    if (!OnOwnerThread()) {
        g_recordedOnly.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    std::lock_guard lock(g_checkLock);
    const uint64_t us = NowUs();
    if (us - g_lastEventCheckUs < kEventGapUs) return;
    // perf/game-thread: an event that comes every tick (a ragdoll's pose written) checks once in
    // kRepeatMs, not every tick; a new kind at once (PerfThrottle.h RepeatGate).
    if (!g_repeats.Due(what, us / 1000)) {
        g_repeatsWaited.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    g_lastEventCheckUs = us;
    g_checksAtEvents.fetch_add(1, std::memory_order_relaxed);
    Check(what);
}

void Sweep() {
    if (!g_on.load(std::memory_order_relaxed)) return;
    const uint64_t now = GetTickCount64();
    std::lock_guard lock(g_checkLock);
    if (!OnOwnerThread()) {
        // Not the heap's thread: no reads, but the summary still says so (sweeps stay at 0).
        Summary(now);
        return;
    }
    if (now - g_lastSweepMs >= kSweepMs) {
        g_lastSweepMs = now;
        g_sweeps.fetch_add(1, std::memory_order_relaxed);
        Check("the 500 ms sweep");
    }
    Summary(now);
}

}  // namespace tsv::heapwatch
