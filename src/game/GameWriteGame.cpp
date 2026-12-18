#include "game/GameWriteGame.h"

#include <windows.h>

#include "common/Log.h"
#include "core/GameWrite.h"
#include "game/JinState.h"

// The memory gate's game side (GameWriteGame.h).
namespace tsv::game {

namespace {

WorldWatch g_watch;  // the game's thread only
constexpr uintptr_t kLocalHero = 0x34DBC30;  // the exe's local hero pointer (StandoffWatch.h)

HeroLife LifeNow() {
    bool healthRead = false, lifeRead = false;
    float health = 0.0f;
    int32_t life = -1;
    realhit::JinState(&healthRead, &health, &lifeRead, &life);
    if (!lifeRead) return HeroLife::Unknown;
    if (life == 3) return HeroLife::Dead;
    if (life == 2) return HeroLife::Downed;
    if (life == 0) return healthRead && !(health > 0.0f) ? HeroLife::Unknown : HeroLife::Alive;
    return HeroLife::Unknown;
}

}  // namespace

bool IsHeroNow(uintptr_t pawn) {
    static const uintptr_t base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    uintptr_t hero = 0;
    return pawn && base && RawRead(base + kLocalHero, &hero, sizeof(hero)) && hero == pawn;
}

void NoteWorld(uintptr_t jin, bool menu, uint64_t nowMs) {
    const WorldChange c = g_watch.Update(jin, menu, LifeNow(), nowMs);
    if (c != WorldChange::None) BumpGeneration(WorldChangeName(c));
}

}  // namespace tsv::game
