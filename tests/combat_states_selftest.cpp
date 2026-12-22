// Offline checks for the guard watch (src/game/CombatStates.h; docs/COMBAT-STATES.md): an enemy's guard
// as an episode, judged answered, no blade came or by itself; the samurai's own guard; the tally.
//
//   build\bin\combat_states_selftest.exe

#include <cstdio>
#include <cstring>

#include "game/CombatStates.h"

using namespace tsv::combatstates;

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

// Looks at him every kEveryMs from `from` to `to`; true if his guard ended in it.
bool Run(GuardWatch& w, uintptr_t who, uint64_t from, uint64_t to, bool window, float tip, Episode* out) {
    bool ended = false;
    for (uint64_t t = from; t < to; t += kEveryMs) {
        Episode e;
        if (w.Look(who, t, window, tip, &e)) {
            *out = e;
            ended = true;
        }
    }
    return ended;
}

void Enemies() {
    Episode e;
    {
        GuardWatch w;
        Check("nothing up: no episode", !Run(w, 1, 1000, 3000, false, 200.0f, &e));
        Check("his window opens with no swing: still up", !Run(w, 1, 3000, 3600, true, 240.0f, &e));
        Check("a gap of a frame or two does not end it", !Run(w, 1, 3600, 3800, false, 240.0f, &e) &&
                                                            !Run(w, 1, 3800, 4000, true, 180.0f, &e));
        Check("closed for kGapMs: over", Run(w, 1, 4000, 4600, false, 90.0f, &e));
        Check("no swing, no reaction: by itself", e.verdict == Verdict::ByItself && e.window && !e.reaction);
        Check("it lasted to the last look with the window open", e.lastedMs == 950);
        Check("the nearest tip in it", e.nearestCm == 90.0f && e.person == 1);
        Check("never told, never met", e.toldAgo == ~0ull && e.metAgo == ~0ull && e.told == 0 && e.met == 0);
    }
    {
        // Bout 405, 18:14:17.813: the mod's Blocked at the swing's start, and no blade ever came.
        GuardWatch w;
        w.Met(7, 9848);
        w.Hurt(7, 9848);
        Run(w, 7, 9900, 10000, false, 214.0f, &e);
        w.Reaction(7, 9, "guard, at the swing's start", 10000);
        w.Told(7, 71, 10000);
        Check("the mod's guard counts with its window never open", Run(w, 7, 10050, 12000, false, 214.0f, &e));
        Check("the mod started it, and says who",
              e.reaction && !e.window && std::strcmp(e.what, "guard, at the swing's start") == 0);
        Check("a hit 152 ms before it, and nothing after: over his hurt",
              e.metAgo == 152 && e.hurtAgo == 152 && e.verdict == Verdict::OverHurt);
        Check("the swing told", e.told == 1 && e.swing == 71);
        w.Met(7, 14000);  // a guard of his took a blade: no hurt
        Run(w, 7, 12000, 14050, false, 214.0f, &e);
        w.Reaction(7, 9, "guard stagger, light", 14050);
        Check("his Blocked after a blade he stopped: answered",
              Run(w, 7, 14100, 16000, false, 100.0f, &e) && e.verdict == Verdict::Answered);
    }
    {
        GuardWatch w;
        w.Reaction(7, 9, "guard, at the swing's start", 20000);
        w.Told(7, 185, 20000);
        Run(w, 7, 20050, 22000, false, 190.0f, &e);
        Check("the mod's guard and no contact: no blade came", e.verdict == Verdict::NoBlade && e.met == 0);
        w.Told(7, 186, 22900);
        Run(w, 7, 22950, 23500, true, 150.0f, &e);
        w.Met(7, 23500);
        Check("the game's guard for a told swing, and the blade came",
              Run(w, 7, 23500, 24500, false, 60.0f, &e) && e.verdict == Verdict::Answered && e.met == 1 &&
                  e.toldAgo == 50 && !e.reaction);
    }
    {
        GuardWatch w;
        w.Told(3, 5, 1000);
        w.AttackEnded(3, 1200);
        Run(w, 3, 1000, 1500, false, kNoTip, &e);
        Run(w, 3, 1500, 1700, true, kNoTip, &e);
        Check("told before it, no contact: no blade came",
              Run(w, 3, 1700, 2500, false, kNoTip, &e) && e.verdict == Verdict::NoBlade && e.endedAgo == 300);
        Check("no blade in the hand: no distance", e.nearestCm == kNoTip);
        Run(w, 3, 2500, 4000, false, kNoTip, &e);
        Run(w, 3, 4000, 4200, true, kNoTip, &e);
        Check("told long before it: by itself",
              Run(w, 3, 4200, 5000, false, kNoTip, &e) && e.verdict == Verdict::ByItself && e.toldAgo == 3000);
    }
    {
        GuardWatch w;
        w.Reaction(4, 1, "guard stagger, BREAK", 1000);
        Check("a guard break is no guard", !Run(w, 4, 1000, 4000, false, 100.0f, &e));
        Run(w, 4, 4000, 4500, true, 100.0f, &e);
        // Gone for a while, and his place in memory is another's: the old guard is dropped.
        Check("not looked at for long: the old guard is forgotten", !Run(w, 4, 9000, 10000, false, 100.0f, &e));
        bool said = false;
        int times = 0;
        for (uint64_t t = 20000; t < 20000 + 2 * kLongMs; t += kEveryMs) {
            Episode x;
            w.Look(5, t, true, 100.0f, &x, &said);
            times += said ? 1 : 0;
        }
        Check("still up after kLongMs: said once", times == 1);
    }
    {
        // More enemies than slots: the one longest unseen goes, the others are kept.
        GuardWatch w;
        for (uintptr_t p = 1; p <= static_cast<uintptr_t>(GuardWatch::kMost) + 1; ++p) w.Look(p, 100 * p, true, 1.0f, &e);
        Episode x;
        Check("the oldest slot was given away", !w.Look(1, 3000, false, 1.0f, &x));
        Check("nobody is not watched", !w.Look(0, 3000, true, 1.0f, &x));
    }
}

void Samurai() {
    SamuraiGuard g;
    SamuraiEpisode e;
    bool longer = false;
    g.Asked("a forearm's guard", 1000);
    Check("up: nothing yet", !g.Look(true, 1005, &e, &longer) && !longer);
    Check("over: who asked, how long", g.Look(false, 1170, &e) && e.asked && e.lastedMs == 165 &&
                                             std::strcmp(e.what, "a forearm's guard") == 0);
    Check("down: nothing", !g.Look(false, 1200, &e));
    g.Look(true, 5000, &e);
    Check("the draw's press: nobody asked", g.Look(false, 5340, &e) && !e.asked && e.lastedMs == 340);
    g.Look(true, 6000, &e);
    g.Asked("perfect parry", 6100);
    int said = 0;
    for (uint64_t t = 6100; t < 12000; t += 50) {
        g.Look(true, t, &e, &longer);
        said += longer ? 1 : 0;
    }
    Check("one that never ends is said once", said == 1);
    Check("asked while it was up: named", g.Look(false, 12000, &e) && e.asked && e.lastedMs == 6000);
}

void Counts() {
    Tally t;
    char text[256] = "";
    Check("the tally starts at its first look", !t.Take(1000, text, sizeof(text)));
    Episode e;
    e.verdict = Verdict::ByItself;
    t.Add(e, true);
    t.Add(e, false);
    e.verdict = Verdict::NoBlade;
    t.Add(e, true);
    Check("not before 10 s", !t.Take(10999, text, sizeof(text)));
    Check("after 10 s", t.Take(11000, text, sizeof(text)));
    Check("a shield bearer's own guard is counted apart",
          std::strstr(text, "3 enemy guard(s) over: 0 answered a blade, 1 with no blade coming, 0 over his hurt, 1 by "
                                "themselves (and 1 of "));
    Check("then it starts again, and says nothing of nothing", !t.Take(22000, text, sizeof(text)) && t.Total() == 0);
}

}  // namespace

int main() {
    Enemies();
    Samurai();
    Counts();
    std::printf("combat_states: %d checks, %d failure(s)\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
