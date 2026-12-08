#pragma once

#include <cstdint>
#include <string>

// The seamless arrival's game side (S2, seamless_boot.txt "arrival ..."; SeamlessBoot.h,
// captures/SEAMLESS-ARRIVAL-2026-12-08.md): one of the game's own moves played on Jin as the
// black lifts, the way the game's own force-animation skill plays one (+0x88AEA0): the move is
// looked up by key in Jin's own action table, made (StartActionByHash +0x58D1D0), its flag set
// (+0x9EE7F0) and launched (+0x9EF590). The arrival probe ("arrival probe") logs every move the
// game launches on Jin, and writes Jin's action table to arrival_moves.log, so the owner can
// feed keys back. Read only except for the one move.
namespace tsv::seamless::arrival {

// At the switch's read (control thread): checks the game's code; installs the probe's hook if
// `probe`. True if a move can be started this launch. `dir`: the game's folder (the table's file).
bool Setup(bool probe, const std::wstring& dir);

// The game's thread: starts `key` on `jin`. True if it was launched (then Playing until Update
// says it ended); false with `why` set if not (the boot then fades in as before).
bool Start(uintptr_t jin, uint64_t key, const char** why);

// The game's thread, each image: the move still playing? Ends it at the cap (SeamlessBoot.h
// kArrivalCapMs). Returns true while it plays.
bool Update(uint64_t now);

// The move of ours is playing (any thread): the game has Jin's body (CombatArbiter GameHasBody).
bool Playing();

// The probe: Jin's action table written once Jin is known (the game's thread).
void ProbeTable(uintptr_t jin);

}  // namespace tsv::seamless::arrival
