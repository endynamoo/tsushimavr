#pragma once

namespace tsv::patterns {

// Installs GoTFix-derived sig scans and the cutscene-FOV mid hook.
void ScanAndHook();

// Latest FOV written by the cutscene-FOV hook, in radians. Zero until the hook
// fires. The value is sticky: check CurrentFovTick() against GetTickCount64()
// before treating it as evidence about the current frame.
float CurrentFov();

// GetTickCount64 at the last FOV sample; 0 until the hook fires.
unsigned long long CurrentFovTick();

}  // namespace tsv::patterns
