// Offline checks for the weapon system's blade blood (src/game/WeaponBlood.h, Gash.h PlanBlade):
// one profile per blade in one table, the spots spread along a short blade (the tanto) as along
// a long one (the katana) by its own shape, and the blade a hit bloodies (either hand). The
// owner, 2026-12-08: "The tanto blade also needs to get bloody ... build it in the weapon system
// class, so we can apply it to more weapons as we go along."
//
//   build\bin\weapon_blood_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>

#include "game/Gash.h"
#include "game/Tanto.h"
#include "game/WeaponBlood.h"
#include "game/WeaponObjects.h"

using namespace tsv;
namespace w = tsv::weapon;
namespace g = tsv::gash;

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

bool Near(float a, float b, float e = 1.0e-3f) { return std::fabs(a - b) <= e; }

// The profile table: one per blade, each tied to its weapon table entry and thing type.
void TestTable() {
    const w::BloodTable& t = w::Blood();
    Check("table: the katana and the tanto", t.count == 2 && t.Of(w::BladeId::Katana) &&
                                                  t.Of(w::BladeId::Tanto) &&
                                                  !t.Of(w::BladeId::Foreign));
    const w::BloodProfile& k = *t.Of(w::BladeId::Katana);
    const w::BloodProfile& n = *t.Of(w::BladeId::Tanto);
    Check("table: the weapon table's entries", k.object == w::kKatanaObject &&
                                                   n.object == w::kTantoObject &&
                                                   w::Objects().At(k.object)->kind == w::ObjectKind::Blade &&
                                                   w::Objects().At(n.object)->kind == w::ObjectKind::Blade);
    Check("table: Jin's things' types (7 katana, 6 tanto)", k.thingType == 7 && n.thingType == 6);
    Check("table: the katana is the game's hit weapon, the tanto is looked up",
          k.hitWeapon && !n.hitWeapon);
    // The katana's numbers are Gash.h's as before (behaviour unchanged).
    Check("katana: unchanged numbers",
          Near(k.fromZ, g::kSwordFromZ) && Near(k.toZ, g::kSwordToZ) && Near(k.guardZ, g::kGuardZ) &&
              Near(k.tipZ, g::kTipZ) && k.spots == g::kBladeSpots && k.killSpots == g::kMostBladeSpots &&
              Near(k.spreadFrom, g::kBladeFrom) && Near(k.spreadTo, g::kBladeTo) &&
              Near(k.focus, g::kBladeFocus) && Near(k.pull, g::kBladePull) &&
              Near(k.radius, g::kBladeRadius) && Near(k.limit, g::kBladeLimit) &&
              Near(k.sameFrameCm, g::kSameFrameCm) && !k.fitLength && Near(k.edgeOff, 0.0f));
    // The tanto: its guard at 0, a 26 cm blade (Tanto.h), realhit's points from 1 cm to its tip.
    Check("tanto: its shape", Near(n.guardZ, tanto::kGuardZ) && Near(n.tipZ, tanto::kTipEnd) &&
                                  Near(n.tipZ - n.guardZ, 26.0f) && Near(n.fromZ, 1.0f) &&
                                  Near(n.toZ, tanto::kTipEnd) && n.fitLength);
    Check("tanto: fewer, smaller spots", n.spots < k.spots && n.killSpots < k.killSpots &&
                                             n.spots >= 3 && n.radius < k.radius &&
                                             n.killSpots <= w::kMostBloodSpots);
    for (int i = 0; i < t.count; ++i) {
        const w::BloodProfile& p = t.defs[i];
        Check("table: each profile sane", p.name && *p.name && p.toZ > p.fromZ && p.tipZ > p.guardZ &&
                                              p.spreadFrom > 0.0f && p.spreadTo <= 1.0f &&
                                              p.spots > 0 && p.killSpots >= p.spots &&
                                              p.killSpots <= w::kMostBloodSpots &&
                                              (p.hands & (w::kMainHand | w::kSecondHand)) ==
                                                  (w::kMainHand | w::kSecondHand));
    }
    // A new blade: one more profile is all it takes.
    w::BloodTable more;
    w::BloodProfile spear = w::TantoBlood();
    spear.id = w::BladeId::Foreign;
    spear.name = "a spear";
    Check("table: full at two (room is kBloodBlades)", more.Add(w::KatanaBlood()) == 0 &&
                                                          more.Add(spear) == 1 &&
                                                          more.Add(w::TantoBlood()) == -1 &&
                                                          more.Of(w::BladeId::Foreign) == &more.defs[1]);
}

// A cut down a blade of `p`'s length along world Z (1 cm a Z from its first point at 0).
g::BladeCut CutOn(const w::BloodProfile& p, float metZ) {
    g::BladeCut c;
    c.blade[2] = p.toZ - p.fromZ;
    c.at[0] = 10.0f;
    c.at[2] = metZ - p.fromZ;
    c.move[0] = 500.0f;
    c.power = 1.0f;
    return c;
}

// Spots along a short blade and a long one: each within its own blade, from past its guard to
// its tip, gathered at its own cutting part.
void TestPlacement() {
    const w::BloodProfile k = w::KatanaBlood(), n = w::TantoBlood();
    g::Spot s[g::kMostBladeSpots];
    // The katana: as before (gash_selftest has its own checks; the default profile is it).
    const g::BladeCut kc = CutOn(k, 81.0f);
    const g::BladePlan pk = g::PlanBlade(g::Config{}, kc, s);
    const g::BladePlan pk2 = g::PlanBlade(g::Config{}, kc, s, k);
    Check("katana: the default profile", pk.count == 6 && pk2.count == 6 && Near(pk.focus, pk2.focus) &&
                                             Near(pk.z[0], pk2.z[0]) && Near(pk.z[5], pk2.z[5]));
    // The tanto: met at 20 cm, 77% of its blade.
    const g::BladeCut nc = CutOn(n, 20.0f);
    const g::BladePlan pn = g::PlanBlade(g::Config{}, nc, s, n);
    Check("tanto: its spots", pn.count == n.spots && pn.blade.id == w::BladeId::Tanto);
    Check("tanto: met where it met", Near(pn.share, 20.0f / 26.0f, 0.01f));
    bool within = true, inOrder = true;
    for (int i = 0; i < pn.count; ++i) {
        within = within && pn.z[i] > n.guardZ + 4.0f && pn.z[i] <= n.tipZ &&
                 Near(s[i].at[2], pn.z[i] - n.fromZ, 0.01f) && Near(s[i].radius, n.radius);
        if (i) inOrder = inOrder && pn.z[i] > pn.z[i - 1];
    }
    Check("tanto: all on its 26 cm blade, past the guard, to the tip", within && inOrder);
    Check("tanto: none past its tip (the katana's would be)", pn.z[pn.count - 1] < 26.0f &&
                                                                  pk.z[pk.count - 1] > 70.0f);
    const float spanN = pn.z[pn.count - 1] - pn.z[0], spanK = pk.z[pk.count - 1] - pk.z[0];
    Check("tanto: spread over most of its blade, a third of the katana's",
          spanN > 0.45f * 26.0f && spanN < 0.45f * spanK);
    // The bloodiest at its cutting part.
    int most = 0;
    for (int i = 1; i < pn.count; ++i) {
        if (s[i].amount > s[most].amount) most = i;
    }
    const float mostShare = (pn.z[most] - n.guardZ) / (n.tipZ - n.guardZ);
    Check("tanto: the bloodiest near its focus", std::fabs(mostShare - pn.focus) < 0.2f);
    // A kill: more spots.
    g::BladeCut killed = nc;
    killed.killed = true;
    Check("tanto: a kill, more", g::PlanBlade(g::Config{}, killed, s, n).count == n.killSpots);
    // Its tip from its box (36 cm): the spots follow the measured blade.
    g::BladeCut longer = nc;
    longer.blade[2] = 35.0f;  // first point at 1, last at 36
    const g::BladePlan pl = g::PlanBlade(g::Config{}, longer, s, n);
    Check("tanto: fitted to its measured blade", pl.count == n.spots && Near(pl.blade.tipZ, 36.0f) &&
                                                     pl.z[pl.count - 1] > 26.0f &&
                                                     pl.z[pl.count - 1] <= 36.0f);
    // The katana never fits (its numbers as built).
    g::BladeCut kshort = kc;
    kshort.blade[2] = 75.0f;
    Check("katana: not fitted", Near(g::PlanBlade(g::Config{}, kshort, s).blade.tipZ, g::kTipZ));
    // The words.
    Check("tanto: on by default", g::Config{}.tanto && Near(g::Config{}.tantoAmount, 0.6f));
    Check("tanto: no_tanto", g::PlanBlade(g::Parse("no_tanto"), nc, s, n).count == 0 &&
                                 g::PlanBlade(g::Parse("no_tanto"), kc, s).count == 6);
    Check("tanto: no_katana leaves it", g::PlanBlade(g::Parse("no_katana"), nc, s, n).count == n.spots);
    Check("tanto: tanto_amount", Near(g::Parse("tanto_amount 1.2").tantoAmount, 1.2f) &&
                                     g::PlanBlade(g::Parse("tanto_amount 0"), nc, s, n).count == 0);
    // A too-short measure: the blade not known.
    g::BladeCut tiny = nc;
    tiny.blade[2] = 5.0f;
    Check("tanto: a 5 cm blade is not it", g::PlanBlade(g::Config{}, tiny, s, n).count == 0);
    // Its own frame: (0, 0, Z) is the tanto's within its slack, the katana's ends are not.
    const float root[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    const float f0[3] = {0.0f, 0.5f, 1.0f}, f1[3] = {0.0f, -0.5f, 26.0f};
    w::BladeLocal b = w::LocateBlade(n, root, f0, f1);
    float at[3];
    Check("tanto frame: its own", b.kind == w::FrameKind::Sword && b.off < 2.0f &&
                                      w::LocalAt(n, b, 13.0f, at) && Near(at[2], 13.0f));
    const float g0[3] = {10.0f, 0.0f, 0.0f}, g1[3] = {35.0f, 0.0f, 0.0f};
    b = w::LocateBlade(n, root, g0, g1);
    Check("tanto frame: measured", b.kind == w::FrameKind::Measured && w::LocalAt(n, b, 13.5f, at) &&
                                       Near(at[0], 22.5f));
    const float k0[3] = {0.0f, 0.0f, 5.0f}, k1[3] = {0.0f, 0.0f, 85.0f};
    Check("tanto frame: a katana's length is not it",
          w::LocateBlade(n, root, k0, k1).kind == w::FrameKind::None);
    Check("katana frame: as before", w::LocateBlade(k, root, k0, k1).kind == w::FrameKind::Sword);
}

// Which blade a hit bloodies: the blade on the track that made it, in either hand.
void TestWhichBlade() {
    const w::BloodTable& t = w::Blood();
    const char* why = nullptr;
    Check("hit: the katana", w::BladeOfHit(false, false) == w::BladeId::Katana);
    Check("hit: the tanto", w::BladeOfHit(true, false) == w::BladeId::Tanto);
    Check("hit: an enemy's weapon", w::BladeOfHit(false, true) == w::BladeId::Foreign &&
                                        w::BladeOfHit(true, true) == w::BladeId::Foreign);
    for (int second = 0; second < 2; ++second) {
        const w::BloodProfile* k = w::ProfileForHit(t, w::BladeId::Katana, second != 0, &why);
        const w::BloodProfile* n = w::ProfileForHit(t, w::BladeId::Tanto, second != 0, &why);
        Check("hit: either hand's katana bloodies the katana", k && k->id == w::BladeId::Katana);
        Check("hit: either hand's tanto bloodies the tanto", n && n->id == w::BladeId::Tanto);
    }
    Check("hit: an enemy's weapon has no profile yet",
          !w::ProfileForHit(t, w::BladeId::Foreign, false, &why) && why && *why);
    // A profile that leaves the second hand out.
    w::BloodTable one;
    w::BloodProfile p = w::TantoBlood();
    p.hands = w::kMainHand;
    one.Add(p);
    Check("hit: a main-hand-only profile", w::ProfileForHit(one, w::BladeId::Tanto, false, &why) &&
                                               !w::ProfileForHit(one, w::BladeId::Tanto, true, &why));
    // The judge: the tanto's word decides for the tanto, the katana's for the katana.
    g::Victim v;
    v.bloodOption = 1;
    Check("judge: the tanto with no_katana", g::JudgeBlade(g::Parse("no_katana"), v, w::BladeId::Tanto) ==
                                                 g::Why::Gash);
    Check("judge: the tanto with no_tanto", g::JudgeBlade(g::Parse("no_tanto"), v, w::BladeId::Tanto) ==
                                                g::Why::Off);
    Check("judge: the katana as before", g::JudgeBlade(g::Parse("no_katana"), v) == g::Why::Off &&
                                             g::JudgeBlade(g::Config{}, v) == g::Why::Gash);
}

}  // namespace

int main() {
    TestTable();
    TestPlacement();
    TestWhichBlade();
    std::printf("weapon_blood_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
