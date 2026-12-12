#include "game/HeapNetGame.h"

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstring>

#include "common/Log.h"
#include "game/HeapNet.h"

namespace tsv::heapnet {
namespace {

uintptr_t g_base = 0;
void* g_handler = nullptr;
std::atomic<uint64_t> g_drops{0};

// No C++ objects here: they must not need unwinding.
bool Read(uintptr_t address, void* out, size_t size) {
    if (address < 0x10000) return false;
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool Write(uintptr_t address, const void* in, size_t size) {
    if (address < 0x10000) return false;
    __try {
        std::memcpy(reinterpret_cast<void*>(address), in, size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

DWORD64 RegOf(const CONTEXT& c, Reg r) {
    switch (r) {
        case Reg::Rax: return c.Rax;
        case Reg::Rbx: return c.Rbx;
        case Reg::Rdx: return c.Rdx;
        case Reg::Rdi: return c.Rdi;
        case Reg::R8: return c.R8;
    }
    return 0;
}

bool CodeMatches(const Site& s) {
    uint8_t got[64] = {};
    return s.codeSize <= sizeof(got) && Read(g_base + s.start, got, s.codeSize) &&
           std::memcmp(got, s.code, s.codeSize) == 0;
}

// The game's return addresses on the stack from `rsp`, nearest first (the allocation's callers).
void Callers(uintptr_t rsp, char* out, size_t size) {
    size_t at = 0;
    int found = 0;
    out[0] = 0;
    for (int i = 0; i < 48 && found < 6; ++i) {
        uintptr_t v = 0;
        if (!Read(rsp + static_cast<uintptr_t>(i) * 8, &v, sizeof(v))) break;
        if (v <= g_base || v - g_base >= 0x2000000) continue;
        const int w = std::snprintf(out + at, size - at, " +0x%llX", static_cast<unsigned long long>(v - g_base));
        if (w < 0 || static_cast<size_t>(w) >= size - at) break;
        at += static_cast<size_t>(w);
        ++found;
    }
}

LONG CALLBACK OnException(EXCEPTION_POINTERS* p) {
    if (!p || !p->ExceptionRecord || !p->ContextRecord || !g_base) return EXCEPTION_CONTINUE_SEARCH;
    const EXCEPTION_RECORD& r = *p->ExceptionRecord;
    if (r.ExceptionCode != EXCEPTION_ACCESS_VIOLATION || r.NumberParameters < 2) return EXCEPTION_CONTINUE_SEARCH;
    CONTEXT& c = *p->ContextRecord;
    if (c.Rip < g_base) return EXCEPTION_CONTINUE_SEARCH;
    const Site* site = SiteAt(static_cast<uintptr_t>(c.Rip - g_base));
    if (!site || !CodeMatches(*site)) return EXCEPTION_CONTINUE_SEARCH;
    const uintptr_t bin = static_cast<uintptr_t>(RegOf(c, site->bin));
    const uint64_t head = RegOf(c, site->head);
    uint64_t binHead = 0;
    uint32_t out = 0, blockSize = 0;
    if (!Read(bin + 0x10, &binHead, sizeof(binHead)) || !Read(bin + 0x18, &out, sizeof(out)) ||
        !Read(bin + 0x1C, &blockSize, sizeof(blockSize))) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    const bool readFault = r.ExceptionInformation[0] == 0;
    if (!ShouldDrop(readFault, static_cast<uint64_t>(r.ExceptionInformation[1]), head, binHead, blockSize)) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    // The list is dropped and the pop's count put back; the game's empty path makes a new page.
    const uint64_t empty = 0;
    const uint32_t back = out > 0 ? out - 1 : 0;
    if (!Write(bin + 0x10, &empty, sizeof(empty)) || !Write(bin + 0x18, &back, sizeof(back))) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    c.Rip = g_base + site->emptyPath;
    const uint64_t n = g_drops.fetch_add(1, std::memory_order_relaxed) + 1;
    if (n <= 16 || n % 100 == 0) {
        char callers[128] = {};
        Callers(static_cast<uintptr_t>(c.Rsp), callers, sizeof(callers));
        Log("heap net: the game's small-block heap had a bad free list: bin %p (blocks of 0x%X, %u out), "
            "its next free block was 0x%llX, written after the block was freed (not a block). The list "
            "was dropped and the allocation took the game's empty path at +0x%llX, so the game goes on "
            "(%llu so far; thread %lu; the allocation's callers%s). Report this line with the log.",
            reinterpret_cast<void*>(bin), blockSize, back, static_cast<unsigned long long>(head),
            static_cast<unsigned long long>(site->emptyPath), static_cast<unsigned long long>(n),
            GetCurrentThreadId(), callers[0] ? callers : " none found");
    }
    return EXCEPTION_CONTINUE_EXECUTION;
}

}  // namespace

void Install(uintptr_t base) {
    if (g_handler || !base) return;
    g_base = base;
    // First in the list: before the crash reporter's own first-chance handler.
    g_handler = AddVectoredExceptionHandler(1, &OnException);
    int ready = 0;
    for (const Site& s : kSites) ready += CodeMatches(s) ? 1 : 0;
    Log("heap net: %s; %d of %zu small-block pops as expected (+0xE944B5, +0xE944F6, +0xE949B5)%s",
        g_handler ? "ready" : "NOT installed", ready, sizeof(kSites) / sizeof(kSites[0]),
        ready == static_cast<int>(sizeof(kSites) / sizeof(kSites[0])) ? ""
                                                                       : " (the rest are checked again at a fault)");
}

uint64_t Drops() { return g_drops.load(std::memory_order_relaxed); }

}  // namespace tsv::heapnet
