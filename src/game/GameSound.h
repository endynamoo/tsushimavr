#pragma once

#include <cstdint>
#include <string>

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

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
// logs every call within half a second of it and a summary line; and each event the first time
// the session posts it.
//
// The block list (sound_block.txt in the game folder at startup, read again live; or the mod's
// own defaults, GameSoundLogic.h kDefaultBlocked): the game's events the mod mutes, dropped at
// AK::SoundEngine::PostEvent (by ID, name and wide name). The attack warnings (the red glint's
// sound) are off in VR by design (docs/COMBAT-DESIGN.md). Off when the file is absent and the
// defaults are empty.
//
// The voice slowdown (voice_slow.txt, shipped; VoiceSlowLogic.h, docs/VOICE-SLOWDOWN-RESEARCH.md):
// while Mushin's slow time or the game's own slow motion runs, the voices the game's slow-motion
// state did not lower (the enemies' shouts) get the drop it gave the others (measured live; -1200
// cents until measured), added at Wwise's pitch node (+0xFC5C79, and +0xFC5FF2 for virtual
// voices); the global object's (4) and the player's voices are skipped. Nothing after it ends.
namespace tsv::gamesound {

// Startup (Probe.cpp): `dir` is the game folder (ends in a backslash).
void Start(const std::wstring& dir);
void Stop();

// The game's thread, once per image of the main view (CameraProbe.cpp, next to the cutscene
// skip's NoteImage): runs what was asked, reads the settings when the file changed, and runs
// the probe's window.
void Tick();
// Every game sound event posted in the next `ms` is dropped (the menu skip's own presses make
// no sound). Needs the PostEvent hooks (on whenever the block list or its defaults are).
void QuietFor(unsigned ms);
uint32_t QuietDropped();
// An enemy's windup (the glint's moment) fired at Jin (NoGlintsGame.cpp), any thread. With
// sound_probe.txt, every call within half a second of it is reported, as at a slow-mo drop:
// the attack warnings' events are among them (unless no_glints.txt already stopped them).
void MarkGlint();

// The focus starts (the hand on the scabbard, the hilt pushed up, the world slowed). Any
// thread. A second start while it lasts does nothing.
void PlayFocusStart();
// The focus ends. Any thread. Nothing if it was not started.
void PlayFocusEnd();
// Whether the focus sound is on now (the game's thread has started it and not ended it).
bool FocusSoundActive();
// The game's slow-motion mix alone (its state 0xEA23CE0F = 0x52379F18, no event) for `ms` more from
// now, for a slow motion of the mod's that is not Mushin's (PerfectSlow.h); 0 ends it. Said each
// image; it ends by itself when no longer said. Any thread.
void SlowMix(unsigned ms);

// A game switch the mod forces (the samurai creator's class sounds, SamuraiCreatorGame.cpp):
// Wwise's SetSwitch export is hooked (once, byte-checked; shared with sound_probe.txt's hook),
// each call of the game's that sets `group` is noted (its object and value), and while `state`
// is not 0 its value is replaced by `state`. One group at a time. False when the hook could not
// go in. Any thread.
bool ForceSwitch(uint32_t group, uint32_t state);
// What the game last set the forced group to, and on which object (false: not seen yet).
bool LastSwitch(uint64_t* object, uint32_t* state);
// Sets a switch now through Wwise's SetSwitch (byte-checked). Any thread.
bool SetSwitchNow(uint32_t group, uint32_t state, uint64_t object);
// Sets (or resets to its default) a game parameter on one object now, through Wwise's
// SetRTPCValue / ResetRTPCValue (byte-checked before any hook). True when Wwise took it. Any thread.
bool SetRtpcNow(uint32_t id, float value, uint64_t object);
bool ResetRtpcNow(uint32_t id, uint64_t object);
// Posts a game event on one game object now through AK::SoundEngine::PostEvent(id) (byte-checked
// before the block list's hook went in, or now). The playing id, 0 when Wwise did not play it (the
// event not loaded, the object unknown) or the code is not this build's. The post passes the
// PostEvent hook like the game's own. Any thread (Wwise's API is thread-safe).
uint32_t PostEventNow(uint32_t event, uint64_t object);
// Whether the game's sound engine is up (the game's own flag, checked by every game sender). Any thread.
bool AudioUp();

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P2):
// the game's own sounds, every image.
feature::Feature& TableRow();

}  // namespace tsv::gamesound
