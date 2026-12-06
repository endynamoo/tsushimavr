#pragma once

// Which game save slot was loaded, and when (docs/CRUNCH-SAVE.md "Slot detection"). No game
// code, so tests/crunch_save_selftest.cpp checks it on its own; game/CrunchSaveGame.cpp
// feeds it from the hooks and the game's clock.
//
// The game reads a .sav file through NxSave (its Read, +0x4731E0) and then loads the area:
// its clock (+0x149EDF4, 1440 a second) restarts (docs/RE-NOTES.md "The clock"). A read of a
// game slot is only a candidate (the load menu may read files it does not load: not known
// yet); the load is taken as done at the next restart of the clock within kWindowMs, with
// the last slot read. A restart with no read before it is a death, a fast travel or a load
// from memory: the state is kept, and it is logged.
//
// The same clock, while it runs, advances the mod's play clock (raid timers).

#include <cstdint>
#include <string>

namespace tsv::crunch::save {

class SlotTracker {
public:
    static constexpr uint64_t kWindowMs = 120000;
    static constexpr int32_t kTicksPerSecond = 1440;
    static constexpr int32_t kMaxStep = kTicksPerSecond * 10;  // larger jumps are not play

    void OnRead(const std::string& slot, uint64_t nowMs) {
        candidate_ = slot;
        readAt_ = nowMs;
    }

    struct Tick {
        double played = 0.0;      // seconds of play since the last tick
        bool restarted = false;   // the game's clock restarted: an area load
        std::string loaded;       // the slot loaded, if the restart follows a read
    };

    Tick OnClock(int32_t clock, uint64_t nowMs) {
        Tick t;
        if (!haveClock_) {
            haveClock_ = true;
            last_ = clock;
            return t;
        }
        if (clock < last_) {
            t.restarted = true;
            if (!candidate_.empty() && nowMs - readAt_ <= kWindowMs) {
                t.loaded = candidate_;
            }
            candidate_.clear();
        } else if (last_ >= 0 && static_cast<int64_t>(clock) - last_ <= kMaxStep) {
            // Below 0 is "not set" (-14400) or a fresh area: not play yet.
            t.played = static_cast<double>(static_cast<int64_t>(clock) - last_) /
                       kTicksPerSecond;
        }
        last_ = clock;
        return t;
    }

    const std::string& Candidate() const { return candidate_; }

private:
    bool haveClock_ = false;
    int32_t last_ = 0;
    std::string candidate_;
    uint64_t readAt_ = 0;
};

}  // namespace tsv::crunch::save
