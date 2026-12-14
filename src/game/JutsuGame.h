#pragma once

#include <cstdint>
#include <string>

#include "game/Jutsu.h"

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// Jutsu, the game's side (Jutsu.h has the rules, docs/JUTSU.md the design). The hand signs
// (xr/HeadTracking.cpp, the XR thread) ask for a spell by its effect id; this checks the
// cooldown and the cost, logs the answer, and starts the effect: Ghost Host and Chi-Homura
// through their own code, Kemuri's smoke on the game's thread (GameStep), the guide by the
// caller (the VR menu is the XR thread's).
namespace tsv::jutsu {

// At start (CameraProbe.cpp): the game's image, for Jin's Resolve.
void Install(uintptr_t base);

// The XR thread, when jutsu.txt changes (or first): whether it is there, and its text.
void SetSettings(bool exists, const std::string& text);

// The XR thread: the signs cast `effect`. True if it goes (the cost and cooldown taken, the
// effect started or asked); false if it was refused (logged with the reason; the caller
// buzzes the refusal). `guide` goes with nothing started here: the caller opens the menu.
// `empowered`: cast with both hands (the clap, the fist seal): Jutsu.h PowerOf, the cost x1.25.
bool Ask(const std::string& effect, bool empowered = false);

// Any thread: the effect of a cast that went could not start after all (logged with `why`):
// its cooldown is cleared.
void Refund(Spell spell, const char* why);

// Any thread: what `spell` costs now, as Ask would ask it (Ki's keys while Ki is on, else
// jutsu.txt's), for the VR menu's Jutsu page (JutsuLoadout.h).
Rule CostNow(Spell spell);

// Any thread: jutsu.txt's `key hachiman` (0 none), and the game's image.
uint64_t FlurryKey();
uintptr_t Base();

// Any thread: `person` is the Spirit Dog now (RealHit's ally check: Jin's blade passes it).
bool IsSpiritDog(uintptr_t person);

// The game's thread (RealHit's camera update): Kemuri's smoke asked by a cast, and the Spirit
// Dog's life (made, turned, let go).
void GameStep(uintptr_t jin, bool dead, uint64_t now);

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P3): its install.
feature::Feature& TableRow();

}  // namespace tsv::jutsu
