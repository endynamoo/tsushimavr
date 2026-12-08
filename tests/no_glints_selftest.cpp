// Offline checks for no_glints.txt and attack_tell.txt (src/game/NoGlints.h): the switches,
// the refused fire, the red/blue choice, the tell's patterns and when it is felt.

#include <cstdint>
#include <cstdio>
#include <string>

#include "game/NoGlints.h"

using namespace tsv::noglints;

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

void TestNoGlints() {
    Check("glints: no file refuses them", ParseNoGlints(false, ""));
    Check("glints: an empty file refuses them", ParseNoGlints(true, "") && ParseNoGlints(true, "\r\n"));
    Check("glints: on refuses them", ParseNoGlints(true, "on"));
    Check("glints: off shows them", !ParseNoGlints(true, "off") && !ParseNoGlints(true, " OFF\r\n"));
    Check("glints: off in a comment is not off", ParseNoGlints(true, "# off\n"));
}

void TestStateToRun() {
    Check("state: a fire is stopped when on", StateToRun(true, kFire) == kStop);
    Check("state: a fire stays when off", StateToRun(false, kFire) == kFire);
    Check("state: arming is never touched", StateToRun(true, 0) == 0);
    Check("state: a stop is never touched", StateToRun(true, kStop) == kStop);
    Check("state: other states pass", StateToRun(true, 2) == 2 && StateToRun(true, 7) == 7);
}

void TestTell() {
    TellSettings none = ParseTell(false, "");
    Check("tell: no file is on", none.on && none.red.empty() && none.blue.empty());
    Check("tell: an empty file is on", ParseTell(true, "").on);
    Check("tell: off", !ParseTell(true, "off\r\n").on);
    TellSettings named = ParseTell(true, "red 0xAB12  # a brute\nblue cd34\nred zz\nmore");
    Check("tell: red named", named.red.size() == 1 && named.red[0] == 0xAB12);
    Check("tell: blue named, no 0x", named.blue.size() == 1 && named.blue[0] == 0xCD34);
    Check("tell: bad words counted", named.errors == 2);
    Check("tell: 64-bit effects", ParseTell(true, "red 0xE21FBA0B9378E526").red[0] ==
                                      0xE21FBA0B9378E526ull);
    Check("tell: 0 is not an effect", ParseTell(true, "red 0").red.empty());
}

void TestClassify() {
    const TellSettings none;
    Check("kind: cannot block is red", Classify(none, 1, 2, -1) == Kind::Red);
    Check("kind: ordinary is blue", Classify(none, 1, 2, 0) == Kind::Blue);
    Check("kind: by skill is blue", Classify(none, 1, 2, 1) == Kind::Blue);
    Check("kind: not asked is blue", Classify(none, 1, 2, 99) == Kind::Blue);
    TellSettings named = ParseTell(true, "red 0x10 blue 0x20 blue 0x30");
    Check("kind: a named red effect wins", Classify(named, 0x10, 0, 0) == Kind::Red);
    Check("kind: a named blue effect wins", Classify(named, 0x20, 0, -1) == Kind::Blue);
    Check("kind: a named thing", Classify(named, 0x99, 0x30, -1) == Kind::Blue);
}

void TestPatterns() {
    const Pattern red = PatternOf(Kind::Red), blue = PatternOf(Kind::Blue);
    Check("pattern: red is two pulses", red.count == 2 && red.gapMs > red.ms);
    Check("pattern: blue is one short pulse", blue.count == 1 && blue.ms < red.ms);
    Check("pattern: red is stronger", red.strength > blue.strength);
    Check("pattern: strengths in 0..1", red.strength <= 1.0f && blue.strength > 0.0f);
    Check("pattern: names", std::string(Name(Kind::Red)) == "red" &&
                                std::string(Name(Kind::Blue)) == "blue");
}

void TestShouldTell() {
    Check("tell: an enemy at Jin", ShouldTell(true, 0x2000, 0x1000, 0x1000));
    Check("tell: off is never", !ShouldTell(false, 0x2000, 0x1000, 0x1000));
    Check("tell: Jin's own windup is never", !ShouldTell(true, 0x1000, 0x1000, 0x1000));
    Check("tell: at someone else is never", !ShouldTell(true, 0x2000, 0x3000, 0x1000));
    Check("tell: no Jin is never", !ShouldTell(true, 0x2000, 0, 0));
    Check("tell: no attacker is never", !ShouldTell(true, 0, 0x1000, 0x1000));
}

void TestCode() {
    Check("code: SetState's bytes start with push rbx", kSetStateBytes[0] == 0x40 &&
                                                         kSetStateBytes[1] == 0x53);
    Check("code: SetState keeps 0xA0", kSetStateBytes[7] == 0xA0);
    Check("code: the windup's fields", kWindupGadget == 0x10 && kWindupState == 0x30 &&
                                           kWindupThing == 0x38 && kWindupEffect == 0x40);
}

}  // namespace

int main() {
    TestNoGlints();
    TestStateToRun();
    TestTell();
    TestClassify();
    TestPatterns();
    TestShouldTell();
    TestCode();
    std::printf("no_glints_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
