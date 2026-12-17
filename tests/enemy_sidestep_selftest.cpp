// Offline checks for enemy sidesteps against VR swings, the pure part (src/game/EnemySidestep.h):
// who steps (alive, not attacking, not in a reaction, Jin in front, cooldown, chance), which
// way (away from the blade's path, never toward Jin), and how long his AI's other requests
// wait while the dodge runs.
//
//   build\bin\enemy_sidestep_selftest.exe

#include <cmath>
#include <cstdio>
#include <string_view>

#include "game/EnemySidestep.h"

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

bool Near(float a, float b, float tolerance = 1e-3f) { return std::fabs(a - b) <= tolerance; }

// An enemy at (300, 0) facing Jin at the origin.
sidestep::Foe Facing() {
    sidestep::Foe f;
    f.front[0] = -1.0f;
    f.front[1] = 0.0f;
    f.toJin[0] = -300.0f;
    f.toJin[1] = 0.0f;
    return f;
}

void TestGate() {
    using sidestep::Decide;
    using sidestep::Gate;
    const sidestep::Foe idle = Facing();
    Check("gate: idle, facing, no cooldown, roll under the chance: goes",
          Decide(idle, 100000, 1200, 0.2f, 0.6f) == Gate::Go);
    Check("gate: chance 1 always goes", Decide(idle, 100000, 1200, 0.999f, 1.0f) == Gate::Go);
    Check("gate: chance 0 never goes", Decide(idle, 100000, 1200, 0.0f, 0.0f) == Gate::Chance);
    Check("gate: roll over the chance", Decide(idle, 100000, 1200, 0.7f, 0.6f) == Gate::Chance);
    Check("gate: cooldown", Decide(idle, 1199, 1200, 0.0f, 1.0f) == Gate::Cooldown);
    Check("gate: cooldown just over", Decide(idle, 1200, 1200, 0.0f, 1.0f) == Gate::Go);
    sidestep::Foe f = idle;
    f.moveState = 2;
    Check("gate: attacking", Decide(f, 100000, 0, 0.0f, 1.0f) == Gate::Attacking);
    f = idle;
    f.pairState = 1;
    Check("gate: in a reaction (staggered, blocking)", Decide(f, 100000, 0, 0.0f, 1.0f) == Gate::Reacting);
    f = idle;
    f.dead = 2;
    Check("gate: dead first", Decide(f, 0, 1200, 0.9f, 0.0f) == Gate::Dead);
    f = idle;
    f.front[0] = 1.0f;  // his back to Jin
    Check("gate: Jin behind him", Decide(f, 100000, 0, 0.0f, 1.0f) == Gate::Behind);
    f.front[0] = 0.0f;
    f.front[1] = 1.0f;  // Jin at 90 degrees: he still sees him
    Check("gate: Jin at his side: sees", Decide(f, 100000, 0, 0.0f, 1.0f) == Gate::Go);
    f.front[0] = 0.5f;
    f.front[1] = 0.866f;  // Jin at 120 degrees
    Check("gate: Jin at 120 degrees: behind", Decide(f, 100000, 0, 0.0f, 1.0f) == Gate::Behind);
    f = idle;
    f.toJin[0] = 0.0f;  // on top of him
    Check("gate: no distance: sees", Decide(f, 100000, 0, 0.0f, 1.0f) == Gate::Go);
    f = idle;
    f.front[0] = 0.0f;  // no front read
    Check("gate: no front: sees", Decide(f, 100000, 0, 0.0f, 1.0f) == Gate::Go);
    f.front[0] = NAN;
    Check("gate: a NaN front: sees", Decide(f, 100000, 0, 0.0f, 1.0f) == Gate::Go);
    Check("gate: NaN roll never goes", Decide(idle, 100000, 0, NAN, 1.0f) == Gate::Chance);
    for (int g = 0; g <= static_cast<int>(Gate::Chance); ++g) {
        Check("gate: every reason has words", sidestep::GateText(static_cast<Gate>(g))[0] != '?');
    }
}

void TestAway() {
    using sidestep::Away;
    const float jin[2] = {0.0f, 0.0f};
    const float him[2] = {300.0f, 0.0f};
    float out[2] = {};

    // A thrust straight at him: in the path, so aside, with some of "back" in it.
    {
        const float tip[2] = {80.0f, 0.0f};
        const float v[2] = {800.0f, 0.0f};
        Check("away: thrust", Away(tip, v, him, jin, true, out));
        Check("away: thrust: unit", Near(out[0] * out[0] + out[1] * out[1], 1.0f));
        Check("away: thrust: aside to the left", out[1] > 0.8f);
        Check("away: thrust: a little back", out[0] > 0.1f);
        float right[2] = {};
        Away(tip, v, him, jin, false, right);
        Check("away: thrust: the other side when asked", right[1] < -0.8f && Near(right[0], out[0]));
    }
    // A cut sweeping sideways in front of him (the tip passes between Jin and him): back.
    {
        const float tip[2] = {150.0f, -100.0f};
        const float v[2] = {0.0f, 900.0f};
        Check("away: sweep", Away(tip, v, him, jin, true, out));
        Check("away: sweep: mostly back", out[0] > 0.95f);
    }
    // A thrust passing to his left (the tip's line at y = 60): he steps right, away from it.
    {
        const float tip[2] = {100.0f, 60.0f};
        const float v[2] = {700.0f, 0.0f};
        Check("away: thrust beside him", Away(tip, v, him, jin, true, out));
        Check("away: thrust beside him: away from its line", out[1] < -0.8f);
    }
    // The tip barely moves: straight back.
    {
        const float tip[2] = {100.0f, 0.0f};
        const float v[2] = {10.0f, 5.0f};
        Check("away: slow tip", Away(tip, v, him, jin, true, out));
        Check("away: slow tip: back", Near(out[0], 1.0f) && Near(out[1], 0.0f));
    }
    // A cut whose path would send him toward Jin (the tip moving away from Jin on his far
    // side): never toward Jin.
    {
        const float tip[2] = {400.0f, -50.0f};
        const float v[2] = {0.0f, 900.0f};
        Check("away: cut behind him", Away(tip, v, him, jin, true, out));
        Check("away: cut behind him: not toward Jin", out[0] >= -1e-3f);
        Check("away: cut behind him: unit", Near(out[0] * out[0] + out[1] * out[1], 1.0f));
    }
    // Every direction of the tip: unit, finite, never toward Jin.
    {
        bool ok = true;
        for (int a = 0; a < 360; a += 7) {
            for (int t = 0; t < 4; ++t) {
                const float r = static_cast<float>(a) * 0.0174533f;
                const float v[2] = {600.0f * std::cos(r), 600.0f * std::sin(r)};
                const float tip[2] = {100.0f + 60.0f * t, -40.0f + 30.0f * t};
                if (!Away(tip, v, him, jin, (a & 1) != 0, out) || !std::isfinite(out[0]) ||
                    !std::isfinite(out[1]) || !Near(out[0] * out[0] + out[1] * out[1], 1.0f, 1e-2f) ||
                    out[0] < -1e-3f) {
                    ok = false;
                }
            }
        }
        Check("away: every swing: a unit way, never toward Jin", ok);
    }
    // Nothing to tell: on top of Jin and a still tip.
    {
        const float tip[2] = {0.0f, 0.0f};
        const float v[2] = {0.0f, 0.0f};
        Check("away: nothing to tell", !Away(tip, v, jin, jin, true, out));
        const float nan[2] = {NAN, 0.0f};
        Check("away: NaN velocity", !Away(tip, nan, him, jin, true, out));
    }
    // On top of Jin but the tip moves: aside from its path.
    {
        const float tip[2] = {-50.0f, 0.0f};
        const float v[2] = {500.0f, 0.0f};
        Check("away: on Jin, a moving tip", Away(tip, v, jin, jin, true, out) && Near(out[1], 1.0f));
    }
}

void TestWords() {
    const float jin[2] = {0.0f, 0.0f};
    const float him[2] = {300.0f, 0.0f};
    const float back[2] = {1.0f, 0.0f};
    const float left[2] = {0.0f, 1.0f};
    const float right[2] = {0.0f, -1.0f};
    const float diagonal[2] = {0.7071f, 0.7071f};
    Check("degrees: back is 0", Near(sidestep::DegreesFromBack(back, him, jin), 0.0f, 0.1f));
    Check("degrees: left is +90", Near(sidestep::DegreesFromBack(left, him, jin), 90.0f, 0.1f));
    Check("degrees: right is -90", Near(sidestep::DegreesFromBack(right, him, jin), -90.0f, 0.1f));
    Check("words: back", std::string_view(sidestep::Words(0.0f)) == "back");
    Check("words: diagonal",
          std::string_view(sidestep::Words(sidestep::DegreesFromBack(diagonal, him, jin))) ==
              "back and aside");
    Check("words: aside", std::string_view(sidestep::Words(-90.0f)) == "aside");
}

void TestHold() {
    using sidestep::Hold;
    using sidestep::kHoldMs;
    Check("hold: his AI waits while the dodge runs", Hold(0x5000, 0x5000, false, 15));
    Check("hold: the dodge's own request goes through", !Hold(0x5000, 0x5000, true, 15));
    Check("hold: the dodge ended: through", !Hold(0x5000, 0x6000, false, 15));
    Check("hold: the dodge ended, slot empty: through", !Hold(0x5000, 0, false, 15));
    Check("hold: not past kHoldMs", !Hold(0x5000, 0x5000, false, kHoldMs));
    Check("hold: just before kHoldMs", Hold(0x5000, 0x5000, false, kHoldMs - 1));
    Check("hold: no dodge: through", !Hold(0, 0, false, 0));
    Check("hold: a request whose action its caller sets up never waits (the archer's crash, bout 371)",
          !Hold(0x5000, 0x5000, false, 15, true) && !Hold(0x5000, 0x5000, false, 800, true));

    static sidestep::Holds holds;
    Check("holds: empty", holds.Count() == 0 && !holds.Find(0x100));
    Check("holds: no controller", !holds.Add(0, 1, 2, 3, 0));
    Check("holds: no action", !holds.Add(0x100, 1, 0, 3, 0));
    auto* a = holds.Add(0x100, 0x1, 0x5000, 0x7000, 10);
    Check("holds: add", a && holds.Count() == 1 && holds.Find(0x100) == a);
    Check("holds: fields", a->person == 0x1 && a->action == 0x5000 && a->movement == 0x7000 &&
                               a->since == 10 && a->held == 0);
    a->held = 3;
    auto* again = holds.Add(0x100, 0x1, 0x5100, 0x7000, 20);
    Check("holds: a new dodge replaces his old one",
          again == a && holds.Count() == 1 && a->action == 0x5100 && a->held == 0);
    for (uintptr_t i = 1; i < sidestep::Holds::kMost; ++i) {
        holds.Add(0x100 + i * 0x10, i, 0x5000 + i, 0x7000, 100 + i);
    }
    Check("holds: full", holds.Count() == sidestep::Holds::kMost);
    auto* newest = holds.Add(0x9000, 0x99, 0x9900, 0x7000, 1000);
    Check("holds: full: the oldest goes",
          newest && holds.Count() == sidestep::Holds::kMost && !holds.Find(0x100) && holds.Find(0x9000));
    holds.Remove(holds.Find(0x9000));
    Check("holds: remove", holds.Count() == sidestep::Holds::kMost - 1 && !holds.Find(0x9000));
    holds.Remove(nullptr);
    Check("holds: remove nothing", holds.Count() == sidestep::Holds::kMost - 1);
}

}  // namespace

int main() {
    TestGate();
    TestAway();
    TestWords();
    TestHold();
    std::printf("enemy_sidestep_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
