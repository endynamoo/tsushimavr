#pragma once

#include <cstdint>
#include <string>

#include "game/Iai.h"

// Iai Flash, the game's side (docs/IAI-FLASH.md). The rules are in Iai.h. iai.txt is a
// development switch: on with no file, "off" in it turns it off, its words tune it.
//
// The threads: the pose job (CameraProbe.cpp DriveDraw, after Mushin) feeds each image of the
// draw (Drive): the drawing hand's speed against Jin and its angle to the scabbard's line, round
// the blade coming free; a flash picks the enemy, starts the hitch (clockslot::WantHitch) and
// leaves the strike for RealHit's camera update (TakeStrike), which pulls Jin to him if he is
// beyond the blade and makes the mod's own hit (RealHit.cpp IaiStep).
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
};

// The pose job, each image (DriveDraw).
void Drive(uintptr_t base, const DrawFeed& feed);

// A flash for RealHit's camera update.
struct Strike {
    uintptr_t target = 0;
    uint64_t at = 0;         // GetTickCount64 at the flash
    int side = 1;
    bool reverse = false;
    bool perfect = false;
    float speed = 0.0f;      // the exit, cm/s
    float across = 0.0f;     // deg
    float aim = 0.0f;        // deg off the gaze
    float apart = 0.0f;      // cm on the ground, at the flash
    float times = 1.0f;      // times the weapon's damage
};

// RealHit's camera update: the flash's strike, once.
bool TakeStrike(Strike* out);
// RealHit, as the strike is over (hit, missed or gone): for the log's tally.
void StrikeOver(bool hit, bool killed);

}  // namespace tsv::iai
