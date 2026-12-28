#pragma once

// The mod's one spawn system (2026-12-09). The owner: "I still want Mongols, and I want an
// ADDITIONAL enemy spawn that spawns Oni ... two different enemy groups spawned concurrently.
// This may require decoupling the spawn system and creating an entirely new class."
//
// Before, five callers each made roster members their own way and kept their own lists:
// bigger groups (more_enemies.txt size/garrison, g_groupOurs), the story horde
// (intro_horde.txt, g_extras), legends_enemies.txt `spawn` (g_kindMade), the fortress's
// counter-attack (fortress.txt, nothing kept) and Ghost Host's clones (ghost_host.txt
// visible, freed again by ReleaseClone: the take-out that crashed bout 241). Now every member
// the mod makes goes through one path, Spawn (SpawnSystem.cpp): the game's MaySpawn, MakeMember
// and AddToList, as the roster's own start makes one (docs/RE-NOTES.md "Group members"); and
// into one registry: who asked (the caller), its faction, its roster, when it was made, whether
// its person appeared and is alive. Members that never appear are retired for everyone the same
// way (defeated in their roster by the game's own code, never taken out: RetireUnspawned); a
// member that must go while its person lives (a clone sent away) is defeated by the game's own
// "defeat this member" (+0x9455A0), never freed. One cap on the mod's members alive or waiting,
// one frame-rate guard and one budget (a token bucket) for all background callers; event-driven
// callers (the fortress's wave, a cast's clones) are counted but not refused by them.
//
// Factions (Faction): Mongol is the game's own (its systemic pools and camps spawn them as
// ever, the groups multiplier copies them); Oni is the mod's (OniGroups.h spawns Oni groups of
// their own, legends `spawn` adds Oni to a fight). More can be added: the registry, the log and
// the counts are per faction. Both factions are hostile to Jin. They do not fight each other: an
// Oni group is a roster of the systemic pools made Oni at its start (OniGroups.h: its own roster
// and encounter, made by the game), of the same hostile side as the Mongols.
//
// The death feed (Deaths, Watch): every hostile person near Jin the system saw alive and then
// dead, with its faction and place, and every mod member's death; for the loot drops
// (feat/gear-slice) and anything else that wants "an enemy died, of which faction".
//
// The pure part is here (spawn_system_selftest); the game side is SpawnSystem.cpp.

#include <cmath>
#include <cstdint>
#include <cstring>

#include "game/AnimalKind.h"
#include "game/SpawnView.h"

namespace tsv::spawnsys {

// --- Factions ---------------------------------------------------------------------------------

// Ally (2026-12-09, docs/JUTSU.md 3): the mod's members on Jin's side, Ghost Host's clones. Not
// hostile: the census does not watch them, their deaths are not in the death feed (so no gear
// drops, no Oni counts), and they stay allies after their Release (Released, IsAllyPerson).
enum class Faction : uint8_t { Mongol, Oni, Ally, Count };
inline constexpr int kFactions = static_cast<int>(Faction::Count);

inline const char* FactionName(Faction f) {
    switch (f) {
        case Faction::Mongol: return "Mongol";
        case Faction::Oni: return "Oni";
        case Faction::Ally: return "Ally";
        default: return "?";
    }
}

// Hostile to Jin: in the census and the death feed.
inline bool Hostile(Faction f) { return f == Faction::Mongol || f == Faction::Oni; }

// The people of the mod's allies that were released (their members forgotten), so a released
// clone that falls is still known as an ally: no death in the feed, no gear drop. The oldest go.
class Released {
public:
    static constexpr int kSize = 32;
    void Add(uintptr_t person) {
        if (!person || Has(person)) return;
        at_[next_] = person;
        next_ = (next_ + 1) % kSize;
    }
    bool Has(uintptr_t person) const {
        if (!person) return false;
        for (uintptr_t p : at_) {
            if (p == person) return true;
        }
        return false;
    }
    void Clear() { *this = Released(); }

private:
    uintptr_t at_[kSize] = {};
    int next_ = 0;
};

// The game's Oni tribe bit of an archetype's flags (LegendsEnemies.h kTribeOni).
inline constexpr uint32_t kTribeOniFlag = 0x8000;

inline bool OniArchetype(int32_t archetype) {
    return animal::Known(archetype) && (animal::Flags(archetype) & kTribeOniFlag) != 0;
}

// A person's faction by his archetype alone (not one of the mod's: the registry knows those).
inline Faction FactionOfArchetype(int32_t archetype) {
    return OniArchetype(archetype) ? Faction::Oni : Faction::Mongol;
}

// --- Callers ----------------------------------------------------------------------------------

// Relief (2026-12-18, Reinforce.h, docs/MACRO-LOOP.md 3.2): the relief director's members, added out
// of view to a contested place's rosters or far out. It answers to the cap and the budget (its waves
// are made a few at a time), but not to the frame-rate guard (PolicyOf, 2026-12-21).
enum class Caller : uint8_t { Groups, Horde, Legends, Oni, Fortress, Clones, Spirit, Overrun, Yard, Followers, Party, Relief, Count };
inline constexpr int kCallers = static_cast<int>(Caller::Count);

inline const char* CallerName(Caller c) {
    switch (c) {
        case Caller::Groups: return "groups";
        case Caller::Horde: return "horde";
        case Caller::Legends: return "legends";
        case Caller::Oni: return "oni";
        case Caller::Fortress: return "fortress";
        case Caller::Clones: return "clones";
        case Caller::Spirit: return "spirit";  // the Spirit Dog (SpiritDog.h), an ally
        case Caller::Overrun: return "overrun";  // overrun.txt towns: the garrisons (Overrun.h)
        case Caller::Yard: return "yard";  // the practice yard's dummies (PracticeYard.h)
        case Caller::Followers: return "followers";  // people on the player's side (FollowerProbe.h)
        case Caller::Party: return "party";  // the hired followers (FollowersGame.h)
        case Caller::Relief: return "relief";  // the relief director's waves (Reinforce.h)
        default: return "?";
    }
}

// Which of the system's limits a caller's requests answer to. Background callers (they make
// members on their own, four times a second) answer to all three; event-driven ones (a wave the
// fortress sends once, the clones of one cast) are counted against the cap, so the background
// yields to them, but are never refused by it: a refused wave or cast is not asked again.
struct Policy {
    bool cap = true;     // the one cap on the mod's members alive or waiting
    bool fps = true;     // the frame-rate guard
    bool budget = true;  // the token bucket
};

// Whether a caller's people must appear out of the onryō's view (SpawnView.h, 2026-12-18): every
// hostile one. The allies (the clones, the Spirit Dog) and the yard's dummies appear where the
// player asked for them, in view.
inline bool MustHide(Caller c, Faction f) {
    // A follower also comes out of view, though an ally: at least SpawnView.h nearestM from the eyes, so one
    // who turns out hostile is never made beside the player (Followers.h).
    if (c == Caller::Party) return true;
    if (c == Caller::Clones || c == Caller::Spirit || c == Caller::Yard || c == Caller::Followers) return false;
    return Hostile(f);
}

inline Policy PolicyOf(Caller c) {
    // The practice yard's three dummies are asked one at a time, by the player's pick; the followers too.
    if (c == Caller::Fortress || c == Caller::Clones || c == Caller::Spirit || c == Caller::Yard ||
        c == Caller::Followers || c == Caller::Party) {
        return Policy{false, false, false};
    }
    // Relief skips the frame-rate guard like the fortress's waves (the owner, 2026-12-21): the guard
    // reads ~30 in play against its 50, so bout 407 refused all 1212 relief requests and no wave ever
    // came. Unlike the fortress it keeps the cap and the budget: a wave is made a few at a time and
    // never past the mod's 48. Only the spawns are let through; the headset's frame rate is untouched.
    if (c == Caller::Relief) return Policy{true, false, true};
    return Policy{};
}

// --- The budget -------------------------------------------------------------------------------
//
// One bucket for all background callers: kBurst at once at most, refilled at kPerSecond. The
// bigger groups alone made at most 2 a batch every 0.75 s (2.7 a second); the Oni groups and the
// horde now share it.

// Doubled for the war scale (2026-12-09), back to the tested 6 and 4 with it (fix/crash-2025).
inline constexpr float kBudgetBurst = 6.0f;
inline constexpr float kBudgetPerSecond = 4.0f;

// Members that never appeared are retired (the game's defeat) at most this many a look (four
// looks a second), the rest at the next looks (Step keeps answering NeverAppeared until it is
// done): bout 267 crashed with the game's heap corrupted in the same frame as a look that
// retired four never-appeared members of one roster at once (fix/crash-2025).
inline constexpr int kMostRetiresPerLook = 1;
inline bool MayRetire(int retiredThisLook) { return retiredThisLook < kMostRetiresPerLook; }
// And at most one a second over all (2026-12-10: seven at once, then the crash of 16:00:54).
inline constexpr uint64_t kRetireGapMs = 1000;
inline bool RetireDue(uint64_t lastMs, uint64_t nowMs) {
    return lastMs == 0 || nowMs < lastMs || nowMs - lastMs >= kRetireGapMs;
}

class Budget {
public:
    void Refill(uint64_t nowMs) {
        if (at_ && nowMs > at_) {
            tokens_ += static_cast<float>(nowMs - at_) / 1000.0f * kBudgetPerSecond;
            if (tokens_ > kBudgetBurst) tokens_ = kBudgetBurst;
        }
        at_ = nowMs;
    }
    bool Has() const { return tokens_ >= 1.0f; }
    bool Take() {
        if (!Has()) return false;
        tokens_ -= 1.0f;
        return true;
    }
    float tokens() const { return tokens_; }

private:
    float tokens_ = kBudgetBurst;
    uint64_t at_ = 0;
};

// --- Admission --------------------------------------------------------------------------------

// Why a request made nothing: the system's limits (Admit), then the game's answers (Spawn).
enum class Refusal : uint8_t {
    None, NotReady, Cap, Fps, Budget, Full, Paused, RosterBusy,  // the system's
    RosterGone, NoEntry, MayNot, MakeFailed, ForeignKind, Count,  // the game's
};

inline const char* RefusalName(Refusal r) {
    switch (r) {
        case Refusal::None: return "made";
        case Refusal::NotReady: return "the game's roster code is not as expected";
        case Refusal::Cap: return "the mod's members are at the cap (more_enemies.txt cap)";
        case Refusal::Fps: return "the frame rate is under the guard (more_enemies.txt fps)";
        case Refusal::Budget: return "the spawn budget is spent for now";
        case Refusal::Full: return "the spawn registry is full";
        case Refusal::Paused: return "the game is not in play or Jin is down (waits)";
        case Refusal::RosterBusy: return "a member of this roster was just retired (waits)";
        case Refusal::RosterGone: return "the roster is gone";
        case Refusal::NoEntry: return "the member's roster entry was not found";
        case Refusal::MayNot: return "the game's spawn manager refused the kind (MaySpawn)";
        case Refusal::MakeFailed: return "the game made no member (MakeMember)";
        case Refusal::ForeignKind:
            return "its kind is none of the roster's own (an Oni in a host roster of the game's: none "
                   "until the Oni have rosters of their own)";
        default: return "?";
    }
}

// Whether the refusal is one of the system's limits (a wait), not the game's answer.
inline bool Limit(Refusal r) {
    return r == Refusal::Cap || r == Refusal::Fps || r == Refusal::Budget || r == Refusal::Full ||
           r == Refusal::Paused || r == Refusal::RosterBusy;
}

// Whether a request of `caller` may be made now. `ours`: the mod's members alive or waiting
// to appear (all callers); `cap` the one cap; `fpsRoom` the frame rate is over the guard;
// `registryFull` no slot left to keep it in (no member is made that is not kept).
inline Refusal Admit(Caller caller, int ours, int cap, bool fpsRoom, const Budget& budget,
                     bool registryFull) {
    if (registryFull) return Refusal::Full;
    const Policy p = PolicyOf(caller);
    if (p.cap && ours >= cap) return Refusal::Cap;
    if (p.fps && !fpsRoom) return Refusal::Fps;
    if (p.budget && !budget.Has()) return Refusal::Budget;
    return Refusal::None;
}

// --- The registry -----------------------------------------------------------------------------

// A member of ours that never had a person in this long is retired (IntroHorde.h kAppearMs).
inline constexpr uint64_t kAppearMs = 12000;

enum class Life : uint8_t { Waiting, Alive };

// --- The member's person (docs/SPAWN-NEVER-APPEARS.md, 2026-12-10) ----------------------------
//
// Making a member does not make its person: the game makes a roster's people once, from one
// spawn request its start makes for the members it has then, and gives person i to member i
// (+0xB4A530). A member added later never gets one (0 of 138 appeared, 2026-12-10 13:42). So
// Spawn asks the roster's own "make member i's person" (+0xB4BA50 -> +0xB941B0(manager, member,
// 1, 1)), which instantiates the kind's character with no transform, and places it beside a
// living member of the same roster (the donor), as the warp places Jin (PLACE-JIN.md).

// What was asked for a member's person, for the log and the timeout's reason.
enum class Ask : uint8_t {
    NotAsked,  // not asked yet
    Off,       // more_enemies.txt `person 0`: members only (the old way)
    NotReady,  // the game's code for it is not as expected (checked at install)
    NoDonor,   // no member of its roster has a living person to stand beside
    NoIndex,   // the member was not found in its roster's list
    Faulted,   // the game's call faulted
    NoPerson,  // the game's call made no person (its kind's character not loaded?)
    Made,      // the game made a person for it
    EncounterWait,  // its encounter has a roster not loaded: waits (asked again at the next looks)
    NoHold,    // no room to hold its roster (RosterHolds full): no person asked
    NotOwnKind,  // its kind is none of its roster's own entries' (an Oni in a Mongol host)
    NoTemplate,  // its kind's character is not loaded (the game's record has no template)
    Banned,    // its kind or roster made no person or faulted before, or the call faulted twice
    ViewWait,  // no spot near its group out of the onryō's view: waits (asked again at the next looks)
    Count,
};

inline const char* AskName(Ask a) {
    switch (a) {
        case Ask::NotAsked: return "no person was asked";
        case Ask::Off: return "no person asked (more_enemies.txt person 0: members only)";
        case Ask::NotReady: return "no person asked (the game's person code is not as expected)";
        case Ask::NoDonor: return "no person asked (no member of its roster has a living person)";
        case Ask::NoIndex: return "no person asked (the member is not in its roster's list)";
        case Ask::Faulted: return "the game's person call faulted";
        case Ask::NoPerson: return "the game's person call made NO person";
        case Ask::Made: return "the game made a person";
        case Ask::NoHold: return "no person asked (no room to hold its roster)";
        case Ask::NotOwnKind:
            return "no person asked (its kind is none of its roster's own: the game's request never "
                   "makes such a one)";
        case Ask::NoTemplate: return "no person asked (its kind's character is not loaded)";
        case Ask::Banned:
            return "no person asked (its kind or roster failed before, or the person call faulted)";
        case Ask::EncounterWait:
            return "no person asked (its encounter had a roster not loaded all the while)";
        case Ask::ViewWait:
            return "no person asked (no spot near its group out of the onryō's view all the while)";
        default: return "?";
    }
}

// The new person's spot: beside the donor (a living member of the same roster), on the side away
// from Jin, kPersonNearCm to kPersonFarCm off it, spread by `k` (the member's number) over the
// half circle away from Jin so that several do not stand in one place. A little above the donor's
// place (its feet): the game lets him settle. False if a place is not a place.
inline constexpr float kPersonNearCm = 150.0f;
inline constexpr float kPersonFarCm = 300.0f;
inline constexpr float kPersonAboveCm = 10.0f;
inline constexpr float kMostWorldCm = 2000000.0f;  // |x|, |y| (PlaceJin.h kMostAcross)
inline constexpr float kMostHeightCm = 200000.0f;  // |z|

inline bool PlaceOk(const float p[3]) {
    return p && std::isfinite(p[0]) && std::isfinite(p[1]) && std::isfinite(p[2]) &&
           std::fabs(p[0]) <= kMostWorldCm && std::fabs(p[1]) <= kMostWorldCm &&
           std::fabs(p[2]) <= kMostHeightCm && !(p[0] == 0.0f && p[1] == 0.0f && p[2] == 0.0f);
}

inline bool PersonSpot(const float donor[3], const float jin[3], int k, float out[3]) {
    if (!out || !PlaceOk(donor)) return false;
    float dx = 1.0f, dy = 0.0f;  // away from Jin; any way if Jin is not known or on the donor
    if (jin && PlaceOk(jin)) {
        const float ax = donor[0] - jin[0], ay = donor[1] - jin[1];
        const float len = std::sqrt(ax * ax + ay * ay);
        if (len > 1.0f) {
            dx = ax / len;
            dy = ay / len;
        }
    }
    // 0, +45, -45, +90, -90 degrees from "away", then again further out.
    static constexpr float kTurns[5] = {0.0f, 0.785398f, -0.785398f, 1.570796f, -1.570796f};
    const int i = k < 0 ? 0 : k;
    const float turn = kTurns[i % 5];
    const float steps = static_cast<float>((i / 5) % 4);  // 0..3
    const float dist = kPersonNearCm + (kPersonFarCm - kPersonNearCm) * steps / 3.0f;
    const float c = std::cos(turn), s = std::sin(turn);
    const float ux = dx * c - dy * s, uy = dx * s + dy * c;
    out[0] = donor[0] + ux * dist;
    out[1] = donor[1] + uy * dist;
    out[2] = donor[2] + kPersonAboveCm;
    return PlaceOk(out);
}

// The matrix SetWorldMatrix takes (16 floats, rows: the x, y, z axes, then the place): the
// donor's axes (he faces as his group does) if they are axes, else upright facing +x.
inline void PersonMatrix(const float* donor, const float at[3], float m[16]) {
    bool axes = donor != nullptr;
    for (int r = 0; axes && r < 3; ++r) {
        const float* a = donor + r * 4;
        const float len = std::sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
        axes = std::isfinite(len) && len > 0.9f && len < 1.1f;
    }
    for (int i = 0; i < 16; ++i) m[i] = 0.0f;
    if (axes) {
        for (int r = 0; r < 3; ++r) {
            for (int c = 0; c < 3; ++c) m[r * 4 + c] = donor[r * 4 + c];
        }
    } else {
        m[0] = m[5] = m[10] = 1.0f;
    }
    m[12] = at[0];
    m[13] = at[1];
    m[14] = at[2];
    m[15] = 1.0f;
}

// The persons asked of the game at most this many a look (four looks a second), the rest at the
// next looks: each makes a character, so they are paced as the retirements are (bout 267). 8 a
// second is twice the budget's 4, so the waiting ones do not pile up.
inline constexpr int kMostPersonsPerLook = 2;
inline bool MayAskPerson(int askedThisLook) { return askedThisLook < kMostPersonsPerLook; }

// Whether a member's person may be asked now: never asked, or waiting for its encounter or for a
// spot out of view.
inline bool WantsPerson(Ask a) { return a == Ask::NotAsked || a == Ask::EncounterWait || a == Ask::ViewWait; }

// The crash of 2026-12-10 14:49:18 (test/combined-2026-12-10b): the encounter's combat director
// (+0xA60DB0 -> +0xA62500 -> +0xA4B5A0) walks its encounter's rosters ([encounter+0x740], count
// +0x748) and reads each one's members (+0x220) with no null test; one entry was null (a roster
// not loaded: the encounter's "spawned and ready" +0x8B9430 does test for null, so such entries
// are the game's own before it is ready). So a person is asked only while every roster of its
// encounter is there (both lists, +0x740 and +0x758), and a person that appeared is kept only
// while that stays so. `isRoster` says whether an entry is a live roster.
inline constexpr int kMostEncounterRosters = 256;

template <typename IsRoster>
inline bool EncounterClean(const uintptr_t* entries, int count, IsRoster isRoster) {
    if (count < 0 || count > kMostEncounterRosters) return false;
    if (count > 0 && !entries) return false;
    for (int i = 0; i < count; ++i) {
        if (!entries[i] || !isRoster(entries[i])) return false;
    }
    return true;
}

// No roster is held by the mod (2026-12-10, crash 8 at +0xB4C089, 17:16:47): e4720deb took a
// reference on every roster of an encounter with our people (`RosterHolds`) so that none could
// die while listed. But a roster the game tears down with its world (Jin dead, the world
// unloading) has parts that go with their owners whatever its count; kept alive by our reference,
// its own end later read them freed ([roster+0xF0] garbage, in its request's release,
// +0xB4AF1E -> +0xB49A40 -> +0xB4D0B0 -> +0xB4BC10). The rosters went null under the director
// only after the game's defeat of a member of ours (crashes 1 to 7), which the mod no longer
// calls (LeaveMember), so the holds are gone.

// A never-appeared member whose encounter stays half loaded is not defeated; after kLeaveMs from
// its making it is left to the game as it is (forgotten).
inline constexpr uint64_t kLeaveMs = 60000;
inline bool LeaveUnretired(uint64_t madeMs, uint64_t nowMs) {
    return nowMs >= madeMs && nowMs - madeMs >= kLeaveMs;
}

// Crash 5 (16:14:53, e4720deb): 20 ms after an Oni person was made in a Mongol host roster and
// its sibling's call made NO person. Every crash so far had an Oni member of a host roster just
// before it. The game's own request only makes people of its roster's own entries, from
// characters it has loaded; so does the mod now: a person is asked only for a kind that is one of
// its roster's own entries' (PersonAllowed), whose character record has a template, and never
// again for a kind or a roster whose call made none or faulted; two faults turn persons off.
template <int N>
class Bans {
public:
    void Add(uint64_t v) {
        if (!v || Has(v)) return;
        at_[next_] = v;
        next_ = (next_ + 1) % N;
    }
    bool Has(uint64_t v) const {
        if (!v) return false;
        for (uint64_t x : at_) {
            if (x == v) return true;
        }
        return false;
    }

private:
    uint64_t at_[N] = {};
    int next_ = 0;
};

inline constexpr int kMostPersonFaults = 2;

// Whether a person may be asked: its kind one of its roster's own, not banned, faults under the most.
inline Ask PersonAllowed(bool ownKind, bool kindBanned, bool rosterBanned, int faults) {
    if (faults >= kMostPersonFaults || kindBanned || rosterBanned) return Ask::Banned;
    if (!ownKind) return Ask::NotOwnKind;
    return Ask::NotAsked;  // allowed
}

// Crash 6 (16:24:43.109, e95a2c05, +0x8CCC1B): the game's walk of all its encounters (the list
// at +0x34D8D50, next +0x670, calling vtable +0x270 or +0x268 by state +0x5A8) met an encounter
// whose vtable was 0: one destroyed while still listed. Jin was down (`death is final`, the world
// map screen going), and in that same look the mod made two persons, defeated a member and added
// two more to the same roster. The spawn system now touches the game (persons, defeats, members,
// letting rosters go) only while the game is in play and Jin lives, and kCalmMs after that came
// back (Calm).
inline constexpr uint64_t kCalmMs = 3000;

class Calm {
public:
    void Update(bool ok, uint64_t nowMs) {
        if (!ok) {
            since_ = 0;
        } else if (!since_) {
            since_ = nowMs ? nowMs : 1;
        }
    }
    bool Ok(uint64_t nowMs) const { return since_ && nowMs >= since_ && nowMs - since_ >= kCalmMs; }

private:
    uint64_t since_ = 0;
};

// The rosters a member of ours was just retired from (or let go of): no member is added to one of
// them for kBusyMs (crash 6: a defeat and two additions in one roster in one look).
inline constexpr uint64_t kBusyMs = 2000;

class BusyRosters {
public:
    static constexpr int kSize = 32;
    void Add(uintptr_t roster, uint64_t nowMs) {
        if (!roster) return;
        at_[next_] = {roster, nowMs};
        next_ = (next_ + 1) % kSize;
    }
    bool Busy(uintptr_t roster, uint64_t nowMs) const {
        for (const Entry& e : at_) {
            if (roster && e.roster == roster && nowMs >= e.ms && nowMs - e.ms < kBusyMs) return true;
        }
        return false;
    }

private:
    struct Entry {
        uintptr_t roster = 0;
        uint64_t ms = 0;
    };
    Entry at_[kSize] = {};
    int next_ = 0;
};

// A never-appeared member is never defeated by the game's code (crash 7, 16:37:08: the 7th crash
// with an Oni member of a host roster retired just before it): forgotten, left in its roster as it
// is, whatever roster or encounter it is in.
inline bool DefeatUnappeared(bool /*rosterHeld*/) { return false; }

// A member of another kind than its roster's own (an Oni from a Mongol host's entry) is not made
// at all (Refusal::ForeignKind): the game never makes such a member.
inline bool KindAllowed(uint64_t replaced, bool ownKind) { return !replaced || ownKind; }

// --- The cleanup of the members the mod let go (the owner, 2026-12-10) ------------------------
//
// A member LeaveMember forgot stays in its roster's list. It is cleared only when that is
// provably safe:
// (a) the game ends the roster itself (its end, +0xB4AE80, lets every member of its list go:
//     ours with it): the bookkeeping is dropped and the game frees them with the roster;
// (b) a removal from the list while Jin is far (kCleanupFarCm), no person of ours is in the
//     roster, its encounter is gone or idle and the game is calm. (b) needs a call of the game's
//     that takes one member out of a roster's list without recounting or ending it; the roster's
//     code has none (only its constructor +0xB4918C and its end +0xB4AF06 write the count
//     +0x228), so kHaveMemberRemove is false and (b) never runs: (a) only.
inline constexpr float kCleanupFarCm = 25000.0f;
inline constexpr bool kHaveMemberRemove = false;

inline bool ClearFromList(bool haveRemove, float jinCm, bool oursIn, bool encounterIdle, bool calm) {
    return haveRemove && calm && jinCm > kCleanupFarCm && !oursIn && encounterIdle;
}

class LeftMembers {
public:
    static constexpr int kSize = 512;
    struct Entry {
        uintptr_t member = 0;
        uintptr_t roster = 0;
    };
    // Kept (false: none, already kept, or full; `full()` counts those not kept).
    bool Add(uintptr_t member, uintptr_t roster) {
        if (!member || !roster) return false;
        for (const Entry& e : at_) {
            if (e.member == member) return false;
        }
        for (Entry& e : at_) {
            if (!e.member) {
                e = {member, roster};
                return true;
            }
        }
        ++full_;
        return false;
    }
    // The game ended `roster`: its members (ours among them) went with it. How many of ours.
    int RosterEnded(uintptr_t roster) {
        int n = 0;
        for (Entry& e : at_) {
            if (roster && e.roster == roster) {
                e = Entry{};
                ++n;
            }
        }
        return n;
    }
    int count() const {
        int n = 0;
        for (const Entry& e : at_) n += e.member ? 1 : 0;
        return n;
    }
    uint64_t full() const { return full_; }

private:
    Entry at_[kSize] = {};
    uint64_t full_ = 0;
};

// No list of the game's is edited by the mod (2026-12-10, "The game's bookkeeping"): 861c8cdb
// took ended rosters and nulls out of encounters' lists (+0x740/+0x758) the way a member list is
// compacted, but the game never removes a roster from a live encounter's lists (only the
// encounter's destructor, +0x893249, takes them down). The nulls came from our persons keeping an
// encounter going past its group's unload; they now end with their group (MadePeople).

// --- The persons the mod made end with their group (crashes 8 and 10, 17:16:47 and 18:11:40) ---
//
// Both in the world's teardown after Jin's death (+0x9A0AA9 ending the world's root entities with
// +0x849E30, its loop +0x84A150 calling each entity's end, vtable +0x130), each reading an object
// freed before its end ran ([...] = 0x...00000252, the allocator's own words). The game's own
// people belong to their group's spawn request and go with it; the mod's are instantiated by
// +0xB941B0 from the kind's template with no owner and outlived what they were made from. So the
// mod ends its persons itself with the game's own end of an entity tree (+0x849E30: nothing if
// already ended, flag 8 at +0xE2; it unlinks the root from the world's list, which the teardown
// loop relies on): (1) when their roster ends (the end hook runs before the roster lets anything
// go), and (2) when calm play stops (Jin down or dead, out of play, a warp), before the teardown.
class MadePeople {
public:
    static constexpr int kSize = 128;
    struct Entry {
        uintptr_t person = 0;
        uintptr_t roster = 0;
        uintptr_t encounter = 0;  // its roster's encounter when it was made (its group)
    };
    bool Add(uintptr_t person, uintptr_t roster, uintptr_t encounter = 0) {
        if (!person) return false;
        for (const Entry& e : at_) {
            if (e.person == person) return false;
        }
        for (Entry& e : at_) {
            if (!e.person) {
                e = {person, roster, encounter};
                return true;
            }
        }
        ++full_;
        return false;
    }
    // Takes out (into `out`, at most `most`) the persons of `roster` or of `encounter` (its group:
    // any roster of it ending), or all with both 0.
    int Take(uintptr_t roster, uintptr_t encounter, uintptr_t* out, int most) {
        int n = 0;
        for (Entry& e : at_) {
            const bool all = !roster && !encounter;
            const bool mine = (roster && e.roster == roster) || (encounter && e.encounter == encounter);
            if (e.person && (all || mine) && n < most) {
                out[n++] = e.person;
                e = Entry{};
            }
        }
        return n;
    }
    bool Remove(uintptr_t person) {
        for (Entry& e : at_) {
            if (person && e.person == person) {
                e = Entry{};
                return true;
            }
        }
        return false;
    }
    int count() const {
        int n = 0;
        for (const Entry& e : at_) n += e.person ? 1 : 0;
        return n;
    }
    // Whether a person of ours stands in `roster` or in `encounter`'s group.
    bool HasGroup(uintptr_t roster, uintptr_t encounter) const {
        for (const Entry& e : at_) {
            if (e.person && ((roster && e.roster == roster) || (encounter && e.encounter == encounter))) {
                return true;
            }
        }
        return false;
    }
    uint64_t full() const { return full_; }
    template <typename F>
    void ForEach(F f) const {
        for (const Entry& e : at_) {
            if (e.person) f(e);
        }
    }

private:
    Entry at_[kSize] = {};
    uint64_t full_ = 0;
};

// --- No dead slot in a live encounter's roster lists (crash 12, 19:00:46.564) -----------------
//
// An encounter's +0x740 list can name rosters of OTHER groups (its four own rosters are also in
// +0x758; the rest come from data, +0x8970B0 adds to +0x740 alone), and the end of ANY entity
// (+0x848450, from a roster's end +0xB4AE80) clears every weak slot registered with it right
// then (+0x84856E..+0x8485ED), whatever its count: a reference (the holds) does not keep the slot.
// Crash 12: rosters ...D200 and ...D480 ([5], [6] of encounter ...B390000, where two persons of
// ours stood) ended; their own encounter (+0x250) was another, so the end hook neither saw that
// encounter nor ended our persons, and its director walked the two nulls (+0xA49D23).
// So the mod takes an ending roster out of every encounter of ours that lists it, from the end
// hook (before the base end clears the slots), and takes any null out of those encounters at each
// look, the game's own way of taking an entry out of a weak list (+0x8CCF70..+0x8CD00D): each
// later entry moves down one slot with its registration (+0x842890 takes a slot out of an
// object's weak list at +0x10, +0x8427A0 puts one in), the last slot's registration is taken out
// and the count lowered.
//
// `unreg(object, slot)` / `reg(object, slot)` are the game's two calls. Returns whether `index`
// was taken out.
template <typename Unreg, typename Reg>
inline bool WeakRemoveAt(uintptr_t* list, int32_t* count, int index, Unreg unreg, Reg reg) {
    if (!list || !count || index < 0 || index >= *count) return false;
    const int n = *count;
    for (int j = index; j < n - 1; ++j) {
        const uintptr_t old = list[j], next = list[j + 1];
        if (old) unreg(old, &list[j]);
        list[j] = next;
        if (next) reg(next, &list[j]);
    }
    if (list[n - 1]) unreg(list[n - 1], &list[n - 1]);
    list[n - 1] = 0;
    *count = n - 1;
    return true;
}

// Every entry equal to `target` (0: every null) taken out of a weak list (WeakRemoveAt). How many
// went. `ok()` is asked between removals (false: stop, a call faulted).
template <typename Unreg, typename Reg, typename Ok>
inline int WeakTakeOut(uintptr_t* list, int32_t* count, uintptr_t target, Unreg unreg, Reg reg, Ok ok) {
    if (!list || !count || *count < 0 || *count > kMostEncounterRosters) return 0;
    int out = 0;
    for (int i = 0; i < *count && ok();) {
        if (list[i] == target && WeakRemoveAt(list, count, i, unreg, reg)) {
            ++out;
            continue;
        }
        ++i;
    }
    return out;
}

// The encounters to keep null-free, from our persons' table: each person's roster's encounter
// (`encounterOf(roster)`, 0 when its roster or encounter is gone), once each, at most `most`.
template <typename EncounterOf>
inline int OurEncounters(const MadePeople& people, EncounterOf encounterOf, uintptr_t* out, int most) {
    int n = 0;
    people.ForEach([&](const MadePeople::Entry& e) {
        const uintptr_t enc = encounterOf(e.roster);
        if (!enc || n >= most) return;
        for (int i = 0; i < n; ++i) {
            if (out[i] == enc) return;
        }
        out[n++] = enc;
    });
    return n;
}

// Holds again (crash 11, 18:27:06.760, 76796807): the crashing encounter was ours (its director's
// caller frame holds encounter 0x3C7AC498200, the encounter of roster ...EC080 in which two persons
// of ours were made 6.5 s before), and no roster end was seen: a roster of it died with no end
// through the hook. Crash 8 (with holds) and crash 10 (without) share one cause, our persons at
// the world's unload, now ended when calm play stops, so the holds are back: a reference (+8, the
// game's count) on every roster of an encounter in which a person of ours stands, taken when the
// person is made and for any roster that group lists later; let go (calm looks only) once no
// member and no person of ours is in that group and its encounter no longer lists the roster, or
// is gone.
class RosterHolds {
public:
    static constexpr int kSize = 256;
    bool Has(uintptr_t roster) const {
        if (!roster) return false;
        for (uintptr_t r : at_) {
            if (r == roster) return true;
        }
        return false;
    }
    bool Room(int n = 1) const { return count() + n <= kSize; }
    bool Add(uintptr_t roster) {
        if (!roster || Has(roster)) return false;
        for (uintptr_t& r : at_) {
            if (!r) {
                r = roster;
                return true;
            }
        }
        return false;
    }
    bool Remove(uintptr_t roster) {
        for (uintptr_t& r : at_) {
            if (roster && r == roster) {
                r = 0;
                return true;
            }
        }
        return false;
    }
    int count() const {
        int n = 0;
        for (uintptr_t r : at_) n += r ? 1 : 0;
        return n;
    }
    template <typename F>
    void ForEach(F f) const {
        for (uintptr_t r : at_) {
            if (r) f(r);
        }
    }

private:
    uintptr_t at_[kSize] = {};
};

inline bool MayLetGo(bool oursIn, bool listed) { return !oursIn && !listed; }

// --- No roster destroyed before its end (crash 13, 19:29:00.640) ------------------------------
//
// After Jin's final death the world's unload (+0x9A0AA0) ended its root entities with +0x849E30;
// one root, roster ...3980 (its encounter at +0x250 the same as a live roster's), was freed memory
// (header zeroed) and +0xBCFC1D called through its null vtable. Its "ended" bit (+0xE2 & 8, set by
// +0x84A161 right before an entity's end, vtable +0x130) was clear and its +0x90 link (cleared by
// the base end +0x8484EA) still set: the roster was DESTROYED (count 0, vtable +0x10 = +0xB499E0)
// WITHOUT EVER BEING ENDED, while the unload list still had it. The horde's table lost two rosters
// with no end seen at 19:27:21..45, right after persons of ours were made in that encounter, the
// same time the encounter lists of ours had their 2 nulls (a destructor clears weak slots too).
// Crashes 8 and 10 (the unload) and the in-play nulls (9, 11) fit the same event.
// So the roster's destructor is hooked: a roster at count 0 that was never ended is NOT destroyed
// (its count set back to 1 by the mod, the call returns), kept in `RescuedRosters`, and let go
// (the mod's 1 released through the game's release) only once the game has ended it (the unload
// or its group's end): end first, then free, the game's own order. The callers are logged.
enum class RosterFree { Destroy, Rescue };
inline constexpr uint8_t kEndedBit = 8;  // +0xE2
inline RosterFree OnRosterFree(bool isRoster, uint8_t flags, int32_t count, bool room) {
    if (!isRoster || (flags & kEndedBit) || count != 0 || !room) return RosterFree::Destroy;
    return RosterFree::Rescue;
}

class RescuedRosters {
public:
    static constexpr int kSize = 128;
    bool Has(uintptr_t r) const {
        for (uintptr_t x : at_) {
            if (r && x == r) return true;
        }
        return false;
    }
    bool Room() const { return count() < kSize; }
    bool Add(uintptr_t r) {
        if (!r || Has(r)) return false;
        for (uintptr_t& x : at_) {
            if (!x) {
                x = r;
                return true;
            }
        }
        return false;
    }
    // Takes out (into `out`) the rescued rosters `ended(r)` says the game has ended now.
    template <typename Ended>
    int TakeEnded(Ended ended, uintptr_t* out, int most) {
        int n = 0;
        for (uintptr_t& x : at_) {
            if (x && n < most && ended(x)) {
                out[n++] = x;
                x = 0;
            }
        }
        return n;
    }
    int count() const {
        int n = 0;
        for (uintptr_t x : at_) n += x ? 1 : 0;
        return n;
    }

private:
    uintptr_t at_[kSize] = {};
};

// --- The roster's per-member array (crash 13's root, docs/SPAWN-NEVER-APPEARS.md) --------------
//
// A roster keeps one 16-byte entry (two counted pointers) per member at +0x180 (count +0x188,
// capacity +0x194), sized to the member count (+0x228) only when a request links or unlinks
// (+0xB4C07F -> +0xB4D4F0). Members the mod adds after the start are past its end, and the person
// bind's +0xB4C490 (no bounds check) released the two pointers lying there. So:
// 1. after each member the mod adds, the array grows to the member count (the game's resize);
// 2. a net at +0xB4C490 grows it before an index past its end is read (logged: 0 expected);
// 3. the save component's entry write +0xCA3E50 (from +0xB4D920) is skipped for an index past
//    its own array (+0xCA3E30 returns -1 for those, so the game would write out of bounds).
inline constexpr int32_t kMostSlots = 4096;  // a sane roster: never more members than this
// The size the per-member array must grow to after a member is added, or 0 if none.
inline int32_t SlotsGrowTo(int32_t slots, int32_t members) {
    if (members <= 0 || members > kMostSlots || slots < 0) return 0;
    return slots < members ? members : 0;
}
// The net: index `index` is about to be read from an array of `slots` in a roster of `members`.
// The size to grow to first, or 0 if the read is in bounds (or the numbers are not sane: the
// game's code runs unchanged).
inline int32_t SlotsGrowForIndex(int32_t index, int32_t slots, int32_t members) {
    if (index < 0 || slots < 0 || index < slots) return 0;
    const int32_t want = members > index ? members : index + 1;
    return want <= kMostSlots ? want : 0;
}
// The save component's write (+0xCA3E50) runs only for an index inside its array.
inline bool SaveSlotInRange(int32_t index, int32_t count) { return index >= 0 && index < count; }

// --- The roster save component's per-member arrays (the heap corruption of 2026-12-11/12) -------
//
// The roster's entity carries a save component (0x13) with two arrays sized to the member count
// once, by +0xB49CA0: the save slots (+0x20; 16 bytes a member, count +0x38) and the member bytes
// (+0x48; 2 bytes a member: the state, then the +0xC6 flag; count +0x50). The game writes the
// bytes with no bounds check: +0xB4DBF0 the state of EVERY member (at each member's state change,
// so at each death), +0xB4A640 the flag of one. A member of ours is past both arrays, so those
// writes landed in the next heap block (a freed block's free-list link: the crashes at +0xE944B5
// and +0xE949B5). So:
// 1. after each member the mod adds, both arrays grow to the member count (the game's own grow
//    calls, new entries as +0xB49CA0 makes them);
// 2. at each of the three writes, an index past its array grows the arrays first, and is skipped
//    if they could not grow.
// An array the game has not sized yet (count 0) is left alone: +0xB49CA0 sizes it to the whole
// member count, ours included, and would add to it (not size it) if it were not empty.
inline int32_t SaveArrayGrowTo(int32_t count, int32_t members) {
    if (count <= 0 || members <= 0 || members > kMostSlots) return 0;
    return count < members ? members : 0;
}
// At a write: index `index` into an array of `count` in a roster of `members`. The size to grow
// to first, or 0 (in bounds, not sized by the game yet, or an index that is no member's: skipped).
inline int32_t SaveArrayGrowForIndex(int32_t index, int32_t count, int32_t members) {
    if (index < 0 || index < count || index >= members) return 0;
    return SaveArrayGrowTo(count, members);
}
// The capacity the save slots get when they grow: the game's own rule (+0xCA3F20: a power of two,
// at least 8; above 0x200 a quarter more, rounded up to that step).
inline int32_t SaveSlotsCapacity(int32_t want) {
    if (want <= 8) return 8;
    if (want < 0x200) {
        int32_t c = 8;
        while (c < want) c *= 2;
        return c;
    }
    int32_t top = 1;
    while (top * 2 <= want) top *= 2;  // the highest bit of `want`
    const int32_t step = top / 4;
    return (want + step - 1) / step * step;
}

// Calm play stopped since the last look (it was on, it is off): end all the mod's persons now.
inline bool CalmEnded(bool wasCalm, bool calm) { return wasCalm && !calm; }

// A person is asked only once its encounter has been whole for kStableMs without a break.
inline constexpr uint64_t kStableMs = 3000;
inline bool StableFor(uint64_t cleanSinceMs, uint64_t nowMs) {
    return cleanSinceMs && nowMs >= cleanSinceMs && nowMs - cleanSinceMs >= kStableMs;
}

// A person the game made is "appeared" only after kSettleLooks looks in a row with everything it
// needs sound (its vtable a person's, bound to its member, its encounter's rosters all there);
// unsound before or after, it is retired by the game's own defeat (Event::Unsound).
inline constexpr int kSettleLooks = 2;

// A gate for the per-member lines: at most kMemberLines in a kMemberLineMs window; the rest are
// counted (the summary says how many were not written).
inline constexpr int kMemberLines = 12;
inline constexpr uint64_t kMemberLineMs = 10000;

class LineGate {
public:
    bool Allow(uint64_t nowMs) {
        if (!started_ || nowMs < from_ || nowMs - from_ >= kMemberLineMs) {
            started_ = true;
            from_ = nowMs;
            used_ = 0;
        }
        if (used_ < kMemberLines) {
            ++used_;
            return true;
        }
        ++skipped_;
        return false;
    }
    uint64_t skipped() const { return skipped_; }

private:
    bool started_ = false;
    uint64_t from_ = 0;
    int used_ = 0;
    uint64_t skipped_ = 0;
};

struct Member {
    uintptr_t member = 0;   // the game's roster member (0: a free slot)
    uintptr_t roster = 0;
    uintptr_t person = 0;   // once it appeared
    Caller caller = Caller::Groups;
    Faction faction = Faction::Mongol;
    uint32_t group = 0;     // the caller's own tag (an Oni group's number; 0 none)
    uint64_t madeMs = 0;
    uint64_t appearedMs = 0;
    Life life = Life::Waiting;
    float at[3] = {};       // where its person was last seen
    bool atKnown = false;
    Ask ask = Ask::NotAsked;  // what was asked for its person (Spawn)
    uintptr_t madePerson = 0; // the person the game's call returned (Ask::Made)
    bool placed = false;      // that person was placed beside its donor
    int settled = 0;          // looks in a row its person was sound, before it appeared
    bool unsound = false;     // its person was seen unsound (told once, never defeated for it)
    uint64_t cleanSinceMs = 0;  // its encounter whole since (0: not now); a person waits kStableMs
    uint64_t viewWaitMs = 0;    // how long it waited for a spot out of view (SpawnView.h AppearLimitMs)
    uint64_t viewLookMs = 0;    // its last look while waiting so
};

// Its time to appear has run out: kAppearMs from its making, plus its wait for a hidden spot.
inline bool AppearDue(const Member& m, uint64_t nowMs) {
    return nowMs >= m.madeMs && nowMs - m.madeMs >= spawnview::AppearLimitMs(kAppearMs, m.viewWaitMs);
}

// Why a member had no person when its time ran out: what was asked, and what came of it.
inline const char* NeverReason(const Member& m) {
    if (m.ask == Ask::Made && m.settled > 0) {
        return "the game made a person; it was settling and then lost";
    }
    if (m.ask == Ask::Made) {
        return m.placed ? "the game made a person and it was placed, but the member lost it"
                        : "the game made a person (NOT placed), but the member lost it";
    }
    return AskName(m.ask);
}

// What is read of a member now.
struct Look {
    bool rosterLive = true;  // its roster is still a roster
    uintptr_t person = 0;    // the member's person, if it is one
    bool alive = false;      // that person lives (life 0, health above 0)
    float at[3] = {};
    bool atKnown = false;
    bool sound = true;       // its person and its encounter are as the game needs (kSettleLooks)
};

enum class Event : uint8_t { None, Appeared, Died, RosterGone, NeverAppeared, Unsound, Count };

inline const char* EventName(Event e) {
    switch (e) {
        case Event::None: return "none";
        case Event::Appeared: return "appeared";
        case Event::Died: return "died";
        case Event::RosterGone: return "its roster went";
        case Event::NeverAppeared: return "never appeared";
        case Event::Unsound: return "retired unsound";
        default: return "?";
    }
}

// The member's next step. Appeared keeps it (now alive); Died, RosterGone and NeverAppeared end
// it (the slot is freed; NeverAppeared is retired in its roster first, by the game side).
inline Event Step(Member& m, const Look& l, uint64_t nowMs) {
    if (!m.member) return Event::None;
    if (!l.rosterLive) return Event::RosterGone;
    if (l.atKnown) {
        std::memcpy(m.at, l.at, sizeof(m.at));
        m.atKnown = true;
    }
    if (!l.sound) {
        // Never retired by the game's defeat while its encounter is half loaded (the crashes of
        // 16:00:54 and 16:02:18): told once, then kept; one still waiting goes the never-appeared
        // way at its time (its person is there, so it is left to the game, not defeated).
        m.settled = 0;
        const bool first = !m.unsound;
        m.unsound = true;
        if (m.life == Life::Alive && (!l.person || !l.alive)) return Event::Died;
        if (m.life == Life::Waiting && AppearDue(m, nowMs)) {
            return Event::NeverAppeared;
        }
        return first ? Event::Unsound : Event::None;
    }
    if (m.life == Life::Waiting) {
        if (l.person) {
            if (l.alive && ++m.settled < kSettleLooks) return Event::None;  // settling
            m.person = l.person;
            m.appearedMs = nowMs ? nowMs : 1;
            m.life = Life::Alive;
            return l.alive ? Event::Appeared : Event::Died;
        }
        m.settled = 0;
        return AppearDue(m, nowMs) ? Event::NeverAppeared : Event::None;
    }
    if (!l.person || !l.alive) return Event::Died;
    if (l.person != m.person) m.person = l.person;
    return Event::None;
}

// The filter of a count: a caller, a faction, a group, or any.
struct Filter {
    int caller = -1;   // static_cast<int>(Caller), -1 any
    int faction = -1;  // static_cast<int>(Faction), -1 any
    uint32_t group = 0;  // 0 any
    bool Takes(const Member& m) const {
        return m.member && (caller < 0 || caller == static_cast<int>(m.caller)) &&
               (faction < 0 || faction == static_cast<int>(m.faction)) &&
               (!group || group == m.group);
    }
};
inline Filter ByCaller(Caller c) { return Filter{static_cast<int>(c), -1, 0}; }
inline Filter ByFaction(Faction f) { return Filter{-1, static_cast<int>(f), 0}; }
inline Filter ByGroup(Caller c, uint32_t g) { return Filter{static_cast<int>(c), -1, g}; }

class Registry {
public:
    static constexpr int kSize = 512;  // war scale (2026-12-09): the cap is 150 (300 at most)

    // Kept, or nullptr if there is no room (or it is kept already, or no member).
    Member* Add(const Member& m) {
        if (!m.member || Find(m.member)) return nullptr;
        for (Member& s : at_) {
            if (!s.member) {
                s = m;
                return &s;
            }
        }
        return nullptr;
    }
    const Member* Find(uintptr_t member) const {
        if (!member) return nullptr;
        for (const Member& s : at_) {
            if (s.member == member) return &s;
        }
        return nullptr;
    }
    Member* Find(uintptr_t member) {
        return const_cast<Member*>(static_cast<const Registry*>(this)->Find(member));
    }
    const Member* FindPerson(uintptr_t person) const {
        if (!person) return nullptr;
        for (const Member& s : at_) {
            if (s.member && s.person == person) return &s;
        }
        return nullptr;
    }
    bool Remove(uintptr_t member) {
        Member* m = Find(member);
        if (!m) return false;
        *m = Member{};
        return true;
    }
    // A roster ended (or the tracker let it go): its members are the game's to free; forgotten.
    int ForgetRoster(uintptr_t roster) {
        int n = 0;
        for (Member& s : at_) {
            if (s.member && s.roster == roster) {
                s = Member{};
                ++n;
            }
        }
        return n;
    }
    bool Full() const { return Count(Filter{}) >= kSize; }
    // Alive or waiting to appear.
    int Count(const Filter& f) const {
        int n = 0;
        for (const Member& s : at_) n += f.Takes(s) ? 1 : 0;
        return n;
    }
    int Alive(const Filter& f) const {
        int n = 0;
        for (const Member& s : at_) n += f.Takes(s) && s.life == Life::Alive ? 1 : 0;
        return n;
    }
    int Waiting(const Filter& f) const { return Count(f) - Alive(f); }
    // The cap's count: every member of the callers whose policy has the cap, and the others too
    // (event-driven ones are counted, never refused).
    int ForCap() const { return Count(Filter{}); }
    template <typename F>
    void ForEach(F f) {
        for (Member& s : at_) {
            if (s.member) f(s);
        }
    }
    template <typename F>
    void ForEach(F f) const {
        for (const Member& s : at_) {
            if (s.member) f(s);
        }
    }
    void Clear() {
        for (Member& s : at_) s = Member{};
    }

private:
    Member at_[kSize] = {};
};

// --- Events, per caller -----------------------------------------------------------------------
//
// What happened to a caller's members since it last asked (the caller drains its own: the
// groups count failures per roster, the horde logs appearances, the Oni groups fill and end).

struct Note {
    Event event = Event::None;
    uintptr_t member = 0;
    uintptr_t roster = 0;
    uintptr_t person = 0;
    uint32_t group = 0;
    Faction faction = Faction::Mongol;
    uint64_t madeMs = 0;
    uint64_t ms = 0;
    float at[3] = {};
};

class Inbox {
public:
    static constexpr int kSize = 64;
    void Push(const Note& n) {
        at_[(first_ + count_) % kSize] = n;
        if (count_ < kSize) {
            ++count_;
        } else {
            first_ = (first_ + 1) % kSize;  // full: the oldest goes
            ++dropped_;
        }
    }
    int Take(Note* out, int most) {
        int n = 0;
        while (count_ > 0 && n < most) {
            out[n++] = at_[first_];
            first_ = (first_ + 1) % kSize;
            --count_;
        }
        return n;
    }
    int count() const { return count_; }
    uint64_t dropped() const { return dropped_; }
    void Clear() { *this = Inbox(); }

private:
    Note at_[kSize] = {};
    int first_ = 0;
    int count_ = 0;
    uint64_t dropped_ = 0;
};

// --- The death feed ---------------------------------------------------------------------------

struct Death {
    uint64_t seq = 0;       // 1, 2, 3 ... in the order seen
    uintptr_t person = 0;
    Faction faction = Faction::Mongol;
    int32_t archetype = -1;
    bool ours = false;      // one of the mod's members
    Caller caller = Caller::Groups;  // when ours
    uint64_t ms = 0;
    float at[3] = {};
};

class Deaths {
public:
    static constexpr int kSize = 64;
    void Push(Death d) {
        d.seq = ++seq_;
        at_[next_] = d;
        next_ = (next_ + 1) % kSize;
    }
    // The deaths after `*cursor` (oldest first), at most `most`; `*cursor` moves past them. A
    // cursor of 0 starts at the oldest kept. Deaths pushed out of the ring before they were read
    // are lost (the reader asks at least once a second; 64 deaths in a second do not happen).
    int Since(uint64_t* cursor, Death* out, int most) const {
        if (!cursor || !out || most <= 0) return 0;
        int n = 0;
        const uint64_t oldest = seq_ > kSize ? seq_ - kSize + 1 : 1;
        uint64_t s = *cursor + 1 < oldest ? oldest : *cursor + 1;
        for (; s <= seq_ && n < most; ++s) {
            const Death& d = at_[(next_ + kSize - static_cast<int>(seq_ - s) - 1) % kSize];
            if (d.seq == s) out[n++] = d;
        }
        *cursor = s - 1;
        return n;
    }
    uint64_t last() const { return seq_; }
    void Clear() { *this = Deaths(); }

private:
    Death at_[kSize] = {};
    int next_ = 0;
    uint64_t seq_ = 0;
};

// The hostile people near Jin seen alive, to tell their deaths (the census lists only the
// living: one who was listed and is not now is looked at again by the game side, and is a death
// if his person is still a person and not alive).
struct Watched {
    uintptr_t person = 0;
    int32_t archetype = -1;
    float at[3] = {};
    uint64_t lastMs = 0;
};

class Watch {
public:
    static constexpr int kSize = 384;  // war scale (2026-12-09): 192 before
    static constexpr uint64_t kForgetMs = 4000;  // not seen this long (out of range): forgotten

    // `who` seen alive now.
    void Seen(uintptr_t who, int32_t archetype, const float at[3], uint64_t nowMs) {
        if (!who) return;
        int empty = -1, oldest = 0;
        for (int i = 0; i < kSize; ++i) {
            if (at_[i].person == who) {
                Set(at_[i], who, archetype, at, nowMs);
                return;
            }
            if (!at_[i].person && empty < 0) empty = i;
            if (at_[i].lastMs < at_[oldest].lastMs) oldest = i;
        }
        Set(at_[empty >= 0 ? empty : oldest], who, archetype, at, nowMs);
    }
    // The watched not seen at `nowMs` (the scan that just ran), at most `most`: the game side
    // asks of each whether he died (then Drop) or only went out of range (kept till kForgetMs).
    int Missing(uint64_t nowMs, Watched* out, int most) {
        int n = 0;
        for (Watched& w : at_) {
            if (!w.person || w.lastMs == nowMs) continue;
            if (nowMs - w.lastMs > kForgetMs) {
                w = Watched{};
                continue;
            }
            if (n < most) out[n++] = w;
        }
        return n;
    }
    void Drop(uintptr_t who) {
        for (Watched& w : at_) {
            if (w.person == who) w = Watched{};
        }
    }
    int count() const {
        int n = 0;
        for (const Watched& w : at_) n += w.person ? 1 : 0;
        return n;
    }
    void Clear() { *this = Watch(); }

private:
    static void Set(Watched& w, uintptr_t who, int32_t archetype, const float at[3], uint64_t nowMs) {
        w.person = who;
        w.archetype = archetype;
        if (at) std::memcpy(w.at, at, sizeof(w.at));
        w.lastMs = nowMs;
    }
    Watched at_[kSize] = {};
};

// --- The log's summary ------------------------------------------------------------------------

// Per caller and per faction: made, appeared, died, never appeared, refused (by reason).
struct Tally {
    uint64_t made[kCallers] = {};
    uint64_t appeared[kCallers] = {};
    uint64_t died[kCallers] = {};
    uint64_t never[kCallers] = {};
    uint64_t refused[kCallers][static_cast<int>(Refusal::Count)] = {};
    uint64_t madeBy[kFactions] = {};
    uint64_t diedBy[kFactions] = {};
};

}  // namespace tsv::spawnsys

// --- The game side (SpawnSystem.cpp) ----------------------------------------------------------

#include <mutex>

#include "game/IntroHorde.h"

namespace tsv::spawnsys {

// The one lock of the rosters' list (MoreEnemies.cpp) and the registry: recursive, because a
// call into the game (MakeMember) may start or end a roster, whose hook takes it again.
std::recursive_mutex& Lock();

// From enemies::Install: the game's image and whether every byte the roster calls rely on is as
// expected (the horde's checks). Nothing is made when not.
void SetGame(uintptr_t base, bool ready);
bool Ready();

// The one cap and the frame-rate guard (more_enemies.txt `cap`, `fps`), from enemies::Set.
void SetLimits(int cap, float fps);

// more_enemies.txt `person` (on unless `person 0`): Spawn asks the game for each new member's
// person and places it (docs/SPAWN-NEVER-APPEARS.md). Off: members only, as before 2026-12-10.
void SetPersonMode(bool on);

// A request to make one member of `roster` from `entry` (an entry of its data, or of the mod's
// own copy). `kind`, if not 0, replaces the entry's kind (its first 8 bytes) in a copy the
// system keeps: legends `spawn` and the Oni groups make Oni from a Mongol's entry so.
struct Request {
    Caller caller = Caller::Groups;
    Faction faction = Faction::Mongol;
    uintptr_t roster = 0;
    uintptr_t entry = 0;
    uint64_t kind = 0;
    uint32_t group = 0;
};

// The one path: admission (the cap, the frame rate, the budget), the spawn manager's MaySpawn
// for the kind, MakeMember and AddToList as the roster's start does; then kept in the registry.
// Returns the member, or 0 and `why`. `refusal` (optional): which limit refused it (None when the
// game refused). Under Lock() (taken here; callers may hold it).
uintptr_t Spawn(const Request& r, const char** why, Refusal* refusal = nullptr);

// The game thread, four times a second (enemies::HordeTick, before its callers): the frame rate,
// the budget, every member's step (appeared, died, retired), the census's deaths, and a summary
// in the log every 10 s while anything was made.
void Tick(bool playing);

// The frame rate the system samples (each HordeTick, one sample a game frame), for the callers'
// own guards. The game thread.
const horde::FrameRate& Rate();

// A caller's events since it last asked (oldest first), at most `most`.
int TakeNotes(Caller c, Note* out, int most);

// Counts (alive or waiting, alive) for a filter; the cap's count.
int Count(const Filter& f);
int AliveCount(const Filter& f);
int CapCount();
int Cap();

// Whether `member` is one of the mod's (any caller), and which caller; its registry record.
bool IsOurs(uintptr_t member, Caller* caller = nullptr);
bool Record(uintptr_t member, Member* out);

// A member of ours must go now (a clone sent away): if its person never appeared it is
// retired as any unspawned member (defeated in its roster, left in its list); if its person
// lives, the game's own "defeat this member" defeats it (the person dies; nothing is freed).
// Returns what was done, for the log. `enemy`: an ally's member whose person came out hostile (a follower,
// FollowersGame.cpp): not remembered as an ally, so it counts as the enemy it is.
const char* Release(uintptr_t member, const char* who, bool enemy = false);

// A living person of one of the mod's members (no other) put at `at` (feet, world cm) facing `yaw`
// (radians, 0 is +X) and standing still, with the calls that place each new person of ours. False:
// not ours, the calls not as expected, or not a place. The game's thread.
bool PlaceOurs(uintptr_t person, const float at[3], float yaw);
// Where a person stands and faces (guarded reads). Any thread.
bool PoseOf(uintptr_t person, float at[3], float* yaw);

// A roster went (MoreEnemies.cpp's roster end hook, or its tracker let it go): its members are
// forgotten. Under Lock().
void ForgetRoster(uintptr_t roster);
// The game ended `roster` (its end hook only): the members the mod left in it go with it (the
// cleanup's (a), LeftMembers), our persons of its encounter (its group) are ended with it
// (MadePeople), and it is taken out of every encounter of ours that lists it (WeakTakeOut, crash
// 12). The game's thread.
void RosterEnded(uintptr_t roster);

// Never in view (SpawnView.h): the rule (zones.txt `view`, `view_los`, `view_near`; the defaults
// with no file), and the headset's view each look (enemies::HordeTick's caller: the centre eye,
// the gaze heading, and the ray filter's `ignore`, 0 if none). The game thread.
void SetViewRule(const spawnview::Rule& rule);
spawnview::Rule ViewRule();
void NoteView(const float eye[3], float gaze, uintptr_t ignore);

// The game's MaySpawn for a kind (read only). False when not ready.
bool MaySpawn(uint64_t kind, bool* answer);
// Whether the spawn manager has `kind`'s character loaded: its record (+0xB93AD0(manager, kind, 1),
// a lookup) has a template (+8, or +0x10 for a member whose +0x68 is 1). False when the lookup's
// bytes are not as expected (nothing asked). The game's thread.
bool KindLoaded(uint64_t kind, bool* loaded);
// The entry of `roster`'s data that `member` was made from (the same 0x28 bytes, or the first
// of the same kind); 0 if none.
uintptr_t EntryOf(uintptr_t roster, uintptr_t member);
// Whether `roster` is still a roster (its vtable).
bool IsRoster(uintptr_t roster);

// --- For anyone (any thread) ---------------------------------------------------------------

// A person's faction: the registry's for one of the mod's members, else by his archetype.
Faction FactionOfPerson(uintptr_t person);
// Whether `person` is the person of one of the mod's members.
bool IsModMade(uintptr_t person);
// Whether `person` is one of the mod's allies (Faction::Ally: Ghost Host's clones), now or
// released: the gear drops, the Oni red and anything counting enemies skip him.
bool IsAllyPerson(uintptr_t person);
// The deaths seen since `*cursor` (start with 0), oldest first, at most `most`; `*cursor` moves.
// Every hostile person near Jin (within 200 m) seen alive and then dead, and every mod member's.
int DeathsSince(uint64_t* cursor, Death* out, int most);
// The live Oni people the system knows (the mod's Oni members that appeared and live), with their
// places (world cm), at most `most`. For the red (LegendsWorldGame.cpp).
int OniPeople(uintptr_t* who, float (*at)[3], int most);
// The mod's hostile members alive within `cm` (flat) of `at` (world cm), by their last seen
// place: the territory book's garrison count (TerritoryGame.cpp) adds them to the game's own.
int HostileAliveNear(const float at[3], float cm);

// The people of the mod's Oni members waiting to appear, published for any thread (the flavor
// hook asks whether the object it is given is one: LegendsEnemiesGame.cpp looks), at most
// kMostOniWaiting; 0 slots are free.
inline constexpr int kMostOniWaiting = 32;
int OniWaitingMembers(uintptr_t* out, int most);

}  // namespace tsv::spawnsys
