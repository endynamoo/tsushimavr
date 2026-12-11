// Offline checks for the game's frame-rate cap (src/xr/FpsCap.h): fps_cap.txt, the target rate,
// the pacing grid, the timer/spin split and the stall backoff.
//
//   build\bin\fps_cap_selftest.exe

#include <cmath>
#include <cstdio>

#include "xr/FpsCap.h"

using namespace tsv::fpscap;

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL %s\n", name);
    }
}

bool Near(double a, double b, double eps = 1e-6) { return std::fabs(a - b) <= eps; }

constexpr uint64_t k72HzNs = 13888889;  // what VDXR gives for 72 Hz
constexpr int64_t kQpc = 10000000;      // QueryPerformanceFrequency on Windows 10+

void ParseFile() {
    Settings s = Parse(false, "off");
    Check("parse: no file is on, auto, no backoff", s.on && s.rate == 0.0 && !s.backoff);
    s = Parse(true, "");
    Check("parse: empty file is the defaults", s.on && s.rate == 0.0 && !s.backoff);
    s = Parse(true, "off\n");
    Check("parse: off", !s.on);
    s = Parse(true, "on\nrate 120\nbackoff off\n");
    Check("parse: rate and backoff", s.on && s.rate == 120.0 && !s.backoff);
    s = Parse(true, "rate=90 # a comment rate 300\n");
    Check("parse: key=value and comments", s.rate == 90.0);
    s = Parse(true, "RATE Auto\n");
    Check("parse: rate auto", s.rate == 0.0);
    s = Parse(true, "rate 5\n");
    Check("parse: rate out of range is auto", s.rate == 0.0);
    s = Parse(true, "100");
    Check("parse: a bare number is the rate", s.rate == 100.0 && s.on);
    s = Parse(true, "cap off\nbackoff 0");
    Check("parse: cap off, backoff 0", !s.on && !s.backoff);
}

void Targets() {
    const Settings s;
    Check("refresh: 72 Hz", Near(RefreshHz(k72HzNs), 72.0, 1e-3));
    Check("refresh: unknown", RefreshHz(0) == 0.0 && RefreshHz(1000) == 0.0);
    Check("target: alternating eyes 2 x 72", Near(Target(s, k72HzNs, true), 144.0, 1e-3));
    Check("target: one image 1 x 72", Near(Target(s, k72HzNs, false), 72.0, 1e-3));
    Check("target: 90 Hz alternating", Near(Target(s, 11111111, true), 180.0, 1e-3));
    Check("target: no headset rate, no cap", Target(s, 0, true) == 0.0);
    Settings off;
    off.on = false;
    Check("target: off", Target(off, k72HzNs, true) == 0.0);
    Settings fixed;
    fixed.rate = 120.0;
    Check("target: a fixed rate needs no headset", Target(fixed, 0, true) == 120.0);
    Check("target: backoff lowers", Near(Target(s, k72HzNs, true, 85.0), 85.0));
    Check("target: backoff never raises", Near(Target(s, k72HzNs, false, 100.0), 72.0, 1e-3));
    Check("interval: 144 at 10 MHz", IntervalTicks(144.0, kQpc) == 69444);
    Check("interval: none", IntervalTicks(0.0, kQpc) == 0);
}

uint64_t PeriodOf(double hz) { return static_cast<uint64_t>(1e9 / hz + 0.5); }

void Refresh() {
    RefreshTracker r;
    const Settings s;
    Check("refresh: unknown at first", r.Hz() == 0.0 && r.PeriodNs() == 0);
    Check("refresh: the first period is taken", r.Update(k72HzNs) && Near(r.Hz(), 72.0, 1e-3));
    Check("refresh: 144 at 72 Hz", Near(Target(s, r.PeriodNs(), true), 144.0, 1e-2));
    // Jitter (+-0.3 ms a frame) never moves it.
    bool moved = false;
    for (int i = 0; i < 500; ++i) {
        const uint64_t p = k72HzNs + (i % 2 ? 300000 : -300000) * (i % 3 == 0 ? 0 : 1);
        if (r.Update(p)) moved = true;
    }
    Check("refresh: jitter keeps 72", !moved && Near(r.Hz(), 72.0, 1e-3));
    // One odd period (a late frame) does not either.
    Check("refresh: one odd period", !r.Update(PeriodOf(36.0)) && Near(r.Hz(), 72.0, 1e-3));
    // 72 -> 90: held after 30 frames in a row at 90.
    bool changed = false;
    int at = -1;
    for (int i = 0; i < 40 && !changed; ++i) {
        changed = r.Update(PeriodOf(90.0));
        if (changed) at = i;
    }
    Check("refresh: 72 -> 90 after 30 frames", changed && at == 29 && Near(r.Hz(), 90.0, 1e-3));
    Check("refresh: 180 at 90 Hz", Near(Target(s, r.PeriodNs(), true), 180.0, 1e-2) &&
                                       Near(Target(s, r.PeriodNs(), false), 90.0, 1e-2));
    // 90 -> 120, broken once by a 90 frame: the run starts again.
    for (int i = 0; i < 20; ++i) r.Update(PeriodOf(120.0));
    r.Update(PeriodOf(90.0));
    changed = false;
    at = -1;
    for (int i = 0; i < 40 && !changed; ++i) {
        changed = r.Update(PeriodOf(120.0));
        if (changed) at = i;
    }
    Check("refresh: 90 -> 120, the run restarted", changed && at == 29 && Near(r.Hz(), 120.0, 1e-3));
    Check("refresh: 240 at 120 Hz", Near(Target(s, r.PeriodNs(), true), 240.0, 1e-2));
    // The runtime's event is taken at once; the same rate again is no change.
    Check("refresh: the FB event at once", r.Force(72.0) && Near(r.Hz(), 72.0));
    Check("refresh: the same rate is no change", !r.Force(72.0) && !r.Force(0.0));
    Check("refresh: 144 again", Near(Target(s, r.PeriodNs(), true), 144.0, 1e-2));
    // A set rate in fps_cap.txt overrides the headset's.
    Settings fixed;
    fixed.rate = 100.0;
    Check("refresh: a set rate overrides", Target(fixed, r.PeriodNs(), true) == 100.0);
}

void Pacing() {
    Pacer p;
    const int64_t iv = IntervalTicks(144.0, kQpc);
    Check("pacer: no cap never waits", p.Next(500, 0) == 500);
    int64_t now = 1000000;
    Check("pacer: the first present does not wait", p.Next(now, iv) == now);
    // A fast game (1 ms a frame): each deadline one interval after the last.
    int64_t last = now;
    bool steady = true;
    for (int i = 0; i < 1000; ++i) {
        now = (i == 0 ? now : last) + 10000;  // 1 ms of work after the last present
        const int64_t d = p.Next(now, iv);
        if (d != last + iv) steady = false;
        last = d > now ? d : now;
    }
    Check("pacer: a fast game presents exactly on the grid", steady);
    // 1000 presents over 1000 intervals: the rate is the cap, no drift.
    Check("pacer: no drift", last == 1000000 + 1000 * iv);

    // A little late (half an interval): the grid keeps its phase, the next wait is shorter.
    const int64_t grid = last + iv;
    const int64_t late = grid + iv / 2;
    Check("pacer: late within an interval keeps the grid", p.Next(late, iv) == grid);
    Check("pacer: and the next deadline is on the grid", p.Next(late + 1000, iv) == grid + iv);
    // A hitch (100 ms): no catch-up burst, the grid starts again.
    const int64_t hitch = grid + iv + 1000000;
    Check("pacer: a hitch restarts the grid", p.Next(hitch, iv) == hitch);
    Check("pacer: one interval after the restart", p.Next(hitch + 100, iv) == hitch + iv);
    // A new interval (the mode changed): the grid starts again.
    const int64_t iv72 = IntervalTicks(72.0, kQpc);
    const int64_t t = hitch + iv;
    Check("pacer: a new interval restarts", p.Next(t, iv72) == t);
    Check("pacer: the new interval", p.Next(t + 10, iv72) == t + iv72);
    // A slow game (slower than the cap) never waits.
    Pacer slow;
    int64_t s = 0;
    slow.Next(s, iv);
    bool neverWaits = true;
    for (int i = 0; i < 100; ++i) {
        s += iv * 2 + 3;  // half the cap's rate
        if (slow.Next(s, iv) > s) neverWaits = false;
    }
    Check("pacer: a game slower than the cap never waits", neverWaits);
    // A game a little slower than the cap (0.9 x the interval late each frame, within one
    // interval): presents keep coming at its own rate, the waits are none.
    Pacer near;
    int64_t n = 0;
    near.Next(n, iv);
    bool noWait = true;
    for (int i = 0; i < 100; ++i) {
        n += iv + iv / 10;
        if (near.Next(n, iv) > n) noWait = false;
    }
    Check("pacer: a game just under the cap never waits", noWait);
}

void Timer() {
    Check("timer: nothing to wait", TimerPart100ns(0, kQpc) == 0);
    Check("timer: under the spin, spin only", TimerPart100ns(5000, kQpc) == 0);  // 0.5 ms
    // 5 ms: 4.2 ms on the timer, 0.8 ms spun.
    Check("timer: 5 ms", TimerPart100ns(50000, kQpc) == 42000);
}

void Backoffs() {
    const BackoffSettings b;
    Backoff off;
    Check("backoff: one bad second does nothing", off.Tick(b, 5, 100.0, 72.0) == Act::None);
    Check("backoff: two lower the cap", off.Tick(b, 5, 100.0, 72.0) == Act::Lower);
    Check("backoff: 85% of the rate reached", Near(off.Cap(), 85.0));
    for (uint32_t i = 1; i < b.holdS; ++i) off.Tick(b, 0, 85.0, 72.0);
    Check("backoff: held", off.Cap() > 0.0);
    Check("backoff: restored after the hold", off.Tick(b, 0, 85.0, 72.0) == Act::Restore &&
                                                  off.Cap() == 0.0);
    off.Tick(b, 4, 100.0, 72.0);
    Check("backoff: lowered again", off.Tick(b, 4, 100.0, 72.0) == Act::Lower &&
                                        off.HoldS() == 2 * b.holdS && off.Lowers() == 2);
    off.Tick(b, 3, 85.0, 72.0);
    Check("backoff: stalls while lowered: quit", off.Tick(b, 6, 85.0, 72.0) == Act::Quit &&
                                                     off.Quit() && off.Cap() == 0.0);
    Check("backoff: off for good", off.Tick(b, 9, 100.0, 72.0) == Act::None &&
                                       off.Tick(b, 9, 100.0, 72.0) == Act::None);

    Backoff floor;
    floor.Tick(b, 5, 80.0, 72.0);
    Check("backoff: never below the headset's rate", floor.Tick(b, 5, 80.0, 72.0) == Act::Lower &&
                                                         Near(floor.Cap(), 72.0));
    Backoff atFloor;
    atFloor.Tick(b, 5, 70.0, 72.0);
    Check("backoff: at the floor already, nothing", atFloor.Tick(b, 5, 70.0, 72.0) ==
                                                        Act::None && atFloor.Cap() == 0.0);
    Backoff broken;
    broken.Tick(b, 5, 100.0, 72.0);
    broken.Tick(b, 0, 100.0, 72.0);
    Check("backoff: needs bad seconds in a row", broken.Tick(b, 5, 100.0, 72.0) == Act::None);

    // The hold doubles up to the most.
    Backoff grow;
    uint32_t holds = 0;
    for (int round = 0; round < 8; ++round) {
        grow.Tick(b, 5, 100.0, 72.0);
        grow.Tick(b, 5, 100.0, 72.0);
        holds = grow.HoldS();
        for (uint32_t i = 0; i < holds; ++i) grow.Tick(b, 0, 85.0, 72.0);
    }
    Check("backoff: the hold stops at the most", holds == b.mostHoldS && !grow.Quit());
}

}  // namespace

int main() {
    ParseFile();
    Targets();
    Refresh();
    Pacing();
    Timer();
    Backoffs();
    std::printf("fps_cap_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
