#pragma once

// The gadgets paid with Ki, in the game (GadgetKi.h has the rules and when each use is paid).

#include <cstdint>

#include "game/GadgetKi.h"

namespace tsv::gadgetki {

// Ki pays for the gadgets now: ki.txt has no `off` and no `gadgets ammo`, and the training yard
// (where nothing is used up) does not run. infinite_arrows.txt does not free them, as
// infinite_resolve.txt does not free the jutsu: ki.txt `free` does. Any thread.
bool Active();

// One `a` can be paid for, `reserved` Ki already in the hands. True when not Active. Any thread.
bool CanPay(ki::Ability a, float reserved = 0.0f);
// How many can (GadgetKi.h Payable), -1 as many as wanted (or not Active).
int HowMany(ki::Ability a, float reserved = 0.0f);
// What `count` of them cost now (0 when not Active or free).
float Price(ki::Ability a, int count = 1);

// A use refused for want of Ki: the jutsu's own feedback (ki::Refuse: the readout, two short
// pulses, one `ki:` line), `where` in a line of its own.
void Refuse(ki::Ability a, const char* where, float reserved = 0.0f);
// One use, paid now. False: refused as above and nothing spent. `what` for the log.
bool Pay(ki::Ability a, const char* what);
// The last of them back: nothing left the hand after all.
void Refund(ki::Ability a, const char* why);

// The count setter's hook (CameraProbe.cpp, the game's thread): the game takes `was - wanted` of
// `kind`. The count to write: `was` when Ki paid for it, else `wanted` (not a use, not Active, or
// too little Ki: then the game's own ammunition has paid, and the line says so).
int KeepCount(int kind, int was, int wanted, uint64_t reason, bool spilled);

// The heal (RealHit.cpp ServeDirectAsks, the game's thread): around the game's ask.
enum class Heal : uint8_t {
    Games,    // not Active: the game's own, its Resolve spent
    Paid,     // Ki paid: ask the game, then EndHeal
    Refused,  // too little Ki: do not ask
};
Heal BeginHeal(uintptr_t jin);
void EndHeal(uintptr_t jin, bool took);
// The Resolve setter's hook (InfiniteResolveGame.cpp): a heal asked by another way (D-pad down) is
// about to spend Resolve. True: Ki paid for it, so the Resolve stays.
bool PayHealSpend();

// The game says the player may use this quick-fire tool (TorsoGadgets.h QuickFireAmmo): learned.
// False too when it is not known. Any thread.
bool Learned(int ammo);

// The save is backed up, so a count may be written; else the backup is asked for (Tick makes it on
// its own thread) and this says yes some seconds later. Any thread.
bool MayLend();

// The camera update (the game's thread): the state's line when it changes, what the player has
// learned, the backup.
void Tick(uintptr_t base, uintptr_t jin);

}  // namespace tsv::gadgetki
