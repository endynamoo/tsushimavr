// Offline checks for hand-to-hand as a weapon class (src/game/HandWeapon.h): the bare hands'
// HandWeaponDef behaves exactly as the fists did before the move (frozen copies of the rules at
// 3da9bf4 below, compared bit for bit over a grid of speeds, heights, guards and crossings, both
// through unarmed:: and through the def), and the iron claws and the gauntlet with its
// retractable blade go through the same paths.
//
//   build\bin\hand_weapon_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>

#include "game/HandWeapon.h"
#include "game/Unarmed.h"

using namespace tsv;
namespace u = tsv::unarmed;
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

bool Near(float a, float b, float within = 1.0e-3f) { return std::fabs(a - b) <= within; }
// Bit for bit (NaN equal to NaN).
bool Same(float a, float b) { return std::memcmp(&a, &b, sizeof(a)) == 0 || (a != a && b != b); }

// --- The rules as they were at 3da9bf4 (Unarmed.h), frozen -------------------------------------
namespace before {
float SpeedScale(float speed, const u::Config& c) {
    if (!std::isfinite(speed) || speed <= c.light) {
        return 0.6f;
    }
    if (speed <= c.firm) {
        return 0.6f + (1.0f - 0.6f) * (speed - c.light) / (c.firm - c.light);
    }
    if (speed >= c.hard) {
        return 1.5f;
    }
    return 1.0f + (1.5f - 1.0f) * (speed - c.firm) / (c.hard - c.firm);
}
float PunchAmount(float plain, float speed, bool jab, float height, const u::Config& c) {
    const float a = plain * c.damage * before::SpeedScale(speed, c) * (jab ? c.jab : 1.0f) *
                    damage::PartScale(damage::PartAt(height));
    return std::isfinite(a) && a > 0.0f ? a : 0.0f;
}
float PunchWear(float most, float speed, const u::Config& c) {
    if (!std::isfinite(most) || !(most > 0.0f) || !(c.wear > 0.0f)) {
        return 0.0f;
    }
    const float x = most * c.wear * before::SpeedScale(speed, c);
    return std::isfinite(x) && x > 0.0f ? x : 0.0f;
}
bool PunchStaggers(float speed, const u::Config& c) {
    return c.stagger && std::isfinite(speed) && speed >= c.staggerFrom;
}
float PunchFeel(float speed, const u::Config& c) {
    const float t = (before::SpeedScale(speed, c) - 0.6f) / (1.5f - 0.6f);
    return 0.35f + 0.45f * (t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t));
}
blade::Guard ArmGrade(const blade::Crossing& at, const float arm[3], bool mayParry, const u::Config& c,
                      float reachScale, float* swing) {
    const float speed = u::Length(arm);
    if (swing) {
        *swing = std::isfinite(speed) ? speed : 0.0f;
    }
    if (!(at.distance <= c.reach * reachScale)) {
        return blade::Guard::None;
    }
    if (!mayParry || !std::isfinite(speed)) {
        return blade::Guard::Block;
    }
    const blade::Guard guard = speed >= c.perfect ? blade::Guard::Perfect
                               : speed >= c.soft  ? blade::Guard::Soft
                                                  : blade::Guard::Block;
    return blade::Against(guard, arm, at.move);
}
}  // namespace before

const char* const kFiles[] = {
    "",
    "damage 0.3 jab 1.5 light 200 firm 500 hard 900 reach 25 soft 250 perfect 800",
    "nostagger wear 0.4",
    "stagger 900 wear 0",
    "damage 2 light 1000 firm 1500 hard 3000 soft 50 perfect 5000",
    "damage 0 reach 5",
};
const float kSpeeds[] = {NAN, -5.0f, 0.0f, 100.0f, 199.9f, 200.0f, 299.0f, 300.0f, 301.0f, 450.0f,
                         500.0f, 650.0f, 699.0f, 700.0f, 701.0f, 718.0f, 899.0f, 900.0f, 1050.0f,
                         1099.0f, 1100.0f, 1500.0f, 2999.0f, 5000.0f, INFINITY};
const float kHeights[] = {NAN, -10.0f, 20.0f, 60.0f, 120.0f, 150.0f, 165.0f, 200.0f};
const float kPlains[] = {0.0f, 25.0f, 40.0f, 61.3f, -3.0f};
const float kMosts[] = {NAN, -1.0f, 0.0f, 50.0f, 100.0f, 333.3f};

void TestFrozen() {
    int amounts = 0, wears = 0, staggers = 0, feels = 0, scales = 0;
    bool okAmount = true, okWear = true, okStagger = true, okFeel = true, okScale = true;
    for (const char* file : kFiles) {
        const u::Config c = u::Parse(true, file);
        const w::HandWeaponDef def = u::BareHands(c);
        for (float speed : kSpeeds) {
            ++scales;
            okScale = okScale && Same(u::SpeedScale(speed, c), before::SpeedScale(speed, c)) &&
                      Same(w::ScaleAt(def.speed, speed), before::SpeedScale(speed, c));
            ++staggers;
            okStagger = okStagger && u::PunchStaggers(speed, c) == before::PunchStaggers(speed, c) &&
                        w::StrikeStaggers(def.stagger, speed) == before::PunchStaggers(speed, c);
            ++feels;
            okFeel = okFeel && Same(u::PunchFeel(speed, c), before::PunchFeel(speed, c)) &&
                     Same(w::StrikeFeel(def, speed), before::PunchFeel(speed, c));
            for (float most : kMosts) {
                ++wears;
                okWear = okWear && Same(u::PunchWear(most, speed, c), before::PunchWear(most, speed, c)) &&
                         Same(w::StrikeWear(def, most, speed), before::PunchWear(most, speed, c));
            }
            for (float plain : kPlains) {
                for (float height : kHeights) {
                    for (int jab = 0; jab < 2; ++jab) {
                        ++amounts;
                        const float was = before::PunchAmount(plain, speed, jab != 0, height, c);
                        okAmount = okAmount &&
                                   Same(u::PunchAmount(plain, speed, jab != 0, height, c), was) &&
                                   Same(w::StrikeAmount(def.strikes[0], def.speed, plain, speed, jab != 0,
                                                        height),
                                        was);
                    }
                }
            }
        }
    }
    Check("frozen: the speed scale, bit for bit", okScale && scales > 100);
    Check("frozen: a punch's amount, bit for bit", okAmount && amounts > 5000);
    Check("frozen: the guard wear, bit for bit", okWear && wears > 500);
    Check("frozen: the stagger", okStagger && staggers > 100);
    Check("frozen: the buzz, bit for bit", okFeel && feels > 100);
}

void TestFrozenGuard() {
    const float arms[][3] = {{0, 0, 0},     {-200, 0, 0},  {-450, 0, 0},  {-650, 0, 0}, {-2000, 0, 0},
                             {650, 0, 0},   {0, 650, 0},   {-300, 300, 0}, {NAN, 0, 0}, {-599.9f, 0, 0},
                             {-600, 0, 0},  {-300, 0, 0}};
    const float distances[] = {NAN, 0.0f, 4.9f, 12.0f, 24.9f, 25.0f, 29.9f, 30.0f, 30.1f, 34.4f, 34.6f, 60.0f};
    const float scales[] = {1.0f, blade::kPoleReach, 1.0e6f};
    const float moves[][3] = {{0, 0, 0}, {500, 0, 0}, {-500, 0, 0}, {0, 0, 500}, {90, 0, 0}};
    int count = 0;
    bool ok = true;
    for (const char* file : kFiles) {
        const u::Config c = u::Parse(true, file);
        const w::HandWeaponDef def = u::BareHands(c);
        const w::BlockSurface fromArms = u::ForearmsOf(c.reach, c.soft, c.perfect);
        for (const auto& arm : arms) {
            for (float d : distances) {
                for (float scale : scales) {
                    for (const auto& move : moves) {
                        for (int may = 0; may < 2; ++may) {
                            blade::Crossing at;
                            at.distance = d;
                            std::memcpy(at.move, move, sizeof(at.move));
                            float s0 = -1, s1 = -1, s2 = -1, s3 = -1;
                            const blade::Guard was = before::ArmGrade(at, arm, may != 0, c, scale, &s0);
                            ok = ok && u::ArmGrade(at, arm, may != 0, c, scale, &s1) == was &&
                                 w::GuardGrade(def.blocks[0], at, arm, may != 0, scale, &s2) == was &&
                                 w::GuardGrade(fromArms, at, arm, may != 0, scale, &s3) == was &&
                                 Same(s0, s1) && Same(s0, s2) && Same(s0, s3);
                            ++count;
                        }
                    }
                }
            }
        }
    }
    Check("frozen: the arm guard's grade and swing (unarmed, the def, BlockHit's surface)", ok && count > 10000);
}

void TestStaggerQuiet() {
    u::StaggerQuiet old;
    w::StaggerQuiet now;
    bool ok = true;
    const uint64_t who[] = {0, 1, 2, 3, 1, 4, 5, 6, 7, 8, 9, 1, 2, 10, 1};
    uint64_t t = 1000;
    for (int round = 0; round < 6; ++round) {
        for (uint64_t target : who) {
            t += 97;
            ok = ok && old.Take(target, t) == now.Take(target, t, u::kStaggerQuietMs);
        }
    }
    Check("stagger quiet: unarmed's is the weapon system's at 800 ms", ok);
    w::StaggerQuiet q;
    Check("stagger quiet: once, then quiet, then again", q.Take(7, 1000, 800) && !q.Take(7, 1799, 800) &&
                                                             q.Take(7, 1800, 800));
}

void TestBareHandsDef() {
    const u::Config c = u::Parse(true, "");
    const w::HandWeaponDef d = u::BareHands(c);
    const w::WeaponDef old = u::HandsDef();
    Check("bare hands: the base is HandsDef", std::strcmp(d.base.name, "the hands") == 0 && !d.base.bladed &&
                                                  Same(d.base.strike.from, old.strike.from) &&
                                                  Same(d.base.strike.to, old.strike.to) &&
                                                  Same(d.base.strike.radius, old.strike.radius) &&
                                                  Same(d.base.guard.to, old.guard.to) &&
                                                  Same(d.base.guard.radius, old.guard.radius) &&
                                                  !d.base.grips[0].allowed && !d.base.grips[1].allowed &&
                                                  d.base.throwScale == 0.0f && d.base.meetReach == 0.0f);
    Check("bare hands: HandsDef's numbers", Near(old.strike.from, 5.0f) && Near(old.strike.to, 10.0f) &&
                                                Near(old.strike.radius, 4.5f) && Near(old.guard.from, 0.0f) &&
                                                Near(old.guard.to, 3.0f) && Near(old.guard.radius, 5.0f));
    Check("bare hands: one strike (the knuckles), one guard, no blade",
          d.strikeCount == 1 && d.blockCount == 1 && d.bladeCount == 0 && !d.strikes[0].edged &&
              d.strikes[0].blade == -1 && std::strcmp(d.strikes[0].name, "the knuckles") == 0);
    Check("bare hands: hand_to_hand.txt's numbers as data",
          Near(d.strikes[0].damage, 0.5f) && Near(d.strikes[0].jab, 1.25f) && Near(d.speed.light, 300.0f) &&
              Near(d.speed.firm, 700.0f) && Near(d.speed.hard, 1100.0f) && Near(d.blocks[0].reach, 30.0f) &&
              Near(d.blocks[0].soft, 300.0f) && Near(d.blocks[0].perfect, 600.0f) && d.stagger.on &&
              Near(d.stagger.from, 300.0f) && d.stagger.quietMs == 800 && Near(d.wear, 0.15f) &&
              Near(d.feel.least, 0.35f) && Near(d.feel.span, 0.45f) && d.equippable);
    const u::Config tuned = u::Parse(true, "damage 0.3 jab 1.5 nostagger wear 0.4 reach 25 soft 250 perfect 800");
    const w::HandWeaponDef t = u::BareHands(tuned);
    Check("bare hands: the file's words reach the def",
          Near(t.strikes[0].damage, 0.3f) && Near(t.strikes[0].jab, 1.5f) && !t.stagger.on &&
              Near(t.wear, 0.4f) && Near(t.blocks[0].reach, 25.0f) && Near(t.blocks[0].soft, 250.0f) &&
              Near(t.blocks[0].perfect, 800.0f));
    // The knuckles' capsule through the def's base, as CameraProbe feeds the rays.
    const float wrist[3] = {10, 20, 100}, fingers[3] = {0, 0, 1.0f};
    float from[3], to[3];
    Check("bare hands: the knuckles from the def's base", u::Knuckles(d.base, wrist, fingers, from, to) &&
                                                              Near(from[2], 105.0f) && Near(to[2], 110.0f));
    w::BladeState none = w::BladeState::For(d);
    Check("bare hands: the knuckles are always there", w::FirstLiveStrike(d, none) == 0);
}

void TestClaws() {
    const w::HandWeaponDef d = w::IronClawsDef();
    Check("claws: data only, not equippable", !d.equippable && !d.base.bladed &&
                                                  std::strcmp(d.base.name, "the iron claws") == 0 &&
                                                  !d.base.grips[0].allowed && d.base.throwScale == 0.0f);
    Check("claws: edged claws and the knuckles, no retractable blade",
          d.strikeCount == 2 && d.strikes[0].edged && !d.strikes[1].edged && d.bladeCount == 0 &&
              d.strikes[0].blade == -1 && d.strikes[0].segment.to > d.strikes[1].segment.to);
    const w::BladeState blades = w::BladeState::For(d);
    w::ArmSegment seg;
    Check("claws: both surfaces always there", w::SurfaceNow(d, blades, 0, &seg) && Near(seg.to, 22.0f) &&
                                                   w::SurfaceNow(d, blades, 1, &seg) &&
                                                   !w::SurfaceNow(d, blades, 2, &seg));
    // The same paths as the fists: a firm jab with the claws does more than the fists' one.
    const w::HandWeaponDef hands = u::BareHands(u::Parse(true, ""));
    const float claw = w::StrikeAmount(d.strikes[0], d.speed, 25.0f, 700.0f, true, 120.0f);
    const float fist = w::StrikeAmount(hands.strikes[0], hands.speed, 25.0f, 700.0f, true, 120.0f);
    Check("claws: the strike path (25 x 0.8 x 1 x 1.4)", Near(claw, 28.0f) && claw > fist);
    Check("claws: the wear, the stagger and the buzz paths",
          Near(w::StrikeWear(d, 100.0f, 700.0f), 10.0f) && w::StrikeStaggers(d.stagger, 700.0f) &&
              Near(w::StrikeFeel(d, 1100.0f), 0.85f) && Near(w::StrikeFeel(d, 0.0f), 0.40f));
    blade::Crossing at;
    at.distance = 33.0f;
    at.move[0] = 500.0f;
    const float into[3] = {-650.0f, 0, 0};
    Check("claws: the claw's back guards further (35 cm) through the guard path",
          w::GuardGrade(d.blocks[0], at, into, true) == blade::Guard::Perfect &&
              w::GuardGrade(hands.blocks[0], at, into, true) == blade::Guard::None);
    const float wrist[3] = {0, 0, 0}, fingers[3] = {1, 0, 0};
    float from[3], to[3];
    Check("claws: their capsule through Knuckles", u::Knuckles(d.base, wrist, fingers, from, to) &&
                                                       Near(from[0], 5.0f) && Near(to[0], 22.0f));
}

void TestGauntlet() {
    const w::HandWeaponDef d = w::GauntletDef();
    Check("gauntlet: data only, not equippable", !d.equippable && !d.base.bladed &&
                                                     std::strcmp(d.base.name, "the gauntlet") == 0);
    Check("gauntlet: knuckles and one retractable wrist blade",
          d.strikeCount == 2 && d.bladeCount == 1 && d.strikes[1].blade == 0 && d.strikes[1].edged &&
              !d.strikes[0].edged && !d.blades[0].startsOut);
    w::BladeState s = w::BladeState::For(d);
    w::ArmSegment seg;
    Check("gauntlet: the blade starts in: only the knuckles strike",
          s.In(0) && !s.Out(0) && !w::SurfaceNow(d, s, 1, &seg) && w::FirstLiveStrike(d, s) == 0 &&
              w::SurfaceNow(d, s, 0, &seg));
    s.Extend(0);
    s.Update(d, 0.06f);  // half of 0.12 s
    Check("gauntlet: half out, half its length", Near(s.Fraction(0), 0.5f) && w::SurfaceNow(d, s, 1, &seg) &&
                                                     Near(seg.from, 2.0f) && Near(seg.to, 17.0f) && !s.Out(0));
    s.Update(d, 1.0f);
    Check("gauntlet: out, all of it", s.Out(0) && w::SurfaceNow(d, s, 1, &seg) && Near(seg.to, 32.0f));
    s.Update(d, NAN);
    s.Update(d, -1.0f);
    Check("gauntlet: a bad time step changes nothing", s.Out(0));
    s.Retract(0);
    s.Update(d, 0.09f);  // half of 0.18 s
    Check("gauntlet: retracting, half in", Near(s.Fraction(0), 0.5f) && !s.Wanted(0));
    s.Update(d, 0.09f);
    Check("gauntlet: in again: no blade strike", s.In(0) && !w::SurfaceNow(d, s, 1, &seg));
    s.Toggle(0);
    s.Update(d, 0.2f);
    Check("gauntlet: toggled out", s.Out(0) && s.Wanted(0));
    s.Toggle(5);
    s.Extend(-1);
    Check("gauntlet: a blade it does not have", s.Fraction(5) == 0.0f && s.In(5) && !s.Out(-1));
    // The same strike path as the fists, with the blade's numbers.
    const float cut = w::StrikeAmount(d.strikes[1], d.speed, 25.0f, 1100.0f, false, 170.0f);
    Check("gauntlet: the blade's strike path (25 x 1 x 1.5 x the head's 2)", Near(cut, 75.0f));
    Check("gauntlet: the armoured knuckles (25 x 0.6 x 1)",
          Near(w::StrikeAmount(d.strikes[0], d.speed, 25.0f, 700.0f, false, 120.0f), 15.0f));
    Check("gauntlet: wears a guard more", w::StrikeWear(d, 100.0f, 700.0f) >
                                              w::StrikeWear(u::BareHands(u::Parse(true, "")), 100.0f, 700.0f));
    blade::Crossing at;
    at.distance = 38.0f;
    at.move[0] = 500.0f;
    const float soft[3] = {-290.0f, 0, 0}, perfect[3] = {-570.0f, 0, 0}, along[3] = {570.0f, 0, 0};
    Check("gauntlet: the plate's guard path (40 cm, soft 280, perfect 560)",
          w::GuardGrade(d.blocks[0], at, soft, true) == blade::Guard::Soft &&
              w::GuardGrade(d.blocks[0], at, perfect, true) == blade::Guard::Perfect &&
              w::GuardGrade(d.blocks[0], at, along, true) == blade::Guard::Block &&
              w::GuardGrade(d.blocks[0], at, perfect, false) == blade::Guard::Block);
    const float elbow[3] = {0, 0, 0}, wristAt[3] = {25, 0, 0};
    float from[3], to[3];
    Check("gauntlet: its plate through Forearm (7 cm past the wrist)",
          u::Forearm(d.base, elbow, wristAt, from, to) && Near(to[0], 32.0f));
    w::HandWeaponDef out = w::GauntletDef();
    out.blades[0].startsOut = true;
    Check("gauntlet: a blade that starts out", w::BladeState::For(out).Out(0));
}

}  // namespace

int main() {
    TestFrozen();
    TestFrozenGuard();
    TestStaggerQuiet();
    TestBareHandsDef();
    TestClaws();
    TestGauntlet();
    std::printf("hand_weapon_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
