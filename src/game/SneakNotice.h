#pragma once

#include <cstdint>

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// The enemies' noticing of Jin (sneak.txt `notice`, `notice_stand`, `notice_run`, docs/SNEAK.md).
// Two mid hooks where the game fills an onlooker's awareness meter (aware.cpp, +0x9541DA and
// +0x959461: meter + rate * dt): the rate for Jin is scaled in its register, before dt, by
// `notice` while the crouch keeper reads him crouched, `notice_run` at a run, else
// `notice_stand`. No memory writes. The math is game/Sneak.h NoticeScale; each meter crossing
// half or full for Jin is logged ("sneak: SPOTTED by ...").
namespace tsv::sneak {

// base: the game's image. The hook is made only if the game's code there is as expected.
void InstallNotice(uintptr_t base);
void RemoveNotice();
// From the control thread: sneak.txt's `notice` (crouched), `notice_stand` and `notice_run`
// (each 0.1 to 1; Sneak.h NoticeScale). Every fill of an onlooker's meter for Jin is scaled.
void SetNotice(float crouched, float standing, float running);
// HOTFIX 2026-12-09 (bout 265, orchestrator): the challenge calls enemies that are in no
// encounter the mod can alarm, and they stayed put. Until `untilMs` (GetTickCount64), every
// enemy whose awareness meter is filling for Jin fills it at least at kForceRate per second, so
// the game's own AI spots him and comes. TODO after 0.2: target only the challenge's enemies.
void ForceNoticeUntil(uint64_t untilMs);
inline constexpr float kForceRate = 4.0f;  // per second: the meter (0 to 1) full in 0.25 s
// From the pose (CameraProbe.cpp KeepCrouch): the keeper's read of the game's crouch.
// `firm`: CrouchSense::firm (the hips say it plainly); `hips`: cm over his root; `speed` his
// own (cm/s, NAN not known), for notice_run.
void PublishCrouch(bool crouched, bool firm, float hips, float speed);
// The player's own crouch asks for a crouch toggle the way the right stick's tap does (the run
// ended first: Sneak.h RunCrouch), from the pose; the input takes it on its next update.
void RequestTap();
bool TakeTapRequest();
// The keeper's last read: 1 crouched, 0 standing, -1 not known (none in the last 0.5 s, or the
// hips between the two lines: Sneak.h CrouchSense::firm). For the right stick click's toggle.
int CrouchRead();
// His hips (cm over his root) as last published, NAN when stale.
float HipsRead();
// sneak.txt `run_crouch` (Sneak.h RunCrouch): the control thread sets it, the input reads it.
void SetRunCrouch(bool on);
bool RunCrouchOn();

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P3): the noticing's install and removal.
feature::Feature& TableRow();

}  // namespace tsv::sneak
