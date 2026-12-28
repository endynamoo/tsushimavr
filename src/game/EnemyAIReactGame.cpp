#include "game/EnemyAIReactGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>

#include "common/Log.h"
#include "game/BlockHit.h"
#include "game/CombatStatesGame.h"
#include "game/EnemyDodge.h"
#include "game/EnemyReactionGame.h"
#include "game/EnemySidestep.h"
#include "game/FakeAttack.h"
#include "game/RescueGame.h"

namespace tsv::enemyai::react {
namespace {

// The person (game build v1053.9.1110.1020; the same reads as EnemyDodge.cpp and RealHit.cpp).
constexpr uintptr_t kArchetype = 0x3E84;
constexpr uintptr_t kDead = 0x3DFC;
constexpr uintptr_t kFront = 0x150;
constexpr uintptr_t kPlace = 0x180;
constexpr uintptr_t kComp = 0x9C8;
constexpr uintptr_t kMoveState = 0x500;
constexpr uintptr_t kPairState = 0x10B0;

std::mutex g_lock;
Settings g_settings;  // g_lock
std::atomic<bool> g_on{true};
std::atomic<float> g_dodgeCm{kDodgeCmDefault};
Book g_book;          // g_lock
Tally g_tally;        // g_lock
uint32_t g_seed = 0x2545F491u;

bool Read(uintptr_t address, void* out, size_t size) {
    if (address < 0x10000) return false;
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
template <typename T>
bool ReadValue(uintptr_t address, T* out) {
    return Read(address, out, sizeof(T));
}

float Roll() {  // g_lock
    g_seed ^= g_seed << 13;
    g_seed ^= g_seed >> 17;
    g_seed ^= g_seed << 5;
    return static_cast<float>(g_seed & 0xFFFFFF) / static_cast<float>(0x1000000);
}

// His move and pair states (-1: none), false if his melee component cannot be read.
bool States(uintptr_t person, int* move, int* pair) {
    uintptr_t comp = 0;
    *move = -1;
    *pair = -1;
    return ReadValue(person + kComp, &comp) && comp >= 0x10000 && ReadValue(comp + kMoveState, move) &&
           ReadValue(comp + kPairState, pair);
}

Who WhoOf(uintptr_t person, int32_t* archetype) {
    *archetype = -1;
    ReadValue(person + kArchetype, archetype);
    return Classify(*archetype, animal::Class::Step);
}

// Whether his class has a parry clip of its own (OwnParry), asked of the game once per class and kept
// (0 not asked, 1 yes, 2 no). The game thread.
std::atomic<uint8_t> g_ownParry[animal::kArchetypes] = {};
bool OwnParryOf(uintptr_t foe, uintptr_t jin, int32_t archetype) {
    const bool known = archetype >= 0 && archetype < animal::kArchetypes;
    if (known) {
        const uint8_t kept = g_ownParry[archetype].load(std::memory_order_relaxed);
        if (kept != 0) return kept == 1;
    }
    const uint64_t reversed = enemyreaction::ReactionId(foe, jin, kShowReversed);
    const uint64_t blocked = enemyreaction::ReactionId(foe, jin, kShowBlocked);
    if (reversed == 0 && blocked == 0) {
        return true;  // not readable now (EnemyReaction not ready): the show itself will say
    }
    const bool own = OwnParry(reversed, blocked);
    if (known) {
        g_ownParry[archetype].store(own ? 1 : 2, std::memory_order_relaxed);
        Log("react: class %d (%s): his Reversed (10) is %016llX, his Blocked (9) %016llX: %s", archetype,
            animal::Name(archetype), static_cast<unsigned long long>(reversed),
            static_cast<unsigned long long>(blocked),
            own ? "a parry of his own: he may soft parry"
                : "NO parry of his own (his Blocked, or the shared recoil): never a soft parry");
    }
    return own;
}

// Said every 10 s while anything happened (g_lock held: the text is copied out).
void TallyDue(uint64_t now) {
    char text[480] = "";
    bool say = false;
    {
        std::lock_guard lock(g_lock);
        if (!g_tally.Due(now)) return;
        say = g_tally.Total() > 0 || g_tally.answers[1] + g_tally.answers[2] + g_tally.answers[3] > 0;
        if (say) g_tally.Format(text, sizeof(text));
        g_tally.Clear(now);
    }
    if (say) Log("react: the last 10 s: %s", text);
}

}  // namespace

void SetFile(bool exists, const std::string& text) {
    const Settings s = Parse(text, exists);
    bool changed = false;
    {
        std::lock_guard lock(g_lock);
        changed = !(g_settings == s);
        g_settings = s;
    }
    static bool said = false;
    g_on.store(s.on);
    g_dodgeCm.store(s.dodgeCm);
    if (changed || !said) {
        said = true;
        Log("react: enemy_react.txt: %s: one answer at a swing's start (the game's own guard when his guard "
            "window is open; else the mod's, shown at once by his own reaction) and one outcome at the "
            "blade's contact; no dodge or parry beyond %.0f cm; alerted %llu ms after Jin's blade met him "
            "(his react mode): a sword, spear or shield man defends %.2f, a bow or bomb man steps back "
            "%.2f; not alerted %.2f; soft parry %.2f a swing (+%.2f for each identical swing in a row, at "
            "most %.2f; swords and spears only); after %d dodge(s) caught in a chase he parries out of "
            "it; %llu ms between two dodges of his; a sidestep asked to carry him %.0f cm; the blade "
            "misses him in his dodge's first %llu ms; no answer in the first %llu ms after a hit (hurt_hold); his raised guard pose covers his front: %s; his hurt "
            "goes the way the blow drove him: %s (hurt_way); the game's flesh cue at a real hit: %s "
            "(hurt_sound); a blow under power %.2f gets his Flinch, not his Stumble (flinch; 0 never)",
            s.on ? "ON" : "off", s.reachCm, static_cast<unsigned long long>(s.alertMs), s.defend, s.archer,
            s.first, s.parry, s.repeat, s.most, s.chase, static_cast<unsigned long long>(s.dodgeGapMs),
            s.dodgeCm, static_cast<unsigned long long>(s.safeMs), static_cast<unsigned long long>(s.hurtHoldMs), s.front ? "yes" : "no", s.hurtWay ? "yes" : "no",
            s.hurtSound == kHurtSoundOff      ? "off"
            : s.hurtSound == kHurtSoundAlways ? "always"
                                              : "when the game's own is not heard",
            s.flinchBelow);
    }
}

Settings Now() {
    std::lock_guard lock(g_lock);
    return g_settings;
}

bool On() { return g_on.load(std::memory_order_relaxed); }

float DodgeCm() { return On() ? g_dodgeCm.load(std::memory_order_relaxed) : 0.0f; }

Started AtSwing(uintptr_t foe, uintptr_t jin, uint32_t swing, const float tip[3], const float velocity[3],
                bool bound, bool broken) {
    Started started;
    if (!foe || !jin) return started;
    const uint64_t now = GetTickCount64();
    StartIn in;
    int32_t archetype = -1;
    in.who = WhoOf(foe, &archetype);
    in.style = StyleOf(archetype, in.who);
    in.swing = swing;
    in.now = now;
    in.bound = bound;
    in.broken = broken;
    int dead = 0;
    ReadValue(foe + kDead, &dead);
    in.alive = dead == 0;
    int move = -1, pair = -1;
    States(foe, &move, &pair);
    in.attacking = move != -1;
    in.reacting = pair != -1;
    float him[3] = {}, at[3] = {}, front[3] = {};
    const bool places = Read(foe + kPlace, him, sizeof(him)) && Read(jin + kPlace, at, sizeof(at));
    const float toJin[2] = {at[0] - him[0], at[1] - him[1]};
    if (places) {
        in.distanceCm = std::sqrt(toJin[0] * toJin[0] + toJin[1] * toJin[1]);
        if (Read(foe + kFront, front, sizeof(front))) {
            const float f[2] = {front[0], front[1]};
            in.sees = sidestep::Sees(f, toJin);
        }
        if (velocity) in.shape = ShapeOf(velocity, toJin);
    }
    in.guardUp = fakeattack::GuardWindow(foe) == 1;
    in.striking = in.attacking && blockhit::Striking(foe);
    const bool dodgeOn = enemydodge::On();
    in.dodgeChance = dodgeOn ? enemydodge::ChanceFor(archetype) : 0.0f;
    in.dodgeCooldownMs = enemydodge::CooldownMs();
    in.sinceDodgeMs = enemydodge::SinceDodgeMs(foe);
    (void)tip;
    StartOut out;
    {
        std::lock_guard lock(g_lock);
        in.dodgeRoll = Roll();
        in.parryRoll = Roll();
        in.defendRoll = Roll();
        in.pickRoll = Roll();
        in.breakRoll = Roll();
        Memory* m = g_book.Of(foe, now);
        if (!m) return started;
        out = Plan(g_settings, *m, in);
        g_tally.outOfReach += out.outOfReach ? 1 : 0;
    }
    // A soft parry only where his class has a parry clip of its own (bout 395: the Eaglemaster's
    // "Reversed" is the shared recoil 3085C082E91FC119): else his guard, if his style has one.
    char parryText[160] = "";
    if (out.answer == Answer::Parry && !OwnParryOf(foe, jin, archetype)) {
        const bool guard = CanOf(in.style).guard > 0.0f;
        std::snprintf(parryText, sizeof(parryText), "; his class has no parry clip of its own (its Reversed is "
                      "his Blocked or the shared recoil): %s", guard ? "his guard instead" : "none");
        std::lock_guard lock(g_lock);
        if (Memory* m = g_book.Find(foe)) {
            m->plan = guard ? Answer::Guard : Answer::None;
            m->source = guard ? Source::Mod : Source::None;
        }
        out.answer = guard ? Answer::Guard : Answer::None;
        out.source = guard ? Source::Mod : Source::None;
    }
    // Shown at once: his own reaction for the mod's guard or soft parry, before the blade comes
    // (bouts 395 and 399: a reaction started AT the contact put the sparks on a man whose weapon was
    // still down). The camera update, as SoftParry's own call at the contact.
    const int code = ShowCode(out.answer, out.source);
    char shownText[160] = "";
    if (code >= 0) {
        const bool ok = enemyreaction::OnAsked(foe, jin, code,
                                               out.brokeOff            ? "his attack broken off, at the swing's start"
                                               : code == kShowReversed ? "soft parry, at the swing's start"
                                                                       : "guard, at the swing's start",
                                               out.brokeOff);
        std::lock_guard lock(g_lock);
        Memory* m = g_book.Find(foe);
        // His Blocked from the last swing still plays (it is his "move" now, so a new one is refused):
        // his guard is up where the player sees it, and it is this swing's guard too.
        const bool stillUp = !ok && m && code == kShowBlocked && m->shown == Answer::Guard && m->shownAt != 0 &&
                             now >= m->shownAt && now - m->shownAt < kShownMs;
        if (ok && m) {
            Shown(*m, swing, out.answer, now);
            started.shown = true;
            std::snprintf(shownText, sizeof(shownText), "; his %s reaction (%d) STARTED now, before the blade",
                          code == kShowReversed ? "Reversed" : "Blocked", code);
        } else if (stillUp) {
            const uint64_t since = now - m->shownAt;
            Shown(*m, swing, Answer::Guard, m->shownAt);
            started.shown = true;
            std::snprintf(shownText, sizeof(shownText),
                          "; his Blocked reaction (9) of %llu ms ago still plays: his guard is still up",
                          static_cast<unsigned long long>(since));
        } else {
            if (m) NotShown(*m, swing);
            ++g_tally.unshown;
            std::snprintf(shownText, sizeof(shownText),
                          "; his %s reaction (%d) did NOT start (the reaction: line says why): he takes what "
                          "comes instead (never a %s he did not show)",
                          code == kShowReversed ? "Reversed" : "Blocked", code, AnswerName(out.answer));
            out.answer = Answer::None;
            out.source = Source::None;
        }
    }
    {
        std::lock_guard lock(g_lock);
        g_tally.Ask(out.answer, out.chased, out.source);
    }
    static int logged = 0;
    if (logged++ < 600) {
        Log("react: swing %u at %llX (%s, %s%s, %s, %s): answers %s (%s): %s%s%s (%.0f cm from Jin, a %s)", swing,
            static_cast<unsigned long long>(foe), KindName(in.who.kind), animal::Name(archetype),
            in.who.oni ? ", Oni" : "", eliteboss::RankName(in.who.rank), StyleName(in.style),
            AnswerName(out.answer), SourceName(out.source), out.why, parryText, shownText, in.distanceCm,
            ShapeName(in.shape));
    }
    TallyDue(now);
    started.answer = out.answer;
    started.outOfReach = out.outOfReach;
    started.inHurt = out.inHurt;
    return started;
}

bool InHurt(uintptr_t foe, uint32_t swing) {
    if (!foe) return false;
    const uint64_t now = GetTickCount64();
    uint64_t since = 0;
    bool fresh = false;
    {
        std::lock_guard lock(g_lock);
        const Memory* m = g_book.Find(foe);
        if (!m || !react::InHurt(g_settings, *m, now)) return false;
        since = now - m->hits[0];
        // Once for a swing and enemy: Aim asks on every image of it.
        static uintptr_t saidFoe = 0;
        static uint32_t saidSwing = 0;
        fresh = saidFoe != foe || saidSwing != swing;
        if (fresh) {
            saidFoe = foe;
            saidSwing = swing;
            ++g_tally.inHurt;
        }
    }
    static int logged = 0;
    if (fresh && logged++ < 200) {
        Log("react: swing %u is not told to %llX: the blade landed on him %llu ms ago, his hurt plays (no guard "
            "over it)", swing, static_cast<unsigned long long>(foe), static_cast<unsigned long long>(since));
    }
    return true;
}

void NotPlayed(uintptr_t foe, uint32_t swing, const char* why) {
    if (!foe) return;
    {
        std::lock_guard lock(g_lock);
        Memory* m = g_book.Find(foe);
        if (!m || m->planSwing != swing || m->plan == Answer::None) return;
        NotShown(*m, swing);
    }
    static int logged = 0;
    if (logged++ < 80) {
        Log("react: swing %u at %llX: his answer could not be played (%s): none, he takes what comes", swing,
            static_cast<unsigned long long>(foe), why ? why : "?");
    }
}

Answer ShownFor(uintptr_t person, uint32_t swing) {
    const uint64_t now = GetTickCount64();
    std::lock_guard lock(g_lock);
    const Memory* m = g_book.Find(person);
    return m ? ShownOf(*m, swing, now) : Answer::None;
}

bool ShownWithin(uintptr_t person, uint64_t ms) {
    const uint64_t now = GetTickCount64();
    std::lock_guard lock(g_lock);
    const Memory* m = g_book.Find(person);
    return m && m->shownAt != 0 && now >= m->shownAt && now - m->shownAt <= ms;
}

ContactOut AtContact(uintptr_t target, ContactIn in) {
    in.dodging = enemydodge::Dodging(target, &in.dodgeAgeMs);
    int move = -1, pair = -1;
    States(target, &move, &pair);
    in.attacking = move != -1;
    std::lock_guard lock(g_lock);
    Memory* m = g_book.Of(target, in.now);
    if (!m) return ContactOut{};
    return Decide(g_settings, *m, in);
}

namespace {

// After his parry, his dodge or his guard he strikes back: the attack he has ready starts now, past his turn in
// the wave (rescue::StrikeNow). `share` of `counter`.
void StrikeBack(uintptr_t foe, float share, const char* after) {
    float chance = 0.0f, roll = 1.0f;
    {
        std::lock_guard lock(g_lock);
        chance = g_settings.on ? g_settings.counter * share : 0.0f;
        roll = Roll();
    }
    if (!(roll < chance)) return;
    rescue::StrikeNow(foe, kStrikeBackMs);
    static int logged = 0;
    if (logged++ < 200) {
        Log("react: %llX strikes back after he %s: his next attack starts at once (counter, chance %.2f; for %llu ms)",
            static_cast<unsigned long long>(foe), after, chance, static_cast<unsigned long long>(kStrikeBackMs));
    }
}

}  // namespace

void Keep(uintptr_t target, uint32_t swing, Outcome outcome, const char* why, const char* animation) {
    if (!target || outcome == Outcome::None) return;
    const uint64_t now = GetTickCount64();
    Answer plan = Answer::None;
    Source source = Source::None;
    Outcome was = Outcome::None;
    {
        std::lock_guard lock(g_lock);
        Memory* m = g_book.Of(target, now);
        if (!m) return;
        was = m->swing == swing ? m->outcome : Outcome::None;
        if (was == outcome) return;  // kept already: said once
        const bool applies = PlanApplies(*m, swing, now);
        plan = applies ? m->plan : Answer::None;
        source = applies ? m->source : Source::None;
        Keep(*m, swing, outcome, now);
        if (was != Outcome::None && g_tally.outcomes[static_cast<int>(was)] > 0) {
            --g_tally.outcomes[static_cast<int>(was)];  // refined: one outcome a swing in the tally
        }
        g_tally.Add(outcome);
    }
    if (outcome == Outcome::Parried || outcome == Outcome::Guarded) {
        StrikeBack(target, outcome == Outcome::Parried ? 1.0f : kCounterGuardShare, OutcomeName(outcome));
    }
    if (Landed(outcome)) combatstates::NoteHurt(target);
    static int logged = 0;
    if (logged++ < 600) {
        char refined[48] = "";
        if (was != Outcome::None) {
            std::snprintf(refined, sizeof(refined), " (was %s)", OutcomeName(was));
        }
        Log("react: swing %u at %llX: %s%s (%s); his answer at its start: %s (%s); he plays: %s", swing,
            static_cast<unsigned long long>(target), OutcomeName(outcome), refined, why ? why : "",
            AnswerName(plan), SourceName(source), animation ? animation : "nothing of his own");
    }
    TallyDue(now);
}

void NoteDodge(uintptr_t person) {
    if (!person) return;
    {
        std::lock_guard lock(g_lock);
        if (Memory* m = g_book.Of(person, GetTickCount64())) {
            react::NoteDodge(*m, GetTickCount64());
        }
    }
    StrikeBack(person, 1.0f, "DODGED");
}

Outcome Kept(uintptr_t target, uint32_t swing) {
    std::lock_guard lock(g_lock);
    const Memory* m = g_book.Find(target);
    return m && m->swing == swing ? m->outcome : Outcome::None;
}

}  // namespace tsv::enemyai::react
