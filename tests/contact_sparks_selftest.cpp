// Offline checks for the sparks where the blade meets solid things (ContactSparks.h). Run:
//   build\bin\contact_sparks_selftest.exe

#include <cmath>
#include <cstdio>
#include <initializer_list>
#include <limits>

#include "game/ContactSparks.h"
#include "game/NativeDrop.h"

using namespace tsv::contactsparks;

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

constexpr int kStone = 2, kMetal = 3, kWood = 7, kBody = 8, kGrass = 10, kWater = 6,
              kFabric = 13, kLeaves = 1, kUnspecified = 0;

void TestKinds() {
    Check("kinds: stone and metal are hard", KindOf(kStone) == Kind::Hard &&
                                                 KindOf(kMetal) == Kind::Hard);
    Check("kinds: wood", KindOf(kWood) == Kind::Wood);
    Check("kinds: the ground", KindOf(kGrass) == Kind::Ground && KindOf(9) == Kind::Ground);
    Check("kinds: none for water, bodies, cloth, leaves and what is not known",
          KindOf(kWater) == Kind::None && KindOf(kBody) == Kind::None &&
              KindOf(kFabric) == Kind::None && KindOf(kLeaves) == Kind::None &&
              KindOf(-1) == Kind::None && KindOf(21) == Kind::None && KindOf(99) == Kind::None);
    Check("kinds: unspecified still sparks", KindOf(kUnspecified) == Kind::Unknown &&
                                                 Strength(Kind::Unknown) > 0.0f);
    int named = 0;
    for (int s = 0; s < tsv::nativedrop::kSurfaceCount; ++s) {
        named += KindOf(s) != Kind::None ? 1 : 0;
        Check("kinds: a name for each", KindName(KindOf(s))[0] != '\0');
    }
    std::printf("kinds: %d of %d surface types spark\n", named, tsv::nativedrop::kSurfaceCount);
    Check("hard: metal, stone, wood stop hands without the flag",
          Hard(kMetal) && Hard(kStone) && Hard(kWood));
    Check("hard: not grass, cloth, water, bodies or unspecified",
          !Hard(kGrass) && !Hard(kFabric) && !Hard(kWater) && !Hard(kBody) &&
              !Hard(kUnspecified) && !Hard(-1));
    Check("armour: metal, not flesh or leather", Armour(kMetal) && !Armour(kBody) &&
                                                     !Armour(16) && !Armour(-1));
}

Touch At(float x, int surface, float impact, float slideY) {
    Touch t;
    t.on = true;
    t.at[0] = x;
    t.at[2] = 100.0f;
    t.out[0] = -1.0f;
    t.impact = impact;
    t.slide[1] = slideY;
    t.surface = surface;
    return t;
}

void TestStream() {
    constexpr float dt = 1.0f / 90.0f;
    // A fast touch: one burst at once, and a stronger one for a faster touch.
    Stream a, b;
    Made made;
    Check("touch: a burst at once", a.Update(At(50.0f, kStone, 400.0f, 0.0f), dt, &made) &&
                                        !made.scrape && made.tick > 0.0f);
    const float strong = made.burst.power;
    Check("touch: off the surface", made.burst.away[0] < 0.0f);
    b.Update(At(50.0f, kStone, 200.0f, 0.0f), dt, &made);
    Check("touch: slower is weaker", made.burst.power < strong && made.burst.power > 0.0f);
    Check("touch: wood is weaker than stone",
          Stream().Update(At(50.0f, kWood, 400.0f, 0.0f), dt, &made) &&
              made.burst.power < strong);
    Check("touch: tiny (bout 23)", made.burst.size < 1.0f);

    // Held still against it: nothing more.
    int more = 0;
    for (int i = 0; i < 90; ++i) {
        more += a.Update(At(50.0f, kStone, 400.0f, 0.0f), dt, &made) ? 1 : 0;
    }
    Check("touch: held still, no more", more == 0);

    // Bout 23: "1 spark per hit", "not simply from being in contact". A scrape for one
    // second after a hit: only the hit's burst.
    Stream s;
    int bursts = 0;
    for (int i = 0; i < 90; ++i) {
        Touch t = At(50.0f, kMetal, i == 0 ? 300.0f : 0.0f, 150.0f);
        t.at[1] = 150.0f * dt * static_cast<float>(i);  // it slides 150 cm
        bursts += s.Update(t, dt, &made) ? 1 : 0;
    }
    Check("scrape: one burst for the hit, none for the scrape", bursts == 1);

    // A gentle touch or a slow push (under a swing's speed), then a scrape: nothing.
    Stream g;
    Check("gentle: no burst", !g.Update(At(50.0f, kStone, 100.0f, 0.0f), dt, &made));
    int later = 0;
    for (int i = 0; i < 20; ++i) {
        later += g.Update(At(50.0f, kStone, 10.0f, 200.0f), dt, &made) ? 1 : 0;
    }
    Check("gentle: and no scrape stream", later == 0);

    // Not the ground (tree, wall and rock only).
    Check("ground: none", !Stream().Update(At(50.0f, kGrass, 500.0f, 0.0f), dt, &made));

    // Nothing from water, a body or what is not known.
    Stream n;
    int none = 0;
    for (const int surface : {kWater, kBody, -1, kFabric}) {
        none += n.Update(At(50.0f, surface, 500.0f, 300.0f), dt, &made) ? 1 : 0;
    }
    Check("none: water, bodies, cloth and what is not known", none == 0);

    // Off, and back on: a new touch.
    Stream o;
    o.Update(At(50.0f, kStone, 400.0f, 0.0f), dt, &made);
    Touch off;
    for (int i = 0; i < 12; ++i) {
        o.Update(off, dt, &made);
    }
    Check("again: a new touch after a moment off",
          o.Update(At(50.0f, kStone, 400.0f, 0.0f), dt, &made));
    // Elsewhere at once, still touching: the same hit, no more.
    Check("again: sliding elsewhere is not a new hit",
          !o.Update(At(90.0f, kStone, 400.0f, 0.0f), dt, &made));
    Check("again: each has its own seed", o.count() == 2);

    // Not a number.
    Stream bad;
    Touch nan = At(50.0f, kStone, 400.0f, 0.0f);
    nan.at[1] = std::numeric_limits<float>::quiet_NaN();
    Check("bad: no burst where it cannot be read", !bad.Update(nan, dt, &made));
    Check("bad: an odd step is no step",
          bad.Update(At(50.0f, kStone, 400.0f, 0.0f), std::numeric_limits<float>::quiet_NaN(),
                     &made) &&
              made.burst.power > 0.0f && made.burst.power <= 1.0f);
}

}  // namespace

int main() {
    TestKinds();
    TestStream();
    std::printf("contact_sparks: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
