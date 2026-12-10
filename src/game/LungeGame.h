#pragma once

#include <string>

#include "game/Lunge.h"

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// The attack lunge (lunge.txt, game/Lunge.h, docs/ATTACK-LUNGE.md): each melee swing pushes Jin a
// little toward the enemy he is engaged with. RealHit's camera update asks for each lunge
// (realhit's swing, fist and scabbard tracks); RoomMove's move commit makes the push.
namespace tsv::attacklunge {

// lunge.txt, read on the control thread twice a second; said in the log when it changes.
void ReadSwitch(const std::wstring& dir);
// The words as last read. Any thread.
lunge::Config Settings();

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md).
feature::Feature& TableRow();

}  // namespace tsv::attacklunge
