// Offline checks for the bare hands as a weapon (src/game/Unarmed.h, hand-to-hand H1 and H2):
// hand_to_hand.txt, the bladeless WeaponDef, the fist per hand, the knuckles and the forearm,
// the fist's speed scale and a punch's amount, once per person, the in-front rule, the arm
// guard's grades, and no LB with the katana stored.
//
//   build\bin\unarmed_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>

#include "game/Unarmed.h"

using namespace tsv;
namespace u = tsv::unarmed;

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

bool Near(float a, float b, float within = 1.0e-3f) { return std::fabs(a - b) <= within; }

void TestConfig() {
    const u::Config none = u::Parse(false, "");
    Check("config: off without the file (until the owner's test)", !none.on && !u::Punches(none) && !u::Guards(none));
    {
        const u::Config c = u::Parse(true, "damage 0.65\n# the magnet reaches further, off by nothing\nreach 45\n");
        Check("config: a comment's words are not read (its \"off\" too)", c.on && c.reach == 45.0f);
    }
    const u::Config plain = u::Parse(true, "");
    {
        u::PunchSwing easy;
        easy.Update(40.0f, plain);
        Check("config: a 40 cm/s fist lands by default (light 35), the stagger stays at 300",
              easy.fast() && easy.May(7) && Near(plain.staggerFrom, 300.0f) &&
                  !u::PunchStaggers(200.0f, plain));
    }
    Check("config: an empty file turns both on", plain.on && u::Punches(plain) && u::Guards(plain) && !plain.always);
    Check("config: the defaults", Near(plain.damage, 0.5f) && Near(plain.jab, 1.25f) &&
                                      Near(plain.light, 35.0f) && Near(plain.firm, 700.0f) &&
                                      Near(plain.hard, 1100.0f) && Near(plain.reach, 30.0f) &&
                                      Near(plain.soft, 300.0f) && Near(plain.perfect, 600.0f));
    Check("config: off", !u::Parse(true, "off").on);
    const u::Config words = u::Parse(true, "NoPunch always\ndamage 0.3, jab 1.5 light 200 firm 500 hard 900 "
                                           "reach 25 soft 250 perfect 800");
    Check("config: the words", words.on && !u::Punches(words) && u::Guards(words) && words.always &&
                                   Near(words.damage, 0.3f) && Near(words.jab, 1.5f) &&
                                   Near(words.light, 200.0f) && Near(words.firm, 500.0f) &&
                                   Near(words.hard, 900.0f) && Near(words.reach, 25.0f) &&
                                   Near(words.soft, 250.0f) && Near(words.perfect, 800.0f));
    Check("config: noguard", !u::Guards(u::Parse(true, "noguard")) && u::Punches(u::Parse(true, "noguard")));
    const u::Config bad = u::Parse(true, "damage 9 reach 500 light 5 jab 0.5 soft x");
    Check("config: out of range keeps the default", Near(bad.damage, 0.5f) && Near(bad.reach, 30.0f) &&
                                                        Near(bad.light, 35.0f) && Near(bad.jab, 1.25f) &&
                                                        Near(bad.soft, 300.0f));
    const u::Config falling = u::Parse(true, "light 900 firm 600");
    Check("config: a scale that does not rise is the default", Near(falling.light, 35.0f) &&
                                                                   Near(falling.firm, 700.0f) &&
                                                                   Near(falling.hard, 1100.0f));
    Check("config: perfect is at least soft", Near(u::Parse(true, "soft 900 perfect 400").perfect, 900.0f));
}

void TestDef() {
    const weapon::WeaponDef d = u::HandsDef();
    Check("def: the hands have no blade", !d.bladed && std::strcmp(d.name, "the hands") == 0);
    Check("def: nothing to grip, nothing to throw", !d.grips[0].allowed && !d.grips[1].allowed &&
                                                        d.throwScale == 0.0f);
    Check("def: the knuckles", Near(d.strike.from, 5.0f) && Near(d.strike.to, 10.0f) &&
                                   Near(d.strike.radius, 4.5f));
    Check("def: the forearm guard, past the wrist", Near(d.guard.from, 0.0f) && Near(d.guard.to, 3.0f) &&
                                                        Near(d.guard.radius, 5.0f));
    Check("def: a bladed weapon is bladed", weapon::KatanaDef(0.0f).bladed &&
                                                weapon::KatanaDef(0.0f).strike.radius == 0.0f);
}

void TestFist() {
    u::HandHolds empty;
    Check("fist: grip and trigger on an empty hand", u::FistFor(empty, true, true));
    Check("fist: the grip alone points, no fist", !u::FistFor(empty, true, false));
    Check("fist: the trigger alone, no fist", !u::FistFor(empty, false, true));
    bool u::HandHolds::*const fields[] = {&u::HandHolds::weapon, &u::HandHolds::scabbard,
                                         &u::HandHolds::pulled, &u::HandHolds::gadget,
                                         &u::HandHolds::reins,  &u::HandHolds::bow};
    bool none = true;
    for (auto field : fields) {
        u::HandHolds h;
        h.*field = true;
        none = none && !u::FistFor(h, true, true) && !u::Empty(h);
    }
    Check("fist: anything in the hand, no fist", none);
    // One rule for both hands, each on its own: the other hand's katana does not matter.
    u::HandHolds left, right;
    right.weapon = true;
    Check("fist: per hand (the left with the katana in the right)",
          u::FistFor(left, true, true) && !u::FistFor(right, true, true));
}

void TestGeometry() {
    const weapon::WeaponDef d = u::HandsDef();
    const float wrist[3] = {10, 20, 100}, fingers[3] = {0, 0, 2.0f * 0.9f};
    float from[3], to[3];
    Check("knuckles: along the fingers from the wrist",
          u::Knuckles(d, wrist, fingers, from, to) && Near(from[2], 105.0f) && Near(to[2], 110.0f) &&
              Near(from[0], 10.0f) && Near(to[1], 20.0f));
    const float bad[3] = {0, 0, 0};
    Check("knuckles: no way, no fist", !u::Knuckles(d, wrist, bad, from, to));
    const float elbow[3] = {0, 0, 100}, hand[3] = {24, 0, 100};
    Check("forearm: the elbow to 3 cm past the wrist",
          u::Forearm(d, elbow, hand, from, to) && Near(from[0], 0.0f) && Near(to[0], 27.0f));
    Check("forearm: too short is none", !u::Forearm(d, elbow, elbow, from, to));
    Check("forearm: along it", Near(u::AlongForearm(from, to, 0.5f), 13.5f) &&
                                   Near(u::AlongForearm(from, to, 2.0f), 27.0f));
}

void TestInFront() {
    // Jin facing +X, his chest at 140 and his hips at 100.
    const float chest[3] = {0, 0, 140}, forward[3] = {1, 0, 0}, up[3] = {0, 0, 1}, hips[3] = {0, 0, 100};
    const float guardFrom[3] = {15, -20, 130}, guardTo[3] = {35, 5, 135};
    Check("in front: a raised guard counts", u::ArmInFront(guardFrom, guardTo, chest, forward, up, hips, false));
    const float hangFrom[3] = {0, -25, 110}, hangTo[3] = {3, -25, 85};
    Check("in front: an arm hanging at his side does not",
          !u::ArmInFront(hangFrom, hangTo, chest, forward, up, hips, false));
    Check("place: hanging at his side is named so",
          u::ArmPlaceOf(hangFrom, hangTo, chest, forward, up, hips, false) == u::ArmPlace::Hanging);
    // The owner, 2026-12-11: a hand put down against a spear's low sweep must guard.
    const float lowFrom[3] = {20, -10, 90}, lowTo[3] = {40, 0, 80};
    Check("low: a forearm reaching forward below the hips guards (a hand put down)",
          u::ArmInFront(lowFrom, lowTo, chest, forward, up, hips, false) &&
              u::ArmPlaceOf(lowFrom, lowTo, chest, forward, up, hips, false) == u::ArmPlace::Low);
    const float kneeFrom[3] = {15, -15, 70}, kneeTo[3] = {30, -10, 45};
    Check("low: down by the knee, in front, guards",
          u::ArmPlaceOf(kneeFrom, kneeTo, chest, forward, up, hips, false) == u::ArmPlace::Low);
    const float sideFrom[3] = {0, -30, 90}, sideTo[3] = {2, -45, 75};
    Check("low: held out to the side guards",
          u::ArmPlaceOf(sideFrom, sideTo, chest, forward, up, hips, false) == u::ArmPlace::LowSide);
    const float floorFrom[3] = {20, 0, 25}, floorTo[3] = {40, 0, 15};
    Check("low: under his shins does not",
          u::ArmPlaceOf(floorFrom, floorTo, chest, forward, up, hips, false) == u::ArmPlace::TooLow &&
              !u::ArmInFront(floorFrom, floorTo, chest, forward, up, hips, false));
    const float behindFrom[3] = {-10, -20, 130}, behindTo[3] = {-5, -20, 110};
    Check("place: above the hips, not in front, does not",
          u::ArmPlaceOf(behindFrom, behindTo, chest, forward, up, hips, false) == u::ArmPlace::Behind);
    const float bad[3] = {NAN, 0, 0};
    Check("place: not finite is not known",
          u::ArmPlaceOf(bad, lowTo, chest, forward, up, hips, false) == u::ArmPlace::Unknown);
    Check("in front: `always` counts anywhere", u::ArmInFront(hangFrom, hangTo, chest, forward, up, hips, true));
    Check("place: names", std::strcmp(u::PlaceName(u::ArmPlace::Low), "low, in front") == 0 &&
                              u::Guards(u::ArmPlace::LowSide) && !u::Guards(u::ArmPlace::Hanging));
    // The guard's capsule reaches over the hand.
    const weapon::WeaponDef d = u::HandsDef();
    const float elbow[3] = {0, 0, 100}, wrist[3] = {24, 0, 100};
    float from[3], to[3];
    Check("hand guard: the elbow to over the hand",
          u::GuardForearm(d, elbow, wrist, from, to) && Near(from[0], 0.0f) && Near(to[0], 24.0f + u::kHandGuard));
    Check("hand guard: too short is none", !u::GuardForearm(d, elbow, elbow, from, to));
}

void TestPoleArm() {
    const u::Config c = u::Parse(true, "light 300 reach 45 soft 200 perfect 420");  // the live file
    const weapon::BlockSurface s = u::ForearmsOf(c);
    blade::Crossing at;
    at.distance = 30.0f;
    at.move[1] = -600.0f;  // the sweep comes along -Y
    const float still[3] = {0, 0, 0}, flick[3] = {0, 500, 0}, flickAlong[3] = {0, -500, 0};
    Check("pole: a forearm held across it, a soft parry",
          u::PoleArmGrade(s, at, still, true) == blade::Guard::Soft);
    Check("pole: a quick flick into it, a perfect parry",
          u::PoleArmGrade(s, at, flick, true) == blade::Guard::Perfect);
    Check("pole: a flick along with it, still soft",
          u::PoleArmGrade(s, at, flickAlong, true) == blade::Guard::Soft);
    Check("pole: a hand holding something only blocks",
          u::PoleArmGrade(s, at, flick, false) == blade::Guard::Block);
    at.distance = 50.0f;
    Check("pole: past the reach (45), none", u::PoleArmGrade(s, at, still, true) == blade::Guard::None);
    Check("pole: a pole's reach is 15% more",
          u::PoleArmGrade(s, at, still, true, blade::kPoleReach) == blade::Guard::Soft);
    at.distance = NAN;
    Check("pole: not crossed, none", u::PoleArmGrade(s, at, still, true) == blade::Guard::None);
    float swing = -1.0f;
    at.distance = 10.0f;
    u::PoleArmGrade(s, at, flick, true, 1.0f, &swing);
    Check("pole: its swing", Near(swing, 500.0f));
}

void TestPunch() {
    const u::Config c = u::Parse(true, "light 300");  // the old band
    Check("scale: 0.6 at light and slower", Near(u::SpeedScale(100.0f, c), 0.6f) &&
                                                Near(u::SpeedScale(300.0f, c), 0.6f));
    Check("scale: 1 at firm", Near(u::SpeedScale(700.0f, c), 1.0f));
    Check("scale: between", Near(u::SpeedScale(500.0f, c), 0.8f) && Near(u::SpeedScale(900.0f, c), 1.25f));
    Check("scale: 1.5 at hard and faster", Near(u::SpeedScale(1100.0f, c), 1.5f) &&
                                               Near(u::SpeedScale(5000.0f, c), 1.5f));
    Check("scale: not a number is the weakest", Near(u::SpeedScale(NAN, c), 0.6f));
    // A blade's speeds (16 to 53 m/s) are all the hardest punch: fists have their own scale.
    Check("scale: a fist's 718 cm/s is a firm punch", u::SpeedScale(718.0f, c) > 1.0f &&
                                                          u::SpeedScale(718.0f, c) < 1.05f);
    // The katana's plain 40: a firm punch to the body is 0.5 of it (bout 229: was 0.15).
    Check("amount: a firm punch to the body", Near(u::PunchAmount(40.0f, 700.0f, false, 120.0f, c), 20.0f));
    Check("amount: a jab does more", Near(u::PunchAmount(40.0f, 700.0f, true, 120.0f, c), 25.0f));
    Check("amount: the head twice", Near(u::PunchAmount(40.0f, 700.0f, false, 165.0f, c), 40.0f));
    Check("amount: the legs less", Near(u::PunchAmount(40.0f, 700.0f, false, 50.0f, c), 15.0f));
    Check("amount: a hard hook", Near(u::PunchAmount(40.0f, 1500.0f, false, NAN, c), 30.0f));
    // Bout 229: the katana's plain 25, a 120-health bandit. Solid (firm) punches to the body
    // fell him in 8 to 12; light ones chip less, hard ones more.
    {
        const float firm = u::PunchAmount(25.0f, 700.0f, false, 120.0f, c);
        const int needed = static_cast<int>(std::ceil(120.0f / firm));
        Check("amount: 8 to 12 firm punches fell a 120-health enemy", needed >= 8 && needed <= 12);
        Check("amount: faster chips more", u::PunchAmount(25.0f, 300.0f, false, 120.0f, c) < firm &&
                                               u::PunchAmount(25.0f, 1100.0f, false, 120.0f, c) > firm);
    }
    Check("amount: never below 0 or not a number", u::PunchAmount(-5.0f, 700.0f, false, 120.0f, c) == 0.0f &&
                                                       u::PunchAmount(NAN, 700.0f, false, 120.0f, c) == 0.0f);
    // The jab: along the fist's way.
    const float from[3] = {0, 0, 0}, to[3] = {5, 0, 0};
    const float straight[3] = {600, 50, 0}, hook[3] = {150, 600, 0};
    Check("jab: along the fist", u::IsJab(straight, from, to));
    Check("jab: a hook is no jab", !u::IsJab(hook, from, to));
    const float back[3] = {-600, 0, 0};
    Check("jab: pulling back is no jab", !u::IsJab(back, from, to));
}

// What a landed punch does besides health (bout 229): wear, stagger, the hand's buzz.
void TestPunchEffects() {
    const u::Config c = u::Parse(true, "light 300");  // the old band
    Check("effects: stagger on by default from light", c.stagger && Near(c.staggerFrom, 300.0f) &&
                                                          Near(c.wear, 0.15f));
    Check("effects: a light punch staggers", u::PunchStaggers(300.0f, c) && !u::PunchStaggers(250.0f, c) &&
                                                 !u::PunchStaggers(NAN, c));
    const u::Config off = u::Parse(true, "nostagger wear 0");
    Check("effects: nostagger", !off.stagger && !u::PunchStaggers(2000.0f, off));
    Check("effects: wear 0 wears nothing", u::PunchWear(75.0f, 700.0f, off) == 0.0f);
    const u::Config set = u::Parse(true, "stagger 700 wear 0.3");
    Check("effects: stagger and wear set", Near(set.staggerFrom, 700.0f) && Near(set.wear, 0.3f) &&
                                               !u::PunchStaggers(500.0f, set) && u::PunchStaggers(700.0f, set));
    const u::Config bad = u::Parse(true, "stagger 5 wear 3");
    Check("effects: out of range keeps the default", Near(bad.staggerFrom, 300.0f) && Near(bad.wear, 0.15f));
    Check("effects: a firm punch wears 0.15 of the guard", Near(u::PunchWear(100.0f, 700.0f, c), 15.0f));
    Check("effects: a hard one more, a light one less", Near(u::PunchWear(100.0f, 1100.0f, c), 22.5f) &&
                                                            Near(u::PunchWear(100.0f, 300.0f, c), 9.0f));
    Check("effects: no guard, no wear", u::PunchWear(0.0f, 700.0f, c) == 0.0f &&
                                            u::PunchWear(NAN, 700.0f, c) == 0.0f);
    Check("effects: the buzz rises with speed", Near(u::PunchFeel(300.0f, c), 0.35f) &&
                                                    Near(u::PunchFeel(1100.0f, c), 0.8f) &&
                                                    u::PunchFeel(700.0f, c) > 0.35f &&
                                                    u::PunchFeel(700.0f, c) < 0.8f);
    u::StaggerQuiet q;
    Check("quiet: the first stagger", q.Take(7, 1000));
    Check("quiet: not again at once", !q.Take(7, 1000 + u::kStaggerQuietMs - 1));
    Check("quiet: another person may", q.Take(8, 1100));
    Check("quiet: again after the quiet time", q.Take(7, 1000 + u::kStaggerQuietMs));
    Check("quiet: nobody never", !q.Take(0, 5000));
    for (uint64_t t = 0; t < 20; ++t) {
        q.Take(100 + t, 10000 + t);
    }
    Check("quiet: old people make room", q.Take(7, 20000));
}

void TestSwing() {
    const u::Config c = u::Parse(true, "light 300");  // the old band
    u::PunchSwing s;
    s.Update(250.0f, c);
    Check("swing: no hit below light", !s.fast() && !s.May(7));
    s.Update(400.0f, c);
    Check("swing: fast enough", s.fast() && s.May(7));
    s.Hit(7);
    s.Update(800.0f, c);
    Check("swing: once per person in a punch", !s.May(7) && s.May(8));
    const unsigned first = s.number();
    s.Update(200.0f, c);  // slower than light, faster than half: the same punch
    s.Update(400.0f, c);
    Check("swing: a dip above half is the same punch", !s.May(7) && s.number() == first);
    s.Update(100.0f, c);  // below half: it ends
    s.Update(400.0f, c);
    Check("swing: the next punch may hit him again", s.May(7) && s.number() == first + 1);
    for (uint64_t t = 1; t <= 4; ++t) {
        s.Hit(100 + t);
    }
    Check("swing: at most four people", !s.May(200));
    Check("swing: nobody is not a person", !s.May(0));
}

void TestTrack() {
    u::ArmTrack t;
    float out[3];
    Check("track: unknown at first", !t.MotionAt(0.5f, out));
    const float root[3] = {0, 0, 0};
    for (int i = 0; i <= 9; ++i) {
        const double time = i / 90.0;
        // The elbow still, the wrist end moving 450 cm/s along Y.
        const float from[3] = {0, 0, 100}, to[3] = {27, 450.0f * static_cast<float>(time), 100};
        t.Add(time, from, to, root);
    }
    Check("track: the wrist end moves", t.MotionAt(1.0f, out) && Near(out[1], 450.0f, 0.5f));
    Check("track: the middle half as fast", t.MotionAt(0.5f, out) && Near(out[1], 225.0f, 0.5f));
    Check("track: the elbow still", t.MotionAt(0.0f, out) && Near(out[1], 0.0f, 0.5f));
    // Walking with the root is no motion of the arm.
    u::ArmTrack walk;
    for (int i = 0; i <= 9; ++i) {
        const float x = 300.0f * i / 90.0f;
        const float from[3] = {x, 0, 100}, to[3] = {x + 27, 0, 100}, at[3] = {x, 0, 0};
        walk.Add(i / 90.0, from, to, at);
    }
    Check("track: his walk is not the arm's swing", walk.MotionAt(1.0f, out) && Near(u::Length(out), 0.0f, 0.5f));
    walk.Clear();
    Check("track: cleared", !walk.MotionAt(1.0f, out));
}

void TestArmGrade() {
    const u::Config c = u::Parse(true, "light 300");  // the old band
    blade::Crossing at;
    at.distance = 12.0f;
    at.move[0] = -500.0f;  // the enemy's blade comes along -X
    const float still[3] = {0, 0, 0}, slowInto[3] = {200, 0, 0}, softInto[3] = {350, 0, 0},
                fastInto[3] = {700, 0, 0}, fastAlong[3] = {-700, 0, 0};
    Check("arm: held still, a block", u::ArmGrade(at, still, true, c) == blade::Guard::Block);
    Check("arm: slow into it, a block", u::ArmGrade(at, slowInto, true, c) == blade::Guard::Block);
    Check("arm: into it at soft, a soft parry", u::ArmGrade(at, softInto, true, c) == blade::Guard::Soft);
    Check("arm: into it at perfect, a perfect parry", u::ArmGrade(at, fastInto, true, c) == blade::Guard::Perfect);
    Check("arm: with the attack, only a block", u::ArmGrade(at, fastAlong, true, c) == blade::Guard::Block);
    Check("arm: a weapon in the hand only blocks", u::ArmGrade(at, fastInto, false, c) == blade::Guard::Block);
    float swing = -1.0f;
    u::ArmGrade(at, fastInto, true, c, 1.0f, &swing);
    Check("arm: its swing", Near(swing, 700.0f));
    at.distance = 31.0f;
    Check("arm: out of reach (30 cm, half the blade's 60), none", u::ArmGrade(at, fastInto, true, c) == blade::Guard::None);
    Check("arm: a pole reaches 15% further", u::ArmGrade(at, still, true, c, blade::kPoleReach) == blade::Guard::Block);
    at.distance = NAN;
    Check("arm: not crossed, none", u::ArmGrade(at, still, true, c) == blade::Guard::None);
    at.distance = 12.0f;
    at.move[0] = 0.0f;  // the attack's way not known: no parry
    Check("arm: the attack's way not known, a block", u::ArmGrade(at, fastInto, true, c) == blade::Guard::Block);
}

void TestNoLBStored() {
    Check("LB: never with the katana stored", !u::ArmMayPressLB(false, true) && !u::ArmMayPressLB(false, false));
    Check("LB: with the katana in the other hand", u::ArmMayPressLB(true, true));
    Check("LB: not without game_parry.txt", !u::ArmMayPressLB(true, false));
    Check("hands: their names", std::strcmp(u::HandName(0), "left") == 0 && std::strcmp(u::HandName(1), "right") == 0);
}

}  // namespace

int main() {
    TestConfig();
    TestDef();
    TestFist();
    TestGeometry();
    TestInFront();
    TestPunch();
    TestPunchEffects();
    TestSwing();
    TestTrack();
    TestArmGrade();
    TestPoleArm();
    TestNoLBStored();
    std::printf("unarmed_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
