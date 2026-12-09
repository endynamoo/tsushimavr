#pragma once

// More enemies in the big story battles (intro_horde.txt), such as the intro's beach fight:
// the island is invaded, yet bout 133 had at most 12 Mongols at once against Jin and the
// samurai, then waves of 1 to 6. The story's fights are not the open world's spawn pools
// (MoreEnemies.h), so more_enemies.txt does nothing there: their people are the members of
// the script's rosters (CRoster). This adds members to the Mongol rosters, as the roster's own
// start makes them, in a battle where samurai allies fight beside Jin, until at least
// <enemies> Mongols are near him (more if <ratio> asks for more), never more than <cap> at
// once and only while the frame rate has room. The allies are not added to and get no help:
// the Mongols' hits on them do more damage, so they fall over the fight and Jin is left
// outnumbered (the owner's call, 2026-12-04). See docs/INTRO-HORDE.md.
//
// The counting, caps, waves, frame gate, the allies' harm and the choice of spawn spot are
// here, with no game or Windows code, so they can be tested on their own
// (intro_horde_selftest). The rest is in MoreEnemies.cpp.

#include <cmath>
#include <cstdint>
#include <cstdlib>

namespace tsv::horde {

// --- The game's (build v1053.9.1110.1020, static; the old build's in brackets) ----------------

// CRoster (class id 0x1AD, vtable +0x126E580 [+0x125C3E0]). Its start, vtable +0x60
// (+0xB4A890 [+0xB4A3A0]), makes one member for each entry of its data ([roster+0x28], entries
// +0x50, count +0x58, 0x30 bytes each): if the spawn manager ([+0x3504A90]) may spawn the
// entry's kind (+0xB93120 [+0xB92C30], with the entry's first 8 bytes), +0xB93BC0
// [+0xB936D0] (manager, &member, roster, entry, index) makes the member, and +0x5F5970
// [+0x5F5810] puts it in the roster's list (+0x220, count +0x228). Its end, vtable +0x130
// (+0xB4AE80 [+0xB4A990]), lets every member go.
inline constexpr uintptr_t kRosterVtable = 0x126E580;
inline constexpr uintptr_t kRosterStart = 0xB4A890;
inline constexpr uintptr_t kRosterEnd = 0xB4AE80;
inline constexpr uintptr_t kSpawnManager = 0x3504A90;
inline constexpr uintptr_t kMaySpawn = 0xB93120;
inline constexpr uintptr_t kMakeMember = 0xB93BC0;
inline constexpr uintptr_t kAddToList = 0x5F5970;
inline constexpr uintptr_t kRelease = 0x7E0560;   // a ref-counted object whose count is 0
inline constexpr uintptr_t kStartLoop = 0xB4A973;  // the start's code that makes a member
inline constexpr uintptr_t kRosterData = 0x28, kEntries = 0x50, kEntryCount = 0x58;
inline constexpr uintptr_t kEntryStride = 0x30;
inline constexpr uintptr_t kMembers = 0x220, kMemberCount = 0x228;
// A roster member (0xE0 bytes, made by +0x945020): +8 its ref count, +0x28 its roster, +0x40
// a copy of its entry (its first 8 bytes the kind), +0x70 its person once spawned (whose life
// state +0x3DFC the roster counts, +0x945730).
inline constexpr uintptr_t kRefs = 0x8, kMemberRoster = 0x28, kMemberKind = 0x40,
                           kMemberPerson = 0x70;
// A person's team (+0xB8, its byte +4), against the byte at +0x3496774 (+0x847D80 compares
// them). That byte is NOT Jin's side: +0x847D80 returns 2 when they are equal and 1 when not,
// and the enemies are side 2 (RealHit learns it, every log of 2026-12-04..08). Until
// fix/horde-sides the horde took "equal" for an ally, so every open-world enemy was an ally
// (Side below decides now). Its place (+0x180, cm), health (+0x1974), life state (+0x3DFC: 0 alive, 2 downed,
// 3 dead) and archetype (+0x3E84).
inline constexpr uintptr_t kHeroTeam = 0x3496774;
inline constexpr uintptr_t kTeam = 0xB8, kTeamId = 0x4;
inline constexpr uintptr_t kPlace = 0x180, kHealth = 0x1974, kLife = 0x3DFC,
                           kArchetype = 0x3E84, kMostHealth = 0x1970;
// The damage function of people and Jin, +0x694180(target, hit) (slot +0x1D8 of their
// vtables; HitLog.cpp hooks its start): the hit's attacker at +0x48 and its health amount at
// +0x94 (below 0 is damage; the game's killing blow is -3.4e38). RE-NOTES "Real hits".
inline constexpr uintptr_t kHitAttacker = 0x48, kHitAmount = 0x94;
// If the attacker is a weapon (vtable +0x1208CB0), [[weapon + 0x5A8] + 0x28] is its owner.
inline constexpr uintptr_t kWeaponVtable = 0x1208CB0, kWeaponHolder = 0x5A8, kHolderOwner = 0x28;
inline constexpr uintptr_t kLocalHero = 0x34DBC30;  // Jin
inline constexpr uintptr_t kClock = 0x149EDF4;      // 1440 a second, counts while playing

// --- Settings -------------------------------------------------------------------------------

// The owner's call for the intro's beach (2026-12-04): more enemies, no extra allies, the
// allies who are there should be dying, and the player should feel outnumbered. So the
// enemies' number does not follow the allies down as they fall: once a fight is a big battle
// it keeps at least <enemies> Mongols near Jin, and the Mongols' hits on samurai allies do
// <ally harm> times the game's damage. No ally is ever added or made stronger.
//
// "<enemies> <cap> <ratio> <min fps> <min allies> <wave> <gap> <most> <ally harm> <keep>",
// all optional.
// The owner, bout 162: "a little more than default; the performance is tanking": 10/14, and no
// new enemies under 72 fps.
struct Settings {
    int enemies = 10;       // Mongols near Jin in a big battle, however many allies are left (was 16)
    int cap = 14;           // the most enemies alive near Jin at once, with the game's own
    float ratio = 1.0f;     // and at least this many for each of Jin and his allies
    float minFps = 72.0f;   // no new enemies while the game makes fewer frames a second
    int minAllies = 3;      // a big battle: at least this many allies fought near Jin
    int wave = 2;           // the most added at once
    float gap = 8.0f;       // seconds from one wave to the next
    int most = 20;          // the most added in one fight
    float allyHarm = 100.0f;  // the Mongols' hits on samurai allies do this many times the damage (was 3)
    int keep = 1;           // the last this many allies near Jin take only the game's damage
};

inline constexpr int kMostEnemies = 40;
inline constexpr int kMostCap = 40;
inline constexpr float kMostRatio = 4.0f;
inline constexpr float kMostMinFps = 144.0f;
inline constexpr int kMostWave = 8;
inline constexpr float kLeastGap = 2.0f, kMostGap = 120.0f;
inline constexpr int kMostMost = 200;
inline constexpr float kMostAllyHarm = 1000.0f;  // 100+: a touch kills (bout 167)
inline constexpr int kMostKeep = 20;
inline constexpr int kSettingCount = 10;

inline float Held(float value, float fallback, float low, float high) {
    if (!std::isfinite(value)) {
        return fallback;
    }
    return value < low ? low : (value > high ? high : value);
}

inline int HeldInt(float value, int fallback, int low, int high) {
    if (!std::isfinite(value)) {
        return fallback;
    }
    const float v = std::floor(value + 0.5f);
    return v < static_cast<float>(low) ? low : (v > static_cast<float>(high) ? high : static_cast<int>(v));
}

inline Settings Parse(const char* text) {
    Settings s;
    if (!text) {
        return s;
    }
    float read[kSettingCount] = {};
    int n = 0;
    const char* at = text;
    while (n < kSettingCount && *at) {
        char* end = nullptr;
        const float value = std::strtof(at, &end);
        if (end == at) {
            ++at;
            continue;
        }
        read[n++] = value;
        at = end;
    }
    const Settings d;
    if (n > 0) s.enemies = HeldInt(read[0], d.enemies, 0, kMostEnemies);
    if (n > 1) s.cap = HeldInt(read[1], d.cap, 1, kMostCap);
    if (n > 2) s.ratio = Held(read[2], d.ratio, 0.0f, kMostRatio);
    if (n > 3) s.minFps = Held(read[3], d.minFps, 0.0f, kMostMinFps);
    if (n > 4) s.minAllies = HeldInt(read[4], d.minAllies, 1, 50);
    if (n > 5) s.wave = HeldInt(read[5], d.wave, 1, kMostWave);
    if (n > 6) s.gap = Held(read[6], d.gap, kLeastGap, kMostGap);
    if (n > 7) s.most = HeldInt(read[7], d.most, 0, kMostMost);
    if (n > 8) s.allyHarm = Held(read[8], d.allyHarm, 1.0f, kMostAllyHarm);
    if (n > 9) s.keep = HeldInt(read[9], d.keep, 0, kMostKeep);
    return s;
}

// --- How many -------------------------------------------------------------------------------

// Who fights near Jin now (people of the tracked rosters, alive, within kNearCm).
struct Count {
    int allies = 0;    // on the hero's team
    int enemies = 0;   // the others, the game's and ours
    int ours = 0;      // of the enemies, the ones the mod added
    int made = 0;      // added in this fight so far
};

inline constexpr float kNearCm = 6000.0f;  // 60 m: the fight around Jin

// --- Whose side ----------------------------------------------------------------------------

// Which side a person is on, from the game's own side test (+0x847D80, RealHit's SideOf, as
// AllFoes.h and its JudgeAlly use it): 0 no team, 1 or 2 by his team byte, 3 or 4 a hero, -1
// not read. The hostile side is RealHit's learned one (1 or 2), else 2: the enemies were side 2
// in every bout that learned it (RE-NOTES "May Jin hit it"; the logs of 2026-12-04..08).
// Before fix/horde-sides the horde compared the team byte with +0x3496774 itself and took
// "equal" for an ally: that is side 2, the enemies' side, so every open-world fight read
// "N allies, N enemies ... the world's list N enemies and 0 allies (N and 0 not in a roster)",
// the same N people counted twice, and was judged a big battle.
enum class Side : uint8_t { Unknown, Ally, Enemy };

inline constexpr int kDefaultHostileSide = 2;

inline Side SideOf(int gameSide, int learnedHostile) {
    if (gameSide != 1 && gameSide != 2) {
        return Side::Unknown;  // no team, a hero (Jin), or not read: neither
    }
    const int hostile = learnedHostile == 1 || learnedHostile == 2 ? learnedHostile
                                                                    : kDefaultHostileSide;
    return gameSide == hostile ? Side::Enemy : Side::Ally;
}

// What the old team-byte test said (equal to +0x3496774 read as "an ally"): for the logs only,
// to show what the side test changed. That "ally" is the enemies' side.
inline bool ByteSaidAlly(uint8_t teamByte, uint8_t heroByte) {
    return teamByte != 0xFF && heroByte != 0xFF && teamByte == heroByte;
}

// A group's people by side (SideOf), and by the old byte, for the users of the sides
// (fix/sides-everywhere: the fortress's garrisons, Ghost Host's donors, Chi-Homura's drain).
struct SideCount {
    int allies = 0, enemies = 0, unknown = 0;
    int byteAllies = 0;  // what the old byte test called allies
    void Add(Side s, bool byteAlly) {
        (s == Side::Ally ? allies : s == Side::Enemy ? enemies : unknown) += 1;
        byteAllies += byteAlly ? 1 : 0;
    }
    // A group with an enemy in it is a hostile one (a camp's garrison).
    bool Hostile() const { return enemies > 0; }
};

// Whether Jin's own hits on this person are on an enemy (Chi-Homura drains only those): by the
// game's side test, never the team byte (Jin's and the enemies' bytes are the same).
inline bool IsEnemy(int gameSide, int learnedHostile) {
    return SideOf(gameSide, learnedHostile) == Side::Enemy;
}

// A fight is a big battle once at least <min allies> allies fought near Jin in it with an
// enemy near too (a town's samurai with no enemy are no battle), and it stays one while the
// allies fall (the count starts again after kFightGapMs with no enemy near). The open world's
// fights have no allies, so they are never big battles (and get the game's own damage).
inline bool Big(const Settings& s, bool wasBig, int allies, int enemies) {
    return wasBig || (allies > 0 && allies >= s.minAllies && enemies > 0);
}

// A fight goes on while an enemy is near Jin; allies alone (a town's guards) are no fight.
inline bool Fighting(const Count& c) { return c.enemies > 0; }

// How many enemies a big battle should have near Jin: <enemies>, or <ratio> for each of Jin
// and his allies if that is more, at most <cap>. 0 when it is not a big battle. Fewer allies
// never means fewer enemies than <enemies>: the player is to be outnumbered.
inline int Target(const Settings& s, bool big, int allies) {
    if (!big) {
        return 0;
    }
    const int side = (allies > 0 ? allies : 0) + 1;  // Jin and his allies
    const double byRatio = std::ceil(static_cast<double>(side) * s.ratio - 1e-6);
    const int want = byRatio > static_cast<double>(s.enemies) ? static_cast<int>(byRatio) : s.enemies;
    return want >= s.cap ? s.cap : want;
}

// How many to add in the next wave: what is missing to the target, no more than a wave, the
// room under the cap, and what is left of the fight's most. Never negative. None while the
// script has no enemy of its own near Jin: between its beats, or at the fight's end, the mod
// does not keep the fight going (a roster waits for all its members, ours too, to fall).
inline int Wave(const Settings& s, bool big, const Count& c) {
    if (c.enemies - c.ours <= 0) {
        return 0;
    }
    const int target = Target(s, big, c.allies);
    int n = target - c.enemies;
    const int room = s.cap - c.enemies;
    const int left = s.most - c.made;
    if (room < n) n = room;
    if (left < n) n = left;
    if (s.wave < n) n = s.wave;
    return n > 0 ? n : 0;
}

// --- The allies fall ------------------------------------------------------------------------

// The Mongols' hits on the samurai beside Jin do <ally harm> times the game's damage, in the
// game's damage function (+0x694180(target, hit); the hit's attacker at +0x48 and its health
// amount at +0x94, below 0 for damage; RE-NOTES "Real hits"). Only in a big battle, only on a
// person of the hero's team whose archetype is Samurai (13) with no more than kMostAllyHealth
// most health (so a story character with more is left alone), hit by a person who is not on
// the hero's team (never Jin, never an ally), within kNearCm of Jin, and only while more than
// <keep> allies are near Jin. Whether a scripted ally may die at all is still the game's.
inline constexpr int32_t kSamurai = 13;
inline constexpr float kMostAllyHealth = 150.0f;
inline constexpr float kKillAmount = -1.0e6f;  // the game's killing blow is -3.4e38: kept

struct AllyHit {
    bool big = false;          // a big battle now (the game thread's last look)
    int alliesNear = 0;        // allies near Jin, at the last look
    bool targetAlly = false;   // a person on the hero's team
    int32_t archetype = -1;    // the target's
    float targetMost = 0.0f;   // the target's most health (+0x1970)
    bool nearJin = false;      // the target is within kNearCm of Jin
    bool byEnemy = false;      // the attacker is a person not on the hero's team (not Jin)
};

// Why a Mongol's hit on an ally was (or was not) made harder: counted and logged with the
// fight's line, since bout 160 (the intro's beach, 19:51 to 19:55) had 16 allies falling to 1
// with "0 ally hits made harder" and nothing to say why.
enum class AllyWhy : uint8_t { Harmed, Off, NotBig, NotSamurai, TooStrong, Kept, NotNear, Count };

inline const char* AllyWhyName(AllyWhy w) {
    switch (w) {
        case AllyWhy::Harmed: return "made harder";
        case AllyWhy::Off: return "ally harm off";
        case AllyWhy::NotBig: return "not a big battle";
        case AllyWhy::NotSamurai: return "not a samurai";
        case AllyWhy::TooStrong: return "most health over the limit";
        case AllyWhy::Kept: return "the last allies kept";
        case AllyWhy::NotNear: return "not near Jin";
        case AllyWhy::Count: break;
    }
    return "?";
}

// For a hit by an enemy on an ally (targetAlly and byEnemy already true).
inline AllyWhy Judge(const Settings& s, const AllyHit& h) {
    if (!(s.allyHarm > 1.0f)) return AllyWhy::Off;
    if (!h.nearJin) return AllyWhy::NotNear;
    if (!h.big) return AllyWhy::NotBig;
    if (h.archetype != kSamurai) return AllyWhy::NotSamurai;
    if (!(h.targetMost > 0.0f) || h.targetMost > kMostAllyHealth) return AllyWhy::TooStrong;
    if (h.alliesNear <= s.keep) return AllyWhy::Kept;
    return AllyWhy::Harmed;
}

inline bool Harms(const Settings& s, const AllyHit& h) {
    return h.targetAlly && h.byEnemy && Judge(s, h) == AllyWhy::Harmed;
}

// --- The allies bleed --------------------------------------------------------------------------

// Bouts 160 and 161 (the intro's beach): 16 to 22 allies, and "0 ally hits made harder" all
// through: the harder hits never saw a Mongol's hit on a samurai (whatever the reason: the
// counts by AllyWhy say it next time). So the allies also fall without it: in a big battle,
// while more than <keep> allies are near Jin, every samurai ally near him loses
// kBleedPerHarm x (<ally harm> - 1) of his most health a second, down to kBleedFloor, never
// to 0: the next Mongol hit then kills him, the game's own death. Story characters with more
// than kMostBleedHealth are left alone; whether a scripted ally may die is still the game's.
inline constexpr float kBleedPerHarm = 0.01f;   // harm 5: 4% a second, full to the floor in 25 s
inline constexpr float kBleedFloor = 1.0f;
inline constexpr float kMostBleedHealth = 1000.0f;

// His health after `seconds` of bleeding (as it was when he does not bleed).
inline float Bled(const Settings& s, float health, float most, float seconds) {
    if (!(s.allyHarm > 1.0f) || !std::isfinite(health) || !std::isfinite(most) ||
        !std::isfinite(seconds) || !(most > 0.0f) || most > kMostBleedHealth ||
        !(health > kBleedFloor) || !(seconds > 0.0f)) {
        return health;
    }
    const float lost = most * kBleedPerHarm * (s.allyHarm - 1.0f) * (seconds > 1.0f ? 1.0f : seconds);
    const float after = health - lost;
    return after > kBleedFloor ? after : kBleedFloor;
}

// --- Counting with the world's list (debugtools::AllFoesNear and AlliesNear) -------------------

// The people near Jin from the rosters and from the world's list (every character the game
// adds, AllFoes.h), each counted once. Bout 160: the intro's Mongols were in no tracked
// roster ("0 enemies ... 128 rosters (0 of the enemy near)") while the census fought them.
inline int CountUnion(const uintptr_t* a, int na, const uintptr_t* b, int nb) {
    int n = 0;
    for (int i = 0; i < na; ++i) {
        bool seen = a[i] == 0;
        for (int k = 0; k < i && !seen; ++k) seen = a[k] == a[i];
        if (!seen) ++n;
    }
    for (int i = 0; i < nb; ++i) {
        bool seen = b[i] == 0;
        for (int k = 0; k < na && !seen; ++k) seen = a[k] == b[i];
        for (int k = 0; k < i && !seen; ++k) seen = b[k] == b[i];
        if (!seen) ++n;
    }
    return n;
}

// --- The rosters the hooks saw -----------------------------------------------------------------

// Bout 160: the table of 128 rosters was full from the first fight on ("128 rosters"), so the
// rosters the script started later (the beach's Mongols) were never tracked. Now a new roster
// always gets in: when full, the one seen longest ago goes (its spots and our members with it).
class RosterList {
public:
    static constexpr int kSize = 128;

    // Adds `roster` (seen at `tick`). Returns the roster evicted to make room, or 0.
    uintptr_t Add(uintptr_t roster, uint64_t tick) {
        if (!roster) return 0;
        for (int i = 0; i < count_; ++i) {
            if (at_[i] == roster) return 0;
        }
        uintptr_t evicted = 0;
        if (count_ == kSize) {
            int oldest = 0;
            for (int i = 1; i < count_; ++i) {
                if (Last(i) < Last(oldest)) oldest = i;
            }
            evicted = at_[oldest];
            at_[oldest] = roster;
            seen_[oldest] = tick;
            used_[oldest] = tick;
            return evicted;
        }
        at_[count_] = roster;
        seen_[count_] = tick;
        used_[count_] = tick;
        ++count_;
        return evicted;
    }

    // Takes it out (the last takes its place). True if it was there.
    bool Remove(uintptr_t roster) {
        for (int i = 0; i < count_; ++i) {
            if (at_[i] == roster) {
                --count_;
                at_[i] = at_[count_];
                seen_[i] = seen_[count_];
                used_[i] = used_[count_];
                at_[count_] = 0;
                seen_[count_] = 0;
                used_[count_] = 0;
                return true;
            }
        }
        return false;
    }

    int count() const { return count_; }
    uintptr_t at(int i) const { return i >= 0 && i < count_ ? at_[i] : 0; }
    // When it was added (its start), as given to Add.
    uint64_t seen(int i) const { return i >= 0 && i < count_ ? seen_[i] : 0; }
    // A roster with people near Jin now (more_enemies.txt's bigger groups, 2026-12-09): it is
    // kept over those not used since. The pools' spawns started a roster every few frames, and
    // a camp's roster, started long ago, was the first to go.
    void Touch(int i, uint64_t tick) {
        if (i >= 0 && i < count_ && tick > used_[i]) used_[i] = tick;
    }

private:
    uint64_t Last(int i) const { return used_[i] > seen_[i] ? used_[i] : seen_[i]; }
    uintptr_t at_[kSize] = {};
    uint64_t seen_[kSize] = {};
    uint64_t used_[kSize] = {};
    int count_ = 0;
};

// The allies that the Mongols hit near Jin lately. The intro's samurai may not be members of
// the rosters the mod tracks (unknown until the headset), so they are also counted this way:
// each samurai the damage function saw a Mongol hit within kRecentMs. Kept for the newest
// kKept; a new one takes the oldest's place.
inline constexpr uint64_t kRecentMs = 20000;

class Recent {
public:
    static constexpr int kKept = 32;

    void Note(uintptr_t who, uint64_t nowMs) {
        if (!who) {
            return;
        }
        int oldest = 0;
        for (int i = 0; i < kKept; ++i) {
            if (who_[i] == who || who_[i] == 0) {
                who_[i] = who;
                when_[i] = nowMs;
                return;
            }
            if (when_[i] < when_[oldest]) oldest = i;
        }
        who_[oldest] = who;
        when_[oldest] = nowMs;
    }

    // Those hit within kRecentMs of `nowMs`, into `out` (at most `most`); how many.
    int Lately(uint64_t nowMs, uintptr_t* out, int most) const {
        int n = 0;
        for (int i = 0; i < kKept && n < most; ++i) {
            if (who_[i] && nowMs >= when_[i] && nowMs - when_[i] <= kRecentMs) {
                out[n++] = who_[i];
            }
        }
        return n;
    }

    void Reset() { *this = Recent(); }

private:
    uintptr_t who_[kKept] = {};
    uint64_t when_[kKept] = {};
};

// The hit's new health amount: damage (below 0) times `harm`; anything else (a heal, a block
// with no damage, the game's killing blow, nonsense) as it was.
inline float Harmed(float amount, float harm) {
    if (!std::isfinite(amount) || amount >= 0.0f || amount <= kKillAmount ||
        !std::isfinite(harm) || !(harm > 1.0f)) {
        return amount;
    }
    const float out = amount * harm;
    return std::isfinite(out) && out > kKillAmount ? out : amount;
}

// --- When -----------------------------------------------------------------------------------

// The game's frame time, from one game frame to the next (the clock moved), smoothed. A frame
// longer than kLongFrameMs is a pause or a load, not the fight: it is left out. Until
// kWarmFrames frames were seen the rate is not known, and no wave starts.
inline constexpr double kLongFrameMs = 250.0;
inline constexpr int kWarmFrames = 30;
inline constexpr double kSmooth = 0.05;  // about the last 20 frames

struct FrameRate {
    double ms = 0.0;
    int frames = 0;

    void Add(double frameMs) {
        if (!(frameMs > 0.0) || frameMs > kLongFrameMs) {
            return;
        }
        ms = frames == 0 ? frameMs : ms + (frameMs - ms) * kSmooth;
        ++frames;
    }
    double Fps() const { return frames > 0 && ms > 0.0 ? 1000.0 / ms : 0.0; }
    // Room for more people: the game makes at least <min fps> frames a second.
    bool Room(float minFps) const {
        if (!(minFps > 0.0f)) {
            return true;
        }
        return frames >= kWarmFrames && Fps() >= static_cast<double>(minFps);
    }
};

// A new wave: the frame rate has room, and <gap> seconds passed since the last one.
inline bool WaveDue(const Settings& s, const FrameRate& rate, uint64_t nowMs, uint64_t lastWaveMs) {
    if (!rate.Room(s.minFps)) {
        return false;
    }
    return lastWaveMs == 0 || nowMs - lastWaveMs >= static_cast<uint64_t>(s.gap * 1000.0f);
}

// --- Where ----------------------------------------------------------------------------------

// A new member appears where the roster's own people appeared (its entry's place). Of those
// places, the best is out of the player's view and at the edge of the fight: behind or to the
// side of where the head looks, or far away. Score: higher is better; below 0 is in view and
// near. The world is Z-up, in cm; `yaw` is where the head looks, in radians (0 is +X).
inline constexpr float kFarCm = 3500.0f;      // as far as this is "at the edge" even in view
inline constexpr float kNearestCm = 1200.0f;  // nearer than this is never chosen
inline constexpr float kViewHalf = 1.05f;     // 60 degrees each side: what the eyes see

inline float SpotScore(const float spot[3], const float eye[3], float yaw) {
    const float dx = spot[0] - eye[0], dy = spot[1] - eye[1];
    const float d = std::sqrt(dx * dx + dy * dy);
    if (!std::isfinite(d) || d < kNearestCm) {
        return -1000.0f;
    }
    float off = std::atan2(dy, dx) - yaw;
    while (off > 3.14159265f) off -= 6.2831853f;
    while (off < -3.14159265f) off += 6.2831853f;
    const float angle = std::fabs(off);
    const bool unseen = angle > kViewHalf;
    const bool atEdge = d >= kFarCm;
    // Out of view counts most, then distance (up to 60 m).
    const float dist = (d > kNearCm ? kNearCm : d) / kNearCm;
    if (unseen) {
        return 2.0f + angle + dist;
    }
    if (atEdge) {
        return 1.0f + dist;
    }
    return -1.0f + dist;
}

// Whether a spot of that score may be used now: out of view or at the edge, or any spot that
// is not too near once the wave has waited kWaitInViewMs for a better one ("where possible").
inline constexpr uint64_t kWaitInViewMs = 8000;
inline bool SpotOk(float score, uint64_t waitedMs) {
    if (score >= 1.0f) {
        return true;
    }
    return score > -1000.0f && waitedMs >= kWaitInViewMs;
}

// --- Safety ---------------------------------------------------------------------------------

// A member of ours whose person did not appear in kAppearMs is defeated in its roster by the
// game's own code (the roster would wait for it to be defeated), and left in the roster's
// list: never taken out. Taking it out freed it while the game's AI still held it (a weak
// pointer, +0xA47070's list, that the free set to 0): bout 241 crashed at +0x945830 reading
// 0x28. After kMostFailures of those in one fight, the fight gets no more.
inline constexpr uint64_t kAppearMs = 12000;
inline constexpr int kMostFailures = 3;
// A member's state (+0xA4; +0x945730 reads it while the member has a roster): 3 defeated.
inline constexpr uintptr_t kMemberState = 0xA4;
inline constexpr int32_t kMemberDefeated = 3;

// What becomes of a member of ours that did not appear in kAppearMs: left alone when it is no
// longer in its roster's list, when its person came after all, or when it is already defeated;
// defeated otherwise.
enum class Unspawned { Leave, Defeat };
inline Unspawned WhatOfUnspawned(bool inRoster, bool hasPerson, int32_t state) {
    if (!inRoster || hasPerson || state == kMemberDefeated) {
        return Unspawned::Leave;
    }
    return Unspawned::Defeat;
}
// A fight ends when no enemy is near Jin for kFightGapMs (Fighting); the next one starts its
// count again.
inline constexpr uint64_t kFightGapMs = 30000;

}  // namespace tsv::horde
