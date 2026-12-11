// Offline checks for "no sheathing in a block or a parry" (src/game/SheatheGuard.h, and the
// tanto's draw machine in Tanto.h): bout 226, "with the tanto, when you block or parry with
// it, it can end up sheathed".
//
//   build\bin\sheathe_guard_selftest.exe

#include <cmath>
#include <cstdio>

#include "game/SheatheGuard.h"
#include "game/Tanto.h"

using namespace tsv;
namespace w = tsv::weapon;
using tsv::tanto::Draw;
using tsv::tanto::Event;
using tsv::tanto::State;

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

void TestSince() {
    Check("since: LB down now", w::SinceGuard(10000, true, 0, 0, false, -1.0f) == 0.0f);
    Check("since: never guarded", std::isnan(w::SinceGuard(10000, false, 0, 0, false, -1.0f)));
    Check("since: LB up 0.4 s ago", std::fabs(w::SinceGuard(10000, false, 9600, 9000, false, -1.0f) - 0.4f) < 1e-4f);
    Check("since: a dodge's press is no guard",
          std::isnan(w::SinceGuard(10000, false, 0, 9900, true, -1.0f)));
    Check("since: the blade met an attack 0.2 s ago",
          std::fabs(w::SinceGuard(10000, false, 5000, 0, false, 0.2f) - 0.2f) < 1e-4f);
    Check("since: the newest counts", std::fabs(w::SinceGuard(10000, false, 9000, 9500, false, 3.0f) - 0.5f) < 1e-4f);
    Check("since: a tick from the future is ignored",
          std::isnan(w::SinceGuard(10000, false, 12000, 0, false, -1.0f)));
    Check("in guard: within the hold", w::InGuard(1.4f) && !w::InGuard(1.6f) && !w::InGuard(NAN));
    Check("in guard: the katana's shorter hold",
          w::InGuard(0.0f, w::kKatanaGuardHold) && w::InGuard(0.25f, w::kKatanaGuardHold) &&
              !w::InGuard(0.5f, w::kKatanaGuardHold) && w::kKatanaGuardHold < w::kGuardHold);
}

void TestRefuse() {
    using S = w::Sheathe;
    Check("refuse: the gesture in a guard", w::Refuse(true, true, S::Insert) && w::Refuse(true, true, S::Escape));
    Check("refuse: the gesture outside a guard works", !w::Refuse(true, false, S::Insert) &&
                                                          !w::Refuse(true, false, S::Escape));
    Check("refuse: a game move in a guard", w::Refuse(true, true, S::GameMove) && !w::Refuse(true, false, S::GameMove));
    Check("refuse: the katana on its joint, always", w::Refuse(true, false, S::KatanaOnJoint) &&
                                                         w::Refuse(true, true, S::KatanaOnJoint));
    Check("refuse: riding, the bow and death still put it away",
          !w::Refuse(true, true, S::Away) && !w::Refuse(true, true, S::Death));
    Check("refuse: the switch off refuses nothing", !w::Refuse(false, true, S::Insert) &&
                                                        !w::Refuse(false, true, S::KatanaOnJoint));
}

Draw::Input Step(bool grip, bool take, float handZ) {
    Draw::Input in;
    in.dt = 1.0f / 72.0f;
    in.known = true;
    in.grip = grip;
    in.take = take;
    in.handValid = true;
    in.hand[2] = handZ;
    in.length = 26.0f;
    return in;
}

Draw Drawn() {
    Draw d;
    d.Update(Step(true, true, 0.0f));
    d.Update(Step(true, false, -20.0f));
    for (int i = 0; i < 20; ++i) {
        d.Update(Step(true, false, -30.0f));
    }
    return d;
}

// A reverse-grip guard low at the hip: the tip at the sheath's mouth, in line.
Draw::Input AtMouth(bool guard) {
    Draw::Input in = Step(true, false, -30.0f);
    in.bladeKnown = true;
    in.tip[0] = 1.0f;
    in.tip[2] = 0.5f;
    in.along[2] = 0.95f;
    in.guard = guard;
    return in;
}

void TestDrawMachine() {
    Draw d = Drawn();
    Check("drawn: in the hand", d.state() == State::Held);
    Draw::Output out = d.Update(AtMouth(true));
    Check("guard: lined up at the mouth, it does not go in", out.state == State::Held &&
                                                              out.event == Event::None);
    Check("guard: the refusal is told", out.refused == w::Sheathe::Insert);
    out = d.Update(AtMouth(false));
    Check("after the guard: the gesture puts it in again", out.state == State::Inserting &&
                                                              out.event == Event::Inserting);
    // The escape: the tip held at the mouth for 2 s in a guard never sheathes it.
    Draw e = Drawn();
    Draw::Input at = Step(true, false, -30.0f);
    at.bladeKnown = true;
    at.tip[0] = 6.0f;
    at.tip[2] = -5.0f;
    at.along[0] = -1.0f;
    at.guard = true;
    bool sheathed = false, refused = false;
    for (int i = 0; i < 144; ++i) {
        const Draw::Output o = e.Update(at);
        sheathed = sheathed || o.event == Event::Sheathed || o.state != State::Held;
        refused = refused || o.refused == w::Sheathe::Escape;
    }
    Check("guard: the escape never fires in 2 s", !sheathed);
    Check("guard: the escape's refusal is told", refused);
    // After the guard: a full second at the mouth again, then it goes.
    at.guard = false;
    Draw::Output o{};
    int images = 0;
    for (; images < 200 && o.event != Event::Sheathed; ++images) {
        o = e.Update(at);
    }
    Check("after the guard: the escape after a second", o.event == Event::Sheathed && o.escaped &&
                                                            images >= 70);
    // Letting go in a guard still drops it (that is not a sheathe).
    Draw f = Drawn();
    Draw::Input go = Step(false, false, -30.0f);
    go.guard = true;
    Check("guard: let go, it falls", f.Update(go).event == Event::Dropped);
    // Pinched by the other hand to wipe it (blade_wipe.txt): never in by the mouth or the
    // escape while pinched; in again once the pinch lets go.
    Draw g = Drawn();
    Draw::Input pinched = AtMouth(false);
    pinched.wiping = true;
    bool in = false;
    for (int i = 0; i < 200; ++i) {
        const Draw::Output o = g.Update(pinched);
        in = in || o.state != State::Held || o.event == Event::Sheathed;
    }
    Check("wipe: pinched at the mouth, it stays in the hand (no insert, no escape)", !in);
    Check("wipe: let go of the pinch, it goes in", g.Update(AtMouth(false)).state == State::Inserting);
    Draw h = Drawn();
    Draw::Input drop = Step(false, false, -30.0f);
    drop.wiping = true;
    Check("wipe: the holding hand's let-go still drops it", h.Update(drop).event == Event::Dropped);
}

void TestSpare() {
    tanto::Config c;
    tanto::AttachLatch latch;
    latch.Update(c, State::Stored, false);
    const uint32_t first = latch.Update(c, State::Held, false);
    Check("latch: on the katana's joint by default", first == tanto::kKatanaJoint);
    Check("spare: shared with the katana", tanto::SharesWithKatana(State::Held, latch.joint(), true));
    Check("spare: it moves", latch.ToSpare(c) && latch.joint() == c.spare);
    Check("spare: kept while held", latch.Update(c, State::Held, true) == c.spare);
    Check("spare: no longer shared", !tanto::SharesWithKatana(State::Held, latch.joint(), true));
    Check("spare: only from the katana's joint", !latch.ToSpare(c));
    latch.Update(c, State::Stored, false);
    tanto::Config none = c;
    none.spare = tanto::kKatanaJoint;
    latch.Update(none, State::Held, false);
    Check("spare: none to go to", !latch.ToSpare(none) && latch.joint() == tanto::kKatanaJoint);
}

}  // namespace

int main() {
    TestSince();
    TestRefuse();
    TestDrawMachine();
    TestSpare();
    std::printf("sheathe_guard_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
