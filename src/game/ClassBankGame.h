#pragma once

// The class efforts' own bank, the game's side (game/ClassBank.h; creator.txt `classsounds on`,
// development, shipped off). A worker thread of its own reads the player's
// cache_pc/psarc/gapack_misc_l.psarc, builds the small bank (58 objects, 22 media, about 290 KB) and
// hands it to Wwise through the exe's own export AK::SoundEngine::LoadBankMemoryView, as the game's
// bank handler +0x5B3A60 does; UnloadBank when no longer wanted. Nothing of the game's pack system is
// touched, so the game mode does not matter to it (the caller still only asks in story).
namespace tsv::classbank {

// Whether the bank should be in Wwise (any thread; the worker acts within 100 ms). A failed load is
// tried again only after the wish went false and came back.
void Want(bool want);
// Whether our bank is in Wwise now (any thread).
bool Loaded();
// The mod is unloading: the bank is left to the process's end (nothing is called from here).
void Remove();

}  // namespace tsv::classbank
