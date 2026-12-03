#pragma once

#include <cstdint>

// The pure part of the standoff probe (StandoffProbe.h, docs/STANDOFF-PLAN.md step 1): what
// is read from the game's CStandoffHelper, when a sample counts as a change, and the edges of
// Y before and after SwordButtons. No game code; tested in tests/standoff_probe_selftest.cpp.
namespace tsv::standoff {

// The one static CStandoffHelper (the lea rcx at +0x728AF9) and its fields [static].
inline constexpr uintptr_t kHelper = 0x34836C0;
inline constexpr uintptr_t kPhase = 0x98;       // -1, or 0 to 5
inline constexpr uintptr_t kPhaseStart = 0x9C;  // game clock when the phase started
inline constexpr uintptr_t kState = 0xA0;       // set by +0x735B70 SetState(helper, state)
inline constexpr uintptr_t kNextA8 = 0xA8;      // beside the state, meaning unknown
inline constexpr uintptr_t kNextAC = 0xAC;
inline constexpr uintptr_t kGameClock = 0x1489DF4;  // int, 1/1440 s
inline constexpr int kTicksPerSecond = 1440;
inline constexpr uintptr_t kLocalHero = 0x34C6F20;  // Jin (MoreAttackers.cpp)

struct Helper {
    int32_t phase = -1;
    int32_t phaseStart = 0;
    int32_t state = 0;
    uint32_t a8 = 0;
    uint32_t ac = 0;
};

inline bool Same(const Helper& a, const Helper& b) {
    return a.phase == b.phase && a.phaseStart == b.phaseStart && a.state == b.state &&
           a.a8 == b.a8 && a.ac == b.ac;
}

// Game-clock ticks as milliseconds (negative stays negative).
inline int64_t TicksToMs(int64_t ticks) { return ticks * 1000 / kTicksPerSecond; }

// Y as the player's buttons ask for it (before SwordButtons) and as SwordButtons passes it.
struct YEdges {
    bool pressed = false;    // the player's Y went down
    bool released = false;   // the player's Y went up
    bool dropStart = false;  // the player holds Y and SwordButtons keeps it from the game
    bool dropEnd = false;    // that stopped (Y let go, or passed again)
};

class YWatch {
public:
    YEdges Update(bool asked, bool passed) {
        YEdges e;
        e.pressed = asked && !asked_;
        e.released = !asked && asked_;
        const bool dropped = asked && !passed;
        e.dropStart = dropped && !dropped_;
        e.dropEnd = !dropped && dropped_;
        asked_ = asked;
        dropped_ = dropped;
        return e;
    }

private:
    bool asked_ = false;
    bool dropped_ = false;
};

}  // namespace tsv::standoff
