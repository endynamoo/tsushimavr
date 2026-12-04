#pragma once

// wave_trace.txt: what the enemy directors really do with waves and roles (owner, bout 78:
// "trace this hex and confirm what it really does"). Every melee and arrow wave the game or
// the script starts is logged with its caller and list, and twice a second each director
// seen is read: its newest wave (vtable, attacks so far and the most, the first and last
// attack's times; a melee wave's attackers at once and closers), and each member's role
// ([m+0x10]: 0 attack, 2 wait, 3 shoot), what the wave tells him (i: 3 attack, 4 attacking,
// 2 close in, 1 hold back, 0 nothing), his combat state (holder +0x500), health and
// distance to the director's target. A line is
// written when anything in it changes, so a wave's end and who waits show in order.

#include <cstdint>

namespace tsv::wavetrace {

void Install(uintptr_t base);
void Remove();
// From MoreAttackers' hooks: a wave is about to start. arrow: SetArrowWave, else SetMeleeWave.
void OnWave(bool arrow, uintptr_t director, uintptr_t from, int melee, int archers);

}  // namespace tsv::wavetrace
