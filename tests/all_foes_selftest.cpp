// Offline checks for every enemy near Jin, aware of him or not (src/debug/AllFoes.h): the set of
// the world's characters, who counts as a foe (hostile, living, near), in front, a dash's
// height; and one stab, one body (src/game/SecondTarget.h).
//
//   build\bin\all_foes_selftest.exe

#include <cmath>
#include <cstdio>
#include <string_view>

#include "debug/AllFoes.h"
#include "game/AnimalKind.h"
#include "game/SecondTarget.h"

using namespace tsv;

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

void TestRegistry() {
    static allfoes::Registry r;  // large: not on the stack
    Check("registry: empty", r.count() == 0);
    Check("registry: 0 is never added", !r.Add(0) && r.count() == 0);
    Check("registry: add", r.Add(0x1000) && r.count() == 1);
    Check("registry: twice is once", r.Add(0x1000) && r.count() == 1);
    r.Add(0x2000);
    r.Add(0x3000);
    uintptr_t out[8] = {};
    Check("registry: snapshot", r.Snapshot(out, 8) == 3);
    Check("registry: snapshot at most", r.Snapshot(out, 2) == 2);
    Check("registry: remove", r.Remove(0x2000) && r.count() == 2);
    Check("registry: remove again: not there", !r.Remove(0x2000) && r.count() == 2);
    Check("registry: remove one never added", !r.Remove(0x9000));
    Check("registry: has", r.Has(0x1000) && r.Has(0x3000) && !r.Has(0x2000) && !r.Has(0));
    const int n = r.Snapshot(out, 8);
    bool has1 = false, has2 = false, has3 = false;
    for (int i = 0; i < n; ++i) {
        has1 = has1 || out[i] == 0x1000;
        has2 = has2 || out[i] == 0x2000;
        has3 = has3 || out[i] == 0x3000;
    }
    Check("registry: the removed one is gone, the others stay", n == 2 && has1 && !has2 && has3);
    // The freed slot is used again.
    Check("registry: a freed slot is used again", r.Add(0x4000) && r.count() == 3);
    // Full.
    static allfoes::Registry full;
    for (int i = 1; i <= allfoes::Registry::kSize; ++i) {
        full.Add(static_cast<uintptr_t>(i) * 0x100);
    }
    Check("registry: full", full.count() == allfoes::Registry::kSize && full.missed() == 0);
    Check("registry: no room: not added, counted", !full.Add(0xDEAD0000) && full.missed() == 1);
    full.Remove(0x100);
    Check("registry: room again after a removal", full.Add(0xDEAD0000));
}

allfoes::Candidate Archer(float dx, float dy) {
    allfoes::Candidate c;
    c.person = true;
    c.archetype = 3;  // Archer
    c.archetypeFlags = animal::Flags(3);
    c.health = 40.0f;
    c.life = 0;
    c.side = 2;
    c.dx = dx;
    c.dy = dy;
    return c;
}

void TestJudge() {
    using allfoes::Verdict;
    const float r = allfoes::kDefaultRadius;
    allfoes::Candidate c = Archer(800.0f, 0.0f);
    Check("judge: an unaware archer of side 2 is a foe", allfoes::Judge(c, r) == Verdict::Foe);
    c.life = -9;
    Check("judge: life not read, health left: a foe", allfoes::Judge(c, r) == Verdict::Foe);
    c = Archer(800.0f, 0.0f);
    c.person = false;
    Check("judge: not a CStep: no", allfoes::Judge(c, r) == Verdict::NotPerson);
    // Living.
    c = Archer(800.0f, 0.0f);
    c.health = 0.0f;
    Check("judge: no health: dead", allfoes::Judge(c, r) == Verdict::Dead);
    c.health = NAN;
    Check("judge: health not a number: dead", allfoes::Judge(c, r) == Verdict::Dead);
    c = Archer(800.0f, 0.0f);
    c.life = 3;
    Check("judge: life 3: dead", allfoes::Judge(c, r) == Verdict::Dead);
    c.life = 2;
    Check("judge: life 2: downed", allfoes::Judge(c, r) == Verdict::Downed);
    // Kinds.
    c = Archer(800.0f, 0.0f);
    c.archetype = 4;  // Dog
    c.archetypeFlags = animal::Flags(4);
    Check("judge: a dog: an animal", allfoes::Judge(c, r) == Verdict::Animal);
    c.archetype = 14;  // PedMale
    c.archetypeFlags = animal::Flags(14);
    Check("judge: a villager", allfoes::Judge(c, r) == Verdict::Villager);
    c.archetype = 15;
    c.archetypeFlags = animal::Flags(15);
    Check("judge: a villager (female)", allfoes::Judge(c, r) == Verdict::Villager);
    c.archetype = 12;
    c.archetypeFlags = animal::Flags(12);
    Check("judge: the Hero archetype", allfoes::Judge(c, r) == Verdict::Hero);
    c.archetype = 10;  // Brute
    c.archetypeFlags = animal::Flags(10);
    Check("judge: a brute", allfoes::Judge(c, r) == Verdict::Foe);
    c.archetype = 13;  // Samurai: hostile only by side
    c.archetypeFlags = animal::Flags(13);
    c.side = 1;
    Check("judge: a samurai of side 1 (Jin's, by default): not hostile", allfoes::Judge(c, r) == Verdict::NotHostile);
    c.archetype = 200;  // not in the table
    c.archetypeFlags = animal::Flags(200);
    c.side = 2;
    Check("judge: an unknown archetype of the hostile side: a foe", allfoes::Judge(c, r) == Verdict::Foe);
    // Only villagers carry the ped flag, only animals the animal flag.
    int peds = 0, animals = 0;
    for (int a = 0; a < animal::kArchetypes; ++a) {
        peds += (animal::Flags(a) & allfoes::kPedFlag) ? 1 : 0;
        animals += (animal::Flags(a) & allfoes::kAnimalFlag) ? 1 : 0;
        if ((animal::Flags(a) & allfoes::kAnimalFlag) && !animal::IsAnimal(a)) {
            Check("judge: the animal flag is only on animals", false);
        }
    }
    Check("judge: two villager archetypes", peds == 2);
    Check("judge: the animal flag on the animals", animals > 10);
    // Hostile: the side.
    c = Archer(800.0f, 0.0f);
    c.side = 1;
    Check("judge: side 1, nothing learned: not hostile", allfoes::Judge(c, r) == Verdict::NotHostile);
    c.hostileSide = 1;
    Check("judge: side 1 learned as the enemies': a foe", allfoes::Judge(c, r) == Verdict::Foe);
    c.side = 2;
    Check("judge: side 2 when side 1 is the enemies': not hostile", allfoes::Judge(c, r) == Verdict::NotHostile);
    c.inRoster = true;
    Check("judge: in the census (he fights Jin): a foe whatever the side", allfoes::Judge(c, r) == Verdict::Foe);
    c.ally = true;
    Check("judge: an ally never", allfoes::Judge(c, r) == Verdict::Ally);
    c = Archer(800.0f, 0.0f);
    c.side = -1;
    Check("judge: side not read, not in the census: not hostile", allfoes::Judge(c, r) == Verdict::NotHostile);
    c.side = 0;
    Check("judge: no team: not hostile", allfoes::Judge(c, r) == Verdict::NotHostile);
    Check("judge: the default hostile side is 2", allfoes::HostileSide(0) == 2 && allfoes::HostileSide(1) == 1 &&
                                                       allfoes::HostileSide(7) == 2);
    // Distance.
    c = Archer(1999.0f, 0.0f);
    Check("judge: 19.99 m: near", allfoes::Judge(c, r) == Verdict::Foe);
    c = Archer(1500.0f, 1500.0f);
    Check("judge: 21 m on the flat: too far", allfoes::Judge(c, r) == Verdict::Far);
    c = Archer(300.0f, 0.0f);
    c.dz = 5000.0f;
    Check("judge: far above is still near on the flat (listed)", allfoes::Judge(c, r) == Verdict::Foe);
    c = Archer(NAN, 0.0f);
    Check("judge: no place: too far", allfoes::Judge(c, r) == Verdict::Far);
    c = Archer(0.0f, 0.0f);
    Check("judge: on Jin: near", allfoes::Judge(c, r) == Verdict::Foe);
    c = Archer(900.0f, 0.0f);
    Check("judge: a smaller radius", allfoes::Judge(c, 800.0f) == Verdict::Far);
    Check("judge: every verdict has a name", std::string_view(allfoes::VerdictName(Verdict::Far)).size() > 0);
}

void TestCone() {
    const float east = 0.0f, north = 1.5707964f;
    Check("cone: straight ahead", allfoes::InFront(500.0f, 0.0f, east, 0.7071f));
    Check("cone: behind: no", !allfoes::InFront(-500.0f, 0.0f, east, 0.0f));
    Check("cone: 30 degrees off, a 45 degree cone", allfoes::InFront(500.0f, 288.0f, east, 0.7071f));
    Check("cone: 60 degrees off, a 45 degree cone: no", !allfoes::InFront(500.0f, 866.0f, east, 0.7071f));
    Check("cone: 89 degrees, the +-90 cone", allfoes::InFront(10.0f, 500.0f, east, 0.0f));
    Check("cone: a heading north", allfoes::InFront(0.0f, 500.0f, north, 0.7071f) &&
                                        !allfoes::InFront(500.0f, 0.0f, north, 0.7071f));
    Check("cone: on Jin counts", allfoes::InFront(0.0f, 0.5f, east, 0.9f));
    Check("cone: no place: no", !allfoes::InFront(NAN, 0.0f, east, 0.0f));
    Check("dash height: level", allfoes::Dashable(0.0f));
    Check("dash height: a step up", allfoes::Dashable(120.0f) && allfoes::Dashable(-200.0f));
    Check("dash height: a tower's archer: no", !allfoes::Dashable(600.0f));
    Check("dash height: not known: no", !allfoes::Dashable(NAN));
}

void TestSecondTarget() {
    const float hilt[3] = {0.0f, 0.0f, 100.0f};
    const float tip[3] = {100.0f, 0.0f, 100.0f};
    const float onBlade[3] = {60.0f, 5.0f, 100.0f};
    const float pastTip[3] = {170.0f, 0.0f, 100.0f};
    Check("one body: on the blade is before the tip", realhit::PastTip(hilt, tip, onBlade) < 0.0f);
    Check("one body: 70 cm past the tip", std::fabs(realhit::PastTip(hilt, tip, pastTip) - 70.0f) < 0.01f);
    Check("one body: no blade: 0", realhit::PastTip(hilt, hilt, pastTip) == 0.0f);
    // The first person: anywhere in the reach.
    Check("one body: the first, by the reach", realhit::MayHitAnother(0, true, 80.0f));
    Check("one body: the first, a cut by the reach", realhit::MayHitAnother(0, false, 80.0f));
    // A stab: nobody after the first.
    Check("one body: a stab, a second by the reach: no", !realhit::MayHitAnother(1, true, 70.0f));
    Check("one body: a stab, a second on the blade: no", !realhit::MayHitAnother(1, true, -20.0f));
    // A cut: a second only by the blade itself.
    Check("one body: a cut, a second by the reach: no", !realhit::MayHitAnother(1, false, 70.0f));
    Check("one body: a cut, a second on the blade: yes (a real cleave)", realhit::MayHitAnother(1, false, -20.0f));
    Check("one body: a cut, just past the tip: yes", realhit::MayHitAnother(2, false, realhit::kOnBlade));
    Check("one body: a cut, not known: no", !realhit::MayHitAnother(1, false, NAN));
}

// Jin's allies from the same list (the horde's count, bout 160).
void TestAllies() {
    using allfoes::Verdict;
    const float r = 6000.0f;
    allfoes::Candidate samurai = Archer(500.0f, 0.0f);
    samurai.archetype = 13;  // Samurai
    samurai.archetypeFlags = animal::Flags(13);
    samurai.side = 1;
    Check("ally: a samurai of side 1 (enemies 2 by default)",
          allfoes::JudgeAlly(samurai, r) == Verdict::Foe);
    Check("ally: he is not a foe", allfoes::Judge(samurai, r) != Verdict::Foe);
    const allfoes::Candidate mongol = Archer(500.0f, 0.0f);
    Check("ally: a Mongol of side 2 is not", allfoes::JudgeAlly(mongol, r) == Verdict::NotHostile);
    allfoes::Candidate learned = samurai;
    learned.hostileSide = 1;  // learned: the enemies are side 1 here
    Check("ally: the learned side flips it", allfoes::JudgeAlly(learned, r) == Verdict::NotHostile);
    allfoes::Candidate unknown = samurai;
    unknown.side = -1;
    Check("ally: a side not read is no ally", allfoes::JudgeAlly(unknown, r) == Verdict::NotHostile);
    allfoes::Candidate dead = samurai;
    dead.health = 0.0f;
    Check("ally: dead", allfoes::JudgeAlly(dead, r) == Verdict::Dead);
    allfoes::Candidate far = samurai;
    far.dx = 7000.0f;
    Check("ally: far", allfoes::JudgeAlly(far, r) == Verdict::Far);
    allfoes::Candidate hero = samurai;
    hero.archetype = allfoes::kHeroArchetype;
    hero.archetypeFlags = animal::Flags(allfoes::kHeroArchetype);
    Check("ally: never Jin", allfoes::JudgeAlly(hero, r) == Verdict::Hero);
    Check("ally side: 1 and 2 only", allfoes::AllySide(1, 0) && !allfoes::AllySide(2, 0) &&
                                         !allfoes::AllySide(3, 0) && allfoes::AllySide(2, 1));
}

}  // namespace

int main() {
    TestRegistry();
    TestJudge();
    TestCone();
    TestSecondTarget();
    TestAllies();
    std::printf("all_foes: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
