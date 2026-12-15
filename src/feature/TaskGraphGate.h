#pragma once

// The story task graph's one gate (docs/FEATURE-BASE.md "TaskGraphGate"). Five parts write the
// game's task graph through its own request queue (OccupationGame.h RequestState/RunRequests):
// the story stamp, tutorials, fortress, overrun and occupation's crunch_occupy. A queue run
// lets the missions' rules move the story, so another part's request during the spirit start
// pushed the whole prologue forward mid-ride (bout 253) or rolled Jin back to his teens.
//
// The story stamp holds the gate for the whole spirit start (StoryStampGame.cpp); every write,
// its own included, asks here first:
//   Granted   the gate is free, or held by the writer itself
//   Queued    held by another, and the writer said it can wait: kept, in order, and handed back
//             by TakeQueued once the gate is free (only writes of the epoch asked for)
//   Refused   held by another (Why::Held), or the queue is full (Why::QueueFull)
// `firstOfKind` is set on the first decision of each (writer, verdict, why) since the holder
// last changed, so the game side logs one line per kind and never one per frame.
//
// Pure: no game or Windows code, the clock is passed in. Any thread.

#include <array>
#include <cstdint>
#include <mutex>
#include <optional>
#include <vector>

#include "feature/Arbiter.h"

namespace tsv::feature::taskgraph {

enum class Writer : uint8_t { StoryStamp, Tutorials, Fortress, Overrun, Occupation, Walkup, Count };

inline const char* WriterName(Writer w) {
    switch (w) {
        case Writer::StoryStamp: return "story stamp";
        case Writer::Tutorials: return "tutorials";
        case Writer::Fortress: return "fortress";
        case Writer::Overrun: return "overrun";
        case Writer::Occupation: return "occupation";
        case Writer::Walkup: return "walkup (bamboo repeat)";
        default: return "?";
    }
}

enum class Verdict : uint8_t { Granted, Queued, Refused, Count };
enum class Why : uint8_t { None, Held, QueueFull, Count };
// What a writer does when another holds the gate.
enum class Wait : uint8_t { Refuse, Queue };

inline const char* VerdictName(Verdict v) {
    switch (v) {
        case Verdict::Granted: return "granted";
        case Verdict::Queued: return "queued";
        case Verdict::Refused: return "REFUSED";
        default: return "?";
    }
}
inline const char* WhyText(Why w) {
    switch (w) {
        case Why::None: return "";
        case Why::Held: return "another part holds the task graph";
        case Why::QueueFull: return "the gate's queue is full";
        default: return "?";
    }
}

// One write: a state request (run false) or a queue run (run true, task and state unused).
struct Write {
    Writer who = Writer::Count;
    uintptr_t task = 0;
    int state = 0;
    bool run = false;
    uint32_t epoch = 0;  // the writer's world (a load), so a queued write never lands in another
};

struct Decision {
    Verdict verdict = Verdict::Granted;
    Why why = Why::None;
    std::optional<Writer> holder;  // who held the gate (none: free)
    bool firstOfKind = false;
    bool granted() const { return verdict == Verdict::Granted; }
};

class Gate {
public:
    static constexpr int kHoldPriority = 100;
    static constexpr size_t kMostQueued = 256;

    // `who` holds (or renews) the gate until `untilMs`, unless released first.
    Arbiter<Writer>::Lease Hold(Writer who, uint64_t nowMs, uint64_t untilMs) {
        return arbiter_.Ask(who, kHoldPriority, nowMs, untilMs);
    }
    bool Release(Writer who) { return arbiter_.Release(who); }
    std::optional<Writer> Holder(uint64_t nowMs) { return arbiter_.Owner(nowMs); }
    // May `who` start writing now (the gate free, or its own)? The pre-check before a batch.
    bool Allows(Writer who, uint64_t nowMs) { return arbiter_.Allows(who, nowMs); }

    Decision Request(Writer who, uintptr_t task, int state, uint64_t nowMs, Wait wait = Wait::Refuse,
                     uint32_t epoch = 0) {
        Write w;
        w.who = who;
        w.task = task;
        w.state = state;
        w.epoch = epoch;
        return Decide(w, nowMs, wait);
    }
    Decision RequestRun(Writer who, uint64_t nowMs, Wait wait = Wait::Refuse, uint32_t epoch = 0) {
        Write w;
        w.who = who;
        w.run = true;
        w.epoch = epoch;
        return Decide(w, nowMs, wait);
    }

    // Once the gate is free: the queued writes of `epoch`, in the order they were asked; the
    // others are dropped (counted in `dropped`). Empty while the gate is held.
    std::vector<Write> TakeQueued(uint64_t nowMs, uint32_t epoch, size_t* dropped = nullptr) {
        if (dropped) *dropped = 0;
        if (arbiter_.Owner(nowMs).has_value()) return {};
        std::lock_guard lock(mutex_);
        std::vector<Write> out;
        for (const Write& w : queue_) {
            if (w.epoch == epoch) {
                out.push_back(w);
            } else {
                if (dropped) ++*dropped;
                ++totals_.dropped;
            }
        }
        queue_.clear();
        return out;
    }
    size_t QueuedCount() const {
        std::lock_guard lock(mutex_);
        return queue_.size();
    }

    struct Totals {
        uint32_t granted = 0, queued = 0, refused = 0, dropped = 0;
    };
    Totals Counts() const {
        std::lock_guard lock(mutex_);
        return totals_;
    }

private:
    Decision Decide(const Write& w, uint64_t nowMs, Wait wait) {
        const std::optional<Arbiter<Writer>::Lease> lease = arbiter_.Current(nowMs);
        std::lock_guard lock(mutex_);
        const uint32_t serial = lease ? lease->serial : 0;
        if (serial != seenSerial_) {  // a new holder (or none): every kind may be said again
            seenSerial_ = serial;
            seen_.fill(false);
        }
        Decision d;
        if (lease) d.holder = lease->owner;
        if (!lease || lease->owner == w.who) {
            d.verdict = Verdict::Granted;
            ++totals_.granted;
        } else if (wait == Wait::Queue && queue_.size() < kMostQueued) {
            d.verdict = Verdict::Queued;
            queue_.push_back(w);
            ++totals_.queued;
        } else {
            d.verdict = Verdict::Refused;
            d.why = wait == Wait::Queue ? Why::QueueFull : Why::Held;
            ++totals_.refused;
        }
        const size_t kind = (static_cast<size_t>(w.who) * static_cast<size_t>(Verdict::Count) +
                             static_cast<size_t>(d.verdict)) *
                                static_cast<size_t>(Why::Count) +
                            static_cast<size_t>(d.why);
        d.firstOfKind = !seen_[kind];
        seen_[kind] = true;
        return d;
    }

    static constexpr size_t kKinds = static_cast<size_t>(Writer::Count) * static_cast<size_t>(Verdict::Count) *
                                     static_cast<size_t>(Why::Count);

    Arbiter<Writer> arbiter_;
    mutable std::mutex mutex_;
    std::vector<Write> queue_;
    std::array<bool, kKinds> seen_{};
    uint32_t seenSerial_ = 0;
    Totals totals_;
};

}  // namespace tsv::feature::taskgraph
