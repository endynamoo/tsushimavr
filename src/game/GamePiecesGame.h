#pragma once

#include <cstddef>

#include "game/GamePieces.h"

namespace tsv::pieces {

// Finds each piece in the running game's image (at its place, or by its pattern in .text) and
// logs, under `tag`, how many were found at their places and by their patterns, each one that
// moved or gives another global, and each one NOT found. `out` has `n` entries. True when all
// were found (and each global read).
bool FindAll(const char* tag, const Piece* pieces, size_t n, Found* out);

}  // namespace tsv::pieces
