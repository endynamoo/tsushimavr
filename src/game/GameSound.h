#pragma once

#include <string>

// The game's own sounds, triggered by the mod at runtime (docs/GAME-SOUND.md). The mod never
// ships or plays audio of its own: it only asks the game's Wwise for the game's events and
// states. Pinned build only: every function called is byte-checked first, and on a mismatch
// nothing is called (one log line says so).
//
// The focus (Mushin): PlayFocusStart and PlayFocusEnd, from any thread. The game's thread
// (the camera hook, Tick) then pushes the game's own slow-motion audio state, the one a
// perfect parry sets (global: every sound, enemies' too, gets the slowed mix), sets the
// RTPCs and posts the events of mushin_sound.txt, and undoes it all at the end.
//
// The probe (sound_probe.txt in the game folder at startup, a dev switch): watches the game's
// Wwise calls and, at each drop of the game's time scale below 0.5 (a perfect parry or dodge),
// logs every call within half a second of it and a summary line.
namespace tsv::gamesound {

// Startup (Probe.cpp): `dir` is the game folder (ends in a backslash).
void Start(const std::wstring& dir);
void Stop();

// The game's thread, once per image of the main view (CameraProbe.cpp, next to the cutscene
// skip's NoteImage): runs what was asked, reads the settings when the file changed, and runs
// the probe's window.
void Tick();

// The focus starts (the hand on the scabbard, the hilt pushed up, the world slowed). Any
// thread. A second start while it lasts does nothing.
void PlayFocusStart();
// The focus ends. Any thread. Nothing if it was not started.
void PlayFocusEnd();
// Whether the focus sound is on now (the game's thread has started it and not ended it).
bool FocusSoundActive();

}  // namespace tsv::gamesound
