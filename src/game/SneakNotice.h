#pragma once

#include <cstdint>

#include "game/Crouch.h"
#include "game/Sneak.h"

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
// How many of the two hooks are in (the peripheral cues' start line).
int NoticeHooks();
// From the control thread: sneak.txt's `notice` (crouched), `notice_stand` and `notice_run`
// (each 0.1 to 1; Sneak.h NoticeScale). Every fill of an onlooker's meter for Jin is scaled.
void SetNotice(float crouched, float standing, float running);
// sneak.txt's rebuild words (2026-12-16, Sneak.h NoticeScaleFor): notice_creep, notice_sprint,
// notice_duck, duck_share, notice_cover, and the tell's tell and tell_at.
void SetSneak(const Settings& s);
// From the pose (CameraProbe.cpp KeepCrouch), each image, after PublishCrouch: the game's hidden
// stance (Sneak.h HiddenStance) and how far the player's head is down (a share of their standing
// height, NAN not known).
void PublishPosture(bool hidden, float duck);
// The game's hidden stance as last published (false when stale).
bool HiddenRead();
// The relief director's heat (ReinforceGame.cpp, Heat.h; docs/MACRO-LOOP.md 3.1). Any thread.
// TakeNoticed: the onlookers' meters for the samurai that passed half and that filled (SPOTTED)
// since the last call (zeroed). TakeCalls: the calls that forced the game's spotting since the last
// call (ForceNoticeUntil: the war horn, the challenge's call). FillingWithin: some meter for the
// samurai filled within the last `ms`. SpeedRead: the samurai's own speed (cm/s) as last published
// with the crouch, NAN when stale.
void TakeNoticed(int* halves, int* spotted);
int TakeCalls();
bool FillingWithin(uint64_t ms);
float SpeedRead();
// The tell (Sneak.h TellNow): an enemy's awareness of the samurai first passed tell_at since the
// last call. Returns how many did; `who` the last onlooker, `meter` his meter after the fill.
int TakeTell(uintptr_t* who, float* meter);
// sneak.txt's cover_assassinate and behind_reach (Sneak.h AssassinArmedBy, BehindExtra), for the
// tanto's assassination (RealHit.cpp TantoLook).
bool CoverAssassinate();
float BehindReach();
// HOTFIX 2026-12-09 (bout 265, orchestrator): the challenge calls enemies that are in no
// encounter the mod can alarm, and they stayed put. Until `untilMs` (GetTickCount64), every
// enemy whose awareness meter is filling for Jin fills it at least at kForceRate per second, so
// the game's own AI spots him and comes. TODO after 0.2: target only the challenge's enemies.
void ForceNoticeUntil(uint64_t untilMs);
// The forced spotting over now (the fight it was called for is gone: a death, a load).
void EndForcedNotice();
inline constexpr float kForceRate = 4.0f;  // per second: the meter (0 to 1) full in 0.25 s
// The lever the other way (Sumigakure's ink, SumigakureGame.cpp): until `untilMs` every enemy further
// than `nearCm` from the samurai fills his meter for it at most at `scale` of the game's rate (0 to 1;
// Sumigakure.h NoticeIn). 0 ends it. A challenge's call (above) still wins. Returns how many fills
// the last one slowed. Any thread.
uint32_t SuppressNoticeUntil(uint64_t untilMs, float scale, float nearCm);
// From the pose (CameraProbe.cpp KeepCrouch), each image: the crouch's decision (Crouch.h). `crouched`
// the game's crouch as believed, `firm` whether it is known at all; `hips` cm over his root;
// `speed` his own (cm/s, NAN not known), for notice_run.
void PublishCrouch(bool crouched, bool firm, float hips, float speed);
// The crouch's taps (the right stick click's, Kage-Kubi's tap with no enemy): the input posts,
// the decision takes them on the next image.
void PostTap();
int TakeTaps();
// vr_input.txt crouch_fast (Crouch.h FastAct): the decision's last image for the input thread,
// and a tap the input already pressed for (`to`: 1 crouch, 0 stand up), taken by the decision on
// its next image (-1 none). FastPending: one posted and not yet taken (no second fast press).
void PublishDecision(const crouch::Decision::Snap& snap);
bool LatestDecision(crouch::Decision::Snap* out, uint64_t* ageMs);
void PostFastTap(int to);
int TakeFastTap();
bool FastPending();
// The decision's press for the input thread (Crouch.h Act as int: 1 crouch, 2 stand up; 0 none).
void RequestPress(int act);
int TakePress();
// The decision ran within the last 0.5 s (the pose of Jin runs): else the input presses a tap
// itself.
bool DecisionFresh();
// The game's crouch as the decision believes it: 1 crouched, 0 standing, -1 not known (or stale).
int CrouchRead();
// His hips (cm over his root) as last published, NAN when stale.
float HipsRead();
// sneak.txt `run_crouch` (Crouch.h Presser): the control thread sets it, the input reads it.
void SetRunCrouch(bool on);
bool RunCrouchOn();

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P3): the noticing's install and removal.
feature::Feature& TableRow();

}  // namespace tsv::sneak
