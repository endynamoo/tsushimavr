// Offline checks for the seamless boot (src/game/SeamlessBoot.h): seamless_boot.txt, the stages
// from the boot to Jin, each way the black lifts early, and the fade-in curve.
//
//   build/bin/seamless_boot_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "game/SeamlessBoot.h"

using namespace tsv::seamless;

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

Settings On() {
    int bad = 0;
    return Parse("", true, &bad);
}

// Ticks every 11 ms (about 90 frames a second) from `from` to `to`, with the same inputs; the
// last step. `changes` counts the stage changes.
Step Run(Machine& m, uint64_t from, uint64_t to, bool projection, float alpha, uint64_t bSince = 0,
         bool canFade = true, int* changes = nullptr) {
    Step last;
    for (uint64_t t = from; t <= to; t += 11) {
        const Step s = m.Tick(t, projection, alpha, bSince, false, canFade);
        if (s.changed && changes) ++*changes;
        last = s;
    }
    return last;
}

void TestFile() {
    int bad = -1;
    Settings s = Parse("", false, &bad);
    Check("file: no file is off (S1)", !s.on && bad == 0);
    s = Parse("", true, &bad);
    Check("file: an empty file is on", s.on && bad == 0);
    Check("file: the defaults", s.fadeMs == 1000 && s.settleMs == 250 && s.limitMs == 40000 && s.delayMs == 200);
    s = Parse("off\n", true, &bad);
    Check("file: off", !s.on && bad == 0);
    s = Parse("off\non # back on\n", true, &bad);
    Check("file: the last word wins", s.on && bad == 0);
    s = Parse("fade 1.5\r\nsettle 0.5\r\nlimit 30\r\ndelay 0.4  # a comment\r\n", true, &bad);
    Check("file: numbers", s.on && bad == 0 && s.fadeMs == 1500 && s.settleMs == 500 && s.limitMs == 30000 &&
                               s.delayMs == 400);
    s = Parse("FADE 2\nOff\n", true, &bad);
    Check("file: any case", !s.on && s.fadeMs == 2000 && bad == 0);
    s = Parse("fade 3\nfade x\nlimit 5\nhello\nfade 1 2\nsettle -1\n", true, &bad);
    Check("file: out of range or not understood changes nothing", s.on && bad == 6 && s.fadeMs == 1000 &&
                                                                      s.limitMs == 40000 && s.settleMs == 250);
    s = Parse("# only a comment\n\n   \n", true, &bad);
    Check("file: comments and blank lines", s.on && bad == 0);
}

void TestCurve() {
    Check("curve: black before", FadeBlack(-5.0, 1000.0) == 1.0f && FadeBlack(0.0, 1000.0) == 1.0f);
    Check("curve: exactly 0 at the end", FadeBlack(1000.0, 1000.0) == 0.0f && FadeBlack(5000.0, 1000.0) == 0.0f);
    Check("curve: no fade time is a cut", FadeBlack(0.0, 0.0) == 0.0f);
    bool monotone = true;
    float last = 1.0f;
    for (int i = 0; i <= 1000; ++i) {
        const float b = FadeBlack(static_cast<double>(i), 1000.0);
        monotone = monotone && b <= last && b >= 0.0f && b <= 1.0f;
        last = b;
    }
    Check("curve: monotone, 0..1", monotone);
    // Smooth ends: the first and last 2 % move very little.
    Check("curve: soft start", 1.0f - FadeBlack(20.0, 1000.0) < 0.001f);
    Check("curve: soft end", FadeBlack(980.0, 1000.0) < 0.01f);
    // The light (1 - black) rises as u^2.2: half-way, u = 0.5, light about 0.218.
    Check("curve: half-way", std::fabs((1.0f - FadeBlack(500.0, 1000.0)) - 0.2176f) < 0.002f);
}

void TestNames() {
    Check("names: all", std::strcmp(StageName(Stage::Off), "off") == 0 &&
                            std::strcmp(StageName(Stage::Hold), "hold") == 0 &&
                            std::strcmp(StageName(Stage::FadeIn), "fadein") == 0 &&
                            std::strcmp(StageName(Stage::Done), "done") == 0);
}

void TestOff() {
    Machine m;
    m.Start(Parse("", false, nullptr), true, 1000);
    Check("off: no stage", m.stage() == Stage::Off && !m.Holding() && m.Black(1000) == 0.0f && m.Hud());
    m.NoteTitleRow(2000, true);
    Check("off: no load", !m.TakeLoad(5000));
    Check("off: ticks change nothing", !m.Tick(6000, true, 0.0f, 0, false, true).changed);
}

// The 12:29 start, as the research timed it (ms since an arbitrary 0).
void TestSave() {
    Machine m;
    m.Start(On(), true, 0);
    Check("save: hold at once", m.stage() == Stage::Hold && m.Holding() && m.Black(0) == 1.0f && !m.Hud());
    Run(m, 0, 4000, false, 1.0f);
    Check("save: still hold on the boot", m.stage() == Stage::Hold);
    m.NoteTitleRow(6600, false);  // the labels
    m.NoteTitleRow(6650, true);   // Continue
    Step s = m.Tick(6660, false, 1.0f, 0, false, true);
    Check("save: Continue -> title", s.changed && s.stage == Stage::Title);
    Check("save: no load before the delay", !m.TakeLoad(6800));
    Check("save: the load at 0.2 s", m.TakeLoad(6850));
    Check("save: the load once", !m.TakeLoad(6900));
    m.NoteLoad(6851, true);
    s = m.Tick(6870, false, 1.0f, 0, false, true);
    Check("save: loading", s.changed && s.stage == Stage::Loading && m.Holding());
    // The title's menu camera and the loading screen: no player image, black stays.
    for (uint64_t t = 6880; t < 15000; t += 11) {
        m.NoteImage(t, false, false);
        m.Tick(t, false, 1.0f, 0, false, true);
    }
    Check("save: black through the loading", m.stage() == Stage::Loading && m.Black(15000) == 1.0f);
    // The first player image, then the projection; the game's fade still at 1.
    m.NoteImage(15000, true, false);
    Run(m, 15000, 15100, true, 1.0f);
    Check("save: waits for the game's fade", m.stage() == Stage::Loading);
    s = m.Tick(15111, true, 0.05f, 0, false, true);
    Check("save: ready -> settle", s.changed && s.stage == Stage::Settle && m.Holding() && !m.Hud());
    Check("save: ready alpha kept", std::fabs(m.readyAlpha() - 0.05f) < 1e-6f);
    Run(m, 15122, 15350, true, 0.0f);
    Check("save: settle holds 0.25 s", m.stage() == Stage::Settle);
    s = Run(m, 15361, 15372, true, 0.0f);
    Check("save: fade in", m.stage() == Stage::FadeIn && !m.Holding() && !m.Hud());
    Check("save: the outcome", std::strcmp(m.outcome(), "Jin in control") == 0);
    const uint64_t fadeAt = m.fadeAt();
    Check("save: the fade starts black", m.Black(fadeAt) == 1.0f);
    Check("save: half-way part dark", m.Black(fadeAt + 500) > 0.5f && m.Black(fadeAt + 500) < 0.9f);
    Run(m, fadeAt + 11, fadeAt + 1100, true, 0.0f);
    Check("save: done after 1 s", m.stage() == Stage::Done && m.Black(fadeAt + 1100) == 0.0f && m.Hud());
    // A later return to the title, and another load: never again.
    m.NoteTitleRow(90000, true);
    Check("save: never again (no load)", !m.TakeLoad(91000));
    m.NoteImage(92000, true, false);
    Check("save: never again (no tick)", !m.Tick(93000, false, 1.0f, 0, false, true).changed &&
                                             m.stage() == Stage::Done && m.Black(93000) == 0.0f);
}

// The game's fade cannot be read: 1.5 s after the first player image instead.
void TestNoFadeAlpha() {
    Machine m;
    m.Start(On(), true, 0);
    m.NoteTitleRow(100, true);
    m.TakeLoad(400);
    m.NoteLoad(400, true);
    m.Tick(410, false, -1.0f, 0, false, true);
    m.NoteImage(5000, true, false);
    Run(m, 5000, 6400, true, -1.0f);
    Check("no alpha: waits 1.5 s", m.stage() == Stage::Loading);
    Run(m, 6411, 6550, true, -1.0f);
    Check("no alpha: then settles", m.stage() == Stage::Settle);
    // No projection (flat, or the head not tracked): never ready.
    Machine n;
    n.Start(On(), true, 0);
    n.NoteTitleRow(100, true);
    n.TakeLoad(400);
    n.NoteLoad(400, true);
    n.NoteImage(5000, true, false);
    Run(n, 410, 9000, false, 0.0f);
    Check("no projection: still black", n.stage() == Stage::Loading);
}

void TestNoSave() {
    Machine m;
    m.Start(On(), false, 0);
    Check("no save: black at first", m.stage() == Stage::NoSave && m.Black(0) == 1.0f && !m.Hud());
    Run(m, 0, 5000, false, 1.0f);
    Check("no save: black until the title", m.stage() == Stage::NoSave);
    m.NoteTitleRow(5000, false);
    Run(m, 5000, 5400, false, 1.0f);
    Check("no save: the labels settle", m.stage() == Stage::NoSave);
    Run(m, 5411, 5520, false, 1.0f);
    Check("no save: fade onto the title", m.stage() == Stage::FadeIn &&
                                               std::strcmp(m.outcome(), "no save: the title") == 0);
    Check("no save: never a load", !m.TakeLoad(6000));
    Run(m, 5520, 7000, false, 1.0f);
    Check("no save: done", m.stage() == Stage::Done);
}

void TestNoContinue() {
    Machine m;
    m.Start(On(), true, 0);
    m.NoteTitleRow(3000, false);  // the labels, but no Continue (a popup, or the scan was wrong)
    Run(m, 3000, 4400, false, 1.0f);
    Check("no Continue: waits 1.5 s", m.stage() == Stage::Hold);
    Run(m, 4411, 4600, false, 1.0f);
    Check("no Continue: lifts onto the title", m.stage() == Stage::FadeIn &&
                                                    std::strcmp(m.outcome(), "no Continue on the title") == 0);
    Check("no Continue: no load", !m.TakeLoad(5000));
    // Continue but nothing queued (the call failed, nothing pressed): 6 s.
    Machine n;
    n.Start(On(), true, 0);
    n.NoteTitleRow(3000, true);
    Run(n, 3000, 3100, false, 1.0f);
    Check("not queued: title", n.stage() == Stage::Title);
    Check("not queued: the load taken", n.TakeLoad(3200));
    Run(n, 3200, 8900, false, 1.0f);
    Check("not queued: waits 6 s", n.stage() == Stage::Title);
    Run(n, 8911, 9100, false, 1.0f);
    Check("not queued: lifts at 6 s", n.stage() == Stage::FadeIn);
    // The queue failed outright: at once.
    Machine q;
    q.Start(On(), true, 0);
    q.NoteTitleRow(3000, true);
    q.Tick(3010, false, 1.0f, 0, false, true);
    q.TakeLoad(3300);
    q.NoteLoad(3300, false);
    q.Tick(3311, false, 1.0f, 0, false, true);
    Check("queue failed: lifts", q.stage() == Stage::FadeIn &&
                                     std::strcmp(q.outcome(), "the load could not be queued") == 0);
}

void TestCutscene() {
    Machine m;
    m.Start(On(), true, 0);
    m.NoteTitleRow(3000, true);
    m.TakeLoad(3200);
    m.NoteLoad(3200, true);
    m.Tick(3210, false, 1.0f, 0, false, true);
    // A scripted camera before the load counts not; a short one counts not either.
    for (uint64_t t = 4000; t < 4500; t += 11) {
        m.NoteImage(t, false, true);
        m.Tick(t, false, 1.0f, 0, false, true);
    }
    m.NoteImage(4500, false, false);  // broken
    m.Tick(4500, false, 1.0f, 0, false, true);
    Check("cutscene: a short one does not lift", m.stage() == Stage::Loading);
    for (uint64_t t = 5000; t < 5990; t += 11) {
        m.NoteImage(t, false, true);
        m.Tick(t, false, 1.0f, 0, false, true);
    }
    Check("cutscene: not before 1 s", m.stage() == Stage::Loading);
    for (uint64_t t = 5990; t < 6100; t += 11) {
        m.NoteImage(t, false, true);
        m.Tick(t, false, 1.0f, 0, false, true);
    }
    Check("cutscene: lifts after 1 s", m.stage() == Stage::FadeIn &&
                                           std::strcmp(m.outcome(), "a cutscene or dialogue first") == 0);
    // Before the load was queued a scripted camera is ignored.
    Machine n;
    n.Start(On(), true, 0);
    for (uint64_t t = 1000; t < 4000; t += 11) {
        n.NoteImage(t, false, true);
        n.Tick(t, false, 1.0f, 0, false, true);
    }
    Check("cutscene: not before the load", n.stage() == Stage::Hold);
}

void TestLimits() {
    Machine m;
    m.Start(On(), true, 0);
    m.NoteTitleRow(3000, true);
    m.TakeLoad(3200);
    m.NoteLoad(3200, true);
    Run(m, 3210, 43150, false, 1.0f);
    Check("limit: not before 40 s", m.stage() == Stage::Loading);
    Run(m, 43161, 43300, false, 1.0f);
    Check("limit: 40 s after the load", m.stage() == Stage::FadeIn &&
                                            std::strcmp(m.outcome(), "the limit after the load") == 0);
    // The hold's own limit: 60 s whatever happens.
    Machine n;
    n.Start(On(), true, 0);
    Run(n, 0, 59990, false, 1.0f);
    Check("hold limit: not before 60 s", n.stage() == Stage::Hold);
    Run(n, 60001, 60100, false, 1.0f);
    Check("hold limit: at 60 s", n.stage() == Stage::FadeIn &&
                                     std::strcmp(n.outcome(), "the hold's limit (60 s)") == 0);
    // A file's own limit.
    int bad = 0;
    Machine q;
    q.Start(Parse("limit 10\n", true, &bad), true, 0);
    q.NoteTitleRow(100, true);
    q.TakeLoad(300);
    q.NoteLoad(300, true);
    Run(q, 310, 10400, false, 1.0f);
    Check("limit: the file's 10 s", q.stage() == Stage::FadeIn);
}

void TestPlayerWayOut() {
    // B held 1.5 s on the title: lifts, and nothing is queued.
    Machine m;
    m.Start(On(), true, 0);
    m.NoteTitleRow(3000, true);
    m.Tick(3010, false, 1.0f, 0, false, true);
    Run(m, 3020, 3150, false, 1.0f, 3020);
    Check("B: a short hold does nothing", m.stage() == Stage::Title);
    Run(m, 3160, 4600, false, 1.0f, 3020);
    Check("B: held 1.5 s lifts", m.stage() == Stage::FadeIn &&
                                     std::strcmp(m.outcome(), "the player held B") == 0);
    Check("B: nothing queued after", !m.TakeLoad(5000));
    // Escape.
    Machine n;
    n.Start(On(), true, 0);
    n.Tick(100, false, 1.0f, 0, true, true);
    Check("Escape: lifts", n.stage() == Stage::FadeIn);
    // B after the fade started changes nothing.
    Machine q;
    q.Start(On(), false, 0);
    q.NoteTitleRow(100, false);
    Run(q, 100, 700, false, 1.0f);
    Check("B: fade under way", q.stage() == Stage::FadeIn);
    const char* was = q.outcome();
    Run(q, 711, 3000, false, 1.0f, 711);
    Check("B: after the hold, nothing", q.stage() == Stage::Done && std::strcmp(q.outcome(), was) == 0);
}

void TestNoFadePass() {
    // The vignette's pass is not ready: wait up to 3 s after the settle, then a cut.
    Machine m;
    m.Start(On(), true, 0);
    m.NoteTitleRow(100, true);
    m.TakeLoad(300);
    m.NoteLoad(300, true);
    m.Tick(310, false, 1.0f, 0, false, false);
    m.NoteImage(5000, true, false);
    Run(m, 5000, 5100, true, 0.0f, 0, false);
    Check("no pass: settle", m.stage() == Stage::Settle);
    Run(m, 5111, 8200, true, 0.0f, 0, false);
    Check("no pass: waits", m.stage() == Stage::Settle);
    int changes = 0;
    Run(m, 8211, 8400, true, 0.0f, 0, false, &changes);
    Check("no pass: a cut", m.stage() == Stage::Done && m.cut() && m.Black(8400) == 0.0f);
    // It comes in time: a fade.
    Machine n;
    n.Start(On(), true, 0);
    n.NoteTitleRow(100, true);
    n.TakeLoad(300);
    n.NoteLoad(300, true);
    n.Tick(310, false, 1.0f, 0, false, false);
    n.NoteImage(5000, true, false);
    Run(n, 5000, 5500, true, 0.0f, 0, false);
    Run(n, 5511, 5600, true, 0.0f, 0, true);
    Check("pass late: a fade", n.stage() == Stage::FadeIn && !n.cut());
    // A lift with no pass is a cut too.
    Machine q;
    q.Start(On(), true, 0);
    q.Tick(100, false, 1.0f, 0, true, false);
    Check("lift without pass: a cut", q.stage() == Stage::Done && q.cut());
}

void TestQueuedFirst() {
    // The game queued the load before Continue was noted (the confirm pressed by the game itself):
    // straight to loading.
    Machine m;
    m.Start(On(), true, 0);
    m.NoteLoad(2000, true);
    m.Tick(2010, false, 1.0f, 0, false, true);
    Check("queued first: loading", m.stage() == Stage::Loading);
}

}  // namespace

int main() {
    TestFile();
    TestCurve();
    TestNames();
    TestOff();
    TestSave();
    TestNoFadeAlpha();
    TestNoSave();
    TestNoContinue();
    TestCutscene();
    TestLimits();
    TestPlayerWayOut();
    TestNoFadePass();
    TestQueuedFirst();
    std::printf("seamless_boot_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
