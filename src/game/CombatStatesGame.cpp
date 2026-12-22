#include "game/CombatStatesGame.h"

#include <windows.h>

#include <cstdio>
#include <mutex>

#include "common/Log.h"
#include "game/CombatStates.h"
#include "game/EnemyAIReact.h"
#include "game/FakeAttack.h"
#include "xr/ViGEmGamepad.h"

namespace tsv::combatstates {
namespace {

constexpr uintptr_t kArchetype = 0x3E84;  // as EnemyAIReactGame.cpp reads it

// The log's budget a session: enough for a long evening's fights, never a flood.
constexpr int kEnemyLines = 400;
constexpr int kSamuraiLines = 200;

std::mutex g_lock;
GuardWatch g_watch;      // g_lock
Tally g_tally;           // g_lock
SamuraiGuard g_samurai;  // g_lock
uint64_t g_lastLook = 0;  // the camera update's own

int32_t ArchetypeOf(uintptr_t person) {
    __try {
        return *reinterpret_cast<const int32_t*>(person + kArchetype);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

bool ShieldBearer(int32_t archetype) {
    using namespace enemyai;
    return react::StyleOf(archetype, Classify(archetype, animal::Class::Step)) == react::Style::Shield;
}

long long Said(uint64_t ago) { return ago == ~0ull ? -1LL : static_cast<long long>(ago); }

void SayEnemy(const Episode& e, bool shield) {
    static int lines = 0;
    // A shield bearer's guard, up by nature, is only counted.
    if ((shield && e.verdict == Verdict::ByItself) || lines++ >= kEnemyLines) return;
    char cause[96];
    if (e.reaction) {
        std::snprintf(cause, sizeof(cause), "the mod started it (%s)", e.what);
    } else {
        std::snprintf(cause, sizeof(cause), "the game raised it");
    }
    char tip[48] = "no blade in the hand";
    if (e.nearestCm < kNoTip) {
        std::snprintf(tip, sizeof(tip), "the tip %.0f cm from his chest at its nearest",
                      static_cast<double>(e.nearestCm));
    }
    Log("states: %llX (%s) guarded %llu ms: %s; %s; his guard window %s; before it: a swing told %lld ms, the "
        "blade on him %lld ms, a hit landed %lld ms, an attack's end told %lld ms (-1 never); in it: %d told (last swing %u), %d met; %s",
        static_cast<unsigned long long>(e.person), animal::Name(ArchetypeOf(e.person)),
        static_cast<unsigned long long>(e.lastedMs), VerdictName(e.verdict), cause, e.window ? "open" : "never open",
        Said(e.toldAgo), Said(e.metAgo), Said(e.hurtAgo), Said(e.endedAgo), e.told, e.swing, e.met, tip);
}

void WatchSamurai(uint64_t now) {
    SamuraiEpisode over;
    bool ended = false, tooLong = false;
    {
        std::lock_guard lock(g_lock);
        ended = g_samurai.Look(input::LeftShoulderDown(), now, &over, &tooLong);
    }
    static int lines = 0;
    if (tooLong && lines++ < kSamuraiLines) {
        Log("states: the samurai's guard is STILL UP after %llu ms (%llu ms of the mod's hold left)",
            static_cast<unsigned long long>(SamuraiGuard::kLongMs), input::LeftShoulderHoldLeft());
    }
    if (ended && lines++ < kSamuraiLines) {
        Log("states: the samurai guarded %llu ms: %s%s", static_cast<unsigned long long>(over.lastedMs),
            over.asked ? "asked for " : "no guard asked by the mod (the draw's own press, or LB on the pad)",
            over.what);
    }
}

}  // namespace

void NoteTold(uintptr_t person, uint32_t swing) {
    std::lock_guard lock(g_lock);
    g_watch.Told(person, swing, GetTickCount64());
}
void NoteMet(uintptr_t person) {
    std::lock_guard lock(g_lock);
    g_watch.Met(person, GetTickCount64());
}
void NoteHurt(uintptr_t person) {
    std::lock_guard lock(g_lock);
    g_watch.Hurt(person, GetTickCount64());
}
void NoteAttackEnded(uintptr_t person) {
    std::lock_guard lock(g_lock);
    g_watch.AttackEnded(person, GetTickCount64());
}
void NoteReaction(uintptr_t person, int code, const char* what) {
    std::lock_guard lock(g_lock);
    g_watch.Reaction(person, code, what, GetTickCount64());
}
void NoteSamuraiGuard(const char* what) {
    std::lock_guard lock(g_lock);
    g_samurai.Asked(what, GetTickCount64());
}

bool Due(uint64_t now) { return now - g_lastLook >= kEveryMs; }

void Watch(const Near* foes, int count, uint64_t now) {
    g_lastLook = now;
    WatchSamurai(now);
    for (int i = 0; i < count; ++i) {
        const uintptr_t person = foes[i].person;
        // The window alone: GuardWindow would also refresh the memory the guard's verdict uses.
        const bool window = fakeattack::PeekGuardWindow(person) == 1;
        Episode over;
        bool ended = false, tooLong = false;
        {
            std::lock_guard lock(g_lock);
            ended = g_watch.Look(person, now, window, foes[i].tipCm, &over, &tooLong);
        }
        if (!ended && !tooLong) continue;
        const bool shield = ShieldBearer(ArchetypeOf(person));
        if (tooLong && !shield) {
            static int lines = 0;
            if (lines++ < 40) {
                Log("states: %llX (%s) is STILL guarding after %llu ms", static_cast<unsigned long long>(person),
                    animal::Name(ArchetypeOf(person)), static_cast<unsigned long long>(kLongMs));
            }
        }
        if (ended) {
            {
                std::lock_guard lock(g_lock);
                g_tally.Add(over, shield);
            }
            SayEnemy(over, shield);
        }
    }
    char text[256] = "";
    bool say = false;
    {
        std::lock_guard lock(g_lock);
        say = g_tally.Take(now, text, sizeof(text));
    }
    if (say) Log("states: the last 10 s: %s", text);
}

}  // namespace tsv::combatstates
