#pragma once

// Finds the ground under dropped items with the game's own ray function (RE-NOTES.md).
//
// The function uses temporary memory that belongs to its thread, and Jin can be posed on
// any of the game's worker threads. So the pose code only posts questions here. The camera
// update answers them, and only on a thread where the game has cast a ray itself.

#include <cstdint>

#include "game/NativeDrop.h"

namespace tsv::groundray {

inline constexpr int kItems = 2;  // 0 the katana, 1 the scabbard

// base: the game's image. If the game's code is not as expected, nothing is ever cast.
void Install(uintptr_t base);
void Remove();

// Any thread. Only the newest question for each item is kept. Null: there is none. id is
// new for every drop, so that an old answer is never used for a later one.
void Post(int item, uint32_t id, const nativedrop::GroundAsk* ask);

// Any thread. Each answer is given once, with its question.
bool Take(int item, uint32_t id, nativedrop::GroundAsk* ask,
          nativedrop::GroundAnswer* answer);

// The camera update only. Waiting is cheap: use it before finding out what to ignore.
bool Waiting();
// ignore: what the game's own ground check for Jin gives its filter, which leaves him out.
void AnswerAll(uintptr_t ignore);

}  // namespace tsv::groundray
