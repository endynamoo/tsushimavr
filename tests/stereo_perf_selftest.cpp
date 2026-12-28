// Native stereo's frame rate (src/game/StereoPerf.h, docs/NATIVE-STEREO.md B13-perf): its words,
// the shadow_all rule, the steps' clock and its top list, the tick window, the GPU window and the
// verdict.

#include "game/StereoPerf.h"

#include <cmath>
#include <cstdio>
#include <string>

using namespace tsv::stereoperf;

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(bool ok, const char* what) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL: %s\n", what);
    }
}

bool Near(double a, double b, double eps = 1e-6) { return std::fabs(a - b) <= eps; }

void Words_() {
    Words w = ParseWords(false, "shadow_all=1");
    Check(!w.shadowAll && w.perfLog, "no file: the defaults");
    w = ParseWords(true, "on fallback\nown_streams=1\n");
    Check(!w.shadowAll && w.perfLog, "other words: the defaults");
    w = ParseWords(true, "on\nshadow_all=1\nperf_log=0\n");
    Check(w.shadowAll && !w.perfLog, "shadow_all=1, perf_log=0");
    w = ParseWords(true, "on\r\nSHADOW_ALL on\r\n");
    Check(w.shadowAll, "upper case, a space, CRLF");
    w = ParseWords(true, "on\n# shadow_all=1\nshadow_all=1 # a note\n");
    Check(w.shadowAll, "comments");
    w = ParseWords(true, "shadow_all=1\nshadow_all=0\n");
    Check(!w.shadowAll, "the last line wins");
    w = ParseWords(true, "shadow_all=maybe\n");
    Check(!w.shadowAll, "an unknown value leaves the default");
    w = ParseWords(true, "shadow_allx=1\nshadow_maps=left\n");
    Check(!w.shadowAll, "another key is not this one");
    w = ParseWords(true, "  shadow_all = all  ");
    Check(w.shadowAll, "spaces round the '=' and `all`");
    w = ParseWords(true, "shadow_all");
    Check(!w.shadowAll, "a key alone changes nothing");
}

void ShadowRule() {
    const uintptr_t views[4] = {0x1000, 0x2000, 0x3000, 0x4000};
    Check(KeepsLeftView(0x3000, views, 4, true, true), "a shadow view with one fit: kept");
    Check(!KeepsLeftView(0x3000, views, 4, false, true), "no left fit this tick: drawn");
    Check(!KeepsLeftView(0x3000, views, 4, true, false), "cascades=each: drawn");
    Check(!KeepsLeftView(0x5000, views, 4, true, true), "another view: drawn");
    Check(!KeepsLeftView(0, views, 4, true, true), "no view: drawn");
    Check(!KeepsLeftView(0x1000, views, 0, true, true), "no views known: drawn");
}

void Steps_() {
    StepClock c;
    c.Add(3, 100);
    c.Add(3, 50);
    c.Add(10, 400);
    c.Add(7, 150);
    c.Add(20, 150);
    c.Add(-1, 999);
    c.Add(kMostSteps, 999);
    c.Add(5, -4);
    Check(c.Total() == 850, "the total (bad indices and times left out)");
    Check(c.runs[3] == 2 && c.ticks[3] == 150, "a step's sum and runs");
    int top[6] = {};
    int n = TopSteps(c, 6, top);
    Check(n == 4, "four steps ran");
    Check(top[0] == 10, "the largest first");
    Check(top[1] == 3 && top[2] == 7 && top[3] == 20, "ties by the lower index");
    n = TopSteps(c, 2, top);
    Check(n == 2 && top[0] == 10 && top[1] == 3, "only the two largest");
    StepClock empty;
    Check(TopSteps(empty, 6, top) == 0, "nothing ran");
    c.Clear();
    Check(c.Total() == 0 && c.runs[10] == 0, "cleared");
}

void Ticks() {
    TickWindow w;
    TickParts p;
    p.period = 0;
    w.Add(p);
    Check(w.ticks == 0, "a tick without a period is not counted");
    p.period = 100;
    p.firstHalf = 60;
    p.calls = 30;
    p.ours = 5;
    p.pre = 3;
    p.hook = 2;
    w.Add(p);
    p.period = 140;
    w.Add(p);
    Check(w.ticks == 2 && w.period == 240 && w.worstPeriod == 140, "two ticks");
    Check(w.firstHalf == 120 && w.calls == 60 && w.ours == 10, "their parts");
    w.Clear();
    Check(w.ticks == 0 && w.period == 0, "cleared");
}

PresentMark Mark(double signalMs, double doneMs, bool right, double perMs = 10.0) {
    PresentMark m;
    m.signal = static_cast<int64_t>(signalMs * perMs);
    m.done = static_cast<int64_t>(doneMs * perMs);
    m.right = right;
    m.ours = static_cast<int64_t>(0.5 * perMs);
    m.present = static_cast<int64_t>(1.0 * perMs);
    return m;
}

void Gpu() {
    const double perMs = 10.0;
    // GPU-bound: each present done well after its signal; left 12 ms, right 13 ms of GPU.
    GpuWindow g;
    double done = 30.0;
    for (int i = 0; i < 40; ++i) {
        const bool right = (i % 2) == 1;
        done += right ? 13.0 : 12.0;
        g.Add(Mark(done - 20.0, done, right), perMs);
    }
    Check(g.presents == 40 && g.right == 20, "counted");
    Check(Near(g.BehindShare(), 1.0), "always behind");
    Check(Judge(g) == Bound::Gpu, "GPU-bound");
    Check(g.DryShare() == 0.0, "never out of work: each image was given before the last was done");
    Check(Near(g.EyeMs(0), 12.0, 1e-3) && Near(g.EyeMs(1), 13.0, 1e-3), "each eye's GPU time");
    Check(g.intervals[0] == 19 && g.intervals[1] == 20, "the first present has no interval");
    Check(Near(g.latencyMs / g.presents, 20.0, 1e-3), "the latency");
    Check(Near(g.oursMs / g.presents, 0.5, 1e-3) && Near(g.presentMs / g.presents, 1.0, 1e-3),
          "the present's parts");
    Check(Near(PairsPerSecond(g.EyeMs(0), g.EyeMs(1), 0.0), 40.0, 1e-2), "the GPU allows 40");
    Check(Near(PairsPerSecond(10.0, 10.0, 25.0), 40.0, 1e-6), "the tick, when slower");
    Check(PairsPerSecond(0.0, 0.0, 0.0) == 0.0, "nothing known");
    // Clear keeps the last done, so the next window's first interval is measured.
    g.Clear();
    Check(g.presents == 0 && g.haveLast, "cleared, the last done kept");
    done += 12.0;
    g.Add(Mark(done - 5.0, done, false), perMs);
    Check(g.intervals[0] == 1 && Near(g.EyeMs(0), 12.0, 1e-3), "the interval across windows");

    // CPU-bound: done at once after the signal.
    GpuWindow c;
    for (int i = 0; i < 30; ++i) {
        const double t = 20.0 * i;
        c.Add(Mark(t, t + 0.2, (i % 2) == 1), perMs);
    }
    Check(Judge(c) == Bound::Cpu, "CPU-bound");
    Check(c.DryShare() > 0.95, "nearly all the time out of work");
    Check(c.intervals[0] == 0 && c.intervals[1] == 0, "no GPU time while not behind");
    // Mixed, and too few.
    GpuWindow m;
    for (int i = 0; i < 30; ++i) {
        const double t = 20.0 * i;
        m.Add(Mark(t, t + ((i % 2) ? 5.0 : 0.2), false), perMs);
    }
    Check(Judge(m) == Bound::Cpu, "half behind, out of work most of the time: the game's thread");
    // 90 images a second held by the cap, each 9.3 ms of GPU work given at its end (bout407's menus,
    // called GPU-bound until 2026-12-28): behind at every present, and 1.8 ms of 11.1 out of work.
    GpuWindow capped;
    for (int i = 0; i < 60; ++i) capped.Add(Mark(11.1 * i, 11.1 * i + 9.3, false), perMs);
    Check(Near(capped.BehindShare(), 1.0) && Judge(capped) == Bound::Mixed, "held by the cap: not the GPU alone");
    // The same at 6 ms of work: the GPU waits for the images.
    GpuWindow idle;
    for (int i = 0; i < 60; ++i) idle.Add(Mark(11.1 * i, 11.1 * i + 6.0, false), perMs);
    Check(Judge(idle) == Bound::Cpu && Near(idle.DryShare(), 5.1 / 11.1, 0.01), "the GPU waits for the images");
    GpuWindow few;
    few.Add(Mark(0, 10, false), perMs);
    Check(Judge(few) == Bound::Unknown, "too few presents");
    GpuWindow none;
    none.Add(Mark(0, 10, false), 0.0);
    Check(none.presents == 0, "no clock: nothing counted");
    Check(BoundName(Bound::Gpu)[0] != 0 && BoundName(Bound::Unknown)[0] != 0, "names");
}

}  // namespace

namespace {

// Busy and waiting (2026-12-28): the thread's CPU cycles against the time, 4 cycles a clock tick.
void Busy() {
    StepClock c;
    Check(c.Busy(3, 4.0) < 0.0, "a step whose cycles were not read");
    c.AddBusy(3, 1000, 4000);
    c.AddBusy(3, 1000, 0);
    Check(Near(c.Busy(3, 4.0), 0.5, 1e-9), "half its time it waited");
    c.AddBusy(4, 100, 500);
    Check(Near(c.Busy(4, 4.0), 1.0, 1e-9), "never over all of it");
    Check(c.Busy(3, 0.0) < 0.0 && c.Busy(kMostSteps, 4.0) < 0.0, "no rate, or no such step");
    TickParts p;
    p.period = 3000;
    p.firstHalf = 1500;
    p.calls = 1400;
    p.firstCycles = 5400;
    p.secondCycles = 2800;
    TickWindow w;
    w.Add(p);
    w.Add(p);
    Check(Near(TickWindow::Share(w.firstCycles, w.firstHalf, 4.0), 0.9, 1e-9), "the first half's share");
    Check(Near(TickWindow::Share(w.secondCycles, w.calls, 4.0), 0.5, 1e-9), "the second render's share");
    Check(TickWindow::Share(1, 0, 4.0) == 0.0, "no time");
    p.period = 0;
    w.Add(p);
    Check(w.ticks == 2 && w.firstCycles == 10800, "a tick with no first half is left out");
}

}  // namespace

int main() {
    Busy();
    Words_();
    ShadowRule();
    Steps_();
    Ticks();
    Gpu();
    std::printf("stereo_perf_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
