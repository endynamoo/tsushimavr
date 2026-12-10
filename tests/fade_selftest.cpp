// Offline checks for the mod's fade to black as a call (src/xr/Fade.h, Fader): the ramp to black
// and back, held while any reason is, a reason added twice, the ramp from where it is (a fade-in
// cut short by a new black), the length's clamp, the safety cap, and the reasons' names.
//
//   build\bin\fade_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>

#include "xr/Fade.h"

using namespace tsv::fade;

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

bool Near(float a, float b, float e = 0.01f) { return std::fabs(a - b) <= e; }

void TestRamp() {
    Fader f;
    Check("ramp: clear at first", Near(f.Level(0), 0.0f) && !f.Held() && !f.FullBlack(0));
    Check("ramp: a new reason", f.ToBlack("spirit", 1.0f, 1000));
    Check("ramp: held", f.Held() && f.Reasons() == 1);
    Check("ramp: at its start", Near(f.Level(1000), 0.0f));
    Check("ramp: half way", Near(f.Level(1500), 0.5f));
    Check("ramp: black at the end", Near(f.Level(2000), 1.0f) && f.FullBlack(2000));
    Check("ramp: black after", Near(f.Level(9000), 1.0f));
    Check("ramp: let go", f.FromBlack("spirit", 2.0f, 10000));
    Check("ramp: not held", !f.Held());
    Check("ramp: back from black", Near(f.Level(10000), 1.0f));
    Check("ramp: half back", Near(f.Level(11000), 0.5f) && !f.FullBlack(11000));
    Check("ramp: clear again", Near(f.Level(12000), 0.0f));
}

void TestReasons() {
    Fader f;
    f.ToBlack("a", 0.0f, 100);
    Check("reasons: 0 s is at once", Near(f.Level(100), 1.0f));
    Check("reasons: the same reason again is not new", !f.ToBlack("a", 1.0f, 200));
    Check("reasons: still one", f.Reasons() == 1);
    Check("reasons: the second ask does not restart the ramp", Near(f.Level(200), 1.0f));
    Check("reasons: a second", f.ToBlack("b", 1.0f, 300) && f.Reasons() == 2);
    f.FromBlack("a", 1.0f, 400);
    Check("reasons: held while b is", f.Held() && Near(f.Level(5000), 1.0f));
    Check("reasons: an unknown reason", !f.FromBlack("zzz", 1.0f, 500) && f.Held());
    Check("reasons: the name kept", std::strcmp(f.Reason(0), "b") == 0);
    f.FromBlack("b", 1.0f, 6000);
    Check("reasons: none left, back", !f.Held() && Near(f.Level(7000), 0.0f));
    Check("reasons: a null reason", f.ToBlack(nullptr, 1.0f, 8000) && f.FromBlack(nullptr, 1.0f, 8000));
    Fader g;
    for (int i = 0; i < kMostReasons + 3; ++i) {
        char name[8];
        std::snprintf(name, sizeof(name), "r%d", i);
        g.ToBlack(name, 0.0f, 10);
    }
    Check("reasons: at most kMostReasons kept, still held", g.Reasons() == kMostReasons && g.Held());
    Fader h;
    h.ToBlack("a-very-long-reason-name-that-goes-on-and-on-and-on", 0.0f, 1);
    Check("reasons: a long name is cut", std::strlen(h.Reason(0)) == 31);
    Check("reasons: and found again by its start",
          h.FromBlack("a-very-long-reason-name-that-goes-on-and-on-and-on", 0.0f, 2) && !h.Held());
}

void TestFromWhereItIs() {
    Fader f;
    f.ToBlack("a", 1.0f, 0);
    f.FromBlack("a", 1.0f, 1000);  // black, coming back
    Check("cut short: half back", Near(f.Level(1500), 0.5f));
    f.ToBlack("b", 1.0f, 1500);  // black again from half
    Check("cut short: from half, not from clear", Near(f.Level(1500), 0.5f));
    Check("cut short: on toward black", Near(f.Level(2000), 0.75f));
    Check("cut short: black", Near(f.Level(2500), 1.0f));
}

void TestClampAndCap() {
    Fader f;
    f.ToBlack("a", 1000.0f, 0);
    Check("clamp: a long ramp is kMostSeconds", Near(f.Level(static_cast<uint64_t>(kMostSeconds * 1000.0f)), 1.0f));
    Fader n;
    n.ToBlack("a", std::nanf(""), 0);
    Check("clamp: NaN seconds is at once", Near(n.Level(0), 1.0f));
    Fader g;
    g.ToBlack("a", 0.0f, 1000);
    Check("cap: not stuck at the cap", !g.Stuck(1000 + kMostHoldMs, kMostHoldMs));
    Check("cap: stuck after it", g.Stuck(1001 + kMostHoldMs, kMostHoldMs));
    Check("cap: never with 0", !g.Stuck(1000000000, 0));
    Check("cap: release all", g.ReleaseAll(1.0f, 200000) == 1 && !g.Held());
    Check("cap: comes back", Near(g.Level(201000), 0.0f));
    Check("cap: not stuck when let go", !g.Stuck(900000, kMostHoldMs));
}

}  // namespace

int main() {
    TestRamp();
    TestReasons();
    TestFromWhereItIs();
    TestClampAndCap();
    std::printf("fade_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
