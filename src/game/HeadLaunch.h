#pragma once

// The head punch LAUNCH (the owner, 2026-12-10): "Punching in the head should cause some sort of
// stagger or force. It would be nice if we could just get that effect that Jin does on the enemy
// when he does a strong kick with the moon style. If we could give that effect to the punch, that
// way when you punch them in the head, they go flying."
//
// Decided:
//   - The effect is the parry kick's (ParryKick.h EffectFor), the mod's version of the launching
//     kick: a normal enemy plays his own Stun reaction and is LAUNCHED `distance` cm over `seconds`
//     (the parry kick's 4 m in 0.5 s); an elite his guard break (the punch carries
//     charge::kGuardBreak) and half the launch; a boss no launch (duels and arenas are scripted):
//     the head knock's heavy stagger stays his (HeadKnock.h).
//   - The launch is roommove::Launch (Launch.h): the mod's own push in his move commit, the one
//     lever proven to move a person (the game has no launch or impulse call for people). Not the
//     ragdoll (ragdoll.txt `live` writes nothing yet) and not the game's kick by key (probe K2 is
//     not measured).
//   - Only a HARD punch: a closed fist (a punch is only ever a free fist's, FistGate.h) at
//     `speed` cm/s or more (700, hand_to_hand.txt's `firm`) to the head (PunchHead.h: his neck joint,
//     else head_at; handed on as a height Damage.h PartAt reads as the head). A softer head punch keeps the head knock-down (HeadKnock.h, from 35 cm/s);
//     a punch below the head keeps the punch's own stagger.
//   - Not while busy (Mushin, a standoff, a game move, the slow motion after a blade parry; Jin
//     down or finishing stops the punches themselves), and once a person each `quietMs`.
//   - A punch that kills him launches the body (no reaction), as the charged punch does.
//
// hand_to_hand.txt (Unarmed.h Parse):
//   head_launch on|off         the head punch launch (on)
//   head_launch <m> [<s>]      how far a normal enemy flies (0 to 30; 4; an elite half) and in how
//                              long (0.1 to 3; 0.5); a number also turns it on
//   head_launch_speed <cm/s>   the slowest head punch that launches (100 to 3000; 700)
//   head_launch_quiet <ms>     one launch a person this often at most (0 to 10000; 2000)
// No game or Windows code here (head_launch_selftest).

#include <cmath>
#include <cstdint>

#include "game/Damage.h"
#include "game/EliteBoss.h"
#include "game/ParryKick.h"

namespace tsv::headlaunch {

inline constexpr float kSpeedDefault = 700.0f;  // cm/s: hand_to_hand.txt's `firm`
inline constexpr uint32_t kQuietDefault = 2000;  // ms

struct Settings {
    bool on = true;
    float speed = kSpeedDefault;
    float distance = parrykick::Settings{}.launch;      // cm (the parry kick's 4 m)
    float seconds = parrykick::Settings{}.launchTime;   // s (0.5)
    uint32_t quietMs = kQuietDefault;
};

// One landed punch, as the hit pipeline sees it before its hit is made.
struct Punch {
    bool fist = true;          // a closed fist (the punch rays only follow one)
    float speed = 0.0f;        // cm/s against Jin
    float height = NAN;        // where it met him over his feet (cm; NaN: unknown, the body)
    eliteboss::Rank rank = eliteboss::Rank::Normal;
    bool beast = false;        // an animal
    bool ally = false;
    bool alive = true;         // alive before the punch
    bool busy = false;         // Mushin, a standoff, a game move, slow motion
    bool quiet = false;        // he was launched within quietMs
};

enum class Result : uint8_t {
    Off,       // head_launch off
    OpenHand,  // not a closed fist
    NotHead,   // below his head: the punch's own stagger
    Animal,    // an animal: no reaction of a person's
    Ally,
    Dead,      // dead before the punch
    TooSoft,   // under head_launch_speed: the head knock-down instead
    Busy,
    Quiet,     // launched just now
    Boss,      // a boss: no launch, the head knock's heavy stagger
    Launch,    // LAUNCH (a normal enemy or an elite)
};

inline const char* Name(Result r) {
    switch (r) {
        case Result::Off: return "off (head_launch off)";
        case Result::OpenHand: return "the hand is open";
        case Result::NotHead: return "not the head";
        case Result::Animal: return "an animal";
        case Result::Ally: return "an ally";
        case Result::Dead: return "he is dead";
        case Result::TooSoft: return "too soft (under head_launch_speed)";
        case Result::Busy: return "busy (Mushin, a standoff, a game move, slow motion)";
        case Result::Quiet: return "launched him just now (head_launch_quiet)";
        case Result::Boss: return "a boss: no launch, a heavy stagger";
        case Result::Launch: return "LAUNCH";
    }
    return "?";
}

// Worth a log line on its own: a hard head punch that did not launch for a reason the player
// could not see. NotHead and TooSoft are the punch's and the head knock's own lines.
inline bool Tells(Result r) {
    return r == Result::Busy || r == Result::Quiet || r == Result::Animal || r == Result::Ally ||
           r == Result::Dead || r == Result::OpenHand;
}

inline Result Decide(const Settings& s, const Punch& p) {
    if (!s.on) {
        return Result::Off;
    }
    if (!p.fist) {
        return Result::OpenHand;
    }
    if (damage::PartAt(p.height) != damage::Part::Head) {
        return Result::NotHead;
    }
    if (!(std::isfinite(p.speed) && p.speed >= s.speed)) {
        return Result::TooSoft;
    }
    if (p.beast) {
        return Result::Animal;
    }
    if (p.ally) {
        return Result::Ally;
    }
    if (!p.alive) {
        return Result::Dead;
    }
    if (p.busy) {
        return Result::Busy;
    }
    if (p.rank == eliteboss::Rank::Boss) {
        return Result::Boss;
    }
    if (p.quiet) {
        return Result::Quiet;
    }
    return Result::Launch;
}

// What a launch does to him, by rank: the parry kick's effect, and how far (cm).
struct Effect {
    parrykick::Effect kick;
    float distance = 0.0f;  // cm
    float seconds = 0.0f;
};

inline Effect EffectFor(const Settings& s, eliteboss::Rank rank) {
    Effect e;
    e.kick = parrykick::EffectFor(rank);
    e.distance = s.distance * e.kick.launchShare;
    e.seconds = s.seconds;
    return e;
}

// One launch a person each quietMs (the newest kKept people).
class Quiet {
public:
    static constexpr int kKept = 8;
    bool Ready(uint64_t who, uint64_t now, uint32_t quietMs) const {
        for (int i = 0; i < kKept; ++i) {
            if (who_[i] == who && who != 0) {
                return now < at_[i] || now - at_[i] >= quietMs;
            }
        }
        return true;
    }
    void Note(uint64_t who, uint64_t now) {
        int slot = 0;
        for (int i = 0; i < kKept; ++i) {
            if (who_[i] == who) {
                slot = i;
                break;
            }
            if (at_[i] < at_[slot]) {
                slot = i;  // the oldest (or an empty one)
            }
        }
        who_[slot] = who;
        at_[slot] = now;
    }

private:
    uint64_t who_[kKept] = {};
    uint64_t at_[kKept] = {};
};

}  // namespace tsv::headlaunch
