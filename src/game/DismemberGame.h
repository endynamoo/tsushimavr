#pragma once

#include <cstdint>
#include <string>

#include "game/Dismember.h"

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// dismember.txt (Dismember.h, docs/DISMEMBER.md): the game's side. Install checks the game's
// dismemberment code and hooks the moment DISMEMBER makes its piece (only to hand the piece to
// the mod's own call). RealHit gives every real hit to NoteHit: the probe logs what it struck,
// and a killing cut waits in Step for his death, then cuts the part off with the game's own
// SETUP_DISMEMBERMENT and DISMEMBER, pushes the piece along the blade and bloodies him. Any
// failure leaves things as they were before (no cut), with the reason in the log.
namespace tsv::dismember {

// One real hit, as RealHit made it. Places in the world, cm; the motion in cm/s.
struct Blow {
    uintptr_t target = 0;
    uintptr_t jin = 0;
    uintptr_t collider = 0;  // the ray's collision entry (RealHit Hit::targetPart), or 0
    unsigned swing = 0;
    const char* via = "a real hit";
    float at[3] = {};
    float move[3] = {};   // the blade's motion where it met
    float blade[3] = {};  // hilt to tip, or all 0 when not known
    float hilt[3] = {};   // the blade's hilt end (with `blade`, the blade in the world)
    uintptr_t weapon = 0;  // Jin's katana (RealHit Hit::weapon): its model takes the blade's blood
    // The blade that made it (weapon::BladeId, WeaponBlood.h: 0 the katana, 1 the tanto, 2 an
    // enemy's weapon) and whether the second hand's track did (dual_wield.txt): its blood goes on
    // that blade (gash.txt, GashGame.cpp BloodyBlade).
    uint8_t bladeId = 0;
    bool secondHand = false;
    float height = NAN;   // above his feet
    float power = 0.0f;   // DamagePower.h Power
    float health = 0.0f;  // before the hit
    float amount = 0.0f;
    bool thrust = false;
    bool killed = false;
    bool ally = false;
    bool animal = false;
    bool horse = false;
    bool kageKubi = false;  // Kage-Kubi's target: his head is KageKubiCut's, at his death
    bool boss = false;      // EliteBoss.h Rank::Boss (a boss or duelist): his head stays
    bool mushin = false;    // in Mushin's focus: its strike's firm cut (no power or angle test)
    const char* archetype = "unknown";  // his archetype's name (AnimalKind.h): brutes keep heads
    // A cut on a corpse (2026-12-18, RagdollAlive.h): he is dead already and his ragdoll is drawn.
    // `part` and `side` are what his ragdoll's body the blade entered names (the neck or an arm),
    // used when his neck joints do not tell the neck; `axis` that body's line (cm, its a to b end);
    // `carry` its own motion where it was cut (cm/s), added to the piece's push. A part cut off
    // him once is not cut again, another part may be (`killed` is true: he is dead).
    bool corpse = false;
    Part part = Part::None;
    Side side = Side::Any;
    float axis[3] = {};
    float carry[3] = {};
};

// base: the game's image.
void Install(uintptr_t base);
// From the control thread: the file's state and text (logs a change). No file: on.
void SetFile(bool exists, const std::string& text);
Config Current();
// The camera update only (the game's thread, where every hit is made).
void NoteHit(const Blow& blow);
// Whether this killing blow, as it lands, would take a part off (JudgeFinisherCut: the cut's
// own tests, his state before his death, a row for the neck or limb struck) AND replace the
// game's finisher (`finisher replace`): RealHit then makes it the player's own killing hit.
// With `finisher keep` (the default) it is always false: the finisher plays, and a qualifying
// neck cut is queued so that his head comes off when he dies in it. `text` gets the reason, for
// the log. The camera update only.
bool Qualifies(const Blow& blow, char* text, size_t size);
// Kage-Kubi's kill (docs/DECAPITATION.md "Interactions"): a neck cut by definition, through the
// same path as every neck kill (the game's head row, else the mod's own head; brutes, bosses,
// `head_gap` and the rest refused the same way). The camera update, once he is dead. `blow`
// needs target, jin, archetype, boss (and swing, via); its other fields are not tested.
void KageKubiCut(const Blow& blow);
void Step(uint64_t now);
// The backstab (Backstab.h): his neck in the world, the joint of his rig that has the name of Jin's
// neck joint (13, else 12 or 14; any rig that shares the name, not only Jin's own). False if his
// rig has none or it cannot be read (`joint` -1). The camera update only.
bool NeckPoint(uintptr_t jin, uintptr_t person, float out[3], int* joint);
// The game's own call for `person`'s head (SETUP_DISMEMBERMENT with the head row 0F7FD04893972489, from a
// beheading's clip): when (GetTickCount64), or 0 if none came since `since`. `slot`: the slot it named;
// `his`: the row is one of his own (the leader), so the game itself takes the head; for any other man the
// call does nothing. Only watched, never changed (KatanaFinish.h). The camera update only.
uint64_t GameAskedHead(uintptr_t person, uint64_t since, int* slot, bool* his);

// What was cut off `person` lately, for what the player stuck in him (StuckFollow.h). The camera
// update only. PiecesOf: the parts the game's DISMEMBER made (an arm, the game's own head piece):
// the piece (an entity, with its own world matrix) and the joint of his it was cut at (its row's
// piece joint, else the joint it hangs on, -1 not known), the newest first, within the game's
// piece life. HeadOf: his head as the mod cut it (the mod's own head): 0 not cut, 1 it flies
// (DecapGame.h), 2 it is hidden on his body.
struct CutOff {
    uintptr_t piece = 0;
    int32_t joint = -1;
    uint64_t tick = 0;
};
int PiecesOf(uintptr_t person, CutOff* out, int most);
int HeadOf(uintptr_t person);
// Whether that part of him is off (the game's piece or the mod's own head), whichever side: the shaped death
// (KillShape.h) asks as it takes him, just after this feature's Step. The camera update only.
bool PartOff(uintptr_t person, Part part);

// The flesh of slicing's cut faces (SliceKillGame.h): the gore cap of one of his arms (NeckCaps.h), as a group of his
// own that is still hidden, and its parts [from, to). GoreOf only reads; an arm that is off, or whose cap closes the
// flying head's neck, is not taken. ShowGore: with the game's own group worker, and only with its Blood option on.
// Both on the camera update, while he is there. False with why.
struct Gore {
    int group = -1;
    uint16_t part[2] = {};
    bool right = false;
};
bool GoreOf(uintptr_t person, Gore* out, const char** why);
bool ShowGore(uintptr_t person, const Gore& gore, const char** why);
bool BloodOn();  // the option, read now

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P3): its install.
feature::Feature& TableRow();

}  // namespace tsv::dismember
