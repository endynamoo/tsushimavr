#pragma once

// The Legends bridge, the game's side (docs/LEGENDS-BRIDGE.md; the rules and the patterns in
// LegendsBridge.h).
// - `bridge_probe` (oni.txt, development): find-only. Reads the game's pack requests, its pack
//   table, the mode byte and the factory slots every 10 s, and logs them.
// - `bridge_load <package>` (oni.txt, development; approved by the owner 2026-12-15): after the
//   save folder is backed up, asks for one Legends mission package (m_lm_*) through the game's own
//   pack request (as ENSURE_DEFAULT_CHARACTERS does, category 29), logs what loads every second for
//   30 s then every 10 s, and drops the request when the word goes (or `bridge_unload`). Refused
//   unless every piece was found by its bytes. Never the mode byte, never a task, nothing online.
// - `bridge_hub` (oni.txt, development; docs/LEGENDS-HUB-MENU.md): find-only, from a thread of its
//   own (also at the title): the world the game holds, its record's kinds, and whether the game's
//   own rule allows a runtime pack request there; on each world change and every 10 s.
// - `oni_moves` (development): reports whether the Oni move data (OniCharge, OniTeleportDash) can
//   be given to our Oni.
// - The class sounds (creator.txt `classsounds on`, game/ClassSounds.h): `legends_mode_sound.sprig`
//   asked for beside the story's sound package (category 0x23, priority 8: after the audio
//   manager's own request), only when the game's runtime category limit leaves a slot free.

#include <cstdint>

namespace tsv::legendsbridge {

// At start: the game's code found by its bytes (logged found / NOT found, piece by piece).
void Install(uintptr_t base);

// oni.txt's development words.
struct Words {
    bool probe = false;
    const char* load = "";  // the package (empty: none)
    bool unload = false;
    bool oniMoves = false;
};

// oni.txt's `bridge_hub` (the control thread, whenever oni.txt is read): the hub probe on or not.
// Its thread starts at the first `on`.
void SetHubProbe(bool on);

// The game's thread, from the Oni groups' tick (every frame, whatever oni.txt's `off` says).
void Tick(const Words& words, bool playing, uint64_t nowMs);

// The mod is unloading (not the game's thread): a held request is only logged, never touched.
void Remove();

// The class sounds (game/ClassSounds.h; creator.txt `classsounds`, development, shipped off): `mode`
// is classsounds::Mode as an int, 0 when no class is chosen (the creator's control thread, any time).
// Bank (`on`): our own small bank (ClassBankGame.h), wanted while the mode byte reads story. Pack
// (`pack`): the Legends sound package asked for beside the story's (made and dropped in Tick).
void SetClassSounds(int mode);
// Whether the class effort can play now: our bank loaded, or the package request held (any thread).
bool ClassSoundsHeld();

// Whether a request is held or was dropped less than a minute ago (roster starts are counted).
bool Watching();
// Every roster start of the game (MoreEnemies' hook): counted while Watching().
void NoteRosterStart(uint64_t firstKind, int entries);

}  // namespace tsv::legendsbridge
