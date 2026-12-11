// Offline checks for Genjutsu (src/game/Genjutsu.h): the hit that would kill and the damage that
// spares him, the spell's state (armed, the trigger, the grace, the cancel), the killer's
// judgement, the swap's geometry and the fallback's blink; and its sign in the shipped hand-sign
// table (HandSigns.h) and its Ki cost (Ki.h).

#include <cmath>
#include <cstdio>
#include <string>

#include "game/Genjutsu.h"
#include "game/HandSigns.h"
#include "game/Jutsu.h"
#include "game/Ki.h"

namespace gj = tsv::genjutsu;
namespace hs = tsv::handsigns;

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

bool Near(float a, float b, float tolerance = 0.01f) { return std::fabs(a - b) <= tolerance; }

float Flat(const float a[3], const float b[3]) {
    return std::sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]));
}

void TestLethal() {
    Check("lethal: all his health", gj::Lethal(50.0f, 50.0f) && gj::Lethal(50.0f, 80.0f));
    Check("lethal: not less", !gj::Lethal(50.0f, 49.9f));
    Check("lethal: not when he has none", !gj::Lethal(0.0f, 10.0f) && !gj::Lethal(-1.0f, 10.0f));
    Check("lethal: not a NAN", !gj::Lethal(NAN, 10.0f) && !gj::Lethal(10.0f, NAN));
    // He keeps a quarter of his most.
    Check("spare: 30 of 120 kept", Near(gj::SpareDamage(50.0f, 120.0f, 80.0f), 20.0f));
    Check("spare: a hit that does not kill is the game's", Near(gj::SpareDamage(50.0f, 120.0f, 30.0f), 30.0f));
    Check("spare: less than the keep: no damage", Near(gj::SpareDamage(10.0f, 120.0f, 40.0f), 0.0f));
    Check("spare: at least 1 kept", Near(gj::Keep(50.0f, 2.0f), 1.0f));
    Check("spare: most not known: 1 kept", Near(gj::SpareDamage(50.0f, NAN, 60.0f), 49.0f));
    Check("spare: never below 0", gj::SpareDamage(0.5f, 120.0f, 10.0f) >= 0.0f);
    const float after = 50.0f - gj::SpareDamage(50.0f, 120.0f, 500.0f);
    Check("spare: he lives", after > 0.0f && !gj::Lethal(after, 0.0f));
}

void TestIllusion() {
    gj::Illusion ill;
    Check("state: not armed: a lethal hit passes", ill.OnLethal(100) == gj::Verdict::Pass);
    Check("state: armed", ill.Arm(1000) && ill.armed());
    Check("state: armed twice is not a new cast", !ill.Arm(1100) && ill.armed());
    Check("state: the trigger", ill.OnLethal(5000) == gj::Verdict::Trigger && !ill.armed() &&
                                    ill.triggers() == 1 && ill.triggeredAt() == 5000);
    Check("state: spent: the next is grace", ill.OnLethal(5500) == gj::Verdict::Grace && ill.triggers() == 1);
    Check("state: grace to its end", ill.OnLethal(5000 + gj::kGraceMs - 1) == gj::Verdict::Grace);
    Check("state: after the grace, a lethal hit passes", ill.OnLethal(5000 + gj::kGraceMs) == gj::Verdict::Pass);
    Check("state: armed again", ill.Arm(9000));
    Check("state: the cancel", ill.Cancel() && !ill.armed() && !ill.Cancel());
    Check("state: cancelled: passes", ill.OnLethal(9500) == gj::Verdict::Pass);
    gj::Illusion zero;
    zero.Arm(0);
    Check("state: a trigger at time 0 still graces", zero.OnLethal(0) == gj::Verdict::Trigger &&
                                                         zero.InGrace(1));
}

gj::KillerIn Good() {
    gj::KillerIn in;
    in.who = 0x1000;
    in.seenAt = 9800;
    in.now = 10000;
    in.placed = true;
    in.apartCm = 150.0f;
    in.alive = true;
    return in;
}

void TestJudge() {
    Check("judge: the swap", gj::Judge(Good()) == gj::Killer::Swap);
    gj::KillerIn in = Good();
    in.who = 0;
    Check("judge: none seen (a fall, fire)", gj::Judge(in) == gj::Killer::None);
    in = Good();
    in.seenAt = in.now - gj::kAttackerFreshMs - 1;
    Check("judge: stale", gj::Judge(in) == gj::Killer::Stale);
    in.seenAt = in.now + 5;
    Check("judge: from the future is stale", gj::Judge(in) == gj::Killer::Stale);
    in = Good();
    in.apartCm = gj::kMostSwapCm + 1.0f;
    Check("judge: an archer far away", gj::Judge(in) == gj::Killer::TooFar);
    in = Good();
    in.alive = false;
    Check("judge: dead or down", gj::Judge(in) == gj::Killer::Down);
    in = Good();
    in.ally = true;
    Check("judge: an ally", gj::Judge(in) == gj::Killer::Ally);
    in = Good();
    in.placed = false;
    Check("judge: no place", gj::Judge(in) == gj::Killer::NoPlace);
}

void TestSwap() {
    // He stands 2 m east of Jin and strikes west.
    const float jin[3] = {1000.0f, 500.0f, 20.0f};
    const float foe[3] = {1200.0f, 500.0f, 40.0f};
    gj::Swap sw;
    Check("swap: planned", gj::PlanSwap(jin, foe, 0.0f, &sw));
    Check("swap: he is where Jin was", Near(sw.foeTo[0], 1000.0f) && Near(sw.foeTo[1], 500.0f) &&
                                           Near(sw.foeTo[2], 20.0f));
    Check("swap: he faces the way he struck (west)", Near(std::fabs(sw.foeYaw), 180.0f, 0.1f));
    Check("swap: Jin behind him, kBehindCm", Near(Flat(sw.jinTo, sw.foeTo), gj::kBehindCm, 0.1f));
    // Behind: from him to Jin is the opposite of his front.
    const float fx = std::cos(sw.foeYaw * gj::kPi / 180.0f), fy = std::sin(sw.foeYaw * gj::kPi / 180.0f);
    const float bx = sw.jinTo[0] - sw.foeTo[0], by = sw.jinTo[1] - sw.foeTo[1];
    Check("swap: Jin at his back", (fx * bx + fy * by) / gj::kBehindCm < -0.99f);
    Check("swap: Jin faces his back", Near(sw.jinYaw, sw.foeYaw, 0.1f));
    Check("swap: Jin between the old spots", sw.jinTo[0] > 1000.0f && sw.jinTo[0] < 1200.0f);
    Check("swap: Jin's height between", sw.jinTo[2] > 20.0f && sw.jinTo[2] < 40.0f);
    // A diagonal: the same rules.
    const float foe2[3] = {800.0f, 300.0f, 20.0f};
    Check("swap: diagonal", gj::PlanSwap(jin, foe2, 0.0f, &sw));
    const float fx2 = std::cos(sw.foeYaw * gj::kPi / 180.0f), fy2 = std::sin(sw.foeYaw * gj::kPi / 180.0f);
    Check("swap: diagonal faces Jin's old spot", Near(fx2, 0.7071f, 0.001f) && Near(fy2, 0.7071f, 0.001f));
    Check("swap: diagonal behind", Near(Flat(sw.jinTo, sw.foeTo), gj::kBehindCm, 0.1f));
    // On one spot: his own facing decides.
    Check("swap: one spot", gj::PlanSwap(jin, jin, 90.0f, &sw) && Near(sw.foeYaw, 90.0f, 0.1f) &&
                                Near(sw.jinTo[1], jin[1] - gj::kBehindCm, 0.1f));
    // Closer than kBehindCm: Jin at his old height difference, all of it.
    const float near[3] = {1050.0f, 500.0f, 60.0f};
    Check("swap: close", gj::PlanSwap(jin, near, 0.0f, &sw) && Near(sw.jinTo[2], 60.0f));
    const float bad[3] = {NAN, 0.0f, 0.0f};
    Check("swap: NAN refused", !gj::PlanSwap(jin, bad, 0.0f, &sw));
}

void TestBlink() {
    const float jin[3] = {0.0f, 0.0f, 10.0f};
    const float archer[3] = {3000.0f, 0.0f, 10.0f};
    float to[3] = {}, yaw = 0.0f;
    Check("blink: away from the archer", gj::PlanBlink(jin, archer, 0.0f, to, &yaw) &&
                                             Near(to[0], -gj::kBlinkCm) && Near(to[1], 0.0f) &&
                                             Near(yaw, 0.0f, 0.1f));
    Check("blink: no attacker: straight back", gj::PlanBlink(jin, nullptr, 90.0f, to, &yaw) &&
                                                   Near(to[0], 0.0f, 0.1f) && Near(to[1], -gj::kBlinkCm, 0.1f) &&
                                                   Near(yaw, 90.0f));
    Check("blink: the attacker on his spot: back", gj::PlanBlink(jin, jin, 180.0f, to, &yaw) &&
                                                       Near(to[0], gj::kBlinkCm, 0.1f));
    Check("blink: kBlinkCm", Near(Flat(jin, to), gj::kBlinkCm, 0.1f) && Near(to[2], 10.0f));
    const float bad[3] = {0.0f, NAN, 0.0f};
    Check("blink: NAN refused", !gj::PlanBlink(bad, nullptr, 0.0f, to, &yaw));
}

void TestStrikeDue() {
    Check("strike: not before", !gj::StrikeDue(1000, 1000 + gj::kStrikeAfterMs - 1));
    Check("strike: then", gj::StrikeDue(1000, 1000 + gj::kStrikeAfterMs));
    Check("strike: no swap, no stab", !gj::StrikeDue(0, 5000));
}

void TestSignAndCost() {
    const hs::Config c = hs::Parse(true, hs::kBetaTable);
    const hs::Spell* found = nullptr;
    for (const hs::Spell& s : c.spells) {
        if (s.id == "genjutsu") found = &s;
    }
    Check("sign: genjutsu is in the beta's table", found && found->effect == "genjutsu");
    Check("sign: both hands forward", found && found->signs.size() == 1 && found->signs[0] == (hs::Sign{1, 1}));
    tsv::jutsu::Spell spell = tsv::jutsu::Spell::Count;
    Check("sign: its effect is a spell", tsv::jutsu::SpellOfId("genjutsu", &spell) &&
                                             spell == tsv::jutsu::Spell::Genjutsu);
    tsv::ki::Ability a = tsv::ki::Ability::Count;
    Check("ki: genjutsu, 2 keys, no cooldown",
          tsv::ki::AbilityOfId("genjutsu", &a) && a == tsv::ki::Ability::Genjutsu &&
              Near(tsv::ki::DefaultCost(a).ki, 2.0f) && tsv::ki::DefaultCost(a).cooldownMs == 0);
}

}  // namespace

int main() {
    TestLethal();
    TestIllusion();
    TestJudge();
    TestSwap();
    TestBlink();
    TestStrikeDue();
    TestSignAndCost();
    std::printf("genjutsu_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
