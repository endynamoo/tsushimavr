// Offline checks for the weapon system's object table (src/game/WeaponObjects.h): every blade
// and scabbard is one entry, and the force pull (ForcePull.h) reaches each through the same
// path - BuildItems, Choose / ChooseBoth, ClaimBeatsHolster, ClaimFor - with no pull code of
// its own. The owner, bout 237: "see if scabbards are getting their force pull from decoupled
// code ... so we don't have to keep doing this each time we add a scabbard".
//
//   build\bin\weapon_objects_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>

#include "game/ForcePull.h"
#include "game/Tanto.h"
#include "game/WeaponObjects.h"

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

float Cos(float degrees) { return std::cos(degrees * 3.14159265f / 180.0f); }

// A scene: what the game shows of each thing, and what each hand measures of it.
struct Scene {
    w::ObjectSeen objects[w::kMostItems];
    w::PullSeen hand[2][w::kMostItems];
    w::PullTunings tunings;
    bool leftBlades = false;

    // Lying loose, `distance` cm from hand `side`'s wrist, `offDeg` off its pointing ray.
    void Lay(int i, int side, float distance, float offDeg) {
        objects[i].loose = true;
        hand[side][i].distance = distance;
        hand[side][i].aim = Cos(offDeg);
    }
    w::PullVerdict Pull(const w::ObjectTable& table, int side, w::PullItem (&items)[w::kMostItems],
                        const w::PullGate& gate = w::PullGate{}) const {
        const int n = w::BuildItems(table, tunings, objects, hand[side], side, leftBlades, items);
        return w::Choose(items, n, gate);
    }
};

void TestTable() {
    const w::ObjectTable& t = w::Objects();
    Check("table: the four built-in things", t.count == w::kBuiltInObjects);
    Check("table: the katana's scabbard and the tanto's sheath are holders",
          t.defs[w::kKatanaScabbardObject].kind == w::ObjectKind::Holder &&
              t.defs[w::kTantoSheathObject].kind == w::ObjectKind::Holder);
    Check("table: each holder names its blade",
          t.defs[w::kKatanaScabbardObject].holds == w::kKatanaObject &&
              t.defs[w::kTantoSheathObject].holds == w::kTantoObject);
    Check("table: the pull list's names are the table's (tanto::LooseName)",
          std::strcmp(tanto::LooseName(tanto::Loose::Sheath), "the tanto's sheath") == 0 &&
              std::strcmp(tanto::LooseName(tanto::Loose::Scabbard), "the katana's scabbard") == 0 &&
              std::strcmp(tanto::LooseName(tanto::Loose::None), "nothing") == 0);
    Check("table: tanto::Loose follows it",
          static_cast<int>(tanto::Loose::Sheath) == w::kTantoSheathObject &&
              tanto::kLooseKinds == w::kBuiltInObjects);
    w::ObjectTable full;
    int last = 0;
    for (int i = 0; i < w::kMostItems; ++i) {
        last = full.Add(w::TantoSheathObject());
    }
    Check("table: full at kMostItems", last == w::kMostItems - 1 && full.Add(w::KatanaObject()) == -1);
    Check("table: no entry past the count", full.At(w::kMostItems) == nullptr && full.At(-1) == nullptr);
}

// Bout 237: a dropped tanto sheath and a dropped katana scabbard are pull candidates by the same
// path, one call for every thing.
void TestScabbardsPullLikeBlades() {
    const w::ObjectTable& t = w::Objects();
    w::PullItem items[w::kMostItems];
    {
        Scene s;
        s.Lay(w::kTantoSheathObject, 0, 120.0f, 10.0f);
        s.Lay(w::kTantoSheathObject, 1, 120.0f, 10.0f);
        const w::PullVerdict left = s.Pull(t, 0, items);
        Check("sheath: dropped, pointed at, the left hand pulls it", left.target == w::kTantoSheathObject);
        Check("sheath: its name in the pull line", std::strcmp(items[w::kTantoSheathObject].name,
                                                               "the tanto's sheath") == 0);
        const w::PullVerdict right = s.Pull(t, 1, items);
        Check("sheath: and the right hand too", right.target == w::kTantoSheathObject);
    }
    {
        Scene s;
        s.Lay(w::kKatanaScabbardObject, 0, 120.0f, 10.0f);
        s.Lay(w::kKatanaScabbardObject, 1, 120.0f, 10.0f);
        const w::PullVerdict left = s.Pull(t, 0, items);
        Check("scabbard: dropped, pointed at, the left hand pulls it",
              left.target == w::kKatanaScabbardObject);
        const w::PullVerdict right = s.Pull(t, 1, items);
        Check("scabbard: never the right hand (its entry: the left only)",
              right.target < 0 && right.why[w::kKatanaScabbardObject] == w::Why::HandMayNot);
    }
    {
        // Both lying, the left hand: the one it points at.
        Scene s;
        s.Lay(w::kKatanaScabbardObject, 0, 150.0f, 30.0f);
        s.Lay(w::kTantoSheathObject, 0, 150.0f, 8.0f);
        Check("both scabbards: the sheath pointed at wins", s.Pull(t, 0, items).target == w::kTantoSheathObject);
        s.hand[0][w::kKatanaScabbardObject].aim = Cos(5.0f);
        s.hand[0][w::kTantoSheathObject].aim = Cos(35.0f);
        Check("both scabbards: the scabbard pointed at wins",
              s.Pull(t, 0, items).target == w::kKatanaScabbardObject);
    }
    {
        // Stuck, held, or with a busy hand: the same reasons as a blade.
        Scene s;
        s.Lay(w::kTantoSheathObject, 0, 120.0f, 10.0f);
        s.objects[w::kTantoSheathObject].stuck = true;
        Check("sheath: stuck in the ground, pulled out all the same",
              s.Pull(t, 0, items).target == w::kTantoSheathObject && items[w::kTantoSheathObject].stuck);
        s.objects[w::kTantoSheathObject].held = true;
        const w::PullVerdict v = s.Pull(t, 0, items);
        Check("sheath: in a hand, not pulled", v.target < 0 && v.why[w::kTantoSheathObject] == w::Why::Held);
        s.objects[w::kTantoSheathObject].held = false;
        w::PullGate busy;
        busy.busy = true;
        const w::PullVerdict b = s.Pull(t, 0, items, busy);
        Check("sheath: a busy hand pulls nothing", b.target < 0 && b.why[w::kTantoSheathObject] == w::Why::HandBusy);
    }
    {
        // Both hands point at the sheath: one takes it, the other is told so.
        Scene s;
        s.Lay(w::kTantoSheathObject, 0, 140.0f, 20.0f);
        s.Lay(w::kTantoSheathObject, 1, 140.0f, 5.0f);
        w::PullItem both[2][w::kMostItems];
        w::BuildItems(t, s.tunings, s.objects, s.hand[0], 0, false, both[0]);
        w::BuildItems(t, s.tunings, s.objects, s.hand[1], 1, false, both[1]);
        const w::PullGate gates[2] = {};
        w::PullVerdict v[2];
        w::ChooseBoth(both, t.count, gates, v);
        Check("sheath: both hands, the better aim keeps it",
              v[1].target == w::kTantoSheathObject && v[0].target < 0 &&
                  v[0].why[w::kTantoSheathObject] == w::Why::OtherHand);
    }
}

// The behaviours kept: a loose blade aimed at beats its scabbard lying by it; the tanto's config
// tunes the tanto and its sheath and nothing else; the hands each entry allows.
void TestKeptBehaviours() {
    const w::ObjectTable& t = w::Objects();
    w::PullItem items[w::kMostItems];
    {
        Scene s;
        s.Lay(w::kTantoObject, 1, 100.0f, 5.0f);
        s.Lay(w::kTantoSheathObject, 1, 104.0f, 14.0f);
        Check("blade over scabbard: the tanto pointed at, by its sheath", s.Pull(t, 1, items).target == w::kTantoObject);
        s.Lay(w::kKatanaObject, 0, 100.0f, 4.0f);
        s.Lay(w::kKatanaScabbardObject, 0, 103.0f, 12.0f);
        s.leftBlades = true;
        Check("blade over scabbard: the katana pointed at, by its scabbard (left blades)",
              s.Pull(t, 0, items).target == w::kKatanaObject);
        s.leftBlades = false;
        const w::PullVerdict v = s.Pull(t, 0, items);
        Check("blade hands: without dual_wield left, the left hand takes the scabbard, not the katana",
              v.target == w::kKatanaScabbardObject && v.why[w::kKatanaObject] == w::Why::HandMayNot);
    }
    {
        Scene s;
        s.tunings.tantoAimDeg = 20.0f;
        s.Lay(w::kTantoSheathObject, 1, 150.0f, 30.0f);
        s.Lay(w::kKatanaObject, 1, 150.0f, 30.0f);
        s.Lay(w::kTantoObject, 1, 150.0f, 30.0f);
        const w::PullVerdict v = s.Pull(t, 1, items);
        Check("tuning: tanto.txt aim narrows the tanto and its sheath",
              v.why[w::kTantoSheathObject] == w::Why::AimWide && v.why[w::kTantoObject] == w::Why::AimWide);
        Check("tuning: not the katana", v.target == w::kKatanaObject);
        s.tunings = w::PullTunings{};
        s.tunings.tantoPull = false;
        s.objects[w::kKatanaObject].loose = false;
        s.hand[1][w::kTantoObject].aim = Cos(5.0f);
        s.hand[1][w::kTantoSheathObject].aim = Cos(5.0f);
        const w::PullVerdict n = s.Pull(t, 1, items);
        Check("tuning: nopull keeps the sheath within reach only",
              n.target < 0 && n.why[w::kTantoSheathObject] == w::Why::NoPull);
        s.hand[1][w::kTantoSheathObject].distance = 30.0f;
        Check("tuning: nopull, within 45 cm, taken", s.Pull(t, 1, items).target == w::kTantoSheathObject);
    }
}

// A press that claims a loose thing - a scabbard as much as a blade - beats a holster take at
// his hip (bout 232 for blades; bout 237: the claim on a dropped sheath or scabbard did not).
// Which update answers the claim is the entry's.
void TestClaims() {
    const w::ObjectTable& t = w::Objects();
    Check("holster: a claim on the dropped tanto sheath beats the holster",
          w::ClaimBeatsHolster(t, w::kTantoSheathObject, 15.0f));
    Check("holster: a claim on the dropped katana scabbard too",
          w::ClaimBeatsHolster(t, w::kKatanaScabbardObject, 15.0f));
    Check("holster: a claim on a blade, as before", w::ClaimBeatsHolster(t, w::kKatanaObject, 15.0f));
    Check("holster: no claim, the holster", !w::ClaimBeatsHolster(t, -1, 15.0f));
    Check("holster: the hand on its grip spot, the holster", !w::ClaimBeatsHolster(t, w::kTantoSheathObject, 3.0f));
    Check("drive: the tanto and its sheath are the tanto's update's",
          w::ClaimFor(t, w::kTantoObject, w::Drive::Tanto) &&
              w::ClaimFor(t, w::kTantoSheathObject, w::Drive::Tanto) &&
              !w::ClaimFor(t, w::kKatanaObject, w::Drive::Tanto) &&
              !w::ClaimFor(t, w::kKatanaScabbardObject, w::Drive::Tanto));
    Check("drive: the katana's two the katana's",
          w::ClaimFor(t, w::kKatanaObject, w::Drive::Katana) &&
              w::ClaimFor(t, w::kKatanaScabbardObject, w::Drive::Katana));
    Check("drive: no claim, nobody's", !w::ClaimFor(t, -1, w::Drive::Tanto) && !w::ClaimFor(t, -1, w::Drive::Katana));
}

// A third scabbard, registered with one entry and no other code: pulled by either hand, stuck or
// lying, beaten by a blade pointed at more nearly, named in the pull line, and its claim beats
// the holster at his hip.
void TestThirdScabbard() {
    w::ObjectTable t = w::DefaultObjects();
    w::ObjectDef saya;
    saya.name = "the wakizashi's saya";
    saya.lit = "wakizashi's saya";
    saya.kind = w::ObjectKind::Holder;
    saya.hands = w::HandRule::Either;
    const int i = t.Add(saya);
    Check("third: registered after the four", i == w::kBuiltInObjects && t.count == w::kBuiltInObjects + 1);
    w::PullItem items[w::kMostItems];
    for (int side = 0; side < 2; ++side) {
        Scene s;
        s.Lay(i, side, 180.0f, 12.0f);
        const w::PullVerdict v = s.Pull(t, side, items);
        Check(side == 0 ? "third: dropped, the left hand pulls it" : "third: dropped, the right hand pulls it",
              v.target == i);
        Check("third: the default cone and reach", items[i].aimDeg == w::kAimDefaultDeg &&
                                                         items[i].reach == w::kReachDefault);
    }
    {
        Scene s;
        s.Lay(i, 1, 120.0f, 10.0f);
        s.objects[i].stuck = true;
        Check("third: stuck, pulled out", s.Pull(t, 1, items).target == i);
        s.objects[i].stuck = false;
        s.Lay(w::kTantoObject, 1, 118.0f, 3.0f);
        Check("third: the tanto pointed at more nearly beats it", s.Pull(t, 1, items).target == w::kTantoObject);
        s.hand[1][w::kTantoObject].aim = Cos(40.0f);
        const w::PullVerdict v = s.Pull(t, 1, items);
        Check("third: pointed at it, it beats the tanto", v.target == i);
        char line[640];
        w::Describe(items, t.count, v, line, sizeof(line));
        Check("third: the pull line names it", std::strstr(line, "-> the wakizashi's saya") != nullptr);
        s.tunings.tantoAimDeg = 5.0f;  // the tanto's config is not its
        Check("third: the tanto's config does not tune it", s.Pull(t, 1, items).target == i);
    }
    Check("third: its claim beats the holster at his hip", w::ClaimBeatsHolster(t, i, 15.0f));
    Check("third: not the katana's or the tanto's update's",
          !w::ClaimFor(t, i, w::Drive::Tanto) && !w::ClaimFor(t, i, w::Drive::Katana) &&
              w::ClaimFor(t, i, w::Drive::Other));
}

// Bout 239: "it was way too hard to force pull" an enemy's katana. A loose enemy weapon is a
// dynamic entry of the same table: pulled under the katana's aim and reach, by either hand,
// through BuildItems / ChooseBoth / Describe, its claim routed as the katana's.
void TestLentWeapons() {
    const w::ObjectDef saber = w::LentBladeObject("an enemy's saber", "enemy's saber");
    const w::ObjectTable t = w::WithDynamic(w::Objects(), &saber, 1);
    const int e = w::kBuiltInObjects;
    Check("lent: one more entry after the four", t.count == w::kBuiltInObjects + 1 &&
                                                     std::strcmp(t.defs[e].name, "an enemy's saber") == 0);
    Check("lent: a blade, either hand, the default pull", t.defs[e].kind == w::ObjectKind::Blade &&
                                                              t.defs[e].hands == w::HandRule::Either &&
                                                              t.defs[e].tuning == w::PullTuning::Default);
    Check("lent: the built-in table is unchanged", w::Objects().count == w::kBuiltInObjects);
    Check("lent: DynamicIndex", w::DynamicIndex(t, e) == 0 && w::DynamicIndex(t, w::kKatanaObject) == -1 &&
                                    w::DynamicIndex(t, -1) == -1 && w::DynamicIndex(t, e + 1) == -1);
    w::ObjectDef many[w::kMostItems];
    for (auto& d : many) d = saber;
    Check("lent: at most kMostDynamic", w::WithDynamic(w::Objects(), many, w::kMostItems).count == w::kMostItems);

    // The same aim and reach as the katana: each alone, the right hand, the same measures.
    const struct {
        float distance, offDeg;
        bool recent;
    } cases[] = {{79.0f, 42.0f, false}, {78.0f, 44.0f, false}, {78.0f, 50.0f, false}, {78.0f, 50.0f, true},
                 {41.0f, 69.0f, false}, {47.0f, 47.0f, false}, {15.0f, 170.0f, false}, {240.0f, 10.0f, false},
                 {260.0f, 5.0f, false}, {150.0f, 46.0f, false}};
    for (const auto& c : cases) {
        for (const int side : {0, 1}) {
            Scene k, f;
            k.leftBlades = f.leftBlades = true;  // the katana in the left hand too (dual_wield left)
            k.Lay(w::kKatanaObject, side, c.distance, c.offDeg);
            k.hand[side][w::kKatanaObject].recent = c.recent;
            f.Lay(e, side, c.distance, c.offDeg);
            f.hand[side][e].recent = c.recent;
            w::PullItem ki[w::kMostItems], fi[w::kMostItems];
            const w::PullVerdict kv = k.Pull(t, side, ki);
            const w::PullVerdict fv = f.Pull(t, side, fi);
            char name[96];
            std::snprintf(name, sizeof(name), "lent: as the katana at %.0f cm %.0f deg%s (%s hand)", c.distance,
                          c.offDeg, c.recent ? " just after a claim" : "", side == 0 ? "left" : "right");
            Check(name, kv.why[w::kKatanaObject] == fv.why[e] &&
                            (kv.target == w::kKatanaObject) == (fv.target == e));
        }
    }
    {
        // Bout 239, 17:41:49.365: 79 cm, 42 deg off: taken; 78 cm and a wider point: as the katana.
        Scene s;
        s.Lay(e, 0, 79.0f, 42.0f);
        w::PullItem items[w::kMostItems];
        const w::PullVerdict v = s.Pull(t, 0, items);
        Check("lent: the left hand pulls it at 79 cm, 42 deg", v.target == e);
        char line[640];
        w::Describe(items, t.count, v, line, sizeof(line));
        Check("lent: the one pull line names it", std::strstr(line, "-> an enemy's saber (79 cm, 42 deg off;") != nullptr);
        w::PullGate busy;
        busy.busy = true;
        Check("lent: a busy hand pulls nothing", s.Pull(t, 0, items, busy).why[e] == w::Why::HandBusy);
        // Its score against the katana's: the one pointed at more nearly wins, no fixed order.
        s.Lay(w::kKatanaObject, 0, 120.0f, 10.0f);
        s.leftBlades = true;
        Check("lent: the katana pointed at more nearly wins", s.Pull(t, 0, items).target == w::kKatanaObject);
        s.hand[0][w::kKatanaObject].aim = Cos(44.0f);
        Check("lent: pointed at it, it beats the katana", s.Pull(t, 0, items).target == e);
    }
    {
        // Both hands at once: never both on it.
        Scene s;
        s.Lay(e, 0, 80.0f, 20.0f);
        s.Lay(e, 1, 80.0f, 10.0f);
        w::PullItem items[2][w::kMostItems];
        w::BuildItems(t, s.tunings, s.objects, s.hand[0], 0, false, items[0]);
        w::BuildItems(t, s.tunings, s.objects, s.hand[1], 1, false, items[1]);
        const w::PullGate gates[2];
        w::PullVerdict v[2];
        w::ChooseBoth(items, t.count, gates, v);
        Check("lent: ChooseBoth: the better hand keeps it", v[1].target == e && v[0].target != e &&
                                                                v[0].why[e] == w::Why::OtherHand);
    }
    Check("lent: its claim beats the holster at his hip", w::ClaimBeatsHolster(t, e, 15.0f) &&
                                                              !w::ClaimBeatsHolster(t, e, 3.0f));
    Check("lent: not the katana's or the tanto's update's",
          !w::ClaimFor(t, e, w::Drive::Tanto) && !w::ClaimFor(t, e, w::Drive::Katana) &&
              w::ClaimFor(t, e, w::Drive::Other));
}

// The hand measures a lent thing as the katana: the handle's distance, the aim at the whole.
void TestMeasureLoose() {
    const float wrist[3] = {0.0f, 0.0f, 0.0f};
    const float hf[3] = {60.0f, -10.0f, 0.0f}, ht[3] = {60.0f, 10.0f, 0.0f};
    const float wf[3] = {60.0f, -14.0f, 0.0f}, wt[3] = {60.0f, 77.0f, 0.0f};
    const float l = std::sqrt(60.0f * 60.0f + 70.0f * 70.0f);
    const float way[3] = {60.0f / l, 70.0f / l, 0.0f};  // at its blade, 49 deg off its handle
    float distance = 0.0f, aim = 0.0f, oldAim = 0.0f, oldDistance = 0.0f;
    w::MeasureLoose(wrist, way, hf, ht, wf, wt, &distance, &aim);
    w::Measure(wrist, way, hf, ht, &oldDistance, &oldAim);
    Check("measure: the distance is the handle's", std::fabs(distance - 60.0f) < 0.01f &&
                                                       std::fabs(oldDistance - distance) < 0.01f);
    Check("measure: pointed at its blade: within a degree or two", aim > Cos(2.0f));
    Check("measure: (the handle alone was over the cone: bout 239's refusals)", oldAim < Cos(45.0f));
    w::MeasureLoose(wrist, nullptr, hf, ht, wf, wt, &distance, &aim);
    Check("measure: no pointing way: aim not known", aim < -1.0f);
    const float away[3] = {-1.0f, 0.0f, 0.0f};
    w::MeasureLoose(wrist, away, hf, ht, wf, wt, &distance, &aim);
    Check("measure: pointing away: wide", aim < 0.0f);
}

}  // namespace

int main() {
    TestTable();
    TestScabbardsPullLikeBlades();
    TestKeptBehaviours();
    TestClaims();
    TestThirdScabbard();
    TestLentWeapons();
    TestMeasureLoose();
    std::printf("weapon_objects_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
