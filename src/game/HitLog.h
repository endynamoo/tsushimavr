#pragma once

// A diagnostic, off unless hit_log.txt is in the game folder: every hit that reaches the
// damage function of a person or Jin (+0x694080, slot +0x1D8 of their vtables) is logged
// with its flags and amounts, and the target's first 0x2000 bytes are saved to
// hit_snaps.bin. Comparing hits that a guarding enemy blocks with those it does not shows
// where the game keeps the guard state and the block count. Nothing is changed.

#include <cstdint>

namespace tsv::hitlog {

void Install(uintptr_t base);
void Remove();
void SetOn(bool on);
// recoil.txt: hits on Jin that his guard stopped (flags 03800000, no damage) go to
// blockhit::BlockedOnJin, logged or not.
void WatchBlocks(bool on);

// record_states.txt: Jin and the last enemy he fought (the last one he hit, or that hit
// him), 20 times a second, to state_snaps.bin in the same format ("JIN1" and "FOE1"). To
// find what says "a finisher", or "guarding", by comparing those times with the others.
void SetRecording(bool on);
void Sample(uintptr_t jin);

}  // namespace tsv::hitlog
