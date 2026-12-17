// Offline checks for the frame-aware pose freshness (src/game/PoseFresh.h), with a replay of
// bout 356 (2026-12-16 11:18): play at 25 ticks a second, a death and the game's reload (no poses
// of Jin's for 14 s, its pause menu on top), the respawn into a forest at 7.6-8.8 ticks a second
// (114-132 ms a tick, the GPU 52-59 ms an eye), the VR menu and the game's pause menu again, and
// play once more.
//
//   build\bin\pose_fresh_selftest.exe

#include <cstdint>
#include <cstdio>
#include <vector>

#include "game/PoseFresh.h"

using namespace tsv::posefresh;

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok, double value = 0.0) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL %s value=%.3f\n", name, value);
    }
}

// One stretch of play: Jin posed every `gap` ms (with `jitter` ms more on every other pose), and
// the camera update (where the bubble, strict room scale and the arms ask "fresh?") just before
// each next pose: the oldest his pose ever is. Returns how many updates found it fresh, by the
// clock's window and by the old fixed 100 ms.
struct Stretch {
    int updates = 0;
    int freshNew = 0;
    int freshOld = 0;
};

Stretch Play(Clock& clock, uint64_t& now, uint64_t ms, uint64_t gap, uint64_t jitter) {
    Stretch s;
    const uint64_t end = now + ms;
    bool odd = false;
    while (now < end) {
        clock.Note(now);
        const uint64_t pose = now;
        const uint64_t next = now + gap + (odd ? jitter : 0);
        odd = !odd;
        const uint64_t update = next - 1;
        ++s.updates;
        s.freshNew += Fresh(pose, update, clock.WindowMs()) ? 1 : 0;
        s.freshOld += Fresh(pose, update, kBaseMs) ? 1 : 0;
        now = next;
    }
    return s;
}

void Units() {
    Check("window: 100 ms for short gaps", WindowMs(0) == kBaseMs);
    Check("window: 100 ms at 25 ticks a second (40 ms)", WindowMs(40) == kBaseMs);
    Check("window: 100 ms at 15 ticks a second (60 ms)", WindowMs(60) == kBaseMs);
    Check("window: a 132 ms gap is covered", WindowMs(132) >= 132 + 50, double(WindowMs(132)));
    Check("window: never past the cap", WindowMs(5000) == kCapMs);
    Check("fresh: never stamped is stale", !Fresh(0, 1000, kCapMs));
    Check("fresh: stamped after now (another thread) is fresh", Fresh(1001, 1000, kBaseMs));
    Check("fresh: at the window's edge", Fresh(1000, 1100, 100));
    Check("fresh: past the window", !Fresh(1000, 1101, 100));

    Clock clock;
    Check("clock: no poses yet: 100 ms", clock.WindowMs() == kBaseMs);
    clock.Note(1000);
    clock.Note(1120);
    Check("clock: a 120 ms gap widens it", clock.WindowMs() > kBaseMs, double(clock.WindowMs()));
    clock.Note(4000);  // a 2.9 s gap: a load or a menu, not a tick
    Check("clock: a pause's gap starts it again at 100 ms", clock.WindowMs() == kBaseMs,
          double(clock.WindowMs()));
}

// The replay of bout 356.
void Bout356() {
    Clock clock;
    uint64_t now = 1000;

    // 11:20-11:21:50: play at ~25 ticks a second, the pose every 20 ms (two renders a tick).
    const Stretch before = Play(clock, now, 60000, 20, 2);
    Check("before the death: every update fresh", before.freshNew == before.updates,
          before.freshNew);
    Check("before the death: the window stays 100 ms", clock.WindowMs() == kBaseMs,
          double(clock.WindowMs()));

    // 11:21:50 death, the fail screen, the game's reload and its pause menu: no poses for 14 s.
    const uint64_t lastPose = clock.last();
    now += 14000;
    Check("the reload: his last pose is stale (the floating screen's case)",
          !Fresh(lastPose, now, clock.WindowMs()));
    Check("the reload: stale within the cap", !Fresh(lastPose, lastPose + kCapMs + 1, kCapMs));

    // 11:22:05 the respawn, in the forest: 114-132 ms a tick, one pose a tick (6 second renders
    // a second of 23.5 ticks at 11:22:11, 9.4 of 9.4 at 11:22:21).
    const Stretch after = Play(clock, now, 20000, 114, 18);
    Check("after the respawn: the old 100 ms said stale at (nearly) every update",
          after.freshOld * 10 < after.updates, after.freshOld);
    Check("after the respawn: every update fresh now (the bubble holds the view on his neck)",
          after.freshNew >= after.updates - 1, after.freshNew);
    Check("after the respawn: the window covers the slowest tick",
          clock.WindowMs() >= 132 && clock.WindowMs() <= kCapMs, double(clock.WindowMs()));

    // 11:22:46 the VR menu, 11:22:50 the game's pause menu for 15 s: no poses.
    const uint64_t paused = clock.last();
    now += 15000;
    Check("the game's pause menu: stale (the camera not posed)",
          !Fresh(paused, now, clock.WindowMs()));

    // 11:23:07 play again in the forest, then 11:28:18 out of the forest at 25 ticks a second.
    const Stretch again = Play(clock, now, 10000, 125, 10);
    Check("play again: every update fresh", again.freshNew >= again.updates - 1, again.freshNew);
    now += 300000;  // the game's pause menu (the map) until B at 11:28:17
    const Stretch out = Play(clock, now, 5000, 40, 0);
    Check("back at 25 ticks a second: every update fresh", out.freshNew == out.updates,
          out.freshNew);
    Check("back at 25 ticks a second: the window back to 100 ms", clock.WindowMs() == kBaseMs,
          double(clock.WindowMs()));

    // A slow stretch, then fast ticks: the old long gaps leave the window within two seconds.
    Play(clock, now, 3000, 130, 0);
    Check("slow: widened", clock.WindowMs() > kBaseMs);
    Play(clock, now, 2500, 40, 0);
    Check("fast again: back to 100 ms within 2.5 s", clock.WindowMs() == kBaseMs,
          double(clock.WindowMs()));
}

}  // namespace

int main() {
    Units();
    Bout356();
    std::printf("pose_fresh_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
