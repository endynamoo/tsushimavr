#pragma once

#include <cstdint>

#include "game/AutoMount.h"
#include "game/BowGrips.h"
#include "game/CalibrationPrompt.h"
#include "game/CameraMath.h"
#include "game/FistGate.h"
#include "game/MultiHold.h"
#include "game/Reins.h"
#include "game/TorsoGadgets.h"
#include "game/VrBow.h"
#include "xr/Haptics.h"
#include "xr/RideSteer.h"
#include "xr/SwordButtons.h"

namespace tsv::blade {
enum class Guard;
}

namespace tsv::xr {

// Starts a headless OpenXR session on a background thread and exposes the HMD
// orientation. Requires the game's D3D12 device/queue (probe::Device/Queue).
void Start();
// Every pulse goes through one policy (xr/Haptics.h, docs/HAPTICS.md): its category says
// whether and how strongly it is felt. Telegraphs never are.
//
// What the controllers do when the blade meets an attack (Clash.h): the right one, and with
// both hands on the hilt the left one too. `scale`: how heavy the attack was (1 a sword's
// cut). Only the grade is known here: ClashFelt is better.
void Clash(blade::Guard guard, bool twoHands, float scale = 1.0f);
// The same by what the block code knows: the worse the guard and the heavier the attack, the
// stronger and longer the shake (haptics::ImpactRing). Impact.
void ClashFelt(const haptics::GuardFeel& guard, const haptics::Attack& attack);
// Any thread (the game's damage function): the game's block damage of a hit on Jin that his
// guard stopped. A clash just begun, or the next one, is felt as heavy as it.
void NoteBlockDamage(float amount);
// Any thread: Jin took `amount` of damage, of `most` health. A short heavy thud in both hands.
void DamageTaken(float amount, float most);
// One pulse for the right hand, when its blade hits somebody, 0 to 1. Impact.
void HitPulse(float strength);
// A punch landed (Unarmed.h PunchFeel): one pulse in the hand that punched (0 left, 1 right),
// 0 to 1. Impact.
void PunchPulse(int hand, float strength);
// A hit landed: `share` of the target's health it took (below 0: not known), and whether it
// killed (a longer tail). Impact.
void HitLanded(float share, bool kill);
// One pulse in both hands, 0 to 1, for `ms`: a standoff's or the focus's cue. A Telegraph
// category is never felt.
void CuePulse(float strength, unsigned ms,
              haptics::Category category = haptics::Category::Interaction);
// A soft tick in the off (left) hand, 0 to 1, for `ms`: a whole pip of Resolve gained or spent
// (game/ResolveHud.h; the game's own pips are off the HUD with game_hud.txt health). Any thread.
// Interaction.
void OffHandTick(float strength, unsigned ms);
// A short tick for the right hand, 0 to 1: a tanto's take (Interaction), or the blade meeting
// something solid (sparks.txt; Contact).
void TickPulse(float strength, haptics::Category category = haptics::Category::Interaction);
// How strongly a hand's controller (0 left, 1 right) buzzes, 0 to 1. Asked for in each
// image: it stops by itself. Contact.
void TouchBuzz(int hand, float strength);
// haptics.txt (the camera update reads it once a second).
void SetHaptics(const haptics::Settings& settings);
void Stop();

bool Active();
float HeadYawDegrees();
float HeadPitchDegrees();
bool HandPose(int hand, float position[3], float orientation[4]);
// True while the player holds the grip (0 left, 1 right). False if that is old.
bool GripHeld(int hand);
// How far the player squeezes that grip (0 to 1) as the runtime reads it, before any menu or
// gate; -1 if that is old (over 200 ms). For auto calibration: a resting finger is not a grip.
float GripValue(int hand);
// PSVR2 Sense controllers (game/SenseControls.h, docs/PSVR2.md): the Sense fixes act (the
// controllers are taken to be Sense controllers and no_sense_fixes.txt is not there).
bool SenseFixes();
// The hand the katana's draw from its scabbard follows (handedness.txt; sense::Hand as an int).
int DrawHand();
// The controller's pointing ray (its aim pose's -Z) in its grip pose's axes: the runtime's
// fixed offset between the two (ForcePull.h PointingAxis). False before the aim pose is seen.
bool AimInGrip(int hand, float out[3]);
// True while the player pulls a hand's trigger past half (0 left, 1 right), the VR menu's
// aside. The blade wipe's pinch (BladeWipe.h). False if that is old.
bool TriggerHeld(int hand);
// The seal stance (game/HandSigns.h) forms or lasts, or ended under 0.3 s ago: no punches.
bool HandSignsMuteFists();
// The seal stance's finger shape for a hand (game/SignPose.h Shape, as an int): true while the
// stance lasts (or its clap forms, or that hand makes a one-hand or fist seal: the 12-18 character
// poses) with hand_signs.txt's poses. Any thread.
bool SignPose(int side, int* shape);
// The fist gate (game/FistGate.h, hand_to_hand.txt fist_gate). GripHeld is the grip for GRABS:
// false while the gate suppresses that hand's grip (a free fist, or an empty hand closing into
// a fist trigger-first). FistGripHeld is the player's own grip, for the fists.
bool FistGripHeld(int hand);
// The arm sprint (ArmSprint.h) drives his steps now, or did in the last 0.3 s: running arm
// swings, so no fist punches or lunges (PunchAssist.h).
bool ArmSprintDriving();
// The pose job, each image: the gate's settings (`on`: hand_to_hand.txt is on) and whether each
// hand holds nothing (no katana, tanto, scabbard, sheath, bow, taken gadget, rein, pull).
void SetFistGate(const handtohand::Settings& settings, bool on, const bool empty[2]);
struct FistStance {
    bool gate = false;    // the gate is on and its feed fresh
    bool stance = false;  // both hands free fists
    bool fist[2] = {};    // each hand a fist (with the slip's hysteresis)
    bool punch[2] = {};   // each hand a FREE fist (empty): it may punch
};
FistStance FistGateNow();
// True while the left grip holds the bow (BowGrips.h), whatever the trigger does.
bool BowGripHeld();
// The grip of that hand took a gadget (TorsoGadgets.h) and is still down: not the sword's.
bool GadgetHasGrip(int hand);
// The same for the left stick click.
bool LeftStickHeld();
// R3 down now or within 0.3 s (the jank mark is both sticks: not a Mushin kick).
bool RightStickHeld();
// The same for a thumb on the left stick, clicked or not.
bool LeftStickTouched();
// The left thumb's capacitive sensors, as the pad last read them (the standoff's start,
// ThumbRest.h RestBeat): the thumb rest's touch and the stick's touch, each -1 when the
// controller has no such sensor (or nothing fresh was read), else 0 or 1; and how far the
// left stick is pushed, 0 to 1. Returns false when the reading is old (all -1 then).
bool LeftThumbSensors(int* rest, int* stickTouch, float* stick);
// The left thumb by thumb sense (game/ThumbSense.h, thumb_rest.txt): `down` -1 not known, 0 or
// 1 (DownOf), and whether it is read on the stick (the controller has no thumb rest). Returns
// false when the reading is old (-1 then).
bool LeftThumbSense(int* down, bool* onStick);
// The left stick's push up, -1 to 1 (0 when the reading is old): the standoff's kick.
float LeftStickUp();
// True for 6 s after the player presses D-pad right, the game's way to put a weapon away.
bool StowAsked();
// GetTickCount64 when START or Y was last pressed, or 0.
uint64_t StartPressTick();
uint64_t YPressTick();
// True while the player holds the left trigger (the bow), or the left grip holds the bow
// (BowGrips.h). False if that is old.
bool LeftTriggerHeld();
// VR archery (vr_bow.txt, game/VrBow.h): its settings, from the settings loop.
void SetBow(const vrbow::Config& config);
vrbow::Config BowConfig();
// What the hands do with the bow, and when that was decided (GetTickCount64, 0 never).
vrbow::DrawOutput BowDraw(uint64_t* tick);
// The bow with the grips (bow_grips.txt, game/BowGrips.h): its settings, from the settings
// loop, and how far the hands are from the bow on Jin's back and from his quiver, from the
// pose. Those count for 0.2 s.
void SetBowGrips(const bowgrips::Config& config);
bowgrips::Config BowGripConfig();
void SetBowReach(const bowgrips::Reaches& reach);
// The game launched one of Jin's arrows (the launch hook, any thread), and whether that hook
// is in: a launch while the mod still draws is the game's own shot (bowgrips::kGameHoldMs).
void NoteBowLaunch();
void SetBowLaunchWatched(bool watched);
// Gadgets taken from places on Jin's body (torso_gadgets.txt, game/TorsoGadgets.h): their
// settings, from the settings loop, and how far each hand is from each place, from the pose
// (they count for 0.2 s).
void SetGadgets(const torsogadgets::Config& config);
torsogadgets::Config GadgetConfig();
void SetGadgetReach(const torsogadgets::Reaches& reach);
// The last press made for a gadget (a heal, or RB for a throw): when (GetTickCount64, 0
// never) and for what.
uint64_t GadgetPress(torsogadgets::Item* item);
// The last throw of a gadget, for its launch: when RB went down for it (GetTickCount64, 0
// never), what was thrown, its quick-fire tool, and the hand's line in the room (OpenXR
// stage, a unit vector) and speed (m/s) at the let-go.
struct GadgetThrow {
    uint64_t tick = 0;
    torsogadgets::Item item = torsogadgets::Item::None;
    int ammo = -1;
    float dir[3] = {};
    float speed = 0.0f;
};
GadgetThrow LastGadgetThrow();
// What that hand holds (TorsoGadgets.h), for the marker drawn on it.
torsogadgets::Item GadgetHeld(int hand);
// multi_hold.txt (game/MultiHold.h): how many kunai or arrows that hand holds together (0 none,
// 1 one as before), and which. Any thread.
int MultiHeld(int hand, multihold::Kind* kind);
// The map scroll (map_scroll.txt, game/MapScroll.h): its mode, from the settings loop; how far
// the left grip is from the scroll on the right forearm and from the nearest gadget (cm, -1
// not known), from the pose (they count for 0.2 s); and whether the left hand holds it now.
void SetMapScrollMode(int mode);
int MapScrollMode();
int MapScrollSide();  // the hand that takes it: 0 left, 1 right (MapScroll.h TakingHand)
void SetMapScrollReach(float scrollCm, float gadgetCm);
bool MapScrollHeld();
// The focus grip (map_scroll.txt focus_grip and focus_end, game/FocusGrip.h): its words from the
// settings loop (`end` a mapscroll::FocusEnd); the hand that holds the game's focus now (0 left,
// 1 right, -1 none). Any thread.
void SetFocusGrip(bool on, int end);
int FocusGripHand();
// The game's map (MapScroll.h MapOpener): START, then LB to the game menu's Map tab until the
// map's screen is up. `who` names the asker in the log (a string literal). Any thread; the input
// thread presses.
void AskGameMap(const char* who);
// The way to the map walks the game menu's tabs now (the inventory leaves the Gear tab alone).
bool MapOpening();
// The right stick that turns the game camera to the bow's line, while it is drawn. It counts
// for 0.15 s, and never while the player pushes the right stick.
void SetBowSteer(float x, float y);
// What the sword does to the buttons (see SwordButtons.h). It counts for 0.2 s, so the
// buttons go back to normal if these stop.
void SetSword(const SwordState& sword);
bool HeadPose(float position[3], float orientation[4]);
// The war horn (game/ChallengeOverhaul.h) and the gesture guard (game/GestureGuard.h), any thread:
// the hands holding the horn to the lips now (kLeft | kRight; noted each pose image, forgotten
// 300 ms after the last), the guard's owner holding the horn off (a gestureguard::Owner as int;
// Owner::Count none), and a hand's thumb on its rest or stick (1, 0 off, -1 not known), both as
// of the last input frame.
void NoteHornHands(uint8_t hands);
int HornHeldOffBy();
int HornThumbDown(int side);
bool HeadPositionOffset(float offset[3]);

// One coherent head sample (the point between the eyes). Unlike HeadPose, its
// position and orientation always come from the same XR frame.
bool LatestHead(cameramath::HeadSample* out);

// True while the session has focus, so gameplay may be rendered from the head.
// The camera hook decides per image whether the gameplay camera is in control.
bool ImmersiveWanted();

// The floating UI (FloatingUi.h, docs/FLOATING-UI.md): on unless no_floating_ui.txt is in the
// game folder (looked at once a second on the XR thread). Any thread.
bool FloatingUiOn();

// Player-requested recenter (hold the right stick click). The camera recenters
// when the count changes.
void RequestRecenter();
uint64_t RecenterCount();

// True while the player is turning with the right stick, and for a moment after
// so the game camera's easing still counts as part of that turn. With snap turn
// (turn_mode.txt), also for 0.25 s after each snap.
bool PlayerTurning();

// Only the smooth turn: the right stick sent to the game, whose camera turns with it. The
// view's heading follows the game camera's turns only then (CameraMath.h ViewHeading).
bool SmoothTurning();
// The right stick's push of a smooth turn now, right positive; 0 when it is let go. Any thread.
float TurnPush();

// Snap turn (turn_mode.txt, Comfort.h): the turns of the view asked for since the last call,
// in radians about the game's +Z (a snap to the right is negative); 0 if none. For the camera
// hook, which adds it to the view's heading (ViewHeading::Turn).
float TakeSnapTurn();

// The view's heading was snapped by the mod itself (MoveFollow.h: it follows Jin's turn in a kill
// move): the quick fade of a snap (Comfort.h SnapFade) is drawn from now, whatever turn_mode.txt
// says. Any thread.
void NoteViewSnap();
// The vignette's pipeline is made for that fade from now (a follow began: its first snap's fade
// must not wait for the pipeline). Any thread.
void WantViewSnapFade();

// True while the player pushes the left stick, and for a second after B (dodge).
bool PlayerMoving();

// True while the player pushes the left stick.
bool PlayerPushing();

// Where the left stick points, in radians counter-clockwise from forward in the view.
// False when PlayerPushing() is.
bool PushAngle(float* angle);

// Whether Jin rides, and how fast the game's own horse goes (cm/s), not him: he
// moves with the drawn one. For pulling back on the horse. It counts
// for 0.2 s, so the stick goes back to normal if these stop.
void SetRide(bool riding, float speed);

// The drawn horse's world heading and the view's (radians), for steering with the left
// stick alone (RideSteer.h); NAN when not riding. It counts for 0.2 s. `byStick` false
// steers by the view, as the game does (horse_gaze_steer.txt).
void SetRideSteer(float horse, float view, bool byStick);

// Where the hands are on the horse, from the pose, for the reins (reins.txt, Reins.h). It
// counts for 0.3 s.
void SetReinPose(const reins::Pose& pose);

// Where Jin's feet are from his horse's saddle and how fast both move, for getting on by
// walking or jumping to it (auto_mount.txt, AutoMount.h). It counts for 0.3 s.
void SetAutoMountSeen(const automount::Seen& seen);

// True while that grip (0 left, 1 right) holds the reins, for his hand on them
// (ReinAnchor.h). False if that is old.
bool ReinHeld(int hand);

// How the left stick holds and turns the horse's heading (ride_steer.txt, RideSteer.h).
void SetSteerTuning(const SteerTuning& tuning);

// The world heading the left stick holds the horse to (radians). False while it does not
// hold one: not riding, a small push, backing up, or steering from the horse.
bool RideHeading(float* aim);

// Pulling back on the horse: 0 no, 1 stopping it first, 2 the slow walk.
int HorsePull();

// True for 1.5 s after B (dodge, and roll when pressed twice).
bool PlayerDodged();

// Half the headset's current eye distance in metres; 0 before the first frame.
float HalfIpdMetres();

// One eye's tangents from the runtime (left, right, up, down; left and down negative). False
// before the first frame. For native stereo's probe (game/SyncStereo.h).
bool EyeTangents(int eye, float tan[4]);

// Headset frames that showed a game image from the head, and of those the ones that showed a
// matched stereo pair (both counted since start). For native stereo's health (SyncStereo.h).
void ShownCounts(uint64_t* frames, uint64_t* pairs);

// Half-angle tangents that cover both eyes' frusta. False before the first frame.
bool HeadsetTangents(float* tanH, float* tanV);

// GetTickCount64() of the last valid sample for staleness gating (50 ms is the
// proxy body's threshold). Zero means the pose has never been valid.
uint64_t HeadPoseTickMs();
uint64_t HandPoseTickMs(int hand);
bool CutsceneDetected();
// A cutscene's view went into Jin's eyes (docs/CUTSCENE-POV.md): a short fade from black
// over the view (the comfort vignette's pass, made the first time this is called).
void NoteCutsceneEyes();

// Monotonic counter: increments when the XR session gains focus. Consumers
// (proxy input/pose) reset transient state on a change — recentering or a
// desktop round-trip invalidates the tracking origin and any cached registration.
uint64_t SessionEpoch();

// AER stereoscopy: the game renders one eye per frame, alternating. The camera
// hook offsets the camera by CurrentEye(), and the Present callback copies the
// frame into that eye's texture.
bool StereoEnabled();
int CurrentEye();
float StereoToeDegrees();
float StereoHalfIpd();
void SetStereoToe(float degrees);
void SetStereoHalfIpd(float centimetres);

// Auto calibration (docs/AUTO-CALIBRATION.md, game/AutoCalibrate.h).
// The reach scale (reach.txt): HandPose gives each controller moved toward or away from the
// head by it. 1 is the controllers as they are.
void SetReachScale(float scale);
float ReachScale();
// A controller's grip position as tracked, before the reach scale (LOCAL space, metres).
bool RawHandPose(int hand, float position[3]);
// The LOCAL origin's height above the floor (STAGE space), metres; NaN if not known.
float FloorHeightMetres();
// One buzz in both controllers, 0 to 1, for `durationNs`.
void CueHands(float strength, uint64_t durationNs);
// The calibration prompt (game/CalibrationPrompt.h): whether the headset shows the game in
// play (from Jin's eyes, not a menu or a load, with the prompt's pipeline already tried), the
// last B press (GetTickCount64, 0 none), and what to draw (kept for 500 ms; send it again).
bool GameInPlay();
uint64_t BPressTick();
void SetCalibrationPrompt(const prompt::View& view, const prompt::Panel& panel);

}  // namespace tsv::xr
