#pragma once

#include <string>

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// Raids and retaking, the game side (Big Crunch 0.2c; the rules in Raids.h, the player's page
// docs/RAIDS.md). raids.txt, off without its file: a freed place of the territory book
// (Territory.h) is now and then raided, telegraphed by a smoke column and a headset message;
// the fight is the fortress loop's counter-attack (FortressGame.h StartRaid), and a raid lost
// puts the camp back under Mongol control through the task graph's gate (RetakeForRaid).
namespace tsv::raids {

// raids.txt in `dir` (the game folder), live; writes the game thread's lines to the log.
// Control thread, twice a second.
void ReadSwitch(const std::wstring& dir);

// Every image of the main view: the director runs here, on the game's thread, after fortress.
void NoteImage(bool gameplay, bool menu);

// How near a Mongol-held place feeds raids on a freed one (raids.txt `threat`, m); -1 with raids.txt off:
// nobody is raided then. The village's people speak of it (DialogueGame.cpp). Any thread.
float ThreatM();

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md).
feature::Feature& TableRow();

}  // namespace tsv::raids
