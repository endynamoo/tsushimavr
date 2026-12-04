// Offline checks for the standoff probe's pure part (src/game/StandoffWatch.h).
//
//   build\bin\standoff_probe_selftest.exe

#include <cstdio>

#include "game/StandoffWatch.h"

using namespace tsv::standoff;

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

void TestHelper() {
    Helper a, b;
    Check("helper: equal samples are the same", Same(a, b));
    b.phase = 2;
    Check("helper: a phase change counts", !Same(a, b));
    b = a;
    b.phaseStart = 100;
    Check("helper: a new phase start counts", !Same(a, b));
    b = a;
    b.state = 3;
    Check("helper: a state change counts", !Same(a, b));
    b = a;
    b.a8 = 1;
    Check("helper: +A8 counts", !Same(a, b));
    b = a;
    b.ac = 1;
    Check("helper: +AC counts", !Same(a, b));
    Check("helper: a fresh sample has no standoff", Helper{}.phase == -1);
    Check("clock: 1440 ticks are 1 s", TicksToMs(1440) == 1000);
    Check("clock: 1.5 s", TicksToMs(2160) == 1500);
    Check("clock: negative stays negative", TicksToMs(-1440) == -1000);
    Check("clock: no overflow over a day", TicksToMs(1440LL * 86400 * 30) == 1000LL * 86400 * 30);
    Check("offsets: the helper's fields", kPhase == 0x98 && kPhaseStart == 0x9C && kState == 0xA0 &&
                                               kNextA8 == 0xA8 && kNextAC == 0xAC);
}

void TestY() {
    YWatch w;
    YEdges e = w.Update(false, false);
    Check("y: nothing at rest", !e.pressed && !e.released && !e.dropStart && !e.dropEnd);
    e = w.Update(true, true);
    Check("y: a press that passes", e.pressed && !e.dropStart);
    e = w.Update(true, true);
    Check("y: held, no edge", !e.pressed && !e.released && !e.dropStart && !e.dropEnd);
    e = w.Update(false, false);
    Check("y: a release", e.released && !e.pressed && !e.dropEnd);

    e = w.Update(true, false);
    Check("y: a press that SwordButtons drops", e.pressed && e.dropStart);
    e = w.Update(true, false);
    Check("y: still dropped, no edge", !e.dropStart && !e.dropEnd && !e.pressed);
    e = w.Update(true, true);
    Check("y: passed again while held", e.dropEnd && !e.released && !e.pressed);
    e = w.Update(true, false);
    Check("y: dropped mid-hold", e.dropStart && !e.pressed);
    e = w.Update(false, false);
    Check("y: let go ends the drop", e.released && e.dropEnd);
    e = w.Update(false, true);
    Check("y: a pass with no press is no drop", !e.pressed && !e.dropStart && !e.dropEnd);
}

}  // namespace

int main() {
    TestHelper();
    TestY();
    std::printf("standoff_probe: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
