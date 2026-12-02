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

}  // namespace tsv::hitlog
