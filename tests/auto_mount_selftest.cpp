// Offline checks for getting on the horse by walking or jumping to it (AutoMount.h): the file's
// words, the gate's curve after a dismount, the zone around the saddle, the speeds, and when RT
// is pressed. Run: build\bin\auto_mount_selftest.exe
#include <cmath>
#include <cstdio>

#include "game/AutoMount.h"

namespace {
int g_checks = 0;
int g_failed = 0;
void Check(const char* name, bool ok) {
    ++g_checks;
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", name);
    g_failed += ok ? 0 : 1;
}
bool Near(float a, float b, float e = 0.01f) {
    return std::fabs(a - b) <= e;
}

using namespace tsv::automount;

void TestParse() {
    const Config d = Parse(nullptr);
    Check("defaults: on, not probe, 90 cm, 3 s shut, 4 s ease",
          d.on && !d.probe && d.range == 90.0f && d.cooldown == 3.0f && d.ease == 4.0f);
    Check("an empty file: on", Parse("").on && !Parse("\r\n").probe);
    Check("off", !Parse("off\n").on);
    Check("OFF in capitals", !Parse("OFF").on);
    Check("probe", Parse("probe").on && Parse("probe").probe);
    const Config n = Parse("range 120\ncooldown 5 ease 2.5\n");
    Check("range, cooldown, ease", Near(n.range, 120.0f) && Near(n.cooldown, 5.0f) &&
                                       Near(n.ease, 2.5f) && n.on);
    Check("range=60 with an equals sign", Near(Parse("range=60").range, 60.0f));
    const Config wild = Parse("range 10 cooldown 99 ease -1 hello 7");
    Check("out of range numbers and unknown words keep the defaults",
          wild.range == 90.0f && wild.cooldown == 3.0f && wild.ease == 4.0f &&
              wild.on);
    Check("a number with no name is skipped", Parse("50").range == 90.0f);
    Check("cooldown 0 and ease 0 are allowed",
          Parse("cooldown 0 ease 0").cooldown == 0.0f && Parse("cooldown 0 ease 0").ease == 0.0f);
    Check("Same", Same(Parse(nullptr), Config()) && !Same(Parse("probe"), Config()));
}

void TestGate() {
    const Config c;
    const Gate never = GateAt(c, -1.0f);
    Check("gate: never off this session: easy, full", never.state == GateState::Easy &&
                                                           never.scale == 1.0f &&
                                                           never.approach == kEasyApproach);
    Check("gate: NAN is never", GateAt(c, NAN).state == GateState::Easy);
    Check("gate: just off: shut", GateAt(c, 0.0f).state == GateState::Shut &&
                                      GateAt(c, 0.0f).scale == 0.0f);
    Check("gate: 2.99 s: still shut", GateAt(c, 2.99f).state == GateState::Shut);
    const Gate open = GateAt(c, 3.0f);
    Check("gate: at the cooldown: hard, the small zone, the hard approach",
          open.state == GateState::Hard && Near(open.scale, kHardScale) &&
              Near(open.approach, kHardApproach) && Near(open.eased, 0.0f));
    const Gate mid = GateAt(c, 5.0f);
    Check("gate: halfway through the ease: halfway (smoothstep 0.5)",
          mid.state == GateState::Hard && Near(mid.eased, 0.5f) &&
              Near(mid.scale, kHardScale + (1.0f - kHardScale) * 0.5f) &&
              Near(mid.approach, (kHardApproach + kEasyApproach) * 0.5f));
    const Gate quarter = GateAt(c, 4.0f);
    Check("gate: a quarter in: eased 0.156 (slow start)", Near(quarter.eased, 0.15625f, 0.001f));
    Check("gate: 7 s: easy", GateAt(c, 7.0f).state == GateState::Easy &&
                                 GateAt(c, 7.0f).scale == 1.0f);
    Check("gate: long off: easy", GateAt(c, 600.0f).state == GateState::Easy);
    bool rising = true;
    float last = -1.0f, lastApproach = 1e9f;
    for (float t = 3.0f; t <= 7.5f; t += 0.05f) {
        const Gate g = GateAt(c, t);
        rising = rising && g.scale >= last - 1e-6f && g.approach <= lastApproach + 1e-4f;
        last = g.scale;
        lastApproach = g.approach;
    }
    Check("gate: the zone only grows and the approach only drops after the cooldown", rising);
    Config instant;
    instant.ease = 0.0f;
    Check("gate: ease 0: easy at once after the cooldown",
          GateAt(instant, 3.0f).state == GateState::Easy &&
              GateAt(instant, 2.9f).state == GateState::Shut);
    Config none;
    none.cooldown = 0.0f;
    Check("gate: cooldown 0: hard at once", GateAt(none, 0.0f).state == GateState::Hard);
}

// Jin's root at (x, y, z) facing world +x (identity rows), the horse's reins at the saddle's
// front at `saddle`, the horse facing `+x` when `facing` is 1 (its left end at +y).
void Root(float out[16], float x, float y, float z) {
    for (int i = 0; i < 16; ++i) out[i] = 0.0f;
    out[0] = out[5] = out[10] = out[15] = 1.0f;
    out[12] = x;
    out[13] = y;
    out[14] = z;
}
void Ends(float out[2][3], float x, float y, float z, float headingDeg) {
    const float a = headingDeg * 3.14159265f / 180.0f;
    // The horse's left is its forward turned a quarter counter-clockwise.
    const float lx = -std::sin(a), ly = std::cos(a);
    out[0][0] = x + lx * kReinsApart * 0.5f;
    out[0][1] = y + ly * kReinsApart * 0.5f;
    out[0][2] = z;
    out[1][0] = x - lx * kReinsApart * 0.5f;
    out[1][1] = y - ly * kReinsApart * 0.5f;
    out[1][2] = z;
}

void TestLocate() {
    float root[16], ends[2][3];
    // The saddle's front 150 cm up, 60 cm to Jin's left; the horse faces +x like him.
    Root(root, 0.0f, 0.0f, 0.0f);
    Ends(ends, 0.0f, 60.0f, 150.0f, 0.0f);
    Place p = Locate(ends, root);
    Check("locate: beside the horse's right: 60 cm to its right, 150 under",
          p.known && Near(p.forward, 0.0f, 0.1f) && Near(p.left, -60.0f, 0.1f) &&
              Near(p.up, -150.0f, 0.1f));
    // Behind: the horse 100 cm ahead of him.
    Ends(ends, 100.0f, 0.0f, 150.0f, 0.0f);
    p = Locate(ends, root);
    Check("locate: behind the horse", p.known && Near(p.forward, -100.0f, 0.1f) &&
                                          Near(p.left, 0.0f, 0.1f));
    // The horse turned 90 degrees (facing +y), he is at its left side.
    Ends(ends, 50.0f, 0.0f, 150.0f, 90.0f);
    p = Locate(ends, root);
    Check("locate: a horse facing +y, Jin 50 cm to -x: its left side", p.known &&
                                                                         Near(p.left, 50.0f, 0.1f) &&
                                                                         Near(p.forward, 0.0f, 0.1f));
    // Jin turned: his root faces +y (rows forward (0,1,0), left (-1,0,0)), the same world.
    float turned[16];
    Root(turned, 0.0f, 0.0f, 0.0f);
    turned[0] = 0.0f; turned[1] = 1.0f;
    turned[4] = -1.0f; turned[5] = 0.0f;
    const Place q = Locate(ends, turned);
    Check("locate: his own heading does not change the place", q.known &&
                                                                 Near(q.left, p.left, 0.1f) &&
                                                                 Near(q.forward, p.forward, 0.1f) &&
                                                                 Near(q.up, p.up, 0.1f));
    float bad[2][3] = {{0, 0, 150}, {0, 60, 150}};
    Check("locate: ends 60 cm apart are not reins", !Locate(bad, root).known);
    float nan[2][3] = {{NAN, 0, 0}, {0, 25.1f, 0}};
    Check("locate: NAN not known", !Locate(nan, root).known);
}

void TestReach() {
    Place p;
    p.known = true;
    p.up = -150.0f;
    p.left = -60.0f;
    Check("reach: 60 cm to the side in a 90 cm zone: inside", Near(Reach(p, 90.0f), 60.0f / 90.0f));
    p.left = -100.0f;
    Check("reach: 100 cm to the side: outside", Reach(p, 90.0f) > 1.0f);
    p.left = 0.0f;
    p.forward = -120.0f;
    Check("reach: 120 cm behind (over the hindquarters): inside", Reach(p, 90.0f) <= 1.0f);
    p.forward = 120.0f;
    Check("reach: 120 cm ahead of the saddle (at the head): outside", Reach(p, 90.0f) > 1.0f);
    p.forward = 50.0f;
    Check("reach: 50 cm ahead: inside", Reach(p, 90.0f) <= 1.0f);
    p.forward = 0.0f;
    p.left = -45.0f;
    Check("reach: 45 cm beside: inside the hard zone (55%)",
          Reach(p, 90.0f * kHardScale) <= 1.0f);
    p.left = -60.0f;
    Check("reach: 60 cm beside: outside the hard zone", Reach(p, 90.0f * kHardScale) > 1.0f);
    p.left = 0.0f;
    p.up = 100.0f;
    Check("reach: a meter over the saddle (falling onto it): inside", Reach(p, 90.0f) <= 1.0f);
    p.up = kAbove + 1.0f;
    Check("reach: too high over it: outside", !(Reach(p, 90.0f) <= 1.0f));
    p.up = -kBelow - 1.0f;
    Check("reach: too far under it (below a ledge): outside", !(Reach(p, 90.0f) <= 1.0f));
    Place unknown;
    Check("reach: not known: outside", !(Reach(unknown, 90.0f) <= 1.0f));
    p.up = -150.0f;
    Check("reach: a zero range: outside", !(Reach(p, 0.0f) <= 1.0f));
}

void TestApproach() {
    const float saddle[3] = {0.0f, 60.0f, 150.0f};  // to his left
    const float toward[3] = {0.0f, 100.0f, 0.0f};
    const float away[3] = {0.0f, -80.0f, 0.0f};
    const float across[3] = {100.0f, 0.0f, 0.0f};
    Check("approach: walking to it", Near(Approach(toward, saddle), 100.0f));
    Check("approach: walking away", Near(Approach(away, saddle), -80.0f));
    Check("approach: walking past", Near(Approach(across, saddle), 0.0f));
    const float over[3] = {0.0f, 0.0f, 150.0f};
    Check("approach: over the saddle: 0", Approach(toward, over) == 0.0f);
}

void TestVelocity() {
    Velocity v;
    const float a[3] = {0, 0, 0};
    Check("velocity: first sample unknown", !v.Update(1.0, a));
    const float b[3] = {10, 0, 0};
    Check("velocity: too soon skipped", !v.Update(1.01, b));
    Check("velocity: 100 cm/s", v.Update(1.1, b) && Near(v.value()[0], 100.0f, 0.5f));
    const float c[3] = {20, 0, 0};
    v.Update(1.2, c);
    Check("velocity: steady 100 cm/s", Near(v.speed(), 100.0f, 0.5f));
    const float d[3] = {20, 0, 0};
    v.Update(1.3, d);
    Check("velocity: stopping slows it, smoothed", v.value()[0] < 100.0f && v.value()[0] > 0.0f);
    Check("velocity: a gap starts again", !v.Update(3.0, d) && !v.known());
}

// A step of the machine.
struct Run {
    Config c;
    AutoMount m;
    uint64_t now = 1000;
    Input in;
    Run() {
        in.play = true;
        in.seen.riding = 0;
        in.seen.horse = true;
        in.seen.moved = true;
        in.seen.horseSpeed = 0.0f;
        in.seen.place.known = true;
        in.seen.place.up = -150.0f;
        in.seen.place.left = -200.0f;  // far
    }
    Output Step(uint64_t ms = 16) {
        now += ms;
        in.now = now;
        return m.Update(c, in);
    }
    void At(float left, float approach, float rise = 0.0f) {
        in.seen.place.left = left;
        in.seen.approach = approach;
        in.seen.rise = rise;
    }
};

void TestMachine() {
    {
        Run r;
        r.At(-200.0f, 100.0f);
        Output o = r.Step();
        Check("machine: far away: nothing", o.event == Event::None && !o.press && !o.inZone);
        r.At(-80.0f, 100.0f);
        o = r.Step();
        Check("machine: walking into the zone, never off: RT", o.event == Event::Mount && o.press &&
                                                                    o.tries == 1);
        o = r.Step(100);
        Check("machine: RT held for the press", o.press && o.event == Event::None);
        o = r.Step(200);
        Check("machine: and let go after 250 ms", !o.press);
        r.At(-60.0f, 0.0f);
        o = r.Step(1300);
        Check("machine: still on foot in the zone after the cooldown: RT again",
              o.event == Event::Retry && o.press && o.tries == 2);
        r.Step(1600);
        o = r.Step(16);
        r.Step(1600);
        o = r.Step(16);
        Check("machine: three presses, then spent", o.event == Event::Spent || o.tries == kTries);
        o = r.Step(2000);
        Check("machine: spent: no more presses while in the zone", !o.press && o.event == Event::None);
        r.At(-200.0f, 0.0f);
        r.Step();
        r.At(-80.0f, 100.0f);
        o = r.Step();
        Check("machine: out of the zone and back: RT again", o.event == Event::Mount && o.press);
    }
    {
        Run r;
        r.At(-60.0f, 0.0f);
        Output o = r.Step();
        Check("machine: standing still in the zone: nothing", o.event == Event::None && !o.press &&
                                                                 o.inZone && !o.moving);
        r.At(-60.0f, 0.0f, -300.0f);
        o = r.Step();
        Check("machine: falling onto it: RT", o.event == Event::Mount && o.press);
    }
    {
        Run r;
        r.At(-60.0f, 0.0f, 200.0f);
        Output o = r.Step();
        Check("machine: jumping in place beside it: RT", o.event == Event::Mount);
        Run away;
        away.At(-60.0f, -100.0f, 200.0f);
        o = away.Step();
        Check("machine: jumping away from it: nothing", o.event == Event::None && !o.press);
    }
    {
        Run r;
        r.in.seen.riding = 1;
        r.Step();
        r.in.seen.riding = 0;
        r.At(-50.0f, 100.0f);
        Output o = r.Step();
        Check("machine: the dismount: gate shut", o.event == Event::Dismounted &&
                                                      o.gate.state == GateState::Shut && !o.press);
        o = r.Step(1000);
        Check("machine: 1 s off, walking into the horse: nothing (shut)",
              !o.press && o.gate.state == GateState::Shut && !o.inZone);
        o = r.Step(2000);
        Check("machine: 3 s off: the gate is hard (logged)", o.event == Event::Gate &&
                                                                 o.gate.state == GateState::Hard);
        r.At(-60.0f, 100.0f);
        o = r.Step();
        Check("machine: hard: 60 cm beside is outside the small zone", !o.inZone && !o.press);
        r.At(-45.0f, 30.0f);
        o = r.Step();
        Check("machine: hard: inside it but slow (30 cm/s): nothing", o.inZone && !o.moving &&
                                                                         !o.press);
        r.At(-45.0f, 80.0f);
        o = r.Step();
        Check("machine: hard: inside it, walking in at 80 cm/s: RT", o.event == Event::Mount &&
                                                                       o.press);
        r.in.seen.riding = 1;
        o = r.Step();
        Check("machine: on the horse: RT let go at once", !o.press);
    }
    {
        Run r;
        r.in.seen.riding = 1;
        r.Step();
        r.in.seen.riding = 0;
        r.At(-60.0f, 20.0f);
        r.Step();
        Output o = r.Step(7100);
        Check("machine: 7 s off: easy again", o.gate.state == GateState::Easy &&
                                                  o.event == Event::Gate);
        o = r.Step();
        Check("machine: easy: 60 cm beside, stepping in at 20 cm/s: RT",
              o.event == Event::Mount && o.press);
    }
    {
        Run r;
        r.in.seen.horseSpeed = 400.0f;
        r.At(-60.0f, 100.0f);
        Output o = r.Step();
        Check("machine: the horse runs: not pressed", o.event == Event::TooFast && !o.press);
        r.in.seen.horseSpeed = 100.0f;
        o = r.Step();
        Check("machine: the horse walks slowly: RT", o.event == Event::Mount && o.press);
    }
    {
        Run r;
        r.in.play = false;
        r.At(-60.0f, 100.0f);
        Output o = r.Step();
        Check("machine: a cutscene or menu: not pressed", o.event == Event::NotPlay && !o.press);
        r.in.play = true;
        r.in.busy = true;
        o = r.Step();
        Check("machine: the sword drawn: not pressed", o.event == Event::Busy && !o.press);
    }
    {
        Run r;
        r.in.seen.horse = false;  // not his horse, or none known
        r.At(-30.0f, 100.0f);
        Output o = r.Step();
        Check("machine: no horse of his: nothing", o.event == Event::None && !o.press && !o.inZone);
    }
    {
        Run r;
        r.c.probe = true;
        r.At(-60.0f, 100.0f);
        Output o = r.Step();
        Check("machine: probe: logged, never pressed", o.event == Event::Probe && !o.press);
        o = r.Step(2000);
        Check("machine: probe: once per approach", o.event == Event::None && !o.press);
    }
    {
        Run r;
        r.c.on = false;
        r.At(-60.0f, 100.0f);
        Output o = r.Step();
        Check("machine: off: nothing", o.event == Event::None && !o.press);
    }
    {
        Run r;
        r.c.range = 120.0f;
        r.At(-110.0f, 100.0f);
        Output o = r.Step();
        Check("machine: range 120: 110 cm beside gets on", o.event == Event::Mount);
    }
    {
        Run r;
        r.in.seen.riding = -1;  // not known: nothing, and no dismount is counted
        r.At(-60.0f, 100.0f);
        Output o = r.Step();
        Check("machine: riding not known: nothing", o.event == Event::None && !o.press);
    }
}

}  // namespace

int main() {
    TestParse();
    TestGate();
    TestLocate();
    TestReach();
    TestApproach();
    TestVelocity();
    TestMachine();
    std::printf("\n%d checks, %d failed\n", g_checks, g_failed);
    return g_failed == 0 ? 0 : 1;
}
