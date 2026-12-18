#pragma once

// The memory gate's game side (core/GameWrite.h, docs/MEMORY-SAFETY.md): what bumps the world
// generation, seen once per image of the main view, and the kinds of remembered game objects with
// a live list of their own.
#include <cstdint>

#include "core/GameWrite.h"

namespace tsv::camera {
// Any thread: `item` is one of the hero's carried things now (the game's list read again, its
// vtable a carried thing's; CameraProbe.cpp StillCarried).
bool HeroCarries(uintptr_t item);
}  // namespace tsv::camera

namespace tsv::game {

// The game's thread, each image of the main view (CameraProbe.cpp OnSetPose, before the feature
// table's images): the view's hero (0 when not known), whether it is the title menu's camera, and
// the image's time. Reads Jin's life (JinState.h) itself; bumps the generation on a death, the
// respawn, a new hero object, the title menu and a pause in images (a load).
void NoteWorld(uintptr_t jin, bool menu, uint64_t nowMs);

// Any thread: `pawn` is the game's local hero now (the exe's pointer +0x34DBC30, read again).
bool IsHeroNow(uintptr_t pawn);

// A remembered hero (the samurai's pawn): valid while it is still the game's local hero and its
// vtable holds. A death keeps him (the same object); a load or a respawn into a new pawn refuses.
class HeroRef final : public ListedRef<&IsHeroNow> {
public:
    const char* Kind() const override { return "hero"; }
};

// A remembered carried thing of the hero's (a katana, the tanto, the bow...): valid while its
// vtable holds and the hero's list of carried things still has it (camera::HeroCarries).
class CarriedThingRef final : public ListedRef<&camera::HeroCarries> {
public:
    const char* Kind() const override { return "carried thing"; }
};

}  // namespace tsv::game
