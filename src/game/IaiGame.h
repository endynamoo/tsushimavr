#pragma once

#include <cstdint>
#include <string>

#include "game/Iai.h"

// Iai Flash, the game's side (docs/IAI-FLASH.md). The rules are in Iai.h. iai.txt is a
// development switch: on with no file, "off" in it turns it off, its words tune it.
//
// The threads: the pose job (CameraProbe.cpp DriveDraw, after Mushin) feeds each image of the
// draw (Drive): the drawing hand's speed against Jin and its angle to the scabbard's line, round
// the blade coming free; a flash picks the enemy, spends the cooldown and leaves the strike for
// RealHit's camera update (TakeStrike), which makes the mod's own cut on him at once (`strike
// own`, the default since rework 2), or asks the game's dive or perfect-parry counter at him by
// key, follows it, and makes the own cut if the game starts nothing (RealHit.cpp IaiStep).
namespace tsv::iai {

// The control thread: whether iai.txt is there, and its text (Iai.h Parse).
void SetSettings(bool exists, const std::string& text);
Settings Current();

// One image of the draw, from DriveDraw. Places are in Jin's model space (cm).
struct DrawFeed {
    bool known = false;      // the sword's state is known
    bool freed = false;      // the blade came free of the scabbard this image (Sliding -> Held)
    bool held = false;       // it is in the hand
    int side = 1;            // the hand that holds the katana: 0 left, 1 right
    bool reverse = false;    // held the reverse way (DualWield.h Grip::Reverse)
    bool wristValid = false;
    float wrist[3] = {};     // that hand's wrist
    bool axisValid = false;
    float axis[3] = {};      // the scabbard's line (its Z), as shown this image
    float dt = 0.0f;         // s since the last image
    bool riding = false;
    // 2026-12-15 (fix/iai-flash): the blade sliding out of the scabbard this image (Sliding, not
    // on its way in), for the draw's time; and the hand on the hilt of the katana in its scabbard
    // (Stored or Sheathed, the hilt held), for the ready tick.
    bool sliding = false;
    bool onHilt = false;
};

// The pose job, each image (DriveDraw).
void Drive(uintptr_t base, const DrawFeed& feed);

// A flash for RealHit's camera update.
struct Strike {
    uintptr_t target = 0;
    uint64_t at = 0;         // GetTickCount64 at the flash (its cooldown's)
    int side = 1;
    bool reverse = false;
    bool attacking = false;  // his attack was coming at Jin
    float speed = 0.0f;      // the exit, cm/s
    float across = 0.0f;     // deg
    float aim = 0.0f;        // deg off the gaze
    float apart = 0.0f;      // cm on the ground, at the flash
    Settings settings;       // iai.txt at the flash (the key, kill, fallback, damage, probe)
    bool challenge = false;  // the challenge's flash (ChallengeGame.h): no cooldown of Iai's
    bool sure = false;       // challenge.txt's cuts kill (Challenge.h CutTimes), the default
    bool first = false;      // the challenge's first flash (no cut landed yet): never refused
    bool dash = false;       // beyond `reach`: Mushin's own dash and cut on him (2026-12-10)
    // 2026-12-18 (bout 390): the next best fits after `target` (Iai.h Rank), in order, for the
    // dash's start to try when the line to `target` is blocked (one ray each, kMostTried in all).
    struct Next {
        uintptr_t target = 0;
        float apart = 0.0f;  // cm on the ground, at the flash
        float aim = 0.0f;    // deg off the gaze
        bool dash = false;
        bool attacking = false;
    };
    Next next[kMostTried - 1];
    int nexts = 0;
};

// The dash's line of sight (Iai.h Sight, 2026-12-18): the lines the pose thread wants checked.
struct SightAsk {
    uintptr_t who[kMostTried] = {};
    int n = 0;
};
// RealHit's camera update (it can cast rays): the newest ask, once.
bool TakeSightAsk(SightAsk* out);
// RealHit (the camera update's rays, and the dash's start): the line to `who` found walled or
// clear; `apart` and `wallAt` (cm on the ground) for the log of a change.
void NoteSight(uintptr_t who, bool walled, float apart, float wallAt, uint64_t now);

// RealHit's camera update, each image (2026-12-18): the slow motion after a paid kill (Iai.h
// SlowScale), put in the focus slot's Iai want (clockslot::WantIai); its start and end logged.
void ChainTick(uint64_t now);
// The challenge's start (challenge.txt `mode call`, ChallengeGame.cpp): one more Ki slot, filled, for
// the chain; back when the chain's slow motion is over, or with no kill by a flash in `windowMs`.
void ChallengeGrant(uint64_t windowMs);

// RealHit's camera update: the flash's strike, once.
bool TakeStrike(Strike* out);
// The challenge (ChallengeGame.cpp): its flash, the own cut (`strike own`) on `strike.target`,
// left for RealHit's camera update as Iai's own are. Replaces one not taken yet.
void SendChallengeStrike(const Strike& strike);
// RealHit, as the strike is over: what it came to (Iai.h Route), for the log's tally. Nothing at
// all (no counter, no fallback hit) gives the cooldown of the flash back. A challenge's flash
// tells the challenge whether it landed (challenge::CutOver).
void StrikeOver(const Strike& strike, Route route, bool landed, bool killed);

}  // namespace tsv::iai
