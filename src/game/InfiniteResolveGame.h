#pragma once

#include <cstdint>
#include <string>

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// infinite_resolve.txt (InfiniteResolve.h, docs/RE-NOTES.md "Jin's Resolve"): one mid hook on
// the store of the game's Resolve setter (+0x8FB6AD), made at the start whether the file is
// there or not, only if the game's bytes there and in the maximum's getter are as expected.
// The hook also logs Jin's Resolve changes (at most 200 lines a session), so a heal shows the
// place is right even with the switch off.
namespace tsv::infiniteresolve {

// base: the game's image.
void Install(uintptr_t base);
void Remove();
// From the control thread: the file's state (and text).
void SetFile(bool exists, const std::string& text);
// From the control thread, about twice a second: while on, Jin's Resolve is written to his
// maximum when it is lower (a load, or the switch just turned on).
void TopUp(uintptr_t base);
// The switch is on and the hook is in: Resolve is not spent (Mushin is free then).
bool On();
// The game's code matched: Jin + kResolveAt is his Resolve on this build.
bool PlaceKnown();

// Resolve shown in real time (ResolveHud.h): mushin.txt's `resolve_hud` (Mushin.cpp hands its
// text over, control thread). `bad`: the word with something it does not know after it.
void SetHudMode(uint8_t mode, bool bad);
// The game's thread (the image's body block): the mod's changes of Jin's Resolve played through
// the game's setter so the HUD's meter moves at once, and the mod's own pips while Mushin or
// Chi-Homura runs (ResolveHud.h).
void SyncHud(uintptr_t jin);
// The gourd pressed at the mouth (HeadTracking.cpp PlayGadgets, any thread): with under one
// Resolve the readout says the heal is refused, with the dry double tick (ResolveHud.h).
void NoteHealAsked();

// A heal paid with Ki (GadgetKiGame.cpp BeginHeal, EndHeal; the game's thread, around the game's
// ask). Begin: a Resolve under one is raised to one for the ask (the game refuses a heal under it).
// The setter's hook then stores what there was before instead of the spend. End: whether the spend
// came; a loan that was not used is taken back.
void BeginPaidHeal(uintptr_t jin);
bool EndPaidHeal(uintptr_t jin);

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P3): its install and removal.
feature::Feature& TableRow();

}  // namespace tsv::infiniteresolve
