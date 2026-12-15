#pragma once

// xrEndFrame's time by the frame's layers, and the stall guard (HeadTracking.cpp ThreadMain).
//
// Why (tsushimavr.log 2026-12-10 18:37 session, Virtual Desktop, Quest 3 at 72 Hz): in gameplay
// with 8 or 9 layers (the projection, the HUD's 7 part quads, sometimes the Resolve pips'
// strip) xrEndFrame blocked for 100 or 200 ms at a time, up to every frame
// ("xr starve: 10 loops (longest 100.9 ms), most in end; ... end 97.63/99.4"), while the game
// drew 75 fps; with the menu's 4 layers the loop went back to 72 at once. The stalls come in
// whole 100 ms steps: a timeout in the runtime or its streamer, not work of ours (our GPU work
// is waited for before the images are released: "gpu 2.7/7.9").
//
// - EndMeter: each loop's xrEndFrame time under the set of layers it was given (how many of
//   each kind), a second at a time, so the log says which set stalls and which does not:
//   "xr: end by layers: [projection 1 hud 7] 10 loops, end 97.6/99.4 ms, 10 over 50 ms; ...".
// - Guard: seconds in play with several stalled ends and many layers cut the HUD's part quads to
//   its one band quad (hud::Settings layout 0, the fallback for runtimes with few layers) for a
//   while, then try the parts again. If the stalls go on with the fewer layers, the layers are
//   not the cause: the parts come back and the guard stops cutting for the session (the log says
//   so). hud.txt `stall_guard = 0` turns it off.
//
// No Windows or game code: tested on its own (layer_stall_selftest).

#include <cstdint>
#include <cstdio>

namespace tsv::layerstall {

enum class Kind : int {
    Projection,  // the eyes' projection layer
    Hud,         // the HUD's quads (its part quads, the prompt line, the banner, pop-ups, card)
    Panel,       // the debug panel or its alert (debug_panel.txt)
    Banner,      // the item banner / Resolve pips strip (the panel's swapchain)
    InGame,      // the in-game VR menu's panel and lasers
    Screen,      // the floating screen (not from the head)
    Menu,        // the VR main menu's realm and panels (the seamless boot)
    Cover,       // the black quad
    Spinner,     // the loading circle over the mod's black (xr/FadeSpinner.h)
    UiWindow,    // the VR UI window's layers (ui_window.txt, xr/UiWindow.h)
    Wrist,       // health and Resolve on the left wrist (vr_ui.txt wrist, xr/WristLayer.h)
    Count
};
inline constexpr int kKinds = static_cast<int>(Kind::Count);
inline constexpr const char* kKindNames[kKinds] = {"projection", "hud",    "panel", "banner",
                                                   "ingame",     "screen", "menu",  "cover",
                                                   "spinner",    "ui_window", "wrist"};

// An xrEndFrame of at least this long is a stall (the runtime's steps were 100 and 200 ms; a
// 72 Hz frame is 13.9 ms).
inline constexpr uint32_t kStallUs = 50000;

// How many layers of each kind one frame gave the runtime.
struct Set {
    uint8_t n[kKinds] = {};
    void Add(Kind k, uint32_t count = 1) {
        const int i = static_cast<int>(k);
        if (i < 0 || i >= kKinds) return;
        const uint32_t sum = n[i] + count;
        n[i] = static_cast<uint8_t>(sum > 255 ? 255 : sum);
    }
    uint32_t Total() const {
        uint32_t t = 0;
        for (int i = 0; i < kKinds; ++i) t += n[i];
        return t;
    }
    bool operator==(const Set& o) const {
        for (int i = 0; i < kKinds; ++i) {
            if (n[i] != o.n[i]) return false;
        }
        return true;
    }
    bool operator!=(const Set& o) const { return !(*this == o); }
};

// "[projection 1 hud 7 banner 1]" ("[none]" for no layers). Returns the characters written.
inline int Describe(const Set& s, char* out, size_t size) {
    if (!out || size == 0) return 0;
    int used = std::snprintf(out, size, "[");
    bool any = false;
    for (int i = 0; i < kKinds && used > 0 && static_cast<size_t>(used) < size; ++i) {
        if (!s.n[i]) continue;
        used += std::snprintf(out + used, size - static_cast<size_t>(used), "%s%s %u",
                              any ? " " : "", kKindNames[i], static_cast<unsigned>(s.n[i]));
        any = true;
    }
    if (used > 0 && static_cast<size_t>(used) < size) {
        used += std::snprintf(out + used, size - static_cast<size_t>(used), "%s]", any ? "" : "none");
    }
    return used;
}

// One set's ends in a second.
struct Bucket {
    Set set;
    uint32_t loops = 0;
    uint32_t stalled = 0;  // ends of kStallUs or more
    uint64_t sumUs = 0;
    uint32_t maxUs = 0;
};

inline constexpr int kBuckets = 6;

struct Second {
    Bucket buckets[kBuckets];
    int count = 0;
    uint32_t loops = 0;
    uint32_t stalled = 0;
    uint32_t inPlay = 0;       // loops that showed the game from the head
    uint32_t stalledInPlay = 0;
    uint32_t mostLayers = 0;   // the most layers a loop in play gave
    uint32_t otherLoops = 0;   // loops whose set found no bucket (more than kBuckets sets)
};

class EndMeter {
public:
    void Add(const Set& set, uint32_t endUs, bool inPlay) {
        const bool stall = endUs >= kStallUs;
        ++now_.loops;
        if (stall) ++now_.stalled;
        if (inPlay) {
            ++now_.inPlay;
            if (stall) ++now_.stalledInPlay;
            if (set.Total() > now_.mostLayers) now_.mostLayers = set.Total();
        }
        Bucket* b = nullptr;
        for (int i = 0; i < now_.count; ++i) {
            if (now_.buckets[i].set == set) {
                b = &now_.buckets[i];
                break;
            }
        }
        if (!b && now_.count < kBuckets) {
            b = &now_.buckets[now_.count++];
            b->set = set;
        }
        if (!b) {
            ++now_.otherLoops;
            return;
        }
        ++b->loops;
        if (stall) ++b->stalled;
        b->sumUs += endUs;
        if (endUs > b->maxUs) b->maxUs = endUs;
    }
    // True once a second has passed since the last roll (ms: any steady clock): out holds the
    // finished second, and a new one starts.
    bool Roll(uint64_t ms, Second* out) {
        if (!started_) {
            started_ = true;
            startMs_ = ms;
            return false;
        }
        if (ms - startMs_ < 1000) return false;
        if (out) *out = now_;
        now_ = Second{};
        startMs_ = ms;
        return true;
    }

private:
    Second now_;
    uint64_t startMs_ = 0;
    bool started_ = false;
};

// A second with any stalled end is worth a line.
inline bool WorthLogging(const Second& s) { return s.stalled > 0; }

inline void Format(const Second& s, char* out, size_t size) {
    if (!out || size == 0) return;
    int used = std::snprintf(out, size, "xr: end by layers (%u loops, %u over %u ms):", s.loops,
                             s.stalled, kStallUs / 1000);
    for (int i = 0; i < s.count && used > 0 && static_cast<size_t>(used) < size; ++i) {
        const Bucket& b = s.buckets[i];
        used += std::snprintf(out + used, size - static_cast<size_t>(used), "%s ", i ? ";" : "");
        if (used <= 0 || static_cast<size_t>(used) >= size) break;
        used += Describe(b.set, out + used, size - static_cast<size_t>(used));
        if (used <= 0 || static_cast<size_t>(used) >= size) break;
        used += std::snprintf(out + used, size - static_cast<size_t>(used),
                              " %u loops, end %.2f/%.1f ms, %u stalled", b.loops,
                              b.loops ? b.sumUs / 1000.0 / b.loops : 0.0, b.maxUs / 1000.0,
                              b.stalled);
    }
    if (s.otherLoops && used > 0 && static_cast<size_t>(used) < size) {
        std::snprintf(out + used, size - static_cast<size_t>(used), "; %u loops of other sets",
                      s.otherLoops);
    }
}

// Each swapchain's acquire/release balance and its making and destroying, a second at a time
// (XR thread only): an image acquired and never released, or a swapchain made or destroyed in
// play, shows in the stall line.
enum class Chain : int { Eyes, Hud, Panel, Menu, Cover, UiWindow, Wrist, Count };
inline constexpr int kChains = static_cast<int>(Chain::Count);
inline constexpr const char* kChainNames[kChains] = {"eyes", "hud", "panel", "menu", "cover", "ui_window", "wrist"};

struct ChainCounts {
    uint32_t acquired = 0;   // this second
    uint32_t released = 0;   // this second
    uint32_t created = 0;    // this second
    uint32_t destroyed = 0;  // this second
    int32_t held = 0;        // acquired and not yet released, now (kept across seconds)
};

class Ledger {
public:
    void Acquire(Chain c) { if (Ok(c)) { ++c_[I(c)].acquired; ++c_[I(c)].held; } }
    void Release(Chain c) { if (Ok(c)) { ++c_[I(c)].released; --c_[I(c)].held; } }
    void Create(Chain c) { if (Ok(c)) ++c_[I(c)].created; }
    void Destroy(Chain c) {
        if (!Ok(c)) return;
        ++c_[I(c)].destroyed;
        c_[I(c)].held = 0;  // its images go with it
    }
    const ChainCounts& Of(Chain c) const { return c_[Ok(c) ? I(c) : 0]; }
    // "eyes 20/20 hud 10/10 panel 1/1 made 1" ... ; the second's counts then start again.
    void FormatAndReset(char* out, size_t size) {
        if (!out || size == 0) return;
        int used = std::snprintf(out, size, "swapchains (acquired/released, held now):");
        for (int i = 0; i < kChains && used > 0 && static_cast<size_t>(used) < size; ++i) {
            ChainCounts& k = c_[i];
            if (!k.acquired && !k.released && !k.created && !k.destroyed && !k.held) continue;
            used += std::snprintf(out + used, size - static_cast<size_t>(used), " %s %u/%u",
                                  kChainNames[i], k.acquired, k.released);
            if (used > 0 && static_cast<size_t>(used) < size && k.held) {
                used += std::snprintf(out + used, size - static_cast<size_t>(used), " HELD %d",
                                      static_cast<int>(k.held));
            }
            if (used > 0 && static_cast<size_t>(used) < size && (k.created || k.destroyed)) {
                used += std::snprintf(out + used, size - static_cast<size_t>(used),
                                      " MADE %u DESTROYED %u", k.created, k.destroyed);
            }
            k.acquired = k.released = k.created = k.destroyed = 0;
        }
    }

private:
    static bool Ok(Chain c) { return static_cast<int>(c) >= 0 && static_cast<int>(c) < kChains; }
    static int I(Chain c) { return static_cast<int>(c); }
    ChainCounts c_[kChains];
};

// The one ledger of the XR thread's swapchains (HeadTracking.cpp, HudLayer.cpp,
// DebugPanelLayer.cpp).
inline Ledger& Chains() {
    static Ledger ledger;
    return ledger;
}

// The stall guard: a second at a time.
struct GuardSettings {
    uint32_t stalledToCount = 3;  // stalled ends in play that make a second bad
    uint32_t badToCut = 2;        // bad seconds in a row that cut the HUD's parts
    uint32_t leastLayers = 4;     // only with at least this many layers in play
    uint32_t holdS = 10;          // seconds cut before the parts are tried again (first time)
    uint32_t mostHoldS = 120;     // the hold doubles at each cut again, up to this
    uint32_t badWhileCutToQuit = 2;  // bad seconds while cut: the layers are not the cause
};

enum class Act { None, Cut, Restore, Quit };

class Guard {
public:
    // One finished second: whether it was mostly in play, its stalled ends in play, the most
    // layers a loop in play gave. Returns what changed.
    Act Tick(const GuardSettings& g, bool inPlay, uint32_t stalledInPlay, uint32_t mostLayers) {
        if (quit_) return Act::None;
        const bool bad = inPlay && stalledInPlay >= g.stalledToCount;
        if (cut_) {
            ++cutSeconds_;
            if (bad) ++badWhileCut_;
            if (badWhileCut_ >= g.badWhileCutToQuit) {
                cut_ = false;
                quit_ = true;
                return Act::Quit;
            }
            if (cutSeconds_ >= hold_) {
                cut_ = false;
                badRun_ = 0;
                return Act::Restore;
            }
            return Act::None;
        }
        if (bad && mostLayers >= g.leastLayers) {
            ++badRun_;
        } else {
            badRun_ = 0;
        }
        if (badRun_ >= g.badToCut) {
            cut_ = true;
            ++cuts_;
            hold_ = cuts_ == 1 ? g.holdS : (hold_ * 2 > g.mostHoldS ? g.mostHoldS : hold_ * 2);
            if (hold_ == 0) hold_ = 1;
            cutSeconds_ = 0;
            badWhileCut_ = 0;
            badRun_ = 0;
            return Act::Cut;
        }
        return Act::None;
    }
    bool Cut() const { return cut_; }
    bool Quit() const { return quit_; }
    uint32_t Cuts() const { return cuts_; }
    uint32_t HoldS() const { return hold_; }

private:
    bool cut_ = false;
    bool quit_ = false;
    uint32_t badRun_ = 0;
    uint32_t cuts_ = 0;
    uint32_t hold_ = 0;
    uint32_t cutSeconds_ = 0;
    uint32_t badWhileCut_ = 0;
};

}  // namespace tsv::layerstall
