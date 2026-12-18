#pragma once

#include <cstdint>

#include "game/HeroVoice.h"

// The onryō's voice, the game's side (game/HeroVoice.h, docs/SAMURAI-CREATOR-RESEARCH.md 7): an
// inline hook on the game's line resolver +0xAC8290 (its first 44 bytes checked first, else
// nothing is hooked and one log line says so). Each line the game asks for in the hero's voice
// is asked again in the class voice the creator's Sounds row chose, or with a speaker no file has
// (silence); the resolver's own result says whether a file was found. Owned by the samurai
// creator (SamuraiCreatorGame.cpp), which sets the choice from creator.txt and the look.
namespace tsv::herovoice {

// The choice (any thread): the Sounds row's option (0 none, 1..4 a class) and creator.txt's
// `voice`. The hook goes in at the first call with a scope that is not Off (never in safe mode).
void Set(int option, Scope scope);

// Once a second or so, any thread (the creator's control thread): the minute's tally line.
void Tick(uint64_t nowMs);

}  // namespace tsv::herovoice
