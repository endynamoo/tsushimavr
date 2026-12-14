#pragma once

#include <string>

#include "game/ItemGrants.h"

// The game side of ItemGrants.h: a mid hook at the entry of the game's SetGearAcquired
// (+0x52D5D0) and one at the slot table's setter (+0x52D770), made on the first read of items.txt (ItemBannerGame.cpp's switch read calls it).
// The place is checked byte for byte; on another build nothing is hooked, and that is logged.
namespace tsv::itemgrants {

// items.txt in `dir` (the game folder), live. Control thread; installs the hook on its first call.
void ReadSwitch(const std::wstring& dir);

// Whether the game's gear grant is hooked.
bool Hooked();

// Whether the slot table's setter (+0x52D770) is hooked too, and how many of its writes were
// blocked (a piece never acquired put on by an equip that skips the grant). Any thread.
bool SlotTableHooked();
unsigned SlotWritesBlocked();

// The game's grants blocked so far, and the last one's kind (-1: none yet). Any thread.
unsigned BlockedSoFar();
int LastBlockedKind();

// The mod's own grant: while one is alive on a thread, the game's SetGearAcquired called from that
// thread passes (the mod's loot and equipment, when they ever give through the game's inventory).
class OwnGrant {
public:
    OwnGrant();
    ~OwnGrant();
    OwnGrant(const OwnGrant&) = delete;
    OwnGrant& operator=(const OwnGrant&) = delete;
};

}  // namespace tsv::itemgrants
