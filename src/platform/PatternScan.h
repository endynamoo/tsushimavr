#pragma once

namespace tsv::patterns {

// Installs GoTFix-derived sig scans and the cutscene-FOV mid hook.
void ScanAndHook();

// Latest FOV written by the cutscene-FOV hook, in radians. Zero until the hook
// fires.
float CurrentFov();

}  // namespace tsv::patterns
