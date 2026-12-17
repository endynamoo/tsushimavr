#pragma once

#include <cstdint>

// The game's perfect-dodge window, widened (dodge_counter.txt `dodge_window <x>`; DodgeWindow.h,
// docs/DODGE-WINDOW.md). Three mid hooks [static, build v1053.9.1110.1020]: +0xB11C94 in the
// attack's windows (+0xB119E0, the player's branch) scales win[3]; +0xB21114 and the two ends of
// the dodge grade +0xB20F30 (+0xB21181 perfect, +0xB2118B not) log each grade. Parries (owner,
// 2026-12-10, "20% easier"): +0xB11D4E scales win[1] for the player, and the parry grade
// +0x86F0F0's two ends in the window (+0x86F308 perfect, +0x86F316 not) log it. With any byte not
// as expected, nothing is hooked.

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

namespace tsv::dodgewindow {

// dodge_counter.txt's `dodge_window` and `dodge_least` (s; any thread; RealHit.cpp SetDodgeCounter).
void Set(float x, float least);
// dodge_counter.txt's `parry_window` (ParryWindow.h): the game's perfect-parry window (hooked
// here) and the mod's own perfect-parry thresholds (parrywindow::X(), read where they grade).
void SetParry(float x, float perfectSpeed);

// A perfect parry the mod judged against `weapon`'s attack (BlockHit.cpp): the game's grade of
// that attack makes it the game's perfect (ParryWindow.h ForceGrade), and one log line says
// whether it did ("parry: perfect (mod) -> the game's perfect: yes/no (why)"). `byMod`: the mod
// met the hit itself; `late`: judged inside the attack's hit window (after the game's last grade).
// A judgment again for the same attack keeps the game's grades so far.
void NoteParryPerfect(uintptr_t weapon, bool byMod, bool late);
// A hit of `weapon` on Jin reached the mod's request hook (for the answer's reason).
void NoteParryHit(uintptr_t weapon);
// The grade's hooks are in (else the three below know nothing: BlockHit keeps its old ways).
bool ParryGradesHooked();
// The game is grading `weapon`'s judged attack on Jin (it is coming): its perfect's guard is held
// until the strike (ParryWindow.h PerfectGuardMoreMs).
bool ParryAttackComing(uintptr_t weapon);
// A grade of `weapon`'s judged attack saw Jin's guard up and the attack blockable: the game's
// outcome is a block or a parry, so its hit may go to the game. Else the game's outcome, fixed
// before the hit, hits Jin: the mod meets it.
bool ParryGuardSeen(uintptr_t weapon);
// A judged attack's grade is being forced toward the game's perfect, not answered yet (within
// `holdMs` of the judgment): its slow motion may still come (ParryCounter.h waits for it).
bool ParryGamePerfectPending(uint64_t holdMs);
// The furthest grade so far, in words, for BlockHit's log.
const char* ParryGradeSoFar(uintptr_t weapon);

// The feature table's row (src/feature/Features.cpp): the install and the removal.
feature::Feature& TableRow();

}  // namespace tsv::dodgewindow
