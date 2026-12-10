// safetyhook's mid hooks installed on code that other threads are running (the vendored
// externals/safetyhook, patched 2026-12-09). Upstream wrote the jump to the stub first and
// stored the stub's return address (the trampoline) after: a thread that ran the hooked code
// in between returned to address 0. Bout 264 (2026-12-09) crashed so ~3 s after start, while
// MoreEnemies.cpp hooked code the title world's load was running (execute at 0, a broken
// stack, so no dump of ours). Here threads run each target in a loop while it is hooked; a
// jump to 0 is caught by a vectored handler and fails the test.
//
//   build\bin\mid_hook_race_selftest.exe

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <thread>
#include <utility>
#include <vector>

#include "safetyhook.hpp"

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL %s\n", name);
    }
}

volatile int g_sink = 0;
std::atomic<long long> g_hits{0};
std::atomic<long long> g_calls{0};

// Targets with a few instructions each (two of them RIP-relative, which the trampoline moves).
template <int N>
__declspec(noinline) void Target() {
    g_sink = g_sink + N;
    g_sink = g_sink ^ (N * 7 + 1);
}

using Fn = void (*)();

template <int... N>
std::vector<Fn> Table(std::integer_sequence<int, N...>) {
    return {&Target<N>...};
}

constexpr int kTargets = 160;
constexpr int kThreads = 4;

void OnHit(safetyhook::Context&) {
    g_hits.fetch_add(1, std::memory_order_relaxed);
}

// A thread that jumped to address 0 (or just past it): report and end the test, failed.
LONG CALLBACK AtZero(EXCEPTION_POINTERS* pointers) {
    const auto& record = *pointers->ExceptionRecord;
    const auto at = reinterpret_cast<uintptr_t>(record.ExceptionAddress);
    if (record.ExceptionCode == EXCEPTION_ACCESS_VIOLATION && at < 0x10000) {
        std::printf("FAIL a thread ran the hooked code before the stub knew where to go back "
                    "(executed at 0x%llx)\n",
                    static_cast<unsigned long long>(at));
        std::fflush(stdout);
        TerminateProcess(GetCurrentProcess(), 1);
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

}  // namespace

int main() {
    AddVectoredExceptionHandler(1, &AtZero);
    const std::vector<Fn> targets = Table(std::make_integer_sequence<int, kTargets>{});

    std::atomic<int> current{0};
    std::atomic<bool> stop{false};
    std::vector<std::thread> threads;
    for (int t = 0; t < kThreads; ++t) {
        threads.emplace_back([&] {
            while (!stop.load(std::memory_order_relaxed)) {
                targets[current.load(std::memory_order_relaxed)]();
                g_calls.fetch_add(1, std::memory_order_relaxed);
            }
        });
    }

    std::vector<safetyhook::MidHook> hooks;
    hooks.reserve(kTargets);
    int made = 0;
    for (int i = 0; i < kTargets; ++i) {
        current.store(i);
        Sleep(0);  // let the threads be in this target when it is hooked
        auto hook = safetyhook::MidHook::create(reinterpret_cast<void*>(targets[i]), &OnHit);
        if (hook) {
            ++made;
            hooks.push_back(std::move(*hook));
        }
    }
    // Every hook runs its destination and goes back into the target.
    const long long before = g_hits.load();
    for (int i = 0; i < kTargets; ++i) {
        current.store(i);
        Sleep(0);
    }
    stop.store(true);
    for (auto& thread : threads) {
        thread.join();
    }
    for (const Fn target : targets) {
        target();
    }

    Check("every target hooked", made == kTargets);
    Check("the hooked targets ran the destination", g_hits.load() > before);
    Check("the threads ran the targets", g_calls.load() > 0);
    long long direct = g_hits.load();
    targets[0]();
    Check("a hooked target runs the destination once a call", g_hits.load() == direct + 1);

    hooks.clear();  // unhooked: no thread runs them now
    direct = g_hits.load();
    targets[0]();
    Check("an unhooked target runs no destination", g_hits.load() == direct);

    std::printf("mid_hook_race_selftest: %d checks, %d failures (%d hooks made under %d "
                "threads, %lld calls)\n",
                g_checks, g_failures, made, kThreads, g_calls.load());
    return g_failures == 0 ? 0 : 1;
}
