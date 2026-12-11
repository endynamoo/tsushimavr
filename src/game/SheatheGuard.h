#pragma once

// No sheathing in a block or a parry (the weapon system, docs/WEAPON-SYSTEM.md). No game code
// here, so it can be tested on its own (sheathe_guard_selftest).
//
// The owner, bout 226: "with the tanto, when you block or parry with it, it can end up
// sheathed." Why: a block or a parry puts LB down for the game (game_parry.txt, or the
// player's own LB), and the game's block DRAWS its katana: its thing goes onto joint 637. A
// tanto that left its sheath while the katana was in its scabbard hangs on 637 too
// (tanto::AttachLatch), and the two never share a joint, so the tanto was sent back to its
// sheath (tanto::SharesWithKatana). A parry that becomes the game's own move (a pair, a
// finisher) sent it back as well (in.gameMove), and a reverse-grip guard low at the hip can
// hold its tip at the sheath's mouth (the escape, the insert).
//
// The log of bout 226 (12:05:55): "draw: SHEATHED ... game=1", then "tanto: the katana came
// onto its joint 637 while it was IN THE HAND: back to its sheath", with no LB down for the
// game: the game drew its katana for its own reasons too, so that path is closed whatever
// drew it.
//
// The rule: a weapon never goes into its sheath during a block or a parry, or for kGuardHold
// after one. Only the deliberate gesture puts it away, and only outside that time. A tanto in
// the hand that the katana comes onto the joint of moves to its spare joint (tanto.txt
// `spare`, 639) and stays in the hand, at any time: that was never a gesture.
// no_sheathe_guard.txt: as before.

#include <cmath>
#include <cstdint>

namespace tsv::weapon {

inline constexpr float kGuardHold = 1.5f;  // s after a block or a parry ends
// The katana's own gesture at its scabbard's mouth waits far less (the owner, 2026-12-11: the
// Iai Flash was hard to get in a fight). In a group fight the mod's own guards (game_parry's LB,
// the blade meeting an attack) come more often than every 1.5 s, so the katana could not be
// sheathed for the next Iai: 11:08:51 to 11:09:00 that day, five refusals, nine seconds. It is
// still refused while LB is down and just after; the tanto keeps kGuardHold (bout 226).
inline constexpr float kKatanaGuardHold = 0.3f;  // s

// Seconds since Jin last guarded: 0 while LB is down for the game (`lbDown`); else the
// newest of LB going up (`lbUp`), LB going down (`press`, unless that press was B, a dodge:
// `pressDodge`) and the blade meeting an attack (`metAge`, s; below 0: none). Ticks are
// GetTickCount64's (ms), 0 for never. NAN when Jin never guarded.
inline float SinceGuard(uint64_t now, bool lbDown, uint64_t lbUp, uint64_t press,
                        bool pressDodge, float metAge) {
    if (lbDown) {
        return 0.0f;
    }
    float since = NAN;
    const auto take = [&](float s) {
        if (std::isfinite(s) && s >= 0.0f && !(s >= since)) {
            since = s;
        }
    };
    if (lbUp != 0 && lbUp <= now) {
        take(static_cast<float>(now - lbUp) / 1000.0f);
    }
    if (press != 0 && press <= now && !pressDodge) {
        take(static_cast<float>(now - press) / 1000.0f);
    }
    if (std::isfinite(metAge) && metAge >= 0.0f) {
        take(metAge);
    }
    return since;
}

inline bool InGuard(float since, float hold = kGuardHold) {
    return std::isfinite(since) && since >= 0.0f && since <= hold;
}

// What would put a held weapon away.
enum class Sheathe : uint8_t {
    None,
    Insert,         // the tip lined up at the mouth: it starts to go in (the gesture)
    Escape,         // the tip held at the mouth for a second (the gesture's escape)
    KatanaOnJoint,  // the game drew the katana onto the tanto's joint (its block)
    GameMove,       // the game has Jin's body (a pair, a finisher)
    Away,           // riding, or the bow out
    Death,
};

inline const char* SheatheName(Sheathe s) {
    switch (s) {
        case Sheathe::Insert: return "its tip lined up at the mouth";
        case Sheathe::Escape: return "its tip held at the mouth";
        case Sheathe::KatanaOnJoint: return "the game's block drew the katana onto its joint";
        case Sheathe::GameMove: return "a game move";
        case Sheathe::Away: return "riding or the bow";
        case Sheathe::Death: return "Jin died";
        default: return "nothing";
    }
}

// Whether that is refused now. The katana on its joint always (it moves to its spare); the
// gesture and a game move in a guard's time. Riding, the bow and death still put it away
// (they are not the guard's), and so does everything with the switch off.
inline bool Refuse(bool on, bool inGuard, Sheathe why) {
    if (!on) {
        return false;
    }
    if (why == Sheathe::KatanaOnJoint) {
        return true;
    }
    return inGuard && (why == Sheathe::Insert || why == Sheathe::Escape || why == Sheathe::GameMove);
}

}  // namespace tsv::weapon
