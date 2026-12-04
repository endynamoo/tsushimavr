// Offline checks for choosing what a grip takes by nearness and the palm's way
// (src/game/GrabChoice.h). The tanto's own cases are in tanto_selftest.
//
//   build\bin\grab_choice_selftest.exe

#include <cmath>
#include <cstdio>

#include "game/GrabChoice.h"

using namespace tsv::grab;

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

Candidate Make(int id, float distance, float reach, const float* palm, float priority = 0.0f) {
    Candidate c;
    c.id = id;
    c.available = true;
    c.distance = distance;
    c.reach = reach;
    c.around = reach;
    c.priority = priority;
    if (palm) {
        c.hasPalm = true;
        for (int i = 0; i < 3; ++i) {
            c.palm[i] = palm[i];
        }
    }
    return c;
}

Hand Palm(float x, float y, float z) {
    Hand h;
    h.palmKnown = true;
    h.palm[0] = x;
    h.palm[1] = y;
    h.palm[2] = z;
    return h;
}

void TestWeights() {
    Weights w = ParseWeights("");
    Check("weights: defaults", w.distance == 1.0f && w.palm == 1.0f && w.crouch == 0.3f &&
                                   w.priority == 0.1f && w.margin == 0.15f);
    w = ParseWeights("distance 2, palm 0.5\ncrouch 1 priority 0 margin 0.3");
    Check("weights: words", w.distance == 2.0f && w.palm == 0.5f && w.crouch == 1.0f &&
                                w.priority == 0.0f && w.margin == 0.3f);
    w = ParseWeights("palm 9 distance -1 crouch x");
    Check("weights: out of range keeps the default", w.palm == 1.0f && w.distance == 1.0f &&
                                                       w.crouch == 0.3f);
    Check("weights: off", ParseWeights("off").palm == 0.0f);
}

void TestChoose() {
    const Weights w;
    Candidate c[2] = {Make(1, 8.0f, 20.0f, kPalmDown), Make(2, 8.0f, 20.0f, kPalmUp)};
    Check("palm down: the one that wants it", Choose(c, 2, Palm(0, 0, -1), w).id == 1);
    Check("palm up: the other", Choose(c, 2, Palm(0, 0, 1), w).id == 2);
    const Result side = Choose(c, 2, Palm(1, 0, 0), w);
    Check("sideways at the same distance: ambiguous", side.ambiguous && side.second >= 0);
    Hand none;
    c[0].priority = 1.0f;
    Check("no palm: the priority breaks the tie", Choose(c, 2, none, w).id == 1);
    Hand crouched = none;
    crouched.crouched = true;
    c[1].crouchBonus = true;
    Check("crouching breaks it the other way", Choose(c, 2, crouched, w).id == 2);
    // Out of reach: never; only near: the hand goes for it, nothing is taken.
    Candidate outside[1] = {Make(1, 25.0f, 20.0f, kPalmDown)};
    Check("out of reach: nothing", Choose(outside, 1, Palm(0, 0, -1), w).id == -1);
    outside[0].around = 30.0f;
    const Result nearBy = Choose(outside, 1, Palm(0, 0, -1), w);
    Check("only near: it is the best, and nothing is taken", nearBy.id == -1 && nearBy.best == 1);
    Candidate off[1] = {Make(1, 5.0f, 20.0f, kPalmDown)};
    off[0].available = false;
    Check("not available: nothing", Choose(off, 1, Palm(0, 0, -1), w).id == -1);
    // Nearness still counts: the palm is not everything.
    Candidate n[2] = {Make(1, 1.0f, 20.0f, kPalmDown), Make(2, 19.0f, 20.0f, kPalmUp)};
    Check("palm half way, the much nearer one", Choose(n, 2, Palm(0.7071f, 0, 0.7071f), w).id == 1);
    // A thing with no way of its own is neutral.
    Candidate g[1] = {Make(3, 5.0f, 10.0f, nullptr)};
    Check("no way of its own: 0.5", PalmTerm(g[0], Palm(0, 0, 1)) == 0.5f);
    float palm[3];
    const float x[3] = {1.0f, 0.0f, 0.0f};
    PalmOf(1, x, palm);
    Check("right palm: against the grip's X", palm[0] == -1.0f);
    PalmOf(0, x, palm);
    Check("left palm: along it", palm[0] == 1.0f);
}

}  // namespace

int main() {
    TestWeights();
    TestChoose();
    std::printf("grab_choice: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
