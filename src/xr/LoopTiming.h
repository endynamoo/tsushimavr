#pragma once

// Where the XR thread's time goes, one second at a time (HeadTracking.cpp ThreadMain). Each
// stage of a loop is timed in microseconds; a second's sums and longest single times are kept,
// with what the frame source said about each loop (render/PairPick.h) and how many game images
// were captured. Logged only when the headset was shown fewer than kLogUnderShown new images in
// that second while in play (a fight that starves the headset), so a smooth game logs nothing.
// No Windows or game code: tested on its own (xr_timing_selftest).

#include <cstdint>
#include <cstdio>

namespace tsv::looptiming {

enum class Stage : int {
    Events,       // xrPollEvent
    Wait,         // xrWaitFrame (the runtime's pacing)
    Begin,        // xrBeginFrame
    Actions,      // PollActions: controllers, haptics, the pose work on this thread
    Locate,       // xrLocateViews and the floor
    Acquire,      // capture::Acquire (the frame source; its lock wait is counted apart too)
    Images,       // xrAcquireSwapchainImage + xrWaitSwapchainImage, both eyes
    Record,       // the command list: blit, overlays, HUD
    Submit,       // ExecuteCommandLists + Signal
    Gpu,          // the CPU waiting on the fence for this frame's GPU work
    Preview,      // the preview readback's map and the BMP (every 45 frames)
    Layers,       // the floating UI and the HUD's quads
    End,          // xrEndFrame
    Count
};

inline constexpr int kStages = static_cast<int>(Stage::Count);
inline constexpr const char* kStageNames[kStages] = {
    "events", "wait", "begin", "actions", "locate", "acquire", "images",
    "record", "submit", "gpu",  "preview", "layers", "end"};

// Fewer new images than this in a second of play: the second is logged.
inline constexpr uint32_t kLogUnderShown = 60;

// What one loop got from the frame source (PairPick.h Why, folded to the reasons logged).
enum class Got : int {
    New,          // a new image (or pair) was shown
    NoNewImage,   // nothing newer was captured than the image held
    WaitPartner,  // a newer eye was ready, its partner eye was not (AER pair incomplete)
    CopyLate,     // a newer image was captured but its copy had not finished on the GPU
    Nothing,      // no image at all (menus before the first capture, or a stall)
    Count
};
inline constexpr int kGots = static_cast<int>(Got::Count);

struct Second {
    uint32_t loops = 0;
    uint64_t sumUs[kStages] = {};
    uint32_t maxUs[kStages] = {};
    uint32_t loopMaxUs = 0;       // the longest whole loop
    uint64_t lockWaitUs = 0;      // waiting for the frame source's lock (in Acquire)
    uint32_t lockWaitMaxUs = 0;
    uint32_t got[kGots] = {};
    uint32_t inPlay = 0;          // loops that showed the game from the head
    // Filled in by the caller from capture::Stats at the second's end.
    uint64_t captured = 0;
    uint64_t imagesShown = 0;     // distinct game images shown (2 a new pair, 1 a mono image)
};

class Meter {
public:
    void Add(Stage stage, uint32_t us) {
        const int i = static_cast<int>(stage);
        if (i < 0 || i >= kStages) return;
        now_.sumUs[i] += us;
        if (us > now_.maxUs[i]) now_.maxUs[i] = us;
    }
    void AddLockWait(uint32_t us) {
        now_.lockWaitUs += us;
        if (us > now_.lockWaitMaxUs) now_.lockWaitMaxUs = us;
    }
    // At the end of each loop.
    void EndLoop(uint32_t loopUs, Got got, bool inPlay) {
        ++now_.loops;
        if (loopUs > now_.loopMaxUs) now_.loopMaxUs = loopUs;
        const int g = static_cast<int>(got);
        if (g >= 0 && g < kGots) ++now_.got[g];
        if (inPlay) ++now_.inPlay;
    }
    // True once a second has passed since the last roll (ms is any steady clock in ms): out
    // holds the finished second, and a new one starts.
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

// Whether a finished second is worth a line: mostly in play (the game from the head), and
// fewer new images shown than kLogUnderShown.
inline bool WorthLogging(const Second& s) {
    return s.loops > 0 && s.inPlay * 2 > s.loops && s.got[static_cast<int>(Got::New)] < kLogUnderShown;
}

// The stage that took the most time in the second.
inline int Heaviest(const Second& s) {
    int best = 0;
    for (int i = 1; i < kStages; ++i) {
        if (s.sumUs[i] > s.sumUs[best]) best = i;
    }
    return best;
}

// Two lines: where the time went (average per loop / longest, in ms), and the accounting.
inline void Format(const Second& s, char* times, size_t timesSize, char* counts,
                   size_t countsSize) {
    const double loops = s.loops ? static_cast<double>(s.loops) : 1.0;
    int used = std::snprintf(times, timesSize, "xr starve: %u loops (longest %.1f ms), most in %s;",
                             s.loops, s.loopMaxUs / 1000.0, kStageNames[Heaviest(s)]);
    for (int i = 0; i < kStages && used > 0 && static_cast<size_t>(used) < timesSize; ++i) {
        used += std::snprintf(times + used, timesSize - static_cast<size_t>(used), " %s %.2f/%.1f",
                              kStageNames[i], s.sumUs[i] / 1000.0 / loops, s.maxUs[i] / 1000.0);
    }
    if (used > 0 && static_cast<size_t>(used) < timesSize) {
        std::snprintf(times + used, timesSize - static_cast<size_t>(used),
                      " lockwait %.2f/%.1f ms", s.lockWaitUs / 1000.0 / loops,
                      s.lockWaitMaxUs / 1000.0);
    }
    const uint64_t dropped = s.captured > s.imagesShown ? s.captured - s.imagesShown : 0;
    std::snprintf(counts, countsSize,
                  "xr starve: captured %llu, images shown %llu, never shown %llu; loops: new %u, "
                  "no new image %u, waiting for the other eye %u, copy not done %u, nothing %u",
                  static_cast<unsigned long long>(s.captured),
                  static_cast<unsigned long long>(s.imagesShown),
                  static_cast<unsigned long long>(dropped), s.got[0], s.got[1], s.got[2], s.got[3],
                  s.got[4]);
}

}  // namespace tsv::looptiming
