// Native stereo, shadow work the two renders share (StereoSharedShadows.h):
//   tile_left=1   only the left render refreshes the shadow tile cache (view kind 3)

#include "game/StereoSharedShadowsGame.h"

#include <windows.h>

#include <atomic>
#include <mutex>

#include <safetyhook.hpp>

#include "common/Log.h"

namespace tsv::syncstereo::sharedshadows {
namespace {

uintptr_t g_base = 0;
Places g_places;

safetyhook::MidHook g_chooseHook;  // kTileChoose
safetyhook::MidHook g_pickHook;    // kTilePickCall: counts the round robin's picks
std::atomic<bool> g_hooked{false};

std::mutex g_wordsLock;
Words g_words;  // under g_wordsLock
bool g_applied = false;
std::atomic<bool> g_tileLeft{false};
std::atomic<bool> g_second{false};  // the second render's calls run (game thread)

struct Counts {
    std::atomic<uint64_t> fitsLeft{0}, fitsRight{0};    // kind-3 fits reaching the pick
    std::atomic<uint64_t> picksLeft{0}, picksRight{0};  // round-robin tiles picked
    std::atomic<uint64_t> skipped{0};                   // second-render picks skipped
    std::atomic<int32_t> lastLeft{-1}, lastRight{-1};
};
Counts g_n;

unsigned long long Take(std::atomic<uint64_t>& n) {
    return static_cast<unsigned long long>(n.exchange(0, std::memory_order_relaxed));
}

// +0x6562AC (game thread, frame view's fit of the tile view): before the camera-mode test.
void OnChoose(SafetyHookContext& ctx) {
    const bool second = g_second.load(std::memory_order_relaxed);
    (second ? g_n.fitsRight : g_n.fitsLeft).fetch_add(1, std::memory_order_relaxed);
    if (!SkipsTile(g_tileLeft.load(std::memory_order_relaxed), true, second)) return;
    g_n.skipped.fetch_add(1, std::memory_order_relaxed);
    ctx.rip = g_base + kTileEnd;  // the game's own "nothing to refresh" exit
}

// +0x656552 (call +0x656600, r8d = the tile the round robin picked).
void OnPick(SafetyHookContext& ctx) {
    const bool second = g_second.load(std::memory_order_relaxed);
    (second ? g_n.picksRight : g_n.picksLeft).fetch_add(1, std::memory_order_relaxed);
    (second ? g_n.lastRight : g_n.lastLeft)
        .store(static_cast<int32_t>(ctx.r8 & 0xFFFFFFFF), std::memory_order_relaxed);
}

}  // namespace

void Hook(uintptr_t base, const Places& places) {
    g_base = base;
    g_places = places;
    if (places.tiles) {
        g_chooseHook = safetyhook::create_mid(reinterpret_cast<void*>(base + kTileChoose), &OnChoose);
        g_pickHook = safetyhook::create_mid(reinterpret_cast<void*>(base + kTilePickCall), &OnPick);
        if (!g_chooseHook || !g_pickHook) {
            g_chooseHook = {};
            g_pickHook = {};
        }
        g_hooked.store(static_cast<bool>(g_chooseHook), std::memory_order_release);
    }
    Log("sync stereo: ns-shared-shadows places: the shadow tile cache (view +0x%X, kind 3: its "
        "fit +0x%X, the pick +0x%X, the round-robin cursor +0x%X) %s",
        kTileView, kTileFit, kTileChoose, kTileCursor,
        g_hooked.load()  ? "found and hooked: tile_left=1 leaves the pick to the left render"
        : places.tiles   ? "found but NOT hooked: tile_left= does nothing"
                         : "NOT found: tile_left= does nothing");
}

void Unhook() {
    g_chooseHook = {};
    g_pickHook = {};
    g_hooked.store(false, std::memory_order_release);
    g_places = {};
}

void Apply(bool there, const std::string& text) {
    const Words w = ParseWords(there, text);
    {
        std::lock_guard lock(g_wordsLock);
        if (g_applied && SameWords(w, g_words)) return;
        g_words = w;
        g_applied = true;
    }
    g_tileLeft.store(w.tileLeft, std::memory_order_relaxed);
    Log("sync stereo: ns-shared-shadows words: tile_left=%d (%s)", w.tileLeft ? 1 : 0,
        !g_hooked.load() ? "its places were NOT found: nothing changes"
        : w.tileLeft     ? "the shadow tile cache is refreshed by the left render only: both "
                           "eyes of a pair see one cache"
                         : "each render refreshes a tile of its own (as before)");
}

void BeforeSecond() { g_second.store(true, std::memory_order_relaxed); }
void AfterSecond() { g_second.store(false, std::memory_order_relaxed); }

void Log10s() {
    if (!g_tileLeft.load() || !g_hooked.load()) return;
    Counts& n = g_n;
    Log("sync stereo: ns-shared-shadows 10 s: tile_left=1: tile fits %llu left, %llu right "
        "(%llu right picks skipped); round-robin tiles picked %llu left, %llu right (last %d, %d)",
        Take(n.fitsLeft), Take(n.fitsRight), Take(n.skipped), Take(n.picksLeft),
        Take(n.picksRight), n.lastLeft.load(), n.lastRight.load());
}

}  // namespace tsv::syncstereo::sharedshadows
