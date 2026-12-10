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

// The ping-pong of 2026-12-10: an enemy's 650-joint job on a dead world's palette.
void FilterChecks() {
    using herorig::Use;
    {
        herorig::RigFilter f;
        bool flipped = false;
        uint64_t t = 1000;
        for (int i = 0; i < 400; ++i, t += 5) {
            bool changed = false;
            const Use use = f.Note(i % 2 ? 650 : herorig::kGrownJoints, t, true, &changed);
            flipped = flipped || changed;
            if (i % 2 && use != Use::Ignore) flipped = true;
        }
        Check("655 and 650 alternating: the grown Jin, never a flip",
              !flipped && f.state == Use::Grown);
        Check("the 650s were counted as ignored", f.ignored == 200);
    }
    {
        herorig::RigFilter f;
        bool foreign = false;
        uint64_t t = 1000;
        for (int i = 0; i < 400; ++i, t += 5) {
            foreign = foreign ||
                      f.Note(i % 2 ? herorig::kYoungJoints : herorig::kGrownJoints, t, true) ==
                          Use::Foreign;
        }
        Check("655 and young Jin's 634 in the same frames: the grown Jin wins",
              !foreign && f.state == Use::Grown);
    }
    {
        herorig::RigFilter f;
        uint64_t t = 1000;
        for (int i = 0; i < 50; ++i, t += 16) f.Note(herorig::kGrownJoints, t, true);
        t += 3000;  // the load into the flashback
        int firstForeign = -1;
        for (int i = 0; i < 100; ++i, t += 16) {
            if (f.Note(herorig::kYoungJoints, t, true) == Use::Foreign && firstForeign < 0) {
                firstForeign = i;
            }
        }
        Check("a real flashback (634 only) switches to young Jin", f.state == Use::Foreign);
        Check("only after a steady run", firstForeign == herorig::kForeignJobs - 1);
        bool changed = false;
        Check("the grown Jin back at once",
              f.Note(herorig::kGrownJoints, t, true, &changed) == Use::Grown && changed);
    }
    {
        herorig::RigFilter f;
        uint64_t t = 1000;
        for (int i = 0; i < 100; ++i, t += 16) f.Note(herorig::kYoungJoints, t, true);
        Check("young Jin from the first image (no grown Jin before) switches too",
              f.state == Use::Foreign);
    }
    {
        herorig::RigFilter f;
        uint64_t t = 1000;
        for (int i = 0; i < 100; ++i, t += 16) f.Note(herorig::kYoungJoints, t, false);
        Check("after the spirit start's stamp, no young Jin", f.state == Use::Grown);
    }
    {
        herorig::RigFilter f;
        uint64_t t = 1000;
        for (int i = 0; i < 100; ++i, t += 16) f.Note(650, t, true);
        Check("an enemy's rig alone is never Jin", f.state == Use::Grown);
    }
    {
        herorig::RigFilter f;
        uint64_t t = 1000;
        f.Note(herorig::kGrownJoints, t, true);
        t += 1000;
        for (int i = 0; i < herorig::kForeignJobs - 1; ++i, t += 16) {
            f.Note(herorig::kYoungJoints, t, true);
        }
        f.Note(herorig::kGrownJoints, t, true);
        t += 1000;
        f.Note(herorig::kYoungJoints, t, true);
        Check("a grown Jin's job breaks the run", f.state == Use::Grown);
    }
}

void PaletteChecks() {
    using Change = herorig::PaletteRing::Change;
    herorig::PaletteRing ring;
    uint64_t t = 1000;
    int forgotten = -1;
    Check("the first palette: a new pawn", ring.Remember(0xA0, 0x1000, t) == Change::NewPawn);
    Check("seen again: known", ring.Remember(0xA0, 0x1000, t + 16) == Change::Known);
    // Two buffers the game alternates, both seen every image: both stay.
    for (int i = 0; i < 200; ++i) {
        t += 8;
        ring.Remember(0xA0, i % 2 ? 0x2000 : 0x1000, t);
    }
    Check("two alternating buffers stay", ring.Holds(0x1000) && ring.Holds(0x2000));
    // Five world loads with the same pawn: only the newest palette is held after each.
    for (uintptr_t world = 1; world <= 5; ++world) {
        t += 2800;  // the warp: the old palette is not seen
        const uintptr_t palette = 0x10000 * (world + 1);
        ring.Remember(0xA0, palette, t, &forgotten);
        ring.Remember(0xA0, palette, t + 16);
        bool onlyNew = ring.Holds(palette);
        for (uintptr_t old = 1; old < world; ++old) {
            onlyNew = onlyNew && !ring.Holds(0x10000 * (old + 1));
        }
        Check("after a load only the new palette is held", onlyNew && !ring.Holds(0x1000));
    }
    Check("the load forgot the old one", forgotten == 1);
    t += 16;
    Check("another pawn empties the ring", ring.Remember(0xB0, 0x9000, t, &forgotten) ==
                                                   Change::NewPawn &&
                                               forgotten == 1 && ring.Holds(0x9000) &&
                                               !ring.Holds(0x60000));
    Check("a null palette is never held", !ring.Holds(0));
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
    FilterChecks();
    PaletteChecks();
    FreezeChecks();
    std::printf("hero_rig_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
