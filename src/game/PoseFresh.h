#pragma once

// How old a pose of Jin's may be and still count as this image's (the owner, 2026-12-16, after a
// death: "the camera is all wrong and the controller is wrong").
//
// Every pose-driven part (the anchor bubble that holds the view on his neck, strict room scale,
// the lean guard and eye floor, the arms, the bow's reach, the sword in hand) asked "was his pose
// written in the last 100 ms?". The game writes his pose once a tick (twice with native stereo's
// second render), so at 10 game ticks a second or fewer, as after the respawn into the forest of
// bout 356 (114-132 ms a tick, the GPU 52-59 ms an eye), every pose was "stale" at most images:
// the bubble let go of the view ("anchor: bubble NOT USED: no fresh pose of his"), strict room
// scale waited (Jin stayed while the player's head moved: the eye 55 cm from his skull, his own
// body in view), the arms and the bow's places went unmeasured ("no pose lately").
//
// The fix: "fresh" is measured in the game's own pose gaps. A pose is fresh while it is no older
// than one and a half of the longest gap between his last poses (a second's worth), never less
// than the old 100 ms and never more than kCapMs, so a menu, a cutscene or a load (no poses at
// all) still reads stale within a third of a second. At 25 ticks a second and more nothing
// changes (the window stays 100 ms).
//
// Pure: no game, Windows or OpenXR code (pose_fresh_selftest).

#include <algorithm>
#include <cstdint>

namespace tsv::posefresh {

inline constexpr uint64_t kBaseMs = 100;  // the old window, and the shortest
inline constexpr uint64_t kCapMs = 350;   // the longest: no poses this long is a menu or a load
inline constexpr uint64_t kGapIgnoreMs = 1000;  // a gap this long is a pause, not a tick
inline constexpr uint64_t kBucketMs = 1000;     // the longest gap is kept a second or two

// The window for the longest recent gap between two poses (ms).
inline uint64_t WindowMs(uint64_t gapMs) {
    const uint64_t wanted = gapMs + gapMs / 2 + 10;
    return std::clamp<uint64_t>(wanted, kBaseMs, kCapMs);
}

// Whether a sample stamped at `tick` (0: never) is fresh at `now` for a window (ms).
inline bool Fresh(uint64_t tick, uint64_t now, uint64_t windowMs) {
    if (tick == 0) return false;
    if (now <= tick) return true;  // stamped on another thread a moment after `now` was read
    return now - tick <= windowMs;
}

// The longest gap between Jin's poses, over the current and the last second. Note() at each of
// his poses (both renders' poses count: the window must cover the longest wait for the next).
class Clock {
public:
    void Note(uint64_t now) {
        if (last_ != 0 && now > last_) {
            const uint64_t gap = now - last_;
            if (gap < kGapIgnoreMs) {
                Roll(now);
                current_ = std::max(current_, gap);
            } else {
                // A load, a menu or a cutscene: the gaps before it say nothing about the ticks
                // after it. Start again from the old window.
                current_ = previous_ = 0;
                bucketStart_ = now;
            }
        }
        if (bucketStart_ == 0) bucketStart_ = now;
        last_ = now;
    }
    uint64_t GapMs() const { return std::max(current_, previous_); }
    uint64_t WindowMs() const { return posefresh::WindowMs(GapMs()); }
    uint64_t last() const { return last_; }

private:
    void Roll(uint64_t now) {
        if (bucketStart_ == 0) {
            bucketStart_ = now;
            return;
        }
        if (now - bucketStart_ >= kBucketMs) {
            // Two seconds without a roll: the older bucket is too old to keep.
            previous_ = now - bucketStart_ >= 2 * kBucketMs ? 0 : current_;
            current_ = 0;
            bucketStart_ = now;
        }
    }

    uint64_t last_ = 0;
    uint64_t bucketStart_ = 0;
    uint64_t current_ = 0;
    uint64_t previous_ = 0;
};

}  // namespace tsv::posefresh
