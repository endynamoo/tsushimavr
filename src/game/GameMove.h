#pragma once

#include <cstdint>

// The game's own attack moves that a real swing hands Jin to: its finisher, its counter
// after a perfect parry, its dash strike after a perfect dodge, and (later) the strike of
// a standoff. The mod presses X; the game then has Jin's body (NativeFinisher.h) until the
// move has landed and played out, or has clearly missed. Pure logic, tested in
// tests/native_climb_selftest.cpp.
//
// Each kind has its own timing, from the logs of 2026-12-02: the finisher and the counter
// landed 0.25 s after X; the dodge's dash strike 0.80 to 0.83 s after it, so ending at
// 0.8 s cut it short and took Jin away from the game as it struck.
//
// The execution: a stab into an enemy whose guard is broken (Broken.h) is the game's
// attack too, whatever his health. Its finisher landed 250 to 262 ms after X in all 11
// logged, so it gets a little more than the finisher (the stagger may have pushed him a
// step away), and the same time after, for an attack that hits without killing.
//
// Ending the suffering: an enemy downed with no health but not dead (his life state at
// +0x3DFC is 2: 0 alive, 3 dead; bout 21, 25D7832F000 lay 27 s in it) is the game's
// "end suffering" on X (hit flags 03400001, the kill 547 ms after X). A stab into him is
// that move. His health is already 0, so it has landed when he is dead (MoveValue).
// The owner, bout 36: it must be easier. Any swing into him starts it now, not only a stab
// (three cuts were refused), and X is held kEndSufferingPressMs, as the game expects X held
// for it (three of four 150 ms taps started it and lost it; the one that landed did 562 ms
// after X).
//
// X while LB is down does nothing: the game keeps Jin in his guard. In bouts 13 to 22 the
// finisher's X landed 14 times, always 250 to 266 ms after X, and missed 15 times. In 14
// of the misses the mod's own LB for a block (held 1.6 s, BlockHit.cpp) was still down as
// X went in; in none of the landings was it. The 15th came 0.5 s after another X had
// missed, which is kept out already (4 s). Jin started nothing in the misses: his action
// (kJinAction) stayed the same for at least 119 ms after X in all 15, and in all 14
// landings it had changed within 68 ms (the state records, 16 a second). So a finisher is
// not X while LB is down or just let go (GuardStopsX), and one whose X started nothing in
// startMs goes back to the player at once (Event::NotStarted), not after landMs.
namespace tsv::gamemove {

inline constexpr unsigned kEndSufferingPressMs = 900;
inline constexpr uintptr_t kLifeState = 0x3DFC;  // int: 0 alive, 2 downed, 3 dead
inline constexpr int32_t kDowned = 2;
inline constexpr int32_t kDead = 3;

// Downed and suffering: no health, and not dead yet.
inline bool Suffering(int32_t life, float health) { return life == kDowned && !(health > 0.0f); }

// Jin is dead only when the game says so (his life state 3). His health can sit at 0 while
// he is only downed and gets back up (bout 202: 10 s at 0, then up with 1): not a death, so
// his sword stays in his hand. Unread life state: his health alone, as before.
inline bool JinDead(bool lifeRead, int32_t life, float health) {
    return lifeRead ? life == kDead : !(health > 0.0f);
}

// Assassination: the tanto's (Tanto.h), the game's own on an unaware enemy, never a swing's.
// Mushin: the dash strike out of Mushin's focus (Mushin.h): X aimed at the nearest enemy in
// front, the two pulled together (the dash), and it always lands (the player's hit after a
// miss, made once Jin's move is over), with the game's time slowed (so its times are long).
// KageKubi: the tanto's blink (KageKubi.h): Jin pulled to the nearest enemy in front in a
// black-out, then X (or Y, `pair heavy`) aimed at him with his health lowered so that it kills;
// it always lands too (the player's killing hit after a miss), in the world's own time.
// MushinDive: Mushin's strike as the game's dive (Mushin.h StrikeMove::Dive): no X, the mod asks
// the perfect dodge's dash strike itself, aimed at the enemy; X (Kind::Mushin) if it does not
// start. Jin moves by himself in it (the roommove dash still closes the gap).
// IaiCounter: the Iai Flash (Iai.h): no X, the mod asks the perfect parry's counter itself, by its
// key, at the enemy in reach, outside any parry; no pull, at the world's own speed.
// TantoImpale: the tanto's perfect parry -> the dive (TantoImpale.h): asked by key as MushinDive,
// but not Mushin's (no late hit, no Mushin stretch); the tanto stays in the hand through it.
// Backstab: the tanto's stab at a neck from behind (Backstab.h): the game's assassination asked by
// key at him (no button), aware or not; its start checked as the dive's, and the mod's killing or
// heavy hit if it never starts.
enum class Kind { Finisher, Counter, DodgeDash, Standoff, Execution, EndSuffering, Assassination,
                  Mushin, KageKubi, MushinDive, IaiCounter, TantoImpale, Backstab };

// The kinds that are Mushin's strike (the late hit makes them always land).
inline bool IsMushin(Kind kind) { return kind == Kind::Mushin || kind == Kind::MushinDive; }

// The kinds the mod asks of Jin's katana by key (RealHit.cpp AskDive), with no X.
inline bool AskedByKey(Kind kind) {
    return kind == Kind::MushinDive || kind == Kind::IaiCounter || kind == Kind::TantoImpale ||
           kind == Kind::Backstab;
}

// The kinds asked as the dive (RealHit.cpp StartDive): asked again while nothing started.
inline bool IsDive(Kind kind) { return kind == Kind::MushinDive || kind == Kind::TantoImpale; }

// Jin's action (uint32, the same value twice, at +0x16D0 and +0x16D4): it goes up when he
// starts something new, such as the attack of X (0x3C7 to 0x40C in the 55 ms after one
// finisher's X, bout 13). From the state records of bouts 13 to 22.
inline constexpr uintptr_t kJinAction = 0x16D0;
inline constexpr int64_t kUnknown = -1;  // an action that could not be read

// LB let go this short a time ago still keeps X from the game. A guess: no logged X came
// so soon after LB went up (the nearest landing came 1.5 s after).
inline constexpr uint64_t kAfterGuardMs = 150;
// Bout 24: all four killing swings after guard breaks came with LB down (a guard held 0.7
// to 2 s) and were plain hits. Now the mod lets go of LB for the finisher, and X goes in
// this long after (past kAfterGuardMs).
inline constexpr uint32_t kLetGoForXMs = 160;
// How long LB stays let go: X, and the move until it has landed and played out.
inline constexpr uint32_t kLetGoHoldMs = 1400;

// Whether LB on the pad (down now, or let go `sinceLetGoMs` ago) keeps the X of `kind` from
// doing anything. The finisher and the execution are X from Jin's own stance. The counter
// and the dash strike come in the game's slow motion just after a parry or a dodge, and
// all of them landed; ending the suffering is left as it was.
inline bool GuardStopsX(Kind kind, bool lbDown, uint64_t sinceLetGoMs) {
    if (kind != Kind::Finisher && kind != Kind::Execution && kind != Kind::Mushin &&
        kind != Kind::KageKubi) {
        return false;
    }
    return lbDown || sinceLetGoMs < kAfterGuardMs;
}

struct Profile {
    const char* name;
    uint32_t landMs;   // it has landed by then, or it missed
    uint32_t afterMs;  // after it lands, the rest of the move
    bool pulls;        // the two float together (the dash moves Jin by itself)
    uint32_t startMs;  // Jin's action has changed by then, or X did nothing; 0: not checked
    // With SetEndByAction: after it lands, the move is the game's for at least endMinMs;
    // then it ends as soon as Jin's action changes (the game starts something else: his
    // stance again, or the player's stick or button), and at endMaxMs at the latest.
    uint32_t endMinMs;
    uint32_t endMaxMs;
};

inline Profile ProfileOf(Kind kind) {
    switch (kind) {
        // After it lands, the game's animation runs on: ending 0.4 s after the kill cut
        // every finisher and counter short (2026-12-02, bout 15).
        // Its X changed Jin's action within 68 ms in all 14 landings, and in none of the 15
        // misses within 119 ms: by 150 ms it has, or X did nothing.
        // Ended by Jin's action (bout 65, 2026-12-03: more of the game's animation). In
        // bouts 68 and 69 the two finishers' actions changed 1536 and 1709 ms after they
        // landed (nothing in between), and the dash strikes' 750 ms after, or not by 1400.
        case Kind::Finisher: return {"finisher", 450, 1600, true, 150, 1200, 2400};
        case Kind::Counter: return {"counter", 800, 1200, true, 0, 800, 1800};
        case Kind::DodgeDash: return {"dash strike", 1300, 1000, false, 0, 600, 1600};
        case Kind::Standoff: return {"standoff strike", 1500, 1600, false, 0, 1200, 2400};
        // Not checked early: no execution is in the state records yet.
        case Kind::Execution: return {"execution", 550, 1600, true, 0, 1200, 2400};
        // He lies on the ground: Jin goes to him by himself, and lifting a lying body
        // toward him would look wrong.
        case Kind::EndSuffering: return {"end-suffering", 1000, 1600, false, 0, 1200, 2400};
        // The tanto's (Tanto.h). The game takes Jin to the enemy by itself, and its kill comes
        // late in a long animation: not measured yet (docs/TANTO.md). kLongestMs ends it.
        case Kind::Assassination: return {"assassination", 1800, 1600, false, 0, 1200, 2400};
        // Mushin's X: the pull is the dash, it may cross 8 m. No early "nothing started" check.
        // Bout 212 (Jin at his real speed in the focus since bout 165): X landed 297 to 875 ms
        // after X; the 2 s wait of the old x0.3 focus held every miss 2 s. Stretched by Start's
        // `stretch` when Jin is slowed with the world (Mushin.h MoveStretch).
        // The finisher's X from 1.1 to 1.6 m in front of him (the blink's arrival), in the
        // world's own time: a little more than the finisher to land, and its "nothing started".
        case Kind::KageKubi: return {"Kage-Kubi cut", 800, 1600, true, 150, 1200, 2400};
        case Kind::Mushin: return {"Mushin dash strike", 1200, 1000, true, 0, 600, 1600};
        // The dodge's dash strike asked by the mod: it started in the frame of its ask and hit
        // 337 ms later (bout 108), at Jin's own speed (Mushin keeps him at real speed; the
        // times are stretched by GameMove::Start's `stretch` when he is slowed). Its start is
        // checked: an ask the game refused changed nothing, and X goes instead. 1.2 s to land,
        // as the roommove dash may need 0.35 s to close 8 m first. After it, as the dash strike.
        case Kind::MushinDive: return {"Mushin dive strike", 1200, 1000, false, 300, 600, 1600};
        // The Iai Flash's counter (Iai.h): the parry counter's own timing (Counter), asked by key
        // as the dive is (its start checked at 300 ms), and no pull: it covers no distance.
        case Kind::IaiCounter: return {"Iai counter", 800, 1200, false, 300, 800, 1800};
        // The tanto's impale (TantoImpale.h): the dive's own timing, asked from 1 to 5 m.
        case Kind::TantoImpale: return {"tanto impale", 1200, 1000, false, 300, 600, 1600};
        // The backstab (Backstab.h): the assassination's own length (not measured yet), its ask
        // checked as the dive's (the game starts it in the ask, or not at all).
        case Kind::Backstab: return {"backstab", 1800, 1600, false, 300, 1200, 2400};
    }
    return {"move", 450, 700, true, 0, 0, 0};
}

// Which of the game's moves a real hit becomes (finishers.txt), or false for its own hit.
// Any swing into a suffering enemy ends his suffering; then the game's slow motion after a
// perfect parry or dodge, a stab into a broken guard, and a swing that the game's own
// attack would kill.
inline bool Choose(bool slowMotion, bool dodge, bool thrust, bool broken, bool kills,
                   Kind* kind, bool suffering = false) {
    if (suffering) {
        *kind = Kind::EndSuffering;
    } else if (slowMotion) {
        *kind = dodge ? Kind::DodgeDash : Kind::Counter;
    } else if (thrust && broken) {
        *kind = Kind::Execution;
    } else if (kills) {
        *kind = Kind::Finisher;
    } else {
        return false;
    }
    return true;
}

// What GameMove::Update watches: his health, or for ending his suffering (health already
// 0) 1 until he is dead.
inline float MoveValue(Kind kind, float health, int32_t life) {
    if (kind == Kind::EndSuffering) {
        return life == kDead ? 0.0f : 1.0f;
    }
    return health;
}

inline constexpr uint32_t kAfterDeathMs = 400;  // the enemy is dead: a moment more
inline constexpr uint32_t kLongestMs = 3000;    // a safety net
// Once X has started an action of Jin's, the game is playing its move (a guard-broken
// enemy's finisher is a paired move that took more than 450 ms: bout 23, 13:52:00, where
// handing back and making the player's hit in the middle of it was followed by a crash).
// It then has this long to land.
inline constexpr uint32_t kStartedLandMs = 1600;

// Jin's own melee move: his melee component ([Jin + 0x9C8]) +0x500, -1 for none, 0 to 5 its
// phases (the 'move: JIN ... state a -> b' lines). kMoveStateUnknown: not read.
// The jank list (docs/JANK-LIST.md, bouts 59 to 108): 17 finishers, counters and dash strikes did
// not land (43 did), and each held Jin's body 1.60 to 2.29 s (kStartedLandMs). In the 15 whose move
// trace was on, Jin's own move had ended (state -1) 0.22 to 1.47 s after X, 0.3 to 1.5 s before the
// body came back. In the 43 landings the hit came 0.22 to 0.47 s after X, while his move ran (where
// traced, it ended 1.24 s or more after X). So once X has started his action, and a move of his has
// been seen starting since X and then stays ended for kMoveOverMs, the move is over: it missed, and
// the body goes back to the player then. If no move of his is seen starting (only the one before
// X), kStartedLandMs as before. Never sooner than kMoveOverFloorMs after X (the move before X may
// end just after it, bout 108: 19 ms), and only for the kinds whose strike is Jin's own move (an
// end-suffering walks to him first; the execution and the standoff have no trace yet).
inline constexpr uintptr_t kMoveStateOffset = 0x500;
inline constexpr int32_t kMoveStateUnknown = -2;
inline constexpr uint32_t kMoveOverMs = 150;
inline constexpr uint32_t kMoveOverFloorMs = 400;
// Mushin's strike, after its hit: his body is the game's at least this long (then as his move
// ends), so the hit's follow-through plays before the chain's next strike may start.
inline constexpr uint32_t kMushinAfterMs = 250;

// When a kill that landed gives the body back (the owner, bout 378: "I was in an animation too long we
// need a way to dynamically set the correct time to give control to the animation"). There the blow landed
// at 437 ms, Jin's action changed at 1561 and the katana was at rest again at 1593, but endMinMs (1200
// after the landing) took that change for the move's own and kept him to 2812: three swings ignored and a
// hit taken. In the 40 kills of bouts 371 to 378 no action changed between the landing and the move's end.
// So, for the finisher and the backstab, the first of these ends it:
//   his action changes, from kEndFloorMs after the landing on;
//   the weapon the kill was asked on has gone on to another move (AfterLanding::weaponOver);
//   the player asks for control (AfterLanding::wants: finishers.txt `release`, `release_stick`);
//   endMaxMs, as before.
inline constexpr uint32_t kEndFloorMs = 250;
inline bool EndsEarly(Kind kind) { return kind == Kind::Finisher || kind == Kind::Backstab; }
struct AfterLanding {
    bool weaponOver = false;
    bool wants = false;
};
enum class EndedBy { Time, Action, JinsMove, Weapon, Player };
inline const char* EndedByText(EndedBy e) {
    switch (e) {
        case EndedBy::Action: return "by Jin's action (the game started something else)";
        case EndedBy::JinsMove: return "as Jin's own move ended after its hit";
        case EndedBy::Weapon: return "as the weapon went on from the kill (at rest again)";
        case EndedBy::Player: return "by the player (a swing or the stick, after the follow-through)";
        default: return "by its time";
    }
}

// Whether the player asks for control back `in` ms after the landing: a new stroke of the hand from
// `releaseMs` on (`strokeAt` ms after the landing, 0 none), or the stick held from `stickMs` on. 0: never.
inline bool WantsControl(uint64_t in, uint64_t strokeAt, uint64_t stickHeldMs, uint32_t releaseMs, uint32_t stickMs) {
    if (releaseMs && in >= releaseMs && strokeAt >= releaseMs) return true;
    return stickMs && in >= stickMs && stickHeldMs >= 200;
}

// Mushin's strikes too (bout 210: his X's move ended at state -1 1.8 s after X, and the body was
// held 0.2 s more for nothing; the late hit then waited another 0.4 s).
inline bool EndsWithJinsMove(Kind kind) {
    return kind == Kind::Finisher || kind == Kind::Counter || kind == Kind::DodgeDash ||
           IsMushin(kind) || kind == Kind::IaiCounter || kind == Kind::TantoImpale;
}

// A move of the game's that started (Jin's action changed after X) and then missed: whether the
// player's own hit is made once Jin's move is over (RealHit.cpp g_lateHitAt). Mushin's strikes,
// Kage-Kubi and the backstab always did. The finisher, the counter and the dash strike too since
// the bandits, 2026-12-11 16:07:55 and 16:08:01: two killing cuts on a BanditArcher (20.33 and
// 3.28 health) were handed to the game's finisher, which started and missed, and nothing was
// made: "went from 20.33 to 20.33 health (the game's move is still on)". They are Jin's own
// attack, not a paired move, so the hit after it is safe. Not the execution (a paired move: bout
// 23's crash), nor ending his suffering (no hit to make).
inline bool LateHitAfterMiss(Kind kind, bool started, bool pendingKnown) {
    if (!started || !pendingKnown) {
        return false;
    }
    return IsMushin(kind) || kind == Kind::KageKubi || kind == Kind::Backstab ||
           kind == Kind::Finisher || kind == Kind::Counter || kind == Kind::DodgeDash;
}

// A hit the game itself made by Jin (the damage step's request, not one of the mod's: those carry
// flag 0x10000000) is the move landing, whatever it did to his health. Bout 108: the dash strike
// hit another enemy than the one watched, and was taken for a miss; a blocked hit leaves his
// health as it was. `onTarget`: on the move's own target.
inline constexpr uint32_t kModHitFlag = 0x10000000;
inline bool GameOwnHit(uint32_t flags) { return (flags & kModHitFlag) == 0; }

enum class Phase { None, Waiting, Landed };
// Missed: it did not land in landMs. NotStarted: its X did not even start an action of
// Jin's in startMs. Either way the caller makes the player's own hit.
enum class Event { Nothing, Landed, Missed, NotStarted, Done };

class GameMove {
public:
    // `action`: Jin's (kJinAction) as X goes in, or kUnknown, and then no early check.
    // `now` may be ahead: X goes in only then (LB let go first, kLetGoForXMs). Until then
    // nothing is timed, and the action X must change is the last one read before X, as
    // leaving his guard changes it.
    // `stretch` (1 or more): how much slower than normal Jin's moves play now (Mushin.h
    // MoveStretch: 1 while Mushin keeps him at real speed); the profile's times and kLongestMs
    // are that much longer. `moveStateBefore`: Jin's own move state (kMoveStateOffset) read just
    // before a move the mod starts itself in the same frame (the dive's ask), so its start is
    // seen at the first read after; unknown for X, whose move may start before that read.
    void Start(Kind kind, uint64_t now, float health, int64_t action = kUnknown,
               bool readActionAtStart = false, float stretch = 1.0f,
               int32_t moveStateBefore = kMoveStateUnknown) {
        rebase_ = readActionAtStart;
        kind_ = kind;
        profile_ = ProfileOf(kind);
        stretch_ = stretch > 1.0f && stretch <= 20.0f ? stretch : 1.0f;
        if (stretch_ > 1.0f) {
            const auto longer = [this](uint32_t ms) {
                return static_cast<uint32_t>(static_cast<float>(ms) * stretch_ + 0.5f);
            };
            profile_.landMs = longer(profile_.landMs);
            profile_.afterMs = longer(profile_.afterMs);
            profile_.startMs = longer(profile_.startMs);
            profile_.endMinMs = longer(profile_.endMinMs);
            profile_.endMaxMs = longer(profile_.endMaxMs);
        }
        longest_ = static_cast<uint64_t>(static_cast<float>(kLongestMs) * stretch_ + 0.5f);
        byHit_ = false;
        byMoveEnd_ = false;
        endedBy_ = EndedBy::Time;
        phase_ = Phase::Waiting;
        started_ = now;
        landed_ = 0;
        dead_ = 0;
        health_ = health;
        action_ = action;
        beforeX_ = kUnknown;
        actionAt_ = 0;
        landedAction_ = kUnknown;
        byAction_ = false;
        moveSeen_ = false;
        lastState_ = moveStateBefore;
        idleSince_ = 0;
        overByMove_ = false;
        noteOnly_ = false;
        gaveUp_ = false;
    }

    // The game says Jin started the move (the dive's own move began after its ask): as his
    // action changing, so the start check (Profile startMs) is met.
    void NoteStarted(uint64_t now) {
        if (phase_ == Phase::Waiting && !actionAt_ && now >= started_) {
            actionAt_ = now > started_ ? now : started_ + 1;
        }
    }

    // The dive asked in a counter window (RealHit.cpp StartDive, Mushin.h AskDiveInWindow):
    // only the dive's own start (NoteStarted) is its start, not a change of Jin's action (the
    // dodge's own end changes it while the asks go on), and "nothing started" waits for
    // GiveUpStart (the asks are over), not for startMs. Until the next Start.
    void WaitForNoteStart() { noteOnly_ = true; }
    void GiveUpStart() { gaveUp_ = true; }
    bool waitsForNote() const { return noteOnly_; }

    // finishers.txt without finisher_old_feel.txt: after it lands the move ends by Jin's
    // action (Profile endMinMs, endMaxMs), not at a fixed afterMs. Kept across moves.
    void SetEndByAction(bool on) { endByAction_ = on; }

    // `health`: the target's now; `action`: Jin's now, or kUnknown; `moveState`: Jin's own
    // melee move (kMoveStateOffset), or kMoveStateUnknown. Missed or NotStarted: the caller
    // makes the player's own hit (unless the move had started).
    // `gameHit`: the game's own hit by Jin on the target came since X (GameOwnHit): it landed,
    // even if his health did not fall (blocked, or a hit that does nothing to him).
    Event Update(uint64_t now, float health, int64_t action = kUnknown,
                 int32_t moveState = kMoveStateUnknown, bool gameHit = false,
                 const AfterLanding& after = {}) {
        if (phase_ == Phase::None) {
            return Event::Nothing;
        }
        if (now < started_) {
            // Before X: his action out of the guard, kept as the one X must change.
            if (rebase_ && action != kUnknown) {
                beforeX_ = action;
            }
            return Event::Nothing;
        }
        if (rebase_) {
            // The last action read before X, not the first one after it: X and the game's
            // reply to it can both come before the first camera update past X (bout 133: in
            // 4 of 7 finishers from a guard Jin's action changed 7 to 12 ms after X, before
            // that update, so the change was taken for the action before X, the move for
            // "nothing started" at 150 ms, and the killing swings came to nothing).
            rebase_ = false;
            action_ = beforeX_ != kUnknown ? beforeX_ : action;
        }
        if (now - started_ > longest_) {
            phase_ = Phase::None;
            return Event::Done;
        }
        if (phase_ == Phase::Waiting) {
            if (!noteOnly_ && !actionAt_ && action_ != kUnknown && action != kUnknown &&
                action != action_) {
                actionAt_ = now > started_ ? now : started_ + 1;  // he started something
            }
            if (health < health_ || gameHit) {
                phase_ = Phase::Landed;
                landed_ = now;
                byHit_ = !(health < health_);
                idleSince_ = 0;  // now Jin's move's end after the hit (IsMushin)
                if (!actionAt_) {
                    actionAt_ = landed_ > started_ ? landed_ : started_ + 1;  // it had started
                }
                if (!(health > 0.0f)) {
                    dead_ = now;  // a kill: the moment after it starts now
                }
                return Event::Landed;
            }
            // An action that cannot be read now is not taken for "nothing started". In a
            // counter window's dive, the asks' end is (WaitForNoteStart).
            if (noteOnly_) {
                if (gaveUp_ && !actionAt_) {
                    phase_ = Phase::None;
                    return Event::NotStarted;
                }
            } else if (profile_.startMs && action_ != kUnknown && action != kUnknown &&
                       !actionAt_ && now - started_ >= profile_.startMs) {
                phase_ = Phase::None;
                return Event::NotStarted;
            }
            // A move of Jin's that starts after X: from none (-1), or a lower phase than the
            // one before (a new move in place of the old, its -1 not seen between two reads).
            // The phase seen first after X says nothing: it may be the move before X.
            if (moveState != kMoveStateUnknown) {
                if (moveState >= 0 && lastState_ != kMoveStateUnknown &&
                    (lastState_ == -1 || moveState < lastState_)) {
                    moveSeen_ = true;
                }
                lastState_ = moveState;
            }
            // Started, and that move of his is over with nothing landed: a miss now.
            if (actionAt_ && moveSeen_ && EndsWithJinsMove(kind_)) {
                if (moveState >= 0) {
                    idleSince_ = 0;
                } else if (moveState == -1) {
                    if (!idleSince_) {
                        idleSince_ = now;
                    }
                    if (now - idleSince_ >= kMoveOverMs && now - started_ >= kMoveOverFloorMs) {
                        phase_ = Phase::None;
                        overByMove_ = true;
                        return Event::Missed;
                    }
                }
            }
            const uint32_t landBy =
                actionAt_ ? (profile_.landMs > kStartedLandMs ? profile_.landMs : kStartedLandMs)
                          : profile_.landMs;
            if (now - started_ > landBy) {
                phase_ = Phase::None;
                return Event::Missed;
            }
            return Event::Nothing;
        }
        if (!(health > 0.0f) && !dead_) {
            dead_ = now;
        }
        // Mushin's strikes end as Jin's own move ends (state -1 for kMoveOverMs, at least
        // kMushinAfterMs after the hit): bout 212 held his body 2.4 s after two kills for nothing
        // (his action did not change), a pause before every next enemy of the chain.
        if (IsMushin(kind_) && moveState != kMoveStateUnknown) {
            const uint64_t in = now - landed_;
            if (moveState >= 0) {
                idleSince_ = 0;
            } else if (moveState == -1) {
                if (!idleSince_) idleSince_ = now;
                if (now - idleSince_ >= kMoveOverMs && in >= kMushinAfterMs * stretch_) {
                    phase_ = Phase::None;
                    endedBy_ = EndedBy::JinsMove;
                    byMoveEnd_ = true;
                    return Event::Done;
                }
            }
        }
        if (endByAction_ && profile_.endMaxMs) {
            const uint64_t in = now - landed_;
            const bool early = EndsEarly(kind_);
            if (early && in >= kEndFloorMs && (after.weaponOver || after.wants)) {
                phase_ = Phase::None;
                endedBy_ = after.weaponOver ? EndedBy::Weapon : EndedBy::Player;
                return Event::Done;
            }
            if (action != kUnknown) {
                // Until then, every action it plays is still the move's own.
                const uint32_t least = early ? static_cast<uint32_t>(kEndFloorMs * stretch_) : profile_.endMinMs;
                if (in < least || landedAction_ == kUnknown) {
                    landedAction_ = action;
                } else if (action != landedAction_) {
                    phase_ = Phase::None;
                    endedBy_ = EndedBy::Action;
                    byAction_ = true;
                    return Event::Done;
                }
            }
            if (in > profile_.endMaxMs) {
                phase_ = Phase::None;
                return Event::Done;
            }
            return Event::Nothing;
        }
        if (now - landed_ > profile_.afterMs) {
            phase_ = Phase::None;
            return Event::Done;
        }
        return Event::Nothing;
    }

    void Stop() { phase_ = Phase::None; }
    bool running() const { return phase_ != Phase::None; }
    // Ends it now, with no event (the mod refused the game's move: bout 79's end-suffering).
    void Cancel() { phase_ = Phase::None; }
    Phase phase() const { return phase_; }
    Kind kind() const { return kind_; }
    const Profile& profile() const { return profile_; }
    uint64_t landedAfter() const { return landed_ ? landed_ - started_ : 0; }
    // Whether the last move ended because Jin's action changed (SetEndByAction).
    bool endedByAction() const { return byAction_; }
    // Whether it landed by the game's own hit with his health unchanged (Update's gameHit).
    bool landedByHit() const { return byHit_; }
    // Whether the last Mushin strike ended as Jin's own move ended after its hit.
    bool endedByMove() const { return byMoveEnd_; }
    EndedBy endedBy() const { return endedBy_; }
    // ms since it landed, 0 before that.
    uint64_t sinceLanded(uint64_t now) const { return phase_ == Phase::Landed && now > landed_ ? now - landed_ : 0; }
    float stretch() const { return stretch_; }
    uint64_t startedAt() const { return started_; }
    // Whether the last miss came because Jin's own move had ended (kMoveOverMs), and when it
    // ended (ms after X).
    bool missedByJinsMove() const { return overByMove_; }
    uint64_t jinsMoveEndedAfter() const { return idleSince_ ? idleSince_ - started_ : 0; }
    // How long after X Jin's action changed (ms), or -1: not seen, or not readable.
    int64_t actionAfter() const {
        return actionAt_ ? static_cast<int64_t>(actionAt_ - started_) : -1;
    }

private:
    Kind kind_ = Kind::Finisher;
    Profile profile_ = ProfileOf(Kind::Finisher);
    Phase phase_ = Phase::None;
    bool rebase_ = false;
    uint64_t started_ = 0;
    uint64_t landed_ = 0;
    uint64_t dead_ = 0;
    float health_ = 0.0f;
    int64_t action_ = kUnknown;
    int64_t beforeX_ = kUnknown;  // with rebase_: his action at the last update before X
    uint64_t actionAt_ = 0;
    int64_t landedAction_ = kUnknown;
    bool endByAction_ = false;
    bool byAction_ = false;
    bool moveSeen_ = false;    // a move of Jin's seen starting since X
    int32_t lastState_ = kMoveStateUnknown;  // its phase at the last read
    uint64_t idleSince_ = 0;   // and since when it has been over (0: running)
    bool overByMove_ = false;
    bool noteOnly_ = false;  // WaitForNoteStart
    bool gaveUp_ = false;    // GiveUpStart
    bool byHit_ = false;
    bool byMoveEnd_ = false;
    EndedBy endedBy_ = EndedBy::Time;
    float stretch_ = 1.0f;
    uint64_t longest_ = kLongestMs;
};

}  // namespace tsv::gamemove
