// Offline checks for the seamless boot (src/game/SeamlessBoot.h): seamless_boot.txt, the stages
// from the boot to Jin, each way the black lifts early, the fade-in curve, and the fast boot
// (2026-12-08): the early load at the boot's end and the fade from the first player image.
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

// The first version's gate (the game's fade, settle 0.25 s, a 1 s fade): the older tests.
Settings On() {
    int bad = 0;
    return Parse("start game\nsettle 0.25\nfade 1.0\n", true, &bad);
}

// The defaults (the fast boot).
Settings Fast() {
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
    Check("file: the defaults", s.fadeMs == 500 && s.settleMs == 0 && s.limitMs == 40000 && s.delayMs == 200 &&
                                    s.early && s.start == FadeStart::Image);
    s = Parse("off\n", true, &bad);
    Check("file: off", !s.on && bad == 0);
    s = Parse("off\non # back on\n", true, &bad);
    Check("file: the last word wins", s.on && bad == 0);
    s = Parse("fade 1.5\r\nsettle 0.5\r\nlimit 30\r\ndelay 0.4  # a comment\r\n", true, &bad);
    Check("file: numbers", s.on && bad == 0 && s.fadeMs == 1500 && s.settleMs == 500 && s.limitMs == 30000 &&
                               s.delayMs == 400);
    s = Parse("FADE 2\nOff\n", true, &bad);
    Check("file: any case", !s.on && s.fadeMs == 2000 && bad == 0);
    s = Parse("fade 3\nfade x\nlimit 5\nhello\nfade 1 2\nsettle -1\nfade 0.1\nearly maybe\nstart now\nearly\n",
              true, &bad);
    Check("file: out of range or not understood changes nothing",
          s.on && bad == 10 && s.fadeMs == 500 && s.limitMs == 40000 && s.settleMs == 0 && s.early &&
              s.start == FadeStart::Image);
    s = Parse("early off\nstart game\nfade 0.2\n", true, &bad);
    Check("file: early off, start game, the shortest fade",
          s.on && bad == 0 && !s.early && s.start == FadeStart::Game && s.fadeMs == 200);
    s = Parse("EARLY OFF\nearly on\nStart Image\n", true, &bad);
    Check("file: early and start, any case, the last wins", bad == 0 && s.early && s.start == FadeStart::Image);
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
    m.NoteWorld(2);  // the title's world stays up: the warp never starts
    Run(m, 3210, 43150, false, 1.0f);
    Check("limit: not before 40 s", m.stage() == Stage::Loading && !m.LoadBusy());
    Run(m, 43161, 43300, false, 1.0f);
    Check("limit: 40 s after the load",
          m.stage() == Stage::FadeIn &&
              std::strcmp(m.outcome(), "the limit after the load (the load never started)") == 0);
    // The hold's own limit: 60 s with no load queued.
    Machine n;
    n.Start(On(), true, 0);
    Run(n, 0, 59990, false, 1.0f);
    Check("hold limit: not before 60 s", n.stage() == Stage::Hold);
    Run(n, 60001, 60100, false, 1.0f);
    Check("hold limit: at 60 s", n.stage() == Stage::FadeIn &&
                                     std::strcmp(n.outcome(), "the hold's limit (60 s, no load queued)") == 0);
    // A file's own limit.
    int bad = 0;
    Machine q;
    q.Start(Parse("limit 10\n", true, &bad), true, 0);
    q.NoteTitleRow(100, true);
    q.TakeLoad(300);
    q.NoteLoad(300, true);
    q.NoteWorld(2);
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

// Ticks with the world-mode byte noted each frame, and the main view's images (`player`).
void RunWorld(Machine& m, uint64_t from, uint64_t to, int mode, bool player, bool projection, float alpha) {
    for (uint64_t t = from; t <= to; t += 11) {
        m.NoteWorld(mode);
        m.NoteImage(t, player, false);
        m.Tick(t, projection, alpha, 0, false, true);
    }
}

// The 17:04 run (ms since the launch): hold at 2.4 s, Continue at 33.2 s, the load queued at
// 33.5 s, the title's world gone at 34.3 s, loading from 36.7 s, the world up and Jin's image at
// 87.7 s (54 s after the queue). The old 60 s hold limit lifted at 62.4 s onto the loading screen.
void TestSlowLoad() {
    Machine m;
    m.Start(On(), true, 2376);
    RunWorld(m, 2376, 33200, 0, false, false, 1.0f);
    m.NoteTitleRow(33205, true);
    RunWorld(m, 33211, 33500, 2, false, true, 1.0f);
    Check("slow load: the load due", m.TakeLoad(33530));
    m.NoteLoad(33538, true);
    RunWorld(m, 33540, 34280, 2, false, true, 1.0f);
    Check("slow load: loading, the title's world not the load", m.stage() == Stage::Loading && !m.LoadBusy());
    RunWorld(m, 34290, 36690, 0, false, true, 1.0f);
    Check("slow load: the world gone is the load", m.LoadBusy());
    RunWorld(m, 36700, 87500, 1, false, true, 1.0f);
    Check("slow load: black at 62.4 s (the old limit)", m.stage() == Stage::Loading && m.Black(62400) == 1.0f);
    Check("slow load: black through 87.5 s", m.stage() == Stage::Loading && m.Holding());
    RunWorld(m, 87511, 87700, 0, false, true, 1.0f);  // the warp's last steps
    Check("slow load: still black at the warp's end", m.stage() == Stage::Loading);
    // The world up, Jin's image, the game's fade coming down.
    RunWorld(m, 87711, 87900, 2, true, true, 0.5f);
    Check("slow load: waits for the game's fade", m.stage() == Stage::Loading && !m.LoadBusy());
    RunWorld(m, 87911, 87950, 2, true, true, 0.05f);
    Check("slow load: ready after the load", m.stage() == Stage::Settle);
    RunWorld(m, 87961, 88400, 2, true, true, 0.0f);
    Check("slow load: Jin in control", m.stage() == Stage::FadeIn && std::strcmp(m.outcome(), "Jin in control") == 0);
    Check("slow load: never lifted before the image", m.fadeAt() > m.playerAt());
}

// A load that never ends: the cap lifts 120 s after the queue, not before.
void TestStuckLoad() {
    Machine m;
    m.Start(On(), true, 0);
    m.NoteTitleRow(30000, true);
    m.TakeLoad(30200);
    m.NoteLoad(30200, true);
    RunWorld(m, 30210, 150150, 1, false, true, 1.0f);
    Check("stuck load: black until the cap", m.stage() == Stage::Loading);
    RunWorld(m, 150200, 150300, 1, false, true, 1.0f);
    Check("stuck load: the cap at 120 s",
          m.stage() == Stage::FadeIn &&
              std::strcmp(m.outcome(), "the cap (120 s after the load was queued; the load still running)") == 0);
    // B still lifts during the load.
    Machine n;
    n.Start(On(), true, 0);
    n.NoteTitleRow(1000, true);
    n.TakeLoad(1200);
    n.NoteLoad(1200, true);
    RunWorld(n, 1210, 20000, 1, false, true, 1.0f);
    for (uint64_t t = 20011; t <= 21600; t += 11) {
        n.NoteWorld(1);
        n.Tick(t, true, 1.0f, 20011, false, true);
    }
    Check("stuck load: B lifts", n.stage() == Stage::FadeIn && std::strcmp(n.outcome(), "the player held B") == 0);
    // The world up but no ready signal (no projection): the file's limit, from the world up.
    Machine q;
    q.Start(On(), true, 0);
    q.NoteTitleRow(1000, true);
    q.TakeLoad(1200);
    q.NoteLoad(1200, true);
    RunWorld(q, 1210, 50000, 1, false, false, 1.0f);
    RunWorld(q, 50011, 89900, 2, true, false, 0.0f);
    Check("no projection: not before 40 s after the world", q.stage() == Stage::Loading);
    RunWorld(q, 89911, 90100, 2, true, false, 0.0f);
    Check("no projection: the limit after the world",
          q.stage() == Stage::FadeIn &&
              std::strcmp(q.outcome(), "the limit after the load (no ready signal since the load ran)") == 0);
    // The byte not known: black until the player image; the cap still holds.
    Machine u;
    u.Start(On(), true, 0);
    u.NoteTitleRow(1000, true);
    u.TakeLoad(1200);
    u.NoteLoad(1200, true);
    Run(u, 1210, 100000, false, 1.0f);
    Check("byte unknown: black with no player image", u.stage() == Stage::Loading && u.LoadBusy());
    Run(u, 100011, 121300, false, 1.0f);
    Check("byte unknown: the cap", u.stage() == Stage::FadeIn);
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

// The 2026-12-08 11:53 start (ms since the launch), with the defaults: the fade from the first
// player image (19850) and the projection (19914), over 0.5 s, with the game's own fade (1.0 then
// under 0.1 at 20330).
void TestImageStart() {
    Machine m;
    m.Start(Fast(), true, 2386);
    RunWorld(m, 2386, 13750, 2, false, false, 1.0f);
    m.NoteTitleRow(13756, true);
    RunWorld(m, 13757, 13950, 2, false, false, 1.0f);
    Check("image: the load due", m.TakeLoad(13956));
    m.NoteLoad(13956, true);
    RunWorld(m, 13960, 14460, 2, false, false, 1.0f);
    RunWorld(m, 14469, 19840, 0, false, false, 1.0f);
    Check("image: black through the load", m.stage() == Stage::Loading && m.Black(19840) == 1.0f);
    // The first player image; the projection 64 ms later.
    m.NoteWorld(2);
    m.NoteImage(19850, true, false);
    m.Tick(19850, false, 1.0f, 0, false, true);
    m.Tick(19861, false, 1.0f, 0, false, true);
    Check("image: waits for the projection", m.stage() == Stage::Loading);
    Step s = m.Tick(19914, true, 0.95f, 0, false, true);
    Check("image: ready at the projection, the game's fade still up", s.changed && s.stage == Stage::Settle);
    s = m.Tick(19925, true, 0.9f, 0, false, true);
    Check("image: no settle by default: the fade at once", m.stage() == Stage::FadeIn &&
                                                              std::strcmp(m.outcome(), "Jin in control") == 0);
    const uint64_t fadeAt = m.fadeAt();
    Check("image: the fade 75 ms after the first image", fadeAt - m.playerAt() == 75);
    Check("image: dark at its start", m.Black(fadeAt + 50) > 0.95f);
    Check("image: part light half-way", m.Black(fadeAt + 250) > 0.5f && m.Black(fadeAt + 250) < 0.9f);
    RunWorld(m, fadeAt + 11, fadeAt + 490, 2, true, true, 0.0f);
    Check("image: still fading at 0.49 s", m.stage() == Stage::FadeIn && m.Black(fadeAt + 490) > 0.0f);
    RunWorld(m, fadeAt + 501, fadeAt + 520, 2, true, true, 0.0f);
    Check("image: done after 0.5 s", m.stage() == Stage::Done && m.Black(fadeAt + 520) == 0.0f && m.Hud());
    Check("image: light 0.6 s after the first image (was 1.7 s)", fadeAt + 500 - m.playerAt() <= 600);
    // A cutscene first still lifts at 1 s of a scripted camera (no player image).
    Machine c;
    c.Start(Fast(), true, 0);
    c.NoteTitleRow(100, true);
    c.TakeLoad(300);
    c.NoteLoad(300, true);
    for (uint64_t t = 5000; t < 6100; t += 11) {
        c.NoteWorld(2);
        c.NoteImage(t, false, true);
        c.Tick(t, true, 0.0f, 0, false, true);
    }
    Check("image: a cutscene first", c.stage() == Stage::FadeIn &&
                                         std::strcmp(c.outcome(), "a cutscene or dialogue first") == 0);
    // No projection: never ready (flat, the head not tracked).
    Machine n;
    n.Start(Fast(), true, 0);
    n.NoteTitleRow(100, true);
    n.TakeLoad(300);
    n.NoteLoad(300, true);
    RunWorld(n, 310, 9000, 2, true, false, 0.0f);
    Check("image: no projection, still black", n.stage() == Stage::Loading);
    // A file's settle still holds.
    int bad = 0;
    Machine q;
    q.Start(Parse("settle 0.25\n", true, &bad), true, 0);
    q.NoteTitleRow(100, true);
    q.TakeLoad(300);
    q.NoteLoad(300, true);
    q.NoteWorld(2);
    q.NoteImage(5000, true, false);
    Run(q, 5000, 5200, true, 1.0f);
    Check("image: the file's settle", q.stage() == Stage::Settle);
    Run(q, 5211, 5300, true, 1.0f);
    Check("image: then the fade", q.stage() == Stage::FadeIn);
}

// The game's thread notes a moment after the headset's thread read its clock: a tick "before"
// the note must not count it as long ago (an unsigned wrap would lift at once).
void TestClockOrder() {
    Machine m;
    m.Start(Fast(), true, 0);
    m.NoteTitleRow(5000, true);
    m.Tick(4990, false, 1.0f, 0, false, true);
    m.Tick(4995, false, 1.0f, 0, false, true);
    Check("clock order: Continue noted late, no lift", m.stage() == Stage::Title);
    Machine e;
    e.Start(Fast(), true, 0);
    e.NoteEarly(10000);
    e.Tick(9995, false, 1.0f, 0, false, true);
    e.Tick(9999, false, 1.0f, 0, false, true);
    Check("clock order: the early load noted late, no lift", e.stage() == Stage::Loading);
    Machine n;
    n.Start(Fast(), false, 0);
    n.NoteTitleRow(3000, false);
    n.Tick(2995, false, 1.0f, 0, false, true);
    Check("clock order: the title noted late, no lift", n.stage() == Stage::NoSave);
    Machine f;
    f.Start(Fast(), true, 0);
    f.Tick(100, false, 1.0f, 0, true, true);  // Escape: the fade at 100
    Check("clock order: a frame before the fade is black", f.Black(99) == 1.0f);
}

void TestEarlyNext() {
    Check("early next: the warp up", EarlyNext(1000, 1000, true) == EarlyStep::Taken);
    Check("early next: wait", EarlyNext(3999, 1000, false) == EarlyStep::Wait);
    Check("early next: 3 s, the title", EarlyNext(4000, 1000, false) == EarlyStep::Fallback);
    Check("early next: the warp wins over the time", EarlyNext(9000, 1000, true) == EarlyStep::Taken);
    Check("early next: a clock behind waits", EarlyNext(900, 1000, false) == EarlyStep::Wait);
}

// The early load at the boot's end (10.1 s), its warp up 20 ms later; then the load as before.
void TestEarly() {
    Machine m;
    m.Start(Fast(), true, 2386);
    Check("early: wanted on the hold", m.WantEarly());
    RunWorld(m, 2386, 10100, 0, false, false, 1.0f);
    m.NoteEarly(10100);
    Check("early: once", !m.WantEarly() && m.early() && m.queuedAt() == 10100);
    Check("early: no load on a later Continue", !m.TakeLoad(20000));
    Step s = m.Tick(10111, false, 1.0f, 0, false, true);
    Check("early: loading", s.changed && s.stage == Stage::Loading &&
                                std::strcmp(s.why, "the load is queued at the boot's end (no title)") == 0);
    m.NoteEarlyWarp(10120);
    m.NoteEarlyFallback();  // too late: the warp was seen, nothing changes
    Check("early: the warp seen, no fallback after it", m.earlyWarpAt() == 10120 && m.early() && m.queuedAt() == 10100);
    RunWorld(m, 10122, 16500, 0, false, false, 1.0f);
    Check("early: no world is the load running", m.stage() == Stage::Loading && m.LoadBusy());
    RunWorld(m, 16511, 16550, 1, false, false, 1.0f);
    Check("early: black through the load (no lift at 12 s)", m.stage() == Stage::Loading && m.Holding());
    m.NoteWorld(2);
    m.NoteImage(16560, true, false);
    m.Tick(16560, true, 1.0f, 0, false, true);
    m.Tick(16571, true, 1.0f, 0, false, true);
    Check("early: the fade from the first image", m.stage() == Stage::FadeIn && m.fadeAt() == 16571);
    RunWorld(m, 16582, 17100, 2, true, true, 0.0f);
    Check("early: done", m.stage() == Stage::Done);
}

// The early load starts no warp: the title after all, and its Continue loads as before.
void TestEarlyFallback() {
    Machine m;
    m.Start(Fast(), true, 2386);
    m.NoteEarly(10100);
    RunWorld(m, 10100, 13090, 0, false, false, 1.0f);
    Check("fallback: loading while it waits", m.stage() == Stage::Loading);
    m.NoteEarlyFallback();
    Check("fallback: back to the hold", m.stage() == Stage::Hold && m.earlyFailed() && !m.early() &&
                                            m.queuedAt() == 0 && m.Holding());
    Check("fallback: early not again", !m.WantEarly());
    RunWorld(m, 13111, 18700, 0, false, false, 1.0f);
    m.NoteTitleRow(18710, true);
    RunWorld(m, 18711, 18900, 2, false, false, 1.0f);
    Check("fallback: the title's Continue", m.stage() == Stage::Title);
    Check("fallback: the load at 0.2 s", m.TakeLoad(18910));
    m.NoteLoad(18911, true);
    RunWorld(m, 18920, 19400, 2, false, false, 1.0f);
    Check("fallback: loading again", m.stage() == Stage::Loading);
    Check("fallback: no early lift later", (RunWorld(m, 19411, 31000, 0, false, false, 1.0f), m.stage() == Stage::Loading));
    m.NoteWorld(2);
    m.NoteImage(31000, true, false);
    Run(m, 31000, 31100, true, 1.0f);
    Check("fallback: Jin in control", m.stage() == Stage::FadeIn && std::strcmp(m.outcome(), "Jin in control") == 0);
    // Neither the warp nor the title (the boot let go, the fallback never called): 12 s.
    Machine n;
    n.Start(Fast(), true, 0);
    n.NoteEarly(10000);
    RunWorld(n, 10000, 21990, 0, false, false, 1.0f);
    Check("never: black before 12 s", n.stage() == Stage::Loading);
    RunWorld(n, 22001, 22100, 0, false, false, 1.0f);
    Check("never: lifts at 12 s", n.stage() == Stage::FadeIn &&
                                      std::strcmp(n.outcome(), "the early load started no warp, and no title came") == 0);
    // B still lifts while the early load waits.
    Machine b;
    b.Start(Fast(), true, 0);
    b.NoteEarly(1000);
    Run(b, 1000, 3000, false, 1.0f, 1000);
    Check("early: B lifts", b.stage() == Stage::FadeIn && std::strcmp(b.outcome(), "the player held B") == 0);
    // Early off, no save, or the switch off: never wanted.
    int bad = 0;
    Machine o;
    o.Start(Parse("early off\n", true, &bad), true, 0);
    Check("early off: not wanted", !o.WantEarly());
    Machine ns;
    ns.Start(Fast(), false, 0);
    Check("no save: no early", !ns.WantEarly());
    Machine off;
    off.Start(Parse("", false, &bad), true, 0);
    Check("switch off: no early", !off.WantEarly());
    // The load already queued by Continue: no early.
    Machine q;
    q.Start(Fast(), true, 0);
    q.NoteLoad(500, true);
    Check("queued: no early", !q.WantEarly());
}

// The arrival (S2): the file's words.
void TestArrivalFile() {
    int bad = -1;
    Settings s = Parse("", true, &bad);
    Check("arrival: wake by default", s.arrival == Arrival::Wake && s.arrivalKey == kWakeKey && !s.arrivalProbe);
    s = Parse("arrival none\n", true, &bad);
    Check("arrival: none", s.arrival == Arrival::None && bad == 0);
    s = Parse("arrival off\n", true, &bad);
    Check("arrival: off is none", s.arrival == Arrival::None && bad == 0);
    s = Parse("arrival probe\n", true, &bad);
    Check("arrival: probe keeps the wake", s.arrivalProbe && s.arrival == Arrival::Wake && bad == 0);
    s = Parse("arrival none\narrival probe\n", true, &bad);
    Check("arrival: probe with none", s.arrivalProbe && s.arrival == Arrival::None && bad == 0);
    s = Parse("arrival 36ACF4B00DF4FAFC\n", true, &bad);
    Check("arrival: a key", s.arrival == Arrival::Key && s.arrivalKey == 0x36ACF4B00DF4FAFCull && bad == 0);
    s = Parse("arrival 0x1f # a short one\n", true, &bad);
    Check("arrival: 0x and a comment", s.arrival == Arrival::Key && s.arrivalKey == 0x1F && bad == 0);
    s = Parse("arrival 0x1f\narrival wake\n", true, &bad);
    Check("arrival: the last wins", s.arrival == Arrival::Wake && s.arrivalKey == kWakeKey);
    s = Parse("arrival zz\narrival 0\narrival 11112222333344445\narrival\n", true, &bad);
    Check("arrival: not keys", s.arrival == Arrival::Wake && bad == 4);
    Check("arrival: names", std::strcmp(ArrivalName(Arrival::Wake), "wake") == 0 &&
                                std::strcmp(ArrivalName(Arrival::None), "none") == 0 &&
                                std::strcmp(ArrivalName(Arrival::Key), "key") == 0);
}

// To ready (Settle) with the defaults at 5000 ms; `arm`: the arrival can be started.
Machine Ready(bool arm, const char* file = "") {
    int bad = 0;
    Machine m;
    m.Start(Parse(file, true, &bad), true, 0);
    if (arm) m.ArmArrival();
    m.NoteTitleRow(100, true);
    m.TakeLoad(300);
    m.NoteLoad(300, true);
    m.NoteWorld(2);
    m.NoteImage(5000, true, false);
    m.Tick(5000, true, 1.0f, 0, false, true);  // the load queued: loading
    m.Tick(5001, true, 1.0f, 0, false, true);  // ready: settle
    return m;
}

void TestArrivalStages() {
    Machine u = Ready(false);
    Check("arrival: not armed: not due", u.stage() == Stage::Settle && !u.ArrivalDue());
    u.Tick(5011, true, 1.0f, 0, false, true);
    Check("arrival: not armed: the fade at once (S1)", u.stage() == Stage::FadeIn);

    Machine n = Ready(true, "arrival none\n");
    Check("arrival: none is never armed", !n.arrivalArmed() && !n.ArrivalDue());

    Machine m = Ready(true);
    Check("arrival: due at ready", m.stage() == Stage::Settle && m.ArrivalDue());
    Run(m, 5011, 5500, true, 1.0f);
    Check("arrival: the settle waits for its start", m.stage() == Stage::Settle && m.Black(5500) == 1.0f);
    m.NoteArrival(5505, true);
    Check("arrival: started: not due again", !m.ArrivalDue() && m.arrivalTried() && m.arrivalLaunched());
    m.NoteArrival(5510, false);
    Check("arrival: noted once", m.arrivalLaunched());
    Run(m, 5511, 5800, true, 1.0f);
    Check("arrival: the black holds 0.3 s more", m.stage() == Stage::Settle);
    Run(m, 5805, 5816, true, 1.0f);
    Check("arrival: then the fade", m.stage() == Stage::FadeIn && m.fadeAt() >= 5805 &&
                                        std::strcmp(m.outcome(), "Jin in control") == 0);

    Machine r = Ready(true);
    r.NoteArrival(5020, false);
    r.Tick(5022, true, 1.0f, 0, false, true);
    Check("arrival: refused: the fade at once", r.stage() == Stage::FadeIn);

    Machine w = Ready(true);
    Run(w, 5011, 5990, true, 1.0f);
    Check("arrival: never started: waits up to 1 s", w.stage() == Stage::Settle);
    Run(w, 6001, 6012, true, 1.0f);
    Check("arrival: never started: then the fade", w.stage() == Stage::FadeIn && !w.arrivalTried());
    Check("arrival: not due after the fade", !w.ArrivalDue());

    // Not due before ready (the load still running).
    int bad = 0;
    Machine e;
    e.Start(Parse("", true, &bad), true, 0);
    e.ArmArrival();
    e.NoteTitleRow(100, true);
    e.TakeLoad(300);
    e.NoteLoad(300, true);
    Run(e, 310, 2000, false, 1.0f);
    Check("arrival: not due while loading", e.stage() == Stage::Loading && !e.ArrivalDue());

    // B held through the wait still lifts (the player's way out).
    Machine b = Ready(true);
    Run(b, 5011, 6700, true, 1.0f, 5011);
    Check("arrival: B still lifts", b.stage() == Stage::FadeIn || b.stage() == Stage::Done);

    // With a file's settle, the longer of the two.
    Machine f = Ready(true, "settle 0.5\n");
    f.NoteArrival(5010, true);
    Run(f, 5011, 5490, true, 1.0f);
    Check("arrival: the file's settle is longer", f.stage() == Stage::Settle);
    Run(f, 5501, 5512, true, 1.0f);
    Check("arrival: then the fade", f.stage() == Stage::FadeIn);
}

void TestArrivalNext() {
    Check("arrival next: not launched", ArrivalNext(false, false, 100, 0) == ArrivalStep::Idle);
    Check("arrival next: playing", ArrivalNext(true, false, 5000, 1000) == ArrivalStep::Playing);
    Check("arrival next: ended", ArrivalNext(true, true, 5000, 1000) == ArrivalStep::Ended);
    Check("arrival next: the cap", ArrivalNext(true, false, 1000 + kArrivalCapMs, 1000) == ArrivalStep::Stop);
    Check("arrival next: ended at the cap is ended", ArrivalNext(true, true, 1000 + kArrivalCapMs, 1000) ==
                                                        ArrivalStep::Ended);
    Check("arrival next: a clock before the launch", ArrivalNext(true, false, 900, 1000) == ArrivalStep::Playing);
    Check("arrival: the view's spring is soft", kArrivalViewTime >= 0.2f && kArrivalViewTime <= 0.5f);
}


// Bout 249: the VR main menu's New game. The pick queued the game's load at 20.8 s with the title's
// world up; the warp ran 0.6 s to 6.0 s; then the opening cutscene through the title's camera site
// (no Jin, no cutscene image) and the game's fade down by 6.5 s. The realm held 40 s to the limit;
// now it hands the view to the game 1.5 s after the fade, and never during the load.
Machine MenuPick(uint64_t at) {
    Machine m;
    m.Start(On(), true, 369);
    m.SetMenu(true);
    RunWorld(m, 400, at - 20, 2, false, false, 0.0f);
    m.NoteMenuLoad(at);
    return m;
}

void TestMenuHandOver() {
    {
        Machine m = MenuPick(20841);
        Check("menu: loading after the pick", m.stage() == Stage::Loading && m.menuLoad() && !m.menu());
        RunWorld(m, 20850, 21400, 2, false, true, 0.5f);  // the title's world, its fade coming up
        Check("menu: the title's world is not the load's end", m.Holding() && !m.loadOverAt());
        RunWorld(m, 21423, 26800, 0, false, true, 1.0f);  // the warp (0, 1, 0)
        Check("menu: held through the load", m.stage() == Stage::Loading && m.Holding());
        RunWorld(m, 26813, 27300, 2, false, true, 1.0f);  // the world up, the game's fade still black
        Check("menu: held while the game's fade is black", m.Holding() && m.loadOverAt() == 26813);
        RunWorld(m, 27311, 28300, 2, false, true, 0.0f);  // the fade down
        Check("menu: held the first 1.5 s after the load", m.Holding());
        RunWorld(m, 28311, 28400, 2, false, true, 0.0f);
        Check("menu: handed over 1.5 s after the load (the game's own camera)",
              m.stage() == Stage::FadeIn && std::strstr(m.outcome(), "the menu's load is over") &&
                  std::strstr(m.outcome(), "its fade done"));
    }
    {
        // The fade not known: 3 s after the load.
        Machine m = MenuPick(20000);
        RunWorld(m, 20011, 25000, 0, false, true, -1.0f);
        RunWorld(m, 25011, 27900, 2, false, true, -1.0f);
        Check("menu: the fade unknown, held under 3 s", m.Holding());
        RunWorld(m, 27911, 28100, 2, false, true, -1.0f);
        Check("menu: the fade unknown, handed over at 3 s",
              m.stage() == Stage::FadeIn && std::strstr(m.outcome(), "3 s after the load"));
    }
    {
        // Continue: Jin's image with the world: his ready path, not the hand-over.
        Machine m = MenuPick(20000);
        RunWorld(m, 20011, 25000, 1, false, true, 1.0f);
        RunWorld(m, 25011, 25200, 2, true, true, 0.0f);
        Check("menu: Continue with Jin: the ready path", m.stage() == Stage::Settle);
        RunWorld(m, 25211, 25400, 2, true, true, 0.0f);
        Check("menu: Continue with Jin: Jin in control", std::strcmp(m.outcome(), "Jin in control") == 0);
    }
    {
        // A load still running: the menu's 60 s timeout, not before.
        Machine m = MenuPick(10000);
        RunWorld(m, 10011, 69990, 1, false, true, 1.0f);
        Check("menu: a long load held to 60 s", m.stage() == Stage::Loading);
        RunWorld(m, 70001, 70100, 1, false, true, 1.0f);
        Check("menu: the timeout at 60 s",
              m.stage() == Stage::FadeIn && std::strstr(m.outcome(), "the menu's timeout") &&
                  std::strstr(m.outcome(), "still running"));
    }
    {
        // The warp never seen (the world stays up): no early hand-over; the limit or the timeout.
        Machine m = MenuPick(10000);
        RunWorld(m, 10011, 30000, 2, false, true, 0.0f);
        Check("menu: no warp seen: no hand-over at once", m.Holding() && !m.loadOverAt());
    }
    {
        // A boot's own load (not the menu's): the new rule is not used.
        Machine m;
        m.Start(On(), true, 0);
        m.NoteTitleRow(1000, true);
        m.TakeLoad(1200);
        m.NoteLoad(1200, true);
        RunWorld(m, 1211, 5000, 0, false, true, 1.0f);
        RunWorld(m, 5011, 12000, 2, false, true, 0.0f);
        Check("boot load: no menu hand-over", m.Holding() && !m.loadOverAt());
    }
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
    TestSlowLoad();
    TestStuckLoad();
    TestImageStart();
    TestClockOrder();
    TestEarlyNext();
    TestEarly();
    TestEarlyFallback();
    TestArrivalFile();
    TestArrivalStages();
    TestArrivalNext();
    TestMenuHandOver();
    std::printf("seamless_boot_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
