#pragma once

#include <cstdint>
#include <string>

// The seamless boot's game side (seamless_boot.txt, a dev switch, off with no file in S1; the
// stages in SeamlessBoot.h, the design in captures/SEAMLESS-BOOT-RESEARCH-2026-12-07.md). At the
// first read of the switch the newest save is looked for (mainmenu's scan): with one, the headset
// holds black through the title and the loading screen, the title's Continue queues the load,
// and the black lifts over a fade once Jin's eyes are in the headset. Without one, the black
// lifts onto the title. Flat play is not changed (the headset side does it all).
namespace tsv::feature {
class Feature;
}

namespace tsv::seamless {

// The feature table's row for the XR thread (src/feature/Features.cpp, docs/FEATURE-BASE.md
// P6): XrTick each XR frame, its black and HUD handed back to the hub.
feature::Feature& XrRow();

// seamless_boot.txt in `dir`: read once a launch (the hold is decided at the start). Control
// thread.
void ReadSwitch(const std::wstring& dir);

// The switch is on this launch (the black and the load are the seamless boot's).
bool On();

// The title menu's layout hook (mainmenu), on the title: a row laid out, Continue or not.
void NoteTitleRow(bool isContinue);

// The game's thread (mainmenu's NoteImage): whether the load is due now, once. The caller then
// queues it and says how it went (NoteLoad).
bool TakeLoad();
void NoteLoad(bool queued, const char* how);

// The early load (the boot's end, mainmenu's hook on the title's warp; game thread). WantEarly:
// the load may replace the title's warp now (once). NoteEarly: it was queued, or why not.
// NoteEarlyWarp: its warp is up, the boot ends with no title. NoteEarlyFallback: no warp came,
// the title's warp runs after all. EarlyFailed: that happened this launch.
bool WantEarly();
void NoteEarly(bool queued, const char* how);
void NoteEarlyWarp(int warps);
void NoteEarlyFallback(const char* why);
bool EarlyFailed();

// Every image of the main view (CameraProbe's SetPose): Jin's eyes, a scripted camera that is
// not the menu's, or the menu's. Game thread.
void NoteImage(bool player, bool cutscene, bool menu);

// The headset's thread, each frame before the image is drawn: the stages ticked. `projection`:
// the headset shows the game from the head; `bDown`: the right controller's B; `canFade`: the
// vignette pass is ready (else the black lifts with a cut).
struct Frame {
    bool cover = false;  // the black quad instead of the game's image
    bool hud = true;     // the HUD's quads may be sent
};
Frame XrTick(bool projection, bool bDown, bool canFade);

// The arrival (S2, SeamlessBoot.h "arrival"): the game's thread, each image from Jin's eyes,
// with Jin (0 if not known) and whether he is on foot. Starts the arrival's move when it is due
// (ready, the black still on), follows it while it plays, and writes the probe's table.
void GameTick(uintptr_t jin, bool onFoot);

// The arrival's move is playing on Jin (any thread): the game has his body.
bool ArrivalPlaying();

// The VR main menu's picks (game/VrMainMenuGame.cpp, the game's thread). MenuLoad: the game's
// load was queued (Continue, Load, New game); the realm holds through the load, until Jin, the
// game's own camera after it (a cutscene: SeamlessBoot.h kMenuWorldMs), or 60 s. MenuResume: the boot's
// own load goes on (Continue over the auto load). MenuLift: the realm lifts onto what the game
// shows (Settings; a static `why`). BootLoadQueued: the boot (or a pick) queued a load already.
void MenuLoad(const char* how);
void MenuResume(const char* why);
void MenuLift(const char* why);
bool BootLoadQueued();

// The auto load's run (VrMainMenu.h AutoRun; any thread): what the boot is doing, and the
// cancel. CancelAutoLoad: the menu holds the boot in the load's place if the game's load was
// not taken yet (true), else nothing changes (false: too late, the caller restarts the game).
struct AutoInfo {
    bool holding = false;    // the realm still covers the game
    bool loadTaken = false;  // the game's load was taken or queued
    bool menuLoad = false;   // ... by a menu pick
    bool arriving = false;   // Jin's image is in: the settle before the fade
};
AutoInfo Info();
bool CancelAutoLoad();

// The vignette pass's whole-view fade (0 clear, 1 black), and whether the pass is needed (made
// during the black, not at the fade).
float FadeNow();
bool FadeWanted();

}  // namespace tsv::seamless
