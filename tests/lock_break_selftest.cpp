// Offline checks for the lock break (src/game/LockBreak.h, docs/RESCUE-AGGRESSION.md "The lock
// break"): when a kill move counts as started, a strike on the locked samurai breaks the move,
// its damage (a tenth, never the lethal blow), the shield until he can act and kResumeMs more,
// the victim's fate, and when the game's own move is ended.

#include "game/LockBreak.h"
#include "game/MoveFollow.h"

#include <cmath>
#include <cstdio>

using namespace tsv;
using gamemove::Kind;
using lockbreak::Breaker;
using lockbreak::Fate;
using lockbreak::Verdict;

namespace {
int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok, double value = 0.0) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL %s value=%.3f\n", name, value);
    }
}

bool Near(float a, float b) { return std::fabs(a - b) < 1e-4f; }
}  // namespace

int main() {
    // --- The kill moves: the same set as the move follow's ---
    {
        const Kind all[] = {Kind::Finisher, Kind::Counter, Kind::DodgeDash, Kind::Standoff,
                            Kind::Execution, Kind::EndSuffering, Kind::Assassination, Kind::Mushin,
                            Kind::KageKubi, Kind::MushinDive, Kind::IaiCounter, Kind::TantoImpale,
                            Kind::Backstab};
        bool same = true;
        for (const Kind k : all) same = same && lockbreak::IsKillMove(k) == movefollow::Follows(k);
        Check("the kill moves are MoveFollow's", same);
        Check("a finisher is one", lockbreak::IsKillMove(Kind::Finisher));
        Check("the tanto impale is one", lockbreak::IsKillMove(Kind::TantoImpale));
        Check("a counter is not", !lockbreak::IsKillMove(Kind::Counter));
        Check("Mushin's dash is not", !lockbreak::IsKillMove(Kind::Mushin));
    }

    // --- The root: started only for real ---
    {
        Check("landed: real", lockbreak::Confirmed(true, false));
        Check("in a pair: real", lockbreak::Confirmed(false, true));
        Check("only asked: not yet", !lockbreak::Confirmed(false, false));
        // 14:48:25: X at 53.9 health, the victim's blow 24 ms later took it to 20.1.
        Check("a hit before it landed: it did not start", lockbreak::HitBeforeStart(true, false, 53.9f, 20.1f));
        Check("no hit: nothing", !lockbreak::HitBeforeStart(true, false, 53.9f, 53.9f));
        Check("a heal is no hit", !lockbreak::HitBeforeStart(true, false, 53.9f, 60.0f));
        Check("confirmed: the lock break's, not this", !lockbreak::HitBeforeStart(true, true, 53.9f, 20.1f));
        Check("landed already: not this", !lockbreak::HitBeforeStart(false, false, 53.9f, 20.1f));
        Check("health unread at X: nothing", !lockbreak::HitBeforeStart(true, false, NAN, 20.1f) &&
                                                 !lockbreak::HitBeforeStart(true, false, 0.0f, -1.0f));
    }

    // --- The damage ---
    {
        Check("a tenth", Near(lockbreak::ShieldedDamage(33.8f, 53.9f), 3.38f), lockbreak::ShieldedDamage(33.8f, 53.9f));
        Check("never the lethal blow", Near(lockbreak::ShieldedDamage(300.0f, 20.1f), 19.1f),
              lockbreak::ShieldedDamage(300.0f, 20.1f));
        Check("never below 1 health", Near(lockbreak::ShieldedDamage(20.1f, 1.5f), 0.5f));
        Check("at 1 health: nothing", lockbreak::ShieldedDamage(20.1f, 1.0f) == 0.0f);
        Check("below it: nothing", lockbreak::ShieldedDamage(20.1f, 0.4f) == 0.0f);
        Check("no damage stays none", lockbreak::ShieldedDamage(0.0f, 50.0f) == 0.0f);
        Check("health unknown: a tenth", Near(lockbreak::ShieldedDamage(10.0f, NAN), 1.0f));
        Check("a bad scale is the tenth", Near(lockbreak::ShieldedDamage(10.0f, 50.0f, -1.0f), 1.0f));
    }

    // --- The break and the shield ---
    {
        Breaker b;
        Check("unlocked, no shield: full", b.OnStrike(1000, 0, 30.0f, 100.0f).verdict == Verdict::Full);
        const lockbreak::Strike first = b.OnStrike(2000, 1950, 33.8f, 53.9f);
        Check("locked + a strike: INTERRUPT", first.verdict == Verdict::Interrupt);
        Check("its damage a tenth", Near(first.damage, 3.38f), first.damage);
        Check("one break", b.breaks() == 1 && b.active() && b.brokenAt() == 2000);
        const lockbreak::Strike again = b.OnStrike(2005, 1950, 20.0f, 50.5f);
        Check("the same lock again (the break not made yet): shielded, no second break",
              again.verdict == Verdict::Shielded && Near(again.damage, 2.0f) && b.breaks() == 1);
        // The 14:48:25 second blow came 630 ms after the first, in Jin's hit reaction.
        Check("still staggered (busy)", b.Update(2100, false, true) == Breaker::Step::None);
        const lockbreak::Strike second = b.OnStrike(2630, 0, 20.1f, 48.5f);
        Check("the second blow in the stagger: shielded", second.verdict == Verdict::Shielded &&
                                                               Near(second.damage, 2.01f));
        Check("he can act: Free", b.Update(2700, false, false) == Breaker::Step::Free && b.freeAt() == 2700);
        Check("the resume window still shields", b.OnStrike(2999, 0, 10.0f, 40.0f).verdict == Verdict::Shielded);
        Check("not over at 299 ms", b.Update(2999, false, false) == Breaker::Step::None);
        Check("over at 300 ms", b.Update(3000, false, false) == Breaker::Step::Resumed && !b.active());
        Check("then full damage", b.OnStrike(3010, 0, 10.0f, 40.0f).verdict == Verdict::Full &&
                                      b.OnStrike(3010, 0, 10.0f, 40.0f).damage == 10.0f);
        const lockbreak::Strike next = b.OnStrike(5000, 4900, 12.0f, 40.0f);
        Check("a new kill move breaks again", next.verdict == Verdict::Interrupt && b.breaks() == 2);
    }
    {
        Breaker b;
        b.OnStrike(1000, 900, 10.0f, 100.0f);
        Check("never free sooner than the least stagger",
              b.Update(1000 + lockbreak::kLeastStaggerMs - 1, false, false) == Breaker::Step::None);
        Check("free from then", b.Update(1000 + lockbreak::kLeastStaggerMs, false, false) == Breaker::Step::Free);
    }
    {
        Breaker b;
        b.OnStrike(1000, 900, 10.0f, 100.0f);
        Check("still locked: not free", b.Update(1500, true, false) == Breaker::Step::None);
        Check("busy to the end: the longest shield ends it",
              b.Update(1000 + lockbreak::kMostShieldMs, false, true) == Breaker::Step::Resumed && !b.active());
        Check("no shield after", !b.Shielded(1000 + lockbreak::kMostShieldMs + 1));
    }
    {
        Breaker b;
        Check("no damage never breaks", b.OnStrike(1000, 900, 0.0f, 100.0f).verdict == Verdict::Full &&
                                            b.breaks() == 0);
        Check("nonsense damage never breaks", b.OnStrike(1000, 900, NAN, 100.0f).verdict == Verdict::Full);
        Check("no break, no update step", b.Update(2000, false, false) == Breaker::Step::None);
    }

    // --- The victim ---
    {
        Check("landed and standing: killed", lockbreak::VictimFate(true, true, true) == Fate::Killed);
        Check("not landed: freed", lockbreak::VictimFate(true, true, false) == Fate::Freed);
        Check("dead already", lockbreak::VictimFate(true, false, true) == Fate::Dead &&
                                  lockbreak::VictimFate(true, false, false) == Fate::Dead);
        Check("no victim", lockbreak::VictimFate(false, true, true) == Fate::None);
    }

    // --- The game's move ---
    {
        Check("a victim in a pair: always ended", lockbreak::EndsGameMove(true, false, 0, 1000));
        Check("nothing running: nothing to end", !lockbreak::EndsGameMove(false, false, 0, 1000));
        // 14:48:25: the reaction began 1 ms before the hit was seen.
        Check("the game's own reaction to the strike stays", !lockbreak::EndsGameMove(false, true, 25042, 25043));
        Check("a reaction a little after the strike stays", !lockbreak::EndsGameMove(false, true, 1010, 1000));
        Check("the kill move from before: ended", lockbreak::EndsGameMove(false, true, 900, 1000));
        Check("no move start known: ended", lockbreak::EndsGameMove(false, true, 0, 1000));
    }

    // --- The way ---
    {
        float w[2] = {};
        lockbreak::Way(300.0f, -400.0f, w);
        Check("a unit way", Near(w[0], 0.6f) && Near(w[1], -0.8f));
        lockbreak::Way(0.2f, 0.1f, w);
        Check("too short: none", w[0] == 0.0f && w[1] == 0.0f);
        lockbreak::Way(NAN, 1.0f, w);
        Check("nonsense: none", w[0] == 0.0f && w[1] == 0.0f);
    }

    std::printf("lock_break_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
