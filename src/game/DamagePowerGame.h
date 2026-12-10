#pragma once

#include <cstdint>
#include <string>

#include "game/DamagePower.h"

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// damage_power.txt (DamagePower.h): the game's side. The stat getter's bytes are checked at
// the start; when they are as expected, Jin's MeleeDamage is read from his stats for each real
// hit. Nothing is hooked or written.
namespace tsv::damagepower {

// base: the game's image.
void Install(uintptr_t base);
// From the control thread: the file's state and text (logs a change).
void SetFile(bool exists, const std::string& text);
// Any thread.
Config Current();
// Jin's MeleeDamage and MeleeDamageScale (stats 0x77 and 0x78); not a number when the getter
// was not as expected or they cannot be read.
void ReadMelee(uintptr_t jin, float* damage, float* scale);

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P3): its install.
feature::Feature& TableRow();

}  // namespace tsv::damagepower
