#pragma once

// The follower probe (docs/MACRO-PROBES.md, docs/MACRO-LOOP.md 7.2, docs/VILLAGES.md): can the mod
// put a person on the player's side into the world, and can that person stand at a spot in peace
// (a vendor)? The pure part, tested by tests/craft_bank_selftest.cpp; the game side is
// FollowerProbe.cpp.
//
// Two kinds of donor. A FRIENDLY one is already on the player's side by the game's own answers (its
// RELATIONSHIP_TOWARDS and its side test), never by a faction field, which the mod may have written itself.
// The first run (bout 411, 2026-12-28) found none: two friendly groups were placed and nobody was there. So
// each group placed is followed now (GroupWatch.h), and the run says who refused its people.
//
// A TURNED one is an enemy fighter, copied and turned (faction Japanese, hero relationship Buddy, as Ghost
// Host's clones were) and judged a second later. Bout 384 seemed to rule this out (08:56:25.913 "the game
// says hostile to Jin"), but its six clones were judged in the very image they were turned in, and the game
// keeps each pair's answer until its table is rebuilt [static: +0x954430's entry +0xC, cleared by +0x94C280].
// The team id is no hindrance either [static: +0x955440]: people of DIFFERENT teams have no relation at all,
// and within one team the faction decides; the hero and the Mongols are both of team 0. Never yet seen.
//
// followers_probe.txt (nothing without it; ProbeAsk.h: the word must come in while the game runs):
//   probe                 one run
//   japanese camp ronin   the only friendly groups asked for (all three in this order without one)
//   noseed                only the friendly people already near: no group is asked of the game
//   turned                no friendly one looked for: an enemy fighter turned, at once. Without the word it is
//                         tried last, when nobody friendly came
// Taking `probe` out ends the run.

#include <cmath>
#include <cstdint>
#include <string>

#include "game/AnimalKind.h"
#include "game/ProbeAsk.h"

namespace tsv::followerprobe {

// --- The file --------------------------------------------------------------------------------------

inline constexpr int kSeeds = 3;
inline constexpr int kSeedEncounter[kSeeds] = {0, 1, 11};  // the game's encounter kinds (SystemicDump.h)
inline constexpr const char* kSeedWord[kSeeds] = {"japanese", "camp", "ronin"};
inline constexpr const char* kSeedName[kSeeds] = {"Japanese travellers (encounter kind 0)",
                                                  "a Japanese camp (encounter kind 1)", "ronin (encounter kind 11)"};

struct Config {
    bool probe = false;
    bool turned = false;
    bool seed[kSeeds] = {true, true, true};
};

inline Config Parse(const std::string& text) {
    Config c;
    c.probe = probeask::Has(text, "probe");
    c.turned = probeask::Has(text, "turned");
    bool any = false;
    bool named[kSeeds] = {};
    for (int i = 0; i < kSeeds; ++i) any = (named[i] = probeask::Has(text, kSeedWord[i])) || any;
    const bool none = probeask::Has(text, "noseed");
    for (int i = 0; i < kSeeds; ++i) c.seed[i] = !none && (!any || named[i]);
    return c;
}

// The next group to ask for after seed `was` (-1: the first); -1: no more.
inline int NextSeed(const Config& c, int was) {
    for (int i = was + 1; i < kSeeds; ++i) {
        if (c.seed[i]) return i;
    }
    return -1;
}

// --- The donor ---------------------------------------------------------------------------------------

struct Donor {
    bool alive = false;
    bool ours = false;       // one the mod made (now or released): its side was written by us
    bool maySpawn = false;   // the spawn manager takes its kind now
    int32_t archetype = -1;
    int towards = -1;        // to the player: 1 allied, 2 hostile, 0 none, -1 not read
    bool enemySide = false;  // the game's side test
    bool sideKnown = false;
    float meters = 0.0f;
};

enum class Verdict : uint8_t { Good, Dead, Ours, Animal, Hostile, NoSide, MayNot, TooFar, Count };
inline constexpr float kDonorFarM = 100.0f;

inline const char* VerdictText(Verdict v) {
    switch (v) {
        case Verdict::Good: return "FRIENDLY: can be copied";
        case Verdict::Dead: return "not alive";
        case Verdict::Ours: return "one the mod made: its side is no evidence";
        case Verdict::Animal: return "an animal";
        case Verdict::Hostile: return "hostile to the player";
        case Verdict::NoSide: return "on no side the game would tell";
        case Verdict::MayNot: return "friendly, but the spawn manager may not spawn its kind now";
        case Verdict::TooFar: return "friendly, but too far";
        default: return "?";
    }
}

inline Verdict JudgeDonor(const Donor& d) {
    if (!d.alive) return Verdict::Dead;
    if (d.ours) return Verdict::Ours;
    if (!animal::Known(d.archetype) || animal::IsAnimal(d.archetype)) return Verdict::Animal;
    if (d.towards == 2 || (d.sideKnown && d.enemySide)) return Verdict::Hostile;
    if (d.towards != 1 && !d.sideKnown) return Verdict::NoSide;
    if (!d.maySpawn) return Verdict::MayNot;
    return d.meters <= kDonorFarM ? Verdict::Good : Verdict::TooFar;
}

inline bool Villager(int32_t archetype) { return (animal::Flags(archetype) & 0x20000u) != 0; }

// The donor to copy: a fighter before a villager (a fighter answers the followers' question too; a
// villager only the vendors'), the nearest first. -1: none.
inline int PickDonor(const Donor* d, int n) {
    int best = -1;
    for (int i = 0; i < n; ++i) {
        if (JudgeDonor(d[i]) != Verdict::Good) continue;
        if (best < 0) {
            best = i;
            continue;
        }
        const bool a = Villager(d[i].archetype), b = Villager(d[best].archetype);
        if (a != b ? b : d[i].meters < d[best].meters) best = i;
    }
    return best;
}

// An enemy fighter to copy and turn. First the bandits and ronin, who look like people of the island, then the
// plain Mongols; never an Oni, a leader or an elite (the game's own flags, AnimalKind.h). At least kTurnNearM
// from the player: until the answer is in, the copy is one more enemy, and it stands beside its donor.
inline constexpr float kTurnNearM = 15.0f, kTurnFarM = 150.0f;
inline constexpr uint32_t kBanditFlag = 0x00100000, kRoninFlags = 0x01080000;
inline constexpr uint32_t kNeverTurned = 0x01000000 | 0x00400000 | 0x00080000 | 0x00008000 | 0x00004000;
inline int TurnRank(const Donor& d) {  // 0 the best, -1 not to be turned
    if (!d.alive || d.ours || !d.maySpawn || !animal::Known(d.archetype) || animal::IsAnimal(d.archetype) || Villager(d.archetype)) return -1;
    if (d.towards != 2 && !(d.sideKnown && d.enemySide)) return -1;
    if (!(d.meters >= kTurnNearM && d.meters <= kTurnFarM)) return -1;
    const uint32_t f = animal::Flags(d.archetype);
    if ((f & kBanditFlag) || (f & kRoninFlags) == kRoninFlags) return 0;
    return (f & kNeverTurned) ? -1 : 1;
}
inline int PickTurned(const Donor* d, int n) {
    int best = -1;
    for (int i = 0; i < n; ++i) {
        const int r = TurnRank(d[i]);
        if (r < 0) continue;
        const int b = best < 0 ? 99 : TurnRank(d[best]);
        if (r < b || (r == b && d[i].meters < d[best].meters)) best = i;
    }
    return best;
}

// --- Where, for the player -------------------------------------------------------------------------------

inline float Wrap(float rad) {
    while (rad > 3.14159265f) rad -= 6.2831853f;
    while (rad < -3.14159265f) rad += 6.2831853f;
    return rad;
}

// `yaw`: the head's (radians, 0 is +X, left is positive).
inline const char* WayText(const float from[3], float yaw, const float to[3]) {
    const float a = Wrap(std::atan2(to[1] - from[1], to[0] - from[0]) - yaw) * 57.29578f;
    if (std::fabs(a) <= 30.0f) return "ahead";
    if (std::fabs(a) >= 150.0f) return "behind you";
    if (std::fabs(a) <= 75.0f) return a > 0.0f ? "ahead, to the left" : "ahead, to the right";
    if (std::fabs(a) >= 105.0f) return a > 0.0f ? "behind, to the left" : "behind, to the right";
    return a > 0.0f ? "to your left" : "to your right";
}

inline constexpr float kStandAheadCm = 250.0f;

// The spot to stand at: ahead of the player, facing them.
inline void StandSpot(const float jin[3], float yaw, float out[3], float* face) {
    out[0] = jin[0] + std::cos(yaw) * kStandAheadCm;
    out[1] = jin[1] + std::sin(yaw) * kStandAheadCm;
    out[2] = jin[2] + 10.0f;  // a little above the ground, as each new person of the mod's (SpawnSystem.h)
    *face = Wrap(yaw + 3.14159265f);
}

// --- Standing still ------------------------------------------------------------------------------------------

inline constexpr uint64_t kStandMs = 60000;
inline constexpr uint64_t kStandSettleMs = 3000;   // the first steps to the spot are not counted
inline constexpr float kStandOffCm = 100.0f;       // off the spot by more: not standing at it
inline constexpr float kStandTurnDeg = 30.0f;      // facing off by more: turned back
inline constexpr uint64_t kTurnEveryMs = 1000;     // at most one turning back a second
inline constexpr int kMostTurns = 6;               // more in the minute: they do not stand by themselves

struct Stand {
    int looks = 0, offLooks = 0, turnedLooks = 0;
    float mostOffCm = 0.0f, mostTurnDeg = 0.0f;
    int turns = 0;        // times the probe turned them back
    int attacks = 0;      // attacks they made or were told to make
    bool lost = false;    // dead, gone, or ended early

    void Look(float offCm, float turnDeg) {
        ++looks;
        offLooks += offCm > kStandOffCm ? 1 : 0;
        turnedLooks += turnDeg > kStandTurnDeg ? 1 : 0;
        if (offCm > mostOffCm) mostOffCm = offCm;
        if (turnDeg > mostTurnDeg) mostTurnDeg = turnDeg;
    }
};

enum class Stood : uint8_t { Held, HeldTurned, WalksOff, TurnsAway, Fought, Lost };

inline const char* StoodText(Stood s) {
    switch (s) {
        case Stood::Held: return "YES: stood at the spot, facing the way asked, in peace";
        case Stood::HeldTurned: return "YES, with the mod turning them back now and then";
        case Stood::WalksOff: return "NO: walks off the spot";
        case Stood::TurnsAway: return "NO: keeps turning away";
        case Stood::Fought: return "NO: went to fight";
        case Stood::Lost: return "NOT SETTLED: the person was lost before the minute was over";
    }
    return "?";
}

inline Stood JudgeStand(const Stand& s) {
    if (s.lost || s.looks == 0) return Stood::Lost;
    if (s.attacks > 0) return Stood::Fought;
    if (s.offLooks * 10 > s.looks) return Stood::WalksOff;
    if (s.turns > kMostTurns || s.turnedLooks * 10 > s.looks * 3) return Stood::TurnsAway;
    return s.turns > 0 ? Stood::HeldTurned : Stood::Held;
}

// --- Fighting beside the player ----------------------------------------------------------------------------------

struct Fight {
    int byEnemies = 0;     // hits that landed on them from the enemies
    int onEnemies = 0;     // hits of theirs on the enemies
    int byPlayer = 0;      // hits of the player's on them
    int onPlayer = 0;      // hits of theirs on the player
    bool enemiesNear = false;
};

// Enough seen to end the fight part before its time.
inline bool FightSettled(const Fight& f) { return f.byEnemies > 0 && f.onEnemies > 0; }

inline const char* FightText(const Fight& f) {
    if (f.onPlayer > 0) return "NO: they hit the player";
    if (!f.enemiesNear) return "NOT SETTLED: no enemy came near";
    if (FightSettled(f)) return "YES: hits landed both ways";
    if (f.onEnemies > 0) return "HALF: they hit the enemies, no enemy hit them";
    if (f.byEnemies > 0) return "HALF: the enemies hit them, they hit none";
    return "NO hit either way with enemies near";
}

// --- One run's order -------------------------------------------------------------------------------------------------

enum class Phase : uint8_t { Off, Looking, Waiting, Checking, Standing, Beside };
enum class Do : uint8_t { None, AskGroup, Copy, Check, Judge, Stand, Beside, Finish };

struct In {
    uint64_t now = 0;
    bool stop = false;        // the word taken out
    bool play = true;         // the player in the world, in play
    bool otherWorld = false;  // a load or a warp: the hero is another
    bool friendNear = false;  // a donor to copy (PickDonor)
    bool turnNear = false;    // an enemy fighter to turn (PickTurned)
    bool groupPlaced = false;
    bool groupStuck = false;  // no free proxy of the kind, or the hooks not in
    float groupM = -1.0f;     // the player from the placed group
    bool appeared = false;
    bool gone = false;        // the person died, never appeared, or its roster went
    bool hostile = false;     // the game's answer a second after they came
    bool fightDone = false;   // FightSettled
    bool enemiesNear = false;
};

inline constexpr uint64_t kPausedMostMs = 20000;     // out of play this long: over
inline constexpr uint64_t kGroupWaitMs = 90000;      // for the game to draw a group at all
inline constexpr uint64_t kGroupMeetMs = 25000;      // near the group, and still no friendly person
inline constexpr float kGroupMetM = 60.0f;
inline constexpr uint64_t kLookMostMs = 6 * 60000;
inline constexpr uint64_t kAppearMostMs = 20000;     // over the spawn system's own 12 s
inline constexpr uint64_t kCheckMs = 1000;
inline constexpr uint64_t kBesideMs = 60000;         // with enemies near
inline constexpr uint64_t kEnemiesWaitMs = 120000;   // for enemies to come near
inline constexpr int kMostCopies = 3;

class Run {
public:
    void Start(const Config& c, uint64_t now) {
        *this = Run();
        config_ = c;
        To(Phase::Looking, now);
        started_ = now;
    }
    Phase phase() const { return phase_; }
    int seed() const { return seed_; }
    int copies() const { return copies_; }
    bool turned() const { return turned_; }  // the copy asked for now is a turned one's
    bool askedTurned() const { return config_.turned; }
    uint64_t since() const { return since_; }
    const char* why() const { return why_; }

    // The game made no member of the donor asked for: look again (at most kMostCopies in all).
    void CopyRefused(uint64_t now) { To(Phase::Looking, now); }

    Do Step(const In& in) {
        if (phase_ == Phase::Off) return Do::None;
        if (in.stop) return End("the word was taken out");
        if (in.otherWorld) return End("a load or a new world");
        if (!in.play) {
            if (!outSince_) outSince_ = in.now;
            return in.now - outSince_ > kPausedMostMs ? End("out of play too long") : Do::None;
        }
        outSince_ = 0;
        switch (phase_) {
            case Phase::Looking: return Look(in);
            case Phase::Waiting:
                if (in.gone) return End("the person never came, or was lost at once");
                if (in.appeared) {
                    To(Phase::Checking, in.now);
                    return Do::Check;
                }
                return in.now - since_ > kAppearMostMs ? End("the person did not come in time") : Do::None;
            case Phase::Checking:
                if (in.gone) return End("the person was lost before the check");
                if (in.now - since_ < kCheckMs) return Do::None;
                if (!judged_) {
                    judged_ = true;
                    return Do::Judge;
                }
                if (in.hostile) return End("the person is hostile to the player: sent away");
                To(Phase::Standing, in.now);
                return Do::Stand;
            case Phase::Standing:
                if (in.gone) return End("the person was lost while standing");
                if (in.now - since_ < kStandMs) return Do::None;
                To(Phase::Beside, in.now);
                return Do::Beside;
            case Phase::Beside:
                if (in.gone) return End("the person fell or was lost");
                if (in.enemiesNear && !enemiesAt_) enemiesAt_ = in.now;
                if (in.fightDone) return End("hits seen both ways");
                if (!enemiesAt_) return in.now - since_ > kEnemiesWaitMs ? End("no enemy came near") : Do::None;
                return in.now - enemiesAt_ > kBesideMs ? End("the fight's time is over") : Do::None;
            default: return Do::None;
        }
    }

private:
    // Nobody friendly came: a turned one if an enemy fighter is near, else over.
    Do Last(const In& in, const char* why) {
        if (!in.turnNear || copies_ >= kMostCopies) return End(why);
        ++copies_;
        turned_ = true;
        To(Phase::Waiting, in.now);
        return Do::Copy;
    }
    Do Look(const In& in) {
        if (config_.turned || turned_) {
            if (in.turnNear) return Last(in, "the game made no copy of an enemy fighter");
            return in.now - started_ > kLookMostMs ? End("no enemy fighter came near in time") : Do::None;
        }
        if (in.friendNear) {
            if (copies_ >= kMostCopies) return End("the game made no copy of a friendly person");
            ++copies_;
            To(Phase::Waiting, in.now);
            return Do::Copy;
        }
        if (in.now - started_ > kLookMostMs) return Last(in, "no friendly person came near in time");
        bool next = seed_ < 0 && !seedsDone_;
        if (seed_ >= 0 && !in.groupPlaced) next = in.groupStuck || in.now - seedAt_ > kGroupWaitMs;
        if (seed_ >= 0 && in.groupPlaced) {
            const bool met = in.groupM >= 0.0f && in.groupM <= kGroupMetM;
            if (!met) metAt_ = 0;
            if (met && !metAt_) metAt_ = in.now;
            next = metAt_ && in.now - metAt_ > kGroupMeetMs;
        }
        if (!next) return Do::None;
        const int s = NextSeed(config_, seed_);
        if (s < 0) {
            const bool first = seed_ < 0;
            seedsDone_ = true;
            // `noseed`: keep looking at who walks by until the time is over.
            return first ? Do::None : Last(in, "none of the friendly groups gave a friendly person");
        }
        seed_ = s;
        seedAt_ = in.now;
        metAt_ = 0;
        return Do::AskGroup;
    }
    void To(Phase p, uint64_t now) {
        phase_ = p;
        since_ = now;
    }
    Do End(const char* why) {
        why_ = why;
        phase_ = Phase::Off;
        return Do::Finish;
    }

    Config config_;
    Phase phase_ = Phase::Off;
    uint64_t since_ = 0, started_ = 0, seedAt_ = 0, metAt_ = 0, enemiesAt_ = 0, outSince_ = 0;
    int seed_ = -1, copies_ = 0;
    bool seedsDone_ = false, judged_ = false, turned_ = false;
    const char* why_ = "";
};

}  // namespace tsv::followerprobe

// --- The game side (FollowerProbe.cpp) -------------------------------------------------------------------------------

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

namespace tsv::followerprobe {

// The game's damage function (HitLog.cpp's hook at its start, any thread): counts the hits on and by
// the probe's person. Reads only; nothing while no probe runs.
void OnDamage(uintptr_t target, uintptr_t hit);

// A run is on (the followers wait with their own spawns then, FollowersGame.cpp). The game's thread.
bool Running();

// The feature table's row: followers_probe.txt, each image.
feature::Feature& TableRow();

}  // namespace tsv::followerprobe
