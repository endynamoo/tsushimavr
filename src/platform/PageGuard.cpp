// Page-guard and hardware-watch probes: find the code that touches a camera
// address.
//
// PAGE_GUARD makes the first read or write of the page raise
// STATUS_GUARD_PAGE_VIOLATION. The VEH logs RIP, access type and the faulting
// address, removes the guard, and lets the instruction continue.
//
// Hardware data breakpoints (DR0-DR3) catch accesses to up to four exact
// addresses on every thread, including reads. hw.trigger arms them from a file
// and hw.stop disarms; see docs/HW-WATCH.md for the format.

#include "platform/PageGuard.h"

#include <windows.h>
#include <tlhelp32.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>
#include <vector>

#include "common/Log.h"
#include "platform/CallSiteState.h"

namespace tsv::guard {
namespace {

std::atomic<bool> g_running{false};
std::thread g_thread;
std::wstring g_dir;

// ------------------------------------------------------------- page guard

std::atomic<bool> g_armed{false};
std::atomic<bool> g_rearm{false};
std::atomic<bool> g_seenWrite{false};
std::atomic<uintptr_t> g_page{0};
std::atomic<DWORD> g_oldProtect{0};
std::atomic<uint64_t> g_hits{0};
void* g_veh = nullptr;
uintptr_t g_selfBase = 0;
uintptr_t g_selfEnd = 0;

uintptr_t PageOf(uintptr_t address) {
    return address & ~static_cast<uintptr_t>(0xFFF);
}

uintptr_t MainModuleBase() {
    return reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
}

size_t MainModuleSize() {
    HMODULE module = GetModuleHandleW(nullptr);
    if (!module) {
        return 0;
    }
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(module);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) {
        return 0;
    }
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(reinterpret_cast<uint8_t*>(module) +
                                                   dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) {
        return 0;
    }
    return nt->OptionalHeader.SizeOfImage;
}

bool InSelfModule(uintptr_t address) {
    return g_selfBase && address >= g_selfBase && address < g_selfEnd;
}

// --------------------------------------------------------- memory helpers

// Committed, readable, not guarded, and the whole range inside one region.
bool ReadableRange(uintptr_t address, size_t size) {
    if (address < 0x10000 || !size) {
        return false;
    }
    MEMORY_BASIC_INFORMATION info{};
    if (VirtualQuery(reinterpret_cast<LPCVOID>(address), &info, sizeof(info)) !=
        sizeof(info)) {
        return false;
    }
    if (info.State != MEM_COMMIT || (info.Protect & PAGE_GUARD) != 0) {
        return false;
    }
    const DWORD protect = info.Protect & 0xFF;
    if (protect != PAGE_READONLY && protect != PAGE_READWRITE &&
        protect != PAGE_WRITECOPY && protect != PAGE_EXECUTE_READ &&
        protect != PAGE_EXECUTE_READWRITE && protect != PAGE_EXECUTE_WRITECOPY) {
        return false;
    }
    const uintptr_t start = reinterpret_cast<uintptr_t>(info.BaseAddress);
    return address >= start && address + size <= start + info.RegionSize;
}

__declspec(noinline) bool SafeRead(uintptr_t address, void* out, size_t size) {
    if (!ReadableRange(address, size)) {
        return false;
    }
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool ReadQword(uintptr_t address, uint64_t& out) {
    return SafeRead(address, &out, sizeof(out));
}

// ------------------------------------------------------- hardware watch
//
// Up to four data breakpoints (DR0-DR3). Each slot watches 1, 2, 4 or 8 bytes;
// longer ranges are split into 8-byte slots. Every thread gets the same DR
// values, including threads created after the arm (rescanned every 500 ms).

constexpr int kMaxSlots = 4;
constexpr int kMaxSites = 48;
constexpr int kDetailPerSlot = 3;
constexpr int kMaxWrites = 60;  // logged in full with write=1
constexpr int kMaxFrames = 16;

struct WatchItem {
    uintptr_t address = 0;  // aligned address written to DRn
    uint32_t length = 8;    // 1, 2, 4 or 8
    char label[96] = {};
};

struct WatchConfig {
    WatchItem items[kMaxSlots];
    int count = 0;
    DWORD dr7 = 0;
    bool writeOnly = false;
};

// Configurations are published once and never freed: a vectored handler on
// another thread may still be reading the previous one when a new arm replaces
// it. An arm allocates ~400 bytes.
std::atomic<WatchConfig*> g_config{nullptr};
std::atomic<bool> g_hwActive{false};
std::atomic<uint64_t> g_slotHits[kMaxSlots];
std::atomic<uint64_t> g_hwHits{0};
std::atomic<int> g_detailLeft[kMaxSlots];
std::atomic<int> g_writesLeft{0};

// Unique (rip, slot) pairs, logged once each.
struct HitSite {
    std::atomic<uintptr_t> rip{0};
    std::atomic<int> slot{-1};
};
HitSite g_sites[kMaxSites];
std::atomic<int> g_siteCount{0};

std::vector<DWORD> g_instrumented;
std::atomic<uint64_t> g_threadFailures{0};
std::atomic<bool> g_dr7Warned{false};
std::atomic<bool> g_stepWarned{false};

// Armer-thread only state (hw.trigger / hw.stop / follow).
struct WatchSpec {
    std::string expression;
    uint32_t length = 8;
};

struct Slot {
    uintptr_t address = 0;
    uint32_t length = 8;
    std::string label;
};

std::vector<WatchSpec> g_specs;
std::string g_rbxSpec;
bool g_follow = false;
bool g_writeOnly = false;
uint64_t g_lastArmTick = 0;
std::vector<Slot> g_currentSlots;

DWORD Dr7For(const WatchConfig& config) {
    DWORD dr7 = 0;
    for (int i = 0; i < config.count; ++i) {
        dr7 |= 1u << (2 * i);         // Ln: local enable
        // RWn = 11: break on data reads and writes. 01: writes only.
        dr7 |= (config.writeOnly ? 0x1u : 0x3u) << (16 + 4 * i);
        const uint32_t length = config.items[i].length;
        const DWORD lengthCode = length <= 1 ? 0 : length == 2 ? 1 : length == 4 ? 3 : 2;
        dr7 |= lengthCode << (18 + 4 * i);
    }
    return dr7;
}

int FindSite(uintptr_t rip, int slot) {
    const int count = g_siteCount.load(std::memory_order_acquire);
    for (int i = 0; i < count; ++i) {
        if (g_sites[i].rip.load(std::memory_order_relaxed) == rip &&
            g_sites[i].slot.load(std::memory_order_relaxed) == slot) {
            return i;
        }
    }
    return -1;
}

int AddSite(uintptr_t rip, int slot) {
    int index = g_siteCount.load(std::memory_order_relaxed);
    while (index < kMaxSites) {
        if (g_siteCount.compare_exchange_weak(index, index + 1,
                                              std::memory_order_acq_rel)) {
            g_sites[index].slot.store(slot, std::memory_order_relaxed);
            g_sites[index].rip.store(rip, std::memory_order_release);
            return index;
        }
    }
    return -1;
}

void LogRegisters(const CONTEXT& ctx) {
    Log("hw:   rax=%p rbx=%p rcx=%p rdx=%p rsi=%p rdi=%p rbp=%p rsp=%p",
        reinterpret_cast<void*>(ctx.Rax), reinterpret_cast<void*>(ctx.Rbx),
        reinterpret_cast<void*>(ctx.Rcx), reinterpret_cast<void*>(ctx.Rdx),
        reinterpret_cast<void*>(ctx.Rsi), reinterpret_cast<void*>(ctx.Rdi),
        reinterpret_cast<void*>(ctx.Rbp), reinterpret_cast<void*>(ctx.Rsp));
    Log("hw:   r8=%p r9=%p r10=%p r11=%p r12=%p r13=%p r14=%p r15=%p",
        reinterpret_cast<void*>(ctx.R8), reinterpret_cast<void*>(ctx.R9),
        reinterpret_cast<void*>(ctx.R10), reinterpret_cast<void*>(ctx.R11),
        reinterpret_cast<void*>(ctx.R12), reinterpret_cast<void*>(ctx.R13),
        reinterpret_cast<void*>(ctx.R14), reinterpret_cast<void*>(ctx.R15));
}

// The return addresses above `context`, found with the exe's own unwind data. It starts
// from the code that hit the watch, not from this handler. No C++ objects (SEH).
int Unwind(const CONTEXT& context, uintptr_t* frames, int most) {
    CONTEXT walk = context;
    int count = 0;
    __try {
        while (count < most && walk.Rip) {
            DWORD64 imageBase = 0;
            PRUNTIME_FUNCTION entry = RtlLookupFunctionEntry(walk.Rip, &imageBase, nullptr);
            if (entry) {
                PVOID handlerData = nullptr;
                DWORD64 frame = 0;
                RtlVirtualUnwind(UNW_FLAG_NHANDLER, imageBase, walk.Rip, entry, &walk,
                                 &handlerData, &frame, nullptr);
            } else {  // a leaf: only its return address is on the stack
                walk.Rip = *reinterpret_cast<const DWORD64*>(walk.Rsp);
                walk.Rsp += 8;
            }
            if (walk.Rip) {
                frames[count++] = static_cast<uintptr_t>(walk.Rip);
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return count;
}

// With write=1: every write, its new value, and what led to it.
void LogWrite(const WatchConfig& config, int slot, const CONTEXT& ctx, uintptr_t base,
              size_t size) {
    if (g_writesLeft.fetch_sub(1, std::memory_order_relaxed) <= 0) {
        return;
    }
    const uintptr_t rip = static_cast<uintptr_t>(ctx.Rip);
    uint64_t value = 0;
    SafeRead(config.items[slot].address, &value, config.items[slot].length);
    Log("hw: WRITE slot=%d watch=%p value=0x%llX rip=%p (module+0x%llX, after the write) "
        "thread=%lu",
        slot, reinterpret_cast<void*>(config.items[slot].address),
        static_cast<unsigned long long>(value), reinterpret_cast<void*>(rip),
        static_cast<unsigned long long>(base && rip >= base && rip < base + size ? rip - base
                                                                                 : 0),
        GetCurrentThreadId());
    LogRegisters(ctx);
    uintptr_t frames[kMaxFrames]{};
    const int count = Unwind(ctx, frames, kMaxFrames);
    for (int i = 0; i < count; ++i) {
        const bool game = base && frames[i] >= base && frames[i] < base + size;
        Log("hw:   from[%d] %p%s%llX%s", i, reinterpret_cast<void*>(frames[i]),
            game ? " (module+0x" : " (not the game: 0x",
            static_cast<unsigned long long>(game ? frames[i] - base : frames[i]), ")");
    }
}

// Returns true when the exception belongs to our debug registers, or when a
// watch is active. Never returns false for a data-breakpoint trap: forwarding
// one would end in the unhandled-exception filter and kill the game.
bool HandleHardwareStop(CONTEXT* ctx) {
    const uintptr_t rip = static_cast<uintptr_t>(ctx->Rip);
    const DWORD dr6 = static_cast<DWORD>(ctx->Dr6);
    const bool ours = (dr6 & ((1u << kMaxSlots) - 1)) != 0;
    if (!ours) {
        // A single-step raised by something else. While a watch is installed on
        // this thread, consume it rather than risk an unhandled exception.
        if (!g_hwActive.load(std::memory_order_acquire)) {
            return false;
        }
        if (!g_stepWarned.exchange(true, std::memory_order_relaxed)) {
            Log("hw: single-step without dr6 bits (dr6=0x%08X rip=%p) - the "
                "hardware watch cannot report hits",
                dr6, reinterpret_cast<void*>(rip));
        }
        return true;
    }
    ctx->Dr6 = 0;
    if (!g_hwActive.load(std::memory_order_acquire)) {
        // Disarmed, or between two configurations: swallow the trap.
        return true;
    }

    if (InSelfModule(rip)) {
        // Our own probe reading the watched address; never log or count it.
        return true;
    }
    static thread_local int depth = 0;
    if (depth > 0) {
        return true;
    }

    ++depth;
    const WatchConfig* config = g_config.load(std::memory_order_acquire);
    const DWORD dr7 = static_cast<DWORD>(ctx->Dr7);
    const DWORD threadId = GetCurrentThreadId();
    const uintptr_t base = MainModuleBase();
    const size_t size = MainModuleSize();

    for (int slot = 0; slot < kMaxSlots; ++slot) {
        if ((dr6 & (1u << slot)) == 0) {
            continue;
        }
        g_slotHits[slot].fetch_add(1, std::memory_order_relaxed);
        g_hwHits.fetch_add(1, std::memory_order_relaxed);
        if (!config || slot >= config->count) {
            continue;
        }
        if (config->writeOnly) {
            LogWrite(*config, slot, *ctx, base, size);
            continue;
        }
        if (FindSite(rip, slot) >= 0) {
            continue;
        }
        if (AddSite(rip, slot) < 0) {
            continue;
        }

        char where[64] = {};
        if (base && rip >= base && rip < base + size) {
            std::snprintf(where, sizeof(where), " (module+0x%llX)",
                          static_cast<unsigned long long>(rip - base));
        }
        Log("hw: hit slot=%d watch=%p len=%u expr=\"%s\" rip=%p%s thread=%lu "
            "dr6=0x%08X dr7=0x%08X",
            slot, reinterpret_cast<void*>(config->items[slot].address),
            config->items[slot].length, config->items[slot].label,
            reinterpret_cast<void*>(rip), where, threadId, dr6, dr7);

        if (g_detailLeft[slot].fetch_sub(1, std::memory_order_relaxed) <= 0) {
            continue;
        }
        LogRegisters(*ctx);
        float values[4]{};
        const size_t bytes = ReadableRange(config->items[slot].address, 16) ? 16 : 8;
        uint64_t raw[2]{};
        if (SafeRead(config->items[slot].address, raw, bytes)) {
            const size_t floats = bytes / sizeof(float);
            std::memcpy(values, raw, bytes);
            bool finite = true;
            for (size_t i = 0; i < floats; ++i) {
                if (!(values[i] == values[i]) || values[i] > 1.0e7f ||
                    values[i] < -1.0e7f) {
                    finite = false;
                }
            }
            if (finite && floats >= 4) {
                Log("hw:   mem=%016llX %016llX f=[%.3f %.3f %.3f %.3f]",
                    static_cast<unsigned long long>(raw[0]),
                    static_cast<unsigned long long>(raw[1]), values[0], values[1],
                    values[2], values[3]);
            } else if (finite && floats == 2) {
                Log("hw:   mem=%016llX f=[%.3f %.3f]",
                    static_cast<unsigned long long>(raw[0]), values[0], values[1]);
            } else {
                Log("hw:   mem=%016llX %016llX",
                    static_cast<unsigned long long>(raw[0]),
                    static_cast<unsigned long long>(raw[1]));
            }
        }
    }

    ctx->Dr6 = 0;
    --depth;
    return true;
}

LONG CALLBACK VehHandler(EXCEPTION_POINTERS* info) {
    if (!info || !info->ExceptionRecord || !info->ContextRecord) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    if (info->ExceptionRecord->ExceptionCode == STATUS_SINGLE_STEP) {
        if (g_rearm.load(std::memory_order_relaxed)) {
            const uintptr_t page = g_page.load(std::memory_order_relaxed);
            if (page) {
                DWORD ignored = 0;
                VirtualProtect(reinterpret_cast<void*>(page), 0x1000,
                               PAGE_READWRITE | PAGE_GUARD, &ignored);
            }
            g_rearm.store(false, std::memory_order_relaxed);
            info->ContextRecord->EFlags &= ~0x100;
            return EXCEPTION_CONTINUE_EXECUTION;
        }
        if (HandleHardwareStop(info->ContextRecord)) {
            return EXCEPTION_CONTINUE_EXECUTION;
        }
        return EXCEPTION_CONTINUE_SEARCH;
    }
    if (info->ExceptionRecord->ExceptionCode != STATUS_GUARD_PAGE_VIOLATION) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    if (!g_armed.load(std::memory_order_relaxed)) {
        return EXCEPTION_CONTINUE_SEARCH;
    }

    const uintptr_t rip = static_cast<uintptr_t>(info->ContextRecord->Rip);
    if (g_selfBase && rip >= g_selfBase && rip < g_selfEnd) {
        const uintptr_t page = g_page.load(std::memory_order_relaxed);
        if (page) {
            DWORD ignored = 0;
            VirtualProtect(reinterpret_cast<void*>(page), 0x1000,
                           PAGE_READWRITE | PAGE_GUARD, &ignored);
        }
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    const ULONG_PTR access = info->ExceptionRecord->ExceptionInformation[0];
    const uintptr_t fault = static_cast<uintptr_t>(
        info->ExceptionRecord->ExceptionInformation[1]);
    const DWORD threadId = GetCurrentThreadId();
    const uintptr_t base = MainModuleBase();
    const size_t size = MainModuleSize();

    const char* kind = access == 0 ? "read" : access == 1 ? "write" : "execute";
    if (base && rip >= base && rip < base + size) {
        Log("guard: %s rip=%p (module+0x%llX) fault=%p thread=%lu", kind,
            reinterpret_cast<void*>(rip),
            static_cast<unsigned long long>(rip - base),
            reinterpret_cast<void*>(fault), threadId);
    } else {
        Log("guard: %s rip=%p fault=%p thread=%lu", kind, reinterpret_cast<void*>(rip),
            reinterpret_cast<void*>(fault), threadId);
    }

    const CONTEXT* ctx = info->ContextRecord;
    Log("guard: rax=%p rbx=%p rcx=%p rdx=%p rsi=%p rdi=%p rbp=%p rsp=%p",
        reinterpret_cast<void*>(ctx->Rax), reinterpret_cast<void*>(ctx->Rbx),
        reinterpret_cast<void*>(ctx->Rcx), reinterpret_cast<void*>(ctx->Rdx),
        reinterpret_cast<void*>(ctx->Rsi), reinterpret_cast<void*>(ctx->Rdi),
        reinterpret_cast<void*>(ctx->Rbp), reinterpret_cast<void*>(ctx->Rsp));
    Log("guard: r8=%p r9=%p r10=%p r11=%p r12=%p r13=%p r14=%p r15=%p",
        reinterpret_cast<void*>(ctx->R8), reinterpret_cast<void*>(ctx->R9),
        reinterpret_cast<void*>(ctx->R10), reinterpret_cast<void*>(ctx->R11),
        reinterpret_cast<void*>(ctx->R12), reinterpret_cast<void*>(ctx->R13),
        reinterpret_cast<void*>(ctx->R14), reinterpret_cast<void*>(ctx->R15));

    // Call stack (best effort; the VEH context may not unwind perfectly).
    using PFN_CaptureStackBackTrace = USHORT(WINAPI*)(ULONG, ULONG, PVOID*, PULONG);
    static PFN_CaptureStackBackTrace capture = []() -> PFN_CaptureStackBackTrace {
        HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
        return ntdll ? reinterpret_cast<PFN_CaptureStackBackTrace>(
                           GetProcAddress(ntdll, "RtlCaptureStackBackTrace"))
                     : nullptr;
    }();
    if (capture) {
        void* frames[20]{};
        const USHORT count = capture(0, 20, frames, nullptr);
        for (USHORT i = 0; i < count; ++i) {
            const uintptr_t frame = reinterpret_cast<uintptr_t>(frames[i]);
            if (base && frame >= base && frame < base + size) {
                Log("guard: frame[%u]=%p (module+0x%llX)", i, frames[i],
                    static_cast<unsigned long long>(frame - base));
            } else {
                Log("guard: frame[%u]=%p", i, frames[i]);
            }
        }
    }

    // After the first write, single-step and re-arm so the next access (the
    // renderer read) is captured instead of being lost behind the write.
    if (access == 1 && !g_seenWrite.exchange(true, std::memory_order_relaxed)) {
        const uintptr_t page = g_page.load(std::memory_order_relaxed);
        const DWORD old = g_oldProtect.load(std::memory_order_relaxed);
        if (page) {
            DWORD ignored = 0;
            VirtualProtect(reinterpret_cast<void*>(page), 0x1000, old, &ignored);
        }
        g_rearm.store(true, std::memory_order_relaxed);
        info->ContextRecord->EFlags |= 0x100;
        return EXCEPTION_CONTINUE_EXECUTION;
    }

    // Disarm: remove the guard so the faulting instruction can proceed.
    const uintptr_t page = g_page.load(std::memory_order_relaxed);
    const DWORD old = g_oldProtect.load(std::memory_order_relaxed);
    if (page) {
        DWORD ignored = 0;
        VirtualProtect(reinterpret_cast<void*>(page), 0x1000, old, &ignored);
    }
    g_armed.store(false, std::memory_order_relaxed);
    ++g_hits;
    return EXCEPTION_CONTINUE_EXECUTION;
}

// -------------------------------------------------------- trigger parsing

struct EvalContext {
    uintptr_t rbx = 0;
};

bool ParseExpression(const char*& cursor, const EvalContext& context, uintptr_t& out,
                     std::string& error);

bool ParseTerm(const char*& cursor, const EvalContext& context, uintptr_t& out,
               std::string& error) {
    while (*cursor == ' ' || *cursor == '\t') {
        ++cursor;
    }
    if (*cursor == '[') {
        ++cursor;
        uintptr_t inner = 0;
        if (!ParseExpression(cursor, context, inner, error)) {
            return false;
        }
        while (*cursor == ' ' || *cursor == '\t') {
            ++cursor;
        }
        if (*cursor != ']') {
            error = "missing ']'";
            return false;
        }
        ++cursor;
        uint64_t value = 0;
        if (!ReadQword(inner, value)) {
            char buffer[112];
            std::snprintf(buffer, sizeof(buffer),
                          "no readable qword at 0x%llX (VirtualQuery)",
                          static_cast<unsigned long long>(inner));
            error = buffer;
            return false;
        }
        out = static_cast<uintptr_t>(value);
        return true;
    }
    if (*cursor == '(') {
        ++cursor;
        if (!ParseExpression(cursor, context, out, error)) {
            return false;
        }
        while (*cursor == ' ' || *cursor == '\t') {
            ++cursor;
        }
        if (*cursor != ')') {
            error = "missing ')'";
            return false;
        }
        ++cursor;
        return true;
    }
    if (std::strncmp(cursor, "rbx", 3) == 0 &&
        !(std::isalnum(static_cast<unsigned char>(cursor[3])) || cursor[3] == '_')) {
        cursor += 3;
        if (!context.rbx) {
            error = "rbx is not set (add 'rbx=caller' or 'rbx=0x...')";
            return false;
        }
        out = context.rbx;
        return true;
    }
    char* end = nullptr;
    const unsigned long long value = std::strtoull(cursor, &end, 16);
    if (end == cursor) {
        error = "expected a hex number, 'rbx' or '['";
        return false;
    }
    cursor = end;
    out = static_cast<uintptr_t>(value);
    return true;
}

bool ParseExpression(const char*& cursor, const EvalContext& context, uintptr_t& out,
                     std::string& error) {
    if (!ParseTerm(cursor, context, out, error)) {
        return false;
    }
    for (;;) {
        const char* save = cursor;
        while (*cursor == ' ' || *cursor == '\t') {
            ++cursor;
        }
        if (*cursor != '+' && *cursor != '-') {
            cursor = save;
            return true;
        }
        const char operation = *cursor++;
        uintptr_t rhs = 0;
        if (!ParseTerm(cursor, context, rhs, error)) {
            return false;
        }
        out = operation == '+' ? out + rhs : out - rhs;
    }
}

bool ParseSpecLine(const std::string& line, WatchSpec& spec, std::string& error) {
    std::string text = line;
    uint32_t length = 8;
    const auto colon = text.find_last_of(':');
    if (colon != std::string::npos) {
        const std::string suffix = text.substr(colon + 1);
        char* end = nullptr;
        const unsigned long value = std::strtoul(suffix.c_str(), &end, 10);
        if (end == suffix.c_str() || *end != '\0' || value == 0 || value > 32) {
            error = "bad length after ':' (1..32)";
            return false;
        }
        length = static_cast<uint32_t>(value);
        text.resize(colon);
    }
    const auto first = text.find_first_not_of(" \t");
    if (first == std::string::npos) {
        error = "empty expression";
        return false;
    }
    const auto last = text.find_last_not_of(" \t");
    spec.expression = text.substr(first, last - first + 1);
    spec.length = length;
    return true;
}

uintptr_t ResolveRbx(const std::string& spec) {
    if (spec.empty()) {
        return 0;
    }
    if (spec == "caller" || spec == "prev") {
        return sites::LatestCameraCaller(spec == "caller" ? 0 : 1, 3000);
    }
    char* end = nullptr;
    const unsigned long long value = std::strtoull(spec.c_str(), &end, 16);
    if (end == spec.c_str() || *end != '\0') {
        return 0;
    }
    return static_cast<uintptr_t>(value);
}

std::vector<std::string> SplitLines(const std::string& text) {
    std::vector<std::string> lines;
    std::string line;
    for (char character : text) {
        if (character == '\n') {
            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }
            lines.push_back(line);
            line.clear();
        } else {
            line.push_back(character);
        }
    }
    if (!line.empty()) {
        if (line.back() == '\r') {
            line.pop_back();
        }
        lines.push_back(line);
    }
    return lines;
}

// Splits a requested range into 1/2/4/8-byte aligned debug slots.
int ResolveSpecs(const std::vector<WatchSpec>& specs, uintptr_t rbx,
                 std::vector<Slot>& slots, bool verbose) {
    EvalContext context{rbx};
    slots.clear();
    int skipped = 0;
    for (const WatchSpec& spec : specs) {
        const char* cursor = spec.expression.c_str();
        uintptr_t address = 0;
        std::string error;
        if (!ParseExpression(cursor, context, address, error)) {
            ++skipped;
            if (verbose) {
                Log("hw: skip \"%s\": %s", spec.expression.c_str(), error.c_str());
            }
            continue;
        }
        if (!ReadableRange(address, std::min<uint32_t>(spec.length, 8))) {
            ++skipped;
            if (verbose) {
                Log("hw: skip \"%s\": 0x%llX is not readable", spec.expression.c_str(),
                    static_cast<unsigned long long>(address));
            }
            continue;
        }
        for (uint32_t offset = 0; offset < spec.length; offset += 8) {
            const uint32_t remaining = spec.length - offset;
            const uint32_t chunk = remaining >= 8 ? 8
                                   : remaining >= 5 ? 8
                                   : remaining >= 3 ? 4
                                   : remaining == 2 ? 2
                                                    : 1;
            const uintptr_t chunkAddress =
                (address + offset) & ~static_cast<uintptr_t>(chunk - 1);
            if (!ReadableRange(chunkAddress, chunk)) {
                ++skipped;
                if (verbose) {
                    Log("hw: skip \"%s\"+0x%X: 0x%llX is not readable",
                        spec.expression.c_str(), offset,
                        static_cast<unsigned long long>(chunkAddress));
                }
                continue;
            }
            bool overlaps = false;
            for (const Slot& existing : slots) {
                if (chunkAddress < existing.address + existing.length &&
                    existing.address < chunkAddress + chunk) {
                    overlaps = true;
                    break;
                }
            }
            if (overlaps) {
                ++skipped;
                if (verbose) {
                    Log("hw: skip \"%s\": overlaps an earlier slot",
                        spec.expression.c_str());
                }
                continue;
            }
            if (static_cast<int>(slots.size()) >= kMaxSlots) {
                ++skipped;
                if (verbose) {
                    Log("hw: skip \"%s\": all %d debug registers in use",
                        spec.expression.c_str(), kMaxSlots);
                }
                continue;
            }
            Slot slot;
            slot.address = chunkAddress;
            slot.length = chunk;
            slot.label.assign(spec.expression);
            if (offset) {
                slot.label += "+" + std::to_string(offset);
            }
            slots.push_back(slot);
        }
    }
    return skipped;
}

bool SameSlots(const std::vector<Slot>& left, const std::vector<Slot>& right) {
    if (left.size() != right.size()) {
        return false;
    }
    for (size_t i = 0; i < left.size(); ++i) {
        if (left[i].address != right[i].address || left[i].length != right[i].length) {
            return false;
        }
    }
    return true;
}

// ------------------------------------------------------- thread plumbing

void SetThreadHardware(DWORD threadId, const WatchConfig* config) {
    if (threadId == GetCurrentThreadId()) {
        return;
    }
    HANDLE thread = OpenThread(
        THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_SET_CONTEXT, FALSE, threadId);
    if (!thread) {
        g_threadFailures.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    SuspendThread(thread);
    CONTEXT context{};
    context.ContextFlags = CONTEXT_DEBUG_REGISTERS;
    if (GetThreadContext(thread, &context)) {
        if (config) {
            const DWORD previous = static_cast<DWORD>(context.Dr7);
            if (previous && previous != config->dr7 &&
                !g_dr7Warned.exchange(true, std::memory_order_relaxed)) {
                Log("hw: thread %lu already had dr7=0x%08X (now 0x%08X)", threadId,
                    previous, config->dr7);
            }
            context.Dr0 = config->count > 0 ? config->items[0].address : 0;
            context.Dr1 = config->count > 1 ? config->items[1].address : 0;
            context.Dr2 = config->count > 2 ? config->items[2].address : 0;
            context.Dr3 = config->count > 3 ? config->items[3].address : 0;
            context.Dr7 = config->dr7;
        } else {
            context.Dr0 = 0;
            context.Dr1 = 0;
            context.Dr2 = 0;
            context.Dr3 = 0;
            context.Dr7 = 0;
        }
        context.Dr6 = 0;
        SetThreadContext(thread, &context);
    }
    ResumeThread(thread);
    CloseHandle(thread);
}

int ApplyToThreads(const WatchConfig* config, bool all) {
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snapshot == INVALID_HANDLE_VALUE) {
        Log("hw: thread snapshot failed (err=%lu)", GetLastError());
        return 0;
    }
    THREADENTRY32 entry{};
    entry.dwSize = sizeof(entry);
    const DWORD processId = GetCurrentProcessId();
    int count = 0;
    if (Thread32First(snapshot, &entry)) {
        do {
            entry.dwSize = sizeof(entry);
            if (entry.th32OwnerProcessID != processId) {
                continue;
            }
            if (!all &&
                std::find(g_instrumented.begin(), g_instrumented.end(),
                          entry.th32ThreadID) != g_instrumented.end()) {
                continue;
            }
            SetThreadHardware(entry.th32ThreadID, config);
            g_instrumented.push_back(entry.th32ThreadID);
            ++count;
        } while (Thread32Next(snapshot, &entry));
    }
    CloseHandle(snapshot);
    if (g_instrumented.size() > 8192) {
        // Thread ids are reused; a full rescan is cheaper than a growing list.
        g_instrumented.clear();
    }
    return count;
}

void ResetSites() {
    g_siteCount.store(0, std::memory_order_release);
    for (HitSite& site : g_sites) {
        site.rip.store(0, std::memory_order_relaxed);
        site.slot.store(-1, std::memory_order_relaxed);
    }
    for (std::atomic<uint64_t>& hits : g_slotHits) {
        hits.store(0, std::memory_order_relaxed);
    }
    g_hwHits.store(0, std::memory_order_relaxed);
}

void ArmSlots(const std::vector<Slot>& slots, bool fresh) {
    if (slots.empty()) {
        return;
    }
    auto* config = new WatchConfig();
    config->count = static_cast<int>(slots.size());
    for (int i = 0; i < config->count; ++i) {
        config->items[i].address = slots[i].address;
        config->items[i].length = slots[i].length;
        std::snprintf(config->items[i].label, sizeof(config->items[i].label), "%s",
                      slots[i].label.c_str());
    }
    config->writeOnly = g_writeOnly;
    config->dr7 = Dr7For(*config);

    g_hwActive.store(false, std::memory_order_release);
    g_config.store(config, std::memory_order_release);
    if (fresh) {
        ResetSites();
    }
    for (int i = 0; i < kMaxSlots; ++i) {
        g_detailLeft[i].store(kDetailPerSlot, std::memory_order_relaxed);
    }
    g_instrumented.clear();
    g_threadFailures.store(0, std::memory_order_relaxed);
    const int threads = ApplyToThreads(config, true);
    g_hwActive.store(true, std::memory_order_release);

    Log("hw: armed %d slot(s) dr7=0x%08X on %d thread(s)", config->count,
        config->dr7, threads);
    for (int i = 0; i < config->count; ++i) {
        uint64_t value = 0;
        const bool readable = ReadQword(config->items[i].address, value);
        Log("hw:   slot%d watch=%p len=%u expr=\"%s\" mem=%s0x%016llX", i,
            reinterpret_cast<void*>(config->items[i].address),
            config->items[i].length, config->items[i].label,
            readable ? "" : "(unreadable) ",
            static_cast<unsigned long long>(value));
    }
}

// clearThreads == false is used from DllMain (process detach): suspending the
// other threads there can deadlock on the loader lock, and the debug registers
// die with the process anyway.
void DisarmWatch(const char* reason, bool clearThreads = true) {
    if (!g_hwActive.exchange(false, std::memory_order_acq_rel)) {
        Log("hw: not armed (%s)", reason);
        return;
    }
    if (clearThreads) {
        HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
        if (snapshot != INVALID_HANDLE_VALUE) {
            THREADENTRY32 entry{};
            entry.dwSize = sizeof(entry);
            const DWORD processId = GetCurrentProcessId();
            if (Thread32First(snapshot, &entry)) {
                do {
                    entry.dwSize = sizeof(entry);
                    if (entry.th32OwnerProcessID == processId) {
                        SetThreadHardware(entry.th32ThreadID, nullptr);
                    }
                } while (Thread32Next(snapshot, &entry));
            }
            CloseHandle(snapshot);
        }
    }
    g_instrumented.clear();
    Log("hw: disarmed (%s) after %llu hit(s) slot0=%llu slot1=%llu slot2=%llu "
        "slot3=%llu sites=%d",
        reason, static_cast<unsigned long long>(g_hwHits.load()),
        static_cast<unsigned long long>(g_slotHits[0].load()),
        static_cast<unsigned long long>(g_slotHits[1].load()),
        static_cast<unsigned long long>(g_slotHits[2].load()),
        static_cast<unsigned long long>(g_slotHits[3].load()),
        g_siteCount.load());
}

void LogWatchStatus() {
    if (!g_hwActive.load(std::memory_order_acquire)) {
        return;
    }
    Log("hw: status hits=%llu slot0=%llu slot1=%llu slot2=%llu slot3=%llu "
        "sites=%d threads=%zu refused=%llu",
        static_cast<unsigned long long>(g_hwHits.load()),
        static_cast<unsigned long long>(g_slotHits[0].load()),
        static_cast<unsigned long long>(g_slotHits[1].load()),
        static_cast<unsigned long long>(g_slotHits[2].load()),
        static_cast<unsigned long long>(g_slotHits[3].load()), g_siteCount.load(),
        g_instrumented.size(),
        static_cast<unsigned long long>(g_threadFailures.load()));
}

bool ArmFromTrigger(const std::wstring& path) {
    std::ifstream file(path);
    if (!file) {
        Log("hw: cannot read %ls", path.c_str());
        return false;
    }
    std::string text((std::istreambuf_iterator<char>(file)),
                     std::istreambuf_iterator<char>());

    std::vector<WatchSpec> specs;
    std::string rbxSpec;
    bool follow = false;
    bool writeOnly = false;
    for (std::string line : SplitLines(text)) {
        const auto hash = line.find('#');
        if (hash != std::string::npos) {
            line.resize(hash);
        }
        const auto first = line.find_first_not_of(" \t\r\n");
        if (first == std::string::npos) {
            continue;
        }
        const auto last = line.find_last_not_of(" \t\r\n");
        line = line.substr(first, last - first + 1);

        const auto equals = line.find('=');
        if (equals != std::string::npos) {
            std::string key = line.substr(0, equals);
            std::string value = line.substr(equals + 1);
            const auto keyFirst = key.find_first_not_of(" \t");
            const auto keyLast = key.find_last_not_of(" \t");
            key = keyFirst == std::string::npos
                      ? ""
                      : key.substr(keyFirst, keyLast - keyFirst + 1);
            const auto valueFirst = value.find_first_not_of(" \t");
            const auto valueLast = value.find_last_not_of(" \t");
            value = valueFirst == std::string::npos
                        ? ""
                        : value.substr(valueFirst, valueLast - valueFirst + 1);
            if (key == "rbx") {
                rbxSpec = value;
            } else if (key == "follow") {
                follow = value == "1" || value == "on" || value == "true";
            } else if (key == "write") {
                writeOnly = value == "1" || value == "on" || value == "true";
            } else {
                Log("hw: unknown option \"%s\"", key.c_str());
            }
            continue;
        }

        WatchSpec spec;
        std::string error;
        if (!ParseSpecLine(line, spec, error)) {
            Log("hw: bad line \"%s\": %s", line.c_str(), error.c_str());
            continue;
        }
        specs.push_back(spec);
    }

    if (specs.empty()) {
        Log("hw: %ls has no watch addresses", path.c_str());
        return false;
    }

    const uintptr_t rbx = ResolveRbx(rbxSpec);
    if (!rbxSpec.empty() && !rbx) {
        Log("hw: cannot resolve rbx=%s (camera caller not seen yet?)", rbxSpec.c_str());
        return false;
    }
    if (!rbxSpec.empty()) {
        Log("hw: rbx=%s -> %p", rbxSpec.c_str(), reinterpret_cast<void*>(rbx));
    }

    std::vector<Slot> slots;
    const int skipped = ResolveSpecs(specs, rbx, slots, true);
    if (slots.empty()) {
        Log("hw: no mapped watch address (%d skipped)", skipped);
        return false;
    }

    g_specs = specs;
    g_rbxSpec = rbxSpec;
    g_follow = follow;
    g_writeOnly = writeOnly;
    g_writesLeft.store(kMaxWrites, std::memory_order_relaxed);
    ArmSlots(slots, true);
    g_currentSlots = slots;
    g_lastArmTick = GetTickCount64();
    Log("hw: follow=%s write=%s; create hw.stop to disarm", follow ? "on" : "off",
        writeOnly ? "on" : "off");
    return true;
}

// Re-resolve the trigger expressions while armed and re-arm when a pointer
// moves (the game double-buffers the camera objects).
void FollowTick() {
    if (!g_follow || g_specs.empty() || !g_hwActive.load(std::memory_order_acquire)) {
        return;
    }
    const uintptr_t rbx = ResolveRbx(g_rbxSpec);
    if (!rbx) {
        return;
    }
    std::vector<Slot> slots;
    if (ResolveSpecs(g_specs, rbx, slots, false) > 0 || slots.empty()) {
        return;
    }
    if (SameSlots(slots, g_currentSlots)) {
        return;
    }
    if (GetTickCount64() - g_lastArmTick < 1000) {
        return;
    }
    Log("hw: follow: pointers moved (rbx=%p), re-arming", reinterpret_cast<void*>(rbx));
    ArmSlots(slots, false);
    g_currentSlots = slots;
    g_lastArmTick = GetTickCount64();
}

// --------------------------------------------------------------- page arm

bool ReadTrigger(const std::wstring& path, uintptr_t& address) {
    std::ifstream file(path);
    if (!file) {
        return false;
    }
    std::string text;
    std::getline(file, text);
    if (text.empty()) {
        return false;
    }
    char* end = nullptr;
    const unsigned long long value = std::strtoull(text.c_str(), &end, 0);
    if (!value) {
        return false;
    }
    address = static_cast<uintptr_t>(value);
    return true;
}

void Arm(uintptr_t address) {
    if (g_armed.load(std::memory_order_relaxed)) {
        Log("guard: already armed; ignoring new address");
        return;
    }
    g_seenWrite.store(false, std::memory_order_relaxed);
    const uintptr_t page = PageOf(address);
    DWORD old = 0;
    if (!VirtualProtect(reinterpret_cast<void*>(page), 0x1000,
                        PAGE_READWRITE | PAGE_GUARD, &old)) {
        Log("guard: VirtualProtect failed at %p (err=%lu)", reinterpret_cast<void*>(page),
            GetLastError());
        return;
    }
    g_page.store(page, std::memory_order_relaxed);
    g_oldProtect.store(old, std::memory_order_relaxed);
    g_armed.store(true, std::memory_order_relaxed);
    Log("guard: armed at page %p (address %p, oldProtect=0x%X)",
        reinterpret_cast<void*>(page), reinterpret_cast<void*>(address), old);
}

void ThreadMain() {
    const std::wstring trigger = g_dir + L"guard.trigger";
    const std::wstring hardwareTrigger = g_dir + L"hw.trigger";
    const std::wstring hardwareStop = g_dir + L"hw.stop";
    int tick = 0;
    while (g_running.load(std::memory_order_relaxed)) {
        Sleep(100);
        if (!g_running.load(std::memory_order_relaxed)) {
            break;
        }
        ++tick;

        if (GetFileAttributesW(hardwareStop.c_str()) != INVALID_FILE_ATTRIBUTES) {
            DeleteFileW(hardwareStop.c_str());
            DisarmWatch("hw.stop");
        }
        if (GetFileAttributesW(hardwareTrigger.c_str()) != INVALID_FILE_ATTRIBUTES) {
            ArmFromTrigger(hardwareTrigger);
            DeleteFileW(hardwareTrigger.c_str());
        }
        if (tick % 5 == 0 && g_hwActive.load(std::memory_order_acquire)) {
            ApplyToThreads(g_config.load(std::memory_order_acquire), false);
            FollowTick();
        }
        if (tick % 50 == 0) {
            LogWatchStatus();
        }
        if (GetFileAttributesW(trigger.c_str()) == INVALID_FILE_ATTRIBUTES) {
            continue;
        }
        uintptr_t address = 0;
        if (ReadTrigger(trigger, address)) {
            Arm(address);
        }
        DeleteFileW(trigger.c_str());
    }
}

}  // namespace

void Start(const std::wstring& moduleDir) {
    if (g_running.exchange(true)) {
        return;
    }
    HMODULE self = GetModuleHandleW(L"tsushimavr.asi");
    if (self) {
        g_selfBase = reinterpret_cast<uintptr_t>(self);
        auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(self);
        auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(reinterpret_cast<uint8_t*>(self) +
                                                       dos->e_lfanew);
        g_selfEnd = g_selfBase + nt->OptionalHeader.SizeOfImage;
    }
    g_dir = moduleDir;
    g_veh = AddVectoredExceptionHandler(1, &VehHandler);
    if (!g_veh) {
        Log("guard: AddVectoredExceptionHandler failed (err=%lu)", GetLastError());
    }
    g_thread = std::thread(ThreadMain);
    Log("guard: watching for guard.trigger / hw.trigger in %ls", moduleDir.c_str());
}

void Stop() {
    if (!g_running.exchange(false)) {
        return;
    }
    if (g_thread.joinable()) {
        g_thread.join();
    }
    DisarmWatch("shutdown", false);
    if (g_veh) {
        RemoveVectoredExceptionHandler(g_veh);
        g_veh = nullptr;
    }
    Log("guard: stopped (%llu hits)", static_cast<unsigned long long>(g_hits.load()));
}

}  // namespace tsv::guard
