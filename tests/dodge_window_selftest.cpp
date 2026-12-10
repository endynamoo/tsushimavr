// Offline checks for the perfect dodge's window, widened (src/game/DodgeWindow.h,
// dodge_counter.txt `dodge_window`, docs/DODGE-WINDOW.md).

#include <cstdio>
#include <cstring>
#include <limits>

#include "game/DodgeCounter.h"
#include "game/DodgeWindow.h"

using namespace tsv::dodgewindow;

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL: %s\n", name);
    }
}

void TestWiden() {
    // Normal difficulty: 0.0833 s = 120 ticks before an impact at 100000.
    const int impact = 100000, start = impact - 120;
    Check("widen: x1.15 makes 120 ticks 138", Widen(start, impact, 1.15f) == impact - 138);
    Check("widen: x1 leaves it", Widen(start, impact, 1.0f) == start);
    Check("widen: the start moves earlier only", Widen(start, impact, 1.15f) < start);
    Check("widen: x0.5 halves it", Widen(start, impact, 0.5f) == impact - 60);
    Check("widen: above 3 is 3", Widen(start, impact, 10.0f) == impact - 360);
    Check("widen: NaN leaves it", Widen(start, impact, std::numeric_limits<float>::quiet_NaN()) == start);
    Check("widen: no start", Widen(kNone, impact, 1.15f) == kNone);
    Check("widen: no impact", Widen(start, kNone, 1.15f) == start);
    Check("widen: a start at or after the impact is left", Widen(impact, impact, 1.15f) == impact &&
                                                              Widen(impact + 5, impact, 1.15f) == impact + 5);
    Check("widen: an absurd length is left", Widen(impact - 61 * kTicksPerSecond, impact, 1.15f) ==
                                                 impact - 61 * kTicksPerSecond);
    Check("widen: near the int's bottom it does not wrap",
          Widen(-2147483000, -2147482000, 3.0f) == -2147483000);
    // Easy: 0.1833 s = 264 ticks -> 303.6 -> 304; with a 0.05 s charm (72) inside: 336 -> 386.4 -> 386.
    Check("widen: easy rounds", Widen(impact - 264, impact, 1.15f) == impact - 304);
    Check("widen: a skill's seconds grow too", Widen(impact - 336, impact, 1.15f) == impact - 386);
}

void TestGrade() {
    Grade g;
    g.perfect = true;
    g.impact = 100000;
    g.gameStart = 100000 - 120;
    g.widenedStart = 100000 - 138;
    g.start = g.widenedStart;
    g.time = 100000 - 130;  // inside the widened, outside the game's
    g.x = 1.15f;
    Check("grade: perfect by the widening", ByWidening(g));
    char text[200];
    Describe(g, text, sizeof(text));
    Check("grade: the line", std::strcmp(text, "perfect (0.090 s before the strike; window x1.15: 0.096 s, "
                                               "the game's 0.083; by the widening)") == 0);
    g.time = 100000 - 100;
    Check("grade: inside the game's own is not by the widening", !ByWidening(g));
    g.perfect = false;
    g.time = 100000 - 446;
    Describe(g, text, sizeof(text));
    Check("grade: not perfect", std::strcmp(text, "not perfect (0.310 s before the strike; window x1.15: 0.096 s, "
                                                  "the game's 0.083)") == 0);
    Check("grade: not perfect is never by the widening", !ByWidening(g));
    Grade none;
    none.perfect = true;
    none.impact = 100000;
    none.time = 100000 - 50;
    none.start = 100000 - 120;  // the game's only (no record of the widening)
    Describe(none, text, sizeof(text));
    Check("grade: without the record the window is the game's", std::strstr(text, "0.083 s, the game's 0.083") != nullptr);
    Check("grade: without the record never by the widening", !ByWidening(none));
    Grade unknown;
    unknown.time = kNone;
    Check("grade: an unknown time still says something", Describe(unknown, text, sizeof(text)) > 0 &&
                                                             std::strstr(text, "not known") != nullptr);
}

void TestSeen() {
    Seen s;
    Check("seen: first", s.First(1, 10, 0xB14EE0));
    Check("seen: again", !s.First(1, 10, 0xB14EE0));
    Check("seen: another caller", s.First(1, 10, 0x8EA7B2));
    Check("seen: another attacker", s.First(2, 10, 0xB14EE0));
    Check("seen: another time", s.First(1, 11, 0xB14EE0));
    for (int i = 0; i < 40; ++i) s.First(100 + i, i, 0);
    Check("seen: forgotten after 32 others", s.First(1, 10, 0xB14EE0));
}

void TestFile() {
    using tsv::dodgecounter::Parse;
    using tsv::dodgecounter::Config;
    Check("file: default 1.15", Parse("").window == 1.15f && Config{}.window == kDefault);
    Check("file: dodge_window 1.3", Parse("dodge_window 1.3").window == 1.3f);
    Check("file: dodge_window=1", Parse("dodge_window=1").window == 1.0f);
    Check("file: clamped low", Parse("dodge_window 0.1").window == 0.5f);
    Check("file: clamped high", Parse("dodge_window 9").window == 3.0f);
    Check("file: junk keeps the default", Parse("dodge_window lots").window == 1.15f);
    Check("file: off keeps the window", !Parse("off dodge_window 1.2").on && Parse("off dodge_window 1.2").window == 1.2f);
    Check("file: the window changes the config", !(Parse("dodge_window 1.2") == Parse("")));
    char text[512];
    tsv::dodgecounter::Describe(Parse("dodge_window 1.25"), text, sizeof(text));
    Check("file: described", std::strstr(text, "perfect-dodge window x1.25") != nullptr);
    tsv::dodgecounter::Describe(Parse("off"), text, sizeof(text));
    Check("file: described when off", std::strstr(text, "perfect-dodge window x1.15") != nullptr);
    Check("clamp: limits", Clamp(0.0f) == kLeast && Clamp(5.0f) == kMost && Clamp(1.15f) == 1.15f &&
                               Clamp(std::numeric_limits<float>::infinity()) == kDefault);
}

}  // namespace

int main() {
    TestWiden();
    TestGrade();
    TestSeen();
    TestFile();
    std::printf("dodge_window_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
