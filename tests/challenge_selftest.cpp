// Offline checks for the challenge (src/game/Challenge.h, src/game/ThumbRest.h), which replaced
// the scripted standoff on 2026-12-08: challenge.txt's words, the thumb-rest gesture (the
// trigger), the start (an enemy near, or nothing), any weapon's draw or pull as a flash, the
// flash's target (in reach, in front, one not cut yet first), the slow beat after a cut lands,
// the chain (the next flash in the beat or after it, up to `chain`), and every way it ends.
//
//   build\bin\challenge_selftest.exe

#include <cmath>
#include <cstdio>

#include "game/Challenge.h"
#include "game/Iai.h"

using namespace tsv::challenge;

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

bool Near(float a, float b) { return std::fabs(a - b) < 1e-4f; }

constexpr uintptr_t kFoeA = 0x1000;
constexpr uintptr_t kFoeB = 0x2000;

// One image with `foes` near and nothing else.
Input At(uint64_t now, int foes = 2) {
    Input in;
    in.now = now;
    in.foesNear = foes;
    return in;
}

// A draw or pull of `src` with `who` in reach (0: nobody).
Input Draw(uint64_t now, Source src, uintptr_t who, int foes = 2) {
    Input in = At(now, foes);
    in.draw = src;
    in.target = who != 0;
    in.targetWho = who;
    return in;
}

Input Answer(uint64_t now, bool landed, int foes = 2) {
    Input in = At(now, foes);
    in.answered = true;
    in.landed = landed;
    return in;
}

// A challenge started at `now`.
Output Start(Run& run, const Settings& s, uint64_t now) {
    Input in = At(now);
    in.trigger = true;
    return run.Update(in, s);
}

void TestSettings() {
    const Settings d = Parse(false, "");
    Check("settings: on with no file", d.on);
    Check("settings: the defaults", Near(d.radius, kRadiusDefault) && d.windowMs == kWindowDefaultMs &&
                                        Near(d.slow, 0.2f) && d.chain == 5 &&
                                        d.timeMs == kTimeDefaultMs && Near(d.reach, 250.0f) && !d.stick);
    Check("settings: off", !Parse(true, "off").on);
    // Bout 240: the gesture at the fight's start, the Mongols 26 to 38 m away: within reach now.
    Check("settings: the default radius takes a fight's start (30 m)", d.radius >= 3000.0f);
    Check("settings: radius 50 m allowed", Near(Parse(true, "radius 50").radius, 5000.0f));
    Check("settings: the survey reaches the radius's most", kSurveyCm >= kRadiusMost);
    const Settings s = Parse(true, "radius 20\nwindow 2.5, slow 0.1 chain 8 time 45 reach 3 stick");
    Check("settings: radius in m", Near(s.radius, 2000.0f));
    Check("settings: window in s", s.windowMs == 2500);
    Check("settings: slow", Near(s.slow, 0.1f));
    Check("settings: chain", s.chain == 8);
    Check("settings: time in s", s.timeMs == 45000);
    Check("settings: reach in m", Near(s.reach, 300.0f));
    Check("settings: stick", s.stick);
    const Settings bad = Parse(true, "radius 999 window 0 slow 3 chain 0 time 1 reach 50");
    Check("settings: out of range leaves the defaults",
          Near(bad.radius, kRadiusDefault) && bad.windowMs == kWindowDefaultMs && Near(bad.slow, 0.2f) &&
              bad.chain == kChainDefault && bad.timeMs == kTimeDefaultMs && Near(bad.reach, kReachDefault));
}

void TestThumbRest() {
    RestBeat beat;
    RestInput in;
    in.scabbard = true;
    in.stored = true;
    in.rest = 1;
    in.now = 1000;
    Check("trigger: the thumb down is not yet a beat", !beat.Update(in).fire);
    in.now = 1000 + kRestBeatMs - 1;
    Check("trigger: not before the beat", !beat.Update(in).fire);
    in.now = 1000 + kRestBeatMs;
    const RestOutput out = beat.Update(in);
    Check("trigger: fires after the beat", out.fire && !out.retry && out.by == ThumbBy::Rest);
    beat.Spend();
    in.now = 1000 + kRestBeatMs + kRestRetryMs;
    Check("trigger: spent: no more until the thumb is lifted", !beat.Update(in).fire);
    in.rest = 0;
    in.now += 10;
    beat.Update(in);
    in.rest = 1;
    in.now += 10;
    beat.Update(in);
    in.now += kRestBeatMs;
    Check("trigger: lifted and down again: fires again", beat.Update(in).fire);
    RestBeat drawn;
    in.stored = false;
    in.now = 5000;
    drawn.Update(in);
    in.now += kRestBeatMs;
    Check("trigger: never with the katana out of its scabbard", !drawn.Update(in).fire);
    RestBeat clicked;
    in.stored = true;
    in.click = true;
    in.now = 9000;
    clicked.Update(in);
    in.click = false;
    in.now += kRestBeatMs;
    Check("trigger: never just after L3", !clicked.Update(in).fire);
}

void TestStart() {
    const Settings s;
    Run run;
    Output out = run.Update(Draw(100, Source::Katana, kFoeA), s);
    Check("start: a draw before any challenge is nothing", out.event == Event::None && !out.flash);
    Input lone = At(200, 0);
    lone.trigger = true;
    out = run.Update(lone, s);
    Check("start: no enemy near: no challenge", out.event == Event::NoFoes && !run.active());
    out = Start(run, s, 300);
    Check("start: the gesture with an enemy near starts it", out.event == Event::Started && run.active());
    Check("start: no slow at the start", Near(out.scale, 1.0f) && !run.Slowed(300));
    Input again = At(400);
    again.trigger = true;
    Check("start: the gesture again is nothing", run.Update(again, s).event == Event::Again);
    Settings off;
    off.on = false;
    Run none;
    Input t = At(500);
    t.trigger = true;
    Check("start: challenge.txt off: never", none.Update(t, off).event == Event::None && !none.active());
}

void TestAnyWeaponFlashes() {
    const Settings s;
    const Source sources[] = {Source::Katana, Source::Tanto, Source::Foreign, Source::Pull};
    for (const Source src : sources) {
        Run run;
        Start(run, s, 1000);
        const Output out = run.Update(Draw(1100, src, kFoeA), s);
        char name[96];
        std::snprintf(name, sizeof(name), "flash: %s is a flash", SourceName(src));
        Check(name, out.event == Event::Flash && out.flash && out.target == kFoeA &&
                        run.step() == Step::Cut);
    }
    Run run;
    Start(run, s, 1000);
    const Output none = run.Update(Draw(1100, Source::Katana, 0), s);
    Check("flash: no enemy in reach: a plain draw", none.event == Event::NoTarget && !none.flash &&
                                                       run.step() == Step::Live);
    run.Update(Draw(1200, Source::Katana, kFoeA), s);
    Check("flash: another draw while the cut is out is nothing",
          run.Update(Draw(1210, Source::Tanto, kFoeB), s).event == Event::Busy);
}

void TestTarget() {
    Foe foes[3];
    foes[0] = {kFoeA, 150.0f, 0.0f};   // in front, 1.5 m
    foes[1] = {kFoeB, 200.0f, 10.0f};  // in front, 2 m
    foes[2] = {0x3000, -100.0f, 0.0f}; // behind, 1 m
    float apart = 0.0f;
    Check("target: the nearest in front", PickTarget(foes, 3, true, 0.0f, 250.0f, nullptr, 0, &apart) == 0 &&
                                              Near(apart, 150.0f));
    const uintptr_t struck[] = {kFoeA};
    Check("target: one not cut yet first", PickTarget(foes, 3, true, 0.0f, 250.0f, struck, 1) == 1);
    const uintptr_t both[] = {kFoeA, kFoeB};
    Check("target: all cut: the nearest again", PickTarget(foes, 3, true, 0.0f, 250.0f, both, 2) == 0);
    Check("target: none in reach", PickTarget(foes, 3, true, 0.0f, 100.0f, nullptr, 0) == -1);
    Check("target: never behind", PickTarget(foes + 2, 1, true, 0.0f, 250.0f, nullptr, 0) == -1);
    Check("target: no gaze: any way", PickTarget(foes + 2, 1, false, 0.0f, 250.0f, nullptr, 0) == 0);
}

void TestSlowdown() {
    Settings s;
    s.windowMs = 1500;
    s.slow = 0.2f;
    Run run;
    Start(run, s, 1000);
    run.Update(Draw(1100, Source::Katana, kFoeA), s);
    Output out = run.Update(Answer(1150, true), s);
    Check("slow: a landed cut starts the beat", out.event == Event::Landed && Near(out.scale, 0.2f) &&
                                                   out.chain == 1 && run.Slowed(1150));
    out = run.Update(At(1150 + 1499), s);
    Check("slow: held for the window", Near(out.scale, 0.2f));
    out = run.Update(At(1150 + 1500), s);
    Check("slow: over after the window, told once", out.event == Event::BeatOver && Near(out.scale, 1.0f));
    out = run.Update(At(1150 + 1510), s);
    Check("slow: the beat's end is told once", out.event == Event::None && run.active());

    Run miss;
    Start(miss, s, 1000);
    miss.Update(Draw(1100, Source::Katana, kFoeA), s);
    out = miss.Update(Answer(1150, false), s);
    Check("slow: a cut that did not land: no beat", out.event == Event::Missed && Near(out.scale, 1.0f) &&
                                                       out.chain == 0 && miss.step() == Step::Live);
    Run silent;
    Start(silent, s, 1000);
    silent.Update(Draw(1100, Source::Katana, kFoeA), s);
    out = silent.Update(At(1100 + kCutWaitMs), s);
    Check("slow: no answer in time: missed", out.event == Event::Missed && silent.step() == Step::Live);
}

void TestChain() {
    Settings s;
    s.chain = 3;
    s.windowMs = 1500;
    Run run;
    Start(run, s, 1000);
    run.Update(Draw(1100, Source::Katana, kFoeA), s);
    run.Update(Answer(1150, true), s);
    // In the beat: a pull flashes the next enemy at once, and its landing renews the beat.
    Output out = run.Update(Draw(1400, Source::Pull, kFoeB), s);
    Check("chain: a pull in the beat flashes the next", out.flash && out.target == kFoeB &&
                                                         Near(out.scale, 0.2f));
    out = run.Update(Answer(1450, true), s);
    Check("chain: the second cut lands, the beat renewed", out.event == Event::Landed && out.chain == 2 &&
                                                             run.Slowed(1450 + 1499));
    Check("chain: both remembered as cut", run.struckCount() == 2 && run.struck()[0] == kFoeA &&
                                               run.struck()[1] == kFoeB);
    // After the beat: a sheathe and a draw (a draw) flashes again.
    out = run.Update(At(1450 + 1500), s);
    Check("chain: the beat ends, the challenge goes on", out.event == Event::BeatOver && run.active());
    out = run.Update(Draw(4000, Source::Katana, kFoeA), s);
    Check("chain: a draw after the beat flashes too", out.flash);
    out = run.Update(Answer(4050, true), s);
    Check("chain: the third (the last) lands", out.event == Event::Landed && out.chain == 3);
    out = run.Update(Draw(4100, Source::Tanto, kFoeB), s);
    Check("chain: full: a plain draw", out.event == Event::NoTarget && !out.flash);
    out = run.Update(At(4050 + 1500), s);
    Check("chain: full: over once the last beat ends", out.end == End::AllCut && !run.active() &&
                                                         Near(out.scale, 1.0f));
}

void TestEnd() {
    Settings s;
    s.timeMs = 10000;
    {
        Run run;
        Start(run, s, 1000);
        run.Update(At(1900, 2), s);  // the last image with an enemy near
        run.Update(At(2000, 0), s);
        Output out = run.Update(At(1900 + kQuietMs - 1, 0), s);
        Check("end: nobody near, not yet", run.active() && out.end == End::None);
        out = run.Update(At(1900 + kQuietMs, 0), s);
        Check("end: nobody near for kQuietMs: the fight is over", out.event == Event::Ended &&
                                                                    out.end == End::FightOver && !run.active());
    }
    {
        Run run;
        Start(run, s, 1000);
        Output out = run.Update(At(1000 + 9999), s);
        Check("end: before `time`, on", run.active());
        out = run.Update(At(1000 + 10000), s);
        Check("end: `time` with no flash", out.end == End::Timeout && !run.active());
    }
    {
        Run run;
        Start(run, s, 1000);
        run.Update(Draw(8000, Source::Katana, kFoeA), s);
        run.Update(Answer(8050, false), s);
        const Output out = run.Update(At(1000 + 10000), s);
        Check("end: a flash renews `time`", out.end == End::None && run.active());
    }
    {
        Run run;
        Start(run, s, 1000);
        run.Update(Draw(1100, Source::Katana, kFoeA), s);
        run.Update(Answer(1150, true), s);
        Input dead = At(1200);
        dead.abort = true;
        const Output out = run.Update(dead, s);
        Check("end: Jin dead, a cutscene or a menu ends it, the slow too",
              out.end == End::Abort && Near(out.scale, 1.0f) && !run.Slowed(1200));
    }
    {
        Run run;
        Start(run, s, 1000);
        Settings off = s;
        off.on = false;
        Check("end: challenge.txt turned off", run.Update(At(1100), off).end == End::Off);
    }
    {
        Run run;
        Start(run, s, 1000);
        Settings slow = s;
        slow.timeMs = kTimeMostMs;  // longer than the cap
        run.Update(At(1000 + kCapMs - 1), slow);
        Check("end: before the cap, on", run.active());
        const Output out = run.Update(At(1000 + kCapMs), slow);
        Check("end: the cap's reason", out.end == End::Cap);
        Check("end: the cap", !run.active());
    }
    {
        Run run;
        Start(run, s, 1000);
        run.Update(At(1100, 0), s);
        run.Update(At(1000 + kQuietMs + kGraceMs, 0), s);
        Check("end: a new start after the end", Start(run, s, 9000).event == Event::Started);
    }
    {
        Run run;
        Start(run, s, 1000);
        const Output out = run.Update(At(1000 + kGraceMs - 1, 0), s);
        Check("end: the grace after the start counts as near", out.end == End::None && run.active());
    }
}

}  // namespace

// Bout 237, the owner: in a challenge the first draw ALWAYS flashes; regular combat stays hard.
void TestFirstFlash() {
    Settings s;
    Check("first: defaults: kill, any enemy near starts, first range = radius",
          s.sure && !s.front && Near(Parse(false, "").first, kRadiusDefault));
    const Settings p = Parse(true, "radius 20 first 7.5 front nokill");
    Check("first: words", Near(p.first, 750.0f) && p.firstSet && p.front && !p.sure &&
                              Near(p.radius, 2000.0f));
    Check("first: follows radius", Near(Parse(true, "radius 20").first, 2000.0f));
    Check("first: out of range kept", Near(Parse(true, "first 0.5").first, kRadiusDefault));

    Foe foes[2];
    foes[0] = {kFoeA, -800.0f, 0.0f};   // behind, 8 m
    foes[1] = {kFoeB, 100.0f, 900.0f};  // 9 m, 84 deg off the gaze
    float apart = 0.0f;
    Pick how = Pick::None;
    Check("first: wide cone, far: the one 84 deg off in front first",
          PickFlashTarget(true, foes, 2, true, 0.0f, s, nullptr, 0, &apart, &how) == 1 &&
              how == Pick::FirstFront);
    Check("first: none in front: the nearest any way",
          PickFlashTarget(true, foes, 1, true, 0.0f, s, nullptr, 0, &apart, &how) == 0 &&
              how == Pick::FirstAnyWay && Near(apart, 800.0f));
    Check("chain: the same enemies are out of the chain's gates",
          PickFlashTarget(false, foes, 2, true, 0.0f, s, nullptr, 0, &apart, &how) == -1 &&
              how == Pick::None);
    Foe close[1] = {{kFoeA, 200.0f, 0.0f}};
    Check("chain: in reach in front",
          PickFlashTarget(false, close, 1, true, 0.0f, s, nullptr, 0, &apart, &how) == 0 &&
              how == Pick::Chain);
    Check("first: beyond `first`: nobody",
          PickFlashTarget(true, foes, 2, true, 0.0f, p, nullptr, 0, &apart, &how) == -1);

    Check("kill: raised to kill", Near(CutTimes(true, 25.0f, 138.0f, 4.0f), 139.0f / 25.0f));
    Check("kill: never under Iai's", Near(CutTimes(true, 25.0f, 10.0f, 4.0f), 4.0f));
    Check("kill: a boss: capped", Near(CutTimes(true, 25.0f, 5000.0f, 4.0f), kSureMost));
    Check("kill: nokill: Iai's", Near(CutTimes(false, 25.0f, 138.0f, 4.0f), 4.0f));

    // The start: bout 237's gesture had 1 enemy near and none in front.
    Run run;
    Input g = At(100, 1);
    g.trigger = true;
    Check("start: one near, none in front: it starts", run.Update(g, s).event == Event::Started);
    Check("first: armed", run.First());
    // The first draw: any weapon, no speed asked; the pick gave a target: a flash.
    Output out = run.Update(Draw(200, Source::Katana, kFoeA, 1), s);
    Check("first: the first draw flashes", out.event == Event::Flash && out.flash);
    run.Update(Answer(300, false, 1), s);
    Check("first: missed: still the first", run.First());
    out = run.Update(Draw(400, Source::Pull, kFoeA, 1), s);
    Check("first: again a flash", out.event == Event::Flash);
    run.Update(Answer(500, true, 1), s);
    Check("first: landed: the chain's gates now", !run.First() && run.chain() == 1);

    // Regular combat: Iai's gates (speed, across, cooldown); in a challenge the draw is its own.
    tsv::iai::Settings is;
    tsv::iai::GateInput gi;
    gi.now = 1000;
    tsv::iai::Cooldown cd;
    Check("regular: Iai's own gates", cd.Check(gi, is) == tsv::iai::Gate::Strike);
    gi.standoff = true;
    Check("challenge: the draw is the challenge's", cd.Check(gi, is) == tsv::iai::Gate::Standoff);
    tsv::iai::ExitWatch w;
    tsv::iai::ExitInput e;
    e.now = 2000;
    e.freed = true;
    e.held = true;
    e.known = true;
    e.speed = 20.0f;  // under the 35 cm/s default (owner 2026-12-08; was bout 237's 230)
    e.across = 33.0f;
    w.Update(e, is);
    e.freed = false;
    tsv::iai::Exit x{};
    for (uint64_t t = 2010; t <= 2200 && !x.decided; t += 10) {
        e.now = t;
        x = w.Update(e, is);
    }
    Check("regular: a slow draw is no flash", x.decided && !x.flash && x.why == tsv::iai::Why::Slow);
    Check("regular: a fast one across is", tsv::iai::ExitWatch::Qualifies(743.0f, 43.0f, is));
    Check("regular: a fast one along the line is not",
          !tsv::iai::ExitWatch::Qualifies(743.0f, 10.0f, is));
}

int main() {
    TestFirstFlash();
    TestSettings();
    TestThumbRest();
    TestStart();
    TestAnyWeaponFlashes();
    TestTarget();
    TestSlowdown();
    TestChain();
    TestEnd();
    std::printf("challenge_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
