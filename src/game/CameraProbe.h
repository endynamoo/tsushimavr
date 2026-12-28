#pragma once

#include <cstdint>
#include <string>

#include "game/MultiHold.h"
#include "render/FrameCapture.h"

namespace tsv::autocal {
struct JinBody;
struct Chase;
}  // namespace tsv::autocal

namespace tsv::camera {

struct Snapshot {
    float right[3];
    float up[3];
    float forward[3];
    float position[3];
    uint64_t tickMs;  // GetTickCount64 at the pose-path/builder write
    bool valid;
};

// Eye pose for the body anchor, taken at View::SetPose (module+0x8072C0). The
// basis is level and follows the game camera's heading; the position includes the
// first-person offset and, in VR, the head offset. This is the pose path the body anchor uses,
// not the palette render camera. Translation is row 3 of a row-vector matrix in
// game centimetres; the basis is the three stored triples (rows). viewSign is
// dot(cross(up, right), view): +1 means the third triple is view-forward, -1
// means it is view-backward, so a caller can rebuild the proper frame without
// guessing. Safe to call from another thread.
struct EyePose {
    float right[3];
    float up[3];
    float view[3];
    float position[3];
    float viewSign;
    uint64_t tickMs;
    bool valid;
};

// Hooks the transform-batch builder that writes the camera palette
// (module+0xEF1D90 entry, module+0xB2E6AC return on build v1053.9.0623.1807).
// Logs candidate palette bases and applies a live yaw offset to a chosen base.
void Start(const std::wstring& moduleDir);
void Stop();

// The camera used for the image presented as frame `presentFrame`
// (probe::FrameIndex() inside the Present callback). tanH/tanV are those of the
// game's 3D view; see cameramath::ImageTangents for the whole image.
capture::RenderedView RenderedViewFor(uint64_t presentFrame);

// An L3 mark while riding (debug/DebugTools.cpp): the foliage probe logs at once, with the
// ramps and the view's pace (FoliageLayers.h, docs/FOLIAGE-LOD.md).
void FoliageMark();

// Jin's skeleton as last posed: its joint count (655: the grown Jin; young Jin's in the training
// flashback has 634, HeroRig.h) and when (GetTickCount64), or 0 when never seen. Any thread.
uint32_t HeroJoints(uint64_t* tick);

// How old (ms) a sample stamped at one of Jin's poses may be and still be this image's: 100 ms,
// longer while the game's ticks are slow (game/PoseFresh.h; the camera left his neck at 9 fps
// after a death, bout 356). Any thread.
uint64_t PoseFreshMs();

// The eye of the last camera update in matched pairs (stereo_on.txt): 0 left, 1 right, -1 one
// image (the middle view). For native stereo's probe (game/SyncStereo.h).
int RenderedEye();

// Native stereo's second render (game/SyncStereo.h, eyes=1): records the pair's right eye for
// the image it is about to draw, from the left eye the camera hook posed this tick. False when
// this tick's view was not a pair's left eye (the second render then draws the same camera).
bool RecordSecondEye();
// True when this tick's view was a pair's left eye and its right eye is not recorded yet
// (RecordSecondEye would record it). Changes nothing.
bool SecondEyeWaiting();
// How many times the camera hook has posed the main view (it counts every pose it finished,
// in VR or not). Unchanged over a tick: the game did not pose its camera through the hook (a
// menu, the pause screen), so that tick has no pair. Any thread.
uint64_t MainPoses();
// ns-pairs-drop: the main view's SetPoses the hook left unposed, by why (syncstereo::Unposed):
// the game's menu camera, another scripted camera, the gameplay camera unreadable, a warp.
// Any thread.
void MainSkips(uint64_t* menu, uint64_t* cutscene, uint64_t* unreadable, uint64_t* warp);


// Latest camera palette basis/position written by the game. Safe to call from
// another thread; returns false until the first camera-like write.
bool GetSnapshot(Snapshot* out);

// Latest final eye pose from the pose path. Returns false until the first pose
// copy (or while the seqlock write is in progress).
bool GetEyePose(EyePose* out);

// The game's quick-fire tool, the one RB throws (TorsoGadgets.h QuickFireAmmo: 18 the kunai,
// 19 the smoke bomb, 20 the sticky bomb). `want` 0 to 30 makes it Jin's saved choice, which
// the game makes his tool on its next frame if he has it; -1 only reads. Returns Jin's tool
// now, or -2 if it cannot be read (not in the game, or another build).
int QuickFireTool(int want);

// infinite_arrows.txt "all": a gadget taken from Jin's body with none left gets one, so RB can
// throw it (bout 104: the kunai count was 0, and the game never took the tool). Written in
// Jin's own bank, the one the game's setter picks (InfiniteArrows.h CountAt), and only when
// it reads 0. `item`: TorsoGadgets.h Item.
bool TopUpGadget(int item);
// Kage-Kubi's smoke (KageKubi.h, `smoke cost 0`): Jin's smoke bombs (-1 not readable), and one
// given when he has none, so that RB throws it (the throw spends that one). Any thread.
// The tanto in its sheath on Jin's belt, his to draw, seen in the last 200 ms (Kage-Kubi's tap,
// R3Tap.h: from the hip it is snatched into the right hand in the blink).
bool TantoAtHip();
int SmokeBombCount();
bool GiveSmokeBomb();
// A weapon in either of Jin's hands now (the katana, the tanto, a pulled weapon), from the
// fingers' last pose; false when not known. Any thread (the seal stance, game/HandSigns.h).
bool WeaponInHand();
// Hand `side` (0 left, 1 right) holds nothing now (no weapon, scabbard, gadget, pull, rein), from
// the fingers' last pose; false when not known. Any thread (the one-hand seal, OneHandSeal.h).
bool HandFree(int side);
// A grip of hand `side` closing now would take something, as of the last pose: a force pull's claim on a
// loose thing (ForcePull.h), the tanto or its sheath. Any thread (the hand commands to the followers,
// FollowerCommands.h, leave such a grip alone).
bool GripClaimed(int side);
// Mushin's stance (MushinStance.h), any thread, from the same pose: hand `side` holds a melee
// weapon as its real grip (the katana, the tanto, an enemy's weapon; never the scabbard, a gadget
// or a pull on its way), or is the second grip on one's handle (two hands, TwoHand.h).
bool HandHoldsWeapon(int side);
bool HandOnSecondGrip(int side);
// The koiguchi (Koiguchi.h): the thumb holds the katana's hilt up out of the scabbard now (within
// 150 ms). Any thread (Ki's in-combat boost, KiGame.cpp).
bool KoiguchiUp();
// Ikazuchi's aim (game/IkazuchiGame.cpp), any thread: the view's place and forward in the world
// (cm; a unit vector), the room's heading in the game (radians about +Z: TorsoGadgets.h
// RoomToGame's `turn`), and each hand's grip in the world: as the gadgets last placed it (within
// 300 ms: `placed`), else the view's place plus the controller's offset from the headset turned
// into the game. False when the camera update has not framed the onryo within 500 ms.
struct AimFrame {
    float eye[3] = {};
    float forward[3] = {1.0f, 0.0f, 0.0f};
    float turn = 0.0f;
    bool hand[2] = {};    // known
    bool placed[2] = {};  // from the gadgets' measure (else from the view)
    float at[2][3] = {};
};
bool AimFrameNow(AimFrame* out);
// `smoke cost 1` with the smoke bomb made at a point (SmokeAtPoint.h: the game spends none):
// one of Jin's taken by the mod, when he has one; `left` the count after. Written straight to
// his count, so the HUD's counter may show the old count until its next change. Any thread.
bool SpendSmokeBomb(int* left);

// How many of a gadget Jin has now (`item`: TorsoGadgets.h Item; the kunai, the sticky and
// the smoke bomb are counted), read live from the inventory every call. -1: not counted, not
// readable on this build, or infinite_arrows.txt "all" with none left (still shown). 0: none
// left, so it is neither drawn nor taken (TorsoGadgets.h OnHim).
int GadgetCount(int item);

// Jin's saved quick-fire choice as it is (the tool the game makes his and RB throws), or -2
// if it cannot be read. `want` 0 to 30 then writes it over; -1 only reads.
int QuickFireChoice(int want);

// The RB press (xr::GadgetThrow::tick) whose thrown tool's launch was last found in the
// game's launch hook (and turned along the hand), 0 none yet.
uint64_t GadgetLaunchFound();

// A torso gadget let go fast enough to throw (TorsoGadgets.h HandOutput::direct): made at the
// hand on the game's next frame and launched along it (SmokeAtPointGame.h Throw), its count
// spent the game's way. The owner, 2026-12-06: "release/trigger when you let go of the grip
// button".
struct GadgetRelease {
    int item = -1;        // TorsoGadgets.h Item
    int side = 1;         // the hand that let go
    int ammo = -1;        // its quick-fire ammo (18 the kunai, 19 the smoke, 20 the sticky bomb)
    float dir[3] = {};    // the hand's line in the room (OpenXR stage, a unit vector)
    float speed = 0.0f;   // the hand's m/s
    int64_t qpc = 0;      // QueryPerformanceCounter when the grip opened
    uint64_t tick = 0;    // GetTickCount64 then
    bool drop = false;    // a kunai let go without a throw: it falls to the ground below the
                          // hand (KunaiArc.h), its count spent
    bool tracked = true;  // the hand was tracked at the let-go (else its last tracked speed)
    // multi_hold.txt (MultiHold.h): one of a volley of kunai let go together, `index` of `count`
    // (its line already fanned by the input thread); the kunai of one volley each take their own
    // enemy where there are enough. 0: a kunai on its own.
    uint32_t volley = 0;
    int index = 0;
    int count = 1;
};
// Whether a throw can be made at the hand now (the game's code found and never faulted).
bool DirectThrowReady();
// The input thread: queues a let-go for the game's next frame (at most 8 waiting).
void ReleaseGadget(const GadgetRelease& release);
// The input thread: a let-go the game made nothing for, to throw the old way; false: none.
bool TakeGadgetFallback(GadgetRelease* out);

// The onryō's arts (game/OnibiGame.h, TsukumoGame.h): hand `side`'s grip in the world as last
// placed (cm, the game's space; MeasureGadgets, the place a thrown gadget is made at), and the
// room's turn into the game's space (radians about +Z, as TorsoGadgets.h RoomToGame takes it).
// False when older than `freshMs`. Any thread.
bool HandGripWorld(int side, float at[3], uint64_t freshMs = 200);
bool RoomTurn(float* turn, uint64_t freshMs = 500);

// multi_hold.txt (game/MultiHold.h): its settings, read live by the settings loop. Any thread.
multihold::Config MultiHoldConfig();
// How many of `kind` the player has to hold (the kunai's count, or the arrows of the kind the
// bow is set to), -1 not known or not used up (infinite_arrows.txt covers it). Any thread.
int HoldStock(multihold::Kind kind);
// cm from hand `side`'s grip to the kunai on the left forearm as last measured (before the grab
// system's selection), -1 not known or not measured in the last 0.2 s. Any thread.
float KunaiSourceCm(int side);
// The input thread, as the nocked arrow is loosed holding `count` arrows (2 to 4): the game's
// own shot is fanned and `count - 1` more are made beside it (OnArrowLaunch, then the game's
// next frame), `fanDeg` apart. It waits 1.5 s for the game's launch.
void RequestMultiNock(int count, float fanDeg);

// For auto calibration (AutoCalibrate.h): Jin's T-pose shape, from his posed shoulders when
// they are fresh (else the estimate), and the game's chase camera from his head in the
// newest image. False if Jin was not read in the last 200 ms (`chase` is then unchanged).
bool CalibrationJin(autocal::JinBody* jin, autocal::Chase* chase);

}  // namespace tsv::camera
