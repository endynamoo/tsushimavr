#pragma once

// Native stereo's frame rate (docs/NATIVE-STEREO.md B13-perf, 2026-12-14). Where a pair's time
// goes, measured every 10 s while `on` runs, and the savings, each its own word in
// native_stereo.txt (read with the rest of the file, twice a second), all left out by default
// until seen in the headset. No game or Windows code here: tests/stereo_perf_selftest.cpp.
// StereoPerfGame.cpp measures the game with it, and only when native stereo was installed at
// start (native_stereo.txt with `on`): without the file nothing here runs.
//
// What the logs said before this (2026-12-12/13, the owner's runs, RX 9070 XT, Quest 3 over
// Virtual Desktop, headset 72 Hz):
// - 2688x2880 an eye (resolution.txt `eye 100`): 38.8 pairs/s, steady to 0.3 for minutes
//   (25.8 ms a pair); the second render 12.9-13.2 ms on the game's thread, so the first half
//   of the tick (the simulation and the left eye's render) about 12.8 ms.
// - 2960x3168 (`eye 110`): 25-36 pairs/s, the second render 13-20 ms.
// - 2560x1440 (the game's own size): 50-60 pairs/s, the second render 8-9 ms.
// Both renders cost the same, and a render grows with its pixels: about 3.5-4 ms a render that
// does not depend on the size plus about 1.2 ms a million pixels [estimate: two sizes, a line
// through them]. At the headset's size most of a pair is each eye's own pixels (not shared
// work); the part that does not grow with the size is where shared work can be.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>

namespace tsv::stereoperf {

// --- The words ---------------------------------------------------------------------------------

struct Words {
    // shadow_all=1: the second render (the right eye) draws none of frame view's four shadow
    // views again (the sun's and the three others fitted from the main camera, SyncStereo.h
    // kShadowViews): the right eye samples the maps the left eye drew a moment before. Only
    // while cascades=left (the default) has put the right eye's fit back to the left eye's in
    // this tick, so the maps are the ones the right eye would have drawn (one fit). It includes
    // the sun's (as shadow_maps=left does). shadow_all=0 (the default): as before.
    bool shadowAll = false;
    // perf_log=0: the 10 s line `B13 10 s:` is not written (the timing is still kept; it costs
    // two clock reads a call). perf_log=1 (the default): written while `on` runs.
    bool perfLog = true;
};

inline std::string PerfLower(std::string s) {
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return s;
}

inline bool PerfYes(const std::string& v) {
    return v == "1" || v == "on" || v == "yes" || v == "all";
}
inline bool PerfNo(const std::string& v) {
    return v == "0" || v == "off" || v == "no" || v == "none";
}

// The words of native_stereo.txt this module reads; every other line is left to the others
// ('#' starts a comment, `key=value` or `key value`).
inline Words ParseWords(bool there, const std::string& text) {
    Words w;
    if (!there) return w;
    size_t at = 0;
    while (at <= text.size()) {
        size_t end = text.find_first_of("\r\n", at);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(at, end - at);
        at = end + 1;
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        const size_t first = line.find_first_not_of(" \t");
        if (first != std::string::npos) {
            line = PerfLower(line.substr(first));
            line.resize(line.find_last_not_of(" \t") + 1);
            std::string key = line, value;
            const size_t split = line.find_first_of("= \t");
            if (split != std::string::npos) {
                key = line.substr(0, split);
                const size_t from = line.find_first_not_of("= \t", split);
                value = from == std::string::npos ? std::string() : line.substr(from);
            }
            if (key == "shadow_all") {
                if (PerfYes(value)) w.shadowAll = true;
                else if (PerfNo(value)) w.shadowAll = false;
            } else if (key == "perf_log") {
                if (PerfYes(value)) w.perfLog = true;
                else if (PerfNo(value)) w.perfLog = false;
            }
        }
        if (end == text.size()) break;
    }
    return w;
}

// shadow_all=1: whether a cascade of `view` (its +0xA0) is left off the second render's list.
// `views` are the four shadow views' addresses (base + kShadowViews), `leftFit` that the left
// render's fit of this tick was taken and `fitPutBack` that cascades=left holds (the right
// eye's fit is the left eye's).
inline bool KeepsLeftView(uintptr_t view, const uintptr_t* views, int count, bool leftFit,
                          bool fitPutBack) {
    if (!view || !leftFit || !fitPutBack) return false;
    for (int i = 0; i < count; ++i) {
        if (views[i] == view) return true;
    }
    return false;
}

// --- The second render's steps -----------------------------------------------------------------

// The second render's calls timed one by one (the clock's ticks), summed over 10 s.
inline constexpr int kMostSteps = 96;  // the calls (at most 80, SyncStereoGame.cpp) and the tail
inline constexpr uint32_t kBusyEvery = 8;  // the steps' cycles are read in one render of so many

struct StepClock {
    int64_t ticks[kMostSteps] = {};
    uint32_t runs[kMostSteps] = {};
    // Of the runs whose thread's CPU cycles were read too (one render in kBusyEvery): their time,
    // and the cycles. A step that works has as many as its time holds; one that waits has few.
    int64_t busyTicks[kMostSteps] = {};
    uint64_t busyCycles[kMostSteps] = {};
    void AddBusy(int step, int64_t t, uint64_t cycles) {
        if (step < 0 || step >= kMostSteps || t < 0) return;
        busyTicks[step] += t;
        busyCycles[step] += cycles;
    }
    // The share of the step's time its thread was running, 0 to 1; below 0 when not read.
    double Busy(int step, double cyclesPerTick) const {
        if (step < 0 || step >= kMostSteps || busyTicks[step] <= 0 || cyclesPerTick <= 0.0) return -1.0;
        return std::min(1.0, static_cast<double>(busyCycles[step]) /
                                 (static_cast<double>(busyTicks[step]) * cyclesPerTick));
    }
    void Add(int step, int64_t t) {
        if (step < 0 || step >= kMostSteps || t < 0) return;
        ticks[step] += t;
        ++runs[step];
    }
    int64_t Total() const {
        int64_t s = 0;
        for (const int64_t t : ticks) s += t;
        return s;
    }
    void Clear() { *this = StepClock{}; }
};

// The `n` steps with the most time (largest first; ties by the lower index), written to `out`;
// the count written (steps that never ran are left out).
inline int TopSteps(const StepClock& c, int n, int* out) {
    int all[kMostSteps];
    int count = 0;
    for (int i = 0; i < kMostSteps; ++i) {
        if (c.runs[i] != 0) all[count++] = i;
    }
    std::stable_sort(all, all + count, [&c](int a, int b) { return c.ticks[a] > c.ticks[b]; });
    const int m = std::min(n, count);
    for (int i = 0; i < m; ++i) out[i] = all[i];
    return m < 0 ? 0 : m;
}

// --- The tick ---------------------------------------------------------------------------------

// One tick with a second render, in the clock's ticks: from the frame end's hook of the tick
// before to this one's (`period`), the first half (the simulation and the left eye's render:
// from the end of the last second render to this frame end), the hook's own work before the
// second render (`hook`), the checks before its calls (`pre`), our own work around the calls
// (`ours`), the calls (`calls`).
// `firstCycles` and `secondCycles`: the CPU cycles the game's thread itself ran in the first half,
// and from this frame end to the second render's end: the rest of that time it waited.
struct TickParts {
    int64_t period = 0, firstHalf = 0, hook = 0, pre = 0, ours = 0, calls = 0;
    uint64_t firstCycles = 0, secondCycles = 0;
};

struct TickWindow {
    uint64_t ticks = 0;
    int64_t period = 0, firstHalf = 0, hook = 0, pre = 0, ours = 0, calls = 0;
    int64_t worstPeriod = 0;
    uint64_t firstCycles = 0, secondCycles = 0;
    // The share of `time` ticks the thread was running, 0 to 1.
    static double Share(uint64_t cycles, int64_t time, double cyclesPerTick) {
        if (time <= 0 || cyclesPerTick <= 0.0) return 0.0;
        return std::min(1.0, static_cast<double>(cycles) / (static_cast<double>(time) * cyclesPerTick));
    }
    void Add(const TickParts& p) {
        if (p.period <= 0) return;
        ++ticks;
        period += p.period;
        firstHalf += p.firstHalf;
        hook += p.hook;
        pre += p.pre;
        ours += p.ours;
        calls += p.calls;
        firstCycles += p.firstCycles;
        secondCycles += p.secondCycles;
        worstPeriod = std::max(worstPeriod, p.period);
    }
    void Clear() { *this = TickWindow{}; }
};

// --- The presents and the GPU -----------------------------------------------------------------

// One present: when the mod signalled its fence on the present queue (just after the
// swapchain's Present returned), when the GPU passed it, whether it was the second render's
// (the right eye), and the times of the mod's own present work and of the Present call.
struct PresentMark {
    int64_t signal = 0;
    int64_t done = 0;
    bool right = false;
    int64_t ours = 0;     // the mod's work in the Present hook (capture, the cap's wait, ...)
    int64_t present = 0;  // the swapchain's Present itself (it blocks when the queue is full)
};

// The GPU is called behind at a present when it passed the fence more than kBehindMs after it
// was signalled: it still had this image's work (or older) to do when the CPU had finished it.
inline constexpr double kBehindMs = 1.0;

struct GpuWindow {
    uint64_t presents = 0, behind = 0, right = 0;
    double latencyMs = 0.0, worstLatencyMs = 0.0;
    // While behind: the time between the GPU passing the last present's fence and this one's,
    // that is the GPU's time for this image (left or right) when it never ran dry in between.
    uint64_t intervals[2] = {0, 0};
    double intervalMs[2] = {0.0, 0.0};
    double oursMs = 0.0, presentMs = 0.0, worstPresentMs = 0.0;
    // How long the GPU can have been out of work before each image (2026-12-28): from when it passed
    // the last image to when this one's Present returned, all of its work given by then. At most: the
    // work is given in the last moments before the Present. `behind` alone cannot tell: the game gives
    // a whole image at once at its end, so the GPU is always still drawing it at the Present, also
    // when it had nothing to do before (menus held at 90 by our cap were called GPU-bound).
    double dryMs = 0.0, spanMs = 0.0;
    int64_t lastDone = 0;
    bool haveLast = false;

    void Add(const PresentMark& m, double ticksPerMs) {
        if (ticksPerMs <= 0.0) return;
        ++presents;
        if (m.right) ++right;
        const double lat = static_cast<double>(m.done - m.signal) / ticksPerMs;
        latencyMs += std::max(0.0, lat);
        worstLatencyMs = std::max(worstLatencyMs, lat);
        oursMs += static_cast<double>(m.ours) / ticksPerMs;
        const double p = static_cast<double>(m.present) / ticksPerMs;
        presentMs += p;
        worstPresentMs = std::max(worstPresentMs, p);
        if (haveLast && m.done > lastDone) {
            spanMs += static_cast<double>(m.done - lastDone) / ticksPerMs;
            dryMs += std::max(0.0, static_cast<double>(m.signal - lastDone) / ticksPerMs);
        }
        const bool isBehind = lat > kBehindMs;
        if (isBehind) ++behind;
        if (isBehind && haveLast && m.done > lastDone) {
            const int e = m.right ? 1 : 0;
            ++intervals[e];
            intervalMs[e] += static_cast<double>(m.done - lastDone) / ticksPerMs;
        }
        lastDone = m.done;
        haveLast = true;
    }
    double BehindShare() const {
        return presents ? static_cast<double>(behind) / static_cast<double>(presents) : 0.0;
    }
    // The share of the time the GPU can have been out of work, 0 to 1.
    double DryShare() const { return spanMs > 0.0 ? std::min(1.0, dryMs / spanMs) : 0.0; }
    double EyeMs(int e) const { return intervals[e] ? intervalMs[e] / intervals[e] : 0.0; }
    void Clear() {
        const int64_t keep = lastDone;
        const bool had = haveLast;
        *this = GpuWindow{};
        lastDone = keep;
        haveLast = had;
    }
};

// What holds the pairs back, from a window: the GPU (behind at most presents), or the game's
// thread (the GPU waits for it), or not known (too few presents).
enum class Bound : uint8_t { Unknown, Gpu, Cpu, Mixed };

inline constexpr double kDryLittle = 0.05;  // out of work for less than this: it never waited
inline constexpr double kDryMuch = 0.25;    // for more: the images came too slowly for it

inline Bound Judge(const GpuWindow& g) {
    if (g.presents < 20) return Bound::Unknown;
    const double s = g.BehindShare();
    const double dry = g.DryShare();
    if (s <= 0.2 || dry >= kDryMuch) return Bound::Cpu;
    if (s >= 0.8 && dry <= kDryLittle) return Bound::Gpu;
    return Bound::Mixed;
}

inline const char* BoundName(Bound b) {
    switch (b) {
        case Bound::Gpu: return "the GPU (it always had the next image waiting)";
        case Bound::Cpu: return "the game's thread or the cap (the GPU waited for images)";
        case Bound::Mixed: return "both by turns";
        default: return "not known (too few presents)";
    }
}

// The pair rate the measured parts allow: the slower of the GPU's two eyes and the game's tick.
inline double PairsPerSecond(double gpuLeftMs, double gpuRightMs, double tickMs) {
    const double gpu = gpuLeftMs + gpuRightMs;
    const double ms = std::max(gpu, tickMs);
    return ms > 0.0 ? 1000.0 / ms : 0.0;
}

}  // namespace tsv::stereoperf
