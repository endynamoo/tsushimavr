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
    Check("settings: the defaults", Near(d.radius, kRadiusDefault) && d.beatMs == kBeatDefaultMs &&
                                        Near(d.slow, 1.0f) && d.chain == 5 && d.chainOn &&
                                        d.followMs == kFollowDefaultMs && Near(d.dash, 800.0f) &&
                                        Near(d.slash, kSlashDefault) &&
                                        d.timeMs == kTimeDefaultMs && Near(d.reach, 250.0f) && !d.stick);
    Check("settings: off", !Parse(true, "off").on);
    // Bout 240: the gesture at the fight's start, the Mongols 26 to 38 m away: within reach now.
    Check("settings: the default radius takes a fight's start (30 m)", d.radius >= 3000.0f);
    Check("settings: radius 50 m allowed", Near(Parse(true, "radius 50").radius, 5000.0f));
    Check("settings: the survey reaches the radius's most", kSurveyCm >= kRadiusMost);
    const Settings s = Parse(true, "radius 20\nbeat 2.5, slow 0.1 chain 8 time 45 reach 3 stick");
    Check("settings: radius in m", Near(s.radius, 2000.0f));
    Check("settings: beat in s", s.beatMs == 2500);
    Check("settings: slow", Near(s.slow, 0.1f));
    Check("settings: chain", s.chain == 8);
    Check("settings: time in s", s.timeMs == 45000);
    Check("settings: reach in m", Near(s.reach, 300.0f));
    Check("settings: stick", s.stick);
    const Settings bad = Parse(true, "radius 999 beat 0 window 0 slow 3 chain 0 time 1 reach 50 dash 99 slash 5");
    Check("settings: out of range leaves the defaults",
          Near(bad.radius, kRadiusDefault) && bad.beatMs == kBeatDefaultMs && Near(bad.slow, 1.0f) &&
              bad.followMs == kFollowDefaultMs && Near(bad.dash, kDashDefault) &&
              Near(bad.slash, kSlashDefault) &&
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
    Check("trigger: a 10 ms lift is forgiven: still spent", !beat.Update(in).fire);
    in.rest = 0;
    in.now += kThumbGraceMs + 1;
    beat.Update(in);
    in.rest = 1;
    in.now += 10;
    beat.Update(in);
    in.now += kRestBeatMs;
    Check("trigger: lifted past the grace and down again: fires again", beat.Update(in).fire);
    RestBeat drawn;
    in.stored = false;
    in.now = 5000;
    drawn.Update(in);
    in.now += kRestBeatMs;
    Check("trigger: never with the katana going in or out", !drawn.Update(in).fire);
    RestBeat clicked;
    in.stored = true;
    in.click = true;
    in.now = 9000;
    clicked.Update(in);
    in.click = false;
    in.now += kRestBeatMs;
    Check("trigger: never just after L3", !clicked.Update(in).fire);
}

// Controllers without a thumb rest (ThumbSense.h, 2026-12-12): the thumb resting on the left stick.
void TestThumbSense() {
    namespace ts = tsv::thumbsense;
    // The thumb rest untouched for a long while: nothing moves the hand to the stick by itself.
    {
        RestBeat beat;
        RestInput in;
        in.scabbard = in.stored = true;
        in.rest = 0;
        in.stickTouch = 1;
        bool fired = false;
        for (uint64_t t = 0; t <= 5000; t += 100) {
            in.now = t;
            fired = fired || beat.Update(in).fire;
        }
        Check("thumb sense: the raw untouched rest never starts it", !fired);
        // 2026-12-14: thumb_rest.txt Yes (or no file) keeps the thumb rest however long it goes
        // untouched while the stick is used (the old Auto moved it to the stick after 3 minutes).
        const ts::Mode mode = ts::Decide(ts::ParsePick(false, ""), 1);
        ts::Hand hand;
        ts::Reading r;
        uint64_t t = 0;
        for (int i = 0; t <= 5 * 60 * 1000; ++i, t += 500) {
            r = hand.Update(mode, {t, 0, i % 2, 0.0f, false});
        }
        RestBeat stick;
        RestOutput out;
        for (uint64_t u = t; u <= t + 1000; u += 50) {
            r = hand.Update(mode, {u, 0, 1, 0.0f, false});
            in.now = u;
            in.thumb = ts::DownOf(r.state);
            in.onStick = r.mode == ts::Mode::Stick;
            out = stick.Update(in);
            if (out.fire) break;
        }
        Check("thumb sense: after 5 minutes the stick alone still starts nothing (Yes)", !out.fire);
        RestBeat rest;
        const uint64_t from = t + 2000;
        for (uint64_t u = from; u <= from + 1000; u += 50) {
            r = hand.Update(mode, {u, 1, 0, 0.0f, false});
            in.now = u;
            in.rest = 1;
            in.thumb = ts::DownOf(r.state);
            in.onStick = r.mode == ts::Mode::Stick;
            out = rest.Update(in);
            if (out.fire) break;
        }
        Check("thumb sense: after 5 minutes the thumb rest starts it", out.fire && out.by == ThumbBy::Rest);
    }
    // thumb_rest.txt No on a Quest: the thumb rest alone does not start it; the stick does.
    {
        RestBeat beat;
        RestInput in;
        in.scabbard = in.stored = true;
        in.rest = 1;
        in.stickTouch = 0;
        in.thumb = 0;
        in.onStick = true;
        bool fired = false;
        for (uint64_t t = 0; t <= 2000; t += 100) {
            in.now = t;
            fired = fired || beat.Update(in).fire;
        }
        Check("thumb sense: No: the thumb rest alone is nothing", !fired);
        in.thumb = 1;
        in.now = 3000;
        beat.Update(in);
        in.now += kRestBeatMs;
        const RestOutput out = beat.Update(in);
        Check("thumb sense: No: the thumb on the stick starts it", out.fire && out.by == ThumbBy::Stick);
    }
    // Pushed past the dead zone or clicked: walking or running, not resting.
    {
        RestBeat beat;
        RestInput in;
        in.scabbard = in.stored = true;
        in.stickOnly = true;
        in.stickTouch = 1;
        in.stick = 0.6f;
        in.now = 0;
        beat.Update(in);
        in.now = 2000;
        Check("thumb sense: challenge.txt stick: a pushed stick is nothing", !beat.Update(in).fire);
        in.stick = 0.1f;
        in.now = 2100;
        beat.Update(in);
        in.now = 2100 + kRestBeatMs;
        Check("thumb sense: challenge.txt stick: resting on it starts", beat.Update(in).fire);
    }
}

// fix/challenge-gesture2 (2026-12-15): the owner's attempts of that morning, replayed from
// tsushimavr.1.log (the thumb sensors' lines and the scabbard's), and the forgiving rules.
void TestGestureReplay() {
    // 08:57:57.307 the scabbard taken with the katana drawn (HELD); the thumb rest down at
    // 57.742, up at 59.830: nothing happened then. Now it starts after kDrawnBeatMs.
    {
        RestBeat beat;
        RestInput in;
        in.scabbard = true;
        in.drawn = true;
        in.grip = true;
        in.reach = 0.0f;
        in.rest = 0;
        bool fired = false;
        uint64_t at = 0;
        for (uint64_t t = 57307; t <= 59830; t += 11) {
            in.now = t;
            in.rest = t >= 57742 ? 1 : 0;
            const RestOutput out = beat.Update(in);
            if (out.fire && !fired) {
                fired = true;
                at = t;
                beat.Spend();
                Check("replay 08:57:57: it fires with the katana in the hand",
                      out.katana == Katana::Hand && out.refuse == Refuse::None);
            }
        }
        Check("replay 08:57:57: the drawn katana's 2.1 s rest starts it (after 1 s)",
              fired && at >= 57742 + kDrawnBeatMs && at < 57742 + kDrawnBeatMs + 20);
        // The same with challenge.txt `sheathed`: refused once, with the reason, and no start.
        RestBeat strict;
        in.sheathedOnly = true;
        int refused = 0;
        fired = false;
        for (uint64_t t = 57307; t <= 59830; t += 11) {
            in.now = t;
            in.rest = t >= 57742 ? 1 : 0;
            const RestOutput out = strict.Update(in);
            fired = fired || out.fire;
            refused += out.refuse == Refuse::Drawn ? 1 : 0;
        }
        Check("replay 08:57:57 with `sheathed`: refused once, never started", !fired && refused == 1);
    }
    // 08:58:09.395 the scabbard taken (SHEATHED), the rest down at 09.720: it started at 10.145.
    {
        RestBeat beat;
        RestInput in;
        in.scabbard = in.stored = true;
        uint64_t at = 0;
        for (uint64_t t = 58009395; t <= 58011000 && at == 0; t += 11) {
            in.now = t;
            in.rest = t >= 58009720 ? 1 : 0;
            if (beat.Update(in).fire) at = t;
        }
        Check("replay 08:58:09: the sheathed katana starts after the beat",
              at >= 58009720 + kRestBeatMs && at < 58009720 + kRestBeatMs + 20);
    }
    // 08:58:11.933 to 12.087: the rest read untouched for 150 ms in a steady rest: forgiven.
    {
        RestBeat beat;
        RestInput in;
        in.scabbard = in.stored = true;
        in.rest = 1;
        in.beatMs = 600;
        for (in.now = 1000; in.now < 1300; in.now += 11) beat.Update(in);
        in.rest = 0;
        for (in.now = 1300; in.now < 1450; in.now += 11) beat.Update(in);
        in.rest = 1;
        in.now = 1450;
        Check("forgiven: a 150 ms lift does not fire", !beat.Update(in).fire);
        in.now = 1600;
        const RestOutput out = beat.Update(in);
        Check("forgiven: a 150 ms lift does not start the count again",
              out.fire && out.forgiven == 1 && out.heldMs == 600);
        RestBeat lifted;
        in.rest = 1;
        in.now = 5000;
        lifted.Update(in);
        in.rest = 0;
        in.now = 5000 + kThumbGraceMs + 1;
        lifted.Update(in);
        in.rest = 1;
        in.now = 5000 + 600;
        Check("forgiven: a lift past the grace starts the count again", !lifted.Update(in).fire);
        RestBeat strict;
        in.graceMs = 0;
        in.now = 9000;
        strict.Update(in);
        in.rest = 0;
        in.now = 9100;
        strict.Update(in);
        in.rest = 1;
        in.now = 9600;
        Check("forgiven: `grace 0` forgives nothing", !strict.Update(in).fire);
    }
    // A sheathe with the thumb on the rest: drawn 0.6 s (under kDrawnBeatMs), going in 0.3 s,
    // then in: no start while drawn; the beat counts from the sheathe.
    {
        RestBeat beat;
        RestInput in;
        in.scabbard = true;
        in.rest = 1;
        in.drawn = true;
        bool early = false;
        for (in.now = 0; in.now < 600; in.now += 11) early = early || beat.Update(in).fire;
        in.drawn = false;
        for (; in.now < 900; in.now += 11) early = early || beat.Update(in).fire;
        in.stored = true;
        uint64_t at = 0;
        for (; in.now < 2000 && at == 0; in.now += 11) {
            if (beat.Update(in).fire) at = in.now;
        }
        Check("sheathe: no start while the blade is drawn or going in", !early);
        Check("sheathe: the beat counts from the sheathe", at >= 900 + kRestBeatMs && at < 900 + kRestBeatMs + 25);
    }
    // The near miss: the grip closed near the scabbard but not holding it.
    {
        RestBeat beat;
        RestInput in;
        in.grip = true;
        in.reach = 20.0f;
        in.stored = true;
        in.rest = 1;
        int refused = 0;
        bool fired = false;
        for (in.now = 0; in.now < 3000; in.now += 11) {
            const RestOutput out = beat.Update(in);
            refused += out.refuse == Refuse::OffScabbard ? 1 : 0;
            fired = fired || out.fire;
        }
        Check("near miss: the grip by the scabbard is told once and starts nothing", refused == 1 && !fired);
        in.grip = false;
        beat.Update(in);
        in.grip = true;
        for (uint64_t end = in.now + 1000; in.now < end; in.now += 11) {
            refused += beat.Update(in).refuse == Refuse::OffScabbard ? 1 : 0;
        }
        Check("near miss: a new grip is told again", refused == 2);
        // The one-hand seal or Raiken (a fist at the chest, the thumb on the rest): far away.
        RestBeat seal;
        in.reach = 60.0f;
        int told = 0;
        for (in.now = 10000; in.now < 13000; in.now += 11) {
            told += seal.Update(in).refuse != Refuse::None ? 1 : 0;
        }
        Check("near miss: a fist away from the scabbard is nothing", told == 0);
        // The thumb not resting: nothing either.
        RestBeat idle;
        in.reach = 10.0f;
        in.rest = 0;
        for (in.now = 20000; in.now < 23000; in.now += 11) {
            told += idle.Update(in).refuse != Refuse::None ? 1 : 0;
        }
        Check("near miss: no thumb, nothing told", told == 0);
    }
    // The scabbard held with no katana (dropped): told once, no start.
    {
        RestBeat beat;
        RestInput in;
        in.scabbard = true;
        in.gone = true;
        in.rest = 1;
        int refused = 0;
        bool fired = false;
        for (in.now = 0; in.now < 3000; in.now += 11) {
            const RestOutput out = beat.Update(in);
            refused += out.refuse == Refuse::NoKatana ? 1 : 0;
            fired = fired || out.fire;
        }
        Check("no katana: told once, no start", refused == 1 && !fired);
    }
    // The words.
    {
        const Settings d = Parse(false, "");
        Check("gesture words: defaults", d.restMs == kRestBeatMs && d.graceMs == kThumbGraceMs && !d.sheathed);
        const Settings s = Parse(true, "rest 0.6 grace 0.1 sheathed");
        Check("gesture words: rest, grace, sheathed", s.restMs == 600 && s.graceMs == 100 && s.sheathed);
        const Settings bad = Parse(true, "rest 9 grace 4");
        Check("gesture words: out of range leaves the defaults",
              bad.restMs == kRestBeatMs && bad.graceMs == kThumbGraceMs);
        Check("gesture words: grace 0 allowed", Parse(true, "grace 0").graceMs == 0);
        Check("gesture words: settings differ", !(d == s));
    }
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
    s.beatMs = 1500;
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
    s.beatMs = 1500;
    s.slow = 0.2f;
    s.chainOn = false;  // the draws' chain alone (the chain-slash: TestChainSlash)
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
    // 2026-12-15 (fix/iai-flash): the first flash takes the one looked at, and one within the
    // dash's 20 m before one beyond it (08:58:16: an Oni cut 17.5 m away with no dash).
    Foe looked[2] = {{kFoeA, 600.0f * 0.5f, 600.0f * 0.8660254f},             // 6 m, 60 deg off
                     {kFoeB, 1500.0f * 0.9961947f, 1500.0f * 0.0871557f}};  // 15 m, 5 deg off
    Check("first: the one looked at before a nearer one aside",
          PickFlashTarget(true, looked, 2, true, 0.0f, s, nullptr, 0, &apart, &how) == 1 &&
              how == Pick::FirstFront && std::fabs(apart - 1500.0f) < 1.0f);
    Foe beyond[2] = {{kFoeA, 2500.0f, 0.0f},                              // 25 m ahead
                     {kFoeB, 1500.0f * 0.5f, 1500.0f * 0.8660254f}};      // 15 m, 60 deg off
    Check("first: within the dash's 20 m before one beyond it",
          PickFlashTarget(true, beyond, 2, true, 0.0f, s, nullptr, 0, &apart, &how) == 1);
    Check("first: beyond 20 m alone is still taken (never a plain draw)",
          PickFlashTarget(true, beyond, 1, true, 0.0f, s, nullptr, 0, &apart, &how) == 0);
    Check("first: the first flash dashes up to 20 m", Near(kFirstDashCm, 2000.0f));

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
    e.speed = 20.0f;  // under the 100 cm/s default (2026-12-15; 35 from 2026-12-08)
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
    // across 0 since 2026-12-11 (every fast draw flashes); `across 10` still makes it a pull.
    Check("regular: a fast one along the line is too",
          tsv::iai::ExitWatch::Qualifies(743.0f, 5.0f, is));
    Check("regular: with across 10, along the line is not",
          !tsv::iai::ExitWatch::Qualifies(743.0f, 5.0f, tsv::iai::Parse(true, "across 10")));
}

void TestChainWords() {
    Check("chain words: chain off", !Parse(true, "chain off").chainOn);
    const Settings on = Parse(true, "chain off chain on");
    Check("chain words: chain on", on.chainOn && on.chain == kChainDefault);
    const Settings s = Parse(true, "chain 7 window 0.8 dash 12 slash 400");
    Check("chain words: chain <n> is still the most", s.chain == 7 && s.chainOn);
    Check("chain words: window is the chain's (s)", s.followMs == 800 && s.beatMs == kBeatDefaultMs);
    Check("chain words: dash in m", Near(s.dash, 1200.0f));
    Check("chain words: slash in cm/s", Near(s.slash, 400.0f));
    Check("chain words: max <n>", Parse(true, "max 3").chain == 3);
    Check("chain words: max 0 is out of range", Parse(true, "max 0").chain == kChainDefault);
}

void TestSlashWatch() {
    SlashWatch w;
    w.Rearm(1000);  // a cut landed: its swing is spent
    Check("slash: the follow-through is no slash", !w.Update(1010, 900.0f, true, 250.0f));
    Check("slash: still fast, not armed", !w.Update(1050, 700.0f, true, 250.0f) && !w.armed());
    Check("slash: not armed before the settle", !w.Update(1100, 100.0f, true, 250.0f) && !w.armed());
    Check("slash: slowing to half arms it", !w.Update(1130, 400.0f, true, 250.0f) && w.armed());
    Check("slash: a moderate new swing counts", w.Update(1160, 560.0f, true, 250.0f));
    Check("slash: once a swing", !w.Update(1170, 700.0f, true, 250.0f));
    SlashWatch slow;
    slow.Rearm(0);
    slow.Update(200, 50.0f, true, 250.0f);
    Check("slash: armed at rest", slow.armed());
    Check("slash: too slow is none", !slow.Update(210, 240.0f, true, 250.0f));
    Check("slash: 250 cm/s from rest counts", slow.Update(220, 260.0f, true, 250.0f));
    SlashWatch none;
    none.Rearm(0);
    none.Update(200, 50.0f, true, 250.0f);
    Check("slash: no blade in hand: none", !none.Update(210, 900.0f, false, 250.0f));
    none.Update(400, 50.0f, true, 250.0f);
    Check("slash: an untracked hand is none", !none.Update(410, 1.0e9f, true, 250.0f));
}

void TestChainTarget() {
    Foe foes[4];
    foes[0] = {kFoeA, 150.0f, 0.0f};    // in front, 1.5 m (cut already)
    foes[1] = {kFoeB, 500.0f, 200.0f};  // in front, 5.4 m
    foes[2] = {0x3000, -300.0f, 0.0f};  // behind, 3 m
    foes[3] = {0x4000, 700.0f, -100.0f};// in front, 7.1 m
    const uintptr_t struck[] = {kFoeA};
    float apart = 0.0f;
    Check("chain target: the nearest in front not cut yet",
          PickChainTarget(foes, 4, true, 0.0f, 800.0f, struck, 1, &apart) == 1 &&
              Near(apart, std::sqrt(500.0f * 500.0f + 200.0f * 200.0f)));
    Check("chain target: never one cut already", PickChainTarget(foes, 1, true, 0.0f, 800.0f, struck, 1) == -1);
    Check("chain target: never behind", PickChainTarget(foes + 2, 1, true, 0.0f, 800.0f, nullptr, 0) == -1);
    Check("chain target: within `dash` only", PickChainTarget(foes + 1, 1, true, 0.0f, 400.0f, nullptr, 0) == -1);
    Check("chain target: no gaze: any way", PickChainTarget(foes + 2, 1, false, 0.0f, 800.0f, nullptr, 0) == 0);
}

// A slash (Run::WatchSlash's yes) with `who` to go to.
Input Slash(uint64_t now, uintptr_t who, int foes = 3) {
    Input in = At(now, foes);
    in.slash = true;
    in.linkWho = who;
    return in;
}

void TestChainSlash() {
    const Settings s = Parse(false, "");  // the defaults: chain on, 1.2 s, no slow motion
    constexpr uintptr_t kFoeC = 0x3000;
    Run run;
    Start(run, s, 1000);
    run.Update(Draw(1100, Source::Katana, kFoeA), s);
    Output out = run.Update(Answer(1150, true), s);
    Check("chain-slash: the flash lands: the window opens, no slow motion",
          out.event == Event::Landed && !out.link && Near(out.scale, 1.0f) && !run.Slowed(1150) &&
              run.ChainOpen(1150) && run.ChainOpen(1150 + kFollowDefaultMs - 1) && !run.ChainOpen(1150 + kFollowDefaultMs));
    // WatchSlash: the draw's follow-through is not a slash; a new swing after it slowed is.
    Check("chain-slash: the follow-through asks nothing", !run.WatchSlash(1160, 800.0f, true, s));
    run.WatchSlash(1300, 120.0f, true, s);
    Check("chain-slash: a moderate slash in the window is a link", run.WatchSlash(1400, 300.0f, true, s));
    out = run.Update(Slash(1400, kFoeB), s);
    Check("chain-slash: the link dashes to the next", out.event == Event::Link && out.dash &&
                                                          !out.flash && out.target == kFoeB &&
                                                          out.sinceLand == 250 && out.sinceSlash == 0 &&
                                                          run.Linking() && Near(out.scale, 1.0f));
    Check("chain-slash: no slash while the dash is out", !run.WatchSlash(1450, 900.0f, true, s));
    // The dash may take longer than a flash's answer.
    out = run.Update(At(1400 + kCutWaitMs), s);
    Check("chain-slash: the dash's answer is waited for", out.event == Event::None && run.Linking());
    out = run.Update(Answer(1800, true), s);
    Check("chain-slash: the link lands, the window opens again", out.event == Event::Landed && out.link &&
                                                                     out.chain == 2 && run.ChainOpen(1800));
    out = run.Update(Slash(2700, kFoeC), s);
    Check("chain-slash: the next link; times since the last", out.event == Event::Link &&
                                                                 out.target == kFoeC &&
                                                                 out.sinceLand == 900 &&
                                                                 out.sinceSlash == 1300);
    Check("chain-slash: every one remembered as cut", run.struckCount() == 3);
    out = run.Update(Answer(2900, true), s);
    // Miss the window: the chain ends, the challenge (the fight) goes on.
    out = run.Update(At(2900 + kFollowDefaultMs), s);
    Check("chain-slash: no slash in the window: it lapses", out.event == Event::Lapsed &&
                                                               run.active() && !run.ChainOpen(2900 + kFollowDefaultMs));
    out = run.Update(Slash(2900 + kFollowDefaultMs + 100, 0x5000), s);
    Check("chain-slash: a slash after it lapsed is nothing", out.event == Event::None && !out.dash);
    // A draw still flashes, and a landed flash opens a new chain.
    run.Update(Draw(5800, Source::Katana, 0x5000), s);
    run.Update(Answer(5850, true), s);
    Check("chain-slash: a new flash opens a new chain", run.ChainOpen(5900));
}

void TestChainSlashEnds() {
    const Settings s = Parse(false, "");
    {
        Run run;
        Start(run, s, 1000);
        run.Update(Draw(1100, Source::Katana, kFoeA), s);
        run.Update(Answer(1150, true), s);
        Output out = run.Update(Slash(1300, 0), s);
        Check("chain-slash: nobody to go to: it ends", out.event == Event::NoLink && !out.dash &&
                                                          !run.ChainOpen(1310) && run.active());
    }
    {
        Run run;
        Start(run, s, 1000);
        run.Update(Draw(1100, Source::Katana, kFoeA), s);
        run.Update(Answer(1150, true), s);
        run.Update(Slash(1300, kFoeB), s);
        Output out = run.Update(Answer(1600, false), s);
        Check("chain-slash: a link that misses ends it", out.event == Event::Missed && out.link &&
                                                            !run.ChainOpen(1610) && run.active());
    }
    {
        Run run;
        Start(run, s, 1000);
        run.Update(Draw(1100, Source::Katana, kFoeA), s);
        run.Update(Answer(1150, true), s);
        run.Update(Slash(1300, kFoeB), s);
        Output out = run.Update(At(1300 + kLinkWaitMs), s);
        Check("chain-slash: a link with no answer is missed", out.event == Event::Missed && out.link &&
                                                                 run.step() == Step::Live);
    }
    {
        const Settings off = Parse(true, "chain off");
        Run run;
        Start(run, off, 1000);
        run.Update(Draw(1100, Source::Katana, kFoeA), off);
        run.Update(Answer(1150, true), off);
        Check("chain-slash: chain off: no window", !run.ChainOpen(1200));
        Output out = run.Update(Slash(1300, kFoeB), off);
        Check("chain-slash: chain off: a slash is nothing", out.event == Event::None);
    }
    {
        const Settings two = Parse(true, "max 2");
        Run run;
        Start(run, two, 1000);
        run.Update(Draw(1100, Source::Katana, kFoeA), two);
        run.Update(Answer(1150, true), two);
        run.Update(Slash(1300, kFoeB), two);
        Output out = run.Update(Answer(1500, true), two);
        Check("chain-slash: max reached: no window", out.chain == 2 && !run.ChainOpen(1500));
        Check("chain-slash: max reached: the challenge is over (no beat to wait for)",
              out.event == Event::Landed && out.second == Event::Ended && out.end == End::AllCut);
    }
    {
        const Settings slow = Parse(true, "slow 0.2 beat 1");
        Run run;
        Start(run, slow, 1000);
        run.Update(Draw(1100, Source::Katana, kFoeA), slow);
        Output out = run.Update(Answer(1150, true), slow);
        Check("chain-slash: `slow` brings the beat back", Near(out.scale, 0.2f) && run.ChainOpen(1150));
    }
}


// --- The challenge overhaul (ChallengeOverhaul.h) ----------------------------------------------

void TestOverhaulWords() {
    const Settings d = Parse(false, "");
    Check("overhaul: on by default", d.horn && d.oni && d.leader && d.terror);
    Check("overhaul: the horn reaches 200 m", Near(d.hornM, 200.0f) && d.hornEveryMs == 30000);
    Check("overhaul: the terror reaches 15 m for 20 s", Near(d.terrorCm, 1500.0f) && d.terrorMs == 20000);
    const Settings a = Parse(true, "horn off oni off leader off terror off");
    Check("overhaul: each part off", !a.horn && !a.oni && !a.leader && !a.terror && a.on);
    const Settings b = Parse(true, "horn 150\nhorn_every 10\noni_per_level 2\nterror 20\nterror_time 5");
    Check("overhaul: numbers", Near(b.hornM, 150.0f) && b.hornEveryMs == 10000 && b.oniPerLevel == 2 &&
                                   Near(b.terrorCm, 2000.0f) && b.terrorMs == 5000);
    const Settings c = Parse(true, "horn 999 terror 1");
    Check("overhaul: out of range keeps the default", Near(c.hornM, 200.0f) && Near(c.terrorCm, 1500.0f));
    Check("overhaul: `horn off` is not the challenge's off", Parse(true, "horn off").on);
    Check("overhaul: settings compare", !(a == d) && Parse(true, "horn off") == Parse(true, "horn off"));
}

// The war horn's poses: the head at 1.6 m looking down -z (OpenXR), the hands in stage metres.
HornPose Pose(const float left[3], const float right[3], int katanaSide) {
    HornPose p;
    p.headKnown = true;
    p.head[0] = 0.0f;
    p.head[1] = 1.6f;
    p.head[2] = 0.0f;
    p.known[0] = p.known[1] = true;
    for (int i = 0; i < 3; ++i) {
        p.hand[0][i] = left[i];
        p.hand[1][i] = right[i];
    }
    p.katanaSide = katanaSide;
    return p;
}

// `ms` of the same pose, one image every 11 ms: every event seen.
struct Seen {
    int armed = 0, blown = 0, tooSoon = 0, lapsed = 0;
    HornOutput last;
};
void Feed(WarHorn& h, const HornPose& p, uint64_t* t, uint64_t ms, Seen* seen, bool on = true) {
    for (uint64_t end = *t + ms; *t < end; *t += 11) {
        HornInput in;
        in.now = *t;
        in.on = on;
        in.hand = HornHand(p, nullptr, h.holding());
        const HornOutput out = h.Update(in);
        if (out.event == HornEvent::Armed) ++seen->armed;
        if (out.event == HornEvent::Blown) ++seen->blown;
        if (out.event == HornEvent::TooSoon) ++seen->tooSoon;
        if (out.event == HornEvent::Lapsed) ++seen->lapsed;
        if (out.event != HornEvent::None) seen->last = out;
    }
}

void TestWarHorn() {
    const float head[3] = {0.0f, 1.6f, 0.0f};
    const float ahead[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    const float mouth[3] = {0.0f, 1.5f, -0.12f};      // 10 cm under the eyes, 12 in front
    const float mouthR[3] = {0.03f, 1.5f, -0.12f};
    const float eyes[3] = {0.0f, 1.6f, -0.10f};       // a hand on the headset's front
    const float overHead[3] = {0.1f, 1.8f, 0.0f};
    const float chest[3] = {0.1f, 1.25f, -0.2f};
    const float side[3] = {0.35f, 1.1f, -0.1f};       // the katana's hand down at the side
    const float sideL[3] = {-0.35f, 1.1f, -0.1f};
    Check("horn: a hand before the mouth is at the lips", AtLips(mouth, head, ahead));
    Check("horn: a hand on the headset is not", !AtLips(eyes, head, ahead));
    Check("horn: over the head is not", !AtLips(overHead, head, ahead));
    Check("horn: at the chest is not", !AtLips(chest, head, ahead));
    // The head turned 90 degrees left (about y): its forward is -x. The mouth turns with it.
    const float turned[4] = {0.0f, 0.70710678f, 0.0f, 0.70710678f};
    const float mouthTurned[3] = {-0.12f, 1.5f, 0.0f};
    Check("horn: the mouth turns with the head", AtLips(mouthTurned, head, turned) && !AtLips(mouth, head, turned));
    float local[3];
    InHeadFrame(mouthTurned, head, turned, local);
    Check("horn: the head's frame (right, up, forward)", std::fabs(local[0]) < 0.5f &&
                                                             std::fabs(local[1] + 10.0f) < 0.5f &&
                                                             std::fabs(local[2] - 12.0f) < 0.5f);
    // Who may blow it.
    NoHorn why = NoHorn::None;
    Check("horn: the free hand at the lips, the katana's away", HornHand(Pose(mouth, side, 1), &why) == 0 && why == NoHorn::None);
    Check("horn: no katana: either hand", HornHand(Pose(sideL, mouthR, -1)) == 1);
    Check("horn: the katana's hand at the lips is not the horn",
          HornHand(Pose(sideL, mouthR, 1), &why) == -1 && why == NoHorn::KatanaHand);
    const float gripL[3] = {-0.02f, 1.47f, -0.14f};  // the left hand on the hilt, 6 cm from the right
    Check("horn: a two-handed grip before the face is not the horn",
          HornHand(Pose(gripL, mouthR, 1), &why) == -1 && why == NoHorn::HandsTogether);
    Check("horn: nothing at the lips", HornHand(Pose(chest, side, 1), &why) == -1 && why == NoHorn::NotAtLips);
    HornPose lost = Pose(mouth, side, 1);
    lost.known[1] = false;
    Check("horn: a hand lost blows nothing", HornHand(lost, &why) == -1 && why == NoHorn::NotTracked);

    // Bout 377, 13:08:12 and 13:13:42: a high swing (the sword over the head), then a two-handed cut
    // down past the face (the hands 6 cm apart), a counter held before the face: none of it arms.
    {
        WarHorn h;
        uint64_t t = 1000;
        Seen seen;
        Feed(h, Pose(sideL, overHead, 1), &t, 600, &seen);   // the sword held over the head
        Feed(h, Pose(gripL, mouthR, 1), &t, 1500, &seen);    // both hands on the hilt, before the mouth
        Feed(h, Pose(sideL, mouthR, 1), &t, 1500, &seen);    // the sword's hand alone before the face
        Feed(h, Pose(chest, overHead, 1), &t, 400, &seen);   // the swing again
        Check("horn: bout 377's swings and two-handed grips arm nothing",
              seen.armed == 0 && seen.blown == 0 && seen.tooSoon == 0 && seen.lapsed == 0);
    }
    // The other gestures at the mouth (the coordinator's review, 2026-12-21).
    {
        HornPose whistle = Pose(mouth, side, 1);
        whistle.thumbDown[0] = true;  // the horse call: the thumb on its rest at the mouth
        Check("horn: the horse call's whistle is not the horn", HornHand(whistle, &why) == -1 && why == NoHorn::ThumbDown);
        HornPose gourd = Pose(mouth, side, 1);
        gourd.free[0] = false;  // the gourd (or any gadget) held to the mouth
        Check("horn: the gourd at the mouth is not the horn", HornHand(gourd, &why) == -1 && why == NoHorn::Holding);
        HornPose clap = Pose(mouth, side, 1);
        clap.heldOff = true;  // the gesture guard: the clap, a seal or the whistle has the hands
        Check("horn: held off by the guard", HornHand(clap, &why) == -1 && why == NoHorn::HeldOff);
        Check("horn: the guard never takes a horn already held", HornHand(clap, &why, 0) == 0 && why == NoHorn::None);
        Check("horn: a clap's palms together at the mouth are no horn",
              HornHand(Pose(mouth, mouthR, -1), &why) == -1 && why == NoHorn::HandsTogether);
        WarHorn h;
        uint64_t t = 1000;
        Seen seen;
        Feed(h, whistle, &t, 2500, &seen);
        Feed(h, gourd, &t, 2500, &seen);
        Feed(h, clap, &t, 2500, &seen);
        Check("horn: the whistle, the gourd and a clap held 2.5 s each arm nothing",
              seen.armed == 0 && seen.blown == 0 && seen.lapsed == 0);
        Feed(h, Pose(chest, side, 1), &t, 300, &seen);
        Feed(h, Pose(mouth, side, 1), &t, 400, &seen);  // the deliberate horn: free, thumb off
        Feed(h, clap, &t, kBlowHoldMs, &seen);           // a seal noted after it began: the horn keeps the hand
        Check("horn: a free hand, thumb off, still blows (the guard after it does not take it)",
              seen.armed == 1 && seen.blown == 1);
    }
    // A free hand swinging past the mouth (100 ms there): nothing, not even a lapse.
    {
        WarHorn h;
        uint64_t t = 1000;
        Seen seen;
        Feed(h, Pose(chest, side, 1), &t, 200, &seen);
        Feed(h, Pose(mouth, side, 1), &t, 100, &seen);
        Feed(h, Pose(chest, side, 1), &t, 200, &seen);
        Check("horn: a hand passing the mouth does nothing", seen.armed == 0 && seen.lapsed == 0 && seen.blown == 0);
    }
    // The deliberate blow: armed after kLipsSettleMs, blown at kBlowHoldMs, once a hold.
    {
        WarHorn h;
        uint64_t t = 1000;
        Seen seen;
        Feed(h, Pose(mouth, side, 1), &t, kLipsSettleMs + 50, &seen);
        Check("horn: held to the lips, it arms", seen.armed == 1 && seen.blown == 0 && h.armed() &&
                                                    seen.last.hand == 0);
        Feed(h, Pose(mouth, side, 1), &t, kBlowHoldMs, &seen);
        Check("horn: held a second, it blows", seen.blown == 1 && seen.last.event == HornEvent::Blown &&
                                                  seen.last.heldMs >= kBlowHoldMs && seen.last.hand == 0);
        Feed(h, Pose(mouth, side, 1), &t, 3000, &seen);
        Check("horn: one blow a hold", seen.blown == 1 && seen.tooSoon == 0 && seen.lapsed == 0);
        Feed(h, Pose(chest, side, 1), &t, 300, &seen);
        Check("horn: lowered after a blow is no lapse", seen.lapsed == 0);
        Feed(h, Pose(mouth, side, 1), &t, kBlowHoldMs + 100, &seen);
        Check("horn: again within `horn_every` is too soon", seen.tooSoon == 1 && seen.last.waitMs > 0 && seen.blown == 1);
        Feed(h, Pose(chest, side, 1), &t, 300, &seen);
        t += kHornEveryDefaultMs;
        Feed(h, Pose(mouth, side, 1), &t, kBlowHoldMs + 100, &seen);
        Check("horn: after `horn_every` it blows", seen.blown == 2);
    }
    // Lowered before the second: it lapses, and says how long it was held.
    {
        WarHorn h;
        uint64_t t = 1000;
        Seen seen;
        Feed(h, Pose(mouth, side, 1), &t, 600, &seen);
        Feed(h, Pose(chest, side, 1), &t, 100, &seen);
        Check("horn: lowered too soon lapses", seen.armed == 1 && seen.lapsed == 1 && seen.blown == 0 &&
                                                  seen.last.heldMs >= 500 && seen.last.heldMs < kBlowHoldMs);
    }
    // The other hand joins it at the mouth (a grip): the hold ends.
    {
        WarHorn h;
        uint64_t t = 1000;
        Seen seen;
        Feed(h, Pose(mouth, side, -1), &t, 500, &seen);
        Feed(h, Pose(mouth, mouthR, -1), &t, 1500, &seen);
        Check("horn: both hands at the mouth end the hold", seen.armed == 1 && seen.lapsed == 1 && seen.blown == 0);
    }
    {
        WarHorn h;
        uint64_t t = 1000;
        Seen seen;
        Feed(h, Pose(mouth, side, 1), &t, 2000, &seen, false);
        Check("horn: `horn off` arms nothing", seen.armed == 0 && seen.blown == 0 && !h.armed());
    }
}

// The alarm held after a blow (bout 407: the game put a written alarm back within half a second).
void TestHornHold() {
    HornHold h;
    Check("horn hold: nothing before a blow", !h.Due(5000) && !h.End(60000) && !h.Holding(5000));
    h.Start(1000);
    Check("horn hold: not again at once", !h.Due(1000) && !h.Due(1500));
    int writes = 0;
    bool ended = false;
    for (uint64_t t = 1000; t <= 1000 + kHornHearMs + 2000; t += 11) {
        if (h.Due(t)) ++writes;
        if (h.End(t)) {
            Check("horn hold: ends once, after the hearing", !ended && t > 1000 + kHornHearMs);
            ended = true;
        }
    }
    Check("horn hold: written again each second while it holds",
          writes >= static_cast<int>(kHornHearMs / kHornHoldEveryMs) - 1 &&
              writes <= static_cast<int>(kHornHearMs / kHornHoldEveryMs));
    Check("horn hold: it ended", ended && !h.Holding(1000 + kHornHearMs + 5000));
    h.Start(100000);
    Check("horn hold: a new blow holds again", h.Holding(100500) && h.Due(101000) && !h.End(110000));

    // The fight it was blown in is gone: a death, the respawn, a load (the world's generation moved).
    HornHold d;
    d.Start(1000, 7);
    Check("horn hold: the same world, in play: it goes on", d.Stops(1011, true, 7) == HornStop::None && d.Due(2000));
    Check("horn hold: a death or a load ends it", d.Stops(2011, true, 8) == HornStop::World);
    Check("horn hold: ... told once, and nothing is written after it",
          d.Stops(2022, true, 8) == HornStop::None && !d.Holding(3000) && !d.Due(5000) && !d.End(60000));
    d.Start(70000, 8);
    Check("horn hold: a new blow in the new world holds", d.Stops(70011, true, 8) == HornStop::None && d.Due(71000));
    // Out of play: a finisher's camera (0.8 s) does not end it, a cutscene or a menu does.
    HornHold c;
    c.Start(1000, 7);
    bool stopped = false;
    for (uint64_t t = 1011; t < 1800; t += 11) stopped = stopped || c.Stops(t, false, 7) != HornStop::None;
    Check("horn hold: 0.8 s of another camera keeps it", !stopped && c.Stops(1800, true, 7) == HornStop::None && c.Due(2000));
    uint64_t endedAt = 0;
    for (uint64_t t = 2011; t < 6000 && !endedAt; t += 11) endedAt = c.Stops(t, false, 7) == HornStop::Away ? t : 0;
    Check("horn hold: play left for 1.5 s ends it", endedAt >= 1800 + kHornAwayMs && endedAt < 1800 + kHornAwayMs + 30);
    HornHold g;
    g.Start(1000, 7);
    Check("horn hold: no image for 3 s (a load) ends it", g.Stops(4000, true, 7) == HornStop::Away);
}

void TestOniWave() {
    Check("oni wave: none at level 0", OniWaveSize(0, 1, true) == 0);
    Check("oni wave: the level's Oni", OniWaveSize(1, 1, true) == 1 && OniWaveSize(3, 1, true) == 3);
    Check("oni wave: per level", OniWaveSize(2, 2, false) == 4);
    Check("oni wave: never past a group's most", OniWaveSize(3, 3, true) == kOniWaveMost - 1 &&
                                                     OniWaveSize(3, 3, false) == kOniWaveMost);
    Check("oni wave: filling", WaveStep(3, 1, 1, false, false, 10.0f, 1000) == WaveState::Filling);
    Check("oni wave: fighting", WaveStep(3, 3, 3, true, false, 10.0f, 5000) == WaveState::Fighting);
    Check("oni wave: beaten", WaveStep(3, 3, 0, true, false, 10.0f, 60000) == WaveState::Beaten);
    Check("oni wave: never came", WaveStep(3, 3, 0, false, false, 10.0f, 60000) == WaveState::NeverCame);
    Check("oni wave: nobody could be made", WaveStep(3, 0, 0, false, false, 10.0f, kWaveFillMs) == WaveState::NeverCame);
    Check("oni wave: a death abandons it", WaveStep(3, 3, 2, true, true, 10.0f, 5000) == WaveState::Abandoned);
    Check("oni wave: riding off abandons it", WaveStep(3, 3, 2, true, false, kWaveLeaveM + 1.0f, 5000) == WaveState::Abandoned);
    Check("oni wave: a half-made wave all down while filling waits",
          WaveStep(3, 1, 0, true, false, 10.0f, 2000) == WaveState::Filling);
}

void TestTerror() {
    Check("terror: none without a cut", TerrorStrength(5000, 0) == 0.0f);
    Check("terror: fast is the most", Near(TerrorStrength(5000, 5), 1.0f));
    Check("terror: slow is the floor", Near(TerrorStrength(60000, 2), kTerrorFloor));
    const float mid = TerrorStrength(25000, 5);  // 5 s a cut
    Check("terror: between", mid > kTerrorFloor && mid < 1.0f);
    Check("terror: rolls are stable", TerrorRoll(0x1234, 99) == TerrorRoll(0x1234, 99));
    int n = 0, staggered = 0;
    for (uintptr_t who = 0x10000; who < 0x10000 + 0x400 * 64; who += 0x400, ++n) {
        const float r = TerrorRoll(who, 777);
        if (r < 0.0f || r >= 1.0f) staggered = -100000;
        staggered += Staggers(who, 777, 1.0f) ? 1 : 0;
    }
    Check("terror: rolls in 0..1 and the most terror staggers everyone", staggered == n);
    float way[2];
    Check("terror: away from the onryō", AwayWay(300.0f, 400.0f, way) && Near(way[0], 0.6f) && Near(way[1], 0.8f));
    Check("terror: no way on the onryō", !AwayWay(0.0f, 0.0f, way));
}

void TestWin() {
    const Settings s = Parse(true, "max 2");
    {
        Run run;
        Start(run, s, 1000);
        run.Update(Draw(1100, Source::Katana, kFoeA), s);
        Output out = run.Update(Answer(1200, true), s);
        Check("win: not yet", out.won == Win::None);
        run.Update(Draw(2000, Source::Katana, kFoeB), s);
        out = run.Update(Answer(2100, true), s);
        Check("win: the chain full is a win", out.won == Win::ChainFull && out.fightMs == 1100);
    }
    {
        const Settings t = Parse(true, "max 5");
        Run run;
        Start(run, t, 1000);
        for (int i = 0; i < kWinCuts; ++i) {
            run.Update(Draw(2000 + 1000 * i, Source::Katana, 0x100 + i), t);
            run.Update(Answer(2100 + 1000 * i, true), t);
        }
        // Everyone gone: the fight is over.
        Output out;
        for (uint64_t now = 6000; now < 20000 && out.won == Win::None; now += 500) out = run.Update(At(now, 0), t);
        Check("win: ending with enough cuts is a win", out.won == Win::EndedWithCuts);
    }
    {
        const Settings t = Parse(true, "max 5");
        Run run;
        Start(run, t, 1000);
        run.Update(Draw(1100, Source::Katana, kFoeA), t);
        run.Update(Answer(1200, true), t);
        Input in = At(1500);
        in.abort = true;
        Check("win: an abort is no win", run.Update(in, t).won == Win::None);
    }
}

int main() {
    TestFirstFlash();
    TestSettings();
    TestThumbRest();
    TestThumbSense();
    TestGestureReplay();
    TestStart();
    TestAnyWeaponFlashes();
    TestTarget();
    TestSlowdown();
    TestChain();
    TestEnd();
    TestChainWords();
    TestSlashWatch();
    TestChainTarget();
    TestChainSlash();
    TestChainSlashEnds();
    TestOverhaulWords();
    TestWarHorn();
    TestHornHold();
    TestOniWave();
    TestTerror();
    TestWin();
    std::printf("challenge_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
