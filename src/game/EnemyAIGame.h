#pragma once

// EnemyAI's game side (docs/ENEMY-AI.md): the list of what a thrown or shot thing may take near
// Jin, each one classified once (EnemyAI.h). The pure rules are EnemyAI.h and EnemyAITargets.h.

#include <cstdint>

#include "game/EnemyAI.h"

namespace tsv::enemyai {

struct Target {
    uintptr_t who = 0;
    float dx = 0.0f, dy = 0.0f, dz = 0.0f;  // his feet from Jin's, cm
    int32_t archetype = -1;
    Who is;                  // his kind, Oni, rank
    Tier tier = Tier::Never;
    float aimCm = kPersonChestCm;  // his chest above his feet
    bool aware = true;       // a person in the census (he fights Jin); animals: false
};

struct Counted {
    int people = 0;    // living hostile people (AllFoesNear)
    int animals = 0;   // animals listed (any tier but Never)
    int left = 0;      // animals and horses left out (Never: Jin's horse, a horse, an ox, dead)
};

// The living hostile people (AllFoesNear) and, with `animals`, the animals (debugtools
// BeastsNear) within `radius` cm of Jin on the flat. Only those of tier First or Last, at most
// `most`, people first. Any thread.
int TargetsNear(Target* out, int most, float radius, bool animals, Counted* counted);

}  // namespace tsv::enemyai
