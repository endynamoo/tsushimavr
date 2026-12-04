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

// GetTickCount64 when the game's movie player (GoTFix's movie_player place, the crop of a
// pre-rendered movie) last ran; 0 until it does. POV cutscenes leave a movie on the screen.
unsigned long long MovieTick();

}  // namespace tsv::patterns
