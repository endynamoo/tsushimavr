#pragma once

#include <cstdint>
#include <string>

#include "game/Blood.h"

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// blood.txt (Blood.h): the game's side. Install finds the game's blood scale getter and the
// places that use what it gives (each byte-checked, or found by its signature and checked
// again), logs each as found or NOT found, and puts a mid hook on each found one: a place
// not found keeps the game's own amount. With the game's Blood option off the scale is 0 and
// nothing changes.
namespace tsv::blood {

// base: the game's image.
void Install(uintptr_t base);
// From the control thread: blood.txt's state and text (logs a change). No file: Normal, x1.25.
void SetFile(bool exists, const std::string& text);
// blood.txt's `none` (bloodless, Blood.h Mode::None): the mod's own blood that does not go through
// the game's blood scale (decap's neck sprays) is not started.
bool Bloodless();
// The player's blade in the world (cm), each camera update: the game's blood requests at a
// place on it are the katana's (Blood.h Config::katana). Also logs what the face test and the
// katana's scale did, every 5 s.
// `weapon`: Jin's weapon (realhit::JinWeapon), or 0: its model ([weapon+0x2E8], as a person's)
// is the katana's, and only requests on that model are the katana's when it is known.
// `jin`: Jin, or 0: his model ([jin+0x2E8]) keeps blood.txt's level and limits; anyone else's
// level is the game's own by default (Blood.h Config::levelOthers, limits: bout 231).
void NoteBlade(const float hilt[3], const float tip[3], uintptr_t weapon = 0, uintptr_t jin = 0);
// Jin, or 0: from the camera update, each image. NoteBlade above knows him only while a blade is in
// his hand, so until the first draw (and after a load, until the next one) his requests went as
// anyone's. Logged when he or his model changes.
void NoteJin(uintptr_t jin);
// The player's own blood (SelfBlood.h): blood.txt's words for it, now.
struct SelfWords {
    float most = 1.0f;  // 1: no cap
    float seam = 0.0f, seamReach = 0.0f, seamAt = 0.0f;
};
SelfWords Self();
// The requests that added blood to the player's model since the last call, and the level they would
// have left without the cap. False: none.
bool TakeSelfRequests(uint32_t* count, float* uncapped);
// blood.txt's `self_test`, once for each change of the file. False: none.
bool TakeSelfTest(float* level);
// The mod's own blood requests (the gash) on this thread: never the katana's, whatever their
// place (their actor field is 0 too, and at the hit they lie on the blade's path).
class OwnRequests {
public:
    OwnRequests();
    ~OwnRequests();
    OwnRequests(const OwnRequests&) = delete;
    OwnRequests& operator=(const OwnRequests&) = delete;
};
// Another blade's model (the tanto's: gash.txt's blade blood, WeaponBlood.h), or 0: requests on
// it with no actor are a blade's, scaled by blood.txt's katana factors as the katana's.
void NoteBladeModel(uintptr_t model);
// The mod's own katana blood (BladeWipe.h Config::amount): how much a bloody blade carries.
float BladeAmount();
// blood.txt's factor on the game's own blood on a body that is hit (1 without the file's word).
float BodyAmount();
// What the game's spots' radius is multiplied by (blood.txt `size`; 1 when its hook is not in or
// it leaves the radius alone), so that gash.txt can send a radius that is drawn as asked.
float SpotRadiusFactor();
// What blood.txt multiplies a request's limits by on anyone but Jin (Blood.h LimitScale of
// `limits`: 1 by default), so that gash.txt can send a face's spots at the game's own.
float OthersLimitScale();

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P3): its install.
feature::Feature& TableRow();

}  // namespace tsv::blood
