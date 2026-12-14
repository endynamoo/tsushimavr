#include "game/ProgressionXpGame.h"
#include "core/PerfHook.h"  // perf/game-thread

#include <windows.h>

#include <atomic>
#include <cstring>
#include <mutex>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "core/SigScan.h"
#include "core/Signatures.h"

namespace tsv::progressionxp {
namespace {

// [static, build v1053.9.1110.1020; docs/RE-NOTES.md "Experience and technique points"]
// +0x519030: test r8d, r8d; je +0x519258; mov rax, rsp; mov [rax+20h], r9b; mov [rax+10h], edx;
// push rbp; push rsi; push rdi; push r15; lea rbp, [rax-57h]; sub rsp, 0F8h; mov r15d, r8d;
// movsxd rsi, edx; mov rdi, rcx; mov [rax-28h], r14.
constexpr uint32_t kWriter = 0x519030;
constexpr uint32_t kHookAt = 0x519039;  // past the zero test; nothing pushed yet
constexpr uint8_t kWriterBytes[] = {
    0x45, 0x85, 0xC0, 0x0F, 0x84, 0x1F, 0x02, 0x00, 0x00, 0x48, 0x8B, 0xC4, 0x44, 0x88, 0x48, 0x20,
    0x89, 0x50, 0x10, 0x55, 0x56, 0x57, 0x41, 0x57, 0x48, 0x8D, 0x68, 0xA9, 0x48, 0x81, 0xEC, 0xF8,
    0x00, 0x00, 0x00, 0x45, 0x8B, 0xF8, 0x48, 0x63, 0xF2, 0x48, 0x8B, 0xF9, 0x4C, 0x89, 0x70, 0xD8};
// The same without the je's target (any build): from the zero test to `mov rdi, rcx`.
constexpr size_t kZeroTest = 9;  // test r8d, r8d (3) + je rel32 (6)

uintptr_t g_base = 0;
SafetyHookMid g_hook;
std::atomic<int> g_mode{static_cast<int>(Mode::Block)};
std::atomic<bool> g_known{false};  // the pinned build's place: the return addresses hold
std::atomic<uint32_t> g_blocked{0};
std::once_flag g_installOnce;
std::mutex g_logLock;
LogGate g_gate;  // under g_logLock

template <typename T>
bool ReadValue(uintptr_t address, T* out) {
    if (address < 0x10000) return false;
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), sizeof(T));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool Same(uintptr_t address, const uint8_t* bytes, size_t size) {
    __try {
        return std::memcmp(reinterpret_cast<const void*>(address), bytes, size) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Whether the code at `writer` is the writer: the pinned bytes, with the je's target free.
bool WriterAt(uintptr_t writer) {
    return Same(writer, kWriterBytes, 5) &&
           Same(writer + kZeroTest, kWriterBytes + kZeroTest, sizeof(kWriterBytes) - kZeroTest);
}

bool ImageText(uintptr_t base, uint32_t* begin, uint32_t* size) {
    IMAGE_DOS_HEADER dos{};
    if (!ReadValue(base, &dos) || dos.e_magic != IMAGE_DOS_SIGNATURE) return false;
    IMAGE_NT_HEADERS64 nt{};
    const uintptr_t ntAt = base + static_cast<uint32_t>(dos.e_lfanew);
    if (!ReadValue(ntAt, &nt) || nt.Signature != IMAGE_NT_SIGNATURE) return false;
    const uintptr_t sections = ntAt + offsetof(IMAGE_NT_HEADERS64, OptionalHeader) +
                               nt.FileHeader.SizeOfOptionalHeader;
    for (int i = 0; i < nt.FileHeader.NumberOfSections; ++i) {
        IMAGE_SECTION_HEADER s{};
        if (!ReadValue(sections + i * sizeof(IMAGE_SECTION_HEADER), &s)) return false;
        if (std::memcmp(s.Name, ".text\0\0\0", 8) == 0) {
            *begin = s.VirtualAddress;
            *size = s.Misc.VirtualSize;
            return true;
        }
    }
    return false;
}

// The hook's place on another build: XpAdjustHook's signature, once in .text, its writer checked.
uint32_t FindBySignature(uintptr_t base) {
    uint32_t begin = 0, size = 0;
    if (!ImageText(base, &begin, &size)) return 0;
    for (const sigs::Signature& s : sigs::kSignatures) {
        if (std::strcmp(s.name, "XpAdjustHook") != 0) continue;
        sigs::Pattern p;
        size_t where[2] = {};
        if (!sigs::Parse(s.pattern, p)) return 0;
        const auto* text = reinterpret_cast<const uint8_t*>(base + begin);
        if (sigs::FindAll(text, size, p, where, 1) != 1) return 0;
        uint32_t rva = 0;
        if (!sigs::Resolve(text, size, begin, where[0], s, rva)) return 0;
        return rva >= kZeroTest && WriterAt(base + rva - kZeroTest) ? rva : 0;
    }
    return 0;
}

uint32_t Rva(uintptr_t address) {
    return address > g_base && address - g_base < 0x80000000ull
               ? static_cast<uint32_t>(address - g_base)
               : 0;
}

// The game's thread (whichever adds experience), at +0x519039: edx = the track, r8d = the
// delta, r9b = the flag, [rsp] = the caller, [rsp+28h] = the context.
void OnXpWrite(SafetyHookContext& ctx) {
    const auto mode = static_cast<Mode>(g_mode.load(std::memory_order_relaxed));
    if (mode == Mode::Allow) return;
    Write w;
    w.track = static_cast<int32_t>(ctx.rdx);
    w.delta = static_cast<int32_t>(ctx.r8);
    w.flag = static_cast<uint8_t>(ctx.r9);
    uintptr_t ret = 0;
    ReadValue(static_cast<uintptr_t>(ctx.rsp), &ret);
    ReadValue(static_cast<uintptr_t>(ctx.rsp) + 0x28, &w.context);
    const uint32_t retRva = Rva(ret);
    w.source = SourceOf(retRva, g_known.load(std::memory_order_relaxed));
    const Verdict v = Decide(mode, w);
    if (v == Verdict::Pass) return;
    if (v == Verdict::Block) {
        ctx.r8 = 0;  // the writer adds nothing, posts nothing, saves nothing
        g_blocked.fetch_add(1, std::memory_order_relaxed);
    }
    // Where a table grant came from (+0x971260's caller), and its row.
    uint32_t outer = 0;
    int row = -1;
    if (w.source == Source::Table) {
        uintptr_t from = 0;
        if (ReadValue(static_cast<uintptr_t>(ctx.rsp) + kTableCallerAt, &from)) outer = Rva(from);
        row = static_cast<int32_t>(ctx.rdi);
    }
    std::unique_lock lock(g_logLock, std::try_to_lock);
    if (!lock.owns_lock()) return;  // never wait on the game's thread
    uint32_t quiet = 0;
    if (!g_gate.Take(GetTickCount64(), &quiet)) return;
    if (v == Verdict::Block) {
        Log("progression: xp grant of %d blocked (track %d, source %s +0x%X, row %d from +0x%X); "
            "%u blocked so far, %u not logged since the last line",
            w.delta, w.track, SourceName(w.source), retRva, row, outer,
            g_blocked.load(std::memory_order_relaxed), quiet);
    } else {
        const bool grant = Decide(Mode::Block, w) == Verdict::Block;
        Log("progression: xp probe: %+d on track %d (source %s +0x%X, row %d from +0x%X, flag %u, "
            "context %016llX): %s; %u not logged since the last line",
            w.delta, w.track, SourceName(w.source), retRva, row, outer,
            static_cast<unsigned>(w.flag), static_cast<unsigned long long>(w.context),
            grant ? "noxp would block it" : "noxp would pass it", quiet);
    }
}

void Install() {
    g_base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    uint32_t at = 0;
    bool known = false;
    if (g_base && Same(g_base + kWriter, kWriterBytes, sizeof(kWriterBytes))) {
        at = kHookAt;
        known = true;
    } else if (g_base) {
        at = FindBySignature(g_base);
    }
    if (at) {
        g_hook = safetyhook::create_mid(reinterpret_cast<void*>(g_base + at), TSV_PERF_MID(OnXpWrite, "ProgressionXpGame: OnXpWrite"));
    }
    g_known.store(known, std::memory_order_relaxed);
    if (g_hook) {
        Log("progression: the game's experience writer hooked (+0x%X, %s)", at,
            known ? "this build's place" : "found by its signature; sources by address unknown");
    } else {
        Log("progression: the game's experience writer NOT hooked (%s, +0x%X): experience still "
            "adds up",
            at ? "the hook failed" : "other bytes, no signature match", kHookAt);
    }
}

}  // namespace

void SetMode(Mode mode) {
    const int before = g_mode.exchange(static_cast<int>(mode), std::memory_order_relaxed);
    std::call_once(g_installOnce, Install);
    static std::atomic<bool> logged{false};
    if (!logged.exchange(true) || before != static_cast<int>(mode)) {
        Log("progression: experience %s%s", ModeName(mode),
            g_hook ? "" : " (NOT in effect: the writer is not hooked)");
    }
}

bool Hooked() { return static_cast<bool>(g_hook); }

}  // namespace tsv::progressionxp
