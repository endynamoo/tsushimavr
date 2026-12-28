#pragma once

#include <cmath>
#include <cstdint>

// Jin down: downed (his life state 2, no health) or dead (3). 2026-12-11, the owner: "I was able
// to keep my weapon in my hand and keep guarding, and that would keep me alive while I was also
// in a dying state." The live logs of that day: at 12:24:25.583 and 12:25:48.830 Jin was DOWNED,
// and 45 to 51 ms later the mod still pressed LB for an attack ("direct: the guard for block NOT
// taken ...: LB instead", "parry: LB for an attack"), held it ("block probe: Jin's LB pressed and
// held"), and a swing of his still made a real hit 158 ms into the down; at 13:36:35.562, 2.7 s
// into one, it still judged a perfect parry. Only his death (life state 3) let go of the katana
// (ThrowRelease.h DeathEdge), so all through the down he held it and guarded with it.
//
// Now the down is the death's edge for the hands: every held weapon lets go as he goes down, and
// the mod's defence for him stops (no LB, no attack met by the blade, no forearm guard, no parry,
// counter or dash-kill, no swing's hit). The game's own down plays out to his death. If he gets
// back up from a down (the game's revive), the weapons lie where they fell and the force pull
// brings them back as usual; after a real death that he comes back from in place (bout 88), the
// sword is given back as before.
//
// Genjutsu's lethal guard (GenjutsuGame.cpp Guard) is not stopped by this: it spares the killing
// hit itself, while his life state is still 0, so it acts before the down could begin; once he
// is down (any life state but 0) it lets every hit through (LethalGuardMay).
namespace tsv::jindown {

inline constexpr int32_t kAlive = 0;

// Downed or dead: he holds nothing and guards nothing.
inline bool Down(bool dead, bool downed) { return dead || downed; }

// Genjutsu's lethal guard may spare this hit: only while he is alive (life state 0), or when his
// life state is not read (then his health decides, as before).
inline bool LethalGuardMay(bool lifeRead, int32_t life) { return !lifeRead || life == kAlive; }

enum class Event {
    None,
    Down,  // he went down (downed or dead) from up: every held weapon lets go now
    Died,  // downed before, dead now: the weapons are gone already, nothing more lets go
    Up,    // up again (the game's revive, or a reload)
};

inline const char* Name(Event e) {
    switch (e) {
        case Event::None: return "none";
        case Event::Down: return "down";
        case Event::Died: return "died";
        case Event::Up: return "up";
    }
    return "?";
}

// Each image: the edges of his down.
class Watch {
public:
    Event Update(bool dead, bool downed) {
        const bool down = Down(dead, downed);
        Event e = Event::None;
        if (down && !down_) {
            e = Event::Down;
            diedInDown_ = dead;
        } else if (down && dead && !dead_) {
            e = Event::Died;
            diedInDown_ = true;
        } else if (!down && down_) {
            e = Event::Up;
            upAfterDeath_ = diedInDown_;
            diedInDown_ = false;
        }
        down_ = down;
        dead_ = dead;
        return e;
    }
    bool down() const { return down_; }
    // At Event::Up: whether he had died (life state 3) in that down, not only been downed.
    bool upAfterDeath() const { return upAfterDeath_; }

private:
    bool down_ = false;
    bool dead_ = false;
    bool diedInDown_ = false;
    bool upAfterDeath_ = false;
};

// Up again: the sword given back only after a real death he came back from in place (bout 88),
// and not with spirit.txt `hard` (keepAtDeath); from a down alone, the force pull brings it.
inline bool GivesBack(Event e, bool upAfterDeath, bool keepAtDeath) {
    return e == Event::Up && upAfterDeath && !keepAtDeath;
}

// --- The down is the dying (2026-12-18) ----------------------------------------------------------
// The owner: "When down/dying state kicks in it can be double triggered while being hit in
// progress, it should accelerate you down not retry the down state. The held weapons needs to
// fly out too to reflect the death."
//
// [log 08:54:57.701] "Jin is DOWNED ... his weapons drop", yet the katana flew out only at the
// death, 3.5 s later (08:55:01.264 "death: Jin died: let go of the katana", 01.299 "flies out of
// his hand at 455 cm/s"); 09:01:32.381 -> 33.641 and 08:59:19.012 -> 23.793 the same. The cause
// [code]: the hands' release (CameraProbe.cpp DriveDraw's DeathEdge, and DriveTanto) runs only
// while the player has his arms, and a down gives them to the game (TurnJin: control 0, bout 207),
// so PoseJinArms returned before it. With final death (spirit.txt `final_death`, a down always
// ends in his death) the release now runs through the down too. With a revive possible, as before:
// the game's down keeps the katana, and it flies out at a death.
inline bool HandsLetGoInDown(bool downed, bool finalDeath) { return downed && finalDeath; }

// The fly-out (the owner, bout 203: "I still held my katana when I died, it should fly out"): on
// top of the hand's own launch (ThrowRelease.h), flung away from his body, up and out, tumbling.
// Two numbers in 0..1 for each throw (an LCG, as the katana's since 2026-12-03).
struct Toss {
    float r1 = 0.5f;
    float r2 = 0.5f;
};
inline Toss NextToss(uint32_t* seed) {
    *seed = *seed * 1664525u + 1013904223u;
    Toss t;
    t.r1 = static_cast<float>((*seed >> 8) & 0xFFFF) / 65535.0f;
    t.r2 = static_cast<float>((*seed >> 20) & 0xFFF) / 4095.0f;
    return t;
}
inline constexpr float kFlingAcross = 220.0f;      // cm/s along the ground, at the least
inline constexpr float kFlingAcrossMore = 180.0f;  // and up to this much more
inline constexpr float kFlingUp = 260.0f;          // cm/s up, at the least
inline constexpr float kFlingUpMore = 120.0f;
inline constexpr float kFlingTurn = 1.2f;          // rad: up to about 35 degrees either way
inline constexpr float kTumble = 4.0f;             // rad/s end over end, 4 to 8
// `place` the weapon in the world (its Z along the blade), `root` his: `v` (cm/s) and `spin`
// (rad/s) get the fling added. Away from his body on the flat; with the weapon over his middle
// (under 5 cm away), along its own X instead.
inline void Fling(const float place[16], const float root[16], Toss t, float v[3], float spin[3]) {
    float away[2] = {place[12] - root[12], place[13] - root[13]};
    float len = std::hypot(away[0], away[1]);
    if (len < 5.0f) {
        away[0] = place[0];
        away[1] = place[1];
        len = std::hypot(away[0], away[1]);
    }
    if (len > 1e-3f) {
        const float turn = (t.r1 - 0.5f) * kFlingTurn;
        const float c = std::cos(turn), s = std::sin(turn);
        const float x = away[0] / len, y = away[1] / len;
        const float across = kFlingAcross + kFlingAcrossMore * t.r2;
        v[0] += (x * c - y * s) * across;
        v[1] += (x * s + y * c) * across;
    }
    v[2] += kFlingUp + kFlingUpMore * t.r1;
    // End over end, about the level line across the blade (weapon_physics.txt).
    const float across[2] = {place[9], -place[8]};
    const float size = std::hypot(across[0], across[1]);
    if (size > 0.1f) {
        for (int i = 0; i < 2; ++i) {
            spin[i] += across[i] / size * (kTumble + kTumble * t.r2);
        }
    }
}

// The blows on him while he is down. [log] 08:35:59.412 (bout 383), 2.2 s into a down: "JIN starts
// a NEW move 191645B7ADAC666F (kind 0x404)"; 08:59:23.753-.754: 8 hits by 3DC67FEE000 "passed to
// the game: Jin is DOWNED" (the game's own kill of a downed man then). The game's hit on a downed
// player plays its reaction again (the down "double triggered"). With final death, a blow on him in
// the down is dropped at the hits' submit, as the mod drops a hit its blade meets (BlockHit.cpp
// OnSubmit: no damage, no reaction), and each such blow brings his death closer instead
// (spirit.txt `down_blow`, seconds cut off the down's end, SpiritGame.cpp).
//
// One attack submits several requests in an image (8 in 1 ms at 08:59:23.754): one blow is one
// (striker, attack id), and a striker's requests within kSameBlowMs of his last are the same blow.
inline constexpr uint64_t kSameBlowMs = 150;
inline constexpr int32_t kTicksPerSecond = 1440;  // the game's clock (+0x149EDF4)
inline constexpr int32_t kNever = 0x7FFFFFFF;     // the down's end when none (+0x8FBA88)
inline constexpr float kMostCutSeconds = 60.0f;

class DownBlows {
public:
    // A hit by `striker` (attack `id`) at `nowMs` in the down that began at `downStart` (the
    // game's clock, his +0x3E00): true when it is a new blow. Another down forgets the last's.
    bool Blow(int32_t downStart, uintptr_t striker, uint32_t id, uint64_t nowMs) {
        if (!active_ || downStart != start_) {
            *this = DownBlows();
            active_ = true;
            start_ = downStart;
        }
        for (Seen& s : seen_) {
            if (s.striker && s.striker == striker && (s.id == id || nowMs - s.at <= kSameBlowMs)) {
                s.at = nowMs;
                s.id = id;
                return false;
            }
        }
        seen_[next_] = Seen{striker, id, nowMs};
        next_ = (next_ + 1) % kSeen;
        ++count_;
        return true;
    }
    // The blows counted in the down that began at `downStart` (0 for another down).
    int Count(int32_t downStart) const { return active_ && downStart == start_ ? count_ : 0; }
    void Reset() { *this = DownBlows(); }

private:
    struct Seen {
        uintptr_t striker = 0;
        uint32_t id = 0;
        uint64_t at = 0;
    };
    static constexpr int kSeen = 8;
    Seen seen_[kSeen] = {};
    int next_ = 0;
    int count_ = 0;
    int32_t start_ = 0;
    bool active_ = false;
};

// The cut, in the game's ticks (1/1440 s), for `blows` blows of `perBlow` seconds each.
inline int32_t CutTicks(int blows, float perBlow) {
    if (blows <= 0 || !(perBlow > 0.0f)) return 0;
    const double seconds = std::fmin(static_cast<double>(blows) * perBlow, kMostCutSeconds);
    return static_cast<int32_t>(seconds * kTicksPerSecond + 0.5);
}

// The down's end (the game's clock) with the cut: never (kNever) stays never.
inline int32_t EndAfterCut(int32_t end, int32_t cut) {
    if (end == kNever || cut <= 0) return end;
    const int64_t e = static_cast<int64_t>(end) - cut;
    return e < INT32_MIN ? INT32_MIN : static_cast<int32_t>(e);
}

// `down <s>` (spirit.txt): with final death the down lasts this long at most, blows or none. The owner,
// 2026-12-28 (bout 411): "Can you hotfix that fake death that happened". The health was gone, the sword flew out of
// the hand, and the samurai lay "downed" for the game's 3.5 s with no revive to wait for (22.6 s with a menu in
// between), and only then died. 0: on to the death at once.
inline int32_t EndByLength(int32_t end, int32_t start, float seconds) {
    if (end == kNever || !(seconds >= 0.0f)) return end;
    const int64_t e = static_cast<int64_t>(start) + static_cast<int64_t>(static_cast<double>(seconds) * kTicksPerSecond + 0.5);
    return e < end ? static_cast<int32_t>(e) : end;
}

// What the hits' submit does with a hit on him (BlockHit.cpp OnSubmit, with final death).
enum class DownHit {
    Pass,    // not downed, death not final, not an attack's blow (a fall, fire): as before
    Game,    // the game's own end of the down (+0xB86856's submit: his death): never dropped
    Pair,    // a pair has him (an enemy's kill move on the downed man): the game's own kill
    Drop,    // dropped: no reaction; it counts as a blow on him
};
inline const char* DownHitName(DownHit h) {
    switch (h) {
        case DownHit::Pass: return "pass";
        case DownHit::Game: return "the game's own end of the down";
        case DownHit::Pair: return "a pair has him (the game's own kill)";
        case DownHit::Drop: return "dropped";
    }
    return "?";
}
// `fromDownEnd`: submitted by the down's own end; `enemy`: an attack's hit (an enemy's weapon, an
// arrow; not a fall or fire);
// `pairState`: his comp +0x10B0 (-1 in no pair).
inline DownHit OnDownHit(bool downed, bool finalDeath, bool fromDownEnd, bool enemy, int32_t pairState) {
    if (!downed || !finalDeath) return DownHit::Pass;
    if (fromDownEnd) return DownHit::Game;
    if (!enemy) return DownHit::Pass;
    if (pairState != -1) return DownHit::Pair;
    return DownHit::Drop;
}

}  // namespace tsv::jindown
