// Offline checks for the crouch's one decision (src/game/Crouch.h): the player's own crouch by
// their height, the tap, the game's stand-ups, the blocks, the press at a run.
//
//   build\bin\crouch_selftest.exe

#include <cmath>
#include <cstdio>
#include <string>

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
    // 2026-12-16: one band of kBand (6 cm) under the drop, kHold (0.15 s) each way.
    Check("body: up at 27 cm down (6 under 33)", std::fabs(b.upCm() - 27.0f) < 0.5f, b.upCm());
    Check("body: 28 cm down (inside the band) still crouched", RunBody(b, 136.5f, 2.0f, s));
    Check("body: 26 cm down for 0.1 s: still crouched", RunBody(b, 139.0f, 0.1f, s));
    Check("body: 26 cm down for 0.2 s: up", !RunBody(b, 139.0f, 0.1f, s));
    Check("body: 30 cm down (inside the band) from standing: no crouch", !RunBody(b, 135.0f, 1.0f, s));
    Check("body: 35 cm down for 0.2 s: down again", RunBody(b, 130.0f, 0.2f, s));
    Check("body: up again (5 cm down) after 0.15 s", !RunBody(b, 160.0f, 0.2f, s));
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
            in.fastTo = -1;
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
    // Two quick taps: the second waits for the first to show, then stands him up.
    Sim q;
    q.in.read = 0;
    q.Step(0.5f);
    q.Tap();
    q.Step(0.2f);
    q.Tap();
    Check("tap: a second tap waits for the first press to show", q.presses() == 1);
    q.in.read = 1;
    q.Step(0.4f);
    q.in.read = 0;  // the stand-up took
    q.Step(1.0f);
    Check("tap: then stands him up", q.crouchPresses == 1 && q.standPresses == 1);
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
    // 2026-12-16 (the owner: "the player's stand-up must always win immediately"): the head
    // rising ends the tap's crouch too.
    Sim t;
    t.in.read = 0;
    t.Step(0.5f);
    t.Tap();
    t.in.read = 1;
    t.Step(2.0f);
    t.in.body = true;
    t.Step(1.0f);
    t.in.body = false;
    t.Step(kDt);
    Check("body: the head rising ends the tap's crouch at once", t.presses() == 2 &&
                                                                     t.standPresses == 1 && !t.d.want());
    // Not known (no plain reading yet): the player crouches: crouch pressed.
    Sim u;
    u.in.read = -1;
    u.in.body = true;
    u.Step(kDt);
    Check("body: not known: the hips are looked at first", u.crouchPresses == 0);
    u.Step(0.35f);
    Check("body: not known after 0.3 s counts as standing", u.crouchPresses == 1);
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
    // The game stood him up with no button. 2026-12-16 (the owner: "the mod must never re-crouch
    // someone who stood"): a tap's crouch is not put back; the next tap crouches at once.
    Sim g;
    g.in.read = 0;
    g.Tap();
    g.in.read = 1;
    g.Step(3.0f);
    g.in.read = 0;
    g.Step(2.0f);
    Check("game: a tap's crouch the game ended: not put back", g.crouchPresses == 1 && !g.d.want() &&
                                                                    g.last == Note::GameStood);
    g.Tap();
    Check("game: then one tap crouches", g.crouchPresses == 2 && g.d.want());
    // The player's own body still down: put back once (sneak.txt keep).
    Sim gb;
    gb.in.read = 0;
    gb.Step(0.5f);
    gb.in.body = true;
    gb.Step(kDt);
    gb.in.read = 1;
    gb.Step(3.0f);
    gb.in.read = 0;
    gb.Step(kDt);
    Check("game: the body still down: put back", gb.crouchPresses == 2 && gb.d.want());
    Sim gk;
    gk.in.keep = false;
    gk.in.read = 0;
    gk.Step(0.5f);
    gk.in.body = true;
    gk.Step(kDt);
    gk.in.read = 1;
    gk.Step(3.0f);
    gk.in.read = 0;
    gk.Step(2.0f);
    Check("game: keep 0, the body still down: left", gk.crouchPresses == 1 && !gk.d.want());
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
    Check("not taken: three presses, then it waits", s.crouchPresses == 3,
          static_cast<float>(s.crouchPresses));
    s.Step(10.0f);
    Check("not taken: no more", s.crouchPresses == 3);
    // 2026-12-16 11:19:51.677: given up, what is wanted follows the game (standing), so the next
    // tap crouches at once (11:19:53.617 swallowed it: "the tap: stand up", nothing pressed).
    Check("not taken: given up, the want follows the game", !s.d.want() && s.d.belief() == 0 &&
                                                                !s.d.toggled());
    s.Tap();
    Check("not taken: one tap tries again", s.crouchPresses == 4);
    // Hips not plain (the crouch-walk, between the lines): the press is believed.
    Sim w;
    w.in.read = 0;
    w.Tap();
    w.in.read = -1;
    w.Step(5.0f);
    Check("crouch-walk: believed, not pressed again", w.crouchPresses == 1 && w.d.belief() == 1);
}

// The live log of 2026-12-14 16:14 and 16:17 to 16:18 (the owner: "crouch broke").
void TestLive1618() {
    // 16:14:32.08: crouch pressed at hips 98; read CROUCHED 0.61 s later (48 cm): taken. 16:14:33.73
    // stand pressed at 43; standing read 0.47 s later: taken.
    Sim a;
    a.in.read = 0;
    a.Step(2.0f);
    a.Tap();
    a.in.read = -1;
    a.Step(0.5f);
    a.in.read = 1;
    a.Step(1.0f);
    Check("16:14: the crouch took", a.last == Note::Held && a.d.belief() == 1 && a.crouchPresses == 1);
    a.Tap();
    a.in.read = -1;
    a.Step(0.4f);
    a.in.read = 0;
    a.Step(1.0f);
    Check("16:14: the stand took", a.last == Note::Held && a.d.belief() == 0 && a.standPresses == 1);

    // 16:17:54.672 crouch pressed at hips 98; the hips stayed 98 (it did not take). 16:17:55.920 a
    // tap: before, "PRESS to stand up" crouched Jin, and "the press took" 0.03 s later. Now the
    // hips decide: the press did not take, it is tried once more, and the stand-up tap then waits
    // for that one to show: still standing, nothing is pressed to "stand".
    Sim b;
    b.in.read = 0;
    b.Step(2.0f);
    b.Tap();
    b.Step(1.25f);  // the hips plainly standing all along
    Check("16:17:54: the press did not take: once more", b.crouchPresses == 2 && b.d.want());
    b.Tap();        // 16:17:55.920: the player taps to stand
    b.Step(1.0f);   // still standing
    Check("16:17:55: never a stand press that crouches him", b.standPresses == 0 && !b.d.want() &&
                                                                 b.d.belief() == 0);
    // And if that second try had crouched him, the stand-up goes once it shows.
    Sim c;
    c.in.read = 0;
    c.Step(2.0f);
    c.Tap();
    c.Step(1.25f);
    c.in.read = 1;  // the retry took
    c.Tap();
    c.Step(0.4f);
    c.in.read = 0;  // and the stand-up
    c.Step(1.0f);
    Check("16:17:55: the retry took: then stood up", c.standPresses == 1 && c.d.belief() == 0);
    // A stand press with the hips already standing is never pressed (16:17:55.949's "took").
    Sim d;
    d.in.read = 0;
    d.Step(2.0f);
    d.Tap();
    d.Step(1.0f);  // not taken, retried at 0.7
    d.Step(1.0f);
    d.Step(1.0f);
    const int before = d.presses();
    d.Tap();
    d.Step(2.0f);
    // 2026-12-16: the presses gave up and the want followed the game (standing), so this tap is a
    // new crouch ask (retried, as it does not take), never a stand press with the hips standing.
    Check("a tap after the give-up never presses a stand", d.standPresses == 0 &&
                                                             d.crouchPresses > before);
}

void TestBodyCalibrated() {
    const tsv::sneak::Settings s = tsv::sneak::Parse("");
    // 16:14: the head over the floor read 117 to 123 cm standing, calibration.ini 166.2 cm.
    Body b;
    RunBody(b, 120.0f, 2.0f, s);
    for (float t = 0.0f; t < 2.0f; t += kDt) b.Update(120.0f, NAN, s, kDt, 166.2f);
    // 2026-12-15: that was a seated player ("we support seated play"): sized from the top (24 cm),
    // not calibration.ini's 33 cm, which a seated head never reached.
    Check("calibrated: a top 46 cm under calibration.ini: seated, sized from the top",
          b.source() == Source::Seated && std::fabs(b.downCm() - 24.0f) < 0.1f, b.downCm());
    Check("calibrated: sitting at the top is not down", !b.crouched());
    bool down = false;
    for (float t = 0.0f; t < 0.2f; t += kDt) down = b.Update(110.0f, NAN, s, kDt, 166.2f);
    Check("calibrated: seated, 10 cm down is no crouch", !down);
    for (float t = 0.0f; t < 0.4f; t += kDt) down = b.Update(94.0f, NAN, s, kDt, 166.2f);
    Check("calibrated: seated, 26 cm down (a duck) is", down);
    // A floor set HIGH (the head's top over calibration.ini's): calibration.ini's size.
    Body h;
    for (float t = 0.0f; t < 2.0f; t += kDt) h.Update(190.0f, NAN, s, kDt, 166.2f);
    Check("calibrated: a top over calibration.ini's: the top, sized by calibration",
          h.source() == Source::HeadTop && std::fabs(h.downCm() - 33.24f) < 0.1f, h.downCm());
    // The floor agrees: calibration.ini's height is the standing height.
    Body g;
    for (float t = 0.0f; t < 2.0f; t += kDt) g.Update(160.0f, NAN, s, kDt, 166.2f);
    Check("calibrated: the floor agrees: calibration.ini", g.source() == Source::Calibrated &&
                                                              g.standing() == 166.2f);
    // A recenter learns the top again.
    g.Reset();
    for (float t = 0.0f; t < 0.5f; t += kDt) g.Update(110.0f, NAN, s, kDt, 166.2f);
    Check("calibrated: after a recenter the top is learnt again", std::fabs(g.top() - 110.0f) < 1.0f &&
                                                                     !g.crouched(), g.top());
}

// Seated play (2026-12-15, the owner: "we support seated play").
void TestSeated() {
    const tsv::sneak::Settings s = tsv::sneak::Parse("");
    // A seated player, calibration.ini 166 (made standing): the head's top 120.
    Body b;
    for (float t = 0.0f; t < 3.0f; t += kDt) b.Update(120.0f, NAN, s, kDt, 166.0f);
    Check("seated: seen as seated", b.source() == Source::Seated && std::fabs(b.standing() - 120.0f) < 1.0f,
          b.standing());
    Check("seated: a duck of 24 cm", std::fabs(b.downCm() - 24.0f) < 0.1f, b.downCm());
    bool down = false;
    for (float t = 0.0f; t < 0.1f; t += kDt) down = b.Update(92.0f, NAN, s, kDt, 166.0f);
    Check("seated: a quick nod is no crouch", !down);
    for (float t = 0.0f; t < 0.5f; t += kDt) down = b.Update(120.0f, NAN, s, kDt, 166.0f);
    for (float t = 0.0f; t < 0.3f; t += kDt) down = b.Update(94.0f, NAN, s, kDt, 166.0f);
    Check("seated: ducking 26 cm for 0.3 s crouches", down);
    for (float t = 0.0f; t < 5.0f; t += kDt) down = b.Update(100.0f, NAN, s, kDt, 166.0f);
    Check("seated: held down (20 cm, over 24 less the 6 cm band) stays crouched", down);
    for (float t = 0.0f; t < 0.4f; t += kDt) down = b.Update(118.0f, NAN, s, kDt, 166.0f);
    Check("seated: sitting up again stands", !down);
    Check("seated: the top stays", std::fabs(b.standing() - 120.0f) < 1.0f, b.standing());
    // A very low seat (top 90): never under 20 cm (the size from 100 cm).
    Body low;
    for (float t = 0.0f; t < 2.0f; t += kDt) low.Update(90.0f, NAN, s, kDt, 166.0f);
    Check("seated: a low top: 20 cm", low.source() == Source::Seated && std::fabs(low.downCm() - 20.0f) < 0.1f,
          low.downCm());
    // Standing up from the seat and sitting down again: a recenter learns the seat again.
    Body r;
    for (float t = 0.0f; t < 2.0f; t += kDt) r.Update(165.0f, NAN, s, kDt, 166.0f);
    Check("recalibration: standing: calibration.ini's", r.source() == Source::Calibrated &&
                                                           std::fabs(r.downCm() - 33.2f) < 0.1f);
    r.Reset();  // the player sat down and recentered
    for (float t = 0.0f; t < 1.0f; t += kDt) down = r.Update(118.0f, NAN, s, kDt, 166.0f);
    Check("recalibration: seated after a recenter, not crouched", r.source() == Source::Seated && !down);
    for (float t = 0.0f; t < 0.4f; t += kDt) down = r.Update(92.0f, NAN, s, kDt, 166.0f);
    Check("recalibration: then a seated duck crouches", down);
    // The decision: the seated duck presses the crouch; sitting up presses the stand.
    Sim d;
    d.in.read = 0;
    d.Step(0.5f);
    d.in.body = true;
    d.Step(kDt);
    d.in.read = 1;
    d.Step(1.0f);
    d.in.body = false;
    d.Step(kDt);
    Check("seated: the duck crouches and sitting up stands", d.crouchPresses == 1 && d.standPresses == 1);
}

// The game's own crouch, read from its movement set (2026-12-14 16:14 and 16:42 logs).
void TestReadSet() {
    Check("set: F50C99EF28 is the crouch", ReadSet(0xF50C99EF28ull) == 1);
    Check("set: 10AC0C is standing", ReadSet(0x10AC0Cull) == 0);
    Check("set: the katana's walk and the sprint are standing",
          ReadSet(0x75E153Bull) == 0 && ReadSet(0x11ED39ull) == 0);
    Check("set: an unknown set (or none) is not known", ReadSet(0x123456789ull) == -1 &&
                                                         ReadSet(0) == -1);
    ReadBy by = ReadBy::None;
    Check("read: the set first", GameRead(1, 0, &by) == 1 && by == ReadBy::Set);
    Check("read: the set's standing over the hips' low", GameRead(0, 1, &by) == 0 && by == ReadBy::Set);
    Check("read: the hips when the set is not known", GameRead(-1, 1, &by) == 1 && by == ReadBy::Hips);
    Check("read: neither", GameRead(-1, -1, &by) == -1 && by == ReadBy::None);
}

// 2026-12-16 (the owner: "Tall grass also seems to be physically colliding with Jin, popping him
// out of crouch"): the crouch's other sets [static +0x8EF7C0] are the crouch; an unknown set reads
// the stance field the game's toggle reads; the hips last.
void TestGrassSets() {
    Check("grass: A748B53156AB6F34 (the crouch in tall grass) is the crouch",
          ReadSet(0xA748B53156AB6F34ull) == 1 && ReadSet(tsv::sneak::kGrassCrouchKey) == 1);
    Check("grass: A748B5313DB02CDF (the crouch's other set) is the crouch",
          ReadSet(0xA748B5313DB02CDFull) == 1);
    Check("grass: the sets are named", std::string(SetName(tsv::sneak::kGrassCrouchKey)) ==
                                           "the crouch in tall grass" &&
                                       std::string(SetName(0x123ull)) == "not a known one");
    Check("stance: 2 is the crouch", ReadStance(2) == 1);
    Check("stance: 0, 1, 3 and 4 are standing (the toggle asks the crouch from them)",
          ReadStance(0) == 0 && ReadStance(1) == 0 && ReadStance(3) == 0 && ReadStance(4) == 0);
    Check("stance: anything else is not known", ReadStance(-1) == -1 && ReadStance(5) == -1 &&
                                                    ReadStance(0x7FFF) == -1);
    ReadBy by = ReadBy::None;
    Check("read: the set over the stance field",
          GameRead(1, 0, 0, &by) == 1 && by == ReadBy::Set);
    Check("read: the stance field over the hips (an unknown set)",
          GameRead(-1, 1, 0, &by) == 1 && by == ReadBy::Stance);
    Check("read: the hips when neither the set nor the field is known",
          GameRead(-1, -1, 0, &by) == 0 && by == ReadBy::Hips);
    Check("read: none of them", GameRead(-1, -1, -1, &by) == -1 && by == ReadBy::None);
    // The 10 s tally: only the grass's set, and the crouch-runs the hips alone read as standing.
    GrassTally g;
    g.Add(tsv::sneak::kGrassCrouchKey, 0);
    g.Add(tsv::sneak::kGrassCrouchKey, 0);
    g.Add(tsv::sneak::kGrassCrouchKey, 1);
    g.Add(tsv::sneak::kGrassCrouchKey, -1);
    g.Add(kCrouchSetKey, 0);
    g.Add(0x10AC0Cull, 0);
    Check("tally: four images in the grass, two the hips would have stood up",
          g.images == 4 && g.hipsWouldStand == 2);
    g.Reset();
    Check("tally: reset", g.images == 0 && g.hipsWouldStand == 0);
}

// The log of 2026-12-16 09:59:41 to 09:59:45 (log_r1): the tap crouched him (F50C99EF28), he
// crouch-ran into tall grass and the set became A748B53156AB6F34 at 349 cm/s with his hips at 70
// (the hips and speed: "standing"). Before: "the game stood Jin up with no button", a put-back
// press that stood him up (the set 10AC0C), three tries, then it gave up with him standing. Now:
// the crouch in tall grass is the crouch: nothing pressed, still crouched.
void TestLive0959Grass() {
    // Even with the set not known (the hips read it, as the log had it), a tap's crouch the game
    // seems to end is no longer put back (the stickiness fix, 2026-12-16 11:40).
    Sim old;
    old.in.read = GameRead(ReadSet(0x10AC0Cull), 0);
    old.Step(1.0f);
    old.Tap();
    old.in.read = GameRead(ReadSet(kCrouchSetKey), -1);
    old.Step(1.0f);
    old.in.read = GameRead(-1, 0);  // the grass's set unknown, the hips "standing" at 349 cm/s
    old.Step(0.05f);
    Check("09:59:42 misread: no put-back press for a tap's crouch",
          old.crouchPresses == 1 && old.last == Note::GameStood);
    // Now.
    Sim s;
    s.in.read = GameRead(ReadSet(0x10AC0Cull), ReadStance(3), 0, nullptr);
    s.Step(1.0f);
    s.Tap();
    Check("09:59:41: the tap presses the crouch once", s.crouchPresses == 1);
    s.in.read = GameRead(ReadSet(kCrouchSetKey), ReadStance(2), -1, nullptr);
    s.Step(0.3f);
    Check("09:59:41.243: the press took", s.last == Note::Held && s.d.belief() == 1);
    // 09:59:42.828: into tall grass, a crouch-run: the set A748B53156AB6F34, hips 70 at 349 cm/s.
    s.in.read = GameRead(ReadSet(0xA748B53156AB6F34ull), ReadStance(2), 0, nullptr);
    s.Step(3.0f);
    Check("09:59:42: in tall grass still the crouch: nothing pressed, no stand-up",
          s.presses() == 1 && s.d.want() && s.d.belief() == 1 && s.last == Note::Held);
    // 09:59:56: out of the grass (F50C99EF28) and back in (A748..) at 10:08: still nothing.
    s.in.read = GameRead(ReadSet(kCrouchSetKey), ReadStance(2), 0, nullptr);
    s.Step(1.0f);
    s.in.read = GameRead(ReadSet(0xA748B53156AB6F34ull), ReadStance(2), 0, nullptr);
    s.Step(2.0f);
    Check("10:08:28: in and out of the grass at a crouch-run: still nothing pressed",
          s.presses() == 1 && s.d.belief() == 1);
    // A set never seen yet, with the stance field 2 (the crouch): read by the field, not the hips.
    s.in.read = GameRead(ReadSet(0x123456789ull), ReadStance(2), 0, nullptr);
    s.Step(2.0f);
    Check("an unknown crouch set: the stance field keeps the crouch", s.presses() == 1 &&
                                                                       s.d.belief() == 1);
    // The tap to stand up in the grass: pressed once, the set standing shows it took.
    s.Tap();
    s.in.read = GameRead(ReadSet(0x10AC0Cull), ReadStance(3), -1, nullptr);
    s.Step(1.0f);
    Check("the stand tap in the grass took", s.standPresses == 1 && s.d.belief() == 0 && !s.d.want());
}

// The log of 2026-12-16 11:18 (the build from 11:18, before e0daf32b0; the owner ~11:40: "Crouch
// is sticky and pushes up in grass"). 11:19:46.329 the tap (held 0.24 s by a game move, pressed
// 46.568, the set A748B53156AB6F34 at 46.686); 49.216 and 56.750 the crouch-run in it read
// "standing" by the hips, three put-backs each (the stick let go 250 to 547 ms; up, down, up);
// 51.677 and 59.131 "presses did not take" with the crouch still WANTED and the samurai standing;
// 53.617 the player's tap flipped that want to "stand up" (nothing pressed) and a second tap was
// needed (55.116); 11:20:03 and 11:20:13 the head 14 and 22 cm down (down at 28) did nothing.
void TestLive1119Sticky() {
    // The grass's set is the crouch now (e0daf32b0): the crouch-runs press nothing.
    Sim a;
    a.in.read = GameRead(ReadSet(0x10AC0Cull), ReadStance(3), 0, nullptr);
    a.Step(1.0f);
    a.in.block = Block::Busy;  // 46.329: the tap in a game move: held
    a.Tap();
    a.Step(0.24f);
    a.in.block = Block::None;
    a.Step(kDt);
    Check("11:19:46: the held tap pressed once the move ended", a.crouchPresses == 1);
    a.in.read = GameRead(ReadSet(tsv::sneak::kGrassCrouchKey), ReadStance(2), 1, nullptr);
    a.Step(0.5f);
    a.in.read = GameRead(ReadSet(tsv::sneak::kGrassCrouchKey), ReadStance(2), 0, nullptr);  // 49.216
    a.Step(5.0f);
    Check("11:19:49: the crouch-run in the grass: no put-back", a.presses() == 1 && a.d.belief() == 1);

    // A real stand-up by the game with no button seen (as the misread looked): the tap's crouch is
    // not put back, nothing fights, and the first tap after it crouches at once.
    Sim b;
    b.in.read = 0;
    b.Step(1.0f);
    b.Tap();
    b.in.read = 1;
    b.Step(2.0f);
    b.in.read = 0;
    b.Step(4.0f);
    Check("11:19:49: the game's stand-up is left: no put-back, no stick let go",
          b.crouchPresses == 1 && !b.d.want() && b.d.belief() == 0);
    b.Tap();  // 53.617
    Check("11:19:53: the first tap crouches", b.crouchPresses == 2 && b.d.want());

    // Presses that did not take (the game refusing them): given up, the want follows the game; the
    // next tap is a new ask, never swallowed.
    Sim c;
    c.in.read = 0;
    c.Step(1.0f);
    c.Tap();
    c.Step(10.0f);
    Check("11:19:51: three presses, then the want follows the game", c.crouchPresses == 3 &&
                                                                       !c.d.want());
    c.Tap();
    Check("11:19:53: one tap presses again", c.crouchPresses == 4);
    // The fast tap (the pad's thread) agrees: standing believed, a tap is a crouch.
    Sim f;
    f.in.read = 0;
    f.Step(1.0f);
    f.Tap();
    f.Step(10.0f);
    f.Step(1.0f);
    Check("fast: after the give-up, the pad's tap is a crouch", FastAct(f.d.Snapshot(), 10) == Act::Crouch);

    // A crouch nobody pressed (a landing read as the crouch): a tap stands it up now.
    Sim u;
    u.in.read = 0;
    u.Step(1.0f);
    u.in.read = 1;
    u.Step(1.0f);
    Check("unexplained: left as it is", u.presses() == 0 && u.d.belief() == 1 && !u.d.want());
    Check("unexplained: the pad's tap stands it up", FastAct(u.d.Snapshot(), 10) == Act::Stand);
    u.Tap();
    Check("unexplained: the tap stands it up", u.standPresses == 1);

    // The head (11:20:03 to 13: 14 and 22 cm down, down at 28 for a 140 cm top): 22 to 28 is the
    // band, so no crouch from standing; at 28 for 0.15 s it crouches, and rising to 22 stands Jin
    // up 0.15 s later, the tap's crouch with it.
    const tsv::sneak::Settings set = tsv::sneak::Parse("");
    Body h;
    for (float t = 0.0f; t < 3.0f; t += kDt) h.Update(140.0f, NAN, set, kDt, 166.0f);
    Check("head: seated top 140: down at 28, up at 22",
          std::fabs(h.downCm() - 28.0f) < 0.1f && std::fabs(h.upCm() - 22.0f) < 0.1f, h.upCm());
    bool down = false;
    for (float t = 0.0f; t < 1.0f; t += kDt) down = h.Update(118.0f, NAN, set, kDt, 166.0f);
    Check("head: 22 cm down: no crouch", !down);
    for (float t = 0.0f; t < 0.1f; t += kDt) down = h.Update(111.0f, NAN, set, kDt, 166.0f);
    Check("head: 29 cm down for 0.1 s: not yet", !down);
    for (float t = 0.0f; t < 0.1f; t += kDt) down = h.Update(111.0f, NAN, set, kDt, 166.0f);
    Check("head: 29 cm down for 0.2 s: crouched", down);
    for (float t = 0.0f; t < 1.0f; t += kDt) down = h.Update(116.0f, NAN, set, kDt, 166.0f);
    Check("head: 24 cm down (in the band): still crouched", down);
    float rise = 0.0f;
    while (down && rise < 1.0f) {
        down = h.Update(119.0f, NAN, set, kDt, 166.0f);
        rise += kDt;
    }
    Check("head: 21 cm down: up within 0.15 s", !down && rise <= kHold + 2.0f * kDt, rise);
}

// 2026-12-14 16:42:39 to 16:42:43 (v0.3.3, "crouch still broken"): the tap crouched him (the set
// F50C99EF28), then he crouch-ran at 362 cm/s with his hips at 74: the hips and speed read
// "standing", the decision said "the game stood Jin up" and pressed again, three times. With the
// set read first, the crouch-run is the crouch: nothing is pressed.
void TestLive1642() {
    Sim s;
    s.in.read = GameRead(ReadSet(0x10AC0Cull), 0);
    s.Step(2.0f);
    s.Tap();
    Check("16:42:39: the tap presses the crouch once", s.crouchPresses == 1);
    s.in.read = GameRead(ReadSet(kCrouchSetKey), -1);  // the set changes 2 ms after the press
    s.Step(0.5f);
    Check("16:42:40: the press took", s.last == Note::Held && s.d.belief() == 1);
    s.in.read = GameRead(ReadSet(kCrouchSetKey), 0);  // 16:42:41.6: hips "standing" at 362 cm/s
    s.Step(2.0f);
    Check("16:42:41: the crouch-run is still the crouch: nothing pressed", s.presses() == 1 &&
                                                                         s.d.want() && s.d.belief() == 1);
    // The tap to stand: pressed, and the set back to standing shows it took.
    s.Tap();
    s.in.read = GameRead(ReadSet(0x10AC0Cull), -1);
    s.Step(1.0f);
    Check("16:42: the stand tap took", s.standPresses == 1 && s.d.belief() == 0 && !s.d.want());
    // A press that does not take (the set stays standing) is retried at most three times.
    Sim n;
    n.in.read = GameRead(ReadSet(0x10AC0Cull), 0);
    n.Step(1.0f);
    n.Tap();
    n.Step(10.0f);
    Check("16:42:47: presses that do not take: three, then it waits", n.crouchPresses == 3);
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

// 2026-12-15 11:22:11 to 13 (the owner: "crouch works but needs more polish to be more
// responsive"): a tap held for the katana's put-away, a second tap 1.3 s later while nothing had
// shown yet. The second is the same ask: the crouch is pressed once the put-away is done.
void TestHeldTap() {
    Sim s;
    s.in.read = 0;
    s.Step(0.5f);
    s.in.block = Block::Sheathing;
    s.Tap();
    Check("held: a tap during the put-away presses nothing yet", s.presses() == 0 && s.d.want());
    s.Step(1.3f);
    s.Tap();
    Check("held: the second tap is the same ask (still wanted)", s.last == Note::TapHeld && s.d.want());
    s.Step(0.4f);
    s.in.block = Block::None;  // the game's katana put away
    s.Step(kDt);
    Check("held: crouch pressed once the put-away is done", s.crouchPresses == 1 && s.standPresses == 0);
    s.in.read = 1;
    s.Step(0.5f);
    s.Tap();
    Check("held: after it took, a tap stands up as ever", s.standPresses == 1 && !s.d.want());
    // A tap with nothing held flips, as before (no absorption without a block).
    Sim f;
    f.in.read = 0;
    f.Step(0.5f);
    f.in.block = Block::Sheathing;
    f.Tap();
    f.in.block = Block::None;
    f.Step(kDt);
    Check("held: the hold ends with the press", f.crouchPresses == 1);
    f.in.block = Block::Sheathing;
    f.Step(0.1f);
    f.Tap();  // the press is not held any more: a flip
    Check("held: a tap after the press flips", !f.d.want());
}

// vr_input.txt crouch_fast: the pad's thread presses from the decision's last image (FastAct),
// the decision takes it as its own press (In::fastTo).
void TestFast() {
    Sim s;
    s.in.read = 0;
    s.Step(0.5f);
    Decision::Snap snap = s.d.Snapshot();
    Check("fast: standing and plain: a tap crouches at once", FastAct(snap, 20) == Act::Crouch);
    Check("fast: an image too old: the decision's", FastAct(snap, kFastAgeMs + 1) == Act::None);
    s.in.fastTo = 1;
    s.Step(kDt);
    Check("fast: the decision takes the pad's press, presses nothing itself",
          s.presses() == 0 && s.d.want() && s.d.belief() == 1 && s.d.verifying() &&
              s.last == Note::TapFast);
    s.in.read = 1;  // the movement set reads crouched on the next image
    s.Step(kDt);
    Check("fast: the press took", s.last == Note::Held && !s.d.verifying() && s.d.belief() == 1);
    s.Step(0.5f);
    Check("fast: nothing more pressed", s.presses() == 0);
    snap = s.d.Snapshot();
    Check("fast: crouched and plain: a tap stands up at once", FastAct(snap, 10) == Act::Stand);
    s.in.fastTo = 0;
    s.Step(kDt);
    s.in.read = 0;
    s.Step(1.0f);
    Check("fast: stood up, nothing pressed by the decision", s.presses() == 0 && !s.d.want() &&
                                                                 s.d.belief() == 0);
    // Not plain: a young press, a block, the cooldown, a held tap, the belief not known.
    Sim y;
    y.in.read = 0;
    y.Step(0.5f);
    y.Tap();
    Check("fast: a press still unseen: not fast", FastAct(y.d.Snapshot(), 10) == Act::None);
    Sim b;
    b.in.read = 0;
    b.in.block = Block::Sheathing;
    b.Step(0.5f);
    Check("fast: a block: not fast", FastAct(b.d.Snapshot(), 10) == Act::None);
    Sim n;
    n.Step(kDt);
    Check("fast: the game's crouch not known: not fast", FastAct(n.d.Snapshot(), 10) == Act::None);
    // A fast press that did not take: the reading puts the belief back, then the decision presses.
    Sim m;
    m.in.read = 0;
    m.Step(0.5f);
    m.in.fastTo = 1;
    m.Step(kDt);
    m.Step(1.0f);
    Check("fast: a press that did not take: the decision presses again", m.crouchPresses == 1);
}

void TestTapGate() {
    TapGate g;
    Check("debounce: the first tap", g.Allow(1000));
    Check("debounce: 100 ms later is the same tap", !g.Allow(1100));
    Check("debounce: 149 ms after the last taken still the same", !g.Allow(1149));
    Check("debounce: 150 ms after: a new tap", g.Allow(1150));
    Check("debounce: and another 400 ms later", g.Allow(1550));
}

int main() {
    TestBody();
    TestHeldTap();
    TestFast();
    TestTapGate();
    TestTap();
    TestBodyDecision();
    TestBlocks();
    TestStandUps();
    TestNotTaken();
    TestPresser();
    TestLive1618();
    TestBodyCalibrated();
    TestSeated();
    TestReadSet();
    TestGrassSets();
    TestLive0959Grass();
    TestLive1119Sticky();
    TestLive1642();
    std::printf("crouch: self-test %s checks=%d failures=%d\n", g_failures ? "FAILED" : "PASSED",
                g_checks, g_failures);
    return g_failures ? 1 : 0;
}
