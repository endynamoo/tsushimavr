// Offline checks for the downed and the suffering (src/game/Suffering.h, docs/RAGDOLL.md "Downed is
// not dead"): which of the mod's blows kill for real, the hit's flags, the blows under way, his
// life state's steps and which of them the ragdoll may take, the pose given back with no pop, and
// the safety net. Bout 368's man (58E4A419000) is replayed.
//   build\bin\suffering_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>

#include "game/Suffering.h"

using namespace tsv::suffering;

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

const float kNan = std::numeric_limits<float>::quiet_NaN();

void TestTrueDeath() {
    Check("kills: a plain swing in real time may down him", !KillsForReal(false, false, false));
    Check("kills: Mushin's strike, a dash, a chain", KillsForReal(true, false, false));
    Check("kills: any blow in the focus", KillsForReal(false, true, false));
    Check("kills: a blow into a downed man", KillsForReal(false, false, true));

    const uint32_t mod = 0x11801041;  // a hit of the mod's
    Check("flags: asked", FlagsFor(mod, true, true, false) == (mod | 0x00400000));
    Check("flags: not asked, as they were", FlagsFor(mod, true, false, false) == mod);
    Check("flags: the game's own hit, as it was", FlagsFor(0x03800041, true, true, false) == 0x03800041);
    Check("flags: an enemy's hit, as it was", FlagsFor(mod, false, true, true) == mod);
    Check("flags: a bound enemy, by any blow of Jin's", FlagsFor(0x03800041, true, false, true) == 0x03C00041);
    Check("flags: set already", FlagsFor(0x11C01041, true, true, false) == 0x11C01041);
}

void TestNotes() {
    Notes n;
    Check("notes: none", !n.Find(0x1000, 5000));
    Check("notes: nobody", !n.Find(0, 0));
    n.Add(0x1000, "a", 5000);
    Check("notes: his, the same moment", n.Find(0x1000, 5000) && !std::strcmp(n.Find(0x1000, 5000), "a"));
    Check("notes: not used up", n.Find(0x1000, 5100) != nullptr);
    Check("notes: not another's", !n.Find(0x2000, 5000));
    Check("notes: at its end", n.Find(0x1000, 5000 + kNoteMs) != nullptr);
    Check("notes: over", !n.Find(0x1000, 5001 + kNoteMs));
    n.Add(0x1000, "b", 6000);
    Check("notes: renewed", n.Find(0x1000, 6900) && !std::strcmp(n.Find(0x1000, 6900), "b"));
    for (uintptr_t i = 0; i < 15; ++i) n.Add(0x10000 + i, "c", 6100 + i);
    Check("notes: sixteen at once", n.Find(0x1000, 6200) && n.Find(0x10000, 6200) && n.Find(0x1000E, 6200));
    n.Add(0x3000, "d", 6200);
    Check("notes: the oldest goes", !n.Find(0x1000, 6200) && n.Find(0x10000, 6200) && n.Find(0x3000, 6200));
}

void TestSteps() {
    Check("step: downed", StepOf(0, 2) == Step::Downed);
    Check("step: ended", StepOf(2, 3) == Step::Ended);
    Check("step: died at once", StepOf(0, 3) == Step::Died);
    Check("step: died from 1", StepOf(1, 3) == Step::Died);
    Check("step: up again", StepOf(2, 0) == Step::Up);
    Check("step: no change", StepOf(2, 2) == Step::None && StepOf(0, 0) == Step::None);
    Check("step: first seen dead or downed", StepOf(-1, 3) == Step::None && StepOf(-1, 2) == Step::None);
    Check("step: not read", StepOf(0, -1) == Step::None);
    Check("step: alive to 1 is nothing", StepOf(0, 1) == Step::None);
    Check("step: the dead stay", StepOf(3, 2) == Step::None && StepOf(3, 0) == Step::None);

    Check("take: never the downed", !MayTake(Step::Downed) && !MayTake(Step::Up) && !MayTake(Step::None));
    Check("take: the dead", MayTake(Step::Died) && MayTake(Step::Ended));
    Check("throw: a standing man's whole", ThrowShare(Step::Died, true) == 1.0f && ThrowShare(Step::Died, false) == 1.0f);
    Check("throw: on the ground a little", ThrowShare(Step::Ended, true) > 0.0f && ThrowShare(Step::Ended, true) < 0.5f);
    Check("throw: on the ground with no blow, none", ThrowShare(Step::Ended, false) == 0.0f);
}

void TestBack() {
    Check("back: begins whole", BackWeight(0.0) == 1.0f && BackWeight(-1.0) == 1.0f);
    Check("back: ends at nothing", BackWeight(kBackSeconds) == 0.0f && BackWeight(10.0) == 0.0f);
    Check("back: NaN lets go", BackWeight(static_cast<double>(kNan)) == 0.0f);
    // No pop: at 72 images a second no step over a tenth, always down.
    float was = 1.0f, most = 0.0f;
    bool down = true;
    for (int i = 1; i <= 30; ++i) {
        const float w = BackWeight(i / 72.0);
        down = down && w <= was;
        most = std::fmax(most, was - w);
        was = w;
    }
    Check("back: always down, to 0", down && was == 0.0f);
    Check("back: no pop", most < 0.1f);
}

void TestNet() {
    Net net;
    Check("net: near, nothing", !net.Check(true, 40.0f, 0.0) && !net.Check(true, 40.0f, 5.0));
    Check("net: far, not yet", !net.Check(true, 60.0f, 10.0) && !net.Check(true, 60.0f, 11.0));
    Check("net: far for over a second", net.Check(true, 60.0f, 11.01));
    Check("net: near again resets", !net.Check(true, 49.0f, 11.1) && !net.Check(true, 60.0f, 11.2));
    Check("net: not downed resets", !net.Check(false, 500.0f, 12.0) && !net.Check(true, 500.0f, 12.5));
    Check("net: NaN is not far", !net.Check(true, kNan, 20.0));
    Check("net: after NaN from the start", !net.Check(true, 500.0f, 21.5));
}

// 08:06:51.473, bout 368: 105 health, a 150 blow in Mushin.
void TestBout368() {
    Notes n;
    n.Add(0x58E4A419000, "a blow in Mushin's focus", 1000);
    const uint32_t flags = FlagsFor(0x11801041, true, n.Find(0x58E4A419000, 1040) != nullptr, false);
    Check("bout 368: his death is true now", (flags & kTrueDeath) != 0);
    // Had he been downed all the same: refused, and taken only when he dies.
    Check("bout 368: downed, refused", !MayTake(StepOf(0, 2)));
    Check("bout 368: then dead, taken", MayTake(StepOf(2, 3)));
    // The old build's drift (23, 73, 115 cm a second apart): put back within 2.5 s.
    Net net;
    const float apart[] = {23, 73, 115, 150, 182};
    int at = -1;
    for (int i = 0; i < 5 && at < 0; ++i) {
        if (net.Check(true, apart[i], i * 1.03)) at = i;
    }
    Check("bout 368: the net ends the drift", at == 2);
}

}  // namespace

int main() {
    TestTrueDeath();
    TestNotes();
    TestSteps();
    TestBack();
    TestNet();
    TestBout368();
    std::printf("suffering_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
