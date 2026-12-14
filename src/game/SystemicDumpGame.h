#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// Big Crunch 0.2's dynamic events, the read-only probe (systemic_dump.txt, off with no file;
// the pure part and what it reads are in SystemicDump.h). Every piece of the game's code it
// relies on is found first (at its place or by its pattern, logged); if one is missing, no
// dump. Nothing is ever written to the game.
namespace tsv::systemicdump {

// Once, at the mod's start: with systemic_dump.txt there (and not in safe mode), the game's
// code is found and the spawn's log-only hook (+0x9FA9F0) installed.
void Start(const std::wstring& dir, bool safeMode);

// The file, live; also writes the dumps the game's thread took (systemic_dump_N.log and
// systemic_tasks_N.csv in `dir`) and its lines to the log. Control thread, twice a second.
void ReadSwitch(const std::wstring& dir);

// Every image of the main view: the load watch, Ctrl+F10 / L3+R3, the dumps and the light
// log run here, on the game's thread.
void NoteImage(bool gameplay, bool menu);

void Remove();

// For overrun.txt's pools (OverrunGame.cpp), with or without systemic_dump.txt. FindPieces: the
// game's code found (once; the control thread, as it scans the image). ManagerNow: the systemic
// manager (SystemicDump.h's layout, every piece byte-checked), 0 when the pieces are missing, in
// the title world or before it is made. The game's thread.
bool FindPieces();
uintptr_t ManagerNow();

// The road network's roads (ROADK: 0 primary; their points, world cm), for zones.txt's automatic
// zones (SpawnZonesGame.cpp). The game's thread; false when the pieces are missing, in the title
// world, or with no network yet. Read only.
struct RoadRead {
    int kind = -1;
    std::vector<float> points;  // x, y, z each
};
bool ReadRoads(std::vector<RoadRead>* out);

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P2,
// P3): systemic_dump.txt's read, every image, and its removal.
feature::Feature& TableRow();

}  // namespace tsv::systemicdump
