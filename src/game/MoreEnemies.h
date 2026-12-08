#pragma once

// More enemies in the open world (more_enemies.txt). The game's systemic manager
// (CSystemicManager) spawns the wandering groups and ambushes from pools. After a pool
// spawns, it waits a random cooldown before it may spawn again, and nothing new spawns
// while the world has as many pawns as a threshold. Both come from the game's data. This
// shortens the cooldowns and raises the thresholds, in registers, as the game uses them:
// it writes no memory. Each pool also keeps only so many groups alive at once; that is
// raised as the pool is made (ADD_POOL). See "Open-world spawns" in docs/RE-NOTES.md. No game or Windows
// code here, so the logic can be tested on its own (more_attackers_selftest).

#include <cmath>
#include <cstdint>
#include <cstdlib>

namespace tsv::enemies {

// The game's clock (+0x149EDF4) counts 1440 a second.
inline constexpr int64_t kTicksPerSecond = 1440;

// Mid hook on `mov [rsi+0x10C0], eax` at +0x9FD511: eax is the clock time at which the pool
// (rsi) may spawn again, and ebx the clock when it was worked out (+0x9FD4BC).
inline constexpr uintptr_t kCooldownAt = 0x9FD511;
// Mid hooks on `cmp [pawn count], eax`: eax is SUPPRESS_NEW_SYSTEMICS_NPC_THRESHOLD
// (manager +0x1D0) at +0x9FA63F, and UNSPAWN_SYSTEMICS_NPC_THRESHOLD (+0x1D4) at +0x9FF3D1.
inline constexpr uintptr_t kSuppressAt = 0x9FA63F;
inline constexpr uintptr_t kUnspawnAt = 0x9FF3D1;
inline constexpr uintptr_t kPawnCount = 0x33C9648;  // int: every spawned pawn (inferred)
inline constexpr uintptr_t kClock = 0x149EDF4;
// Mid hook in the pool's constructor (+0x9F2070, its only caller ADD_POOL at +0x9F4368),
// at `mov ebx,r8d` (+0x9F2086): r9d is how many groups of the pool may live at once
// (pool+0x28). The constructor makes the pool's slots (+0x1048, 0x50 bytes each) for
// that many, so it is raised there, before they are made, and never later.
inline constexpr uintptr_t kPoolMadeAt = 0x9F2086;

// "<how often> <how many> <groups>", all optional.
inline constexpr float kDefaultOften = 8.0f;   // cooldowns are an eighth as long
inline constexpr float kDefaultMany = 4.0f;    // four times the pawns before spawning stops
inline constexpr float kDefaultGroups = 2.0f;  // each pool keeps twice the groups alive
inline constexpr float kMostOften = 20.0f;
inline constexpr float kMostMany = 10.0f;
inline constexpr float kMostGroups = 4.0f;
inline constexpr int32_t kMostLive = 32;      // groups of one pool, after raising
inline constexpr int64_t kLeastWait = 720;    // half a second: no cooldown is made shorter

struct Settings {
    float often = kDefaultOften;
    float many = kDefaultMany;
    float groups = kDefaultGroups;
};

// 1 is the game's own; less than 1 is 1, more than the most is the most.
inline float Valid(float value, float fallback, float most) {
    if (!std::isfinite(value)) {
        return fallback;
    }
    return value < 1.0f ? 1.0f : (value > most ? most : value);
}

inline Settings Parse(const char* text) {
    Settings s;
    if (!text) {
        return s;
    }
    const char* at = text;
    float read[3] = {};
    int n = 0;
    while (n < 3 && *at) {
        char* end = nullptr;
        const float value = std::strtof(at, &end);
        if (end == at) {
            ++at;
            continue;
        }
        read[n++] = value;
        at = end;
    }
    if (n > 0) s.often = Valid(read[0], kDefaultOften, kMostOften);
    if (n > 1) s.many = Valid(read[1], kDefaultMany, kMostMany);
    if (n > 2) s.groups = Valid(read[2], kDefaultGroups, kMostGroups);
    return s;
}

// When the pool may spawn again: `until` is the game's, `now` the clock it started from.
// The wait is divided by `often`, but is never less than half a second (or the game's
// own, if that is less).
inline int32_t Cooldown(int32_t until, int32_t now, float often) {
    const int64_t wait = static_cast<int64_t>(until) - now;
    if (wait <= 0 || !(often > 1.0f)) {
        return until;
    }
    int64_t shorter = static_cast<int64_t>(static_cast<double>(wait) / often + 0.5);
    const int64_t least = wait < kLeastWait ? wait : kLeastWait;
    if (shorter < least) {
        shorter = least;
    }
    const int64_t result = static_cast<int64_t>(now) + shorter;
    return result > INT32_MAX ? INT32_MAX : (result < INT32_MIN ? INT32_MIN : static_cast<int32_t>(result));
}

// A pawn threshold, multiplied. The game's "no limit" (INT32_MAX) and nonsense stay as they
// are.
inline int32_t Threshold(int32_t game, float many) {
    if (game <= 0 || game == INT32_MAX || !(many > 1.0f)) {
        return game;
    }
    const double raised = std::ceil(static_cast<double>(game) * many);
    return raised >= static_cast<double>(INT32_MAX) ? INT32_MAX : static_cast<int32_t>(raised);
}

// How many groups of a pool may live at once, multiplied, but no more than kMostLive (or
// the game's own, if that is more). The game's 0, nonsense and "no limit" (INT32_MAX: the
// pool has no slots) stay as they are.
inline int32_t Live(int32_t game, float groups) {
    if (game <= 0 || game == INT32_MAX || !(groups > 1.0f)) {
        return game;
    }
    const double raised = std::ceil(static_cast<double>(game) * groups);
    const int32_t most = game > kMostLive ? game : kMostLive;
    return raised >= static_cast<double>(most) ? most : static_cast<int32_t>(raised);
}

// In the mod (MoreEnemies.cpp). base: the game's image. Each hook is made only if the
// game's code there is as expected.
void Install(uintptr_t base);
void Remove();
// From the control thread: whether more_enemies.txt is there, and what it asks for.
void Set(bool on, const Settings& settings);

}  // namespace tsv::enemies

#include "game/IntroHorde.h"

namespace tsv::enemies {

// More enemies in the big story battles (intro_horde.txt, IntroHorde.h). Install() also
// readies its two hooks (a roster starts, a roster ends), which only keep a list of rosters.
// From the control thread: whether intro_horde.txt is there, and what it asks for.
void SetHorde(bool on, const horde::Settings& settings);
// The game thread, each camera update: the player's eye (world, cm) and where the head looks
// (radians, 0 is +X), and whether Jin is played (not a cutscene or a menu). Counts the fight
// four times a second and adds a wave when one is due.
void HordeTick(const float eye[3], float yaw, bool playing);
// A story big battle is on (intro_horde.txt): Jin's hits on its Mongols do less (they are
// tougher), and the allies fall at a touch (the owner, bout 167: "just Jin and the other guy").
inline constexpr float kHordeTough = 3.0f;  // Jin's damage on story-battle enemies, divided
// The game's damage function (HitLog.cpp's hook at its start, any thread): in a big battle a
// Mongol's hit on a samurai ally near Jin does <ally harm> times the damage (IntroHorde.h
// Harms). Also notes the samurai the Mongols hit, to count the allies.
void HordeHit(uintptr_t target, uintptr_t hit);
// legends_enemies.txt's probe P4 (LegendsEnemiesGame.cpp), read only. The kinds (an entry's
// first 8 bytes) of the rosters the hooks have seen, each once, with the archetype of a person
// a member of that kind spawned (-1 if none is seen). Returns how many, at most `most`. Any
// thread.
struct RosterKind {
    uint64_t kind = 0;
    int32_t archetype = -1;
};
int RosterKinds(RosterKind* out, int most);
// The game's thread: the spawn manager's answer for `kind` (MaySpawn +0xB93120, a read-only
// lookup; no member is made). False if the horde's code is not as expected (nothing asked).
bool MaySpawnKind(uint64_t kind, bool* answer);
// fortress.txt's counter-attack (FortressGame.cpp, docs/FORTRESS.md), the game's thread: up to
// `n` new members of `roster`, made as the roster's own start makes them (MaySpawn, MakeMember,
// AddToList), from its data's entries in turn starting at `firstEntry`. The caller makes sure
// the roster is live (found this frame in a live encounter's list). Returns how many were made;
// `why` says why fewer. Nothing if the horde's code is not as expected (intro_horde.txt need
// not be on: only its byte checks and roster hooks are used).
int ReinforceRoster(uintptr_t roster, int n, int firstEntry, const char** why);
// legends_enemies.txt `spawn` (LegendsEnemiesGame.cpp), the game's thread. Makes one member
// of `kind` in a tracked roster with a living hostile fighter within `nearCm` of `jinAt`: a
// copy of that fighter's roster entry with its kind (first 8 bytes) set to `kind`, made and
// listed as the roster's start does (MakeMember, AddToList). Nothing is made unless the spawn
// manager may spawn `kind` (MaySpawn). Returns the member, or 0 with `why` saying why not.
// Members that have no person after horde::kAppearMs are taken out again (CheckKindMade).
uintptr_t MakeOfKind(uint64_t kind, const float jinAt[3], float nearCm, const char** why);
// The members MakeOfKind made: those that appeared (their person is written to `appeared`, at
// most `most`, each once), those that never did taken out of their roster. Returns how many
// appeared now; `alive` (optional) how many of them are up.
int CheckKindMade(uintptr_t* appeared, int most, int* alive);
// Any thread: whether the last fight the horde counted is a big battle. Unlike the damage
// rule's flag, it stays through the battle's cutscenes, until the fight is over or
// intro_horde.txt is off (steady render's distance caps, SteadyRender.h).
bool HordeBigBattle();

// Ghost Host's visible clones (GhostHost.h "visible", GhostClones.cpp), through the rosters the
// horde's hooks keep (always kept, intro_horde.txt or not). The game thread (the camera update).
struct CloneDonor {
    uintptr_t roster = 0;
    uintptr_t member = 0;    // the member seen
    uintptr_t person = 0;    // its person now
    uint64_t kind = 0;       // its entry's first 8 bytes
    int32_t archetype = -1;
    int32_t faction = -1;    // +0x3670
    int32_t relation = -1;   // +0x367C, the hero relationship
    float at[3] = {};
    bool alive = false;
    bool fighter = false;    // not a villager or an animal
    bool heroTeam = false;   // its team byte is the hero's
    bool maySpawn = false;   // the spawn manager takes its kind now
};
// One donor a roster with a person in the world now (its member nearest `around`), at most
// `most`; the nearest rosters first. 0 if the horde's code is not as expected.
int CloneDonors(const float around[3], CloneDonor* out, int most);
// The roster member `person` is, or 0 (and its roster in `roster`).
uintptr_t RosterMemberOf(uintptr_t person, uintptr_t* roster);
// A new member of `roster` made from the entry `member` was made from, as the roster's start
// makes one (MaySpawn, MakeMember, AddToList). 0 and `why` if not.
uintptr_t MakeClone(uintptr_t roster, uintptr_t member, const char** why);
// The person of a member we made (0 until it appears).
uintptr_t ClonePerson(uintptr_t member);
// Takes a member we made out of its roster again and lets it go (its person with it, if the
// game takes it away: the research's live check).
bool ReleaseClone(uintptr_t roster, uintptr_t member);

}  // namespace tsv::enemies
