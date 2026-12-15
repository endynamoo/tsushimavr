// Offline checks for the headset's refresh rate asked of the runtime and the loop's 10 s check
// (src/xr/RefreshRate.h): headset_rate.txt, the rate picked (never lower), and the verdicts on
// the 12-14 Virtual Desktop numbers.
//
//   build\bin\refresh_rate_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>

#include "xr/RefreshRate.h"

using namespace tsv::refreshrate;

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

bool Near(double a, double b) { return std::fabs(a - b) <= 1e-3; }

void ParseFile() {
    Settings s = Parse(false, "");
    Check("parse: no file asks for the period's rate", !s.there && s.ask == Ask::Period);
    s = Parse(true, "");
    Check("parse: an empty file is the default", s.there && s.ask == Ask::Period);
    s = Parse(true, "max\n");
    Check("parse: max", s.ask == Ask::Max);
    s = Parse(true, "KEEP");
    Check("parse: keep, any case", s.ask == Ask::Keep);
    s = Parse(true, "120 # a comment max\n");
    Check("parse: a number, the comment left out", s.ask == Ask::Hz && Near(s.hz, 120.0));
    s = Parse(true, "5\n");
    Check("parse: a number out of range is left out", s.ask == Ask::Period);
}

void Picks() {
    const float quest[] = {72.0f, 80.0f, 90.0f, 120.0f};
    Settings def = Parse(true, "");
    // The 12-14 lock seen through the extension: refresh 72, period 90: ask for 90.
    Check("pick: the period's 90 over a 72 refresh", Near(Pick(def, quest, 4, 72.0, 90.0), 90.0));
    // The runtime agrees with its period: nothing to ask.
    Check("pick: 90 and 90: nothing", Pick(def, quest, 4, 90.0, 90.0) == 0.0);
    // The refresh not known: ask for the period's rate.
    Check("pick: refresh not known: the period's", Near(Pick(def, quest, 4, 0.0, 90.0), 90.0));
    // No period yet: nothing.
    Check("pick: no period: nothing", Pick(def, quest, 4, 72.0, 0.0) == 0.0);
    // The period's rate not listed: nothing.
    Check("pick: period not listed: nothing", Pick(def, quest, 4, 72.0, 100.0) == 0.0);
    // Never lower: a refresh above the period's rate is kept.
    Check("pick: never below the refresh", Pick(def, quest, 4, 120.0, 90.0) == 0.0);
    Settings max = Parse(true, "max");
    Check("pick: max", Near(Pick(max, quest, 4, 90.0, 90.0), 120.0));
    Check("pick: max already there: nothing", Pick(max, quest, 4, 120.0, 120.0) == 0.0);
    Settings n = Parse(true, "80");
    Check("pick: a number below the period's rate is refused", Pick(n, quest, 4, 72.0, 90.0) == 0.0);
    Check("pick: a number above the refresh", Near(Pick(n, quest, 4, 72.0, 72.0), 80.0));
    Settings n2 = Parse(true, "100");
    Check("pick: a number takes the nearest listed", Near(Pick(n2, quest, 4, 72.0, 72.0), 90.0));
    Settings keep = Parse(true, "keep");
    Check("pick: keep asks nothing", Pick(keep, quest, 4, 72.0, 90.0) == 0.0);
    Check("pick: nothing listed", Pick(def, nullptr, 0, 72.0, 90.0) == 0.0);
}

void Verdicts() {
    // tsushimavr.3.log 16:14:30: 72 loops a second, period 90 Hz, wait 0.00, end 11.68 ms.
    Window w;
    w.seconds = 10.0;
    w.loops = 720;
    w.periodHz = 90.0;
    w.waitMs = 0.0;
    w.endMs = 11.68 * 720;
    Check("verdict: the 12-14 run is paced in xrEndFrame", Judge(w) == Verdict::EndPaced);
    // The same with the extension saying 72: the runtime's own refresh is lower.
    w.fbHz = 72.0;
    Check("verdict: the runtime's refresh at 72", Judge(w) == Verdict::RuntimeLower);
    // tsushimavr.10.log: a 72 Hz headset at 72: keeps it.
    Window k;
    k.seconds = 10.0;
    k.loops = 719;
    k.periodHz = 72.0;
    k.waitMs = 10.0 * 719;
    k.endMs = 0.1 * 719;
    Check("verdict: 72 at 72 keeps it", Judge(k) == Verdict::Keeps);
    // The loop's own work too long: wait and end short.
    Window o;
    o.seconds = 10.0;
    o.loops = 600;
    o.periodHz = 90.0;
    o.waitMs = 0.5 * 600;
    o.endMs = 1.0 * 600;
    Check("verdict: own work", Judge(o) == Verdict::OwnWork);
    Window none;
    Check("verdict: an empty window", Judge(none) == Verdict::None);
    char line[640];
    Format(w, line, sizeof(line));
    Check("format: names the loop's rate", std::strstr(line, "72.0/s") != nullptr);
    Check("format: names the lock", std::strstr(line, "REFRESH LOCK") != nullptr);
}

}  // namespace

int main() {
    ParseFile();
    Picks();
    Verdicts();
    std::printf("refresh_rate_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
