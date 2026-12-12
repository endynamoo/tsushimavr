#pragma once

// The small-block heap's tripwire (2026-12-12): finds the first bad free-list link and says which
// mod event ran just before it. The game's small-block heap is mimalloc v2 [static, from the
// exe and the 10:08 dump]: a heap per thread (the main one at +0x199E338; +0xB20 its owner's TEB),
// pages_free_direct at +8 (129), the page queues at +0x410 (75 of {first, last, block size}).
// 32 MB segments; a page's descriptor (0x50 bytes) is at segment + 0x108 + slice * 0x50 (64 KB
// slices; +4 the offset back to the page's first descriptor), as the game's own +0xE94CB6 finds it.
// A page: +0x10 free, +0x18 used, +0x1C block size, +0x20 local free, +0x30 its heap, +0x38 next.
// There is no lock: a page's lists are its heap's thread's alone (other threads' frees go to
// +0x28, the thread-free list). So the lists are read only on the owner thread, where nothing
// moves them under the read; elsewhere an event is only recorded.
//
// No game or Windows code here: the selftest builds it.

#include <atomic>
#include <cstdint>

namespace tsv::heapwatch {

inline constexpr uintptr_t kSegmentSize = uintptr_t{1} << 25;  // 32 MB
inline constexpr uintptr_t kSliceShift = 16;                   // 64 KB
inline constexpr uintptr_t kSliceMeta = 0x108, kSliceStride = 0x50;
inline constexpr uintptr_t kSlicesPerSegment = kSegmentSize >> kSliceShift;
// The page's fields.
inline constexpr uintptr_t kPageFree = 0x10, kPageUsed = 0x18, kPageBlock = 0x1C, kPageLocalFree = 0x20,
                           kPageHeap = 0x30, kPageNext = 0x38;
// The heap's fields.
inline constexpr uintptr_t kHeapQueues = 0x410, kQueueStride = 24, kHeapOwner = 0xB20;
inline constexpr int kQueues = 75;

// The segment holding `p` (as the game's own `(p - 1) & ~0x1FFFFFF`).
inline uintptr_t SegmentOf(uintptr_t p) { return (p - 1) & ~(kSegmentSize - 1); }
// The descriptor of the 64 KB slice holding `p` (before its +4 offset back to the page's first).
inline uintptr_t SliceEntryOf(uintptr_t p) {
    const uintptr_t seg = SegmentOf(p);
    return seg + kSliceMeta + ((p - seg) >> kSliceShift) * kSliceStride;
}

enum class Link { End, Ok, Misaligned, Low, OtherSegment, OtherPage, Unreadable };

inline const char* LinkName(Link l) {
    switch (l) {
        case Link::End: return "end";
        case Link::Ok: return "ok";
        case Link::Misaligned: return "not 8-byte aligned";
        case Link::Low: return "not an address";
        case Link::OtherSegment: return "outside the page's segment";
        case Link::OtherPage: return "a block of another page";
        case Link::Unreadable: return "its page descriptor unreadable";
    }
    return "?";
}
inline bool Bad(Link l) { return l != Link::End && l != Link::Ok; }

// Is `x` a block of `page` (a link in its free list)? `readOffset(entry, &offset)` reads the
// descriptor's +4 (the game's memory, so the caller's). 0 ends the list.
template <typename ReadOffset>
Link Classify(uintptr_t x, uintptr_t page, ReadOffset readOffset) {
    if (x == 0) return Link::End;
    if (x < 0x10000 || x >= (uintptr_t{1} << 47)) return Link::Low;
    if (x & 7) return Link::Misaligned;
    if (SegmentOf(x) != SegmentOf(page)) return Link::OtherSegment;
    const uintptr_t entry = SliceEntryOf(x);
    uint32_t offset = 0;
    if (!readOffset(entry, &offset)) return Link::Unreadable;
    return entry - offset == page ? Link::Ok : Link::OtherPage;
}

// The last mod events (any thread): a ring, written without a lock (each slot's fields may tear
// for a moment; the names are static strings).
struct EventRing {
    static constexpr int kSize = 16;
    struct Entry {
        std::atomic<const char*> name{nullptr};
        std::atomic<uint32_t> thread{0};
        std::atomic<uint64_t> ms{0};
    };
    Entry at[kSize];
    std::atomic<uint64_t> next{0};

    void Add(const char* name, uint32_t thread, uint64_t ms) {
        Entry& e = at[next.fetch_add(1, std::memory_order_relaxed) % kSize];
        e.name.store(name, std::memory_order_relaxed);
        e.thread.store(thread, std::memory_order_relaxed);
        e.ms.store(ms, std::memory_order_relaxed);
    }
    // The k-th latest (0 the last); false if none.
    bool Latest(int k, const char** name, uint32_t* thread, uint64_t* ms) const {
        const uint64_t n = next.load(std::memory_order_relaxed);
        if (k < 0 || k >= kSize || static_cast<uint64_t>(k) >= n) return false;
        const Entry& e = at[(n - 1 - static_cast<uint64_t>(k)) % kSize];
        *name = e.name.load(std::memory_order_relaxed);
        *thread = e.thread.load(std::memory_order_relaxed);
        *ms = e.ms.load(std::memory_order_relaxed);
        return *name != nullptr;
    }
};

// One report per bin (block size), then one every 10 s for it.
struct BinGate {
    static constexpr int kBins = 64;
    static constexpr uint64_t kAgainMs = 10000;
    uint32_t size[kBins] = {};
    uint64_t lastMs[kBins] = {};
    uint64_t count[kBins] = {};
    // True: say it now. `*seen` the reports of this bin so far, this one included.
    bool Say(uint32_t blockSize, uint64_t nowMs, uint64_t* seen) {
        int free = -1;
        for (int i = 0; i < kBins; ++i) {
            if (size[i] == blockSize && count[i]) {
                *seen = ++count[i];
                if (nowMs - lastMs[i] < kAgainMs) return false;
                lastMs[i] = nowMs;
                return true;
            }
            if (!count[i] && free < 0) free = i;
        }
        *seen = 1;
        if (free < 0) return false;  // full: 64 bins broken already
        size[free] = blockSize;
        count[free] = 1;
        lastMs[free] = nowMs;
        return true;
    }
};

}  // namespace tsv::heapwatch
