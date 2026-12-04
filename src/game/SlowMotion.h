#pragma once

#include <cmath>
#include <cstdint>

// The game's own slow motion after a perfect parry or a perfect dodge. Pure logic, tested
// in tests/block_selftest.cpp.
//
// The game's clock has a time scale: a float at +0x149EE00, the field 0xC after the clock
// itself (+0x149EDF4). After a perfect parry (LB) or a perfect dodge (B) it is 0.1 for
// about 1 s, then climbs back to 1 over about 0.45 s. It starts 90 to 300 ms after the
// press. A pause reads 0 (from the recordings of 2026-12-02, in 8 of them).
//
// In that window the game's attack is its counter: after a parry, or its dash strike after
// a dodge. The mod presses X for a swing then (RealHit.cpp). The mod's own grade of a parry
// is not the game's: a block it called perfect did not slow the game, and X then missed.
namespace tsv::slowmotion {

inline constexpr uintptr_t kTimeScale = 0x149EE00;
inline constexpr float kSlow = 0.95f;          // below: slowed
inline constexpr uint64_t kAfterPressMs = 400;  // from the press to the start, at most

class Window {
public:
    // `scale`: the game's time scale now (NAN if it could not be read). `pressed`: the
    // tick of the last LB or B press, or 0. Returns true when a window opens.
    bool Update(float scale, uint64_t now, uint64_t pressed) {
        const bool slow = std::isfinite(scale) && scale > 0.0f && scale < kSlow;
        const bool paused = std::isfinite(scale) && scale <= 0.0f;
        bool opened = false;
        if (paused) {
            return false;  // a menu: nothing changes
        }
        if (slow && !slow_) {
            started_ = now;
            used_ = false;
            open_ = pressed != 0 && now >= pressed && now - pressed <= kAfterPressMs;
            opened = open_;
            fromPress_ = pressed ? now - pressed : 0;
        }
        if (!slow) {
            open_ = false;
        }
        slow_ = slow;
        scale_ = std::isfinite(scale) ? scale : 1.0f;
        return opened;
    }

    // In the game's slow motion after a perfect parry or dodge, and not used yet.
    bool open() const { return open_ && !used_; }
    // Slowed at all, for any reason (the enemy can not guard then).
    bool slow() const { return slow_; }
    float scale() const { return scale_; }
    uint64_t fromPress() const { return fromPress_; }
    void Use() { used_ = true; }

private:
    bool slow_ = false;
    bool open_ = false;
    bool used_ = false;
    float scale_ = 1.0f;
    uint64_t started_ = 0;
    uint64_t fromPress_ = 0;
};

}  // namespace tsv::slowmotion
