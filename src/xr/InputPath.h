#pragma once

// Which way the VR controllers reach the game (the owner, 2026-12-15: "we need to migrate to
// OpenXR input and deprecate ViGEmBus"; docs/OPENXR-ONLY.md, "Re-audit 2026-12-15"):
//   - direct:    a move asked of the game by its key (+0x873320; game/DirectAsk.h, DirectBlock.h,
//                the dive, the backstab ...): no button at all;
//   - PadInject: the game's own pad object (xr/PadInject.h, game/PadInjectGame.cpp): the bits
//                ORed in at its edge step, the sticks at its stick step. No driver. The default;
//   - ViGEm:     the virtual Xbox 360 pad through the ViGEmBus driver. Legacy: only with the
//                `vigem` word in vr_input.txt (kept one release), or when the game's pad object
//                is not found at all (another game build). Never a fallback for a stall.
//
// Counts of the presses per way, for the log's line every 10 s. Pure logic (no game or Windows
// code): pad_inject_selftest.

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <string>

namespace tsv::inputpath {

enum class Path : uint8_t { Direct, PadInject, Vigem };
inline constexpr int kPaths = 3;

inline const char* PathName(Path p) {
    switch (p) {
        case Path::Direct: return "direct (asked by key)";
        case Path::PadInject: return "PadInject (the game's own pad object, no driver)";
        case Path::Vigem: return "ViGEm (the virtual pad, legacy)";
    }
    return "?";
}

// --- vr_input.txt's `vigem` word ---------------------------------------------------------------
//
// `vigem` alone, or followed by on/1/true: the virtual pad (legacy). Followed by off/0/false, or
// not there: the game's own pad object. The last `vigem` wins. Whole words only, any case.
inline bool VigemAsked(const std::string& text) {
    bool asked = false;
    bool afterVigem = false;
    std::string word;
    auto take = [&] {
        if (word.empty()) return;
        if (afterVigem) {
            afterVigem = false;
            if (word == "off" || word == "0" || word == "false") asked = false;
        }
        if (word == "vigem") {
            asked = true;
            afterVigem = true;
        }
        word.clear();
    };
    for (char c : text) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_') {
            word += c;
        } else {
            take();
        }
    }
    take();
    return asked;
}

// --- The counts ----------------------------------------------------------------------------------

struct Counts {
    uint32_t n[kPaths] = {};
    uint32_t total() const { return n[0] + n[1] + n[2]; }
};

class Counter {
public:
    void Note(Path p, uint32_t times = 1) {
        n_[static_cast<int>(p)].fetch_add(times, std::memory_order_relaxed);
    }
    // The counts since the last Take, and zero again.
    Counts Take() {
        Counts c;
        for (int i = 0; i < kPaths; ++i) c.n[i] = n_[i].exchange(0, std::memory_order_relaxed);
        return c;
    }

private:
    std::atomic<uint32_t> n_[kPaths] = {};
};

inline Counter& Presses() {
    static Counter c;
    return c;
}

// Any thread: a move the game took when asked by its key (RealHit.cpp CallDiveAsk, CallPlainAsk).
inline void NoteDirect() { Presses().Note(Path::Direct); }

// The new presses in a pad's bits: one per bit that went down.
inline uint32_t Rises(uint64_t before, uint64_t now) {
    uint64_t r = now & ~before;
    uint32_t n = 0;
    while (r) {
        r &= r - 1;
        ++n;
    }
    return n;
}

// Every `periodMs`: true once per period (the first call starts it).
class Every {
public:
    explicit Every(uint64_t periodMs) : period_(periodMs) {}
    bool Due(uint64_t now) {
        if (start_ == 0) {
            start_ = now;
            return false;
        }
        if (now - start_ < period_) return false;
        start_ = now;
        return true;
    }

private:
    uint64_t period_;
    uint64_t start_ = 0;
};

// What the game's pad object took, for the 10 s line (PadInjectGame.cpp).
struct PadSeen {
    uint64_t steps = 0;         // the primary user's pad's edge steps so far
    uint64_t stickSteps = 0;    // its stick steps so far (both sticks)
    uint8_t sticks[4] = {128, 128, 128, 128};  // the bytes that last reached it: left x y, right x y
    uint64_t connectedYes = 0;  // the mod's IsPlayerConnected yes for the game's no, so far
};

// The 10 s line's text (after "input path: ").
inline std::string ReportText(Path live, const Counts& c, const PadSeen& pad) {
    char line[400];
    std::snprintf(line, sizeof(line),
                  "live %s; presses in the last 10 s: direct %u, PadInject %u, ViGEm %u; the game's "
                  "pad steps so far %llu, stick steps %llu, sticks that reached it L %u %u R %u %u "
                  "(128 centre), kept connected %llu",
                  PathName(live), c.n[0], c.n[1], c.n[2], static_cast<unsigned long long>(pad.steps),
                  static_cast<unsigned long long>(pad.stickSteps), pad.sticks[0], pad.sticks[1],
                  pad.sticks[2], pad.sticks[3], static_cast<unsigned long long>(pad.connectedYes));
    return line;
}

// --- The safety net ------------------------------------------------------------------------------
//
// PadInject reaches the game only through the primary user's pad's edge step. While the game has
// a primary user: if other pads step for kStallMs and the primary's does not, or no pad steps at
// all for kSilentMs (longer: a load can hold the pads), the game is getting nothing from the mod.
// Logged only (the owner, 2026-12-15: "No, don't fall back"): once per stall, and again when the
// primary's steps come back. The headset's first session had exactly this: one step, then none
// (PadInject.h SayConnected, the root cause).
inline constexpr uint64_t kStallMs = 10000;
inline constexpr uint64_t kSilentMs = 30000;

enum class Stall : uint8_t { None, PrimaryStopped, NoPadSteps, Resumed };

inline const char* StallName(Stall s) {
    switch (s) {
        case Stall::PrimaryStopped: return "the game's pads step, but not the primary user's";
        case Stall::NoPadSteps: return "no pad of the game steps at all";
        case Stall::Resumed: return "the primary user's pad steps again";
        default: return "none";
    }
}

class StallWatch {
public:
    // Each update while PadInject is the way. `primary`: the primary pad's edge steps so far;
    // `any`: every pad's; `userKnown`: the game has its input object and a primary user.
    Stall Update(uint64_t now, uint64_t primary, uint64_t any, bool userKnown) {
        if (!userKnown) {
            started_ = false;
            return Stall::None;
        }
        if (!started_ || primary != primaryAt_) {
            const bool resumed = started_ && stalled_;
            started_ = true;
            stalled_ = false;
            since_ = now;
            primaryAt_ = primary;
            anyAt_ = any;
            return resumed ? Stall::Resumed : Stall::None;
        }
        if (stalled_) return Stall::None;
        const uint64_t waited = now - since_;
        if (any != anyAt_ && waited >= kStallMs) {
            stalled_ = true;
            return Stall::PrimaryStopped;
        }
        if (any == anyAt_ && waited >= kSilentMs) {
            stalled_ = true;
            return Stall::NoPadSteps;
        }
        return Stall::None;
    }
    bool stalled() const { return stalled_; }

private:
    uint64_t since_ = 0;
    uint64_t primaryAt_ = 0;
    uint64_t anyAt_ = 0;
    bool started_ = false;
    bool stalled_ = false;
};

// The game's window brought to the front on controller input (vr_input.txt focus_on_input; the
// owner, 2026-12-15 11:27: "The game should take focus when XR input is sent if it's not in focus;
// otherwise it causes a back and forth between the game auto-pausing and the user unpausing").
// Only on a real OpenXR edge (a press, a stick pushed past half), never without one (the headset
// off, the player at the desktop), and at most once per kFocusEveryMs.
inline constexpr uint64_t kFocusEveryMs = 2000;

class FocusAsk {
public:
    // `input`: a controller edge this update; `foreground`: the game's window has the focus.
    bool Due(uint64_t now, bool enabled, bool input, bool foreground) {
        if (!enabled || !input || foreground) return false;
        if (tried_ && now - last_ < kFocusEveryMs) return false;
        tried_ = true;
        last_ = now;
        return true;
    }

private:
    bool tried_ = false;
    uint64_t last_ = 0;
};

}  // namespace tsv::inputpath
