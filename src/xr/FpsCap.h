#pragma once

// The game's frame-rate cap on its present path (fps_cap.txt, docs/XR-ENDFRAME-STALL.md).
//
// The game runs uncapped (VSync off, no cap key of its own): 100-320 presents a second, while
// the headset shows at most one image (or alternate-eye pair) per display period. Every present
// above that is GPU work that only competes with the streamer's video encoder on the same GPU.
// HeadTracking.cpp OnGameFrame sleeps the game's thread just before its present until the next
// deadline of a fixed grid, `interval` apart:
//
//   auto = 2 x the headset's rate with alternating eyes (one eye a present: 144 for 72 Hz),
//          1 x with one image or a whole pair per present (mono, native stereo);
//          the rate is the runtime's own (xrWaitFrame's predictedDisplayPeriod), so the grid
//          drifts from the headset only by clock skew (minutes a slip).
//
// Why a free grid, not one locked to xrWaitFrame's phase: where in the headset's period a pair
// must be complete depends on the game's GPU queue depth (frames in flight after Present), which
// is not known here and changes with load. A lock at a wrong phase stays wrong for good; a free
// grid at the exact rate only crosses the bad phase once every few minutes, for a moment.
//
// The backoff (an A/B in the headset, like xr/LayerStall.h's guard): two seconds in a row with
// 3+ xrEndFrame stalls lower the cap to 85% of the rate the game reached (never below 1 x the
// headset's rate), so the GPU has room for the encoder; 10 s later the cap comes back (twice as
// long each time the stalls follow it, up to 120 s). Stalls on while lowered: the game's GPU
// load is not the cause, and the backoff is off for the session.
//
// fps_cap.txt (no file: on, auto, backoff OFF; the cap never lowers the rate on its own), words a line, '#' a comment:
//   on | off           the cap
//   rate auto | <N>    presents a second (N 20..1000)
//   backoff on | off   the stall backoff
// No Windows or game code: tests/fps_cap_selftest.cpp.

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <sstream>
#include <string>

namespace tsv::fpscap {

inline constexpr const wchar_t* kFile = L"fps_cap.txt";

struct Settings {
    bool on = true;
    double rate = 0.0;  // 0: auto
    bool backoff = false;  // off: the owner rules it out (lowering the frame rate makes people motion sick, 2026-12-10)
};

inline bool Word(const std::string& w, bool* value) {
    if (w == "on" || w == "1" || w == "true" || w == "yes") {
        *value = true;
        return true;
    }
    if (w == "off" || w == "0" || w == "false" || w == "no") {
        *value = false;
        return true;
    }
    return false;
}

inline Settings Parse(bool there, const std::string& text) {
    Settings s;
    if (!there) return s;
    std::string lower;
    lower.reserve(text.size());
    bool comment = false;
    for (char c : text) {
        if (c == '#') comment = true;
        if (c == '\n') comment = false;
        if (comment) continue;
        lower += (c == '=' || c == ':' || c == ',') ? ' '
                                                    : static_cast<char>(std::tolower(
                                                          static_cast<unsigned char>(c)));
    }
    std::istringstream in(lower);
    std::string w;
    while (in >> w) {
        if (w == "rate") {
            std::string v;
            if (!(in >> v)) break;
            if (v == "auto") {
                s.rate = 0.0;
            } else {
                const double n = std::atof(v.c_str());
                if (n >= 20.0 && n <= 1000.0) s.rate = n;
            }
        } else if (w == "backoff") {
            std::string v;
            if (!(in >> v)) break;
            Word(v, &s.backoff);
        } else if (w == "cap") {
            std::string v;
            if (!(in >> v)) break;
            Word(v, &s.on);
        } else {
            bool b = false;
            if (Word(w, &b)) {
                s.on = b;
            } else {
                const double n = std::atof(w.c_str());  // a bare number is the rate
                if (n >= 20.0 && n <= 1000.0) s.rate = n;
            }
        }
    }
    return s;
}

// The headset's refresh in Hz from the runtime's display period; 0 when not known.
inline double RefreshHz(uint64_t displayPeriodNs) {
    if (displayPeriodNs < 2000000ull || displayPeriodNs > 100000000ull) return 0.0;  // 10..500 Hz
    return 1e9 / static_cast<double>(displayPeriodNs);
}

// The headset's rate, followed live (a Quest switched from 72 to 90 or 120 Hz mid-session): fed
// xrWaitFrame's predictedDisplayPeriod every frame (every runtime gives it), and the
// XR_FB_display_refresh_rate event when the runtime has it. The rate held changes only when the
// frames agree on a new one for `need` frames in a row (within 1%, or 0.5 Hz), the new rate then
// their mean, so one odd period, or jitter, never moves the cap (each move restarts the pacing
// grid). The event is the runtime saying so: taken at once.
class RefreshTracker {
public:
    // One frame's period. True when the rate held changed (the first rate counts).
    bool Update(uint64_t periodNs, uint32_t need = 30) {
        const double hz = RefreshHz(periodNs);
        if (hz <= 0.0) return false;
        if (held_ <= 0.0) {
            held_ = hz;
            count_ = 0;
            return true;
        }
        if (Same(hz, held_)) {
            count_ = 0;
            return false;
        }
        if (count_ > 0 && Same(hz, sum_ / count_)) {
            sum_ += hz;
            ++count_;
        } else {
            sum_ = hz;
            count_ = 1;
        }
        if (count_ >= need) {
            held_ = sum_ / count_;
            count_ = 0;
            return true;
        }
        return false;
    }
    // The runtime's own word (XrEventDataDisplayRefreshRateChangedFB). True when it changed.
    bool Force(double hz) {
        if (hz < 10.0 || hz > 500.0) return false;
        count_ = 0;
        if (held_ > 0.0 && Same(hz, held_)) return false;
        held_ = hz;
        return true;
    }
    double Hz() const { return held_; }
    uint64_t PeriodNs() const { return held_ > 0.0 ? static_cast<uint64_t>(1e9 / held_ + 0.5) : 0; }

private:
    static bool Same(double a, double b) {
        const double tol = b * 0.01 > 0.5 ? b * 0.01 : 0.5;
        return std::fabs(a - b) <= tol;
    }
    double held_ = 0.0;
    double sum_ = 0.0;
    uint32_t count_ = 0;
};

// Presents a headset frame needs: 2 with alternating eyes (each present one eye), else 1.
inline int PresentsPerFrame(bool alternatingEyes) { return alternatingEyes ? 2 : 1; }

// The cap in presents a second; 0 is no cap (off, or auto without a headset rate). `backoff`
// (presents a second, 0 none) lowers it, never raises it.
inline double Target(const Settings& s, uint64_t displayPeriodNs, bool alternatingEyes,
                     double backoff = 0.0) {
    if (!s.on) return 0.0;
    double rate = s.rate;
    if (rate <= 0.0) {
        const double hz = RefreshHz(displayPeriodNs);
        if (hz <= 0.0) return 0.0;
        rate = hz * PresentsPerFrame(alternatingEyes);
    }
    if (backoff > 0.0 && backoff < rate) rate = backoff;
    return rate;
}

// The interval in ticks of a clock of `frequency` ticks a second; 0 for no cap.
inline int64_t IntervalTicks(double rate, int64_t frequency) {
    if (rate <= 0.0 || frequency <= 0) return 0;
    return static_cast<int64_t>(static_cast<double>(frequency) / rate + 0.5);
}

// The grid of deadlines. Next(now, interval): the time this present waits for (now or earlier:
// no wait). On time or up to one interval late, the grid keeps its phase (the next present gets
// a shorter wait, catching up one frame at most); later than that (a load, a hitch) or with a
// new interval, the grid starts again from now, so there is never a burst of catch-up presents.
class Pacer {
public:
    int64_t Next(int64_t now, int64_t interval) {
        if (interval <= 0) {
            next_ = 0;
            interval_ = 0;
            return now;
        }
        if (interval != interval_ || next_ == 0 || now - next_ > interval) {
            interval_ = interval;
            next_ = now + interval;
            return now;
        }
        const int64_t deadline = next_;
        next_ += interval;
        return deadline;
    }
    void Reset() {
        next_ = 0;
        interval_ = 0;
    }

private:
    int64_t next_ = 0;
    int64_t interval_ = 0;
};

// How a wait of `remaining` ticks is spent: the waitable timer for all but the last `spin`
// (the timer can wake up to ~0.5 ms late), then a spin on the clock. Returns the timer's part
// in 100 ns units (0: spin only).
inline int64_t TimerPart100ns(int64_t remaining, int64_t frequency, double spinMs = 0.8) {
    if (remaining <= 0 || frequency <= 0) return 0;
    const double ms = static_cast<double>(remaining) * 1000.0 / static_cast<double>(frequency);
    if (ms <= spinMs) return 0;
    return std::llround((ms - spinMs) * 10000.0);
}

// --- The stall backoff ----------------------------------------------------------------------

struct BackoffSettings {
    uint32_t stalledToCount = 3;     // xrEndFrame stalls that make a second bad
    uint32_t badToLower = 2;         // bad seconds in a row that lower the cap
    double share = 0.85;             // of the rate the game reached
    uint32_t holdS = 10;             // seconds lowered (the first time)
    uint32_t mostHoldS = 120;        // the hold doubles each time, up to this
    uint32_t badWhileLowToQuit = 2;  // bad seconds while lowered: GPU load is not the cause
};

enum class Act { None, Lower, Restore, Quit };

class Backoff {
public:
    // One finished second: its stalled ends, the presents a second the game reached, and the
    // headset's rate x presents a frame (the floor of the lowered cap). Returns what changed.
    Act Tick(const BackoffSettings& b, uint32_t stalled, double presentRate, double floorRate) {
        if (quit_) return Act::None;
        const bool bad = stalled >= b.stalledToCount;
        if (cap_ > 0.0) {
            ++lowSeconds_;
            if (bad) ++badWhileLow_;
            if (badWhileLow_ >= b.badWhileLowToQuit) {
                cap_ = 0.0;
                quit_ = true;
                return Act::Quit;
            }
            if (lowSeconds_ >= hold_) {
                cap_ = 0.0;
                badRun_ = 0;
                return Act::Restore;
            }
            return Act::None;
        }
        badRun_ = bad ? badRun_ + 1 : 0;
        if (badRun_ >= b.badToLower && presentRate > 0.0) {
            double cap = presentRate * b.share;
            if (cap < floorRate) cap = floorRate;
            if (cap >= presentRate) {  // already at the floor: nothing to give
                badRun_ = 0;
                return Act::None;
            }
            cap_ = cap;
            ++lowers_;
            hold_ = lowers_ == 1 ? b.holdS : (hold_ * 2 > b.mostHoldS ? b.mostHoldS : hold_ * 2);
            if (hold_ == 0) hold_ = 1;
            lowSeconds_ = 0;
            badWhileLow_ = 0;
            badRun_ = 0;
            return Act::Lower;
        }
        return Act::None;
    }
    double Cap() const { return cap_; }  // presents a second while lowered, else 0
    bool Quit() const { return quit_; }
    uint32_t Lowers() const { return lowers_; }
    uint32_t HoldS() const { return hold_; }

private:
    double cap_ = 0.0;
    bool quit_ = false;
    uint32_t badRun_ = 0;
    uint32_t lowers_ = 0;
    uint32_t hold_ = 0;
    uint32_t lowSeconds_ = 0;
    uint32_t badWhileLow_ = 0;
};

}  // namespace tsv::fpscap
