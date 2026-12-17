#pragma once

#include <cstdint>
#include <string>

// What a held shield sounds like, in the game (ShieldSound.h, shield_sounds.txt). Opened by the
// guard (BlockHit.cpp) and the bash (RealHit.cpp), fed by the two doors the game's sounds pass: its
// audio spawn +0x5B4600 (SpiritGame.cpp's hook) and Wwise's PostEvent (GameSound.cpp's).
namespace tsv::shieldsound {

// shield_sounds.txt, read by the control thread.
void SetFile(bool there, const std::string& text);

// The game's thread (the camera update; the damage function). `side` 0 the left hand, 1 the right;
// `name` and `by` literals; `at` in the world (cm).
// A shield set to parry `attacker`'s strike asked the game for its guard: they meet `inMs` from now.
void GuardAsked(int side, const char* name, uintptr_t attacker, const float at[3], float speed, unsigned inMs);
// A shield met his strike: `parry` a soft or perfect one (its counter), else a block.
void GuardMet(int side, const char* name, uintptr_t attacker, const float at[3], float speed, bool parry,
              const char* by);
// A blade of the player's met a strike: the clash after it is the katana's own.
void BladeMet();
// A bash on `target`, before its hit is made; `push` cm/s along its face.
void Bash(int side, const char* name, uintptr_t jin, uintptr_t target, const float at[3], float push, bool launch);
// A blade of the player's met an ENEMY's shield of `type` (the owner, bout 378: "When we hit the shield
// with the sword there needs to be the sound of the shield clash"): the game's own shield block there, at
// the next image. Any thread; the same shield once in kStruckMs.
void Struck(int type, uintptr_t bearer, const float at[3], float speed);
// Every hit the mod makes: another than the contact's own is a blade's, with its own sounds.
void NoteHit(uintptr_t target);
// Each image: the sound that is due, and the log's line once the contact is over.
void Tick(uintptr_t jin);

// The doors (any thread). True: the game's sound is not made.
bool DropCue(uint64_t cue, uintptr_t owner, uintptr_t entity, uintptr_t at);
bool DropPosted(uint32_t event);

}  // namespace tsv::shieldsound
