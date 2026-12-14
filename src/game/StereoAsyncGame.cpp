// Native stereo's eyes in parallel (StereoAsync.h, docs/NATIVE-STEREO.md B13-async):
//   jobs_help=0|right|1   step 46's wait runs the render's queued jobs on the game's thread
//   gather_log=1          step 42 (renderables) timed by its parts, each eye (read at start)

#include "game/StereoAsyncGame.h"

#include <windows.h>

#include <array>
#include <atomic>
#include <cstdio>
#include <mutex>
#include <utility>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "game/SyncStereoGame.h"

namespace tsv::syncstereo::nsasync {
namespace {

using TryPopFn = void*(__fastcall*)(int queue, void** batch, void* only);
using RunEntryFn = void(__fastcall*)(void* entry, void* batch);

uintptr_t g_base = 0;
TryPopFn g_tryPop = nullptr;
RunEntryFn g_runEntry = nullptr;
safetyhook::MidHook g_waitHook;
safetyhook::MidHook g_markHooks[kMarkCount];
bool g_helpHooked = false;
int g_marksHooked = 0;
double g_ticksPerMs = 0.0;

std::atomic<DWORD> g_gameThread{0};
std::atomic<uint8_t> g_help{static_cast<uint8_t>(Help::None)};
std::mutex g_wordsLock;
bool g_applied = false;
Help g_lastHelp = Help::None;

// The game's thread only (the hooks check it), read by Log10s on the same thread.
HelpWindow g_helpWin[2];  // 0 the left render (the tick's own), 1 the second render
GatherClock g_gather[2];
thread_local bool t_inHelp = false;
uint64_t g_lastLog = 0;

int64_t Now() {
    LARGE_INTEGER t{};
    QueryPerformanceCounter(&t);
    return t.QuadPart;
}

double Ms(int64_t ticks) { return g_ticksPerMs > 0.0 ? static_cast<double>(ticks) / g_ticksPerMs : 0.0; }

bool OnGameThread() {
    const DWORD game = g_gameThread.load(std::memory_order_relaxed);
    return game != 0 && game == GetCurrentThreadId();
}

// Step 46's entry (+0x4DBAA0, rcx = the scheduler). The game's own wait runs after this returns.
void OnWaitJobs(SafetyHookContext& ctx) {
    const Help h = static_cast<Help>(g_help.load(std::memory_order_relaxed));
    if (h == Help::None || t_inHelp || !g_tryPop || !g_runEntry) return;
    if (ctx.rcx != g_base + kScheduler || !OnGameThread()) return;
    const bool second = InSecondRender();
    if (!HelpsNow(h, second)) return;
    HelpWindow& w = g_helpWin[second ? 1 : 0];
    auto* made = reinterpret_cast<volatile uint32_t*>(ctx.rcx + kJobsMade);
    auto* done = reinterpret_cast<volatile uint32_t*>(ctx.rcx + kJobsDone);
    if (*made == *done) {
        ++w.alreadyDone;
        return;
    }
    ++w.waits;
    t_inHelp = true;
    int taken = 0;
    int64_t helped = 0;
    while (TakeAnother(*made, *done, taken, Ms(helped))) {
        void* batch = nullptr;
        void* entry = g_tryPop(static_cast<int>(kRenderQueue), &batch, nullptr);
        if (!entry || !batch) break;  // the queue is empty: every job left is on a worker
        const int64_t t0 = Now();
        g_runEntry(entry, batch);
        const int64_t t = Now() - t0;
        helped += t;
        if (t > w.worstJob) w.worstJob = t;
        ++taken;
    }
    t_inHelp = false;
    if (taken) ++w.helped;
    if (*made != *done && (taken >= kHelpMostJobs || Ms(helped) >= kHelpMostMs)) ++w.bounded;
    w.jobs += static_cast<uint64_t>(taken);
    w.ticks += helped;
}

uintptr_t MarkReg(const SafetyHookContext& ctx, uint8_t reg) {
    return reg == 6 ? ctx.rsi : reg == 14 ? ctx.r14 : ctx.rcx;
}

template <int I>
void OnMark(SafetyHookContext& ctx) {
    if (!OnGameThread()) return;
    const Mark& m = kMarks[I];
    uint32_t key = kPartKey + static_cast<uint32_t>(I);
    if (m.kind == MarkKind::Module) {
        key = 0;
        const uintptr_t module = MarkReg(ctx, m.reg);
        uintptr_t vtable = 0;
        __try {
            vtable = module ? *reinterpret_cast<const uintptr_t*>(module) : 0;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            vtable = 0;
        }
        if (vtable > g_base && vtable - g_base < 0x80000000ull) {
            key = static_cast<uint32_t>(vtable - g_base);
        }
    }
    g_gather[InSecondRender() ? 1 : 0].At(m.kind, key, Now());
}

using MarkFn = void (*)(SafetyHookContext&);
template <size_t... I>
constexpr auto MakeMarkFns(std::index_sequence<I...>) {
    return std::array<MarkFn, sizeof...(I)>{&OnMark<static_cast<int>(I)>...};
}
constexpr auto kMarkFns = MakeMarkFns(std::make_index_sequence<kMarkCount>{});

void LogGather(int eye) {
    GatherClock& c = g_gather[eye];
    if (!c.gathers) {
        c.Clear();
        return;
    }
    const double n = static_cast<double>(c.gathers);
    char top[900] = "";
    int idx[8];
    const int count = TopKeys(c, 8, idx);
    size_t at = 0;
    int64_t modules = 0;
    uint32_t moduleCount = 0;
    for (int i = 0; i < c.count; ++i) {
        if (c.keys[i] < kPartKey) {
            modules += c.ticks[i];
            ++moduleCount;
        }
    }
    for (int k = 0; k < count && at < sizeof(top); ++k) {
        const int i = idx[k];
        int w = 0;
        if (c.keys[i] >= kPartKey) {
            const uint32_t mark = c.keys[i] - kPartKey;
            const char* part = mark < static_cast<uint32_t>(kMarkCount) ? kMarks[mark].part : nullptr;
            w = snprintf(top + at, sizeof(top) - at, "%s%s %.2f", k ? ", " : "", part ? part : "?",
                         Ms(c.ticks[i]) / n);
        } else if (c.keys[i] == 0) {
            w = snprintf(top + at, sizeof(top) - at, "%sa module (vtable not read) %.2f",
                         k ? ", " : "", Ms(c.ticks[i]) / n);
        } else {
            w = snprintf(top + at, sizeof(top) - at, "%smodule vtable +0x%X %.2f (x%.1f)",
                         k ? ", " : "", c.keys[i], Ms(c.ticks[i]) / n,
                         static_cast<double>(c.runs[i]) / n);
        }
        if (w > 0) at += static_cast<size_t>(w);
    }
    Log("sync stereo: B13-async gather 10 s (%s): step 42 ran %llu times, %.2f ms each; the "
        "modules' gathers %.2f ms (%u kinds%s); the slowest parts (ms a gather): %s",
        eye ? "the right eye, the second render" : "the left eye, the tick's own render",
        static_cast<unsigned long long>(c.gathers), Ms(c.total) / n, Ms(modules) / n, moduleCount,
        c.lost ? ", some not kept" : "", count ? top : "none");
    c.Clear();
}

void LogHelp(int eye) {
    HelpWindow& w = g_helpWin[eye];
    const Help h = static_cast<Help>(g_help.load(std::memory_order_relaxed));
    if (!HelpsNow(h, eye == 1) && !w.waits && !w.alreadyDone) {
        w.Clear();
        return;
    }
    const double waits = w.waits ? static_cast<double>(w.waits) : 1.0;
    Log("sync stereo: B13-async jobs_help 10 s (%s): step 46 entered %llu times with jobs left "
        "(%llu with none); jobs run on the game's thread in %llu of them: %llu jobs, %.2f ms a "
        "wait (the longest job %.2f ms), %llu stopped at a bound (%.0f ms or %d jobs)",
        eye ? "the second render" : "the tick's own render", static_cast<unsigned long long>(w.waits),
        static_cast<unsigned long long>(w.alreadyDone), static_cast<unsigned long long>(w.helped),
        static_cast<unsigned long long>(w.jobs), Ms(w.ticks) / waits, Ms(w.worstJob),
        static_cast<unsigned long long>(w.bounded), kHelpMostMs, kHelpMostJobs);
    w.Clear();
}

}  // namespace

void Hook(uintptr_t base, const Places& found, bool there, const std::string& text) {
    g_base = base;
    LARGE_INTEGER f{};
    QueryPerformanceFrequency(&f);
    g_ticksPerMs = static_cast<double>(f.QuadPart) / 1000.0;
    if (found.help) {
        g_tryPop = reinterpret_cast<TryPopFn>(base + kTryPop);
        g_runEntry = reinterpret_cast<RunEntryFn>(base + kRunEntry);
        g_waitHook = safetyhook::create_mid(reinterpret_cast<void*>(base + kWaitJobs), &OnWaitJobs);
        g_helpHooked = static_cast<bool>(g_waitHook);
    }
    Log("sync stereo: B13-async places: the job help (step 46's wait +0x%X, TryPop +0x%X, RunEntry "
        "+0x%X, as step 43's own help +0x%X) %s",
        kWaitJobs, kTryPop, kRunEntry, kStep43Help,
        g_helpHooked ? "found and hooked: jobs_help= works"
        : found.help ? "found, its hook NOT made: jobs_help= does nothing"
                     : "NOT found: jobs_help= does nothing");
    if (!found.help) Log("sync stereo: B13-async: the job help not found: %s", found.why);
    const Words w = ParseWords(there, text);
    g_marksHooked = 0;
    if (w.gatherLog) {
        const uint32_t all = (1u << kMarkCount) - 1u;
        if (found.marks == all) {
            for (int i = 0; i < kMarkCount; ++i) {
                g_markHooks[i] =
                    safetyhook::create_mid(reinterpret_cast<void*>(base + kMarks[i].rva), kMarkFns[i]);
                if (g_markHooks[i]) ++g_marksHooked;
            }
            if (g_marksHooked != kMarkCount) {  // all or none
                for (auto& m : g_markHooks) m = {};
                g_marksHooked = 0;
            }
        }
        Log("sync stereo: B13-async gather_log=1: step 42's %d marks %s", kMarkCount,
            g_marksHooked ? "hooked: `B13-async gather 10 s:` every 10 s, each eye"
            : found.marks == all ? "found, their hooks NOT made: no gather lines"
                                 : "NOT all found (other bytes): no gather lines");
    }
}

void Unhook() {
    g_waitHook = {};
    for (auto& m : g_markHooks) m = {};
    g_helpHooked = false;
    g_marksHooked = 0;
    g_help.store(static_cast<uint8_t>(Help::None), std::memory_order_relaxed);
}

void Apply(bool there, const std::string& text) {
    const Words w = ParseWords(there, text);
    {
        std::lock_guard lock(g_wordsLock);
        if (g_applied && w.help == g_lastHelp) return;
        g_applied = true;
        g_lastHelp = w.help;
    }
    g_help.store(static_cast<uint8_t>(w.help), std::memory_order_relaxed);
    Log("sync stereo: B13-async words: jobs_help=%s (%s)", HelpName(w.help),
        !g_helpHooked && g_base   ? "its place was NOT found or hooked: nothing changes"
        : w.help == Help::None    ? "step 46 waits for the render's jobs as the game does"
        : w.help == Help::Right   ? "the second render's step 46 runs queued render jobs on the "
                                    "game's thread while it waits (as step 43 does); EXPERIMENTAL"
                                  : "both renders' step 46 run queued render jobs on the game's "
                                    "thread while they wait (as step 43 does); EXPERIMENTAL");
}

void FrameEnd() {
    g_gameThread.store(GetCurrentThreadId(), std::memory_order_relaxed);
}

void Log10s() {
    if (!g_helpHooked && !g_marksHooked) return;
    const uint64_t now = GetTickCount64();
    if (g_lastLog == 0) {
        g_lastLog = now;
        return;
    }
    if (now - g_lastLog < 10000) return;
    g_lastLog = now;
    if (g_helpHooked) {
        LogHelp(0);
        LogHelp(1);
    }
    if (g_marksHooked) {
        LogGather(0);
        LogGather(1);
    }
}

}  // namespace tsv::syncstereo::nsasync
