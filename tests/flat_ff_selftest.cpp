// Offline checks for the flat cutscene fast-forward (src/game/FlatFastForward.h): flat_ff.txt,
// the main view's camera kinds, the auto start (its arm time, the player's stop, a stopped
// cutscene left alone until play is back) and the time saved.
//
//   build\bin\flat_ff_selftest.exe

#include <cmath>
#include <cstdio>

#include "game/FlatFastForward.h"

using namespace tsv::flatff;
namespace skip = tsv::cutsceneskip;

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

void Near(const char* name, double actual, double expected, double tolerance) {
    ++g_checks;
    if (!(std::fabs(actual - expected) <= tolerance)) {
        ++g_failures;
        std::printf("FAIL %s actual=%.4f expected=%.4f\n", name, actual, expected);
    }
}

void TestParse() {
    int bad = -1;
    Settings s = Parse("", &bad);
    Check("parse: empty is auto", s.mode == Mode::Auto && s.skip.on && bad == 0);
    Near("parse: arm default", s.armSeconds, 1.0, 1e-6);
    Near("parse: speed default", s.skip.speed, 50.0, 1e-6);
    s = Parse("hold\n", &bad);
    Check("parse: hold", s.mode == Mode::Hold && s.skip.on && bad == 0);
    s = Parse("HOLD\r\n", &bad);
    Check("parse: hold any case, CRLF", s.mode == Mode::Hold && bad == 0);
    s = Parse("off", &bad);
    Check("parse: off", s.mode == Mode::Off && !s.skip.on);
    s = Parse("auto\nhold 1.5\n", &bad);
    Check("parse: 'hold <s>' is the hold's time, not the mode",
          s.mode == Mode::Auto && bad == 0 && std::fabs(s.skip.holdSeconds - 1.5f) < 1e-6f);
    s = Parse("# comment\narm 3\nspeed 32\nmute 0\nmax 300\n", &bad);
    Check("parse: numbers", bad == 0 && s.armSeconds == 3.0f && s.skip.speed == 32.0f &&
                                !s.skip.mute && s.skip.maxSeconds == 300.0f);
    s = Parse("arm 11\narm x\nspeed 500\nbogus 1\n", &bad);
    Check("parse: bad lines counted and ignored", bad == 4 && s.armSeconds == 1.0f &&
                                                      s.skip.speed == 50.0f);
    s = Parse("on\n", &bad);
    Check("parse: on is auto", s.mode == Mode::Auto && bad == 0);
    s = Parse("hold\noff\n", &bad);
    Check("parse: the last mode wins", s.mode == Mode::Off);
    Check("parse: mode names", std::string(ModeName(Mode::Hold)) == "hold" &&
                                   std::string(ModeName(Mode::Auto)) == "auto");
}

void TestClassify() {
    const uintptr_t main = 0x1000;
    Check("kind: no main view", Classify(main, 0, kGameplayReturn) == Kind::Other);
    Check("kind: another view", Classify(0x2000, main, 0x123456) == Kind::Other);
    Check("kind: a warp", Classify(main, main, kWarpReturn) == Kind::Other);
    Check("kind: gameplay", Classify(main, main, kGameplayReturn) == Kind::Gameplay);
    Check("kind: menu", Classify(main, main, kMenuReturn) == Kind::Menu);
    Check("kind: anything else scripted", Classify(main, main, 0xA33664) == Kind::Scripted);
    Check("kind: an unknown site scripted", Classify(main, main, 0) == Kind::Scripted);
}

// A game of images every 10 ms: `kind` from `from` to `to` (ms).
struct Game {
    skip::Seen seen;
    void Show(Kind kind, uint64_t now) {
        if (kind == Kind::Scripted) seen.scripted = now;
        if (kind == Kind::Gameplay) seen.gameplay = now;
        if (kind == Kind::Menu) seen.menu = now;
    }
};

// Drives Auto + Run as the flat thread does; returns the fires.
struct Driver {
    Game game;
    Auto autoRun;
    skip::Run run;
    skip::End lastEnded = skip::End::None;
    int fires = 0;
    int ends = 0;
    skip::End lastEnd = skip::End::None;

    void Step(Kind kind, uint64_t now, bool cancel, const Settings& settings) {
        game.Show(kind, now);
        const bool fire =
            autoRun.Update(game.seen, now, run.active(), lastEnded, cancel, settings);
        if (fire) ++fires;
        const skip::RunOutput out = run.Update(fire, game.seen, now, settings.skip, cancel);
        lastEnded = out.ended;
        if (out.ended != skip::End::None) {
            ++ends;
            lastEnd = out.ended;
        }
    }
    void Span(Kind kind, uint64_t from, uint64_t to, const Settings& settings,
              uint64_t cancelAt = 0) {
        for (uint64_t t = from; t < to; t += 10) {
            Step(kind, t, cancelAt != 0 && t == cancelAt, settings);
        }
    }
};

void TestAuto() {
    const Settings settings = Parse("");
    {
        Driver d;
        d.Span(Kind::Gameplay, 1000, 5000, settings);
        Check("auto: no fire in play", d.fires == 0 && !d.run.active());
        d.Span(Kind::Scripted, 5000, 5900, settings);
        Check("auto: not before the arm time", d.fires == 0 && !d.run.active());
        d.Span(Kind::Scripted, 5900, 6100, settings);
        Check("auto: fires once armed", d.fires == 1 && d.run.active());
        d.Span(Kind::Scripted, 6100, 20000, settings);
        Check("auto: once a cutscene", d.fires == 1 && d.run.active());
        d.Span(Kind::Gameplay, 20000, 21000, settings);
        Check("auto: ends when play is back", !d.run.active() && d.ends == 1 &&
                                                  d.lastEnd == skip::End::Gameplay);
        d.Span(Kind::Scripted, 30000, 31500, settings);
        Check("auto: the next cutscene too", d.fires == 2 && d.run.active());
    }
    {
        Driver d;
        d.Span(Kind::Scripted, 1000, 3000, settings, 2500);
        Check("auto: B or Escape stops it", !d.run.active() && d.fires == 1 &&
                                                 d.lastEnd == skip::End::Cancelled);
        d.Span(Kind::Scripted, 3000, 10000, settings);
        Check("auto: a stopped cutscene stays at its speed", d.fires == 1 && !d.run.active() &&
                                                                 d.autoRun.declined());
        d.Span(Kind::Menu, 10000, 11000, settings);
        d.Span(Kind::Scripted, 11000, 14000, settings);
        Check("auto: a pause does not undo the stop", d.fires == 1 && !d.run.active());
        d.Span(Kind::Gameplay, 14000, 15000, settings);
        Check("auto: play back clears the stop", !d.autoRun.declined());
        d.Span(Kind::Scripted, 20000, 21500, settings);
        Check("auto: the next cutscene fast-forwarded", d.fires == 2 && d.run.active());
    }
    {
        Driver d;
        d.Span(Kind::Scripted, 1000, 1500, settings, 1200);
        d.Span(Kind::Scripted, 1500, 5000, settings);
        Check("auto: a stop before the arm time is kept", d.fires == 0 && !d.run.active());
    }
    {
        Driver d;
        d.Span(Kind::Scripted, 1000, 2500, settings);
        d.Span(Kind::Menu, 2500, 4000, settings);
        Check("auto: a pause ends it", !d.run.active() && d.lastEnd == skip::End::Menu);
        d.Span(Kind::Scripted, 4000, 6000, settings);
        Check("auto: after the pause, again", d.fires == 2 && d.run.active());
    }
    {
        const Settings hold = Parse("hold");
        Driver d;
        d.Span(Kind::Scripted, 1000, 10000, hold);
        Check("hold mode: never by itself", d.fires == 0 && !d.run.active());
    }
    {
        const Settings off = Parse("off");
        Driver d;
        d.Span(Kind::Scripted, 1000, 10000, off);
        Check("off: never", d.fires == 0 && !d.run.active());
    }
    {
        const Settings quick = Parse("arm 0");
        Driver d;
        d.Span(Kind::Scripted, 1000, 1020, quick);
        Check("auto: arm 0 fires at once", d.fires == 1 && d.run.active());
    }
    {
        const Settings shortMax = Parse("max 10");
        Driver d;
        d.Span(Kind::Scripted, 1000, 13000, shortMax);
        Check("auto: too long ends it", !d.run.active() && d.lastEnd == skip::End::TooLong);
        d.Span(Kind::Scripted, 13000, 20000, shortMax);
        Check("auto: and it is not started again", d.fires == 1);
    }
    {
        // A finisher-like shot shorter than the arm time is left alone.
        Driver d;
        d.Span(Kind::Gameplay, 1000, 2000, settings);
        d.Span(Kind::Scripted, 2000, 2800, settings);
        d.Span(Kind::Gameplay, 2800, 4000, settings);
        Check("auto: a short scripted shot in play is left alone", d.fires == 0);
    }
}

void TestHoldInFlat() {
    // Hold mode: the VR hold (cutsceneskip::Hold) with the flat file's numbers.
    const Settings settings = Parse("hold\nhold 1");
    skip::Hold hold;
    int fires = 0;
    for (int i = 0; i < 120; ++i) {
        if (hold.Update(true, true, 0.01f, settings.skip).fire) ++fires;
    }
    Check("hold: 1 s held fires once", fires == 1);
    const Settings off = Parse("off");
    skip::Hold none;
    fires = 0;
    for (int i = 0; i < 400; ++i) {
        if (none.Update(true, true, 0.01f, off.skip).fire) ++fires;
    }
    Check("hold: off never fires", fires == 0);
}

void TestSaving() {
    Saving s;
    for (int i = 0; i < 100; ++i) s.Add(0.01f, 50.0f);
    Near("saving: real", s.real, 1.0, 1e-4);
    Near("saving: game", s.game, 50.0, 1e-3);
    Near("saving: saved", s.saved(), 49.0, 1e-3);
    s.Add(2.0f, 50.0f);
    Near("saving: a hitch not counted", s.real, 1.0, 1e-4);
    s.Add(0.01f, -1.0f);
    Near("saving: unreadable scale is real time", s.saved(), 49.0, 1e-3);
    Saving slow;
    slow.Add(0.1f, 0.5f);
    Near("saving: never negative", slow.saved(), 0.0, 1e-9);
}

}  // namespace

int main() {
    TestParse();
    TestClassify();
    TestAuto();
    TestHoldInFlat();
    TestSaving();
    std::printf("flat_ff_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
