#pragma once

// The auto interactions grew into the interaction system (2026-12-10): game/Interaction.h,
// docs/INTERACTION.md. This name is kept so older code and tests (auto_interact_selftest) still
// read `tsv::autointeract`; it is the same namespace.

#include "game/Interaction.h"

namespace tsv {
namespace autointeract = interaction;
}  // namespace tsv
