// Offline checks for the attack lunge (src/game/Lunge.h, docs/ATTACK-LUNGE.md): lunge.txt's words,
// the swing's strength to distance and time, one lunge per swing with a cooldown and its raise,
// the speed-only swings (fists, scabbard), where to (the engaged enemy, the gaze cone, the gaze),
// the gates, and the push in the move commit: eased, stopped short of him and of a wall, cut short.
//
//   build\bin\lunge_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "game/Lunge.h"

using namespace tsv::lunge;

namespace {

int g_checks = 0;
int g_failed = 0;

void Check(const char* name, bool ok) {
    ++g_checks;
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", name);
    g_failed += ok ? 0 : 1;
}

bool Near(float a, float b, float tol = 0.01f) { return std::fabs(a - b) <= tol; }

constexpr float kDt = 1.0f / 90.0f;

void TestParse() {
    const Config none = Parse("", false);
    Check("parse: no file is off", !none.on);
    const Config empty = Parse("", true);
    Check("parse: an empty file is on", empty.on);
    Check("parse: defaults", Near(empty.least, 50.0f) && Near(empty.most, 100.0f) &&
                                 Near(empty.quick, 0.15f) && Near(empty.slow, 0.25f) &&
                                 Near(empty.bladeMin, 1000.0f) && Near(empty.fistMin, 300.0f) &&
                                 Near(empty.stopShort, 90.0f) &&
                                 Near(empty.fistStopShort, 45.0f) && Near(empty.cooldown, 0.35f) &&
                                 Near(empty.reach, 350.0f));
    Check("parse: on", Parse("on\n", true).on);
    Check("parse: off", !Parse("on\noff\n", true).on);
    const Config c = Parse("distance 0.2 0.6\ntime 0.1 0.3\nmin_speed 800 250\nhard_speed 2000 900\n"
                           "stop_short 1.2\ncooldown 0.5\nreach 4  # comment\n",
                           true);
    Check("parse: distance (m to cm)", Near(c.least, 20.0f) && Near(c.most, 60.0f));
    Check("parse: time", Near(c.quick, 0.1f) && Near(c.slow, 0.3f));
    Check("parse: min_speed blade and fist", Near(c.bladeMin, 800.0f) && Near(c.fistMin, 250.0f));
    Check("parse: hard_speed", Near(c.bladeHard, 2000.0f) && Near(c.fistHard, 900.0f));
    Check("parse: stop_short, cooldown, reach",
          Near(c.stopShort, 120.0f) && Near(c.cooldown, 0.5f) && Near(c.reach, 400.0f));
    Check("parse: one stop_short keeps the fists' own", Near(c.fistStopShort, 45.0f));
    const Config two = Parse("stop_short 1.0 0.5\n", true);
    Check("parse: stop_short blade and fist", Near(two.stopShort, 100.0f) && Near(two.fistStopShort, 50.0f));
    Check("stop short: the fists' own, the blade's for the rest",
          Near(StopShort(two, Source::Fist), 50.0f) && Near(StopShort(two, Source::LeftFist), 50.0f) &&
              Near(StopShort(two, Source::Blade), 100.0f) && Near(StopShort(two, Source::Blunt), 100.0f));
    const Config tiny = Parse("stop_short 0.9 0\n", true);
    Check("parse: the fists' stop_short clamped", Near(tiny.fistStopShort, 30.0f));
    const Config one = Parse("time 0.2\ndistance 0.5\nmin_speed 700\n", true);
    Check("parse: one time for both", Near(one.quick, 0.2f) && Near(one.slow, 0.2f));
    Check("parse: one distance for both", Near(one.least, 50.0f) && Near(one.most, 50.0f));
    Check("parse: one min_speed keeps the fists'", Near(one.bladeMin, 700.0f) && Near(one.fistMin, 300.0f));
    const Config wild = Parse("distance 9 -1\ntime 0 5\nstop_short 0\nhard_speed 10\nreach x\n", true);
    Check("parse: clamped", Near(wild.least, 200.0f) && Near(wild.most, 200.0f) &&
                                Near(wild.quick, 0.05f) && Near(wild.slow, 1.0f) &&
                                Near(wild.stopShort, 30.0f) && Near(wild.reach, 350.0f));
    Check("parse: hard above min", wild.bladeHard > wild.bladeMin);
    Check("parse: unknown words skipped", Parse("banana 3\non\n", true).on);
}

void TestStrength() {
    const Config c = Parse("distance 0.3 0.8\n", true);  // the old defaults' numbers
    Check("strength: the defaults are 0.5 to 1.0 m",
          Near(DistanceFor(Config{}, Source::Blade, 1000.0f), 50.0f) &&
              Near(DistanceFor(Config{}, Source::Fist, 1100.0f), 100.0f));
    Check("strength: the slowest is the least",
          Near(DistanceFor(c, Source::Blade, 1000.0f), 30.0f) &&
              Near(SecondsFor(c, Source::Blade, 1000.0f), 0.15f));
    Check("strength: a hard swing is the most",
          Near(DistanceFor(c, Source::Blade, 3000.0f), 80.0f) &&
              Near(SecondsFor(c, Source::Blade, 3000.0f), 0.25f));
    Check("strength: harder still is the most", Near(DistanceFor(c, Source::Blade, 9000.0f), 80.0f));
    Check("strength: half way", Near(DistanceFor(c, Source::Blade, 2000.0f), 55.0f));
    Check("strength: fists have their own speeds",
          Near(DistanceFor(c, Source::Fist, 300.0f), 30.0f) &&
              Near(DistanceFor(c, Source::LeftFist, 1100.0f), 80.0f));
    Check("strength: not a number is the least", Near(DistanceFor(c, Source::Blade, NAN), 30.0f));
    Check("profile: eased out", Near(Profile(0.0f, 0.2f, 60.0f), 0.0f) &&
                                    Near(Profile(0.1f, 0.2f, 60.0f), 45.0f) &&
                                    Near(Profile(0.2f, 0.2f, 60.0f), 60.0f) &&
                                    Near(Profile(1.0f, 0.2f, 60.0f), 60.0f));
}

void TestEpisode() {
    Episode e;
    Check("episode: slow is none", !e.Update(100.0f, 300.0f) && e.number() == 0);
    Check("episode: fast begins one", e.Update(400.0f, 300.0f) && e.number() == 1);
    e.Update(900.0f, 300.0f);
    Check("episode: holds above the end", e.Update(150.0f, 300.0f) && e.peak() == 900.0f);
    Check("episode: ends below it", !e.Update(50.0f, 300.0f));
    Check("episode: the next is a new one", e.Update(320.0f, 300.0f) && e.number() == 2 &&
                                                Near(e.peak(), 320.0f));
}

void TestTrigger() {
    const Config c;
    Trigger t;
    double now = 0.0;
    Ask a = t.Update(Source::Blade, 1, true, 600.0f, now, c);
    Check("trigger: too slow, none", a.act == Act::None);
    a = t.Update(Source::Blade, 1, true, 1450.0f, now += kDt, c);
    Check("trigger: fast enough begins", a.act == Act::Begin && a.number == 1 &&
                                             Near(a.distance, DistanceFor(c, Source::Blade, 1450.0f)));
    a = t.Update(Source::Blade, 1, true, 1460.0f, now += kDt, c);
    Check("trigger: a small rise is nothing", a.act == Act::None);
    a = t.Update(Source::Blade, 1, true, 2600.0f, now += kDt, c);
    Check("trigger: the same swing faster raises", a.act == Act::Raise &&
                                                       Near(a.distance, DistanceFor(c, Source::Blade, 2600.0f)));
    a = t.Update(Source::Blade, 1, true, 3000.0f, now += 0.5, c);
    Check("trigger: no raise once it is over", a.act == Act::None);
    a = t.Update(Source::Blade, 1, false, 3000.0f, now += kDt, c);
    Check("trigger: one per swing", a.act == Act::None);
    // A new swing within the cooldown: none; after: one.
    Trigger u;
    now = 10.0;
    Check("trigger: first", u.Update(Source::Blade, 5, true, 2000.0f, now, c).act == Act::Begin);
    Check("trigger: a fist within the cooldown waits",
          u.Update(Source::Fist, 1, true, 900.0f, now + 0.1, c).act == Act::None);
    Check("trigger: the same fist after the cooldown lunges",
          u.Update(Source::Fist, 1, true, 900.0f, now + 0.4, c).act == Act::Begin);
    Check("trigger: the other fist has its own swing",
          u.Update(Source::LeftFist, 1, true, 900.0f, now + 0.8, c).act == Act::Begin);
    Check("trigger: a new blade swing after the cooldown",
          u.Update(Source::Blade, 6, true, 2000.0f, now + 1.2, c).act == Act::Begin);
    Check("trigger: off is none",
          u.Update(Source::Blade, 7, true, 2000.0f, now + 5.0, Parse("off", true)).act == Act::None);
    Check("trigger: not active is none",
          u.Update(Source::Blade, 8, false, 2000.0f, now + 6.0, c).act == Act::None);
}

void TestChoose() {
    const Config c;
    const float jin[2] = {0.0f, 0.0f};
    const float gaze = 0.0f;  // along +X
    const float engagedAt[2] = {200.0f, 50.0f};
    Foe foes[3];
    foes[0] = {0xA, {150.0f, 0.0f}};
    foes[1] = {0xB, {100.0f, 20.0f}};
    foes[2] = {0xC, {-80.0f, 0.0f}};  // behind
    Aim a = Choose(jin, true, gaze, 0xE, engagedAt, foes, 3, c);
    Check("choose: the engaged enemy first", a.toward == Toward::Engaged && a.who == 0xE &&
                                                 Near(a.gap, std::hypot(200.0f, 50.0f), 0.1f));
    Check("choose: the way to him", Near(a.way[0], 200.0f / a.gap) && Near(a.way[1], 50.0f / a.gap));
    a = Choose(jin, true, gaze, 0, nullptr, foes, 3, c);
    Check("choose: else the nearest in the cone", a.toward == Toward::Cone && a.who == 0xB);
    const float behindAt[2] = {-150.0f, 10.0f};
    a = Choose(jin, true, gaze, 0xE, behindAt, foes, 1, c);
    Check("choose: an engaged enemy behind is passed over", a.toward == Toward::Cone && a.who == 0xA);
    const float farAt[2] = {500.0f, 0.0f};
    a = Choose(jin, true, gaze, 0xE, farAt, nullptr, 0, c);
    Check("choose: out of reach, along the gaze", a.toward == Toward::Gaze && a.who == 0 &&
                                                      Near(a.way[0], 1.0f) && Near(a.way[1], 0.0f));
    a = Choose(jin, true, 1.5707963f, 0, nullptr, foes + 2, 1, c);
    Check("choose: the gaze's way", a.toward == Toward::Gaze && Near(a.way[1], 1.0f));
    a = Choose(jin, false, 0.0f, 0, nullptr, foes + 2, 1, c);
    Check("choose: no gaze, any foe in reach", a.toward == Toward::Cone && a.who == 0xC);
    a = Choose(jin, false, 0.0f, 0, nullptr, nullptr, 0, c);
    Check("choose: nothing at all", a.toward == Toward::None);
    // A fist: never along the gaze; a foe 55 degrees off the gaze is still its target.
    a = Choose(jin, true, gaze, 0xE, farAt, nullptr, 0, c, true);
    Check("choose: a fist with no foe in reach goes nowhere", a.toward == Toward::None);
    Foe side[1] = {{0xD, {100.0f * 0.574f, 100.0f * 0.819f}}};  // 55 degrees off
    Check("choose: a blade's cone passes a foe 55 degrees off",
          Choose(jin, true, gaze, 0, nullptr, side, 1, c).toward == Toward::Gaze);
    a = Choose(jin, true, gaze, 0, nullptr, side, 1, c, true);
    Check("choose: a fist's wider cone takes him", a.toward == Toward::Cone && a.who == 0xD);
}

void TestGates() {
    const float way[2] = {1.0f, 0.0f};
    GateIn g;
    Check("gate: open", GateOf(g, way) == Gate::Open);
    g.onFoot = false;
    Check("gate: riding or climbing", GateOf(g, way) == Gate::NotOnFoot);
    g = GateIn{};
    g.pair = true;
    Check("gate: a pair", GateOf(g, way) == Gate::Pair);
    g = GateIn{};
    g.finisher = true;
    Check("gate: a finisher", GateOf(g, way) == Gate::Finisher);
    g = GateIn{};
    g.dash = true;
    Check("gate: a dash", GateOf(g, way) == Gate::Dash);
    g = GateIn{};
    g.ground = false;
    Check("gate: in the air", GateOf(g, way) == Gate::NotGround);
    g = GateIn{};
    g.roomBlocked = true;
    g.roomWay[0] = 1.0f;
    Check("gate: a room-scale wall that way", GateOf(g, way) == Gate::RoomWall);
    g.roomWay[0] = -1.0f;
    Check("gate: a room-scale wall behind is no gate", GateOf(g, way) == Gate::Open);
}

// Runs a push to its end: Jin at `jin` (the game keeps him still), the target at `target`.
float Run(Push& p, float jin[2], bool targetKnown, const float target[2], const GateIn& g,
          int most = 200) {
    float total = 0.0f;
    for (int i = 0; i < most && p.running(); ++i) {
        float add[2];
        p.Step(jin, targetKnown, target, kDt, g, add);
        jin[0] += add[0];
        jin[1] += add[1];
        total += std::hypot(add[0], add[1]);
    }
    return total;
}

Request MakeRequest(uint64_t who, float distance, float seconds) {
    Request r;
    r.aim.who = who;
    r.aim.toward = who ? Toward::Engaged : Toward::Gaze;
    r.aim.way[0] = 1.0f;
    r.aim.way[1] = 0.0f;
    r.distance = distance;
    r.seconds = seconds;
    r.stopShort = 90.0f;
    r.number = 3;
    return r;
}

void TestPush() {
    const GateIn open;
    // Far target: the whole push, over its time.
    {
        Push p;
        float jin[2] = {0.0f, 0.0f};
        const float target[2] = {400.0f, 0.0f};
        p.Begin(MakeRequest(0xE, 62.0f, 0.2f), jin);
        const float moved = Run(p, jin, true, target, open);
        Check("push: the whole push", Near(moved, 62.0f, 0.05f) && p.end() == End::Full);
        Check("push: over its time", Near(p.elapsed(), 0.2f, kDt + 0.001f));
        Check("push: toward him", Near(jin[0], 62.0f, 0.05f) && Near(jin[1], 0.0f));
    }
    // Eased out: the first half of the time makes 3/4 of it.
    {
        Push p;
        float jin[2] = {0.0f, 0.0f};
        p.Begin(MakeRequest(0, 80.0f, 0.2f), jin);
        float add[2];
        const float none[2] = {};
        p.Step(jin, false, none, kDt, open, add);  // the first update: no time yet
        Check("push: nothing on the first update", Near(add[0], 0.0f));
        float sum = 0.0f;
        for (int i = 0; i < 9; ++i) {
            p.Step(jin, false, none, kDt, open, add);
            sum += add[0];
        }
        Check("push: eased out", Near(sum, Profile(9 * kDt, 0.2f, 80.0f), 0.05f) && sum > 0.5f * 80.0f);
    }
    // Near target: stops stop_short from him.
    {
        Push p;
        float jin[2] = {0.0f, 0.0f};
        const float target[2] = {130.0f, 0.0f};
        p.Begin(MakeRequest(0xE, 80.0f, 0.25f), jin);
        Run(p, jin, true, target, open);
        Check("push: stopped short of him", p.end() == End::Short && Near(jin[0], 40.0f, 0.05f));
        Check("push: 0.9 m left", Near(p.gapLeft(), 90.0f, 0.05f));
    }
    // Already within stop_short: nothing.
    {
        Push p;
        float jin[2] = {0.0f, 0.0f};
        const float target[2] = {70.0f, 0.0f};
        p.Begin(MakeRequest(0xE, 80.0f, 0.25f), jin);
        const float moved = Run(p, jin, true, target, open);
        Check("push: already close, none", Near(moved, 0.0f) && p.end() == End::Short);
    }
    // He steps toward Jin during it: never past stop_short.
    {
        Push p;
        float jin[2] = {0.0f, 0.0f};
        float target[2] = {200.0f, 0.0f};
        p.Begin(MakeRequest(0xE, 80.0f, 0.25f), jin);
        float closest = 1e9f;
        for (int i = 0; i < 60 && p.running(); ++i) {
            float add[2];
            target[0] -= 400.0f * kDt;  // he comes at 4 m/s
            p.Step(jin, true, target, kDt, open, add);
            jin[0] += add[0];
            closest = std::fmin(closest, target[0] - jin[0]);
        }
        Check("push: never nearer than stop_short", closest >= 90.0f - 0.05f);
    }
    // He moves sideways: the way follows him.
    {
        Push p;
        float jin[2] = {0.0f, 0.0f};
        const float target[2] = {0.0f, 300.0f};
        Request r = MakeRequest(0xE, 60.0f, 0.2f);
        p.Begin(r, jin);
        Run(p, jin, true, target, open);
        Check("push: follows him", jin[1] > 55.0f && std::fabs(jin[0]) < 1.0f);
    }
    // A wall: stops kStandOff short of it.
    {
        Push p;
        float jin[2] = {0.0f, 0.0f};
        const float none[2] = {};
        p.Begin(MakeRequest(0, 80.0f, 0.25f), jin);
        p.SetWall(70.0f);
        Run(p, jin, false, none, open);
        Check("push: stopped short of a wall", p.end() == End::Wall &&
                                                   Near(jin[0], 70.0f - kStandOff, 0.05f));
    }
    // A gate mid-way: cut short.
    {
        Push p;
        float jin[2] = {0.0f, 0.0f};
        const float none[2] = {};
        p.Begin(MakeRequest(0, 80.0f, 0.25f), jin);
        float add[2];
        for (int i = 0; i < 5; ++i) p.Step(jin, false, none, kDt, open, add);
        GateIn air;
        air.ground = false;
        p.Step(jin, false, none, kDt, air, add);
        Check("push: cut short by a gate", !p.running() && p.end() == End::Gated &&
                                               p.gate() == Gate::NotGround && Near(add[0], 0.0f));
        Check("push: what it made before stays", p.pushed() > 0.0f && p.pushed() < 80.0f);
    }
    // Raised while running: longer.
    {
        Push p;
        float jin[2] = {0.0f, 0.0f};
        const float none[2] = {};
        p.Begin(MakeRequest(0, 40.0f, 0.15f), jin);
        float add[2];
        p.Step(jin, false, none, kDt, open, add);
        p.Step(jin, false, none, kDt, open, add);
        p.Raise(Source::Blade, 3, 80.0f, 0.25f, 3000.0f);
        p.Raise(Source::Blade, 4, 200.0f, 1.0f, 9000.0f);  // another swing's: not this one
        Run(p, jin, false, none, open);
        Check("push: raised", Near(p.pushed(), 80.0f, 0.05f) && Near(p.request().speed, 3000.0f));
    }
    // A long update (a hitch) is no jump.
    {
        Push p;
        float jin[2] = {0.0f, 0.0f};
        const float none[2] = {};
        p.Begin(MakeRequest(0, 80.0f, 0.25f), jin);
        float add[2];
        p.Step(jin, false, none, kDt, open, add);
        p.Step(jin, false, none, 2.0f, open, add);
        Check("push: a hitch is kLongestStep", add[0] <= Profile(kLongestStep, 0.25f, 80.0f) + 0.01f);
    }
    // Lost.
    {
        Push p;
        const float jin[2] = {0.0f, 0.0f};
        p.Begin(MakeRequest(0, 80.0f, 0.25f), jin);
        p.Lose();
        Check("push: lost", !p.running() && p.end() == End::Lost);
    }
    // Not a number: lost, nothing added.
    {
        Push p;
        const float jin[2] = {0.0f, 0.0f};
        p.Begin(MakeRequest(0, 80.0f, 0.25f), jin);
        const float bad[2] = {NAN, 0.0f};
        const float none[2] = {};
        float add[2] = {1.0f, 1.0f};
        p.Step(bad, false, none, kDt, open, add);
        Check("push: not a number adds nothing", add[0] == 0.0f && add[1] == 0.0f && !p.running());
    }
    // The wall ray: from his hips, the push and kStandOff ahead.
    {
        const float at[3] = {10.0f, 20.0f, 5.0f};
        const float way[2] = {0.0f, 1.0f};
        float from[3], to[3];
        WallRay(at, way, 80.0f, from, to);
        Check("wall ray", Near(from[2], 5.0f + kRayHeight) && Near(to[1], 20.0f + 80.0f + kStandOff) &&
                              Near(to[0], 10.0f) && Near(to[2], from[2]));
    }
}

}  // namespace

int main() {
    TestParse();
    TestStrength();
    TestEpisode();
    TestTrigger();
    TestChoose();
    TestGates();
    TestPush();
    std::printf("%d of %d checks passed\n", g_checks - g_failed, g_checks);
    return g_failed == 0 ? 0 : 1;
}
