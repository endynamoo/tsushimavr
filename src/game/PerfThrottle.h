#pragma once

// perf/game-thread (2026-12-14): the throttles the perf meter's first reading led to, pure so
// perf_meter_selftest tests them.
//
// RepeatGate: the heap tripwire's checks at the mod's events (HeapWatchGame.cpp). A check reads
// ~620 of the heap's pages and ~2700 links on the game's thread; the events that come every tick
// (a ragdoll's pose written at each of its pose jobs, a severed head's seam) asked for one each
// tick. Now a NEW kind of event checks at once, as before; the same kind again checks at most
// once in kRepeatMs. The 500 ms sweep is unchanged, so every write is still checked within half
// a second.

#include <cstdint>

namespace tsv::perfthrottle {

class RepeatGate {
public:
    static constexpr int kKinds = 16;

    explicit RepeatGate(uint64_t repeatMs) : repeatMs_(repeatMs) {}

    // `what` names the event (a literal: compared by address). True: check now.
    bool Due(const void* what, uint64_t nowMs) {
        int oldest = 0;
        for (int i = 0; i < kKinds; ++i) {
            if (kinds_[i].what == what) {
                if (nowMs >= kinds_[i].ms && nowMs - kinds_[i].ms < repeatMs_) return false;
                kinds_[i].ms = nowMs;
                return true;
            }
            if (!kinds_[i].what || kinds_[i].ms < kinds_[oldest].ms) oldest = i;
            if (!kinds_[i].what) break;
        }
        kinds_[oldest].what = what;
        kinds_[oldest].ms = nowMs;
        return true;
    }

private:
    struct Kind {
        const void* what = nullptr;
        uint64_t ms = 0;
    };
    uint64_t repeatMs_;
    Kind kinds_[kKinds];
};

}  // namespace tsv::perfthrottle
