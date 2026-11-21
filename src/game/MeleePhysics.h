#pragma once

namespace tsv::melee {

// Runs a deterministic blade-vs-capsule sweep test and logs the result.
// Returns true when the expected hit is detected.
bool SelfTest();

}  // namespace tsv::melee
