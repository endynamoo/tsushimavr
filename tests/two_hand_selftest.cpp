// Offline checks for two hands on one weapon (src/game/TwoHand.h): the katana and the tanto,
// either hand first, the hands fitting even on the tanto's short handle, a hand letting go,
// the direction solved from both hands, and the grip roles (bout 229: the first hand to grip is
// the real grip, the second a fake one only posed on the handle, either hand first). Bout 227:
// "If the hands fit and you can grip them, you should be able to two-hand it, even if it's a
// little tanto."
//
//   build\bin\two_hand_selftest.exe

#include <cmath>
#include <cstdio>
#include <initializer_list>
#include <string>

#include "game/TwoHand.h"

using namespace tsv;
namespace w = tsv::weapon;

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

// The katana's hilt (HiltAnchor.h: its end at -20, the right hand to about 6) and the main
// hand's middle at 1.75; the tanto's handle (Tanto.h: about -9.4 to its guard at 0), the hand
// at its middle.
constexpr w::HandleSpan kKatana{-20.0f, 6.0f};
constexpr float kKatanaMain = 1.75f;
constexpr w::HandleSpan kTanto{-9.4f, 0.0f};
constexpr float kTantoMain = -4.7f;

w::TwoHandInput Held(int main, float mainAt) {
    w::TwoHandInput in;
    in.held = true;
    in.main = main;
    in.mainAt = mainAt;
    in.known[0] = in.known[1] = true;
    in.free[0] = in.free[1] = true;
    in.grip[main] = true;
    in.dt = 1.0f / 90.0f;
    return in;
}

void Run(w::TwoHand* t, w::TwoHandInput in, const w::HandleSpan& span, int images,
         w::TwoEvent* last = nullptr) {
    for (int i = 0; i < images; ++i) {
        const w::TwoEvent e = t->Update(in, span);
        if (last && e != w::TwoEvent::None) {
            *last = e;
        }
    }
}

void TestFit() {
    Check("fit: the katana's hilt takes two fists", w::HandsFit(kKatana, kKatanaMain));
    Check("fit: so does the tanto's, the support hand over its pommel end", w::HandsFit(kTanto, kTantoMain));
    const float at = w::SupportSpot(kTanto, kTantoMain, -9.0f);
    Check("fit: the tanto's support spot is a fist below the main hand",
          std::isfinite(at) && at <= kTantoMain - w::kSpread + 1e-4f && at >= kTanto.from - w::kOverhang);
    Check("fit: a handle too short for two fists", !w::HandsFit(w::HandleSpan{-3.0f, 0.0f}, -1.5f));
    const float k = w::SupportSpot(kKatana, kKatanaMain, -12.0f);
    Check("fit: the katana's support where the palm is", std::fabs(k + 12.0f) < 1e-4f);
    const float near = w::SupportSpot(kKatana, kKatanaMain, 0.0f);
    Check("fit: never on the main hand's fist", std::fabs(near - kKatanaMain) >= w::kSpread - 1e-4f);
}

// One rule, whichever hand holds it first: the other hand's grip at the handle joins it.
void TestJoin(const char* what, const w::HandleSpan& span, float mainAt, float palmAt) {
    for (int main = 0; main < 2; ++main) {
        const int other = 1 - main;
        char name[160];
        w::TwoHand t;
        w::TwoHandInput in = Held(main, mainAt);
        in.palm[other][0] = 3.0f;
        in.palm[other][2] = palmAt;
        Run(&t, in, span, 10);
        std::snprintf(name, sizeof(name), "%s, main %d: no grip, no second hand", what, main);
        Check(name, !t.hold());
        in.grip[other] = true;
        w::TwoEvent e = w::TwoEvent::None;
        Run(&t, in, span, 1, &e);
        std::snprintf(name, sizeof(name), "%s, main %d: the other grip at the handle joins", what, main);
        Check(name, e == w::TwoEvent::Joined && t.hold() && t.main() == main && t.support() == other);
        Run(&t, in, span, 30);
        std::snprintf(name, sizeof(name), "%s, main %d: all the way on", what, main);
        Check(name, t.weight() == 1.0f);
        // The support hand lets go: one hand again, smoothly.
        in.grip[other] = false;
        e = w::TwoEvent::None;
        Run(&t, in, span, 1, &e);
        std::snprintf(name, sizeof(name), "%s, main %d: the support hand lets go", what, main);
        Check(name, e == w::TwoEvent::Left && !t.hold() && t.weight() > 0.5f);
        Run(&t, in, span, 40);
        std::snprintf(name, sizeof(name), "%s, main %d: and glides off", what, main);
        Check(name, t.weight() == 0.0f);
        // A grip that went down away from the handle and is brought there joins nothing.
        in.palm[other][0] = 40.0f;
        in.grip[other] = true;
        Run(&t, in, span, 1);
        in.palm[other][0] = 3.0f;
        Run(&t, in, span, 1);
        std::snprintf(name, sizeof(name), "%s, main %d: a grip already down joins nothing", what, main);
        Check(name, !t.hold());
        // Again, then the main hand lets go.
        in.grip[other] = false;
        Run(&t, in, span, 1);
        in.grip[other] = true;
        Run(&t, in, span, 1);
        in.held = false;
        e = w::TwoEvent::None;
        Run(&t, in, span, 1, &e);
        std::snprintf(name, sizeof(name), "%s, main %d: the main hand lets go: one hand", what, main);
        Check(name, e == w::TwoEvent::Left && !t.hold());
    }
}

void TestRefusals() {
    w::TwoHand t;
    w::TwoHandInput in = Held(1, kKatanaMain);
    in.palm[0][0] = 30.0f;
    in.palm[0][2] = -10.0f;
    Run(&t, in, kKatana, 2);
    in.grip[0] = true;
    Run(&t, in, kKatana, 1);
    Check("refuse: a palm 30 cm off the hilt", !t.hold());
    in = Held(1, kKatanaMain);
    in.palm[0][2] = -10.0f;
    in.free[0] = false;
    Run(&t, in, kKatana, 2);
    in.grip[0] = true;
    Run(&t, in, kKatana, 1);
    Check("refuse: a hand that holds something else", !t.hold());
    in = Held(1, kKatanaMain);
    in.held = false;
    in.palm[0][2] = -10.0f;
    Run(&t, in, kKatana, 2);
    in.grip[0] = true;
    Run(&t, in, kKatana, 1);
    Check("refuse: nothing in the main hand", !t.hold());
    // Moved away while gripping: lets go.
    w::TwoHand u;
    in = Held(1, kKatanaMain);
    in.palm[0][2] = -10.0f;
    Run(&u, in, kKatana, 2);
    in.grip[0] = true;
    Run(&u, in, kKatana, 1);
    Check("away: joined", u.hold());
    in.palm[0][0] = 50.0f;
    const char* why = "";
    const w::TwoEvent e = u.Update(in, kKatana, &why);
    Check("away: lets go past 40 cm", e == w::TwoEvent::Left && why[0] != '\0');
    // The weapon passed to the other hand: the two-hand grip ends.
    w::TwoHand v;
    in = Held(1, kKatanaMain);
    in.palm[0][2] = -10.0f;
    Run(&v, in, kKatana, 2);
    in.grip[0] = true;
    Run(&v, in, kKatana, 1);
    in.main = 0;
    Check("pass: ends it", v.Update(in, kKatana) == w::TwoEvent::Left);
}

// The pose from both hands: the main hand's place, the support hand's direction.
void TestAim() {
    const float main[3] = {0, 0, 100}, support[3] = {0, -20, 100};
    float axis[3];
    Check("axis: from the support (behind) to the main hand", w::BothHandsAxis(main, support, 1.75f, -18.25f, axis) &&
                                                                 std::fabs(axis[1] - 1.0f) < 1e-5f);
    Check("axis: on each other: none", !w::BothHandsAxis(main, main, 1.75f, 1.6f, axis));
    const float now[3] = {0, 0, 1}, want[3] = {0, 1, 0};
    float turn[3], angle = 0.0f;
    Check("aim: a quarter turn by the full share", w::AimMain(now, want, 1.0f, turn, &angle) &&
                                                       std::fabs(angle - 1.2f) < 1e-5f);  // capped
    Check("aim: half the share, half the turn", w::AimMain(now, want, 0.5f, turn, &angle) &&
                                                    std::fabs(angle - 0.6f) < 1e-5f);
    const float near[3] = {0, std::sin(0.3f), std::cos(0.3f)};
    w::AimMain(now, near, 1.0f, turn, &angle);
    float v[3] = {now[0], now[1], now[2]};
    w::TurnAbout(turn, angle, v);
    Check("aim: the turned axis is the wanted one", std::fabs(v[1] - near[1]) < 1e-4f && std::fabs(v[2] - near[2]) < 1e-4f);
    Check("aim: no share, no turn", !w::AimMain(now, want, 0.0f, turn, &angle));
}


// --- Grip roles (bout 229): the first hand real, the second fake, by grip order ---------------

const w::Act kOwnerActs[] = {w::Act::Grip, w::Act::Steer, w::Act::Drop, w::Act::Sheathe,
                             w::Act::Reparent};
const w::Act kAllButPose[] = {w::Act::Take, w::Act::Grip, w::Act::Steer, w::Act::Pull,
                              w::Act::Drop, w::Act::Sheathe, w::Act::Reparent};

// The fake hand may only be posed; the real one owns the weapon.
void CheckRoles(const char* what, const w::GripRoles& r, int real, int fake) {
    char name[200];
    std::snprintf(name, sizeof(name), "%s: the real grip is hand %d, the fake %d", what, real, fake);
    Check(name, r.real() == real && r.fake() == fake);
    for (w::Act a : kOwnerActs) {
        std::snprintf(name, sizeof(name), "%s: the real hand may %s", what, w::ActName(a));
        Check(name, r.Allows(real, a));
    }
    std::snprintf(name, sizeof(name), "%s: the real hand takes nothing it already holds", what);
    Check(name, !r.Allows(real, w::Act::Take) && !r.Allows(real, w::Act::Pull));
    const int other = 1 - real;
    for (w::Act a : kAllButPose) {
        std::snprintf(name, sizeof(name), "%s: the second hand may never %s", what, w::ActName(a));
        Check(name, !r.Allows(other, a));
    }
    std::snprintf(name, sizeof(name), "%s: the second hand is posed on the handle", what);
    Check(name, r.Allows(other, w::Act::Pose));
}

// The weapon system's loop as CameraProbe runs it, for one weapon: which hand holds it (taken
// by the first grip), the two-hand machine for the second hand, and the roles from both. The
// other hand's press never takes a held weapon (no pass); the real hand letting go hands it
// over when the fake still grips, else it falls.
struct Sim {
    w::HandleSpan span;
    float mainAt = 0.0f;
    float supportPalm = 0.0f;  // where along the handle a second hand's palm comes
    w::TwoHand two;
    w::GripRoles roles;
    int holder = -1;
    int falls = 0;
    int changes = 0;  // the holder changed by anything but a take from nothing or a hand-over
    w::RoleEvent last = w::RoleEvent::None;
    bool grip[2] = {};

    void Step(bool left, bool right) {
        const bool now[2] = {left, right};
        if (holder >= 0 && !now[holder]) {
            const int to = roles.HandOver(now[holder], now[1 - holder]);
            if (to >= 0) {
                holder = to;
            } else {
                holder = -1;
                ++falls;
            }
        }
        if (holder < 0) {  // a loose weapon: the first press takes it
            for (int s = 0; s < 2 && holder < 0; ++s) {
                if (now[s] && !grip[s] && roles.Allows(s, w::Act::Take)) {
                    holder = s;
                }
            }
        } else {
            // A press by the other hand: never a take while it is held (the original bug).
            for (int s = 0; s < 2; ++s) {
                if (s != holder && now[s] && !grip[s] && roles.real() == holder &&
                    roles.Allows(s, w::Act::Take)) {
                    holder = s;
                    ++changes;
                }
            }
        }
        w::TwoHandInput in;
        in.held = holder >= 0;
        in.main = holder;
        in.mainAt = mainAt;
        in.dt = 1.0f / 90.0f;
        for (int s = 0; s < 2; ++s) {
            in.grip[s] = now[s];
            in.free[s] = s != holder;
            in.known[s] = true;
            in.palm[s][2] = s == holder ? mainAt : supportPalm;
        }
        two.Update(in, span);
        const int second = two.hold() && two.main() == holder ? two.support() : -1;
        const w::RoleEvent e = roles.Update(holder, second);
        if (e != w::RoleEvent::None) {
            last = e;
        }
        grip[0] = left;
        grip[1] = right;
    }
    void Steps(bool left, bool right, int n) {
        for (int i = 0; i < n; ++i) {
            Step(left, right);
        }
    }
};

Sim MakeSim(const w::HandleSpan& span, float mainAt, float supportPalm) {
    Sim s;
    s.span = span;
    s.mainAt = mainAt;
    s.supportPalm = supportPalm;
    return s;
}

void TestRolesOrder(const char* what, const w::HandleSpan& span, float mainAt, float palm) {
    char name[200];
    for (int first = 0; first < 2; ++first) {
        const int second = 1 - first;
        char tag[96];
        std::snprintf(tag, sizeof(tag), "%s, the %s hand first", what, first == 0 ? "left" : "right");
        Sim sim = MakeSim(span, mainAt, palm);
        sim.Steps(false, false, 3);
        sim.Steps(first == 0, first == 1, 5);
        std::snprintf(name, sizeof(name), "%s: equipped in the first hand", tag);
        Check(name, sim.holder == first && sim.roles.real() == first && sim.roles.fake() < 0 &&
                        sim.last == w::RoleEvent::Equipped);
        sim.Steps(true, true, 20);  // the second grip goes down at the handle
        std::snprintf(name, sizeof(name), "%s: the second grip joins, the weapon stays put", tag);
        Check(name, sim.holder == first && sim.changes == 0 && sim.two.hold() &&
                        sim.two.support() == second && sim.last == w::RoleEvent::FakeOn);
        CheckRoles(tag, sim.roles, first, second);
        // The second hand presses again and again: never a take, a flip or a pass.
        for (int i = 0; i < 5; ++i) {
            sim.Step(first == 0, first == 1);  // the second lets go
            sim.Steps(true, true, 3);          // and grips again
        }
        std::snprintf(name, sizeof(name), "%s: re-pressing the second grip never takes it", tag);
        Check(name, sim.holder == first && sim.changes == 0 && sim.falls == 0 &&
                        sim.roles.real() == first);
        // The second lets go: the first keeps it alone.
        sim.Steps(first == 0, first == 1, 3);
        std::snprintf(name, sizeof(name), "%s: the fake lets go: one hand, the same real grip", tag);
        Check(name, sim.holder == first && sim.roles.fake() < 0 && sim.falls == 0);
        // Both let go: it falls; taken again by the OTHER hand first, the roles swap.
        sim.Steps(false, false, 3);
        std::snprintf(name, sizeof(name), "%s: both let go: it falls, the roles reset", tag);
        Check(name, sim.holder < 0 && sim.falls == 1 && sim.roles.real() < 0 &&
                        sim.last == w::RoleEvent::Unequipped);
        sim.Steps(second == 0, second == 1, 3);
        sim.Steps(true, true, 20);
        std::snprintf(name, sizeof(name), "%s: equipped again by the other hand: it is the real one", tag);
        Check(name, sim.holder == second && sim.roles.real() == second && sim.roles.fake() == first);
    }
}

// The first hand lets go while the second holds on: the second becomes the real grip, with no
// fall in between (the weapon never leaves a hand).
void TestHandOver(const char* what, const w::HandleSpan& span, float mainAt, float palm) {
    char name[200];
    for (int first = 0; first < 2; ++first) {
        const int second = 1 - first;
        Sim sim = MakeSim(span, mainAt, palm);
        sim.Steps(false, false, 2);
        sim.Steps(first == 0, first == 1, 3);
        sim.Steps(true, true, 20);
        sim.Step(second == 0, second == 1);  // the first lets go
        std::snprintf(name, sizeof(name), "%s, %s first: handed over to the second, no fall", what,
                      first == 0 ? "left" : "right");
        Check(name, sim.holder == second && sim.falls == 0 && sim.roles.real() == second &&
                        sim.roles.fake() < 0 && sim.last == w::RoleEvent::HandedOver);
        std::snprintf(name, sizeof(name), "%s, %s first: the new real grip owns it", what,
                      first == 0 ? "left" : "right");
        Check(name, sim.roles.Allows(second, w::Act::Steer) && sim.roles.Allows(second, w::Act::Drop) &&
                        !sim.roles.Allows(first, w::Act::Take));
        // The first hand grips again: now IT is the fake grip.
        sim.Steps(true, true, 20);
        std::snprintf(name, sizeof(name), "%s, %s first: the old first hand comes back as the fake", what,
                      first == 0 ? "left" : "right");
        Check(name, sim.holder == second && sim.roles.fake() == first);
        // And the new real hand letting go with nobody on: it falls.
        Sim alone = MakeSim(span, mainAt, palm);
        alone.Steps(first == 0, first == 1, 3);
        alone.Steps(false, false, 1);
        std::snprintf(name, sizeof(name), "%s, %s alone lets go: it falls", what,
                      first == 0 ? "left" : "right");
        Check(name, alone.holder < 0 && alone.falls == 1);
    }
}

void TestRolesCore() {
    w::GripRoles r;
    Check("roles: nothing held: either hand may take or pull",
          r.Allows(0, w::Act::Take) && r.Allows(1, w::Act::Take) && r.Allows(0, w::Act::Pull));
    Check("roles: nothing held: no hand steers, drops or sheathes",
          !r.Allows(0, w::Act::Steer) && !r.Allows(1, w::Act::Drop) && !r.Allows(1, w::Act::Sheathe));
    Check("roles: a bad hand may nothing", !r.Allows(-1, w::Act::Take) && !r.Allows(2, w::Act::Take));
    Check("roles: equipped", r.Update(0, -1) == w::RoleEvent::Equipped && r.real() == 0);
    Check("roles: the holder is never its own fake", r.Update(0, 0) == w::RoleEvent::None && r.fake() < 0);
    Check("roles: fake on", r.Update(0, 1) == w::RoleEvent::FakeOn && r.fake() == 1);
    Check("roles: no hand-over while the real grip is down", r.HandOver(true, true) < 0);
    Check("roles: no hand-over when the fake let go too", r.HandOver(false, false) < 0);
    Check("roles: hand-over to the fake", r.HandOver(false, true) == 1);
    Check("roles: handed over", r.Update(1, -1) == w::RoleEvent::HandedOver && r.real() == 1 &&
                                    r.from() == 0 && r.fake() < 0);
    Check("roles: fake off", r.Update(1, 0) == w::RoleEvent::FakeOn && r.Update(1, -1) == w::RoleEvent::FakeOff);
    Check("roles: unequipped", r.Update(-1, 0) == w::RoleEvent::Unequipped && r.real() < 0 && r.fake() < 0);
    Check("roles: a hand that was not the fake taking it is a new equip",
          r.Update(0, -1) == w::RoleEvent::Equipped && r.Update(1, -1) == w::RoleEvent::Equipped);
    const w::GripRoles of = w::GripRoles::Of(1, 0);
    Check("roles: Of", of.real() == 1 && of.fake() == 0 && !of.Allows(0, w::Act::Grip));
    Check("roles: Of without a holder has no fake", w::GripRoles::Of(-1, 0).fake() < 0);
}

// The second hand's turn round the handle (left-hand mode, bout 230).
void TestHandleTurn() {
    const float fingers[3] = {1.0f, 0.0f, 0.3f}, thumb[3] = {0.0f, 1.0f, 0.5f};
    Check("turn: hands that agree turn nothing",
          std::fabs(w::HandleTurn(fingers, thumb, fingers, thumb, 1.0f)) < 1e-5f);
    const float qf[3] = {0.0f, 1.0f, 0.3f}, qt[3] = {-1.0f, 0.0f, 0.5f};
    Check("turn: a quarter turn", std::fabs(w::HandleTurn(fingers, thumb, qf, qt, 0.0f) - 1.5707963f) < 1e-4f);
    const float hf[3] = {-1.0f, 0.0f, 0.3f}, ht[3] = {0.0f, -1.0f, 0.5f};
    Check("turn: a half turn",
          std::fabs(std::fabs(w::HandleTurn(fingers, thumb, hf, ht, 0.0f)) - 3.1415927f) < 1e-4f);
    const float along[3] = {0.0f, 0.0f, 1.0f};
    Check("turn: a hand along the handle keeps the last", w::HandleTurn(fingers, thumb, along, along, 0.7f) == 0.7f);
    Check("turn: not a number keeps 0", w::HandleTurn(fingers, thumb, along, along, NAN) == 0.0f);
    Check("turn: snap", std::fabs(w::EaseTurn(0.0f, 1.0f, 0.01f, true) - 1.0f) < 1e-6f);
    const float eased = w::EaseTurn(0.0f, 1.0f, 0.06f, false);
    Check("turn: eased part way", eased > 0.5f && eased < 0.7f);
    const float shortWay = w::EaseTurn(3.0f, -3.0f, 1.0f, false);
    Check("turn: the short way round", std::fabs(std::remainder(shortWay + 3.0f, 6.2831853f)) < 0.01f);
}

// Two hands on the tanto's short handle interlock (bout 230); on the katana's they do not.
void TestInterlock() {
    Check("interlock: the tanto's handle", w::Interlocks(kTanto, kTantoMain));
    Check("interlock: never the katana's", !w::Interlocks(kKatana, kKatanaMain) &&
                                               !w::Interlocks(kKatana, -13.5f) && !w::Interlocks(kKatana, 0.0f));
    Check("interlock: half a finger pitch toward the pommel",
          std::fabs(w::InterlockSpot(-2.2f) - (-2.2f - 0.5f * w::kFingerPitch)) < 1e-6f);
    Check("interlock: not a number", !w::Interlocks(kTanto, NAN));
}

// --- Bout 232: the left hand first, the right second, on the weapon as shown ---------------
// A frame as the mod's matrices are: rows X, Y, Z (the handle toward the tip), then the place.
struct Frame {
    float m[16] = {};
};

Frame MakeFrame(const float x[3], const float z[3], const float at[3]) {
    Frame f;
    const float y[3] = {z[1] * x[2] - z[2] * x[1], z[2] * x[0] - z[0] * x[2], z[0] * x[1] - z[1] * x[0]};
    for (int k = 0; k < 3; ++k) {
        f.m[k] = x[k];
        f.m[4 + k] = y[k];
        f.m[8 + k] = z[k];
        f.m[12 + k] = at[k];
    }
    f.m[15] = 1.0f;
    return f;
}

void ToFrame(const Frame& f, const float p[3], float out[3]) {
    const float d[3] = {p[0] - f.m[12], p[1] - f.m[13], p[2] - f.m[14]};
    for (int r = 0; r < 3; ++r) {
        out[r] = d[0] * f.m[r * 4] + d[1] * f.m[r * 4 + 1] + d[2] * f.m[r * 4 + 2];
    }
}

void FromFrame(const Frame& f, const float local[3], float out[3]) {
    for (int k = 0; k < 3; ++k) {
        out[k] = f.m[12 + k] + local[0] * f.m[k] + local[1] * f.m[4 + k] + local[2] * f.m[8 + k];
    }
}

// The loop of CameraProbe's two hands for one weapon held by the LEFT hand: the right palm
// measured on `measured` (what the machine is given), the roles by grip order.
struct LeftFirst {
    w::HandleSpan span;
    float mainAt = 0.0f;
    float rightPalm[3] = {};  // the player's right grip, Jin's model space
    float leftPalm[3] = {};
    w::TwoHand two;
    w::GripRoles roles;
    int holder = 0;  // the left hand took it (picked up, pulled or caught)
    int falls = 0;
    w::TwoEvent joined = w::TwoEvent::None;
    w::RoleEvent last = w::RoleEvent::None;

    void Step(const Frame& measured, bool left, bool right) {
        const bool now[2] = {left, right};
        if (holder >= 0 && !now[holder]) {
            const int to = roles.HandOver(now[holder], now[1 - holder]);
            holder = to;
            falls += to < 0 ? 1 : 0;
        }
        w::TwoHandInput in;
        in.held = holder >= 0;
        in.main = holder;
        in.mainAt = mainAt;
        in.dt = 1.0f / 90.0f;
        for (int s = 0; s < 2; ++s) {
            in.grip[s] = now[s];
            in.free[s] = s != holder;
            in.known[s] = true;
            ToFrame(measured, s == 0 ? leftPalm : rightPalm, in.palm[s]);
        }
        const w::TwoEvent e = two.Update(in, span);
        if (e == w::TwoEvent::Joined) {
            joined = e;
        }
        const int second = two.hold() && two.main() == holder ? two.support() : -1;
        const w::RoleEvent r = roles.Update(holder, second);
        if (r != w::RoleEvent::None) {
            last = r;
        }
    }
    void Steps(const Frame& measured, bool left, bool right, int n) {
        for (int i = 0; i < n; ++i) {
            Step(measured, left, right);
        }
    }
};

void TestLeftMainRightSecond(const char* what, const w::HandleSpan& span, float mainAt,
                             float rightAlong, bool reverse) {
    char tag[128], name[256];
    std::snprintf(tag, sizeof(tag), "bout 232: %s %s in the left hand, the right second", what,
                  reverse ? "REVERSE" : "FORWARD");
    // Shown in the left hand: its handle along +X (forward) or -X (reverse: the blade down
    // past the little finger), in front of him.
    const float x[3] = {0.0f, reverse ? -1.0f : 1.0f, 0.0f};
    const float z[3] = {reverse ? -1.0f : 1.0f, 0.0f, 0.0f};
    const float at[3] = {35.0f, -8.0f, 115.0f};
    const Frame shown = MakeFrame(x, z, at);
    // Where the old code measured the katana: its place along the scabbard at his hip
    // (NativeDraw's draw.sword), tens of centimetres away and pointing elsewhere.
    const float hx[3] = {1.0f, 0.0f, 0.0f}, hz[3] = {0.0f, 0.6f, 0.8f}, hat[3] = {-5.0f, 18.0f, 95.0f};
    const Frame scabbardPlace = MakeFrame(hx, hz, hat);
    // The player's palms: the left on the handle at mainAt, the right a fist below it, 2 cm
    // off the handle's line.
    const float leftLocal[3] = {0.0f, 1.0f, mainAt};
    const float rightLocal[3] = {2.0f, 0.0f, rightAlong};
    LeftFirst base;
    base.span = span;
    base.mainAt = mainAt;
    FromFrame(shown, leftLocal, base.leftPalm);
    FromFrame(shown, rightLocal, base.rightPalm);
    // The bug: measured on the scabbard's place, the right grip at the shown handle joins nothing.
    {
        LeftFirst old = base;
        old.Steps(scabbardPlace, true, false, 5);
        old.Steps(scabbardPlace, true, true, 20);
        std::snprintf(name, sizeof(name), "%s: on the scabbard's place the second hand misses (the bug)", tag);
        Check(name, old.joined == w::TwoEvent::None && !old.two.hold() && old.roles.fake() < 0);
    }
    // ShownFrame gives the hand's frame; a stale one gives none.
    Frame measured;
    std::snprintf(name, sizeof(name), "%s: the shown frame is used", tag);
    Check(name, w::ShownFrame(true, shown.m, measured.m) && measured.m[8] == shown.m[8] &&
                    measured.m[12] == shown.m[12]);
    std::snprintf(name, sizeof(name), "%s: no fresh shown frame: no two hands", tag);
    Check(name, !w::ShownFrame(false, shown.m, measured.m));
    LeftFirst sim = base;
    sim.Steps(measured, true, false, 5);
    std::snprintf(name, sizeof(name), "%s: the left is the real grip", tag);
    Check(name, sim.roles.real() == 0 && sim.roles.fake() < 0 && sim.last == w::RoleEvent::Equipped);
    sim.Steps(measured, true, true, 20);
    std::snprintf(name, sizeof(name), "%s: the right grip joins as the FAKE grip", tag);
    Check(name, sim.joined == w::TwoEvent::Joined && sim.two.support() == 1 && sim.two.main() == 0 &&
                    sim.holder == 0 && sim.last == w::RoleEvent::FakeOn);
    CheckRoles(tag, sim.roles, 0, 1);
    std::snprintf(name, sizeof(name), "%s: the right hand is posed: its fingers close (a fake grip)", tag);
    Check(name, sim.roles.fake() == 1 && sim.two.weight() > 0.99f);
    // The fake hand turns with the controller about the handle, whichever way it is held:
    // the player's right hand rolled 40 degrees about the handle from the posed one.
    {
        const float ownF[3] = {0.0f, -1.0f, 0.0f}, ownT[3] = {1.0f, 0.0f, 0.0f};
        const float a = 40.0f * 0.017453292f;
        const float realF[3] = {std::sin(a), -std::cos(a), 0.0f};
        const float realT[3] = {std::cos(a), std::sin(a), 0.0f};
        std::snprintf(name, sizeof(name), "%s: the fake hand turns with the controller", tag);
        Check(name, std::fabs(w::HandleTurn(ownF, ownT, realF, realT, 0.0f) - a) < 1e-3f);
    }
    // The left lets go with the right still on: handed over, no fall, the right owns it.
    sim.Steps(measured, false, true, 3);
    std::snprintf(name, sizeof(name), "%s: the left lets go: handed over to the right", tag);
    Check(name, sim.holder == 1 && sim.falls == 0 && sim.roles.real() == 1 && sim.roles.fake() < 0);
    std::snprintf(name, sizeof(name), "%s: handed over, the right steers and drops it", tag);
    Check(name, sim.roles.Allows(1, w::Act::Steer) && sim.roles.Allows(1, w::Act::Drop) &&
                    !sim.roles.Allows(0, w::Act::Take));
}

// docs/MORE-WEAPONS.md P1: a pole steers with both palms (BothPalmsFrame), its support hand
// sliding along the haft (SlideSpot, TwoHand::Slide).
constexpr w::HandleSpan kHaft{-105.0f, 95.0f};  // a spear: butt -115, head from 95

bool Near3(const float a[3], const float b[3], float t) {
    return std::fabs(a[0] - b[0]) <= t && std::fabs(a[1] - b[1]) <= t && std::fabs(a[2] - b[2]) <= t;
}

void TestPoleSlide() {
    // The support hand ahead of the main one: its place follows the palms' distance.
    Check("pole slide: ahead, the palms 50 cm apart", std::fabs(w::SlideSpot(kHaft, 0.0f, 30.0f, 50.0f) - 50.0f) < 1e-4f);
    Check("pole slide: behind, 40 cm", std::fabs(w::SlideSpot(kHaft, 0.0f, -30.0f, 40.0f) + 40.0f) < 1e-4f);
    Check("pole slide: kept off the head", std::fabs(w::SlideSpot(kHaft, 0.0f, 30.0f, 300.0f) -
                                                     (kHaft.to - 0.5f * w::kFist)) < 1e-4f);
    Check("pole slide: kept on the butt end",
          std::fabs(w::SlideSpot(kHaft, 0.0f, -30.0f, 300.0f) - (kHaft.from - w::kOverhang + 0.5f * w::kFist)) < 1e-4f);
    Check("pole slide: never into the main fist", std::fabs(w::SlideSpot(kHaft, 0.0f, 30.0f, 1.0f) - w::kSpread) < 1e-4f);
    Check("pole slide: not a number", !std::isfinite(w::SlideSpot(kHaft, 0.0f, 30.0f, NAN)));
    // The machine takes the slide only while it holds; a sword's never calls it.
    w::TwoHand t;
    t.Slide(40.0f);
    Check("pole slide: not while one-handed", !t.hold() && t.spot() == 0.0f);
    w::TwoHandInput in = Held(1, 0.0f);
    in.palm[0][0] = 2.0f;
    in.palm[0][2] = 45.0f;
    t.Update(in, kHaft);  // its grip up first: a grip already down joins nothing
    in.grip[0] = true;
    t.Update(in, kHaft);
    Check("pole slide: the other hand on the haft joins it", t.hold() && std::fabs(t.spot() - 45.0f) < 1e-4f);
    t.Slide(70.0f);
    Check("pole slide: then slides", std::fabs(t.spot() - 70.0f) < 1e-4f);
    in.palm[0][2] = 70.0f;  // the hand where it slid: it stays
    for (int i = 0; i < 20; ++i) t.Update(in, kHaft);
    Check("pole slide: a slid hand is not one that moved away", t.hold());
    t.Slide(NAN);
    Check("pole slide: a NaN is ignored", std::fabs(t.spot() - 70.0f) < 1e-4f);
}

// --- The second hand stays as the first (SecondGrip.h, 2026-12-18) ----------------------------
namespace g = tsv::secondgrip;

g::Input Holding(float apart = 15.0f, float away = 2.0f) {
    g::Input in;
    in.dt = 1.0f / 90.0f;
    in.grip = true;
    in.value = 1.0f;
    in.apart = apart;
    in.away = away;
    return in;
}

g::Cause RunKeep(g::Keep* k, const g::Input& in, const g::Config& c, int images, g::Tally* t = nullptr) {
    g::Cause cause = g::Cause::None;
    for (int i = 0; i < images && cause == g::Cause::None; ++i) cause = k->Update(in, c, t);
    return cause;
}

void TestSecondParse() {
    const g::Config d = g::Parse("");
    Check("second parse: the shipped numbers", !d.old && d.apart == 80.0f && d.apartFor == 0.12f &&
                                                    d.release == 0.3f && d.debounce == 0.25f && d.gameArms == 2.0f);
    const g::Config c = g::Parse("apart 100\r\ndebounce 0.4 release 0.2\ngame_arms 5 apart_for 0.3\n");
    Check("second parse: the words", c.apart == 100.0f && c.debounce == 0.4f && c.release == 0.2f &&
                                         c.gameArms == 5.0f && c.apartFor == 0.3f && !c.old);
    const g::Config bad = g::Parse("apart 5 debounce x release 0.9 old");
    Check("second parse: out of range or not a number: the default kept; old",
          bad.apart == 80.0f && bad.debounce == 0.25f && bad.release == 0.3f && bad.old);
    Check("second parse: same", g::Same(g::Parse(""), g::Config{}) && !g::Same(c, d));
}

void TestSecondKeep() {
    const g::Config c;
    // Bout 378, 13:25:49.205: the grip up for an image or a few, down again: kept.
    {
        g::Keep k;
        g::Tally t;
        g::Input in = Holding();
        in.grip = false;
        in.value = 0.1f;
        Check("keep: a grip up for 0.2 s stays", RunKeep(&k, in, c, 18, &t) == g::Cause::None);
        Check("keep: and back down", RunKeep(&k, Holding(), c, 5, &t) == g::Cause::None && t.dips == 1 &&
                                         t.mostDip > 0.18f && t.mostDip < 0.25f);
        Check("keep: up for 0.25 s lets go", RunKeep(&k, in, c, 30, &t) == g::Cause::Grip && k.number() >= 0.25f &&
                                                 t.let[static_cast<int>(g::Cause::Grip)] == 1);
    }
    // The pad says up but the analog value is still over `release`: down (hysteresis).
    {
        g::Keep k;
        g::Input in = Holding();
        in.grip = false;
        in.value = 0.4f;
        Check("keep: a grip loosened to 0.4 stays", RunKeep(&k, in, c, 200) == g::Cause::None);
        in.value = -1.0f;  // no analog value: the pad's
        Check("keep: no value: the pad's grip, debounced", RunKeep(&k, in, c, 30) == g::Cause::Grip);
    }
    // 09:00:14.367: 54 cm from its place on the shown hilt in a 2833 cm/s swing, the hands 42 cm
    // apart, the grip held: kept now (the old rule let go).
    {
        g::Keep k;
        g::Tally t;
        Check("keep: 54 cm from its place, the hands 42 apart: stays",
              RunKeep(&k, Holding(42.0f, 54.0f), c, 90, &t) == g::Cause::None && t.pastOld == 1 &&
                  t.mostAway == 54.0f && t.mostApart == 42.0f);
        g::Keep old;
        g::Config was;
        was.old = true;
        Check("keep: the old rule let it go there", RunKeep(&old, Holding(42.0f, 54.0f), was, 1) == g::Cause::OldAway &&
                                                        old.number() == 54.0f);
    }
    // Pulled apart: over `apart` for `apart_for`; a moment over is not enough; under it by less than
    // kApartBack keeps the time.
    {
        g::Keep k;
        Check("keep: 85 cm apart for 0.05 s stays", RunKeep(&k, Holding(85.0f), c, 5) == g::Cause::None);
        Check("keep: 75 cm (within the hysteresis) keeps the time", RunKeep(&k, Holding(75.0f), c, 3) == g::Cause::None);
        Check("keep: then 85 again: the time adds up", RunKeep(&k, Holding(85.0f), c, 7) == g::Cause::Apart &&
                                                           k.number() == 85.0f);
        g::Keep j;
        RunKeep(&j, Holding(85.0f), c, 5);
        RunKeep(&j, Holding(60.0f), c, 1);  // under the hysteresis: starts again
        Check("keep: back under 70 starts the time again", RunKeep(&j, Holding(85.0f), c, 8) == g::Cause::None);
        g::Keep n;
        Check("keep: the hands not known: stays", RunKeep(&n, Holding(NAN, NAN), c, 400) == g::Cause::None);
    }
    // The game's arms: held for `game_arms`, then let go; a short spell is counted and kept.
    {
        g::Keep k;
        g::Tally t;
        g::Input in = Holding();
        in.gameArms = true;
        Check("keep: the game's arms for 1 s: stays", RunKeep(&k, in, c, 90, &t) == g::Cause::None);
        RunKeep(&k, Holding(), c, 1, &t);
        Check("keep: the spell counted", t.gameSpells == 1 && t.mostGame > 0.9f);
        Check("keep: over 2 s: lets go", RunKeep(&k, in, c, 200, &t) == g::Cause::GameArms && k.number() > 2.0f);
    }
    // A lost hand stays (as the first hand); the old rule let it go.
    {
        g::Keep k;
        g::Input in = Holding(NAN, NAN);
        in.known = false;
        Check("keep: a lost hand stays", RunKeep(&k, in, c, 400) == g::Cause::None);
        g::Config was;
        was.old = true;
        g::Keep old;
        Check("keep: the old rule: lost, let go", RunKeep(&old, in, was, 1) == g::Cause::OldLost);
        in = Holding();
        in.grip = false;
        Check("keep: the old rule: the grip's first image up", RunKeep(&old, in, was, 1) == g::Cause::OldGrip);
    }
    // A long image (a pause) is not a long grip-up: the caller's dt; NaN counts nothing.
    {
        g::Keep k;
        g::Input in = Holding();
        in.grip = false;
        in.value = 0.0f;
        in.dt = NAN;
        Check("keep: no time, no let-go", RunKeep(&k, in, c, 100) == g::Cause::None);
    }
    // The 10 s line.
    {
        g::Tally t;
        Check("tally: nothing", !t.Any());
        g::Keep::Note(g::Cause::Apart, 84.0f, &t);
        g::Keep::Note(g::Cause::Main, 0.0f, &t);
        t.taken = 2;
        const std::string line = g::Describe(t, c);
        Check("tally: the line", t.Any() && t.Lets() == 2 && line.find("2 let go") != std::string::npos &&
                                     line.find("the hands pulled apart 1 up to 84.00 cm") != std::string::npos &&
                                     line.find("the main hand's 1") != std::string::npos);
    }
}

// The weapon system's TwoHand with the rule: the katana in the left hand, the right as its second.
void TestSecondTwoHand() {
    const g::Config c;
    w::TwoHand t;
    w::TwoHandInput in = Held(0, kKatanaMain);
    in.palm[1][0] = 3.0f;
    in.palm[1][2] = -12.0f;
    in.palm[0][2] = kKatanaMain;  // the main palm where it holds
    t.Update(in, kKatana, nullptr, &c);
    in.grip[1] = true;
    in.gripValue[1] = 1.0f;
    Check("two rule: joins", t.Update(in, kKatana, nullptr, &c) == w::TwoEvent::Joined && t.hold());
    // A swing: the support palm 50 cm from its spot on the shown handle, but the hands 30 apart.
    in.palm[1][0] = 30.0f;
    in.palm[0][0] = 10.0f;
    in.palm[1][2] = kKatanaMain + 40.0f;
    in.palm[0][2] = kKatanaMain + 20.0f;
    for (int i = 0; i < 90; ++i) t.Update(in, kKatana, nullptr, &c);
    Check("two rule: a swing off its spot stays", t.hold() && t.cause() == g::Cause::None);
    // Lost: stays.
    in.known[1] = false;
    for (int i = 0; i < 90; ++i) t.Update(in, kKatana, nullptr, &c);
    Check("two rule: a lost support hand stays", t.hold());
    in.known[1] = true;
    // The game's arms: no let-go for a while.
    in.gameArms = true;
    for (int i = 0; i < 90; ++i) t.Update(in, kKatana, nullptr, &c);
    Check("two rule: the game's arms for 1 s: stays", t.hold());
    in.gameArms = false;
    // Its grip up for a moment: stays; for longer: lets go, said why.
    in.grip[1] = false;
    in.gripValue[1] = 0.0f;
    for (int i = 0; i < 10; ++i) t.Update(in, kKatana, nullptr, &c);
    Check("two rule: a grip dip stays", t.hold());
    in.grip[1] = true;
    in.gripValue[1] = 1.0f;
    t.Update(in, kKatana, nullptr, &c);
    in.grip[1] = false;
    in.gripValue[1] = 0.0f;
    const char* why = "";
    w::TwoEvent e = w::TwoEvent::None;
    for (int i = 0; i < 40 && e == w::TwoEvent::None; ++i) e = t.Update(in, kKatana, &why, &c);
    Check("two rule: the grip up 0.25 s lets go", e == w::TwoEvent::Left && t.cause() == g::Cause::Grip &&
                                                     std::string(why) == g::CauseName(g::Cause::Grip));
    // Join again, then pull the hands 90 cm apart.
    in.palm[1][0] = 3.0f;
    in.palm[1][2] = -12.0f;
    in.palm[0][0] = 0.0f;
    in.palm[0][2] = kKatanaMain;
    in.grip[1] = true;
    in.gripValue[1] = 1.0f;
    t.Update(in, kKatana, nullptr, &c);
    Check("two rule: joins again", t.hold());
    in.palm[1][0] = 90.0f;
    e = w::TwoEvent::None;
    for (int i = 0; i < 40 && e == w::TwoEvent::None; ++i) e = t.Update(in, kKatana, &why, &c);
    Check("two rule: the hands 90 cm apart let go", e == w::TwoEvent::Left && t.cause() == g::Cause::Apart);
    // The main hand lets go: at once.
    in.palm[1][0] = 3.0f;
    in.grip[1] = false;
    t.Update(in, kKatana, nullptr, &c);
    in.grip[1] = true;
    t.Update(in, kKatana, nullptr, &c);
    Check("two rule: joins a third time", t.hold());
    in.held = false;
    Check("two rule: the main hand lets go: at once",
          t.Update(in, kKatana, nullptr, &c) == w::TwoEvent::Left && t.cause() == g::Cause::Main);
    // No join while the game has the arms.
    in.held = true;
    in.grip[1] = false;
    t.Update(in, kKatana, nullptr, &c);
    in.gameArms = true;
    in.grip[1] = true;
    t.Update(in, kKatana, nullptr, &c);
    Check("two rule: no join in the game's arms", !t.hold());
    // A pole: its palms 60 cm apart is its grip, not a pull apart (apartFromSpot).
    w::TwoHand p;
    w::TwoHandInput q = Held(1, 0.0f);
    q.apartFromSpot = true;
    q.palm[0][0] = 2.0f;
    q.palm[0][2] = 100.0f;  // 100 cm from the main palm: without apartFromSpot, pulled apart
    p.Update(q, w::HandleSpan{-100.0f, 150.0f}, nullptr, &c);
    q.grip[0] = true;
    q.gripValue[0] = 1.0f;
    p.Update(q, w::HandleSpan{-100.0f, 150.0f}, nullptr, &c);
    for (int i = 0; i < 90; ++i) p.Update(q, w::HandleSpan{-100.0f, 150.0f}, nullptr, &c);
    Check("two rule: a pole's palms apart along its haft stay", p.hold());
}

void TestPoleFrame() {
    // The one-hand frame: the pole along +X of the model, its X up (+Z), the hand's middle at
    // mainAt 0 at (10, 20, 100).
    const float one[16] = {0, 0, 1, 0,  0, -1, 0, 0,  1, 0, 0, 0,  10, 20, 100, 1};
    const float mainPalm[3] = {10.0f, 20.0f, 100.0f};
    // The support palm 60 cm ahead, turned up 45 degrees and to the side.
    const float support[3] = {10.0f + 60.0f * 0.7071f, 20.0f, 100.0f + 60.0f * 0.7071f};
    float out[16];
    Check("pole frame: made", w::BothPalmsFrame(one, 0.0f, support, 60.0f, 1.0f, out));
    const float z[3] = {out[8], out[9], out[10]};
    const float want[3] = {0.7071f, 0.0f, 0.7071f};
    Check("pole frame: its line through both palms", Near3(z, want, 1e-3f));
    const float place[3] = {out[12], out[13], out[14]};
    Check("pole frame: the real hand's fingers stay where they hold", Near3(place, mainPalm, 1e-3f));
    // Its roll the real hand's: X square to the new Z and as near the hand's X as can be.
    const float x[3] = {out[0], out[1], out[2]};
    const float dotXZ = x[0] * z[0] + x[1] * z[1] + x[2] * z[2];
    const float wantX[3] = {-0.7071f, 0.0f, 0.7071f};
    Check("pole frame: the roll the real hand's", std::fabs(dotXZ) < 1e-4f && Near3(x, wantX, 1e-3f));
    // Rigid and right-handed.
    const float y[3] = {out[4], out[5], out[6]};
    const float cz[3] = {x[1] * y[2] - x[2] * y[1], x[2] * y[0] - x[0] * y[2], x[0] * y[1] - x[1] * y[0]};
    Check("pole frame: right-handed", Near3(cz, z, 1e-3f));
    // The support hand behind the real hand (a spot below mainAt): the line still through both,
    // pointing from the support hand to the real one.
    const float behind[3] = {10.0f - 50.0f, 20.0f, 100.0f + 10.0f};
    Check("pole frame: behind, made", w::BothPalmsFrame(one, 0.0f, behind, -50.0f, 1.0f, out));
    const float l = std::sqrt(50.0f * 50.0f + 10.0f * 10.0f);
    const float wantB[3] = {50.0f / l, 0.0f, -10.0f / l};
    const float zb[3] = {out[8], out[9], out[10]};
    Check("pole frame: behind, the head away from the support hand", Near3(zb, wantB, 1e-3f));
    // Half on (the glide): between the one-hand way and the palms'.
    Check("pole frame: half way, made", w::BothPalmsFrame(one, 0.0f, support, 60.0f, 0.5f, out));
    Check("pole frame: half way, between", out[8] > 0.7071f && out[8] < 1.0f && out[10] > 0.0f && out[10] < 0.7071f);
    // Off, or the palms on each other: the one-hand frame unchanged.
    bool same = true;
    Check("pole frame: no share, none", !w::BothPalmsFrame(one, 0.0f, support, 60.0f, 0.0f, out));
    for (int i = 0; i < 16; ++i) same = same && out[i] == one[i];
    Check("pole frame: no share, the one-hand frame", same);
    Check("pole frame: the spot on the main hand, none", !w::BothPalmsFrame(one, 0.0f, support, 0.5f, 1.0f, out));
    const float nan[3] = {NAN, 0.0f, 0.0f};
    Check("pole frame: a NaN palm, none", !w::BothPalmsFrame(one, 0.0f, nan, 60.0f, 1.0f, out));
    // Held at mainAt 30: the place moves back along the new line so the fingers stay put.
    const float oneAt[16] = {0, 0, 1, 0,  0, -1, 0, 0,  1, 0, 0, 0,  -20, 20, 100, 1};  // hand at x = 10
    Check("pole frame: held at 30, made", w::BothPalmsFrame(oneAt, 30.0f, support, 90.0f, 1.0f, out));
    float fingers[3];
    for (int k = 0; k < 3; ++k) fingers[k] = out[12 + k] + out[8 + k] * 30.0f;
    Check("pole frame: held at 30, the fingers stay", Near3(fingers, mainPalm, 1e-3f));
}

}  // namespace

int main() {
    TestFit();
    TestJoin("katana", kKatana, kKatanaMain, -12.0f);
    TestJoin("tanto", kTanto, kTantoMain, -11.0f);
    TestRefusals();
    TestAim();
    TestRolesCore();
    TestRolesOrder("katana", kKatana, kKatanaMain, -12.0f);
    TestRolesOrder("tanto", kTanto, kTantoMain, -11.0f);
    TestHandOver("katana", kKatana, kKatanaMain, -12.0f);
    TestHandOver("tanto", kTanto, kTantoMain, -11.0f);
    TestHandleTurn();
    TestInterlock();
    for (const bool reverse : {false, true}) {
        TestLeftMainRightSecond("the katana", kKatana, kKatanaMain, kKatanaMain - 9.0f, reverse);
        TestLeftMainRightSecond("the tanto", kTanto, kTantoMain, -11.0f, reverse);
    }
    TestPoleSlide();
    TestPoleFrame();
    TestSecondParse();
    TestSecondKeep();
    TestSecondTwoHand();
    std::printf("two_hand_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
