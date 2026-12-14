// Offline checks for the crouch's one decision (src/game/Crouch.h): the player's own crouch by
// their height, the tap, the game's stand-ups, the blocks, the press at a run.
//
//   build\bin\crouch_selftest.exe

#include <cmath>
#include <cstdio>

#include "game/Crouch.h"

using namespace tsv::crouch;

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok, float value = 0.0f) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL %s value=%.5f\n", name, value);
    }
}

constexpr float kDt = 1.0f / 60.0f;

bool RunBody(Body& b, float eye, float seconds, const tsv::sneak::Settings& s, float legs = NAN) {
    bool out = b.crouched();
    for (float t = 0.0f; t < seconds; t += kDt) out = b.Update(eye, legs, s, kDt);
    return out;
}

void TestBody() {
    const tsv::sneak::Settings s = tsv::sneak::Parse("");
    Body b;
    // Putting the headset on: a low first sample, then the player stands at 165.
    RunBody(b, 112.0f, 0.2f, s);
    RunBody(b, 165.0f, 3.0f, s);
    Check("body: the standing height rises to the player's", std::fabs(b.standing() - 165.0f) < 1.0f,
          b.standing());
    Check("body: 0.8 of 165 is 33 cm down", std::fabs(b.downCm() - 33.0f) < 0.5f, b.downCm());
    Check("body: standing is not crouched", !b.crouched());
    Check("body: a nod (0.1 s, 40 cm) is no crouch", !RunBody(b, 125.0f, 0.1f, s));
    RunBody(b, 165.0f, 0.5f, s);
    Check("body: 40 cm down for 0.3 s is the crouch", RunBody(b, 125.0f, 0.3f, s));
    Check("body: 20 cm down (over 0.6 of 33) still crouched", RunBody(b, 145.0f, 2.0f, s));
    Check("body: up again (5 cm down) after 0.35 s", !RunBody(b, 160.0f, 0.4f, s));
    // Crouched for 15 s: the standing height does not follow down.
    RunBody(b, 125.0f, 15.0f, s);
    Check("body: a long crouch keeps the standing height", std::fabs(b.standing() - 165.0f) < 1.0f,
          b.standing());
    // Sitting down for a minute (or a lower floor after a recalibration): it follows down.
    RunBody(b, 130.0f, 80.0f, s);
    Check("body: after a long time low it follows down", b.standing() < 140.0f, b.standing());
    // No floor from the runtime: the legs' drop and body_drop.
    Body legs;
    Check("body: no floor, the legs' drop under body_drop is no crouch",
          !RunBody(legs, NAN, 1.0f, s, 20.0f) && !legs.byFloor());
    Check("body: no floor, the legs' drop over body_drop is the crouch", RunBody(legs, NAN, 0.5f, s, 30.0f));
    Check("body: a headset on the floor is no player", !RunBody(legs, 40.0f, 0.5f, s, 0.0f));
}

// The decision with a hips reading and a time step.
struct Sim {
    Decision d;
    In in;
    int crouchPresses = 0;
    int standPresses = 0;
    Note last = Note::None;
    Sim() { in.dt = kDt; }
    void Step(float seconds) {
        for (float t = 0.0f; t < seconds; t += kDt) {
            const Out o = d.Update(in);
            if (o.act == Act::Crouch) ++crouchPresses;
            if (o.act == Act::Stand) ++standPresses;
            if (o.note != Note::None) last = o.note;
            in.taps = 0;
            in.button = false;
            in.crouchButton = false;
        }
    }
    void Tap() {
        in.taps = 1;
        Step(kDt);
    }
    int presses() const { return crouchPresses + standPresses; }
};

void TestTap() {
    Sim s;
    s.in.read = 0;
    s.Step(1.0f);
    Check("tap: standing, nothing pressed", s.presses() == 0 && s.d.belief() == 0);
    s.Tap();
    Check("tap: crouch pressed at once", s.crouchPresses == 1 && s.d.want() && s.d.toggled());
    s.in.read = -1;
    s.Step(0.4f);
    s.in.read = 1;
    s.Step(0.2f);
    Check("tap: the press took", s.last == Note::Held && !s.d.verifying() && s.d.belief() == 1);
    s.Step(5.0f);
    Check("tap: nothing more while crouched", s.presses() == 1);
    s.Tap();
    Check("tap: a second tap stands up", s.standPresses == 1 && !s.d.want());
    s.in.read = 0;
    s.Step(3.0f);
    Check("tap: and nothing more", s.presses() == 2 && s.d.belief() == 0);
    // Two quick taps: crouch then stand, each pressed (the edge does not wait for the check).
    Sim q;
    q.in.read = 0;
    q.Step(0.5f);
    q.Tap();
    q.Step(0.4f);
    q.Tap();
    Check("tap: two quick taps press twice", q.crouchPresses == 1 && q.standPresses == 1);
}

void TestBodyDecision() {
    Sim s;
    s.in.read = 0;
    s.Step(0.5f);
    s.in.body = true;
    s.Step(kDt);
    Check("body: the player crouches: crouch pressed", s.crouchPresses == 1 && s.d.want());
    s.in.read = 1;
    s.Step(2.0f);
    s.in.body = false;
    s.Step(kDt);
    Check("body: the player stands up: stand pressed", s.standPresses == 1 && !s.d.want());
    s.in.read = 0;
    s.Step(2.0f);
    // The tap stands Jin up while the player stays down: held until they stand.
    s.in.body = true;
    s.Step(kDt);
    s.in.read = 1;
    s.Step(2.0f);
    s.Tap();
    Check("body: a tap while down stands up", s.standPresses == 2 && s.d.veto() && !s.d.want());
    s.in.read = 0;
    s.Step(5.0f);
    Check("body: still down: no crouch again", s.crouchPresses == 2);
    s.in.body = false;
    s.Step(1.0f);
    Check("body: standing up then presses nothing", s.presses() == 4);
    s.in.body = true;
    s.Step(kDt);
    Check("body: down again crouches again", s.crouchPresses == 3);
    // A tap's crouch stays when the player crouches and stands up again.
    Sim t;
    t.in.read = 0;
    t.Step(0.5f);
    t.Tap();
    t.in.read = 1;
    t.Step(2.0f);
    t.in.body = true;
    t.Step(1.0f);
    t.in.body = false;
    t.Step(1.0f);
    Check("body: the tap's crouch outlasts the body's", t.presses() == 1 && t.d.want());
    // Not known (no plain reading yet): the player crouches: crouch pressed.
    Sim u;
    u.in.read = -1;
    u.in.body = true;
    u.Step(kDt);
    Check("body: not known counts as standing", u.crouchPresses == 1);
}

void TestBlocks() {
    // 13:50:57: B with the katana drawn is the dodge: nothing pressed, the tap refused.
    Sim k;
    k.in.read = 0;
    k.in.block = Block::Katana;
    k.Step(0.5f);
    k.Tap();
    Check("katana: the tap refused", k.presses() == 0 && k.last == Note::TapRefused && !k.d.toggled());
    k.in.body = true;
    k.Step(3.0f);
    Check("katana: the body presses nothing", k.presses() == 0);
    k.in.block = Block::None;
    k.Step(1.0f);
    Check("katana: put away while still down: no crouch until a new one", k.presses() == 0);
    k.in.body = false;
    k.Step(1.0f);
    k.in.body = true;
    k.Step(0.1f);
    Check("katana: a new crouch after it", k.crouchPresses == 1);
    // A fight forgets a toggle and presses nothing.
    Sim f;
    f.in.read = 0;
    f.Tap();
    f.in.read = 1;
    f.Step(2.0f);
    f.in.block = Block::Fight;
    f.in.read = 0;
    f.Step(5.0f);
    Check("fight: the toggle is forgotten, nothing pressed", f.presses() == 1 && !f.d.toggled());
    f.in.block = Block::None;
    f.Step(3.0f);
    Check("fight: after it, nothing pressed", f.presses() == 1);
    // A game move holds the tap for after.
    Sim b;
    b.in.read = 0;
    b.Step(0.5f);
    b.in.block = Block::Busy;
    b.Tap();
    b.Step(0.5f);
    Check("busy: nothing pressed in a move", b.presses() == 0 && b.d.want());
    b.in.block = Block::None;
    b.Step(kDt);
    Check("busy: pressed after it", b.crouchPresses == 1);
    // Riding: standing believed, the toggle forgotten.
    Sim r;
    r.in.read = 0;
    r.Tap();
    r.in.read = 1;
    r.Step(2.0f);
    r.in.block = Block::Riding;
    r.in.read = -1;
    r.Step(1.0f);
    Check("riding: believed standing, forgotten", r.d.belief() == 0 && !r.d.toggled());
    r.in.block = Block::None;
    r.Step(2.0f);
    Check("riding: nothing pressed after", r.presses() == 1);
}

void TestStandUps() {
    // 14:22:50: the hips read a crouch nobody pressed (the katana's walk), then standing: never a
    // press (the keeper put it "back" and dodged).
    Sim s;
    s.in.read = 0;
    s.Step(1.0f);
    for (int i = 0; i < 5; ++i) {
        s.in.read = 1;
        s.Step(0.6f);
        s.in.read = 0;
        s.Step(0.6f);
    }
    Check("14:22:50: unexplained reads press nothing", s.presses() == 0 && !s.d.want());
    // A button stood him up: the player's choice, not put back.
    Sim b;
    b.in.read = 0;
    b.Tap();
    b.in.read = 1;
    b.Step(3.0f);
    b.in.button = true;  // A: the jump
    b.Step(0.3f);
    b.in.read = 0;
    b.Step(3.0f);
    Check("button: stood up by a button: not put back", b.presses() == 1 && !b.d.want() &&
                                                            b.last == Note::ButtonStood);
    // The game stood him up with no button: put back once.
    Sim g;
    g.in.read = 0;
    g.Tap();
    g.in.read = 1;
    g.Step(3.0f);
    g.in.read = 0;
    g.Step(kDt);
    Check("game: stood up with no button: put back", g.crouchPresses == 2 && g.d.want());
    Sim n;
    n.in.keep = false;
    n.in.read = 0;
    n.Tap();
    n.in.read = 1;
    n.Step(3.0f);
    n.in.read = 0;
    n.Step(2.0f);
    Check("game: keep 0 leaves it", n.crouchPresses == 1 && !n.d.want());
    // The player's own B crouched him: kept as their toggle; the next tap stands up.
    Sim o;
    o.in.read = 0;
    o.Step(1.0f);
    o.in.crouchButton = true;
    o.Step(0.5f);
    o.in.read = 1;
    o.Step(0.5f);
    Check("own B: the crouch is the player's", o.presses() == 0 && o.d.toggled() && o.last == Note::OwnB);
    o.Tap();
    Check("own B: the tap stands up", o.standPresses == 1);
}

void TestNotTaken() {
    // Bout 237: presses that never crouched him, his hips standing all along: three, then it waits.
    Sim s;
    s.in.read = 0;
    s.Tap();
    s.Step(10.0f);
    Check("not taken: three presses, then it waits", s.crouchPresses == 3 && s.d.want(),
          static_cast<float>(s.crouchPresses));
    s.Step(10.0f);
    Check("not taken: no more", s.crouchPresses == 3);
    s.Tap();  // stand: nothing to press (believed standing)
    s.Tap();  // a new ask
    Check("not taken: a new ask tries again", s.crouchPresses == 4);
    // Hips not plain (the crouch-walk, between the lines): the press is believed.
    Sim w;
    w.in.read = 0;
    w.Tap();
    w.in.read = -1;
    w.Step(5.0f);
    Check("crouch-walk: believed, not pressed again", w.crouchPresses == 1 && w.d.belief() == 1);
}

void TestPresser() {
    Presser p;
    Check("press: a walk presses at once", p.Ask(Act::Crouch, 200.0f, true) == Press::Now);
    Check("press: a stand-up at a run at once", p.Ask(Act::Stand, 450.0f, true) == Press::Now);
    Check("press: run_crouch 0 at once", p.Ask(Act::Crouch, 450.0f, false) == Press::Now);
    Check("press: not known at once", p.Ask(Act::Crouch, NAN, true) == Press::Now);
    Check("press: at a run it stops first", p.Ask(Act::Crouch, 450.0f, true) == Press::Stopping);
    bool block = false;
    Check("press: still fast: let go", p.Update(kDt, 450.0f, &block) == Press::None && block);
    Press e = Press::None;
    float t = kDt;
    while (e == Press::None && t < 2.0f) {
        e = p.Update(kDt, 120.0f, &block);
        t += kDt;
    }
    Check("press: slow after the least stop: pressed", e == Press::AfterStop && !block &&
                                                           t >= kStopLeast - kDt && t < 0.3f, t);
    Presser m;
    m.Ask(Act::Crouch, 450.0f, true);
    e = Press::None;
    t = 0.0f;
    while (e == Press::None && t < 2.0f) {
        e = m.Update(kDt, 450.0f, &block);
        t += kDt;
    }
    Check("press: the stop times out", e == Press::AfterStop && std::fabs(t - kStopMost) < 0.05f, t);
    Presser c;
    c.Ask(Act::Crouch, 450.0f, true);
    Check("press: a stand-up while it waits cancels", c.Ask(Act::Stand, 450.0f, true) == Press::Cancelled &&
                                                         !c.stopping());
    Check("press: then nothing", c.Update(kDt, 450.0f, &block) == Press::None && !block);
}

}  // namespace

int main() {
    TestBody();
    TestTap();
    TestBodyDecision();
    TestBlocks();
    TestStandUps();
    TestNotTaken();
    TestPresser();
    std::printf("crouch: self-test %s checks=%d failures=%d\n", g_failures ? "FAILED" : "PASSED",
                g_checks, g_failures);
    return g_failures ? 1 : 0;
}
