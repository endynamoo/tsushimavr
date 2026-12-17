#pragma once

#include <cstdint>
#include <string>

#include "game/DismemberGame.h"
#include "game/Gash.h"

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// gash.txt (Gash.h): the game's side. Install checks the game's ADD_BLOOD_AT_FIXED_POS worker,
// the hub it calls and the model's request (each byte-checked, or found by its signature and
// checked again) and logs each as found or NOT found: with any missing there are no gashes.
// RealHit hands every real hit that landed to NoteHit (the same blow dismember.txt gets), which
// places the spots at once with the game's worker, under SEH: a fault turns gashes off until
// the game restarts, with the reason in the log.
namespace tsv::gash {

// base: the game's image.
void Install(uintptr_t base);
// From the control thread: gash.txt's state and text (logs a change). No file: on.
void SetFile(bool exists, const std::string& text);
// The camera update only (the game's thread, where every hit is made). The spots placed (0: none).
int NoteHit(const dismember::Blow& blow);
// Decapitation (Decap.h, docs/DECAPITATION.md stage 2): `count` spots of the game's blood on
// `person` at world places `at` (his neck's stump and the head's cut), `radius` cm as drawn,
// `amount` each, at the wound's own limit (`mark`). Only with the game's Blood option on and his
// model taking blood. The spots placed, or 0 with the reason in `why`. The camera update only.
int NeckSpots(uintptr_t person, const float (*at)[3], int count, float radius, float amount, char* why,
              size_t whySize);
// blade_wipe.txt (BladeWipe.h): from the pose (any thread). A strip of the wipe on `blade` (the
// one being wiped: its profile in WeaponBlood.h) at `z` cm along its own Z at `strength` (0 to
// 1): a spot of the game's of a negative amount there (Gash.h WipeStrip). And the clean of that
// blade, after the strips before it: the game's SET_BLOOD_LEVEL 0 on its model; `again`: once
// more a moment later (BladeCleaning.h: the wipe's clean of the blade and the hilt).
// The same strips are the blade cleaning system's flick (strips along the blade only) and the
// hilt's strips of a wipe (at a Z below the guard).
void QueueWipe(weapon::BladeId blade, float z, float strength);
void QueueClean(weapon::BladeId blade, bool again = false);
// The camera update only: sends what the wipe queued (a few strips at a time), with a line for
// each run of strips and one for the clean (the blade's level before and after).
void Step();
// The camera update only, each image: the player's own blood (blood.txt, SelfBlood.h). `jin` Jin, or
// 0. After blood landed on him: a spot of a negative amount on each forearm where the hand's mesh
// meets the forearm's, so the pattern's cut there does not show; a line when his level changed,
// with what it would have been without the cap; blood.txt's `self_test`.
void SelfStep(uintptr_t jin);
// The camera update only: the thing that is `blade` now (the tanto shown, CameraProbe's carried
// thing of its type). Its model, once it takes blood, goes to blood.txt as another blade's
// (BloodGame NoteBladeModel), before its first hit: the hand's blood on its hilt is then scaled
// as the katana's (x`katana_hand`), not as Jin's own.
void NoteBladeThing(weapon::BladeId blade, uintptr_t thing);

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P3): its install.
feature::Feature& TableRow();
// Its body row (P5): Step at the image's body point after the hub's ThrowReleasedGadgets, right
// after dismember's (a row of its own: the install row comes after blood's).
feature::Feature& WipeRow();

}  // namespace tsv::gash
