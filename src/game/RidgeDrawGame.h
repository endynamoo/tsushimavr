#pragma once

#include <cstdint>
#include <string>

#include "game/RidgeDraw.h"

// ridge_draw.txt, the game side (the rules and the research in RidgeDraw.h). Called from the
// sword's draw (CameraProbe.cpp DriveDraw) only.
namespace tsv::ridgedraw {

// Once: the switch file's reader (its own thread, every second; logs a change) and the hook on the
// game's state-key ask (+0x692400, its bytes checked first). Any thread; later calls do nothing.
void Begin(uintptr_t base, const std::wstring& dir);

// ridge_draw.txt as last read (on without it).
Settings Now();

// Each image of the sword: whether the game's no-weapon key is on Jin now (read from his merged
// state keys, not the hook's answer; steady over kSteadyReads images). Logs the stay on the ridge
// (ENTERS / LEAVES with its counts) and, with `probe`, Jin's keys as they change, with his
// controller mode and the thatch flag. Any thread that runs the sword (guarded reads).
bool Tagged(uintptr_t jin, uint64_t now, bool probe, int ctlMode, bool thatch);

// What the hook answers until the next image (at most 400 ms): the game's no-weapon key asked of
// `jin` is answered "not there" while `answerNo`.
void Publish(uintptr_t jin, bool answerNo, uint64_t now);

// A hand draw on the ridge, and how it ended (for the stay's line).
enum class DrawOutcome { Asked, GameDrew, ModHeld, Refused, Kept, Restored };
void NoteDraw(DrawOutcome outcome);

// The hook's "no" answers so far (all of them), and whether the hook is in.
uint64_t Answers();
bool HookIn();

}  // namespace tsv::ridgedraw
