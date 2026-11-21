#pragma once

namespace tsv::bow {

// Deterministic bow draw/release test: maps draw fraction to arrow speed and
// checks the gravity drop. Returns true when the expected ranges pass.
bool SelfTest();

}  // namespace tsv::bow
