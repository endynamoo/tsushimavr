#pragma once

// The game's perfect-dodge window, widened (dodge_counter.txt `dodge_window <x>`; DodgeWindow.h,
// docs/DODGE-WINDOW.md). Three mid hooks [static, build v1053.9.1110.1020]: +0xB11C94 in the
// attack's windows (+0xB119E0, the player's branch) scales win[3]; +0xB21114 and the two ends of
// the dodge grade +0xB20F30 (+0xB21181 perfect, +0xB2118B not) log each grade. With any byte
// not as expected, nothing is hooked.

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

namespace tsv::dodgewindow {

// dodge_counter.txt's `dodge_window` (any thread; RealHit.cpp SetDodgeCounter).
void Set(float x);

// The feature table's row (src/feature/Features.cpp): the install and the removal.
feature::Feature& TableRow();

}  // namespace tsv::dodgewindow
