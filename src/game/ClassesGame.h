#pragma once

// The onryō's paths (game/Classes.h, docs/CLASSES.md): the game's side. classes.txt is read with the
// samurai creator's switch (SamuraiCreatorGame.cpp ReadSwitch, the control thread); the class now is
// set by the creator whenever the look changes (a Class row click, a load, a slot); the Ki and sneak
// words are handed on through the skill tree's (SkillTreeGame.cpp KiWords, SneakWords), and the
// jutsu gate asks PowerFor at each cast (JutsuGame.cpp). Any thread.

#include <string>

#include "game/Classes.h"

namespace tsv::classes {

// classes.txt read again when it changed (logged).
void ReadSwitch(const std::wstring& dir);

// classes.txt is there and not `off`.
bool On();
Settings SettingsNow();

// The class now (logged when it changes). None while classes.txt is off.
void Set(Class c);
Class Now();

// The jutsu's power times this for the class now (1 outside its school, or no class).
float PowerFor(jutsu::Spell spell);

// The class's ki.txt and sneak.txt words, after `textSoFar` (the player's file and the tree's words):
// "" for none. Logged when they change.
std::string KiWords(const std::string& textSoFar);
std::string SneakWords(const std::string& textSoFar);

}  // namespace tsv::classes
