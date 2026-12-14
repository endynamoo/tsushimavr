#include "game/InstructionHook.h"
#include "core/PerfHook.h"  // perf/game-thread

#include <windows.h>

#include <atomic>
#include <cstring>
#include <mutex>

#include <safetyhook.hpp>

#include "common/Log.h"

namespace tsv::instrhook {
namespace {

std::mutex g_mutex;
int g_checked = 0;  // g_mutex: 0 not yet, 1 as expected, -1 not
bool g_started = false;
safetyhook::MidHook g_hook;
std::atomic<bool> g_hooked{false};
std::atomic<Filter> g_filter{nullptr};

bool Check(uintptr_t base) {
    __try {
        return std::memcmp(reinterpret_cast<const void*>(base + kSetInstructionAt), kSetInstruction,
                           sizeof(kSetInstruction)) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

uintptr_t Brain(uintptr_t holder) {
    if (holder < 0x10000) return 0;
    __try {
        return *reinterpret_cast<const uintptr_t*>(holder + kHolderBrain);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

// At SetInstruction's start: the filter's instruction in edx.
void OnSetInstruction(SafetyHookContext& ctx) {
    const Filter filter = g_filter.load(std::memory_order_acquire);
    if (!filter) return;
    const int32_t told = static_cast<int32_t>(ctx.rdx);
    const uintptr_t brain = Brain(ctx.rcx);
    if (!brain) return;
    const int32_t now = filter(brain, told);
    if (now != told) ctx.rdx = (ctx.rdx & ~0xFFFFFFFFull) | static_cast<uint32_t>(now);
}

// Under g_mutex.
bool CheckedLocked(uintptr_t base) {
    if (!g_checked) g_checked = base && Check(base) ? 1 : -1;
    return g_checked > 0;
}

}  // namespace

bool CodeAsExpected(uintptr_t base) {
    std::lock_guard lock(g_mutex);
    return CheckedLocked(base);
}

void Start(bool safeMode) {
    std::lock_guard lock(g_mutex);
    if (g_started) return;
    g_started = true;
    const uintptr_t base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    const bool expected = CheckedLocked(base);
    if (safeMode) {
        Log("instruction hook: safe mode: SetInstruction (+0x%llX) not hooked (the training yard's dummies "
            "cannot be held)",
            static_cast<unsigned long long>(kSetInstructionAt));
        return;
    }
    if (!expected) {
        Log("instruction hook: SetInstruction (+0x%llX) is not as expected: not hooked (the training yard's "
            "dummies cannot be held; more attackers sees the same answer)",
            static_cast<unsigned long long>(kSetInstructionAt));
        return;
    }
    g_hook = safetyhook::create_mid(reinterpret_cast<void*>(base + kSetInstructionAt), TSV_PERF_MID(OnSetInstruction, "InstructionHook: OnSetInstruction"));
    g_hooked.store(static_cast<bool>(g_hook), std::memory_order_release);
    Log("instruction hook: SetInstruction (+0x%llX) checked as expected and %s at the mod's start (one owner: "
        "the training yard's hold uses it, more attackers reads the kept check)",
        static_cast<unsigned long long>(kSetInstructionAt), g_hook ? "hooked" : "the hook FAILED");
}

void SetFilter(Filter filter) { g_filter.store(filter, std::memory_order_release); }

bool Hooked() { return g_hooked.load(std::memory_order_acquire); }

void Remove() {
    std::lock_guard lock(g_mutex);
    g_filter.store(nullptr, std::memory_order_release);
    g_hooked.store(false, std::memory_order_release);
    g_hook = {};
}

}  // namespace tsv::instrhook
