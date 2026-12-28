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

#include "game/AnimalKind.h"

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

// "<how often> <how many> <groups>", all optional, then words (each optional, any order):
// `size <x>` (the members of each systemic group and ambush, multiplied), `garrison <x>`
// (camps, occupied places, roadblocks, story rosters), `animals <x>` (the hostile animals of a
// group with no hostile people: bears, wolves, boars, Oni dogs; 2026-12-09), `cap <n>` (the most members the mod
// added that live at once), `fps <n>` (no new member while the game makes fewer frames a
// second), `person <0|1>` (0: members only, their people never asked; 2026-12-10). The owner's
// "triple everything" (2026-12-08): "48 24 12 size 3 garrison 3".
// The mod owns these (2026-12-09, the owner: the spawn system is the mod's, not the
// launcher's): an empty more_enemies.txt, or one with no numbers, is the owner's "triple
// everything". Before, the launcher wrote "16 8 4" into the file at every launch, over the
// owner's own "48 24 12 size 3 garrison 3" (bout 243: no extra enemies, size was 1).
// War scale (2026-12-09 evening, the owner in the headset: "Triple the enemies, make it crazy,
// it needs to look like a war is actually taking place ... triple the bears"): every number of
// the "triple everything" of 2026-12-08 tripled again or doubled: "96 48 24 size 9 garrison 9
// animals 3".
// Rolled back for the 0.2 release (2026-12-09 night, fix/crash-2025): the only two sessions that
// ran the war scale both crashed in the game's main tick with its heap corrupted (bout 267: a
// broken small-block free list at +0xE944F6, 10 ms after a look that retired four never-appeared
// members of one roster; bout 268: a garbage entry in the render device's release list at
// +0x4FEEFF); the sessions at "triple everything" before them did not. The defaults are the
// tested 2026-12-08 scale again, and the war text the mod wrote into folders this evening
// (kShippedWar) is read as them (ParseFile). The raised limits stay: a player's own text may
// still ask for the war scale.
inline constexpr float kDefaultOften = 48.0f;  // cooldowns are a 48th as long (half a second at least)
inline constexpr float kDefaultMany = 24.0f;   // 24 times the pawns before spawning stops
inline constexpr float kDefaultGroups = 12.0f; // each pool keeps 12 times the groups alive
inline constexpr float kDefaultSize = 3.0f;      // systemic groups and ambushes tripled
inline constexpr float kDefaultGarrison = 3.0f;  // camps, garrisons, story rosters tripled
inline constexpr float kDefaultAnimals = 1.0f;   // hostile animals: the game's own (x3 untested)
inline constexpr const char* kShippedText = "48 24 12 size 3 garrison 3\n";
inline constexpr const char* kShippedOld = "48 24 12 size 3 garrison 3";
inline constexpr const char* kShippedWar = "96 48 24 size 9 garrison 9 animals 3";
// Raised 2026-12-08 ("triple the zones"), then 2026-12-09 (war scale). Cooldowns stop at half a
// second anyway (kLeastWait: 4..5 s pools are there from 8 on). The pawn thresholds (the game's
// SUPPRESS/UNSPAWN_SYSTEMICS_NPC_THRESHOLD, 30 and 40 pawns) are plain limits the game compares
// with its pawn count: x48 is no limit in practice; the frame-rate guard and the mod's cap keep
// the mod's own members in check. The pool's count only sizes the slots its constructor makes
// (0x50 bytes each), so 192 is 15 KB a pool.
inline constexpr float kMostOften = 100.0f;
inline constexpr float kMostMany = 50.0f;
inline constexpr float kMostGroups = 24.0f;
inline constexpr int32_t kMostLive = 192;     // groups of one pool, after raising
inline constexpr int64_t kLeastWait = 720;    // half a second: no cooldown is made shorter

// The members of a group (GroupWanted and below): 1 is the game's own.
inline constexpr float kMostSize = 12.0f;
inline constexpr int kDefaultGroupCap = 48;   // ours alive (and waiting to appear) at once (150 crashed)
inline constexpr int kMostGroupCap = 300;
// No new member while the game makes fewer frames a second (its own clock's frames, not the
// headset's). 50, not 60 (2026-12-09): the owner's game runs 77-160, but a 72 Hz headset with
// the game held near it dips under 60 in fights, and every batch then waited.
inline constexpr float kDefaultGroupFps = 50.0f;
inline constexpr float kMostGroupFps = 144.0f;

struct Settings {
    float often = kDefaultOften;
    float many = kDefaultMany;
    float groups = kDefaultGroups;
    float size = kDefaultSize;          // systemic groups and ambushes
    float garrison = kDefaultGarrison;  // camps, occupied places, roadblocks, story rosters
    float animals = kDefaultAnimals;    // hostile animals (a group with no hostile people)
    int cap = kDefaultGroupCap;
    float fps = kDefaultGroupFps;
    // `person 0`: the mod's members only, their people never asked of the game (as before
    // 2026-12-10; docs/SPAWN-NEVER-APPEARS.md). On otherwise.
    bool person = true;
};

// 1 is the game's own; less than 1 is 1, more than the most is the most.
inline float Valid(float value, float fallback, float most) {
    if (!std::isfinite(value)) {
        return fallback;
    }
    return value < 1.0f ? 1.0f : (value > most ? most : value);
}

inline bool WordIs(const char* at, const char* end, const char* word) {
    size_t n = 0;
    while (word[n]) ++n;
    if (static_cast<size_t>(end - at) != n) return false;
    for (size_t i = 0; i < n; ++i) {
        char c = at[i];
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        if (c != word[i]) return false;
    }
    return true;
}

inline Settings Parse(const char* text) {
    Settings s;
    if (!text) {
        return s;
    }
    const char* at = text;
    float read[3] = {};
    int n = 0;
    auto letter = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; };
    while (*at) {
        if (*at == '#') {  // a note, to the line's end
            while (*at && *at != '\n') ++at;
            continue;
        }
        if (letter(*at)) {
            const char* word = at;
            while (letter(*at)) ++at;
            const char* wordEnd = at;
            const bool size = WordIs(word, wordEnd, "size");
            const bool garrison = WordIs(word, wordEnd, "garrison");
            const bool animals = WordIs(word, wordEnd, "animals");
            const bool cap = WordIs(word, wordEnd, "cap");
            const bool fps = WordIs(word, wordEnd, "fps");
            const bool person = WordIs(word, wordEnd, "person");
            if (!size && !garrison && !animals && !cap && !fps && !person) {
                // "inf" and "nan" are numbers (as before); other words are passed over.
                char* end = nullptr;
                const float value = std::strtof(word, &end);
                if (end > word && n < 3) {
                    read[n++] = value;
                    at = end;
                }
                continue;
            }
            while (*at == ' ' || *at == '\t' || *at == '=' || *at == ':') ++at;
            char* end = nullptr;
            const float value = std::strtof(at, &end);
            if (end == at) {
                continue;  // a word with no number: nothing
            }
            at = end;
            if (size) s.size = Valid(value, kDefaultSize, kMostSize);
            if (garrison) s.garrison = Valid(value, kDefaultGarrison, kMostSize);
            if (animals) s.animals = Valid(value, kDefaultAnimals, kMostSize);
            if (person) s.person = !(std::isfinite(value) && value == 0.0f);
            if (cap) {
                s.cap = !std::isfinite(value) ? kDefaultGroupCap
                        : value < 1.0f       ? 1
                        : value > static_cast<float>(kMostGroupCap)
                            ? kMostGroupCap
                            : static_cast<int>(value);
            }
            if (fps) {
                s.fps = !std::isfinite(value) ? kDefaultGroupFps
                        : value < 0.0f       ? 0.0f
                        : value > kMostGroupFps ? kMostGroupFps
                                                : value;
            }
            continue;
        }
        char* end = nullptr;
        const float value = std::strtof(at, &end);
        if (end == at) {
            ++at;
            continue;
        }
        if (n < 3) read[n++] = value;
        at = end;
    }
    if (n > 0) s.often = Valid(read[0], kDefaultOften, kMostOften);
    if (n > 1) s.many = Valid(read[1], kDefaultMany, kMostMany);
    if (n > 2) s.groups = Valid(read[2], kDefaultGroups, kMostGroups);
    return s;
}

// The file's text as the mod reads it: a text the mod shipped (kShippedOld, or the war scale's
// kShippedWar of 2026-12-09 evening, however spaced) is today's defaults, so a folder the mod
// wrote this evening is back at the tested scale; any other text is the player's own.
inline bool SameWords(const char* a, const char* b) {
    auto skip = [](const char*& p) {
        while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') ++p;
    };
    if (!a || !b) return false;
    for (;;) {
        skip(a);
        skip(b);
        if (!*a || !*b) return !*a && !*b;
        while (*a && *b && *a != ' ' && *a != '\t' && *a != '\r' && *a != '\n') {
            if (*a != *b) return false;
            ++a;
            ++b;
        }
        const bool aEnd = !*a || *a == ' ' || *a == '\t' || *a == '\r' || *a == '\n';
        const bool bEnd = !*b || *b == ' ' || *b == '\t' || *b == '\r' || *b == '\n';
        if (!aEnd || !bEnd) return false;
    }
}
inline Settings ParseFile(const char* text) {
    return SameWords(text, kShippedOld) || SameWords(text, kShippedWar) ? Settings{} : Parse(text);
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
// battlefield.txt's dead_cap (BattlefieldDead.h step A; 0 off), any thread: the pool constructor's
// hook gives the JapaneseDead pool that many slots, with more_enemies.txt on or off. Whether that
// hook is in (the game's code as expected).
void SetDeadCap(int cap);
bool DeadCapHookReady();

}  // namespace tsv::enemies

#include "game/IntroHorde.h"
#include "game/SpawnSystem.h"

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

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
// Made through the spawn system (caller legends, faction Oni): members that have no person after
// its kAppearMs are defeated in their roster by the game's code and left in its list.
uintptr_t MakeOfKind(uint64_t kind, const float jinAt[3], float nearCm, const char** why);
// The same, for the Spirit Dog (SpiritDog.h): caller Spirit, Faction::Ally (turned when it
// appears; its notes are the Spirit caller's).
uintptr_t MakeAllyOfKind(uint64_t kind, const float jinAt[3], float nearCm, const char** why);
// The practice yard's dummies (PracticeYard.h), the game's thread: one member made through the
// spawn system (`caller`, `faction`) from the roster entry of the living hostile fighter of the
// game's nearest Jin (within `nearCm`) whose archetype `takes` allows, in that fighter's roster,
// with the entry's own kind. Returns the member, or 0 with `why`; `donor` (optional) the
// fighter's archetype.
uintptr_t MakeCopyNear(const float jinAt[3], float nearCm, spawnsys::Caller caller,
                       spawnsys::Faction faction, bool (*takes)(int32_t archetype),
                       const char** why, int32_t* donor);
// The members MakeOfKind made that appeared since the last call (their person is written to
// `appeared`, at most `most`, each once; the spawn system's notes). Returns how many; `alive`
// (optional) how many of them are up.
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
    bool heroTeam = false;   // of Jin's side by the game's side test (horde::SideOf), not the
                             // team byte (fix/horde-sides: that byte is the enemies')
    bool maySpawn = false;   // the spawn manager takes its kind now
};
// One donor a roster with a person in the world now (its living member nearest `around`, else the nearest
// dead one), at most
// `most`; the nearest rosters first. 0 if the horde's code is not as expected.
int CloneDonors(const float around[3], CloneDonor* out, int most);
// Whether `roster` is in the mod's list (128 of them, the oldest let go for a new one): only its people are
// donors.
bool TracksRoster(uintptr_t roster);
// The roster member `person` is, or 0 (and its roster in `roster`).
uintptr_t RosterMemberOf(uintptr_t person, uintptr_t* roster);
// A new member of `roster` made from the entry `member` was made from, as the roster's start
// makes one (MaySpawn, MakeMember, AddToList). 0 and `why` if not.
uintptr_t MakeClone(uintptr_t roster, uintptr_t member, const char** why);
// The Oni groups' hosts (OniGroupsGame.cpp), the game's thread: each tracked roster with a living
// hostile fighter of the game's own (not one of the mod's members) within `farCm` of `jinAt`
// (flat): its nearest such member (`member`, his person's place `at`, `cm` from Jin) and how many
// it has living there. At most `most`. 0 if the roster code is not as expected.
struct HostileRoster {
    uintptr_t roster = 0;
    uintptr_t member = 0;
    float at[3] = {};
    float cm = 0.0f;
    int hostile = 0;
};
int HostileRostersNear(const float jinAt[3], float farCm, HostileRoster* out, int most);
// The person of a member we made (0 until it appears).
uintptr_t ClonePerson(uintptr_t member);
// A member we made must go (the spawn system's Release): never taken out of its roster and freed
// (bout 241's crash, the game's AI keeps weak pointers to a fight's members): one that never
// appeared is retired in its roster, one whose person lives is defeated by the game's own code.
// Returns what was done, for the log.
const char* ReleaseClone(uintptr_t roster, uintptr_t member);

// --- Bigger groups (more_enemies.txt `size` and `garrison`, 2026-12-08) -----------------------
//
// The owner: "whatever number they spawn in a group, triple it". A group's members are the
// members of its rosters (CRoster, IntroHorde.h): the roster's start makes one member for each
// entry of its data, and that is the only place a group's count is decided [static: +0xB4A890's
// loop over [roster+0x28]+0x50 / +0x58]. The systemic manager spawns a prefab (a pool's live
// slot) whose rosters start then; camps and story fights start their encounters' rosters.
// The census of bouts 2026-12-04..08 had every enemy near Jin in a tracked roster ("N allies,
// N enemies ... (N and 0 not in a roster)": the horde's team byte reads them all as allies,
// see docs/RE-NOTES.md "Group members"). So each group gets more members the way the horde
// adds them: copies of its own hostile members' entries (MaySpawn, MakeMember, AddToList),
// appearing where the game spawns that entry. A group is "systemic" if it first appears near a
// live slot of a systemic pool (pool+0x1048, its place +0x20), or started within
// kSystemicWindowMs of a pool's live count rising; else it is a garrison. Pure part here
// (tested in more_attackers_selftest); the rest in MoreEnemies.cpp (GroupTick).
namespace groups {

inline constexpr int32_t kDogArchetype = 4;

// Wildlife (2026-12-09): a roster near Jin whose game members there are hostile animals only
// (bears, wolves, boars, Oni dogs: the game's wildlife fights and animal ambushes), copied as the
// people are, x `animals`.
enum class Kind : uint8_t { Systemic, Garrison, Wildlife };
inline const char* KindName(Kind k) {
    return k == Kind::Systemic ? "systemic" : (k == Kind::Garrison ? "garrison" : "wildlife");
}

inline constexpr int kMostAddedPerGroup = 60;   // ours in one roster, whatever the size
inline constexpr int kBatch = 2;                 // the most made in one look (4 crashed, 2026-12-09)
inline constexpr uint64_t kGapMs = 750;          // from one batch to the next (500 crashed)
inline constexpr float kNearCm = 20000.0f;       // groups within 200 m of Jin (slots spawn at 120-150 m)
inline constexpr float kSlotNearCm = 6000.0f;    // a group within 60 m of a live slot is systemic
inline constexpr uint64_t kSystemicWindowMs = 8000;
inline constexpr int kMostFailures = 2;          // ours that never appeared: the group gets no more

// How many members to add to a group of `base` (the game's own hostile members seen at once):
// base x (mult - 1), rounded, at most kMostAddedPerGroup. 0 for mult 1 or no members.
inline int Wanted(int base, float mult) {
    if (base <= 0 || !std::isfinite(mult) || !(mult > 1.0f)) {
        return 0;
    }
    const float m = mult > kMostSize ? kMostSize : mult;
    const int want = static_cast<int>(std::floor(static_cast<float>(base) * (m - 1.0f) + 0.5f));
    return want > kMostAddedPerGroup ? kMostAddedPerGroup : (want < 0 ? 0 : want);
}

// How many to make now: what the group still wants, the room under the cap (ours alive and
// waiting to appear), and the batch left. Never negative.
inline int Batch(int wanted, int added, int ours, int cap, int batchLeft) {
    int n = wanted - added;
    if (cap - ours < n) n = cap - ours;
    if (batchLeft < n) n = batchLeft;
    return n > 0 ? n : 0;
}

// A batch is due: the frame rate has room (horde::FrameRate::Room, `fps` 0 is no guard) and
// kGapMs passed since the last.
inline bool Due(bool fpsRoom, uint64_t nowMs, uint64_t lastMs) {
    return fpsRoom && (lastMs == 0 || nowMs >= lastMs + kGapMs);
}

// Whether a roster that started at `startMs` came with a systemic spawn: a pool's live count
// rose within kSystemicWindowMs of it (`rises`, the times seen, 0 unused).
inline bool NearRise(uint64_t startMs, const uint64_t* rises, int n) {
    for (int i = 0; i < n; ++i) {
        const uint64_t r = rises[i];
        if (!r) continue;
        const uint64_t d = r > startMs ? r - startMs : startMs - r;
        if (d <= kSystemicWindowMs) return true;
    }
    return false;
}

// The multiplier of a group of that kind.
inline float Mult(Kind k, float size, float garrison, float animals = 1.0f) {
    return k == Kind::Systemic ? size : (k == Kind::Garrison ? garrison : animals);
}

// The animals a wildlife group copies: those that attack (AnimalKind.h IsHostile) but not the
// dogs (archetype 4: the villages' dogs are in rosters too). Bears are CHorses, the others
// CSteps; both are CStep underneath (place, life and health the same fields).
inline bool WildFighter(int32_t archetype) {
    return animal::IsHostile(archetype) && archetype != kDogArchetype;
}

}  // namespace groups
// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P3): its install and removal.
feature::Feature& TableRow();

}  // namespace tsv::enemies
