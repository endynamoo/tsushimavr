#pragma once

#include <windows.h>

namespace tsv::patterns {

// Scans the main module for the GoTFix signatures and logs every hit.
// If the cutscene-FOV signature matches, installs a mid hook that logs the
// camera FOV and the pointers around it (camera object hunt).
void ScanAndHook();

}  // namespace tsv::patterns
