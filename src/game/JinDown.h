#pragma once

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

}  // namespace tsv::jindown
