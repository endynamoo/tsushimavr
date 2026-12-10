#include "xr/Fade.h"

#include <windows.h>

#include <atomic>
#include <mutex>

#include "common/Log.h"

namespace tsv::fade {
namespace {

std::mutex g_mutex;
Fader g_fader;
std::atomic<bool> g_wanted{false};
std::atomic<bool> g_any{false};  // a fade was ever asked for (Now's quick path)

// The safety cap (g_mutex held): a black held too long is let go, loudly.
void CheckStuck(uint64_t now) {
    if (!g_fader.Stuck(now, kMostHoldMs)) return;
    const char* first = g_fader.Reason(0);
    char name[40] = {};
    strncpy_s(name, first, _TRUNCATE);
    const int n = g_fader.ReleaseAll(1.0f, now);
    Log("fade: the black was held over %.0f s (%d reason(s), the first \"%s\"): LET GO, the view "
        "comes back (a sequence did not end its fade)",
        kMostHoldMs / 1000.0, n, name);
}

}  // namespace

void ToBlack(float seconds, const char* reason) {
    const uint64_t now = GetTickCount64();
    g_wanted.store(true, std::memory_order_relaxed);
    g_any.store(true, std::memory_order_relaxed);
    std::lock_guard lock(g_mutex);
    g_fader.ToBlack(reason, seconds, now);
}

void FromBlack(float seconds, const char* reason) {
    const uint64_t now = GetTickCount64();
    std::lock_guard lock(g_mutex);
    g_fader.FromBlack(reason, seconds, now);
}

void Prepare() { g_wanted.store(true, std::memory_order_relaxed); }

float Now() {
    if (!g_any.load(std::memory_order_relaxed)) return 0.0f;
    const uint64_t now = GetTickCount64();
    std::lock_guard lock(g_mutex);
    CheckStuck(now);
    return g_fader.Level(now);
}

bool FullBlack() {
    if (!g_any.load(std::memory_order_relaxed)) return false;
    const uint64_t now = GetTickCount64();
    std::lock_guard lock(g_mutex);
    return g_fader.FullBlack(now);
}

bool Wanted() { return g_wanted.load(std::memory_order_relaxed); }

}  // namespace tsv::fade
