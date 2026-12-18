#pragma once

#include <cstdint>
#include <string>

#include "game/Mushin.h"

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

// Mushin, the game's side (docs/MUSHIN.md). The rules are in Mushin.h. mushin.txt turns it on
// (on in the launcher's tested settings: the owner's rule, every gameplay feature ships on).
//
// The stance (MushinStance.h: a weapon held, the hands chambered at the ribs, the thumbs on the
// rests; before 2026-12-18 the left grip on the scabbard and L3) slows the world (the focus
// slot, shared with the standoff's kick) for a few real seconds. The first draw-cut in it is the Mushin strike: the
// mod pulls Jin to the nearest enemy in front and makes its own hit as he arrives (realhit;
// since bout 220 no game move: Mushin.h RouteStrike), always landing, through his guard,
// `damage` times the weapon's. Every real hit in the focus cuts through guards and does at least
// that much (Mushin.h MushinHitAmount), and no game animation takes Jin's body.
namespace tsv::mushin {

// The control thread: whether mushin.txt is there, and its text (Mushin.h Parse).
void SetSettings(bool exists, const std::string& text);
// The control thread: whether mushin_wind.txt is there, and its text (MushinWind.h Parse): the
// focus's gust of the game's wind and the breath. On without the file; "off" turns it off.
void SetWindSettings(bool exists, const std::string& text);
// The game's thread, right after the environment's blend copied its 353 values (CameraProbe.cpp
// OnSteadyBlend, SteadyRender.h): while a gust runs, the world's wind in `set` is turned along
// Jin's gaze and made stronger, eased in and back out (MushinWind.h); and the breath is played
// once. Nothing is written when no gust runs.
void ApplyWind(uint8_t* set);
// False only on a new game, between the intro battle and the first standoff (CameraProbe).
void SetUnlocked(bool unlocked);
// no_guard_cut.txt turns off cutting through guards outside the focus (Mushin.h DecideGuard).
void SetGuardCut(bool on);
bool GuardCutOn();

struct Hands {
    bool known = false;      // the sword's state is known
    bool stored = false;     // in the scabbard
    bool held = false;       // drawn, in the right hand
    bool scabbard = false;   // the left grip holds the scabbard
    bool click = false;      // L3 down
    float stickUp = 0.0f;    // the left stick's push up
    float handSpeed = 0.0f;  // the right wrist, cm/s, in the world
    // The right wrist against Jin's root (MushinHilt.h BodyHandSpeed), cm/s; over 1e8: not known.
    // The draw-cut's speed: his running, a dash or a pull is no draw-cut (bout 226).
    float bodySpeed = 1.0e9f;
    bool handle = false;     // the right hand holds the hilt
    bool drawing = false;    // drawing, sliding out or drawn (not resting on the hilt)
    // Any blade in a hand (JinArms.h BladeInHand: the katana, the tanto, an enemy's weapon): the
    // draw-cut's blade (docs/NO-KATANA.md), not only the katana.
    bool bladeInHand = false;
};

// The pose job, each image (CameraProbe.cpp DriveDraw, after standoff::Drive): the kick, the
// focus's time, its end, the draw-cut and its dash target, the haptics and the log. While the
// game has Jin's arms (a finisher, the strike's own move, a climb) DriveDraw does not run: then
// PoseJinArms calls it with Hands{} (known false), so the focus stays fresh (its sound, its
// hits) and keeps its time; nothing of the hands counts then (bout 210: the focus went stale
// 0.2 s into each strike and its sound was popped).
void Drive(uintptr_t base, const Hands& hands);

// The pose job, before the draw by hand: Mushin began on the last image, so NativeDraw shows
// the thumb pushing the hilt up (the koiguchi). Once a focus.
bool TakeKickPush();
// The pad's thread, as L3 goes down: L3 is Mushin's kick now (not the test marker). Only with
// "kick l3" in mushin.txt (2026-12-18: the stance begins Mushin; L3 is the sprint's).
bool KickTakesL3();
// The XR thread, each input frame (HeadTracking.cpp, after Raiken's stance): Mushin's stance
// (MushinStance.h; the ranges, the scale and `active` are filled here). Logs its taking, each
// try that is not it (the places, for the owner's real pose), its letting go and its toggle.
// True while it is held (the gesture guard's Owner::Blade).
// `heldOff`: the pose is the stance but the gesture guard holds it off now (in.guarded).
bool UpdateStance(mushinstance::PoseInput in, bool* heldOff);
// The pose job (Drive): the stance was held its time since the last call (once; older than
// 0.5 s is dropped).
bool TakeStance();

// Any thread: the focus runs.
bool Active();
// Any thread: the focus that runs is Raiken's (Raiken.h: begun by the fists' stance; no
// draw-cut, no one-hit kill, the fists' flurry and its dashes, the electricity on Jin).
bool RaikenOn();
// Any thread: the strike's (and the focus's hits') damage, times the weapon's.
float Damage();
// Any thread: the strike dashes (the mod's pull); "nodash" in mushin.txt: the blade's own hit only.
bool DashOn();
// Any thread: one more tag for the strike's hit (mushin.txt "tag"), or 0.
uint64_t StrikeTag();
// Any thread: the strike may still come (the focus runs, nothing handed to the game yet).
bool StrikeArmed();
// Any thread: how the strike is made (mushin.txt "strike own|dive|x"; Mushin.h RouteStrike).
StrikeMove StrikeMoveNow();
// RealHit, as the strike is made (the mod's own, or handed to the game's move: `toGame`): the
// focus keeps time slowed until it is over.
void NoteStrike(uintptr_t target, bool toGame);
// RealHit's camera update: the enemy the pose job's draw-cut chose for the dash, once, or 0.
uintptr_t TakeDashTarget();
// RealHit's camera update, with the target just taken: the first dash stops this many cm short of
// him, with no hit (Mushin.h PlanDash, a group beyond `reach`), or 0: the strike as before.
float DashStopShort();
// Any thread: the strike's move is the game's dive (mushin.txt "strike dive"; the default since
// bout 220 is the mod's own hit, "strike own"); and the ability it asks (Mushin.h kDiveAsk, or
// "dive key <hex>").
bool DiveOn();
uint64_t DiveKey();
// RealHit, as the strike goes to the game on `target`: a strike meant to kill puts him on the
// focus's struck list, so the chain's next draw-cut never dashes to him again (Mushin.h
// StruckList).
void NoteStruck(uintptr_t target, bool kills);
// Any thread: how much slower than normal Jin's moves play now (Mushin.h MoveStretch): 1 out of
// the focus and while he keeps his real speed in it.
float MoveStretchNow();

// Any thread: his footing in the focus, mushin.txt's "grip", "turn", "stop" and "top"
// (MushinGrip.h; docs/MUSHIN.md "Footing and the hilt"). The move solve's hooks take the grip
// and the turn (MoveSolveGame.cpp).
mushingrip::Tuning MoveTuningNow();
// Any thread: NativeDraw's escape draw (both hands on the hilt 1 s, no pull) is on (mushin.txt
// "hilt escape"; off by default since 2026-12-07: a hand may rest on the hilt as long as the
// player likes, and only a pull draws).
bool HiltEscapeDraw();
// Any thread: mushin.txt's "speed" while the focus runs (MushinSpeed.h; RoomMove.cpp's move
// hook makes his ground run this times the sprint), else 1.
float SpeedNow();
// The move's hook (RoomMove.cpp), each of Jin's updates, after the stretch: `step` (cm, X and Y)
// is shortened in place by the quick stop and held to the top speed while `on` (Mushin's travel
// in the focus: on foot, out of pairs and the strike's dash). `stick` the left stick, 0 to 1
// (negative: not known); `footing`: the step is his walk/run's (the solve's walk and default
// moves, or every step when the solve is off). Logs "Mushin: move: ..." once a second.
void FootingStep(float step[2], float dt, float stick, bool on, bool footing);

// The game's thread (cutsceneskip::NoteImage), each image, after the focus slot was set:
// `focusScale` is what the slot holds for Mushin (1: no focus, or the standoff's). Jin gets the
// game's own time dilation of 1/scale (mushin.txt "jin"), so he keeps his real speed in the
// slowed world; taken away exactly when the focus ends (docs/MUSHIN.md "Jin at real speed").
void JinTime(float focusScale);

// Mushin's layers (MushinLayers.h, mushin_layers.txt, docs/MUSHIN.md "Layers"): which systems
// keep real time in the focus. Once at start (CameraProbe), after checking each site's bytes:
// the mid hooks on the systems' time steps. They do nothing outside Mushin's focus.
void InstallLayers(uintptr_t base);
// The control thread: whether mushin_layers.txt is there, and its text.
void SetLayers(bool exists, const std::string& text);
// Any thread: the table asks real time for this layer (mushinlayers::Layer).
bool LayerReal(int layer);
// The game's thread, each image (from JinTime): the layers' factors for the focus slot's
// `focusScale` (1: no focus of Mushin's), and the log as the focus begins and ends.
void LayersTime(float focusScale);

// Jin's travel in the focus (MushinLayers.h Travel; RoomMove.cpp's move hook). Any thread: his
// real-speed factor for the game's steps (1/scale with the jin layer real in Mushin's focus,
// else 1; 1 when stale).
float JinTravel();
// Any thread: the momentum now (1 to its cap; 1 when stale), for his steps and his dilation.
float JinMomentum();
// Any thread: the strike dash's clearance over the ground (cm; 0: the game's height).
float DashLift();
// The move's hook, each of Jin's updates: his travel this update `move` (cm X and Y, the
// game's step as made plus room scale's), the game's own step `game`, `dt` real s, `on`: the
// travel is made now, `used`: the multiplier it used, `velocity`: his own (the game's +0x200,
// cm/s), `target` and `factor`: the stretch's (MushinLayers.h TravelBlend), `held`: the step was
// held to his velocity's distance (TravelBudget). The momentum's ramp and the log.
void NoteJinMove(const float move[2], const float game[2], float dt, bool on, float used,
                 float velocity, float target, float factor, bool held);

// The effects' hook for each dash strike (Mushin's strike, and each strike of the standoff's
// dash chain), as it lands on `target`: every `lightning every`-th may call lightning on him
// (docs/MUSHIN.md "The effects"). `what` names it for the log. Any thread.
void NoteDashStrike(uintptr_t target, const char* what);
// Another skill's start (the charged punch's MAX, Charge.h): the focus's own effects without the
// focus, a long pulse in both hands and the gust of the world's wind along his gaze
// (mushin_wind.txt), `strength` 0 to 1. Any thread.
void SkillGust(float strength);

// Any thread: Jin's Resolve where mushin.txt's `resolve at` says it is (Kage-Kubi's cost too).
// False while it is not known (no `resolve at`) or cannot be read. Spend lowers it by `amount`.
bool ReadJinResolve(uintptr_t base, float* value);
bool SpendJinResolve(uintptr_t base, float amount);

// The game's time dilation per character (the one Jin's real speed in the focus uses), for any
// person: Kanashibari holds the bound still in time (KanashibariGame.cpp). The game's thread.
// Whether the game's code is the one known (checked once).
bool TimeDilationReady();
// Puts `factor` on `person`'s own time for `holdS` real s (it lapses by itself unless held again);
// the dilation's id, or -1.
int HoldTime(uintptr_t person, float factor, float holdS);
// Whether `id` is still on `person` (the game clears them all on a load).
bool TimeHeld(uintptr_t person, int id);
// Takes it away (an unknown id: nothing).
void ReleaseTime(int id);

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P4): the
// blend's wind and storm.
feature::Feature& TableRow();

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P3): Mushin's layers' install (MushinLayers.cpp).
feature::Feature& LayersRow();

}  // namespace tsv::mushin
