// Offline checks for how many enemies get a finisher (src/game/FinisherShare.h).
//   build\bin\finisher_share_selftest.exe
#include <cmath>
#include <cstdio>
#include <vector>

#include "game/FinisherShare.h"

using namespace tsv::finishershare;

static int g_checks = 0, g_failures = 0;
static void Check(bool ok, const char* what) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL: %s\n", what);
    }
}

int main() {
    Check(ParseShare("") == kShareDefault, "no word: a third");
    Check(ParseShare("two_hand on\nshare 0.5\n") == 0.5f, "share 0.5 beside another word");
    Check(ParseShare("share 0") == 0.0f && ParseShare("share 1") == 1.0f, "both ends");
    Check(ParseShare("share 7") == 1.0f && ParseShare("share -2") == 0.0f, "out of range: clamped");
    Check(ParseShare("share lots") == kShareDefault && ParseShare("share nan") == kShareDefault, "not a number: a third");
    Check(ParseShare("# share 1\r\n") == kShareDefault && ParseShare("share 0.2\r\n") == 0.2f, "comments and line ends");

    int worst = 0, longest = 0, firsts = 0;
    bool beat = false;
    for (uint64_t seed = 1; seed <= 400; ++seed) {
        Turns t;
        t.Seed(seed * 0x9E3779B97F4A7C15ull);
        int yes = 0, gap = 0;
        std::vector<int> gaps;
        for (int i = 1; i <= 300; ++i) {
            ++gap;
            if (t.Ordinary(i, i * 1000ull, kShareDefault)) {
                ++yes;
                if (i == 1) ++firsts;
                gaps.push_back(gap);
                longest = std::max(longest, gap);
                gap = 0;
            }
            worst = std::max(worst, yes - static_cast<int>(std::ceil(i / 3.0)));
        }
        Check(yes >= 98 && yes <= 101, "300 kills: a third of them");
        for (size_t i = 1; i < gaps.size(); ++i) beat = beat || gaps[i] != gaps[i - 1];
    }
    Check(worst <= 1, "never more than one ahead of a third, at any moment");
    Check(longest <= 6, "never a long wait for one");
    Check(beat, "not on a beat");
    Check(firsts == 0, "the first kill of a session is a cut");

    {
        Turns t;
        t.Seed(5);
        bool same = true;
        for (int i = 1; i <= 12; ++i) {
            const bool a = t.Ordinary(i, 1000, kShareDefault);
            for (int k = 0; k < 5; ++k) same = same && t.Ordinary(i, 1000 + 400 * k, kShareDefault) == a;
        }
        Check(same, "an enemy asked again keeps his answer");
    }
    {
        Turns t;
        int yes = 0;
        for (int i = 1; i <= 50; ++i) yes += t.Ordinary(i, i, 0.0f);
        Check(yes == 0, "share 0: none");
        for (int i = 101; i <= 150; ++i) yes += t.Ordinary(i, i, 1.0f);
        Check(yes == 50, "share 1: every one, as before");
    }
    {
        // Every other enemy by a finisher asked for on purpose: the ordinary ones give way.
        Turns t;
        t.Seed(9);
        int asked = 0, ordinary = 0;
        for (int i = 1; i <= 300; ++i) {
            if (i % 2) {
                t.Asked(kShareDefault);
                ++asked;
            } else {
                ordinary += t.Ordinary(i, i * 1000ull, kShareDefault);
            }
        }
        Check(asked == 150 && ordinary <= 1, "half the kills asked for: hardly an ordinary finisher on top");
        int wait = 0;
        while (!t.Ordinary(1000 + wait, 900000 + wait, kShareDefault)) ++wait;
        Check(wait <= 6, "and they come back soon after");
    }
    {
        Turns t;
        t.Seed(3);
        for (int i = 0; i < 40; ++i) t.Own(kShareDefault);
        int yes = 0;
        for (int i = 1; i <= 6; ++i) yes += t.Ordinary(i, i, kShareDefault);
        Check(yes <= 3, "many own cuts do not pile up finishers");
    }
    std::printf("finisher_share_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
