#pragma once

// The game side of xr/PadInject.h: the VR controllers into the game's own pad object
// (the default; vr_input.txt `vigem` for the legacy virtual pad), the right stick click's crouch (always, through the same pad
// object), and the read-only probe (input_probe.txt).
//
// Every piece is found at its offset by its bytes, or by its signature (core/Signatures.h),
// and logged found or NOT found. Nothing found, nothing is hooked: the virtual pad (ViGEm) is
// tried instead, if ViGEmBus is installed.

#include <cstdint>
#include <string>

#include "xr/PadInject.h"
#include "xr/ViGEmGamepad.h"

namespace tsv::padinject {

// Once, from input::Start: reads vr_input.txt and input_probe.txt in `dir`, finds the game's
// pieces and hooks the edge step (and the stick step, the probe's). `base`: the game's image.
void Install(uintptr_t base, const std::wstring& dir);
// Restores the probe's NxInput vtable slots (the hooks go with the mod).
void Uninstall();

// vr_input.txt as read at start.
Settings CurrentSettings();
// The bits and the crouch can reach the game's pad object.
bool Ready();
// The sticks' hook is made.
bool SticksReady();
// The whole pad can go this way: the bits, and the sticks' step and curves found.
bool FullReady();

// From input::Start: the whole pad goes this way from now on (the stick hook is made here if
// it was not), or not. False when it cannot (the sticks' hook not made): nothing changes then.
bool SetFull(bool full);
bool Full();

// The stall watch (xr/InputPath.h StallWatch), any thread: the primary user's pad's edge steps so
// far, every pad's, and whether the game has its input object and a primary user now.
uint64_t PrimarySteps();
uint64_t AnySteps();
bool UserKnown();
// The 10 s line: the primary pad's stick steps so far, the stick bytes that last reached the game
// (PadInject.h PackStickBytes: left x, y, right x, y; 128 the centre), and how often the mod's
// IsPlayerConnected yes stood for the game's no (no pad device in gamepad mode).
uint64_t StickSteps();
uint32_t StickBytesNow();
uint64_t ConnectedYes();

// From the mod's input thread, each update: the pad as the game should get it (the VR
// controllers and the mod's own presses). Only with SetFull(true).
void Submit(const input::GamepadState& pad);

// The game's crouch, once: btnk 6 mapped by the game to its bit (B in every pad preset),
// held kCrouchFrames game frames. False when the pad object cannot be reached.
bool PressCrouch();

// vr_input.txt crouch_direct (docs/OPENXR-ONLY.md step 1, PadInject.h CrouchAsk): the game's own
// crouch toggle answered yes once, no pad bit; if it does not run within 500 ms, PressCrouch's
// press instead (logged). False when its read was not found (then PressCrouch).
bool AskCrouchDirect();
// What came of the last crouch_direct ask, said once (the game's pad step calls it; the pad's
// thread too, so a lapse falls back even with no pad stepping). Any thread.
void CheckCrouchAsk(uint64_t nowMs);

// The probe's lag: the raw bits the mod just put down for the game (either way in).
void NoteSent(uint64_t risingBits);

}  // namespace tsv::padinject
