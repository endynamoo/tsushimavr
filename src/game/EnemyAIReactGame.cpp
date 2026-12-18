#include "game/EnemyAIReactGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>

#include "common/Log.h"
#include "game/EnemyDodge.h"
#include "game/EnemySidestep.h"
#include "game/FakeAttack.h"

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

// Said every 10 s while anything happened (g_lock held: the text is copied out).
void TallyDue(uint64_t now) {
    char text[400] = "";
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
        Log("react: enemy_react.txt: %s: one answer at a swing's start and one outcome at the blade's "
            "contact; soft parry %.2f a swing (+%.2f for each identical swing in a row, at most %.2f), "
            "after %d dodge(s) caught in a chase he parries out of it; a sidestep asked to carry him %.0f "
            "cm; the blade misses him in his dodge's first %llu ms; his raised guard pose covers his front: %s",
            s.on ? "ON" : "off", s.parry, s.repeat, s.most, s.chase, s.dodgeCm,
            static_cast<unsigned long long>(s.safeMs), s.front ? "yes" : "no");
    }
}

Settings Now() {
    std::lock_guard lock(g_lock);
    return g_settings;
}

bool On() { return g_on.load(std::memory_order_relaxed); }

float DodgeCm() { return On() ? g_dodgeCm.load(std::memory_order_relaxed) : 0.0f; }

Answer AtSwing(uintptr_t foe, uintptr_t jin, uint32_t swing, const float tip[3], const float velocity[3],
               bool bound) {
    if (!foe || !jin) return Answer::None;
    const uint64_t now = GetTickCount64();
    StartIn in;
    int32_t archetype = -1;
    in.who = WhoOf(foe, &archetype);
    in.swing = swing;
    in.now = now;
    in.bound = bound;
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
        Memory* m = g_book.Of(foe, now);
        if (!m) return Answer::None;
        out = Plan(g_settings, *m, in);
        g_tally.Ask(out.answer, out.chased);
    }
    static int logged = 0;
    if (logged++ < 400) {
        Log("react: swing %u at %llX (%s, %s%s, %s): answers %s: %s (%.0f cm from Jin, a %s)", swing,
            static_cast<unsigned long long>(foe), KindName(in.who.kind), animal::Name(archetype),
            in.who.oni ? ", Oni" : "", eliteboss::RankName(in.who.rank), AnswerName(out.answer), out.why,
            in.distanceCm, ShapeName(in.shape));
    }
    TallyDue(now);
    return out.answer;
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

void Keep(uintptr_t target, uint32_t swing, Outcome outcome, const char* why, const char* animation) {
    if (!target || outcome == Outcome::None) return;
    const uint64_t now = GetTickCount64();
    Answer plan = Answer::None;
    Outcome was = Outcome::None;
    {
        std::lock_guard lock(g_lock);
        Memory* m = g_book.Of(target, now);
        if (!m) return;
        was = m->swing == swing ? m->outcome : Outcome::None;
        if (was == outcome) return;  // kept already: said once
        plan = m->planSwing == swing ? m->plan : Answer::None;
        Keep(*m, swing, outcome, now);
        if (was != Outcome::None && g_tally.outcomes[static_cast<int>(was)] > 0) {
            --g_tally.outcomes[static_cast<int>(was)];  // refined: one outcome a swing in the tally
        }
        g_tally.Add(outcome);
    }
    static int logged = 0;
    if (logged++ < 600) {
        char refined[48] = "";
        if (was != Outcome::None) {
            std::snprintf(refined, sizeof(refined), " (was %s)", OutcomeName(was));
        }
        Log("react: swing %u at %llX: %s%s (%s); his answer at its start: %s; he plays: %s", swing,
            static_cast<unsigned long long>(target), OutcomeName(outcome), refined, why ? why : "",
            AnswerName(plan), animation ? animation : "nothing of his own");
    }
    TallyDue(now);
}

void NoteDodge(uintptr_t person) {
    if (!person) return;
    std::lock_guard lock(g_lock);
    if (Memory* m = g_book.Of(person, GetTickCount64())) {
        react::NoteDodge(*m, GetTickCount64());
    }
}

Outcome Kept(uintptr_t target, uint32_t swing) {
    std::lock_guard lock(g_lock);
    const Memory* m = g_book.Find(target);
    return m && m->swing == swing ? m->outcome : Outcome::None;
}

}  // namespace tsv::enemyai::react
