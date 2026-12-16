# OpenXR only: removing the emulated gamepad (research, 2026-12-08)

The owner, 2026-12-08: "remove all gamepad actions and things we've been building with gamepad
actions. Stop, and just use OpenXR. Make OpenXR work and build any functionality it doesn't have."
This happens in our own input layer first. Upstreaming is decided later.

Branch `research/openxr-only`, from `test/rolling-16` (51794f6). Build v1053.9.1110.1020.
Sources: our code; the game's logs `tsushimavr*.log` (2026-12-07/08; bout 237 is
`tsushimavr.log`, 16:23 to 16:54); and the game binary's behaviour (static, capstone, reading the
image cached for `captures/OPENXR-INPUT-RESEARCH-2026-12-06.md`). Clean room: no other mod's code.
Tags: **[log]** seen in our logs, **[static]** read from the binary, **[inferred]** a reading that
has not been checked live yet.

## In short

- **44 entries across 18 files** press, hold, block or rewrite a gamepad button or stick for the
  game (table 1). They all end in one funnel, `input::Update(GamepadState)`
  (`src/xr/HeadTracking.cpp:4318`). That funnel goes to ViGEm (`src/xr/ViGEmGamepad.cpp:407`)
  or to the game's own pad object (`src/game/PadInjectGame.cpp:447 Inject`, bits ORed into
  `pad+0x79C0` at the edge step `+0x53EE90`). The mod has **no XInput hooks**. The only XInput
  code reads the game's XInput flags for the probe (`PadInject.h` `kXInputPoll`).
- **Already direct (no button)**: Mushin's dive, the Iai counter, the tanto impale, the backstab and
  the ghost clones all ask Jin's katana for a move by its key: `+0x873320` (RealHit.cpp:965
  `CallDiveAsk`, reasons 123 then 117). So do the enemy reactions (`+0xA7B0D0`) and the quick-fire
  tool choice (`camera::QuickFireTool`). This is the pattern to copy.
- **The R3 crouch is broken because the crouch is a B press.** The tap holds btnk 0x06. In
  every pad preset, the game's own mapper `+0x5375C0` turns btnk 0x06 into **bit 8, B (Circle)**,
  the same bit as the dodge (btnk 0x14) [log: "btnk 0x06 is bit 8 in column 0 mode 0"]. In
  bout 237 every tap made the **katana** ask `FC8AEDF24A1E3059` and then `002869B366F7F9B3`
  (reason 117), and Jin did not crouch. A real pad B makes the same two asks and then
  `0000000006336454`, a short dip and step [log]. Leading hypothesis **[inferred]**: the mod keeps
  the katana in Jin's hand, so the game is in its sword stance, and Circle is the katana's
  (dodge) move list, never the stealth crouch.
- **The game's crouch toggle is not a constant-btnk read in native code** [static]. Only two
  functions read btnk 0x06 with a constant:
  - `+0x9CE3E0`, the riding controller. Its gates are the permissions DismountHorse and
    RideHorse, and it starts a kind-0x3E9 move: Circle dismounts.
  - `+0xBBB4B0`, a state machine at `+0x6F4`, not yet named.

  Btnk 0x09 is read only by traversal states (`+0xC36A00` to `+0xC70220`, next to jump,
  btnk 4): Circle lets go of a ledge. The crouch is therefore reached through data: a move
  list's reason, or a script's `IS_BTNK_PRESSED`. One probe session finds it (section 3).
- **Proposed first migration: crouch by its key.** Find the crouch's ability key in one flat
  vanilla session. Then ask it directly with `+0x873320` (reason 123, by key), the call the mod
  already makes for the dive. The old path (`PadInject::PressCrouch`) stays behind
  `vr_input.txt crouch_direct 0` until the crouch is verified in the headset.

## Re-audit 2026-12-15: ViGEmBus deprecated

The owner, 2026-12-15: "we need to migrate to OpenXR input and deprecate ViGEmBus." Branch
`feat/no-vigem` from `test/beta` (9ee3957, then c674ecd merged in).

**What changed.** Every pad press goes through the one funnel `input::Update`
(`ViGEmGamepad.cpp`), which already had both ends: ViGEm, or `padinject::Submit` (the game's own
pad object: buttons, triggers and sticks). Nothing in the mod calls ViGEm except that funnel. So
"without ViGEmBus" is the switch of the funnel's default, not a per-feature move:

- `vr_input.txt vigem` (or `vigem on`) is now the only way to the virtual pad (legacy, kept one
  release). No word, or `vigem off` (the shipped text): PadInject. `direct` is the old word, now
  the default anyway. The mod no longer even opens ViGEmBus unless asked
  (`padinject::TryVigem`), or unless the game's pad object is not found (another game build).
- **Stall log** (`xr/InputPath.h StallWatch`): PadInject reaches the game only through the
  primary user's pad's edge step. If other pads step for 10 s but the primary's does not, or no
  pad steps for 30 s while the game has a primary user, the log says `input path: PadInject
  STALLED (...)`, and `PadInject steps again` when it comes back. **No fallback** to the virtual
  pad (the owner, 2026-12-15: "No, don't fall back").
- Logs: once at start `input path: PadInject: ...` / `ViGEm: ...` / `NONE: ...`; every 10 s
  `input path: live <way>; presses in the last 10 s: direct N, PadInject N, ViGEm N; the game's
  pad steps so far N, stick steps N, sticks that reached it L x y R x y (128 centre), kept
  connected N` (direct = moves the game took by key, `CallDiveAsk`/`CallPlainAsk` yes;
  pad = new button/trigger bits sent).
- Launcher: ViGEmBus is no longer a must-have or a warning. Preflight shows "Controllers: the
  game's own pad (no driver needed)"; only with `vigem` asked and the bus missing is there a
  warning with "Get ViGEmBus". The installer's dependency list says no driver is needed.

**Evidence from today's logs** (`tsushimavr*.log`, 2026-12-14 14:56 to 2026-12-15 08:33, 11
sessions): every session says `input: the VR controllers press the game's buttons through the
virtual pad (ViGEm)`. So every menu, riding, D-pad, bow, jump, run, attack and block press on
record went through ViGEm; none went through PadInject's full path yet. What did go another
way: the crouch (`input: direct: the crouch: btnk 0x06 is bit 32 ... keyboard's crouch key`, 34
presses, PadInject), the heal (7 `direct: the heal ... TOOK`), the horse call (asked by key), and
the guard (2 of 3 `direct: the guard ... TOOK`, one LB fallback). The headset test below is the
first PadInject-only session.

**The table** (Way: D = direct, asked by key or the game's own call; P = PadInject (the button
in the game's own pad object, no driver; the ViGEm pad only with `vigem`); D+P = asked first,
the button only if the game says no).

| # | What | Way now |
|---|---|---|
| I1 | ViGEm pad | Legacy: only with `vigem`, or when the game's pad object is not found at all |
| I2 | PadInject | **The default** for every button, trigger and stick |
| I3 | PadHold timers | P (the timed holds are ORed into the state before the funnel; same either way) |
| I4 | Base mapping (A/B/X/Y, menu, L3, triggers, grips, sticks) | P |
| I5 | Launcher ViGEmBus checks | Removed as a must-have; legacy note only with `vigem` |
| I6 | `vr_input.txt` | `vigem` legacy word, default the game's pad |
| P1 | B: dodge / back / dismount | P |
| P2 | A: jump / confirm / cutscene skip hold | P |
| P3 | X / Y player taps | P |
| P4 | Start | P |
| P5 | L3 run / gallop | P |
| P6 | LT / RT / LB / RB | P |
| P7-P9, P14-P16 | Filters (VR menu, seal stance, reins, snap turn, sword buttons) | Act on the state before the funnel: unchanged, P |
| P10-P12 | Reins steer, spur (L3), horse back, ride aim (left stick) | P (sticks through the stick step `+0x53E790`) |
| P13 | D-pad holds (standoff, heal, horse, gesture) | P; heal and horse call D+P (below) |
| M1 | R3 crouch | D+P: `crouch_direct` (the game's own toggle, merged from `fix/crouch-2b`); P (keyboard column bit 32) the fallback |
| M2 | Sneak keeper | P (same as M1) |
| M3 | Thatch hop B / A | P |
| M4, M5 | Block / parry / arrow deflect | D+P (`block_direct`: the guard asked by key, LB if no) |
| M6 | Mushin's LB release | P (a release, no key) |
| M7 | Finisher / counter / dash strike / execution / end suffering / Mushin X | D+P (`*_direct`; finisher and execution keys learned from the first X) |
| M8 | Assassination (tanto neck touch, Kage-Kubi) | D+P (`assassinate_direct`) |
| M9 | Kage-Kubi heavy | D+P (`heavy_direct`) |
| M10 | X released | P |
| M11 | Kage-Kubi smoke RB | P (tool choice D) |
| M12 | Torso gadgets: throw RB / gourd heal | throw P; heal D+P (`heal_direct`) |
| M13 | Physical bow (LT, RT, right stick) | P |
| M14 | Horse call whistle | D+P (`horse_call_direct`) |
| M15 | Rein mount / dismount buttons | P |
| M16 | Walk-in mount | D+P (`mount_direct`) |
| M17 | Hand at interact prompts | D (the game's SetState, AutoInteract) with P fallback |
| M18 | Squeeze / crawl Y | P |
| M19 | Sheathe gesture (D-pad right + right stick) | P |
| M20 | Cutscene skip's Start | P |
| M21 | Title menu (stick, D-pad, A, B, Start, holds) | P |
| M22 | `PulseAttack` | Dead code, still there (remove with step 7) |

**What still cannot go without the virtual pad, and why:**

- Nothing by design: every button has a P path. The first headset session (below) found why the
  pad stopped with no device; the fix waits for its headset test.
- Screens that read NxInput directly do not see PadInject: known `+0x440B20` (the Win32 error
  dialog) and `+0x6F0BD0` (photo mode's free camera, mouse); the Nixxes PC settings screens are
  unchecked (`input_probe.txt` logs each direct reader once). Mouse and keyboard still work there.
- Rumble: the game's pad rumble had no receiver before either (the mod's own haptics only).
- Glyphs: with no pad the game shows its cached family (Xbox One); with ViGEm it was Xbox 360.

**Step 6 (the intent layer)** is not small (every feature edits `GamepadState` today): next,
after one PadInject-only headset session. Step 7 (delete ViGEm, ViGEmClient, PadHold's ms
timers) follows once a release has run with `vigem` unused.

### First headset session, 2026-12-15 09:45: "can't move but some buttons work"

**Log** (`tsushimavr.log`, `vigem` not set, no pad): every piece found; `the VR controllers now
reach the game's pad object` and `the game kept in gamepad mode for player 0 (its mode was 0)`
at 09:45:28.395, then every 10 s `the game's pad steps so far 1`, for the rest of the session.

**Root cause** [static, `GhostOfTsushima.exe`]:

- PadManager::Update (`+0x53E100`) runs the pad update `+0x53DA10` for all 4 pads every frame,
  and that always calls the edge step `+0x53EE90` (`+0x53DD22`). The mod injects only into the
  primary user's pad, the one whose player (`pad+8`) is NxInput's primary and whose enabled byte
  (`pad+0xC`) is set (`IsPrimary`).
- The pad update first calls `+0x540300`, which sets `pad+0xC` from NxInput's vtable slot `0xD0`,
  **IsPlayerConnected** (`+0x44AB00`): yes in auto mode (forced `+0x69C` = 0) or keyboard mode;
  in the forced gamepad mode only if the player's main pad (`+0x694`) is not -1 and connected.
- On its first injected frame the mod called `SetInputMode(player 0, 2)` (`+0x44CC20`: forced 2,
  active `+0x698` = 2), so that the pad update reads the pad path `+0x53F170` (whose stick step
  `+0x53E790` carries the sticks) and not the keyboard path `+0x53F4B0`. With no pad device the
  main pad is -1, so IsPlayerConnected said no from the next frame on: `pad+0xC` = 0, the pad was
  never the primary's again, and the mod's bits, triggers and sticks stopped. The buttons that
  still worked were the moves asked by key (direct) and the prompts' own calls.

**Fix** (`PadInjectGame.cpp WrapConnected`, `PadInject.h SayConnected`): before it forces the
gamepad mode, the mod wraps vtable slot `0xD0` (bytes checked, `kNxConnectedBytes`; restored at
Uninstall) so the player it keeps in gamepad mode stays connected; the game's own yes always
wins. Not wrapped (bytes not as expected): no gamepad mode at all, logged. With `pad+0xC` set,
`+0x53F170` reads NxInput's pad keys (none: `GetAnalog` checks the main pad -1, `+0x448B94`) and
then always calls the stick step, where the mod's sticks merge. The 10 s line now shows the
stick steps, the stick bytes that reached the game and `kept connected N` (the mod's yes for
the game's no).

## The intent layer, step 6 begun (2026-12-15)

The owner, 2026-12-15 09:00: "crouch not working, we need to implement input with OpenXR, make that
top priority." Branch `feat/openxr-input` from `test/beta`.

**Why the right stick click did nothing (the run of 08:56).** The log has exactly one right stick
tap in that run (08:59:44.717 `r3: crouch (...)`), and the crouch refused it at 08:59:44.742: `the
katana is drawn`. The game still had its katana drawn although the player had put it back by hand at
08:59:00 (`draw: SHEATHED ... game=1`): the mod holds the game's put-away timer off while the sword
is shown sheathed, and the game kept it drawn for 2.5 minutes. The fix: `crouch_putaway`
(docs/SNEAK.md). Every other stick click of that run (20 by its end) was the left stick's (`input: L3 pressed`), the
game's run.
Nothing else ate a right click: no chord (`debug panel: ... (L3+R3)`), no recenter, no D-pad press is
in the log. But the log could not SHOW that: only the left click was logged raw
(`thumb sensors: ... stick click=` is the left controller's alone), and the right click's bound
source was never logged. Both are now.

**What is built** (`src/xr/Intents.h`, pure, `intents_selftest`; `src/xr/IntentLayer.cpp` the one
log for every thread; HeadTracking.cpp PollActions):

- At start and on every interaction profile change, every action's bound sources
  (`xrEnumerateBoundSourcesForAction` + `xrGetInputSourceLocalizedName`):
  `xr bindings: what the runtime bound ...` then one `xr bindings:   rstick (Right Stick Click): left
  0, right 1: /user/hand/right/input/thumbstick/click (...)` line per action (`NOTHING BOUND` when
  the runtime binds nothing). Once at creation, the suggested bindings (`xr bindings: suggested ...`).
- Every raw edge of every boolean action, before the chord, StickShift or any menu touches it:
  `xr input: the right stick click DOWN (/user/hand/right/input/thumbstick/click)`, `xr input: the
  right stick click up after 140 ms`; `xr input: ... is NOT ACTIVE` when the runtime stops reading an
  action. At most 24 lines per action per 10 s, the rest counted (`vr_input.txt input_edges`).
- What each right stick click turned out to be: `input: the right stick click let go after N ms: a
  tap | a hold: the recenter | a hold with the left stick: the D-pad`.
- Intents, one line each when they end:
  `intent #N <Intent>: from <the OpenXR action>; route <steps>; result <TOOK|PRESSED|FELL BACK|
  REFUSED|TAKEN|KEPT|DONE|NO RESULT>: <detail> (<ms>)`, and every 10 s `intents: in 10 s: ...; raw
  OpenXR presses: ...`.

| Intent | From (OpenXR) | Route |
|---|---|---|
| Crouch | right stick click, a tap; or the player's own body | the crouch's decision (game/Crouch.h) > `crouch_direct` (the game's own toggle read, answered yes once) > the pad's crouch key only if the read does not run in 500 ms. Chi-Homura and Kage-Kubi may take the tap (TAKEN). A game katana shown sheathed is put away first (`crouch_putaway`) |
| Heal | right stick click held + left stick down | asked of the game by key (`heal_direct`) when `intents` is on and in play; D-pad down only if it says no |
| HorseCall | right stick click held + left stick left | asked by key (`horse_call_direct`); D-pad left only if it says no |
| Standoff, Stow | held + left stick up / right | D-pad up / right (no request known) |
| Recenter | right stick click held 0.8 s | the mod's |
| DebugPanel | both stick clicks within 50 ms | the mod's |
| Dodge, Jump, Attack, Heavy/Interact, Menu, Run | B, A, X, Y, Menu, left stick click | their pad button (PadInject); KEPT with the reason when the mod keeps it from the game |

`vr_input.txt` words (on with no word): `intents` (the D-pad routing), `input_edges` (the raw lines),
`crouch_putaway`, `xy_keep`, `crouch_fast`, `focus_on_input`; and `raw_sticks` (off with no word).

Input polish (2026-12-15, the owner's headset result at 11:25):
- `xy_keep`: X and Y reached the game as attacks through the double-press escape (SwordButtons.h),
  and with the sword drawn they always did. Now, in play with the sword system running, the
  player's X never reaches the game and Y only with a prompt shown (HandInteract.h Current) or
  riding (the dismount); the prompt not readable: Y's double press. Menus, scenes, the VR menu,
  the game's menu screens and a tutorial's freeze keep the buttons as before. The mod's own X/Y
  presses (the draw, the hand interacts, the reins, standoffs) come after and are untouched.
- Crouch: a tap held for the katana's put-away (the game takes about 1.7 s) is no longer flipped
  by a second tap (Crouch.h TapHeld); taps within 150 ms are one (TapGate); `crouch_fast` presses a
  plain tap at once from the decision's last image (FastAct), saving the decision's image wait.
- Sticks: the game's XInput pad (the ViGEm path) applies a radial dead zone of 7849 (left) and 8689
  (right) of 32767 with a rescale before the curves at +0x149E6A0/+0x149E6B0 (+0x497890); PadInject
  skipped it, so small pushes walked. `PadInject.h XInputStick` now gives the same; `raw_sticks`
  sends them as read.
- `focus_on_input`: a real controller edge while another window has the focus brings the game's
  window to the front (AttachThreadInput, at most once per 2 s), one `focus:` line each time.

Long menu press (2026-12-16, the owner at 12:25: "performance is dropping on a hard menu hold"):
- Virtual Desktop takes a long press of the left menu button for its own menu
  ([Steam thread, the developer on "the long press time"](https://steamcommunity.com/app/382110/discussions/0/2439210120845317019)).
  In the log the press always reads as let go at 1203-1235 ms, often with another input let go in
  the same poll; the XR session stays FOCUSED. 1.5-3.3 s later the desktop's foreground left the
  game (WindowsTerminal.exe), and the game opened its own pause with its map (GameMenu, PauseMenu,
  WorldMap). The mod sent no START.
- Why the game paused: its window object is focused only with WM_ACTIVATE active (+0x18),
  WM_NCACTIVATE active (+0x19), not minimised (+0x1A), not sizing (+0x1B) (IsFocused +0x4461B0; the
  window procedure +0x4465D0 queues WM_ACTIVATE and WM_NCACTIVATE, +0x445770 reads them, a change
  runs +0x4461F0). The focus guard kept WM_ACTIVATE(WA_INACTIVE) but let WM_NCACTIVATE(FALSE) through.
  Now kept too (src/platform/FocusKeep.h); the user32 query hooks (FocusGuard Start) stay unused.
- Why it got slow: paused, silent and covered by another window, Windows 11 gives the game Low QoS
  and ignores its 1 ms timer request
  ([Quality of Service](https://learn.microsoft.com/en-us/windows/win32/procthread/quality-of-service),
  [SetProcessInformation](https://learn.microsoft.com/en-us/windows/win32/api/processthreadsapi/nf-processthreadsapi-setprocessinformation),
  [timeBeginPeriod](https://learn.microsoft.com/en-us/windows/win32/api/timeapi/nf-timeapi-timebeginperiod)):
  its frames fell from 45-90/s to 0.4-6/s and the XR loop (the runtime's xrWaitFrame/xrEndFrame
  run in this process) from 88-90/s to 57-83/s (`xr refresh` 69.6-78/s). Same press at 12:16:55
  with the game not paused: the foreground away 47 s, the loop 89.8-90.0/s, the game 62/s. The
  game's process now opts out (EXECUTION_SPEED and IGNORE_TIMER_RESOLUTION off).
- A runtime's own menu with the session VISIBLE keeps the head's view (it switched to the game's
  camera on the floating screen until now). Each long press writes one `menu hold:` line.

Not yet: the features still build a `GamepadState` (the filters act on buttons,
not intents); the gesture intents (gourd, whistle) keep their own asks; more interaction profiles.
crouch_direct's answer and lapse are now also checked on the XR thread (PadInjectGame.cpp
CheckCrouchAsk), so its fallback press is never lost when no pad steps.

## 1. Inventory: every place the mod plays a gamepad

**The funnel.** `PollActions` (`HeadTracking.cpp:3860`) builds one `input::GamepadState` a frame
from OpenXR. Every feature below then edits that struct (ORs a press in, or takes the player's
press away). `input::Update` (`HeadTracking.cpp:4318` -> `ViGEmGamepad.cpp:407`) merges in the timed
holds (PadHold: `HoldLeftShoulder`, `PressAttack`, ...). It then sends the result to ViGEm, or
to `padinject::Submit` (`PadInjectGame.cpp:696`). The game turns the bits into btnks, and the
btnks into Jin's dispatcher `+0xB22530` (reason -> btnk table `+0x1208F40`).

Columns: where; the button; what the game does with it; where it lands in the game, if known
(the asks are from `ability: JIN asks <key> on gadget ..., reason N`: the `+0xB12630` hook,
`HitLog.cpp:1108`; the keys were tallied from all of today's logs by the button pressed in the
0.35 s before).

### 1.1 Infrastructure (the pad itself)

| # | Where | What | Game side |
|---|---|---|---|
| I1 | `src/xr/ViGEmGamepad.cpp` (727 lines), `.h` | The ViGEm X360 virtual pad. It also owns all the timed holds and the press bookkeeping (`LastGuardPress`, `LastStandButton`, `LastCrouchButton`, `LeftShoulderDown`, ...) | WGI type 7 pad. Last-changed-wins against a real pad (`+0x44B740`) |
| I2 | `src/xr/PadInject.h`, `src/game/PadInjectGame.cpp` | The direct way. Edge-step hook `+0x53EE90` (bits into `pad+0x79C0`), stick step `+0x53E790`, triggers `+0x835C/+0x8360`, `SetInputMode +0x44CC20` (gamepad mode while live), `BtnkToBit +0x5375C0`. NxInput getter `+0x409270` (`Nx()`, line 125). Probe: `ClearBtnkPressed +0x5356B0`, NxInput `GetButtonState +0x448D60` / `GetAnalog +0x448B30` vtable slots | The game's own pad object (PadManager `+0x1DDDB30`) |
| I3 | `src/xr/PadHold.h` | ms-based hold timers used by I1 | none |
| I4 | `src/xr/HeadTracking.cpp:3875-3921` | The base mapping. Right A/B; left X/Y/menu; left stick click = L3; triggers = LT/RT; grips past 0.5 = LB/RB; sticks = sticks | All btnks via the preset |
| I5 | `src/launcher/Preflight.h:54`, `LauncherCore.h:1374`, `Installer.h:705`, `ControlsTable.h` | Launcher: ViGEmBus is a must-have (blocks Play in VR), install check and "Get ViGEmBus" | none |
| I6 | `vr_input.txt` (`direct`, `vigem`, `ignore_blocked`), `input_probe.txt` | Switches | none |

### 1.2 Player-driven buttons rewritten on the way (HeadTracking.cpp PollActions)

| # | Where | Button | What the game does | Lands in (known) |
|---|---|---|---|---|
| P1 | 3887 | B (right B) | Dodge in a fight, crouch out of one, dismount on the horse, back in menus | B -> `FC8AEDF24A1E3059`, `002869B366F7F9B3`, then `0000000006336454` (the step, starts a move) and `000000000711A809` r118 [log]. Riding: `+0x9CE3E0` dismount [static] |
| P2 | 3875-3886 | A | Jump / confirm. A held 2 s in a cutscene = the skip (`cutsceneskip::OnInput`) | A -> `002C301D55FDBF56` r117 [log] |
| P3 | 3890-3891 | X / Y | Light / heavy attack, interact (Y) | X: Jin's light combo `74BF08798839B183/84` (Mushin.h). Heavy `522BABA1B8C7943C/D/E` |
| P4 | 3892, 4315 | Start | Pause | NxInput/UI btnks `0x3A..0x51` |
| P5 | 3893, 4075 (`HorseBack` blockClick) | L3 | Run, gallop | btnk 0x03 |
| P6 | 3918-3921 | LT / RT / LB / RB | Aim / fire / block / quick-fire | btnks 0x1A, 0x1B, 0x12, 0x19 |
| P7 | 3930-3948 | (blocks grips, triggers, B, face buttons) | VR menu and the seal stance (`HandSigns`) take the hands | not sent |
| P8 | 3950 `TakeReins` -> 2699-2702 | LB / RB taken | Reins held: a grip is not a button | not sent |
| P9 | 4002-4019 | Right stick X zeroed / left stick zeroed | Snap turn; `StickShift` recenter / D-pad hold | camera stick |
| P10 | 4025 `SteerByReins` -> 2762, 2784 | Left stick rewritten, L3 click | Reins steer; a spur = L3 (gallop) | btnk 0x03 |
| P11 | 4028-4076 `HorseBack` | Left stick rewritten | Pulling back = walk/stop the horse | horse stick |
| P12 | 4092-4140 `RideAim` | Left stick rotated | Ride steering toward a world heading | horse stick |
| P13 | 4204-4207 `StickShift` | D-pad from right-click hold + left stick | Standoff (up), heal (down), horse (left), gesture/stow (right) | btnks 0x17, 0x16, 0x13. D-left -> `ED5ABA468B4030E4`, D-down -> `D0B59EE13A332E10` [log] |
| P14 | 4222-4247 freeze prompt | X + left stick swept | Tutorial prompts that wait for X | btnk 0x10 |
| P15 | 4252 `SwordButtons::Update` (`SwordButtons.h:116-147`) | LB never passes; X/Y only as a double press while stored; RB/L3 taken; the draw = LB/X/Y/RB press | The game's draw (LB), guard | draw ability (not logged) |
| P16 | 4258, 4297 `KeepLeftTrigger` / `KeepPinchTrigger` (`SwordButtons.h:54,65`) | LT / RT taken | Blade in hand: no bow aim, no fire | btnks 0x1A, 0x1B |

### 1.3 Presses the mod makes itself

| # | Where | Button | What for | Lands in (known) / direct already? |
|---|---|---|---|---|
| M1 | `HeadTracking.cpp:4167, 4191` -> `ViGEmGamepad.cpp:684 ToggleCrouch` -> `PadInjectGame.cpp:711 PressCrouch` (btnk 0x06, 4 frames, `Inject` :465) | R3 tap = **B bit 8** | Crouch toggle; `RunCrouch` lets go of the stick first at a run | **Broken** (section 3): katana asks `FC8A...`/`0028...`, no crouch |
| M2 | `CameraProbe.cpp:10358` sneak keeper | B | Put a lost crouch back; follow the player's real crouch | Same ambiguity as M1 (dodge vs crouch) |
| M3 | `CameraProbe.cpp:2115 / 2117` thatch hop | B (small drop) / A | Hop off thatch roofs | B = let go/drop, A = jump |
| M4 | `BlockHit.cpp:871, 873, 1033` | LB hold 1.6 s / release-then-tap | The game's block and parry when the real blade meets an attack | Dispatcher reason 2 -> btnk 0x12. Key **not logged** (the LB asks never show in `ability:`) |
| M5 | `ArrowDeflect.cpp:543, 545` | LB hold / re-press | Arrow deflection by the game's block | as M4 |
| M6 | `Mushin.cpp:879` | LB released | Drops the mod's LB so no game block takes Jin in the focus | as M4 (a release, not a press) |
| M7 | `RealHit.cpp:4590 StartMove` -> 4643 `PressAttack`; 4641 `LetGoOfLbThenPressAttack` | X (tap, or 900 ms for EndSuffering) | Hands Jin to the game's finisher / counter / dash strike / execution / end-suffering, with X aimed (`holder+0x530`) | Jin's combo X. The **X fallback** when the dive is refused: `RealHit.cpp:7494` (tanto impale counter) and `:7500` (Mushin) |
| M8 | `RealHit.cpp:4634-4636` | X / RT / Y (`tanto.txt button`) | The game's assassination for the tanto neck touch and Kage-Kubi `pair assassinate` | The backstab already asks it by key (Backstab.h, reason 123) |
| M9 | `RealHit.cpp:4639` | Y hold | Kage-Kubi `pair heavy` | heavy `522BABA1B8C7943C/D/E` |
| M10 | `RealHit.cpp:7199` | X released | An end-suffering the game refused | none |
| M11 | `HeadTracking.cpp:1395 DropKageSmoke` -> 1427 | RB | Kage-Kubi's smoke bomb, after `QuickFireTool(19)` | Quick-fire throw, btnk 0x19. The tool choice is direct already |
| M12 | `HeadTracking.cpp:1498 PlayGadgets` -> 1705-1726 | RB (throw), D-pad (heal), LB/RB/LT/RT taken | Torso gadgets (kunai, bombs), gourd heal | btnk 0x19, heal btnk 0x16 (`D0B59EE13A332E10`) |
| M13 | `HeadTracking.cpp:954 PlayBowGrips` -> 1003-1039; `PlayBow` 1310; `SteerAndFeelBow` 912 | LT 1.0 (bow out), RT hold (draw), right stick (aim), LB/RB taken | Physical bow | btnks 0x1A / 0x1B, the camera stick |
| M14 | `HeadTracking.cpp:1440 PlayHorseCall` -> 1490 | D-pad (left) | Thumb on rest at the mouth = whistle | btnk 0x13 -> `ED5ABA468B4030E4` |
| M15 | `HeadTracking.cpp:2012 PressReinButton` | Y/B/A/RT/X | Mount/dismount by the reins (ReinMount.h) | interact / dismount |
| M16 | `HeadTracking.cpp:2068 PlayAutoMount` -> 2162 | RT | Walk into the horse = mount | mount interact |
| M17 | `HeadTracking.cpp:2188 PlayInteract` -> 2330-2334 | Y/B/A/X/RT | The hand at the game's interact presses its button | interact prompt (`HandInteract.h`) |
| M18 | `HeadTracking.cpp:2373 PlayTraverse` -> 2461 | Y | Walk into a squeeze/crawl | traversal interact |
| M19 | `CameraProbe.cpp:11575 / 11577` | D-pad right held + right stick right / D-pad right | The game's sheathe gesture / stow after the blade wipe | gesture menu |
| M20 | `CutsceneSkipGame.cpp:114` | Start | Opens the pause menu for its skip | UI |
| M21 | `MainMenuGame.cpp:538-542, 935, 938, 1330, 1542, 1545, 1809` | Left stick, D-pad up/down, A, B, Start, A held back, nav held back | Title-menu skip of removed rows, confirm, close menus | UI btnks `0x3A..0x51` |
| M22 | `ViGEmGamepad.cpp:707 PulseAttack` | X pulse | (no caller left in src) | dead: delete |

**Already without buttons (keep, and reuse the pattern):**

- `+0x873320` ask-by-key (`RealHit.cpp:819 kSolo`, `:965 CallDiveAsk`, `:1004 AskDive`): MushinDive,
  IaiCounter (`C35806AF769BB7FF`), TantoImpale, Backstab, GhostClones (`kAskReason 123`).
- FakeAttack plan/evaluate `+0xB0EDD0` and commit `+0xB212F0`.
- The quick-fire tool's choice (`camera::QuickFireTool`, `QuickFireChoice`, `GiveSmokeBomb`).
- X's aim target (`holder+0x530`).

## 2. The direct replacement for each

Tiers:

- **D**: a direct game call we already have.
- **F**: a call still to find, with the hook or trace that would reveal it.
- **B**: a btnk injection by name through the game's own mapper. This is not a pad: it is
  intent-level, frame-exact and preset-proof, and it uses `PadInject` minus ViGEm.
- **K**: keep for now.

| # | Replacement | How to find / why |
|---|---|---|
| I1 ViGEm | **Delete** after the B layer is live. Remove the launcher's ViGEmBus must-have (I5) at the same time | `PadInject` is already the default when ViGEmBus is missing |
| I2 PadInject | **Becomes the B layer**: `xrin::PressBtnk(btnk, frames)`, `HoldBtnk`, `Stick(move, look)`. No `GamepadState` and no raw bits from features | The bits stay internal. Features name btnks (0x06, 0x12, ...), never buttons |
| P1 B / M1 / M2 crouch | **F, then D**: crouch by key (section 3) | Probe session in flat vanilla play |
| P1 B dodge | **F, then D**: ask `0000000006336454` (the step that B started, 20 of 20 [log]) or the katana's `FC8AEDF24A1E3059` / `002869B366F7F9B3` by key | Their asks are logged. Test by asking each with reason 123 from a dev hotkey |
| P1 B dismount | **F**: `+0x9CE3E0`'s branch (kind-0x3E9 move, then `+0x9CD5E0`, then the state set `+0x9CBFE0(obj, 2, rec)`) [static]. Or ask its key | Hook `+0x9CBFE0`: log obj, old `[obj+0xA8]`, new state and caller while dismounting |
| P2 A jump | **B** btnk 0x04 (K: jumping is the player's own act) | `002C301D55FDBF56` is the ask: a later D |
| P3 X/Y attacks | **B** btnk 0x10/0x11 for the player's own taps. The mod's own presses (M7) are D/F below | |
| P4 Start, M20, M21 menus | **B** with the menu btnks (`0x3A..0x51`). The UI reads the btnk API, not moves | K: no gameplay function behind a menu |
| P5 L3, P10 spur | **B** btnk 0x03. **F** the horse's gallop: hook `+0x9CE3E0`'s siblings at `+0x1223E10` (the riding controller's vtable) | |
| P6 LT/RT/RB | **B** 0x1A/0x1B/0x19 now. **F** the bow's aim/fire abilities (their asks are not logged yet: add the bow gadget to `OnAbility`'s filter) | |
| P7-P12, P14-P16 (blocks, sticks rewritten) | Become **filters on intents**, not on buttons: "the left grip is the reins'" means no `Block` intent from that grip | Pure refactor |
| P9, P11, P12 sticks | **K** via the stick step (`+0x53E790`). The game moves Jin from the stick only | The camera stick can go: the view is ours (snap turn already zeroes it) |
| P13 D-pad | **B** 0x17/0x16/0x13; heal/horse call are **D** later: ask `D0B59EE13A332E10` / `ED5ABA468B4030E4` by key [log keys] | |
| M4, M5, M6 block/parry | **F**, then D: the parry/block ability key. Today's logs have no ask after LB (the dispatcher's reason 2 commits without passing `+0xB12630`?) | Hook `+0xB212F0` (the commit) and `+0xB0EDD0` (evaluate) filtered to Jin: log reason, key, result for 20 LB presses. Then ask by key, or call evaluate+commit (FakeAttack has both) |
| M7 finisher X | **D** for the dive kinds (already). **F** for Finisher/Counter/Execution/EndSuffering: log the asks that the X makes (`74BF...`, the counter `C35806AF769BB7FF -> 598BA50B2450B1AC` is known), then ask by key at the target with a spec (as `PointDiveSpec`). The X fallback after a refused dive (RealHit.cpp:7494/7500) becomes "the mod's own hit" | `OnAbility` log already has them |
| M8 assassination | **D**: Backstab.h already asks it by key (reason 123). Use that for the neck touch and Kage-Kubi `pair assassinate`, and drop `tanto.txt button` | |
| M9 heavy | **D/F**: ask `522BABA1B8C7943C/D/E` by key | |
| M11, M12 throws | **F**: the quick-fire throw's ask (the gadget is the thrown tool's: extend `OnAbility` to non-katana gadgets) | |
| M13 bow | **B** for now (the draw is a held RT; its timing is the game's). F later | |
| M14 horse call | **D** after one test: ask `ED5ABA468B4030E4` by key | |
| M15-M18 interact/mount | **F**: the interact's own call. `HandInteract` already reads the game's current interact object: hook the function the interact prompt's button calls (`+0x8E8160`/`+0x8E8100` "MapRecentInput" callers are candidates [static, apicallers]) | |
| M19 sheathe gesture | **F**: the gesture/stow's move key (the arrival probe logs it: `0672AE688FDCA270` kind 0x404 recurs after a stow [log]) | |
| M22 PulseAttack | delete (no callers) | |

## 3. The crouch (fresh evidence, bout 237)

**What happens now** [log, `tsushimavr.log`]:

```
16:34:24.536 crouch: R3 tap toggles crouch ON (the game's own pad object, no virtual pad)
16:34:24.546 input: direct: the crouch: btnk 0x06 is bit 8 in column 0 mode 0, held 4 frames
16:34:24.546 ability: JIN asks FC8AEDF24A1E3059 (of 1) on gadget 570ED3B1400, reason 117 ...
16:34:24.592 ability: JIN asks 002869B366F7F9B3 (of 1) on gadget 570ED3B1400, reason 117 ...
```

Five taps from 24.5 to 27.6 s each gave the same two asks and no crouch line. Earlier sessions
(`tsushimavr.5.log` 12:08 to 12:16, `.6.log` 12:24) show the same, or a 0.3 s dip (`incoming: JIN
... announces an attack, kind 0`, hips 72 cm for 0.3 s).

**Why.** In every pad preset btnk 0x06 (stealth) **is** B (bit 8), the same as btnk 0x14 (dash).
The mapper gives no way to press "crouch" without pressing "dodge". The game decides by Jin's
state. Gadget `570ED3B1400` is the katana: the press went to the katana's move list. The mod
keeps the katana in Jin's hand (`sword: 637 hand=1` every second), so **[inferred]** the game
reads Jin as being in sword stance, where Circle is the evade, not the stealth crouch. This also
explains why pad B (M2, the keeper) gave dips: `0000000006336454` started a move each time
(20 of 20), and the hips dipped for 0.3 to 0.5 s.

**The vanilla example from the brief** (16:34:11.485 B -> "crouch STARTS" 11.637) is the same
thing. The B asked `FC8AEDF24A1E3059`, then `0000000006336454`, which started (`move: JIN starts
move key 0000000006336454`, "announces an attack, kind 0"). The hips went 75 -> 68 -> 83 cm and
the "crouch" ended 0.27 s later (11.911). That is the step/dip, not a held crouch. None of the
held crouches (109 of 3 s or more across today's logs, script `held.py`) follows a lone B with a
non-katana ask. Most are low guard stances with the sword out.

**Where the game reads stealth** [static]: callers of the btnk API with btnk 6/9 as a constant:

| Function | Reads | What it is |
|---|---|---|
| `+0x9CE3E0` (vtable `+0x1223E10`, no direct callers) | `FIsBtnkPressed(ctx, 6, 0)` at `+0x9CE5AD` | Gated by permission 0x17 and 0x1B (`+0x8E87A0`; in the exe's permission list, if the enum starts at "Stealth", these are DismountHorse and RideHorse). On the press it finds a kind-0x3E9 move (`+0x58D2B0`), indexes it (`+0x9CD5E0`) and sets `[[Jin+0x1668]+0xA8]` to 2 via `+0x9CBFE0`. Else btnk 0x14 via `+0x53B4A0`. **The riding controller: Circle dismounts** (medium) |
| `+0xBBB4B0` (from `+0xBB8F25`) | btnk 6 at `+0xBBC09C/12E/196`, with btnks 0x30/0x31 | A state machine at `[obj+0x6F4]` (0, 2..5). Not named |
| `+0xC36A00`, `+0xC37560`, `+0xC3CE00`, `+0xC402C0`, `+0xC68CD0`, `+0xC6CF10`, `+0xC70220` | btnk 9 next to btnk 4 (jump) | Traversal/climb states: Circle drops |

No function reads btnk 6 for an on-foot crouch, and the reason table (`+0x1208F40`, 116 rows) has
no row for btnk 6 or 9. So the on-foot crouch is asked through data: a sheathed or unarmed
move list's Circle row (reason 3 -> btnk 0x14, whose move is the crouch out of the sword stance),
or a script's `IS_BTNK_PRESSED`.

**The direct crouch call (proposal).**

1. **Find it (one flat session, sword sheathed, real pad, about 5 minutes).** `input_probe.txt`
   on, plus two lines of code:
   - Widen `OnAbility` (`HitLog.cpp:1108`) to log Jin's asks on every gadget, not only the
     katana's: the crouch's ask will name its key and gadget.
   - A one-shot hook on `FIsBtnkPressed +0x536860` / `ClearBtnkPressed +0x5356B0`, filtered to
     btnk 6/9/0x14, logging the return address (the probe's `taken by +0x...` line already does
     this for the clear).

   Crouch and stand five times with Circle, then draw the sword and press Circle five times. The
   ask (or the caller) that appears only when the crouch holds is the crouch.
2. **Call it.** If it is an ability ask (expected): `+0x873320(gadget, {key}, 1, 123, spec 0,
   -1)`, exactly `CallDiveAsk` with no target spec. This is the same call the dive makes. Reason
   123 takes the key from the gadget's own moves whatever it is doing (Mushin.h:126-133), so it
   does not need the sword sheathed. If it is a script native, call the function behind
   `IS_BTNK_PRESSED`'s caller instead, or keep the B layer but **sheathe first**: the tap
   stores the katana (the game's own put-away, `PressDpadRight` today), then presses btnk 0x06.
3. **Read it back.** Today the crouch is guessed from hip height (`Sneak.h`, 80/86 cm), which
   cannot tell a crouch from a dip. Find the real flag with the same session: diff the hero's
   status list for 0x21E (the STEALTHY multiplier keys on it, RE-NOTES "Enemy awareness") or
   0x9D, crouched against standing. `CrouchRead()` then reads the flag, and the keeper (M2)
   loses its guesswork.
4. **Switch.** `vr_input.txt crouch_direct` (default 1 once found): on = ask by key; off =
   `PadInject::PressCrouch` as today. The old path is deleted after one headset session with
   five crouch/stand cycles at a walk, at a run, and with the katana in hand.

## 4. Migration order and the OpenXR action set

Each step sits behind a switch in `vr_input.txt`. The old pad path stays until the step is
verified in the headset, then it is deleted in the next PR.

1. **Crouch by key** (section 3). Smallest surface: one tap, one keeper, already broken. **Built 2026-12-15 (untested):**
   not an ability key but the game's own crouch toggle (the hero skill's btnk-8 read at
   `+0x904AD6`, answered yes once per ask), `vr_input.txt crouch_direct`; docs/SNEAK.md
   "crouch_direct".
   Switch `crouch_direct`.
2. **Find-only hooks** (no behaviour change). `OnAbility` on all gadgets, commit/evaluate log for
   Jin, `+0x9CBFE0` log. One probe session, then fill the "F" rows of table 2 with keys.
3. **Ask-by-key for the single-shot moves with known keys**: horse call (`ED5ABA468B4030E4`), heal
   (`D0B59EE13A332E10`), assassination (Backstab's ask for M8), heavy (M9). Switch `asks_direct`.
4. **The mod's X** (M7 finisher/counter/execution/end-suffering): ask by key with the target spec
   (`PointDiveSpec`). The X fallback after a refused dive becomes the mod's own hit.
   Switch `moves_direct`.
5. **Block/parry** (M4-M6): the riskiest, because timing is everything. Ask the parry/block keys
   found in step 2 at contact, frame-exact. LB holds stay as the fallback the longest. Switch
   `guard_direct`.
6. **Intent layer replaces `GamepadState`.** Features emit intents (`Crouch`, `Dodge`,
   `Block(ms)`, `Throw`, `Interact`, `Mount`, `Menu(btnk)`). Filters (reins, VR menu, seal
   stance, sword in hand) act on intents. The B layer (PadInject without ViGEm) carries what has
   no direct call yet: the menus, the player's own attack taps, jump, run, bow triggers and
   sticks. Switch `intents`.
7. **Delete ViGEm**: `ViGEmGamepad.cpp`, PadHold's ms timers, the launcher's ViGEmBus checks
   (I5), `vr_input.txt vigem`, and the ViGEmClient dependency (THIRD_PARTY_NOTICES).

**The OpenXR action set we need** (one action set "gameplay", plus "menu" while the VR menu is
open):

| Per hand | Type | Used for |
|---|---|---|
| grip (`squeeze/value`) | float | Grabbing (sword, scabbard, reins, gadgets, bow). Our own threshold and hysteresis |
| trigger (`trigger/value`), trigger touch | float, bool | Bow draw, gourd, pinch, fire. Touch = finger pose |
| thumbstick | vector2 | Left: move. Right: snap/smooth turn |
| thumbstick click, touch | bool | Left: run/gallop. Right: tap = crouch, hold = recenter (StickShift) |
| thumbrest touch | bool | The thumb-rest gestures (horse call, one-hand seal, Raiken, Ibuki, challenge, map at the quiver), finger pose. With `thumb_rest.txt` `no` (the player's pick; the mod never switches by itself), the thumbstick touch stands in (`game/ThumbSense.h`); the bound sources (`xrEnumerateBoundSourcesForAction`) only feed the launcher's mismatch warning |
| A/B, X/Y (`a/click`, `b/click`, ...), touch | bool | Jump, dodge/back, attack taps (flat-style fallback), interact |
| menu (left) | bool | Pause |
| grip pose, aim pose | pose | Everything physical |
| haptic | output | All buzzes |

**Our own derived actions** (built in our layer, since OpenXR has none of them): fist stance (grip
plus trigger fully closed); grip+trigger combos (pinch); the seal stance and the clap
(HandSigns); gestures (blade wipe, flick, sheathe at the hip, draw from the scabbard, the reins'
spur, hand at the mouth); double press (SwordButtons' draw escape); tap against hold against
hold+stick (StickShift); press timing in game frames (FrameLatch); "a press while the game was
blocked" queues.

**What OpenXR lacks that our layer must add:**

- Interaction profiles. Today we suggest only `oculus/touch_controller` (`HeadTracking.cpp:797`).
  Add `valve/index_controller` (no X/Y: map A/B per hand, trackpad force for crouch),
  `hp/mixed_reality_controller`, `htc/vive_controller` (no grip value: squeeze click),
  `bytedance/pico4_controller`, `microsoft/motion_controller`, and `khr/simple_controller`
  (degraded) as a fallback. Index finger tracking (`XR_EXT_hand_tracking` or skeletal) can come later.
- Taps, holds, double presses, chords and gesture recognition (above): none exist in OpenXR.
- Rebinding UI. The runtime's rebinding is per runtime. Our launcher's ControlsTable should drive
  our own intent map (`controls.txt`) instead of naming pad buttons.
- Frame alignment with the game: OpenXR state is per `xrSyncActions`. The game reads once per
  frame in `PadManager::Update`. Keep the latch (`FrameLatch`) at the boundary.
- Glyphs: the game draws pad glyphs (family from the main pad, `+0x538FF0`). With no pad it
  shows Xbox One. Our prompts need our own controller glyphs (beta).

## 5. The exit crash at `GhostOfTsushima.exe+0x409227`

Being fixed on `fix/exit-crash` by another agent; noted here only.

- **What it is** [static]: `+0x409220` is a one-line getter, `return [[+0x19AD000] + 0x18]`. Its
  holder `+0x19AD000` is the same Nx services holder whose `+0xB0` is NxInput (getter
  `+0x409270`, `PadInject.h kNxGetter`). The fault is the load at `+0x409227` with the holder
  already freed or null at shutdown. Callers: `+0x422E7B`, `+0x422E85`, `+0x42557A`, `+0x425584`,
  `+0x42570E`, `+0x425718`, `+0x425939`, `+0x425947`, `+0x42595D`, `+0x4531A6`.
- **Pad injection's role**:
  - `OnPadEdges` (the edge-step hook) runs every game frame. It reads the same holder through
    `Nx()` (`PadInjectGame.cpp:125`, safe reads), and it calls the game's `SetInputMode` when
    "live" changes (`:416`). That second call is a write into NxInput, possibly during teardown.
  - `Uninstall` (`:668`) restores the probe's vtable slots but not the inline hooks (edges,
    stick, clear), and it never calls `SetGamepadMode(false)`.
  - The crash is in game code, not in the hook. Still, a mod frame still running the pad step or
    a forced mode that outlives the session are candidates the fix should rule out. Check
    whether the crash reproduces with `vr_input.txt vigem` (no hooks).
- With ViGEm deleted (step 7), the virtual pad's disconnect at exit (`ViGEmGamepad.cpp:245
  Stop`) goes away too. It is another device change NxInput handles during shutdown.

## Files and scripts

- Log scripts (session scratchpad, not in git): `crouch.py` (what follows each crouch/B
  press), `held.py` (crouches held 3 s or more and what preceded them), `askin.py` (ability asks
  by the button before them).
- Static: `ox2/g3.py` (btnk-constant callers of the btnk API), `ox2/fn.py`, `ox2/d.py`,
  `ox2/lst.py` (permission names at `+0x17CB3B8`).
- Earlier research this builds on: `build/housekeeping/captures/OPENXR-INPUT-RESEARCH-2026-12-06.md`
  (the input stack, the reasons table, the PadInject design), `docs/SNEAK.md`,
  `docs/MUSHIN.md` (ask by key), `docs/RE-NOTES.md` ("Enemy awareness").
