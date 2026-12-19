#pragma once

#include <cstdint>
#include <string>

#include "game/Jutsu.h"

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// Jutsu, the game's side (Jutsu.h has the rules, docs/JUTSU.md and docs/JUTSU-TREE.md the
// design). The hand signs (xr/HeadTracking.cpp, the XR thread) ask for a spell by its effect id;
// this checks the loadout, the cooldown and the cost, logs the answer, plays the cast's sound and
// starts the art through the code registered for it (JutsuArts.h Register: each art in its own
// files; the stand-ins for the replaced Legends copies here), the guide by the caller (the VR
// menu is the XR thread's).
namespace tsv::jutsu {

// At start (CameraProbe.cpp): the game's image, for Jin's Resolve.
void Install(uintptr_t base);

// The XR thread, when jutsu.txt changes (or first): whether it is there, and its text.
void SetSettings(bool exists, const std::string& text);

// The XR thread: the signs cast `effect` (an old id is read as the art that replaced it). True
// if it goes (the cost and cooldown taken, the art's registered code started: JutsuArts.h);
// false if it was refused (logged with the reason; the caller buzzes the refusal). `guide` goes
// with nothing started here: the caller opens the menu. `empowered`: cast with both hands (the
// clap, the fist seal): Jutsu.h PowerOf, the cost x1.25. `hand`: the hand that made the last sign
// (0 left, 1 right, 2 both), for the cast's sound. The sounds are played here (JutsuSound.h): the
// art's cast sound when it goes, the sign's chime when its sign ends a running art, the fizzle
// when it is refused. `level`: the signs made, at most the rank learned (JutsuSigns.h; the art plays
// at it: JutsuArts.h CastLevel); 0: the rank learned.
bool Ask(const std::string& effect, bool empowered = false, int hand = 2, int level = 0);

// Any thread: the effect of a cast that went could not start after all (logged with `why`):
// its cooldown is cleared.
void Refund(Spell spell, const char* why);

// Any thread: why `spell` did not go, in the player's view: a banner, "<its name now>: <text>" (the
// text gender-neutral, a few words), and a log line. Refund says its own reason (JutsuArts.h WhyFor);
// an art whose `cast` answers false says one here first, else Ask says a plain one.
void Say(Spell spell, const char* text);

// Any thread: what `spell` costs now, as Ask would ask it (Ki's keys while Ki is on, else
// jutsu.txt's), for the VR menu's Jutsu page (JutsuLoadout.h).
Rule CostNow(Spell spell);

// Any thread: jutsu.txt's `key hachiman` (0 none), and the game's image.
uint64_t FlurryKey();
uintptr_t Base();

// Any thread: `person` is the Spirit Dog now (RealHit's ally check: Jin's blade passes it).
bool IsSpiritDog(uintptr_t person);

// The game's thread (RealHit's camera update): each registered art's game step (JutsuArts.h
// Art::gameStep: Genjutsu's, the realm's, the stand-ins' smoke and dog).
void GameStep(uintptr_t jin, bool dead, uint64_t now);

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P3): its install.
feature::Feature& TableRow();

}  // namespace tsv::jutsu
