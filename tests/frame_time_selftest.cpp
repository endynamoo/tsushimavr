// Offline checks for the frame-time meter (src/core/FrameTime.h, docs/FRAME-TIME.md): the stamps, the
// threads' busy shares, what a command list is by its draws, a pair's summary, and when one is taken.
//
//   build\bin\frame_time_selftest.exe

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "core/FrameTime.h"

using namespace tsv::frametime;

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
bool Near(double a, double b) { return std::fabs(a - b) <= 1e-6; }

void Words() {
    Check("words: lists", WordIn("lists\n", "lists"));
    Check("words: any case, beside another", WordIn("on LISTS", "lists"));
    Check("words: not inside a word", !WordIn("playlists listsx", "lists"));
    Check("words: none", !WordIn("", "lists"));
}

void Stamps() {
    Check("stamps: ms", Near(StampMs(1000, 101000, 100000000), 1.0));
    Check("stamps: not written", StampMs(0, 5, 100) < 0.0);
    Check("stamps: out of order", StampMs(10, 5, 100) < 0.0);
    Check("stamps: nonsense is not a time", StampMs(1, 1000000, 100) < 0.0);
    GpuSum s;
    s.Add(1.0);
    s.Add(3.0);
    Check("sum: each, worst", Near(s.Each(), 2.0) && Near(s.worst, 3.0) && s.lists == 2);
    Check("sum: the share of the window", Near(s.Share(0.01), 0.4));
}

void Threads() {
    Check("busy: cycles to ms", Near(BusyMs(1000, 4001000, 4000.0), 1000.0));
    Check("busy: no rate", BusyMs(0, 10, 0.0) == 0.0);
    std::vector<ThreadUse> v(3);
    v[0].name = "idle";
    v[1].name = "game";
    v[1].busyMs = 9000.0;
    v[2].name = "ours";
    v[2].ours = true;
    v[2].priority = -2;
    v[2].busyMs = 100.0;
    const std::string s = DescribeThreads(v, 10000.0, 2);
    Check("threads: the sum in cores", s.find("3 threads keep 0.91 cores busy, the mod's own 1 of them 0.010") == 0);
    Check("threads: the busiest first", s.find("(% of a core): game 90%, ours 1%;") != std::string::npos);
    Check("threads: the mod's with their priority", s.find("the mod's: ours 1.0% (priority -2)") != std::string::npos);
    Check("threads: no window", DescribeThreads(v, 0.0, 2) == "no window");
}

ListNote Drawn(uint32_t w, uint32_t h, uint32_t colour, uint32_t depth, uint32_t draws) {
    ListNote n;
    n.Bind({w, h, colour, depth});
    for (uint32_t i = 0; i < draws; ++i) n.Draw();
    n.Settle();
    return n;
}

void Kinds() {
    // The sizes of the draw trace of 2026-12-16: the world at 1792 x 1920, the output 2688 x 2880.
    const uint32_t w = 1792, h = 1920;
    Check("kind: a shadow map", WorkOf(Drawn(3072, 3072, 0, 40, 9), w, h) == Work::Shadow);
    Check("kind: the world", WorkOf(Drawn(w, h, 10, 20, 9), w, h) == Work::View);
    Check("kind: the world's depth alone", WorkOf(Drawn(w, h, 0, 20, 9), w, h) == Work::View);
    Check("kind: a full pass", WorkOf(Drawn(w, h, 10, 0, 1), w, h) == Work::Full);
    Check("kind: half size", WorkOf(Drawn(896, 960, 10, 40, 1), w, h) == Work::Reduced);
    Check("kind: the output", WorkOf(Drawn(2688, 2880, 28, 0, 21), w, h) == Work::Output);
    Check("kind: no draws", WorkOf(ListNote{}, w, h) == Work::Compute);
    ListNote n;
    n.Bind({w, h, 10, 20});
    n.Draw();
    n.Bind({896, 960, 10, 0});
    n.Draw();
    n.Draw();
    n.Bind({w, h, 10, 20});
    n.Draw();
    n.Settle();
    Check("note: the target with the most draws in a row", n.most.width == 896 && n.mostDraws == 2 && n.draws == 4);
}

void Pair() {
    std::vector<ListRun> runs;
    const auto add = [&runs](bool right, double from, double to, const ListNote& note, Work ours = Work::Count) {
        ListRun r;
        r.right = right;
        r.begin = from;
        r.end = to;
        r.note = note;
        r.noted = true;
        r.ours = ours;
        runs.push_back(r);
    };
    add(false, 0.0, 2.0, Drawn(3072, 3072, 0, 40, 500));
    add(false, 2.0, 8.0, Drawn(1792, 1920, 10, 20, 700));
    add(false, 3.0, 4.0, ListNote{}, Work::Eyes);  // over the game's, from its own queue
    add(true, 9.0, 12.0, Drawn(1792, 1920, 10, 20, 700));
    add(true, 12.0, 12.5, Drawn(2688, 2880, 28, 0, 20));
    const PairSummary s = Summarize(runs);
    Check("pair: the render size", s.renderW == 1792 && s.renderH == 1920);
    Check("pair: each image without the mod's own", Near(s.imageMs[0], 8.0) && Near(s.imageMs[1], 3.5));
    Check("pair: by kind", Near(s.image[0][static_cast<int>(Work::Shadow)], 2.0) &&
                               Near(s.image[0][static_cast<int>(Work::Eyes)], 1.0) &&
                               Near(s.image[1][static_cast<int>(Work::Output)], 0.5));
    Check("pair: the span, and what is covered", Near(s.spanMs, 12.5) && Near(s.coveredMs, 11.5));
    const std::string longest = DescribeLongest(runs, 2);
    Check("longest: first the world's", longest.find(" #1 L q0 6.00 ms (700 of 700 draws into 1792x1920") == 0);
    Check("pair: a line that fits the log", DescribePair(s).size() < 1500);
    Check("pair: nothing", DescribeLongest({}, 5) == " none");
}

void Samples() {
    Sampler s;
    Check("sampler: not wanted", !s.OnPresent(true, 60000, false) && s.Now() == Phase::Idle);
    Check("sampler: starts after a right image only", !s.OnPresent(false, 60000, true));
    Check("sampler: notes first", s.OnPresent(true, 60000, true) && s.Now() == Phase::Noting);
    s.OnPresent(false, 60010, true);
    Check("sampler: a pair later still noting", !s.OnPresent(true, 60030, true));
    Check("sampler: then takes", s.OnPresent(true, 60060, true) && s.Now() == Phase::Taking);
    Check("sampler: over the left image", !s.OnPresent(false, 60075, true) && s.Now() == Phase::Taking);
    Check("sampler: to the right one", s.OnPresent(true, 60090, true) && s.Now() == Phase::Reading);
    Check("sampler: waits to be read", !s.OnPresent(true, 60120, true) && s.Now() == Phase::Reading);
    Check("sampler: turned off, it still waits", !s.OnPresent(true, 60150, false) && s.Now() == Phase::Reading);
    s.Read();
    Check("sampler: the next 10 s later", !s.OnPresent(true, 69000, true) && s.OnPresent(true, 70000, true));
    Check("sampler: turned off while noting", s.OnPresent(false, 70010, false) && s.Now() == Phase::Idle);
}

}  // namespace

int main() {
    Words();
    Stamps();
    Threads();
    Kinds();
    Pair();
    Samples();
    std::printf("frame_time_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
