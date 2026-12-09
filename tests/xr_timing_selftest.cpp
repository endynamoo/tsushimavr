// Offline checks for which captured images the headset shows and why a loop showed nothing new
// (src/render/PairPick.h), and for the XR thread's per-second timing and its log rule
// (src/xr/LoopTiming.h).
//
//   build\bin\xr_timing_selftest.exe

#include <cstdio>
#include <cstring>

#include "render/PairPick.h"
#include "xr/LoopTiming.h"

using namespace tsv;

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

pairpick::SlotInfo Mono(uint64_t fence, bool ready = true) {
    pairpick::SlotInfo s;
    s.fence = fence;
    s.ready = ready;
    return s;
}

pairpick::SlotInfo Eye(uint64_t fence, uint64_t pair, int eye, bool ready = true) {
    pairpick::SlotInfo s;
    s.fence = fence;
    s.ready = ready;
    s.pair = pair;
    s.eye = eye;
    return s;
}

void PairPicks() {
    const int none[2] = {-1, -1};
    {
        pairpick::SlotInfo slots[4] = {};
        const pairpick::Pick p = pairpick::Choose(slots, 4, none);
        Check("empty: nothing", p.why == pairpick::Why::Nothing && p.best[0] < 0 && p.best[1] < 0);
    }
    {
        pairpick::SlotInfo slots[4] = {Mono(3), Mono(5), Mono(4), {}};
        const pairpick::Pick p = pairpick::Choose(slots, 4, none);
        Check("mono: the newest", p.best[0] == 1 && p.best[1] == 1);
        Check("mono: new, one image", p.why == pairpick::Why::New && p.newImages == 1);
        const int held[2] = {1, 1};
        const pairpick::Pick again = pairpick::Choose(slots, 4, held);
        Check("mono: held again is no new image", again.why == pairpick::Why::NoNewImage);
    }
    {
        // The newest mono image's copy is not done: the older one, and the reason is the copy.
        pairpick::SlotInfo slots[3] = {Mono(4), Mono(5, false), {}};
        const int held[2] = {0, 0};
        const pairpick::Pick p = pairpick::Choose(slots, 3, held);
        Check("copy late: older kept", p.best[0] == 0 && p.why == pairpick::Why::CopyLate);
    }
    {
        // A whole pair 7/8, and the left eye of pair 9 alone: pair 7/8 is shown.
        pairpick::SlotInfo slots[4] = {Eye(7, 4, 0), Eye(8, 4, 1), Eye(9, 5, 0), {}};
        const pairpick::Pick p = pairpick::Choose(slots, 4, none);
        Check("pair: the whole one", p.best[0] == 0 && p.best[1] == 1);
        Check("pair: two new images", p.why == pairpick::Why::New && p.newImages == 2);
        const int held[2] = {0, 1};
        const pairpick::Pick again = pairpick::Choose(slots, 4, held);
        Check("pair: the other eye is awaited", again.why == pairpick::Why::WaitPartner &&
                                                    again.best[0] == 0 && again.best[1] == 1);
    }
    {
        // Pair 5's right eye is captured but its copy is not done: the copy is late.
        pairpick::SlotInfo slots[4] = {Eye(7, 4, 0), Eye(8, 4, 1), Eye(9, 5, 0),
                                       Eye(10, 5, 1, false)};
        const int held[2] = {0, 1};
        const pairpick::Pick p = pairpick::Choose(slots, 4, held);
        Check("pair: the partner's copy late counts as waiting for the partner",
              p.why == pairpick::Why::WaitPartner);
        slots[3].ready = true;
        const pairpick::Pick done = pairpick::Choose(slots, 4, held);
        Check("pair: both done, the new pair", done.why == pairpick::Why::New &&
                                                   done.best[0] == 2 && done.best[1] == 3 &&
                                                   done.newImages == 2);
    }
    {
        // The right eye rendered first: the eyes still land on their sides.
        pairpick::SlotInfo slots[2] = {Eye(11, 6, 1), Eye(12, 6, 0)};
        const pairpick::Pick p = pairpick::Choose(slots, 2, none);
        Check("pair: right first", p.best[0] == 1 && p.best[1] == 0);
    }
    {
        // A left eye with no partner at all: nothing, not a half pair.
        pairpick::SlotInfo slots[2] = {Eye(11, 6, 0), {}};
        const pairpick::Pick p = pairpick::Choose(slots, 2, none);
        Check("pair: a lone eye is not shown", p.why == pairpick::Why::Nothing);
    }
    {
        // Pair ids larger than 32 bits are kept apart.
        pairpick::SlotInfo slots[3] = {Eye(1, 0x100000001ull, 0), Eye(2, 1, 1),
                                       Eye(3, 0x100000001ull, 1)};
        const pairpick::Pick p = pairpick::Choose(slots, 3, none);
        Check("pair: 64-bit ids", p.best[0] == 0 && p.best[1] == 2);
    }
    {
        // Mono after pairs (a menu): the mono image wins when newer.
        pairpick::SlotInfo slots[3] = {Eye(1, 2, 0), Eye(2, 2, 1), Mono(3)};
        const int held[2] = {0, 1};
        const pairpick::Pick p = pairpick::Choose(slots, 3, held);
        Check("mono after pairs", p.best[0] == 2 && p.best[1] == 2 && p.newImages == 1);
    }
}

void Timing() {
    looptiming::Meter meter;
    looptiming::Second second;
    Check("first roll only starts", !meter.Roll(1000, &second));
    // 20 loops of 40 ms, mostly in the GPU wait, 15 new pairs.
    for (int i = 0; i < 20; ++i) {
        meter.Add(looptiming::Stage::Wait, 2000);
        meter.Add(looptiming::Stage::Gpu, 36000);
        meter.Add(looptiming::Stage::End, 500 + static_cast<uint32_t>(i));
        meter.AddLockWait(i == 3 ? 1000u : 0u);
        meter.EndLoop(40000, i < 15 ? looptiming::Got::New : looptiming::Got::WaitPartner, true);
    }
    Check("not yet a second", !meter.Roll(1999, &second));
    Check("a second", meter.Roll(2000, &second));
    Check("loops", second.loops == 20);
    Check("sum", second.sumUs[static_cast<int>(looptiming::Stage::Gpu)] == 20u * 36000u);
    Check("max", second.maxUs[static_cast<int>(looptiming::Stage::End)] == 519);
    Check("lock wait", second.lockWaitUs == 1000 && second.lockWaitMaxUs == 1000);
    Check("heaviest is the GPU wait",
          looptiming::Heaviest(second) == static_cast<int>(looptiming::Stage::Gpu));
    Check("got", second.got[0] == 15 && second.got[2] == 5);
    Check("worth logging (15 new)", looptiming::WorthLogging(second));
    second.captured = 76;
    second.imagesShown = 30;
    char times[1024];
    char counts[512];
    looptiming::Format(second, times, sizeof(times), counts, sizeof(counts));
    Check("times name the GPU", std::strstr(times, "most in gpu") != nullptr);
    Check("times have the lock", std::strstr(times, "lockwait 0.05/1.0") != nullptr);
    Check("counts: never shown", std::strstr(counts, "never shown 46") != nullptr);
    Check("counts: waiting", std::strstr(counts, "waiting for the other eye 5") != nullptr);

    // The new second starts empty; 72 new images is not logged; out of play is not logged.
    Check("reset", !meter.Roll(2500, &second));
    for (int i = 0; i < 72; ++i) meter.EndLoop(13000, looptiming::Got::New, true);
    Check("roll 2", meter.Roll(3000, &second));
    Check("smooth is quiet", !looptiming::WorthLogging(second));
    for (int i = 0; i < 30; ++i) meter.EndLoop(13000, looptiming::Got::New, false);
    Check("roll 3", meter.Roll(4000, &second));
    Check("out of play is quiet", !looptiming::WorthLogging(second));
    Check("nothing is quiet", !looptiming::WorthLogging(looptiming::Second{}));

    // A tiny buffer never overruns.
    char small[16];
    char smallCounts[16];
    looptiming::Format(second, small, sizeof(small), smallCounts, sizeof(smallCounts));
    Check("small buffer ends", std::strlen(small) < sizeof(small) &&
                                   std::strlen(smallCounts) < sizeof(smallCounts));
}

}  // namespace

int main() {
    PairPicks();
    Timing();
    std::printf("xr_timing_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
