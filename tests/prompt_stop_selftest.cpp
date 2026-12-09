// Offline checks for the game's time stops for a prompt in play (src/game/PromptStop.h,
// prompt_stop.txt; docs/ITEMS-AND-INVENTORY.md "Phase 1"). Bout 249: a new item's trainer
// stopped the game's time and nothing in VR could end it.

#include <cmath>
#include <cstdio>
#include <limits>

#include "game/PromptStop.h"

using namespace tsv::promptstop;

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

Entry Stop(int id, float factor = 0.0f, float rampIn = 0.4f, float hold = 1.0e6f,
           float rampOut = 0.4f, uint64_t entity = 0) {
    Entry e;
    e.entity = entity;
    e.id = id;
    e.factor = factor;
    e.rampIn = rampIn;
    e.hold = hold;
    e.rampOut = rampOut;
    return e;
}

void Parsing() {
    Check("no file: confirm", Parse("").mode == Mode::Confirm);
    Check("confirm", Parse("confirm").mode == Mode::Confirm);
    Check("release", Parse("release").mode == Mode::Release);
    Check("on is confirm", Parse("ON\r\n").mode == Mode::Confirm);
    Check("probe", Parse("probe").mode == Mode::Probe);
    Check("off", Parse(" Off ").mode == Mode::Off);
    Check("the last word wins", Parse("probe\nrelease").mode == Mode::Release);
    Check("a comment is not read", Parse("probe # off").mode == Mode::Probe);
    Check("a comment line", Parse("# off\nprobe").mode == Mode::Probe);
    Check("unknown word noted", Parse("sometimes").unknown);
    Check("unknown keeps confirm", Parse("sometimes").mode == Mode::Confirm);
    Check("known words: none unknown", !Parse("probe, off; release").unknown);
    Check("mode names", std::string(ModeName(Mode::Probe)) == "probe" &&
                            std::string(ModeName(Mode::Off)) == "off" &&
                            std::string(ModeName(Mode::Release)) == "release" &&
                            std::string(ModeName(Mode::Confirm)) == "confirm");
}

void Kinds() {
    Check("a script's stop", IsPromptStop(Stop(1)));
    Check("infinite hold", IsPromptStop(Stop(1, 0.0f, 0.0f, std::numeric_limits<float>::infinity())));
    Check("a hold of exactly the long time", IsPromptStop(Stop(1, 0.0f, 0.0f, 1.0f, 0.0f)));
    Check("the parry's slow motion (0.1) is not", !IsPromptStop(Stop(1, 0.1f, 0.1f, 1.0f, 0.3f)));
    Check("the aim's slow motion (0.1) is not", !IsPromptStop(Stop(1, 0.1f, 0.0f, 0.0f, 1.0f)));
    Check("the parry's climb back (0.25 s) is not", !IsPromptStop(Stop(1, 0.0f, 0.0f, 0.0f, 0.25f)));
    Check("a short stop is not", !IsPromptStop(Stop(1, 0.0f, 0.1f, 0.5f, 0.1f)));
    Check("a character's own is not", !IsPromptStop(Stop(1, 0.0f, 0.4f, 1.0e6f, 0.4f, 0x5A2203F4000)));
    Check("just under kStopped is", IsPromptStop(Stop(1, 0.009f)));
    Check("at kStopped is not", !IsPromptStop(Stop(1, kStopped)));
    Check("a negative factor is not", !IsPromptStop(Stop(1, -1.0f)));
    Check("a NaN factor is not", !IsPromptStop(Stop(1, std::nanf(""))));
    Check("a NaN hold is not", !IsPromptStop(Stop(1, 0.0f, 0.0f, std::nanf(""))));
    Check("no id is not", !IsPromptStop(Stop(-1)));
    Check("a speed-up is not", !IsPromptStop(Stop(1, 2.0f)));
}

void Settling() {
    Watch w;
    Entry list[3] = {Stop(7), Stop(8, 0.1f), Stop(9, 0.0f, 0.0f, 0.0f, 0.25f)};
    Decision d = w.Update(list, 3, true, 1000, Mode::Release);
    Check("one stop counted of three", d.stops == 1);
    Check("not at once", d.removeCount == 0);
    d = w.Update(list, 3, true, 1000 + kSettleMs - 1, Mode::Release);
    Check("not before the settle", d.removeCount == 0);
    d = w.Update(list, 3, true, 1000 + kSettleMs, Mode::Release);
    Check("at the settle", d.removeCount == 1 && d.remove[0] == 7);
    d = w.Update(list, 3, true, 1000 + kSettleMs + 16, Mode::Release);
    Check("once per id", d.removeCount == 0);
    d = w.Update(list + 1, 2, true, 2000, Mode::Release);
    Check("gone from the list: forgotten", w.tracked() == 0 && d.stops == 0);
    // The script adds it again under a new id: taken again after its own settle.
    Entry again[1] = {Stop(10)};
    d = w.Update(again, 1, true, 3000, Mode::Release);
    Check("a new id waits again", d.removeCount == 0);
    d = w.Update(again, 1, true, 3000 + kSettleMs, Mode::Release);
    Check("a new id is taken", d.removeCount == 1 && d.remove[0] == 10);
}

void OutOfPlay() {
    Watch w;
    Entry list[1] = {Stop(5)};
    Decision d = w.Update(list, 1, false, 0, Mode::Release);
    Check("a menu: counted, not decided", d.stops == 1 && d.removeCount == 0);
    d = w.Update(list, 1, false, 5000, Mode::Release);
    Check("a long menu: still not decided", d.removeCount == 0);
    d = w.Update(list, 1, true, 5100, Mode::Release);
    Check("back in play: the settle starts again", d.removeCount == 0);
    d = w.Update(list, 1, true, 5000 + kSettleMs, Mode::Release);
    Check("the settle counts from the last image out of play", d.removeCount == 1);
}

void Many() {
    Watch w;
    Entry list[kMostTracked + 4];
    for (int i = 0; i < kMostTracked + 4; ++i) list[i] = Stop(100 + i);
    Decision d = w.Update(list, kMostTracked + 4, true, 0, Mode::Release);
    Check("all counted", d.stops == kMostTracked + 4);
    Check("at most kMostTracked followed", w.tracked() == kMostTracked);
    d = w.Update(list, kMostTracked + 4, true, kSettleMs, Mode::Release);
    Check("the followed ones decided", d.removeCount == kMostTracked);
    // Those taken away leave the list (freed at the end of that update): the rest are followed
    // from the next one.
    d = w.Update(list + kMostTracked, 4, true, kSettleMs + 16, Mode::Release);
    Check("the taken ones freed", d.ended == kMostTracked && d.removeCount == 0);
    d = w.Update(list + kMostTracked, 4, true, kSettleMs + 32, Mode::Release);
    Check("the rest followed after", w.tracked() == 4 && d.removeCount == 0);
    d = w.Update(list + kMostTracked, 4, true, 2 * kSettleMs + 32, Mode::Release);
    Check("the rest decided", d.removeCount == 4);
    d = w.Update(nullptr, 0, true, 3 * kSettleMs, Mode::Release);
    Check("an empty list", d.stops == 0 && d.removeCount == 0 && w.tracked() == 0);
}

void Confirming() {
    Watch w;
    Entry list[1] = {Stop(3)};
    Decision d = w.Update(list, 1, true, 0, Mode::Confirm);
    Check("confirm: nothing at once", !d.tapA && d.removeCount == 0);
    d = w.Update(list, 1, true, kFirstTapMs - 1, Mode::Confirm);
    Check("confirm: no A before the card is up", !d.tapA);
    d = w.Update(list, 1, true, kFirstTapMs, Mode::Confirm);
    Check("confirm: the first A", d.tapA && d.tapFor == 3 && d.tapNumber == 1 && d.removeCount == 0);
    d = w.Update(list, 1, true, kFirstTapMs + 16, Mode::Confirm);
    Check("confirm: one A per due time", !d.tapA);
    int taps = 1;
    uint64_t t = kFirstTapMs;
    for (int i = 1; i < kMostTaps; ++i) {
        t = kFirstTapMs + static_cast<uint64_t>(i) * kTapEveryMs;
        d = w.Update(list, 1, true, t, Mode::Confirm);
        taps += d.tapA ? 1 : 0;
        Check("confirm: no removal while tapping", d.removeCount == 0);
    }
    Check("confirm: kMostTaps A in all", taps == kMostTaps);
    d = w.Update(list, 1, true, t + 1, Mode::Confirm);
    Check("confirm: no more A after the last", !d.tapA && d.removeCount == 0);
    d = w.Update(list, 1, true, kFirstTapMs + kMostTaps * kTapEveryMs, Mode::Confirm);
    Check("confirm: still there: taken away", d.removeCount == 1 && d.remove[0] == 3);
    d = w.Update(nullptr, 0, true, 9000, Mode::Confirm);
    Check("confirm: gone: one ended", d.ended == 1);

    // The card confirmed by the second A: the stop leaves the list, nothing taken away.
    Watch w2;
    w2.Update(list, 1, true, 0, Mode::Confirm);
    w2.Update(list, 1, true, kFirstTapMs, Mode::Confirm);
    d = w2.Update(list, 1, true, kFirstTapMs + kTapEveryMs, Mode::Confirm);
    Check("confirm: the second A", d.tapA && d.tapNumber == 2);
    d = w2.Update(nullptr, 0, true, kFirstTapMs + kTapEveryMs + 16, Mode::Confirm);
    Check("confirm: the game ended it", d.ended == 1 && d.removeCount == 0 && !d.tapA);

    // A menu in between: the taps start over in play.
    Watch w3;
    w3.Update(list, 1, true, 0, Mode::Confirm);
    d = w3.Update(list, 1, true, kFirstTapMs, Mode::Confirm);
    Check("menu: a first A", d.tapA);
    d = w3.Update(list, 1, false, 2000, Mode::Confirm);
    Check("menu: no A in a menu", !d.tapA);
    d = w3.Update(list, 1, true, 2000 + kFirstTapMs, Mode::Confirm);
    Check("menu: the first A again after it", d.tapA && d.tapNumber == 1);

    // Two stops: one A per update.
    Watch w4;
    Entry two[2] = {Stop(1), Stop(2)};
    w4.Update(two, 2, true, 0, Mode::Confirm);
    d = w4.Update(two, 2, true, kFirstTapMs, Mode::Confirm);
    Check("two: one A at a time", d.tapA && d.tapFor == 1);
    d = w4.Update(two, 2, true, kFirstTapMs + 16, Mode::Confirm);
    Check("two: the other's A next", d.tapA && d.tapFor == 2);

    // Probe: reported once at the settle, never an A.
    Watch w5;
    w5.Update(list, 1, true, 0, Mode::Probe);
    d = w5.Update(list, 1, true, kSettleMs, Mode::Probe);
    Check("probe: reported, no A", d.removeCount == 1 && !d.tapA);
}

}  // namespace

int main() {
    Parsing();
    Kinds();
    Settling();
    OutOfPlay();
    Many();
    Confirming();
    std::printf("prompt_stop_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
