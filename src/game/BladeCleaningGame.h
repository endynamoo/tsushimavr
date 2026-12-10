#pragma once

#include <cstdint>

#include "game/BladeCleaning.h"
#include "game/WeaponBlood.h"

// The blade cleaning system's game side (BladeCleaning.h, docs/BLADE-WIPE.md "The blade cleaning
// system"): every weapon a hand holds is handed to Step once an image, and the system flicks or
// arm-wipes it; the hand's wipe (BladeWipe.h, CameraProbe RunWipe) calls Wiped at its DONE. The
// blood is taken off through the game's setters for that weapon (gash: the negative spots of
// QueueWipe and the SET_BLOOD_LEVEL 0 of QueueClean); a weapon with no blood profile
// (WeaponBlood.h: an enemy's) is detected all the same and logged once ("no blood setter").
namespace tsv::bladeclean {

// The control thread: blade_wipe.txt's cleaning words (logs a change).
void SetConfig(const Config& config);
Config Current();

// The game's thread (gash NoteHit): a landed hit by `blade`, for its count and so that a swing
// that met something is never taken for a flick.
void NoteHit(weapon::BladeId blade, bool killed);

// One weapon in a hand this image.
struct HeldWeapon {
    int side = -1;                          // 0 left, 1 right
    weapon::BladeId id = weapon::BladeId::Katana;
    uintptr_t instance = 0;                 // an enemy's weapon's game object (0: the katana, the tanto)
    const char* name = "";                  // "the katana"
    float frame[16] = {};                   // model space, Z from the hilt to the tip
    float guardZ = 0.0f, tipZ = 0.0f;       // along its Z (no profile: from its def)
    bool allowed = false;                   // the player's arm, no game move, alive
    bool wiping = false;                    // the hand's wipe holds it
    bool twoHanded = false;                 // the other hand on its handle
};

// A hand's arm as drawn (model space): for the arm wipe of the blade in the OTHER hand.
struct ArmPoints {
    bool known = false;
    float shoulder[3] = {};
    float elbow[3] = {};
    float wrist[3] = {};
};

// The pose's thread, once an image: `held` the weapons in hands (at most 2), `arms` by the arm's
// own side.
void Step(const HeldWeapon* held, int count, const ArmPoints arms[2]);

// The hand's wipe (BladeWipe.h) is DONE on `blade` by the hand `side`: the hilt too (its strips),
// then, when `clean` (its trigger asks for the game's clean) and wipe_amount is 1, the game's
// clean of the whole model twice. Logs `clean: wipe: blade and hilt ...`.
void Wiped(weapon::BladeId blade, int side, bool clean);

}  // namespace tsv::bladeclean
