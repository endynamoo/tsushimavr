// Offline checks for young Jin's rig (src/game/HeroRig.h) and the game's stopped time in play
// (src/xr/FreezePrompt.h). docs/FLASHBACK.md.
//
//   build\bin\hero_rig_selftest.exe

#include <cmath>
#include <cstdio>

#include "game/HeroRig.h"
#include "xr/FreezePrompt.h"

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

// A standing child's chain: the spine up from the hips, the neck, the skull and the head.
void Child(float chain[herorig::kChain][3]) {
    for (uint32_t joint = 0; joint < herorig::kChain; ++joint) {
        chain[joint][0] = 2.0f;
        chain[joint][1] = 0.0f;
        chain[joint][2] = joint < 3 ? 0.0f : 75.0f + 3.5f * static_cast<float>(joint - 3);
    }
    chain[17][2] = 128.0f;  // the skull, a little under the head joint
    chain[18][2] = 131.0f;  // the head
}

void RigChecks() {
    float chain[herorig::kChain][3];
    Child(chain);
    Check("the grown rig is the grown rig, whatever was read",
          herorig::Check(herorig::kGrownJoints, nullptr) == herorig::Verdict::Grown);
    Check("a child's rig with a head at 18",
          herorig::Check(420, chain) == herorig::Verdict::Head);
    Check("a bigger rig too", herorig::Check(700, chain) == herorig::Verdict::Head);
    Check("too few joints", herorig::Check(18, chain) == herorig::Verdict::TooFew);
    Check("absurdly many", herorig::Check(5000, chain) == herorig::Verdict::TooFew);
    Check("not read", herorig::Check(420, nullptr) == herorig::Verdict::Unread);

    Child(chain);
    chain[5][1] = NAN;
    Check("a joint that is not a number", herorig::Check(420, chain) == herorig::Verdict::Unread);

    Child(chain);
    chain[18][2] = 40.0f;  // a knee, say
    Check("joint 18 too low", herorig::Check(420, chain) == herorig::Verdict::NotAHead);

    Child(chain);
    chain[18][2] = 260.0f;
    Check("joint 18 too high", herorig::Check(420, chain) == herorig::Verdict::NotAHead);

    Child(chain);
    chain[18][0] = 90.0f;  // a hand held out
    Check("joint 18 far from over the hips",
          herorig::Check(420, chain) == herorig::Verdict::NotAHead);

    Child(chain);
    chain[12][2] = 170.0f;  // something of the chain well over joint 18
    Check("joint 18 not at the top of the chain",
          herorig::Check(420, chain) == herorig::Verdict::NotAHead);

    Child(chain);
    for (uint32_t joint = 0; joint < herorig::kChain; ++joint) {
        chain[joint][2] -= 40.0f;  // crouched: everything lower
    }
    chain[18][2] = 91.0f;
    Check("a crouched child still has a head",
          herorig::Check(420, chain) == herorig::Verdict::Head);
    Check("each verdict has a name",
          herorig::VerdictName(herorig::Verdict::NotAHead)[0] != '?' &&
              herorig::VerdictName(herorig::Verdict::Head)[0] != '?');
}

void FreezeChecks() {
    using freeze::Prompt;
    {
        Prompt prompt;
        freeze::Output out = prompt.Update(1.0f, true, 0.1f, 1000);
        Check("running time: nothing", !out.frozen && !out.pressX && !out.started);
        out = prompt.Update(0.0f, true, 0.1f, 2000);
        Check("stopped, not yet settled", !out.frozen && !out.started);
        out = prompt.Update(0.0f, true, 0.1f, 2000 + freeze::kSettleMs);
        Check("stopped and settled: frozen", out.frozen && out.started && !out.pressX);
        out = prompt.Update(0.0f, true, 0.2f, 2600);
        Check("started only once", out.frozen && !out.started);
        out = prompt.Update(0.0f, true, 2.0f, 2700);
        Check("a swing presses X", out.pressX && out.swung);
        out = prompt.Update(0.0f, true, 2.5f, 2750);
        Check("X held, the same swing does not count twice", out.pressX && !out.swung);
        out = prompt.Update(0.0f, true, 2.5f, 2700 + freeze::kPressMs);
        Check("X let go after its time", !out.pressX);
        out = prompt.Update(0.0f, true, 2.5f, 3000);
        Check("still fast: no second press", !out.pressX && !out.swung);
        out = prompt.Update(0.0f, true, 0.2f, 3100);
        Check("slowed: armed again", !out.pressX);
        out = prompt.Update(0.0f, true, 1.8f, 3200);
        Check("a second swing", out.pressX && out.swung);
        out = prompt.Update(1.0f, true, 1.8f, 3300);
        Check("time runs again: nothing, no X", !out.frozen && !out.pressX);
    }
    {
        Prompt prompt;
        prompt.Update(0.0f, false, 0.1f, 1000);
        const freeze::Output out = prompt.Update(0.0f, false, 2.0f, 5000);
        Check("a menu (no play): never frozen", !out.frozen && !out.pressX);
    }
    {
        Prompt prompt;
        prompt.Update(0.0f, true, 2.0f, 1000);
        freeze::Output out = prompt.Update(0.0f, true, 2.0f, 1000 + freeze::kSettleMs);
        Check("a swing under way when it stopped does not count", out.frozen && !out.pressX);
        out = prompt.Update(0.0f, true, 0.1f, 1700);
        out = prompt.Update(0.0f, true, 2.0f, 1800);
        Check("after slowing it does", out.pressX);
    }
    {
        Prompt prompt;
        prompt.Update(NAN, true, 2.0f, 1000);
        const freeze::Output out = prompt.Update(NAN, true, 2.0f, 9000);
        Check("an unknown time scale: nothing", !out.frozen);
    }
    {
        Prompt prompt;
        prompt.Update(0.0f, true, NAN, 1000);
        freeze::Output out = prompt.Update(0.0f, true, NAN, 2000);
        Check("frozen without a tracked hand", out.frozen && !out.pressX);
        out = prompt.Update(0.0f, true, 0.1f, 2100);
        out = prompt.Update(0.0f, true, 2.0f, 2200);
        Check("the hand back: a swing still presses", out.pressX);
    }
    {
        Prompt prompt;
        prompt.Update(0.0f, true, 0.1f, 1000);
        prompt.Update(0.0f, true, 0.1f, 2000);
        prompt.Update(1.0f, true, 0.1f, 2100);
        const freeze::Output out = prompt.Update(0.0f, true, 0.1f, 2200);
        Check("a new stop settles again", !out.frozen);
    }
    const float a[3] = {0.0f, 0.0f, 0.0f}, b[3] = {0.03f, 0.04f, 0.0f};
    Check("speed", std::fabs(freeze::Speed(a, b, 50) - 1.0f) < 1.0e-4f);
    Check("speed with no time", std::isnan(freeze::Speed(a, b, 0)));
}

}  // namespace

int main() {
    RigChecks();
    FreezeChecks();
    std::printf("hero_rig_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
