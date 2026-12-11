#pragma once

// A diagnostic, off unless hit_log.txt is in the game folder: every hit that reaches the
// damage function of a person or Jin (+0x694180, slot +0x1D8 of their vtables) is logged
// with its flags and amounts, and the target's first 0x2000 bytes are saved to
// hit_snaps.bin. Comparing hits that a guarding enemy blocks with those it does not shows
// where the game keeps the guard state and the block count. Nothing is changed.

#include <cstdint>

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

namespace tsv::hitlog {

void Install(uintptr_t base);
void Remove();
void SetOn(bool on);
// recoil.txt: hits on Jin that his guard stopped (flags 03800000, no damage) go to
// blockhit::BlockedOnJin, logged or not.
void WatchBlocks(bool on);
// pair_trace.txt: log how a non-Jin attacker's move makes its target guard (SetMoveState,
// CommitPlan, SetPairState: callers, plans and rows; about 90 lines). Logging only.
void SetPairTrace(bool on);
// melee_tags.txt: log the reaction tag of each kind of the game's melee hits (an experiment).
void SetStateLog(bool on);
// With melee_tags.txt: log the last foe's behaviour tags as they change (game thread).
void WatchTags();
// With melee_tags.txt: log where Jin holds the last foe and the foe holds Jin (game thread).
void AimScan(uintptr_t jin);

// record_states.txt: Jin and the last enemy he fought (the last one he hit, or that hit
// him), 20 times a second, to state_snaps.bin in the same format ("JIN1" and "FOE1"). To
// find what says "a finisher", or "guarding", by comparing those times with the others.
// The enemy's records are 0x4000 bytes from 2026-12-02 (bout 18 on), Jin's 0x2000: the
// header's size says which. The log has a line when his block points change and when his
// drawn weapon's attack starts and ends ("attacks: yes" is a moment he does not guard), and
// when his active weapon's move or his pair move changes ("move: ..."), to find his guard.
void SetRecording(bool on);
void Sample(uintptr_t jin);

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P3): its install and removal.
feature::Feature& TableRow();
// Its body row (P5): Sample, WatchTags and AimScan at the image's body point after the hub's
// DashGround, before the arbiter's and realhit's rows (a row of its own: the install row comes
// after fakeattack's).
feature::Feature& SampleRow();

}  // namespace tsv::hitlog
