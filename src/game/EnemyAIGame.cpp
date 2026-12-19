#include "game/EnemyAIGame.h"

#include "debug/DebugTools.h"

namespace tsv::enemyai {

int TargetsNear(Target* out, int most, float radius, bool animals, Counted* counted) {
    Counted local;
    Counted& k = counted ? *counted : local;
    k = Counted{};
    if (!out || most <= 0) return 0;
    constexpr int kMost = 48;
    debugtools::NearFoe people[kMost];
    const int np = debugtools::AllFoesNear(people, most < kMost ? most : kMost, radius, nullptr);
    int n = 0;
    for (int i = 0; i < np && n < most; ++i) {
        Target& t = out[n++];
        t = Target{};
        t.who = people[i].who;
        t.dx = people[i].dx;
        t.dy = people[i].dy;
        t.dz = people[i].dz;
        t.archetype = people[i].archetype;
        t.is = Classify(t.archetype, animal::Class::Step);
        // AllFoes.h Judge has already judged him a living hostile person.
        t.tier = Tier::First;
        t.aimCm = AimHeightCm(t.is, t.archetype);
        t.aware = people[i].aware;
        ++k.people;
    }
    if (!animals) return n;
    debugtools::NearBeast beasts[kMost];
    const int nb = debugtools::BeastsNear(beasts, kMost, radius, nullptr);
    for (int i = 0; i < nb; ++i) {
        const debugtools::NearBeast& b = beasts[i];
        const Who who = Classify(b.archetype, b.horseClass ? animal::Class::Horse : animal::Class::Step);
        const bool alive = b.health > 0.0f && b.life != 2 && b.life != 3;
        const Tier tier = ThrownTier(who, alive, b.heroHorse || b.ridden);
        if (tier == Tier::Never || n >= most) {
            ++k.left;
            continue;
        }
        Target& t = out[n++];
        t = Target{};
        t.who = b.who;
        t.dx = b.dx;
        t.dy = b.dy;
        t.dz = b.dz;
        t.archetype = b.archetype;
        t.is = who;
        t.tier = tier;
        t.aimCm = AimHeightCm(who, b.archetype);
        t.aware = false;
        ++k.animals;
    }
    return n;
}

}  // namespace tsv::enemyai
