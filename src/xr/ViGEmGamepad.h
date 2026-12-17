#pragma once

#include "feature/PadPressArbiter.h"

namespace tsv::input {

// Who presses (feature/PadPressArbiter.h): the mod's one-shot presses below name their part, so
// two parts pressing in the same window are logged (an observer: no press is held back).
using PressWho = feature::padpress::Who;

struct GamepadState {
    bool a = false;
    bool b = false;
    bool x = false;
    bool y = false;
    bool start = false;
    bool back = false;
    bool leftShoulder = false;
    bool rightShoulder = false;
    bool leftThumb = false;
    bool rightThumb = false;
    bool dpadUp = false;
    bool dpadDown = false;
    bool dpadLeft = false;
    bool dpadRight = false;
    float leftTrigger = 0.0f;
    float rightTrigger = 0.0f;
    float leftStickX = 0.0f;
    float leftStickY = 0.0f;
    float rightStickX = 0.0f;
    float rightStickY = 0.0f;
};

bool Start();
void Stop();
void Update(const GamepadState& state);
// Which step of the mod put LT and LB down on the next Update's pad (null when up): the log
// names them once a second while either is down (bout 167).
void NoteSources(const char* lt, const char* lb);

// Presses A or B for the player, long enough for the game to see it.
void PressA(PressWho who = PressWho::Unknown);
void PressB(PressWho who = PressWho::Unknown);
// Presses START (the menu button) for the player, 120 ms: the pause menu, where the game
// offers its own cutscene skip (skip_candidate.txt, docs/CUTSCENE-SKIP.md).
void PressStart(PressWho who = PressWho::Unknown);
// Presses BACK (the pad's touch pad's press, raw bit 18) for the player, 120 ms: in play the
// game's Focus, the focused hearing, NOT the map (MapScroll.h "The game's map"); the focus grip's
// tap (FocusGrip.h).
void PressBack(PressWho who = PressWho::Unknown);
// Holds X (the game's attack) for `ms`: a finisher (RealHit.h).
void PressAttack(unsigned ms, PressWho who = PressWho::Unknown);
// Lets go of X now (a held X whose move the mod refused).
void ReleaseAttack();
// LB forced up for `letGoMs` (the player's and the mod's), and X held for `ms` from `gapMs`
// on: the game's finisher from a guard.
void LetGoOfLbThenPressAttack(unsigned gapMs, unsigned ms, unsigned letGoMs, PressWho who = PressWho::Unknown);
// When LB or B last went down on the pad, for the game (GetTickCount64), or 0.
unsigned long long LastGuardPress();
// When D-pad down (the heal, which spends Resolve) last went down on the pad, or 0.
unsigned long long LastDpadDownPress();
// When a button that may stand Jin up from his crouch (A, B, X, Y, LB, RB, L3, LT, RT) was
// last down for the game, the player's or the mod's (GetTickCount64), or 0. The crouch's decision
// (game/Crouch.h) does not put back a crouch one of them ended: the player's choice.
unsigned long long LastStandButton();
// When B (the game's crouch toggle out of a fight) last went down for the game, the player's or
// the mod's (GetTickCount64), or 0. A crouch read just after it is the player's own toggle
// (game/Crouch.h); one with no B is never acted on (bout 218: a sprint's dip is no crouch).
unsigned long long LastCrouchButton();
// no_katana.txt (game/JinArms.h MayPassBlockToGame): LB never reaches the game, the player's or
// the mod's: the game's block draws its katana, which Jin does not own.
void SetNoGameBlock(bool on);
bool NoGameBlock();
// Whether that press was B (a dodge), not LB.
bool LastGuardWasDodge();
// Whether LB is down for the game now: the player's, or a hold of the mod's (also one asked
// for and not sent yet, and the mod's hold of a guard it asked by key, game/DirectBlock.h).
// The game's X does nothing then (GameMove.h GuardStopsX).
bool LeftShoulderDown();
// When LB last went up on the pad (GetTickCount64), or 0.
unsigned long long LastLeftShoulderUp();
// Holds LB for `ms` from now, or longer if it was already held longer: a shorter hold
// never cuts a longer one short (PadHold.h). For the game's own block and parry, when the
// real blade meets an attack (BlockHit.h).
void HoldLeftShoulder(unsigned ms, PressWho who = PressWho::Unknown);
// Lets go of LB for `gapMs` (whatever the grip does), then holds it for `ms`, or, with
// `keepLonger`, for as long as it was already to be held if that is longer (a block that
// becomes a soft parry goes on being a block after the new press).
void ReleaseThenHoldLeftShoulder(unsigned gapMs, unsigned ms, bool keepLonger = false,
                                 PressWho who = PressWho::Unknown);
// How much longer the mod itself holds LB (ms), or a guard it asked by key (DirectBlock.h), 0 if
// it does not.
unsigned long long LeftShoulderHoldLeft();
// Lets go of the mod's LB now, and keeps LB up for `ms` (the player's own too): Jin is downed or
// dead (game/JinDown.h), so no guard of his may be up.
void LetGoOfLeftShoulder(unsigned ms);
// A guard asked of the game by key in place of an LB press (DirectBlock.h): noted as the LB
// press would have been (LastGuardPress, LastGuardWasDodge).
void NoteDirectGuard();
// A standoff's Y (StandoffInput.h): held for `ms` from now, renewed each image while the
// player is ready, so that Y never stays down if the standoff code stops calling.
void HoldY(unsigned ms, PressWho who = PressWho::Unknown);
// Lets go of the mod's Y now, and keeps Y up for `ms` (the player's own too): the release.
void ReleaseY(unsigned ms);
// Holds D-pad up for `ms`: the game's standoff start, from the thumb push (Standoff.h).
void PressDpadUp(unsigned ms, PressWho who = PressWho::Unknown);
// Holds D-pad down for `ms`: the title menu's skip past a removed row (main_menu.txt).
void PressDpadDown(unsigned ms, PressWho who = PressWho::Unknown);
// Pushes the left stick to (x, y) for `ms`, over the player's: the title menu's skip when its
// D-pad press did not move the cursor (MainMenu.h SkipMachine).
void PushLeftStick(float x, float y, unsigned ms);
// When the player's own left stick (past 0.2) or D-pad was last pushed on the pad
// (GetTickCount64), or 0: the title menu presses only once they are let go (bout 193).
unsigned long long LastPlayerNav();
// Keeps A up for the game for `ms`; an A pressed in that time stays up until it is let go:
// the title menu's cursor is on a removed row (main_menu.txt).
void HoldBackA(unsigned ms);
// The player's own new pushes of a way on the pad (the left stick past 0.5 along its main
// axis, or the D-pad), each the time (GetTickCount64) of the latest, 0 none: 0 up, 1 down,
// 2 left, 3 right. The title menu's corner (MainMenu.h CornerMachine).
unsigned long long LastPlayerPush(int way);
// When the player's own A last went down (GetTickCount64), 0 never: Options opened.
unsigned long long LastPlayerA();
// Keeps the player's own left stick and D-pad from the game for `ms`: Left and Right only
// (`all` false; a stick pushed mostly sideways is kept whole), or every way. A push down in
// that time stays from the game until it is let go. The mod's own presses still go through.
// The title menu: the mod moves the cursor to Options and back (MainMenu.h CornerMachine).
void HoldBackNav(unsigned ms, bool all);
// Holds D-pad right for `ms`: the game's own put-away of the sword, whose animation starts
// with the flick after a fight (blade_wipe.txt, BladeWipe.h). Not the player's own D-pad right
// (xr::StowAsked), so the mod draws the sword again if the game puts it away.
void PressDpadRight(unsigned ms, PressWho who = PressWho::Unknown);
// The game's sheathe gesture on the Xbox pad: D-pad right held for `holdMs` (the gesture
// menu), the right stick pushed right from `stickFromMs` until then (sheathe). After a fight
// the put-away starts with the blood flick (blade_wipe.txt `gesture`, BladeWipe.h).
void SheatheGesture(unsigned holdMs, unsigned stickFromMs);
// Holds RT fully for `ms`: the tanto's assassination, if tanto.txt says `button rt` (Tanto.h).
void PressRightTrigger(unsigned ms, PressWho who = PressWho::Unknown);
void PulseAttack();
void FocusGame();
// A real controller edge (OpenXR) this update: when the game's window is not the foreground one,
// it is brought to the front (vr_input.txt focus_on_input; at most once per 2 s), logged with
// the window that had the focus. `what`: the edge, for the line.
void FocusOnInput(bool edge, const char* what);
// The mod presses the game's buttons (VR): through the virtual pad (ViGEm), or straight into
// the game's own pad object (vr_input.txt `direct`, or no ViGEmBus: game/PadInjectGame.h).
bool Active();
// The crouch's press (game/Crouch.h, asked by its decision): the game's crouch, toggled. Through
// the game's own pad object (its crouch btnk mapped to its bit, B in every pad preset), never the
// virtual pad; only if that was not found at start, a B press on the virtual pad (logged). Not
// counted as the player's button (LastCrouchButton, LastStandButton).
void ToggleCrouch(const char* to);

}  // namespace tsv::input
